//go:build !android

package api

import (
	"log/slog"
	"os"
	"path/filepath"
	"strings"
	"time"

	"musicserver/internal/lib/taglib"
	"musicserver/internal/schema"

	"github.com/fsnotify/fsnotify"
)

const WatchDirInterval = 1 * time.Second
const MaxToleratedLastModifiedDiff = 3

func (i *Interface) ScanTracks(requestedPath string, force bool) (result struct {
	Added   int `json:"added"`
	Removed int `json:"removed"`
}, err error) {
	i.scan.mu.Lock()
	defer i.scan.mu.Unlock()

	slog.Debug("full scan started", "path", requestedPath)

	// Determine base path
	scannedPath := i.config.DataPath
	if requestedPath != "" {
		scannedPath = filepath.Join(scannedPath, requestedPath)
	}

	// Bind progress ticker
	if ticker, err := i.prog.Bind("scanTracks"); err == nil {
		if i.scan.ticker.Swap(ticker) != nil {
			panic("Expected old ticker to be nil")
		}
	} else {
		return result, err
	}
	defer func() {
		if i.scan.ticker.Swap(nil) == nil {
			panic("Expected old ticker to not be nil")
		}
		i.prog.Unbind("scanTracks")
	}()

	// Count total files for progress tracking
	totalFiles := int32(0)
	err = filepath.WalkDir(scannedPath, func(path string, d os.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if !d.IsDir() {
			totalFiles++
			i.scan.ticker.Load().AddMaxValue(1)
		}
		return nil
	})
	if err != nil {
		return result, err
	}

	toRemove := make(map[string]struct{})
	if toRemoveArray, err := i.GetAllTrackPaths(); err == nil {
		for _, relPath := range toRemoveArray {
			absPath := filepath.Join(i.config.DataPath, relPath)
			if requestedPath != "" {
				rel, err := filepath.Rel(scannedPath, absPath)
				if err != nil || strings.HasPrefix(rel, ".."+string(filepath.Separator)) {
					continue
				}
			}
			toRemove[absPath] = struct{}{}
		}
	} else {
		return result, err
	}

	toAdd := make([]schema.Track, 0)
	// Scan all files
	err = filepath.WalkDir(scannedPath, func(path string, d os.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}

		path, err = filepath.Abs(path)
		if err != nil {
			return err
		}

		// Skip if file hasn't changed (unless force is true)
		if !force {
			ckLastModified, ckSize, err := i.GetTrackFileChecksumInfo(path)
			if err == nil {
				// Check if the file's current checksum matches database
				fileInfo, err := os.Stat(path)
				if err == nil {
					diff := ckLastModified - fileInfo.ModTime().Unix()
					if diff < 0 {
						diff = -diff
					}
					if diff <= MaxToleratedLastModifiedDiff && ckSize == fileInfo.Size() {
						delete(toRemove, path)
						i.scan.ticker.Load().AddValue(1)
						return nil
					}
				}
			}
		}

		track, err := taglib.LoadTrack(path)
		if err != nil {
			return nil
		}

		toAdd = append(toAdd, track)
		i.scan.ticker.Load().AddValue(1)
		return nil
	})
	slog.Debug("Tracks to add", "n", len(toAdd))
	slog.Debug("Tracks to forget", "n", len(toRemove))

	for path := range toRemove {
		if err := i.ForgetTrackByPath(path); err != nil {
			slog.Error("Failed to forget path", "err", err)
			continue
		}
	}

	for _, path := range toAdd {
		if _, err := i.AddTrack(&path); err != nil {
			slog.Error("Failed to add track", "err", err)
			continue
		}
	}
	slog.Debug("Added tracks", "n", len(toAdd))
	slog.Debug("Removed tracks", "n", len(toRemove))

	if err != nil {
		return result, err
	}

	result.Added = len(toAdd)
	result.Removed = len(toRemove)
	return result, nil
}

func (i *Interface) WatchDataDir() error {
	var err error
	if i.watcher != nil {
		panic("WatchDataDir started twice")
	}
	i.watcher, err = fsnotify.NewWatcher()
	if err != nil {
		return err
	}
	defer func() { i.watcher.Close(); i.watcher = nil }()

	ticker, err := i.prog.Bind("watchData")
	if err != nil {
		return err
	}
	defer i.prog.Unbind("watchData")

	if err := i.watcher.Add(i.config.DataPath); err != nil {
		return err
	}

eventLoop:
	for {
		// Collect events for up to 1 second
		writtenPaths := make(map[string]struct{})
		deletedPaths := make(map[string]struct{})

		deadline := time.After(1 * time.Second)
	collectLoop:
		for {

			// If ScanTracks is running, discard collected events and wait for it to finish.
			if locked := i.scan.mu.TryLock(); !locked {
				slog.Debug("WatchDataDir paused, waiting for full scan to complete")
				i.scan.mu.Lock()
				i.scan.mu.Unlock()

				slog.Debug("skipping current WatchDataDir iteration")
				time.Sleep(WatchDirInterval)
				continue eventLoop
			} else {
				i.scan.mu.Unlock()
			}

			select {
			case event, ok := <-i.watcher.Events:
				if !ok {
					return nil
				}
				switch {
				case event.Has(fsnotify.Create) || event.Has(fsnotify.Write) || event.Has(fsnotify.Rename):
					writtenPaths[event.Name] = struct{}{}
					ticker.AddMaxValue(1)
				case event.Has(fsnotify.Remove):
					deletedPaths[event.Name] = struct{}{}
					ticker.AddMaxValue(1)
				}
			case <-i.watcher.Errors:
				// ignore watcher errors
			case <-deadline:
				break collectLoop
			}
		}

		// Process written paths
		for path := range writtenPaths {
			absPath, err := filepath.Abs(path)
			if err != nil {
				continue
			}
			slog.Info("WatchDataDir processing written path", "path", absPath)

			info, err := os.Stat(absPath)
			if err == nil && info.IsDir() {
				filepath.WalkDir(absPath, func(p string, d os.DirEntry, err error) error {
					if err == nil && !d.IsDir() {
						track, err := taglib.LoadTrack(p)
						if err == nil {
							i.AddTrack(&track)
						}
					}
					return nil
				})
			} else {
				track, err := taglib.LoadTrack(absPath)
				if err == nil {
					i.AddTrack(&track)
				}
			}
			ticker.AddValue(1)
		}

		// Process deleted paths
		for path := range deletedPaths {
			slog.Info("WatchDataDir processing deleted path", "path", path)
			if err := i.ForgetTrackByPath(path); err != nil {
				slog.Error("Failed to forget path", "err", err)
				continue
			}
			ticker.AddValue(1)
		}

		time.Sleep(WatchDirInterval)
	}
}

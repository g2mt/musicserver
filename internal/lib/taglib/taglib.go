package taglib

// #cgo pkg-config: taglib
// #include "bindings.h"
// #include <stdlib.h>
import "C"
import (
	"musicserver/internal/schema"
	"os"
	"path/filepath"
	"strings"
	"unsafe"
)

// taglibError represents an error from the taglib library
type taglibError struct {
	msg string
}

func newTaglibError(errMsg *C.char) error {
	if errMsg == nil {
		return nil
	}
	return &taglibError{msg: C.GoString(errMsg)}
}

func (e *taglibError) Error() string {
	return "taglib: " + e.msg
}

func normalizeTrackNumber(trackNumber C.int) int {
	if trackNumber <= 0 {
		return 1
	}
	return int(trackNumber)
}

// LoadTrack loads track metadata from the given file path using taglib.
// Returns a Track struct with the extracted metadata.
func LoadTrack(path string) (schema.Track, error) {
	cPath := C.CString(path)
	defer C.free(unsafe.Pointer(cPath))

	var cTrack C.TrackMetadata
	result := C.MsrvTlLoadTrackMetadata(cPath, &cTrack)
	defer C.MsrvTlFreeTrackMetadata(&cTrack)

	if err := newTaglibError(result.err); err != nil {
		// Return empty track and error
		return schema.Track{}, err
	}

	// Convert C struct to Go struct
	title := strings.TrimSpace(C.GoString(cTrack.title))
	if title == "" {
		base := filepath.Base(path)
		title = strings.TrimSuffix(base, filepath.Ext(base))
	}

	track := schema.Track{
		LongID:   "",
		ShortID:  "",
		Name:     title,
		Path:     path,
		Artist:   C.GoString(cTrack.artist),
		Album:    C.GoString(cTrack.album),
		TrackNum: normalizeTrackNumber(cTrack.trackNumber),
	}

	return track, nil
}

// LoadTrackExtended loads track metadata and all string properties from the
// given file path using taglib. Properties includes the normal TagLib tag
// properties plus synthetic audio properties: AUDIO_LENGTH (seconds),
// AUDIO_BITRATE (kbps), AUDIO_SAMPLE_RATE (Hz), and AUDIO_CHANNELS (count).
func LoadTrackExtended(path string) (schema.Track, map[string]string, error) {
	cPath := C.CString(path)
	defer C.free(unsafe.Pointer(cPath))

	var cTrack C.TrackMetadataExtended
	result := C.MsrvTlLoadTrackMetadataExtended(cPath, &cTrack)
	defer C.MsrvTlFreeTrackMetadataExtended(&cTrack)

	if err := newTaglibError(result.err); err != nil {
		return schema.Track{}, nil, err
	}

	title := strings.TrimSpace(C.GoString(cTrack.trackMetadata.title))
	if title == "" {
		base := filepath.Base(path)
		title = strings.TrimSuffix(base, filepath.Ext(base))
	}

	track := schema.Track{
		Name:     title,
		Path:     path,
		Artist:   C.GoString(cTrack.trackMetadata.artist),
		Album:    C.GoString(cTrack.trackMetadata.album),
		TrackNum: normalizeTrackNumber(cTrack.trackMetadata.trackNumber),
	}

	properties := make(map[string]string)
	for _, prop := range unsafe.Slice(cTrack.properties, int(cTrack.propertiesLength)) {
		key := C.GoString(prop.key)
		if key == "" {
			continue
		}
		properties[key] = C.GoString(prop.value)
	}

	return track, properties, nil
}

// ExtractCoverArt extracts embedded cover art from the audio file at path.
// If no embedded cover art exists, falls back to searching for an image file
// in the parent directory (.png, .jpg, .webp).
// Returns nil data (and no error) if the file has no cover art.
func ExtractCoverArt(path string) (data []byte, mimeType string, _ error) {
	cPath := C.CString(path)
	defer C.free(unsafe.Pointer(cPath))

	var cArt C.CoverArt
	result := C.MsrvTlExtractCoverArt(cPath, &cArt)
	defer C.MsrvTlFreeCoverArt(&cArt)

	if err := newTaglibError(result.err); err != nil {
		return nil, "", err
	}

	if cArt.data != nil && cArt.dataLength > 0 {
		data = C.GoBytes(unsafe.Pointer(cArt.data), C.int(cArt.dataLength))
		mimeType = C.GoString(cArt.mimeType)
		return data, mimeType, nil
	}

	// Fallback: look for image file in parent directory
	parentDir := filepath.Dir(path)
	extensions := []string{".png", ".jpg", ".webp"}

	var foundPath string
	for _, ext := range extensions {
		entries, err := os.ReadDir(parentDir)
		if err != nil {
			continue
		}
		for _, entry := range entries {
			if entry.IsDir() {
				continue
			}
			if strings.HasSuffix(entry.Name(), ext) {
				foundPath = filepath.Join(parentDir, entry.Name())
				break
			}
		}
		if foundPath != "" {
			break
		}
	}

	if foundPath == "" {
		// Try to find any image file with these extensions
		entries, err := os.ReadDir(parentDir)
		if err != nil {
			return nil, "", nil
		}
		for _, entry := range entries {
			if entry.IsDir() {
				continue
			}
			for _, ext := range extensions {
				if filepath.Ext(entry.Name()) == ext {
					foundPath = filepath.Join(parentDir, entry.Name())
					break
				}
			}
			if foundPath != "" {
				break
			}
		}
	}

	if foundPath == "" {
		return nil, "", nil
	}

	data, err := os.ReadFile(foundPath)
	if err != nil {
		return nil, "", nil
	}

	ext := filepath.Ext(foundPath)
	switch ext {
	case ".png":
		mimeType = "image/png"
	case ".jpg":
		mimeType = "image/jpeg"
	case ".webp":
		mimeType = "image/webp"
	}

	return data, mimeType, nil
}

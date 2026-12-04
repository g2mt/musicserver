//go:build windows

package api

import (
	"os"
	"syscall"
	"time"
)

func fileTimes(info os.FileInfo) (accessed, created, modified time.Time) {
	modified = info.ModTime()
	if data, ok := info.Sys().(*syscall.Win32FileAttributeData); ok {
		accessed = time.Unix(0, data.LastAccessTime.Nanoseconds())
		created = time.Unix(0, data.CreationTime.Nanoseconds())
	} else {
		accessed = modified
		created = modified
	}
	return
}

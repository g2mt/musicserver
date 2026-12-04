//go:build !linux && !windows

package api

import (
	"os"
	"time"
)

func fileTimes(info os.FileInfo) (accessed, created, modified time.Time) {
	modified = info.ModTime()
	return modified, modified, modified
}

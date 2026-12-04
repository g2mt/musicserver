//go:build linux

package api

import (
	"os"
	"syscall"
	"time"
)

func fileTimes(info os.FileInfo) (accessed, created, modified time.Time) {
	modified = info.ModTime()
	if st, ok := info.Sys().(*syscall.Stat_t); ok {
		accessed = time.Unix(st.Atim.Sec, st.Atim.Nsec)
		created = time.Unix(st.Ctim.Sec, st.Ctim.Nsec)
	} else {
		accessed = modified
		created = modified
	}
	return
}

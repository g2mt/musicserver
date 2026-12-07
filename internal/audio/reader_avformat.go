//go:build has_avformat

package audio

import (
	"musicserver/internal/audio/base"
	"musicserver/internal/lib/avformat"
)

func NewReader(path string) (audio.AudioReader, error) {
	return avformat.NewAvReader(path)
}

//go:build !has_sndfile && !has_avformat

package audio

import (
	"errors"
	"musicserver/internal/audio/base"
)

func NewReader(path string) (audio.AudioReader, error) {
	return nil, errors.New("no implementation for NewReader")
}

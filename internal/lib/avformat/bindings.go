//go:build has_avformat

package avformat

// #cgo pkg-config: libavformat libavcodec libavutil libswresample
// #include <errno.h>
// #include <libavformat/avformat.h>
// #include <libavcodec/avcodec.h>
// #include <libavutil/channel_layout.h>
// #include <libavutil/error.h>
// #include <libavutil/samplefmt.h>
// #include <libavutil/version.h>
// #include <libswresample/swresample.h>
// #include <stdlib.h>
//
// static AVCodecParameters *ms_av_stream_codecpar(AVFormatContext *ctx, int index) {
//   return ctx->streams[index]->codecpar;
// }
//
// static int ms_av_eof(void) { return AVERROR_EOF; }
// static int ms_av_eagain(void) { return AVERROR(EAGAIN); }
//
// static int ms_codec_channels(const AVCodecContext *ctx) {
// #if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
//   return ctx->ch_layout.nb_channels;
// #else
//   return ctx->channels;
// #endif
// }
//
// static int ms_codec_sample_rate(const AVCodecContext *ctx) {
//   return ctx->sample_rate;
// }
//
// static int ms_frame_format(const AVFrame *frame) { return frame->format; }
// static int ms_frame_sample_rate(const AVFrame *frame) { return frame->sample_rate; }
//
// static int ms_frame_channels(const AVFrame *frame) {
// #if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
//   return frame->ch_layout.nb_channels;
// #else
//   return frame->channels;
// #endif
// }
//
// static int ms_swr_init_from_frame(struct SwrContext **pswr, const AVFrame *frame,
//                                   const AVCodecContext *codec_ctx,
//                                   int fallback_channels, int fallback_rate) {
//   int in_rate = frame->sample_rate > 0 ? frame->sample_rate : fallback_rate;
//   int in_format = frame->format >= 0 ? frame->format : codec_ctx->sample_fmt;
//   int out_rate = codec_ctx->sample_rate > 0 ? codec_ctx->sample_rate : fallback_rate;
// #if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 28, 100)
//   int out_channels = codec_ctx->ch_layout.nb_channels > 0 ? codec_ctx->ch_layout.nb_channels : fallback_channels;
//   int in_channels = frame->ch_layout.nb_channels > 0 ? frame->ch_layout.nb_channels : out_channels;
//   AVChannelLayout in_layout;
//   if (frame->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC || frame->ch_layout.nb_channels <= 0) {
//     av_channel_layout_default(&in_layout, in_channels);
//   } else if (av_channel_layout_copy(&in_layout, &frame->ch_layout) < 0) {
//     return AVERROR(ENOMEM);
//   }
//
//   AVChannelLayout out_layout;
//   if (codec_ctx->ch_layout.order == AV_CHANNEL_ORDER_UNSPEC || codec_ctx->ch_layout.nb_channels <= 0) {
//     av_channel_layout_default(&out_layout, out_channels);
//   } else if (av_channel_layout_copy(&out_layout, &codec_ctx->ch_layout) < 0) {
//     av_channel_layout_uninit(&in_layout);
//     return AVERROR(ENOMEM);
//   }
//
//   int ret = swr_alloc_set_opts2(pswr, &out_layout, AV_SAMPLE_FMT_DBL, out_rate,
//                                 &in_layout, in_format, in_rate, 0, NULL);
//   av_channel_layout_uninit(&in_layout);
//   av_channel_layout_uninit(&out_layout);
//   if (ret < 0) {
//     return ret;
//   }
// #else
//   int out_channels = codec_ctx->channels > 0 ? codec_ctx->channels : fallback_channels;
//   int in_channels = frame->channels > 0 ? frame->channels : out_channels;
//   int64_t out_layout = codec_ctx->channel_layout ? (int64_t)codec_ctx->channel_layout
//                                                  : av_get_default_channel_layout(out_channels);
//   int64_t in_layout = frame->channel_layout ? (int64_t)frame->channel_layout
//                                             : av_get_default_channel_layout(in_channels);
//   *pswr = swr_alloc_set_opts(*pswr, out_layout, AV_SAMPLE_FMT_DBL, out_rate,
//                              in_layout, in_format, in_rate, 0, NULL);
//   if (*pswr == NULL) {
//     return AVERROR(ENOMEM);
//   }
// #endif
//   return swr_init(*pswr);
// }
//
// static int ms_swr_out_samples(struct SwrContext *swr, int in_samples) {
//   return swr_get_out_samples(swr, in_samples);
// }
//
// static int ms_swr_convert_frame(struct SwrContext *swr, double *out, int out_count,
//                                 const AVFrame *frame) {
//   uint8_t *out_ptr = (uint8_t *)out;
//   return swr_convert(swr, &out_ptr, out_count,
//                      (const uint8_t **)frame->extended_data, frame->nb_samples);
// }
//
// static int ms_swr_flush(struct SwrContext *swr, double *out, int out_count) {
//   uint8_t *out_ptr = (uint8_t *)out;
//   return swr_convert(swr, &out_ptr, out_count, NULL, 0);
// }
import "C"

import (
	"errors"
	"fmt"
	"log/slog"
	"unsafe"

	"musicserver/internal/audio/base"
)

// avReader implements the audio.AudioReader interface using libavformat and libavcodec.
type avReader struct {
	formatCtx  *C.AVFormatContext
	codecCtx   *C.AVCodecContext
	swr        *C.SwrContext
	packet     *C.AVPacket
	frame      *C.AVFrame
	stream     C.int
	channels   uint
	samplerate uint
	pending    []float64

	flushSent bool
	flushed   bool
	done      bool

	haveSwr    bool
	inFormat   C.int
	inRate     C.int
	inChannels C.int
}

// GetChannels returns the number of channels of the opened file.
func (r *avReader) GetChannels() uint {
	return r.channels
}

// GetSampleRate returns the sample rate of the opened file.
func (r *avReader) GetSampleRate() uint {
	return r.samplerate
}

// ReadFrames reads up to nframes from the file and returns the number of frames read
// together with a slice containing the interleaved float64 samples.
func (r *avReader) ReadFrames(nframes uint) (uint, []float64) {
	if nframes == 0 || r.channels == 0 {
		return 0, nil
	}

	need := int(nframes) * int(r.channels)
	for len(r.pending) < need && !r.done {
		if !r.decodeFrame() {
			r.done = true
		}
	}

	if len(r.pending) == 0 {
		return 0, nil
	}

	n := need
	if n > len(r.pending) {
		n = len(r.pending)
	}
	n -= n % int(r.channels)
	if n == 0 {
		return 0, nil
	}

	out := make([]float64, n)
	copy(out, r.pending[:n])
	r.pending = r.pending[n:]
	if len(r.pending) == 0 {
		r.pending = nil
	}

	return uint(n / int(r.channels)), out
}

// NewAvReader opens the file at the given path and returns an AudioReader.
// It returns an error if the file cannot be opened.
func NewAvReader(path string) (audio.AudioReader, error) {
	slog.Debug("opening avReader", "path", path)

	cpath := C.CString(path)
	defer C.free(unsafe.Pointer(cpath))

	var formatCtx *C.AVFormatContext
	if ret := C.avformat_open_input(&formatCtx, cpath, nil, nil); ret < 0 {
		return nil, fmt.Errorf("libavformat: failed to open file: %w", avError(ret))
	}

	if ret := C.avformat_find_stream_info(formatCtx, nil); ret < 0 {
		C.avformat_close_input(&formatCtx)
		return nil, fmt.Errorf("libavformat: failed to find stream info: %w", avError(ret))
	}

	var decoder *C.AVCodec
	stream := C.av_find_best_stream(formatCtx, C.AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0)
	if stream < 0 {
		C.avformat_close_input(&formatCtx)
		return nil, fmt.Errorf("libavformat: no audio stream: %w", avError(stream))
	}

	codecCtx := C.avcodec_alloc_context3(decoder)
	if codecCtx == nil {
		C.avformat_close_input(&formatCtx)
		return nil, errors.New("libavformat: failed to allocate codec context")
	}

	if ret := C.avcodec_parameters_to_context(codecCtx, C.ms_av_stream_codecpar(formatCtx, stream)); ret < 0 {
		C.avcodec_free_context(&codecCtx)
		C.avformat_close_input(&formatCtx)
		return nil, fmt.Errorf("libavformat: failed to copy codec parameters: %w", avError(ret))
	}

	if ret := C.avcodec_open2(codecCtx, decoder, nil); ret < 0 {
		C.avcodec_free_context(&codecCtx)
		C.avformat_close_input(&formatCtx)
		return nil, fmt.Errorf("libavformat: failed to open codec: %w", avError(ret))
	}

	channels := int(C.ms_codec_channels(codecCtx))
	samplerate := int(C.ms_codec_sample_rate(codecCtx))
	if channels <= 0 || samplerate <= 0 {
		C.avcodec_free_context(&codecCtx)
		C.avformat_close_input(&formatCtx)
		return nil, errors.New("libavformat: invalid audio stream parameters")
	}

	packet := C.av_packet_alloc()
	frame := C.av_frame_alloc()
	if packet == nil || frame == nil {
		if packet != nil {
			C.av_packet_free(&packet)
		}
		if frame != nil {
			C.av_frame_free(&frame)
		}
		C.avcodec_free_context(&codecCtx)
		C.avformat_close_input(&formatCtx)
		return nil, errors.New("libavformat: failed to allocate packet or frame")
	}

	return &avReader{
		formatCtx:  formatCtx,
		codecCtx:   codecCtx,
		packet:     packet,
		frame:      frame,
		stream:     stream,
		channels:   uint(channels),
		samplerate: uint(samplerate),
	}, nil
}

// Close releases the underlying libavformat resources.
func (r *avReader) Close() error {
	if r.swr != nil {
		C.swr_free(&r.swr)
		r.swr = nil
	}
	if r.frame != nil {
		C.av_frame_free(&r.frame)
		r.frame = nil
	}
	if r.packet != nil {
		C.av_packet_free(&r.packet)
		r.packet = nil
	}
	if r.codecCtx != nil {
		C.avcodec_free_context(&r.codecCtx)
		r.codecCtx = nil
	}
	if r.formatCtx != nil {
		C.avformat_close_input(&r.formatCtx)
		r.formatCtx = nil
	}
	r.pending = nil
	return nil
}

func (r *avReader) decodeFrame() bool {
	for {
		ret := C.avcodec_receive_frame(r.codecCtx, r.frame)
		if ret == 0 {
			ok := r.convertFrame()
			C.av_frame_unref(r.frame)
			if ok {
				return true
			}
			continue
		}

		if ret == C.ms_av_eof() {
			if !r.flushed {
				r.flushed = true
				return r.flushSwr()
			}
			return false
		}

		if ret != C.ms_av_eagain() {
			return false
		}

		if r.flushSent {
			return false
		}

		for {
			pret := C.av_read_frame(r.formatCtx, r.packet)
			if pret < 0 {
				C.avcodec_send_packet(r.codecCtx, nil)
				r.flushSent = true
				break
			}

			if r.packet.stream_index != r.stream {
				C.av_packet_unref(r.packet)
				continue
			}

			sret := C.avcodec_send_packet(r.codecCtx, r.packet)
			C.av_packet_unref(r.packet)
			if sret < 0 && sret != C.ms_av_eagain() {
				return false
			}
			break
		}
	}
}

func (r *avReader) convertFrame() bool {
	if r.frame.nb_samples <= 0 {
		return false
	}

	format := C.ms_frame_format(r.frame)
	rate := C.ms_frame_sample_rate(r.frame)
	channels := C.ms_frame_channels(r.frame)
	if channels <= 0 {
		channels = C.int(r.channels)
	}

	if !r.haveSwr || format != r.inFormat || rate != r.inRate || channels != r.inChannels {
		if r.swr != nil {
			C.swr_free(&r.swr)
			r.swr = nil
		}

		ret := C.ms_swr_init_from_frame(
			&r.swr,
			r.frame,
			r.codecCtx,
			C.int(r.channels),
			C.int(r.samplerate),
		)
		if ret < 0 {
			return false
		}

		r.haveSwr = true
		r.inFormat = format
		r.inRate = rate
		r.inChannels = channels
	}

	outCount := int(C.ms_swr_out_samples(r.swr, r.frame.nb_samples))
	if outCount <= 0 {
		outCount = int(r.frame.nb_samples)
	}
	if outCount <= 0 {
		return false
	}

	buf := C.malloc(C.size_t(outCount) * C.size_t(r.channels) * C.size_t(unsafe.Sizeof(C.double(0))))
	if buf == nil {
		return false
	}
	defer C.free(buf)

	n := C.ms_swr_convert_frame(r.swr, (*C.double)(buf), C.int(outCount), r.frame)
	if n <= 0 {
		return false
	}

	samples := unsafe.Slice((*float64)(buf), int(n)*int(r.channels))
	r.pending = append(r.pending, samples...)
	return true
}

func (r *avReader) flushSwr() bool {
	if r.swr == nil {
		return false
	}

	added := false
	const outCount = 4096
	for {
		buf := C.malloc(C.size_t(outCount) * C.size_t(r.channels) * C.size_t(unsafe.Sizeof(C.double(0))))
		if buf == nil {
			return added
		}

		n := C.ms_swr_flush(r.swr, (*C.double)(buf), C.int(outCount))
		if n <= 0 {
			C.free(buf)
			return added
		}

		samples := unsafe.Slice((*float64)(buf), int(n)*int(r.channels))
		r.pending = append(r.pending, samples...)
		C.free(buf)
		added = true
	}
}

func avError(code C.int) error {
	buf := make([]byte, 256)
	C.av_strerror(code, (*C.char)(unsafe.Pointer(&buf[0])), C.size_t(len(buf)))
	buf[len(buf)-1] = 0
	return errors.New(C.GoString((*C.char)(unsafe.Pointer(&buf[0]))))
}

#ifndef FFMPEG_COMPAT_H
#define FFMPEG_COMPAT_H

extern "C" {
#include "libavcodec/avcodec.h"
#include "libavformat/avformat.h"
#include "libavutil/imgutils.h"
#include "libavcodec/version.h"
}

// FFmpeg 4.x/5.x/6.x compatibility macros
#ifndef FF_INPUT_BUFFER_PADDING_SIZE
#define FF_INPUT_BUFFER_PADDING_SIZE AV_INPUT_BUFFER_PADDING_SIZE
#endif

#ifndef CODEC_CAP_DR1
#define CODEC_CAP_DR1 AV_CODEC_CAP_DR1
#endif

#ifndef CODEC_CAP_TRUNCATED
#ifdef AV_CODEC_CAP_TRUNCATED
#define CODEC_CAP_TRUNCATED AV_CODEC_CAP_TRUNCATED
#else
#define CODEC_CAP_TRUNCATED 0
#endif
#endif

#ifndef CODEC_FLAG_EMU_EDGE
#define CODEC_FLAG_EMU_EDGE 0
#endif

#ifndef CODEC_FLAG_TRUNCATED
#ifdef AV_CODEC_FLAG_TRUNCATED
#define CODEC_FLAG_TRUNCATED AV_CODEC_FLAG_TRUNCATED
#else
#define CODEC_FLAG_TRUNCATED 0
#endif
#endif

// These QScale types were removed in FFmpeg 4.x
#ifndef FF_QSCALE_TYPE_MPEG1
#define FF_QSCALE_TYPE_MPEG1 0
#define FF_QSCALE_TYPE_MPEG2 1
#define FF_QSCALE_TYPE_H264  2
#define FF_QSCALE_TYPE_VP56  3
#endif

// Compatibility for deprecated decode functions (removed in FFmpeg 5.x/6.x)
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(59, 0, 0)

// avcodec_decode_video2 replacement using new send/receive API
static inline int compat_avcodec_decode_video2(AVCodecContext *avctx, AVFrame *frame,
                                                int *got_frame, const AVPacket *pkt)
{
    int ret;
    *got_frame = 0;

    if (pkt) {
        ret = avcodec_send_packet(avctx, pkt);
        if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF)
            return ret;
    }

    ret = avcodec_receive_frame(avctx, frame);
    if (ret < 0 && ret != AVERROR(EAGAIN) && ret != AVERROR_EOF)
        return ret;
    if (ret >= 0)
        *got_frame = 1;

    return pkt ? pkt->size : 0;
}
#define avcodec_decode_video2 compat_avcodec_decode_video2

// avcodec_decode_audio4 replacement using send/receive. Drain first; only
// report packet bytes consumed when send_packet actually accepted the packet.
static inline int compat_avcodec_decode_audio4(AVCodecContext *avctx, AVFrame *frame,
                                                int *got_frame, const AVPacket *pkt)
{
    int ret;
    *got_frame = 0;

    ret = avcodec_receive_frame(avctx, frame);
    if (ret >= 0) {
        *got_frame = 1;
        return 0;
    }
    if (ret != AVERROR(EAGAIN) && ret != AVERROR_EOF)
        return ret;

    if (!pkt)
        return AVERROR(EAGAIN);

    ret = avcodec_send_packet(avctx, pkt);
    if (ret == AVERROR(EAGAIN)) {
        ret = avcodec_receive_frame(avctx, frame);
        if (ret >= 0) {
            *got_frame = 1;
            return 0;
        }
        return (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF) ? 0 : ret;
    }
    if (ret < 0 && ret != AVERROR_EOF)
        return ret;

    const int consumed = pkt->size;
    ret = avcodec_receive_frame(avctx, frame);
    if (ret >= 0) {
        *got_frame = 1;
        return consumed;
    }
    if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        return consumed;
    return ret;
}
#define avcodec_decode_audio4 compat_avcodec_decode_audio4

#endif // LIBAVCODEC_VERSION_INT >= 59

// av_frame_get_channels compatibility (deprecated in FFmpeg 5.1+)
#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 24, 100)
static inline int compat_av_frame_get_channels(const AVFrame *frame)
{
    return frame->ch_layout.nb_channels;
}
#define av_frame_get_channels compat_av_frame_get_channels

static inline int ff_frame_get_channels(const AVFrame *frame)
{
    return frame->ch_layout.nb_channels;
}

// av_frame_get_best_effort_timestamp was removed
static inline int64_t ff_frame_get_best_effort_timestamp(const AVFrame *frame)
{
    return frame->best_effort_timestamp;
}
#define av_frame_get_best_effort_timestamp ff_frame_get_best_effort_timestamp
#else
static inline int ff_frame_get_channels(const AVFrame *frame)
{
    return frame->channels;
}
#endif

// Channel layout compatibility for FFmpeg 5.1+
#include "libavutil/channel_layout.h"

#if LIBAVUTIL_VERSION_INT >= AV_VERSION_INT(57, 24, 100)
#define FFMPEG_USE_CH_LAYOUT 1

static inline int ff_get_codec_channels(const AVCodecContext *ctx) {
    return ctx->ch_layout.nb_channels;
}

static inline uint64_t ff_get_codec_channel_layout(const AVCodecContext *ctx) {
    uint64_t layout = 0;
    if (ctx->ch_layout.order == AV_CHANNEL_ORDER_NATIVE) {
        layout = ctx->ch_layout.u.mask;
    }
    return layout;
}

// WMA Pro returns 0 (not an error) when ff_get_buffer fails, which makes
// FFmpeg's decode_simple_receive_frame spin forever and flood the log.
// Sanitize layout/format so default get_buffer2 does not fail with EINVAL.
static inline int ff_audio_sanitize_get_buffer2(AVCodecContext *avctx,
                                               AVFrame *frame, int flags) {
    if(frame->format < 0) {
        frame->format = (avctx->sample_fmt != AV_SAMPLE_FMT_NONE)
            ? avctx->sample_fmt
            : AV_SAMPLE_FMT_FLTP;
    }
    if(!av_channel_layout_check(&frame->ch_layout)) {
        av_channel_layout_uninit(&frame->ch_layout);
        if(av_channel_layout_check(&avctx->ch_layout)) {
            if(av_channel_layout_copy(&frame->ch_layout, &avctx->ch_layout) < 0)
                av_channel_layout_default(&frame->ch_layout, 2);
        } else {
            const int ch = avctx->ch_layout.nb_channels > 0
                ? avctx->ch_layout.nb_channels
                : 2;
            av_channel_layout_default(&frame->ch_layout, ch);
        }
    }
    return avcodec_default_get_buffer2(avctx, frame, flags);
}

static inline uint64_t ff_get_default_channel_layout(int nb_channels) {
    AVChannelLayout ch_layout = {};
    av_channel_layout_default(&ch_layout, nb_channels);
    uint64_t layout = 0;
    if (ch_layout.order == AV_CHANNEL_ORDER_NATIVE) {
        layout = ch_layout.u.mask;
    }
    av_channel_layout_uninit(&ch_layout);
    return layout;
}
#else
#define FFMPEG_USE_CH_LAYOUT 0

static inline int ff_get_codec_channels(const AVCodecContext *ctx) {
    return ctx->channels;
}

static inline uint64_t ff_get_codec_channel_layout(const AVCodecContext *ctx) {
    return ctx->channel_layout;
}

static inline uint64_t ff_get_default_channel_layout(int nb_channels) {
    return av_get_default_channel_layout(nb_channels);
}
#endif

// AVStream->codec deprecated, use codecpar instead
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(59, 0, 0)
#define FFMPEG_USE_CODECPAR 1

// Helper macros for accessing stream codec parameters
#define FF_STREAM_CODEC_TYPE(st) ((st)->codecpar->codec_type)
#define FF_STREAM_CODEC_ID(st)   ((st)->codecpar->codec_id)
#define FF_STREAM_WIDTH(st)      ((st)->codecpar->width)
#define FF_STREAM_HEIGHT(st)     ((st)->codecpar->height)
#define FF_STREAM_PIX_FMT(st)    ((enum AVPixelFormat)(st)->codecpar->format)
#define FF_STREAM_SAMPLE_RATE(st) ((st)->codecpar->sample_rate)
#define FF_STREAM_CHANNELS(st)   ((st)->codecpar->ch_layout.nb_channels)
#define FF_STREAM_EXTRADATA(st)  ((st)->codecpar->extradata)
#define FF_STREAM_EXTRADATA_SIZE(st) ((st)->codecpar->extradata_size)
#define FF_STREAM_BLOCK_ALIGN(st) ((st)->codecpar->block_align)
#define FF_STREAM_BIT_RATE(st)   ((st)->codecpar->bit_rate)
#define FF_STREAM_BITS_PER_RAW_SAMPLE(st) ((st)->codecpar->bits_per_raw_sample)
#define FF_STREAM_BITS_PER_CODED_SAMPLE(st) ((st)->codecpar->bits_per_coded_sample)
#define FF_STREAM_CHANNEL_LAYOUT(st)                                           \
    (((st)->codecpar->ch_layout.order == AV_CHANNEL_ORDER_NATIVE)              \
         ? (st)->codecpar->ch_layout.u.mask                                    \
         : (uint64_t)0)
#define FF_STREAM_CODEC_TAG(st)  ((st)->codecpar->codec_tag)
#define FF_STREAM_PROFILE(st)    ((st)->codecpar->profile)
#define FF_STREAM_LEVEL(st)      ((st)->codecpar->level)

// AVFrame->pkt_pts removed
#define FF_FRAME_PTS(f) ((f)->pts)
#else
#define FF_STREAM_CODEC_TYPE(st) ((st)->codec->codec_type)
#define FF_STREAM_CODEC_ID(st)   ((st)->codec->codec_id)
#define FF_STREAM_WIDTH(st)      ((st)->codec->width)
#define FF_STREAM_HEIGHT(st)     ((st)->codec->height)
#define FF_STREAM_PIX_FMT(st)    ((st)->codec->pix_fmt)
#define FF_STREAM_SAMPLE_RATE(st) ((st)->codec->sample_rate)
#define FF_STREAM_CHANNELS(st)   ((st)->codec->channels)
#define FF_STREAM_EXTRADATA(st)  ((st)->codec->extradata)
#define FF_STREAM_EXTRADATA_SIZE(st) ((st)->codec->extradata_size)
#define FF_STREAM_BLOCK_ALIGN(st) ((st)->codec->block_align)
#define FF_STREAM_BIT_RATE(st)   ((st)->codec->bit_rate)
#define FF_STREAM_BITS_PER_RAW_SAMPLE(st) ((st)->codec->bits_per_raw_sample)
#define FF_STREAM_BITS_PER_CODED_SAMPLE(st) ((st)->codec->bits_per_coded_sample)
#define FF_STREAM_CHANNEL_LAYOUT(st) ((st)->codec->channel_layout)
#define FF_STREAM_CODEC_TAG(st)  ((st)->codec->codec_tag)
#define FF_STREAM_PROFILE(st)    ((st)->codec->profile)
#define FF_STREAM_LEVEL(st)      ((st)->codec->level)
#define FF_FRAME_PTS(f) ((f)->pkt_pts)
#endif

// swr_alloc_set_opts compatibility for FFmpeg 5.1+
#include "libswresample/swresample.h"
#if LIBSWRESAMPLE_VERSION_INT >= AV_VERSION_INT(4, 5, 100)
static inline struct SwrContext* ff_swr_alloc_set_opts(
    struct SwrContext *s,
    int64_t out_ch_layout, enum AVSampleFormat out_sample_fmt, int out_sample_rate,
    int64_t in_ch_layout, enum AVSampleFormat in_sample_fmt, int in_sample_rate,
    int log_offset, void *log_ctx)
{
    struct SwrContext *swr = swr_alloc();
    if (!swr) return nullptr;
    
    AVChannelLayout out_chl = {}, in_chl = {};
    av_channel_layout_from_mask(&out_chl, out_ch_layout);
    av_channel_layout_from_mask(&in_chl, in_ch_layout);
    
    int ret = swr_alloc_set_opts2(&swr, &out_chl, out_sample_fmt, out_sample_rate,
                                   &in_chl, in_sample_fmt, in_sample_rate,
                                   log_offset, log_ctx);
    av_channel_layout_uninit(&out_chl);
    av_channel_layout_uninit(&in_chl);
    
    if (ret < 0) {
        swr_free(&swr);
        return nullptr;
    }
    return swr;
}
#define swr_alloc_set_opts ff_swr_alloc_set_opts
#endif

// av_packet_unref compatibility (av_free_packet removed)
#ifndef av_free_packet
#define av_free_packet(pkt) av_packet_unref(pkt)
#endif

// av_init_packet is deprecated in FFmpeg 5.x+, use packet allocation instead
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(59, 0, 0)
static inline void ff_init_packet(AVPacket *pkt) {
    memset(pkt, 0, sizeof(*pkt));
    pkt->pts = AV_NOPTS_VALUE;
    pkt->dts = AV_NOPTS_VALUE;
    pkt->pos = -1;
}
#define av_init_packet ff_init_packet
#endif

#endif // FFMPEG_COMPAT_H

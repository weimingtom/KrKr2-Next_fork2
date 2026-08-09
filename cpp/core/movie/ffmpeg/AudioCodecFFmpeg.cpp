#include "AudioCodecFFmpeg.h"
#include "ffmpeg_compat.h"

#include <climits>

#ifdef TARGET_POSIX
#include "XMemUtils.h"
#endif

#include "StreamInfo.h"
#include "Codecs.h"

extern "C" {
#include "libavutil/opt.h"
}

#if defined(TARGET_DARWIN)
#include "cores/AudioEngine/Utils/AEUtil.h"
#endif

#include "Clock.h"
#include "AEUtil.h"
#include "AEAudioFormat.h"

NS_KRMOVIE_BEGIN
CDVDAudioCodecFFmpeg::CDVDAudioCodecFFmpeg(CProcessInfo &processInfo) :
    CDVDAudioCodec(processInfo) {
    m_pCodecContext = nullptr;

    m_channels = 0;
    m_layout = 0;

    m_pFrame1 = nullptr;
    m_iSampleFormat = AV_SAMPLE_FMT_NONE;
    m_gotFrame = 0;
}

CDVDAudioCodecFFmpeg::~CDVDAudioCodecFFmpeg() { Dispose(); }

bool CDVDAudioCodecFFmpeg::Open(CDVDStreamInfo &hints,
                                CDVDCodecOptions &options) {
    const AVCodec *pCodec = nullptr;
    bool allowdtshddecode = true;

    // set any special options
    for(auto &m_key : options.m_keys)
        if(m_key.m_name == "allowdtshddecode")
            allowdtshddecode = atoi(m_key.m_value.c_str());

    if(hints.codec == AV_CODEC_ID_DTS && allowdtshddecode)
        pCodec = avcodec_find_decoder_by_name("dcadec");

    if(!pCodec)
        pCodec = avcodec_find_decoder(hints.codec);

    if(!pCodec) {
        //    CLog::Log(LOGDEBUG,"CDVDAudioCodecFFmpeg::Open() Unable
        //    to find codec %d", hints.codec);
        return false;
    }

    m_pCodecContext = avcodec_alloc_context3(pCodec);
    if(!m_pCodecContext)
        return false;

    m_pCodecContext->debug = 0;
    m_pCodecContext->workaround_bugs = 1;
    m_pCodecContext->codec_type = AVMEDIA_TYPE_AUDIO;
    m_pCodecContext->codec_tag = hints.codec_tag;
    m_pCodecContext->max_samples = INT_MAX;

    if(pCodec->capabilities & CODEC_CAP_TRUNCATED)
        m_pCodecContext->flags |= CODEC_FLAG_TRUNCATED;

    m_matrixEncoding = AV_MATRIX_ENCODING_NONE;
    m_channels = 0;

    // Prefer parameters_to_context so FFmpeg 6+ ch_layout / extradata match
    // what avformat would have set (critical for WMA Pro get_buffer).
    AVCodecParameters *par = avcodec_parameters_alloc();
    if(!par) {
        Dispose();
        return false;
    }
    par->codec_type = AVMEDIA_TYPE_AUDIO;
    par->codec_id = hints.codec;
    par->codec_tag = hints.codec_tag;
    par->sample_rate = hints.samplerate;
    par->block_align = hints.blockalign;
    par->bit_rate = hints.bitrate;
    par->bits_per_coded_sample =
        hints.bitspersample ? hints.bitspersample : 16;
#if FFMPEG_USE_CH_LAYOUT
    if(hints.channels > 0)
        av_channel_layout_default(&par->ch_layout, hints.channels);
    else if(hints.channellayout != 0)
        av_channel_layout_from_mask(&par->ch_layout, hints.channellayout);
#else
    par->channels = hints.channels;
    par->channel_layout = hints.channellayout;
#endif
    if(hints.extradata && hints.extrasize > 0) {
        par->extradata = (uint8_t *)av_mallocz(hints.extrasize +
                                               FF_INPUT_BUFFER_PADDING_SIZE);
        if(par->extradata) {
            par->extradata_size = (int)hints.extrasize;
            memcpy(par->extradata, hints.extradata, hints.extrasize);
        }
    }
    if(avcodec_parameters_to_context(m_pCodecContext, par) < 0) {
        avcodec_parameters_free(&par);
        Dispose();
        return false;
    }
    avcodec_parameters_free(&par);

    m_pCodecContext->request_sample_fmt = AV_SAMPLE_FMT_FLTP;
#if FFMPEG_USE_CH_LAYOUT
    m_pCodecContext->get_buffer2 = ff_audio_sanitize_get_buffer2;
#endif

    if(avcodec_open2(m_pCodecContext, pCodec, nullptr) < 0) {
        Dispose();
        return false;
    }

#if FFMPEG_USE_CH_LAYOUT
    // Some ASF/WMA streams leave the layout empty until open; ensure get_buffer
    // has a usable channel count.
    if(m_pCodecContext->ch_layout.nb_channels <= 0 && hints.channels > 0) {
        av_channel_layout_uninit(&m_pCodecContext->ch_layout);
        av_channel_layout_default(&m_pCodecContext->ch_layout, hints.channels);
    } else if(!av_channel_layout_check(&m_pCodecContext->ch_layout)) {
        const int ch = hints.channels > 0 ? hints.channels : 2;
        av_channel_layout_uninit(&m_pCodecContext->ch_layout);
        av_channel_layout_default(&m_pCodecContext->ch_layout, ch);
    }
#endif
    if(m_pCodecContext->sample_fmt == AV_SAMPLE_FMT_NONE)
        m_pCodecContext->sample_fmt = AV_SAMPLE_FMT_FLTP;

    m_pFrame1 = av_frame_alloc();
    if(!m_pFrame1) {
        Dispose();
        return false;
    }

    m_iSampleFormat = AV_SAMPLE_FMT_NONE;
    m_matrixEncoding = AV_MATRIX_ENCODING_NONE;

    m_processInfo.SetAudioDecoderName(m_pCodecContext->codec->name);
    return true;
}

void CDVDAudioCodecFFmpeg::Dispose() {
    av_frame_free(&m_pFrame1);
    avcodec_free_context(&m_pCodecContext);
}

int CDVDAudioCodecFFmpeg::Decode(uint8_t *pData, int iSize, double dts,
                                 double pts) {
    int iBytesUsed;
    if(!m_pCodecContext)
        return -1;

    // Fresh packet each call — stack AVPacket must be zeroed on FFmpeg 7+.
    AVPacket avpkt;
    memset(&avpkt, 0, sizeof(avpkt));
    avpkt.data = pData;
    avpkt.size = iSize;
    avpkt.dts = (dts == DVD_NOPTS_VALUE) ? AV_NOPTS_VALUE
                                         : dts / DVD_TIME_BASE * AV_TIME_BASE;
    avpkt.pts = (pts == DVD_NOPTS_VALUE) ? AV_NOPTS_VALUE
                                         : pts / DVD_TIME_BASE * AV_TIME_BASE;

    av_frame_unref(m_pFrame1);
    iBytesUsed =
        avcodec_decode_audio4(m_pCodecContext, m_pFrame1, &m_gotFrame, &avpkt);
    if(iBytesUsed < 0)
        return iBytesUsed;
    // WMA Pro returns 0 (not an error) when ff_get_buffer fails and sets
    // packet_loss. Treat "no progress" as a soft error so the player skips
    // the packet instead of spinning forever and flooding the log.
    if(!m_gotFrame) {
        if(iBytesUsed == 0 && iSize > 0)
            return -1;
        return iBytesUsed;
    } else if(ff_frame_get_channels(m_pFrame1) == 0) { // fix channels issue
        // Channel count is zero, this shouldn't happen with valid audio
    }

    /* some codecs will attempt to consume more data than what we gave
     */
    if(iBytesUsed > iSize) {
        //    CLog::Log(LOGWARNING, "CDVDAudioCodecFFmpeg::Decode -
        //    decoder attempted to consume more data than given");
        iBytesUsed = iSize;
    }

    if(m_pFrame1->nb_side_data) {
        for(int i = 0; i < m_pFrame1->nb_side_data; i++) {
            AVFrameSideData *sd = m_pFrame1->side_data[i];
            if(sd->data) {
                if(sd->type == AV_FRAME_DATA_MATRIXENCODING) {
                    m_matrixEncoding = *(enum AVMatrixEncoding *)sd->data;
                }
            }
        }
    }

    m_format.m_dataFormat = GetDataFormat();
    m_format.m_channelLayout = GetChannelMap();
    m_format.m_sampleRate = GetSampleRate();
    m_format.m_frameSize = m_format.m_channelLayout.Count() *
            CAEUtil::DataFormatToBits(m_format.m_dataFormat) >>
        3;
    return iBytesUsed;
}

void CDVDAudioCodecFFmpeg::GetData(DVDAudioFrame &frame) {
    frame.passthrough = false;
    frame.nb_frames = 0;
    frame.format.m_dataFormat = m_format.m_dataFormat;
    frame.format.m_channelLayout = m_format.m_channelLayout;
    frame.framesize =
        (CAEUtil::DataFormatToBits(frame.format.m_dataFormat) >> 3) *
        frame.format.m_channelLayout.Count();
    if(frame.framesize == 0)
        return;
    frame.nb_frames = GetData(frame.data) / frame.framesize;
    frame.planes = AE_IS_PLANAR(frame.format.m_dataFormat)
        ? frame.format.m_channelLayout.Count()
        : 1;
    frame.bits_per_sample =
        CAEUtil::DataFormatToBits(frame.format.m_dataFormat);
    frame.format.m_sampleRate = m_format.m_sampleRate;
    frame.matrix_encoding = GetMatrixEncoding();
    frame.audio_service_type = GetAudioServiceType();
    frame.profile = GetProfile();
    // compute duration.
    if(frame.format.m_sampleRate)
        frame.duration = ((double)frame.nb_frames * DVD_TIME_BASE) /
            frame.format.m_sampleRate;
    else
        frame.duration = 0.0;

    int64_t bpts = av_frame_get_best_effort_timestamp(m_pFrame1);
    if(bpts != AV_NOPTS_VALUE)
        frame.pts = (double)bpts * DVD_TIME_BASE / AV_TIME_BASE;
    else
        frame.pts = DVD_NOPTS_VALUE;
}

int CDVDAudioCodecFFmpeg::GetData(uint8_t **dst) {
    if(m_gotFrame) {
        int frame_channels = ff_frame_get_channels(m_pFrame1);
        int planes = av_sample_fmt_is_planar(m_pCodecContext->sample_fmt)
            ? frame_channels
            : 1;
        for(int i = 0; i < planes; i++)
            dst[i] = m_pFrame1->extended_data[i];
        m_gotFrame = 0;
        return m_pFrame1->nb_samples * frame_channels *
            av_get_bytes_per_sample(m_pCodecContext->sample_fmt);
    }

    return 0;
}

void CDVDAudioCodecFFmpeg::Reset() {
    if(m_pCodecContext)
        avcodec_flush_buffers(m_pCodecContext);
    m_gotFrame = 0;
}

int CDVDAudioCodecFFmpeg::GetChannels() { return ff_get_codec_channels(m_pCodecContext); }

int CDVDAudioCodecFFmpeg::GetSampleRate() {
    if(m_pCodecContext)
        return m_pCodecContext->sample_rate;
    return 0;
}

enum AEDataFormat CDVDAudioCodecFFmpeg::GetDataFormat() {
    switch(m_pCodecContext->sample_fmt) {
        case AV_SAMPLE_FMT_U8:
            return AE_FMT_U8;
        case AV_SAMPLE_FMT_U8P:
            return AE_FMT_U8P;
        case AV_SAMPLE_FMT_S16:
            return AE_FMT_S16NE;
        case AV_SAMPLE_FMT_S16P:
            return AE_FMT_S16NEP;
        case AV_SAMPLE_FMT_S32:
            return AE_FMT_S32NE;
        case AV_SAMPLE_FMT_S32P:
            return AE_FMT_S32NEP;
        case AV_SAMPLE_FMT_FLT:
            return AE_FMT_FLOAT;
        case AV_SAMPLE_FMT_FLTP:
            return AE_FMT_FLOATP;
        case AV_SAMPLE_FMT_DBL:
            return AE_FMT_DOUBLE;
        case AV_SAMPLE_FMT_DBLP:
            return AE_FMT_DOUBLEP;
        case AV_SAMPLE_FMT_NONE:
        default:
            //      CLog::Log(LOGERROR,
            //      "CDVDAudioCodecFFmpeg::GetDataFormat - invalid
            //      data format");
            return AE_FMT_INVALID;
    }
}

int CDVDAudioCodecFFmpeg::GetBitRate() {
    if(m_pCodecContext)
        return m_pCodecContext->bit_rate;
    return 0;
}

enum AVMatrixEncoding CDVDAudioCodecFFmpeg::GetMatrixEncoding() {
    return m_matrixEncoding;
}

enum AVAudioServiceType CDVDAudioCodecFFmpeg::GetAudioServiceType() {
    if(m_pCodecContext)
        return m_pCodecContext->audio_service_type;
    return AV_AUDIO_SERVICE_TYPE_MAIN;
}

int CDVDAudioCodecFFmpeg::GetProfile() {
    if(m_pCodecContext)
        return m_pCodecContext->profile;
    return 0;
}

static unsigned count_bits(int64_t value) {
    unsigned bits = 0;
    for(; value; ++bits)
        value &= value - 1;
    return bits;
}

void CDVDAudioCodecFFmpeg::BuildChannelMap() {
    int codec_channels = ff_get_codec_channels(m_pCodecContext);
    uint64_t codec_layout = ff_get_codec_channel_layout(m_pCodecContext);

    if(m_channels == codec_channels && m_layout == codec_layout)
        return; // nothing to do here

    m_channels = codec_channels;
    m_layout = codec_layout;

    int64_t layout;

    int bits = count_bits(codec_layout);
    if(bits == codec_channels)
        layout = codec_layout;
    else {
        layout = ff_get_default_channel_layout(codec_channels);
    }

    m_channelLayout.Reset();

    if(layout & AV_CH_FRONT_LEFT)
        m_channelLayout += AE_CH_FL;
    if(layout & AV_CH_FRONT_RIGHT)
        m_channelLayout += AE_CH_FR;
    if(layout & AV_CH_FRONT_CENTER)
        m_channelLayout += AE_CH_FC;
    if(layout & AV_CH_LOW_FREQUENCY)
        m_channelLayout += AE_CH_LFE;
    if(layout & AV_CH_BACK_LEFT)
        m_channelLayout += AE_CH_BL;
    if(layout & AV_CH_BACK_RIGHT)
        m_channelLayout += AE_CH_BR;
    if(layout & AV_CH_FRONT_LEFT_OF_CENTER)
        m_channelLayout += AE_CH_FLOC;
    if(layout & AV_CH_FRONT_RIGHT_OF_CENTER)
        m_channelLayout += AE_CH_FROC;
    if(layout & AV_CH_BACK_CENTER)
        m_channelLayout += AE_CH_BC;
    if(layout & AV_CH_SIDE_LEFT)
        m_channelLayout += AE_CH_SL;
    if(layout & AV_CH_SIDE_RIGHT)
        m_channelLayout += AE_CH_SR;
    if(layout & AV_CH_TOP_CENTER)
        m_channelLayout += AE_CH_TC;
    if(layout & AV_CH_TOP_FRONT_LEFT)
        m_channelLayout += AE_CH_TFL;
    if(layout & AV_CH_TOP_FRONT_CENTER)
        m_channelLayout += AE_CH_TFC;
    if(layout & AV_CH_TOP_FRONT_RIGHT)
        m_channelLayout += AE_CH_TFR;
    if(layout & AV_CH_TOP_BACK_LEFT)
        m_channelLayout += AE_CH_BL;
    if(layout & AV_CH_TOP_BACK_CENTER)
        m_channelLayout += AE_CH_BC;
    if(layout & AV_CH_TOP_BACK_RIGHT)
        m_channelLayout += AE_CH_BR;

    m_channels = ff_get_codec_channels(m_pCodecContext);
}

CAEChannelInfo CDVDAudioCodecFFmpeg::GetChannelMap() {
    BuildChannelMap();
    return m_channelLayout;
}
NS_KRMOVIE_END
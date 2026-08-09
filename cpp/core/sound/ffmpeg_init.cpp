#include "ffmpeg_init.h"

#include <atomic>
#include <cstring>
#include <cstdarg>

extern "C" {
#include "libavcodec/avcodec.h"
#include "libavformat/avformat.h"
#include "libavutil/log.h"
}

static bool FFInitialized = false;
static std::atomic<int> sGetBufferFailLogs{ 0 };

static void TVPFfmpegLogCallback(void *ptr, int level, const char *fmt,
                                 va_list vl) {
    // Rate-limit the noisy wmapro recovery path; a single bad packet used to
    // print this on every subsequent spin of the audio decode loop.
    if(level <= AV_LOG_ERROR && fmt &&
       std::strstr(fmt, "get_buffer") != nullptr) {
        const int n = sGetBufferFailLogs.fetch_add(1) + 1;
        if(n > 5 && (n % 500) != 0)
            return;
    }
    av_log_default_callback(ptr, level, fmt, vl);
}

void TVPInitLibAVCodec() {
    if(!FFInitialized) {
        avformat_network_init();
        av_log_set_callback(TVPFfmpegLogCallback);
        FFInitialized = true;
    }
}

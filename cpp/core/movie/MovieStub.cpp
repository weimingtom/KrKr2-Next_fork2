#include "tjsCommHead.h"
#include "../visual/impl/krmovie.h"

class IStream;
class tTJSNI_VideoOverlay;

void TVPInitLibAVCodec() {}

namespace {
void DisableVideo(iTVPVideoOverlay** out) {
    if (out) *out = nullptr;
}
}

void GetVideoOverlayObject(tTJSNI_VideoOverlay*, IStream*,
                           const tjs_char*, const tjs_char*, uint64_t,
                           iTVPVideoOverlay** out) {
    DisableVideo(out);
}

void GetVideoLayerObject(tTJSNI_VideoOverlay*, IStream*,
                         const tjs_char*, const tjs_char*, uint64_t,
                         iTVPVideoOverlay** out) {
    DisableVideo(out);
}

void GetMixingVideoOverlayObject(tTJSNI_VideoOverlay*, IStream*,
                                 const tjs_char*, const tjs_char*, uint64_t,
                                 iTVPVideoOverlay** out) {
    DisableVideo(out);
}

void GetMFVideoOverlayObject(tTJSNI_VideoOverlay*, IStream*,
                             const tjs_char*, const tjs_char*, uint64_t,
                             iTVPVideoOverlay** out) {
    DisableVideo(out);
}

bool TVPCheckIsVideoFile(const char*) {
    return false;
}

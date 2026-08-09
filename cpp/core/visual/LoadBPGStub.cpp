#include "tjsCommHead.h"
#include "GraphicsLoaderIntf.h"
#include "MsgIntf.h"

void TVPLoadBPG(void*, void*, tTVPGraphicSizeCallback,
                tTVPGraphicScanLineCallback, tTVPMetaInfoPushCallback,
                tTJSBinaryStream*, tjs_int, tTVPGraphicLoadMode) {
    TVPThrowExceptionMessage(TJS_W("BPG image support is disabled"));
}

void TVPLoadHeaderBPG(void*, tTJSBinaryStream*, iTJSDispatch2**) {
    TVPThrowExceptionMessage(TJS_W("BPG image support is disabled"));
}

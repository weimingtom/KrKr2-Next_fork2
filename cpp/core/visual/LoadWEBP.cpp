#include <webp/decode.h>
#include "tjsCommHead.h"
#include "GraphicsLoaderIntf.h"
#include "MsgIntf.h"
#include "tjsDictionary.h"
#include <cstring>
#include <memory>

void TVPLoadWEBP(void *formatdata, void *callbackdata,
                 tTVPGraphicSizeCallback sizecallback,
                 tTVPGraphicScanLineCallback scanlinecallback,
                 tTVPMetaInfoPushCallback metainfopushcallback,
                 tTJSBinaryStream *src, tjs_int keyidx,
                 tTVPGraphicLoadMode mode) {
    WebPDecoderConfig config;
    if(WebPInitDecoderConfig(&config) == 0) {
        TVPThrowExceptionMessage(TJS_W("Invalid WebP image"));
    }

    int datasize = src->GetSize();
    std::unique_ptr<uint8_t[]> data(new uint8_t[datasize]);
    src->ReadBuffer(data.get(), datasize);
    if(WebPGetFeatures(data.get(), datasize, &config.input) != VP8_STATUS_OK) {
        TVPThrowExceptionMessage(TJS_W("Invalid WebP image"));
    }

    const unsigned int width = config.input.width;
    const unsigned int height = config.input.height;
    unsigned int stride =
        sizecallback(callbackdata, width, height,
                     config.input.has_alpha ? gpfRGBA : gpfRGB);
#if 0
	WebPData webp_data = { data, datasize };
	WebPDemuxer* demux = WebPDemux(&webp_data);
	WebPChunkIterator chunk_iter;
	if (WebPDemuxGetChunk(demux, "USER", 1, &chunk_iter)) {
		chunk_iter.chunk.bytes;
		WebPDemuxReleaseChunkIterator(&chunk_iter);
	}

	WebPDemuxDelete(demux);
#endif
    if(glmNormal == mode) {
        uint8_t *scanline = (uint8_t *)scanlinecallback(callbackdata, 0);
        config.output.colorspace = MODE_RGBA;
        config.output.u.RGBA.rgba = scanline;
        config.output.u.RGBA.stride = stride;
        config.output.u.RGBA.size = height * stride;
        config.output.is_external_memory = 1;
        if(WebPDecode(data.get(), datasize, &config) != VP8_STATUS_OK) {
            TVPThrowExceptionMessage(TJS_W("Invalid WebP image(RGBA mode)"));
        }
        scanlinecallback(callbackdata, -1); // image was written
    } else if(glmGrayscale == mode) {
        // Mask loads only expose a single-line buffer via
        // scanlinecallback (size == width). Decoding a full Y plane into
        // that pointer overflows (ASan: WebPCopyPlane WRITE of size width).
        // Decode into a temporary contiguous plane, then deliver line-by-line.
        const unsigned int y_stride = width;
        const unsigned int y_size = y_stride * height;
        const unsigned int uv_stride = (width + 1u) / 2u;
        const unsigned int uv_height = (height + 1u) / 2u;
        const unsigned int uv_size = uv_stride * uv_height;

        std::unique_ptr<uint8_t[]> ybuf(new uint8_t[y_size]);
        std::unique_ptr<uint8_t[]> ubuf(new uint8_t[uv_size]);
        std::unique_ptr<uint8_t[]> vbuf(new uint8_t[uv_size]);

        config.output.colorspace = MODE_YUV;
        config.output.u.YUVA.y = ybuf.get();
        config.output.u.YUVA.u = ubuf.get();
        config.output.u.YUVA.v = vbuf.get();
        config.output.u.YUVA.a = nullptr;
        config.output.u.YUVA.y_stride = y_stride;
        config.output.u.YUVA.u_stride = uv_stride;
        config.output.u.YUVA.v_stride = uv_stride;
        config.output.u.YUVA.a_stride = 0;
        config.output.u.YUVA.y_size = y_size;
        config.output.u.YUVA.u_size = uv_size;
        config.output.u.YUVA.v_size = uv_size;
        config.output.u.YUVA.a_size = 0;
        config.output.is_external_memory = 1;

        if(WebPDecode(data.get(), datasize, &config) != VP8_STATUS_OK) {
            TVPThrowExceptionMessage(
                TJS_W("Invalid WebP image(Grayscale Mode)"));
        }

        for(unsigned int y = 0; y < height; ++y) {
            auto *dst =
                static_cast<uint8_t *>(scanlinecallback(callbackdata, (tjs_int)y));
            if(dst)
                std::memcpy(dst, ybuf.get() + y * y_stride, width);
            scanlinecallback(callbackdata, -1);
        }
    } else {
        TVPThrowExceptionMessage(
            TJS_W("WebP does not support palettized image"));
    }
}

void TVPLoadHeaderWEBP(void *formatdata, tTJSBinaryStream *src,
                       iTJSDispatch2 **dic) {
    WebPDecoderConfig config;
    if(WebPInitDecoderConfig(&config) == 0) {
        TVPThrowExceptionMessage(TJS_W("Invalid WebP image"));
    }

    int datasize = src->GetSize();
    std::unique_ptr<uint8_t[]> data(new uint8_t[datasize]);
    src->ReadBuffer(data.get(), datasize);
    if(WebPGetFeatures(data.get(), datasize, &config.input) != VP8_STATUS_OK) {
        TVPThrowExceptionMessage(TJS_W("Invalid WebP image"));
    }

    *dic = TJSCreateDictionaryObject();
    tTJSVariant val((tjs_int32)config.input.width);
    (*dic)->PropSet(TJS_MEMBERENSURE, TJS_W("width"), nullptr, &val, (*dic));
    val = tTJSVariant((tjs_int32)config.input.height);
    (*dic)->PropSet(TJS_MEMBERENSURE, TJS_W("height"), nullptr, &val, (*dic));
    val = tTJSVariant(config.input.has_alpha ? 32 : 24);
    (*dic)->PropSet(TJS_MEMBERENSURE, TJS_W("bpp"), nullptr, &val, (*dic));
}

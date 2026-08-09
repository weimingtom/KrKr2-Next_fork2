#pragma once

#include <cstdint>
#include <functional>

struct tTVPRect;

namespace KRMovie {

struct VideoFrame {
    enum Format {
        FMT_NONE = 0,
        FMT_RGBA,
        FMT_YUV420P
    };

    Format format = FMT_NONE;
    int width = 0;
    int height = 0;

    union {
        uint8_t *data[4];
        uint8_t *rgba;
        struct {
            uint8_t *y;
            uint8_t *u;
            uint8_t *v;
            uint8_t *a;
        } yuv;
    };

    double pts = 0;

    VideoFrame() {
        for (int i = 0; i < 4; ++i)
            data[i] = nullptr;
    }
};

class iTVPVideoRenderer {
public:
    virtual ~iTVPVideoRenderer() = default;

    virtual void UpdateFrame(const VideoFrame &frame) = 0;

    virtual void SetBounds(const tTVPRect &bounds) = 0;

    virtual void SetVisible(bool visible) = 0;

    virtual void SetScale(float scaleX, float scaleY) = 0;

    virtual void SetPosition(int x, int y) = 0;

    // Drop any retained frame so the overlay stops covering the game.
    virtual void ClearFrame() {}
};

using VideoFrameCallback = std::function<void(const VideoFrame &frame)>;

} // namespace KRMovie

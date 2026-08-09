#pragma once

#ifndef TVP_USE_COCOS2DX

#include "VideoRendererIntf.h"
#include "ComplexRect.h"
#include <cstdint>

#if defined(__linux__) && defined(__aarch64__)
#include <GLES3/gl3.h>
#else
#include <GL/gl.h>
#endif

namespace KRMovie {

class SDL2VideoRenderer : public iTVPVideoRenderer {
public:
    SDL2VideoRenderer();
    ~SDL2VideoRenderer() override;

    void UpdateFrame(const VideoFrame &frame) override;
    void SetBounds(const tTVPRect &bounds) override;
    void SetVisible(bool visible) override;
    void SetScale(float scaleX, float scaleY) override;
    void SetPosition(int x, int y) override;

    void Render(int windowWidth, int windowHeight);

    bool IsVisible() const { return m_visible; }
    bool HasFrame() const { return m_hasFrame; }
    void ClearFrame() override { m_hasFrame = false; }

    static SDL2VideoRenderer* GetInstance();

private:
    void InitShader();
    void InitBuffers();
    void UpdateYUVTextures(const VideoFrame &frame);

    GLuint m_yuvTextures[3] = {0, 0, 0};
    GLuint m_shaderProgram = 0;
    GLuint m_vao = 0;
    GLuint m_vbo = 0;

    int m_texWidth = 0;
    int m_texHeight = 0;
    int m_posX = 0;
    int m_posY = 0;
    float m_scaleX = 1.0f;
    float m_scaleY = 1.0f;
    bool m_visible = true;
    bool m_hasFrame = false;
    bool m_initialized = false;
};

SDL2VideoRenderer* GetVideoRenderer();

} // namespace KRMovie

#endif // !TVP_USE_COCOS2DX

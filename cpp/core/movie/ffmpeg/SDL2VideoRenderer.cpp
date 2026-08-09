#include "SDL2VideoRenderer.h"

#ifndef TVP_USE_COCOS2DX

#include <cstring>

namespace KRMovie {

static SDL2VideoRenderer* g_videoRenderer = nullptr;

SDL2VideoRenderer* GetVideoRenderer() {
    return g_videoRenderer;
}

SDL2VideoRenderer* SDL2VideoRenderer::GetInstance() {
    if (!g_videoRenderer) {
        g_videoRenderer = new SDL2VideoRenderer();
    }
    return g_videoRenderer;
}

static const char* s_yuvVertexShader = R"(#version 300 es
precision mediump float;
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aTexCoord;
out vec2 vTexCoord;
uniform vec4 uRect;
void main() {
    vec2 pos = aPos * uRect.zw + uRect.xy;
    pos = pos * 2.0 - 1.0;
    pos.y = -pos.y;
    gl_Position = vec4(pos, 0.0, 1.0);
    vTexCoord = aTexCoord;
}
)";

static const char* s_yuvFragmentShader = R"(#version 300 es
precision mediump float;
in vec2 vTexCoord;
out vec4 fragColor;
uniform sampler2D uTexY;
uniform sampler2D uTexU;
uniform sampler2D uTexV;

void main() {
    float y = texture(uTexY, vTexCoord).r;
    float u = texture(uTexU, vTexCoord).r - 0.5;
    float v = texture(uTexV, vTexCoord).r - 0.5;
    
    float r = y + 1.402 * v;
    float g = y - 0.344 * u - 0.714 * v;
    float b = y + 1.772 * u;
    
    fragColor = vec4(r, g, b, 1.0);
}
)";

static GLuint CompileShader(GLenum type, const char* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    
    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char infoLog[512];
        glGetShaderInfoLog(shader, 512, nullptr, infoLog);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

SDL2VideoRenderer::SDL2VideoRenderer() {
    g_videoRenderer = this;
}

SDL2VideoRenderer::~SDL2VideoRenderer() {
    if (m_yuvTextures[0]) glDeleteTextures(3, m_yuvTextures);
    if (m_shaderProgram) glDeleteProgram(m_shaderProgram);
    if (m_vao) glDeleteVertexArrays(1, &m_vao);
    if (m_vbo) glDeleteBuffers(1, &m_vbo);
    
    if (g_videoRenderer == this) {
        g_videoRenderer = nullptr;
    }
}

void SDL2VideoRenderer::InitShader() {
    if (m_shaderProgram) return;
    
    GLuint vs = CompileShader(GL_VERTEX_SHADER, s_yuvVertexShader);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, s_yuvFragmentShader);
    
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return;
    }
    
    m_shaderProgram = glCreateProgram();
    glAttachShader(m_shaderProgram, vs);
    glAttachShader(m_shaderProgram, fs);
    glLinkProgram(m_shaderProgram);
    
    glDeleteShader(vs);
    glDeleteShader(fs);
    
    GLint success;
    glGetProgramiv(m_shaderProgram, GL_LINK_STATUS, &success);
    if (!success) {
        glDeleteProgram(m_shaderProgram);
        m_shaderProgram = 0;
    }
}

void SDL2VideoRenderer::InitBuffers() {
    if (m_vao) return;
    
    float vertices[] = {
        0.0f, 0.0f,  0.0f, 0.0f,
        1.0f, 0.0f,  1.0f, 0.0f,
        0.0f, 1.0f,  0.0f, 1.0f,
        1.0f, 1.0f,  1.0f, 1.0f,
    };
    
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);
    
    glBindVertexArray(0);
}

void SDL2VideoRenderer::UpdateYUVTextures(const KRMovie::VideoFrame &frame) {
    if (frame.format != KRMovie::VideoFrame::FMT_YUV420P) return;
    
    bool needRealloc = (m_texWidth != frame.width || m_texHeight != frame.height);
    m_texWidth = frame.width;
    m_texHeight = frame.height;
    
    if (!m_yuvTextures[0]) {
        glGenTextures(3, m_yuvTextures);
    }
    
    auto setupTexture = [](GLuint tex, int w, int h, const uint8_t* data, bool realloc) {
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        
        if (realloc) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, data);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RED, GL_UNSIGNED_BYTE, data);
        }
    };
    
    int uvWidth = frame.width / 2;
    int uvHeight = frame.height / 2;
    
    setupTexture(m_yuvTextures[0], frame.width, frame.height, frame.yuv.y, needRealloc);
    setupTexture(m_yuvTextures[1], uvWidth, uvHeight, frame.yuv.u, needRealloc);
    setupTexture(m_yuvTextures[2], uvWidth, uvHeight, frame.yuv.v, needRealloc);
    
    glBindTexture(GL_TEXTURE_2D, 0);
    m_hasFrame = true;
}

void SDL2VideoRenderer::UpdateFrame(const KRMovie::VideoFrame &frame) {
    if (!m_initialized) {
        InitShader();
        InitBuffers();
        m_initialized = true;
    }
    UpdateYUVTextures(frame);
}

void SDL2VideoRenderer::SetBounds(const tTVPRect &bounds) {
    m_posX = bounds.left;
    m_posY = bounds.top;
    m_scaleX = (float)bounds.get_width() / m_texWidth;
    m_scaleY = (float)bounds.get_height() / m_texHeight;
}

void SDL2VideoRenderer::SetVisible(bool visible) {
    m_visible = visible;
}

void SDL2VideoRenderer::SetScale(float scaleX, float scaleY) {
    m_scaleX = scaleX;
    m_scaleY = scaleY;
}

void SDL2VideoRenderer::SetPosition(int x, int y) {
    m_posX = x;
    m_posY = y;
}

void SDL2VideoRenderer::Render(int windowWidth, int windowHeight) {
    if (!m_visible || !m_hasFrame || !m_shaderProgram || !m_vao) return;
    
    glUseProgram(m_shaderProgram);
    
    float x = (float)m_posX / windowWidth;
    float y = (float)m_posY / windowHeight;
    float w = (float)(m_texWidth * m_scaleX) / windowWidth;
    float h = (float)(m_texHeight * m_scaleY) / windowHeight;
    
    GLint rectLoc = glGetUniformLocation(m_shaderProgram, "uRect");
    glUniform4f(rectLoc, x, y, w, h);
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_yuvTextures[0]);
    glUniform1i(glGetUniformLocation(m_shaderProgram, "uTexY"), 0);
    
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_yuvTextures[1]);
    glUniform1i(glGetUniformLocation(m_shaderProgram, "uTexU"), 1);
    
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_yuvTextures[2]);
    glUniform1i(glGetUniformLocation(m_shaderProgram, "uTexV"), 2);
    
    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    
    glUseProgram(0);
}

} // namespace KRMovie

#endif // !TVP_USE_COCOS2DX

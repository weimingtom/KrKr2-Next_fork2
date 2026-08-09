// Live2D is optional on platforms where the proprietary Cubism Core binary
// is unavailable. Keep the link anchor used by engine_api so the rest of the
// runtime does not need platform-specific conditionals.
#include <GLES2/gl2.h>

struct Live2DRenderTarget {
    GLuint fbo = 0;
    GLsizei width = 0;
    GLsizei height = 0;
};

Live2DRenderTarget g_live2dRenderTarget;

extern "C" void TVPRegisterKrkrLive2DPluginAnchor() {}

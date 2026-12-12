#pragma once
// Sunny Drift v456 - real-time sun shadows.
//  * One orthographic shadow map (depth texture) follows the car: a box of +-R metres around it, seen from the sun (the same SUNL direction the
//    surfaces are lit with, so shading and shadows agree). The scene's own draw functions are re-run with the light's view-projection matrix as
//    "VP" (they only take VP / eye), colour writes off - see native-lib.cpp.
//  * The shadows are APPLIED in the post pass (post.h): every pixel's world position is rebuilt from the scene depth texture, looked up in this map,
//    and darkened (cool tint) if the sun cannot see it. So every surface (ground, roads, bridges, trees, houses, the car ...) receives shadows
//    without editing 20 shaders.
#include <GLES3/gl3.h>
#include <cmath>
#include <chrono>

namespace Shadow {

static GLuint gFbo = 0, gTex = 0; static int gSize = 0;
static float lvp[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};      // world -> light clip (column-major)

// ---- reuse of the previous shadow map (saves the whole caster pass on every 2nd frame while the car moves slowly) ----
// The map is only reused when the car, its pose and the sun have hardly changed since it was rendered (car < 0.35 m away: the car's own shadow
// cannot visibly lag), it is at most one frame old, and the last render happened a moment ago. Faster driving renders every frame as before.
static bool gHave = false; static int gAge = 0; static float gR = 0.f; static float gLc[3] = {0,0,0}, gLl[3] = {0,0,0}, gLm[16] = {0};
static std::chrono::steady_clock::time_point gLastT;
static bool canReuse(const float* L, const float* c, int size, float R, const float* mdl){
    if (!gHave || !gFbo || !gTex || gSize != size || gR != R || gAge >= 1) return false;
    if (std::chrono::duration<double>(std::chrono::steady_clock::now() - gLastT).count() > 0.05) return false;
    const float dx = c[0] - gLc[0], dy = c[1] - gLc[1], dz = c[2] - gLc[2]; if (dx*dx + dy*dy + dz*dz > 0.35f * 0.35f) return false;
    for (int i = 0; i < 3; i++) if (std::fabs(L[i] - gLl[i]) > 1e-3f) return false;
    for (int i = 0; i < 16; i++) if (std::fabs(mdl[i] - gLm[i]) > 0.01f) return false;
    gAge++; return true;
}
static void remember(const float* L, const float* c, float R, const float* mdl){
    for (int i = 0; i < 3; i++){ gLc[i] = c[i]; gLl[i] = L[i]; } for (int i = 0; i < 16; i++) gLm[i] = mdl[i];
    gR = R; gAge = 0; gHave = true; gLastT = std::chrono::steady_clock::now();
}

static bool ensure(int size){
    if (gFbo && gSize == size) return true;
    if (gFbo){ glDeleteFramebuffers(1, &gFbo); glDeleteTextures(1, &gTex); gFbo = gTex = 0; }
    gHave = false;                                                      // a new map is empty: nothing to reuse
    glGenTextures(1, &gTex); glBindTexture(GL_TEXTURE_2D, gTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, size, size, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &gFbo); glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gTex, 0);
    const GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok){ glDeleteFramebuffers(1, &gFbo); glDeleteTextures(1, &gTex); gFbo = gTex = 0; gSize = 0; return false; }
    gSize = size; return true;
}

// L = unit vector towards the sun, c = centre of the shadowed box (the car), R = half width in metres. Binds the shadow FBO ready for the casters.
static bool begin(const float* L, const float* c, int size, float R){
    if (!ensure(size)) return false;
    float up[3] = {0.f, 1.f, 0.f}; if (std::fabs(L[1]) > 0.99f){ up[1] = 0.f; up[2] = 1.f; }
    float x[3] = {up[1]*L[2] - up[2]*L[1], up[2]*L[0] - up[0]*L[2], up[0]*L[1] - up[1]*L[0]};
    const float xl = std::sqrt(x[0]*x[0] + x[1]*x[1] + x[2]*x[2]); for (int i = 0; i < 3; i++) x[i] /= xl;
    const float y[3] = {L[1]*x[2] - L[2]*x[1], L[2]*x[0] - L[0]*x[2], L[0]*x[1] - L[1]*x[0]};
    // snap the box centre to whole shadow texels in light space: the shadows do not shimmer while the car moves
    const float ts = 2.f * R / (float)size;
    float cx = x[0]*c[0] + x[1]*c[1] + x[2]*c[2], cy = y[0]*c[0] + y[1]*c[1] + y[2]*c[2];
    const float sx = std::floor(cx / ts) * ts - cx, sy = std::floor(cy / ts) * ts - cy;
    float ctr[3]; for (int i = 0; i < 3; i++) ctr[i] = c[i] + x[i] * sx + y[i] * sy;
    const float DZ = 200.f, N = 1.f, F = 400.f;                          // light sits 200 m towards the sun; depth range 1 .. 400 m (finer depth steps = less acne)
    const float e[3] = {ctr[0] + L[0]*DZ, ctr[1] + L[1]*DZ, ctr[2] + L[2]*DZ};
    float V[16] = {x[0], y[0], L[0], 0.f,  x[1], y[1], L[1], 0.f,  x[2], y[2], L[2], 0.f,
                   -(x[0]*e[0] + x[1]*e[1] + x[2]*e[2]), -(y[0]*e[0] + y[1]*e[1] + y[2]*e[2]), -(L[0]*e[0] + L[1]*e[1] + L[2]*e[2]), 1.f};
    float O[16] = {1.f / R, 0, 0, 0,  0, 1.f / R, 0, 0,  0, 0, -2.f / (F - N), 0,  0, 0, -(F + N) / (F - N), 1.f};
    for (int col = 0; col < 4; col++) for (int r = 0; r < 4; r++){ float s = 0.f; for (int k = 0; k < 4; k++) s += O[k*4 + r] * V[col*4 + k]; lvp[col*4 + r] = s; }
    glBindFramebuffer(GL_FRAMEBUFFER, gFbo); glViewport(0, 0, gSize, gSize);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glClearDepthf(1.f); glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.f, 4.f);
    return true;
}
// back to the scene buffer (fbo, w, h) with the state the scene expects
static void end(GLuint fbo, int w, int h){
    glDisable(GL_POLYGON_OFFSET_FILL); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(0, 0, w, h);
    glDisable(GL_BLEND); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
}

}   // namespace Shadow

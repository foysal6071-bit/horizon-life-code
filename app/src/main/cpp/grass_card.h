// Sunny Drift - GRASS CARD TEXTURE: one 256 x 256 RGBA tuft of curved, pointed grass blades (root dark -> tip fresh green, a few golden dry stalks), painted once on the CPU.
// The lawn tufts (grass_render.h) and the tall meadow grass (meadow_render.h) are now two crossed CARDS per tuft that carry this texture (alpha test), no blade geometry.
// v = 0 is the root, v = 1 the top of the tallest blade. Transparent texels carry a green colour so mip-mapping leaves no dark fringe.
#pragma once
#include <GLES3/gl3.h>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>

namespace GrassCard {

static GLuint tex = 0;

static void make(){
    if (tex) return;
    const int W = 256; std::vector<float> px((size_t)W * W * 4, 0.f); uint32_t sd = 777123u;
    auto rn = [&]{ sd = sd * 1664525u + 1013904223u; return (float)(sd >> 8) / 16777216.f; };
    const int NB = 22;
    for (int i = 0; i < NB; i++){
        const float k = (float)i / (NB - 1), x0 = 128.f + (rn() - 0.5f) * 150.f * (0.55f + 0.45f * rn()), H = 105.f + 145.f * rn() * (0.55f + 0.45f * (1.f - std::fabs(x0 - 128.f) / 90.f));
        const float w0 = 5.5f + 4.5f * rn(), lean = (rn() - 0.5f) * 90.f + (x0 - 128.f) * 0.35f, tone = 0.80f + 0.40f * rn(), shade = 0.72f + 0.28f * k;
        const bool dry = rn() < 0.12f;
        for (int y = 0; y < (int)std::min(H, 253.f); y++){
            const float t = (y + 0.5f) / H, cx = x0 + lean * t * t, wd = w0 * (1.f - t) * (1.f - 0.30f * t); if (wd < 0.25f) break;
            for (int x = (int)std::floor(cx - wd - 1.f); x <= (int)std::ceil(cx + wd + 1.f); x++){
                if (x < 0 || x >= W) continue;
                const float dx = x + 0.5f - cx, cov = std::min(1.f, std::max(0.f, wd - std::fabs(dx) + 0.5f)); if (cov <= 0.f) continue;
                const float tt = std::pow(t, 0.9f), rib = 1.f - 0.20f * (1.f - std::min(1.f, std::fabs(dx) / wd));
                float c[3] = {(0.07f + 0.29f * tt) * tone, (0.17f + 0.47f * tt) * tone, (0.04f + 0.09f * tt) * tone};
                if (dry){ c[0] = 0.80f * (0.55f + 0.5f * t); c[1] = 0.66f * (0.55f + 0.5f * t); c[2] = 0.20f * (0.55f + 0.5f * t); }
                for (int q = 0; q < 3; q++) c[q] *= shade * rib;
                float* d = &px[((size_t)y * W + x) * 4]; const float ao = cov + d[3] * (1.f - cov); if (ao < 1e-5f) continue;
                for (int q = 0; q < 3; q++) d[q] = (c[q] * cov + d[q] * d[3] * (1.f - cov)) / ao; d[3] = ao;
            }
        }
    }
    std::vector<uint8_t> out((size_t)W * W * 4);
    for (size_t i = 0; i < (size_t)W * W; i++){ const float a = px[i*4+3]; const bool on = a > 0.01f;
        out[i*4] = (uint8_t)(std::min(1.f, on ? px[i*4] : 0.18f) * 255.f); out[i*4+1] = (uint8_t)(std::min(1.f, on ? px[i*4+1] : 0.36f) * 255.f);
        out[i*4+2] = (uint8_t)(std::min(1.f, on ? px[i*4+2] : 0.07f) * 255.f); out[i*4+3] = (uint8_t)(std::min(1.f, a) * 255.f); }
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, W, 0, GL_RGBA, GL_UNSIGNED_BYTE, out.data()); glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}
static void bind(GLint loc){ if (loc < 0) return; glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); glUniform1i(loc, 0); }

}   // namespace GrassCard

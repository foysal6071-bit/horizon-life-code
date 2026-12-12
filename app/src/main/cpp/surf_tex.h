// Tileable surface textures (wood, stone, roof, asphalt, straw, soil), generated once on the CPU: 6 x 256x256 grey layers, mipmapped.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
namespace SurfTex {
const int S = 256, LAYERS = 6;
static float hash(int x, int y, int s){ uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return (float)((h ^ (h >> 16)) & 0xffffffu) / 16777216.f; }
static float noise(float u, float v, int px, int py, int s){              // periodic value noise, u, v in 0..1
    const float x = u * px, y = v * py; const int ix = (int)x, iy = (int)y; float fx = x - ix, fy = y - iy; fx = fx*fx*(3 - 2*fx); fy = fy*fy*(3 - 2*fy);
    const float a = hash(ix % px, iy % py, s), b = hash((ix+1) % px, iy % py, s), c = hash(ix % px, (iy+1) % py, s), d = hash((ix+1) % px, (iy+1) % py, s);
    return a + (b - a)*fx + (c - a)*fy + (a - b - c + d)*fx*fy;
}
static float cells(float u, float v, int p, float& id){                    // periodic Worley: returns the joint width (F2 - F1)
    const float x = u * p, y = v * p; const int ix = (int)x, iy = (int)y; float f1 = 9, f2 = 9;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){
        const int cx = ix + i, cy = iy + j, wx = (cx + p) % p, wy = (cy + p) % p; const float dx = cx + hash(wx, wy, 7) - x, dy = cy + hash(wx, wy, 8) - y, d = std::sqrt(dx*dx + dy*dy);
        if (d < f1){ f2 = f1; f1 = d; id = hash(wx, wy, 9); } else if (d < f2) f2 = d;
    }
    return f2 - f1;
}
static std::vector<uint8_t> make(){                                        // mean about 0.5 (the shader multiplies by 2)
    std::vector<uint8_t> out((size_t)S * S * LAYERS);
    for (int l = 0; l < LAYERS; l++) for (int y = 0; y < S; y++) for (int x = 0; x < S; x++){
        const float u = (x + .5f) / S, v = (y + .5f) / S, fine = noise(u, v, 128, 128, 3) - .5f; float g = .5f, id = 0;
        if (l == 0){ g = .5f + (noise(u, v, 4, 64, 1) - .5f) * .35f + (noise(u, v, 8, 128, 2) - .5f) * .2f + fine * .1f; if (std::fmod(v * 6.f, 1.f) < .05f) g *= .5f; }
        else if (l == 1){ const float e = cells(u, v, 6, id); g = .36f + .26f * id + (noise(u, v, 24, 24, 4) - .5f) * .25f + fine * .2f; if (e < .09f) g *= .55f; }
        else if (l == 2){ const float r = std::fmod(v * 8.f, 1.f); g = .42f + .16f * r + (hash((int)(u * 10 + ((int)(v * 8) % 2) * .5f) % 10, (int)(v * 8), 5) - .5f) * .22f + fine * .18f; if (r < .1f) g *= .6f; }
        else if (l == 3){ const float st = hash(x / 2, y / 2, 11); g = .5f + fine * .35f + (noise(u, v, 6, 6, 5) - .5f) * .16f + (st > .93f ? .2f : st < .07f ? -.17f : 0.f); }
        else if (l == 4){ g = .5f + (noise(u + v * .25f - std::floor(u + v * .25f), v, 96, 6, 6) - .5f) * .6f + (noise(u, v, 8, 80, 12) - .5f) * .35f; }
        else { const float e = cells(u, v, 14, id); g = .38f + .22f * id + std::min(e, .4f) * .25f + fine * .3f; }
        out[((size_t)l * S + y) * S + x] = (uint8_t)(std::max(0.f, std::min(1.f, g)) * 255.f);
    }
    return out;
}
} // namespace SurfTex

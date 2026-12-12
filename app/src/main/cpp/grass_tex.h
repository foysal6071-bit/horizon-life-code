#pragma once
// Sunny Drift - the HTML "makeGrassTexture()" (256 px tile: pale base, soft patches, 5200 blades, specks) painted on the CPU.
// The ground / hills multiply their vertex colour by it (HTML: MeshLambertMaterial map x vertexColors, repeat 500 over 2000 m = one tile per 4 m).
#include "bridge.h"
#include <vector>
#include <cstdint>
namespace Bridge {
static void hsl2rgb(double h, double s, double l, double& r, double& g, double& b){      // h in degrees, s / l 0..1 -> 0..255
    auto f = [&](double n){ const double k = std::fmod(n + h / 30.0, 12.0), a = s * std::min(l, 1 - l); return 255.0 * (l - a * std::max(-1.0, std::min(std::min(k - 3, 9 - k), 1.0))); };
    r = f(0); g = f(8); b = f(4);
}
static void strokeLine(Img& im, double x0, double y0, double x1, double y1, double w, double r, double g, double b, double a){   // anti-aliased thick segment, wraps around the tile
    const double dx = x1 - x0, dy = y1 - y0, L2 = std::max(dx*dx + dy*dy, 1e-9), hw = w / 2 + 0.5;
    for (int yy = (int)std::floor(std::min(y0, y1) - hw); yy <= (int)std::ceil(std::max(y0, y1) + hw); yy++)
        for (int xx = (int)std::floor(std::min(x0, x1) - hw); xx <= (int)std::ceil(std::max(x0, x1) + hw); xx++){
            const double px = xx + .5, py = yy + .5, t = std::min(1.0, std::max(0.0, ((px - x0)*dx + (py - y0)*dy) / L2));
            const double d = std::hypot(px - (x0 + dx*t), py - (y0 + dy*t)), cov = std::min(1.0, std::max(0.0, w / 2 + 0.5 - d));
            if (cov > 0) blendPx(im, xx, yy, r, g, b, a * cov);
        }
}
static Img makeGrassTex(){
    // dense short lawn like a close-up photo: dark soil-shadow under-layer, then thousands of FINE tapered blades (dark root -> lime tip), standing up
    // with a slight lean, in many fresh green shades, plus soft swaths of flattened / lit grass. 512 px tile (the shader samples it at 4 m, ~0.9 m and ~0.2 m
    // per tile, so the same tile reads as long swaths far away and as individual small blades close up).
    const int W = 512; Img im(W, W);
    fillRect(im, 0, 0, W, W, 0x55, 0x52, 0x2f, 1);                               // v507: earthy humus under the sward (matches the soil tile), not flat green
    for (int i = 0; i < 9000; i++){ const double t = 0.7 + 0.6 * rnd01(); disc(im, rnd01() * W, rnd01() * W, 0.8 + rnd01() * 2.4, 104 * t, 82 * t, 54 * t, 0.65); }
    for (int i = 0; i < 90; i++){                                                // large soft swaths (flattened / lit grass)
        const bool dark = rnd01() < 0.5; const double a = 0.07 + rnd01() * 0.09, x = rnd01() * W, y = rnd01() * W, r = 22 + rnd01() * 60;
        disc(im, x, y, r, dark ? 55 : 225, dark ? 100 : 245, dark ? 28 : 120, a);
    }
    // v312 bare earth showing through the sward: small clusters of brown soil crumbs, pebbles and tiny stones (the grass then grows over / around them)
    for (int i = 0; i < 70; i++){
        const double cx = rnd01() * W, cy = rnd01() * W, R = 6 + rnd01() * 16;
        for (int k = 0; k < 26; k++){
            const double a2 = rnd01() * 6.2832, d = std::sqrt(rnd01()) * R, tone = 0.75 + 0.5 * rnd01();
            disc(im, cx + std::cos(a2) * d, cy + std::sin(a2) * d, 1.6 + rnd01() * 3.4, 92 * tone, 68 * tone, 44 * tone, 0.55);
        }
    }
    for (int i = 0; i < 260; i++){                                               // pebbles with a lit top and a dark underside
        const double x = rnd01() * W, y = rnd01() * W, r = 0.9 + rnd01() * 1.7, t = 0.8 + 0.4 * rnd01();
        disc(im, x + 0.5, y + 0.6, r, 48, 40, 32, 0.55);
        disc(im, x, y, r, 150 * t, 142 * t, 128 * t, 0.85);
        disc(im, x - r * 0.25, y - r * 0.3, r * 0.45, 200 * t, 194 * t, 180 * t, 0.5);
    }
    for (int i = 0; i < 40; i++){                                                // damp, dark patches (moss / shade)
        disc(im, rnd01() * W, rnd01() * W, 10 + rnd01() * 26, 40, 62, 26, 0.07 + rnd01() * 0.06);
    }
    // a blade = 3 tapered segments, colour from dark at the root to bright at the tip
    auto blade = [&](double x, double y, double h, double lean, double w, double hue, double sat, double l0, double l1, double al){
        double px = x, py = y;
        for (int k = 0; k < 3; k++){
            const double t0 = k / 3.0, t1 = (k + 1) / 3.0, t = (t0 + t1) / 2;
            const double nx = x + lean * t1 * t1, ny = y - h * t1;                  // curved: the tip leans over a little more
            double r, g, b; hsl2rgb(hue, sat, l0 + (l1 - l0) * t, r, g, b);
            strokeLine(im, px, py, nx, ny, std::max(0.55, w * (1.0 - 0.75 * t)), r, g, b, al);
            px = nx; py = ny;
        }
    };
    for (int i = 0; i < 16000; i++){                                             // shadowed under-layer
        const double h = 7 + rnd01() * 14;
        blade(rnd01() * W, rnd01() * W, h, (rnd01() - 0.5) * 6, 1.5 + rnd01() * 0.8, 90 + rnd01() * 22, (40 + rnd01() * 22) / 100, 0.22, 0.38, 0.85);
    }
    for (int i = 0; i < 900; i++){                                               // v507: grass tufts: soft root shadow, then blades fanning out of one root
        const double cx = rnd01() * W, cy = rnd01() * W, R = 3.0 + rnd01() * 5.0, hue = 70 + rnd01() * 32, lt = rnd01() * 0.10;
        disc(im, cx + 2.0, cy + 2.5, R * 1.25, 22, 22, 10, 0.55);
        for (int k = 0; k < 16; k++){ const double ox = (rnd01() - 0.5) * R; blade(cx + ox, cy + (rnd01() - 0.5) * R * 0.6, 9 + rnd01() * 16, ox * 2.2 + (rnd01() - 0.5) * 5, 1.2 + rnd01() * 0.8, hue + (rnd01() - 0.5) * 12, 0.44 + rnd01() * 0.18, 0.24 + lt, 0.50 + lt, 0.90); }
    }
    for (int i = 0; i < 30000; i++){                                             // main blades: thin, upright, fresh green -> lime
        const double h = 9 + rnd01() * 18;
        blade(rnd01() * W, rnd01() * W, h, (rnd01() - 0.5) * 8, 1.1 + rnd01() * 0.7, 68 + rnd01() * 38, (42 + rnd01() * 26) / 100, 0.28 + rnd01() * 0.08, 0.46 + rnd01() * 0.16, 0.55 + rnd01() * 0.40);
    }
    for (int i = 0; i < 2600; i++){                                              // v312 dead thatch: flattened brown straw and a few twigs lying on the ground between the blades
        const double x = rnd01() * W, y = rnd01() * W, an = rnd01() * 6.2832, L = 5 + rnd01() * 12, tw = rnd01() < 0.015;
        const double t = 0.8 + 0.4 * rnd01();
        strokeLine(im, x, y, x + std::cos(an) * L * (tw ? 1.8 : 1.0), y + std::sin(an) * L * (tw ? 1.8 : 1.0), tw ? 1.5 : 0.8, (tw ? 78 : 138) * t, (tw ? 60 : 112) * t, (tw ? 42 : 62) * t, tw ? 0.75 : 0.5);
    }
    for (int i = 0; i < 70; i++){                                                // dry / sun-bleached patches (olive-yellow, soft)
        disc(im, rnd01() * W, rnd01() * W, 14 + rnd01() * 40, 150, 138, 62, 0.05 + rnd01() * 0.06);
    }
    for (int i = 0; i < 4200; i++){                                              // dry straw-coloured blades mixed in
        const double h = 8 + rnd01() * 14;
        blade(rnd01() * W, rnd01() * W, h, (rnd01() - 0.5) * 9, 0.9 + rnd01() * 0.5, 46 + rnd01() * 16, (30 + rnd01() * 20) / 100, 0.30, 0.52 + rnd01() * 0.10, 0.55);
    }
    for (int i = 0; i < 260; i++){                                               // clover leaves: tiny dark-green 3-lobes on the soil
        const double x = rnd01() * W, y = rnd01() * W, r = 1.6 + rnd01() * 1.3;
        for (int k = 0; k < 3; k++){ const double a = k * 2.0944 + rnd01(); disc(im, x + std::cos(a) * r, y + std::sin(a) * r, r * 0.9, 52, 104, 36, 0.55); }
    }
    for (int i = 0; i < 70; i++){                                                // a few tiny daisies / buttercups
        const double x = rnd01() * W, y = rnd01() * W; const bool y2 = rnd01() < 0.35;
        (void)x; (void)y; (void)y2;   // NO FLOWERS: daisies / buttercups removed from the grass texture
    }
    for (int i = 0; i < 600; i++){                                              // sun-glints on a few blade tips
        const double x = rnd01() * W, y = rnd01() * W; fillRect(im, x, y, 1, 1 + rnd01() * 2, 215, 238, 120, 0.22);
    }
    {   // v507: keep the field's average colour where the game's lighting expects it (TARGET = mean of the v506 tile)
        const double TARGET[3] = {113.81, 149.52, 49.94}; double s[3] = {0, 0, 0};
        for (size_t k = 0; k < (size_t)W * W; k++) for (int c = 0; c < 3; c++) s[c] += im.px[k * 4 + c];
        for (size_t k = 0; k < (size_t)W * W; k++) for (int c = 0; c < 3; c++) im.px[k * 4 + c] = (uint8_t)std::min(255.0, im.px[k * 4 + c] * TARGET[c] * W * W / std::max(1.0, s[c]));
    }
    return im;
}

// ---- v505 realistic SOIL tile (512 px, tileable): mottled earth, crumbs, clods with lit tops / dark undersides, pebbles, sand grit, dry cracks, roots / straw.
// RGB = soil albedo variation (mean luminance 0.5, the shader doubles it), A = height (for the bump) ----
static inline double sHash(int x, int y, int n, uint32_t seed){
    x = ((x % n) + n) % n; y = ((y % n) + n) % n;
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + seed * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h & 0xFFFFFF) / 16777215.0;
}
static double soilVN(double u, double v, int n, uint32_t seed){                   // tileable value noise, n cells per tile
    const double fx = u * n, fy = v * n; const int ix = (int)std::floor(fx), iy = (int)std::floor(fy);
    double tx = fx - ix, ty = fy - iy; tx = tx*tx*(3 - 2*tx); ty = ty*ty*(3 - 2*ty);
    const double a = sHash(ix, iy, n, seed), b = sHash(ix + 1, iy, n, seed), c = sHash(ix, iy + 1, n, seed), d = sHash(ix + 1, iy + 1, n, seed);
    return (a + (b - a) * tx) * (1 - ty) + (c + (d - c) * tx) * ty;
}
static Img makeSoilTex(){
    const int W = 512; Img im(W, W);
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++){                      // broad damp / dry mottling + fine grain, warm <-> cool tint
        const double u = (x + 0.5) / W, v = (y + 0.5) / W;
        const double m = 0.5 * soilVN(u, v, 4, 1) + 0.3 * soilVN(u, v, 9, 2) + 0.2 * soilVN(u, v, 23, 3);
        const double gr = 0.6 * soilVN(u, v, 96, 4) + 0.4 * soilVN(u, v, 200, 5), t = soilVN(u, v, 6, 7);
        const double k = 0.66 + 0.60 * m + 0.34 * (gr - 0.5);
        uint8_t* p = &im.px[((size_t)y * W + x) * 4];
        p[0] = (uint8_t)std::min(255.0, 150 * k * (0.92 + 0.16 * t)); p[1] = (uint8_t)std::min(255.0, 121 * k); p[2] = (uint8_t)std::min(255.0, 92 * k * (1.10 - 0.20 * t)); p[3] = 255;
    }
    for (int i = 0; i < 30; i++) disc(im, rnd01() * W, rnd01() * W, 14 + rnd01() * 36, 58, 42, 30, 0.05 + rnd01() * 0.05);   // damp dark patches
    for (int i = 0; i < 1100; i++){                                               // clods / crumbs: shadow under, body, lit top-left
        const double x = rnd01() * W, y = rnd01() * W, q = rnd01(), R = 1.8 + q * q * 7.5, tone = 0.72 + 0.50 * rnd01();
        disc(im, x + R * 0.22, y + R * 0.30, R * 1.05, 52, 38, 28, 0.45);
        disc(im, x, y, R, 148 * tone, 118 * tone, 90 * tone, 0.90);
        disc(im, x + R * 0.15, y + R * 0.20, R * 0.40, 104 * tone, 82 * tone, 60 * tone, 0.30);
        disc(im, x - R * 0.28, y - R * 0.30, R * 0.55, 190 * tone, 156 * tone, 122 * tone, 0.45);
    }
    for (int i = 0; i < 26000; i++){                                              // crumb grain
        const double x = rnd01() * W, y = rnd01() * W;
        if (rnd01() < 0.5) fillRect(im, x, y, 1, 1, 66, 50, 36, 0.60); else fillRect(im, x, y, 1, 1, 205, 178, 140, 0.45);
    }
    for (int i = 0; i < 160; i++){                                                // pebbles (grey / ochre / dark)
        const double x = rnd01() * W, y = rnd01() * W, q = rnd01(), r = 1.5 + q * q * 3.4, t = 0.85 + 0.30 * rnd01(); const int kind = (int)(rnd01() * 3);
        const double br = kind == 0 ? 132 : (kind == 1 ? 164 : 84), bg = kind == 0 ? 128 : (kind == 1 ? 134 : 78), bb = kind == 0 ? 120 : (kind == 1 ? 92 : 72);
        disc(im, x + r * 0.35, y + r * 0.45, r * 1.05, 40, 32, 26, 0.55);
        disc(im, x, y, r, br * t, bg * t, bb * t, 0.95);
        disc(im, x - r * 0.28, y - r * 0.32, r * 0.48, std::min(255.0, br * t * 1.45), std::min(255.0, bg * t * 1.45), std::min(255.0, bb * t * 1.45), 0.55);
    }
    for (int i = 0; i < 900; i++) fillRect(im, rnd01() * W, rnd01() * W, 1, 1, 228, 218, 196, 0.80);   // quartz / sand specks
    auto crack = [&](double x, double y, double an, int steps, double w, auto&& self, int depth) -> void {
        for (int s = 0; s < steps; s++){
            an += (rnd01() - 0.5) * 1.0; const double nx = x + std::cos(an) * 3.2, ny = y + std::sin(an) * 3.2;
            strokeLine(im, x, y, nx, ny, w, 34, 25, 17, 0.78);
            strokeLine(im, x + 0.9, y + 1.1, nx + 0.9, ny + 1.1, w * 0.7, 190, 160, 125, 0.12);                 // faint lit lip on one side
            x = nx; y = ny;
            if (depth < 2 && rnd01() < 0.07) self(x, y, an + (rnd01() < 0.5 ? 1.0 : -1.0) * (0.7 + rnd01() * 0.7), steps / 2, w * 0.75, self, depth + 1);
        }
    };
    for (int i = 0; i < 70; i++) crack(rnd01() * W, rnd01() * W, rnd01() * 6.2832, 12 + (int)(rnd01() * 24), 0.9 + rnd01() * 0.9, crack, 0);
    for (int i = 0; i < 280; i++){                                                // dead straw / rootlets lying on the earth
        const double x = rnd01() * W, y = rnd01() * W, an = rnd01() * 6.2832, L = 6 + rnd01() * 16, t = 0.8 + 0.4 * rnd01();
        strokeLine(im, x, y, x + std::cos(an) * L, y + std::sin(an) * L, 0.8, 176 * t, 150 * t, 100 * t, 0.55);
    }
    for (int i = 0; i < 80; i++){                                                 // dark curved roots
        const double x = rnd01() * W, y = rnd01() * W, an = rnd01() * 6.2832, L = 8 + rnd01() * 18, bend = (rnd01() - 0.5) * 1.4;
        strokeLine(im, x, y, x + std::cos(an) * L * 0.5, y + std::sin(an) * L * 0.5, 1.0, 58, 42, 28, 0.65);
        strokeLine(im, x + std::cos(an) * L * 0.5, y + std::sin(an) * L * 0.5, x + std::cos(an + bend) * L, y + std::sin(an + bend) * L, 0.8, 58, 42, 28, 0.60);
    }
    // normalise: mean luminance -> 0.5 (the shader doubles it), height = lightly blurred luminance in alpha
    std::vector<float> L((size_t)W * W); double sum = 0;
    for (size_t k = 0; k < (size_t)W * W; k++){ const uint8_t* p = &im.px[k * 4]; L[k] = 0.299f * p[0] + 0.587f * p[1] + 0.114f * p[2]; sum += L[k]; }
    const double sc = 128.0 / std::max(1.0, sum / ((double)W * W));
    for (size_t k = 0; k < (size_t)W * W; k++){ uint8_t* p = &im.px[k * 4]; for (int c = 0; c < 3; c++) p[c] = (uint8_t)std::min(255.0, p[c] * sc); }
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++){
        double a = 0; for (int dy = -1; dy <= 1; dy++) for (int dx = -1; dx <= 1; dx++) a += L[(size_t)((y + dy + W) % W) * W + ((x + dx + W) % W)];
        im.px[((size_t)y * W + x) * 4 + 3] = (uint8_t)std::min(255.0, a / 9.0 * sc);
    }
    return im;
}
}

#pragma once
// Satellite-style map picture, painted from the REAL game world (ground heights, water, trees, snow / rock).
// Read-only: call after the world is built. Row = z, column = x; ARGB. Light comes from the top-left of the north-up map (+x, +z).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace MapSat {
static inline float cl(float v){ return v < 0 ? 0 : (v > 1 ? 1 : v); }
static inline float ss(float a, float b, float x){ const float t = cl((x - a) / (b - a)); return t * t * (3 - 2 * t); }
struct C { float r, g, b; };
static inline C mix(C a, C b, float t){ t = cl(t); return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static inline float hsh(int x, int y){ uint32_t n = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; n = (n ^ (n >> 13)) * 1274126177u; return (float)((n ^ (n >> 16)) & 0xFFFFFF) / 16777215.f; }
static float noise(float x, float y){
    const int ix = (int)std::floor(x), iy = (int)std::floor(y); float u = x - ix, v = y - iy; u = u*u*(3 - 2*u); v = v*v*(3 - 2*v);
    const float a = hsh(ix, iy) + (hsh(ix+1, iy) - hsh(ix, iy)) * u, b = hsh(ix, iy+1) + (hsh(ix+1, iy+1) - hsh(ix, iy+1)) * u; return a + (b - a) * v;
}
static float fbm(float x, float y, int n){ float s = 0, a = 0.5f, t = 0; for (int i = 0; i < n; i++){ s += a * noise(x, y); t += a; x = x * 2.03f + 17.1f; y = y * 2.03f - 9.7f; a *= 0.55f; } return s / t; }
// coast of the main island west of the new shore (same curve the old map drew)
static float islandInset(float x, float z){
    const double t = std::atan2(z / 0.94, (double)x);
    double rr = 2050 + 170*std::sin(2*t+0.7) + 130*std::sin(3*t+2.1) + 90*std::sin(5*t+4.0) + 60*std::sin(8*t+1.3) + 40*std::sin(13*t+5.1) + 25*std::sin(21*t+0.4);
    return (float)(rr - std::hypot((double)x, z / 0.94));
}
struct Dot { float x, z, r; };

static void paint(int W, int H, double x0, double z0, double x1, double z1, const std::vector<Dot>& trees, std::vector<uint32_t>& out){
    const float px = (float)((x1 - x0) / W), pz = (float)((z1 - z0) / H);
    std::vector<float> hg((size_t)W * H), land((size_t)W * H);        // height; metres inside the coast (< 0 = sea)
    float top = 1.f;
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++){
        const double x = x0 + (i + 0.5) * px, z = z0 + (j + 0.5) * pz; const size_t k = (size_t)j * W + i;
        double h, in;
        if (x > 2880.0){ h = Terrain::glApronH(x, z); in = h > Terrain::SEA_Y ? 4.0 + (h - Terrain::SEA_Y) * 14.0 : (h - Terrain::SEA_Y) * 25.0; }
        else { h = Terrain::renderH(x, z); in = std::min((double)islandInset((float)x, (float)z), -Terrain::seaD(x, z));
               if (x > 1000 && std::fabs(z) < 110) in = std::min(in, -Terrain::seaD(x, z)); }
        in += (fbm((float)x / 55.f, (float)z / 55.f, 3) - 0.5f) * 36.f;
        hg[k] = (float)h; land[k] = (float)in; if (in > 0) top = std::max(top, (float)h);
    }
    {   // sea: replace the value by the true distance to the nearest land (two-pass chamfer), so the shallows have no seams
        std::vector<float> d((size_t)W * H); for (size_t k = 0; k < d.size(); k++) d[k] = land[k] > 0 ? 0.f : 1e6f;
        for (int pass = 0; pass < 2; pass++) for (int n = 0; n < W * H; n++){
            const int k = pass ? W * H - 1 - n : n, i = k % W, j = k / W, o = pass ? 1 : -1;
            auto rel = [&](int a, int b, float c){ if (a >= 0 && b >= 0 && a < W && b < H) d[k] = std::min(d[k], d[(size_t)b * W + a] + c); };
            rel(i + o, j, px); rel(i, j + o, pz); rel(i + o, j + o, std::hypot(px, pz)); rel(i - o, j + o, std::hypot(px, pz));
        }
        for (size_t k = 0; k < d.size(); k++) if (land[k] <= 0) land[k] = -std::max(0.1f, d[k]);
    }
    std::vector<float> forest((size_t)W * H, 0.f);                   // forest density from the real trees (soft discs)
    for (const Dot& t : trees){
        const float R = std::max(11.f, t.r * 3.f); const int a = (int)((t.x - R - x0) / px), b = (int)((t.x + R - x0) / px), c = (int)((t.z - R - z0) / pz), d = (int)((t.z + R - z0) / pz);
        for (int j = std::max(0, c); j <= std::min(H - 1, d); j++) for (int i = std::max(0, a); i <= std::min(W - 1, b); i++){
            const float dx = (float)(x0 + (i + 0.5) * px) - t.x, dz = (float)(z0 + (j + 0.5) * pz) - t.z, q = 1 - (dx*dx + dz*dz) / (R*R); if (q > 0) forest[(size_t)j * W + i] += q * 0.55f; }
    }
    out.assign((size_t)W * H, 0xFF000000u);
    auto at = [&](int i, int j){ return hg[(size_t)std::max(0, std::min(H - 1, j)) * W + std::max(0, std::min(W - 1, i))]; };
    const float L = 0.7071f;
    for (int j = 0; j < H; j++) for (int i = 0; i < W; i++){
        const size_t k = (size_t)j * W + i; const float x = (float)(x0 + (i + 0.5) * px), z = (float)(z0 + (j + 0.5) * pz), h = hg[k], in = land[k];
        const float fine = fbm(x / 9.f, z / 9.f, 3), mid = fbm(x / 70.f + 31.f, z / 70.f, 4), big = fbm(x / 420.f, z / 420.f + 7.f, 4);
        C c;
        if (in <= 0){                                                    // sea: turquoise shallows -> deep blue
            c = mix({78, 124, 118}, {34, 78, 92}, ss(0, 90, -in)); c = mix(c, {18, 44, 62}, ss(80, 520, -in));
            const float w = 0.96f + 0.08f * mid; c = {c.r * w, c.g * w, c.b * w};
            c = mix(c, {196, 208, 192}, ss(-9, 0, in) * fine);           // surf
        } else {
            const int sx = std::max(1, (int)std::lround(6.f / px)), sz = std::max(1, (int)std::lround(6.f / pz));
            const float gx = (at(i + sx, j) - at(i - sx, j)) / (2 * sx * px), gz = (at(i, j + sz) - at(i, j - sz)) / (2 * sz * pz), slope = std::sqrt(gx*gx + gz*gz);
            c = mix({72, 82, 48}, {112, 112, 70}, ss(0.34f, 0.62f, mid));
            c = mix(c, {146, 130, 92}, ss(0.52f, 0.72f, big + (mid - 0.5f) * 0.5f));             // dry grass / earth
            c = mix(c, {52, 68, 36}, ss(0.54f, 0.36f, big));                                     // damp dark green
            c = mix(c, {176, 160, 122}, ss(0.68f, 0.82f, fbm(x / 33.f - 5.f, z / 33.f, 4)) * 0.6f);   // bare patches
            // wild woodland on the slopes + the real trees
            float wood = ss(0.50f, 0.64f, fbm(x / 190.f + 3.f, z / 190.f + 11.f, 5)) * ss(0.04f, 0.22f, slope) * ss(210, 120, h);
            wood = std::max(wood, cl(forest[k] * (0.55f + 0.9f * mid)));
            if (wood > 0.01f){
                const float cr = fbm(x / 6.5f, z / 6.5f, 2);                                      // crown clumps
                const C tr = mix({22, 36, 20}, {66, 86, 42}, ss(0.32f, 0.72f, cr));
                c = mix(c, tr, wood * ss(0.22f, 0.55f, cr + wood * 0.35f));
            }
            const float rock = ss(0.55f, 0.95f, slope + (fine - 0.5f) * 0.35f) + ss(150, 240, h) * 0.7f;
            c = mix(c, mix({96, 86, 68}, {142, 132, 108}, fbm(x / 21.f, z / 8.f, 3)), rock);
            const float scrub = ss(0.38f, 0.62f, fbm(x / 120.f - 13.f, z / 120.f, 5)) * ss(230, 90, h) * cl(rock);   // vegetation climbing the lower mountain sides
            c = mix(c, mix({38, 52, 30}, {80, 92, 52}, fbm(x / 8.f, z / 8.f, 2)), scrub * 0.92f);
            const float snow = ss(250, 330, h + (mid - 0.5f) * 90.f) * ss(1.5f, 0.7f, slope);
            c = mix(c, {228, 230, 230}, snow);
            c = mix(c, {196, 178, 134}, ss(34, 6, in));                                          // beach sand
            // hill shading + cast shadows
            const float ndl = (-gx * L - gz * L) * 0.80f + 0.60f; float sh = ndl / std::sqrt(1 + slope * slope);
            float sf = 1.f; { float d = 14.f; for (int s = 0; s < 14; s++, d *= 1.24f){
                const int ii = i + (int)(d * L / px), jj = j + (int)(d * L / pz); if (ii < 0 || jj < 0 || ii >= W || jj >= H) break;
                const float over = at(ii, jj) - (h + d * 0.62f); if (over > 0) sf = std::min(sf, 1 - ss(0, 10, over)); } }
            float lum = 1.0f + (sh - 0.60f) * 0.95f; lum *= 0.76f + 0.24f * sf;
            const int e = std::max(2, (int)std::lround(28.f / px)); const float cav = h - 0.25f * (at(i - e, j) + at(i + e, j) + at(i, j - e) + at(i, j + e));
            lum *= 1 + std::max(-0.22f, std::min(0.18f, cav * 0.045f));                          // gullies dark, ridges light
            lum *= 0.86f + 0.28f * fine; lum = std::max(0.48f, std::min(1.40f, lum));
            c = {c.r * lum, c.g * lum, c.b * lum * (sf < 1 ? 1.0f + 0.10f * (1 - sf) : 1.0f)};
            // inland water: river, lake, ponds
            const float rd = (float)std::fabs(River::riverSd(x, z));
            if (x < 2880 && rd < 40 && h < (float)River::WATER_Y + 0.35f) c = mix({66, 104, 98}, {34, 70, 78}, ss((float)River::WATER_Y, (float)River::WATER_Y - 1.8f, h));
            if (Terrain::gLake.on){ const float dn = (float)Terrain::lakeDn(x, z) + (fine - 0.5f) * 0.05f;
                if (dn < 1.14f) c = mix({186, 170, 128}, c, ss(1.04f, 1.14f, dn));
                if (dn < 1.0f) c = mix({30, 66, 76}, {72, 116, 104}, ss(0.65f, 1.0f, dn)); }
            for (const Pond::P& p : Pond::gP){ const float d = std::hypot(x - p.x, z - p.z) + (fine - 0.5f) * 3.f; if (d < p.r) c = mix({38, 72, 74}, {84, 108, 86}, ss(p.r * 0.5f, p.r, d)); }
        }
        const float gr = (hsh(i, j) - 0.5f) * 9.f;                       // photo grain
        const int r = (int)std::max(0.f, std::min(255.f, c.r + gr)), g = (int)std::max(0.f, std::min(255.f, c.g + gr)), b = (int)std::max(0.f, std::min(255.f, c.b + gr));
        out[k] = 0xFF000000u | (r << 16) | (g << 8) | b;
    }
}
}

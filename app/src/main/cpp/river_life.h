// River life: moored wooden boats, fishing jetties, and the foam wake of a car driving through water.
#pragma once
#include <chrono>
#include "river.h"
#include "stone_wall.h"

namespace RiverLife {
using VillageMesh::P3; using VillageMesh::Col; using VillageMesh::Mesh; using StoneWall::mesh;
static const float WY = (float)River::WATER_Y;

static void boat(float x, float z, float dx, float dz, Col paint){        // pointed wooden rowing boat, bow along (dx,dz)
    Mesh& m = mesh(x, WY, z); const P3 t = {dx, 0, dz}, n = {-dz, 0, dx}, c = {x, WY, z};
    const float L[5] = {-1.8f, -1.2f, 0.f, 1.2f, 2.2f}, W[5] = {.5f, .75f, .85f, .62f, .02f};
    for (int i = 0; i < 4; i++) for (float s : {-1.f, 1.f}){
        auto P = [&](int k, float wf, float y){ return c + t * L[k] + n * (s * W[k] * wf) + P3{0, y, 0}; };
        VillageMesh::quad(m, P(i, .6f, -.1f), P(i+1, .6f, -.1f), P(i+1, 1.f, .45f), P(i, 1.f, .45f), n * s, paint, 0);          // hull side
        VillageMesh::quad(m, P(i, 1.08f, .45f), P(i+1, 1.08f, .45f), P(i+1, .86f, .48f), P(i, .86f, .48f), {0, 1, 0}, VillageMesh::WOOD_L, 1);   // gunwale
        VillageMesh::quad(m, P(i, 0.f, .08f), P(i+1, 0.f, .08f), P(i+1, .72f, .1f), P(i, .72f, .1f), {0, 1, 0}, VillageMesh::WOOD_D, 1);        // floor
    }
    VillageMesh::quad(m, c + t * -1.8f + n * -.5f + P3{0, .45f, 0}, c + t * -1.8f + n * .5f + P3{0, .45f, 0}, c + t * -1.8f + n * .3f + P3{0, -.1f, 0}, c + t * -1.8f + n * -.3f + P3{0, -.1f, 0}, t * -1.f, paint, 0);
    for (float a : {-.8f, .5f}) VillageMesh::obox(m, c + t * a + P3{0, .34f, 0}, t, n, .14f, .03f, .72f, VillageMesh::WOOD, 1);   // seats
    StoneWall::gRocks.push_back({x, z, 1.4f});
}
static void jetty(float bx, float bz, float ox, float oz){                 // from the bank (bx,bz) out over the water along (ox,oz)
    Mesh& m = mesh(bx, WY, bz); const P3 t = {ox, 0, oz}, n = {-oz, 0, ox}, b = {bx, WY, bz};
    for (int i = 0; i < 18; i++) VillageMesh::obox(m, b + t * (i * .36f - 1.2f) + P3{0, .5f, 0}, t, n, .16f, .05f, .9f, i % 3 ? VillageMesh::WOOD : VillageMesh::WOOD_L, 1);
    for (float a : {0.f, 2.4f, 4.8f}) for (float s : {-.85f, .85f}) VillageMesh::obox(m, b + t * a + n * s + P3{0, -.6f, 0}, t, n, .09f, 1.25f, .09f, VillageMesh::WOOD_D, 1);
    const P3 k = b + t * 3.6f + n * .6f + P3{0, .75f, 0}; VillageMesh::obox(m, k, t, n, .18f, .2f, .18f, {.45f,.47f,.5f}, 0);   // bucket
}
template <class Skip> static int build(Skip skip){                         // call after StoneWall::build()
    int placed = 0; if (River::RV_LINES.empty()) return 0;
    const std::vector<float>& L = River::RV_LINES[0]; const int n = (int)L.size() / 2; if (n < 20) return 0;
    int last = -1000;
    for (int i = 4; i < n - 4 && placed < 6; i++){
        if (i - last < n / 9) continue;
        const float x = L[i*2], z = L[i*2+1]; float dx = L[i*2+2] - L[i*2-2], dz = L[i*2+3] - L[i*2-1]; const float l = std::hypot(dx, dz); if (l < 1e-3f) continue; dx /= l; dz /= l;
        if (Terrain::driveH(x, z) > WY - .8 || skip(x, z)) continue;
        const float s = (placed % 2) ? -1.f : 1.f, nx = -dz * s, nz = dx * s; float d = 0;
        while (d < 45.f && Terrain::driveH(x + nx * d, z + nz * d) < WY + .1) d += .5f;
        if (d < 7.f || d >= 45.f) continue;
        const float bx = x + nx * d, bz = z + nz * d;
        jetty(bx, bz, -nx, -nz);
        boat(bx - nx * 3.f + dx * 2.6f, bz - nz * 3.f + dz * 2.6f, -nx, -nz, placed % 2 ? Col{.10f,.35f,.42f} : Col{.55f,.16f,.10f});
        placed++; last = i;
    }
    return placed;
}

// ---------- wake: foam left on the surface, spreading in a V ----------
struct W { float x, z, nx, nz; std::chrono::steady_clock::time_point t; };
static std::vector<W> gW;
static void wake(float x, float z, float heading, float speed){
    if (std::fabs(speed) < 2.f) return;
    if (!gW.empty() && std::hypot(x - gW.back().x, z - gW.back().z) < .5f) return;
    if (gW.size() >= 90) gW.erase(gW.begin());
    gW.push_back({x, z, std::cos(heading), -std::sin(heading), std::chrono::steady_clock::now()});
}
static void wakeMesh(Mesh& m){
    const auto now = std::chrono::steady_clock::now();
    for (size_t i = 0; i < gW.size(); i++){
        const W& w = gW[i]; const float age = std::chrono::duration<float>(now - w.t).count(); if (age > 2.5f) continue;
        const float fade = 1.f - age / 2.5f, off = 1.f + 1.8f * age;
        for (float s : {-1.f, 1.f, 0.f}) for (int k = 0; k < 3; k++){
            const float j = (float)((i * 37 + k * 17) % 11) / 11.f - .5f, r = (s == 0.f ? .28f : .22f) * fade;
            const float x = w.x + w.nx * (s * off + j * (s == 0.f ? 1.4f : .5f)), z = w.z + w.nz * (s * off + j * (s == 0.f ? 1.4f : .5f)) + (k - 1) * .22f, y = WY + .07f;
            VillageMesh::quad(m, {x - r, y, z}, {x, y, z - r * .6f}, {x + r, y, z}, {x, y, z + r * .6f}, {0, 1, 0}, {.9f, .95f, .97f}, 0);
        }
    }
}
} // namespace RiverLife

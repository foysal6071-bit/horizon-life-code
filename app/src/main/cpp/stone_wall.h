// Stone Wall: new dry-stone parapet along the outer edge of the mountain road (replaces the guardrail there),
// plus landslide boulder falls on the uphill side and "falling rocks" warning signs. Pure C++ (drawn by village_render.h).
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
#include "terrain.h"
#include "fence.h"
#include "village_mesh.h"

namespace StoneWall {
using VillageMesh::P3; using VillageMesh::Col; using VillageMesh::Mesh;

struct Chunk { float far = 0.f; Mesh m; float x = 0, y = 0, z = 0; };
struct Seg { float ax, az, bx, bz; };
struct Rock { float x, z, r; };
static std::vector<Chunk> gChunks; static std::vector<Seg> gWall; static std::vector<Rock> gRocks;
static int gSigns = 0;

static uint32_t gSeed = 5u;
static float rnd(){ gSeed = gSeed * 1664525u + 1013904223u; return (float)(gSeed >> 8) / 16777216.f; }

static Mesh& mesh(float x, float y, float z){          // chunked: 16-bit indices, and far chunks are skipped
    if (gChunks.empty() || gChunks.back().m.count() > 12000 || std::hypot(x - gChunks.back().x, z - gChunks.back().z) > 60.f){ Chunk c; c.x = x; c.y = y; c.z = z; gChunks.push_back(c); }
    return gChunks.back().m;
}
// one irregular stone: jittered 8-corner block (bottom face left out)
static void stone(Mesh& m, P3 c, P3 t, P3 n, float ht, float hy, float hn, Col col, float jit){
    P3 v[8];
    for (int i = 0; i < 8; i++){
        const float a = (i & 1) ? 1.f : -1.f, b = (i & 2) ? 1.f : -1.f, d = (i & 4) ? 1.f : -1.f;
        v[i] = c + t * (a * ht + (rnd() - .5f) * jit) + n * (d * hn + (rnd() - .5f) * jit);
        v[i].y += b * hy + (rnd() - .5f) * jit * .6f;
    }
    static const int F[5][4] = {{0,1,3,2},{4,5,7,6},{0,4,6,2},{1,5,7,3},{2,3,7,6}};
    for (auto& f : F){ const P3 mid = (v[f[0]] + v[f[1]] + v[f[2]] + v[f[3]]) * .25f; VillageMesh::quad(m, v[f[0]], v[f[1]], v[f[2]], v[f[3]], mid - c, col, 2); }
}
static Col rockCol(){
    static const Col K[4] = {{.52f,.50f,.46f}, {.44f,.42f,.39f}, {.55f,.47f,.37f}, {.38f,.38f,.37f}};
    const Col k = K[(int)(rnd() * 3.999f)]; const float f = .85f + .3f * rnd(); return {k.r * f, k.g * f, k.b * f};
}
// one piece of wall from a to b: three staggered courses + upright capstones
static void wallPiece(float ax, float az, float bx, float bz){
    const float dx = bx - ax, dz = bz - az, L = std::hypot(dx, dz); const P3 t = {dx / L, 0, dz / L}, n = {-t.z, 0, t.x};
    const float H[3] = {.30f, .25f, .22f}; float base = -.05f;
    auto at = [&](float s, float y){ const float x = ax + t.x * s, z = az + t.z * s; return P3{x, (float)Terrain::driveH(x, z) + y, z}; };
    for (int r = 0; r < 3; r++){
        float s = 0;
        while (s < L - .05f){
            float w = std::min(.45f + .5f * rnd(), L - s); if (L - s - w < .2f) w = L - s;
            const P3 p = at(s + w / 2, base + H[r] / 2);
            stone(mesh(p.x, p.y, p.z), p, t, n, w / 2 - .012f, H[r] / 2 + .01f, .30f - .03f * r, rockCol(), .06f); s += w;
        }
        base += H[r];
    }
    for (float s = .14f; s < L; s += .34f){ const float h = .10f + .06f * rnd(); const P3 p = at(s, base + h); stone(mesh(p.x, p.y, p.z), p, t, n, .15f, h, .25f, rockCol(), .07f); }
    gWall.push_back({ax, az, bx, bz});
}
static void warningSign(float x, float z, float fx, float fz){          // (fx,fz): the way the sign face looks
    const float y = (float)Terrain::driveH(x, z); Mesh& m = mesh(x, y, z);
    const P3 n = {fx, 0, fz}, t = {fz, 0, -fx}, c = {x, y, z};
    VillageMesh::obox(m, c + P3{0, .9f, 0}, t, n, .05f, 1.f, .05f, {.45f,.46f,.48f}, 0);
    auto triAt = [&](float half, float y0, float y1, float d, Col col){ VillageMesh::tri(m, c + t * -half + n * d + P3{0, y0, 0}, c + t * half + n * d + P3{0, y0, 0}, c + n * d + P3{0, y1, 0}, n, col, 0); };
    triAt(.72f, 1.7f, 2.95f, .07f, {.82f,.06f,.05f}); triAt(.54f, 1.81f, 2.73f, .08f, {.97f,.96f,.90f});
    const Col K = {.04f,.04f,.04f};                                       // pictogram: cliff + falling rocks
    VillageMesh::tri(m, c + t * -.40f + n * .09f + P3{0, 1.86f, 0}, c + t * -.12f + n * .09f + P3{0, 1.86f, 0}, c + t * -.14f + n * .09f + P3{0, 2.38f, 0}, n, K, 0);
    const float rk[4][3] = {{.00f, 2.25f, .06f}, {.13f, 2.07f, .08f}, {.05f, 1.91f, .05f}, {.27f, 1.91f, .06f}};
    for (auto& r : rk) VillageMesh::obox(m, c + t * r[0] + n * .09f + P3{0, r[1], 0}, t, n, r[2], r[2] * .8f, .008f, K, 0);
}

static void build(){
    gChunks.clear(); gWall.clear(); gRocks.clear(); gSigns = 0; gSeed = 5u;
    const Terrain::Track& T = Terrain::TRK; if (!T.on || !Terrain::PEAK.on || T.n < 60) return;
    const float* P = T.pts.data(); const int cnt = T.n; const float hw = (float)Terrain::TRK_W * .5f, off = hw + 1.1f;
    auto frame = [&](int k, float& tx, float& tz, float& nx, float& nz){          // n = away from the mountain (drop side)
        const int a = std::max(k - 1, 0), b = std::min(k + 1, cnt - 1); tx = P[b*2] - P[a*2]; tz = P[b*2+1] - P[a*2+1]; const float l = std::hypot(tx, tz) + 1e-6f; tx /= l; tz /= l;
        nx = -tz; nz = tx; if (nx * (P[k*2] - Terrain::PEAK.x) + nz * (P[k*2+1] - Terrain::PEAK.z) < 0){ nx = -nx; nz = -nz; }
    };
    auto openAt = [&](float x, float z){ return std::fabs(River::riverSd(x, z)) >= 36 && Terrain::coastDist(x, z) < -52 && !(Road::gPark[2] > 0.f && std::hypot(x - Terrain::PEAK.x, z - Terrain::PEAK.z) < Road::gPark[2] + 9.0); };
    for (int k = 14; k + 1 < cnt; k++){                                            // the wall
        float tx, tz, nx, nz, ux, uz, mx, mz; frame(k, tx, tz, nx, nz); frame(k + 1, ux, uz, mx, mz);
        if (nx * mx + nz * mz < .5f || T.clr[k] <= 14.f || T.clr[k+1] <= 14.f) continue;
        const float ax = P[k*2] + nx * off, az = P[k*2+1] + nz * off, bx = P[k*2+2] + mx * off, bz = P[k*2+3] + mz * off, L = std::hypot(bx - ax, bz - az);
        if (L < .5f || L > 12.f || !openAt(ax, az) || !openAt(bx, bz)) continue;
        bool cuts = false; for (int q = 0; q <= 4; q++){ const float f = q / 4.f; if (Terrain::trackDist(ax + (bx - ax) * f, az + (bz - az) * f) < off - .8f) cuts = true; }
        if (!cuts) wallPiece(ax, az, bx, bz);
    }
    int sites = 0, last = -1000;                                                   // landslides on the uphill side
    for (int k = 140; k < cnt - 40 && sites < 5; k++){
        if (k - last < std::max(60, cnt / 8) || T.clr[k] <= 20.f) continue;
        float tx, tz, nx, nz; frame(k, tx, tz, nx, nz);
        if (!openAt(P[k*2], P[k*2+1])) continue;
        last = k; sites++;
        for (int i = 0; i < 46; i++){
            const bool onRoad = i >= 38;                                           // a few small ones spilt onto the road edge
            const float along = (rnd() - .5f) * (onRoad ? 7.f : 11.f), out = onRoad ? hw - 1.6f * rnd() : hw + .5f + 3.5f * rnd() * rnd();
            const float x = P[k*2] + tx * along - nx * out, z = P[k*2+1] + tz * along - nz * out;
            const float r = onRoad ? .09f + .22f * rnd() : (i < 6 ? .7f + .55f * rnd() : .18f + .4f * rnd());
            if (Terrain::trackDist(x, z) < hw - 1.8f) continue;                     // never block the driving line
            const float y = (float)Terrain::driveH(x, z), a = rnd() * 6.2831853f;
            stone(mesh(x, y, z), {x, y + r * .45f, z}, {std::cos(a), 0, std::sin(a)}, {-std::sin(a), 0, std::cos(a)}, r, r * .7f, r * .85f, rockCol(), r * .8f);
            if (r > .3f) gRocks.push_back({x, z, r * .85f});
        }
        for (int dir : {-1, 1}){                                                   // one sign before the fall, for each direction of travel
            const int j = std::max(2, std::min(cnt - 3, k + dir * 14)); float sx, sz, mx, mz; frame(j, sx, sz, mx, mz);
            warningSign(P[j*2] - mx * (hw + .9f), P[j*2+1] - mz * (hw + .9f), sx * dir, sz * dir); gSigns++;
        }
    }
}

// both edges of the mountain road: keep the car out of the hillside, and out of the gaps in the drop-side wall
static void hillSide(CarState& S, double px, double pz){
    const Terrain::Track& T = Terrain::TRK; if (!T.on || !Terrain::PEAK.on || T.n < 60) return;
    const float* P = T.pts.data(); const double lim = Terrain::TRK_W * .5 + .2;
    double best = 1e18, qx = 0, qz = 0; int at = -1;
    for (int k = 14; k + 1 < T.n; k++){
        const double ax = P[k*2], az = P[k*2+1], dx = P[k*2+2] - ax, dz = P[k*2+3] - az;
        if (std::fabs(ax - px) > 20 || std::fabs(az - pz) > 20) continue;
        const double f = std::max(0.0, std::min(1.0, ((px - ax) * dx + (pz - az) * dz) / (dx*dx + dz*dz + 1e-9)));
        const double d = std::hypot(px - ax - dx * f, pz - az - dz * f);
        if (d < best){ best = d; qx = ax + dx * f; qz = az + dz * f; at = k; }
    }
    if (at < 0 || best <= lim || best > lim + 2.5) return;                   // on the road, or already well away from it
    if (T.clr[at] <= 14.f || T.clr[at+1] <= 14.f) return;                    // junctions stay open
    if (std::fabs(River::riverSd(px, pz)) < 36 || (Road::gPark[2] > 0.f && std::hypot(px - Terrain::PEAK.x, pz - Terrain::PEAK.z) < Road::gPark[2] + 9.0)) return;
    const double vx = px - qx, vz = pz - qz;
    const double ux = -vx / best, uz = -vz / best;                            // back towards the road
    S.x += ux * (best - lim); S.z += uz * (best - lim); Fence::bounceOff(S, ux, uz, .22, .30);
}

static void collide(CarState& S){
    const double sH = std::sin(S.heading), cH = std::cos(S.heading); static const double OFS[3] = {-1.5, 0.0, 1.5};
    auto push = [&](double px, double pz, double qx, double qz, double R){
        const double vx = px - qx, vz = pz - qz, d = std::hypot(vx, vz); if (d >= R || d < 1e-4) return;
        const double nx = vx / d, nz = vz / d; S.x += nx * (R - d); S.z += nz * (R - d); Fence::bounceOff(S, nx, nz, .22, .30);
    };
    for (double o : OFS){
        hillSide(S, S.x + sH * o, S.z + cH * o);
        for (const Seg& w : gWall){
            if (std::fabs(w.ax - S.x) > 20 || std::fabs(w.az - S.z) > 20) continue;
            const double px = S.x + sH * o, pz = S.z + cH * o, dx = w.bx - w.ax, dz = w.bz - w.az;
            const double f = std::max(0.0, std::min(1.0, ((px - w.ax) * dx + (pz - w.az) * dz) / (dx*dx + dz*dz + 1e-9)));
            push(px, pz, w.ax + dx * f, w.az + dz * f, 1.35);
        }
        for (const Rock& r : gRocks){ if (std::fabs(r.x - S.x) > 6 || std::fabs(r.z - S.z) > 6) continue; push(S.x + sH * o, S.z + cH * o, r.x, r.z, 1.0 + r.r); }
    }
}
} // namespace StoneWall

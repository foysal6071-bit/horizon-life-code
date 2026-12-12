// Farm land: strip-cropped fields (green / yellow), haystacks, hay bales and wooden sheds. Meshes go into the StoneWall chunk list (drawn by village_render.h).
#pragma once
#include "village.h"
#include "stone_wall.h"

namespace Farm {
using StoneWall::rnd; using StoneWall::mesh; using VillageMesh::P3; using VillageMesh::Col; using VillageMesh::Mesh;

static bool siteOk(double px, double pz, double rot){
    const double c = std::cos(rot), s = std::sin(rot); float lo = 1e9f, hi = -1e9f;
    for (int i = -4; i <= 4; i++) for (int j = -3; j <= 3; j++){
        const double lx = i * 6.0, lz = j * 6.0, x = px + c * lx + s * lz, z = pz - s * lx + c * lz;
        if (Road::clearance((float)x, (float)z) < 4.f || std::fabs(River::riverSd(x, z)) < 42.0 || Terrain::trackDist(x, z) < 14.0 || Terrain::coastDist(x, z) > -70.0) return false;
        if (Terrain::gLake.on && Terrain::lakeDn(x, z) < 1.8) return false;
        if (Terrain::onPlaza(x, z, 8.0) || Terrain::onField(x, z, 10.0)) return false;
        const float h = (float)Terrain::fieldH(x, z); lo = std::min(lo, h); hi = std::max(hi, h);
    }
    return hi - lo < 3.0f;
}
static void plan(){
    Terrain::gFields.clear();
    const size_t MAXF = 32;                                          // siteOk() keeps fields off roads, water, coast, slopes and each other
    for (double out : {26.0, 72.0})                                  // roadside row first, then a second row behind it
        for (const Road::Curve* cp : Road::all()){
            const Road::Curve& cv = *cp; const double len = cv.length(); if (len < 160) continue;
            for (double s = 60.0; s < len - 60.0 && Terrain::gFields.size() < MAXF; s += 55.0) for (int sd : {1, -1}){
                const Road::V3 p = cv.getPointAt(s / len), tg = cv.getTangentAt(s / len); const double tl = std::hypot(tg.x, tg.z); if (tl < 1e-6) continue;
                const double nx = -tg.z / tl * sd, nz = tg.x / tl * sd, off = cv.hw + out, x = p.x + nx * off, z = p.z + nz * off, rot = std::atan2(-nx, -nz);
                if (Terrain::gFields.size() < MAXF && siteOk(x, z, rot)) Terrain::gFields.push_back({x, z, rot});
            }
        }
}

struct Frame { double x, z, c, s;
    P3 at(float lx, float lz, float y) const { const float wx = (float)(x + c * lx + s * lz), wz = (float)(z - s * lx + c * lz); return {wx, (float)Terrain::driveH(wx, wz) + y, wz}; } };

static void crops(const Frame& F){
    for (int i = 0; i < 40; i++){                                     // 40 furrow rows; the strip colour changes every 8 rows
        const float x = -19.5f + i; const bool gold = (i / 8) % 2; const float h = gold ? .55f : .38f;
        for (int j = 0; j < 10; j++){
            const float z0 = -15.f + j * 3.f, z1 = z0 + 3.f, k = .85f + .3f * rnd(), h0 = h * (.85f + .3f * rnd());
            const Col col = gold ? Col{.80f * k, .62f * k, .17f * k} : Col{.22f * k, .48f * k, .12f * k}, soil = {.30f * k, .21f * k, .13f * k};
            const P3 m0 = F.at(x, z0, .05f); Mesh& m = mesh(m0.x, m0.y, m0.z);
            VillageMesh::quad(m, F.at(x - .5f, z0, .05f), F.at(x + .5f, z0, .05f), F.at(x + .5f, z1, .05f), F.at(x - .5f, z1, .05f), {0, 1, 0}, soil, 12);
            for (float side : {-1.f, 1.f})                             // leafy ridge
                VillageMesh::quad(m, F.at(x + side * .36f, z0, .06f), F.at(x + side * .36f, z1, .06f), F.at(x, z1, h0), F.at(x, z0, h0), {side, 1, 0}, col, gold ? 11 : 12);
            if (gold) for (int t = 0; t < 6; t++){                          // wheat: thin leaning stalks, each with a fat ear
                const float tz = z0 + .5f * t + rnd() * .4f, tx = x + (rnd() - .5f) * .7f, th = h0 + .18f + .22f * rnd(), lx = (rnd() - .5f) * .22f, lz = (rnd() - .5f) * .22f, v = .85f + .3f * rnd();
                const Col stem = {.70f * v, .55f * v, .18f * v}, ear = {.92f * v, .73f * v, .28f * v};
                VillageMesh::tri(m, F.at(tx - .025f, tz, h0 * .4f), F.at(tx + .025f, tz, h0 * .4f), F.at(tx + lx, tz + lz, th), {0, .3f, 1}, stem, 0);
                VillageMesh::quad(m, F.at(tx + lx - .045f, tz + lz, th), F.at(tx + lx, tz + lz, th - .08f), F.at(tx + lx + .045f, tz + lz, th), F.at(tx + lx * 1.2f, tz + lz * 1.2f, th + .14f), {0, .4f, 1}, ear, 0);
            } else for (int t = 0; t < 4; t++){                             // vegetables: leaf rosettes
                const float tz = z0 + .75f * t + rnd() * .3f, tx = x + (rnd() - .5f) * .3f, r = .2f + .12f * rnd(), v = .8f + .4f * rnd(), a0 = rnd() * 6.28f;
                const Col leaf = {.20f * v, .55f * v, .14f * v};
                for (int k = 0; k < 5; k++){ const float an = a0 + k * 1.2566f, cx = std::cos(an), cz = std::sin(an);
                    VillageMesh::tri(m, F.at(tx - cz * r * .4f, tz + cx * r * .4f, h0 * .5f), F.at(tx + cz * r * .4f, tz - cx * r * .4f, h0 * .5f), F.at(tx + cx * r, tz + cz * r, h0 + .06f + .1f * rnd()), {cx, 1, cz}, leaf, 0); }
            }
        }
    }
}
static void haystack(float x, float z){                               // domed stack with a centre pole
    const float y = (float)Terrain::driveH(x, z); Mesh& m = mesh(x, y, z);
    const float R[6] = {1.5f, 1.75f, 1.6f, 1.2f, .65f, .05f}, H[6] = {0.f, .6f, 1.4f, 2.1f, 2.65f, 2.95f};
    for (int l = 0; l < 5; l++) for (int k = 0; k < 12; k++){
        const float a = k * .5235988f, b = a + .5235988f, f = .82f + .3f * rnd();
        auto p = [&](float ang, int i){ return P3{x + R[i] * std::cos(ang), y + H[i], z + R[i] * std::sin(ang)}; };
        VillageMesh::quad(m, p(a, l), p(b, l), p(b, l + 1), p(a, l + 1), {std::cos(a + .26f), .4f, std::sin(a + .26f)}, {.82f * f, .63f * f, .24f * f}, 11);
    }
    VillageMesh::box(m, x, y + 3.1f, z, .05f, .35f, .05f, VillageMesh::WOOD_D, 1);
    StoneWall::gRocks.push_back({x, z, 1.5f});
}
static void bale(float x, float z, float a){                          // round bale lying on its side
    const float y = (float)Terrain::driveH(x, z) + .68f; Mesh& m = mesh(x, y, z); const P3 t = {std::cos(a), 0, std::sin(a)}, n = {-t.z, 0, t.x};
    auto p = [&](float ang, float side){ return P3{x, y, z} + t * (side * .65f) + n * (.7f * std::cos(ang)) + P3{0, .7f * std::sin(ang), 0}; };
    for (int k = 0; k < 12; k++){ const float u = k * .5235988f, v = u + .5235988f, f = .85f + .25f * rnd(); const Col c = {.76f * f, .58f * f, .22f * f};
        VillageMesh::quad(m, p(u, -1), p(u, 1), p(v, 1), p(v, -1), n * std::cos(u + .26f) + P3{0, std::sin(u + .26f), 0}, c, 11);
        for (float side : {-1.f, 1.f}) VillageMesh::tri(m, P3{x, y, z} + t * (side * .65f), p(u, side), p(v, side), t * side, {c.r * .8f, c.g * .8f, c.b * .8f}, 11); }
    StoneWall::gRocks.push_back({x, z, .75f});
}
static void shed(const Frame& F, float lx, float lz){                 // open-front plank shed, 6 x 4.5 m, rusty tin gable roof
    const P3 o = F.at(lx, lz, 0); Mesh& m = mesh(o.x, o.y, o.z);
    const P3 t = {(float)F.c, 0, (float)-F.s}, n = {(float)F.s, 0, (float)F.c};
    auto P = [&](float a, float y, float b){ return o + t * a + n * b + P3{0, y, 0}; };
    for (float a : {-3.f, 3.f}) for (float b : {-2.25f, 2.25f}) VillageMesh::obox(m, P(a, 1.1f, b), t, n, .12f, 1.6f, .12f, VillageMesh::WOOD_D, 1);
    for (int i = 0; i < 20; i++) VillageMesh::obox(m, P(-2.85f + i * .3f, 1.15f, -2.25f), t, n, .14f, 1.35f + .08f * rnd(), .04f, VillageMesh::WOOD, 1);
    for (float a : {-3.f, 3.f}) for (int i = 0; i < 15; i++) VillageMesh::obox(m, P(a, 1.15f, -2.1f + i * .3f), t, n, .04f, 1.4f, .14f, VillageMesh::WOOD, 1);
    const Col TIN = {.45f, .24f, .17f};
    for (float side : {-1.f, 1.f}) VillageMesh::slab(m, P(-3.4f, 3.7f, 0), P(3.4f, 3.7f, 0), P(3.4f, 2.55f, side * 2.8f), P(-3.4f, 2.55f, side * 2.8f), .08f, TIN, 3);
    for (float a : {-3.f, 3.f}) VillageMesh::tri(m, P(a, 2.5f, -2.25f), P(a, 2.5f, 2.25f), P(a, 3.65f, 0), t * a, VillageMesh::WOOD_D, 1);
    for (int i = 0; i < 4; i++) VillageMesh::obox(m, P(-2.f + i * .9f, .35f, -1.4f), t, n, .42f, .35f, .55f, {.78f, .60f, .22f}, 11);   // stored hay
    auto seg = [&](P3 a, P3 b){ StoneWall::gWall.push_back({a.x, a.z, b.x, b.z}); };
    seg(P(-3, 0, -2.25f), P(3, 0, -2.25f)); seg(P(-3, 0, -2.25f), P(-3, 0, 2.25f)); seg(P(3, 0, -2.25f), P(3, 0, 2.25f));
}
static bool gDense = false;                                           // Settings > Dense roadside
static bool spotOk(double x, double z, float r){
    return Road::clearance((float)x, (float)z) > r && std::fabs(River::riverSd(x, z)) > 42.0 && Terrain::trackDist(x, z) > r + 6 && Terrain::coastDist(x, z) < -70.0
        && !Village::blocked((float)x, (float)z, r) && !Terrain::onPlaza(x, z, r) && !Terrain::onField(x, z, r) && !(Terrain::gLake.on && Terrain::lakeDn(x, z) < 1.8);
}
static void cherry(double x, double z){
    const float y = (float)Terrain::driveH(x, z), k = .9f + .2f * rnd(); Mesh& m = mesh((float)x, y, (float)z);
    VillageMesh::box(m, (float)x, y + 1.1f, (float)z, .18f, 1.2f, .18f, VillageMesh::WOOD_D, 1);
    const P3 c{(float)x, y + 3.2f, (float)z}; const float R = 1.8f * k;
    const P3 ring[4] = {c + P3{R, 0, 0}, c + P3{0, 0, R}, c + P3{-R, 0, 0}, c + P3{0, 0, -R}};
    for (int i = 0; i < 4; i++) for (float v : {1.3f, -1.f}){ const P3 a = ring[i], b = ring[(i + 1) % 4], top = c + P3{0, v * k, 0};
        const float f = (v > 0 ? 1.f : .8f) * (i % 2 ? .92f : 1.f); VillageMesh::tri(m, a, b, top, (a + b + top) * (1.f / 3.f) + c * -1.f, {.96f * f, .62f * f, .74f * f}, 11); }
}
static void paddy(const Frame& F){                                    // flooded plot: earth bunds, muddy water with sky patches, planted clumps
    const float cy = F.at(0, 0, 0).y;
    const bool ripe = rnd() < .35f;                                   // some plots are ready to harvest (golden)
    const P3 t{(float)F.c, 0, (float)-F.s}, n{(float)F.s, 0, (float)F.c};
    for (int i = 0; i < 6; i++) for (int j = 0; j < 4; j++){ Mesh& m = mesh((float)F.x, cy, (float)F.z);
        const float a = -6.f + i * 2.f, b = -4.5f + j * 2.25f, k = rnd();
        const Col water = k < .3f ? Col{.34f, .43f, .48f} : Col{.23f + .04f * k, .24f + .04f * k, .18f};
        VillageMesh::quad(m, F.at(a, b, .07f), F.at(a + 2, b, .07f), F.at(a + 2, b + 2.25f, .07f), F.at(a, b + 2.25f, .07f), {0, 1, 0}, water, 0); }
    for (int i = 0; i < 8; i++){ const float u = -5.25f + i * 1.5f;   // bunds in short pieces so they follow the ground
        for (float b : {-4.65f, 4.65f}) VillageMesh::obox(mesh((float)F.x, cy, (float)F.z), F.at(u, b, .1f), t, n, .76f, .16f, .2f, {.38f, .29f, .17f}, 11); }
    for (int j = 0; j < 6; j++){ const float v = -3.875f + j * 1.55f;
        for (float a : {-6.15f, 0.f, 6.15f}) VillageMesh::obox(mesh((float)F.x, cy, (float)F.z), F.at(a, v, .1f), t, n, .2f, .15f, .78f, {.34f, .33f, .15f}, 11); }
    for (float b = -4.1f; b < 4.2f; b += .62f){ Mesh& m = mesh((float)F.x, cy, (float)F.z);
        for (float a = -5.7f; a < 5.8f; a += .55f){ if (std::fabs(a) < .35f) continue;
            const float x = a + (rnd() - .5f) * .14f, z = b + (rnd() - .5f) * .1f, h = (ripe ? .55f : .38f) + .2f * rnd(), k = .8f + .35f * rnd();
            const Col col = ripe ? Col{.78f * k, .62f * k, .20f * k} : Col{.30f * k, .60f * k, .12f * k};
            for (int q = 0; q < 4; q++){ const float an = q * 1.57f + rnd(), dx = std::cos(an), dz = std::sin(an), r = .1f + .12f * rnd();
                VillageMesh::tri(m, F.at(x - dz * .025f, z + dx * .025f, .07f), F.at(x + dz * .025f, z - dx * .025f, .07f), F.at(x + dx * r, z + dz * r, h * (.75f + .25f * rnd())), {dx * .3f, 1, dz * .3f}, col, 11); } } }
}
static void shop(const Frame& F, int v){                              // small stall, front (+z) faces the road
    const P3 o = F.at(0, 0, 0), t{(float)F.c, 0, (float)-F.s}, n{(float)F.s, 0, (float)F.c}; Mesh& m = mesh(o.x, o.y, o.z);
    auto P = [&](float a, float y, float b){ return o + t * a + n * b + P3{0, y, 0}; };
    const Col roof = v % 3 == 0 ? Col{.72f, .16f, .12f} : v % 3 == 1 ? Col{.12f, .35f, .62f} : Col{.14f, .48f, .26f};
    VillageMesh::obox(m, P(0, 1.2f, -.4f), t, n, 2.f, 1.4f, 1.2f, {.86f, .80f, .66f}, 0);
    VillageMesh::obox(m, P(0, 1.f, .9f), t, n, 1.8f, .08f, .3f, VillageMesh::WOOD, 1);
    VillageMesh::obox(m, P(0, 2.95f, .3f), t, n, 2.4f, .12f, 2.f, roof, 0);
    VillageMesh::obox(m, P(0, 3.4f, 1.9f), t, n, 1.5f, .35f, .08f, {.95f, .78f, .22f}, 0);
    for (int i = -2; i <= 2; i++) VillageMesh::obox(m, P(i * .65f, 1.25f, .9f), t, n, .22f, .16f, .2f, {.9f, i % 2 ? .45f : .75f, .1f}, 0);
}
static void dense(){
    int trees = 0, pads = 0, shops = 0, step = 0;
    for (const Road::Curve* cp : Road::all()){
        const Road::Curve& cv = *cp; const double len = cv.length();
        for (double s = 30.0; s < len - 30.0; s += 16.0, step++){
            const Road::V3 p = cv.getPointAt(s / len), tg = cv.getTangentAt(s / len); const double tl = std::hypot(tg.x, tg.z); if (tl < 1e-6) continue;
            const int sd = step & 1 ? 1 : -1; const double nx = -tg.z / tl * sd, nz = tg.x / tl * sd, rot = std::atan2(-nx, -nz);
            auto at = [&](double off, double& x, double& z){ x = p.x + nx * (cv.hw + off); z = p.z + nz * (cv.hw + off); };
            double x, z;
            if (step % 29 == 7 && shops < 8){ at(10, x, z); if (spotOk(x, z, 6.f)){ shop({x, z, std::cos(rot), std::sin(rot)}, shops++); continue; } }
            if (step % 13 == 3 && pads < 14){ at(18, x, z); if (spotOk(x, z, 9.f)){ paddy({x, z, std::cos(rot), std::sin(rot)}); pads++; continue; } }
            if ((step / 8) % 3 == 0 && trees < 100){ at(8, x, z); if (spotOk(x, z, 5.f)){ cherry(x, z); trees++; } }
        }
    }
}
static bool gShore = false; static int gReeds = 0, gStones = 0, gFoam = 0;   // Settings > River & shore detail
static void stone(float x, float y, float z, float R){                // uneven boulder: jittered 6-sided ring + crown
    Mesh& m = mesh(x, y, z); const float g = .34f + .16f * rnd(); P3 a[6], b[6];
    for (int i = 0; i < 6; i++){ const float an = i * 1.047f + .4f * rnd(), r = R * (.75f + .45f * rnd());
        a[i] = {x + r * std::cos(an), y - .15f, z + r * std::sin(an)}; b[i] = {x + .65f * r * std::cos(an), y + R * (.3f + .3f * rnd()), z + .65f * r * std::sin(an)}; }
    const P3 top{x, y + R * .75f, z}, c{x, y, z};
    for (int i = 0; i < 6; i++){ const int j = (i + 1) % 6; const float k = .85f + .3f * rnd(); const Col side{g * .75f * k, g * .73f * k, g * .68f * k}, up{g * 1.15f * k, g * 1.12f * k, g * k};
        VillageMesh::quad(m, a[i], a[j], b[j], b[i], (a[i] + a[j]) * .5f + c * -1.f, side, 0);
        VillageMesh::tri(m, b[i], b[j], top, {0, 1, 0}, up, 0); }
    gStones++;
}
static void reeds(float x, float z){                                  // a clump of tall blades with brown seed heads
    const float y = (float)Terrain::driveH(x, z); Mesh& m = mesh(x, y, z);
    for (int q = 0; q < 9; q++){ const float bx = x + (rnd() - .5f) * .9f, bz = z + (rnd() - .5f) * .9f, h = .8f + .9f * rnd(), an = rnd() * 6.28f, dx = std::cos(an), dz = std::sin(an), k = .8f + .35f * rnd();
        const P3 tip{bx + dx * .3f * rnd(), y + h, bz + dz * .3f * rnd()};
        VillageMesh::tri(m, {bx - dz * .045f, y - .1f, bz + dx * .045f}, {bx + dz * .045f, y - .1f, bz - dx * .045f}, tip, {dx, .3f, dz}, {.36f * k, .52f * k, .17f * k}, 11);
        if (q % 3 == 0) VillageMesh::box(m, tip.x, tip.y, tip.z, .035f, .13f, .035f, {.34f, .20f, .09f}, 0); }
    gReeds++;
}
static void shore(){
    for (float x = -1250.f; x < 1250.f; x += 4.f) for (float z = -1000.f; z < 1000.f; z += 4.f){   // river banks, near the water line
        if (std::fabs(River::riverSd(x, z)) > 34.0) continue;
        const float px = x + (rnd() - .5f) * 3.f, pz = z + (rnd() - .5f) * 3.f; if (Road::clearance(px, pz) < 4.f) continue;
        const float h = (float)Terrain::driveH(px, pz) - (float)River::WATER_Y; if (h < -.6f || h > .9f) continue;
        const float patch = (float)River::fNoise(px / 23.0, pz / 23.0), u = rnd();
        if (patch > .55f && u < .45f && h < .45f && gReeds < 600) reeds(px, pz);
        else if (patch < .45f && u < .22f && gStones < 450) stone(px, (float)Terrain::driveH(px, pz), pz, .25f + .8f * rnd() * rnd());
    }
    for (float z = -1300.f; z < 1300.f; z += 5.f){                    // sea coast: rocks and a broken foam line where the ground meets the water
        double x = Terrain::shoreX(z) - 100.0; const double end = x + 360.0;
        while (x < end && Terrain::renderH(x, z) > Terrain::SEA_Y + .02) x += 1.0;
        if (x >= end) continue;
        const float fx = (float)x, y = (float)Terrain::SEA_Y + .12f, w = .5f + .9f * rnd(), s = 3.f * (rnd() - .5f);
        if (rnd() < .8f){ VillageMesh::quad(mesh(fx, y, z), {fx - w * .3f, y, z}, {fx + w, y, z + s * .3f}, {fx + w + s * .4f, y, z + 3.5f}, {fx - w * .3f + s * .4f, y, z + 4.f}, {0, 1, 0}, {.93f, .96f, .97f}, 0); gFoam++; }
        if (rnd() < .3f) stone(fx - 1.f - 3.f * rnd(), (float)Terrain::renderH(fx - 2.0, z), z, .4f + 1.3f * rnd() * rnd());
    }
}
// ---------------------------------------------------------------------------------------------------------------------------------------------
//  SNOW ISLAND (Greenland): winter look after the Ribblehead-style snowy viaduct: tall tapered piers in courses, round arches with voussoir rings,
//  string course, stone parapets with snow caps, snow-dusted deck with dark wheel tracks, drifts at the pier feet, bare trees, snow-capped
//  gorse / boulders and dry grass tufts poking through the snow. All static geometry baked into the existing StoneWall chunk buffers
//  (no new textures, shaders, draw calls or per-frame work). Stone uses material 2 (the masonry texture), snow / bark plain colour (material 0).
// ---------------------------------------------------------------------------------------------------------------------------------------------
static inline Col mixc(Col a, Col b, float t){ return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
static inline float sstepf(float a, float b, float x){ const float t = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return t * t * (3.f - 2.f * t); }
static const Col SNOW_C = {.93f, .95f, 1.00f};
static void stick(Mesh& m, P3 a, P3 b, float ra, float rb, Col col){            // tapered 4-sided branch / trunk segment
    const P3 ax = VillageMesh::norm(b - a); const P3 u = VillageMesh::norm(VillageMesh::cross(ax, std::fabs(ax.y) > .9f ? P3{1, 0, 0} : P3{0, 1, 0}));
    const P3 v = VillageMesh::norm(VillageMesh::cross(ax, u));
    const P3 c0[4] = {u * ra, v * ra, u * (-ra), v * (-ra)}, c1[4] = {u * rb, v * rb, u * (-rb), v * (-rb)};
    for (int k = 0; k < 4; k++){ const int j = (k + 1) & 3; VillageMesh::quad(m, a + c0[k], a + c0[j], b + c1[j], b + c1[k], c0[k] + c0[j], col, 0.f); }
}
static void blob(Mesh& m, P3 c, float rx, float ry, float rz, Col body, Col snow, float snowK){   // faceted low-poly mound, snow on the upward faces
    const int NA = 7, NB = 4; P3 g[NB][NA];
    for (int j = 0; j < NB; j++) for (int i = 0; i < NA; i++){
        const float ph = -.25f + 1.15f * j / NB, th = 6.2831853f * (i + .3f * rnd()) / NA, jt = .82f + .34f * rnd();
        g[j][i] = {c.x + rx * std::cos(ph) * std::cos(th) * jt, c.y + ry * std::sin(ph) * (.9f + .2f * rnd()), c.z + rz * std::cos(ph) * std::sin(th) * jt};
    }
    const P3 apex = {c.x + rx * .08f * (rnd() - .5f), c.y + ry * (.92f + .16f * rnd()), c.z + rz * .08f * (rnd() - .5f)};
    auto face = [&](P3 a, P3 b, P3 cc, P3 d){
        const P3 ctr = (a + b + cc + d) * .25f; P3 n = VillageMesh::norm(VillageMesh::cross(b - a, d - a)); if (VillageMesh::dot(n, ctr - c) < 0) n = n * -1.f;
        const Col col = mixc(body, snow, snowK * sstepf(.15f, .55f, n.y) * (.9f + .1f * rnd()));
        VillageMesh::quadN(m, a, b, cc, d, n, col, 0.f);
    };
    for (int j = 0; j + 1 < NB; j++) for (int i = 0; i < NA; i++){ const int k = (i + 1) % NA; face(g[j][i], g[j][k], g[j + 1][k], g[j + 1][i]); }
    for (int i = 0; i < NA; i++){ const int k = (i + 1) % NA; face(g[NB - 1][i], g[NB - 1][k], apex, apex); }
}
static void tuft(Mesh& m, float x, float z, float s, Col col){                  // clump of dry grass blades poking through the snow
    const float y = (float)Terrain::driveH(x, z) - .05f;
    for (int k = 0; k < 9; k++){
        const float a = 6.2831853f * rnd(), r = .35f * s * rnd(), h = (.45f + .55f * rnd()) * s, lean = .30f + .45f * rnd(), w = .035f * s + .015f;
        const float bx = x + std::cos(a) * r, bz = z + std::sin(a) * r, tx = bx + std::cos(a) * lean * h, tz = bz + std::sin(a) * lean * h, kk = .8f + .4f * rnd();
        VillageMesh::tri(m, {bx - std::sin(a) * w, y, bz + std::cos(a) * w}, {bx + std::sin(a) * w, y, bz - std::cos(a) * w}, {tx, y + h, tz}, {std::cos(a), .3f, std::sin(a)}, {col.r * kk, col.g * kk, col.b * kk}, 0.f);
    }
}
static void bareTree(Mesh& m, float x, float z, float s){                       // leafless winter tree: leaning trunk, forked boughs, twigs
    const float y = (float)Terrain::driveH(x, z) - .2f; const Col bark = {.19f, .15f, .12f};
    const float lx = .22f * (rnd() - .5f), lz = .22f * (rnd() - .5f), H = (6.f + 4.f * rnd()) * s;
    const P3 base = {x, y, z}, mid = {x + lx * H * .5f, y + H * .55f, z + lz * H * .5f}, top = {x + lx * H, y + H, z + lz * H};
    stick(m, base, mid, .26f * s, .17f * s, bark); stick(m, mid, top, .17f * s, .05f * s, bark);
    for (int k = 0; k < 8; k++){
        const float t = .30f + .66f * rnd(), a = 6.2831853f * (k / 8.f + .08f * rnd()), up = .30f + .60f * rnd(), len = (2.4f + 2.6f * rnd()) * s * (1.15f - .55f * t);
        const P3 o = {base.x + (top.x - base.x) * t, base.y + (top.y - base.y) * t, base.z + (top.z - base.z) * t};
        const P3 e = {o.x + std::cos(a) * len, o.y + up * len, o.z + std::sin(a) * len};
        stick(m, o, e, .10f * s * (1.2f - t), .03f * s, bark);
        for (int q = 0; q < 2; q++){
            const float aa = a + (q ? .75f : -.75f), l2 = len * (.50f + .15f * rnd()), f = .45f + .3f * rnd();
            const P3 o2 = {o.x + (e.x - o.x) * f, o.y + (e.y - o.y) * f, o.z + (e.z - o.z) * f};
            stick(m, o2, {o2.x + std::cos(aa) * l2, o2.y + (.25f + .5f * rnd()) * l2, o2.z + std::sin(aa) * l2}, .04f * s, .012f * s, bark);
        }
    }
    blob(m, {x, y + .2f, z}, .9f * s, .35f * s, .9f * s, SNOW_C, SNOW_C, 1.f);   // little drift against the trunk
}
static int gWLast = -1;
static Mesh& wmesh(float x, float y, float z){                                  // own chunk list for the winter props: 16-bit indices, ~70 m cells, seen from far away
    if (gWLast < 0 || (size_t)gWLast >= StoneWall::gChunks.size() || StoneWall::gChunks[gWLast].m.count() > 9000 || std::hypot(x - StoneWall::gChunks[gWLast].x, z - StoneWall::gChunks[gWLast].z) > 70.f){
        StoneWall::Chunk c; c.x = x; c.y = y; c.z = z; c.far = 260.f; StoneWall::gChunks.push_back(c); gWLast = (int)StoneWall::gChunks.size() - 1; }
    return StoneWall::gChunks[gWLast].m;
}
static const float VX = 5000.f, VSPAN = 22.f, VR = 8.4f, VHW = 6.f, VRAMP = 150.f; static const int VN = 20;
static const float VEND = VSPAN * VN * .5f;                           // half length of the level deck
static float gViaY = 0.f; static bool gOnVia = false;                 // deck height; is the car on the viaduct (not under it)
static float viaDeck(float z){                                        // road surface: level deck, eased ramps down to the ground at both ends
    const float a = std::fabs(z); if (a <= VEND) return gViaY;
    const float u = std::min(1.f, (a - VEND) / VRAMP), g = (float)Terrain::driveH(VX, (z > 0 ? 1 : -1) * (VEND + VRAMP));
    return gViaY + (g - gViaY) * u;
}
static double viaLift(double x, double z){
    if (!gOnVia || std::fabs(x - VX) > VHW + .5 || std::fabs(z) > VEND + VRAMP) return 0.0;
    return std::max(0.0, (double)viaDeck((float)z) - Terrain::driveH(x, z));
}
static bool viaUpdate(double& x, double z){                           // once per step: get on only where the deck is low; keep inside the parapets
    if (!Terrain::gSnowIsle || std::fabs(x - VX) > VHW + .5 || std::fabs(z) > VEND + VRAMP){ gOnVia = false; return false; }
    const double h = viaDeck((float)z) - Terrain::driveH(x, z);
    if (!gOnVia && h < 1.2) gOnVia = true;
    if (gOnVia && h > 1.5 && std::fabs(x - VX) > VHW - 1.2){ x = VX + (x > VX ? 1 : -1) * (VHW - 1.2); return true; }
    return false;
}
static bool winterOk(double x, double z){
    if (Terrain::glInset(x, z) < 40.0) return false;                                         // not on the shore
    if (std::fabs(z) < 34.0 && x < Terrain::GL_ROAD_END + 40.0) return false;                // keep the bridge road + landing clear
    if (std::fabs(x - VX) < 18.0 && std::fabs(z) < VEND + VRAMP + 20.0) return false;        // keep the viaduct and its ramps clear
    if (Terrain::driveH(x, z) < 2.0) return false;
    const double sx = Terrain::driveH(x + 3, z) - Terrain::driveH(x - 3, z), sz = Terrain::driveH(x, z + 3) - Terrain::driveH(x, z - 3);
    return std::hypot(sx, sz) < 3.4;                                                         // gentle ground only
}
static void winter(){
    gWLast = -1; auto U = [&](double a, double b){ return a + (b - a) * (double)rnd(); };
    auto spot = [&](double& x, double& z){ for (int t = 0; t < 400; t++){ x = U(4410, 5660); z = U(-810, 810); if (winterOk(x, z)) return true; } return false; };
    for (int g = 0; g < 48; g++){                                      // copses of bare trees with gorse and a few stones under them
        double cx, cz; if (!spot(cx, cz)) continue; const int nt = 4 + (int)(rnd() * 6.f);
        for (int k = 0; k < nt; k++){
            const double x = cx + U(-17, 17), z = cz + U(-17, 17); if (!winterOk(x, z)) continue;
            bareTree(wmesh((float)x, (float)Terrain::driveH(x, z), (float)z), (float)x, (float)z, .75f + .55f * rnd());
            const double sx = x + U(-5, 5), sz = z + U(-5, 5); if (rnd() < .7f && winterOk(sx, sz))
                blob(wmesh((float)sx, 0.f, (float)sz), {(float)sx, (float)Terrain::driveH(sx, sz) + .1f, (float)sz}, 1.f + 1.2f * rnd(), .7f + .5f * rnd(), 1.f + 1.2f * rnd(), {.20f, .21f, .13f}, SNOW_C, .78f);
        }
    }
    for (int k = 0; k < 270; k++){                                      // lone gorse / heather mounds, snow on top
        double x, z; if (!spot(x, z)) continue; const float s = .8f + 1.1f * rnd();
        blob(wmesh((float)x, 0.f, (float)z), {(float)x, (float)Terrain::driveH(x, z) + .1f, (float)z}, 1.1f * s, .75f * s, 1.1f * s, {.22f, .20f, .13f}, SNOW_C, .72f);
    }
    for (int k = 0; k < 100; k++){                                      // boulders half buried in drifts
        double x, z; if (!spot(x, z)) continue; const float s = 1.2f + 2.2f * rnd();
        blob(wmesh((float)x, 0.f, (float)z), {(float)x, (float)Terrain::driveH(x, z) - .3f, (float)z}, s * 1.2f, s * .85f, s, {.33f, .33f, .35f}, SNOW_C, .88f);
    }
    for (int k = 0; k < 780; k++){                                     // dry grass clumps
        double x, z; if (!spot(x, z)) continue;
        tuft(wmesh((float)x, 0.f, (float)z), (float)x, (float)z, .9f + .8f * rnd(), rnd() < .6f ? Col{.55f, .47f, .29f} : Col{.34f, .36f, .25f});
    }
}
static void viaduct(){                                                // snow island: long stone viaduct with round arches + a ramp at each end
    const float z0 = -VEND; float hi = 0.f; for (int i = 0; i <= VN; i++) hi = std::max(hi, (float)Terrain::driveH(VX, z0 + i * VSPAN));
    gViaY = hi + 22.f; const float top = gViaY - 1.f, spring = top - 2.f - VR; const P3 t{1, 0, 0}, n{0, 0, 1};
    const float pz = VSPAN * .5f - VR;                                // half thickness of a pier at the springing
    const Col stone{.55f, .53f, .50f}, stoneD{.40f, .38f, .36f}, stoneL{.64f, .62f, .58f}, road{.84f, .86f, .93f}, cap = SNOW_C;
    auto chunk = [&](float z) -> Mesh& { StoneWall::Chunk c; c.x = VX; c.y = top; c.z = z; c.far = 1500.f; StoneWall::gChunks.push_back(c); return StoneWall::gChunks.back().m; };
    for (int i = 0; i <= VN; i++){
        const float z = z0 + i * VSPAN, gnd = (float)Terrain::driveH(VX, z), base = gnd - 1.5f; Mesh& m = chunk(z);
        { const float bx = VHW + 1.4f, bz = pz + 1.1f; const int nc = std::max(2, (int)((spring - base) / 1.5f));       // tapered pier (batter), laid in courses
          for (int c = 0; c < nc; c++){
            const float f0 = (float)c / nc, f1 = (float)(c + 1) / nc, y0 = base + (spring - base) * f0, y1 = base + (spring - base) * f1;
            const float x0 = bx + (VHW - bx) * f0, x1 = bx + (VHW - bx) * f1, w0 = bz + (pz - bz) * f0, w1 = bz + (pz - bz) * f1, k = .88f + .22f * rnd();
            const Col s = {stone.r * k, stone.g * k, stone.b * k};
            VillageMesh::quad(m, {VX + x0, y0, z - w0}, {VX + x0, y0, z + w0}, {VX + x1, y1, z + w1}, {VX + x1, y1, z - w1}, {1, 0, 0}, s, 2);
            VillageMesh::quad(m, {VX - x0, y0, z - w0}, {VX - x0, y0, z + w0}, {VX - x1, y1, z + w1}, {VX - x1, y1, z - w1}, {-1, 0, 0}, s, 2);
            VillageMesh::quad(m, {VX - x0, y0, z + w0}, {VX + x0, y0, z + w0}, {VX + x1, y1, z + w1}, {VX - x1, y1, z + w1}, {0, 0, 1}, s, 2);
            VillageMesh::quad(m, {VX - x0, y0, z - w0}, {VX + x0, y0, z - w0}, {VX + x1, y1, z - w1}, {VX - x1, y1, z - w1}, {0, 0, -1}, s, 2); } }
        VillageMesh::obox(m, {VX, (spring + top) * .5f, z}, t, n, VHW, (top - spring) * .5f, pz, stone, 2);               // straight shaft above the springing
        blob(m, {VX, gnd, z}, VHW + 3.f, 1.1f, pz + 3.f, cap, cap, 1.f);                                                  // drift banked against the foot
        if (i == VN) break;
        const float zc = z + VSPAN * .5f;
        for (int k = 0; k < 16; k++){
            const float a = 3.14159f * k / 16.f, b = 3.14159f * (k + 1) / 16.f, ca = std::cos(a), cb = std::cos(b), sa = std::sin(a), sb = std::sin(b), RO = VR + .6f;
            const float za = zc - VR * ca, zb = zc - VR * cb, ya = spring + VR * sa, yb = spring + VR * sb;
            for (float sd : {-VHW, VHW}){
                VillageMesh::quad(m, {VX + sd, ya, za}, {VX + sd, yb, zb}, {VX + sd, top, zb}, {VX + sd, top, za}, {sd, 0, 0}, stone, 2);              // spandrel wall
                const float px = sd + (sd > 0 ? .08f : -.08f);                                                                                              // voussoir ring, proud of the wall
                VillageMesh::quad(m, {VX + px, ya, za}, {VX + px, spring + RO * sa, zc - RO * ca}, {VX + px, spring + RO * sb, zc - RO * cb}, {VX + px, yb, zb}, {sd, 0, 0}, (k & 1) ? stoneL : stoneD, 2); }
            VillageMesh::quad(m, {VX - VHW, ya, za}, {VX + VHW, ya, za}, {VX + VHW, yb, zb}, {VX - VHW, yb, zb}, {0, -1, 0}, {.30f, .28f, .27f}, 2);   // soffit
        }
        VillageMesh::obox(m, {VX, top - .15f, zc}, t, n, VHW + .22f, .3f, VSPAN * .5f, stoneL, 2);                       // string course under the parapet
        VillageMesh::obox(m, {VX, top + .45f, zc}, t, n, VHW, .45f, VSPAN * .5f, stone, 2);                              // deck body
        VillageMesh::obox(m, {VX, top + .95f, zc}, t, n, VHW - .3f, .05f, VSPAN * .5f, road, 0);                         // snow on the roadway
        for (float sd : {-1.7f, 1.7f}) VillageMesh::obox(m, {VX + sd, top + 1.f, zc}, t, n, .55f, .02f, VSPAN * .5f - .5f, {.27f, .27f, .30f}, 0);   // wheel tracks
        for (float sd : {-VHW, VHW}){
            VillageMesh::obox(m, {VX + sd * .97f, gViaY + .55f, zc}, t, n, .3f, .55f, VSPAN * .5f, stone, 2);                // stone parapet
            VillageMesh::obox(m, {VX + sd * .97f, gViaY + 1.15f, zc}, t, n, .38f, .08f, VSPAN * .5f, cap, 0);                // snow cap
        }
    }
    for (float dir : {-1.f, 1.f}) for (int k = 0; k < 15; k++){        // ramps: sloped road with solid stone sides and low parapets
        const float za = dir * (VEND + k * 10.f), zb = dir * (VEND + (k + 1) * 10.f), ya = viaDeck(za), yb = viaDeck(zb); Mesh& m = chunk((za + zb) * .5f);
        VillageMesh::quad(m, {VX - VHW, ya, za}, {VX + VHW, ya, za}, {VX + VHW, yb, zb}, {VX - VHW, yb, zb}, {0, 1, 0}, road, 0);
        for (float sd : {-VHW, VHW}){ const float ga = (float)Terrain::driveH(VX + sd, za) - 1.f, gb = (float)Terrain::driveH(VX + sd, zb) - 1.f;
            VillageMesh::quad(m, {VX + sd, ga, za}, {VX + sd, gb, zb}, {VX + sd, yb, zb}, {VX + sd, ya, za}, {sd, 0, 0}, stone, 2);
            VillageMesh::quad(m, {VX + sd, ya, za}, {VX + sd, yb, zb}, {VX + sd, yb + .9f, zb}, {VX + sd, ya + .9f, za}, {sd, 0, 0}, stoneL, 2);
            VillageMesh::quad(m, {VX + sd, ya + .9f, za}, {VX + sd, yb + .9f, zb}, {VX + sd * .9f, yb + 1.0f, zb}, {VX + sd * .9f, ya + 1.0f, za}, {0, 1, 0}, cap, 0); }
    }
}
static void build(){                                                  // call after StoneWall::build()
    int i = 0;
    for (const Terrain::FieldT& f : Terrain::gFields){
        const Frame F{f.x, f.z, std::cos(f.rot), std::sin(f.rot)}; crops(F);
        if (i % 2 == 0) shed(F, -20.f, -13.f);
        for (int k = 0; k < 3; k++){ const P3 p = F.at(22.f, -11.f + k * 5.f + rnd(), 0); if (i % 3 != 1) haystack(p.x, p.z); else bale(p.x, p.z, rnd() * 3.14f); }
        i++;
    }
    if (gDense) dense();
    if (Terrain::gSnowIsle){ viaduct(); winter(); }
    gReeds = gStones = gFoam = 0; if (gShore) shore();
}
} // namespace Farm

// Map 1 "Straight Highway": one dead-straight road (along +Z) with solid guardrails on both sides. The car can never leave the road.
// The road is endless: the car is moved back by a whole number of pattern periods (7200 m), so nobody sees a jump. The road is built 6.4 km behind and 16 km ahead of the 0.5..9 km car zone, so no end is ever in view.
#pragma once
#include <cstring>
#include <GLES3/gl3.h>
#include <vector>
#include <string>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <thread>
#include <unordered_map>
#include <array>
#include <atomic>
#include "car_core.h"
#include "quality.h"
#include "road_cull.h"      // frustum chunk culling helpers
#include "fence.h"
#include "tyre_fx.h"
#include "sun_light.h"   // SunLight::gL = the real sun direction (slope shading of the earth bank)
#include "bridge_render.h" // the Horizon Valley soil texture (BridgeGL::gSoil, assets/soil_det.rgba)
namespace StraightMap {
static const float S0 = -4400.f, LEN = 13600.f, HW = 8.5f, RUNOFF = 2.5f, RAIL = HW + RUNOFF + 0.3f, DL = 9.2f - HW - RUNOFF;        // road length, asphalt half width, inner face of the guardrail, DL = how much closer everything beside the road moved in
// v607: a 2-lane drift road: 12 m wide (one 6 m lane each way, single centre line, red / white kerbs, guardrail 0.3 m outside the asphalt). Everything beside the road (shoulder, bank, trees, lamps, signs, bridge) moved in by DL (was a 18.4 m 4-lane highway).
struct V { float x, y, z; uint8_t r, g, b, a; };
static GLsizei gCount = 0; static std::vector<V> gV; static GLuint gProg = 0, gVao = 0, gVbo = 0; static GLint uVP = -1, uEye = -1, uFog = -1; static bool gBuilt = false;
// ---- road shape: a winding drift centre line x = cx(z), repeating every 7200 m (so the endless wrap never shows a jump) ----
// v101: every bend 1.7x wider than the original (min radius ~61 m -> ~36 m, heading swing up to ~71 deg, road sways up to +-360 m). v609 CARX STREET STYLE: 7 harmonics of the 7200 m tile {amplitude m, cycles per tile, phase} give a road that mixes long fast sweepers (about 2/3 of the road has a radius over 250 m)
// with tight corners (min radius ~61 m, road heading swings up to ~60 deg), so no two bends look alike. Whole cycles per tile = the endless wrap has no jump.
static const double HARM[7][3] = {{117.78,3,5.676},{104.52,5,5.360},{84.00,7,5.694},{32.28,9,5.053},{59.11,12,2.281},{38.64,16,0.707},{27.37,21,4.489}};
// v104 HAIRPINS: at 4 calm places per 7200 m tile the road swings out sideways and curls back in a tight sideways "U" (three circular arcs of radius HP_R: turn in to HP_AL, turn back through the tip to -HP_AL, turn out to straight).
// Heading reaches about 82 deg on the flanks (heading swing 164 deg round the tip), the road returns exactly to its own centre line, and the 4 pieces repeat every 7200 m like everything else. Sign + = tip to the player's left, - = right.
// Set NHP-style list empty (HPS all 0) to switch them off.
static const int NHP = 4; static const double HPZ[NHP] = {955.0, 2540.0, 4160.0, 5590.0}, HPS[NHP] = {-1.0, -1.0, 1.0, -1.0}; static const double HP_R = 45.0, HP_AL = 1.4311699866353502;
static double hpA(){ return HP_R * std::sin(HP_AL); }
static void hpEval(double t, double& x, double& sl){     // t = metres along z from the start of one hairpin (0 .. 4a): lateral shift x and slope dx/dz
    const double a = hpA(), R = HP_R, ca = std::cos(HP_AL);
    if (t < a){ const double q = t / R, r = std::sqrt(1.0 - q * q); x = R * (1.0 - r); sl = q / r; }
    else if (t < 3.0 * a){ const double q = (t - 2.0 * a) / R, r = std::sqrt(1.0 - q * q); x = R * (1.0 + r - 2.0 * ca); sl = -q / r; }
    else { const double q = (4.0 * a - t) / R, r = std::sqrt(1.0 - q * q); x = R * (1.0 - r); sl = -q / r; }
}
static double hpX(double z){ double r = 0; for (int i = 0; i < NHP; i++){ double t = std::fmod(z - HPZ[i], 7200.0); if (t < 0) t += 7200.0; if (t < 4.0 * hpA()){ double x, sl; hpEval(t, x, sl); r += HPS[i] * x; } } return r; }
static double hpS(double z){ double r = 0; for (int i = 0; i < NHP; i++){ double t = std::fmod(z - HPZ[i], 7200.0); if (t < 0) t += 7200.0; if (t < 4.0 * hpA()){ double x, sl; hpEval(t, x, sl); r += HPS[i] * sl; } } return r; }
// v122 SLALOM ZONES: now and then (2 of the 4 collision zones, 750 m each) the road snakes left-right like a slalom: 3 smooth S-sweeps of +-SL_A m, one every SL_LAM m. The sweeps fade in and out
// with a sin^2 envelope, so the road joins the normal centre line with the same position AND heading (no kink). Min radius about 90 m. Set SL_A = 0 to switch the slalom off.
// SLZ = start z of each slalom (the collision zones are 250 m long and start at 1200 + k * 1800; each slalom is centred on one). Same formula in the shader (slf) and in the Java map (StraightHud.slX).
static const int NSL = 2; static const double SLZ[NSL] = {2750.0, 6350.0}; static const double SL_LEN = 750.0, SL_A = 20.0, SL_LAM = 250.0;
static double slX(double z){ double r = 0; for (int i = 0; i < NSL; i++){ double t = std::fmod(z - SLZ[i], 7200.0); if (t < 0) t += 7200.0; if (t < SL_LEN){ const double e = std::sin(3.141592653589793 * t / SL_LEN); r += SL_A * e * e * std::sin(6.283185307179586 * t / SL_LAM); } } return r; }
static double slS(double z){ double r = 0; for (int i = 0; i < NSL; i++){ double t = std::fmod(z - SLZ[i], 7200.0); if (t < 0) t += 7200.0; if (t < SL_LEN){ const double P = 3.141592653589793, W = 6.283185307179586, e = std::sin(P * t / SL_LEN), de = (P / SL_LEN) * std::sin(2.0 * P * t / SL_LEN);
        r += SL_A * (de * std::sin(W * t / SL_LAM) + e * e * (W / SL_LAM) * std::cos(W * t / SL_LAM)); } } return r; }
static double cx(double z){ const double T = 6.283185307179586 / 7200.0; double r = 0; for (int i = 0; i < 7; i++) r += HARM[i][0] * std::sin(T * HARM[i][1] * z + HARM[i][2]); return r + hpX(z) + slX(z); }
static double cdx(double z){ const double T = 6.283185307179586 / 7200.0; double r = 0; for (int i = 0; i < 7; i++) r += HARM[i][0] * T * HARM[i][1] * std::cos(T * HARM[i][1] * z + HARM[i][2]); return r + hpS(z) + slS(z); }
// v625 UNDULATING ROAD: the whole world (road, ground, rails, scenery) is lifted by hy(z), a smooth hill profile with whole cycles per 7200 m tile (so the endless wrap has no jump).
// {amplitude m, cycles per tile, phase}: long swells (+-9 m) + shorter crests; steepest grade about 8 %. HILLS = false gives the old flat road back.
static const bool HILLS = true;
static const double HYH[4][3] = {{9.0,2,0.7},{6.0,4,3.9},{3.5,9,2.2},{1.5,17,5.1}};
static double hy(double z){ if (!HILLS) return 0.0; const double T = 6.283185307179586 / 7200.0; double r = 0; for (int i = 0; i < 4; i++) r += HYH[i][0] * std::sin(T * HYH[i][1] * z + HYH[i][2]); return r; }
static double heading(double z){ return std::atan2(cdx(z), 1.0); }       // car heading that follows the road (0 = +Z)
static void nrm(double z, float& nx, float& nz){ const double d = cdx(z), l = std::sqrt(1.0 + d * d); nx = (float)(1.0 / l); nz = (float)(-d / l); }   // unit normal, points to the right of the driving direction
static void vtx(float x, float y, float z, uint8_t r, uint8_t g, uint8_t b, uint8_t soil = 0){ gV.push_back({x, y + (float)hy(z), z, r, g, b, soil}); }   // soil: 0 = none, 255 = full earth texture
static void sh(uint8_t& c, float k){ c = (uint8_t)std::min(255.f, c * k); }
// a strip along the road between lateral offsets a..b at heights ya..yb (flat, or a vertical wall when a == b)
static void ribbon(float a, float b, float ya, float yb, float z0, float z1, float ds, uint8_t r, uint8_t g, uint8_t bl, float k = 1.f){
    sh(r, k); sh(g, k); sh(bl, k);
    for (float z = z0; z < z1; z += ds){
        float n0x, n0z, n1x, n1z; nrm(z, n0x, n0z); nrm(z + ds, n1x, n1z);
        const float c0 = (float)cx(z), c1 = (float)cx(z + ds), z2 = z + ds;
        const float ax = c0 + n0x * a, az = z + n0z * a, bx = c0 + n0x * b, bz = z + n0z * b, cxx = c1 + n1x * b, cz = z2 + n1z * b, dx = c1 + n1x * a, dz = z2 + n1z * a;
        vtx(ax, ya, az, r, g, bl); vtx(bx, yb, bz, r, g, bl); vtx(cxx, yb, cz, r, g, bl);
        vtx(ax, ya, az, r, g, bl); vtx(cxx, yb, cz, r, g, bl); vtx(dx, ya, dz, r, g, bl);
    }
}
// v104: adaptive piece length: the longest L (maxL, halved down to minL) for which the centre line and the hills stay within tol of a straight chord (steep hairpin flanks need 1-2 m pieces)
static float adaptStep(float z, float tol, float maxL, float minL){
    for (float L = maxL; L > minL * 0.99f; L *= 0.5f){ double d = 0.0; for (int k = 1; k < 4; k++){ const double t = k * 0.25; d = std::max(d, std::fabs(cx(z + L * t) - (cx(z) + (cx(z + L) - cx(z)) * t))); d = std::max(d, 2.5 * std::fabs(hy(z + L * t) - (hy(z) + (hy(z + L) - hy(z)) * t))); } if (d < tol) return L; }
    return minL;
}
// guardrail strips: 8 m pieces in bends, one 16 m piece where the road is nearly straight (fewer triangles, same look)
static float roadStep(float z){
    for (float L = 32.f; L > 1.f; L *= 0.5f){ double d = 0.0; for (int k = 1; k < 4; k++){ const double t = k * 0.25; d = std::max(d, std::fabs(cx(z + L * t) - (cx(z) + (cx(z + L) - cx(z)) * t))); } for (int k = 1; k < 4; k++){ const double t = k * 0.25; d = std::max(d, std::fabs(hy(z + L * t) - (hy(z) + (hy(z + L) - hy(z)) * t))); } if (d < 0.10 && z + L <= LEN) return L; }
    return 1.f;
}
static void railRibbon(float a, float b, float ya, float yb, uint8_t r, uint8_t g, uint8_t bl){
    for (float z = S0; z < LEN; ){ const float L = roadStep(z); ribbon(a, b, ya, yb, z, z + L, L, r, g, bl); z += L; }
}
// a small box standing beside the road, turned to follow it (posts, lamps, markers)
static void obox(float z, float off, float hw, float y0, float y1, float hl, uint8_t r, uint8_t g, uint8_t b){
    float nx, nz; nrm(z, nx, nz); const double d = cdx(z), l = std::sqrt(1.0 + d * d); const float tx = (float)(d / l), tz = (float)(1.0 / l);
    const float mx = (float)cx(z) + nx * off, mz = z + nz * off; float X[4], Z[4];
    const float sx[4] = {-1, 1, 1, -1}, sz[4] = {-1, -1, 1, 1};
    for (int i = 0; i < 4; i++){ X[i] = mx + nx * hw * sx[i] + tx * hl * sz[i]; Z[i] = mz + nz * hw * sx[i] + tz * hl * sz[i]; }
    uint8_t R = r, G = g, B = b; sh(R, 1.f);
    vtx(X[0],y1,Z[0],R,G,B); vtx(X[1],y1,Z[1],R,G,B); vtx(X[2],y1,Z[2],R,G,B); vtx(X[0],y1,Z[0],R,G,B); vtx(X[2],y1,Z[2],R,G,B); vtx(X[3],y1,Z[3],R,G,B);
    const float kk[4] = {0.65f, 0.8f, 0.9f, 0.8f};
    for (int i = 0; i < 4; i++){ const int j = (i + 1) & 3; uint8_t R2 = r, G2 = g, B2 = b; sh(R2, kk[i]); sh(G2, kk[i]); sh(B2, kk[i]);
        vtx(X[i],y0,Z[i],R2,G2,B2); vtx(X[j],y0,Z[j],R2,G2,B2); vtx(X[j],y1,Z[j],R2,G2,B2); vtx(X[i],y0,Z[i],R2,G2,B2); vtx(X[j],y1,Z[j],R2,G2,B2); vtx(X[i],y1,Z[i],R2,G2,B2); }
}
static float rnd(uint32_t& s){ s = s * 1664525u + 1013904223u; return (s >> 8) / 16777216.f; }
// v607 EARTH BANK: a gently raised, soil-coloured bank on the LEFT of the road (as the player sees it), starting just outside the guardrail posts, like the video.
// The camera looks along +Z with its right vector = -X, so the player's left is +X (MSIDE = +1). Set MSIDE to -1 to put the bank on the other side.
// Crest 0.4 .. 1.3 m above the grass (wavy along the road), flat-ish top ~17 m from the centre line, eases back into the grass by 36 m. Periods divide 7200 m, so the endless wrap never jumps.
static const float MSIDE = 1.f;
static const float LAND_W = 40.f;   // v620: ground on each side of the road, in metres from the asphalt edge; nothing beyond it
// v610: NO TREES, NO GRASS. true = no trees, tufts, bushes, flowers or forest line; the ground is bare dry earth instead of green grass. Set to false to bring the greenery back.
static const bool NO_GREEN = true;
// v102: EARTH_GROUND = false removes the yellow-brown soil beside the road: ground and bank are plain green grass colour (no soil texture). true = the old bare dry earth. Trees / tufts stay off (NO_GREEN).
static const bool EARTH_GROUND = true;   // v118: true again: dry soil texture (the Horizon Valley soil picture) on the ground on BOTH sides of the road, no plain green
// v103: SAND_GROUND = true puts light beach sand beside the road (ground + left bank, flat sand colour, no soil texture). false = green grass again.
static const bool SAND_GROUND = false;   // v105: back to green (was sand)
// v611: FLAT = true removes the raised earth on both sides (the earth bank and the far hills): the ground is completely flat. Set to false to bring them back.
static const bool FLAT = true;
// v612: LEFT_BANK = true brings back ONLY the raised earth bank on the player's LEFT (the far hills stay off). BANK_K scales its height: 1 = old 0.4..1.3 m, 2 = about 0.8..2.6 m (like the video). Lower BANK_K for a smaller bank.
// v616 ROAD LOOK: ROAD_WET 0..1 = damp / wet tarmac (darker, puddles that mirror the sky), ROAD_DUST 0..1 = dust and dirt blown to the road edges (0 = off for both).
static const float ROAD_WET = 0.1f, ROAD_DUST = 0.15f;
static const bool LEFT_BANK = true; static const float BANK_K = 5.0f;   // v117: BANK_K = 0 -> no raised earth on the left at all: the ground there is as low and flat as everywhere else (the fence, trees and shoulder stay, at ground level). Old look: 5.0 (crest about 2 .. 6.5 m)
static float sm01(float a, float b, float x){ const float t = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return t * t * (3.f - 2.f * t); }
static float moundA(float z){ const float T = 6.2831853f; const float a = 0.90f + 0.08f * std::sin(T * z / 360.f) + 0.04f * std::sin(T * z / 100.f + 1.f); return BANK_K * a; }   // v119: crest about 3.9 .. 5.1 m; crest height, 0 at the sea crossings
// cross-section 0..1 by distance d from the road centre: the toe starts 3 m further left than before (14.7 m), a long soft S-slope climbs to the crest at 28 m, then eases back down by 46 m
static float moundP(float d){ return sm01(14.7f, 28.f, d) * (1.f - sm01(33.f, 46.f, d)); }
static const int BANK_N = 10; static const float BANK_D[BANK_N] = {14.7f, 17.f, 19.5f, 22.f, 24.5f, 28.f, 33.f, 37.f, 41.5f, 46.f};   // cross points of the bank mesh
static float moundY(float d, float z){ return -0.40f + moundP(d) * (moundA(z) + 0.05f); }                                                                          // surface height (-0.40 = hidden under the grass at -0.35)
static void mound(){
    float ZS = 32.f;
    auto vert = [&](float z, float d){
        float nx, nz; nrm(z, nx, nz); const float off = MSIDE * d, x = (float)cx(z) + nx * off, zz = z + nz * off;
        const float e = EARTH_GROUND ? 1.f - sm01(16.f - DL, 24.f - DL, d) : 0.f, m = 0.93f + 0.09f * std::sin(6.2831853f * z / 180.f + d * 0.35f);            // e: 1 = bare earth near the road, 0 = grass
        const bool band = ((int)std::floor(z / 300.f)) & 1; const float gr = SAND_GROUND ? (band ? 208.f : 218.f) : EARTH_GROUND ? (band ? 146.f : 154.f) : (band ? 84.f : 94.f), gg = SAND_GROUND ? (band ? 184.f : 194.f) : EARTH_GROUND ? (band ? 124.f : 132.f) : (band ? 130.f : 140.f), gb = SAND_GROUND ? (band ? 136.f : 146.f) : EARTH_GROUND ? (band ? 94.f : 100.f) : (band ? 66.f : 72.f);
        const float r = (gr + (124.f - gr) * e) * m, g = (gg + (104.f - gg) * e) * m, b = (gb + (80.f - gb) * e) * m;
        const float so = !EARTH_GROUND ? 0.f : NO_GREEN ? 120.f + 110.f * e : (30.f + 200.f * e) * (1.f - sm01(26.f - DL, 34.f - DL, d));
        vtx(x, moundY(d, z), zz, (uint8_t)std::min(255.f, r), (uint8_t)std::min(255.f, g), (uint8_t)std::min(255.f, b), (uint8_t)so);
    };
    for (float z = S0; z < LEN; z += ZS){
        ZS = adaptStep(z, 0.35f, 32.f, 1.f);
        if (moundA(z) < 0.04f && moundA(z + ZS) < 0.04f) continue;
        for (int i = 0; i < BANK_N - 1; i++){ const float d0 = BANK_D[i], d1 = BANK_D[i + 1]; vert(z, d0); vert(z, d1); vert(z + ZS, d1); vert(z, d0); vert(z + ZS, d1); vert(z + ZS, d0); }
    }
}
// ---- scenery: grass tufts, flowers, bushes, hills with a forest line, overpasses, direction signs, power poles. Everything repeats every 7200 m. ----
static void tuft(float x, float z, float h, float w, float a, uint8_t r, uint8_t g, uint8_t b, float yb = 0.f){
    const float dx = std::cos(a) * w, dz = std::sin(a) * w;
    vtx(x - dx, -0.35f + yb, z - dz, r * 0.7f, g * 0.7f, b * 0.7f); vtx(x + dx, -0.35f + yb, z + dz, r * 0.7f, g * 0.7f, b * 0.7f); vtx(x + dz * 0.8f, -0.35f + yb + h, z - dx * 0.8f, r, g, b);
}
static float hillH(float z, int side, int k){
    const float u = 6.2831853f * std::fmod(z + 14400.f, 7200.f) / 7200.f, p = side * 1.7f + k * 2.3f;
    const float v = 0.55f + 0.25f * std::sin(u * 5 + p) + 0.14f * std::sin(u * 13 + p * 2.1f) + 0.06f * std::sin(u * 37 + p * 0.7f);
    return (k == 0 ? 55.f : 190.f) * v;
}
static std::vector<V> gD; static std::vector<GLint> gDStart; static const float DCH = 100.f;   // near-only detail (grass, flowers, bushes), stored by 100 m chunks
static void scenery(){
    std::vector<std::vector<V>> chunk((size_t)((LEN - S0) / DCH) + 1);
    for (float off = -7200.f; off < LEN; off += 7200.f){
        uint32_t sd = 9001u;
        if (!NO_GREEN) for (float z0 = 0.f; z0 < 7200.f; z0 += 1.1f) for (int s = -1; s <= 1; s += 2){
            const float z = z0 + off, lat = s * (11.5f - DL + rnd(sd) * rnd(sd) * 28.f), x = (float)cx(z) + lat, h = 0.18f + rnd(sd) * 0.4f, a = rnd(sd) * 6.28f, k = rnd(sd), fl = rnd(sd);
            if (z < S0 || z >= LEN) continue;
            const size_t mark = gV.size(); const float yb = (s == (int)MSIDE) ? std::max(0.f, moundY(std::fabs(lat), z) + 0.34f) : 0.f;   // v607: grass sits on the earth bank
            for (int i = 0; i < 3; i++) tuft(x + (i - 1) * 0.16f, z + (i & 1) * 0.2f, h * (1.f - 0.18f * i), 0.09f, a + i * 2.1f, (uint8_t)(88 + 55 * k), (uint8_t)(138 + 30 * k), 62, yb);
            if (fl < 0.07f) tuft(x + 0.3f, z, h + 0.15f, 0.07f, a, 235, fl < 0.035f ? 210 : 235, fl < 0.035f ? 60 : 230, yb);
            if (fl > 0.965f){ const float bx = x + s * 2.f; for (int i = 0; i < 26; i++){ const float aa = rnd(sd) * 6.28f, rr = rnd(sd) * 0.9f; tuft(bx + std::cos(aa) * rr, z + std::sin(aa) * rr, 1.15f - rr * 0.7f + rnd(sd) * 0.25f, 0.42f, rnd(sd) * 6.28f, (uint8_t)(48 + rnd(sd) * 30), (uint8_t)(92 + rnd(sd) * 35), 44, yb); } }
            std::vector<V>& c = chunk[(size_t)((z - S0) / DCH)]; c.insert(c.end(), gV.begin() + mark, gV.end()); gV.resize(mark);
        }
    }
    gD.clear(); gDStart.clear(); for (auto& c : chunk){ gDStart.push_back((GLint)gD.size()); gD.insert(gD.end(), c.begin(), c.end()); } gDStart.push_back((GLint)gD.size());
    const float ST_ = 40.f;
    for (int s = -1; s <= 1; s += 2){
        if (!FLAT) for (int k = 0; k < 2; k++){
            const float d0 = k == 0 ? 190.f : 520.f, d1 = k == 0 ? 330.f : 900.f, d2 = d1 + (k == 0 ? 130.f : 320.f);
            for (float z = S0 - 400.f; z < LEN + 400.f; z += ST_){
                const float c0 = (float)cx(z), c1 = (float)cx(z + ST_), f0 = 1.f, f1 = 1.f, h0 = hillH(z, s, k) * f0 - 0.34f * (1.f - f0), h1 = hillH(z + ST_, s, k) * f1 - 0.34f * (1.f - f1);
                const int R = NO_GREEN ? (k == 0 ? 128 : 136) : (k == 0 ? 74 : 96), G = NO_GREEN ? (k == 0 ? 110 : 120) : (k == 0 ? 112 : 128), B = NO_GREEN ? (k == 0 ? 88 : 108) : (k == 0 ? 66 : 128);
                auto quad = [&](float da, float db, float ya0, float ya1, float yb0, float yb1, float m){
                    vtx(c0 + s * da, ya0, z, R * m, G * m, B * m); vtx(c0 + s * db, yb0, z, R * m, G * m, B * m); vtx(c1 + s * db, yb1, z + ST_, R * m, G * m, B * m);
                    vtx(c0 + s * da, ya0, z, R * m, G * m, B * m); vtx(c1 + s * db, yb1, z + ST_, R * m, G * m, B * m); vtx(c1 + s * da, ya1, z + ST_, R * m, G * m, B * m); };
                const float m = 0.94f + 0.12f * std::sin(6.2831853f * z / 360.f + k);
                quad(d0, d1, -0.34f, -0.34f, h0, h1, m); quad(d1, d2, h0, h1, -0.34f, -0.34f, m * 0.8f);
            }
        }
        uint32_t sd = 555u + s;   // forest line at the foot of the near hills
        if (!NO_GREEN) for (float z0 = 0.f; z0 < 7200.f; z0 += 5.f){
            const float lat = 125.f + rnd(sd) * 75.f, h = 7.f + rnd(sd) * 8.f, k = rnd(sd);
            for (float off = -7200.f; off < LEN; off += 7200.f){ const float z = z0 + off; if (z < S0 || z >= LEN) continue; const float x = (float)cx(z) + s * lat;
                for (int i = 0; i < 2; i++) tuft(x, z, h, h * 0.26f, i * 1.5708f + k, (uint8_t)(36 + 28 * k), (uint8_t)(80 + 30 * k), 48); }
        }
    }
}
// v613 CHEVRON WARNING SIGNS (like the video): in every bend a row of black boards with yellow arrows stands on the OUTSIDE of the curve, every 12 m, facing the driver and pointing the way the road turns.
// Bend side: x grows towards the player's LEFT (+n), so cdx rising = left bend = boards on the right, arrows point left. CHEV_R = bends tighter than this radius (m) get signs.
static const bool CHEVRONS = true; static const float CHEV_R = 220.f, CHEV_STEP = 14.f, CHEV_OFF = RAIL + 1.0f;
static void chevrons(){
    if (!CHEVRONS) return;
    const uint8_t YR = 255, YG = 214, YB = 12;
    for (float z = S0 + 6.f; z < LEN; z += CHEV_STEP){
        const double d = cdx(z), l = std::sqrt(1.0 + d * d), k = (cdx(z + 0.5) - cdx(z - 0.5)) / (l * l * l);
        if (std::fabs(k) < 1.0 / CHEV_R) continue;
        const float sgn = k > 0 ? 1.f : -1.f, off = -sgn * CHEV_OFF;                 // outside of the bend; arrows point to +sgn (towards the inside)
        float nx, nz; nrm(z, nx, nz); const float tx = (float)(d / l), tz = (float)(1.0 / l);
        const float px = (float)cx(z) + nx * off, pz = z + nz * off;
        const float base = (off > 0.f && LEFT_BANK) ? std::max(-0.35f, moundY(std::fabs(off), z)) : -0.35f;
        const float K = 1.2f, W = 1.0f, H = 0.7f, yc = base + 1.8f + H * K;
        obox(z, off, 0.05f, -0.35f, yc - H * K, 0.05f, 150, 154, 160);                      // post
        // a point on the board: s along the arrow direction, v up, q = metres towards the driver (layers on top of each other)
        auto P = [&](float s, float v, float q, uint8_t r, uint8_t g, uint8_t b){ vtx(px + nx * sgn * s * K - tx * q, yc + v * K, pz + nz * sgn * s * K - tz * q, r, g, b); };
        auto Q = [&](float s0, float v0, float s1, float v1, float s2, float v2, float s3, float v3, float q, uint8_t r, uint8_t g, uint8_t b){
            P(s0, v0, q, r, g, b); P(s1, v1, q, r, g, b); P(s2, v2, q, r, g, b); P(s0, v0, q, r, g, b); P(s2, v2, q, r, g, b); P(s3, v3, q, r, g, b); };
        Q(-W - 0.05f, -H - 0.05f, W + 0.05f, -H - 0.05f, W + 0.05f, H + 0.05f, -W - 0.05f, H + 0.05f, 0.03f, YR, YG, YB);      // thin yellow rim
        Q(-W, -H, W, -H, W, H, -W, H, 0.06f, 18, 18, 20);                                                                       // black board
        const float a = 0.2f, tk = 0.28f, h = 0.58f;
        for (int c = 0; c < 3; c++){ const float cc = -0.46f + 0.6f * c;                                                      // three yellow arrows <<<
            Q(cc - a, h, cc + a, 0.f, cc + a - tk, 0.f, cc - a - tk, h, 0.09f, YR, YG, YB);
            Q(cc + a, 0.f, cc - a, -h, cc - a - tk, -h, cc + a - tk, 0.f, 0.09f, YR, YG, YB); }
    }
}
// WHITE WELDED-MESH FENCE on top of the left bank. The panel is one flat strip; the shader cuts out the wires (vertex alpha 6, red = height 0..1).
static const float FEN_D = 16.6f, FEN_H = 4.6f, FEN_STEP = 5.0f;
// height of the DRAWN bank (the coarse mesh: 32 m rows, straight between the cross points 14 and 22) under the fence
static float bankAt(float d, float z){   // the bank surface at distance d, interpolated between the same cross points the mound mesh uses
    for (int i = 0; i < BANK_N - 1; i++){ const float lo = BANK_D[i], hi = BANK_D[i + 1]; if (d <= hi){ const float u = std::min(1.f, std::max(0.f, (d - lo) / (hi - lo))); return moundY(lo, z) * (1.f - u) + moundY(hi, z) * u; } }
    return moundY(BANK_D[BANK_N - 1], z);
}
static float bankY(float z){ return bankAt(FEN_D, z); }
// earth heaped along the foot of the fence (flag 11, red = how solid: the shader tears the thin edges into a ragged line)
static void fenceSoil(float z0, float z1){
    static const float OFF[5] = {-1.0f, -0.45f, 0.f, 0.45f, 1.0f}, UP[5] = {0.02f, 0.10f, 0.22f, 0.10f, 0.02f}; static const uint8_t K[5] = {0, 170, 255, 170, 0};
    auto vert = [&](float z, int i){ float nx, nz; nrm(z, nx, nz); const float d = FEN_D + OFF[i], off = MSIDE * d, lump = 1.f + 0.35f * std::sin(6.2831853f * z / 7.2f) * std::sin(6.2831853f * z / 3.0f + 1.f);
        vtx((float)cx(z) + nx * off, bankAt(d, z) + UP[i] * lump, z + nz * off, K[i], 0, 0, 11); };
    const int n = std::max(1, (int)std::ceil((z1 - z0) / 1.5f));
    for (int j = 0; j < n; j++){ const float a = z0 + (z1 - z0) * j / n, b = z0 + (z1 - z0) * (j + 1) / n;
        for (int i = 0; i < 4; i++){ vert(a, i); vert(a, i + 1); vert(b, i + 1); vert(a, i); vert(b, i + 1); vert(b, i); } }
}
static const bool MESH_FENCE = true;   // true = bring the wire-mesh fence (and the earth heaped at its foot) back
static void meshFence(){
    if (!LEFT_BANK || !MESH_FENCE) return;
    float L = FEN_STEP;
    for (float z = S0; z < LEN; z += L){
        L = adaptStep(z, 0.12f, 10.f, 0.6f);   // 10 m panels, 5 m in tight bends
        const float z1 = z + L, off = MSIDE * FEN_D;
        float ax, az, bx, bz; nrm(z, ax, az); nrm(z1, bx, bz);
        const float x0 = (float)cx(z) + ax * off, q0 = z + az * off, x1 = (float)cx(z1) + bx * off, q1 = z1 + bz * off;
        const float y0 = bankY(z) - 0.08f, y1 = bankY(z1) - 0.08f;   // sunk a little so no gap shows
        fenceSoil(z, z1);
        vtx(x0, y0, q0, 0, 0, 0, 6); vtx(x1, y1, q1, 0, 0, 0, 6); vtx(x1, y1 + FEN_H, q1, 255, 0, 0, 6);
        vtx(x0, y0, q0, 0, 0, 0, 6); vtx(x1, y1 + FEN_H, q1, 255, 0, 0, 6); vtx(x0, y0 + FEN_H, q0, 255, 0, 0, 6);
    }
}
// =====================================================================================================================================
// v108 NEW PINE FOREST (alpha-test texture cards, no tree geometry): every tree is only two crossed flat cards (X shape, 12 vertices) that show ONE procedurally painted pine
// picture (transparent between the branches, the shader discards those pixels). Planted thickly in several rows on both sides of the road, behind the guardrail / fence.
// Independent from the old tree code (NO_GREEN still switches the old trees / tufts off). PINES = false removes the whole forest.
// =====================================================================================================================================
static const bool PINES = true;
static std::vector<uint8_t> gPPix; static std::atomic<int> gPReady(0); static int gPW = 512, gPH = 1024;   // pine pictures are painted by a background thread (a few seconds on a phone) so loading / driving never stalls
static std::vector<float> gP; static std::vector<GLint> gPStart; static GLuint gPProg = 0, gPVao = 0, gPVbo = 0, gPTex = 0, gPTpl = 0; static const float PCH = 100.f; static const int PINE_VARS = 4, PINE_LAYERS = 24;   // gP = one instance per tree: x, y(foot), z, height, half width, yaw, texture layer, tint (negative = mirrored)
static float hsh(int x, int y, int s){ uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h & 0xFFFF) / 65535.f; }
static float vnz(float x, float y, int s){ const int ix = (int)std::floor(x), iy = (int)std::floor(y); float fx = x - ix, fy = y - iy; fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
    const float a = hsh(ix, iy, s), b = hsh(ix + 1, iy, s), c = hsh(ix, iy + 1, s), d = hsh(ix + 1, iy + 1, s); return (a * (1.f - fx) + b * fx) * (1.f - fy) + (c * (1.f - fx) + d * fx) * fy; }
// v28 REAL PINE / CONIFER picture, W x H RGBA: a straight reddish-brown trunk with whorls of drooping branches, each carrying fine dark-green needles (thin strokes, so the
// card is see-through between the needles and branches). var 0..3: slightly different crown width / lean / greens. Layers 0..3 = lighter (more see-through) for the 6-card tree close by, 4..7 = fuller for the single far card.
static void genConifer(std::vector<uint8_t>& px, int W, int H, int layer){
    const int var = layer % 4; const bool dense = layer >= 4;
    uint32_t rs = 1234567u + (uint32_t)var * 7919u + (dense ? 0u : 333u); auto R = [&](){ rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 16777216.f; };
    const float k = H / 1024.f; std::vector<float> C((size_t)W * H * 3, 0.f), A((size_t)W * H, 0.f);
    auto blob = [&](float x, float y, float rad, float r, float g, float b){
        const int x0 = std::max(0, (int)std::floor(x - rad - 1.f)), x1 = std::min(W - 1, (int)std::ceil(x + rad + 1.f)), y0 = std::max(0, (int)std::floor(y - rad - 1.f)), y1 = std::min(H - 1, (int)std::ceil(y + rad + 1.f));
        for (int yy = y0; yy <= y1; yy++) for (int xx = x0; xx <= x1; xx++){
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y, cov = std::min(1.f, std::max(0.f, rad + 0.5f - std::sqrt(dx * dx + dy * dy))); if (cov <= 0.f) continue;
            const size_t i = (size_t)yy * W + xx; C[i * 3] = r * cov + C[i * 3] * (1.f - cov); C[i * 3 + 1] = g * cov + C[i * 3 + 1] * (1.f - cov); C[i * 3 + 2] = b * cov + C[i * 3 + 2] * (1.f - cov); A[i] = cov + A[i] * (1.f - cov);
        }
    };
    auto stroke = [&](float x0, float y0, float x1, float y1, float rad, float r, float g, float b){
        const float dx = x1 - x0, dy = y1 - y0, l = std::sqrt(dx * dx + dy * dy); const int n = std::max(1, (int)(l / std::max(0.5f, rad * 0.8f)));
        for (int i = 0; i <= n; i++){ const float t = (float)i / n; blob(x0 + dx * t, y0 + dy * t, rad, r, g, b); }
    };
    static const float WID[4] = {1.f, 0.92f, 1.08f, 0.96f}, LEAN[4] = {0.f, 3.f, -3.f, 1.5f}, TG[4] = {1.f, 0.94f, 1.06f, 0.98f};
    const float cx = W * 0.5f, top = H * 0.05f, foot = (float)(H - 1), crownTop = H * 0.05f, crownBot = H * 0.86f;
    // trunk
    for (float y = foot; y > top + H * 0.04f; y -= 1.f){
        const float t = (foot - y) / (foot - top), rad = (17.f - 14.f * std::pow(t, 0.7f) + 12.f * std::max(0.f, 1.f - t * 14.f)) * k * 0.78f, x = cx + std::sin(t * 5.f + var) * 5.f * k * 0.5f;
        for (int xx = (int)(x - rad); xx <= (int)(x + rad); xx++){ if (xx < 0 || xx >= W) continue; const float u = (xx + 0.5f - x) / std::max(1.f, rad); if (std::fabs(u) > 1.f) continue;
            const float v = (0.62f + 0.75f * vnz(xx / (2.2f * k), y / (14.f * k), 81 + var)) * (0.40f + 0.62f * std::sqrt(std::max(0.f, 1.f - u * u)) - 0.10f * u);   // v49: round trunk - cylinder shading
            const size_t i = (size_t)(int)y * W + xx; C[i * 3] = 104.f * v; C[i * 3 + 1] = 70.f * v; C[i * 3 + 2] = 48.f * v; A[i] = 1.f; }
    }
    const int tiers = dense ? 28 : 20;
    auto branch = [&](float y0, float ang, float len, float droop, float sc){
        float x = cx, y = y0; const int n = std::max(2, (int)(len / (2.7f * k)));
        for (int i = 0; i < n; i++){
            const float t = (float)i / n, a = ang + droop * t, px_ = x, py_ = y; x += std::cos(a) * 2.7f * k; y += std::sin(a) * 2.7f * k;
            stroke(px_, py_, x, y, std::max(0.9f, 1.7f * k * (1.f - 0.6f * t)), 78.f, 54.f, 38.f);
            if (i < 2) continue;
            const float taper = std::pow(1.f - t, 0.6f);
            for (int q = 0; q < 3; q++){
                if (R() < (dense ? 0.20f : 0.42f)) continue;
                const float nl = (13.f + 9.f * R()) * k * sc * (0.5f + 0.5f * taper), na = a + (R() * 2.6f - 1.3f), lit = R() * 0.5f + (std::sin(na) < 0.f ? 0.24f : 0.f);
                stroke(x, y, x + std::cos(na) * nl, y + std::sin(na) * nl, 0.62f * k, (24.f + 40.f * lit) * TG[var], 58.f + 70.f * lit, 30.f + 20.f * lit);
            }
        }
    };
    for (int ti = 0; ti < tiers; ti++){
        const float t = (float)ti / (tiers - 1), y = crownTop + 15.f * k + (crownBot - crownTop - 15.f * k) * t;
        float reach = (std::sin(3.14159f * std::min(1.f, t * 1.15f) * 0.9f) * 0.55f + 0.45f * t) * W * 0.40f * WID[var] + 10.f * k; reach *= 0.88f + 0.17f * R();
        for (int side = -1; side <= 1; side += 2) for (int r = 0; r < 2; r++){
            const float ang = side > 0 ? (-8.f + (R() * 16.f - 6.f)) * 0.0174533f : (188.f - (R() * 16.f - 6.f)) * 0.0174533f;
            const float L = reach * (0.55f + 0.5f * R()) * (r == 0 ? 1.f : 0.7f), yy = y + (R() * 14.f - 7.f) * k + LEAN[var] * (t - 0.5f);
            branch(yy, ang, L, (side > 0 ? 1.f : -1.f) * (0.3f + 0.6f * R()), 1.f - 0.3f * t);
        }
    }
    for (int i = 0; i < (dense ? 40 : 22); i++){   // top shoot
        const float a = -2.2f + 1.3f * R(), l = (9.f + 8.f * R()) * k, x = cx + (R() * 4.f - 2.f) * k, y = crownTop + R() * 30.f * k;
        stroke(x, y, x + std::cos(a) * l, y + std::sin(a) * l, 0.7f * k, 50.f, 110.f, 50.f);
    }
    px.assign((size_t)W * H * 4, 0);
    for (size_t i = 0; i < (size_t)W * H; i++){
        const float a = std::min(1.f, A[i]); uint8_t* p = &px[i * 4];
        if (a < 0.02f){ p[0] = 40; p[1] = 90; p[2] = 40; p[3] = 0; continue; }
        p[0] = (uint8_t)std::min(255.f, C[i * 3] / a); p[1] = (uint8_t)std::min(255.f, C[i * 3 + 1] / a); p[2] = (uint8_t)std::min(255.f, C[i * 3 + 2] / a); p[3] = (uint8_t)(a * 255.f);
    }
}
// one MAPLE tree picture, W x H RGBA (square): a short bare trunk that forks into limbs and a wide, rounded, airy crown made of many leaf clumps (fresh yellow-green, sunlit on top,
// darker underneath, small gaps where sky and branches show). var 0..3: different crown shapes and slightly different greens.
static void genMapleV(std::vector<uint8_t>& px, int W, int H, int vr, bool dense){   // v-new: vr = maple picture number (0..3 = the original ones, 4.. = extra crowns with their own random shape)
    const int var = vr % 4;   // layers 0..3: very light, see-through cards for the 6-card tree close by; 4..7: full pictures for the single far card
    uint32_t rs = 1234567u + (uint32_t)vr * 7919u + (dense ? 0u : 333u); auto R = [&](){ rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (rs & 0xFFFFFF) / 16777216.f; };
    const float k = W / 512.f; std::vector<float> C((size_t)W * H * 3, 0.f), A((size_t)W * H, 0.f);
    auto blob = [&](float x, float y, float rad, float r, float g, float b){
        const int x0 = std::max(0, (int)std::floor(x - rad - 1.f)), x1 = std::min(W - 1, (int)std::ceil(x + rad + 1.f)), y0 = std::max(0, (int)std::floor(y - rad - 1.f)), y1 = std::min(H - 1, (int)std::ceil(y + rad + 1.f));
        for (int yy = y0; yy <= y1; yy++) for (int xx = x0; xx <= x1; xx++){
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y, cov = std::min(1.f, std::max(0.f, rad + 0.5f - std::sqrt(dx * dx + dy * dy))); if (cov <= 0.f) continue;
            const size_t i = (size_t)yy * W + xx; C[i * 3] = r * cov + C[i * 3] * (1.f - cov); C[i * 3 + 1] = g * cov + C[i * 3 + 1] * (1.f - cov); C[i * 3 + 2] = b * cov + C[i * 3 + 2] * (1.f - cov); A[i] = cov + A[i] * (1.f - cov);
        }
    };
    // a tapering, slightly crooked limb with a lit left side and bark speckle
    auto limb = [&](float x0, float y0, float x1, float y1, float r0, float r1){
        const float dx = x1 - x0, dy = y1 - y0, l = std::max(1.f, std::sqrt(dx * dx + dy * dy)), bend = (R() - 0.5f) * 0.18f * l; const int n = std::max(2, (int)(l / std::max(0.7f, r1 * 0.6f)));
        for (int i = 0; i <= n; i++){ const float t = (float)i / n, w = std::sin(3.14159f * t) * bend, x = x0 + dx * t - dy / l * w, y = y0 + dy * t + dx / l * w, r = r0 + (r1 - r0) * t, v = 0.75f + 0.5f * vnz(x / (3.f * k), y / (9.f * k), 51 + vr);
            blob(x, y, r, 66.f * v, 48.f * v, 32.f * v); if (r > 2.f * k) blob(x - r * 0.35f, y, r * 0.5f, 112.f * v, 84.f * v, 55.f * v); }
    };
    static const float TR[4] = {1.f, 0.90f, 1.10f, 0.95f}, TG[4] = {1.f, 0.97f, 1.04f, 0.93f}, SK[4] = {0.f, 0.04f, -0.05f, 0.02f};
    float skv = SK[var], ccyF = 0.39f, rxF = 0.405f, ryF = 0.32f;
    if (vr >= 4){ ccyF = 0.35f + 0.07f * R(); rxF = 0.34f + 0.08f * R(); ryF = 0.27f + 0.07f * R(); skv = (R() - 0.5f) * 0.20f; }   // v-new: every extra maple has its own crown proportions and lean
    const float cx0 = W * 0.5f, ccx = W * (0.5f + skv * 0.5f), ccy = H * ccyF, rx = W * rxF, ry = H * ryF;
    struct Lb { float x, y, rx, ry; }; std::vector<Lb> lb;   // an extra maple's crown is built from 3..5 big lumps (not one smooth dome): uneven outline, notches between the lumps
    if (vr >= 4){ const int nl = 3 + (int)(R() * 3.f); for (int i = 0; i < nl; i++){ const float an = R() * 6.2831853f, q = 0.25f + 0.40f * R(), sz = 0.42f + 0.30f * R(); lb.push_back({ccx + std::cos(an) * q * rx, ccy + std::sin(an) * q * ry, rx * sz, ry * sz}); } }
    struct Cl { float x, y, r, z; }; std::vector<Cl> cl;
    for (int i = 0; i < (dense ? 95 : 52); i++){   // clumps spread over an irregular dome (flatter underneath)
        const float an = R() * 6.2831853f, q = std::pow(R(), 0.42f), lump = 0.84f + 0.32f * vnz(an * 2.1f, 0.5f, 61 + vr);
        float x = ccx + std::cos(an) * q * rx * lump, y = ccy + std::sin(an) * q * ry * lump * (std::sin(an) > 0.f ? 0.82f : 1.f);
        if (vr >= 4){ const Lb& L = lb[(size_t)(R() * lb.size()) % lb.size()]; const float a2 = R() * 6.2831853f, q2 = std::pow(R(), 0.55f); x = L.x + std::cos(a2) * q2 * L.rx; y = L.y + std::sin(a2) * q2 * L.ry * (std::sin(a2) > 0.f ? 0.85f : 1.f); }
        cl.push_back({x, y, W * ((dense ? 0.045f : 0.038f) + (dense ? 0.035f : 0.030f) * R()), R()});
    }
    std::sort(cl.begin(), cl.end(), [](const Cl& a, const Cl& b){ return a.z < b.z; });
    const float forkY = H * 0.68f;
    auto limbs = [&](){
        const int NL = dense ? 9 : 5;
        for (int i = 0; i < NL; i++){ const float t = (i + 0.2f + (dense ? 0.3f : 0.6f * R())) / NL, an = 3.14159f * (1.05f + 0.90f * t), len = 0.65f + 0.3f * R();
            const float sx = cx0 + (R() - 0.5f) * 8.f * k, sy = forkY - R() * H * 0.07f, mx = sx + std::cos(an) * rx * len * 0.55f, my = sy + std::sin(an) * ry * len * 0.85f;
            limb(sx, sy, mx, my, (dense ? 6.5f : 3.4f) * k, (dense ? 3.2f : 1.4f) * k);
            for (int j = 0; j < (dense ? 3 : 2); j++){ const float a2 = an + (j - 1) * 0.55f + (R() - 0.5f) * 0.3f, ex = mx + std::cos(a2) * rx * 0.42f, ey = my + std::sin(a2) * ry * 0.42f;
                limb(mx, my, ex, ey, (dense ? 2.8f : 1.2f) * k, (dense ? 1.0f : 0.55f) * k); limb(ex, ey, ex + (R() - 0.5f) * 60.f * k, ey - R() * 30.f * k, 1.2f * k, 0.7f * k); } }
    };
    // v-new REALISTIC MAPLE LEAF (bigger, detailed): five pointed lobes with small teeth, a short stalk, lighter veins running into every lobe, one side lit / one in shade, fine surface speckle.
    // len = the whole leaf size in pixels, wid/len (0.40..0.52) varies how deep the notches between the lobes are.
    auto leaf = [&](float x, float y, float ang, float len, float wid, float r, float g, float b){
        const float Rm = len * 0.5f, ca = std::cos(ang), sa = std::sin(ang), depth = 0.26f + (wid / len - 0.40f) * 2.0f, ext = Rm * 1.35f + 2.f;   // ang = direction of the central lobe (the tip)
        const int x0 = std::max(0, (int)std::floor(x - ext)), x1 = std::min(W - 1, (int)std::ceil(x + ext)), y0 = std::max(0, (int)std::floor(y - ext)), y1 = std::min(H - 1, (int)std::ceil(y + ext));
        static const float VA[5] = {0.f, 1.2566f, -1.2566f, 2.5133f, -2.5133f};      // lobe / main vein directions: 0, +-72, +-144 degrees
        for (int yy = y0; yy <= y1; yy++) for (int xx = x0; xx <= x1; xx++){
            const float dx = xx + 0.5f - x, dy = yy + 0.5f - y, al = dx * ca + dy * sa, pe = -dx * sa + dy * ca, d = std::sqrt(al * al + pe * pe);
            // the stalk: a thin line behind the blade
            if (al < -Rm * 0.18f && al > -Rm * 0.80f && std::fabs(pe) < 0.45f * k + 0.2f){ const size_t i = (size_t)yy * W + xx; C[i * 3] = 78.f; C[i * 3 + 1] = 92.f; C[i * 3 + 2] = 36.f; A[i] = 1.f; continue; }
            float phi = std::atan2(pe, al), aphi = std::fabs(phi);
            const float lob = std::pow(std::fabs(std::cos(2.5f * phi)), 0.75f), back = 1.f - 0.50f * std::min(1.f, std::max(0.f, (aphi - 1.75f) / 1.2f));
            float edge = Rm * (1.f - depth + depth * lob) * back * (aphi < 0.35f ? 1.12f : 1.f) * (1.f + 0.05f * std::sin(phi * 23.f + len));   // the middle lobe is a little longer; tiny teeth
            const float cov = std::min(1.f, std::max(0.f, edge - d + 0.5f)); if (cov <= 0.f) continue;
            float sh = 1.f + 0.32f * pe / std::max(1.f, Rm) - 0.12f * (d / Rm);                                         // one side catches the light, the rim is a little darker
            float vmin = 9.f; for (int q = 0; q < 5; q++) vmin = std::min(vmin, d * std::fabs(std::sin(phi - VA[q])) * (std::cos(phi - VA[q]) > 0.f ? 1.f : 9.f));
            if (vmin < 0.55f * k + 0.15f && d < edge * 0.95f) sh *= 1.13f;                                              // lighter veins
            else sh *= 0.90f + 0.20f * vnz(xx / (1.7f * k), yy / (1.7f * k), 93 + var);                                    // surface speckle between the veins
            const float cr = std::min(255.f, r * sh), cg = std::min(255.f, g * sh * (vmin < 0.55f * k + 0.15f ? 1.04f : 1.f)), cb = std::min(255.f, b * sh);
            const size_t i = (size_t)yy * W + xx; C[i * 3] = cr * cov + C[i * 3] * (1.f - cov); C[i * 3 + 1] = cg * cov + C[i * 3 + 1] * (1.f - cov); C[i * 3 + 2] = cb * cov + C[i * 3 + 2] * (1.f - cov); A[i] = cov + A[i] * (1.f - cov);
        }
    };
    auto leaves = [&](const Cl& c, int count){
        const float height = std::min(1.f, std::max(0.f, (ccy + ry - c.y) / (2.f * ry)));
        for (int i = 0; i < count; i++){
            const float an = R() * 6.2831853f, q = std::pow(R(), 0.62f), x = c.x + std::cos(an) * q * c.r * 1.25f, y = c.y + std::sin(an) * q * c.r * 0.85f;
            float s = 0.12f + 0.30f * height + 0.24f * c.z - 0.42f * (y - c.y) / c.r + (R() - 0.5f) * 0.28f - 0.08f * (x - c.x) / c.r; s = std::min(1.f, std::max(0.f, s));
            const float r = (38.f + 144.f * s) * TR[var], g = (72.f + 142.f * s) * TG[var], b = 8.f + 34.f * s;
            const float la = R() * 6.2831853f, ln = (9.0f + 5.0f * R()) * k, wd = ln * (0.40f + 0.12f * R()), tone = R(), yel = (tone > 0.90f) ? 1.f : 0.f;   // a few leaves turn yellow
            leaf(x, y, la, ln, wd, 1.0f * r * (0.88f + 0.24f * tone) * (1.f + 0.30f * yel), 1.06f * g * (0.86f + 0.20f * (1.f - tone)) * (1.f + 0.06f * yel), b * (0.9f + 0.3f * tone));
        }
    };
    const size_t half = cl.size() * 2 / 5;
    for (size_t i = 0; i < half; i++) leaves(cl[i], dense ? 50 : 10);
    limbs();
    for (size_t i = half; i < cl.size(); i++) leaves(cl[i], dense ? 46 : 9);
    for (int i = 0; i < 70; i++){ const float an = R() * 6.2831853f, lump = 0.95f + 0.2f * R(); Cl c{ccx + std::cos(an) * rx * lump, ccy + std::sin(an) * ry * lump * (std::sin(an) > 0.f ? 0.80f : 1.f), W * (0.012f + 0.016f * R()), 0.4f + 0.6f * R()}; leaves(c, dense ? 5 : 2); }   // loose sprigs: ragged outline
    // the trunk, drawn from the foot up to the fork, with a little root flare
    for (float y = H - 1.f; y > forkY - H * 0.09f; y -= 1.f){
        const float t = (H - y) / (H - forkY), rad = (13.5f - 4.5f * std::min(1.f, t) + 7.f * std::max(0.f, 1.f - t * 9.f) - 5.f * std::max(0.f, t - 1.f) * 3.f) * k, x = cx0 + std::sin(y / (47.f * k) + vr) * 2.5f * k;
        for (int xx = (int)(x - rad); xx <= (int)(x + rad); xx++){ if (xx < 0 || xx >= W) continue; const float u = (xx + 0.5f - x) / std::max(1.f, rad); if (std::fabs(u) > 1.f) continue;
            const float v = (0.62f + 0.75f * vnz(xx / (2.6f * k), y / (13.f * k), 71 + vr)) * (0.40f + 0.62f * std::sqrt(std::max(0.f, 1.f - u * u)) - 0.10f * u);   // v49: round trunk - lit in the middle, dark rim (cylinder shading)
            const size_t i = (size_t)(int)y * W + xx; C[i * 3] = 108.f * v; C[i * 3 + 1] = 80.f * v; C[i * 3 + 2] = 52.f * v; A[i] = 1.f; }
    }
    // (v50: the little shoot of leaves beside the trunk is removed - the trunk is bare)
    px.assign((size_t)W * H * 4, 0);
    for (size_t i = 0; i < (size_t)W * H; i++){
        const float a = std::min(1.f, A[i]); uint8_t* p = &px[i * 4];
        if (a < 0.02f){ p[0] = 88; p[1] = 130; p[2] = 22; p[3] = 0; continue; }
        p[0] = (uint8_t)std::min(255.f, C[i * 3] / a); p[1] = (uint8_t)std::min(255.f, C[i * 3 + 1] / a); p[2] = (uint8_t)std::min(255.f, C[i * 3 + 2] / a); p[3] = (uint8_t)(a * 255.f);
    }
}
// v47 TWO TREES: pictures 0 / 1 = PINE (tall conifer, narrow card), 2 / 3 = MAPLE (round-crowned broadleaf tree). The pine is painted in a narrow canvas (0.6 x height, matching its narrow card) and stretched to the square texture.
static void genMaple(std::vector<uint8_t>& px, int W, int H, int layer){ genMapleV(px, W, H, layer % 4, layer >= 4); }
static void genPineBase(std::vector<uint8_t>& px, int W, int H, int layer){
    if (layer >= 8){ genMapleV(px, W, H, 4 + (layer - 8), false); return; }   // v-new: layers 8.. = the extra maple crowns (only the highway uses them)
    const int var = layer % 4;
    if (var >= 2){ genMaple(px, W, H, layer); return; }
    const int Wc = std::max(8, (int)(H * 0.6f)); std::vector<uint8_t> t; genConifer(t, Wc, H, layer);
    px.assign((size_t)W * H * 4, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++){
        const float fx = (x + 0.5f) * Wc / W - 0.5f; const int x0 = std::max(0, std::min(Wc - 1, (int)std::floor(fx))), x1 = std::min(Wc - 1, x0 + 1); const float w = std::min(1.f, std::max(0.f, fx - x0));
        const uint8_t* p0 = &t[((size_t)y * Wc + x0) * 4]; const uint8_t* p1 = &t[((size_t)y * Wc + x1) * 4]; uint8_t* o = &px[((size_t)y * W + x) * 4];
        for (int c = 0; c < 4; c++) o[c] = (uint8_t)(p0[c] * (1.f - w) + p1[c] * w + 0.5f);
    }
}
// v-new CARD_TRANSP_CUT: every tree is now drawn as 6 cards, so each card is lowered in transparency by this fraction (0.58 = 58 % less see-through: 40 % then another 30 % of the rest).
// New see-through share = old share * (1 - CARD_TRANSP_CUT): the missing leaves / needles are taken from the full picture (layer + 4) in small 2x2 clumps. 0 = off.
static const float CARD_TRANSP_CUT = 0.58f;
// v-new SPRUCE PHOTO CARD: the Horizon Valley conifers (species 0-4) are one real spruce picture (assets/spruce_card.rgba: int32 w, h, then RGBA 512x512) painted on the six cards of every tree.
// Layers 0 / 4 = the picture, layers 1 / 5 = the same picture mirrored (the six cards alternate, so no two neighbouring cards look the same). Falls back to the old painted tree if the asset is missing.
static std::vector<char> gSpruceAsset;   // filled by native-lib before the forest is drawn
// v-new MAPLE PHOTO CARD: the yellow-leaf sycamore maple of Horizon Valley (species 5) is one real autumn-tree picture (assets/maple_card.rgba: int32 w, h, then RGBA 512x512; the trunk is cut out of it,
// a real round 3D trunk is drawn instead) painted on the six cards of every tree. Layer 14 = the picture, layer 15 = the same picture mirrored. The old 3D mesh maple is deleted for good.
static std::vector<char> gMapleAsset;    // filled by native-lib before the forest is drawn
static std::vector<char> gRowanAsset;    // the rowan (mountain ash) picture, same format (assets/rowan_card.rgba)
static const int ROWAN_LAYER = 20, ROWAN_VARS = 4;   // texture layers 20..23: four versions of the rowan picture (card pictures 12 / 13)
static const int MAPLE_LAYER = 14, MAPLE_VARS = 6;   // texture layers 14..19: six DIFFERENT versions of the maple picture (the shader gives each of the six cards of a tree its own)
// shared painter of a photo card: thins the picture with soft-edged noise gaps (thinAmt, 0 = off; iso = round leaf-clump gaps, otherwise gaps stretched along drooping branches),
// mirrors it (mir) and box-filters it down to W x H. fill = colour of the fully transparent texels (bled into the mip levels, so it must match the picture).
static bool photoCard(const std::vector<char>& asset, float thinAmt, bool iso, bool keepFoot, const uint8_t* fill, std::vector<uint8_t>& px, int W, int H, int layer, bool mir){
    if (asset.size() < 8) return false;
    int sw = 0, sh = 0; std::memcpy(&sw, asset.data(), 4); std::memcpy(&sh, asset.data() + 4, 4);
    if (sw <= 0 || sh <= 0 || asset.size() < (size_t)8 + (size_t)sw * sh * 4) return false;
    const uint8_t* src0 = (const uint8_t*)asset.data() + 8;
    // thinAmt: how much of every card is cut away as natural, soft-edged gaps. The gaps follow smooth noise, with a fine grain on their rim, and every layer cuts different gaps,
    // so the six cards are see-through in different places.
    std::vector<uint8_t> thin(src0, src0 + (size_t)sw * sh * 4); const uint8_t* src = thin.data();
    if (thinAmt > 0.f){
        auto hs = [&](int ix, int iy, int sd){ uint32_t h = (uint32_t)(ix + 101) * 73856093u ^ (uint32_t)(iy + 211) * 19349663u ^ (uint32_t)(sd + 7) * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (h & 0xFFFFu) / 65535.f; };
        auto vn = [&](float x, float y, int sd){ const int ix = (int)std::floor(x), iy = (int)std::floor(y); float fx = x - ix, fy = y - iy; fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
            return (hs(ix, iy, sd) * (1.f - fx) + hs(ix + 1, iy, sd) * fx) * (1.f - fy) + (hs(ix, iy + 1, sd) * (1.f - fx) + hs(ix + 1, iy + 1, sd) * fx) * fy; };
        const float thr = 0.18f + 0.62f * thinAmt;
        for (int yy = 0; yy < sh; yy++) for (int xx = 0; xx < sw; xx++){
            uint8_t* p = &thin[((size_t)yy * sw + xx) * 4]; if (!p[3]) continue;
            if (keepFoot && yy >= sh - 110 && xx > sw / 2 - 24 && xx < sw / 2 + 24) continue;   // the spruce trunk (realistic painted bark, rows 372..511) stays whole
            const float fx = (float)xx, fy = (float)yy, L = (float)layer;
            const float n = iso ? 0.50f * vn(fx / 15.f + L * 3.1f, fy / 15.f, 1) + 0.30f * vn(fx / 7.f, fy / 7.f + L * 1.7f, 2) + 0.20f * vn(fx / 3.f + L * 5.3f, fy / 3.f, 3)                   // leaf-clump shaped gaps
                              : 0.50f * vn(fx / 22.f + L * 3.1f, fy / 13.f, 1) + 0.30f * vn(fx / 9.f, fy / 5.5f + L * 1.7f, 2) + 0.20f * vn(fx / 3.2f + L * 5.3f, fy / 2.2f, 3);   // 3 octaves, wider than tall = branch-shaped gaps
            const float k = std::min(1.f, std::max(0.f, (n - (thr - 0.06f)) / 0.12f));      // soft edge: partial alpha, the alpha test then gives a fine ragged rim
            p[3] = (uint8_t)(p[3] * k);
        }
    }
    px.assign((size_t)W * H * 4, 0);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++){
        const int x0 = x * sw / W, x1 = std::max(x0 + 1, (x + 1) * sw / W), y0 = y * sh / H, y1 = std::max(y0 + 1, (y + 1) * sh / H);   // box filter (512 -> 256 on Low)
        float r = 0.f, g = 0.f, b = 0.f, a = 0.f; int n = 0;
        for (int yy = y0; yy < y1 && yy < sh; yy++) for (int xx = x0; xx < x1 && xx < sw; xx++){
            const int sx = mir ? sw - 1 - xx : xx; const uint8_t* p = src + ((size_t)yy * sw + sx) * 4; const float al = p[3] / 255.f;
            r += p[0] * al; g += p[1] * al; b += p[2] * al; a += al; n++; }
        uint8_t* o = &px[((size_t)y * W + x) * 4];
        if (a < 1e-3f || n == 0){ o[0] = fill[0]; o[1] = fill[1]; o[2] = fill[2]; o[3] = 0; continue; }
        o[0] = (uint8_t)std::min(255.f, r / a + 0.5f); o[1] = (uint8_t)std::min(255.f, g / a + 0.5f); o[2] = (uint8_t)std::min(255.f, b / a + 0.5f); o[3] = (uint8_t)std::min(255.f, a / n * 255.f + 0.5f);
    }
    return true;
}
// v-new SPRUCE PHOTO CARD: the Horizon Valley conifers (species 0-4) are one real spruce picture (assets/spruce_card.rgba: int32 w, h, then RGBA 512x512) painted on the six cards of every tree.
// Layers 0 / 4 = the picture, layers 1 / 5 = the same picture mirrored (the six cards alternate, so no two neighbouring cards look the same). Falls back to the old painted tree if the asset is missing.
static bool sprucePhoto(std::vector<uint8_t>& px, int W, int H, int layer){
    if (layer >= 8 || (layer & 3) >= 2) return false;
    static const uint8_t fill[3] = {34, 60, 20};
    static const float SPRUCE_THIN = 0.50f;   // 0.50 -> about 43 % of the crown is cut
    return photoCard(gSpruceAsset, SPRUCE_THIN, false, true, fill, px, W, H, layer, (layer & 1) != 0);
}
// v-new REALISTIC MAPLE VARIANTS: every one of the six cards gets its own version of the photo: the silhouette is warped differently (no two cards share an outline), leaf colour drifts between
// yellow / gold / orange / red-orange, leaves deep inside the crown are darker (ambient occlusion from the blurred crown density) with soft depth clumps, and a fine leaf grain breaks up flat colour.
static std::vector<char> mapleVariant(const std::vector<char>& src, int v, const float (*TINT)[3], const uint8_t* fillRgb, bool maple = false){
    if (src.size() < 8) return src;
    int sw = 0, sh = 0; std::memcpy(&sw, src.data(), 4); std::memcpy(&sh, src.data() + 4, 4);
    if (sw <= 0 || sh <= 0 || src.size() < (size_t)8 + (size_t)sw * sh * 4) return src;
    const uint8_t* in = (const uint8_t*)src.data() + 8;
    std::vector<char> out(src.size()); std::memcpy(out.data(), src.data(), 8); uint8_t* o = (uint8_t*)out.data() + 8;
    // blurred alpha (crown density) with an integral image, radius 22 px
    std::vector<float> I((size_t)(sw + 1) * (sh + 1), 0.f);
    for (int y = 0; y < sh; y++){ float row = 0.f; for (int x = 0; x < sw; x++){ row += in[((size_t)y * sw + x) * 4 + 3] / 255.f; I[(size_t)(y + 1) * (sw + 1) + x + 1] = I[(size_t)y * (sw + 1) + x + 1] + row; } }
    auto dens = [&](int x, int y){ const int R = 22, x0 = std::max(0, x - R), x1 = std::min(sw, x + R + 1), y0 = std::max(0, y - R), y1 = std::min(sh, y + R + 1);
        const float sum = I[(size_t)y1 * (sw + 1) + x1] - I[(size_t)y0 * (sw + 1) + x1] - I[(size_t)y1 * (sw + 1) + x0] + I[(size_t)y0 * (sw + 1) + x0]; return sum / (float)((x1 - x0) * (y1 - y0)); };
    auto hs = [&](int ix, int iy, int sd){ uint32_t h = (uint32_t)(ix + 31) * 73856093u ^ (uint32_t)(iy + 57) * 19349663u ^ (uint32_t)(sd + 13) * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15; return (h & 0xFFFFu) / 65535.f; };
    auto vn = [&](float x, float y, int sd){ const int ix = (int)std::floor(x), iy = (int)std::floor(y); float fx = x - ix, fy = y - iy; fx = fx * fx * (3.f - 2.f * fx); fy = fy * fy * (3.f - 2.f * fy);
        return (hs(ix, iy, sd) * (1.f - fx) + hs(ix + 1, iy, sd) * fx) * (1.f - fy) + (hs(ix, iy + 1, sd) * (1.f - fx) + hs(ix + 1, iy + 1, sd) * fx) * fy; };
    const float ph1 = 1.7f * v, ph2 = 2.9f * v + 0.6f, A = 2.2f + 0.6f * (float)(v % 3);       // per-variant warp of the silhouette
    for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++){
        const float fx = (float)x + A * std::sin(y * 0.012f + ph1) + 0.5f * A * std::sin(y * 0.031f + ph2) + 2.f * (vn(x / 48.f, y / 48.f, 20 + v) - 0.5f) * A;
        const float fy = (float)y + A * std::sin(x * 0.011f + ph2) + 0.5f * A * std::sin(x * 0.029f + ph1) + 2.f * (vn(x / 48.f + 40.f, y / 48.f, 30 + v) - 0.5f) * A;
        const int x0 = std::max(0, std::min(sw - 2, (int)std::floor(fx))), y0 = std::max(0, std::min(sh - 2, (int)std::floor(fy))); const float tx = std::min(1.f, std::max(0.f, fx - x0)), ty = std::min(1.f, std::max(0.f, fy - y0));
        float r = 0, g = 0, b = 0, a = 0;
        for (int k = 0; k < 4; k++){ const int xx = x0 + (k & 1), yy = y0 + (k >> 1); const float w = ((k & 1) ? tx : 1.f - tx) * ((k >> 1) ? ty : 1.f - ty); const uint8_t* p = in + ((size_t)yy * sw + xx) * 4; const float al = p[3] / 255.f * w;
            r += p[0] * al; g += p[1] * al; b += p[2] * al; a += al; }
        uint8_t* q = o + ((size_t)y * sw + x) * 4;
        if (a < 1e-3f){ q[0] = fillRgb[0]; q[1] = fillRgb[1]; q[2] = fillRgb[2]; q[3] = 0; continue; }
        r /= a; g /= a; b /= a;
        const float d = dens(std::max(0, std::min(sw - 1, (int)fx)), std::max(0, std::min(sh - 1, (int)fy)));
        const float t = std::min(1.f, std::max(0.f, (d - 0.45f) / 0.50f)), inner = t * t * (3.f - 2.f * t);            // 0 at the airy rim .. 1 deep inside the crown
        const float ao = 1.f - 0.15f * inner * (0.55f + 0.45f * (float)y / (float)sh);                                 // deep leaves are in shadow, more so low down
        const float clump = 0.90f + 0.18f * vn(x / 38.f + 7.f * v, y / 38.f, 40 + v);                                  // big soft light / shade clumps (leaf masses at different depths)
        const float grain = 0.93f + 0.14f * hs(x >> 1, y >> 1, 50 + v);                                                 // fine leaf grain
        const float k = ao * clump * grain;
        float R = r * k * TINT[v][0], G = g * k * TINT[v][1], B = b * k * TINT[v][2], A = a * 255.f + 0.5f;
        if (maple){   // REAL SYCAMORE LEAVES: every leaf (~8 px cell) has its own tone, branch-sized patches turn red / stay yellow-green, thin crown edges glow (light shining through), the gaps between leaves are see-through
            auto ss = [](float e0, float e1, float x){ const float q = std::min(1.f, std::max(0.f, (x - e0) / (e1 - e0))); return q * q * (3.f - 2.f * q); };
            const float cx = x / 8.f + 0.6f * vn(x / 20.f, y / 20.f, 60 + v), cy = y / 8.f + 0.6f * vn(x / 20.f + 9.f, y / 20.f, 61 + v);
            const float lh = hs((int)std::floor(cx), (int)std::floor(cy), 70 + v), lh2 = hs((int)std::floor(cx) + 17, (int)std::floor(cy) + 5, 90 + v);
            const float patch = vn(x / 70.f + 5.f * v, y / 70.f, 80 + v);
            const float red = ss(0.70f, 0.90f, patch) * (0.50f + 0.50f * lh), grn = (1.f - ss(0.22f, 0.50f, patch)) * (0.45f + 0.55f * lh2);
            const float lum = 0.30f * R + 0.59f * G + 0.11f * B;
            R += (std::min(255.f, lum * 1.30f + 22.f) - R) * red * 0.65f; G += (lum * 0.34f - G) * red * 0.65f; B += (lum * 0.14f - B) * red * 0.65f;       // red leaves (crimson-orange)
            R += (lum * 0.92f - R) * grn * 0.55f; G += (lum * 1.08f - G) * grn * 0.55f; B += (lum * 0.40f - B) * grn * 0.55f;                                    // fresh yellow-green leaves
            const float fx2 = cx - std::floor(cx), fy2 = cy - std::floor(cy), e = std::min(std::min(fx2, 1.f - fx2), std::min(fy2, 1.f - fy2));                  // 0 at the border of a leaf cell
            const float lb = (0.84f + 0.30f * lh) * (1.f - 0.20f * (1.f - ss(0.f, 0.20f, e))) * (1.f + 0.24f * (1.f - inner));                               // leaf tone, dark rims between leaves, bright thin edge of the crown
            R *= lb; G *= lb * (1.f + 0.03f * (1.f - inner)); B *= lb * 0.96f;
            A *= (0.72f + 0.28f * ss(0.f, 0.22f, e)) * (1.f - 0.60f * ss(0.50f, 0.95f, hs((int)std::floor(cx) + 3, (int)std::floor(cy) + 11, 95 + v)) * (1.f - 0.5f * inner));   // gaps at leaf borders + some leaves almost transparent
        }
        q[0] = (uint8_t)std::min(255.f, R); q[1] = (uint8_t)std::min(255.f, G); q[2] = (uint8_t)std::min(255.f, B); q[3] = (uint8_t)std::min(255.f, A);
    }
    return out;
}
static bool maplePhoto(std::vector<uint8_t>& px, int W, int H, int layer){
    if (layer < MAPLE_LAYER || layer >= MAPLE_LAYER + MAPLE_VARS) return false;
    static const uint8_t fill[3] = {200, 110, 25};   // the colour of the autumn crown bleeds into the transparent texels (no dark halo round the leaves in the mip levels)
    static const float MAPLE_THIN = 0.56f;           // see-through leaves: each of the six cards cuts different gaps, so the card layers do not show
    static const float TINT[6][3] = {{1.00f, 1.00f, 1.00f}, {1.05f, 0.95f, 0.88f}, {0.99f, 1.07f, 0.86f}, {1.07f, 0.92f, 0.86f}, {1.01f, 1.03f, 0.90f}, {1.04f, 0.98f, 0.93f}};   // gold / red-orange / yellow-green / deep orange ...
    const int v = layer - MAPLE_LAYER; const std::vector<char> var = mapleVariant(gMapleAsset, v, TINT, fill, true);
    return photoCard(var, MAPLE_THIN, true, false, fill, px, W, H, layer, (v & 1) != 0);
}
// v-new ROWAN (mountain ash) PHOTO CARD: species 6 is one real rowan picture (assets/rowan_card.rgba, background removed, trunk cut out: a silver-bark 3D trunk is drawn instead), four versions per tree set.
static bool rowanPhoto(std::vector<uint8_t>& px, int W, int H, int layer){
    if (layer < ROWAN_LAYER || layer >= ROWAN_LAYER + ROWAN_VARS) return false;
    static const uint8_t fill[3] = {80, 115, 55};
    static const float TINT[4][3] = {{1.00f, 1.00f, 1.00f}, {0.96f, 1.04f, 0.95f}, {1.05f, 1.00f, 0.95f}, {0.98f, 1.03f, 1.00f}};   // fresh green / blue-green / warm green
    static const float ROWAN_THIN = 0.34f;   // fine see-through gaps between the leaflet sprays, different on each card
    const int v = layer - ROWAN_LAYER; const std::vector<char> var = mapleVariant(gRowanAsset, v, TINT, fill);
    return photoCard(var, ROWAN_THIN, true, false, fill, px, W, H, layer, (v & 1) != 0);
}
static void genPine(std::vector<uint8_t>& px, int W, int H, int layer){
    if (rowanPhoto(px, W, H, layer)) return;    // the rowan picture (layers 20..23)
    if (maplePhoto(px, W, H, layer)) return;    // the yellow-leaf maple pictures (layers 14..19)
    if (sprucePhoto(px, W, H, layer)) return;   // the spruce picture replaces the painted conifer
    genPineBase(px, W, H, layer);
    if (CARD_TRANSP_CUT <= 0.f || (layer >= 4 && layer < 8)) return;
    std::vector<uint8_t> full; if (layer < 4) genPineBase(full, W, H, layer + 4); else genMapleV(full, W, H, 4 + (layer - 8), true);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++){
        uint8_t* o = &px[((size_t)y * W + x) * 4]; const uint8_t* f = &full[((size_t)y * W + x) * 4];
        if (f[3] <= o[3]) continue;
        uint32_t h = (uint32_t)(x >> 1) * 73856093u ^ (uint32_t)(y >> 1) * 19349663u ^ (uint32_t)layer * 83492791u; h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        if ((h & 0xFFFFu) / 65536.f < CARD_TRANSP_CUT){ o[0] = f[0]; o[1] = f[1]; o[2] = f[2]; o[3] = f[3]; }
    }
}
// height of the ground at distance d from the road centre on the bank side (the same coarse mesh as bankY), or the flat grass (-0.35) on the other side
static float pineGround(bool bank, float d, float z){
    if (!bank) return -0.35f;
    const float ZS = 32.f, z0 = S0 + std::floor((z - S0) / ZS) * ZS, t = (z - z0) / ZS;
    auto row = [&](float q){ return bankAt(d, q); };
    return row(z0) * (1.f - t) + row(z0 + ZS) * t;
}
// rows of trees on both sides: row 0 is the thick wall right behind the guardrail, the rows behind are spaced wider and are taller so they show over the front row
static void pines(){
    if (!PINES) return;
    gP.clear(); gPStart.clear(); gP.reserve(8 * 40000);
    static const float RD[4] = {16.8f, 20.5f, 25.0f, 30.0f}, RS[4] = {3.8f, 4.6f, 5.6f, 6.6f}, RJ[4] = {1.6f, 2.4f, 3.0f, 3.6f};     // distance from the road centre, spacing along the road, sideways jitter
    static const float BD[4] = {26.5f, 29.5f, 33.5f, 38.0f}, BJ[4] = {1.2f, 1.8f, 2.4f, 3.0f};   // bank side (player's left): the trees stand far left, up on the high part of the bank (crest 28..33 m)
    uint32_t sd = 7771u; std::unordered_map<long, std::vector<std::array<float, 3>>> grid;   // planted trees by 8 m cell: x, z, crown half width
    for (float c = S0; c < LEN; c += PCH){
        gPStart.push_back((GLint)(gP.size() / 8));
        for (int side = -1; side <= 1; side += 2){
            const bool bank = LEFT_BANK && side == (int)MSIDE;
            for (int row = 0; row < 4; row++) for (float z = std::ceil(c / RS[row]) * RS[row]; z < c + PCH; z += RS[row]){
                // up to 8 tries: a tree is only planted where its crown does not run into a tree that is already there (crowns may just touch); later tries are a bit smaller
                for (int att = 0; att < 8; att++){
                const float zt = z + (rnd(sd) - 0.5f) * RS[row] * 0.8f; float d = (bank ? BD[row] : RD[row]) + (rnd(sd) - 0.5f) * 2.f * (bank ? BJ[row] : RJ[row]);
                const float kq = rnd(sd); const bool maple = kq < 0.22f, rowan = !maple && kq < 0.50f;   // 22 % sycamore maple, 28 % rowan, 50 % green spruce
                const float hM = 0.70f + 0.60f * rnd(sd) + (rnd(sd) > 0.94f ? 0.22f : 0.f);
                const float wR = rowan ? 0.44f + 0.14f * rnd(sd) : !maple ? 0.40f + 0.08f * rnd(sd) : 0.33f + 0.22f * rnd(sd) * (0.75f + 0.5f * rnd(sd));
                const float sz = (0.65f + 0.75f * rnd(sd)) * std::pow(0.88f, (float)att);
                const float h = ((rowan ? 11.0f : maple ? 14.5f : 13.5f) + row * 1.0f) * hM * sz * (0.9f + 0.2f * rnd(sd)), hw = h * wR;
                d = std::max(d, FEN_D + 1.0f + hw * 0.9f);
                float nx, nz; nrm(zt, nx, nz); const float off = side * d, x = (float)cx(zt) + nx * off, zz = zt + nz * off;
                const float CR = 0.62f;   // crown radius = 0.62 x the card half width (the card has empty corners)
                bool hit = false; const long gx = (long)std::floor(x / 8.f), gz = (long)std::floor(zz / 8.f);
                for (long ax = gx - 2; ax <= gx + 2 && !hit; ax++) for (long az = gz - 2; az <= gz + 2 && !hit; az++){
                    auto it = grid.find(ax * 100003L + az); if (it == grid.end()) continue;
                    for (const std::array<float, 3>& o : it->second){ const float dx = o[0] - x, dz = o[1] - zz, r = (o[2] + hw) * CR; if (dx * dx + dz * dz < r * r){ hit = true; break; } } }
                if (hit) continue;
                grid[gx * 100003L + gz].push_back({x, zz, hw});
                const float yb = pineGround(bank, d, zt) - 0.5f + (float)hy(zt);
                const float tint = (rowan ? 0.80f + 0.26f * rnd(sd) : maple ? 0.72f + 0.32f * rnd(sd) : 0.85f + 0.25f * rnd(sd)) * (rnd(sd) > 0.5f ? 1.f : -1.f), yaw = rnd(sd) * 3.1415927f;
                const float var = (rnd(sd) > 0.5f ? 1.f : 0.f) + (rowan ? 12.f : maple ? 10.f : 0.f);
                const float in[8] = {x, yb, zz, h, hw, yaw, var, tint}; gP.insert(gP.end(), in, in + 8);
                break; }
            }
        }
    }
    gPStart.push_back((GLint)(gP.size() / 8));
}
static void cardInit(){     // the tree pictures + card shader (used by this map and by the Horizon Valley forest)
    if (gPProg && glIsProgram(gPProg)) return;
    gPTex = 0;
    // Low = 256, Normal = 384, High = 512. The middle tier cuts tree-card array storage
    // by about 44% versus 512 while retaining enough pixels for nearby foliage cards.
    gPW = Quality::level == 0 ? 256 : (Quality::level == 1 ? 384 : 512); gPH = gPW;
    gPReady = 0; { const int W = gPW, H = gPH; std::thread([W, H]{
        std::vector<uint8_t> all; all.reserve((size_t)W * H * 4 * PINE_LAYERS);
        for (int v = 0; v < PINE_LAYERS; v++){ std::vector<uint8_t> px; genPine(px, W, H, v); all.insert(all.end(), px.begin(), px.end()); }
        gPPix.swap(all);
        // These original 512x512 RGBA files are needed only while the photo-card layers are baked.
        std::vector<char>().swap(gSpruceAsset); std::vector<char>().swap(gMapleAsset); std::vector<char>().swap(gRowanAsset);
        gPReady = 1;
    }).detach(); }
    const char* vs = "#version 300 es\nlayout(location=0) in vec4 a; layout(location=1) in vec4 b; uniform mat4 uVP; uniform vec3 uEye; uniform int uMode; uniform float uT; out vec3 vT; out float vK; out float vD; out float vE;\n"
        "const float CS[6] = float[6](-1.0, 1.0, 1.0, -1.0, 1.0, -1.0); const float YS[6] = float[6](0.0, 0.0, 1.0, 0.0, 1.0, 1.0);\n"
        "void main(){ int q = gl_VertexID / 6, k = gl_VertexID - q * 6; float sx = CS[k], yy = YS[k]; vec3 d = uEye - a.xyz; vec2 dir;\n"
        "  if (uMode == 0) dir = normalize(vec2(d.z, -d.x) + vec2(1e-4, 0.0)); else { float an = b.y + float(q) * 0.5235988; dir = vec2(cos(an), sin(an)); }   // far: one card facing the camera; near: six cards 30 deg apart\n"
        "  vec3 w = a.xyz + vec3(dir.x * sx * b.x, yy * a.w, dir.y * sx * b.x);\n"
        "  w.xz += vec2(sin(uT * 1.3 + a.x * 0.31 + a.z * 0.17), cos(uT * 1.1 + a.z * 0.23)) * (0.010 * a.w) * yy * yy;   // a light breeze: the crown sways, the foot stays\n"
        "  float u = sx * 0.5 + 0.5; if (b.w < 0.0) u = 1.0 - u; vT = vec3(u, 1.0 - yy, b.z > 11.5 ? 20.0 + mod((b.z - 12.0) * 2.0 + (uMode == 0 ? 0.0 : float(q)), 4.0) : b.z > 9.5 ? 14.0 + mod((b.z - 10.0) * 3.0 + (uMode == 0 ? 0.0 : float(q)), 6.0) : uMode == 0 ? b.z + 4.0 : (b.z > 3.5 ? 8.0 + mod(b.z - 4.0 + mod(float(q), 2.0), 6.0) : ((b.z < 1.5 ? 0.0 : 2.0) + mod(b.z - (b.z < 1.5 ? 0.0 : 2.0) + float(q), 2.0))));   // every one of the six cards shows a different light picture\n"
        "  vK = abs(b.w) * mix(0.60, 1.08, smoothstep(0.0, 0.75, yy)) * (1.0 - 0.06 * float(q));                                  // dark inside the crown at the foot, lit at the top\n"
        "  vE = abs(dot(normalize(d.xz + vec2(1e-4)), vec2(-dir.y, dir.x)));   // 1 = the card faces the eye, 0 = edge-on (a paper-thin sliver: faded out, so the card trick never shows)\n"
        "  vD = length(d); gl_Position = uVP * vec4(w, 1.0); }";
    const char* fs = "#version 300 es\nprecision mediump float; precision mediump sampler2DArray; in vec3 vT; in float vK; in float vD; in float vE; uniform sampler2DArray uTex; uniform vec3 uFog; uniform vec3 uFar; out vec4 o;\n"
        "void main(){ vec4 tx = texture(uTex, vT); float vf = smoothstep(25.0, 220.0, vD); ivec2 bq = ivec2(gl_FragCoord.xy) & 3; const float BQ[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0); float dth = (BQ[bq.y * 4 + bq.x] / 15.0 - 0.5) * 0.30 * (1.0 - vf); float cut = mix(0.45, 0.28, vf) + dth; if (tx.a < cut) discard; if (BQ[bq.y * 4 + bq.x] / 15.0 > smoothstep(0.10, 0.50, vE)) discard;\n"   // alpha test (a lower cut far away keeps the thin crown from thinning out in the mip levels)
        "  vec3 col = tx.rgb * vK * (0.92 + 0.16 * tx.g); float f = smoothstep(uFar.x, uFar.y, vD) * uFar.z; o = vec4(mix(col, uFog * 1.05, f), 1.0); }";
    GLuint v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vs, nullptr); glCompileShader(v);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fs, nullptr); glCompileShader(f);
    gPProg = glCreateProgram(); glAttachShader(gPProg, v); glAttachShader(gPProg, f); glLinkProgram(gPProg);
}
static void pineInit(){
    if (!PINES || gP.empty()) return;
    cardInit();
    glGenVertexArrays(1, &gPVao); glGenBuffers(1, &gPVbo); glBindBuffer(GL_ARRAY_BUFFER, gPVbo);
    glBufferData(GL_ARRAY_BUFFER, gP.size() * sizeof(float), gP.data(), GL_STATIC_DRAW);
    gP.clear(); gP.shrink_to_fit();
}
// draws the trees of chunks [c0, c1) with the card template of `mode` (0 = 1 camera-facing card = 6 vertices, 1 = 6 cards = 36 vertices)
static void pineRange(int c0, int c1, int mode){
    if (c1 <= c0 || gPStart[c1] <= gPStart[c0]) return;
    glUniform1i(glGetUniformLocation(gPProg, "uMode"), mode);
    glBindVertexArray(gPVao); glBindBuffer(GL_ARRAY_BUFFER, gPVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[c0] * 32)); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[c0] * 32 + 16)); glVertexAttribDivisor(1, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, mode ? 36 : 6, gPStart[c1] - gPStart[c0]);
}
static bool cardTexture(){
    if (!gPTex){   // the background thread has finished painting: upload once (one frame), then the forest appears
        if (gPReady.load() != 1) return false;
        glGenTextures(1, &gPTex); glBindTexture(GL_TEXTURE_2D_ARRAY, gPTex);
        glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, gPW, gPH, PINE_LAYERS, 0, GL_RGBA, GL_UNSIGNED_BYTE, gPPix.data()); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gPPix.clear(); gPPix.shrink_to_fit();
    }
    return true;
}
static void pineTrunkRange(int c0, int c1, const float* VP, const float* eye, const float* fog, bool low, float t);
static void pineDraw(const float* VP, const float* eye, const float* fog, bool low, float t){
    if (!gPProg || gPStart.size() < 2) return;
    if (!cardTexture()) return;
    const float ahead = low ? 330.f : std::max(250.f, std::min(600.f, Quality::treeDist * 0.5f + 250.f)), behind = 90.f, nearA = low ? 0.f : 90.f, nearB = low ? 0.f : 150.f;   // 3-card trees only close to the car, far ones are single cards (Low: all single)
    const int n = (int)gPStart.size() - 1; auto ci = [&](float z){ return std::max(0, std::min(n, (int)((z - S0) / PCH))); };
    const int a = ci(eye[2] - behind), b = std::min(n, ci(eye[2] + ahead) + 1), na = std::max(a, ci(eye[2] - nearA)), nb = std::min(b, std::max(na, ci(eye[2] + nearB) + 1));
    glUseProgram(gPProg); glUniformMatrix4fv(glGetUniformLocation(gPProg, "uVP"), 1, GL_FALSE, VP); glUniform3fv(glGetUniformLocation(gPProg, "uEye"), 1, eye); glUniform3fv(glGetUniformLocation(gPProg, "uFog"), 1, fog);
    glUniform3f(glGetUniformLocation(gPProg, "uFar"), low ? 300.f : 500.f, low ? 1500.f : 4300.f, low ? 1.f : 0.9f); glUniform1f(glGetUniformLocation(gPProg, "uT"), t);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, gPTex); glUniform1i(glGetUniformLocation(gPProg, "uTex"), 0);
    (void)na; (void)nb; pineRange(a, b, 1); pineTrunkRange(a, b, VP, eye, fog, low, t);   // + the round 3D trunks   // ALWAYS 6 cards (near, far and in Low): no single camera-facing card any more
    glBindVertexArray(0);
}
// Horizon Valley: draws a per-frame list of card trees (8 floats each: x, y(foot), z, height, half width, yaw, picture, tint). nearV = six cards, farV = one camera-facing card
static GLuint gXVao = 0, gXVbo = 0;
// v-new ROUND TRUNK: every Horizon Valley card tree gets a real 3D trunk (an 8-sided tapered tube with a root flare, drawn instanced from the same per-tree data as the cards; the corners are made from gl_VertexID,
// so there is no mesh buffer). The trunk of the picture was cut out of the card texture, so only this round trunk is seen at the foot and in the gaps of the crown.
static const bool BRANCHES = false;   // 3D limbs on the maple / rowan: OFF (set true to bring them back)
static GLuint gTrProg = 0, gBrProg = 0; static bool gTrTried = false;
static const float TRUNK_RADIUS = 0.026f, TRUNK_TOP = 0.62f;   // radius at the foot = this x tree height; the trunk reaches this share of the height (tapering to 36 % of its width)
static void trunkInit(){
    if (gTrTried) return; gTrTried = true;
    const char* vs = "#version 300 es\n"
        "layout(location=0) in vec4 a; layout(location=1) in vec4 b; uniform mat4 uVP; uniform vec3 uEye; uniform float uT; uniform vec2 uTr; uniform float uSeg; out vec3 vN; out float vH; out float vA; out float vD; out float vK; out float vM;\n"
        "const float CXs[6] = float[6](0.0, 1.0, 1.0, 0.0, 1.0, 0.0); const float CYs[6] = float[6](0.0, 0.0, 1.0, 0.0, 1.0, 1.0);\n"
        "void main(){ int s = gl_VertexID / 6, k = gl_VertexID - s * 6; float ai = float(s) + CXs[k]; float t = CYs[k]; float ang = ai * (6.2831853 / uSeg) + b.y;\n"
        "  float H = a.w; float mp = step(9.5, b.z), rw = step(11.5, b.z); float trX = mix(mix(uTr.x, 0.022, mp), 0.017, rw), trY = mix(mix(uTr.y, 0.40, mp), 0.34, rw), trT = mix(mix(0.36, 0.70, mp), 0.62, rw);   // maple card (picture 10 / 11): thicker, shorter, less tapered trunk\n"
        "  float r = H * trX * mix(1.0, trT, pow(t, 0.85)) * (1.0 + 0.55 * max(0.0, 1.0 - t * 9.0));\n"
        "  r *= 1.0 + mp * (0.10 * sin(3.0 * ang + b.y * 7.0) + 0.05 * sin(5.0 * ang + b.y * 3.0)) * (0.35 + 0.65 * max(0.0, 1.0 - t * 6.0)) + mp * 0.03 * sin(7.0 * ang + t * 9.0);   // maple: irregular root flare + a slightly uneven stem\n"
        "  vec3 w = a.xyz + vec3(cos(ang) * r, t * H * trY - 0.25 * (1.0 - t), sin(ang) * r); float yy = t * trY;\n"
        "  w.xz += mp * vec2(cos(b.y * 3.0), sin(b.y * 3.0)) * 0.018 * H * t * t;   // a natural bend of the stem\n"
        "  w.xz += vec2(sin(uT * 1.3 + a.x * 0.31 + a.z * 0.17), cos(uT * 1.1 + a.z * 0.23)) * (0.010 * H) * yy * yy;\n"
        "  vN = vec3(cos(ang), 0.0, sin(ang)); vH = t * H * trY; vA = ang; vM = mp + rw; vD = length(uEye - a.xyz); vK = abs(b.w); gl_Position = uVP * vec4(w, 1.0); }";
    const char* fs = "#version 300 es\nprecision highp float; in vec3 vN; in float vH; in float vA; in float vD; in float vK; in float vM; uniform vec3 uFog; uniform vec3 uFar; out vec4 o;\n"
        "float hh(vec2 p){ return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
        "float h3(vec3 p){ return fract(sin(dot(p, vec3(12.9898, 78.233, 37.719))) * 43758.5453); }\n"
        "float n3(vec3 p){ vec3 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);\n"                                       // 3D value noise (the trunk is round: noise in 3D has no seam)
        "  return mix(mix(mix(h3(i), h3(i + vec3(1,0,0)), f.x), mix(h3(i + vec3(0,1,0)), h3(i + vec3(1,1,0)), f.x), f.y),\n"
        "             mix(mix(h3(i + vec3(0,0,1)), h3(i + vec3(1,0,1)), f.x), mix(h3(i + vec3(0,1,1)), h3(i + vec3(1,1,1)), f.x), f.y), f.z); }\n"
        "void main(){ vec3 bark; float shade = 1.0;\n"
        "  if (vM > 1.5){   // ROWAN: smooth silvery grey-white bark (like a birch), dark horizontal lenticel marks and speckles, grey-green lichen, darker towards the fork\n"
        "    vec3 q = vec3(vN.x, vH * 0.09, vN.z);\n"
        "    float big = n3(vec3(q.x * 5.0, q.y * 4.0, q.z * 5.0)); float mk = n3(vec3(q.x * 9.0, q.y * 55.0, q.z * 9.0)); float sp = vD < 45.0 ? h3(floor(vec3(q.x * 70.0, vH * 14.0, q.z * 70.0))) : 0.5;\n"
        "    bark = mix(vec3(0.60, 0.58, 0.54), vec3(0.80, 0.79, 0.75), big);\n"
        "    bark = mix(bark, vec3(0.13, 0.12, 0.11), smoothstep(0.72, 0.86, mk) * 0.85);\n"
        "    bark = mix(bark, vec3(0.38, 0.40, 0.30), 0.30 * smoothstep(0.55, 0.85, n3(vec3(q.x * 4.0, q.y * 3.0 + 5.0, q.z * 4.0))));\n"
        "    bark *= 0.90 + 0.18 * sp; bark = mix(bark, bark * vec3(0.55, 0.52, 0.50), smoothstep(1.3, 3.8, vH));\n"
        "    shade = 1.0;\n"
        "  } else if (vM > 0.5){   // MAPLE: deeply furrowed grey-brown bark, long vertical ridges, dark cracks, lighter flaky plates, moss at the foot\n"
        "    vec3 q = vec3(vN.x, vH * 0.07, vN.z);\n"
        "    float big = n3(vec3(q.x * 6.0, q.y * 5.0, q.z * 6.0)); float mid = n3(vec3(q.x * 13.0, q.y * 18.0, q.z * 13.0)); float fin = vD < 45.0 ? n3(vec3(q.x * 34.0, q.y * 70.0, q.z * 34.0)) : 0.5; float grn = vD < 45.0 ? h3(floor(vec3(q.x * 90.0, vH * 9.0, q.z * 90.0))) : 0.5;\n"
        "    float rd = clamp(big * 0.50 + mid * 0.35 + fin * 0.15, 0.0, 1.0);\n"
        "    float crack = 1.0 - smoothstep(0.30, 0.50, rd);   // 1 inside the furrows\n"
        "    float plate = smoothstep(0.55, 0.78, mid) * (1.0 - crack);\n"
        "    bark = mix(vec3(0.34, 0.22, 0.14), vec3(0.47, 0.38, 0.30), plate * 0.8 + 0.2 * fin);\n"
        "    bark = mix(bark, vec3(0.055, 0.035, 0.026), crack * 0.88);\n"
        "    bark *= 0.88 + 0.24 * grn;\n"
        "    bark = mix(bark, vec3(0.20, 0.26, 0.10), 0.30 * (1.0 - smoothstep(0.1, 1.8, vH)) * (0.3 + 0.7 * n3(vec3(q.x * 8.0, vH * 1.5, q.z * 8.0))));   // moss low down on the shaded side\n"
        "    bark = mix(bark, bark * vec3(1.05, 0.98, 0.9), 0.5);\n"
        "    shade = 1.0 - 0.38 * crack;   // furrows are in shadow (fake relief)\n"
        "  } else {\n"
        "    float n1 = hh(vec2(floor(vA * 5.0), floor(vH * 1.6))); float ridge = 0.5 + 0.5 * sin(vA * 17.0 + 3.0 * hh(vec2(floor(vH * 0.9), 1.0)) + vH * 0.8); float fine = hh(vec2(floor(vA * 28.0), floor(vH * 6.0)));\n"
        "    bark = mix(vec3(0.15, 0.095, 0.060), vec3(0.40, 0.28, 0.18), 0.25 + 0.45 * ridge * (0.6 + 0.4 * n1)); bark *= 0.85 + 0.3 * fine;\n"
        "    bark = mix(bark, vec3(0.24, 0.27, 0.12), 0.18 * smoothstep(0.3, 1.5, vH) * (1.0 - ridge));   // a little moss on the lower trunk\n"
        "  }\n"
        "  vec3 L = normalize(vec3(0.35, 0.8, 0.45)); float d = 0.42 + 0.65 * max(dot(normalize(vN), L), 0.0);\n"
        "  vec3 col = bark * shade * d * (0.80 + 0.25 * clamp(vH / 5.0, 0.0, 1.0)) * clamp(vK, 0.7, 1.15); float f = smoothstep(uFar.x, uFar.y, vD) * uFar.z; o = vec4(mix(col, uFog * 1.05, f), 1.0); }";
    GLuint v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vs, nullptr); glCompileShader(v);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fs, nullptr); glCompileShader(f);
    GLuint p = glCreateProgram(); glAttachShader(p, v); glAttachShader(p, f); glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (ok) gTrProg = p; else glDeleteProgram(p);   // if the shader does not build, the trees simply have no 3D trunk
    glDeleteShader(v); glDeleteShader(f);
    if (BRANCHES){   // BRANCHES (maple + rowan only): 6 curved, tapering limbs leave the trunk and reach up / out into the crown. Round 4-sided tubes made from gl_VertexID (3 steps x 4 sides x 6 corners per limb),
        // same instance data and bark shader as the trunk; far trees (> 100 m) and the spruces are cut away in the vertex shader.
        const char* bvs = "#version 300 es\n"
            "layout(location=0) in vec4 a; layout(location=1) in vec4 b; uniform mat4 uVP; uniform vec3 uEye; uniform float uT; out vec3 vN; out float vH; out float vA; out float vD; out float vK; out float vM;\n"
            "const float CXs[6] = float[6](0.0, 1.0, 1.0, 0.0, 1.0, 0.0); const float CYs[6] = float[6](0.0, 0.0, 1.0, 0.0, 1.0, 1.0);\n"
            "float hsh(float x){ return fract(sin(x * 127.1 + b.y * 311.7) * 43758.5453); }\n"
            "vec3 cv(vec2 d, float Lh, float Lv, float wob, float s){ float w = wob * Lh * sin(s * 3.6); return vec3(d.x * Lh * s - d.y * w, Lv * (s - 0.35 * s * s), d.y * Lh * s + d.x * w); }\n"   // a bent limb: out, up and a sideways S-wobble
            "void limb(float fb, float rw, float H, out vec2 d, out float Lh, out float Lv, out float wob, out float y0){ float phi = b.y + fb * 1.2566371 + (hsh(fb + 1.0) - 0.5) * 0.7; d = vec2(cos(phi), sin(phi));\n"
            "  Lh = H * mix(0.29, 0.25, rw) * (0.8 + 0.4 * hsh(fb + 7.0)); Lv = H * mix(0.30, 0.28, rw) * (0.8 + 0.4 * hsh(fb + 13.0)); wob = (hsh(fb + 21.0) - 0.5) * 0.5; y0 = H * mix(0.40, 0.34, rw) * 0.80 + 0.04 * H * hsh(fb + 3.0); }\n"
            "void main(){ vD = length(uEye - a.xyz); float rw = step(11.5, b.z); vM = rw + step(9.5, b.z); vK = abs(b.w); vN = vec3(0.0, 1.0, 0.0); vH = 0.0; vA = 0.0;\n"
            "  if (b.z < 9.5 || vD > 100.0){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); return; }\n"
            "  int q = gl_VertexID / 6, k = gl_VertexID - q * 6; float H = a.w; vec3 P, P2; float r, s, ai, ds; int sd;\n"
            "  if (q < 60){   // 5 main limbs: 3 steps x 4 sides\n"
            "    int br = q / 12, rem = q - br * 12, st = rem / 4; sd = rem - st * 4; s = (float(st) + CYs[k]) / 3.0; ds = 0.02; vec2 d; float Lh, Lv, wob, y0; limb(float(br), rw, H, d, Lh, Lv, wob, y0);\n"
            "    vec3 o = vec3(0.0, y0, 0.0); P = o + cv(d, Lh, Lv, wob, s); P2 = o + cv(d, Lh, Lv, wob, s + ds); r = H * mix(0.026, 0.020, rw) * (1.0 - 0.65 * s) * (1.0 + 0.35 * max(0.0, 0.25 - s) * 4.0);\n"
            "  } else {   // 10 side twigs (two per main limb, forking off at 45 % and 68 %): 2 steps x 4 sides\n"
            "    int q2 = q - 60, tw = q2 / 8, rem = q2 - tw * 8, st = rem / 4; sd = rem - st * 4; s = (float(st) + CYs[k]) / 2.0; ds = 0.03; int pb = tw / 2; bool first = (tw - pb * 2) == 0; float sb = first ? 0.45 : 0.68, side = first ? 1.0 : -1.0;\n"
            "    vec2 d; float Lh, Lv, wob, y0; limb(float(pb), rw, H, d, Lh, Lv, wob, y0); vec3 o = vec3(0.0, y0, 0.0); vec3 B = o + cv(d, Lh, Lv, wob, sb); float rp = H * mix(0.026, 0.020, rw) * (1.0 - 0.65 * sb);\n"
            "    float ph2 = atan(d.y, d.x) + side * (0.55 + 0.30 * hsh(float(pb) * 3.0 + float(tw))); vec2 d2 = vec2(cos(ph2), sin(ph2));\n"
            "    P = B + cv(d2, Lh * 0.50, Lv * 0.55, 0.15 * side, s); P2 = B + cv(d2, Lh * 0.50, Lv * 0.55, 0.15 * side, s + ds); r = rp * 0.62 * (1.0 - 0.70 * s);\n"
            "  }\n"
            "  vec3 T = normalize(P2 - P); vec3 u = normalize(cross(T, vec3(0.0, 1.0, 0.0))); vec3 vv = cross(T, u); ai = float(sd) + CXs[k]; float ang = ai * 1.5707963; vec3 n = cos(ang) * u + sin(ang) * vv; vec3 w = a.xyz + P + n * r;\n"
            "  w.xz += vec2(sin(uT * 1.3 + a.x * 0.31 + a.z * 0.17), cos(uT * 1.1 + a.z * 0.23)) * (0.010 * H) * pow(P.y / H, 2.0);\n"
            "  vN = n; vH = P.y; vA = ang; gl_Position = uVP * vec4(w, 1.0); }";
        GLuint bv = glCreateShader(GL_VERTEX_SHADER); glShaderSource(bv, 1, &bvs, nullptr); glCompileShader(bv);
        GLuint bf = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(bf, 1, &fs, nullptr); glCompileShader(bf);
        GLuint bp = glCreateProgram(); glAttachShader(bp, bv); glAttachShader(bp, bf); glLinkProgram(bp);
        GLint bok = 0; glGetProgramiv(bp, GL_LINK_STATUS, &bok); if (bok) gBrProg = bp; else glDeleteProgram(bp);   // no branches if it does not build
        glDeleteShader(bv); glDeleteShader(bf);
    }
}
// draws the branches of the instances currently bound to attributes 0 / 1 (call right after the trunk draw; `count` instances)
static void drawBranches(GLsizei count, const float* VP, const float* eye, const float* fog, bool low, float t){
    if (!BRANCHES || !gBrProg || low || count <= 0) return;
    glUseProgram(gBrProg); glUniformMatrix4fv(glGetUniformLocation(gBrProg, "uVP"), 1, GL_FALSE, VP); glUniform3fv(glGetUniformLocation(gBrProg, "uEye"), 1, eye); glUniform3fv(glGetUniformLocation(gBrProg, "uFog"), 1, fog);
    glUniform3f(glGetUniformLocation(gBrProg, "uFar"), 500.f, 4300.f, 0.9f); glUniform1f(glGetUniformLocation(gBrProg, "uT"), t);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6 * 140, count);
}
// highway: the round 3D trunks of the chunks [c0, c1) (same instance data as the cards, same VAO / buffer)
static void pineTrunkRange(int c0, int c1, const float* VP, const float* eye, const float* fog, bool low, float t){
    if (c1 <= c0 || gPStart[c1] <= gPStart[c0]) return;
    trunkInit(); if (!gTrProg) return;
    glUseProgram(gTrProg); glUniformMatrix4fv(glGetUniformLocation(gTrProg, "uVP"), 1, GL_FALSE, VP); glUniform3fv(glGetUniformLocation(gTrProg, "uEye"), 1, eye); glUniform3fv(glGetUniformLocation(gTrProg, "uFog"), 1, fog);
    glUniform3f(glGetUniformLocation(gTrProg, "uFar"), low ? 300.f : 500.f, low ? 1500.f : 4300.f, low ? 1.f : 0.9f); glUniform1f(glGetUniformLocation(gTrProg, "uT"), t); glUniform2f(glGetUniformLocation(gTrProg, "uTr"), TRUNK_RADIUS, TRUNK_TOP);
    glUniform1f(glGetUniformLocation(gTrProg, "uSeg"), 8.f);
    glBindVertexArray(gPVao); glBindBuffer(GL_ARRAY_BUFFER, gPVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[c0] * 32)); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[c0] * 32 + 16)); glVertexAttribDivisor(1, 1);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 48, gPStart[c1] - gPStart[c0]);
    {   // limbs only for the chunks within ~110 m of the car (the vertex shader cuts everything beyond 100 m anyway)
        const int nn = (int)gPStart.size() - 1; auto ci = [&](float z){ return std::max(0, std::min(nn, (int)((z - S0) / PCH))); };
        const int n0 = std::max(c0, ci(eye[2] - 110.f)), n1 = std::min(c1, ci(eye[2] + 110.f) + 1);
        if (BRANCHES && n1 > n0){
            glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[n0] * 32)); glVertexAttribDivisor(0, 1);
            glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)((intptr_t)gPStart[n0] * 32 + 16)); glVertexAttribDivisor(1, 1);
            drawBranches(gPStart[n1] - gPStart[n0], VP, eye, fog, low, t);
        }
    }
    glUseProgram(gPProg);
}
static void drawCards(const std::vector<float>& nearV, const std::vector<float>& farV, const float* VP, const float* eye, const float* fog, bool low, float t){
    if (nearV.empty() && farV.empty()) return;
    cardInit(); if (!cardTexture()) return;
    if (!gXVao || !glIsBuffer(gXVbo)){ glGenVertexArrays(1, &gXVao); glGenBuffers(1, &gXVbo); }
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(gPProg); glUniformMatrix4fv(glGetUniformLocation(gPProg, "uVP"), 1, GL_FALSE, VP); glUniform3fv(glGetUniformLocation(gPProg, "uEye"), 1, eye); glUniform3fv(glGetUniformLocation(gPProg, "uFog"), 1, fog);
    glUniform3f(glGetUniformLocation(gPProg, "uFar"), low ? 300.f : 500.f, low ? 1500.f : 4300.f, low ? 1.f : 0.9f); glUniform1f(glGetUniformLocation(gPProg, "uT"), t);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, gPTex); glUniform1i(glGetUniformLocation(gPProg, "uTex"), 0);
    glBindVertexArray(gXVao); glBindBuffer(GL_ARRAY_BUFFER, gXVbo);
    for (int mode = 0; mode < 2; mode++){
        const std::vector<float>& v = mode ? nearV : farV; if (v.empty()) continue;
        glBufferData(GL_ARRAY_BUFFER, v.size() * sizeof(float), v.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
        glUniform1i(glGetUniformLocation(gPProg, "uMode"), mode);
        glDrawArraysInstanced(GL_TRIANGLES, 0, mode ? 36 : 6, (GLsizei)(v.size() / 8));
        trunkInit();
        if (gTrProg){   // the round 3D trunk of the same trees (same instance data, same fog)
            glUseProgram(gTrProg); glUniformMatrix4fv(glGetUniformLocation(gTrProg, "uVP"), 1, GL_FALSE, VP); glUniform3fv(glGetUniformLocation(gTrProg, "uEye"), 1, eye); glUniform3fv(glGetUniformLocation(gTrProg, "uFog"), 1, fog);
            glUniform3f(glGetUniformLocation(gTrProg, "uFar"), low ? 300.f : 500.f, low ? 1500.f : 4300.f, low ? 1.f : 0.9f); glUniform1f(glGetUniformLocation(gTrProg, "uT"), t); glUniform2f(glGetUniformLocation(gTrProg, "uTr"), TRUNK_RADIUS, TRUNK_TOP);
            glUniform1f(glGetUniformLocation(gTrProg, "uSeg"), mode ? 12.f : 6.f);   // round trunk: 12 sides close to the camera, 6 far away (tiny there)
            glDrawArraysInstanced(GL_TRIANGLES, 0, mode ? 72 : 36, (GLsizei)(v.size() / 8));
            if (mode) drawBranches((GLsizei)(v.size() / 8), VP, eye, fog, low, t);   // limbs only on the six-card (near) trees
            glUseProgram(gPProg);
        }
    }
    glBindVertexArray(0);
}
static void build(){
    gV.clear(); gV.reserve(2000000);
    // v620: LAND_W metres of ground on each side of the road, measured from the asphalt edge (so a strip 2 x LAND_W wide that follows every bend); beyond it the world is empty.
    for (int sd3 = -1; sd3 <= 1; sd3 += 2) for (float z = S0 - 400.f; z < LEN + 400.f; ){
        const float L = adaptStep(z, 1.0f, 32.f, 1.f);
        const bool a = ((int)std::floor(z / 300.f)) & 1; const uint8_t r = SAND_GROUND ? (a ? 208 : 218) : EARTH_GROUND ? (a ? 146 : 154) : (a ? 82 : 92), g = SAND_GROUND ? (a ? 184 : 194) : EARTH_GROUND ? (a ? 124 : 132) : (a ? 128 : 138), b = SAND_GROUND ? (a ? 136 : 146) : EARTH_GROUND ? (a ? 94 : 100) : (a ? 66 : 72);   // bare dry earth (grass when NO_GREEN is false)
        const size_t first = gV.size(); ribbon(sd3 * (HW - 0.5f), sd3 * (HW + LAND_W), -0.35f, -0.35f, z, z + L, L, r, g, b); z += L;
        for (size_t k = first; k < gV.size(); k++) gV[k].a = EARTH_GROUND ? 200 : 0;   // v118: 200 (was 120) = the soil texture covers nearly all of the ground
    }
    for (int sd2 = -1; sd2 <= 1; sd2 += 2){   // gravel shoulder between the asphalt and the grass (earth texture)
        const size_t first = gV.size(); railRibbon(sd2 * HW, sd2 * (RAIL + 1.0f), 0.055f, -0.33f, EARTH_GROUND ? 128 : 112, EARTH_GROUND ? 116 : 112, EARTH_GROUND ? 100 : 106);
        for (size_t i = first; i < gV.size(); i++) gV[i].a = 215;
    }
    if (LEFT_BANK) mound();   // v607: raised earth bank on the left
    {   // one single strip for asphalt, lines and kerbs: the shader paints them (vertex alpha 8, red = position across the road 0..1)
        const size_t first = gV.size(); railRibbon(-HW, HW, 0.06f, 0.06f, 0, 0, 0);
        for (size_t q = first; q < gV.size(); q++){ const size_t m = (q - first) % 6; gV[q].r = (m == 1 || m == 2 || m == 4) ? 255 : 0; gV[q].a = 8; }
    }
    // (v607: 2 lanes, so no extra lane dashes)
    for (int s = -1; s <= 1; s += 2){
        const float a = s > 0 ? RAIL : -RAIL, b = s > 0 ? RAIL + 0.12f : -RAIL - 0.12f;               // a = inner face, b = outer face
        // v622 GALVANISED W-BEAM GUARDRAIL (like the photo): a wide corrugated steel beam on steel posts, standing on a concrete kerb strip. The corrugations, the splice joints (every 4 m), the bolts
        // and the posts (every 2 m, cut out of a thin wall) are painted in the shader, so the whole rail is only a few flat strips. Flag in the vertex alpha: 2 beam, 3 beam top, 4 posts, 5 concrete.
        auto flagged = [&](size_t first, uint8_t k){ for (size_t q = first; q < gV.size(); q++) gV[q].a = k; };
        const float sg = (float)s;
        size_t f0 = gV.size();   // one vertical strip per side: the shader paints beam (top), posts (bottom, gaps cut out) and reflectors
        for (float z = S0; z < LEN; ){
            float L = adaptStep(z, 0.02f, 12.f, 0.5f);   // v119: fine panels (max 2 cm off the true curve, was 30 cm): the guardrail bends smoothly instead of in straight facets
            ribbon(a, a, -0.35f, 0.88f, z, z + L, L, 196, 200, 206); z += L;
        }
        flagged(f0, 2);
        for (float zb = S0; zb < LEN - 100.f; zb += 96.f){      // v626: yellow sponsor boards ("R R") and tyre walls behind the guardrail, 36 m board / 12 m gap / 24 m tyres / 24 m gap
            const float off = sg * (RAIL + 0.45f);
            const size_t f1 = gV.size(); ribbon(off, off, -0.35f, 1.25f, zb, zb + 36.f, 6.f, 250, 196, 20); flagged(f1, 9);
            const size_t f2 = gV.size(); ribbon(off, off, -0.35f, 0.85f, zb + 48.f, zb + 72.f, 6.f, 30, 30, 30); flagged(f2, 10);
        }
        for (float z = S0; z < LEN; z += 320.f){                                                      // street lamps
            obox(z, s * (11.8f - DL), 0.13f, -0.35f, 9.f, 0.13f, 150, 154, 160);
            obox(z, s * (10.0f - DL), 1.9f, 8.8f, 9.f, 0.09f, 150, 154, 160);
            obox(z, s * (8.9f - DL), 0.35f, 8.62f, 8.8f, 0.2f, 255, 240, 200);
        }
        for (float z = S0 + 50.f; z < LEN; z += 200.f) obox(z, s * (13.f - DL), 0.12f, -0.35f, 1.3f, 0.12f, 240, 240, 240);                    // 100 m marker posts
    }
    scenery();
    pines();
    chevrons();
    meshFence();
}
static GLuint gDVao = 0, gDVbo = 0;
// v621 (low-end phones): the road mesh is ~18 km long (up to ~2 million vertices). It used to be drawn completely every frame. Now the triangles are sorted into 100 m
// chunks along the road, each with a bounding box, and draw() only sends the chunks that are inside the camera frustum (behind the camera / beyond the far plane = skipped).
// The picture is identical (static opaque geometry, depth tested); only the vertex work shrinks to roughly a fifth.
static std::vector<RoadCull::Chunk> gCk; static std::vector<std::pair<uint32_t,uint32_t>> gRg;
static void chunkify(){
    const float CZ = 100.f, ZB = S0 - 400.f; const int N = (int)((LEN - S0 + 800.f) / CZ) + 2;
    std::vector<std::vector<V>> b((size_t)N); const size_t nt = gV.size() / 3;
    for (size_t t = 0; t < nt; t++){
        const V* p = &gV[t * 3]; const float zc = (p[0].z + p[1].z + p[2].z) * (1.f / 3.f);
        int i = (int)std::floor((zc - ZB) / CZ); i = std::max(0, std::min(N - 1, i));
        b[(size_t)i].insert(b[(size_t)i].end(), p, p + 3);
    }
    const size_t rest = gV.size() - nt * 3; std::vector<V> tail(gV.end() - (std::ptrdiff_t)rest, gV.end());   // (a stray 1-2 vertices would never form a triangle; kept so nothing changes)
    std::vector<V> out; out.reserve(gV.size()); gCk.clear();
    for (auto& c : b){
        if (c.empty()) continue;
        RoadCull::Chunk k; k.first = (uint32_t)out.size(); k.count = (uint32_t)c.size();
        for (int a = 0; a < 3; a++){ k.mn[a] = 1e30f; k.mx[a] = -1e30f; }
        for (const V& v : c){ const float q[3] = {v.x, v.y, v.z}; for (int a = 0; a < 3; a++){ k.mn[a] = std::min(k.mn[a], q[a]); k.mx[a] = std::max(k.mx[a], q[a]); } }
        k.mn[1] -= 1.f; k.mx[1] += 1.f;
        out.insert(out.end(), c.begin(), c.end()); gCk.push_back(k);
    }
    out.insert(out.end(), tail.begin(), tail.end());
    gV.swap(out);
}
static void init(){
    if (gBuilt) return; gBuilt = true; build(); chunkify(); gCount = (GLsizei)gV.size();
    const char* vs = "#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec4 c; uniform mat4 uVP; uniform vec3 uEye; out vec3 vC; out vec3 vW; out float vS; void main(){ vS = c.a; vW = p; gl_Position = uVP * vec4(p, 1.0); vC = c.rgb; }";
    const char* fs0 = "#version 300 es\nprecision highp float; in vec3 vC; in vec3 vW; uniform vec3 uEye; in float vS; uniform sampler2D uSoil; uniform vec3 uFog; uniform float uT; uniform float uRefl; uniform vec3 uSun; uniform vec3 uFar; out vec4 o;\n"
        "float h(vec2 p){ p = mod(p, 289.0); return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }\n"
        "float n(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0-2.0*f); return mix(mix(h(i), h(i+vec2(1,0)), f.x), mix(h(i+vec2(0,1)), h(i+vec2(1,1)), f.x), f.y); }\n"
        "void main(){ float wy = vW.y - hyg(vW.z); float vD = length(vW - uEye); vec3 col = vC; if (wy < -0.05){ float fine = (n(vW.xz * 7.0) - 0.5) * (1.0 - smoothstep(25.0, 70.0, vD)); float mid = (n(vW.xz * 1.3) - 0.5) * (1.0 - smoothstep(90.0, 250.0, vD)); col *= 1.0 + fine * 0.45 + mid * 0.30 + (n(vW.xz * 0.11) - 0.5) * 0.18; }\n"
        "if (vS > 0.05){ vec2 q = vW.xz; vec4 tA = texture(uSoil, q * 0.27); vec3 tB = texture(uSoil, vec2(q.y, -q.x) * 0.0931 + 0.41).rgb; vec4 tC = texture(uSoil, q * 1.7 + 0.77);\n"
        "  vec3 base = mix(vec3(dot(vC, vec3(0.33))), vC, 0.55) * 0.78; vec3 soil = base * clamp(tA.rgb * tB * 4.0, 0.0, 2.4); soil *= mix(vec3(1.0), clamp(tC.rgb * 2.1, 0.0, 2.2), 0.95 * (1.0 - smoothstep(20.0, 45.0, vD)));\n"
        "  soil *= 1.0 - 0.35 * (1.0 - smoothstep(0.30, 0.55, tC.a));\n"
        "  col = mix(col, soil, smoothstep(0.08, 0.58, vS + (tC.a - 0.5) * 0.55));\n"
        "  float lu = clamp(dot(col, vec3(0.3, 0.59, 0.11)) * 1.9, 0.35, 1.5); float p1 = n(q * 0.07 + 3.0), p2 = n(q * 0.6 + 9.0), nk = 1.0 - smoothstep(20.0, 60.0, vD);\n"
        "  vec3 gc = mix(vec3(0.14, 0.30, 0.08), vec3(0.27, 0.47, 0.13), p1); gc = mix(gc, vec3(0.40, 0.33, 0.19), 0.22 * smoothstep(0.55, 0.85, p2));\n"
        "  col = gc * (0.45 + 0.65 * lu) * (1.0 + (n(q * 11.0) - 0.5) * 0.5 * nk); }\n"
        "vec3 nn = vec3(0.0, 1.0, 0.0); if (uRefl > 0.5){ vec3 c3 = cross(dFdx(vW), dFdy(vW)); float cl = length(c3); if (cl > 1e-9){ nn = c3 / cl; if (nn.y < 0.0) nn = -nn; } }\n"
        "bool road = int(vS * 255.0 + 0.5) == 8;\n"
        "if (road){ float lt = (vC.r - 0.5) * 17.0, al = abs(lt), fw = max(fwidth(lt), 0.001);\n"
        "  col = vec3(0.251, 0.259, 0.278);\n"
        "  col = mix(col, vec3(0.92), 1.0 - smoothstep(0.09, 0.09 + fw, abs(al - 6.75)));\n"
        "  if (al > 6.8){ float bend = 0.0; for (int i = -1; i <= 1; i++){ float zc = vW.z + float(i) * 18.0; float x0 = cxg(zc - 6.0), x1 = cxg(zc), x2 = cxg(zc + 6.0); float sl = (x2 - x0) / 12.0; bend = max(bend, abs(x2 - 2.0 * x1 + x0) / 36.0 / pow(1.0 + sl * sl, 1.5)); }\n"   // racing kerbs only in the corners (radius < 220 m, plus 18 m before / after)
        "    if (bend > 1.0 / 220.0){ vec3 kc = mod(floor(vW.z / 2.0), 2.0) > 0.5 ? vec3(0.80, 0.10, 0.08) : vec3(0.93);\n"
        "      col = mix(col, kc, smoothstep(6.86 - fw, 6.86 + fw, al) * (1.0 - smoothstep(7.95 - fw, 7.95 + fw, al))); } }\n"
        "  }\n"
        "if (vS > 0.05 && wy < 0.07){ float lat = vW.x - cxg(vW.z); float dr = abs(lat) - 8.5; vec2 w = vW.xz;\n"
        "  float nearK = 1.0 - smoothstep(20.0, 70.0, vD);\n"
        "  float pt = n(w * 0.045) * 0.6 + n(w * 0.21) * 0.4; col *= 0.86 + 0.34 * pt;\n"
        "  col = mix(col, col * vec3(1.10, 0.97, 0.80), smoothstep(0.45, 0.70, n(w * 0.09 + 7.0)) * 0.5);\n"
        "  float streak = n(vec2(dr * 0.7, vW.z * 0.035)); col *= 1.0 - 0.14 * streak * (1.0 - smoothstep(2.0, 18.0, dr));\n"
        "  float gk = 1.0 - smoothstep(2.6, 4.8, dr);\n"
        "  col = mix(col, vec3(0.50, 0.47, 0.42) * (0.8 + 0.4 * n(w * 6.0)), gk * 0.85);\n"
        "  if (uRefl > 0.5){\n"
        "    float peb = n(w * 15.0); col = mix(col, col * 1.45 + 0.04, smoothstep(0.66, 0.78, peb) * gk * nearK);\n"
        "    col *= 1.0 - 0.28 * (1.0 - smoothstep(0.18, 0.30, n(w * 15.0 + 3.7))) * gk * nearK;\n"
        "    col = mix(col, vec3(0.62, 0.58, 0.52), smoothstep(0.90, 0.96, n(w * 7.0 + 11.0)) * 0.7 * (1.0 - gk) * nearK);\n"
        "    col *= 1.0 + (n(w * 34.0) - 0.5) * 0.30 * nearK;\n"
        "    float lam = 0.62 + 0.55 * max(dot(nn, uSun), 0.0), base0 = 0.62 + 0.55 * max(uSun.y, 0.0); col *= clamp(lam / base0, 0.6, 1.25);\n"
        "  }\n"
        "  col *= 1.0 - 0.22 * WET * (1.0 - smoothstep(0.0, 9.0, dr)); }\n"
        "if (road || (vS < 0.001 && wy > 0.04 && wy < 0.08)){ float z = vW.z; float T = 6.283185307;\n"
        "  float lat = vW.x - cxg(z);\n"
        "  vec2 r = vec2(lat, z); float nearK = 1.0 - smoothstep(15.0, 55.0, vD), midK = 1.0 - smoothstep(60.0, 180.0, vD);\n"
        "  col *= 1.0 + (n(r * 28.0) - 0.5) * 0.55 * nearK + (n(r * 7.0) - 0.5) * 0.22 * midK + (n(r * vec2(0.6, 0.12)) - 0.5) * 0.16;\n"
        "  float lane = mod(lat + 2.25, 4.5) - 2.25; float tr = exp(-pow((abs(lane) - 0.85) / 0.32, 2.0)) * step(abs(lat), 6.6);\n"
        "  col *= 1.0 - 0.17 * tr * (0.7 + 0.6 * n(r * vec2(1.5, 0.05)));\n"
        "  float crack = 1.0 - smoothstep(0.0, 0.018, abs(n(r * vec2(0.9, 0.35)) - 0.5)); col *= 1.0 - 0.35 * crack * smoothstep(0.62, 0.75, n(r * 0.07 + 31.0)) * midK; }\n"
        "if (road) col *= 0.80;\n"
        "if (false){ float lat = vW.x - cxg(vW.z); float al = abs(lat); vec2 r = vec2(lat, vW.z);\n"
        "  float lane = mod(al, 4.25) - 2.125; float tr = exp(-pow((abs(lane) - 0.85) / 0.32, 2.0)) * step(al, 6.6);\n"
        "  float dN = 0.55 + 0.45 * n(r * vec2(0.9, 0.25)); float edgeD = smoothstep(1.8, 5.6, al);\n"
        "  float dust = DUST * clamp(0.28 + 0.9 * edgeD, 0.0, 1.0) * dN * (1.0 - 0.85 * tr) * (0.8 + 0.4 * n(r * 22.0));\n"
        "  vec3 dcol = mix(vec3(0.70, 0.62, 0.50), vec3(0.34, 0.28, 0.21), WET) * (0.75 + 0.25 * dN);\n"
        "  col = mix(col, dcol, clamp(dust, 0.0, 0.85));\n"
        "  float pud = smoothstep(0.50, 0.68, n(r * vec2(0.55, 0.11)) * 0.7 + n(r * vec2(2.2, 0.5)) * 0.3 + tr * 0.12);\n"
        "  float wetK = WET * (0.55 + 0.45 * pud);\n"
        "  col *= 1.0 - 0.38 * wetK;\n"
        "  if (uRefl > 0.5){ vec3 V = normalize(uEye - vW); float fres = pow(1.0 - clamp(V.y, 0.0, 1.0), 3.0);\n"
        "    float refl = clamp(fres * (0.30 + 0.65 * pud) * WET * 1.1, 0.0, 0.85) * (0.88 + 0.24 * n(r * 3.0));\n"
        "    col = mix(col, uFog * 1.05, refl); } }\n"
        "int fk = int(vS * 255.0 + 0.5);\n"
        "if (fk == 9){ float lu = fract(vW.z / 3.0), px = (lu - 0.5) * 3.0, py = wy - 0.6; col = vec3(0.96, 0.76, 0.07) * (0.92 + 0.12 * n(vW.xz * 2.0));\n"
        "  float st = step(abs(px + 0.2), 0.055) * step(abs(py), 0.40), tb = step(abs(py - 0.35), 0.055) * step(-0.25, px) * step(px, 0.16), mb = step(abs(py), 0.05) * step(-0.25, px) * step(px, 0.16), bw = step(abs(px - 0.16), 0.055) * step(0.0, py) * step(py, 0.40);\n"
        "  vec2 pa = vec2(px, py) - vec2(-0.02, 0.0), ba = vec2(0.24, -0.40); float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0); float lg = step(length(pa - ba * h), 0.055);\n"
        "  float ink = max(max(st, tb), max(max(mb, bw), lg)) + step(1.17, wy) + step(wy, 0.02);\n"
        "  col = mix(col, vec3(0.04), clamp(ink, 0.0, 1.0)); col = mix(col, vec3(0.32, 0.28, 0.2), 0.25 * DUST); }\n"
        "if (fk == 10){ float tx = fract(vW.z / 0.7) - 0.5, ty = fract((wy + 0.35) / 0.6) - 0.5, d = length(vec2(tx * 0.7, ty * 0.6)), row = floor((wy + 0.35) / 0.6), idx = floor(vW.z / 0.7);\n"
        "  vec3 tc = mix(vec3(0.015), vec3(0.075), smoothstep(0.10, 0.24, d)); tc = mix(tc, vec3(0.005), smoothstep(0.26, 0.34, d));\n"
        "  if (row > 0.5) tc = mix(tc, mod(idx, 2.0) < 0.5 ? vec3(0.65, 0.10, 0.08) : vec3(0.78), smoothstep(0.08, 0.14, d) * (1.0 - smoothstep(0.20, 0.27, d)));\n"
        "  col = tc * (0.9 + 0.2 * n(vW.xz * 5.0)); }\n"
        "if (fk >= 2 && fk <= 5){ float zz = vW.z; vec3 metal = vec3(0.74, 0.77, 0.80);\n"
        "  if (fk == 2 && wy >= 0.38){ float u = clamp((wy - 0.38) / 0.5, 0.0, 1.0); float ph = fract(u * 3.0);\n"
        "    float hump = smoothstep(0.0, 0.28, ph) * (1.0 - smoothstep(0.52, 0.80, ph)); float wv = sin(ph * 6.2831853);\n"
        "    vec3 c = metal * (0.80 + 0.26 * hump + 0.13 * wv); c = mix(c, uFog * 1.1, 0.14 * hump);\n"
        "    float f4 = fract(zz / 4.0); float spl = 1.0 - smoothstep(0.0, 0.010, min(f4, 1.0 - f4)); c *= 1.0 - 0.5 * spl;\n"
        "    float bz = min(abs(f4 - 0.035), abs(f4 - 0.965)); float bolt = (1.0 - smoothstep(0.004, 0.010, bz)) * (1.0 - smoothstep(0.012, 0.03, abs(fract(u * 3.0 + 0.5) - 0.5) - 0.2)); c = mix(c, vec3(0.30), bolt * 0.8);\n"
        "    c *= 0.88 + 0.12 * smoothstep(0.0, 0.3, u); c = mix(c, c * vec3(0.86, 0.80, 0.70), 0.30 * DUST * (1.0 - u)); if (fract(zz / 64.0) < 0.005 && wy > 0.66 && wy < 0.80) c = vec3(0.94, 0.47, 0.12); col = c; }\n"
        "  else if (fk == 3){ col = metal * 1.08; }\n"
        "  else if (fk == 2 || fk == 4){ if (fract(zz / 2.0) > 0.07) discard; col = metal * (0.62 + 0.2 * n(vW.xz * 3.0)); col = mix(col, vec3(0.42, 0.36, 0.28), 0.35 * DUST); }\n"
        "  else { col = vec3(0.74, 0.74, 0.71) * (0.90 + 0.14 * n(vW.xz * 2.5)); float jf = fract(zz / 4.0); col *= 1.0 - 0.25 * (1.0 - smoothstep(0.0, 0.012, min(jf, 1.0 - jf))); col = mix(col, col * vec3(0.84, 0.78, 0.68), 0.35 * DUST); } }\n"
        "if (fk == 6){ float v = vC.r; float a = vW.z / 0.2; float fa = max(fwidth(a), 0.001); float hA = max(0.03, 0.75 * fa); float wa = 1.0 - smoothstep(hA, hA + fa, abs(fract(a + 0.5) - 0.5));\n"
        "  float b = v * 9.0; float fb = max(fwidth(b), 0.001); float hB = max(0.025, 0.75 * fb); float wb = 1.0 - smoothstep(hB, hB + fb, abs(fract(b + 0.5) - 0.5));\n"
        "  float fold = max(1.0 - smoothstep(0.015, 0.045, abs(v - 0.18)), 1.0 - smoothstep(0.015, 0.045, abs(v - 0.80)));\n"
        "  float cov = max(max(wa, wb), fold * 0.45); cov = mix(cov, 1.0, smoothstep(0.30, 0.60, max(fa, fb * 0.5)));\n"
        "  float pz = abs(fract(vW.z / 5.0 + 0.5) - 0.5) * 5.0; float post = 1.0 - smoothstep(0.045, 0.045 + max(fwidth(vW.z), 0.001), pz); cov = max(cov, post);\n"
        "  ivec2 bp = ivec2(gl_FragCoord.xy) & 3; const float BY[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0); if (cov < 0.5) discard; vec3 vv = normalize(uEye - vW); float gl = pow(max(dot(normalize(vv + normalize(uSun)), vec3(0.0, 0.0, 1.0) * 0.0 + normalize(vec3(vv.x, 0.0, vv.z))), 0.0), 24.0); vec3 steel = vec3(0.50, 0.54, 0.59) * (0.82 + 0.30 * v + 0.22 * n(vec2(vW.z * 0.7, v * 3.0))); steel += vec3(0.55, 0.62, 0.70) * gl * 0.55 + vec3(0.10, 0.13, 0.17) * pow(1.0 - abs(vv.y), 2.0); col = steel * mix(0.88 + 0.18 * fold, clamp(1.10 - 5.0 * min(pz, 0.06) * post, 0.78, 1.10), post); }\n"
        "if (road || (vS > 0.05 && wy < 0.07)){ vec2 w = vW.xz; float csl = cxg(vW.z + 0.5) - cxg(vW.z - 0.5); float al = abs(vW.x - cxg(vW.z)) * inversesqrt(1.0 + csl * csl); if (road) al = abs(vC.r - 0.5) * 17.0; float dg = smoothstep(6.8, 7.3, al); float nk = 1.0 - smoothstep(30.0, 90.0, vD);\n"   // natural road edge: asphalt > dust > ragged earth and gravel > grass
        "  float e = al + (n(w * 0.8) - 0.5) * 0.9 + (n(w * 3.1) - 0.5) * 0.5 + (n(w * 11.0) - 0.5) * 0.3 * nk;\n"
        "  vec3 dirt = mix(vec3(0.25, 0.19, 0.12), vec3(0.43, 0.35, 0.24), n(w * 1.9 + 5.0)) * (1.0 + (n(w * 17.0) - 0.5) * 0.55 * nk);\n"
        "  dirt = mix(dirt, vec3(0.55, 0.52, 0.47), smoothstep(0.74, 0.86, n(w * 9.0 + 21.0)) * nk);\n"                  // loose stones
        "  float dust = smoothstep(7.0, 8.3, e) * smoothstep(0.30, 0.75, n(w * vec2(4.0, 1.3) + 2.0)); col = mix(col, dirt, dust * 0.55 * dg);\n"   // earth blown onto the kerb
        "  float far = e + (n(w * 0.45 + 13.0) - 0.5) * 1.8 + (n(w * 5.0 + 4.0) - 0.5) * 0.8 * nk;\n"
        "  col = mix(col, dirt, smoothstep(7.95, 8.55, e) * (1.0 - smoothstep(9.0, 11.2, far)) * dg); }\n"
        "if (fk == 11){ vec2 w = vW.xz; float k = vC.r + (n(w * 2.3) - 0.5) * 0.9 + (n(w * 9.0) - 0.5) * 0.55; if (k < 0.42) discard;\n"
        "  vec3 earth = mix(vec3(0.24, 0.18, 0.11), vec3(0.44, 0.35, 0.23), n(w * 3.7 + 8.0)) * (0.82 + 0.36 * n(w * 15.0));\n"
        "  vec3 turf = mix(vec3(0.12, 0.26, 0.07), vec3(0.27, 0.45, 0.13), n(w * 6.0)) * (0.8 + 0.4 * n(w * 19.0));\n"
        "  col = mix(turf, earth, smoothstep(0.50, 0.85, k)); }\n"
        "float f = smoothstep(uFar.x, uFar.y, vD) * uFar.z; vec3 vdir = normalize(vW - uEye); float sg = pow(max(dot(vdir, normalize(uSun)), 0.0), 5.0); vec3 fc = uFog * 1.05 + vec3(1.0, 0.82, 0.55) * sg * 0.16; o = vec4(mix(col, fc, f), 1.0); }";
    // v610: the road-centre formula in the shader (asphalt wear / tyre-lane texture) is generated from HARM, so it always matches cx()
    std::string fsS = fs0; { char tb[64]; std::string fn; { char hb[900]; snprintf(hb, sizeof hb, "float hpf(float z, float z0, float sg){ float t = mod(z - z0, 7200.0); float R = %.1f; float AL = %.6f; float a = R * sin(AL); float ca = cos(AL); if (t >= 4.0 * a) return 0.0; float x; if (t < a){ float q = t / R; x = R * (1.0 - sqrt(1.0 - q * q)); } else if (t < 3.0 * a){ float q = (t - 2.0 * a) / R; x = R * (1.0 + sqrt(1.0 - q * q) - 2.0 * ca); } else { float q = (4.0 * a - t) / R; x = R * (1.0 - sqrt(1.0 - q * q)); } return sg * x; }\n", HP_R, HP_AL); fn = hb; } { char sb[420]; snprintf(sb, sizeof sb, "float slf(float z, float z0){ float t = mod(z - z0, 7200.0); if (t >= %.1f) return 0.0; float e = sin(3.14159265 * t / %.1f); return %.2f * e * e * sin(6.2831853 * t / %.1f); }\n", SL_LEN, SL_LEN, SL_A, SL_LAM); fn += sb; } fn += "float cxg(float z){ float T = 6.2831853 / 7200.0; z = mod(z, 7200.0); return 0.0"; for (int i = 0; i < 7; i++){ snprintf(tb, sizeof tb, " + %.2f * sin(T * %d.0 * z + %.3f)", HARM[i][0], (int)HARM[i][1], HARM[i][2]); fn += tb; } for (int i = 0; i < NHP; i++){ snprintf(tb, sizeof tb, " + hpf(z, %.1f, %.1f)", HPZ[i], HPS[i]); fn += tb; } for (int i = 0; i < NSL; i++){ snprintf(tb, sizeof tb, " + slf(z, %.1f)", SLZ[i]); fn += tb; } fn += "; }\nfloat hyg(float z){ float T = 6.2831853 / 7200.0; z = mod(z, 7200.0); return 0.0"; for (int i = 0; i < 4; i++){ snprintf(tb, sizeof tb, " + %.2f * sin(T * %d.0 * z + %.3f)", HILLS ? HYH[i][0] : 0.0, (int)HYH[i][1], HYH[i][2]); fn += tb; } fn += "; }\n"; snprintf(tb, sizeof tb, "const float WET = %.2f, DUST = %.2f;\n", ROAD_WET, ROAD_DUST); fn += tb;
        const size_t at = fsS.find("out vec4 o;\n"); if (at != std::string::npos) fsS.insert(at + 12, fn); }
    const char* fs = fsS.c_str();
    GLuint v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vs, nullptr); glCompileShader(v);
    GLuint f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fs, nullptr); glCompileShader(f);
    gProg = glCreateProgram(); glAttachShader(gProg, v); glAttachShader(gProg, f); glLinkProgram(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uEye = glGetUniformLocation(gProg, "uEye"); uFog = glGetUniformLocation(gProg, "uFog");
    glGenVertexArrays(1, &gVao); glGenBuffers(1, &gVbo); glBindVertexArray(gVao); glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glBufferData(GL_ARRAY_BUFFER, gV.size() * sizeof(V), gV.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*)12);
    glBindVertexArray(0); gV.clear(); gV.shrink_to_fit();
    glGenVertexArrays(1, &gDVao); glGenBuffers(1, &gDVbo); glBindVertexArray(gDVao); glBindBuffer(GL_ARRAY_BUFFER, gDVbo);
    glBufferData(GL_ARRAY_BUFFER, gD.size() * sizeof(V), gD.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*)12);
    glBindVertexArray(0); gD.clear(); gD.shrink_to_fit();
    pineInit();
}
static void draw(const float* VP, const float* eye, const float* fog, float t){
    init();
    glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uEye, 1, eye); glUniform3fv(uFog, 1, fog); glUniform1f(glGetUniformLocation(gProg, "uT"), std::fmod(t, 600.f)); glUniform1f(glGetUniformLocation(gProg, "uRefl"), 0.f); glUniform3f(glGetUniformLocation(gProg, "uSun"), SunLight::gL[0], SunLight::gL[1], SunLight::gL[2]);   // v617: no road reflection in Super smooth
    const bool low = Quality::level == 0;                                  // Super smooth / Low: shorter view, thicker haze at the end hides the cut
    glUniform3f(glGetUniformLocation(gProg, "uFar"), low ? 300.f : 500.f, low ? 1500.f : 4300.f, low ? 1.f : 0.9f);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, BridgeGL::gSoil); glUniform1i(glGetUniformLocation(gProg, "uSoil"), 0);
    glBindVertexArray(gVao);
    { float pl[6][4]; RoadCull::planes(VP, pl); static std::vector<RoadCull::Chunk> nearCk;
      if (low){ nearCk.clear(); for (const auto& c : gCk) if (c.mn[2] < eye[2] + 1500.f && c.mx[2] > eye[2] - 1500.f) nearCk.push_back(c); }
      RoadCull::ranges(low ? nearCk : gCk, pl, gRg);                  // only the chunks inside the camera frustum
      for (const auto& r : gRg) glDrawArrays(GL_TRIANGLES, (GLint)r.first, (GLsizei)r.second); }
    if (!Quality::grassOff){   // grass / flowers / bushes: range follows the graphics settings and Smart Auto
        const float gk = Quality::level == 0 ? 0.5f : std::max(0.3f, std::min(1.f, 0.3f + Quality::grassScale));   // 0.4 -> 0.7, 0.7 and up -> full range
        const int n = (int)gDStart.size() - 1, a = std::max(0, std::min(n, (int)((eye[2] - 120.f * gk - S0) / DCH))), b = std::max(0, std::min(n, (int)((eye[2] + 220.f * gk - S0) / DCH) + 1));
        glBindVertexArray(gDVao); if (gDStart[b] > gDStart[a]) glDrawArrays(GL_TRIANGLES, gDStart[a], gDStart[b] - gDStart[a]);
    }
    glBindVertexArray(0);
    pineDraw(VP, eye, fog, low, std::fmod(t, 600.f));
}
// v120 REALISTIC GUARDRAIL CRASH. The car is a 4.5 x 1.9 m box; every corner that touches the W-beam gets a real rigid-body impulse at that corner (mass + yaw inertia):
//  * a front / rear corner hit throws the nose or tail away from the rail (the car spins off it), a flat side hit just bounces,
//  * a shallow angle graze slides along the rail: steel-on-paint friction (scrape) slows the car and turns it along the rail,
//  * the W-beam is soft: restitution is small and drops with impact speed (a hard hit mostly kills the sideways speed, no rubber-ball bounce),
//  * leaning on the rail while driving along it keeps rubbing (a small constant scrape drag), the car is never left inside the rail.
// Frames: forward F = (sin h, cos h), lateral L = (cos h, -sin h); the speed of a point r on the body is v + yaw * (rz, -rx).
static void collide(CarState& S, double dt){
    if (S.z > 9000.0){ S.z -= 7200.0; TyreFx::reset(); } else if (S.z < 500.0){ S.z += 7200.0; TyreFx::reset(); }   // endless road
    // v119: find the true nearest point on the centre line (foot of the perpendicular). Measuring at the car's own z was wrong in the bends (up to ~0.5 m): the car sank into the guardrail.
    double z0 = S.z;
    for (int it = 0; it < 5; it++){ const double c = cdx(z0), g = (S.x - cx(z0)) * c + (S.z - z0); z0 += g / (1.0 + c * c); }
    float fnx, fnz; nrm(z0, fnx, fnz); const double nx = fnx, nz = fnz;
    const double d = (S.x - cx(z0)) * nx + (S.z - z0) * nz;                        // sideways distance of the car centre from the road centre line
    const double LIM = RAIL - 0.04, SKIN = 0.05, HL = 2.25, HWd = 0.95;             // rail face (car-body limit), contact skin, car half length / width
    const double M = Veh::MASS, IZ = Veh::IZ, MU = 0.14, YAWK = 0.5;                // v626: lower steel-on-paint friction so the body slides along the W-beam instead of sticking
    if (std::fabs(d) < LIM - 2.5) return;                                          // far from both rails
    const double sH = std::sin(S.heading), cH = std::cos(S.heading);
    for (int sg = 1; sg >= -1; sg -= 2){                                           // +1: rail on the +normal side, -1: the other one
        const double wx = -sg * nx, wz = -sg * nz;                                 // rail normal, pointing onto the road
        double deep = -1e9;
        for (int c = 0; c < 4; c++){
            const double f = (c & 1) ? -HL : HL, l = (c & 2) ? -HWd : HWd, rx = f * sH + l * cH, rz = f * cH - l * sH;
            deep = std::max(deep, sg * (d + rx * nx + rz * nz) - LIM);
        }
        if (deep <= -SKIN) continue;
        if (deep > 0){ S.x += wx * deep; S.z += wz * deep; }                       // push the car out of the rail along the rail normal
        const double pushed = deep > 0 ? deep : 0.0;
        for (int c = 0; c < 4; c++){
            const double f = (c & 1) ? -HL : HL, l = (c & 2) ? -HWd : HWd, rx = f * sH + l * cH, rz = f * cH - l * sH;
            if (sg * (d + rx * nx + rz * nz) - LIM - pushed <= -SKIN) continue;    // this corner does not touch
            const double vcx = S.speed * sH + S.vy * cH, vcz = S.speed * cH - S.vy * sH;
            const double vx = vcx + S.yaw * rz, vz = vcz - S.yaw * rx;             // speed of this corner
            const double vn = vx * wx + vz * wz;                                   // < 0: moving into the rail
            const double tx = -wz, tz = wx, vt = vx * tx + vz * tz;                // along the rail
            const double k = rz * wx - rx * wz, kt = rz * tx - rx * tz;            // how much yaw this corner's push creates
            double jn = 0;
            if (vn < 0){ const double e = 0.04 + 0.20 * std::exp(vn / 8.0); jn = -(1.0 + e) * vn / (1.0 / M + k * k / IZ); }   // soft W-beam: e 0.24 (crawling) -> 0.06 (hard hit)
            double jt = -vt / (1.0 / M + kt * kt / IZ);                            // friction impulse that would stop the slide at this corner
            const double jmax = MU * std::max(jn, M * 2.5 * std::max(dt, 0.0));    // v626: softer continuous scrape drag; retain a small realistic loss of speed while rubbing the rail
            jt = std::max(-jmax, std::min(jmax, jt));
            const double dvx = (jn * wx + jt * tx) / M, dvz = (jn * wz + jt * tz) / M;
            S.speed += dvx * sH + dvz * cH; S.vy += dvx * cH - dvz * sH;
            S.yaw += YAWK * (jn * k + jt * kt) / IZ;   // YAWK < 1: the crumpling beam / bumper soaks up part of the spin
        }
        S.yaw = std::max(-1.8, std::min(1.8, S.yaw));
    }
}
}

// Horizon Drift - TRAFFIC LIGHTS at the road junctions.
//  * every paved junction with 3 or 4 arms gets a signal on each arm: a grey pole on the right-hand kerb with a mast arm that carries a signal head
//    over the driving lane, plus a second head on the pole at eye level; a white stop line across the lane and a zebra crossing just beyond it
//  * a head = black housing + black back plate + 3 lamps (red / amber / green, with a little visor over each); the lit lamp glows (stronger at night) and
//    gets a soft halo that is only visible from the front (lamps are dim when seen from the side, invisible from behind)
//  * the arms of a junction are split into two groups (the roads that run along one axis / the roads across it). Cycle of every junction:
//    group 0 green -> amber 3 s -> all red 1.8 s -> group 1 green -> amber -> all red. Every junction has its own time offset, major roads get a longer green
//  * AI traffic (traffic.h) reads the lights through Signals::ahead(): it brakes smoothly to stop at the line on red / amber, queues up behind
//    the first car and moves off on green. A car that is already too close to stop on amber drives through (dilemma zone), like a real driver
//  * Signals::gExits lists, for every road node, the roads a car can continue on, so that AI cars now drive THROUGH the junctions (straight on mostly,
//    sometimes turning) instead of vanishing in front of them
//  Static geometry is built once, only the lamps (a few discs) are rebuilt per frame for the signals near the camera.
#pragma once
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "road.h"
#include "frustum.h"

namespace Signals {

static bool   gOn = true;
static const int RED = 0, YEL = 1, GRN = 2;
static const double YEL_T = 3.0, ALLRED_T = 1.8;
static double gClock = 0.0;                         // seconds of game time (stops while paused)

struct Junction { double x = 0, z = 0, g0 = 12, g1 = 12, off = 0; };
struct Arm {                                         // one approach to a junction
    int junc = 0, group = 0, edge = 0, dir = 1;      // dir = travel direction (+1 / -1 along the edge) of the cars that approach the junction here
    double sStop = 0;                                // arc position (m) of the stop line on the edge
    float cx = 0, cz = 0, cy = 0;                    // pole position (for distance + frustum culling); cy = road height at the pole
    uint32_t sFirst = 0, sCount = 0, mFirst = 0, mCount = 0;   // index ranges: solid parts / road markings
};
struct Exit { int edge; double s; int dir; double ox, oz; };   // a road that leaves a node: car starts at arc s moving dir; (ox, oz) = unit direction it leaves in
struct Head { float p[3], F[3], L[3], U[3]; int arm; };

static std::vector<Junction> gJ;
static std::vector<Arm> gArms;
static std::vector<Head> gHeads;
static std::vector<std::vector<int>> gByEdge;        // arms of every edge
static std::vector<std::vector<Exit>> gExits;        // per node: where a car can go on
static std::vector<float> gV; static std::vector<uint32_t> gI;     // static geometry (13 floats / vertex: pos, normal, colour, glow, material, u, v)
static std::vector<float> dV; static std::vector<uint32_t> dI;     // lamps, rebuilt every frame
static std::vector<float> hV;                                       // halos (pos 3, uv 2, colour 3)
static bool gBuilt = false, gOk = false;

static GLuint gProg = 0, gVaoS = 0, gVboS = 0, gIboS = 0, gVaoD = 0, gVboD = 0, gIboD = 0;
static GLuint gProgH = 0, gVaoH = 0, gVboH = 0;
static GLint uVP = -1, uCam = -1, uNight = -1, uVPh = -1;

// ------------------------------------------------------------------------------------------------ controller
static double cycleLen(const Junction& j){ return j.g0 + j.g1 + 2.0 * (YEL_T + ALLRED_T); }
// colour shown to `group` of junction j now; remain = seconds until it changes
static int stateOf(const Junction& j, int group, double& remain){
    const double C = cycleLen(j); double t = std::fmod(gClock + j.off, C); if (t < 0) t += C;
    const double a0 = group == 0 ? 0.0 : j.g0 + YEL_T + ALLRED_T, gg = group == 0 ? j.g0 : j.g1;
    double u = std::fmod(t - a0, C); if (u < 0) u += C;
    if (u < gg){ remain = gg - u; return GRN; }
    if (u < gg + YEL_T){ remain = gg + YEL_T - u; return YEL; }
    remain = C - u; return RED;
}
static inline int armState(const Arm& a){ double r; return stateOf(gJ[a.junc], a.group, r); }
static void tick(double dt){ if (dt > 0.0 && dt < 1.0) gClock += dt; }

// nearest signal ahead of a car on `edge` at arc position s moving dir (+1 / -1). dist = metres from the car CENTRE to the stop line (>= -3)
static bool ahead(int edge, double s, int dir, double& dist, int& col, double& remain){
    return false;   // signals removed: AI cars do not stop at invisible lights
    if (!gBuilt || !gOn || edge < 0 || (size_t)edge >= gByEdge.size()) return false;
    double best = 1e9; int bi = -1;
    for (int ai : gByEdge[edge]){ const Arm& a = gArms[ai]; if (a.dir != dir) continue;
        const double d = (a.sStop - s) * dir; if (d < -3.0 || d > 80.0 || d >= best) continue; best = d; bi = ai; }
    if (bi < 0) return false;
    dist = best; col = stateOf(gJ[gArms[bi].junc], gArms[bi].group, remain); return true;
}
static bool hasExit(int node, int exceptEdge){
    if (node < 0 || (size_t)node >= gExits.size()) return false;
    for (const Exit& x : gExits[node]) if (x.edge != exceptEdge) return true;
    return false;
}

// ------------------------------------------------------------------------------------------------ geometry helpers
struct P { double x, y, z; };
static inline P add(P a, P b){ return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline P mul(P a, double k){ return {a.x * k, a.y * k, a.z * k}; }
static inline P cross3(P a, P b){ return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x}; }
static inline P unit(P a){ const double l = std::sqrt(a.x*a.x + a.y*a.y + a.z*a.z); if (l < 1e-9) return {0, 1, 0}; return {a.x / l, a.y / l, a.z / l}; }

// materials (procedural textures in the fragment shader): 0 plain, 1 galvanised steel, 2 satin plastic, 3 worn road paint, 4 LED lens, 5 retro-reflective strip, 6 concrete
enum { M_PLAIN = 0, M_STEEL = 1, M_PLASTIC = 2, M_PAINT = 3, M_LENS = 4, M_REFL = 5, M_CONC = 6 };
static inline void pv(std::vector<float>& V, double x, double y, double z, double nx, double ny, double nz, const float* c, float g, int mat = 0, double u = 0, double v = 0){
    V.push_back((float)x); V.push_back((float)y); V.push_back((float)z); V.push_back((float)nx); V.push_back((float)ny); V.push_back((float)nz);
    V.push_back(c[0]); V.push_back(c[1]); V.push_back(c[2]); V.push_back(g); V.push_back((float)mat); V.push_back((float)u); V.push_back((float)v);
}
// oriented box: centre c, three orthogonal unit axes a[0..2] with half sizes h[0..2]
static void boxW(std::vector<float>& V, std::vector<uint32_t>& I, P c, const P* a, const double* h, const float* col, float glow, int mat = 0){
    for (int ax = 0; ax < 3; ax++) for (int sg = -1; sg <= 1; sg += 2){
        const int b = (ax + 1) % 3, d = (ax + 2) % 3; const uint32_t base = (uint32_t)(V.size() / 13);
        for (int k = 0; k < 4; k++){
            const double sb = (k & 1) ? 1.0 : -1.0, sd = (k & 2) ? 1.0 : -1.0;
            const P q = {c.x + a[ax].x*h[ax]*sg + a[b].x*h[b]*sb + a[d].x*h[d]*sd, c.y + a[ax].y*h[ax]*sg + a[b].y*h[b]*sb + a[d].y*h[d]*sd, c.z + a[ax].z*h[ax]*sg + a[b].z*h[b]*sb + a[d].z*h[d]*sd};
            pv(V, q.x, q.y, q.z, a[ax].x*sg, a[ax].y*sg, a[ax].z*sg, col, glow, mat, sb * h[b], sd * h[d]);
        }
        I.insert(I.end(), {base, base + 1, base + 2, base + 1, base + 3, base + 2});
    }
}
static void tubeW(std::vector<float>& V, std::vector<uint32_t>& I, P a, P b, double ra, double rb, int n, const float* col, int mat = 0){
    const P ax = unit({b.x - a.x, b.y - a.y, b.z - a.z}); const P u = std::fabs(ax.y) < 0.95 ? unit(cross3(ax, {0, 1, 0})) : P{1, 0, 0}; const P v = unit(cross3(ax, u));
    const uint32_t base = (uint32_t)(V.size() / 13); const double tl = std::sqrt((b.x-a.x)*(b.x-a.x) + (b.y-a.y)*(b.y-a.y) + (b.z-a.z)*(b.z-a.z));
    for (int i = 0; i < n; i++){ const double th = i * 6.283185307 / n, cs = std::cos(th), sn = std::sin(th); const P d = {u.x*cs + v.x*sn, u.y*cs + v.y*sn, u.z*cs + v.z*sn};
        pv(V, a.x + d.x*ra, a.y + d.y*ra, a.z + d.z*ra, d.x, d.y, d.z, col, 0.f, mat, th, 0.0); pv(V, b.x + d.x*rb, b.y + d.y*rb, b.z + d.z*rb, d.x, d.y, d.z, col, 0.f, mat, th, tl); }
    for (int i = 0; i < n; i++){ const uint32_t a0 = base + i*2, b0 = base + ((i + 1) % n) * 2; I.insert(I.end(), {a0, b0, a0 + 1, a0 + 1, b0, b0 + 1}); }
    for (int e = 0; e < 2; e++){      // end caps
        const P c0 = e ? b : a; const double rr = e ? rb : ra; const P nn = e ? ax : mul(ax, -1.0);
        const uint32_t ctr = (uint32_t)(V.size() / 13); pv(V, c0.x, c0.y, c0.z, nn.x, nn.y, nn.z, col, 0.f, mat, 0, 0); const uint32_t r0 = (uint32_t)(V.size() / 13);
        for (int i = 0; i < n; i++){ const double th = i * 6.283185307 / n, cs = std::cos(th), sn = std::sin(th);
            pv(V, c0.x + (u.x*cs + v.x*sn)*rr, c0.y + (u.y*cs + v.y*sn)*rr, c0.z + (u.z*cs + v.z*sn)*rr, nn.x, nn.y, nn.z, col, 0.f, mat, th, 0); }
        for (int i = 0; i < n; i++) I.insert(I.end(), {r0 + (uint32_t)i, r0 + (uint32_t)((i + 1) % n), ctr});
    }
}
// flat road marking: quad from 4 ground points, lifted a hair above the tarmac
static double roadY(double x, double z){
    double y = Terrain::driveH(x, z) + Road::ROAD_SURF;
    const double s0 = Bridge::gS, t0 = Bridge::gTx, t1 = Bridge::gTz;
    double b = Bridge::lift(x, z); Bridge::gS = s0; Bridge::gTx = t0; Bridge::gTz = t1;
    const double st = Strait::lift(x, z);
    return y + std::max(0.0, std::max(b, st));
}
static void paint(const P* q, const float* col){
    const uint32_t base = (uint32_t)(gV.size() / 13);
    for (int k = 0; k < 4; k++) pv(gV, q[k].x, roadY(q[k].x, q[k].z) + 0.035, q[k].z, 0, 1, 0, col, 0.f, M_PAINT);
    gI.insert(gI.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

// a signal head (housing, back plate, visors). centre c, F = facing direction (towards the driver), static part only; the lamps come later
static void head(P c, P F, int armIdx){
    const P U = {0, 1, 0}; const P L = cross3(U, F);
    const float blk[3] = {0.020f, 0.021f, 0.024f}, plate[3] = {0.030f, 0.031f, 0.034f}, edge[3] = {0.85f, 0.80f, 0.20f};
    { const P ax[3] = {F, U, L}; const double h[3] = {0.13, 0.56, 0.17}; boxW(gV, gI, c, ax, h, blk, 0.f, M_PLASTIC); }                                   // housing
    { const P ax[3] = {F, U, L}; const double h[3] = {0.014, 0.66, 0.37}; boxW(gV, gI, add(c, mul(F, -0.145)), ax, h, plate, 0.f, M_PLASTIC); }            // back plate
    { const P ax[3] = {F, U, L}; const double h[3] = {0.006, 0.66, 0.012}; for (int s = -1; s <= 1; s += 2) boxW(gV, gI, add(add(c, mul(F, -0.128)), mul(L, 0.358 * s)), ax, h, edge, 0.f, M_REFL); }   // reflective edge strips
    for (int k = 0; k < 3; k++){ const double lu = (1 - k) * 0.36;                                                                          // visors over the lamps
        const P ax[3] = {F, U, L}; const double h[3] = {0.095, 0.012, 0.145};
        boxW(gV, gI, add(add(c, mul(U, lu + 0.135)), mul(F, 0.20)), ax, h, blk, 0.f, M_PLASTIC);
        const double hs[3] = {0.095, 0.115, 0.012}; for (int s = -1; s <= 1; s += 2) boxW(gV, gI, add(add(c, mul(U, lu + 0.02)), add(mul(F, 0.20), mul(L, 0.145 * s))), ax, hs, blk, 0.f, M_PLASTIC); }   // cheeks
    Head h; h.p[0] = (float)c.x; h.p[1] = (float)c.y; h.p[2] = (float)c.z; h.F[0] = (float)F.x; h.F[1] = (float)F.y; h.F[2] = (float)F.z;
    h.L[0] = (float)L.x; h.L[1] = (float)L.y; h.L[2] = (float)L.z; h.U[0] = 0; h.U[1] = 1; h.U[2] = 0; h.arm = armIdx; gHeads.push_back(h);
}

// ------------------------------------------------------------------------------------------------ build
struct Cand { int edge; double sNode; int appr; double ox, oz, hw, fl, rj; };

static void build(){
    if (gBuilt) return;
    const auto& defs = Road::edgeDefs(); const int NE = (int)std::min(Road::gNet.roads.size(), defs.size());
    gExits.assign(Road::NODE_N, std::vector<Exit>()); gByEdge.assign(Road::gNet.roads.size(), std::vector<int>());
    for (int nd = 0; nd < Road::NODE_N; nd++){
        const double nx = Road::NODES[nd][0], nz = Road::NODES[nd][1]; if (nx > 1280.0) continue;
        std::vector<Cand> cs;
        for (int e = 0; e < NE; e++){
            if (Road::isDirt(e)) continue; const Road::Curve& c = Road::gNet.roads[e]; const double len = c.length(); if (len < 30.0) continue;
            if (defs[e].a == nd){ const Road::V3 t = c.getTangentAt(0.0); const double l = std::max(1e-6, std::hypot(t.x, t.z)); cs.push_back({e, 0.0, -1, t.x / l, t.z / l, c.hw, c.flA, c.rA}); }
            if (defs[e].b == nd){ const Road::V3 t = c.getTangentAt(1.0); const double l = std::max(1e-6, std::hypot(t.x, t.z)); cs.push_back({e, len, 1, -t.x / l, -t.z / l, c.hw, c.flB, c.rB}); }
            if (defs[e].a == nd || defs[e].b == nd) continue;
            // a road that passes straight through this node (a T on the road): coarse search, then refine
            int cnt = std::max(8, (int)std::ceil(len / 6.0)); double bd = 1e18, bt = 0;
            for (int k = 0; k <= cnt; k++){ const double t = std::min((double)k / cnt, 0.99999); const Road::V3 q = c.getPointAt(t); const double d = std::hypot(q.x - nx, q.z - nz); if (d < bd){ bd = d; bt = t; } }
            if (bd > 8.0) continue;
            const double t0 = std::max(0.0, bt - 8.0 / len), t1 = std::min(0.99999, bt + 8.0 / len); bd = 1e18;
            for (int k = 0; k <= 32; k++){ const double t = t0 + (t1 - t0) * k / 32.0; const Road::V3 q = c.getPointAt(t); const double d = std::hypot(q.x - nx, q.z - nz); if (d < bd){ bd = d; bt = t; } }
            if (bd > 2.5) continue; const double sN = bt * len; if (sN < 12.0 || sN > len - 12.0) continue;
            const Road::V3 t = c.getTangentAt(bt); const double l = std::max(1e-6, std::hypot(t.x, t.z)); const double tx = t.x / l, tz = t.z / l;
            cs.push_back({e, sN, 1, -tx, -tz, c.hw, 6.0, c.hw});           // cars coming from lower s: they leave the node towards lower s, i.e. against the tangent
            cs.push_back({e, sN, -1, tx, tz, c.hw, 6.0, c.hw});
        }
        for (const Cand& k : cs){ const Road::Curve& c = Road::gNet.roads[k.edge]; const double len = c.length();       // exits: a car leaving the node onto this road
            Exit x; x.edge = k.edge; x.dir = -k.appr; x.s = std::min(std::max(k.sNode - k.appr * 3.0, 1.5), len - 1.5); x.ox = k.ox; x.oz = k.oz; gExits[nd].push_back(x); }
        if (cs.size() < 3) continue;                                          // a bend, a dead end: no signals
        if (std::fabs(River::riverSd(nx, nz)) < 40.0) continue;               // not next to a river / bridge ramp

        // two groups: the roads along the axis of the most opposite pair, and the rest
        size_t bi = 0, bj = 1; double bdot = 2.0;
        for (size_t i = 0; i < cs.size(); i++) for (size_t j = i + 1; j < cs.size(); j++){ const double d = cs[i].ox * cs[j].ox + cs[i].oz * cs[j].oz; if (d < bdot){ bdot = d; bi = i; bj = j; } }
        (void)bj; const double ax = cs[bi].ox, az = cs[bi].oz;
        std::vector<int> grp(cs.size()); int n[2] = {0, 0}; bool hwy[2] = {false, false};
        for (size_t i = 0; i < cs.size(); i++){ grp[i] = std::fabs(cs[i].ox * az - cs[i].oz * ax) < 0.7071 ? 0 : 1; n[grp[i]]++; if (cs[i].hw >= 6.0) hwy[grp[i]] = true; }
        if (!n[0] || !n[1]) continue;
        Junction J; J.x = nx; J.z = nz;
        J.g0 = 9.0 + (n[0] >= 2 ? 3.0 : 0.0) + (hwy[0] ? 7.0 : 0.0); J.g1 = 9.0 + (n[1] >= 2 ? 3.0 : 0.0) + (hwy[1] ? 7.0 : 0.0);
        J.off = std::fmod(nd * 7.31 + 3.7, 1.0) * cycleLen(J) + nd * 5.0;
        const int ji = (int)gJ.size(); gJ.push_back(J);

        for (size_t i = 0; i < cs.size(); i++){
            const Cand& k = cs[i]; const Road::Curve& c = Road::gNet.roads[k.edge]; const double len = c.length();
            double mouth = std::max(k.rj, 3.5); for (size_t o = 0; o < cs.size(); o++) if (o != i) mouth = std::max(mouth, cs[o].hw);
            const double stopD = mouth + std::max(k.fl, 6.0) + 2.0, sStop = k.sNode - k.appr * stopD;
            if (sStop < 10.0 || sStop > len - 10.0) continue;
            Arm A; A.junc = ji; A.group = grp[i]; A.edge = k.edge; A.dir = k.appr; A.sStop = sStop;
            const int ai = (int)gArms.size();

            const double u = sStop / len; const Road::V3 pc = c.getPointAt(u); Road::V3 tg = c.getTangentAt(u);
            double tl = std::hypot(tg.x, tg.z); if (tl < 1e-9) tl = 1;
            const P T = {tg.x / tl * k.appr, 0, tg.z / tl * k.appr}, R = {-T.z, 0, T.x};                 // travel direction, right-hand side
            const double hw = c.hw;
            auto at = [&](double along, double lat){ return P{pc.x + T.x * along + R.x * lat, 0, pc.z + T.z * along + R.z * lat}; };

            // --- road markings: stop line over the driving half + zebra crossing across the whole road, 1 m beyond the line
            A.mFirst = (uint32_t)gI.size();
            const float white[3] = {0.93f, 0.93f, 0.90f};
            { P q[4] = {at(-0.20, 0.12), at(0.20, 0.12), at(0.20, hw - 0.12), at(-0.20, hw - 0.12)}; paint(q, white); }
            { const int nb = std::max(2, (int)std::floor(2.0 * hw / 1.1)); const double w = 2.0 * hw / nb;
              for (int b = 0; b < nb; b++){ const double l0 = -hw + b * w + 0.14, l1 = -hw + (b + 1) * w - 0.14; P q[4] = {at(1.0, l0), at(4.0, l0), at(4.0, l1), at(1.0, l1)}; paint(q, white); } }
            A.mCount = (uint32_t)gI.size() - A.mFirst;

            // --- the pole + mast arm + heads
            A.sFirst = (uint32_t)gI.size();
            const double sP = sStop + k.appr * 0.5;
            const double ex = std::max(Road::connExtra(c, sP, 1), Road::connExtra(c, sP, -1));
            const double latP = hw + ex + 1.2, lane = std::max(1.2, hw * 0.5);
            const P base = at(0.5, latP); const double gy = roadY(base.x, base.z) - 0.06;
            const float grey[3] = {0.55f, 0.57f, 0.59f}, dark[3] = {0.20f, 0.21f, 0.22f}, conc[3] = {0.52f, 0.51f, 0.48f};
            tubeW(gV, gI, {base.x, gy - 0.4, base.z}, {base.x, gy + 0.55, base.z}, 0.17, 0.17, 10, conc, M_CONC);                      // foot
            tubeW(gV, gI, {base.x, gy + 0.5, base.z}, {base.x, gy + 6.0, base.z}, 0.095, 0.075, 10, grey, M_STEEL);                     // pole
            const double armY = gy + 5.55; const P armEnd = at(0.5, lane);
            tubeW(gV, gI, {base.x, armY, base.z}, {armEnd.x, armY, armEnd.z}, 0.065, 0.048, 8, grey, M_STEEL);                         // mast arm over the lane
            tubeW(gV, gI, {base.x, armY - 0.55, base.z}, {(base.x + armEnd.x) * 0.5, armY - 0.05, (base.z + armEnd.z) * 0.5}, 0.03, 0.03, 6, grey, M_STEEL);   // brace
            const P F = {-T.x, 0, -T.z};
            tubeW(gV, gI, {armEnd.x, armY + 0.02, armEnd.z}, {armEnd.x, armY - 0.2, armEnd.z}, 0.035, 0.035, 6, dark, M_PLASTIC);          // hanger
            head({armEnd.x, armY - 0.2 - 0.56, armEnd.z}, F, ai);                                                              // overhead head over the lane
            const P hb = at(0.5, latP - 0.5);
            tubeW(gV, gI, {base.x, gy + 2.55, base.z}, {hb.x, gy + 2.55, hb.z}, 0.04, 0.04, 6, dark, M_PLASTIC);                          // bracket
            head({hb.x, gy + 2.55 + 0.1, hb.z}, F, ai);                                                                         // eye-level head on the pole
            A.sCount = (uint32_t)gI.size() - A.sFirst;
            A.cx = (float)base.x; A.cz = (float)base.z; A.cy = (float)gy;
            gArms.push_back(A); gByEdge[k.edge].push_back(ai);
        }
    }
    gBuilt = true;
}

// ------------------------------------------------------------------------------------------------ GL
static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec4 cg; layout(location=3) in vec3 mu;
uniform mat4 uVP; out vec3 vn; out vec3 wp; out vec4 vcg; out vec3 vmu;
void main(){ wp = p; vn = n; vcg = cg; vmu = mu; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision highp float;
in vec3 vn; in vec3 wp; in vec4 vcg; in vec3 vmu; uniform vec3 uCam; uniform float uNight; out vec4 o;
float hsh(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hsh(i), hsh(i + vec2(1, 0)), f.x), mix(hsh(i + vec2(0, 1)), hsh(i + vec2(1, 1)), f.x), f.y); }
void main(){
  vec3 N = normalize(vn); if (!gl_FrontFacing) N = -N;
  vec3 base = pow(vcg.rgb, vec3(2.2));
  float mat = vmu.x; vec2 uv = vmu.yz; float spec = 0.0, shin = 30.0, lensK = 1.0;
  vec3 L = SUNL; vec3 V = normalize(uCam - wp);
  if (mat > 0.5 && mat < 1.5){                                              // galvanised steel: vertical brushing, dull dirt band at the foot, soft sheen
    float streak = vnoise(vec2(uv.x * 6.0, uv.y * 1.5)) * 0.6 + vnoise(vec2(uv.x * 23.0, uv.y * 0.35)) * 0.4;
    base *= 0.78 + 0.40 * streak;
    base = mix(base, base * vec3(0.55, 0.50, 0.42), 0.35 * vnoise(wp.xz * 9.0 + wp.y * 3.0));
    spec = 0.55; shin = 38.0;
  } else if (mat > 1.5 && mat < 2.5){                                       // satin ABS plastic: fine grain
    base *= 0.90 + 0.22 * vnoise(wp.xz * 70.0 + wp.y * 55.0);
    spec = 0.20; shin = 24.0;
  } else if (mat > 2.5 && mat < 3.5){                                       // road paint: worn thermoplastic, tarmac shows through, tyre-dark patches
    float n1 = vnoise(wp.xz * 5.5), n2 = vnoise(wp.xz * 37.0), n3 = vnoise(wp.xz * 1.3);
    float wear = smoothstep(0.50, 0.82, n1 * 0.55 + n2 * 0.45 + n3 * 0.25);
    base = mix(base * (0.80 + 0.2 * n2), pow(vec3(0.20, 0.20, 0.21), vec3(2.2)), wear * 0.75);
    base *= 1.0 - 0.18 * smoothstep(0.55, 0.9, n3);
    spec = 0.04;
  } else if (mat > 3.5 && mat < 4.5){                                       // LED lens: dot matrix, dark rim, small glass highlight
    float r = length(uv); vec2 cell = fract(uv * 5.5) - 0.5; float dotv = smoothstep(0.47, 0.22, length(cell));
    float rim = smoothstep(1.0, 0.78, r);
    lensK = (0.45 + 0.75 * dotv) * rim;
    base *= 0.6 + 0.4 * dotv;
    spec = 0.0;
    base += vec3(1.0) * 0.20 * smoothstep(0.34, 0.0, length(uv - vec2(-0.38, 0.42))) * (1.0 - step(0.5, vcg.a));
  } else if (mat > 4.5 && mat < 5.5){                                       // retro-reflective tape: glitter
    float gl = hsh(floor(wp.xz * 90.0 + wp.y * 90.0)); base *= 0.85 + 0.35 * gl; spec = 0.5; shin = 60.0;
  } else if (mat > 5.5){                                                    // concrete footing: speckle + stains
    base *= 0.72 + 0.50 * vnoise(wp.xz * 28.0 + wp.y * 17.0) * (0.6 + 0.4 * vnoise(wp.xz * 4.0));
    spec = 0.0;
  }
  float d = max(dot(N, L), 0.0), wrap = max(dot(N, L) * 0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.20, 0.18, 0.13), vec3(0.32, 0.39, 0.50), N.y * 0.5 + 0.5);
  vec3 lit = base * (amb + vec3(1.0, 0.93, 0.78) * (0.78 * d + 0.12 * wrap));
  vec3 H = normalize(L + V); lit += vec3(1.0, 0.95, 0.85) * spec * pow(max(dot(N, H), 0.0), shin) * step(0.0, dot(N, L));
  float e = vcg.a * (0.9 + 1.2 * uNight) * lensK;                           // lit lamps: bright by day, brighter at night
  lit += pow(vcg.rgb, vec3(2.2)) * e * 2.4;
  vec3 c = pow(lit, vec3(1.0 / 2.2));
  c = mix(c, vec3(0.62, 0.80, 0.95), clamp(length(uCam - wp) / 3750.0, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";
static const char* VSH = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec2 uv; layout(location=2) in vec3 c;
uniform mat4 uVP; out vec2 vuv; out vec3 vc;
void main(){ vuv = uv; vc = c; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* FSH = R"GLSL(#version 300 es
precision highp float;
in vec2 vuv; in vec3 vc; out vec4 o;
void main(){ float d = length(vuv); if (d >= 1.0) discard; float g = pow(1.0 - d, 3.0); float core = smoothstep(0.20, 0.0, d); o = vec4(vc * (0.55 * g + 1.1 * core), 1.0); }
)GLSL";
static GLuint sh(GLenum t, const char* s){ GLuint x = glCreateShader(t); SunLight::shaderSource(x, s); glCompileShader(x); return x; }

// call once with a current GL context, after Road::init() and Terrain / River are ready
static void init(){
    if (gOk) return;
    build(); if (gArms.empty()) return;
    gProg = glCreateProgram(); glAttachShader(gProg, sh(GL_VERTEX_SHADER, VS)); glAttachShader(gProg, sh(GL_FRAGMENT_SHADER, FS)); glLinkProgram(gProg); SunLight::attach(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uCam = glGetUniformLocation(gProg, "uCam"); uNight = glGetUniformLocation(gProg, "uNight");
    gProgH = glCreateProgram(); glAttachShader(gProgH, sh(GL_VERTEX_SHADER, VSH)); glAttachShader(gProgH, sh(GL_FRAGMENT_SHADER, FSH)); glLinkProgram(gProgH);
    uVPh = glGetUniformLocation(gProgH, "uVP");
    auto layout = [](){ glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 52, (void*)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 52, (void*)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 52, (void*)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, 52, (void*)40); };
    glGenVertexArrays(1, &gVaoS); glBindVertexArray(gVaoS);
    glGenBuffers(1, &gVboS); glBindBuffer(GL_ARRAY_BUFFER, gVboS); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(gV.size() * 4), gV.data(), GL_STATIC_DRAW); layout();
    glGenBuffers(1, &gIboS); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIboS); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(gI.size() * 4), gI.data(), GL_STATIC_DRAW);
    glGenVertexArrays(1, &gVaoD); glBindVertexArray(gVaoD);
    glGenBuffers(1, &gVboD); glBindBuffer(GL_ARRAY_BUFFER, gVboD); layout();
    glGenBuffers(1, &gIboD); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIboD);
    glGenVertexArrays(1, &gVaoH); glBindVertexArray(gVaoH);
    glGenBuffers(1, &gVboH); glBindBuffer(GL_ARRAY_BUFFER, gVboH);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 32, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 32, (void*)20);
    glBindVertexArray(0);
    std::vector<float>().swap(gV); std::vector<uint32_t>().swap(gI); gOk = true;
}

static const float LAMP_ON[3][3] = {{1.0f, 0.05f, 0.03f}, {1.0f, 0.62f, 0.03f}, {0.05f, 1.0f, 0.38f}};   // red, amber, green
static const double LAMP_U[3] = {0.36, 0.0, -0.36};

static void lampDisc(const Head& h, int k, bool on){
    const float* c = LAMP_ON[k]; const float col[3] = {on ? c[0] : c[0] * 0.10f, on ? c[1] : c[1] * 0.10f, on ? c[2] : c[2] * 0.10f};
    const double r = 0.115; const double cx = h.p[0] + h.U[0] * LAMP_U[k] + h.F[0] * 0.138, cy = h.p[1] + h.U[1] * LAMP_U[k] + h.F[1] * 0.138, cz = h.p[2] + h.U[2] * LAMP_U[k] + h.F[2] * 0.138;
    const uint32_t base = (uint32_t)(dV.size() / 13); const float g = on ? 3.0f : 0.f;
    pv(dV, cx, cy, cz, h.F[0], h.F[1], h.F[2], col, g, M_LENS, 0, 0);
    for (int i = 0; i < 12; i++){ const double th = i * 6.283185307 / 12, cs = std::cos(th) * r, sn = std::sin(th) * r;
        pv(dV, cx + h.L[0] * cs + h.U[0] * sn, cy + h.L[1] * cs + h.U[1] * sn, cz + h.L[2] * cs + h.U[2] * sn, h.F[0], h.F[1], h.F[2], col, g, M_LENS, std::cos(th), std::sin(th)); }
    for (int i = 0; i < 12; i++) dI.insert(dI.end(), {base, base + 1 + (uint32_t)i, base + 1 + (uint32_t)((i + 1) % 12)});
}

// solid parts + markings + lamps. night = 0..1, distScale = Quality::distScale()
static void draw(const float* VP, const float* eye, float night, float distScale){
    if (!gOk || !gOn) return;
    const double lim = 300.0 * distScale, lim2 = lim * lim;
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uCam, 1, eye); glUniform1f(uNight, night);
    glBindVertexArray(gVaoS);
    Frustum::Planes fr; Frustum::build(VP, fr);                                                    // junctions outside the camera view are skipped
    const float armR = 32.f;                                                                       // a junction arm (pole + mast arm + heads + markings) fits in this radius
    for (const Arm& a : gArms){ const double dx = a.cx - eye[0], dz = a.cz - eye[2]; if (dx*dx + dz*dz > lim2 || !a.sCount) continue;
        if (Frustum::outSphere(fr, a.cx, a.cy + 4.f, a.cz, armR)) continue;
        glDrawElements(GL_TRIANGLES, (GLsizei)a.sCount, GL_UNSIGNED_INT, (void*)(uintptr_t)(a.sFirst * 4)); }
    glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.0f, -4.0f);
    const double lm = 170.0 * distScale, lm2 = lm * lm;
    for (const Arm& a : gArms){ const double dx = a.cx - eye[0], dz = a.cz - eye[2]; if (dx*dx + dz*dz > lm2 || !a.mCount) continue;
        if (Frustum::outSphere(fr, a.cx, a.cy + 4.f, a.cz, armR)) continue;
        glDrawElements(GL_TRIANGLES, (GLsizei)a.mCount, GL_UNSIGNED_INT, (void*)(uintptr_t)(a.mFirst * 4)); }
    glDisable(GL_POLYGON_OFFSET_FILL);
    // lamps
    dV.clear(); dI.clear();
    for (const Head& h : gHeads){ const double dx = h.p[0] - eye[0], dz = h.p[2] - eye[2]; if (dx*dx + dz*dz > lim2) continue;
        if (Frustum::outSphere(fr, h.p[0], h.p[1], h.p[2], 2.f)) continue;
        const int st = armState(gArms[h.arm]); for (int k = 0; k < 3; k++) lampDisc(h, k, st == k); }
    if (!dI.empty()){
        glBindVertexArray(gVaoD);
        glBindBuffer(GL_ARRAY_BUFFER, gVboD); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(dV.size() * 4), dV.data(), GL_STREAM_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIboD); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(dI.size() * 4), dI.data(), GL_STREAM_DRAW);
        glDrawElements(GL_TRIANGLES, (GLsizei)dI.size(), GL_UNSIGNED_INT, 0);
    }
    glBindVertexArray(0);
}

// after NightGL::overlay(): the lit lamps bloom (soft additive sprite, only seen from the front)
static void drawHalos(const float* VP, const float* eye, float night, float distScale){
    if (!gOk || !gOn) return;
    const double lim = 300.0 * distScale, lim2 = lim * lim; hV.clear();
    const float inten = 0.30f + 1.0f * night;
    Frustum::Planes fr; Frustum::build(VP, fr);
    for (const Head& h : gHeads){ const double dx = h.p[0] - eye[0], dz = h.p[2] - eye[2]; if (dx*dx + dz*dz > lim2) continue;
        if (Frustum::outSphere(fr, h.p[0], h.p[1], h.p[2], 5.f)) continue;                      // halo sprite is at most 3.2 m wide
        const int st = armState(gArms[h.arm]); const double px = h.p[0] + h.U[0] * LAMP_U[st] + h.F[0] * 0.17, py = h.p[1] + h.U[1] * LAMP_U[st] + h.F[1] * 0.17, pz = h.p[2] + h.U[2] * LAMP_U[st] + h.F[2] * 0.17;
        double vx = eye[0] - px, vy = eye[1] - py, vz = eye[2] - pz; const double dist = std::sqrt(vx*vx + vy*vy + vz*vz); if (dist < 0.5) continue; vx /= dist; vy /= dist; vz /= dist;
        double f = (vx * h.F[0] + vy * h.F[1] + vz * h.F[2] - 0.05) / 0.55; f = std::min(1.0, std::max(0.0, f)); if (f < 0.01) continue;
        double rx = vz, rz = -vx; double rl = std::hypot(rx, rz); if (rl < 1e-6){ rx = 1; rz = 0; rl = 1; } rx /= rl; rz /= rl;      // screen-right = up x view
        const double ux = vy * rz, uy = vz * rx - vx * rz, uz = -vy * rx;                                                           // screen-up = view x right
        const double R = std::min(3.2, 0.34 + 0.0055 * dist), k = f * inten; const float* c = LAMP_ON[st];
        const float col[3] = {(float)(c[0] * k), (float)(c[1] * k), (float)(c[2] * k)};
        const double sx[6] = {-1, 1, -1, 1, 1, -1}, sy[6] = {-1, -1, 1, -1, 1, 1};
        for (int i = 0; i < 6; i++){
            hV.push_back((float)(px + vx * 0.12 + (rx * sx[i] + ux * sy[i]) * R)); hV.push_back((float)(py + vy * 0.12 + (uy * sy[i]) * R)); hV.push_back((float)(pz + vz * 0.12 + (rz * sx[i] + uz * sy[i]) * R));
            hV.push_back((float)sx[i]); hV.push_back((float)sy[i]); hV.push_back(col[0]); hV.push_back(col[1]); hV.push_back(col[2]);
        }
    }
    if (hV.empty()) return;
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
    glUseProgram(gProgH); glUniformMatrix4fv(uVPh, 1, GL_FALSE, VP);
    glBindVertexArray(gVaoH); glBindBuffer(GL_ARRAY_BUFFER, gVboH); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(hV.size() * 4), hV.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(hV.size() / 8));
    glBindVertexArray(0); glDisable(GL_BLEND); glDepthMask(GL_TRUE); glDepthFunc(GL_LESS);
}

} // namespace Signals

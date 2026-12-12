// Sunny Drift - rolling hills, distant mountains and the dirt track: C++ port of the HTML terrain blocks (pure C++, no OpenGL).
//  * fieldNoise / fieldMask / fieldH   = "Gentle natural rolling terrain on the green fields" (hills + mountain massifs up to FIELD_MAX = 90 m,
//                                        flat next to the roads and the river, graded along the dirt track)
//  * buildTrack / trackQ                = "Narrow dirt track winding over the mountains" (centre line, graded height, nearest distance)
//  * distant mountain ring              = "Distant mountain ranges" (ridged noise height field, forest -> meadow -> rock -> snow)
//  * the ground mesh heights/colours    = "Apply the rolling terrain to the grass mesh"; carGroundH / meshH = what the tyres touch
//  Like the HTML (FSEED, Math.random) the hills and the track are different on every launch: call setSeed() before anything else.
//  Not part of this port (the C++ game has no sea / pier / houses): coast and pier masks of the HTML are reduced to the coast
//  distance that keeps the hills away from the island edge.
//  WORLD x1.5: playable disc radius 1440 m (was 960), 5 m ground lattice x -1350..1350, z -960..960 (it is also the river patch), mountain ring r 1320..2175.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>
#include <thread>
#include <unordered_map>
#include <vector>
#include "road.h"
#include "terrain_drawn.h"

namespace Terrain {

using River::sstep;
static const double FIELD_MAX = 90, FIELD_AMP = 52;            // bigger natural rolling hills (up to ~60-90 m)
static double FSEED[4] = {0.5, 100, 200, 300};
static bool gReady = false;                                     // FIELD_READY in the HTML

static inline double clamp01(double v){ return v < 0 ? 0 : v > 1 ? 1 : v; }

// ---------- noise (fHash / fNoise / fFbm) ----------
static inline double fHash(double x, double y){ const double h = std::sin(x*127.1 + y*311.7 + FSEED[0]*0.37) * 43758.5453; return h - std::floor(h); }
static double fNoise(double x, double y){
    const double ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy, u = fx*fx*(3 - 2*fx), v = fy*fy*(3 - 2*fy);
    return (fHash(ix, iy)*(1-u) + fHash(ix+1, iy)*u)*(1-v) + (fHash(ix, iy+1)*(1-u) + fHash(ix+1, iy+1)*u)*v;
}
static double fFbm(double x, double y, int o){
    double a = 0.5, s = 0, f = 1, n = 0;
    for (int i = 0; i < o; i++){ s += a * fNoise(x*f + i*17.3, y*f - i*9.1); n += a; f *= 2.03; a *= 0.5; }
    return s / n;
}

// ---------- island coast (only used to keep the hills away from the edge of the land) ----------
static const double PI_2 = 1.57079632679489661923;
static const double COAST0 = 1350;
static inline double coastR(double a){ return COAST0 + std::sin(a*2 + 0.7)*51 + std::cos(a*3 - 1.1)*33 + std::sin(a*5 + 2.0)*15; }
// ---------- v464: NEW SHORE (the red curve on the map): everything east of it, towards Greenland, is sea ----------
//  shoreX(z) = x of the coast line at z (control points hand-drawn on the map, linear in between). seaD > 0 = on the sea side (metres, measured along x).
//  seaW = 0 on land, 1 in the open sea: the ground (outer ground + mountain ring) slides down to the sea bed over SHORE_BLEND metres.
//  The same control points are in MainActivity.java (minimap): change both together.
static const double SHORE_DEPTH = 9.0, SHORE_BLEND = 220.0;
static double shoreX(double z){
    static const double ZS[11] = { -2900, -1376, -1000, -600, -200, 200, 600, 950, 1350, 2000, 2900 };
    static const double XS_[11] = { 1413, 1413, 1620, 1720, 1690, 1690, 1720, 1580, 1230, 740, 740 };
    if (z <= ZS[0]) return XS_[0]; if (z >= ZS[10]) return XS_[10];
    int i = 0; while (i < 9 && z > ZS[i + 1]) i++;
    const double u = (z - ZS[i]) / (ZS[i + 1] - ZS[i]); const double q = u*u*(3 - 2*u);          // smooth between the points
    return XS_[i] + (XS_[i + 1] - XS_[i]) * q;
}
static inline double seaD(double x, double z){ return x - shoreX(z); }
static inline double seaW(double x, double z){ const double d = seaD(x, z); if (d <= 0) return 0; const double t = d >= SHORE_BLEND ? 1.0 : d / SHORE_BLEND; return t*t*(3 - 2*t); }
// hills fade out between HF0 and HF1 (they grow again beyond the mountain ring, HF2 .. HF3)
static const double HF0 = 1350, HF1 = 1575, HF2 = 2175, HF3 = 2400;
static inline double coastDist(double x, double z){ return std::hypot(x, z) - coastR(std::atan2(z, x)); }     // < 0 = inland

// like Road::clearance but looks 4 cells (96 m) around, so the terrain fade is smooth
static double fieldClear(double x, double z){
    const long cx = (long)std::floor(x / Road::RG), cz = (long)std::floor(z / Road::RG); double best = 1e9;
    for (int i = -4; i <= 4; i++) for (int j = -4; j <= 4; j++){
        auto it = Road::gNet.grid.find(Road::cellKey(cx + i, cz + j)); if (it == Road::gNet.grid.end()) continue;
        const std::vector<float>& l = it->second;
        for (size_t k = 0; k < l.size(); k += 3){ const double dx = x - l[k], dz = z - l[k+1], d = std::sqrt(dx*dx + dz*dz) - l[k+2]; if (d < best) best = d; }
    }
    return best;
}

// ---------- dirt track ----------
static const double TRK_HW = 6.5, TRK_BL = 10, TRK_W = 9.0;     // wider mountain road: 9 m carriageway, 13 m graded base
struct Track {
    bool on = false; int n = 0; double cell = 48;
    std::vector<float> pts, g, clr, L;                         // pts = x,z pairs; g = graded height; clr = distance from the tarmac edge; L = segment length
    std::unordered_map<long long, std::vector<int>> grid;
};
static Track TRK;
static thread_local double tkD = 1e9, tkG = 0;                               // _tkD / _tkG
static inline long long tkKey(long cx, long cz){ return (long long)(cx + 100000) * 200003LL + (cz + 100000); }
static void trackQ(double x, double z){                         // nearest distance to the track (tkD) and its graded height there (tkG)
    tkD = 1e9; tkG = 0; if (!TRK.on) return;
    const long cx = (long)std::floor(x / TRK.cell), cz = (long)std::floor(z / TRK.cell); const int n = TRK.n; const float* P = TRK.pts.data();
    static thread_local std::vector<std::pair<float, float>> cand; cand.clear();        // (distance, graded height) of every nearby segment
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){
        auto it = TRK.grid.find(tkKey(cx + i, cz + j)); if (it == TRK.grid.end()) continue;
        for (int q : it->second) for (int k = q - 1; k <= q; k++){
            if (k < 0 || k >= n - 1) continue;
            const double ax = P[k*2], az = P[k*2+1], ex = P[k*2+2] - ax, ez = P[k*2+3] - az;
            double t = ((x - ax)*ex + (z - az)*ez) / (ex*ex + ez*ez); t = t < 0 ? 0 : t > 1 ? 1 : t;
            const double dx = x - (ax + ex*t), dz = z - (az + ez*t), d = std::sqrt(dx*dx + dz*dz);
            const float gk = (float)(TRK.g[k] + (TRK.g[k+1] - TRK.g[k]) * t);
            if (d < tkD){ tkD = d; tkG = gk; }
            cand.push_back({(float)d, gk});
        }
    }
    if (cand.size() < 2) return;
    // switchbacks: two legs of the road lie only ~34 m apart at different heights. Weight every nearby segment by exp(-(d^2 - dmin^2) / 2s^2)
    // (s = 8 m): on the road the nearest segment dominates completely, half-way between two legs both count equally -> a smooth cut / fill bank, no cliff.
    // v577: sharp weighting - on the road its own leg sets the height completely (no tilt / waves from the neighbouring switchback legs)
    const double d0 = std::max(tkD - 5.5, 0.25); double sw = 0, sg = 0;
    for (const auto& c : cand){ const double q = d0 / std::max((double)c.first - 5.5, 0.25), w = q * q * q * q; sw += w; sg += w * c.second; }
    if (sw > 0) tkG = sg / sw;
}
static double trackDist(double x, double z){ trackQ(x, z); return tkD; }

// distance (m) from the centre line of the ginkgo avenue (Road::NEW_EDGE); 1e9 until the roads exist. Used to level the ground around the avenue + its forest.
static double avenueDist(double x, double z){
    static std::unordered_map<long long, std::vector<float>> grid; static bool built = false;
    if (!built){ if (!Road::gNet.ready || (int)Road::gNet.roads.size() <= Road::NEW_EDGE) return 1e9; built = true;
        const Road::Curve& cv = Road::gNet.roads[Road::NEW_EDGE]; const double len = cv.length();
        for (double d = 0.0; d <= len; d += 6.0){ const Road::V3 p = cv.getPointAt(std::min(d / len, 1.0)); const long cx = (long)std::floor(p.x / 64.0), cz = (long)std::floor(p.z / 64.0);
            std::vector<float>& v = grid[(long long)(cx + 100000) * 200003LL + (cz + 100000)]; v.push_back((float)p.x); v.push_back((float)p.z); } }
    const long cx = (long)std::floor(x / 64.0), cz = (long)std::floor(z / 64.0); double best = 1e18;
    for (long i = cx - 2; i <= cx + 2; i++) for (long j = cz - 2; j <= cz + 2; j++){
        auto it = grid.find((long long)(i + 100000) * 200003LL + (j + 100000)); if (it == grid.end()) continue;
        const std::vector<float>& v = it->second; for (size_t k = 0; k + 1 < v.size(); k += 2){ const double dx = x - v[k], dz = z - v[k+1], d2 = dx*dx + dz*dz; if (d2 < best) best = d2; } }
    return best > 1e17 ? 1e9 : std::sqrt(best);
}

// ---------- rolling hills (fieldNoise / fieldMask / fieldH) ----------
static double fieldNoise(double x, double z){            // realistic: mountain massifs with ridged crests, eroded flanks, terraces and soft meadows between
    // domain warp so ridges meander instead of looking like grid noise
    const double wx = x + 38*(fFbm(x/190 + FSEED[2], z/190 + 7.3, 2) - 0.5), wz = z + 38*(fFbm(x/190 - 5.1, z/190 + FSEED[1], 2) - 0.5);
    const double big  = fFbm(wx/420 + FSEED[1], wz/420 + FSEED[2], 3);
    const double vd = std::fabs(z - 40*std::sin(x/300 + 0.5));                                   // distance from the valley axis
    const double mass = clamp01(0.35*sstep(0.37, 0.61, big) + sstep(200, 500, vd));               // Swiss valley: soft meadow floor, mountain walls on both sides
    const double det  = fFbm(wx/150 + FSEED[3], wz/150 - FSEED[1], 3);
    const double roll = fFbm(wx/160 - FSEED[2], wz/160 + FSEED[3], 2);
    // ridged multifractal: sharp crests and gullies on the mountains
    double rg = 0, a = 0.5, f = 1.0 / 110, w = 1;
    for (int i = 0; i < 4; i++){ double n = 1 - std::fabs(fNoise(wx*f + FSEED[3] + i*3.1, wz*f - FSEED[2] + i*5.7)*2 - 1); n *= n; n *= w; w = clamp01(n*1.6); rg += n*a; f *= 2.1; a *= 0.5; }
    const double crest = sstep(0.45, 0.9, mass);
    double h = FIELD_AMP*mass*(0.35 + 0.45*det + 0.55*rg*crest) + 3.0*roll;
    h += 0.9*(fFbm(x/14 + 31.7, z/14 - 12.9, 2) - 0.5) * (0.4 + mass);     // small bumps, rocks and hummocks
    h += 2.2*(fFbm(x/62 + 53.1, z/62 - 27.4, 2) - 0.5) + 0.8*(fFbm(x/26 - 8.8, z/26 + 41.2, 2) - 0.5);   // soft rolling swells (wavy meadow floor, tens of metres across)
    { const double st = h / 3.2; const double fl = std::floor(st), fr = st - fl; h = (fl + sstep(0.35, 0.65, fr) * 0.35 + fr*0.65) * 3.2 * mass + h*(1 - mass); }   // faint terracing on slopes
    return std::max(0.0, std::min(FIELD_MAX, h));
}
static double fieldMask(double x, double z){
    const double edge = std::min(std::min(x - River::GX0, River::GX1 - x), std::min(z - River::GZ0, River::GZ1 - z));      // distance to the edge of the lattice; the outer ground continues from there
    if (edge < 0) return 0;   // v536: was <= 0 -> the lattice edge row (z -960 / 960, x +-1350) dropped to 0 m = a 5 m wide, ~25 m deep trench all round the map
    const double EB = 120.0;                                            // v536: hills ease down to 0 m over the last 120 m before the lattice edge (and the outer ground rises from 0 m over the first 120 m outside it): no step / trench / wall at the seam
    double m = (1 - sstep(HF0, HF1, std::hypot(x, z))) * sstep(0.0, EB, edge);   // same radial fade as the outer ground (outerH), + the seam fade (v536): the hills die away under the mountain ring
    if (m <= 0) return 0;
    const double rd = std::fabs(River::riverSd(x, z)); if (rd < 120) m *= sstep(40, 120, rd);   // keep the river banks as they were
    m *= 0.55 + 0.45 * sstep(120, 450, rd);   // river valley: the land near the river stays lower, hills rise away from it
    if (m <= 0) return 0;
    m *= 0.25 + 0.75 * sstep(50, 140, avenueDist(x, z));                  // the ginkgo avenue + its forest: the ground beside the road stays gently level (hills only far off)
    return m * sstep(10, 80, fieldClear(x, z));                           // roads stay perfectly level, hills grow away from them
}
// ===================================================================================================
//  WINDING_ROAD_HILL  <- tell Claude: "put the winding road on WINDING_ROAD_HILL"
//  The big empty mountain (PEAK, centre PEAK.x / PEAK.z, radius PEAK.R, height PEAK.H) is placed by buildPeak() below.
//  Its height comes from peakH(). A road for it would go into buildTrack() (old dirt-track code, now unused) or a new function.
// ===================================================================================================
// ---------- big empty mountain (replaces the dirt track: a blank hill for the player's own winding road) ----------
// SWISS tall mountain: R = foot radius, H = height of the summit above the valley floor, PLATEAU = fraction of the outline radius that is the flat summit
//  (the parking ring PAD_R lives on it: 72 m = 3 x the old 24 m). padOn / padY / padR: the summit pad is levelled exactly to the road height (see fieldH).
static const double PEAK_PLATEAU = 0.45, PEAK_PAD_R = 72.0;
struct PeakT { bool on = false; double x = 0, z = 0, R = 285, H = 140, ph1 = 0, ph2 = 0; bool padOn = false; double padY = 0, padR = 0; };
static PeakT PEAK;
// SUMMIT: direction (angle from the summit centre) where the hill road reaches the summit ring, and the cleared hilltop (no trees / grass / flowers / shrubs)
static double gPadA = 0;
static inline double summitClearR(){ return Road::gPark[2] + 28.0; }
// roadside rest area (petrol pump + parking + bus stop): centre, yaw; half size 28 x 13 m + 3 m apron towards the road. Set by Village::planPlaza().
static bool gPlazaOn = false; static double gPlazaX = 0, gPlazaZ = 0, gPlazaRot = 0;
static inline bool onPlaza(double x, double z, double margin){
    if (!gPlazaOn) return false;
    const double dx = x - gPlazaX, dz = z - gPlazaZ, c = std::cos(gPlazaRot), s = std::sin(gPlazaRot), lx = c * dx - s * dz, lz = s * dx + c * dz;
    return std::fabs(lx) < 28.0 + margin && lz > -13.0 - margin && lz < 16.0 + margin;
}
// farm fields (farm.h): axis frame like the plaza, half size 24 x 18 m
struct FieldT { double x, z, rot; };
static std::vector<FieldT> gFields;
static inline bool onField(double x, double z, double margin){
    for (const FieldT& f : gFields){ const double dx = x - f.x, dz = z - f.z; if (dx*dx + dz*dz > 3600.0 + margin * margin * 4) continue;
        const double c = std::cos(f.rot), s = std::sin(f.rot); if (std::fabs(c * dx - s * dz) < 24.0 + margin && std::fabs(s * dx + c * dz) < 18.0 + margin) return true; }
    return false;
}
static inline bool summitCleared(double x, double z, double margin){
    if (onField(x, z, margin < 1.0 ? 1.0 : margin)) return true;
    if (onPlaza(x, z, margin < 1.0 ? 1.0 : margin)) return true;
    if (!PEAK.on || !PEAK.padOn) return false;
    const double dx = x - PEAK.x, dz = z - PEAK.z, r = summitClearR() + margin; return dx*dx + dz*dz < r*r;
}
static inline double peakRe(double a){ return PEAK.R * (1 + 0.16*std::sin(3*a + PEAK.ph1) + 0.09*std::sin(5*a + PEAK.ph2) + 0.05*std::sin(8*a + 1.7)); }
static const double PK_CX = Road::PEAK_X, PK_CZ = Road::PEAK_Z, PK_AX = Road::SP_R0, PK_AZ = Road::SP_R0, PK_ZS = 408.9, PK_ZP = Road::PEAK_Z;   // mountain footprint (ellipse) and the z of the road start / summit: the climb rises towards the north
// v437: REALISTIC mountain structure. The old perfectly round cone is replaced by a natural massif:
//  * the hill road runs on the south-west face (angles 100..176 deg from the centre). That face is kept a smooth, steady slope so the road never meets a wall or a ditch.
//  * everywhere else the foot outline is irregular (lobes and bays), and the flanks carry spurs (ridges running down the slope) with gullies between them,
//    a lopsided summit shoulder and small hummocks. Relief is zero at the foot and at the summit pad, strongest on the middle slopes.
static inline double peakRoadW(double a){                 // 1 on the road face, 0 well away from it (a = atan2(dz, dx))
    double dg = std::fabs(a * 57.29577951308232 - 138.0); if (dg > 180.0) dg = 360.0 - dg;
    return 1.0 - sstep(44.0, 78.0, dg);
}
static double peakPN(double a, double y, int N){         // value noise that wraps round the mountain (N cells in a full turn), y = distance along the slope
    double t = a * (N / 6.283185307179586); t -= N * std::floor(t / N);
    const double iy = std::floor(y), fy = y - iy, v = fy*fy*(3 - 2*fy); const int i0 = (int)std::floor(t), i1 = (i0 + 1) % N; const double fx = t - i0, u = fx*fx*(3 - 2*fx);
    return (fHash(i0, iy)*(1-u) + fHash(i1, iy)*u)*(1-v) + (fHash(i0, iy+1)*(1-u) + fHash(i1, iy+1)*u)*v;
}
static inline double peakDome(double d, double Re){       // the old radial profile: soft foot, even slope, rounded top (0..1)
    const double u = std::min(1.0, (Re - d) / (Re - Road::SP_R1));
    return u < 0.15 ? u * u / 0.30 / 0.85 : (u > 0.85 ? 1.0 - (1.0 - u) * (1.0 - u) / 0.30 / 0.85 : (u - 0.075) / 0.85);
}
static double peakH(double x, double z){
    if (!PEAK.on) return 0;
    const double dx = x - PEAK.x, dz = z - PEAK.z, d = std::hypot(dx, dz);
    if (d >= Road::SP_R0 * 1.6) return 0;
    const double a = std::atan2(dz, dx), rw = peakRoadW(a), fr = 1.0 - rw;
    // irregular foot: lobes and bays on the free flanks (never wider than the original foot, so nothing reaches the avenue)
    const double lobe = 0.5 + 0.5 * (0.55 * std::sin(2 * a + PEAK.ph1) + 0.30 * std::sin(3 * a + PEAK.ph2) + 0.15 * std::sin(5 * a + 1.7 + PEAK.ph1));
    const double Re = Road::SP_R0 * (1.0 + 0.65 * rw) * (1.0 - fr * (0.05 + 0.20 * lobe));   // v561: the road face spreads out wide (to ~287 m) over the open south-west; the other flanks keep the old foot (roads are only ~200 m away there)
    if (d >= Re) return 0;
    const double g = peakDome(d, Re);
    double h = PEAK.H * g;
    const double env = sstep(0.03, 0.26, g) * (1.0 - sstep(0.78, 0.96, g));                 // no relief at the foot or on the summit pad
    const double amp = env * (fr + 0.10 * rw);                                              // the road face keeps only faint swells
    if (amp > 1e-4){
        const double aw = a + 0.30 * (fFbm(x / 170 + 3.3, z / 170 - 8.1, 2) - 0.5);       // wobble so the spurs meander and fork instead of running dead straight
        const double r1 = 1.0 - std::fabs(peakPN(aw + d / 700.0, d / 105.0 + 2.1, 17) * 2.0 - 1.0);   // spurs: narrow across the slope, long down it; ridged: sharp crests, V-shaped gullies
        const double r2 = 1.0 - std::fabs(peakPN(aw - d / 500.0, d / 52.0 - 4.4, 37) * 2.0 - 1.0);
        double rel = 5.6 * (r1 * 0.70 + r2 * 0.30 - 0.55);                                  // about +-3.5 m
        rel += 5.0 * (fFbm(x / 120 + 7.7, z / 120 - 3.1, 2) - 0.5);                         // lopsided shoulders and saddles
        rel += 1.4 * (fFbm(x / 21 - 2.6, z / 21 + 9.4, 2) - 0.5);                           // hummocks
        h += rel * amp * std::min(1.0, 0.35 + 1.2 * g);
    }
    return std::max(0.0, h);
}
// ---------- TWO EXTRA MOUNTAINS (north-west, outside the ring road; reserved for the next cable car, one station on each flat top) ----------
//  x, z = centre, R = foot radius, H = height of the flat top above the valley floor, TOP = radius of the flat summit, ph = outline / noise phase.
//  hillsH() is added in fieldH (inside the 5 m lattice) AND in outerH (beyond it), so the rendered ground, the tyres and the trees all see the same shape.
struct HillT { double x, z, R, H, top, ph; };
static const HillT HILLS[2] = { { -618.0, 880.0, 260.0, 130.0, 42.0, 1.3 }, { -824.0, 317.0, 260.0, 130.0, 42.0, 4.1 } };
static const double HILL_PAD_R = 34.0;                    // the summit pad (station hall, apron, support tower) is levelled to one height; it blends out over the next 30 m
static double hillPadY(int i){                           // pad height = flat-top height + the meadow height that is there without the mountain
    static double Y[2]; static bool ok[2] = {false, false};
    if (!ok[i]){ const HillT& m = HILLS[i]; Y[i] = m.H + fieldNoise(m.x, m.z) * fieldMask(m.x, m.z); ok[i] = true; }
    return Y[i];
}
static double hillsH(double x, double z){
    double h = 0;
    for (const HillT& m : HILLS){
        const double dx = x - m.x, dz = z - m.z; if (std::fabs(dx) > m.R * 1.3 || std::fabs(dz) > m.R * 1.3) continue;
        const double a = std::atan2(dz, dx), Re = m.R * (1 + 0.10 * std::sin(3 * a + m.ph) + 0.05 * std::sin(5 * a + 2 * m.ph));      // irregular outline
        const double d = std::hypot(dx, dz); if (d >= Re) continue;
        double t = std::min(1.0, std::max(0.0, (Re - d) / (Re - m.top))); t = t * t * (3 - 2 * t);                                  // 0 at the foot .. 1 on the flat top
        const double rough = 1 + 0.16 * (fFbm(x / 75 + m.ph * 7, z / 75 - m.ph * 3, 3) - 0.5) * 2 * (1 - sstep(0.80, 1.0, t));      // ridges and gullies, but the summit stays level
        h += m.H * t * rough;
    }
    return h;
}
// ALPINE MEADOW: the middle slopes of the big mountain (above the foot, below the summit car park) are fresh green meadow with flowers and small stones.
//  returns 0..1 (1 = the heart of the band); the callers also look at the steepness, so cliffs stay bare rock
static inline double alpineBand(double x, double z){
    if (!PEAK.on) return 0;
    const double h = peakH(x, z); if (h <= 0) return 0;
    const double t = h / PEAK.H;                                  // 0 = foot .. 1 = summit
    return sstep(0.10, 0.22, t) * (1 - sstep(0.80, 0.92, t));
}
struct LakeT { bool on = false; double x = 0, z = 0, r = 150, y = 0, ce = 1.58; };     // ce = shore radius where the beach / bank has merged into the hills
static LakeT gLake;
static const double LAKE_DEPTH = 6.0;
static inline double lakeDn(double x, double z){ return gLake.on ? std::hypot(x - gLake.x, z - gLake.z) / gLake.r : 1e9; }   // 1 = shoreline
static inline double lakeBed(double dn){ return dn < 1 ? -LAKE_DEPTH * (1 - dn*dn) : 0.1; }
static inline double lakeCarve(double x, double z, double h){
    if (!gLake.on) return h;
    const double dn = lakeDn(x, z); if (dn >= gLake.ce) return h;
    if (dn < 1.0) return lakeBed(dn);                                                    // bowl inside
    const double bank = 0.1 + 3.0 * (dn - 1.0), w = sstep(1.15, gLake.ce, dn);           // BEACH: a gentle ~3 % sand slope (drivable), then it blends into the hills / mountain foot
    return bank * (1 - w) + h * w;
}
// how much of this point is beach sand (1 = sand, 0 = meadow): the whole lake shore, fading out at 1.30 .. 1.58 shore radii
static inline double beachK(double x, double z){ const double dn = lakeDn(x, z); return dn >= 1.58 ? 0.0 : 1.0 - sstep(1.30, 1.58, dn); }
static double fieldH(double x, double z){
    if (!gReady) return 0;
    const double m = fieldMask(x, z);
    double h = 0;
    if (m > 0) h = fieldNoise(x, z) * m;
    if (PEAK.on) h *= sstep(Road::SP_R0 * 2.1, Road::SP_R0 * 2.8, std::hypot(x - PEAK.x, z - PEAK.z));   // v430: no meadow bumps on the mountain or its approach
    h += peakH(x, z) + hillsH(x, z);
    for (int i = 0; i < 2; i++){ const double dd = std::hypot(x - HILLS[i].x, z - HILLS[i].z); if (dd < HILL_PAD_R + 30.0) h += (hillPadY(i) - h) * (1 - sstep(HILL_PAD_R, HILL_PAD_R + 30.0, dd)); }   // level summit pads for the cable car stations
    h = lakeCarve(x, z, h);
    if (TRK.on){ trackQ(x, z); if (tkD < TRK_HW + TRK_BL) h += (tkG - h) * (1 - sstep(TRK_HW, TRK_HW + TRK_BL, tkD)); }   // grade the ground along the dirt track
    if (PEAK.padOn){ const double dd = std::hypot(x - PEAK.x, z - PEAK.z); if (dd < PEAK.padR + 45) h += (PEAK.padY - h) * (1 - sstep(PEAK.padR + 5, PEAK.padR + 45, dd)); }   // the summit parking pad is perfectly level
    { const double W = h > 3 ? std::min(85.0, std::max(10.0, h / 0.30)) : 10.0;   // a raised hairpin mound needs a longer, gentler run-out to the level tarmac (fieldClear sees 96 m, Road::clearance only ~24 m)
      const double rc = W > 10.0 ? fieldClear(x, z) : (double)Road::clearance((float)x, (float)z); if (rc < 4 + W) h *= sstep(4, 4 + W, rc); }   // the tarmac always wins: exactly 0 within 4 m of a road edge; a raised hairpin mound falls to it at <= 30 % grade
    if (TRK.on){ trackQ(x, z); if (tkD < TRK_HW + TRK_BL){ const double rc = Road::clearance((float)x, (float)z);   // v577: the run-out to the valley roads must not pull the ground away from under the hill road
        h += (tkG - h) * (1 - sstep(TRK_HW, TRK_HW + TRK_BL, tkD)) * sstep(8.0, 20.0, rc); } }
    return h;
}

// WINDING_ROAD_HILL: picks where the empty mountain stands (called from Terrain::init instead of buildTrack)
static void buildPeak(std::mt19937& rng){
    std::uniform_real_distribution<double> U(0.0, 1.0);
    PEAK = PeakT(); PEAK.ph1 = U(rng) * 6.283; PEAK.ph2 = U(rng) * 6.283;
    PEAK.x = Road::PEAK_X; PEAK.z = Road::PEAK_Z; PEAK.R = Road::SP_R0; PEAK.H = Road::PEAK_H; PEAK.on = true; const double bx = PEAK.x, bz = PEAK.z;
    std::vector<float> pl;                                                                              // the hill road of the map: hairpin switchbacks up to the summit pad, sampled every 3 m
    { Road::Curve hc = Road::makeEdge(Road::hillPts()); const double L = hc.length();
      for (double s = 0; s < L; s += 3.0){ const Road::V3 p = hc.getPointAt(s / L); pl.push_back((float)p.x); pl.push_back((float)p.z); }
      const Road::V3 pe = hc.getPointAt(1.0); pl.push_back((float)pe.x); pl.push_back((float)pe.z); }
    {   // PARKING_AREA: on the summit the road closes into a flat circular asphalt pad (one full lap at the last radius) where the car can be parked
        const int m = (int)pl.size() / 2; const double lx = pl[(m-1)*2] - bx, lz = pl[(m-1)*2+1] - bz, r = std::max(16.0, std::sqrt(lx*lx + lz*lz)), a1 = std::atan2(lz, lx); gPadA = a1;
        Road::gPark[0] = (float)bx; Road::gPark[1] = (float)bz; Road::gPark[2] = (float)r;
        for (double da = 3.0 / r; da < 2 * PI_2 * 2; da += 3.0 / r){ pl.push_back((float)(bx + std::cos(a1 - da) * r)); pl.push_back((float)(bz + std::sin(a1 - da) * r)); }
    }
    const int n = (int)pl.size() / 2; if (n < 20) return;
    { const double hx0 = (double)pl[2] - pl[0], hz0 = (double)pl[3] - pl[1], hl = std::hypot(hx0, hz0);        // the paved road from the valley road (Road::MTN_NODE) to the first point of the hill road: the mountain is part of the road network
      if (hl > 1e-6) Road::addConnector(pl[0], pl[1], hx0 / hl, hz0 / hl); }
    Track T; T.n = n; T.pts = pl; T.clr.assign(n, 0); T.L.assign(n, 0); std::vector<float> G(n);
    for (int i = 0; i < n; i++){ G[i] = (float)fieldH(pl[i*2], pl[i*2+1]); T.clr[i] = (float)fieldClear(pl[i*2], pl[i*2+1]); if (i < n - 1) T.L[i] = (float)std::hypot((double)pl[i*2+2] - pl[i*2], (double)pl[i*2+3] - pl[i*2+1]); }   // v430: the road lies ON the finished ground - no cuttings
    auto smooth = [&](const std::vector<float>& A, int w){ std::vector<float> B(n); for (int i = 0; i < n; i++){ float sm = 0; int c = 0; for (int k = -w; k <= w; k++){ int j = i + k; if (j < 0 || j >= n) continue; sm += A[j]; c++; } B[i] = sm / c; } return B; };
    auto pin = [&](std::vector<float>& V){ for (int i = 0; i < n; i++) if (T.clr[i] < 5 || i < 4) V[i] = 0; };            // level where it meets the tarmac
    pin(G); for (int r = 0; r < 3; r++) G = smooth(G, 10);   // v562: long smoothing window = the hairpin climb is spread over ~100 m of road (realistic grade) instead of a 40 % ramp in the turn
    { const int pad = (int)std::ceil(2 * PI_2 * 2 * std::max(16.0, (double)Road::gPark[2]) / 3.0) + 2; for (int i = std::max(1, n - pad); i < n; i++) G[i] = G[std::max(0, n - pad - 1)]; }   // PARKING_AREA lap: dead level
    G = smooth(G, 2); pin(G);
    {   // v577: even grade - average the climb over about one whole leg, so the steep ramps at the hairpins and the flat legs become one steady slope (both ends stay where they were)
        int e = n - 1; while (e > 0 && std::fabs(G[e-1] - G[n-1]) < 0.01f) e--;
        std::vector<float> A = G; for (int r = 0; r < 3; r++){ std::vector<float> B = A; for (int i = 1; i < e; i++){ const int w = std::min(35, std::min(i, e - i)); float sm = 0; for (int k = -w; k <= w; k++) sm += A[i+k]; B[i] = sm / (2*w + 1); } A.swap(B); }
        G = A; pin(G); }
    T.g = G;
    PEAK.padY = G[n - 1]; PEAK.padR = Road::gPark[2]; PEAK.padOn = true;                                                    // level the whole summit pad to the road
    for (int i = 0; i < n; i++) T.grid[tkKey((long)std::floor(pl[i*2] / 48.0), (long)std::floor(pl[i*2+1] / 48.0))].push_back(i);
    T.on = true; TRK = T;
}

static void buildTrack(std::mt19937& rng){
    std::uniform_real_distribution<double> U(0.0, 1.0);
    const double rvC = std::cos(Road::gNet.riverAng), rvS = std::sin(Road::gNet.riverAng);
    const double nx = rvC, nz = -rvS, ph1 = U(rng) * 6.283, ph2 = U(rng) * 6.283;     // runs parallel to the river, on one side of it
    double bestScore = -1, bo = 0, bt0 = 0, bt1 = 0; bool have = false;
    for (double o0 : {-690.0, -670.0, 670.0, 690.0}){      // the outer ring road (z up to +-530) lies between the track and the middle of the valley
        auto P = [&](double t, double& px, double& pz){ const double o = o0 + 45*std::sin(t/140 + ph1) + 20*std::sin(t/60 + ph2); px = rvS*t + nx*o; pz = rvC*t + nz*o; };
        double t0 = 0, t1 = 0, qx, qz;
        while (t0 > -1350){ P(t0 - 3, qx, qz); if (coastDist(qx, qz) > -75) break; t0 -= 3; }
        while (t1 <  1350){ P(t1 + 3, qx, qz); if (coastDist(qx, qz) > -75) break; t1 += 3; }
        if (t1 - t0 < 500) continue;
        {   // the rivers must not cut across the dirt track: keep the longest stretch that stays clear of every river (the tributaries cross the 2 outer candidate lines)
            double bA = t0, bB = t0, cA = t0; bool open = false;
            for (double t = t0; t <= t1 + 1e-9; t += 6){ P(t, qx, qz); const bool bad = std::fabs(River::riverSd(qx, qz)) < 70;
                if (bad) open = false; else { if (!open){ open = true; cA = t; } if (t - cA > bB - bA){ bA = cA; bB = t; } } }
            t0 = bA; t1 = bB;
        }
        if (t1 - t0 < 500) continue;
        double sc = 0; int cnt = 0; for (double t = t0; t <= t1; t += 30){ P(t, qx, qz); sc += fieldH(qx, qz); cnt++; }
        sc /= cnt; if (sc > bestScore){ bestScore = sc; bo = o0; bt0 = t0; bt1 = t1; have = true; }
    }
    if (!have) return;
    auto Pb = [&](double t, double& px, double& pz){ const double o = bo + 45*std::sin(t/140 + ph1) + 20*std::sin(t/60 + ph2); px = rvS*t + nx*o; pz = rvC*t + nz*o; };
    // ---- hairpin climb: the track leaves the valley floor and zig-zags up a mountain flank in tight switchbacks ----
    //  local frame: adv = along the river axis, lat = across it. entry arc -> 6 legs of 50 m joined by 5 hairpins (two 90-degree arcs R 9 m + a 14 m landing,
    //  legs 32 m apart) -> exit arc back onto the axis. The graded height climbs ~5.5 % along the whole zone (see E below).
    const double HP_R = 9, HP_S = 32, HP_LEG = 50; const int HP_K = 5; const double HP_ADV = 2*HP_R + HP_K*HP_S;     // 178 m along the axis
    auto oOf = [&](double t){ return bo + 45*std::sin(t/140 + ph1) + 20*std::sin(t/60 + ph2); };
    std::vector<std::pair<double, double>> Z;                                          // zone centre line in (adv, lat), first point = entry (0,0)
    {
        const double R = HP_R, STEP = 2.5, STR = HP_S - 2*HP_R, HP = PI_2; const int na = std::max(4, (int)std::ceil(R * HP / STEP));
        for (int k = 1; k <= na; k++){ const double f = k * HP / na; Z.push_back({R*std::sin(f), R*(1 - std::cos(f))}); }          // entry arc: +adv -> +lat
        for (int j = 0; j <= HP_K; j++){
            const double adv = R + j*HP_S; const int s = (j % 2 == 0) ? 1 : -1;
            const double lStart = s > 0 ? R : R + HP_LEG, lEnd = s > 0 ? R + HP_LEG : R; const int nl = (int)std::ceil(HP_LEG / STEP);
            for (int k = 1; k <= nl; k++) Z.push_back({adv, lStart + s * HP_LEG * k / nl});                                           // straight leg
            for (int k = 1; k <= na; k++){ const double f = k * HP / na; Z.push_back({adv + R*(1 - std::cos(f)), lEnd + s*R*std::sin(f)}); }   // 90 deg turn
            if (j == HP_K) break;                                                                                                     // last leg: that turn leads back onto the axis
            const int ns = std::max(1, (int)std::ceil(STR / STEP));
            for (int k = 1; k <= ns; k++) Z.push_back({adv + R + STR * k / ns, lEnd + s*R});                                          // landing
            for (int k = 1; k <= na; k++){ const double f = k * HP / na; Z.push_back({adv + R + STR + R*std::sin(f), lEnd + s*R - s*R*(1 - std::cos(f))}); }   // second 90 deg turn
        }
    }
    double zBest = -1, zT = 0; int zSg = 1;
    for (double te = bt0 + 60; te <= bt1 - HP_ADV - 240; te += 10) for (int sg : {1, -1}){           // where does the climb start? (valid: clear of roads / river / coast, on the highest ground)
        double ex, ez; Pb(te, ex, ez); bool ok = true; double sum = 0; int cnt = 0;
        for (size_t k = 0; k < Z.size(); k += 3){
            const double wx = ex + rvS*Z[k].first + nx*sg*Z[k].second, wz = ez + rvC*Z[k].first + nz*sg*Z[k].second;
            if (fieldClear(wx, wz) < 28 || std::fabs(River::riverSd(wx, wz)) < 80 || coastDist(wx, wz) > -80){ ok = false; break; }
            sum += fieldH(wx, wz); cnt++;
        }
        if (ok && cnt && sum / cnt > zBest){ zBest = sum / cnt; zT = te; zSg = sg; }
    }
    std::vector<float> pl; int zi0 = -1, zi1 = -1; double Hc = 0;
    if (zBest >= 0){
        const double te = zT, tx2 = zT + HP_ADV, oe = oOf(te); double ex, ez; Pb(te, ex, ez);
        for (double t = bt0; t <= te; t += 3){ const double o = oOf(t) + (oe - oOf(t)) * sstep(te - 100, te, t); pl.push_back((float)(rvS*t + nx*o)); pl.push_back((float)(rvC*t + nz*o)); }   // approach straightens out into the entry
        zi0 = (int)pl.size() / 2;
        for (const auto& q : Z){ pl.push_back((float)(ex + rvS*q.first + nx*zSg*q.second)); pl.push_back((float)(ez + rvC*q.first + nz*zSg*q.second)); }
        zi1 = (int)pl.size() / 2 - 1;
        for (double t = tx2 + 3; t <= bt1; t += 3){ const double o = oe + (oOf(t) - oOf(tx2)) * sstep(tx2, tx2 + 120, t); pl.push_back((float)(rvS*t + nx*o)); pl.push_back((float)(rvC*t + nz*o)); }
        double Lz = 0; for (int i = zi0; i < zi1; i++) Lz += std::hypot((double)pl[i*2+2] - pl[i*2], (double)pl[i*2+3] - pl[i*2+1]);
        Hc = std::min(26.0, std::min(0.055 * Lz, 0.055 * (bt1 - tx2) * 0.9));
    } else {
        for (double t = bt0; t <= bt1; t += 3){ double qx, qz; Pb(t, qx, qz); pl.push_back((float)qx); pl.push_back((float)qz); }
    }
    const int n = (int)pl.size() / 2; Track T; T.n = n; T.pts = pl; T.clr.assign(n, 0); T.L.assign(n, 0);
    std::vector<float> H0(n);
    for (int i = 0; i < n; i++){
        H0[i] = (float)fieldH(pl[i*2], pl[i*2+1]); T.clr[i] = (float)fieldClear(pl[i*2], pl[i*2+1]);
        if (i < n - 1) T.L[i] = (float)std::hypot((double)pl[i*2+2] - pl[i*2], (double)pl[i*2+3] - pl[i*2+1]);
    }
    if (zi0 >= 0){ double m = 0; for (int i = zi0; i <= zi1; i++) m += H0[i]; m /= (zi1 - zi0 + 1); for (int i = zi0; i <= zi1; i++) H0[i] = (float)m; }   // the climb itself supplies the slope there
    auto smooth = [&](const std::vector<float>& A, int w){ std::vector<float> B(n); for (int i = 0; i < n; i++){ float sm = 0; int c = 0; for (int k = -w; k <= w; k++){ int j = i + k; if (j < 0 || j >= n) continue; sm += A[j]; c++; } B[i] = sm / c; } return B; };
    auto pin = [&](std::vector<float>& G){ for (int i = 0; i < n; i++) if (T.clr[i] < 12 || i < 4 || i > n - 5) G[i] = 0; };   // level where it meets the tarmac roads and the beach
    std::vector<float> G = H0;
    for (int r = 0; r < 3; r++) G = smooth(G, 12);                       // follow the average of the mountains, not every bump
    pin(G);
    for (int r = 0; r < 3; r++){                                          // never steeper than ~11 %: cuts through ridges, fills the dips
        for (int i = 1; i < n; i++) G[i] = std::min(G[i], G[i-1] + 0.11f * T.L[i-1]);
        for (int i = n - 2; i >= 0; i--) G[i] = std::min(G[i], G[i+1] + 0.11f * T.L[i]);
    }
    if (zi0 >= 0 && Hc > 1){                                              // add the switchback climb on top of the valley grade, then ease back down after the zone
        std::vector<double> s(n, 0.0); for (int i = 1; i < n; i++) s[i] = s[i-1] + T.L[i-1];
        std::vector<float> E(n, 0.f);
        for (int i = zi0; i < n; i++) E[i] = (float)(i <= zi1 ? Hc * (s[i] - s[zi0]) / (s[zi1] - s[zi0]) : std::max(0.0, Hc - 0.055 * (s[i] - s[zi1])));
        auto pinnedE = [&](int i){ return T.clr[i] < 12 || i < 4 || i > n - 5; };
        for (int i = 0; i < n; i++){ if (pinnedE(i)){ E[i] = 0; continue; } if (i > 0) E[i] = std::min(E[i], E[i-1] + 0.06f * T.L[i-1]); }        // never climb faster than 6 % away from a pinned (level) point ...
        for (int i = n - 1; i >= 0; i--){ if (pinnedE(i)){ E[i] = 0; continue; } if (i + 1 < n) E[i] = std::min(E[i], E[i+1] + 0.06f * T.L[i]); }   // ... in either direction
        for (int i = 0; i < n; i++) G[i] += E[i];
    }
    G = smooth(G, 2); pin(G);
    T.g = G;
    for (int i = 0; i < n; i++) T.grid[tkKey((long)std::floor(pl[i*2] / 48.0), (long)std::floor(pl[i*2+1] / 48.0))].push_back(i);
    T.on = true; TRK = T;
}

// ---------- ground height lattice: the rendered hill strips + the river patch share it (4 m cells) ----------
//  x = LX0 + 4 i (i = 0..LNX),  z = LZ0 + 4 k (k = 0..LNZ). The lattice and the river patch are one and the same grid.
static const double LX0 = River::GX0, LZ0 = River::GZ0, LC = River::GCELL;      // 5 m cells: x -1350..1350, z -960..960
static const int LNX = River::PNX, LNZ = River::PNZ;                            // the river patch IS the whole lattice now (no separate hill strips)
static std::vector<float> HL, FL;                                                  // ground height (river + hills) and hill part only
static inline size_t lix(int i, int k){ return (size_t)k * (LNX + 1) + i; }

// ---------- outer ground: everything beyond the 4 m lattice (foothills up to the mountain ring, rolling plains behind it) ----------
// ---------- mountain lake (carved into the foothills; the water surface itself is drawn by TerrainGL::drawLake with the river-water look) ----------
static double outerH(double x, double z){
    if (!gReady) return 0;
    const double r = std::hypot(x, z); const bool inLat = x > River::GX0 && x < River::GX1 && z > River::GZ0 && z < River::GZ1;   // v536: strictly inside (was >= / <=): the outer-ground vertices ON the lattice edge got amp 0 = 0 m, a 16 m slope down to a pit
    const double outD = std::max(std::max(x - River::GX1, River::GX0 - x), std::max(z - River::GZ1, River::GZ0 - z));   // metres outside the lattice square (<= 0 inside)
    const double amp = (inLat ? 0.0 : 1.0) * sstep(0.0, 120.0, outD) * std::max(1 - sstep(HF0, HF1, r), sstep(HF2, HF3, r));   // v536: seam fade, matches fieldMask()
    double h = 0;
    if (amp > 0){ const double rd = std::fabs(River::riverSd(x, z)); h = fieldNoise(x, z) * amp * (rd < 120 ? sstep(40, 120, rd) : 1.0); }
    { const double hh = lakeCarve(x, z, h + hillsH(x, z)), w = seaW(x, z); return w > 0 ? hh * (1 - w) - SHORE_DEPTH * w : hh; }     // v464: east of the new shore the ground slides down to the sea bed
}
static inline bool inLattice(double x, double z){ return x >= LX0 && z >= LZ0 && x <= LX0 + LNX*LC && z <= LZ0 + LNZ*LC; }
// v487 FPS FIX (bridge start, x 1350..1575): outside the 5 m lattice latSlope() / meshH() used to call outerH() = full fieldNoise (~20 noise octaves) 4x / 1x per call,
// and grassColor() calls latSlope() twice for EVERY new grass / meadow cell -> ~15 us instead of 2.4 us per cell, thousands of cells per frame when driving fast = 6-8 FPS.
// Once init() is finished (gRunFast) the same heights come from the 16 m outer-ground table (OUT_H = exactly the drawn triangles). Build-time results are unchanged.
static bool gRunFast = false;
static double outerMeshH(double x, double z);
static inline double latSlope(double x, double z){          // steepness (rise/run) of the hill part, from the lattice (or the outer ground)
    if (!inLattice(x, z) && gRunFast){ const double e = 8.0; const double dx = (outerMeshH(x+e, z) - outerMeshH(x-e, z)) / (2*e), dz = (outerMeshH(x, z+e) - outerMeshH(x, z-e)) / (2*e); return std::sqrt(dx*dx + dz*dz); }
    if (!inLattice(x, z)){ const double e = 2.0; const double dx = (outerH(x+e, z) - outerH(x-e, z)) / (2*e), dz = (outerH(x, z+e) - outerH(x, z-e)) / (2*e); return std::sqrt(dx*dx + dz*dz); }
    if (FL.empty()) return 0;
    const int i = std::max(1, std::min(LNX - 1, (int)std::lround((x - LX0) / LC))), k = std::max(1, std::min(LNZ - 1, (int)std::lround((z - LZ0) / LC)));
    const double dx = (FL[lix(i+1, k)] - FL[lix(i-1, k)]) / (2*LC), dz = (FL[lix(i, k+1)] - FL[lix(i, k-1)]) / (2*LC);
    return std::sqrt(dx*dx + dz*dz);
}

// height of the rendered ground triangles at (x,z) (meshH in the HTML); outside the lattice there are no hills
static double meshH(double x, double z){
    const double fx = (x - LX0) / LC, fz = (z - LZ0) / LC;
    if (fx < 0 || fz < 0 || fx > LNX || fz > LNZ || HL.empty()){ if (gRunFast) return outerMeshH(x, z) + 0.02; return River::groundH(x, z) + outerH(x, z); }   // v487: table lookup instead of fieldNoise (outerMeshH is the drawn height - 0.02)
    int i = (int)std::floor(fx), k = (int)std::floor(fz); i = std::max(0, std::min(LNX - 1, i)); k = std::max(0, std::min(LNZ - 1, k));
    const double u = fx - i, v = fz - k, ha = HL[lix(i, k)], hb = HL[lix(i + 1, k)], hc = HL[lix(i, k + 1)], hd = HL[lix(i + 1, k + 1)];
    return (u + v <= 1) ? ha + u*(hb - ha) + v*(hc - ha) : hb*(1 - v) + hc*(1 - u) + hd*(u + v - 1);     // the two triangles of the grid cell (a,c,b) + (b,c,d)
}
// what the tyres touch: the hill function, but exactly the rendered triangles (+ the raised dirt strip) on and next to the track
// set by the game once the bridges exist: true on a bridge deck (the car rides the deck there, so the river bed under it must not pull the tyres down)
static bool (*gOnDeck)(double x, double z) = nullptr;
static double carGroundH(double x, double z){
    if (!inLattice(x, z)) return River::groundH(x, z) + outerH(x, z);
    double f = fieldH(x, z);
    {   // river banks: the DRAWN ground is carved down to the river bed (River::groundH, up to -3.2 m), but fieldH is only the hills. Without this the tyres rode on the
        // un-carved level and hung in the air above the bank (up to ~1.5 m at the 24 m river wall). Use exactly the rendered triangles near the river.
        const double rd = std::fabs(River::riverSd(x, z));
        if (rd < 34.0 && !(gOnDeck && gOnDeck(x, z))){ const double k = 1 - sstep(30.0, 34.0, rd); f = f * (1 - k) + (meshH(x, z) + 0.01) * k; }
    }
    if (!TRK.on) return f;
    trackQ(x, z); const double d = tkD, hwT = TRK_W / 2;
    if (d > hwT + 8) return f;
    const double k = 1 - sstep(hwT + 4, hwT + 8, d);
    const double off = (Road::clearance((float)x, (float)z) > 1.2f) ? 0.15 * (1 - sstep(hwT + 1.5, hwT + 6, d)) : 0;
    return f*(1 - k) + (meshH(x, z) + off + 0.01) * k;
}

// ---------- meadow colour classes: 60 % green, 20 % light green, 10 % dark green, 10 % dry grass + small flowers ----------
//  Two independent noise fields (A = shade of green, B = dry patches). Their thresholds are calibrated once from sampled quantiles,
//  so the shares come out as asked whatever the noise happens to do: B > its 90 % quantile = dry; of the rest (A) the lowest 1/9 = dark, the top 2/9 = light, the middle = normal green.
static inline double shadeNoiseA(double x, double z){ return fFbm(x/85 + 11.3, z/85 - 4.7, 3)*0.75 + fNoise(x/17 + 2.2, z/17 + 9.1)*0.25; }
static inline double dryNoiseB(double x, double z){ return fFbm(x/60 - 21.7, z/60 + 13.9, 3)*0.8 + fNoise(x/11 + 5.5, z/11 - 3.3)*0.2; }
struct MeadowCal { double seed = -1, aDark = 0, aLight = 1, bDry = 1, soft = 0.02; };
static MeadowCal gMc;
static void meadowCalibrate(){
    if (gMc.seed == FSEED[0] + FSEED[1]*3 + FSEED[2]*7 + FSEED[3]*11) return;
    gMc.seed = FSEED[0] + FSEED[1]*3 + FSEED[2]*7 + FSEED[3]*11;
    const int N = 24000; std::vector<double> A, B; A.reserve(N); B.reserve(N);
    uint32_t st = 12345u;
    auto rnd = [&](){ st = st*1664525u + 1013904223u; return (st >> 8) / 16777216.0; };
    for (int i = 0; i < N; i++){ const double x = (rnd() - 0.5)*3600, z = (rnd() - 0.5)*3600; A.push_back(shadeNoiseA(x, z)); B.push_back(dryNoiseB(x, z)); }
    std::sort(A.begin(), A.end()); std::sort(B.begin(), B.end());
    gMc.aDark = A[(size_t)(N*(1.0/9.0))]; gMc.aLight = A[(size_t)(N*(7.0/9.0))]; gMc.bDry = B[(size_t)(N*0.80)];
    gMc.soft = std::max(0.006, (A[(size_t)(N*0.75)] - A[(size_t)(N*0.25)])*0.12);
}
// weights 0..1 of each class at (x, z); wDry also tells the flower planter where the dry / flowery patches are
static void meadowClass(double x, double z, double& wDark, double& wLight, double& wDry){
    meadowCalibrate();
    const double a = shadeNoiseA(x, z), b = dryNoiseB(x, z), s = gMc.soft;
    wDry = sstep(gMc.bDry - s, gMc.bDry + s, b);
    wDark = (1 - sstep(gMc.aDark - s, gMc.aDark + s, a)) * (1 - wDry);
    wLight = sstep(gMc.aLight - s, gMc.aLight + s, a) * (1 - wDry);
}
static inline double dryW(double x, double z){ double d, l, r; meadowClass(x, z, d, l, r); return r; }

// ---------- ground colour (the vertex colours of the grass mesh in the HTML, as a tint on this project's grass green) ----------
static inline double latSlope(double x, double z);
// MUD around the ginkgo avenue + its forest: 1 = wet brown earth (within ~55 m of the road), fading to 0 at ~90 m (the meadow grass / flowers skip bare ground by themselves)
static double avenueMud(double x, double z){
    const double d = avenueDist(x, z); if (d > 1e8) return 0.0;
    const double k = 0.92 * (1.0 - sstep(55.0, 90.0, d));
    return std::min(1.0, k * (0.85 + 0.30 * fNoise(x / 25.0 + 7.0, z / 25.0 - 3.0)));
}
// v348 REGIONAL SOIL / GEOLOGY: the bare earth and the rock are not the same everywhere - large patches (hundreds of metres) of grey-brown silt, tan loam, red clay, dark humus and pale sandy soil
static void soilTone(double x, double z, double& r, double& g, double& b){
    const double a = fNoise(x/380.0 + 21.3, z/380.0 - 8.7)*0.65 + fNoise(x/140.0 - 5.1, z/140.0 + 13.9)*0.35;
    const double c = fNoise(x/260.0 - 33.0, z/260.0 + 4.4)*0.75 + fNoise(x/90.0 + 7.7, z/90.0 - 2.9)*0.25;
    const double nb = fNoise(x/22.0 + 3.0, z/22.0 + 71.0) - 0.5, nf = fNoise(x/5.3 + 55.0, z/5.3 + 9.0) - 0.5;   // v581: ragged natural borders between the soils
    const double aa = a + 0.13*nb + 0.07*nf, cc = c + 0.11*nb - 0.08*nf;
    double R = 0.50, G = 0.45, B = 0.38;                                                              // grey-brown silt
    auto mixs = [&](double r2, double g2, double b2, double k){ R += (r2 - R)*k; G += (g2 - G)*k; B += (b2 - B)*k; };
    mixs(0.58, 0.45, 0.30, sstep(0.18, 0.82, aa));                                                     // tan loam
    mixs(0.541, 0.353, 0.251, sstep(0.42, 0.92, cc)*0.70);                                                // red-brown clay (iron-rich)
    mixs(0.34, 0.27, 0.20, (1 - sstep(0.10, 0.60, cc))*0.60);                                          // dark humus / forest-floor earth
    mixs(0.69, 0.59, 0.42, sstep(0.50, 0.96, aa)*0.60);                                                // pale yellow sandy soil
    r = R; g = G; b = B;
}
// rock family multiplier: grey granite / warm sandstone / rusty red rock / pale limestone, by region
static void rockTone(double x, double z, double& r, double& g, double& b){
    const double a = fNoise(x/420.0 + 3.0, z/420.0 + 17.0), c = fNoise(x/260.0 + 31.0, z/260.0 + 6.0);
    double R = 0.96, G = 0.98, B = 1.03;
    auto mixs = [&](double r2, double g2, double b2, double k){ R += (r2 - R)*k; G += (g2 - G)*k; B += (b2 - B)*k; };
    mixs(1.12, 0.98, 0.80, sstep(0.40, 0.62, a));
    mixs(1.20, 0.82, 0.68, sstep(0.68, 0.82, c)*0.85);
    mixs(1.06, 1.06, 1.00, (1 - sstep(0.22, 0.36, c))*0.70);
    r = R; g = G; b = B;
}
// v444 colour tune: natural olive-green meadow (~#5B7F36, was neon ~#458A22), straw-yellow dry grass (~#B3A663), paler tan-grey road dust (~#A39583). Not tested on device.
static void grassColor(double x, double z, double f, double& r, double& g, double& b){
    struct C3 { double r, g, b; };
    static const C3 c1 = {0x4a/255.0, 0x73/255.0, 0x34/255.0}, c2 = {0x6c/255.0, 0x92/255.0, 0x42/255.0}, dry = {0x98/255.0, 0x94/255.0, 0x58/255.0},
                    dark = {0x44/255.0, 0x59/255.0, 0x2f/255.0}, sandC = {0xa3/255.0, 0x95/255.0, 0x83/255.0}, dirtC = {0x8f/255.0, 0x70/255.0, 0x4f/255.0}, wetC = {0x5c/255.0, 0x49/255.0, 0x37/255.0};   // v303 REALISTIC SOIL: dry earth ~ #7A6248 on screen (vertex colour = this x ~0.85), wet mud ~ #4E3F2F, dusty road edge = pale tan-grey (r > g keeps the green grass texture off bare ground)
    const double y = -z;
    const double t = (std::sin(x*0.05) + std::cos(y*0.07))*0.25 + std::sin(x*0.17 + y*0.11)*0.15 + std::sin(x*0.011 - y*0.013)*0.25 + 0.5 + (fHash(std::floor(x*0.7), std::floor(y*0.7)) - 0.5)*0.06;
    const double tt = clamp01(t);
    C3 c = {c1.r + (c2.r - c1.r)*tt, c1.g + (c2.g - c1.g)*tt, c1.b + (c2.b - c1.b)*tt};
    auto lerp = [&](const C3& o, double a){ c.r += (o.r - c.r)*a; c.g += (o.g - c.g)*a; c.b += (o.b - c.b)*a; };
    double wDk, wLt, wDr; meadowClass(x, z, wDk, wLt, wDr);                  // 60 % green / 20 % light / 10 % dark / 10 % dry grass (see meadowClass)
    double bare = 0;                                                          // how much sand / earth (not grass) this point is
    // v303: bare earth is never one flat colour: broad patches (+-14 % brightness, a little redder / yellower) and fine grain
    const double sv1 = fNoise(x/7.0 + 9.1, z/7.0 - 4.3), sv2 = fNoise(x/1.9 + 2.7, z/1.9 - 6.6);
    double sT_r, sT_g, sT_b; soilTone(x, z, sT_r, sT_g, sT_b); (void)dirtC;
    const C3 dirtV = {sT_r*(0.86 + 0.28*sv1)*(1 + 0.08*(sv1 - 0.5)) * (1 + 0.05*(sv2 - 0.5)), sT_g*(0.86 + 0.28*sv1) * (1 + 0.05*(sv2 - 0.5)), sT_b*(0.82 + 0.30*sv1)*(1 - 0.10*(sv1 - 0.5)) * (1 + 0.05*(sv2 - 0.5))};
    { const double rc = Road::clearance((float)x, (float)z);                // dusty sand / earth bleeding from the road into the grass, patchy
      if (rc < 10){ const double n = 0.9 + 0.2*fNoise(x/80, z/80), kr = std::min(1.0, (1 - sstep(2, 10, std::max(rc, 0.0))) * 0.35 * n); lerp(sandC, kr); bare = std::max(bare, kr); } }
    if (TRK.on){ trackQ(x, z); if (tkD < TRK_HW + 3) { const double kd = (1 - sstep(TRK_HW - 1.5, TRK_HW + 3, tkD)) * 0.75; lerp(dirtV, kd); bare = std::max(bare, kd); } }   // bare earth beside the track
    { const double km = avenueMud(x, z); if (km > 0.0){ const double wet = fNoise(x / 5.0 + 1.7, z / 5.0 - 2.9); lerp(dirtV, km); { const C3 wetL = {sT_r*0.58, sT_g*0.56, sT_b*0.55}; lerp(wetL, km * (0.20 + 0.55 * wet)); (void)wetC; } const double dkm = km * (0.04 + 0.08 * wet); c.r *= 1 - dkm; c.g *= 1 - dkm * 1.15; c.b *= 1 - dkm * 1.2; bare = std::max(bare, km); } }   // wet, trampled mud
    const double k = 1 + 0.10 * (std::min(f, FIELD_MAX) / FIELD_AMP);                              // crests catch a little more sun, hollows are a little darker
    const double mr = (c1.r + c2.r) / 2, mg = (c1.g + c2.g) / 2, mb = (c1.b + c2.b) / 2;     // mid grass = this project's base green
    c.r = c.r * k / mr; c.g = c.g * k / mg; c.b = c.b * k / mb;
    { const double w = 1 - bare;                                              // natural meadow green: healthy but not neon (red : green ~ 0.62, some blue kept)
      c.r *= 1 + 0.19*w; c.g *= 1 + 0.107*w; c.b *= 1 + 0.116*w;
      c.r *= 1 + 0.22*wLt*w;  c.g *= 1 + 0.22*wLt*w;  c.b *= 1 - 0.10*wLt*w;                // light, fresh yellow-green (20 %)
      c.r *= 1 - 0.35*wDk*w;  c.g *= 1 - 0.28*wDk*w;  c.b *= 1 - 0.30*wDk*w;                // deep dark green (10 %)
      { const double dk = 0.80*wDr*w; c.r += (2.25 - c.r)*dk; c.g += (1.40 - c.g)*dk; c.b += (1.50 - c.b)*dk; }   // dry straw-coloured grass (10 %)
      { const double sp = fNoise(x/1.7 + 3.3, z/1.7 - 8.1), sp2 = fNoise(x/0.9 - 4.1, z/0.9 + 6.2);               // tiny grass-to-grass variation everywhere
        const double v = (sp - 0.5)*0.10 + (sp2 - 0.5)*0.06; c.r *= 1 + v; c.g *= 1 + v*1.3; c.b *= 1 + v*0.6; }
    }
    {   // v417 REALISTIC GROUND: moisture (hollows / low ground darker, richer green; crests drier, yellower), thin patches of earth showing through the meadow, and multi-scale brightness grain
        const double w = 1 - bare, mo = fNoise(x/55.0 + 11.0, z/55.0 - 6.0)*0.6 + fNoise(x/17.0 - 3.0, z/17.0 + 8.0)*0.4;   // 0 dry .. 1 moist
        const double moist = clamp01(mo * 1.1 - 0.5*(std::min(f, FIELD_MAX) / FIELD_AMP) + 0.15);
        c.r *= 1 + w*(0.08 - 0.16*moist); c.g *= 1 + w*(0.02 + 0.05*moist); c.b *= 1 - w*0.05*moist;
        const double pn = fNoise(x/23.0 + 40.0, z/23.0 - 17.0)*0.7 + fNoise(x/6.0 + 2.0, z/6.0 + 9.0)*0.3;
        const double patch = sstep(0.70, 0.80, pn) * w * (1 - sstep(0.30, 0.55, latSlope(x, z)));                          // worn spots / thin turf
        if (patch > 0){ c.r += (dirtV.r/mr*0.5 - c.r)*patch*0.55; c.g += (dirtV.g/mg*0.5 - c.g)*patch*0.55; c.b += (dirtV.b/mb*0.5 - c.b)*patch*0.55; }
        const double gr = 1 + (fNoise(x/3.1 + 5.5, z/3.1 - 1.3) - 0.5)*0.10 + (fNoise(x/0.8 - 2.2, z/0.8 + 7.7) - 0.5)*0.07;   // fine grain
        c.r *= gr; c.g *= gr; c.b *= gr;
    }
    {   // rock on steep faces, scree / dry earth on upper slopes, patches of forest floor, snow caps on the very top
        const double sl = latSlope(x, z), n1 = fNoise(x/9 + 4.4, z/9 - 2.2), n2 = fNoise(x/2.5, z/2.5);
        const double ak = alpineBand(x, z) * (1 - sstep(0.45, 0.85, sl));            // alpine meadow band: gentle middle slopes stay lush green
        const double rockA = sstep(0.55, 0.95, sl + (n1 - 0.5)*0.3) * (1 - 0.85*ak) * (TRK.on ? sstep(35, 110, trackDist(x, z)) : 1.0);   // no bare cut slope beside the hill road: grass runs right up to it
        const double alt = f + (n1 - 0.5)*5;
        const double high = sstep(14, 30, alt) * (1 - ak);
        double rt_r, rt_g, rt_b; rockTone(x, z, rt_r, rt_g, rt_b);
        const double rr = (0.92 + 0.26*n2)*rt_r, rgc = (0.86 + 0.23*n2)*rt_g, rb = (0.77 + 0.20*n2)*rt_b;   // v303: the rock was ~#31302A (far too dark: vertex colour = 0.42 x this); now sunlit warm-grey limestone ~#7E786C, r > g > b, with grain from n2
        auto mixc = [&](double R, double G, double B, double a){ c.r += (R/mr*0.5 - c.r)*a; c.g += (G/mg*0.5 - c.g)*a; c.b += (B/mb*0.5 - c.b)*a; };
        mixc(0.40, 0.55, 0.20, high*0.30*(1 - rockA));                      // dry alpine grass
        mixc(rr, rgc, rb, std::min(1.0, rockA*0.8));            // grey-brown rock
        const double snow = sstep(31, 37, alt + (n1 - 0.5)*4) * (1 - sstep(0.30, 0.62, sl));
        mixc(0.93, 0.95, 0.98, snow*0.0);
        // sada mati: patches of pale white clay on flat open ground, ragged edges, grain inside
        const double wn = fNoise(x/34.0 - 21.0, z/34.0 + 13.0)*0.75 + fNoise(x/7.0 + 8.0, z/7.0 - 3.0)*0.25;
        const double white = sstep(0.64, 0.74, wn) * (1 - sstep(0.25, 0.45, sl)) * (1 - sstep(10, 18, alt));
        if (white > 0.0){ const double gv = 0.90 + 0.20*fNoise(x/1.6 + 5.0, z/1.6); mixc(0.82*gv, 0.78*gv, 0.68*gv, white*0.85); }
    }
    r = std::min(1.4, r * c.r); g = std::min(1.4, g * c.g); b = std::min(1.4, b * c.b);
    {   // REGION COLOURS (grass only, bare earth / rock keep their own): river = deep emerald banks, sea coast = pale sandy dune grass -> sand
        const double w = (1 - bare) * (1 - sstep(0.30, 0.55, latSlope(x, z)));
        const double rv = w * (1 - sstep(45, 130, std::fabs(River::riverSd(x, z))));
        r *= 1 - 0.38*rv; g *= 1 - 0.04*rv; b *= 1 + 0.45*rv;
        const double sd = seaD(x, z) + (fNoise(x/37.0, z/37.0) - 0.5)*50.0;          // ragged edge
        const double dune = w * sstep(-320, -120, sd), sand = (1 - bare) * sstep(-90, -35, sd);
        r += (0.50 - r)*0.65*dune; g += (0.52 - g)*0.65*dune; b += (0.27 - b)*0.65*dune;
        r += (0.82 - r)*sand;      g += (0.70 - g)*sand;      b += (0.46 - b)*sand;   // r > g: no green grass texture on the sand
    }
    {   // lake beach: warm golden sand with soft ripples, darker wet sand at the waterline
        const double dn0 = lakeDn(x, z), sk = beachK(x, z) * (1 - sstep(1.03, 1.16, dn0));   // SWISS: only a thin grey-pebble waterline, the rest of the shore stays green meadow
        if (sk > 0){
            const double dn = dn0, n = fNoise(x/7 + 3.1, z/7 - 1.7)*0.6 + fNoise(x/1.6, z/1.6)*0.4;
            double sr = 0.50 + 0.08*n, sg = 0.50 + 0.08*n, sb = 0.46 + 0.07*n;
            const double wet = (1 - sstep(1.0, 1.10, dn)) * 0.45;
            sr *= 1 - wet*0.38; sg *= 1 - wet*0.36; sb *= 1 - wet*0.30;
            r += (sr - r)*sk; g += (sg - g)*sk; b += (sb - b)*sk;
        }
    }
    if (PEAK.on){   // v431: the mountain is green all over - no brown earth, sand or rock anywhere on it
        const double FR = Road::SP_R0 * (1.0 + 0.65 * peakRoadW(std::atan2(z - PEAK.z, x - PEAK.x)));
        const double k = 1 - sstep(FR * 1.05, FR * 1.35, std::hypot(x - PEAK.x, z - PEAK.z));
        if (k > 0){ const double v = 0.90 + 0.20*fNoise(x/6.0 + 1.3, z/6.0 - 4.2); double mr = 0.27*v, mg = 0.43*v, mb = 0.16*v;
            // v437: natural cover on the mountain - sun-dried warmer grass on convex crests, lush darker green in gullies, thin grey-brown rock where the slope is steep (the road face stays plain green)
            const double h0 = peakH(x, z);
            if (h0 > 0.3){
                const double e = 3.0, sx = (peakH(x + e, z) - peakH(x - e, z)) / (2*e), sz = (peakH(x, z + e) - peakH(x, z - e)) / (2*e), sl = std::hypot(sx, sz);
                const double cv = (peakH(x + 9, z) + peakH(x - 9, z) + peakH(x, z + 9) + peakH(x, z - 9)) * 0.25 - h0;          // < 0 convex (crest), > 0 concave (gully)
                const double fr = 1.0 - peakRoadW(std::atan2(z - PEAK.z, x - PEAK.x)), n = fNoise(x/9.0 - 6.1, z/9.0 + 2.7);
                const double dry = sstep(0.4, 1.8, -cv) * fr, wet = sstep(0.4, 1.8, cv) * fr, rock = sstep(0.42, 0.68, sl + 0.12*(n - 0.5)) * fr;
                mr += (0.40 - mr)*dry*0.55; mg += (0.46 - mg)*dry*0.55; mb += (0.20 - mb)*dry*0.55;
                mr *= 1 - 0.18*wet; mg *= 1 - 0.10*wet; mb *= 1 - 0.18*wet;
                mr += (0.44 - mr)*rock*0.7; mg += (0.41 - mg)*rock*0.7; mb += (0.36 - mb)*rock*0.7;
            }
            r += (mr - r)*k; g += (mg - g)*k; b += (mb - b)*k; }
    }
}

// ---------- meshes ----------
struct GMesh { std::vector<float> v; std::vector<uint32_t> idx; };            // vertex = pos(3) colour(3) normal(3)

// hill strip between two lattice rows (inclusive)
static void buildStrip(GMesh& m, int k0, int k1){
    const int W = LNX + 1; const uint32_t base = (uint32_t)(m.v.size() / 9);
    for (int k = k0; k <= k1; k++) for (int i = 0; i <= LNX; i++){
        const double x = LX0 + i*LC, z = LZ0 + k*LC, h = HL[lix(i, k)];
        const double hxm = HL[lix(std::max(i-1, 0), k)], hxp = HL[lix(std::min(i+1, LNX), k)], hzm = HL[lix(i, std::max(k-1, 0))], hzp = HL[lix(i, std::min(k+1, LNZ))];
        const double nx = (hxm - hxp) / (2*LC), nz = (hzm - hzp) / (2*LC), l = std::sqrt(nx*nx + nz*nz + 1);
        double r = 0.300, g = 0.450, b = 0.190; grassColor(x, z, FL[lix(i, k)], r, g, b);
        const float row[9] = {(float)x, (float)h, (float)z, (float)r, (float)g, (float)b, (float)(nx / l), (float)(1 / l), (float)(nz / l)};
        m.v.insert(m.v.end(), row, row + 9);
    }
    for (int k = 0; k < k1 - k0; k++) for (int i = 0; i < LNX; i++){
        const uint32_t a = base + k*W + i, b = a + 1, c = a + W, d = c + 1; const uint32_t t[6] = {a, c, b, b, c, d};
        m.idx.insert(m.idx.end(), t, t + 6);
    }
}

// outer ground: 16 m grid from -2880..2880 around the lattice (the lattice itself is skipped); same colours / shader as the hill strips
static std::vector<float> OUT_H;                                   // the outer ground height grid (361 x 361, 16 m) kept so trees can stand exactly on the drawn triangles
static void buildOuter(GMesh& m){
    const int N = 361; const double S = 16.0, X0 = -2880, Z0 = -2880;
    std::vector<float> H((size_t)N*N);
    for (int k = 0; k < N; k++) for (int i = 0; i < N; i++) H[(size_t)k*N + i] = (float)(River::groundH(X0 + i*S, Z0 + k*S) + outerH(X0 + i*S, Z0 + k*S));
    OUT_H = H;
    auto hh = [&](int i, int k){ return (double)H[(size_t)std::max(0, std::min(N-1, k))*N + std::max(0, std::min(N-1, i))]; };
    for (int k = 0; k < N; k++) for (int i = 0; i < N; i++){
        const double x = X0 + i*S, z = Z0 + k*S, h = hh(i, k);
        const double nx = (hh(i-1, k) - hh(i+1, k)) / (2*S), nz = (hh(i, k-1) - hh(i, k+1)) / (2*S), l = std::sqrt(nx*nx + nz*nz + 1);
        double r = 0.300, g = 0.450, b = 0.190; grassColor(x, z, outerH(x, z), r, g, b);
        const float row[9] = {(float)x, (float)(h - 0.02), (float)z, (float)r, (float)g, (float)b, (float)(nx / l), (float)(1 / l), (float)(nz / l)};
        m.v.insert(m.v.end(), row, row + 9);
    }
    const int TB = 16;                                                  // cells are emitted in 16 x 16 tiles so the culling chunks are compact blocks of ground
    for (int tk = 0; tk < N - 1; tk += TB) for (int ti = 0; ti < N - 1; ti += TB)
        for (int k = tk; k < std::min(tk + TB, N - 1); k++) for (int i = ti; i < std::min(ti + TB, N - 1); i++){
            const double x0 = X0 + i*S, z0 = Z0 + k*S;
            if (x0 >= LX0 && x0 + S <= LX0 + LNX*LC && z0 >= LZ0 && z0 + S <= LZ0 + LNZ*LC - 8) continue;      // inside the lattice: the river patch (= lattice) is there
            const uint32_t a = (uint32_t)(k*N + i), b = a + 1, c = a + N, d = c + 1; const uint32_t q[6] = {a, c, b, b, c, d};
            m.idx.insert(m.idx.end(), q, q + 6);
        }
}

// height grid of the mountain ring (filled by buildMountains) + bilinear lookup, used to plant the forest on the slopes
static int MTN_NA = 0, MTN_NR = 0; static const double MTN_R0 = 1320, MTN_R1 = 2175; static std::vector<float> MTN_H;
static double mtnH(double x, double z){                       // -1 outside the ring
    if (MTN_H.empty()) return -1;
    const double r = std::hypot(x, z); if (r < MTN_R0 || r >= MTN_R1) return -1;
    double a = std::atan2(z, x); if (a < 0) a += 2*Road::PI;
    double fi = a / (2*Road::PI) * MTN_NA; int i0 = (int)std::floor(fi); fi -= i0; i0 %= MTN_NA; const int i1 = (i0 + 1) % MTN_NA;
    double fj = (r - MTN_R0) / (MTN_R1 - MTN_R0) * MTN_NR; int j0 = std::min((int)std::floor(fj), MTN_NR - 1); fj -= j0;
    const double h00 = MTN_H[(size_t)j0*MTN_NA + i0], h10 = MTN_H[(size_t)j0*MTN_NA + i1], h01 = MTN_H[(size_t)(j0+1)*MTN_NA + i0], h11 = MTN_H[(size_t)(j0+1)*MTN_NA + i1];
    return (h00*(1-fi) + h10*fi)*(1-fj) + (h01*(1-fi) + h11*fi)*fj;
}
// ---------- height of the ground exactly as DRAWN (what trees / props must stand on) ----------
//  outerMeshH: the 16 m outer ground triangles; mtnMeshH: the mountain ring triangles (vertex y = height - 0.3); renderH: whichever surface is on top at (x,z).
static double outerMeshH(double x, double z){
    const int N = 361; const double S = 16.0, X0 = -2880, Z0 = -2880;
    const double fx = (x - X0) / S, fz = (z - Z0) / S;
    if (OUT_H.empty() || fx < 0 || fz < 0 || fx >= N - 1 || fz >= N - 1) return River::groundH(x, z) + outerH(x, z);
    const int i = (int)std::floor(fx), k = (int)std::floor(fz); const double u = fx - i, v = fz - k;
    const double ha = OUT_H[(size_t)k*N + i] - 0.02, hb = OUT_H[(size_t)k*N + i + 1] - 0.02, hc = OUT_H[(size_t)(k+1)*N + i] - 0.02, hd = OUT_H[(size_t)(k+1)*N + i + 1] - 0.02;
    return (u + v <= 1) ? ha + u*(hb - ha) + v*(hc - ha) : hb*(1 - v) + hc*(1 - u) + hd*(u + v - 1);
}
static double mtnMeshH(double x, double z){                   // -1e9 outside the ring
    if (MTN_H.empty()) return -1e9;
    const double r = std::hypot(x, z); if (r < MTN_R0 || r >= MTN_R1) return -1e9;
    double a = std::atan2(z, x); if (a < 0) a += 2*Road::PI;
    double fi = a / (2*Road::PI) * MTN_NA; int i0 = (int)std::floor(fi); fi -= i0; i0 %= MTN_NA; const int i1 = (i0 + 1) % MTN_NA;
    double fj = (r - MTN_R0) / (MTN_R1 - MTN_R0) * MTN_NR; int j0 = std::min((int)std::floor(fj), MTN_NR - 1); fj -= j0;
    const double ha = MTN_H[(size_t)j0*MTN_NA + i0], hb = MTN_H[(size_t)j0*MTN_NA + i1], hc = MTN_H[(size_t)(j0+1)*MTN_NA + i0], hd = MTN_H[(size_t)(j0+1)*MTN_NA + i1];
    return ((fi + fj <= 1) ? ha + fi*(hb - ha) + fj*(hc - ha) : hb*(1 - fj) + hc*(1 - fi) + hd*(fi + fj - 1)) - 0.3;    // triangles (a,b,c) + (b,d,c) like the mesh
}
// heights of the SIMPLIFIED river-patch mesh that is really drawn (filled by BridgeGL::init), on the full patch grid
// gDrawnH lives in terrain_drawn.h
static bool drawnPatchH(double x, double z, double& h){
    if (gDrawnH.empty()) return false;
    const double fx = (x - River::GX0) / River::GCELL, fz = (z - River::GZ0) / River::GCELL;
    if (fx < 0 || fz < 0 || fx >= River::PNX || fz >= River::PNZ) return false;
    const int i = (int)fx, k = (int)fz, W = River::PNX + 1; const double u = fx - i, v = fz - k; const float* p = &gDrawnH[(size_t)k * W + i];
    h = (p[0] * (1 - u) + p[1] * u) * (1 - v) + (p[W] * (1 - u) + p[W + 1] * u) * v; return true;
}
static double renderH(double x, double z){
    const double g = inLattice(x, z) ? meshH(x, z) : outerMeshH(x, z), m = mtnMeshH(x, z);
    return m > g ? m : g;
}
// ground the tyres must rest on: carGroundH, but never below the DRAWN mountain-ring / outer-ground triangles (the car no longer sinks into a mountain flank)
static double glApronH(double x, double z);
static double driveH(double x, double z){
    if (x > 2880.0) return glApronH(x, z);                  // v463: the sea bed / Greenland
    const double h = carGroundH(x, z), r = renderH(x, z);
    return r > h ? r : h;
}

// distant mountain ring (one ridged-noise height field: forest foothills -> alpine meadow -> rock -> snow)

// ---------- GEOLOGY of the distant mountain ring (build time only: no runtime / FPS cost) ----------
//  1) tilted sedimentary strata: resistant cap-rock ledges and softer risers (layer dip ~4 deg), strongest on the high rock
//  2) stream-power river erosion: flow accumulation (steepest descent) carves V-shaped gullies / valleys that deepen downstream
//  3) thermal weathering: slopes collapse to the angle of repose (soil ~32 deg low down, bare rock up to ~50 deg) and leave scree aprons at the foot of the cliffs
static void geoMountains(std::vector<float>& H, int NA, int NR, double R0, double R1, double cx0){
    (void)cx0;
    const int NJ = NR + 1; const size_t N = (size_t)NA*NJ;
    auto hsh = [](double q){ const double h = std::sin(q*12.9898)*43758.5453; return h - std::floor(h); };
    // (1) strata
    for (int j = 1; j < NR; j++){ const double r = R0 + (R1 - R0)*j/NR;
        for (int i = 0; i < NA; i++){ const double a = (double)i/NA*2*Road::PI, x = std::cos(a)*r, z = std::sin(a)*r; float& h = H[(size_t)j*NA + i];
            const double T = 34.0, dip = x*0.045 + z*0.028, s = (h + dip)/T, f = std::floor(s), fr = s - f;
            const double hard = 0.40 + 0.35*hsh(f*1.7 + 3.0);                                    // every layer has its own hardness
            const double ter = f + sstep(hard, hard + 0.22, fr);                                // flat resistant tread, steep soft riser
            const double w = 0.55*sstep(110, 280, h)*(1 - sstep(560, 780, h));
            h = (float)(h + w*((ter*T - dip) - h)); } }
    // (2)+(3) erosion rounds
    const double dt0 = 2*Road::PI/NA, dr = (R1 - R0)/NR;
    auto cellD = [&](int j, int di, int dj){ const double r = R0 + dr*j; return std::hypot(di*dt0*r, dj*dr); };
    auto thermal = [&](int iters){
        std::vector<float> d(N);
        for (int it = 0; it < iters; it++){ std::fill(d.begin(), d.end(), 0.f);
            for (int j = 1; j < NR; j++) for (int i = 0; i < NA; i++){ const size_t k = (size_t)j*NA + i; const double h = H[k]; if (h < 3) continue;
                const double tal = 0.62 + 0.58*sstep(80, 320, h);
                double tot = 0, mx = 0; double ex[8]; size_t nb[8]; int c = 0;
                for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++){ if (!di && !dj) continue; const int jj = j + dj; if (jj < 1 || jj >= NR){ ex[c] = 0; nb[c++] = k; continue; }
                    const size_t q = (size_t)jj*NA + (i + di + NA) % NA; const double e = (h - H[q]) - tal*cellD(j, di, dj); ex[c] = e > 0 ? e : 0; nb[c++] = q; if (e > 0){ tot += e; if (e > mx) mx = e; } }
                if (tot > 0){ const double m = 0.22*mx; for (int q = 0; q < 8; q++) if (ex[q] > 0) d[nb[q]] += (float)(m*ex[q]/tot); d[k] -= (float)m; } }
            for (size_t k = 0; k < N; k++) H[k] += d[k]; } };
    std::vector<int> ord(N); std::vector<int> rc(N); std::vector<float> area(N), sl(N);
    for (size_t k = 0; k < N; k++) ord[k] = (int)k;
    for (int round = 0; round < 4; round++){
        std::sort(ord.begin(), ord.end(), [&](int a, int b){ return H[a] > H[b]; });
        std::fill(area.begin(), area.end(), 1.f);
        for (size_t o = 0; o < N; o++){ const int k = ord[o]; const int j = k / NA, i = k % NA; rc[k] = -1; sl[k] = 0; if (j < 1 || j >= NR) continue;
            double best = 0; int bq = -1;
            for (int dj = -1; dj <= 1; dj++) for (int di = -1; di <= 1; di++){ if (!di && !dj) continue; const int jj = j + dj; if (jj < 0 || jj > NR) continue;
                const int q = jj*NA + (i + di + NA) % NA; const double s = (H[k] - H[q]) / cellD(j, di, dj); if (s > best){ best = s; bq = q; } }
            if (bq >= 0){ rc[k] = bq; sl[k] = (float)best; area[bq] += area[k]; } }
        for (size_t k = 0; k < N; k++){ if (rc[k] < 0 || H[k] < 3) continue;
            double e = 0.11*std::sqrt((double)area[k])*std::min((double)sl[k], 1.0); e = std::min(e, 0.45*(double)(H[k] - H[rc[k]])); H[k] -= (float)e; }
        thermal(6); }
    thermal(8);
}
static void buildMountains(GMesh& m){
    auto hash = [](double x, double y){ const double h = std::sin(x*127.1 + y*311.7) * 43758.5453; return h - std::floor(h); };
    auto vnoise = [&](double x, double y){ const double ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy, u = fx*fx*(3 - 2*fx), v = fy*fy*(3 - 2*fy);
        return (hash(ix, iy)*(1-u) + hash(ix+1, iy)*u)*(1-v) + (hash(ix, iy+1)*(1-u) + hash(ix+1, iy+1)*u)*v; };
    auto fbm = [&](double x, double y, int o){ double a = 0.5, s = 0, f = 1; for (int i = 0; i < o; i++){ s += a*vnoise(x*f, y*f); f *= 2.07; a *= 0.5; } return s; };
    auto ridge = [&](double x, double y, int o){ double a = 0.5, s = 0, f = 1, w = 1; for (int i = 0; i < o; i++){ double n = 1 - std::fabs(vnoise(x*f, y*f)*2 - 1); n *= n; n *= w; w = clamp01(n*1.8); s += n*a; f *= 2.1; a *= 0.5; } return s; };
    const double R0 = MTN_R0, R1 = MTN_R1; const int NA = 1080, NR = 135;                                 // same cell size as before (~12 m round, ~6 m radial)
    const double PEAK = 800;                                                                           // tallest summit (m): steep, sharp Alps
    std::vector<float> pos((size_t)NA*(NR+1)*3), hh((size_t)NA*(NR+1)); double hmax = 1;
    double bhx = 0, bhz = 0; bool bOn = false;                                                          // SNOWY BACKDROP: a tall snow-covered massif straight behind the summit restaurant (the -u direction of the car park)
    if (Terrain::PEAK.on && Terrain::PEAK.padOn){ const double dx = std::cos(gPadA + Road::PI), dz = std::sin(gPadA + Road::PI), b = Terrain::PEAK.x*dx + Terrain::PEAK.z*dz, c = Terrain::PEAK.x*Terrain::PEAK.x + Terrain::PEAK.z*Terrain::PEAK.z - 1750.0*1750.0, q = b*b - c;
        if (q > 0){ const double sd = -b + std::sqrt(q); bhx = Terrain::PEAK.x + dx*sd; bhz = Terrain::PEAK.z + dz*sd; bOn = true; } }
    // SWISS SHAPES: sharp pyramid "horns" (Matterhorn / Weisshorn style) with knife-edge arretes and steep faces, joined by lower ridges and wide glacial valleys.
    //  Each horn is a concave cone (needle-like tip, steep faces) whose outline is modulated by 3-4 ridges around the summit; the distant range stays one height field.
    struct Horn { double x, z, rp, f, ph1, ph2; int k; };
    std::vector<Horn> horns; { const int NH = 27; for (int q = 0; q < NH; q++){
        const double ang = ((double)q + 0.15 + 0.7*hash(q*3.7, 1.3)) / NH * 2*Road::PI, rr = R0 + (R1 - R0)*(0.42 + 0.26*hash(q*5.1, 2.9));
        Horn H; H.x = std::cos(ang)*rr; H.z = std::sin(ang)*rr; H.rp = 300.0 + 360.0*hash(q*2.3, 7.1); H.f = 0.50 + 0.50*hash(q*9.7, 4.4); H.k = 3 + (int)(hash(q*1.9, 8.8)*2.0);
        H.ph1 = hash(q*6.1, 3.3)*6.2831853; H.ph2 = hash(q*4.3, 5.5)*6.2831853; horns.push_back(H); } }
    for (int j = 0; j <= NR; j++) for (int i = 0; i < NA; i++){
        const double a = (double)i / NA * (2*Road::PI), r = R0 + (R1 - R0)*j/NR, x = std::cos(a)*r, z = std::sin(a)*r, t = (double)j / NR;
        const double env = sstep(0, 0.30, t) * (1 - sstep(0.80, 1, t));
        const double mask = sstep(0.30, 0.62, fbm(x*0.0016 + 3.1, z*0.0016 + 7.7, 3));                 // some sectors are taller massifs, others lower passes (never flat)
        const double rg = ridge(x*0.0042 + 11, z*0.0042 + 5, 5), sharp = std::pow(rg, 2.1);            // high power = narrow, knife-edge crests
        const double bw = bOn ? std::exp(-((x - bhx)*(x - bhx) + (z - bhz)*(z - bhz)) / (2*400.0*400.0)) : 0.0;   // 1 at the backdrop, 0 beyond ~900 m
        double hornH = 0;                                                                                  // tallest horn here (0..1)
        for (const Horn& H : horns){ const double dx = x - H.x, dz = z - H.z, d = std::sqrt(dx*dx + dz*dz); if (d > H.rp*1.5) continue;
            const double th = std::atan2(dz, dx), arete = 1.0 + 0.30*std::cos(H.k*th + H.ph1) + 0.12*std::cos((H.k + 2)*th + H.ph2);   // ridges radiating from the summit
            const double prof = 1.0 - d*arete/H.rp; if (prof <= 0) continue;
            const double gul = ridge(x*0.011 + 2.0, z*0.011 + 9.0, 3);                                         // gullies / couloirs and rock ribs running down every face
            const double v = H.f * std::pow(prof, 1.45) * (0.70 + 0.34*rg + 0.28*gul);                                // concave: needle tip, steep faces, flaring foot; rock roughness from the ridged noise
            if (v > hornH) hornH = v; }
        double h = env * (40*fbm(x*0.004, z*0.004, 3) + (0.16 + 0.22*std::max(mask, bw)) * 1000 * sharp + hornH * 1000 + bw * 380 * (0.6 + rg));
        { const double lowK = 1.0 - sstep(0.0, 260.0, h*1.0);                                         // glacial U-valleys: the low ground between the horns is flattened into broad floors with steep walls
          h = h*(1.0 - 0.45*lowK*lowK*sstep(0.10, 0.20, t)) ; }
        h *= sstep(50, 230, std::fabs(River::riverSd(x, z)));                                          // the main river runs through a valley (the tributaries end inside the playable ground)
        const size_t k = (size_t)j*NA + i; hh[k] = (float)h; if (h > hmax) hmax = h;
        pos[k*3] = (float)x; pos[k*3+2] = (float)z;
    }
    const float sc = (float)(PEAK / hmax);                                                              // tallest peak = PEAK metres
    for (size_t k = 0; k < hh.size(); k++) hh[k] *= sc;
    for (int j = 1; j < NR; j++) for (int i = 0; i < NA; i++){   // rock ribs, buttresses and small cliffs: fine ridged relief that grows with altitude (the geology below then weathers it)
        const size_t k = (size_t)j*NA + i; const double h = hh[k]; if (h < 90) continue; const double x = pos[k*3], z = pos[k*3+2];
        const double up = sstep(90, 320, h), rb = ridge(x*0.021 + 31, z*0.021 + 17, 3), rb2 = ridge(x*0.063 + 5, z*0.063 + 41, 2);
        hh[k] = (float)(h + up * (26.0*(rb - 0.45) + 7.0*(rb2 - 0.4))); }
    geoMountains(hh, NA, NR, R0, R1, 0);                                                                // strata + river erosion + thermal weathering (real geology)
    for (size_t k = 0; k < hh.size(); k++){ hh[k] = (float)lakeCarve(pos[k*3], pos[k*3+2], hh[k]);
        { const double px = pos[k*3], pz = pos[k*3+2];                      // v463f: a pass through the mountain ring along z = 0 (east) for the bridge road: the ring sinks below the outer ground there
          if (px > 900){ const double m = 1.0 - sstep(70.0, 260.0, std::fabs(pz)); hh[k] = (float)(hh[k] * (1.0 - m) + (-3.0) * m); } }
        { const double w = seaW(pos[k*3], pos[k*3+2]); if (w > 0) hh[k] = (float)(hh[k] * (1.0 - w) - SHORE_DEPTH * w); }   // v464: the part of the ring east of the new shore sinks into the sea
        pos[k*3+1] = hh[k] - 0.3f; }
    MTN_NA = NA; MTN_NR = NR; MTN_H = hh;
    std::vector<uint32_t> idx;
    for (int tj = 0; tj < NR; tj += 15) for (int ti = 0; ti < NA; ti += 30)                              // tiles of 15 x 30 cells: compact blocks for frustum culling
        for (int j = tj; j < tj + 15; j++) for (int i = ti; i < ti + 30; i++){
            const uint32_t a = j*NA + i, b = j*NA + (i+1) % NA, c = (j+1)*NA + i, d = (j+1)*NA + (i+1) % NA;
            const uint32_t t[6] = {a, b, c, b, d, c}; idx.insert(idx.end(), t, t + 6);
        }
    std::vector<double> nor((size_t)NA*(NR+1)*3, 0.0);                                                  // computeVertexNormals
    for (size_t f = 0; f < idx.size(); f += 3){
        const float *A = &pos[idx[f]*3], *B = &pos[idx[f+1]*3], *C = &pos[idx[f+2]*3];
        double cb[3] = {C[0]-B[0], C[1]-B[1], C[2]-B[2]}, ab[3] = {A[0]-B[0], A[1]-B[1], A[2]-B[2]};
        double n[3] = {cb[1]*ab[2] - cb[2]*ab[1], cb[2]*ab[0] - cb[0]*ab[2], cb[0]*ab[1] - cb[1]*ab[0]};
        for (int q = 0; q < 3; q++) for (int c = 0; c < 3; c++) nor[idx[f+q]*3 + c] += n[c];
    }
    {   // soften the faceted low-poly look: blend every vertex normal with its 8 neighbours on the (angle x radius) grid, 2 passes (build time only, no runtime cost)
        for (int pass = 0; pass < 2; pass++){
            std::vector<double> sm(nor.size(), 0.0);
            for (int j = 0; j <= NR; j++) for (int i = 0; i < NA; i++){
                double acc[3] = {0, 0, 0};
                for (int dj = -1; dj <= 1; dj++){ const int jj = std::min(std::max(j + dj, 0), NR);
                    for (int di = -1; di <= 1; di++){ const int ii = (i + di + NA) % NA; const double w = (di == 0 ? 2.0 : 1.0) * (dj == 0 ? 2.0 : 1.0);
                        const size_t q = ((size_t)jj*NA + ii)*3; acc[0] += w*nor[q]; acc[1] += w*nor[q+1]; acc[2] += w*nor[q+2]; } }
                const size_t k0 = ((size_t)j*NA + i)*3; sm[k0] = acc[0]; sm[k0+1] = acc[1]; sm[k0+2] = acc[2]; }
            nor.swap(sm); } }
    for (int k = 0; k < NA*(NR+1); k++){
        double l = std::sqrt(nor[k*3]*nor[k*3] + nor[k*3+1]*nor[k*3+1] + nor[k*3+2]*nor[k*3+2]); if (l == 0) l = 1;
        const double s = nor[k*3+1] < 0 ? -1.0 : 1.0; double nxv = nor[k*3]/l*s, nyv = nor[k*3+1]/l*s, nzv = nor[k*3+2]/l*s;
        const double x = pos[k*3], z = pos[k*3+2], h = hh[k], ny = nyv;
        const double n1 = fbm(x*0.03, z*0.03, 3), n2 = vnoise(x*0.22, z*0.22);
        auto mix = [](double A, double B, double mm){ return A + (B - A)*mm; };
        const double gA = fbm(x*0.0014 + 7.1, z*0.0014 - 3.3, 2)/0.75, gB = fbm(x*0.0031 - 9.7, z*0.0031 + 5.2, 2)/0.75;   // v348 regional geology (A) and vegetation (B) of this part of the range
        auto mixr = [](double A, double Bv, double k){ return A + (Bv - A)*k; };
        const double kTan = sstep(0.42, 0.62, gA), kRed = sstep(0.66, 0.80, gB), kSlate = 1 - sstep(0.26, 0.40, gB);
        const double fa = sstep(0, 110, h); double R = mixr(0.07, 0.10, kRed*0.6) + 0.05*n1 + 0.035*fa*n2, G = mixr(0.20, 0.17, kRed*0.6) + 0.08*n1 - 0.035*fa + 0.03*n2, B = mixr(0.07, 0.06, kRed*0.6) + 0.03*n1;   // conifer forest: lighter beech green low down, near-black spruce higher, dappled by n2
           // spruce forest, a bit olive / brown in the dry regions                              // dark spruce forest on the lower slopes                              // green grass / forest at the foot
        double mm = sstep(95, 150, h + (n1 - 0.5)*70); R = mix(R, mixr(0.28, 0.42, kRed) + 0.07*n2, mm); G = mix(G, mixr(0.45, 0.43, kRed) + 0.06*n2, mm); B = mix(B, mixr(0.15, 0.17, kRed), mm);   // bright alpine pastures above the tree line
        mm = sstep(60, 100, h + (n1 - 0.5)*50) * (1 - sstep(95, 160, h + (n1 - 0.5)*70)) * sstep(0.55, 0.75, n2); R = mix(R, 0.07, mm*0.5); G = mix(G, 0.19, mm*0.5); B = mix(B, 0.08, mm*0.5);   // tongues of forest reaching up the gullies
        mm = std::max(sstep(150, 240, h + (n1 - 0.5)*80), sstep(0.86, 0.62, ny)); { double rR = 0.46 + 0.10*n2, rG = 0.45 + 0.09*n2, rB = 0.43 + 0.08*n2;
          rR = mixr(rR, 0.58 + 0.08*n2, kTan); rG = mixr(rG, 0.49 + 0.07*n2, kTan); rB = mixr(rB, 0.38 + 0.06*n2, kTan);                     // warm sandstone
          rR = mixr(rR, 0.52 + 0.08*n2, kRed*0.85); rG = mixr(rG, 0.34 + 0.06*n2, kRed*0.85); rB = mixr(rB, 0.26 + 0.05*n2, kRed*0.85);     // rusty red rock
          rR = mixr(rR, 0.33 + 0.05*n2, kSlate*0.8); rG = mixr(rG, 0.35 + 0.05*n2, kSlate*0.8); rB = mixr(rB, 0.39 + 0.06*n2, kSlate*0.8);   // dark blue-grey slate
          { const double lich = sstep(0.55, 0.85, vnoise(x*0.11 + 9.0, z*0.11 - 4.0)) * sstep(0.88, 0.60, ny) * (1 - sstep(260, 340, h));   // olive-yellow lichen and dark wet streaks on the rock
          rR = mixr(rR, 0.40, lich*0.35); rG = mixr(rG, 0.42, lich*0.35); rB = mixr(rB, 0.24, lich*0.35);
          const double streak = sstep(0.62, 0.9, vnoise(x*0.9, z*0.035 + h*0.05)) * sstep(0.85, 0.55, ny); rR *= 1 - 0.28*streak; rG *= 1 - 0.28*streak; rB *= 1 - 0.25*streak; }
          R = mix(R, rR, mm); G = mix(G, rG, mm); B = mix(B, rB, mm); }   // rock / steep faces
        { const double strat = 0.5 + 0.5*std::sin((h + x*0.045 + z*0.028)*(6.2831853/34.0) + n1*1.2 + n2*0.4), bands = 0.80 + 0.20*strat;   // horizontal rock bands (layered limestone) on the cliffs
          const double cl = sstep(0.80, 0.50, ny) * sstep(130, 200, h); R *= 1 - cl*(1 - bands); G *= 1 - cl*(1 - bands); B *= 1 - cl*(1 - bands);
          const double scree = sstep(0.80, 0.90, ny) * (1 - sstep(0.93, 0.99, ny)) * sstep(120, 190, h) * (1 - sstep(260, 330, h)) * sstep(0.45, 0.70, n1);   // pale scree aprons below the cliffs
          R = mix(R, 0.58, scree*0.7); G = mix(G, 0.56, scree*0.7); B = mix(B, 0.53, scree*0.7); }
        {   // GLACIERS: blue-white ice tongues flowing down the gentle high valleys, just below the snow line, with dark crevasse lines across the flow
            const double gl = sstep(165, 215, h + (n1 - 0.5)*40) * (1 - sstep(345, 420, h)) * sstep(0.74, 0.90, ny) * sstep(0.46, 0.60, n1);
            const double crev = sstep(0.80, 0.97, vnoise(x*0.045 + 4.0, z*0.011)) * 0.35;
            R = mix(R, 0.74 - crev*0.5, gl*0.85); G = mix(G, 0.86 - crev*0.4, gl*0.85); B = mix(B, 0.95 - crev*0.15, gl*0.85); }
        // SNOW on the distant ranges, kept simple so it reads right from far away: a ragged snow line (lower on one side of every ridge, as real faces differ in sun),
        // continuous caps on the high gentle slopes, broken patches near the line, and bare dark rock where it is too steep for snow to lie (cliffs, ribs, couloirs).
        {   const double line = 240.0 + (n1 - 0.5)*120.0 - 28.0*nzv + 18.0*(n2 - 0.5);                 // snow-line altitude (m) here
            const double cover = sstep(line, line + 95.0, h);                                              // 0 below the line .. 1 well above it
            const double patchy = sstep(0.30, 0.58, n1 + (n2 - 0.5)*0.35);                                // near the line the snow lies in patches, higher up it is solid
            double snow = cover * (cover > 0.85 ? 1.0 : mix(patchy, 1.0, cover));
            const double steep = sstep(0.80, 0.50, ny + (n2 - 0.5)*0.16);                                  // 0 gentle .. 1 near-vertical: rock shows through, ribs and couloirs
            snow *= 1.0 - 0.92*steep;
            mm = std::min(1.0, snow);
            const double tone = 0.5 + 0.5*n2;                                                              // faint blue-white variation, no glare
            R = mix(R, 0.84 + 0.07*tone, mm); G = mix(G, 0.89 + 0.05*tone, mm); B = mix(B, 0.97, mm); }
        mm = 1 - sstep(0, 4, h); R = mix(R, 0.30, mm); G = mix(G, 0.42, mm); B = mix(B, 0.18, mm);        // foot blends into the meadow
        { const double sk = beachK(x, z) * sstep(0.62, 0.85, ny); if (sk > 0){ R += (0.46 - R)*sk; G += (0.47 - G)*sk; B += (0.42 - B)*sk; } }   // grey pebbles on the lake shore (was sand)
        const float row[9] = {pos[k*3], pos[k*3+1], pos[k*3+2], (float)R, (float)G, (float)B, (float)nxv, (float)nyv, (float)nzv};
        m.v.insert(m.v.end(), row, row + 9);
    }
    m.idx = idx;
}

// dirt strip + its soft earth verges, following the REAL rendered ground triangles (cut into ~2 m rows so the ground never pokes through)
static void buildTrackMeshes(Road::Mesh& strip, Road::Mesh& verge){
    if (!TRK.on) return;
    const int n = TRK.n; const float* P = TRK.pts.data();
    struct Row { double x, z, tx, tz, s; }; std::vector<Row> rows; std::vector<char> rowOk; double sAcc = 0;
    auto tanAt = [&](int i, double& tx, double& tz){ const int a = std::max(i-1, 0), b = std::min(i+1, n-1); tx = P[b*2] - P[a*2]; tz = P[b*2+1] - P[a*2+1]; double tl = std::hypot(tx, tz); if (tl == 0) tl = 1; tx /= tl; tz /= tl; };
    for (int i = 0; i < n - 1; i++){
        const bool ok = TRK.clr[i] > 1.2f && TRK.clr[i+1] > 1.2f; const double segL = TRK.L[i]; const int mm = std::max(1, (int)std::ceil(segL / 2));
        double t0x, t0z, t1x, t1z; tanAt(i, t0x, t0z); tanAt(i + 1, t1x, t1z);
        for (int k = 0; k < mm; k++){
            const double f = (double)k / mm; double tx = t0x + (t1x - t0x)*f, tz = t0z + (t1z - t0z)*f; double tl = std::hypot(tx, tz); if (tl == 0) tl = 1; tx /= tl; tz /= tl;
            rows.push_back({P[i*2] + (P[i*2+2] - P[i*2])*f, P[i*2+1] + (P[i*2+3] - P[i*2+1])*f, tx, tz, sAcc}); rowOk.push_back(ok); sAcc += segL / mm;
        }
    }
    { double tx, tz; tanAt(n - 1, tx, tz); rows.push_back({P[(n-1)*2], P[(n-1)*2+1], tx, tz, sAcc}); }
    auto ribbon = [&](Road::Mesh& out, const std::vector<double>& offs, const std::vector<double>& us, double vLen, double yOff, double vConst = -1){
        const int NC = (int)offs.size(); const uint32_t base = (uint32_t)(out.v.size() / Road::VSTRIDE);
        std::vector<double> pos(rows.size() * NC * 3), nor(rows.size() * NC * 3, 0.0); std::vector<float> uv(rows.size() * NC * 2);
        std::vector<double> kap(rows.size(), 0.0);                                               // signed curvature: the centre of a bend lies on the + side of the offset when > 0
        for (size_t r = 1; r + 1 < rows.size(); r++){
            const double ds = std::hypot(rows[r+1].x - rows[r-1].x, rows[r+1].z - rows[r-1].z); if (ds < 1e-6) continue;
            kap[r] = (rows[r-1].tx * rows[r+1].tz - rows[r-1].tz * rows[r+1].tx) / ds;
        }
        for (size_t r = 0; r < rows.size(); r++) for (int c = 0; c < NC; c++){
            double off = offs[c]; const double kk = kap[r];
            if (off * kk > 0 && std::fabs(off * kk) > 0.8) off = (off > 0 ? 1 : -1) * 0.8 / std::fabs(kk);   // hairpin inside: the shoulder must not fold past the bend centre
            const size_t q = r*NC + c; const double x = rows[r].x - rows[r].tz*off, z = rows[r].z + rows[r].tx*off;
            pos[q*3] = x; pos[q*3+1] = meshH(x, z) + yOff; pos[q*3+2] = z; uv[q*2] = (float)us[c]; uv[q*2+1] = (float)(vConst >= 0 ? vConst : rows[r].s / vLen);
        }
        std::vector<uint32_t> ix;
        for (size_t r = 0; r + 1 < rows.size(); r++) if (rowOk[r]) for (int c = 0; c < NC - 1; c++){
            const uint32_t A = (uint32_t)(r*NC + c), B = A + 1, C = (uint32_t)((r+1)*NC + c), D = C + 1; const uint32_t t[6] = {A, B, C, B, D, C}; ix.insert(ix.end(), t, t + 6);
        }
        for (size_t f = 0; f < ix.size(); f += 3){
            const double *A = &pos[ix[f]*3], *B = &pos[ix[f+1]*3], *C = &pos[ix[f+2]*3];
            double cb[3] = {C[0]-B[0], C[1]-B[1], C[2]-B[2]}, ab[3] = {A[0]-B[0], A[1]-B[1], A[2]-B[2]};
            double nn[3] = {cb[1]*ab[2] - cb[2]*ab[1], cb[2]*ab[0] - cb[0]*ab[2], cb[0]*ab[1] - cb[1]*ab[0]};
            for (int q = 0; q < 3; q++) for (int c = 0; c < 3; c++) nor[ix[f+q]*3 + c] += nn[c];
        }
        for (size_t q = 0; q < rows.size() * NC; q++){
            double l = std::sqrt(nor[q*3]*nor[q*3] + nor[q*3+1]*nor[q*3+1] + nor[q*3+2]*nor[q*3+2]); if (l == 0) l = 1;
            const double s = nor[q*3+1] < 0 ? -1.0 : 1.0;                                     // always face up
            const float row[Road::VSTRIDE] = {(float)pos[q*3], (float)pos[q*3+1], (float)pos[q*3+2], uv[q*2], uv[q*2+1], (float)(nor[q*3]/l*s), (float)(nor[q*3+1]/l*s), (float)(nor[q*3+2]/l*s), (float)rows[q / NC].s, (float)std::fabs(kap[q / NC])};
            out.v.insert(out.v.end(), row, row + Road::VSTRIDE);
        }
        for (uint32_t i : ix) out.idx.push_back(base + i);
    };
    const double hw = TRK_W / 2; const double HC[5] = {-1, -0.5, 0, 0.5, 1};
    std::vector<double> offs, us; for (double s : HC){ offs.push_back(s*hw); us.push_back((s + 1) / 2); }
    ribbon(strip, offs, offs, 8, 0.14, hw);                                                         // the track itself: same material and tile (road width x 8 m) as the wide dirt road
    const double DS[6] = {-1.5, 0, 1.5, 3.5, 5.5, 8}; auto SH_U = [](double d){ return (d + 1.5) / (8 + 1.5); };
    offs.clear(); us.clear(); for (double d : DS){ offs.push_back(hw + d); us.push_back(SH_U(d)); }
    ribbon(verge, offs, us, 2.5, 0.15);                                                       // right verge (u: 0 at the track, 1 at the outer edge)
    offs.clear(); us.clear(); for (int i = 5; i >= 0; i--){ offs.push_back(-(hw + DS[i])); us.push_back(SH_U(DS[i])); }
    ribbon(verge, offs, us, 2.5, 0.15);                                                       // left verge, mirrored
}

// hill height / grass tint for the river patch (it shares the lattice, so the hills line up exactly with the strips next to it)
static double patchFieldH(double x, double z){
    const double fx = (x - LX0) / LC, fz = (z - LZ0) / LC;
    if (fx < -0.01 || fz < -0.01 || fx > LNX + 0.01 || fz > LNZ + 0.01) return 0;
    return FL[lix((int)std::lround(fx), (int)std::lround(fz))];
}

// pick a spot just outside the playable square (far from roads and the river), build the water disc + the mountain skyline seen from it
static std::vector<float> LAKE_V; static std::vector<uint32_t> LAKE_I; static std::vector<uint8_t> LAKE_SKY; static const int LAKE_SKY_N = 720;
static void chooseLake(){ gLake.on = true; gLake.x = 0.0; gLake.z = -412.0; gLake.r = 88; gLake.y = 0; gLake.ce = 1.6; }   // the lake of the map: inside the valley, north of the church village
static void buildLake(){
    if (!gLake.on) return;
    const int NS = 48, NRG = 8; const double PI2 = 2 * Road::PI;
    for (int i = 0; i <= NRG; i++){
        const double dn = (double)i / NRG * 1.15, dep = dn <= 1 ? LAKE_DEPTH * (1 - dn*dn) : -(dn - 1) * 4;      // depth param for the water shader (0 at the shore)
        for (int j = 0; j < NS; j++){ const double a = (double)j / NS * PI2;
            const float row[4] = {(float)(gLake.x + std::cos(a) * dn * gLake.r), (float)gLake.y, (float)(gLake.z + std::sin(a) * dn * gLake.r), (float)dep};
            LAKE_V.insert(LAKE_V.end(), row, row + 4); }
    }
    for (int i = 0; i < NRG; i++) for (int j = 0; j < NS; j++){
        const uint32_t a = i*NS + j, b = i*NS + (j+1) % NS, c = (i+1)*NS + j, d = (i+1)*NS + (j+1) % NS; const uint32_t t[6] = {a, c, b, b, c, d}; LAKE_I.insert(LAKE_I.end(), t, t + 6);
    }
    // skyline: for every azimuth the highest mountain elevation seen from the lake centre (the shader mirrors it as the reflection)
    LAKE_SKY.assign((size_t)LAKE_SKY_N * 4, 0); std::vector<float> e(LAKE_SKY_N, 0.f), cr(LAKE_SKY_N, 0.f);
    for (int b = 0; b < LAKE_SKY_N; b++){
        const double az = ((b + 0.5) / LAKE_SKY_N - 0.5) * PI2, cx = std::cos(az), cz = std::sin(az);
        for (double d = 60; d < 2900; d += (d < 400 ? 6.0 : 14.0)){
            double h = mtnH(gLake.x + cx*d, gLake.z + cz*d); if (h < 0) continue;
            const float el = (float)std::atan2(h - gLake.y, d); if (el > e[b]){ e[b] = el; cr[b] = (float)h; }
        }
    }
    for (int pass = 0; pass < 2; pass++){ std::vector<float> e2 = e, c2 = cr;
        for (int b = 0; b < LAKE_SKY_N; b++){ const int l = (b + LAKE_SKY_N - 1) % LAKE_SKY_N, r = (b + 1) % LAKE_SKY_N;
            e2[b] = std::max(e[b], 0.25f*e[l] + 0.5f*e[b] + 0.25f*e[r]); c2[b] = std::max(cr[b], 0.25f*cr[l] + 0.5f*cr[b] + 0.25f*cr[r]); }
        e = e2; cr = c2; }
    for (int b = 0; b < LAKE_SKY_N; b++){ LAKE_SKY[b*4] = (uint8_t)std::min(255.f, e[b] * 255.f); LAKE_SKY[b*4+1] = (uint8_t)std::min(255.f, cr[b] / 850.f * 255.f); LAKE_SKY[b*4+2] = 0; LAKE_SKY[b*4+3] = 255; }
}

// ====================================================================================================================================================
//  GREENLAND: a second island, 590 m (x) x 728 m (z), lying 1.5 km of open sea east of the land the game draws (that land ends at x = 2880).
//  Layout (all numbers in one place):  GL_X0..GL_X1 = 4380..4970, GL_Z0..GL_Z1 = -364..+364.  Sea level y = 0, sea bed -9 m.
//  Rendered as one seabed + island mesh (10 m grid, same shader / colours family as the outer ground) and a water surface (the lake water shader).
//  The seabed blends from the height of the outer ground at x = 2880 down to -9 m over 260 m, so the sea starts right after the old land edge.
// ====================================================================================================================================================
static const double GL_W = 1334.0, GL_D = 1645.0, GL_GAP = 1500.0, GL_EDGE_X = 2880.0;
static const double GL_X0 = GL_EDGE_X + GL_GAP, GL_X1 = GL_X0 + GL_W, GL_Z0 = -GL_D * 0.5, GL_Z1 = GL_D * 0.5;
static const double SEA_Y = 0.0, SEA_DEPTH = 9.0;
static const double GL_AX0 = GL_EDGE_X, GL_AX1 = 6200.0, GL_AZ = 1400.0;      // the 10 m seabed / island grid (apron)
// v467: the SEA is not a mesh any more: a thin triangle strip along the new shore (SEA_POLY, x y z) + one small depth texture (SEA_TEX, 8 bit: sqrt(depth / 12 m))
//  drawn with its own light-weight ocean shader (terrain_render.h). The river and the lake keep their own water.
static std::vector<float> SEA_POLY; static std::vector<uint8_t> SEA_TEX;
static const double SEA_TX0 = 600.0, SEA_TX1 = 6400.0, SEA_TZ0 = -3000.0, SEA_TZ1 = 3000.0; static const int SEA_TN = 384;      // area covered by the depth texture
// metres inside the coast line (> 0 = on the island, < 0 = in the sea): rounded rectangle 590 x 728 with a gently wobbling shore
static double glInset(double x, double z){
    const double cx = (GL_X0 + GL_X1) * 0.5, R = 110.0;
    const double qx = std::fabs(x - cx) - (GL_W * 0.5 - R), qz = std::fabs(z) - (GL_D * 0.5 - R);
    const double sd = std::hypot(std::max(qx, 0.0), std::max(qz, 0.0)) + std::min(std::max(qx, qz), 0.0) - R;      // < 0 inside
    const double wob = (fFbm(x / 60 + 41.0, z / 60 - 13.0, 3) - 0.5) * 24.0 + (fFbm(x / 19 - 5.0, z / 19 + 27.0, 2) - 0.5) * 5.0;
    return -sd + wob;
}
// v470: hills only in two marked zones (north + south of the bridge road); the middle stays flat. Polygons in world x,z (from the marked minimap).
static const double GL_HN[] = {4475,-250, 4460,-310, 4535,-348, 4700,-367, 4850,-352, 4985,-318, 5052,-265, 5030,-220, 4955,-190, 4820,-172, 4670,-145, 4550,-127, 4468,-121};
static const double GL_HS[] = {4475,170, 4550,178, 4655,148, 4775,118, 4895,65, 5000,17, 5105,-25, 5138,5, 5120,95, 5082,200, 5030,305, 4955,372, 4850,410, 4730,428, 4610,418, 4520,365, 4475,332};
static double glPolyIn(const double* P, int n, double x, double z){        // metres inside the polygon (0 outside)
    const double BIG = 1.732; x = GL_X0 + (x - GL_X0) / BIG; z /= BIG;          // island is 3x the area: the marked hill zones grow with it
    bool in = false; double dm = 1e9;
    for (int i = 0, j = n - 1; i < n; j = i++){
        const double ax = P[2*i], az = P[2*i+1], bx = P[2*j], bz = P[2*j+1];
        if (((az > z) != (bz > z)) && (x < (bx - ax) * (z - az) / (bz - az) + ax)) in = !in;
        const double ex = bx - ax, ez = bz - az, l2 = ex*ex + ez*ez, t = l2 > 0 ? std::max(0.0, std::min(1.0, ((x - ax) * ex + (z - az) * ez) / l2)) : 0.0;
        dm = std::min(dm, std::hypot(x - (ax + t * ex), z - (az + t * ez)));
    }
    return in ? dm * BIG : 0.0;
}
static double glHillMask(double x, double z){
    const double a = glPolyIn(GL_HN, (int)(sizeof(GL_HN) / sizeof(double) / 2), x, z), b = glPolyIn(GL_HS, (int)(sizeof(GL_HS) / sizeof(double) / 2), x, z);
    return sstep(0, 80, std::max(a, b));
}
// v475: two mountains flanking the bridge landing on Greenland (like the bridge start on the big island); the road corridor along z = 0 stays flat.
static double glGateH(double x, double z){
    const double d = glInset(x, z), az = std::fabs(z); if (d <= 0) return 0.0;
    const double ex = (x - 4650.0) / 320.0, ez = (az - 340.0) / 290.0, r2 = ex*ex + ez*ez; if (r2 >= 1.0) return 0.0;
    const double f = (1 - r2) * (1 - r2), rough = 0.75 + 0.55 * fFbm(x / 48 + 17.0, z / 48 - 3.0, 4);
    return 120.0 * f * rough * sstep(0, 60, d) * sstep(45, 120, az);   // v495: tall mountains (175 m, was 85), wider base so the slopes stay climbable-looking
}
// v476: the island is raised, and the bridge comes down gently over 500 m (max about 7 %) on a natural earth ridge.
static const double GL_LIFT = 14.0, GL_ROAD_END = 4880.0, GL_ROAD_Y0 = 50.0, GL_ROAD_Y1 = 15.5;
static double glRoadY(double x){
    const double u = clamp01((x - GL_X0) / (GL_ROAD_END - GL_X0)), e = 0.10;       // eased at both ends, constant slope between
    const double q = u < e ? u*u / (2*e*(1-e)) : (u > 1-e ? 1 - (1-u)*(1-u) / (2*e*(1-e)) : (u - e/2) / (1-e));
    return GL_ROAD_Y0 + (GL_ROAD_Y1 - GL_ROAD_Y0) * q;
}
static bool gSnowIsle = false;                           // Settings > Snow island
static double glandH(double x, double z){                // height of Greenland itself above the sea bed (+ SEA_DEPTH below sea level far out)
    const double d = glInset(x, z);
    if (d <= 0){ const double t = clamp01(-d / 60.0); return -SEA_DEPTH * (1 - (1 - t) * (1 - t)); }       // quick drop to the sea bed
    const double beach = 1.4 * sstep(0, 28, d), k = sstep(30, 160, d) * glHillMask(x, z);
    const double n = fFbm(x / 240 + 11.0, z / 240 - 7.0, 3);       // broader hills = natural slopes
    const double hills = k * (std::min(60.0, 75.0 * std::max(0.0, n - 0.32) + 2.2 * (fFbm(x / 62 + 3.0, z / 62 + 9.0, 2) - 0.5) + 0.8));   // v468: same hill height as the main island (~25 m, never above FIELD_MAX)
    const double mh = std::max(hills, glGateH(x, z));
    double h = beach + GL_LIFT * sstep(0, 70, d) + mh;
    if (gSnowIsle && mh > 0){                             // ridges and gullies on the slopes instead of smooth domes
        const double rid = 1 - std::fabs(2 * fFbm(x / 55 + 23.0, z / 55 - 31.0, 3) - 1);
        h += std::min(1.0, mh / 12.0) * (rid * rid - 0.55) * std::min(9.0, 2.0 + 0.2 * mh);
    }
    const double w = (1 - sstep(18, 85, std::fabs(z))) * (1 - sstep(GL_ROAD_END, GL_ROAD_END + 90, x));      // ground meets the road
    if (w > 0){
        const double under = 0.1 + 3.9 * (1 - sstep(GL_ROAD_END - 130, GL_ROAD_END - 10, x));
        const double target = (glRoadY(x) - under) * sstep(0, 45, d);
        h += (target - h) * w;
    }
    return h;
}
static double glApronH(double x, double z){              // seabed + island + the slope from the old land edge
    const double w = sstep(GL_EDGE_X, GL_EDGE_X + 260.0, x);
    const double edgeH = outerMeshH(GL_EDGE_X - 0.5, z);
    const double base = edgeH * (1 - w) + (-SEA_DEPTH) * w;
    return base + (glandH(x, z) + SEA_DEPTH);
}
static void buildGreenland(GMesh& m){
    const double S = 10.0; const int NX = (int)std::lround((GL_AX1 - GL_AX0) / S), NZ = (int)std::lround(2 * GL_AZ / S), W = NX + 1;
    std::vector<float> H((size_t)W * (NZ + 1));
    for (int k = 0; k <= NZ; k++) for (int i = 0; i <= NX; i++) H[(size_t)k*W + i] = (float)glApronH(GL_AX0 + i*S, -GL_AZ + k*S);
    auto hh = [&](int i, int k){ return (double)H[(size_t)std::max(0, std::min(NZ, k))*W + std::max(0, std::min(NX, i))]; };
    for (int k = 0; k <= NZ; k++) for (int i = 0; i <= NX; i++){
        const double x = GL_AX0 + i*S, z = -GL_AZ + k*S, h = hh(i, k);
        const double nx = (hh(i-1, k) - hh(i+1, k)) / (2*S), nz = (hh(i, k-1) - hh(i, k+1)) / (2*S), l = std::sqrt(nx*nx + nz*nz + 1);
        const double d = glInset(x, z); double r, g, b;
        const double v = fFbm(x / 45 + 2.0, z / 45 - 8.0, 3), v2 = fNoise(x / 9, z / 9);
        if (h > 0.25 || d > -2){                                              // land: sand on the shore, then meadow
            const double sand = 1 - sstep(8, 30, d), tone = 0.80 + 0.40 * v + 0.10 * (v2 - 0.5);
            const double gr = 0.28 * tone, gg = 0.46 * tone, gb = 0.17 * tone;
            r = gr + (0.74 - gr) * sand; g = gg + (0.69 - gg) * sand; b = gb + (0.50 - gb) * sand;
            const double rock = sstep(0.82, 0.62, 1 / l) + sstep(30, 55, h);          // steep or high ground: grey rock
            if (d > 0 && rock > 0){ const double w = std::min(1.0, rock), c = 0.34 + 0.16 * v; r += (c - r) * w; g += (c * 0.98 - g) * w; b += (c * 0.93 - b) * w; }
            if (d <= 0){ r = 0.30 * tone; g = 0.47 * tone; b = 0.18 * tone; }         // the old-land side of the sea slope stays grass
        } else { r = 0.60; g = 0.55; b = 0.40; }                                 // sea bed: sand
        if (gSnowIsle && d > 0){                                              // snow: wind-drifted white, cool blue in the hollows, dry grass / frozen earth on exposed slopes, grey rock on steep faces, slush at the shore (r >= g: no grass texture)
            const double drift = fFbm(x / 30 + 7.0, z / 30 - 3.0, 3), fine = fNoise(x / 6.5 + 3.1, z / 6.5 - 1.7), sl = 1 - 1 / l;
            const double t = 0.91 + 0.12 * drift + 0.05 * (fine - 0.5), hollow = clamp01((0.50 - drift) * 2.4);
            r = (0.91 - 0.08 * hollow) * t; g = (0.93 - 0.05 * hollow) * t; b = 0.99 * t;
            const double bare = std::max(sstep(0.04, 0.15, sl) * (0.55 + 0.6 * fine), sstep(0.66, 0.82, drift + 0.25 * (fine - 0.5))) * sstep(2.0, 12.0, d);
            if (bare > 0){ const double w = 0.5 * std::min(0.85, bare), k = 0.75 + 0.5 * fine; r += (0.42 * k - r) * w; g += (0.38 * k - g) * w; b += (0.28 * k - b) * w; }
            const double rk = sstep(0.28, 0.45, sl); r += (0.34 - r) * rk; g += (0.33 - g) * rk; b += (0.36 - b) * rk;
            const double mt = std::max(sstep(0.1, 0.6, glHillMask(x, z)), sstep(2.0, 14.0, glGateH(x, z)));   // hills + mountains: bare rock
            if (mt > 0){ const double k = 0.72 + 0.34 * fFbm(x / 13 + 4.0, z / 13 - 9.0, 3) + 0.22 * (fine - 0.5) + 0.09 * std::sin(h * 0.8 + 6.0 * drift), w = mt * 0.95 * (0.35 + 0.65 * sstep(0.01, 0.12, sl)) * (1.0 - 0.75 * sstep(0.34, 0.66, fFbm(x / 24 - 6.0, z / 24 + 2.0, 3))); r += (0.43 * k - r) * w; g += (0.41 * k - g) * w; b += (0.40 * k - b) * w; }
            const double ice = 1 - sstep(2.0, 16.0, d); if (ice > 0){ r += (0.66 - r) * ice * 0.7; g += (0.72 - g) * ice * 0.7; b += (0.78 - b) * ice * 0.7; } }
        const float row[9] = {(float)x, (float)h, (float)z, (float)r, (float)g, (float)b, (float)(nx / l), (float)(1 / l), (float)(nz / l)};
        m.v.insert(m.v.end(), row, row + 9);
    }
    for (int k = 0; k < NZ; k++) for (int i = 0; i < NX; i++){
        const uint32_t a = (uint32_t)(k*W + i), b = a + 1, c = a + W, d = c + 1; const uint32_t q[6] = {a, c, b, b, c, d};
        m.idx.insert(m.idx.end(), q, q + 6);
    }
}

// v467: sea = shore strip + depth texture (no mesh with 100 000 vertices): where the sea is, how deep (shore foam, shallow turquoise -> deep blue)
static void buildSea(){
    SEA_TEX.assign((size_t)SEA_TN * SEA_TN, 255);
    const double dx = (SEA_TX1 - SEA_TX0) / (SEA_TN - 1), dz = (SEA_TZ1 - SEA_TZ0) / (SEA_TN - 1);
    for (int k = 0; k < SEA_TN; k++) for (int i = 0; i < SEA_TN; i++){
        const double x = SEA_TX0 + i * dx, z = SEA_TZ0 + k * dz;
        const double h = x > GL_EDGE_X ? glApronH(x, z) : renderH(x, z);                       // the drawn ground: main island / mountain ring / sea bed / Greenland
        const double d = std::max(0.0, std::min(12.0, SEA_Y - h)) / 12.0;
        SEA_TEX[(size_t)k * SEA_TN + i] = (uint8_t)std::lround(std::sqrt(d) * 255.0);
    }
    SEA_POLY.clear();                                                                           // strip: west edge = the shore (+15 m), east edge far out at sea
    for (double z = -9000.0; z <= 9000.0 + 1e-6; z += 100.0){
        const double xs = shoreX(std::max(-3000.0, std::min(3000.0, z))) + 15.0;
        const float a[6] = {(float)xs, (float)SEA_Y, (float)z, 14000.f, (float)SEA_Y, (float)z}; SEA_POLY.insert(SEA_POLY.end(), a, a + 6);
    }
}

// ---------- init ----------
struct Meshes { GMesh southHills, northHills, mountains, outer, greenland; };
static Meshes gMeshes;

static void setSeed(uint32_t s){
    std::mt19937 r(s); std::uniform_real_distribution<double> U(0.0, 500.0);
    for (int i = 0; i < 4; i++) FSEED[i] = U(r);                                              // different hills on every load
    River::FSEED0 = FSEED[0];
}
// needs Road::init() done (road grid + river). Call before RoadGL::init / TreeGL::init / BridgeGL::init.
static void init(uint32_t seed){
    setSeed(seed); gReady = true;
    std::mt19937 rng(seed ^ 0x9e3779b9u);
    buildPeak(rng);                                                                                                         // v417: the mountain is back, with the zig-zag hill road (terrain along it is graded from now on)
    chooseLake();
    HL.assign((size_t)(LNX + 1) * (LNZ + 1), 0.f); FL = HL;
    {   // the ground heights of the whole lattice (~200 000 points): the slowest part of the start-up -> computed by several threads, one set of rows each
        const unsigned hw = std::thread::hardware_concurrency(); const int nT = (int)std::max(1u, std::min(6u, hw ? hw : 2u));
        auto rows = [&](int t0){ for (int k = t0; k <= LNZ; k += nT) for (int i = 0; i <= LNX; i++){
            const double x = LX0 + i*LC, z = LZ0 + k*LC, f = fieldH(x, z);
            FL[lix(i, k)] = (float)f; HL[lix(i, k)] = (float)(River::groundH(x, z) + f); } };
        std::vector<std::thread> th; for (int t = 1; t < nT; t++) th.emplace_back(rows, t); rows(0); for (std::thread& x : th) x.join();
    }
    River::gHooks.fieldH = patchFieldH; River::gHooks.grass = grassColor;
    // (no separate hill strips: the river patch carries the hills over the whole lattice)
    // lake bowl first: the mountain foot and the outer ground are carved around it
    buildMountains(gMeshes.mountains);
    buildLake();
    buildOuter(gMeshes.outer);
    // v469: Greenland is NOT built here any more: TerrainGL::stream() builds it only while the car is on / near the bridge and frees it again on the main island
    buildSea();                                                                                                             // v467: ocean strip + depth texture
    buildTrackMeshes(Road::gNet.trk, Road::gNet.trkV);
    gRunFast = true;                                                                                                        // v487: from now on the per-frame callers use the cheap outer-ground table
}

} // namespace Terrain

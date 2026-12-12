// Sunny Drift - road network: a hierarchical valley road system (junction to junction) over the whole valley, plus the same three.js CatmullRom / buildStrip geometry as the HTML game (pure C++, no OpenGL).
//  * the road web = a short table of junction nodes + a table of roads (each road is a Catmull-Rom curve through hand-placed points, from junction to junction; T / Y / X junctions with kerb returns only on the corners that really exist)
//  * roadClearance() / surfaceAt() are used by the trees and by the car's grip
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <unordered_map>
#include <vector>
#include "river.h"

namespace Road {
static float gPark[3] = {0.f, 0.f, 0.f};   // PARKING_AREA on the hill summit: centre x, z and the radius of the asphalt ring (0 = none); the road shader paints the bays


const double ROAD_SURF = 0.08;                        // height of the road surface
const double PI = 3.14159265358979323846;

struct V3 { double x = 0, y = 0, z = 0; };
static inline V3 vsub(const V3& a, const V3& b){ return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline double dist2(const V3& a, const V3& b){ V3 d = vsub(a, b); return d.x*d.x + d.y*d.y + d.z*d.z; }
static inline double jsRound(double v){ return std::floor(v + 0.5); }          // JS Math.round

// ---------- three.js CatmullRomCurve3 (centripetal) ----------
struct Curve {
    std::vector<V3> pts; bool closed = true, open = false; double hw = 0;
    double bulbA = 0, bulbB = 0;                       // dead end turnaround: radius of the round bulb at the start / end of the road (0 = none)
    double rA = 0, rB = 0;                             // half-width of the road it joins at its start / end (junction fillet), 0 = none
    int tA = 0, tB = 0;                                // v576: approach widening (turn-lane taper) on the highway before / after a side road: same bit layout as fA / fB
    double flA = 6.0, flB = 6.0;                       // v576: radius of the kerb return at the start / end junction (6 m normally, bigger on a highway sliproad)
    int fA = 0, fB = 0;                                // which corners of the start / end junction have a kerb return: bit 0 = the +normal side of the road, bit 1 = the other side
    std::vector<double> lens;                          // cumulative arc lengths, 200 divisions (Curve.getLengths)

    static double cr(double x0, double x1, double x2, double x3, double dt0, double dt1, double dt2, double t){
        double t1 = (x1 - x0) / dt0 - (x2 - x0) / (dt0 + dt1) + (x2 - x1) / dt1;
        double t2 = (x2 - x1) / dt1 - (x3 - x1) / (dt1 + dt2) + (x3 - x2) / dt2;
        t1 *= dt1; t2 *= dt1;
        double c0 = x1, c1 = t1, c2 = -3*x1 + 3*x2 - 2*t1 - t2, c3 = 2*x1 - 2*x2 + t1 + t2;
        return c0 + c1*t + c2*t*t + c3*t*t*t;
    }
    V3 getPoint(double t) const {
        const long l = (long)pts.size();
        double p = (double)(l - (closed ? 0 : 1)) * t;
        long ip = (long)std::floor(p); double w = p - (double)ip;
        if (closed){ if (!(ip > 0)) ip += (long)(std::floor(std::fabs((double)ip) / (double)l) + 1) * l; }
        else if (w == 0 && ip == l - 1){ ip = l - 2; w = 1; }
        V3 p0, p3;
        if (closed || ip > 0) p0 = pts[(ip - 1) % l];
        else { const V3 &a = pts[0], &b = pts[1]; p0 = {2*a.x - b.x, 2*a.y - b.y, 2*a.z - b.z}; }
        const V3 p1 = pts[ip % l], p2 = pts[(ip + 1) % l];
        if (closed || ip + 2 < l) p3 = pts[(ip + 2) % l];
        else { const V3 &a = pts[l-1], &b = pts[l-2]; p3 = {2*a.x - b.x, 2*a.y - b.y, 2*a.z - b.z}; }
        double dt0 = std::pow(dist2(p0, p1), 0.25), dt1 = std::pow(dist2(p1, p2), 0.25), dt2 = std::pow(dist2(p2, p3), 0.25);
        if (dt1 < 1e-4) dt1 = 1.0;
        if (dt0 < 1e-4) dt0 = dt1;
        if (dt2 < 1e-4) dt2 = dt1;
        return { cr(p0.x, p1.x, p2.x, p3.x, dt0, dt1, dt2, w), cr(p0.y, p1.y, p2.y, p3.y, dt0, dt1, dt2, w), cr(p0.z, p1.z, p2.z, p3.z, dt0, dt1, dt2, w) };
    }
    void build(){
        const int DIV = 200; lens.assign(1, 0.0); V3 last = getPoint(0); double sum = 0;
        for (int p = 1; p <= DIV; p++){ V3 c = getPoint((double)p / DIV); sum += std::sqrt(dist2(c, last)); lens.push_back(sum); last = c; }
    }
    double length() const { return lens.back(); }
    double utoT(double u) const {                      // Curve.getUtoTmapping
        const long il = (long)lens.size(); double target = u * lens[il - 1];
        long low = 0, high = il - 1, i = 0;
        while (low <= high){
            i = low + (high - low) / 2; double cmp = lens[i] - target;
            if (cmp < 0) low = i + 1; else if (cmp > 0) high = i - 1; else { high = i; break; }
        }
        i = high < 0 ? 0 : high;
        if (lens[i] == target) return (double)i / (double)(il - 1);
        double before = lens[i], after = lens[i + 1];
        return ((double)i + (target - before) / (after - before)) / (double)(il - 1);
    }
    V3 getPointAt(double u) const { return getPoint(utoT(u)); }
    V3 getTangent(double t) const {
        const double d = 0.0001; double t1 = t - d, t2 = t + d; if (t1 < 0) t1 = 0; if (t2 > 1) t2 = 1;
        V3 a = getPoint(t1), b = getPoint(t2), v = vsub(b, a); double l = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z); if (l == 0) l = 1;
        return {v.x / l, v.y / l, v.z / l};
    }
    V3 getTangentAt(double u) const { return getTangent(utoT(u)); }
};


// direction the valley / river runs in (angle used by the terrain code): fixed, the river is hand-placed in river.h
static double pickRiverAngle(){ return PI / 2; }

// ---------- strip meshes (buildStrip in the HTML). vertex = pos(3) uv(2) normal(3) along(1) curv(1) = 10 floats ----------
//  along = metres travelled along the road (lets the shader paint dashed centre lines), curv = 1 / bend radius (solid line in tight bends).
struct Mesh { std::vector<float> v; std::vector<uint32_t> idx; };
static const int VSTRIDE = 10;
struct Prof { double o, y, u; };

// v46 BANKED BENDS: in a bend the road is tilted across its width - the OUTER side is a little higher, the inner side a little lower (superelevation), only in the clearly curved
// stretches (gentle curves and straights stay flat), fading in / out over BANK_FADE m. s = cross slope (m per m), side = +1 / -1: which side (+u / -u) is the INSIDE of the bend.
static const double BANK_MAX = 0.045, BANK_K = 5.0, BANK_MIN_CURV = 0.004, BANK_FADE = 30.0;
static inline double bankSlopeOf(double skap){ return std::min(BANK_MAX, std::max(0.0, (std::fabs(skap) - BANK_MIN_CURV) * BANK_K)); }
static inline double bankFadeOf(double dRun){ const double t = std::min(std::max(dRun / BANK_FADE, 0.0), 1.0); return t * t * (3 - 2 * t); }
// height added at lateral offset o (+u positive) on a road of half width hw; the pivot lies a quarter of the way in from the inner edge so the inner edge hardly sinks below the ground
static inline double bankLift(double s, int side, double o, double hw){
    if (s <= 0) return 0.0; const double oOut = -side * o, ao = std::fabs(o), edgeO = oOut >= 0 ? hw : -hw;
    if (ao <= hw) return s * (0.5 * hw + oOut);
    const double E = s * (0.5 * hw + edgeO), f = std::max(0.0, 1.0 - (ao - hw) / 8.0); return E * f;
}
static std::unordered_map<long long, std::vector<float>> gBankG;   // road samples with a tilt: x, z, tangent x, tangent z, slope, side, half width (the car's tyres follow the tilt)

// ts = sample positions along the curve; widen(t, side) = extra half width at t on that side (+1 / -1) (junction kerb return; shifts the profile points of that side outwards, asphalt uv with it)
static void buildStrip(Mesh& m, const Curve& curve, const std::vector<double>& ts, const std::vector<Prof>& prof, int vRepeat, double t0, double t1, bool closed, double vConst = -1,
                       double (*widen)(const Curve&, double, int) = nullptr, const std::function<double(double, int)>* dip = nullptr, const double* bankRun = nullptr){   // dip(metres along, profile index) = how far this vertex sinks (puddle dips)
    const int N = (int)ts.size() - 1, P = (int)prof.size(); const uint32_t base = (uint32_t)(m.v.size() / VSTRIDE); const double len = curve.length();
    const int nv = (N + 1) * P; std::vector<double> pos(nv * 3), nor(nv * 3, 0.0), aux(nv * 2); std::vector<float> uv(nv * 2);
    for (int i = 0; i <= N; i++){
        auto wr = [&](double q){ return closed ? std::fmod(std::fmod(q, 1.0) + 1.0, 1.0) : std::min(std::max(q, 0.0), 0.99999); };      // open roads never wrap round
        double t = wr(ts[i]);
        V3 p = curve.getPointAt(t), tan = curve.getTangentAt(t);
        double nl = std::hypot(tan.x, tan.z); if (nl == 0) nl = 1; double ux = -tan.z / nl, uz = tan.x / nl;
        const double d = 1.5 / len; V3 ta = curve.getTangentAt(wr(t - d)), tb = curve.getTangentAt(wr(t + d));
        const double skap = std::atan2(ta.x*tb.z - ta.z*tb.x, ta.x*tb.x + ta.z*tb.z) / 3.0, kap = std::fabs(skap);
        const double exP = widen ? widen(curve, t, 1) : 0.0, exN = widen ? widen(curve, t, -1) : 0.0, vr = (ts[i] - t0) / (t1 - t0) * vRepeat;
        const double bS = bankRun ? bankSlopeOf(skap) * bankFadeOf(std::min(t - bankRun[0], bankRun[1] - t) * len) : 0.0; const int bSide = skap > 0 ? 1 : -1;
        const double shift = (exP - exN) * 0.5, hwx = (exP + exN) * 0.5;       // asphalt: the shader wants a road that is symmetric about u = 0, so a one-sided kerb return re-centres the uv (the geometry itself is exact)
        for (int j = 0; j < P; j++){
            int k = i * P + j; const double ex = prof[j].o < 0 ? exN : exP; double o = prof[j].o + (prof[j].o < 0 ? -ex : ex);
            if (std::fabs(o) > 0.5 && o * skap > 0 && std::fabs(o * skap) > 0.8){ const double lim = std::max(0.8 / std::fabs(skap), 4.5); o = (o > 0 ? 1 : -1) * std::min(std::fabs(o), lim); }
            pos[k*3] = p.x + ux * o; pos[k*3+1] = prof[j].y - (dip ? (*dip)(ts[i] * len, j) : 0.0) + (bS > 0 ? bankLift(bS, bSide, o, curve.hw) : 0.0); pos[k*3+2] = p.z + uz * o;
            uv[k*2] = (float)(vConst >= 0 ? prof[j].u + (prof[j].u < 0 ? -ex : ex) - shift : prof[j].u); uv[k*2+1] = (float)(vConst >= 0 ? vConst + hwx : vr);
            aux[k*2] = (double)(ts[i]) * len; aux[k*2+1] = kap;
        }
    }
    std::vector<uint32_t> idx;
    for (int i = 0; i < N; i++) for (int j = 0; j < P - 1; j++){
        uint32_t a = i*P + j, b = (i+1)*P + j; uint32_t t[6] = {a, b, a+1, a+1, b, b+1};
        idx.insert(idx.end(), t, t + 6);
    }
    for (size_t f = 0; f < idx.size(); f += 3){                                    // computeVertexNormals
        const double *A = &pos[idx[f]*3], *B = &pos[idx[f+1]*3], *C = &pos[idx[f+2]*3];
        double cb[3] = {C[0]-B[0], C[1]-B[1], C[2]-B[2]}, ab[3] = {A[0]-B[0], A[1]-B[1], A[2]-B[2]};
        double n[3] = {cb[1]*ab[2] - cb[2]*ab[1], cb[2]*ab[0] - cb[0]*ab[2], cb[0]*ab[1] - cb[1]*ab[0]};
        for (int q = 0; q < 3; q++) for (int c = 0; c < 3; c++) nor[idx[f+q]*3 + c] += n[c];
    }
    for (int j = 0; closed && j < P; j++){                                          // seamless shading where the loop closes
        int a = j, b = N*P + j;
        for (int c = 0; c < 3; c++){ double s = nor[a*3+c] + nor[b*3+c]; nor[a*3+c] = nor[b*3+c] = s; }
    }
    for (int k = 0; k < nv; k++){
        double l = std::sqrt(nor[k*3]*nor[k*3] + nor[k*3+1]*nor[k*3+1] + nor[k*3+2]*nor[k*3+2]); if (l == 0) l = 1;
        double s = nor[k*3+1] < 0 ? -1.0 : 1.0;                                     // always face up
        for (int c = 0; c < 3; c++) nor[k*3+c] = nor[k*3+c] / l * s;
        float row[VSTRIDE] = {(float)pos[k*3], (float)pos[k*3+1], (float)pos[k*3+2], uv[k*2], uv[k*2+1], (float)nor[k*3], (float)nor[k*3+1], (float)nor[k*3+2], (float)aux[k*2], (float)aux[k*2+1]};
        m.v.insert(m.v.end(), row, row + VSTRIDE);
    }
    for (uint32_t i : idx) m.idx.push_back(base + i);
}


// ---------- the road web ----------
//  A real valley road system, drawn like a road map instead of a spider's web:
//   * the VALLEY ROAD runs west -> east along the north bank (nodes 0 - 1 - 3), well away from the river, with the villages strung along it
//   * a ring road closes the valley: north ring (0 - 2 - 8), the east bridge (9) and the south valley road back past the mountain (7 - 4), the west bridge (0 - 5), the south-west road (5 - 6) and the road back up to the centre (6 - 4)
//   * the centre bridge (1 - 4) joins the two banks in the middle; short loops (north-east, south-west) give a second way round
//   * junctions are T / Y / X only (3 or 4 roads, at least 55 deg apart, the side road leaves at right angles); a few short roads and the forest road end in a dead end (closed by a guardrail, see fence.h); no road crosses another outside a junction
//   * every river is crossed at (nearly) right angles by one bridge, 6 bridges in all; no road runs along a river
//   * the mountain (Terrain::buildPeak) stands in the big empty south-east; its road starts at the turn-off MTN_NODE on the south valley road and is added by addConnector()
//  Nodes = junctions (villages / crossroads), world x / z in metres.
static const double NODES[][2] = {
{-1113.6,-629.3},   // 0 M0
{-761.2,-308.8},   // 1 B1
{-395.8,-120.3},   // 2 B2
{-81.2,1.4},   // 3 B3
{156.6,127.6},   // 4 B4
{263.9,374.1},   // 5 P8
{446.6,479.9},   // 6 MTN
{1061.4,742.4},   // 7 MEND
{-771.4,-406.0},   // 8 F1
{-809.1,-459.6},   // 9 D_V1
{-785.9,-208.8},   // 10 F2
{-896.1,-269.7},   // 11 D_V4
{-408.9,-46.4},   // 12 F3
{-361.1,-377.0},   // 13 C_N
{-355.2,-271.1},   // 14 C_C
{-5.8,-155.2},   // 15 J3
{-146.4,-362.5},   // 16 L1
{-113.1,-667.0},   // 17 D_H
{42.0,-236.3},   // 18 J1
{359.6,-532.1},   // 19 JN
{366.8,-640.9},   // 20 D_V12
{321.9,-179.8},   // 21 V11
{218.9,-123.2},   // 22 J2
{179.8,-56.5},   // 23 J2b
{-39.1,-87.0},   // 24 J3b
{242.2,23.2},   // 25 V10J
{-118.9,155.2},   // 26 J4
{-319.0,87.0},   // 27 V6
{-606.1,179.8},   // 28 D_V6
{-185.6,506.1},   // 29 D_S
{174.0,359.6},   // 30 V8
{539.4,408.9},   // 31 HS
{173.8,-501.0},   // 32 FOREST_J (forest road leaves the lake road here)
{-905.0,-770.0},   // 33 FOREST_END (dead end of the forest road, inside the world fence)
{-454.9,946.9},   // 34 NEW_START (dead end, drawn by the player)
{485.8,-224.8},   // 35 NEW_JOIN (meets the lake loop road)
{-185.0,880.0},   // 36 NR_J0 (T on the avenue)
{-375,603},   // 37 NR_J1
{-762,141},   // 38 NR_J2
{-1057,-312},   // 39 NR_J3
{-1135,-452},   // 40 NR_END (dead end)
{-504.6,140.7},   // 41 NR_B2 (T on the old west road)
{-165.7,275.1},   // 42 DT1_A (dirt shortcut leaves the south-west road)
{-496,464},   // 43 DT1_B (dirt shortcut meets the new west road)
{-558.2,-483.9},   // 44 DT2_A (dirt track to the north highlands)
{-695,-612},   // 45 DT2_END (dead end)
{640.9,-616.2},   // 46 DT3_A (dirt track to the north-east ridge)
{800,-795},   // 47 DT3_END (dead end)
{-37.7,-754.2},   // 48 FOREST_T (v575: the road from D_H (node 17) ends in a right-angle T on the gravel forest road)
{738.1,581.6},   // 49 HW_X (v576: the highway road 6 - 7 crosses the ginkgo avenue here; now a real X junction)
};
static const int NODE_N = (int)(sizeof(NODES) / sizeof(NODES[0]));

// every road = the list of points the Catmull-Rom curve passes through, first / last = the two junctions (a, b); the 2nd and the next-to-last point sit 38 m out so that every road leaves a junction in a straight line
struct Pt2 { double x, z; };
struct EdgeDef { int a, b; std::vector<Pt2> pts; };
static bool gRally = false;   // optional rally loop (Settings), must be set before Road::init()
static const std::vector<EdgeDef>& edgeDefs(){
    static std::vector<EdgeDef> D = {
        {0, 1, {{-1113.6,-629.3},{-1082.0,-608.2},{-1048.3,-585.8},{-983.1,-542.3},{-949.8,-493.0},{-932.4,-430.6},{-917.9,-372.6},{-874.4,-336.4},{-816.4,-319.0},{-797.8,-319.2},{-761.2,-308.8}}},   // 0
        {1, 2, {{-761.2,-308.8},{-724.7,-298.5},{-693.1,-284.2},{-617.7,-246.5},{-558.2,-224.8},{-507.5,-182.7},{-456.8,-140.7},{-433.2,-127.2},{-395.8,-120.3}}},   // 1
        {2, 3, {{-395.8,-120.3},{-358.5,-113.5},{-335.9,-110.7},{-313.4,-103.8},{-294.2,-92.2},{-277.6,-78.5},{-263.7,-65.1},{-246.2,-53.5},{-223.7,-45.4},{-202.6,-43.1},{-179.8,-40.5},{-155.1,-36.6},{-132.3,-30.9},{-112.7,-19.7},{-81.2,1.4}}},   // 2 (v612 DRIFT S-CURVES: smooth esses, min radius ~50 m, ends and 38 m lead-ins unchanged, stays 39 m+ from the river)
        {3, 4, {{-81.2,1.4},{-49.7,22.6},{-33.1,37.3},{-16.6,55.1},{-0.6,73.1},{17.2,87.8},{35.8,95.4},{57.7,97.8},{81.5,97.4},{104.9,98.6},{125.5,105.8},{156.6,127.6}}},   // 3 (v612 DRIFT S-CURVES: smooth esses, min radius ~50 m, ends and 38 m lead-ins unchanged, stays 39 m+ from the river)
        {4, 5, {{156.6,127.6},{180.8,156.9},{192.8,182.7},{205.9,229.1},{213.2,276.9},{229.1,324.8},{236.4,347.9},{263.9,374.1}}},   // 4
        {5, 6, {{263.9,374.1},{291.4,400.3},{320.4,411.8},{382.8,443.7},{412.5,463.1},{446.6,479.9}}},   // 5
        {6, 49, {{446.6,479.9},{480.7,496.8},{508.9,506.1},{564.0,537.9},{627.9,561.1},{700.3,578.4},{738.1,581.6}}},   // 6 (v576: ends at the X junction with the avenue, the far part is edge 49)
        {1, 8, {{-761.2,-308.8},{-752.4,-340.2},{-762.4,-374.7},{-771.4,-406.0}}},   // 7
        {8, 9, {{-771.4,-406.0},{-784.0,-423.9},{-788.8,-430.6},{-809.1,-459.6}}},   // 8
        {8, 13, {{-771.4,-406.0},{-735.1,-394.9},{-675.7,-397.3},{-642.4,-431.4},{-609.0,-465.4},{-558.2,-483.9},{-509.6,-481.8},{-463.2,-459.7},{-434.7,-443.5},{-406.1,-427.4},{-377.6,-411.2},{-361.1,-377.0}}},   // 9
        {1, 10, {{-761.2,-308.8},{-770.6,-275.8},{-778.2,-242.3},{-785.9,-208.8}}},   // 10
        {10, 11, {{-785.9,-208.8},{-819.6,-226.4},{-843.9,-246.5},{-874.4,-263.9},{-896.1,-269.7}}},   // 11
        {10, 12, {{-785.9,-208.8},{-778.9,-171.5},{-750.3,-153.0},{-721.7,-134.5},{-693.1,-116.0},{-633.6,-98.6},{-600.3,-94.2},{-540.9,-87.0},{-490.1,-85.5},{-441.9,-65.3},{-408.9,-46.4}}},   // 12
        {13, 14, {{-361.1,-377.0},{-361.1,-341.6},{-361.1,-329.1},{-358.8,-306.4},{-355.2,-271.1}}},   // 13
        {13, 16, {{-361.1,-377.0},{-323.1,-378.0},{-305.9,-378.4},{-230.5,-371.2},{-184.2,-366.9},{-146.4,-362.5}}},   // 14
        {14, 2, {{-355.2,-271.1},{-364.2,-234.2},{-366.8,-223.3},{-384.2,-184.2},{-389.0,-157.7},{-395.8,-120.3}}},   // 15
        {14, 15, {{-355.2,-271.1},{-317.9,-264.0},{-279.8,-256.6},{-230.5,-246.5},{-162.4,-224.8},{-113.1,-211.7},{-55.1,-176.9},{-40.6,-170.5},{-5.8,-155.2}}},   // 16
        {16, 17, {{-146.4,-362.5},{-152.7,-400.0},{-153.7,-406.0},{-175.4,-464.0},{-179.8,-523.4},{-155.1,-565.0},{-143.8,-600.2},{-137.8,-633.6},{-113.1,-667.0}}},   // 17
        {16, 18, {{-146.4,-362.5},{-109.0,-356.0},{-95.1,-347.8},{-63.5,-325.9},{-24.6,-298.7},{10.2,-268.2},{15.2,-263.2},{42.0,-236.3}}},   // 18
        {18, 19, {{42.0,-236.3},{64.8,-266.8},{68.1,-271.1},{104.4,-329.1},{136.3,-384.2},{152.2,-446.6},{169.6,-495.9},{201.2,-519.1},{256.4,-522.6},{322.3,-524.7},{359.6,-532.1}}},   // 19
        {19, 21, {{359.6,-532.1},{395.3,-545.2},{419.1,-553.9},{448.1,-572.8},{485.8,-616.2},{514.8,-635.1},{552.4,-639.4},{597.4,-630.8},{640.9,-616.2},{681.9,-604.6},{709.5,-580.3},{719.6,-528.5},{716.3,-465.1},{696.0,-420.9},{661.6,-395.9},{634.8,-373.0},{618.0,-342.5},{597.4,-305.9},{552.4,-279.8},{514.8,-253.8},{485.8,-224.8},{433.6,-203.0},{382.8,-191.4},{359.2,-186.9},{321.9,-179.8}}},   // 20
        {19, 21, {{359.6,-532.1},{346.0,-496.7},{338.1,-438.8},{337.1,-394.8},{349.4,-357.7},{358.2,-320.7},{353.8,-283.8},{337.8,-246.5},{330.0,-216.9},{321.9,-179.8}}},   // 21
        {19, 20, {{359.6,-532.1},{363.2,-568.3},{365.4,-590.1},{366.8,-640.9}}},   // 22
        {18, 22, {{42.0,-236.3},{77.2,-221.9},{123.2,-203.0},{182.7,-158.0},{190.1,-148.0},{218.9,-123.2}}},   // 24
        {15, 24, {{-5.8,-155.2},{-16.7,-132.3},{-23.2,-118.9},{-27.8,-109.6},{-39.1,-87.0}}},   // 26
        {22, 23, {{218.9,-123.2},{207.4,-100.2},{205.9,-97.1},{193.5,-78.4},{179.8,-56.5}}},   // 27
        {24, 3, {{-39.1,-87.0},{-53.2,-57.5},{-63.0,-25.7},{-81.2,1.4}}},   // 29
        {23, 25, {{179.8,-56.5},{192.6,-24.4},{205.1,-12.9},{217.7,-1.3},{242.2,23.2}}},   // 30
        {25, 4, {{242.2,23.2},{218.1,52.6},{185.9,103.4},{156.6,127.6}}},   // 31
        {3, 26, {{-81.2,1.4},{-102.4,33.0},{-104.4,84.1},{-107.5,118.9},{-118.9,155.2}}},   // 32
        {2, 12, {{-395.8,-120.3},{-400.4,-95.7},{-404.6,-71.1},{-408.9,-46.4}}},   // 33
        {12, 27, {{-408.9,-46.4},{-379.2,-2.4},{-349.6,41.6},{-319.0,87.0}}},   // 34
        {27, 28, {{-319.0,87.0},{-355.2,98.6},{-359.6,100.0},{-403.1,113.1},{-442.2,114.5},{-504.6,140.7},{-556.8,171.1},{-606.1,179.8}}},   // 35
        {27, 26, {{-319.0,87.0},{-282.5,76.4},{-250.2,94.9},{-217.9,113.4},{-185.6,131.9},{-155.4,144.5},{-118.9,155.2}}},   // 36
        {26, 30, {{-118.9,155.2},{-84.1,170.5},{-29.8,190.1},{10.2,212.0},{41.7,242.9},{91.3,285.6},{137.8,332.1},{143.7,336.6},{174.0,359.6}}},   // 37
        {26, 29, {{-118.9,155.2},{-145.8,182.0},{-165.3,221.8},{-165.7,275.1},{-152.3,319.8},{-128.0,348.5},{-110.1,374.0},{-106.2,401.2},{-118.6,435.2},{-142.1,474.1},{-169.7,498.8},{-185.6,506.1}}},   // 38
        {30, 5, {{174.0,359.6},{190.0,388.0},{200.0,401.5},{214.0,410.0},{243.0,412.0},{263.9,374.1}}},   // 39
        {30, 6, {{174.0,359.6},{156.7,393.5},{153.7,411.8},{137.8,458.2},{135.8,495.8},{139.4,528.1},{152.4,551.8},{176.8,568.6},{211.8,583.4},{252.7,598.8},{288.6,607.9},{320.1,601.0},{350.9,581.4},{380.7,554.9},{407.1,532.3},{429.8,514.0},{446.6,479.9}}},   // 40
        {6, 31, {{446.6,479.9},{493.0,444.4},{539.4,408.9}}},   // 41
        // FOREST ROAD (drawn by the player on the map): a narrow gravel road, S-bends and a few tight corners, from the lake road south-west through the forest to the far end of the river
        {32, 33, {{173.8,-501.0},{160.0,-538.0},{140.0,-592.0},{152.0,-642.0},{112.0,-692.0},{52.0,-726.0},{-18.0,-742.0},{-88.0,-790.0},{-168.0,-800.0},{-240.0,-768.0},{-312.0,-738.0},{-392.0,-748.0},{-462.0,-708.0},{-542.0,-722.0},{-602.0,-768.0},{-682.0,-790.0},{-760.0,-768.0},{-830.0,-790.0},{-868.0,-777.0},{-905.0,-770.0}}},   // 42
        {34, 35, {{-454.9,946.9},{-418.6,925.0},{-385.3,900.0},{-320.0,880.0},{-250.3,872.0},{-185.0,880.0},{-119.7,895.0},{-45.7,900.0},{28.3,900.0},{98.0,905.0},{167.6,905.0},{237.3,900.0},{306.9,895.0},{376.6,890.0},{441.9,899.0},{507.2,868.5},{555.1,816.3},{607.3,768.4},{655.2,716.2},{698.7,655.2},{733.6,589.9},{768.4,529.0},{803.2,468.0},{838.0,407.1},{881.6,350.5},{942.5,315.6},{1003.5,276.4},{1034.0,211.1},{1042.7,141.5},{1038.3,67.5},{1007.8,2.2},{959.9,-50.1},{899.0,-89.2},{825.0,-93.6},{759.7,-58.8},{703.1,-15.2},{633.4,2.2},{572.5,-32.7},{529.0,-93.6},{497.7,-188.7},{485.8,-224.8}}},   // 43 NEW ROAD (drawn by the player on the map)
        // v270 ROAD FIX: the new road the player drew on the map (east side of the map): leaves the avenue (edge 43), runs south-west to the world edge, with 3 side roads back to the old roads
        {36, 37, {{-185.0,880.0},{-185.0,842.0},{-204.5,790.9},{-233.9,745.4},{-271.3,706.4},{-312.5,670.2},{-354.9,635.2},{-375.0,603.0}}},   // 41 (v576: smooth sweep, min radius 71 m instead of 27 m)
        {37, 38, {{-375,603},{-395,571},{-496,464},{-637,323},{-740,172},{-762,141}}},   // 45
        {38, 39, {{-762,141},{-784,110},{-919,-101},{-1036,-280},{-1057,-312}}},   // 46
        {39, 40, {{-1057,-312},{-1078,-344},{-1115,-415},{-1135,-452}}},   // 47
        {37, 29, {{-375,603},{-343,583},{-285,545},{-222.5,514.5},{-185.6,506.1}}},   // 48
        {38, 41, {{-762,141},{-731,119},{-650,105},{-580,112},{-540,124},{-504.6,140.7}}},   // 49
        {39, 11, {{-1057,-312},{-1025,-333},{-985,-318},{-933,-279.6},{-896.1,-269.7}}},   // 50
        // v575: the paved dead end D_H (node 17) is continued south-east, in a straight line (same heading as edge 17, only a 12 deg bend), and meets the gravel forest road in a right-angle T (node 48).
        //       The junction point lies on a stretch of the forest road with no puddle bowl / deep wheel rut (frBowl), so the tarmac mouth never pokes through the mud.
        {17, 48, {{-113.1,-667.0},{-90.5,-697.6},{-60.8,-724.0},{-37.7,-754.2}}},   // 48 (paved)
        // v576: second half of the highway road 6 - 7: from the X junction with the avenue (node 49) to MEND (node 7). Same line as the old edge 6 (max 0.7 m off).
        {49, 7, {{738.1,581.6},{776.0,584.9},{916.4,603.2},{988.9,635.1},{1039.6,693.1},{1061.4,742.4}}},   // 49 (paved, highway)
        // v415 DIRT ROADS (gravel, like the forest road): edge 51 = a dirt shortcut that joins two paved roads (drive a loop), edges 52 / 53 = dirt tracks that end in a dead end
        {42, 43, {{-165.7,275.1},{-203.7,275.1},{-255,296},{-305,335},{-350,368},{-405,398},{-465.6,441.2},{-496,464}}},   // 51
        {44, 45, {{-558.2,-483.9},{-564.3,-521.4},{-590,-560},{-548,-592},{-585,-622},{-640,-632},{-695,-612}}},   // 52
        {46, 47, {{640.9,-616.2},{652.7,-652.3},{630,-700},{655,-745},{710,-780},{770,-770},{800,-795}}},   // 53
    };
    static bool added = false;
    if (gRally && !added){ added = true;   // gravel S-bend loop joining the dead ends 33 and 45
        D.push_back({33, 45, {{-905,-770},{-943,-766},{-960,-725},{-925,-690},{-945,-648},{-900,-625},{-845,-665},{-795,-625},{-750,-645},{-733,-634},{-695,-612}}}); }
    return D;
}
// the winding hill road (control points, world metres): starts at the end of the connector (last node), zig-zags up the south-west face of the mountain in hairpins (Kerala style) to the summit car park
// v417: the mountain is a cone that fits inside the open bend of the ring avenue (edge NEW_EDGE): its foot stays about 15 m clear of every road, so no road is ever dug into the slope like a canyon
static const double PEAK_X = 820.0, PEAK_Z = 150.0, PEAK_H = 260.0;   // centre of the cone and its height above the valley floor
static const double SP_R0 = 185.0, SP_R1 = 32.0;                      // foot radius and summit (car park) radius of the cone
static const std::vector<Pt2>& hillPts(){ static std::vector<Pt2> H; if (!H.empty()) return H;
    // ZIG-ZAG OVER THE MOUNTAIN: long legs run across the slope, back and forth, each one a little higher than the one below, joined by tight hairpins (R 9 m) - like the Kerala road photo.
    // The legs use the south-west face of the cone (angles TH_A .. TH_B seen from the centre, 0 = +x, 90 = +z); the avenue circles the other flanks, so the zig-zag never meets it.
    const double CX = PEAK_X, CZ = PEAK_Z, D2R = PI / 180.0, TH_A = 100.0 * D2R, TH_B = 176.0 * D2R, RHO = 9.0, DS = 5.0, K0 = 0.03, RD_R0 = SP_R0 * 1.6;   // v561: bigger mountain towards the open south-west: the road now starts at the wide foot (RD_R0) and climbs in about 26 long hairpin legs   // K0 = how fast a leg climbs towards the summit (metres of radius per metre of road)
    auto at = [&](double th, double r){ return Pt2{ CX + r * std::cos(th), CZ + r * std::sin(th) }; };
    // the connector (edge 41) ends at node 31 heading north-east (0.794, -0.607): the hill road carries on in that direction, then curves onto the first leg
    H.push_back({539.4, 408.9}); H.push_back({539.4 + 0.794 * 50.0, 408.9 - 0.607 * 50.0});
    double th = 137.0 * D2R, r = RD_R0 - 8.0, dir = -1.0;                              // dir -1: towards the east end of the zig-zag, +1: towards the west end
    { const Pt2 a0 = H.back(), s = at(th, r); const double len = std::hypot(s.x - a0.x, s.z - a0.z); const int m = std::max(2, (int)std::ceil(len / 30.0));
      for (int k = 1; k < m; k++) H.push_back({a0.x + (s.x - a0.x) * k / m, a0.z + (s.z - a0.z) * k / m}); }
    for (int guard = 0; guard < 90; guard++){
        const double thEnd = dir > 0 ? TH_B : TH_A, L = std::fabs(thEnd - th) * r;
        const bool last = r - K0 * L - 2 * RHO - 8.0 <= SP_R1;                          // the last leg climbs a bit faster so that it ends exactly on the summit ring
        const double K = last ? std::max(0.0, (r - SP_R1) / std::max(L, 1.0)) : K0;
        const int n = std::max(1, (int)std::ceil(L / DS));
        for (int i = 1; i <= n; i++){ const double f = (double)i / n; H.push_back(at(th + (thEnd - th) * f, r - K * L * f)); }
        th = thEnd; r -= K * L; if (last) break;
        const Pt2 P = H.back(), Q = H[H.size() - 2]; double hx = P.x - Q.x, hz = P.z - Q.z; const double hl = std::hypot(hx, hz); hx /= hl; hz /= hl;
        double nx = -hz, nz = hx; if (nx * (CX - P.x) + nz * (CZ - P.z) < 0){ nx = -nx; nz = -nz; }          // hairpin turns towards the mountain
        const int steps = (int)std::ceil(PI * RHO / 3.0);
        for (int i = 1; i <= steps; i++){ const double a = PI * i / steps; H.push_back({ P.x + nx * RHO + (-nx * std::cos(a) + hx * std::sin(a)) * RHO, P.z + nz * RHO + (-nz * std::cos(a) + hz * std::sin(a)) * RHO }); }
        th = std::atan2(H.back().z - CZ, H.back().x - CX); r = std::hypot(H.back().x - CX, H.back().z - CZ); dir = -dir; }
    { std::vector<Pt2> U; for (const Pt2& p : H){ if (!U.empty() && std::hypot(p.x - U.back().x, p.z - U.back().z) < 2.0) continue; U.push_back(p); } H.swap(U); }
    return H; }

// a road that is added at run time leaves node MTN_NODE at this heading (degrees, 0 = +x, 90 = +z): it is the road up the mountain, so that junction already gets its kerb returns
static const int MTN_NODE = 7; static const double MTN_HEADING = 90;
// 4-lane highway (4 x 3.5 m = 14 m) on the valley road beside the river in the middle (v612: now a drift / sport road with flowing S-curves): edges 2 (node 2 - 3) and 3 (node 3 - 4)
static const double HIGHWAY_HW = 7.0;
static const double CHERRY_HW = 4.25;   // v335: the cherry avenue is a real 2-lane road, 8.5 m wide (was the 14 m highway width)
static const int START_EDGE = 3;                                    // the start line: middle of the long, dry east half of the valley road, far from every bridge
static const int EDGE_N = 50; static const int NEW_EDGE = 40;   // v575: one paved edge added (index 48) -> the dirt roads are now 49 / 50 / 51   // v416: 3 redundant centre links removed -> indices shifted by 3 (was 51 / 43 / forest 42)
// v576 HIGHWAY RING (marked in red on the map by the player): the west arm (edges 41-44: node 40 dead end -> 39 -> 38 -> 37 -> 36), the north avenue (edge NEW_EDGE) and the road back to the valley highway (edge 6: node 6 -> 7) are now 4-lane highways (14 m), like edges 0-5
static inline bool isHighwayEdge(int e){ return e <= 6 || e == 49 || e == NEW_EDGE || (e >= 41 && e <= 44); }
//   // the road the player drew in v204 (ginkgo avenue)
static const int FOREST_EDGE = 39; static const double FOREST_HW = 2.6;      // forest road: 5.2 m wide gravel, grips less than tarmac (see surfaceAt)
static inline bool isDirt(int e){ return e == FOREST_EDGE || e >= EDGE_N; }   // v415: the forest road + every edge added after the original 51 are gravel roads

struct Net {
    std::vector<Curve> roads;                              // every road of the web (open curves, junction to junction)
    std::vector<Mesh> roadM;                               // one asphalt ribbon per road (paint stops 9 m before each end = the junction mouths)
    Mesh road, verge, trk, trkV, forestM, forestW;                           // road = bridge decks only (bridge.h appends there); verge = sand shoulders of all roads; trk / trkV = hill road (filled by Terrain)
    std::unordered_map<long long, std::vector<float>> grid;  // road centre samples (x, z, halfwidth) per 24 m cell
    double riverAng = 0; int startRoad = 0; bool ready = false, hillRoad = false, meshed = false;
};
static Net gNet;
static const int RG = 24;
static inline long long cellKey(long cx, long cz){ return (long long)(cx + 100000) * 200003LL + (cz + 100000); }
static std::vector<const Curve*> all(){ std::vector<const Curve*> v; for (const Curve& c : gNet.roads) v.push_back(&c); return v; }


// ---------- PUDDLE DIPS: here and there on the country roads (never in a village, on a bridge, at a junction or at the start line) the tarmac sinks a few cm over 30 - 60 m, so rain water would stand in it ----------
//  * the road mesh really dips (addEdge below) and the car follows it (surfaceAt -> rideY)
//  * the road shader fills the dip with water (same bell + wobble as zoneWater() here: road_shaders.h), the tyres throw spray out of it (tyre_fx.h)
struct Zone { int edge = 0; double s0 = 0, s1 = 0; float seed = 0, depth = 0; double cx = 0, cz = 0, rad = 0; std::vector<float> pts; };   // pts = x, z, tangent x, tangent z, s (every 2 m)
static std::vector<Zone> gZones;
static std::vector<std::vector<int>> gEdgeZ;            // zone indices of every road (<= MAXZ)
static const int MAXZ = 16;                       // (the road shader keeps the same number in uPz[])
static inline double zBell(double s, double s0, double s1){ if (s <= s0 || s >= s1) return 0.0; return 0.5 - 0.5 * std::cos(2.0 * PI * (s - s0) / (s1 - s0)); }
static inline double zStep(double a, double b, double x){ double t = std::min(std::max((x - a) / (b - a), 0.0), 1.0); return t * t * (3 - 2 * t); }
// standing water (wat) and damp tarmac around it (damp), 0..1, at metres `along` the road and `u` metres from its centre line. MUST match the GLSL in road_shaders.h
static void zoneWater(const Zone& z, double along, double u, double hw, double& wat, double& damp){
    const double b = zBell(along, z.s0, z.s1); wat = damp = 0; if (b <= 0) return;
    const double wob = std::sin(0.55 * along + 6.1 * z.seed + 2.3 * u) * std::sin(0.31 * along - 3.7 * z.seed + 1.7 * u);
    const double q = b * (1.0 - 0.30 * std::fabs(u) / hw) + 0.09 * wob;
    wat = zStep(0.16, 0.26, q); damp = zStep(0.02, 0.20, q);
}
static inline double hash01(uint32_t a, uint32_t b, uint32_t c = 0){
    uint32_t h = a * 374761393u + b * 668265263u + c * 2246822519u + 0x9E3779B9u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h & 0xFFFFFFu) / 16777216.0;
}
static double dipDepth(int edge, double s){              // how deep the tarmac sinks at metres `s` along road `edge`
    if (edge < 0 || edge >= (int)gEdgeZ.size()) return 0.0;
    double d = 0; for (int zi : gEdgeZ[edge]){ const Zone& z = gZones[zi]; d = std::max(d, z.depth * zBell(s, z.s0, z.s1)); } return d;
}

struct PudInfo { double water = 0, dip = 0; };            // water 0..1 under this point, dip = metres the tarmac sinks here
static PudInfo puddleAt(double x, double z){
    PudInfo r; if (gZones.empty()) return r;
    for (const Zone& zn : gZones){
        const double ddx = x - zn.cx, ddz = z - zn.cz; if (ddx * ddx + ddz * ddz > zn.rad * zn.rad) continue;
        double best = 1e18; size_t bi = 0;
        for (size_t k = 0; k < zn.pts.size(); k += 5){ const double dx = x - zn.pts[k], dz = z - zn.pts[k+1], d2 = dx * dx + dz * dz; if (d2 < best){ best = d2; bi = k; } }
        if (best > 7.5 * 7.5) continue;
        const double tx = zn.pts[bi+2], tz = zn.pts[bi+3], dx = x - zn.pts[bi], dz = z - zn.pts[bi+1];
        const double along = zn.pts[bi+4] + dx * tx + dz * tz, u = dx * (-tz) + dz * tx;           // u: + = the buildStrip +normal side
        if (std::fabs(u) > 4.75 + 0.4) continue;
        double w, dm; zoneWater(zn, along, u, 4.75, w, dm); r.water = std::max(r.water, w); r.dip = std::max(r.dip, zn.depth * zBell(along, zn.s0, zn.s1));
    }
    return r;
}

// one road: a centripetal Catmull-Rom curve through the listed points (three.js CatmullRomCurve3, like the HTML game)
static Curve makeEdge(const std::vector<Pt2>& P, double hw = 7.0 / 2){
    Curve c; c.closed = false; c.open = true; c.hw = hw;                                        // default: two real 3.5 m lanes
    for (const Pt2& q : P) c.pts.push_back({q.x, ROAD_SURF, q.z});
    c.build(); return c;
}
// Junction kerb return: the road widens towards its end along a circular arc of radius FLARE. Extra half width at arc length d from the start of the road,
// on one side only (side = +1 / -1 = the sign of the profile offset): a corner that does not exist (the far side of a T) gets no fillet.
static const double FLARE = 6.0;
static const double TP_W = 3.5, TP_HOLD = 14.0, TP_L = 110.0;   // v576 approach widening of a highway at a side road: extra width, full-width length, taper length
static double connExtra(const Curve& c, double d, int side){
    auto f = [](double dd, double rh, double FL){
        if (rh <= 0) return 0.0; const double x = rh + FL - dd;            // distance from the arc's centre, along the road
        if (x >= FL) return FL; if (x <= 0) return 0.0;
        return FL - std::sqrt(FL * FL - x * x);
    };
    const int bit = side > 0 ? 1 : 2; double e = 0;
    auto bulb = [&](double dd, double R){        // dead end turnaround: circle of radius R centred 0.78 R from the end of the road; extra half width over the road
        if (R <= 0) return 0.0; const double cc = 0.78 * R, k = dd - cc; if (std::fabs(k) >= R) return 0.0; return std::max(0.0, std::sqrt(R * R - k * k) - c.hw);
    };
    e = std::max(bulb(d, c.bulbA), bulb(c.length() - d, c.bulbB));
    const double tpL = std::min(TP_L, std::max(30.0, 0.5 * c.length() - 7.0 - TP_HOLD - 5.0));   // short roads: shorter taper, so the two ends never run into each other
    auto taper = [tpL](double dd, double rh){        // v576: +3.5 m of asphalt on the side of the side road: full width up to 14 m beyond the mouth, then a smooth taper over up to 110 m
        const double hold = rh + TP_HOLD; if (dd <= hold) return TP_W; if (dd >= hold + tpL) return 0.0;
        const double t = (dd - hold) / tpL; return TP_W * (1.0 - t * t * (3.0 - 2.0 * t));
    };
    if (c.tA & bit) e = std::max(e, taper(d, c.rA));
    if (c.tB & bit) e = std::max(e, taper(c.length() - d, c.rB));
    if (c.fA & bit) e = std::max(e, f(d, c.rA, c.flA));
    if (c.fB & bit) e = std::max(e, f(c.length() - d, c.rB, c.flB));
    return e;
}
static double connWiden(const Curve& c, double t, int side){ return connExtra(c, t * c.length(), side); }
// samples along the road (curve parameter t0..t1): 1.5 m, but every 0.3 m inside the fillets where the edge sweeps out quickly
// v23 (lite): where the road is straight and not inside a puddle dip, the samples are 3 / 6 m apart instead of 1.5 m (the surface is flat there, so nothing is lost); curves, kerb returns and dips keep the fine spacing
static bool dipNear(int ei, double a, double b){
    if (ei < 0 || ei >= (int)gEdgeZ.size()) return false;
    for (int zi : gEdgeZ[ei]){ const Zone& z = gZones[zi]; if (b >= z.s0 - 1.5 && a <= z.s1 + 1.5) return true; } return false;
}
static double coarseStep(const Curve& c, int ei, double s, double len){
    for (double st : {12.0, 6.0, 3.0}){
        if (s + st >= len - 1.0) continue;
        if (st > 4.0 && dipNear(ei, s, s + st)) continue;       // inside a puddle dip (24 - 60 m long smooth bowl) 3 m samples are plenty; 6 m only on flat road
        const V3 ta = c.getTangentAt(s / len), tb = c.getTangentAt((s + st) / len), tm = c.getTangentAt((s + st * 0.5) / len);
        const double a1 = std::fabs(std::atan2(ta.x*tb.z - ta.z*tb.x, ta.x*tb.x + ta.z*tb.z)), a2 = std::fabs(std::atan2(ta.x*tm.z - ta.z*tm.x, ta.x*tm.x + ta.z*tm.z));
        if (a1 * st < 0.32 && a2 * st * 2.0 < 0.32) return st;
    }
    return 1.5;
}
static std::vector<double> connT(const Curve& c, double t0, double t1, int ei = -1000){
    const double len = c.length(); std::vector<double> ts; double s = t0 * len; const double e = t1 * len;
    while (s < e - 1e-6){ ts.push_back(s / len); const bool fine = s < c.rA + c.flA + 1.0 || s > len - c.rB - c.flB - 1.0 || (c.bulbA > 0 && s < 2.2 * c.bulbA) || (c.bulbB > 0 && s > len - 2.2 * c.bulbB); const bool tp = (c.tA && s < c.rA + TP_HOLD + TP_L + 1.0) || (c.tB && s > len - c.rB - TP_HOLD - TP_L - 1.0); s += fine ? (ei > -1000 ? 1.2 : 0.3) : (tp ? (ei > -1000 ? 1.2 : 0.75) : (ei > -1000 ? coarseStep(c, ei, s, len) : 1.5)); }
    ts.push_back(t1); return ts;
}

// ribbon + sand verges of one road. No road / sand across a river: the bridge deck is the roadway there (same sampling as the old ring roads).
// remembers the tilted stretches (about every 1.5 m) for the car: same maths as in buildStrip
static void bankRegister(const Curve& c, double a, double b){
    const double len = c.length(); const int n = std::max(1, (int)std::ceil((b - a) * len / 1.5));
    for (int i = 0; i <= n; i++){
        const double t = std::min(a + (b - a) * i / n, 0.99999), d = 1.5 / len; const V3 ta = c.getTangentAt(std::max(t - d, 0.0)), tb = c.getTangentAt(std::min(t + d, 0.99999)), tg = c.getTangentAt(t);
        const double skap = std::atan2(ta.x*tb.z - ta.z*tb.x, ta.x*tb.x + ta.z*tb.z) / 3.0, s = bankSlopeOf(skap) * bankFadeOf(std::min(t - a, b - t) * len); if (s <= 0.0005) continue;
        const double nl = std::hypot(tg.x, tg.z); if (nl < 1e-9) continue; const V3 p = c.getPointAt(t);
        auto& l = gBankG[cellKey((long)std::floor(p.x / RG), (long)std::floor(p.z / RG))];
        l.push_back((float)p.x); l.push_back((float)p.z); l.push_back((float)(tg.x / nl)); l.push_back((float)(tg.z / nl)); l.push_back((float)s); l.push_back(skap > 0 ? 1.f : -1.f); l.push_back((float)c.hw);
    }
}
static void addEdge(Mesh& road, Mesh& vergeM, const Curve& c, int ei = -1){
    const double len = c.length(), hw = c.hw, T1 = 0.99999;
    const int SS = (int)std::ceil(len / 1.2); std::vector<char> inRv(SS + 1);
    for (int i = 0; i <= SS; i++){ const V3 q = c.getPointAt(std::min((double)i / SS, T1)); inRv[i] = std::fabs(River::riverSd(q.x, q.z)) < River::RIVER_WALL + 5; }
    struct Run { double a, b; }; std::vector<Run> runs;
    for (int i = 0; i <= SS; ){ if (inRv[i]){ i++; continue; } int j = i; while (j <= SS && !inRv[j]) j++; runs.push_back({(double)i / SS, j > SS ? T1 : std::min((double)j / SS, T1)}); i = j; }
    static const double SP[3][2] = {{-1.5, 0.075}, {0, 0.08}, {8, 0.045}};   // v23 lite: the 3.5 m point lay on the straight line anyway
    const double endT = std::min(0.35, c.hw * 1.5 / len);                                      // verges stop short of the junctions
    for (const Run& r : runs){
        if ((r.b - r.a) * len < 2.0) continue;
        const std::function<double(double, int)> dipR = [ei](double s, int){ return dipDepth(ei, s); };      // the asphalt sinks as a whole
        const double bankRun[2] = {r.a, r.b}; bankRegister(c, r.a, r.b);
        buildStrip(road, c, connT(c, r.a, r.b, ei), {{hw, ROAD_SURF, hw}, {-hw, ROAD_SURF, -hw}}, std::max(1, (int)jsRound((r.b - r.a) * len / 8)), r.a, r.b, false, hw, connWiden, &dipR, bankRun);
        const double s0 = std::max(r.a, endT), s1 = std::min(r.b, 1 - endT); if ((s1 - s0) * len < 2.0) continue;
        for (int sd : {1, -1}){
            const double eK = (ei == NEW_EDGE) ? 3.4 : 1.0;   // cherry avenue: the grey gravel shoulder is squeezed to nothing, lush grass starts right at the kerb
            std::vector<Prof> sh; for (auto& q : SP) sh.push_back({sd * (hw + q[0]), q[1], eK * (q[0] + 1.5) / (8 + 1.5)});
            if (sd > 0) std::reverse(sh.begin(), sh.end());
            static const double VW[3] = {1.0, 1.0, 0.0};                                    // the shoulder slopes down towards the dip and is level again 8 m out
            const std::function<double(double, int)> dipV = [ei, sd](double s, int j){ return dipDepth(ei, s) * VW[sd > 0 ? 2 - j : j]; };
            auto onOther = [&](double t){                     // would this shoulder lie on another road's tarmac?
                const V3 p = c.getPointAt(t), g = c.getTangentAt(t); const double gl = std::hypot(g.x, g.z); if (gl < 1e-9) return false;
                for (double out : {0.3, 2.0, 3.5}){
                    const double lat = sd * (hw + connExtra(c, t * len, sd) + out), x = p.x - g.z / gl * lat, z = p.z + g.x / gl * lat;
                    static std::unordered_map<long long, std::vector<std::pair<const Curve*, V3>>> H;   // centre samples of every road, hashed once
                    if (H.empty()) for (const Curve& o : gNet.roads){ const int n = (int)std::ceil(o.length() / 1.5);
                        for (int k = 0; k <= n; k++){ const V3 q = o.getPointAt(std::min((double)k / n, 0.99999)); H[cellKey((long)std::floor(q.x / RG), (long)std::floor(q.z / RG))].push_back({&o, q}); } }
                    const long cx = (long)std::floor(x / RG), cz = (long)std::floor(z / RG);
                    for (long ix = cx - 1; ix <= cx + 1; ix++) for (long iz = cz - 1; iz <= cz + 1; iz++){ const auto it = H.find(cellKey(ix, iz)); if (it == H.end()) continue;
                        for (const auto& e : it->second) if (e.first != &c && std::hypot(e.second.x - x, e.second.z - z) < e.first->hw + 0.2) return true; } }
                return false; };
            const int M = std::max(1, (int)std::ceil((s1 - s0) * len / 1.0)); int from = -1;
            for (int i = 0; i <= M + 1; i++){
                const bool ok = i <= M && !onOther(std::min(s0 + (s1 - s0) * i / M, T1));
                if (ok){ if (from < 0) from = i; continue; }
                if (from >= 0){ const double a = s0 + (s1 - s0) * from / M, b = s0 + (s1 - s0) * (i - 1) / M;
                    if ((b - a) * len >= 1.0) buildStrip(vergeM, c, connT(c, a, b, ei), sh, std::max(1, (int)jsRound((b - a) * len / 2.5)), a, b, false, -1, connWiden, &dipV, bankRun);
                    from = -1; } }
        }
    }
}


static void startPose(double& x, double& z, double& heading);
// puddle dips: deterministic (same valley every launch). veto(x, z) = true where there must be no dip (villages, cabins, summit ...)
static void planPuddles(const std::function<bool(double, double)>& veto){
    Net& n = gNet; gZones.clear(); gEdgeZ.assign(n.roads.size(), std::vector<int>());
    double sx = 0, sz = 0, sh = 0; startPose(sx, sz, sh);
    const double SLOT = 85.0;                         // a puddle slot every 85 m (was 150 m): water stands in many low spots
    for (size_t e = 0; e < n.roads.size(); e++){
        const Curve& c = n.roads[e]; const double len = c.length(); if (len < 110 || isDirt((int)e)) continue;   // (no tarmac puddles on the gravel road)
        for (int k = 0; 36.0 + k * SLOT + 60.0 < len - 36.0 && (int)gEdgeZ[e].size() < MAXZ; k++){
            if (hash01((uint32_t)e * 131u + 7u, (uint32_t)k, 1u) > 0.96) continue;                  // ~ 24 slots in 25 get a puddle (before the vetoes)
            const double Lz = 24.0 + 28.0 * hash01((uint32_t)e * 131u + 7u, (uint32_t)k, 2u);       // 28 - 60 m
            const double s0 = 36.0 + k * SLOT + hash01((uint32_t)e * 131u + 7u, (uint32_t)k, 3u) * std::max(1.0, SLOT - Lz - 20.0), s1 = s0 + Lz;
            if (s0 < 36.0 || s1 > len - 36.0) continue;
            bool ok = true;                                                                          // no bridge / river, no village, not at the start line
            for (double s = s0 - 12; s <= s1 + 12 && ok; s += 4.0){
                const V3 p = c.getPointAt(std::min(std::max(s / len, 0.0), 0.99999));
                if (std::fabs(River::riverSd(p.x, p.z)) < River::RIVER_WALL + 18.0) ok = false;
                else if (std::hypot(p.x - sx, p.z - sz) < 90.0) ok = false;
                else if (veto && veto(p.x, p.z)) ok = false;
            }
            if (!ok) continue;
            const V3 ta = c.getTangentAt(s0 / len), tb = c.getTangentAt(s1 / len);
            if (ta.x * tb.x + ta.z * tb.z < std::cos(0.7)) continue;                                // fairly straight stretches only
            Zone z; z.edge = (int)e; z.s0 = s0; z.s1 = s1; z.seed = (float)hash01((uint32_t)e + 11u, (uint32_t)k, 4u); z.depth = (float)(0.050 + 0.025 * hash01((uint32_t)e + 11u, (uint32_t)k, 5u));
            double mx = 0, mz = 0; int cnt = 0;
            for (double s = s0; s <= s1 + 1e-6; s += 2.0){
                const double u = std::min(s / len, 0.99999); const V3 p = c.getPointAt(u), t = c.getTangentAt(u); const double tl = std::hypot(t.x, t.z); if (tl < 1e-9) continue;
                z.pts.push_back((float)p.x); z.pts.push_back((float)p.z); z.pts.push_back((float)(t.x / tl)); z.pts.push_back((float)(t.z / tl)); z.pts.push_back((float)s); mx += p.x; mz += p.z; cnt++;
            }
            if (cnt < 4) continue;
            z.cx = mx / cnt; z.cz = mz / cnt; z.rad = Lz * 0.5 + 12.0;
            gEdgeZ[e].push_back((int)gZones.size()); gZones.push_back(z);
        }
    }
}
// build every road mesh (asphalt ribbons + shoulders). Call once, after Road::init() + the village plans, before Bridge::init() / RoadGL::init()
// FOREST ROAD surface: gravel carriageway + dusty earth shoulders that fade into the meadow, drawn with the verge shader (u 0..0.26 = gravel, then bare earth, then grass). No road across a river.
// ---- forest road: REAL wheel ruts, mud berms and puddle bowls (geometry, not only paint) ----
//  Every vertex of the carriageway is lowered / raised by frGround(): two wheel trenches (+-FR_RUT_O from the centre line, depth wanders along the road),
//  a pushed-up mud berm outside each trench, a crowned middle, and here and there a deeper bowl in a trench where a puddle stands.
//  The puddle water is its own flat mesh (forestW) at FR_WATER_Y; its uv.x = water depth above the mud (m), so the shader draws the exact shore line.
static const double FR_RUT_O = 1.43, FR_WATER_Y = ROAD_SURF - 0.012;
static inline double frNoise(double s, int k){
    const double i = std::floor(s), f = s - i, u = f * f * (3 - 2 * f);
    return hash01((uint32_t)((long long)i + 100000), (uint32_t)k, 11u) * (1 - u) + hash01((uint32_t)((long long)i + 100001), (uint32_t)k, 11u) * u;
}
static double frBowl(double s, int side){                       // extra depth (m) of a puddle bowl in this wheel track at metre s
    const double SL = 31.0; const long k0 = (long)std::floor(s / SL); double best = 0;
    for (long k = k0 - 1; k <= k0 + 1; k++){
        const uint32_t kk = (uint32_t)(k + 1000); if (hash01(kk, (uint32_t)side, 21u) < 0.40) continue;                      // ~60 % of the 31 m slots hold a puddle per track
        const double c = (k + 0.2 + 0.6 * hash01(kk, (uint32_t)side, 22u)) * SL, half = 2.0 + 4.5 * hash01(kk, (uint32_t)side, 23u), t = (s - c) / half;
        if (std::fabs(t) >= 1) continue;
        best = std::max(best, (0.5 + 0.5 * std::cos(PI * t)) * (0.044 + 0.030 * hash01(kk, (uint32_t)side, 24u)));
    }
    return best;
}
static inline double frRut(double s, int side){ return 0.014 + 0.020 * (0.55 * frNoise(s / 12.0, 3 + side) + 0.45 * frNoise(s / 3.4, 7 + side)) + frBowl(s, side); }
static inline double frBase(double a){ const double t = std::min(std::max(a, 0.0), 1.0); return ROAD_SURF + 0.045 - 0.025 * t * t * (3 - 2 * t); }   // a = |offset| / half width: crowned, falling to the edge
static double frGround(double s, double o, double hw){          // height of the mud surface at metre s along the road, offset o from the centre line
    const double a = std::fabs(o), D = frRut(s, o < 0 ? 1 : 0), q1 = (a - FR_RUT_O) / 0.36, q2 = (a - 2.05) / 0.30;
    return frBase(a / hw) - D * std::exp(-q1 * q1) + D * 0.34 * std::exp(-q2 * q2);
}
static void addForest(Mesh& m, Mesh& water, const Curve& c){
    const double len = c.length(), hw = c.hw, T1 = 0.99999; const int SS = (int)std::ceil(len / 1.2); std::vector<char> inRv(SS + 1);
    for (int i = 0; i <= SS; i++){ const V3 q = c.getPointAt(std::min((double)i / SS, T1)); inRv[i] = std::fabs(River::riverSd(q.x, q.z)) < River::RIVER_WALL + 5; }
    static const double OFF[] = {0, 0.5, 1.25, 1.43, 1.61, 1.78, 1.95, 2.35};   // v23 lite: 0.95 / 1.1 / 2.1 dropped (smooth crown + berm tail)                   // + the road edge hw; mirrored to the other side
    std::vector<double> offs; offs.push_back(hw); for (int i = (int)(sizeof(OFF) / sizeof(OFF[0])) - 1; i >= 1; i--) offs.push_back(OFF[i]);
    offs.push_back(0); for (int i = 1; i < (int)(sizeof(OFF) / sizeof(OFF[0])); i++) offs.push_back(-OFF[i]); offs.push_back(-hw);
    std::vector<Prof> prof; for (double o : offs) prof.push_back({o, frBase(std::fabs(o) / hw), 0.1 * std::fabs(o) / hw});
    const std::function<double(double, int)> dip = [&](double s, int j){ return frBase(std::fabs(offs[j]) / hw) - frGround(s, offs[j], hw); };   // sink (+) / raise (-) of this vertex
    {   // v497: kerb returns where this gravel road meets a paved road (corners of the T)
        for (int end = 0; end < 2; end++) for (int sd : {1, -1}){
            if (!((end ? c.fB : c.fA) & (sd > 0 ? 1 : 2))) continue;
            const double R = end ? c.rB : c.rA, reach = R + FLARE + 0.5; if (reach * 2 > len) continue;
            const uint32_t base = (uint32_t)(m.v.size() / VSTRIDE); const int NS = 24;
            for (int q = 0; q <= NS; q++){
                const double d = reach * q / NS, sAlong = end ? len - d : d, t = std::min(sAlong / len, T1);
                const V3 p = c.getPointAt(t), tn = c.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
                const double ux = -tn.z / nl, uz = tn.x / nl, ex = connExtra(c, d, sd);
                const double os[2] = {sd * (hw - 0.05), sd * (hw + ex + 0.05)};
                for (int k = 0; k < 2; k++){
                    const float row[VSTRIDE] = {(float)(p.x + ux * os[k]), (float)(frBase(1.0) + 0.002), (float)(p.z + uz * os[k]), (float)(0.1 * std::fabs(os[k]) / hw), (float)(sAlong / 5.0), 0.f, 1.f, 0.f, (float)sAlong, 0.f};
                    m.v.insert(m.v.end(), row, row + VSTRIDE);
                }
            }
            for (int q = 0; q < NS; q++){ const uint32_t A = base + q * 2, B = A + 2; const bool fl = (end == 0) == (sd > 0);
                const uint32_t t6[6] = {A, fl ? B : A + 1, fl ? A + 1 : B, A + 1, fl ? B : B + 1, fl ? B + 1 : B}; m.idx.insert(m.idx.end(), t6, t6 + 6); }
        }
    }
    for (int i = 0; i <= SS; ){ if (inRv[i]){ i++; continue; } int j = i; while (j <= SS && !inRv[j]) j++;
        const double a = (double)i / SS, b = j > SS ? T1 : std::min((double)j / SS, T1); i = j; if ((b - a) * len < 2.0) continue;
        std::vector<double> ts; for (double s = a * len; s < b * len - 1e-6; s += 3.0) ts.push_back(s / len); ts.push_back(b);   // v23 lite: 2 m (was 1 m)
        const int rep = std::max(1, (int)jsRound((b - a) * len / 5));
        buildStrip(m, c, ts, prof, rep, a, b, false, -1, nullptr, &dip);
        static const double SP[4][2] = {{-0.4, 0.07}, {0, 0.065}, {3.0, 0.055}, {7.0, 0.04}};
        for (int sd : {1, -1}){ std::vector<Prof> sh; for (auto& q : SP) sh.push_back({sd * (hw + q[0]), q[1], 0.12 + 0.88 * (q[0] + 0.4) / 7.4}); if (sd > 0) std::reverse(sh.begin(), sh.end());
            const std::vector<double> ts2(ts.begin(), ts.end()); std::vector<double> tc; for (size_t k = 0; k < ts2.size(); k += 2) tc.push_back(ts2[k]); if (tc.back() != ts2.back()) tc.push_back(ts2.back());
            buildStrip(m, c, tc, sh, std::max(1, (int)jsRound((b - a) * len / 2.5)), a, b, false); }
        // puddle water: a flat ribbon over each wheel track wherever the mud surface lies below FR_WATER_Y (the shader draws the shore line from uv.x = depth)
        for (int sd : {1, -1}){
            const double s0 = a * len, s1 = b * len, STEP = 1.5; const int NS = (int)std::floor((s1 - s0) / STEP);
            static const double CO[] = {-0.8, -0.55, -0.3, 0, 0.3, 0.55, 0.8}; const int NC = 7;
            auto depthAt = [&](double s, int k){ return FR_WATER_Y - frGround(s, sd * (FR_RUT_O + CO[k]), hw); };
            for (int n = 0; n < NS; ){
                auto wet = [&](int q){ for (int k = 0; k < NC; k++) if (depthAt(s0 + q * STEP, k) > 0.0) return true; return false; };
                if (!wet(n)){ n++; continue; } int e = n; while (e < NS && wet(e)) e++;
                const int q0 = std::max(0, n - 1), q1 = std::min(NS, e + 1); const uint32_t base = (uint32_t)(water.v.size() / VSTRIDE);
                for (int q = q0; q <= q1; q++){ const double s = s0 + q * STEP, t = std::min(s / len, T1); const V3 p = c.getPointAt(t), tn = c.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
                    const double ux = -tn.z / nl, uz = tn.x / nl;
                    for (int k = 0; k < NC; k++){ const double o = sd * (FR_RUT_O + CO[k]);
                        const float row[VSTRIDE] = {(float)(p.x + ux * o), (float)FR_WATER_Y, (float)(p.z + uz * o), (float)depthAt(s, k), (float)(s * 0.3), 0.f, 1.f, 0.f, (float)s, 0.f};
                        water.v.insert(water.v.end(), row, row + VSTRIDE); } }
                for (int q = 0; q < q1 - q0; q++) for (int k = 0; k < NC - 1; k++){ const uint32_t A = base + q * NC + k, B = A + NC; const uint32_t t6[6] = {A, B, A + 1, A + 1, B, B + 1}; water.idx.insert(water.idx.end(), t6, t6 + 6); }
                n = e + 1;
            }
        }
    }
}

static void finish(const std::function<bool(double, double)>& veto = nullptr){
    Net& n = gNet; if (!n.ready || n.meshed) return;
    planPuddles(veto);
    n.roadM.assign(n.roads.size(), Mesh()); n.verge = Mesh(); n.forestM = Mesh(); n.forestW = Mesh();
    for (size_t e = 0; e < n.roads.size(); e++){ if (isDirt((int)e)){ addForest(n.forestM, n.forestW, n.roads[e]); continue; } addEdge(n.roadM[e], n.verge, n.roads[e], (int)e); }
    n.meshed = true;
}

// unit direction of a road as it leaves a junction (outward from the junction)
static void armDir(const Curve& c, bool atStart, double& dx, double& dz){
    const size_t n = c.pts.size(); const V3 &a = atStart ? c.pts[0] : c.pts[n-1], &b = atStart ? c.pts[1] : c.pts[n-2];
    dx = b.x - a.x; dz = b.z - a.z; const double l = std::hypot(dx, dz); dx /= l; dz /= l;
}
// which corners of every junction get a kerb return: a road gets a fillet on a side if the next road on that side leaves it at less than 140 deg (a straight-through road gets none on the far side of a T)
static void setFillets(Net& n){
    struct Arm { double ang; int edge; bool start; };
    std::vector<std::vector<Arm>> arms(NODE_N);
    for (size_t e = 0; e < n.roads.size() && e < edgeDefs().size(); e++){
        double dx, dz;
        armDir(n.roads[e], true, dx, dz);  arms[edgeDefs()[e].a].push_back({std::atan2(dz, dx), (int)e, true});
        armDir(n.roads[e], false, dx, dz); arms[edgeDefs()[e].b].push_back({std::atan2(dz, dx), (int)e, false});
    }
    // v497 JUNCTION FIX: a side road that ends in the MIDDLE of another road (T on a road that has no node there: nodes 35, 36, 41 ...) had no kerb returns.
    // Count every road that passes straight through a node as two extra arms (edge = -1), so the side road gets its corners.
    for (int nd = 0; nd < NODE_N; nd++){
        std::vector<char> own(n.roads.size(), 0); for (const Arm& a : arms[nd]) own[a.edge] = 1;
        for (size_t e = 0; e < n.roads.size(); e++){ if (own[e]) continue;
            const Curve& c = n.roads[e]; const int cnt = std::max(8, (int)std::ceil(c.length() / 1.0)); double bd = 1e18, bt = 0;
            for (int k = 0; k <= cnt; k++){ const double t = std::min((double)k / cnt, 0.99999); const V3 q = c.getPointAt(t); const double d = std::hypot(q.x - NODES[nd][0], q.z - NODES[nd][1]); if (d < bd){ bd = d; bt = t; } }
            if (bd > 2.5) continue;
            const V3 tg = c.getTangentAt(bt); const double a0 = std::atan2(tg.z, tg.x);
            arms[nd].push_back({a0, -1, true}); arms[nd].push_back({a0 + PI, -1, true});
        }
    }
         // the road up the mountain is added later but its corners are planned now
    const double LIM = 140 * PI / 180, P2 = 2 * PI;
    for (int nd = 0; nd < NODE_N; nd++) for (const Arm& a : arms[nd]){
        if (a.edge < 0) continue;
        double gInc = 1e9, gDec = 1e9;                                                           // angular gap to the nearest other road, counter-clockwise / clockwise
        for (const Arm& o : arms[nd]){ if (&o == &a) continue;
            double g = std::fmod(o.ang - a.ang, P2); if (g < 0) g += P2; if (g < 1e-6) g = P2;
            gInc = std::min(gInc, g); gDec = std::min(gDec, P2 - g); }
        const int inc = gInc < LIM ? 1 : 0, dec = gDec < LIM ? 1 : 0;
        if (arms[nd].size() < 3){ continue; }                                                    // a joint of two roads (bend), not a junction: no kerb returns
        Curve& c = n.roads[a.edge];                                                              // start of the road: +normal = counter-clockwise side; end of the road: the other way round
        if (a.start) c.fA = inc | (dec << 1); else c.fB = dec | (inc << 1);
        double wj = 0;                                                                           // widest OTHER road at this node: the kerb return must start at ITS edge
        for (const Arm& o : arms[nd]){ if (o.edge == a.edge) continue;
            if (o.edge >= 0) wj = std::max(wj, n.roads[o.edge].hw); }
        for (size_t e = 0; e < n.roads.size(); e++){ if ((int)e == a.edge) continue; const Curve& q = n.roads[e];
            const int cnt = std::max(8, (int)std::ceil(q.length() / 2.0));
            for (int k = 0; k <= cnt; k++){ const V3 p = q.getPointAt(std::min((double)k / cnt, 0.99999)); if (std::hypot(p.x - NODES[nd][0], p.z - NODES[nd][1]) < 2.5){ wj = std::max(wj, q.hw); break; } } }
        if (wj > 0){ if (a.start) c.rA = wj; else c.rB = wj; }
        if (c.hw >= 6.0){   // v576: a highway road end with a narrower side road at this node: widen the highway on the side road's side (turn-lane taper)
            int tb = 0; for (const Arm& o : arms[nd]){ if (o.edge < 0 || o.edge == a.edge || n.roads[o.edge].hw >= 6.0) continue;
                double g = std::fmod(o.ang - a.ang, P2); if (g < 0) g += P2; const bool incSide = g < PI; tb |= a.start ? (incSide ? 1 : 2) : (incSide ? 2 : 1); }
            if (a.start) c.tA = tb; else c.tB = tb; }
        if (wj >= 6.0 && c.hw < 6.0){ if (a.start) c.flA = 12.0; else c.flB = 12.0; }       // v576: a side road that joins a 14 m highway gets a wide 12 m kerb return (cars turn in without slowing to a crawl)
    }
}
static std::unordered_map<long long, std::vector<float>> gForestS;   // forest road samples x, z, metres along, tangent x, tangent z (wheel ruts under the tyres)
static std::unordered_map<long long, std::vector<float>> gForest;   // centre-line samples of the forest road only (gravel grip)
static void addToGrid(const Curve& cv){
    const int cnt = (int)std::ceil(cv.length() / 2);
    for (int i = 0; i <= cnt; i++){
        const double u = std::min((double)i / cnt, 0.99999); V3 p = cv.getPointAt(u);
        auto& l = gNet.grid[cellKey((long)std::floor(p.x / RG), (long)std::floor(p.z / RG))];
        l.push_back((float)p.x); l.push_back((float)p.z);
        l.push_back((float)(cv.hw + std::max(connExtra(cv, u * cv.length(), 1), connExtra(cv, u * cv.length(), -1))));   // flared junction mouths count as road
    }
}

static void init(){
    Net& n = gNet; if (n.ready) return;
    River::init();
    n.riverAng = pickRiverAngle();
    const std::vector<EdgeDef>& defs = edgeDefs();
    n.roads.reserve(defs.size() + 4);
    for (size_t e = 0; e < defs.size(); e++){
        Curve c = makeEdge(defs[e].pts, isHighwayEdge((int)e) ? HIGHWAY_HW : isDirt((int)e) ? 7.0 / 2 : 9.5 / 2); c.rA = c.rB = isDirt((int)e) ? 3.5 : c.hw;                                    // kerb returns are as wide as the road they join
        n.roads.push_back(c);
    }
    n.startRoad = START_EDGE;
    setFillets(n);
    n.roads[41].flA = 12.0;   // v576: the west highway leaves the avenue (node 36) with a wide 12 m kerb return, not the 6 m of a side road
    {   // dead ends of the paved roads get a round turnaround bulb (the gravel forest road and the hill road are left alone)
        std::vector<int> deg(NODE_N, 0); for (const EdgeDef& d : defs){ deg[d.a]++; deg[d.b]++; }
        for (size_t e = 0; e < defs.size(); e++){ if (isDirt((int)e)) continue;
            if (deg[defs[e].a] == 1 && defs[e].a != MTN_NODE && defs[e].a != 36 && defs[e].a != 41) n.roads[e].bulbA = std::max(9.0, n.roads[e].hw + 5.5);
            if (deg[defs[e].b] == 1 && defs[e].b != MTN_NODE && defs[e].b != 35 && defs[e].b != 36 && defs[e].b != 41 && defs[e].b != 48) n.roads[e].bulbB = std::max(9.0, n.roads[e].hw + 5.5); }
    }
    n.roadM.resize(n.roads.size());                                                             // the asphalt / verge meshes are built by finish() (after the villages are planned: no puddle dips in a village)
    for (const Curve& cv : n.roads) addToGrid(cv);
    for (size_t fe = 0; fe < n.roads.size(); fe++){ if (!isDirt((int)fe)) continue; const Curve& fc = n.roads[fe]; const int cnt = (int)std::ceil(fc.length() / 2); for (int i = 0; i <= cnt; i++){ const V3 p = fc.getPointAt(std::min((double)i / cnt, 0.99999)); auto& l = gForest[cellKey((long)std::floor(p.x / RG), (long)std::floor(p.z / RG))]; l.push_back((float)p.x); l.push_back((float)p.z);
        const double sA = std::min((double)i / cnt, 0.99999); const V3 tg = fc.getTangentAt(sA); double tl = std::hypot(tg.x, tg.z); if (tl == 0) tl = 1;
        auto& ls = gForestS[cellKey((long)std::floor(p.x / RG), (long)std::floor(p.z / RG))]; ls.push_back((float)p.x); ls.push_back((float)p.z); ls.push_back((float)(sA * fc.length())); ls.push_back((float)(tg.x / tl)); ls.push_back((float)(tg.z / tl)); } }                                              // grid of centre-line samples -> distance from the nearest road EDGE
    n.ready = true;
}

// THE ROAD UP THE MOUNTAIN: the mountain stands where Terrain::buildPeak puts it, so its first point (px, pz) and the direction the hill road leaves it in (hx, hz, unit) are only known
// then. This adds the paved road from the turn-off MTN_NODE on the south valley road to that point, so the hill road is part of the network (not a track that starts in the middle of a meadow).
// Call once, from Terrain::buildPeak, before anything uses the road grid for that mountain.
static bool addConnector(double, double, double, double){ gNet.hillRoad = true; return true; }   // the connector to the hill road is now an ordinary edge of the road table

// distance from the nearest road EDGE (negative = on the road)
static float clearance(float x, float z){
    long cx = (long)std::floor(x / RG), cz = (long)std::floor(z / RG); float best = 1e9f;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){
        auto it = gNet.grid.find(cellKey(cx + i, cz + j)); if (it == gNet.grid.end()) continue;
        const std::vector<float>& l = it->second;
        for (size_t k = 0; k < l.size(); k += 3){ float dx = x - l[k], dz = z - l[k+1], d = std::sqrt(dx*dx + dz*dz) - l[k+2]; if (d < best) best = d; }
    }
    return best;
}

// grip / drag / ride height under the tyres (surfaceAt in the HTML): tarmac-like road, softer verge, grass
static double forestK(float x, float z){                // 1 on the gravel road, 0 beyond ~2 m from its edge
    const long cx = (long)std::floor(x / RG), cz = (long)std::floor(z / RG); float best = 1e9f;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){ auto it = gForest.find(cellKey(cx + i, cz + j)); if (it == gForest.end()) continue;
        const std::vector<float>& l = it->second; for (size_t k = 0; k + 1 < l.size(); k += 2){ const float dx = x - l[k], dz = z - l[k+1], d = dx*dx + dz*dz; if (d < best) best = d; } }
    if (best > 1e8f) return 0.0; const double d = std::sqrt((double)best) - FOREST_HW, t = std::min(std::max(1.0 - (d - 0.2) / 1.8, 0.0), 1.0); return t * t * (3 - 2 * t);
}
// how far the mud surface under (x, z) lies below (+) / above (-) the plain crowned road: the tyres follow the wheel ruts, berms and puddle bowls
static double forestRutSink(float x, float z){
    const long cx = (long)std::floor(x / RG), cz = (long)std::floor(z / RG); float best = 1e9f; const float* b = nullptr;
    for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){ auto it = gForestS.find(cellKey(cx + i, cz + j)); if (it == gForestS.end()) continue;
        const std::vector<float>& l = it->second; for (size_t k = 0; k + 4 < l.size(); k += 5){ const float dx = x - l[k], dz = z - l[k+1], d = dx*dx + dz*dz; if (d < best){ best = d; b = &l[k]; } } }
    if (!b || best > 16.f) return 0.0;
    const double dx = x - b[0], dz = z - b[1], o = dx * -b[4] + dz * b[3], s = b[2] + dx * b[3] + dz * b[4], hw = FOREST_HW;
    if (std::fabs(o) > hw) return 0.0;
    return frBase(std::fabs(o) / hw) - frGround(s, o, hw);
}
struct SurfaceInfo { double mu, rr, rideY, water = 0, dip = 0, bank = 0; };   // bank = metres the tilted (banked) bend lifts the tarmac here   // water 0..1 = standing water under this point; dip = metres the tarmac sinks here (puddle dips)
static SurfaceInfo surfaceAt(float x, float z){
    double c = clearance(x, z), t = std::min(std::max((c - 0.8) / 2.2, 0.0), 1.0), g = t*t*(3 - 2*t);
    double u = std::min(std::max((c - 0.3) / 2.4, 0.0), 1.0), roadW = 1 - u*u*(3 - 2*u);
    SurfaceInfo r = {1.15 - 0.3 * g, 0.028 + 0.06 * g, ROAD_SURF * roadW};
    if (!gBankG.empty() && c < 8.5f){      // banked bend: nearest tilted sample -> lateral offset -> same lift as the drawn road
        const long cx = (long)std::floor(x / RG), cz = (long)std::floor(z / RG); double best = 1e18; const float* bb = nullptr;
        for (int i = -1; i <= 1; i++) for (int j = -1; j <= 1; j++){ auto it = gBankG.find(cellKey(cx + i, cz + j)); if (it == gBankG.end()) continue;
            const std::vector<float>& l = it->second; for (size_t k = 0; k + 6 < l.size(); k += 7){ const double dx = x - l[k], dz = z - l[k+1], d = dx*dx + dz*dz; if (d < best){ best = d; bb = &l[k]; } } }
        if (bb && best < 14.0 * 14.0){ const double dx = x - bb[0], dz = z - bb[1], o = dx * -bb[3] + dz * bb[2]; r.bank = bankLift(bb[4], (int)bb[5], o, bb[6]); }
    }
    { const double fk = forestK(x, z); if (fk > 0){ r.mu = r.mu * (1 - fk) + 0.93 * fk; r.rr = r.rr * (1 - fk) + 0.042 * fk; if (fk > 0.99) r.rideY -= forestRutSink(x, z); } }   // loose gravel: less grip (drifts easier), more rolling drag
    if (!gZones.empty() && c < 0.5f){ const PudInfo p = puddleAt(x, z); r.rideY -= p.dip * roadW; r.dip = p.dip * roadW; r.water = p.water * roadW; }   // the tyres follow the dip
    return r;
}

// where the car starts: on the road web at the start line, facing along the road
static void startPose(double& x, double& z, double& heading){
    const Curve& c = gNet.roads[gNet.startRoad]; V3 p = c.getPointAt(0.5), t = c.getTangentAt(0.5); x = p.x; z = p.z; heading = std::atan2(t.x, t.z);
}

} // namespace Road

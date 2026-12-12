// Sunny Drift - river road bridges (concrete girder bridge with an asphalt deck, steel railings, round concrete piers, abutments): C++ port of the HTML "Deep river with real bridges" block (pure C++, no OpenGL).
//  * buildBridges(curve) lofts the deck, plank roadway, dirt layers, road-blend patches, stringers, kerbs, rails along the road
//    centre line exactly like the HTML (same offsets, heights, arch, repeat counts), then fence posts, cross beams and pile bents
//  * the three procedural textures (planks, timber, dragged-in dirt) are rasterised here the same way the HTML paints its canvases
//  * bridgeLift()/riverCollide() are the HTML physics hooks: deck height + slope under the car, rails, river walls
#pragma once
#include "road.h"
#include "car_core.h"
#include <random>

namespace Bridge {
using Road::V3; using Road::Curve;

static const double BRIDGE_RISE = 0.9;                       // metres at mid-span
static inline double bsm(double x){ x = std::min(1.0, std::max(0.0, x)); return x*x*(3 - 2*x); }
static inline double bridgeArch(double f){ double q = std::sin(Road::PI * std::min(std::max(f, 0.0), 1.0)); return BRIDGE_RISE * q * q; }
static inline double bridgeArchD(double f){ return BRIDGE_RISE * Road::PI * std::sin(2 * Road::PI * std::min(std::max(f, 0.0), 1.0)); }

// vertex = pos(3) uv(2) normal(3) alpha(1)
struct BMesh { std::vector<float> v; std::vector<uint32_t> idx; };
enum { M_DECK, M_BEAM, M_POST, M_COUNT };                    // M_DECK = light concrete (slab, kerbs, parapets), M_BEAM = darker concrete (girders, piers, abutments), M_POST = galvanised steel (rails)
static BMesh gMesh[M_COUNT];

struct Pt { double x, z, tx, tz, h, sl; };
struct B { std::vector<Pt> pts; double clampW, capW, cx, cz, r2; };
static std::vector<B> gBridges;
static B* gCur = nullptr;

struct StrProf { double o, y, u; };
typedef double (*LiftFn)(double);

// generic strip along the centre line (buildStrip in the HTML). Normals = computeVertexNormals (NOT forced upwards: the materials are double sided)
template <class LF, class AF>
static void strip(BMesh& m, const Curve& curve, int N, const std::vector<StrProf>& prof, double vRepeat, double t0, double t1, LF lift, AF alphaFn, bool useAlpha){
    const int P = (int)prof.size(); const uint32_t base = (uint32_t)(m.v.size() / 9);
    const int nv = (N + 1) * P; std::vector<double> pos(nv * 3), nor(nv * 3, 0.0); std::vector<float> uv(nv * 2), al(nv, 1.f);
    for (int i = 0; i <= N; i++){
        const double t = std::fmod(std::fmod(t0 + (t1 - t0) * i / N, 1.0) + 1.0, 1.0);
        V3 p = curve.getPointAt(t), tan = curve.getTangentAt(t);
        double nl = std::hypot(tan.x, tan.z); if (nl == 0) nl = 1; const double ux = -tan.z / nl, uz = tan.x / nl;
        for (int j = 0; j < P; j++){
            const int k = i * P + j;
            pos[k*3] = p.x + ux * prof[j].o; pos[k*3+1] = prof[j].y + lift((double)i / N); pos[k*3+2] = p.z + uz * prof[j].o;
            uv[k*2] = (float)prof[j].u; uv[k*2+1] = (float)((double)i / N * vRepeat);
            if (useAlpha) al[k] = (float)alphaFn((double)i / N, j);
        }
    }
    std::vector<uint32_t> idx;
    for (int i = 0; i < N; i++) for (int j = 0; j < P - 1; j++){ uint32_t a = i*P + j, b = (i+1)*P + j; uint32_t t[6] = {a, b, a+1, a+1, b, b+1}; idx.insert(idx.end(), t, t + 6); }
    for (size_t f = 0; f < idx.size(); f += 3){
        const double *A = &pos[idx[f]*3], *Bv = &pos[idx[f+1]*3], *C = &pos[idx[f+2]*3];
        const double cb[3] = {C[0]-Bv[0], C[1]-Bv[1], C[2]-Bv[2]}, ab[3] = {A[0]-Bv[0], A[1]-Bv[1], A[2]-Bv[2]};
        const double n[3] = {cb[1]*ab[2] - cb[2]*ab[1], cb[2]*ab[0] - cb[0]*ab[2], cb[0]*ab[1] - cb[1]*ab[0]};
        for (int q = 0; q < 3; q++) for (int c = 0; c < 3; c++) nor[idx[f+q]*3 + c] += n[c];
    }
    for (int k = 0; k < nv; k++){
        double l = std::sqrt(nor[k*3]*nor[k*3] + nor[k*3+1]*nor[k*3+1] + nor[k*3+2]*nor[k*3+2]); if (l == 0) l = 1;
        const float row[9] = {(float)pos[k*3], (float)pos[k*3+1], (float)pos[k*3+2], uv[k*2], uv[k*2+1], (float)(nor[k*3]/l), (float)(nor[k*3+1]/l), (float)(nor[k*3+2]/l), al[k]};
        m.v.insert(m.v.end(), row, row + 9);
    }
    for (uint32_t i : idx) m.idx.push_back(base + i);
}
struct NoAlpha { double operator()(double, int) const { return 1; } };
struct NoLift  { double operator()(double) const { return 0; } };

// ---------- instanced parts, baked into the meshes ----------
// box (three.js BoxGeometry) of size w,h,d, rotated about Y by ry, translated; (cx,cy,cz) = local centre offset before rotation
static void addBox(BMesh& m, double w, double h, double d, double ox, double oy, double oz, double sx, double sy, double sz, double ry, double px, double py, double pz){
    const double c = std::cos(ry), s = std::sin(ry);
    auto L = [&](double x, double y, double z, float* o){                      // local -> world (scale, rotate Y, translate)
        x *= sx; y *= sy; z *= sz; o[0] = (float)(c*x + s*z + px); o[1] = (float)(y + py); o[2] = (float)(-s*x + c*z + pz); };
    auto N = [&](double x, double y, double z, float* o){ double X = c*x + s*z, Z = -s*x + c*z; o[0] = (float)X; o[1] = (float)y; o[2] = (float)Z; };
    const double hx = w/2, hy = h/2, hz = d/2;
    struct F { double nx, ny, nz; double v[4][3]; };
    const F faces[6] = {
        { 1, 0, 0, {{ hx, hy, hz}, { hx, hy,-hz}, { hx,-hy,-hz}, { hx,-hy, hz}}}, {-1, 0, 0, {{-hx, hy,-hz}, {-hx, hy, hz}, {-hx,-hy, hz}, {-hx,-hy,-hz}}},
        { 0, 1, 0, {{-hx, hy,-hz}, { hx, hy,-hz}, { hx, hy, hz}, {-hx, hy, hz}}}, { 0,-1, 0, {{-hx,-hy, hz}, { hx,-hy, hz}, { hx,-hy,-hz}, {-hx,-hy,-hz}}},
        { 0, 0, 1, {{-hx, hy, hz}, { hx, hy, hz}, { hx,-hy, hz}, {-hx,-hy, hz}}}, { 0, 0,-1, {{ hx, hy,-hz}, {-hx, hy,-hz}, {-hx,-hy,-hz}, { hx,-hy,-hz}}} };
    static const float UV[4][2] = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    for (const F& f : faces){
        const uint32_t base = (uint32_t)(m.v.size() / 9);
        for (int q = 0; q < 4; q++){
            float p[3], n[3]; L(f.v[q][0] + ox, f.v[q][1] + oy, f.v[q][2] + oz, p); N(f.nx / sx, f.ny / sy, f.nz / sz, n);
            double nl = std::sqrt((double)n[0]*n[0] + (double)n[1]*n[1] + (double)n[2]*n[2]); if (nl == 0) nl = 1;
            const float row[9] = {p[0], p[1], p[2], UV[q][0], UV[q][1], (float)(n[0]/nl), (float)(n[1]/nl), (float)(n[2]/nl), 1.f};
            m.v.insert(m.v.end(), row, row + 9);
        }
        const uint32_t t[6] = {base, base+1, base+2, base, base+2, base+3}; m.idx.insert(m.idx.end(), t, t + 6);
    }
}
// timber pile: CylinderGeometry(0.2, 0.25, 4.4, 8), centred at (px,py,pz), y scaled by sy
static void addPile(BMesh& m, double px, double py, double pz, double sy){
    const int R = 8; const double rt = 0.2, rb = 0.25, H = 4.4, slope = (rb - rt) / H;
    const uint32_t base = (uint32_t)(m.v.size() / 9);
    for (int i = 0; i <= R; i++){
        const double th = (double)i / R * 2 * Road::PI, sn = std::sin(th), cs = std::cos(th); double nx = sn, ny = slope, nz = cs, nl = std::sqrt(nx*nx + ny*ny + nz*nz);
        for (int k = 0; k < 2; k++){
            const double r = k ? rb : rt, y = (k ? -H : H) / 2 * sy;
            const float row[9] = {(float)(px + r*sn), (float)(py + y), (float)(pz + r*cs), (float)i / R, (float)k, (float)(nx/nl), (float)(ny/nl), (float)(nz/nl), 1.f};
            m.v.insert(m.v.end(), row, row + 9);
        }
    }
    for (int i = 0; i < R; i++){ const uint32_t a = base + i*2, b = a + 1, c = a + 2, d = a + 3; const uint32_t t[6] = {a, b, c, c, b, d}; m.idx.insert(m.idx.end(), t, t + 6); }
    for (int cap = 0; cap < 2; cap++){                                         // top / bottom discs
        const double y = (cap ? -H : H) / 2 * sy, r = cap ? rb : rt, ny = cap ? -1 : 1; const uint32_t c0 = (uint32_t)(m.v.size() / 9);
        { const float row[9] = {(float)px, (float)(py + y), (float)pz, 0.5f, 0.5f, 0, (float)ny, 0, 1.f}; m.v.insert(m.v.end(), row, row + 9); }
        for (int i = 0; i <= R; i++){ const double th = (double)i / R * 2 * Road::PI; const float row[9] = {(float)(px + r*std::sin(th)), (float)(py + y), (float)(pz + r*std::cos(th)), (float)(0.5 + 0.5*std::sin(th)), (float)(0.5 + 0.5*std::cos(th)), 0, (float)ny, 0, 1.f}; m.v.insert(m.v.end(), row, row + 9); }
        for (int i = 0; i < R; i++){ const uint32_t t[3] = {c0, c0 + 1 + i + (cap ? 1 : 0), c0 + 1 + i + (cap ? 0 : 1)}; m.idx.insert(m.idx.end(), t, t + 3); }
    }
}

// vertical round column (concrete pier), radius r, from yb to yt
static void addColumn(BMesh& m, double px, double pz, double r, double yb, double yt, int R = 14){
    const uint32_t base = (uint32_t)(m.v.size() / 9);
    for (int i = 0; i <= R; i++){
        const double th = (double)i / R * 2 * Road::PI, sn = std::sin(th), cs = std::cos(th);
        for (int k = 0; k < 2; k++){
            const float row[9] = {(float)(px + r*sn), (float)(k ? yb : yt), (float)(pz + r*cs), (float)i / R * 2, (float)k * (float)((yt - yb) / 2.0), (float)sn, 0.f, (float)cs, 1.f};
            m.v.insert(m.v.end(), row, row + 9);
        }
    }
    for (int i = 0; i < R; i++){ const uint32_t a = base + i*2, b = a + 1, c = a + 2, d = a + 3; const uint32_t t[6] = {a, b, c, c, b, d}; m.idx.insert(m.idx.end(), t, t + 6); }
}
// round steel tube along the road (octagon cross-section) at lateral offset o, height y
static void tube(BMesh& m, const Curve& curve, int N, double o, double y, double r, double L, double t0, double t1){
    std::vector<StrProf> prof; const int K = 8;
    for (int q = 0; q <= K; q++){ const double th = (double)q / K * 2 * Road::PI; prof.push_back({o + r * std::cos(th), y + r * std::sin(th), (double)q / K}); }
    strip(m, curve, N, prof, L / 3, t0, t1, [](double f){ return bridgeArch(f); }, NoAlpha(), false);
}

// ---------- the bridge itself ----------
//  Concrete girder bridge: 0.5 m slab on three girders, kerbs + a concrete parapet with a two-tube steel rail, round pier columns under a cap
//  beam every 12 m in the water, abutment walls at both banks.  The asphalt (with the real lane paint) is appended to the ring-road mesh
//  so it is drawn by the road shader - the bridge deck looks exactly like the road that leads onto it.
static void asphalt(Road::Mesh& rm, const Curve& curve, int N, double t0, double t1, double L){
    const double hw = curve.hw, len = curve.length(); const uint32_t base = (uint32_t)(rm.v.size() / Road::VSTRIDE);
    const double t0w = std::fmod(std::fmod(t0, 1.0) + 1.0, 1.0);
    for (int i = 0; i <= N; i++){
        const double f = (double)i / N, t = std::fmod(std::fmod(t0 + (t1 - t0) * f, 1.0) + 1.0, 1.0);
        V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
        const double ux = -tn.z / nl, uz = tn.x / nl, d = 1.5 / len;
        V3 ta = curve.getTangentAt(std::fmod(std::fmod(t - d, 1.0) + 1.0, 1.0)), tb = curve.getTangentAt(std::fmod(t + d, 1.0));
        const double kap = std::fabs(std::atan2(ta.x*tb.z - ta.z*tb.x, ta.x*tb.x + ta.z*tb.z)) / 3.0;
        const double sl = bridgeArchD(f) / L, nyy = 1.0 / std::sqrt(1 + sl*sl), nxz = -sl * nyy;       // normal tilts against the slope
        for (int j = 0; j < 2; j++){
            const double o = j ? -hw : hw, y = 0.10 + bridgeArch(f);
            const float row[Road::VSTRIDE] = {(float)(p.x + ux * o), (float)y, (float)(p.z + uz * o), (float)o, (float)hw, (float)(nxz * tn.x / nl), (float)nyy, (float)(nxz * tn.z / nl), (float)(t0w * len + (t - t0w) * len), (float)kap};
            rm.v.insert(rm.v.end(), row, row + Road::VSTRIDE);
        }
    }
    for (int i = 0; i < N; i++){ const uint32_t a = base + i*2, b = a + 2; const uint32_t t[6] = {a, b, a+1, a+1, b, b+1}; rm.idx.insert(rm.idx.end(), t, t + 6); }
}

static void build(const Curve& curve){
    const double hw = curve.hw, len = curve.length(); const int S = (int)std::ceil(len / 1.2);
    std::vector<char> inside; for (int i = 0; i < S; i++){ V3 p = curve.getPointAt((double)i / S); inside.push_back(std::fabs(River::riverSd(p.x, p.z)) < River::RIVER_WALL + 5); }
    int s0 = -1; for (int i = 0; i < S; i++) if (!inside[i]){ s0 = i; break; }
    if (s0 < 0) return;
    auto wrapT = [](double t){ return std::fmod(std::fmod(t, 1.0) + 1.0, 1.0); };
    int i = 0;
    while (i < S){
        if (!inside[(s0 + i) % S]){ i++; continue; }
        int j = i; while (j < S && inside[(s0 + j) % S]) j++;
        const double pad = 2 / len, t0 = (double)(s0 + i) / S - pad, t1 = (double)(s0 + j) / S + pad, L = (t1 - t0) * len; const int N = std::max(8, (int)std::ceil(L / 1.5));
        const double dw = hw + 1.8, wallA = hw + 1.25, wallB = hw + 1.75, railO = hw + 1.5;
        NoAlpha na; auto arch = [](double f){ return bridgeArch(f); };
        // slab: top (shoulders show beside the asphalt) + both fascias + soffit
        strip(gMesh[M_DECK], curve, N, {{dw, 0.09, 0}, {-dw, 0.09, 1}}, L / 6, t0, t1, arch, na, false);
        strip(gMesh[M_DECK], curve, N, {{dw, 0.09, 0}, {dw, -0.50, 0.2}, {-dw, -0.50, 0.8}, {-dw, 0.09, 1}}, L / 6, t0, t1, arch, na, false);
        // the asphalt roadway itself (road shader = same tarmac + lane markings as the roads)
        asphalt(Road::gNet.road, curve, N, t0, t1, L);
        // three concrete girders under the slab
        for (double c : {-dw * 0.62, 0.0, dw * 0.62}) strip(gMesh[M_BEAM], curve, N, {{c + .24, -0.45, 0}, {c + .24, -1.0, .3}, {c - .24, -1.0, .7}, {c - .24, -0.45, 1}}, L / 6, t0, t1, arch, na, false);
        for (int sd : {-1, 1}){
            // kerb along the carriageway edge, then the concrete parapet wall (chamfered top)
            const double k0 = sd * hw, k1 = sd * (hw + 0.30);
            strip(gMesh[M_DECK], curve, N, {{k0, 0.10, 0}, {k0, 0.25, .25}, {k1, 0.25, .75}, {k1, 0.10, 1}}, L / 6, t0, t1, arch, na, false);
            const double a = sd * wallA, b = sd * wallB, bm = sd * (wallB - 0.06), am = sd * (wallA + 0.06);
            strip(gMesh[M_DECK], curve, N, {{a, 0.09, 0}, {a, 0.88, .25}, {am, 0.95, .45}, {bm, 0.95, .55}, {b, 0.88, .75}, {b, 0.09, 1}}, L / 6, t0, t1, arch, na, false);
            // two steel tubes on posts above the wall (they were declared but never built)
        }
        // centre-line samples for the collision code
        B br; br.clampW = hw - 0.2; br.capW = hw + 1.0;
        for (int k = 0; k <= N; k++){
            const double t = wrapT(t0 + (t1 - t0) * k / N); V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
            br.pts.push_back({p.x, p.z, tn.x / nl, tn.z / nl, bridgeArch((double)k / N), bridgeArchD((double)k / N) / L});
        }
        const Pt mid = br.pts[br.pts.size() >> 1]; double R = 0; for (const Pt& q : br.pts) R = std::max(R, std::hypot(q.x - mid.x, q.z - mid.z));
        br.cx = mid.x; br.cz = mid.z; br.r2 = (R + hw + 4) * (R + hw + 4); gBridges.push_back(br);
        // steel rail posts every 2.5 m, stone pillars + diaphragm beams between the girders every 5 m
        for (double d = 0; d <= L; d += 2.5){
            const double t = wrapT(t0 + d / len); V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
            const double tx = tn.x / nl, tz = tn.z / nl, nx = -tz, nz = tx, ry = std::atan2(tx, tz);
            if (std::fmod(d, 5.0) < 1e-6) for (int sd : {-1, 1}) addBox(gMesh[M_DECK], 0.45, 1.05, 0.45, 0, 0.52, 0, 1, 1, 1, ry, p.x + nx * sd * railO, bridgeArch(d / L), p.z + nz * sd * railO);   // stone pillar every 5 m
            if (std::fmod(d, 5.0) < 1e-6) addBox(gMesh[M_BEAM], 2, 0.45, 0.30, 0, 0, 0, dw * 0.62 * 2 / 2 * 1.0, 1, 1, ry, p.x, -0.72 + bridgeArch(d / L), p.z);
        }
        // round pier columns (3) under a cap beam every 12 m wherever there is water; abutment walls at both ends
        for (double d = 6; d <= L - 4; d += 12){
            const double t = wrapT(t0 + d / len); V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
            if (std::fabs(River::riverSd(p.x, p.z)) > River::RIVER_WALL - 2) continue;
            const double tx = tn.x / nl, tz = tn.z / nl, nx = -tz, nz = tx, ry = std::atan2(tx, tz), h = bridgeArch(d / L);
            addBox(gMesh[M_BEAM], 2, 0.85, 1.5, 0, 0, 0, dw - 0.15, 1, 1, ry, p.x, -1.42 + h, p.z);                    // cap beam
            addColumn(gMesh[M_BEAM], p.x, p.z, 1.3, -5.2, -1.6 + h);   // single wide stone pier
        }
        // stone arches: side walls under the deck, their lower edge curving from pier to pier (piers stand at d = 6, 18, 30 ...)
        for (double d = 0.5; d < L; d += 1.0){
            const double t = wrapT(t0 + d / len); V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
            if (std::fabs(River::riverSd(p.x, p.z)) > River::RIVER_WALL - 1) continue;
            const double nx = -tn.z / nl, nz = tn.x / nl, ry = std::atan2(tn.x, tn.z), q = std::fmod(d + 6.0, 12.0) / 6.0 - 1.0;
            const double under = -3.8 + 2.9 * std::sqrt(std::max(0.0, 1.0 - q * q)), hh = -0.45 - under, h = bridgeArch(d / L);
            for (int sd : {-1, 1}) addBox(gMesh[M_BEAM], 0.7, hh, 1.02, 0, 0, 0, 1, 1, 1, ry, p.x + nx * sd * (dw - 0.35), under + hh * 0.5 + h, p.z + nz * sd * (dw - 0.35));
        }
        for (int e = 0; e < 2; e++){
            const double d = e ? L - 1.1 : 1.1, t = wrapT(t0 + d / len); V3 p = curve.getPointAt(t), tn = curve.getTangentAt(t); double nl = std::hypot(tn.x, tn.z); if (nl == 0) nl = 1;
            const double tx = tn.x / nl, tz = tn.z / nl, ry = std::atan2(tx, tz);
            addBox(gMesh[M_BEAM], 2, 4.2, 1.6, 0, 0, 0, dw + 0.25, 1, 1, ry, p.x, -2.95 + bridgeArch(d / L) * 0.2, p.z);   // abutment wall (down into the bank)
            addBox(gMesh[M_DECK], 2, 0.35, 1.9, 0, 0, 0, dw + 0.25, 1, 1, ry, p.x, -0.78, p.z);                           // bearing seat / back-wall ledge
        }
        i = j;
    }
}

// ---------- procedural textures (RGBA8, straight alpha), painted like the HTML canvases ----------
struct Img { int w, h; std::vector<uint8_t> px; Img(int W, int H) : w(W), h(H), px((size_t)W * H * 4, 0) {} };
static std::mt19937 gR(777);
static double rnd01(){ return std::uniform_real_distribution<double>(0.0, 1.0)(gR); }
static void blendPx(Img& im, int x, int y, double r, double g, double b, double a){
    x = ((x % im.w) + im.w) % im.w; y = ((y % im.h) + im.h) % im.h; uint8_t* p = &im.px[((size_t)y * im.w + x) * 4];
    for (int c = 0; c < 3; c++){ const double src = c == 0 ? r : c == 1 ? g : b; p[c] = (uint8_t)std::min(255.0, std::max(0.0, p[c] * (1 - a) + src * a)); } p[3] = 255;
}
static void fillRect(Img& im, double x, double y, double w, double h, double r, double g, double b, double a){
    for (int yy = (int)std::floor(y); yy < (int)std::ceil(y + h); yy++) for (int xx = (int)std::floor(x); xx < (int)std::ceil(x + w); xx++) blendPx(im, xx, yy, r, g, b, a);
}
static void disc(Img& im, double cx, double cy, double rad, double r, double g, double b, double a){
    for (int yy = (int)std::floor(cy - rad); yy <= (int)std::ceil(cy + rad); yy++) for (int xx = (int)std::floor(cx - rad); xx <= (int)std::ceil(cx + rad); xx++)
        if ((xx + .5 - cx)*(xx + .5 - cx) + (yy + .5 - cy)*(yy + .5 - cy) <= rad * rad) blendPx(im, xx, yy, r, g, b, a);
}
static void lineSeg(Img& im, double x0, double y0, double x1, double y1, double lw, double r, double g, double b, double a){
    const double L = std::hypot(x1 - x0, y1 - y0); const int n = std::max(1, (int)(L / 0.5));
    for (int i = 0; i <= n; i++) disc(im, x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, std::max(0.5, lw / 2), r, g, b, a);
}
static void bezier(Img& im, double x0, double y0, double x1, double y1, double x2, double y2, double x3, double y3, double lw, double r, double g, double b, double a){
    double px = x0, py = y0;
    for (int i = 1; i <= 16; i++){ const double t = i / 16.0, u = 1 - t;
        const double x = u*u*u*x0 + 3*u*u*t*x1 + 3*u*t*t*x2 + t*t*t*x3, y = u*u*u*y0 + 3*u*u*t*y1 + 3*u*t*t*y2 + t*t*t*y3;
        lineSeg(im, px, py, x, y, lw, r, g, b, a); px = x; py = y; }
}
static void ellipseStroke(Img& im, double cx, double cy, double rx, double ry, double lw, double r, double g, double b, double a){
    double px = cx + rx, py = cy;
    for (int i = 1; i <= 24; i++){ const double th = i / 24.0 * 2 * Road::PI, x = cx + rx * std::cos(th), y = cy + ry * std::sin(th); lineSeg(im, px, py, x, y, lw, r, g, b, a); px = x; py = y; }
}
static inline double hsh(int x, int y, int sd){
    int32_t h = (int32_t)((uint32_t)((int64_t)x * 374761393LL + (int64_t)y * 668265263LL + (int64_t)sd * 2147483647LL));
    h = (int32_t)((uint32_t)(h ^ (int32_t)((uint32_t)h >> 13)) * 1274126177u); return (double)((uint32_t)(h ^ (int32_t)((uint32_t)h >> 16))) / 4294967295.0;
}
static inline double vn(double x, double y, int px, int py, int sd){
    const double xi = std::floor(x), yi = std::floor(y), fx = bsm(x - xi), fy = bsm(y - yi);
    auto g2 = [&](int i, int j){ return hsh(((i % px) + px) % px, ((j % py) + py) % py, sd); };
    const int ix = (int)xi, iy = (int)yi; const double a0 = g2(ix, iy), b0 = g2(ix + 1, iy), a1 = g2(ix, iy + 1), b1 = g2(ix + 1, iy + 1);
    return (a0 + (b0 - a0) * fx) * (1 - fy) + (a1 + (b1 - a1) * fx) * fy;
}
// weathered cast concrete (v16 realistic): warm grey, aggregate speckle, board-formed panels (wood-grain imprint), formwork seams + tie holes, bug-holes (air pits), efflorescence,
// rain streaks, hairline cracks, moss + rust runs. ALPHA = height map (pits / seams / grain) - the bridge shader turns it into a bump + ambient occlusion at no extra texture cost.
static Img makeConcreteTex(){
    const int W = 512; Img im(W, W); std::vector<float> H((size_t)W * W, 0.5f); const double K = W / 256.0;
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++){
        const double u = (double)x / W, v = (double)y / W;
        const double n1 = vn(u*6, v*6, 6, 6, 11), n2 = vn(u*24, v*24, 24, 24, 12), n3 = hsh(x, y, 13), st = vn(u*48, v*3, 48, 3, 14), n4 = vn(u*96, v*96, 96, 96, 15);
        double k = 0.62 + 0.18 * (n1 - 0.5) + 0.10 * (n2 - 0.5) + 0.08 * (n4 - 0.5) + 0.07 * (n3 - 0.5) - 0.28 * std::max(0.0, st - 0.58);   // rain streaks
        double h = 0.55 + 0.20 * (n4 - 0.5) + 0.25 * (n3 - 0.5) + 0.12 * (n2 - 0.5);
        if (n3 > 0.975){ k -= 0.16; h -= 0.18; } else if (n3 < 0.015){ k += 0.14; h += 0.12; }                                                // pores / exposed stones
        // board-formed imprint: 16 horizontal boards per tile with a wood grain running along them
        const double bd = v * 16.0, bf = bd - std::floor(bd), grain = vn(u*10, v*16*7, 10, 112, 31);
        h += 0.10 * (grain - 0.5) + (bf < 0.06 || bf > 0.94 ? -0.12 : 0.0); k += 0.05 * (grain - 0.5);
        // bug-holes: small round air pits, dark in the middle
        const double bh = vn(u*72, v*72, 72, 72, 32);
        if (bh < 0.10){ const double d = (0.10 - bh) / 0.10; k -= 0.14 * d; h -= 0.45 * d; }
        const double cr = std::fabs(vn(u*9 + 0.8*n2, v*9 + 0.8*n4, 9, 9, 16) - 0.5);                                                         // hairline cracks, in places only
        if (cr < 0.012 && vn(u*4, v*4, 4, 4, 17) > 0.58){ k -= 0.20; h -= 0.40; }
        const double moss = std::min(1.0, std::max(0.0, (vn(u*5, v*5, 5, 5, 18) * 0.7 + n2 * 0.3 - 0.60) * 5.0));                            // damp moss / lichen patches
        const double rust = std::max(0.0, vn(u*32, v*2, 32, 2, 19) - 0.74) * 2.2 * vn(u*3, v*5, 3, 5, 20);                                   // rust runs from the rebar
        const double effl = std::max(0.0, vn(u*40, v*3, 40, 3, 33) - 0.72) * 3.0 * (bf < 0.25 ? 1.0 : 0.3);                                   // white lime run-off under the board joints
        // formwork seams (vertical + horizontal) and tie holes, analytic so the height map stays exact
        const double sx = std::min(std::fmod((double)x, W / 2.0), 1e9), sy = std::min(std::fmod((double)y, W / 2.0), 1e9);
        const double seam = (sx < 1.5*K ? 1.0 : 0.0) + (sy < 1.5*K ? 1.0 : 0.0);
        if (seam > 0){ k *= 0.78; h -= 0.30; }
        for (double tx : {W * 0.25, W * 0.75}) for (double ty : {W * 0.25, W * 0.75}){ const double d = std::hypot(x - tx, y - ty); if (d < 2.2*K){ k *= 0.55; h -= 0.35 * (1.0 - d / (2.2*K)); } else if (d < 3.4*K) h += 0.06; }
        double c[3] = { k, k * 0.985, k * 0.95 };
        const double mc[3] = {0.28, 0.33, 0.19}, rc[3] = {0.48, 0.29, 0.16}, ec[3] = {0.80, 0.80, 0.77};
        uint8_t* o = &im.px[((size_t)y * W + x) * 4];
        for (int q = 0; q < 3; q++){ double t = c[q] + (mc[q] * (0.8 + 0.4 * n4) - c[q]) * moss * 0.65; t += (rc[q] - t) * std::min(0.6, rust); t += (ec[q] - t) * std::min(0.35, effl); o[q] = (uint8_t)std::min(255.0, std::max(0.0, 255 * t)); }
        o[3] = 255; H[(size_t)y * W + x] = (float)h;
    }
    for (int i = 0; i < 14; i++) disc(im, rnd01() * W, rnd01() * W, (2 + rnd01() * 5)*K, 120, 118, 110, 0.10 + rnd01() * 0.10);     // lighter patches (albedo only)
    for (size_t i = 0; i < (size_t)W * W; i++) im.px[i * 4 + 3] = (uint8_t)std::min(255.f, std::max(0.f, H[i] * 255.f));          // alpha = height
    return im;
}
// galvanised steel rail (v16): pale blue-grey, brushed grain, scratches, dull zinc spangle, slight rust bloom near the bottom and at the weld bands. ALPHA = height map.
static Img makeSteelTex(){
    const int W = 128; Img im(W, W);
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++){
        const double u = (double)x / W, v = (double)y / W;
        const double brush = vn(u*6, v*64, 6, 64, 21), fine = hsh(x, y, 22), spang = vn(u*16, v*16, 16, 16, 41), scr = vn(u*3, v*96, 3, 96, 42);
        double k = 0.66 + 0.10 * (brush - 0.5) + 0.05 * (fine - 0.5) + 0.07 * (spang - 0.5) - (scr > 0.86 ? 0.12 : 0.0);                    // brushing, zinc crystals, scratches
        double h = 0.5 + 0.30 * (brush - 0.5) + 0.20 * (spang - 0.5) + 0.10 * (fine - 0.5) - (scr > 0.86 ? 0.25 : 0.0);
        const double band = std::fabs(v - 0.5) < 0.012 ? 1.0 : 0.0;                                                                          // weld / joint band
        if (band > 0){ k *= 0.82; h += 0.30; }
        const double rust = std::max(0.0, vn(u*5, v*4, 5, 4, 43) - 0.66) * 2.4 * (0.35 + 0.65 * v) + band * 0.25;                            // rust bloom, more at the bottom
        double c[3] = { k * 0.93, k * 0.97, k };
        const double rc[3] = {0.45, 0.28, 0.17};
        uint8_t* o = &im.px[((size_t)y * W + x) * 4];
        for (int q = 0; q < 3; q++){ const double t = c[q] + (rc[q] - c[q]) * std::min(0.55, rust); o[q] = (uint8_t)std::min(255.0, std::max(0.0, 255 * t)); }
        o[3] = (uint8_t)std::min(255.0, std::max(0.0, 255 * h));
    }
    return im;
}

static bool ready = false;
static void init(){
    if (ready) return; ready = true;
    Road::init();
    for (const Road::Curve& c : Road::gNet.roads) build(c);                // every road of the web that crosses a river gets its own bridge
}

// ---------- physics hooks ----------
struct Loc { int i; const Pt* q; double al, ac; };
static Loc local(const B& b, double x, double z){
    int bi = 0; double bd = 1e18;
    for (size_t i = 0; i < b.pts.size(); i++){ const double dx = x - b.pts[i].x, dz = z - b.pts[i].z, d = dx*dx + dz*dz; if (d < bd){ bd = d; bi = (int)i; } }
    const Pt& q = b.pts[bi]; const double dx = x - q.x, dz = z - q.z;
    return {bi, &q, dx * q.tx + dz * q.tz, -dx * q.tz + dz * q.tx};
}
static double gS = 0, gTx = 0, gTz = 0;           // slope per metre along the road direction, road direction, left by lift()
static double (*gExtraLift)(double, double) = nullptr;   // v463: strait bridge deck (set by the game)
static double lift(double x, double z, double lat = 0){
    gS = 0;
    if (gExtraLift){ const double e = gExtraLift(x, z); if (e > 0) return e; }
    for (const B& b : gBridges){
        const double dx = x - b.cx, dz = z - b.cz; if (dx*dx + dz*dz > b.r2) continue;
        const Loc l = local(b, x, z); const int n = (int)b.pts.size(), i = l.i;
        if ((i == 0 && l.al < 0) || (i == n - 1 && l.al > 0)) continue;
        if (std::fabs(l.ac) > (lat != 0 ? lat : b.capW)) continue;
        const int j = l.al >= 0 ? std::min(i + 1, n - 1) : std::max(i - 1, 0); const Pt &q = b.pts[i], &r = b.pts[j];
        double seg = std::hypot(r.x - q.x, r.z - q.z); if (seg == 0) seg = 1; const double u = std::min(1.0, std::fabs(l.al) / seg);
        gS = q.sl + (r.sl - q.sl) * u; gTx = q.tx; gTz = q.tz; return q.h + (r.h - q.h) * u;
    }
    return 0;
}
static double reach(const CarState& c, double tx, double tz){
    const double sH = std::sin(c.heading), cH = std::cos(c.heading), cc = std::fabs(sH * tx + cH * tz), sn = std::fabs(sH * tz - cH * tx);
    return 1.05 * cc + 2.4 * sn;
}
static void dampVel(CarState& c, double k){ c.speed *= k; c.vy *= k; c.yaw *= std::sqrt(k); }
// invisible walls: nobody can leave a bridge sideways or drive into the river (riverCollide in the HTML)
static void collide(CarState& c){
    double& px = c.x; double& pz = c.z;
    if (gCur){
        const B& b = *gCur; const Loc l = local(b, px, pz); const int n = (int)b.pts.size();
        const bool beyond = (l.i == 0 && l.al < 0) || (l.i == n - 1 && l.al > 0);
        if (!beyond){
            const double lim = std::max(0.0, std::min(b.clampW, b.clampW + 1.5 - reach(c, l.q->tx, l.q->tz)));
            if (std::fabs(l.ac) > lim){
                const double sg = l.ac < 0 ? -1 : 1, nac = sg * lim; px += (nac - l.ac) * (-l.q->tz); pz += (nac - l.ac) * l.q->tx;
                const double sH = std::sin(c.heading), cH = std::cos(c.heading);
                double wx = c.speed * sH + c.vy * cH, wz = c.speed * cH - c.vy * sH;
                const double nx = -l.q->tz * sg, nz = l.q->tx * sg, vn2 = wx * nx + wz * nz;
                if (vn2 > 0){ wx -= 1.15 * vn2 * nx; wz -= 1.15 * vn2 * nz; c.speed = wx * sH + wz * cH; c.vy = wx * cH - wz * sH; }
                dampVel(c, 0.97);
            }
            return;
        }
        gCur = nullptr;
    }
    for (B& b : gBridges){
        const Loc l = local(b, px, pz); const int n = (int)b.pts.size();
        const bool beyond = (l.i == 0 && l.al < 0) || (l.i == n - 1 && l.al > 0);
        if (!beyond && std::fabs(l.ac) < b.capW){ gCur = &b; return; }
        if (!beyond){   // alongside the bridge, outside its rails
            const double out = b.clampW + 1.65 + 0.12 + reach(c, l.q->tx, l.q->tz);
            if (std::fabs(l.ac) < out){ const double nac = (l.ac < 0 ? -1.0 : 1.0) * out; px += (nac - l.ac) * (-l.q->tz); pz += (nac - l.ac) * l.q->tx; dampVel(c, 0.97); }
        }
    }
    const double sd = River::riverSd(px, pz);
    if (std::fabs(sd) < River::RIVER_WALL){
        const double target = (sd >= 0 ? 1 : -1) * River::RIVER_WALL; px += (target - sd) * River::gGx; pz += (target - sd) * River::gGz; dampVel(c, 0.96);
    }
}

} // namespace Bridge

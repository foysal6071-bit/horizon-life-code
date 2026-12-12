// Sunny Drift - green tree: C++ port of parseTreeMini() / makeTreeProto() from the HTML game.
// Pure C++ (no OpenGL): decodes the compact tree blob into two meshes (leaves + bark).
#pragma once
#include <functional>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

namespace TreeModel {

const float TREE_SCALE = 1.25f;   // the model is ~6.7 m tall; each planted tree is then scaled 0.8x-1.7x on top of this

struct Meta {
    int nl = 0, nc = 0, R = 0, nrc = 0, nrv = 0, nrt = 0, t0 = 0, t1 = 0;
    double llo[3], lhi[3], glo[3], rlo[3], rhi[3], vc[4];
    double As = 0, QC = 0, QR = 0, gus = 0, u0lo = 0, u0hi = 0;
};

inline bool parseMeta(const std::string& text, Meta& M){
    std::istringstream s(text);
    s >> M.nl >> M.nc >> M.R >> M.nrc >> M.nrv >> M.nrt >> M.t0 >> M.t1;
    for (double& v : M.llo) s >> v;
    for (double& v : M.lhi) s >> v;
    for (double& v : M.glo) s >> v;
    for (double& v : M.rlo) s >> v;
    for (double& v : M.rhi) s >> v;
    for (double& v : M.vc)  s >> v;
    s >> M.As >> M.QC >> M.QR >> M.gus >> M.u0lo >> M.u0hi;
    return (bool)s;
}

struct Mesh {
    std::vector<float> pos, nrm, uv;     // 3, 3, 2 floats per vertex
    std::vector<uint16_t> idx;
    int vertexCount() const { return (int)(pos.size() / 3); }
};

struct Model {
    Mesh leaf, bark;
    float minY = 0, maxY = 0, halfWidth = 0;   // bounds of the scaled model (used for the far billboard)
};

// raw = the inflated blob (geometry first, then the two textures; only the geometry part is read here)
inline bool parse(const uint8_t* raw, size_t size, const Meta& M, Model& out){
    size_t o = 0; bool ok = true;
    auto U8 = [&](size_t n) -> const uint8_t* { if (o + n > size){ ok = false; return raw; } const uint8_t* a = raw + o; o += n; return a; };
    auto I8 = [&](size_t n) -> const int8_t* { return (const int8_t*)U8(n); };
    // byte planes, axis-major: m planes of n high bytes then m planes of n low bytes -> unsigned 16-bit values
    auto I16 = [&](int n, int m){
        const uint8_t* h = U8((size_t)n * m); const uint8_t* l = U8((size_t)n * m);
        std::vector<int> a((size_t)n * m); if (ok) for (int i = 0; i < n * m; i++) a[i] = (h[i] << 8) | l[i];
        return a; };
    auto s16 = [](int v){ return (int)(int16_t)(uint16_t)v; };

    // ---------------- leaves ----------------
    const int nl = M.nl;
    const uint8_t* lbd = U8((size_t)nl * 3); const int8_t* lA = I8((size_t)nl * 3);
    const uint8_t* lphi = U8(nl); const uint8_t* lty = U8(nl);
    if (!ok) return false;
    Mesh& L = out.leaf;
    int nlv = 0; for (int i = 0; i < nl; i++) nlv += lty[i] ? 4 : 6;
    L.pos.resize((size_t)nlv * 3); L.nrm.resize((size_t)nlv * 3); L.uv.resize((size_t)nlv * 2);
    L.idx.reserve((size_t)nl * 12);
    int lv = 0; int qa[3] = {0, 0, 0};
    static const double UVF[6][2] = {{.5,1},{0,2./3},{0,1./3},{.5,0},{1,1./3},{1,2./3}};
    for (int i = 0; i < nl; i++){
        double B[3], A[3];
        for (int a = 0; a < 3; a++){
            qa[a] = (qa[a] + lbd[a * nl + i]) & 255;
            B[a] = M.llo[a] + qa[a] / 255.0 * (M.lhi[a] - M.llo[a]);
            A[a] = lA[a * nl + i] * M.As;
        }
        double Ln = std::sqrt(A[0]*A[0] + A[1]*A[1] + A[2]*A[2]); if (Ln == 0) Ln = 1e-6;
        double ab[3] = {A[0]/Ln, A[1]/Ln, A[2]/Ln};
        double ref[3] = {0, 1, 0}; if (!(std::fabs(ab[1]) < .95)){ ref[0] = 1; ref[1] = 0; }
        double e1[3] = {ab[1]*ref[2]-ab[2]*ref[1], ab[2]*ref[0]-ab[0]*ref[2], ab[0]*ref[1]-ab[1]*ref[0]};
        double l1 = std::sqrt(e1[0]*e1[0] + e1[1]*e1[1] + e1[2]*e1[2]); if (l1 == 0) l1 = 1;
        for (double& x : e1) x /= l1;
        double e2[3] = {ab[1]*e1[2]-ab[2]*e1[1], ab[2]*e1[0]-ab[0]*e1[2], ab[0]*e1[1]-ab[1]*e1[0]};
        double ph = lphi[i] / 256.0 * M_PI * 2, cp = std::cos(ph) * .1 * Ln, sp = std::sin(ph) * .1 * Ln;
        double Wv[3] = {e1[0]*cp+e2[0]*sp, e1[1]*cp+e2[1]*sp, e1[2]*cp+e2[2]*sp};
        double nx = A[1]*Wv[2]-A[2]*Wv[1], ny = A[2]*Wv[0]-A[0]*Wv[2], nz = A[0]*Wv[1]-A[1]*Wv[0];
        double nn = std::sqrt(nx*nx + ny*ny + nz*nz); if (nn == 0) nn = 1; nx /= nn; ny /= nn; nz /= nn;
        if (ny < 0){ nx = -nx; ny = -ny; nz = -nz; }
        // point along the axis t (0 base .. 1 tip), sideways s (-1 left .. 1 right)
        auto pt = [&](double t, double s, double* r){ for (int a = 0; a < 3; a++) r[a] = B[a] + A[a]*t + Wv[a]*s; };
        double v[6][3]; pt(1,0,v[0]); pt(2./3,-1,v[1]); pt(1./3,-1,v[2]); pt(0,0,v[3]); pt(1./3,1,v[4]); pt(2./3,1,v[5]);
        int ty = lty[i];
        int sel6[6] = {0,1,2,3,4,5}, sel4a[4] = {0,1,2,3}, sel4b[4] = {0,3,4,5};
        const int* us = ty == 0 ? sel6 : (ty == 1 ? sel4a : sel4b);
        int cnt = ty == 0 ? 6 : 4;
        int b0 = lv;
        for (int k = 0; k < cnt; k++){
            const double* P = v[us[k]];
            L.pos[lv*3] = (float)P[0]; L.pos[lv*3+1] = (float)P[1]; L.pos[lv*3+2] = (float)P[2];
            L.nrm[lv*3] = (float)nx; L.nrm[lv*3+1] = (float)ny; L.nrm[lv*3+2] = (float)nz;
            L.uv[lv*2] = (float)UVF[us[k]][0]; L.uv[lv*2+1] = (float)UVF[us[k]][1]; lv++;
        }
        for (int k = 1; k <= cnt - 2; k++){ L.idx.push_back(b0); L.idx.push_back(b0 + k); L.idx.push_back(b0 + k + 1); }
    }

    // ---------------- bark tubes ----------------
    const int nc = M.nc, R = M.R, nrc = M.nrc, nrv = M.nrv, nrt = M.nrt;
    const uint8_t* Kc = U8(nc);
    std::vector<int> gu = I16(nc, 3), u0q = I16(nc, 1), c0 = I16(nc, 3);
    const uint8_t* r0 = U8(nc); const int8_t* dc = I8((size_t)R * 3); const int8_t* dr = I8(R);
    std::vector<int> rvc = I16(nrc, 1), rgu = I16(nrc, 3), ru0 = I16(nrc, 1), rdp = I16(nrv, 3), rdi = I16(nrt * 3, 1);
    if (!ok) return false;
    int totRings = 0; for (int c = 0; c < nc; c++) totRings += Kc[c];
    const int nbv = totRings * 6 + nrv;
    Mesh& Bk = out.bark;
    Bk.pos.assign((size_t)nbv * 3, 0.f); Bk.uv.assign((size_t)nbv * 2, 0.f);
    Bk.idx.reserve((size_t)(totRings * 12 + nrt) * 3);
    int bv = 0, ri = 0;
    const double u0s = (M.u0hi - M.u0lo) / 65535.0;
    auto setUV = [&](int v, double cx, double cy, double cz, double g0, double g1, double g2, double u0){
        double x = Bk.pos[v*3], y = Bk.pos[v*3+1], z = Bk.pos[v*3+2];
        Bk.uv[v*2]   = (float)(u0 + g0*(x-cx) + g1*(y-cy) + g2*(z-cz));
        Bk.uv[v*2+1] = (float)(M.vc[0]*x + M.vc[1]*y + M.vc[2]*z + M.vc[3]);
    };
    for (int c = 0; c < nc; c++){
        const int K = Kc[c];
        int cq[3] = {c0[c], c0[nc + c], c0[2*nc + c]}; int rq = r0[c];
        std::vector<std::array<double,3>> cen; std::vector<double> rad;
        for (int k = 0; k < K; k++){
            if (k > 0){ for (int a = 0; a < 3; a++) cq[a] += dc[a * R + ri]; rq += dr[ri]; ri++; }
            cen.push_back({M.glo[0] + cq[0]*M.QC, M.glo[1] + cq[1]*M.QC, M.glo[2] + cq[2]*M.QC}); rad.push_back(rq * M.QR);
        }
        double g0 = s16(gu[c]) * M.gus, g1 = s16(gu[nc + c]) * M.gus, g2 = s16(gu[2*nc + c]) * M.gus, u0 = M.u0lo + u0q[c] * u0s;
        const std::array<double,3> cr = cen[0];
        bool haveN = false; double nrm[3] = {0, 0, 0}; int first = bv;
        for (int k = 0; k < K; k++){
            const auto& pa = cen[std::max(k - 1, 0)]; const auto& pb = cen[std::min(k + 1, K - 1)];
            double tx = pb[0]-pa[0], ty = pb[1]-pa[1], tz = pb[2]-pa[2];
            double tl = std::sqrt(tx*tx + ty*ty + tz*tz); if (tl == 0) tl = 1; tx /= tl; ty /= tl; tz /= tl;
            if (!haveN){
                double rx = std::fabs(ty) < .9 ? 0 : 1, ry = std::fabs(ty) < .9 ? 1 : 0;
                nrm[0] = ty*0 - tz*ry; nrm[1] = tz*rx - tx*0; nrm[2] = tx*ry - ty*rx; haveN = true;   // t x ref
            } else {
                double d = nrm[0]*tx + nrm[1]*ty + nrm[2]*tz;
                nrm[0] -= tx*d; nrm[1] -= ty*d; nrm[2] -= tz*d;
            }
            double nn = std::sqrt(nrm[0]*nrm[0] + nrm[1]*nrm[1] + nrm[2]*nrm[2]); if (nn == 0) nn = 1;
            nrm[0] /= nn; nrm[1] /= nn; nrm[2] /= nn;
            double bb[3] = {ty*nrm[2]-tz*nrm[1], tz*nrm[0]-tx*nrm[2], tx*nrm[1]-ty*nrm[0]};
            for (int j = 0; j < 6; j++){
                double ang = j * M_PI / 3, ca = std::cos(ang) * rad[k], sa = std::sin(ang) * rad[k];
                Bk.pos[bv*3]   = (float)(cen[k][0] + nrm[0]*ca + bb[0]*sa);
                Bk.pos[bv*3+1] = (float)(cen[k][1] + nrm[1]*ca + bb[1]*sa);
                Bk.pos[bv*3+2] = (float)(cen[k][2] + nrm[2]*ca + bb[2]*sa);
                setUV(bv, cr[0], cr[1], cr[2], g0, g1, g2, u0); bv++;
            }
        }
        for (int k = 0; k < K - 1; k++) for (int j = 0; j < 6; j++){
            int jm = (j + 5) % 6, a = first + k*6 + j, a1 = first + k*6 + jm, b = first + (k+1)*6 + j, b1 = first + (k+1)*6 + jm;
            Bk.idx.push_back(a); Bk.idx.push_back(b); Bk.idx.push_back(b1); Bk.idx.push_back(a); Bk.idx.push_back(b1); Bk.idx.push_back(a1);
        }
    }
    // raw junction pieces
    {
        const int rb = bv; int q[3] = {0, 0, 0};
        for (int i = 0; i < nrv; i++) for (int a = 0; a < 3; a++){
            q[a] = (q[a] + rdp[a * nrv + i]) & 65535;
            Bk.pos[(rb + i)*3 + a] = (float)(M.rlo[a] + q[a] / 65535.0 * (M.rhi[a] - M.rlo[a]));
        }
        int vi = 0;
        for (int c = 0; c < nrc; c++){
            int n = rvc[c], s = rb + vi;
            double g0 = s16(rgu[c]) * M.gus, g1 = s16(rgu[nrc + c]) * M.gus, g2 = s16(rgu[2*nrc + c]) * M.gus, u0 = M.u0lo + ru0[c] * u0s;
            double cx = Bk.pos[s*3], cy = Bk.pos[s*3+1], cz = Bk.pos[s*3+2];
            for (int k = 0; k < n; k++) setUV(s + k, cx, cy, cz, g0, g1, g2, u0);
            vi += n;
        }
        int acc = 0;
        for (int j = 0; j < nrt * 3; j++){ int d = rdi[j]; if (d >= 32768) d -= 65536; acc += d; Bk.idx.push_back((uint16_t)(rb + acc)); }
        bv += nrv;
    }
    Bk.pos.resize((size_t)bv * 3); Bk.uv.resize((size_t)bv * 2);

    // ---------------- scale, smooth bark normals (computeVertexNormals), bounds ----------------
    for (float& v : L.pos) v *= TREE_SCALE;
    for (float& v : Bk.pos) v *= TREE_SCALE;
    Bk.nrm.assign(Bk.pos.size(), 0.f);
    for (size_t t = 0; t + 2 < Bk.idx.size(); t += 3){
        const float *A = &Bk.pos[Bk.idx[t]*3], *B = &Bk.pos[Bk.idx[t+1]*3], *C = &Bk.pos[Bk.idx[t+2]*3];
        float cb[3] = {C[0]-B[0], C[1]-B[1], C[2]-B[2]}, ab2[3] = {A[0]-B[0], A[1]-B[1], A[2]-B[2]};
        float n[3] = {cb[1]*ab2[2]-cb[2]*ab2[1], cb[2]*ab2[0]-cb[0]*ab2[2], cb[0]*ab2[1]-cb[1]*ab2[0]};
        for (int k = 0; k < 3; k++) for (int a = 0; a < 3; a++) Bk.nrm[Bk.idx[t+k]*3 + a] += n[a];
    }
    for (size_t v = 0; v + 2 < Bk.nrm.size(); v += 3){
        float l = std::sqrt(Bk.nrm[v]*Bk.nrm[v] + Bk.nrm[v+1]*Bk.nrm[v+1] + Bk.nrm[v+2]*Bk.nrm[v+2]); if (l == 0) l = 1;
        Bk.nrm[v] /= l; Bk.nrm[v+1] /= l; Bk.nrm[v+2] /= l;
    }
    out.minY = 1e9f; out.maxY = -1e9f; out.halfWidth = 0;
    for (const Mesh* m : {&L, &Bk})
        for (size_t v = 0; v + 2 < m->pos.size(); v += 3){
            out.minY = std::min(out.minY, m->pos[v+1]); out.maxY = std::max(out.maxY, m->pos[v+1]);
            out.halfWidth = std::max(out.halfWidth, std::max(std::fabs(m->pos[v]), std::fabs(m->pos[v+2])));
        }
    return ok;
}

// ---------------- pine / spruce: straight, dark green stacked cones (procedural, 3 levels of detail) ----------------
// Vertex = pos(3) normal(3) colour(3). Unit height H = 16 m; the planted instance scale multiplies it.
// vertex = pos(3) normal(3) colour(3) uv(2) branchFlag(1)  (12 floats). Flag 1 = a flat needle-covered branch (uv drives the needle pattern in the shader).
struct ConiferMesh { std::vector<float> v; std::vector<uint16_t> idx; int count() const { return (int)idx.size(); } };

// v26 LITE TREES: needle / leaf cards (flag 1.x conifer needles, 3.x leaves) are thinned to a fraction and each kept card is grown, so the crown keeps the same coverage with far fewer triangles.
// Bark (flag 2) and solid shapes (flag 0) are untouched. Only heavy meshes are thinned; small ones stay as they were. Deterministic (same trees every launch).
inline void thinForBudget(ConiferMesh& m){
    const size_t tris = m.idx.size() / 3; const float keep = tris > 4000 ? 0.26f : (tris > 1500 ? 0.45f : 1.0f); if (keep >= 0.999f) return;
    const float grow = 0.97f / std::sqrt(keep);                                             // coverage stays about the same (a little thinner so it does not get heavy)
    auto isCard = [&](size_t i){ if (i + 5 >= m.idx.size()) return false; const uint16_t* t = &m.idx[i];
        if (!(t[1] == t[3] && t[2] == t[5])) return false; const float f = m.v[(size_t)t[0] * 12 + 11]; return (f >= 0.9f && f < 1.99f) || (f >= 2.99f && f < 4.0f); };
    std::vector<uint16_t> out; out.reserve(m.idx.size()); uint32_t h = 2166136261u; int q = 0;
    for (size_t i = 0; i < m.idx.size();){
        if (isCard(i)){
            h = (h ^ (uint32_t)(q++)) * 16777619u; const float r = (float)((h >> 8) & 0xFFFF) / 65536.f;
            const float f0 = m.v[(size_t)m.idx[i] * 12 + 11];
            if (f0 > 3.19f && f0 < 3.21f){   // single green cherry leaf cards -> ONE alpha-tested cluster card per 4 leaves (flag 3.24: the shader cuts 2 x 2 maple leaves out of it, like the maple model)
                if (r < 0.25f){ const uint16_t* t = &m.idx[i]; const uint16_t vs[4] = {t[0], t[1], t[2], t[4]}; float P[4][3]; for (int k = 0; k < 4; k++) for (int a = 0; a < 3; a++) P[k][a] = m.v[(size_t)vs[k] * 12 + a];
                    float sd[3], ax[3], c[3]; float L = 0, Wd = 0; for (int a = 0; a < 3; a++){ sd[a] = P[1][a] - P[0][a]; ax[a] = 0.5f * (P[2][a] + P[3][a] - P[0][a] - P[1][a]); c[a] = 0.25f * (P[0][a] + P[1][a] + P[2][a] + P[3][a]); Wd += sd[a]*sd[a]; L += ax[a]*ax[a]; }
                    Wd = std::sqrt(Wd) + 1e-6f; L = std::sqrt(L) + 1e-6f; for (int a = 0; a < 3; a++){ sd[a] /= Wd; ax[a] /= L; }
                    const float h = 0.85f * L; const float us[4][2] = {{-1.f, 0.f}, {1.f, 0.f}, {-1.f, 1.f}, {1.f, 1.f}}, sx[4] = {-1.f, 1.f, -1.f, 1.f}, sz[4] = {-1.f, -1.f, 1.f, 1.f};
                    for (int k = 0; k < 4; k++){ float* v = &m.v[(size_t)vs[k] * 12]; for (int a = 0; a < 3; a++) v[a] = c[a] + sd[a] * h * sx[k] + ax[a] * h * sz[k]; v[9] = us[k][0]; v[10] = us[k][1]; v[11] = 3.24f; }
                    out.insert(out.end(), t, t + 6); }
                i += 6; continue;
            }
            if (r < keep){ const uint16_t* t = &m.idx[i]; const uint16_t vs[4] = {t[0], t[1], t[2], t[4]}; float c[3] = {0, 0, 0};
                for (int k = 0; k < 4; k++) for (int a = 0; a < 3; a++) c[a] += m.v[(size_t)vs[k] * 12 + a] * 0.25f;
                for (int k = 0; k < 4; k++) for (int a = 0; a < 3; a++){ float& x = m.v[(size_t)vs[k] * 12 + a]; x = c[a] + (x - c[a]) * grow; }
                out.insert(out.end(), t, t + 6); }
            i += 6;
        } else { out.push_back(m.idx[i]); out.push_back(m.idx[i + 1]); out.push_back(m.idx[i + 2]); i += 3; }
    }
    m.idx.swap(out);       // vertices of dropped cards stay in the buffer (a few KB) - only the index list shrinks
}

// species 5 = Sycamore maple (Acer pseudoplatanus), species 6 = Rowan (Sorbus aucuparia, smaller + airier, silvery bark, clusters of red berries): the BROADLEAF species. A thick grey-brown trunk with a few limbs carries a wide, rounded crown made of
// overlapping lumpy domes (flag 0, so the shader gives them the same leaf-clump shading as the conifer cores). Fresh mid-green, brighter on top, dark underneath.
// detail 3 = close-up, 2 = middle distance, 1 = far / low quality. Same 12-float vertex layout and 16 m unit height as the conifers.
// SYCAMORE MAPLE leaf clusters (v285): instead of ~2000 single leaf quads (4000 triangles) the maple crown is built from far fewer CLUSTER cards. One card = G x G leaves: the fragment
// shader (CO_FS, flag 3.24 = 2 x 2 leaves, 3.26 = 3 x 3 leaves) cuts a whole group of maple leaves out of the card, each with its own position, turn, size and tone.
// Same crown, same leaf count and leaf size, a fraction of the triangles. MAPLE_CLUSTER 0 = the old single-leaf quads (kept for comparison).
#ifndef MAPLE_CLUSTER
#define MAPLE_CLUSTER 1
#endif
#ifndef MAPLE_SEEDOFF
#define MAPLE_SEEDOFF 0     // test only: shifts the random seed (to measure how much two different random crowns of the SAME model differ)
#endif
#ifndef MAPLE_RSHRINK
#define MAPLE_RSHRINK 0.15f   // 0..1: pull the cards towards the crown centre by this fraction of half a card, so the flat cards do not bulge out of the dome
#endif
#ifndef MAPLE_G0
#define MAPLE_G0 4      // close model (detail 3): leaves per card side
#endif
#ifndef MAPLE_G1
#define MAPLE_G1 4      // middle-distance model (detail 2)
#endif
inline void buildBroadleaf(ConiferMesh& m, int detail, int species){
    const bool rw = false /* rowan mesh deleted: species 6 is a texture card now */, ch = species == 7, aspen = species == 17;   // ch = CHERRY BLOSSOM: wide spreading crown of pink florets on dark limbs
    const float base[3] = {ch ? 0.97f : (rw ? 0.19f : (aspen ? 0.30f : 0.150f)), ch ? 0.58f : (rw ? 0.37f : (aspen ? 0.43f : 0.340f)), ch ? 0.72f : (rw ? 0.09f : (aspen ? 0.22f : 0.075f))}, bk[3] = {ch ? 0.20f : (rw ? 0.42f : (aspen ? 0.68f : 0.27f)), ch ? 0.14f : (rw ? 0.38f : (aspen ? 0.66f : 0.22f)), ch ? 0.12f : (rw ? 0.34f : (aspen ? 0.61f : 0.17f))};
    auto push = [&](float x, float y, float z, float nx, float ny, float nz, const float* col, float c, float fl){
        const float l = std::sqrt(nx*nx + ny*ny + nz*nz) + 1e-6f; const float a[12] = {x, y, z, nx/l, ny/l, nz/l, col[0]*c, col[1]*c, col[2]*c, 0.f, 0.f, fl};
        m.v.insert(m.v.end(), a, a + 12); return (uint16_t)(m.v.size() / 12 - 1); };
    uint32_t seed = 9001u + (uint32_t)species * 131u + (uint32_t)MAPLE_SEEDOFF; auto rnd = [&]{ seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.f; };
    // a tapered prism from p0 (radius r0) to p1 (radius r1): trunk and limbs
    auto prism = [&](const float* p0, float r0, const float* p1, float r1, int n){
        float u[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}; const float ul = std::sqrt(u[0]*u[0] + u[1]*u[1] + u[2]*u[2]) + 1e-6f; for (int k = 0; k < 3; k++) u[k] /= ul;
        const float hp[3] = {std::fabs(u[1]) < 0.9f ? 0.f : 1.f, std::fabs(u[1]) < 0.9f ? 1.f : 0.f, 0.f};
        float e1[3] = {u[1]*hp[2] - u[2]*hp[1], u[2]*hp[0] - u[0]*hp[2], u[0]*hp[1] - u[1]*hp[0]}; const float el = std::sqrt(e1[0]*e1[0] + e1[1]*e1[1] + e1[2]*e1[2]) + 1e-6f; for (int k = 0; k < 3; k++) e1[k] /= el;
        const float e2[3] = {u[1]*e1[2] - u[2]*e1[1], u[2]*e1[0] - u[0]*e1[2], u[0]*e1[1] - u[1]*e1[0]};
        for (int j = 0; j < n; j++){
            const float a0 = j * 6.2831853f / n, a1 = (j + 1) * 6.2831853f / n, am = (a0 + a1) * 0.5f;
            float d0[3], d1[3], dm[3]; for (int k = 0; k < 3; k++){ d0[k] = e1[k]*std::cos(a0) + e2[k]*std::sin(a0); d1[k] = e1[k]*std::cos(a1) + e2[k]*std::sin(a1); dm[k] = e1[k]*std::cos(am) + e2[k]*std::sin(am); }
            const uint16_t a = push(p0[0] + d0[0]*r0, p0[1] + d0[1]*r0, p0[2] + d0[2]*r0, dm[0], dm[1], dm[2], bk, 1.f, 2.f), b = push(p0[0] + d1[0]*r0, p0[1] + d1[1]*r0, p0[2] + d1[2]*r0, dm[0], dm[1], dm[2], bk, 1.f, 2.f),
                           c = push(p1[0] + d0[0]*r1, p1[1] + d0[1]*r1, p1[2] + d0[2]*r1, dm[0], dm[1], dm[2], bk, 0.9f, 2.f), d = push(p1[0] + d1[0]*r1, p1[1] + d1[1]*r1, p1[2] + d1[2]*r1, dm[0], dm[1], dm[2], bk, 0.9f, 2.f);
            const uint16_t t[6] = {a, b, c, b, d, c}; m.idx.insert(m.idx.end(), t, t + 6);
        }
    };
    struct Blob { float x, y, z, R; }; Blob B[8]; int nb = 0;
    if (ch){ B[nb++] = {0.f, 8.6f, 0.f, 6.2f}; B[nb++] = {0.3f, 11.0f, -0.2f, 3.8f}; } else if (aspen){ B[nb++] = {0.f, 12.2f, 0.f, 2.35f}; B[nb++] = {0.15f, 15.0f, -0.12f, 1.85f}; } else {
    B[nb++] = {0.f, rw ? 9.4f : 10.6f, 0.f, rw ? 3.3f : 4.5f}; B[nb++] = {0.3f, rw ? 11.6f : 13.3f, -0.2f, rw ? 2.3f : 3.1f}; }                            // main dome + top
    for (int k = 0; k < 6; k++){ const float a = k * 1.0471976f + 0.4f * rnd(), dist = ch ? 5.6f + 1.6f * rnd() : (aspen ? 1.45f + 0.65f * rnd() : (rw ? 2.2f : 3.0f) + (rw ? 0.4f : 0.5f) * rnd());   // six side domes round the middle
        B[nb++] = {std::cos(a) * dist, ch ? 7.0f + 2.2f * rnd() : (aspen ? 10.0f + 3.0f * rnd() : (rw ? 7.6f : 8.5f) + (rw ? 2.0f : 2.2f) * rnd()), std::sin(a) * dist, ch ? 3.4f + 0.9f * rnd() : (aspen ? 1.45f + 0.65f * rnd() : (rw ? 2.0f : 2.8f) + (rw ? 0.5f : 0.7f) * rnd())}; }
    // trunk + limbs
    { const float p0[3] = {0.f, -3.f, 0.f}, p1[3] = {0.f, ch ? 8.0f : (aspen ? 14.0f : (rw ? 9.0f : 10.5f)), 0.f}; prism(p0, ch ? 0.62f : (aspen ? 0.34f : (rw ? 0.42f : 0.60f)), p1, ch ? 0.26f : (aspen ? 0.12f : (rw ? 0.16f : 0.22f)), detail >= 2 ? 6 : 5); }
    if (detail >= 2) for (int k = 1; k < nb; k += 1){ const float p0[3] = {0.f, ch ? 3.6f + 0.45f * k : (rw ? 4.2f : 4.8f) + 0.35f * k, 0.f}, p1[3] = {B[k].x * (ch ? 0.80f : 0.62f), B[k].y - 1.3f, B[k].z * (ch ? 0.80f : 0.62f)}; if (ch){ const float md[3] = {p0[0] + (p1[0] - p0[0]) * 0.30f + (rnd() - 0.5f) * 0.6f, p0[1] + (p1[1] - p0[1]) * 0.72f, p0[2] + (p1[2] - p0[2]) * 0.30f + (rnd() - 0.5f) * 0.6f}; prism(p0, 0.34f, md, 0.20f, 4); prism(md, 0.20f, p1, 0.10f, 4); } else prism(p0, ch ? 0.30f : 0.24f, p1, 0.11f, 4); }
    // crown domes
    const int nLon = detail >= 3 ? 12 : (detail == 2 ? 9 : 6), nLat = detail >= 3 ? 7 : (detail == 2 ? 5 : 3);
    for (int b = 1; detail <= 1 && b < nb; b++){   // far/cheap model only: b = 0 (the solid inner dome) is skipped: only the outer leaf clusters remain
        const float tone = (0.88f + 0.26f * rnd()) * (0.92f + 0.016f * (B[b].y - 8.f));                   // higher domes a little lighter
        std::vector<float> lump((size_t)(nLat + 1) * nLon); for (int j = 0; j <= nLat; j++) for (int i = 0; i < nLon; i++) lump[(size_t)j*nLon + i] = (j == 0 || j == nLat) ? -1.f : 0.80f + 0.36f * rnd();
        const float poleLo = 0.86f + 0.2f * rnd(), poleHi = 0.90f + 0.2f * rnd();
        const uint16_t first = (uint16_t)(m.v.size() / 12);
        for (int j = 0; j <= nLat; j++){
            const float ph = -1.5707963f + 3.1415927f * j / nLat;
            for (int i = 0; i <= nLon; i++){
                const float th = 6.2831853f * i / nLon; const int im = i % nLon;
                float lp = lump[(size_t)j*nLon + im]; if (lp < 0.f) lp = (j == 0) ? poleLo : poleHi;
                const float dx = std::cos(ph) * std::cos(th), dy = std::sin(ph), dz = std::cos(ph) * std::sin(th);
                const float R = B[b].R * lp;
                push(B[b].x + dx*R, B[b].y + dy*R*0.82f, B[b].z + dz*R, dx, dy + 0.25f, dz, base, tone * (0.52f + 0.62f * (dy * 0.5f + 0.5f)), 0.f);
            }
        }
        for (int j = 0; j < nLat; j++) for (int i = 0; i < nLon; i++){
            const uint16_t a = (uint16_t)(first + j * (nLon + 1) + i), b2 = (uint16_t)(a + 1), c = (uint16_t)(a + nLon + 1), d = (uint16_t)(c + 1);
            const uint16_t t[6] = {a, b2, c, b2, d, c}; m.idx.insert(m.idx.end(), t, t + 6);
        }
    }

    if (detail >= 2){   // ---- REAL LEAVES: hundreds of individual leaf cards (flag 3: the shader cuts the maple/rowan leaf shape + veins out of each card) on twigs, no solid domes ----
        auto pushL = [&](const float* P, const float* nrm, const float* col, float c, float u, float v, float flag = -1.f){
            const float a[12] = {P[0], P[1], P[2], nrm[0], nrm[1], nrm[2], col[0]*c, col[1]*c, col[2]*c, u, v, flag > 0.f ? flag : ((rw || ch) ? 3.f : 3.2f)};
            m.v.insert(m.v.end(), a, a + 12); return (uint16_t)(m.v.size() / 12 - 1); };
        auto nrmz = [](float* v){ const float l = std::sqrt(v[0]*v[0] + v[1]*v[1] + v[2]*v[2]) + 1e-6f; v[0] /= l; v[1] /= l; v[2] /= l; };
        const float per = (detail >= 3 ? 30.f : 13.f) * (ch ? 1.25f : 1.f), lenS = detail >= 3 ? 1.0f : 1.45f;
        for (int b = 1; b < nb; b++){
            const float* C = &B[b].x;   // x, y, z, R
            if (detail >= 3) for (int t = 0; t < 4; t++){   // fine twigs from the limb tip out into the crown
                const float a = rnd() * 6.2831853f, dy = -0.3f + 0.9f * rnd(), cr = std::sqrt(1.f - dy*dy), rr = 0.78f * B[b].R;
                const float p0[3] = {B[b].x * 0.62f, B[b].y - 1.3f, B[b].z * 0.62f}, p1[3] = {B[b].x + std::cos(a)*cr*rr, B[b].y + dy*rr*0.82f, B[b].z + std::sin(a)*cr*rr};
                prism(p0, 0.10f, p1, 0.025f, 3);
            }
            const bool cluster = MAPLE_CLUSTER && !rw && !ch && !aspen; const int G = detail >= 3 ? MAPLE_G0 : MAPLE_G1;
            const int nl = (int)(per * B[b].R * B[b].R), nIter = cluster ? std::max(1, (nl + G * G / 2) / (G * G)) : nl;       // cluster: one card replaces G x G leaves
            for (int i = 0; i < nIter; i++){
                float o[3]; { const float a = rnd() * 6.2831853f, dy = -0.80f + 1.75f * rnd(), cr = std::sqrt(std::max(0.f, 1.f - dy*dy)); o[0] = std::cos(a)*cr; o[1] = dy; o[2] = std::sin(a)*cr; }
                const float rad = 0.58f + 0.42f * std::sqrt(rnd());                              // more leaves on the outside, some inside
                const float radS = cluster ? std::max(0.30f, rad - MAPLE_RSHRINK * 0.5f * G * 1.05f * lenS / B[b].R) : rad;        // cluster cards sit a little deeper in the dome
                const float P[3] = {B[b].x + o[0]*B[b].R*radS, B[b].y + o[1]*B[b].R*radS*0.82f, B[b].z + o[2]*B[b].R*radS};
                float nl3[3] = {o[0] + 0.55f*(rnd()-0.5f), o[1] + 0.35f + 0.55f*(rnd()-0.5f), o[2] + 0.55f*(rnd()-0.5f)}; nrmz(nl3);
                float ax[3] = {rnd()-0.5f, rnd()-0.5f - 0.18f, rnd()-0.5f}; const float dn = ax[0]*nl3[0] + ax[1]*nl3[1] + ax[2]*nl3[2];
                for (int k = 0; k < 3; k++) ax[k] -= nl3[k]*dn; nrmz(ax);
                const float sd[3] = {nl3[1]*ax[2] - nl3[2]*ax[1], nl3[2]*ax[0] - nl3[0]*ax[2], nl3[0]*ax[1] - nl3[1]*ax[0]};
                float len = (0.75f + 0.55f * rnd()) * lenS * (rw ? 0.80f : 1.f), hw = len * (rw ? 0.34f : 0.52f);
                float bOff = 0.15f; if (cluster){ len = G * 1.05f * lenS; hw = len * 0.5f; bOff = 0.5f; }                  // a square card of G x G leaf cells, centred on P
                const float B0[3] = {P[0] - ax[0]*len*bOff, P[1] - ax[1]*len*bOff, P[2] - ax[2]*len*bOff};
                const float sh = (0.80f + 0.30f * rnd()) * (0.60f + 0.55f * ((rad - 0.58f) / 0.42f)) * (0.80f + 0.40f * (nl3[1] * 0.5f + 0.5f));   // inner leaves in shade, upper faces lit
                float col[3] = {base[0], base[1], base[2]}; const float yel = (!ch && !cluster && rnd() < 0.12f) ? 1.f : 0.f;   // (cluster cards: the shader tints single leaves yellow) col[0] *= 1.f + 0.9f*yel; col[1] *= 1.f + 0.25f*yel; if (ch){ const float w = rnd(); col[1] *= 0.85f + 0.35f * w; col[2] *= 0.92f + 0.12f * w; }
                float ln[3] = {o[0]*0.7f, o[1]*0.7f + 0.5f, o[2]*0.7f}; nrmz(ln);                        // soft crown-shape lighting normal
                const float e[4][3] = {{B0[0] - sd[0]*hw, B0[1] - sd[1]*hw, B0[2] - sd[2]*hw}, {B0[0] + sd[0]*hw, B0[1] + sd[1]*hw, B0[2] + sd[2]*hw},
                                       {B0[0] + ax[0]*len - sd[0]*hw, B0[1] + ax[1]*len - sd[1]*hw, B0[2] + ax[2]*len - sd[2]*hw}, {B0[0] + ax[0]*len + sd[0]*hw, B0[1] + ax[1]*len + sd[1]*hw, B0[2] + ax[2]*len + sd[2]*hw}};
                const float fl = aspen ? 3.35f : (cluster ? (G >= 4 ? 3.28f : (G >= 3 ? 3.26f : 3.24f)) : -1.f);
                const uint16_t q0 = pushL(e[0], ln, col, sh, -1.f, 0.f, fl), q1 = pushL(e[1], ln, col, sh, 1.f, 0.f, fl), q2 = pushL(e[2], ln, col, sh, -1.f, 1.f, fl), q3 = pushL(e[3], ln, col, sh, 1.f, 1.f, fl);
                const uint16_t t[6] = {q0, q1, q2, q1, q3, q2}; m.idx.insert(m.idx.end(), t, t + 6);
            }
            (void)C;
        }
    }
    if (false && rw && detail >= 2){   // v556: red berry bunches removed on both maps
        const float red[3] = {0.80f, 0.12f, 0.07f};
        for (int k = 0; k < 16; k++){
            const Blob& bl = B[1 + (int)(rnd() * (nb - 1)) % (nb - 1)]; const float a = rnd() * 6.2831853f, dy = -0.15f + 0.85f * rnd(), cr = std::sqrt(1.f - dy*dy);
            const float cx = bl.x + std::cos(a) * cr * bl.R * 1.10f, cy = bl.y + dy * bl.R * 0.84f, cz = bl.z + std::sin(a) * cr * bl.R * 1.10f, br = 0.34f + 0.12f * rnd();
            const uint16_t first = (uint16_t)(m.v.size() / 12); const int bLon = 5, bLat = 3;
            for (int j = 0; j <= bLat; j++){ const float ph = -1.5707963f + 3.1415927f * j / bLat;
                for (int i = 0; i <= bLon; i++){ const float th = 6.2831853f * i / bLon; const float dx = std::cos(ph) * std::cos(th), ey = std::sin(ph), dz = std::cos(ph) * std::sin(th);
                    push(cx + dx*br, cy + ey*br, cz + dz*br, dx, ey + 0.2f, dz, red, 0.75f + 0.45f * (ey * 0.5f + 0.5f), 0.f); } }
            for (int j = 0; j < bLat; j++) for (int i = 0; i < bLon; i++){
                const uint16_t a0 = (uint16_t)(first + j * (bLon + 1) + i), b0 = (uint16_t)(a0 + 1), c0 = (uint16_t)(a0 + bLon + 1), d0 = (uint16_t)(c0 + 1);
                const uint16_t t[6] = {a0, b0, c0, b0, d0, c0}; m.idx.insert(m.idx.end(), t, t + 6); }
        }
    }
}


// ======================= CHERRY BLOSSOM TREE (species 7) - its own model =======================
// Short thick trunk that forks into 5 spreading limbs; every limb branches again and again (4 levels, curved, drooping twigs); blossom clusters (pink floret cards)
// sit along the twigs and at every tip, so the crown follows the branches like a real flowering cherry. detail 3 = close-up, 2 = middle, 1 = far.
static const float CHERRY_TALL = 1.15f;   // cherry trees are stretched upwards (taller trunk + crown), width unchanged
inline void buildCherry(ConiferMesh& m, int detail, int variant = 0){
    // v279: 4 different branch structures (variant 0..3): each has its own random seed, number of main limbs, limb length, trunk lean and twig wobble, so the avenue is no longer a row of identical copies
    static const uint32_t V_SEED[4] = {7331u, 91823u, 4417u, 66601u}; static const int V_LIMBS[4] = {4, 5, 4, 6};
    static const float V_LEN[4] = {10.0f, 9.0f, 11.5f, 8.5f}, V_WOB[4] = {1.00f, 1.30f, 0.85f, 1.45f}, V_TX[4] = {0.25f, -0.35f, 0.10f, 0.40f}, V_TZ[4] = {0.10f, 0.30f, -0.25f, -0.10f}, V_EL[4] = {0.95f, 0.80f, 1.10f, 0.72f}, V_AN[4] = {0.50f, 0.62f, 0.42f, 0.70f};
    // v288: variants 0..3 keep the hand-picked tables; variants 4..9 get their own limb count / length / lean / wobble from a hash of the variant number
    float vLen, vWob, vTx, vTz, vEl, vAn; int vLimbs; uint32_t vSeed;
    if (variant < 4){ vLen = V_LEN[variant]; vWob = V_WOB[variant]; vTx = V_TX[variant]; vTz = V_TZ[variant]; vEl = V_EL[variant]; vAn = V_AN[variant]; vLimbs = V_LIMBS[variant]; vSeed = V_SEED[variant]; }
    else { uint32_t h = (uint32_t)variant * 2654435761u + 12345u; auto hf = [&](){ h = h * 1664525u + 1013904223u; return (float)(h >> 8) / 16777216.f; };
           vSeed = 1000u + (uint32_t)variant * 7919u; vLimbs = 4 + (int)(hf() * 3.f); vLen = 8.0f + 4.0f * hf(); vWob = 0.85f + 0.65f * hf(); vTx = (hf() - 0.5f) * 1.6f; vTz = (hf() - 0.5f) * 1.2f; vEl = 0.78f + 0.40f * hf(); vAn = 0.42f + 0.30f * hf(); }
    const float wobK = vWob;
    const float bk[3] = {0.24f, 0.17f, 0.15f}, pk[3] = {0.99f, 0.78f, 0.86f};   // dark grey-brown wood, pale soft pink blossom
    uint32_t seed = vSeed; auto rnd = [&]{ seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.f; };
    auto nrmz = [](float* a){ const float l = std::sqrt(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]) + 1e-6f; a[0] /= l; a[1] /= l; a[2] /= l; };
    auto push = [&](const float* P, const float* N, const float* col, float c, float u, float v, float fl){
        const float a[12] = {P[0], P[1] * CHERRY_TALL, P[2], N[0], N[1], N[2], col[0]*c, col[1]*c, col[2]*c, u, v, fl};
        m.v.insert(m.v.end(), a, a + 12); return (uint16_t)(m.v.size() / 12 - 1); };
    auto prism = [&](const float* p0, float r0, const float* p1, float r1, int n){
        float u[3] = {p1[0] - p0[0], p1[1] - p0[1], p1[2] - p0[2]}; nrmz(u);
        const float h[3] = {std::fabs(u[1]) < 0.9f ? 0.f : 1.f, std::fabs(u[1]) < 0.9f ? 1.f : 0.f, 0.f};
        float e1[3] = {u[1]*h[2] - u[2]*h[1], u[2]*h[0] - u[0]*h[2], u[0]*h[1] - u[1]*h[0]}; nrmz(e1);
        const float e2[3] = {u[1]*e1[2] - u[2]*e1[1], u[2]*e1[0] - u[0]*e1[2], u[0]*e1[1] - u[1]*e1[0]};
        const uint16_t first = (uint16_t)(m.v.size() / 12);
        for (int j = 0; j <= n; j++){
            const float a = j * 6.2831853f / n; const float d[3] = {e1[0]*std::cos(a) + e2[0]*std::sin(a), e1[1]*std::cos(a) + e2[1]*std::sin(a), e1[2]*std::cos(a) + e2[2]*std::sin(a)};
            const float A[3] = {p0[0] + d[0]*r0, p0[1] + d[1]*r0, p0[2] + d[2]*r0}, B[3] = {p1[0] + d[0]*r1, p1[1] + d[1]*r1, p1[2] + d[2]*r1};
            push(A, d, bk, 1.f, 0.f, 0.f, 2.f); push(B, d, bk, 0.9f, 0.f, 0.f, 2.f);
        }
        for (int j = 0; j < n; j++){ const uint16_t a = (uint16_t)(first + 2*j), b = (uint16_t)(a + 1), c = (uint16_t)(a + 2), d = (uint16_t)(a + 3); const uint16_t t[6] = {a, b, c, b, d, c}; m.idx.insert(m.idx.end(), t, t + 6); }
    };
    const float cardLen = detail >= 3 ? 1.15f : (detail == 2 ? 1.60f : 2.3f);   // bigger cards: dense, almost continuous pink canopy like a real flowering cherry avenue
    auto card = [&](const float* P, const float* on){      // one flower card (the shader draws pink florets inside it)
        if (m.v.size() / 12 > 60000) return;
        float ax[3] = {rnd() - 0.5f, rnd() - 0.85f, rnd() - 0.5f}; nrmz(ax);   // v289: cards hang down
        float sd[3] = {on[1]*ax[2] - on[2]*ax[1], on[2]*ax[0] - on[0]*ax[2], on[0]*ax[1] - on[1]*ax[0]}; const float sl = std::sqrt(sd[0]*sd[0] + sd[1]*sd[1] + sd[2]*sd[2]); if (sl < 0.05f) return; nrmz(sd);
        const float len = cardLen * (0.8f + 0.5f * rnd()), hw = len * 0.55f, w = rnd();
        const float col[3] = {pk[0], pk[1] * (0.85f + 0.35f * w), pk[2] * (0.92f + 0.12f * w)}, sh = 0.82f + 0.32f * rnd() * (0.6f + 0.5f * (on[1] * 0.5f + 0.5f));
        const float B0[3] = {P[0] - ax[0]*len*0.15f, P[1] - ax[1]*len*0.15f, P[2] - ax[2]*len*0.15f};
        const float e[4][3] = {{B0[0] - sd[0]*hw, B0[1] - sd[1]*hw, B0[2] - sd[2]*hw}, {B0[0] + sd[0]*hw, B0[1] + sd[1]*hw, B0[2] + sd[2]*hw},
                               {B0[0] + ax[0]*len - sd[0]*hw, B0[1] + ax[1]*len - sd[1]*hw, B0[2] + ax[2]*len - sd[2]*hw}, {B0[0] + ax[0]*len + sd[0]*hw, B0[1] + ax[1]*len + sd[1]*hw, B0[2] + ax[2]*len + sd[2]*hw}};
        const uint16_t q0 = push(e[0], on, col, sh, -1.f, 0.f, 3.f), q1 = push(e[1], on, col, sh, 1.f, 0.f, 3.f), q2 = push(e[2], on, col, sh, -1.f, 1.f, 3.f), q3 = push(e[3], on, col, sh, 1.f, 1.f, 3.f);
        const uint16_t t[6] = {q0, q1, q2, q1, q3, q2}; m.idx.insert(m.idx.end(), t, t + 6);
    };
    // Individual cherry leaves: narrow blades attached around each blossom cluster.
    auto leafCard = [&](const float* P, const float* on){
        if (m.v.size() / 12 > 60000) return;
        float ax[3] = {on[0]*0.35f+(rnd()-0.5f)*0.35f, -0.25f-rnd()*0.35f, on[2]*0.35f+(rnd()-0.5f)*0.35f}; nrmz(ax);
        float sd[3] = {on[1]*ax[2]-on[2]*ax[1], on[2]*ax[0]-on[0]*ax[2], on[0]*ax[1]-on[1]*ax[0]}; nrmz(sd);
        const float len=0.48f+0.30f*rnd(), hw=len*(0.25f+0.05f*rnd());
        const float B[3]={P[0]-ax[0]*len*0.12f,P[1]-ax[1]*len*0.12f,P[2]-ax[2]*len*0.12f};
        const float q[4][3]={{B[0]-sd[0]*hw,B[1]-sd[1]*hw,B[2]-sd[2]*hw},{B[0]+sd[0]*hw,B[1]+sd[1]*hw,B[2]+sd[2]*hw},{B[0]+ax[0]*len-sd[0]*hw*0.10f,B[1]+ax[1]*len-sd[1]*hw*0.10f,B[2]+ax[2]*len-sd[2]*hw*0.10f},{B[0]+ax[0]*len+sd[0]*hw*0.10f,B[1]+ax[1]*len+sd[1]*hw*0.10f,B[2]+ax[2]*len+sd[2]*hw*0.10f}};
        const float greens[3][3]={{0.34f,0.49f,0.20f},{0.48f,0.61f,0.25f},{0.43f,0.35f,0.20f}}; const float* c=greens[(int)(rnd()*3.f)]; const float sh=0.88f+0.24f*rnd();
        uint16_t a=push(q[0],on,c,sh,-1.f,0.f,3.20f), b=push(q[1],on,c,sh,1.f,0.f,3.20f), d=push(q[2],on,c,sh,-0.04f,1.f,3.20f), e=push(q[3],on,c,sh,0.04f,1.f,3.20f);
        const uint16_t ix[6]={a,b,d,b,e,d}; m.idx.insert(m.idx.end(),ix,ix+6);
    };
    auto cluster = [&](const float* P, int n, float spread){
        for (int i = 0; i < n; i++){ float o[3] = {rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f}; nrmz(o); const float k = spread * (0.25f + 0.75f * rnd());
            const float Q[3] = {P[0] + o[0]*k, P[1] + o[1]*k, P[2] + o[2]*k}; float on[3] = {o[0], o[1] + 0.35f, o[2]}; nrmz(on); card(Q, on);
            const int nl = detail >= 3 ? 2 : 1; for (int j = 0; j < nl; j++){ float lo[3] = {o[0] + (rnd()-0.5f)*0.7f, o[1] + 0.15f, o[2] + (rnd()-0.5f)*0.7f}; nrmz(lo); leafCard(Q, lo); } }
    };
    const int maxDepth = detail >= 3 ? 4 : (detail == 2 ? 3 : 2), nS = detail >= 3 ? 4 : (detail == 2 ? 3 : 2), sides = detail >= 3 ? 6 : (detail == 2 ? 5 : 4);   // round, smooth tubes
    const int tipCards = detail >= 3 ? 7 : (detail == 2 ? 5 : 3), nodeCards = detail >= 2 ? 2 : 1;   // denser blossom canopy like the supplied cherry-avenue reference; branch structure remains visible through small natural gaps
    // v290: branches like the Forza Horizon 6 cherry tree: every limb sweeps in its own smooth S-curve (a slowly turning bend, not random jitter),
    //       side branches leave from the MIDDLE of a limb at wide Y-angles (not only from its tip), thick limbs taper slowly, the outer twigs weep downwards
    std::function<void(const float*, const float*, float, float, int)> grow;
    auto side = [&](const float* P, const float* d, float len, float r, int depth){
        const float az = rnd() * 6.2831853f, an = 0.80f + (vAn - 0.50f) * 0.6f + 0.55f * rnd();
        float h[3] = {std::fabs(d[1]) < 0.9f ? 0.f : 1.f, std::fabs(d[1]) < 0.9f ? 1.f : 0.f, 0.f};
        float e1[3] = {d[1]*h[2] - d[2]*h[1], d[2]*h[0] - d[0]*h[2], d[0]*h[1] - d[1]*h[0]}; nrmz(e1);
        const float e2[3] = {d[1]*e1[2] - d[2]*e1[1], d[2]*e1[0] - d[0]*e1[2], d[0]*e1[1] - d[1]*e1[0]};
        float nd[3]; for (int c = 0; c < 3; c++) nd[c] = d[c] * std::cos(an) + (e1[c] * std::cos(az) + e2[c] * std::sin(az)) * std::sin(an); nd[1] += 0.04f; nrmz(nd);
        grow(P, nd, len, r, depth);
    };
    grow = [&](const float* P0, const float* d0, float len, float r0, int depth){
        float P[3] = {P0[0], P0[1], P0[2]}, d[3] = {d0[0], d0[1], d0[2]}; float r = r0;
        const int ns = depth <= 1 ? nS + 2 : nS, midAt = ns / 2;
        float ph = rnd() * 6.2831853f; const float dph = (0.65f + 0.55f * rnd()) * (rnd() < 0.5f ? -1.f : 1.f);   // this branch's own curl direction + speed
        for (int s = 0; s < ns; s++){
            const float wob = (depth >= 2 ? 0.36f : 0.30f) * wobK; ph += dph;
            d[0] += std::cos(ph) * wob * 0.85f + (rnd() - 0.5f) * wob * 0.40f; d[2] += std::sin(ph) * wob * 0.85f + (rnd() - 0.5f) * wob * 0.40f;
            d[1] += (depth >= 3 ? -0.07f : (depth == 2 ? -0.02f : (depth == 1 ? 0.07f : 0.08f))) + (rnd() - 0.5f) * 0.10f; if (P[1] < 4.2f) d[1] += 0.35f; nrmz(d);
            const float sl = len / ns; const float Q[3] = {P[0] + d[0]*sl, P[1] + d[1]*sl, P[2] + d[2]*sl}; const float r1 = r * (depth <= 1 ? 0.94f : 0.86f);
            prism(P, r, Q, r1, sides); P[0] = Q[0]; P[1] = Q[1]; P[2] = Q[2]; r = r1;
            if (depth >= 2 && nodeCards && rnd() < 0.78f) cluster(P, nodeCards, 1.05f);
            if (depth <= 2 && depth < maxDepth && s == midAt) side(P, d, len * 0.60f, r * 0.64f, depth + 1);        // a side branch from the middle of the limb
        }
        if (depth >= maxDepth){ cluster(P, tipCards, 1.30f); return; }
        { float dl[3] = {d[0], d[1], d[2]}; grow(P, dl, len * 0.80f, r * 0.84f, depth + 1); }                           // the limb carries on
        for (int k = 0; k < (depth <= 1 ? 2 : 1); k++) side(P, d, len * 0.62f, r * 0.62f, depth + 1);                  // and forks at the tip
    };
    // Natural cherry framework: one tapered, gently leaning trunk; scaffold limbs
    // emerge at staggered heights and sweep outward rather than forming a radial star.
    {
      float trunk[8][3]; float trunkR[8];
      float P[3] = {0.f, -3.f, 0.f};
      float d[3] = {vTx * 0.48f, 1.f, vTz * 0.48f}; nrmz(d);
      float r = 0.88f;
      const int nT = 7;
      trunk[0][0] = P[0]; trunk[0][1] = P[1]; trunk[0][2] = P[2]; trunkR[0] = r;
      for (int k = 0; k < nT; k++){
          const float bend = 0.10f + 0.12f * std::sin(k * 0.83f + vTx * 2.0f);
          d[0] += bend * (k % 2 ? -0.55f : 0.75f) + (rnd()-0.5f)*0.08f;
          d[2] += 0.11f * std::cos(k * 0.91f + vTz * 2.0f) + (rnd()-0.5f)*0.08f;
          d[1] = 1.f; nrmz(d);
          const float sl = 1.32f;
          const float Q[3] = {P[0] + d[0]*sl, P[1] + d[1]*sl, P[2] + d[2]*sl};
          const float r1 = r * (k < 2 ? 0.91f : 0.86f);
          prism(P, r, Q, r1, detail >= 2 ? 7 : 5);
          P[0]=Q[0]; P[1]=Q[1]; P[2]=Q[2]; r=r1;
          trunk[k+1][0]=P[0]; trunk[k+1][1]=P[1]; trunk[k+1][2]=P[2]; trunkR[k+1]=r;
      }
      const int nLimb = std::max(4, std::min(6, vLimbs));
      // Uneven height spacing and angular gaps prevent the crown looking mechanical.
      for (int k = 0; k < nLimb; k++){
          const float hf = (k + 0.28f + 0.44f*rnd()) / nLimb;
          const float hIndex = 1.7f + hf * 4.7f;
          const int ti = std::max(1, std::min(6, (int)hIndex));
          const float blend = hIndex - (float)ti;
          float O[3] = {trunk[ti][0] + (trunk[ti+1][0]-trunk[ti][0])*blend,
                        trunk[ti][1] + (trunk[ti+1][1]-trunk[ti][1])*blend,
                        trunk[ti][2] + (trunk[ti+1][2]-trunk[ti][2])*blend};
          const float baseAngle = rnd() * 6.2831853f + k * 2.3999632f;
          const float yaw = baseAngle + (rnd()-0.5f)*0.95f;
          const float rise = 0.16f + 0.25f*rnd();
          const float horiz = std::sqrt(std::max(0.1f, 1.f-rise*rise));
          float dd[3] = {std::cos(yaw)*horiz, rise, std::sin(yaw)*horiz}; nrmz(dd);
          const float limbRadius = trunkR[ti] * (0.58f + 0.10f*rnd());
          const float limbLength = vLen * (0.82f + 0.38f*rnd());
          grow(O, dd, limbLength, limbRadius, 1);
      }
      // Surface roots flare irregularly from the base, not as a perfect radial star.
      const int nRt = detail >= 2 ? 5 : 3; const float ra = rnd() * 6.2831853f;
      for (int k = 0; k < nRt; k++){
          const float ang = ra + k * 6.2831853f / nRt + (rnd()-0.5f)*0.8f;
          const float rl = 1.5f + 1.7f*rnd();
          const float p0[3] = {std::cos(ang)*0.28f, 1.0f, std::sin(ang)*0.28f};
          const float pm[3] = {std::cos(ang)*rl*0.55f, 0.02f, std::sin(ang)*rl*0.55f};
          const float p1[3] = {std::cos(ang)*rl, -0.9f, std::sin(ang)*rl};
          prism(p0,0.38f,pm,0.20f,detail>=2?6:4); prism(pm,0.20f,p1,0.06f,detail>=2?6:4);
      }
    }
}

// The old mesh pine / spruce / fir / larch trees (species 0-4) are gone for good: those trees are drawn as texture cards (assets/spruce_card.rgba, StraightMap::drawCards).
// The old mesh sycamore maple (species 5) and rowan (species 6) are deleted for good as well: it is drawn as six texture cards too (assets/maple_card.rgba). Only the cherry / aspen meshes remain here.
inline void buildConifer(ConiferMesh& m, int species, int tiers, int seg, bool jagged){
    (void)tiers; (void)jagged;
    if (species >= 7 && species <= 16){ buildCherry(m, seg >= 10 ? 3 : (seg >= 9 ? 2 : 1), species - 7); return; }
    if (species >= 7){ buildBroadleaf(m, seg >= 10 ? 3 : (seg >= 9 ? 2 : 1), species); return; }      // broadleaf (17 = aspen)
    m.v.clear(); m.idx.clear();      // species 0-6: no mesh any more
}

inline void buildConiferMid(ConiferMesh& m, int species){
    if (species >= 7 && species <= 16){ buildCherry(m, 2, species - 7); return; }
    if (species >= 7){ buildBroadleaf(m, 2, species); return; }
    m.v.clear(); m.idx.clear();
}

} // namespace TreeModel

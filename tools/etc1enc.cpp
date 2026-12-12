// Offline ETC1-style (valid ETC2 RGB8) encoder + decoder for verification.  usage: etc1enc in.rgb W H out.etc2   |   etc1enc -d in.etc2 out.rgb
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cmath>
using namespace std;
static const int MOD[8][4] = {{2,8,-2,-8},{5,17,-5,-17},{9,29,-9,-29},{13,42,-13,-42},{18,60,-18,-60},{24,80,-24,-80},{33,106,-33,-106},{47,183,-47,-183}};
static inline int clamp8(int v){ return v < 0 ? 0 : (v > 255 ? 255 : v); }
static inline int e4(int v){ return (v << 4) | v; }
static inline int e5(int v){ return (v << 3) | (v >> 2); }
struct Sub { int n; int px[8][3]; };
// best table/indices for a sub-block with base colour c; returns error, fills tbl and idx[8]
static int bestTable(const Sub& s, const int c[3], int& tbl, int idx[8]){
    int best = 1 << 30;
    for (int t = 0; t < 8; t++){
        int err = 0, id[8];
        for (int i = 0; i < s.n; i++){
            int be = 1 << 30, bi = 0;
            for (int k = 0; k < 4; k++){
                const int m = MOD[t][k]; const int dr = clamp8(c[0] + m) - s.px[i][0], dg = clamp8(c[1] + m) - s.px[i][1], db = clamp8(c[2] + m) - s.px[i][2];
                const int e = 3 * dr * dr + 5 * dg * dg + 2 * db * db; if (e < be){ be = e; bi = k; } }
            err += be; id[i] = bi; if (err >= best) break;
        }
        if (err < best){ best = err; tbl = t; memcpy(idx, id, sizeof id); }
    }
    return best;
}
struct Cand { int q[3]; int err, tbl, idx[8]; bool ok; };
static void encodeBlock(const uint8_t* img, int W, int bx, int by, uint8_t out[8]){
    int P[4][4][3]; for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) for (int c = 0; c < 3; c++) P[y][x][c] = img[((size_t)(by * 4 + y) * W + bx * 4 + x) * 3 + c];
    long bestErr = 1L << 60; uint8_t bestOut[8] = {0};
    for (int flip = 0; flip < 2; flip++){
        Sub S[2]; S[0].n = S[1].n = 0; int pix[2][8][2];   // pixel coords per sub-block
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++){
            const int sb = flip ? (y >= 2) : (x >= 2); int& n = S[sb].n; for (int c = 0; c < 3; c++) S[sb].px[n][c] = P[y][x][c]; pix[sb][n][0] = x; pix[sb][n][1] = y; n++; }
        int mean[2][3]; for (int sb = 0; sb < 2; sb++) for (int c = 0; c < 3; c++){ int sum = 0; for (int i = 0; i < 8; i++) sum += S[sb].px[i][c]; mean[sb][c] = (sum + 4) / 8; }
        for (int mode = 0; mode < 2; mode++){   // 0 = individual (4 bit), 1 = differential (5 bit)
            const int levels = mode ? 31 : 15;
            vector<Cand> C[2];
            for (int sb = 0; sb < 2; sb++){
                int q0[3]; for (int c = 0; c < 3; c++) q0[c] = (mean[sb][c] * levels + 127) / 255;
                for (int dr = -1; dr <= 1; dr++) for (int dg = -1; dg <= 1; dg++) for (int db = -1; db <= 1; db++){
                    Cand cd; cd.q[0] = q0[0] + dr; cd.q[1] = q0[1] + dg; cd.q[2] = q0[2] + db; cd.ok = true;
                    for (int c = 0; c < 3; c++) if (cd.q[c] < 0 || cd.q[c] > levels) cd.ok = false;
                    if (!cd.ok) continue;
                    int col[3]; for (int c = 0; c < 3; c++) col[c] = mode ? e5(cd.q[c]) : e4(cd.q[c]);
                    cd.err = bestTable(S[sb], col, cd.tbl, cd.idx); C[sb].push_back(cd);
                }
            }
            int bi0 = -1, bi1 = -1; long be = 1L << 60;
            for (size_t a = 0; a < C[0].size(); a++) for (size_t b = 0; b < C[1].size(); b++){
                if (mode){ bool ok = true; for (int c = 0; c < 3; c++){ const int d = C[1][b].q[c] - C[0][a].q[c]; if (d < -4 || d > 3) ok = false; } if (!ok) continue; }
                const long e = (long)C[0][a].err + C[1][b].err; if (e < be){ be = e; bi0 = (int)a; bi1 = (int)b; } }
            if (bi0 < 0 || be >= bestErr) continue;
            bestErr = be; const Cand& A = C[0][bi0]; const Cand& B = C[1][bi1];
            uint64_t v = 0;
            if (mode){ for (int c = 0; c < 3; c++){ const int d = B.q[c] - A.q[c]; v |= (uint64_t)A.q[c] << (59 - 8 * c); v |= (uint64_t)(d & 7) << (56 - 8 * c); } v |= 1ull << 33; }
            else { for (int c = 0; c < 3; c++){ v |= (uint64_t)A.q[c] << (60 - 8 * c); v |= (uint64_t)B.q[c] << (56 - 8 * c); } }
            v |= (uint64_t)A.tbl << 37; v |= (uint64_t)B.tbl << 34; v |= (uint64_t)flip << 32;
            for (int sb = 0; sb < 2; sb++){ const Cand& K = sb ? B : A; for (int i = 0; i < 8; i++){ const int p = pix[sb][i][0] * 4 + pix[sb][i][1]; const int id = K.idx[i]; v |= (uint64_t)(id >> 1) << (16 + p); v |= (uint64_t)(id & 1) << p; } }
            for (int i = 0; i < 8; i++) bestOut[i] = (uint8_t)(v >> (56 - 8 * i));
        }
    }
    memcpy(out, bestOut, 8);
}
static void decodeBlock(const uint8_t b[8], uint8_t* img, int W, int bx, int by){
    uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | b[i];
    const int diff = (v >> 33) & 1, flip = (v >> 32) & 1, t1 = (v >> 37) & 7, t2 = (v >> 34) & 7; int base[2][3];
    for (int c = 0; c < 3; c++){
        if (diff){ int a = (v >> (59 - 8 * c)) & 31, d = (v >> (56 - 8 * c)) & 7; if (d > 3) d -= 8; base[0][c] = e5(a); base[1][c] = e5(a + d); }
        else { base[0][c] = e4((v >> (60 - 8 * c)) & 15); base[1][c] = e4((v >> (56 - 8 * c)) & 15); } }
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++){
        const int sb = flip ? (y >= 2) : (x >= 2), p = x * 4 + y, id = (((v >> (16 + p)) & 1) << 1) | ((v >> p) & 1), m = MOD[sb ? t2 : t1][id];
        for (int c = 0; c < 3; c++) img[((size_t)(by * 4 + y) * W + bx * 4 + x) * 3 + c] = (uint8_t)clamp8(base[sb][c] + m); }
}
int main(int argc, char** argv){
    if (argc == 4 && strcmp(argv[1], "-d") == 0){   // decode: -d in.etc2 out.rgb
        FILE* f = fopen(argv[2], "rb"); uint32_t hd[2]; fread(hd, 4, 2, f); const int W = hd[0], H = hd[1]; vector<uint8_t> blk((size_t)W / 4 * H / 4 * 8); fread(blk.data(), 1, blk.size(), f); fclose(f);
        vector<uint8_t> img((size_t)W * H * 3); for (int by = 0; by < H / 4; by++) for (int bx = 0; bx < W / 4; bx++) decodeBlock(&blk[((size_t)by * (W / 4) + bx) * 8], img.data(), W, bx, by);
        f = fopen(argv[3], "wb"); fwrite(img.data(), 1, img.size(), f); fclose(f); return 0; }
    if (argc != 5){ fprintf(stderr, "usage\n"); return 1; }
    const int W = atoi(argv[2]), H = atoi(argv[3]); FILE* f = fopen(argv[1], "rb"); vector<uint8_t> img((size_t)W * H * 3); if (fread(img.data(), 1, img.size(), f) != img.size()) return 2; fclose(f);
    const int bw = W / 4, bh = H / 4; vector<uint8_t> out((size_t)bw * bh * 8);
    for (int by = 0; by < bh; by++) for (int bx = 0; bx < bw; bx++) encodeBlock(img.data(), W, bx, by, &out[((size_t)by * bw + bx) * 8]);
    f = fopen(argv[4], "wb"); uint32_t hd[2] = {(uint32_t)W, (uint32_t)H}; fwrite(hd, 4, 2, f); fwrite(out.data(), 1, out.size(), f); fclose(f);
    return 0;
}

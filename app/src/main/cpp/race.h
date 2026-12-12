// Friends race on the Low Poly loop: first to finish 2 loops wins. Every phone follows ALL cars itself (its own car + the friends' cars it already receives), counts the laps of each from the finish line and ranks them: finished cars first (in the order they crossed the line), then the others by distance driven. No extra network packets are needed.
#pragma once
#include <cmath>
#include <algorithm>
#include "net_play.h"
#include "lowpoly_map.h"
namespace Race {
static const int MAXR = NetPlay::MAXP + 1, LAPS = 2;
struct R { bool seen = false, fin = false; int id = -9, order = 0; double prog = 0, last = 0, finT = 0; };   // prog = metres driven along the loop, 0 = the finish line, LAPS * length = the end
static R gR[MAXR]; static double gClk = 0; static bool gOn = false; static int gFin = 0;
static void reset(int on){ for (int i = 0; i < MAXR; i++) gR[i] = R(); gClk = 0; gFin = 0; gOn = on != 0; }
static double sOf(double x, double z){ int seg; double fx, fz, d; LowPoly::nearest(x, z, seg, fx, fz, d); return LowPoly::CUM[seg] + std::hypot(fx - LowPoly::CL[seg][0], fz - LowPoly::CL[seg][1]); }
static void feed(R& q, int id, double x, double z){
    const double L = LowPoly::CUM[LowPoly::N]; const double s = sOf(x, z);
    if (!q.seen || q.id != id){ q = R(); q.seen = true; q.id = id; q.prog = s > L * 0.5 ? s - L : s; q.last = s; return; }   // the grid is just behind the line: a negative start
    double dl = s - q.last; if (dl > L * 0.5) dl -= L; else if (dl < -L * 0.5) dl += L; q.last = s;
    if (q.fin) return;
    if (std::fabs(dl) < 40.0) q.prog += dl;                                              // a jump of more than 40 m in one step is a reset / teleport: no free laps
    if (q.prog >= LAPS * L){ q.fin = true; q.finT = gClk; q.order = gFin++; }
}
static void update(double dt, double mx, double mz){
    if (!gOn) return; gClk += dt; feed(gR[0], -1, mx, mz);
    std::lock_guard<std::mutex> g(NetPlay::gLock);
    for (int j = 0; j < NetPlay::MAXP; j++){ const NetPlay::Peer& p = NetPlay::gP[j]; if (p.live) feed(gR[1 + j], p.id, p.tx, p.tz); }
}
static bool better(const R& a, const R& b){ if (a.fin != b.fin) return a.fin; if (a.fin) return a.order < b.order; return a.prog > b.prog; }
// out[32]: 0 on, 1 my lap (1..LAPS), 2 my place (1..n), 3 cars racing, 4 I finished, 5 clock s, 6 everybody finished; then per place (best first) 4 values: id (-1 = me), finished, time s (if finished) or metres driven, lap
static void get(float* out){
    for (int i = 0; i < 32; i++) out[i] = 0.f; if (!gOn) return;
    const double L = LowPoly::CUM[LowPoly::N]; int idx[MAXR], n = 0; for (int i = 0; i < MAXR; i++) if (gR[i].seen) idx[n++] = i;
    std::sort(idx, idx + n, [](int a, int b){ return better(gR[a], gR[b]); });
    out[0] = 1.f; out[3] = (float)n; out[5] = (float)gClk; bool all = n > 0;
    for (int k = 0; k < n && k < 6; k++){ const R& q = gR[idx[k]]; if (idx[k] == 0){ out[2] = (float)(k + 1); out[4] = q.fin ? 1.f : 0.f; out[1] = (float)std::max(1, std::min(LAPS, (int)std::floor(std::max(0.0, q.prog) / L) + 1)); }
        if (!q.fin) all = false; float* o = out + 8 + 4 * k; o[0] = (float)q.id; o[1] = q.fin ? 1.f : 0.f; o[2] = (float)(q.fin ? q.finT : q.prog); o[3] = (float)std::max(1, std::min(LAPS, (int)std::floor(std::max(0.0, q.prog) / L) + 1)); }
    out[6] = all ? 1.f : 0.f;
}
}

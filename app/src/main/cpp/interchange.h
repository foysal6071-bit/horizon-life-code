// Two-level flyover interchange over the highway east of the ginkgo-avenue X junction (Horizon Valley).
#pragma once
#include "strait_bridge.h"

namespace Interchange {
struct S { double x, z, y; };
struct Ramp { double p[4][2]; double H, run; std::vector<S> s; };            // cubic Bezier in plan, H = deck rise, run = ramp length share
// one gentle ramp: starts on the avenue (road 40) and merges into the highway (road 49), tangent to those roads at each end
static Ramp R[1] = { {{{838,407},{761,523},{876,552},{988.9,635.1}},  7.0, 0.5, {}} };
// the two roads under the ramps (no piers on them)
static const double UNDER[][2] = {{700,578},{738,582},{776,585},{916,603},{989,635},{1040,693},{1061,742},{-1,-1},{607,768},{655,716},{699,655},{734,590},{768,529},{803,468},{838,407},{882,350}};
static bool onRoad(double x, double z){
    for (int i = 0; i + 1 < (int)(sizeof(UNDER)/sizeof(UNDER[0])); i++){
        if (UNDER[i][0] < 0 || UNDER[i+1][0] < 0) continue;
        const double dx = UNDER[i+1][0] - UNDER[i][0], dz = UNDER[i+1][1] - UNDER[i][1], u = std::max(0.0, std::min(1.0, ((x - UNDER[i][0])*dx + (z - UNDER[i][1])*dz) / (dx*dx + dz*dz)));
        if (std::hypot(x - UNDER[i][0] - dx*u, z - UNDER[i][1] - dz*u) < 10.0) return true;
    }
    return false;
}
static const double HW = 5.5;                                                // half width of a deck
static const int N = 360;
static int active = -1;                                                      // ramp the player's car is on

static double ease(double u){ u = u < 0 ? 0 : (u > 1 ? 1 : u); return u * u * (3 - 2 * u); }
static void plan(){
    for (auto& r : R){
        r.s.clear();
        for (int i = 0; i <= N; i++){
            const double t = (double)i / N, m = 1 - t, a = m*m*m, b = 3*m*m*t, c = 3*m*t*t, d = t*t*t;
            r.s.push_back({a*r.p[0][0] + b*r.p[1][0] + c*r.p[2][0] + d*r.p[3][0], a*r.p[0][1] + b*r.p[1][1] + c*r.p[2][1] + d*r.p[3][1], 0});
        }
        const double g0 = Terrain::driveH(r.s.front().x, r.s.front().z), g1 = Terrain::driveH(r.s.back().x, r.s.back().z);
        for (int i = 0; i <= N; i++){
            const double t = (double)i / N, y = g0 + (g1 - g0) * t + r.H * ease(t / r.run) * ease((1 - t) / r.run);
            r.s[i].y = std::max(y, (double)Terrain::driveH(r.s[i].x, r.s[i].z) + 0.12);
        }
    }
}
// nearest point of a ramp: height, signed side offset, unit normal, along = 0..N
struct Hit { double y, off, nx, nz, along; };
static Hit nearest(const Ramp& r, double x, double z){
    Hit h{0, 1e9, 0, 0, 0}; double best = 1e18;
    for (int i = 0; i < N; i++){
        const S &a = r.s[i], &b = r.s[i+1]; const double dx = b.x - a.x, dz = b.z - a.z, l2 = dx*dx + dz*dz;
        const double raw = ((x - a.x)*dx + (z - a.z)*dz) / l2, u = raw < 0 ? 0 : (raw > 1 ? 1 : raw);
        const double px = x - (a.x + dx*u), pz = z - (a.z + dz*u), d = px*px + pz*pz;
        if (d < best){ best = d; const double l = std::sqrt(l2); h = {a.y + (b.y - a.y)*u, (-dz*px + dx*pz) / l, -dz / l, dx / l, i + raw}; }
    }
    if (best > h.off * h.off + 1.0) h.off = 1e9;                             // past an end of the ramp
    return h;
}
static double lift(double x, double z){
    if (active < 0) return 0.0;
    const Hit h = nearest(R[active], x, z); if (std::fabs(h.off) > HW) return 0.0;
    const double l = h.y - Terrain::driveH(x, z); return l > 0.002 ? l : 0.0;
}
static void step(CarState& C){
    if (R[0].s.empty()) return;
    if (active < 0){                                                         // drive on wherever the deck is still low (not only at the very tip)
        double best = HW - 1.0;
        for (int k = 0; k < 1; k++){ const Hit h = nearest(R[k], C.x, C.z);
            if (std::fabs(h.off) < best && h.y - Terrain::driveH(C.x, C.z) < 1.2){ best = std::fabs(h.off); active = k; } }
        return;
    }
    const Hit h = nearest(R[active], C.x, C.z);
    if (std::fabs(h.off) > HW + 6.0){ active = -1; return; }                 // drove off an end, or teleported
    const double lim = HW - 1.3;
    if (h.y - Terrain::driveH(C.x, C.z) < 1.2){ if (std::fabs(h.off) > HW) active = -1; return; }
    if (std::fabs(h.off) > lim){ const double o = h.off > 0 ? 1.0 : -1.0, push = h.off - o * lim;
        C.x -= h.nx * push; C.z -= h.nz * push; Fence::bounceOff(C, o * h.nx, o * h.nz, 0.25, 0.30); }
}
// appended to the strait bridge mesh, so it uses the same shader, asphalt and shadows
static void geometry(){
    plan();
    const double ROAD[3] = {0.23, 0.235, 0.25}, WHITE[3] = {0.92, 0.92, 0.90}, CONC[3] = {0.62, 0.62, 0.60};
    for (auto& r : R){ double run = 15.0;                                   // metres since the last pier
    for (int i = 0; i < N; i++){
        const S &a = r.s[i], &b = r.s[i+1]; const double l = std::hypot(b.x - a.x, b.z - a.z);
        auto side = [&](int j, double& nx, double& nz){ const S &p = r.s[j > 0 ? j-1 : 0], &q = r.s[j < N ? j+1 : N]; const double d = std::hypot(q.x - p.x, q.z - p.z); nx = -(q.z - p.z) / d; nz = (q.x - p.x) / d; };
        double ax, az, bx, bz; side(i, ax, az); side(i + 1, bx, bz);        // shared edge normals: smooth curves, no gaps
        auto A = [&](double o, double dy){ return Strait::P3{a.x + ax*o, a.y + dy, a.z + az*o}; };
        auto B = [&](double o, double dy){ return Strait::P3{b.x + bx*o, b.y + dy, b.z + bz*o}; };
        const Strait::P3 mid = {(a.x + b.x)*0.5, (a.y + b.y)*0.5 - 0.5, (a.z + b.z)*0.5}, low = {mid.x, mid.y - 20.0, mid.z};
        // one face of the cross-section: from (o0, y0) to (o1, y1), turned away from ref
        auto face = [&](double o0, double y0, double o1, double y1, const Strait::P3& ref, const double* c){ Strait::quadOut(A(o0,y0), A(o1,y1), B(o1,y1), B(o0,y0), ref, c); };
        face(-HW, 0.04, HW, 0.04, low, ROAD);
        const bool raised = a.y - Terrain::driveH(a.x, a.z) > 0.8;
        for (int s = -1; s <= 1; s += 2){
            face(s*(HW-0.65), 0.07, s*(HW-0.50), 0.07, low, WHITE);
            if (!raised) continue;
            const Strait::P3 wall = A(s*(HW+0.2), 0.4);                      // parapet: 1 m high, 0.4 m thick
            face(s*HW, 0.0, s*HW, 1.0, wall, CONC); face(s*(HW+0.4), -0.25, s*(HW+0.4), 1.0, wall, CONC); face(s*HW, 1.0, s*(HW+0.4), 1.0, mid, CONC);
            face(s*(HW+0.4), -0.25, s*2.8, -1.4, mid, CONC);                 // sloping side of the box girder
        }
        if (raised) face(-2.8, -1.4, 2.8, -1.4, mid, CONC);
        if (i % 6 < 3) face(-0.08, 0.07, 0.08, 0.07, low, WHITE);
        run += l;
        if (run > 30.0){                                                     // a pier about every 30 m
            const double g = Terrain::driveH(a.x, a.z);
            bool clear = a.y - g > 3.0 && !onRoad(a.x, a.z);
            for (auto& o : R) if (&o != &r){ const Hit h = nearest(o, a.x, a.z); if (std::fabs(h.off) < HW + 2.0) clear = false; }
            if (clear){ run = 0;
                Strait::frust(a.x, g - 1.0, a.z, 1.1, 1.1, a.x, a.y - 2.4, a.z, 0.9, 0.9, CONC);
                Strait::frust(a.x, a.y - 2.4, a.z, 0.9, 0.9, a.x, a.y - 1.35, a.z, 2.4, 2.4, CONC); }   // flared pier head
        }
    } }
}
}

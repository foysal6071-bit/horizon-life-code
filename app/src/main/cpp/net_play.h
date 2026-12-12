// Horizon Drift - friends' cars (local Wi-Fi play). Java sends the latest positions (nPeers); here they are smoothed and drawn with the player's car model.
#pragma once
#include <mutex>
#include <cmath>
#include <cstring>
#include <algorithm>

namespace NetPlay {

static const int MAXP = 5, STRIDE = 8;   // per friend: id, colour, x, y, z, heading, pitch, speed (m/s)
struct Peer { bool live = false, fresh = true; int id = -1, color = 0; float tx = 0, ty = 0, tz = 0, th = 0, tp = 0, v = 0, age = 0; float x = 0, y = 0, z = 0, h = 0, p = 0; };
static Peer gP[MAXP];
static std::mutex gLock;
static float gScr[MAXP * 4];             // per friend, for the name tags: id, screen x (0..1, left to right), screen y (0..1, bottom to top), distance in m (0 = not on screen)
static volatile int gSpawn = 0;          // > 0: my starting spot + 1 (set once at the start)

static void set(const float* a, int n){
    std::lock_guard<std::mutex> g(gLock);
    for (int i = 0; i < MAXP; i++){
        Peer& c = gP[i];
        if (i >= n){ c.live = false; continue; }
        const float* d = a + i * STRIDE; const int id = (int)d[0];
        if (!c.live || c.id != id) c.fresh = true;
        const bool moved = c.fresh || d[2] != c.tx || d[4] != c.tz || d[5] != c.th;
        c.live = true; c.id = id; c.color = (int)d[1]; c.tx = d[2]; c.ty = d[3]; c.tz = d[4]; c.th = d[5]; c.tp = d[6]; c.v = d[7];
        if (moved) c.age = 0;
    }
}

static void step(Peer& c, float dt){
    c.age += dt;
    const float ahead = c.age < 0.25f ? c.age : 0.25f;                       // predict a little between packets
    const float gx = c.tx + std::sin(c.th) * c.v * ahead, gz = c.tz + std::cos(c.th) * c.v * ahead;
    if (c.fresh || std::hypot(gx - c.x, gz - c.z) > 25.f){ c.x = gx; c.y = c.ty; c.z = gz; c.h = c.th; c.p = c.tp; c.fresh = false; return; }
    const float k = 1.f - std::exp(-40.f * dt);   // 60 packets per second: follow the real position tighter (14 -> 24 -> 40: about 25 ms of smoothing, was 42 ms)
    c.x += (gx - c.x) * k; c.y += (c.ty - c.y) * k; c.z += (gz - c.z) * k; c.p += (c.tp - c.p) * k;
    c.h += std::remainder(c.th - c.h, 6.2831853f) * k;
}

// ---- car-to-car collision: friends' cars are solid. Every car is three circles along its body (nose, middle, tail); where two circles overlap the cars are pushed apart and exchange momentum
// (equal masses, restitution 0.25, a little sliding friction); a hit off-centre also spins the car. Each phone only corrects ITS OWN car, using half of the impulse and the overlap
// (the friend's phone does the other half), so the two phones agree without any extra network traffic and nobody drives through or into the other car.
static void collide(CarState& S, double dt){
    if (dt <= 0) return;
    Peer copy[MAXP]; { std::lock_guard<std::mutex> g(gLock); for (int i = 0; i < MAXP; i++) copy[i] = gP[i]; }
    const double R = 1.0, OFF[3] = {-1.55, 0.0, 1.55}, K2 = 2.1, E = 0.25, FR = 0.06;      // R = circle radius (car about 2 m wide, 4.7 m long), K2 = (L^2 + W^2) / 12 = radius of gyration squared
    for (int pi = 0; pi < MAXP; pi++){
        const Peer& c = copy[pi]; if (!c.live || c.fresh) continue;
        if (std::hypot(c.x - S.x, c.z - S.z) > 7.0) continue;
        const double sH = std::sin(S.heading), cH = std::cos(S.heading), ps = std::sin((double)c.h), pc = std::cos((double)c.h);
        double best = 0, nx = 0, nz = 0, a = 0;                                                // deepest overlap of any two circles
        for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++){
            const double mx = S.x + sH * OFF[i], mz = S.z + cH * OFF[i], ox = c.x + ps * OFF[j], oz = c.z + pc * OFF[j];
            const double dx = mx - ox, dz = mz - oz, d = std::sqrt(dx * dx + dz * dz), pen = 2 * R - d;
            if (pen > best){ best = pen; a = OFF[i]; if (d > 1e-4){ nx = dx / d; nz = dz / d; } else { nx = cH; nz = -sH; } }
        }
        if (best <= 0) continue;
        const double push = std::min(best * 0.55, 0.6);                                        // my half of the separation (capped, so a late packet never throws the car)
        S.x += nx * push; S.z += nz * push;
        double wx = S.speed * sH + S.vy * cH, wz = S.speed * cH - S.vy * sH;                   // my velocity in the world
        const double pvx = ps * (double)c.v, pvz = pc * (double)c.v, rvx = wx - pvx, rvz = wz - pvz, vn = rvx * nx + rvz * nz;
        if (vn < 0){
            const double j = -(1 + E) * vn * 0.5;                                              // my half of the impulse (equal masses)
            wx += j * nx; wz += j * nz;
            const double tx = -nz, tz = nx, vt = rvx * tx + rvz * tz; wx -= vt * FR * tx; wz -= vt * FR * tz;   // sliding friction along the contact
            S.speed = wx * sH + wz * cH; S.vy = wx * cH - wz * sH;
            double dw = a * (j * nx * cH - j * nz * sH) / K2;                                  // torque of the impulse at the contact (nose / tail hits spin the car)
            dw = dw < -1.5 ? -1.5 : (dw > 1.5 ? 1.5 : dw); S.yaw += dw;
        }
    }
}


// ---- friends' tyre marks: a friend's phone only sends position + heading + speed, so the slip is worked out here from how the car really moves on screen:
// the sideways part of its velocity (across the car) against the forward part = the same slip angle the physics model uses for the rear axle. Where a tyre slides on tarmac it lays a black skid mark
// (same ring buffer + same shader as my own marks) and white smoke; rolling on grass / dirt it throws a little dust. Each friend has its own 4 trails, so no mark joins two cars. ----
static bool gFx = true;                                                                   // set by native-lib: "tyre marks + smoke" switch of the graphics options
static void (*gGround)(double x, double z, TyreFx::Contact& k) = nullptr;                // set by native-lib: surface under a point of the current map
struct Fx { bool has = false; int id = -1; float lx = 0, lz = 0, vf = 0, vl = 0, m = 0; TyreFx::Trail t[4]; double acc[4] = {0, 0, 0, 0}, acc2[4] = {0, 0, 0, 0}; };
static Fx gF[MAXP];
static void fxOff(Fx& f){ for (int k = 0; k < 4; k++) f.t[k].on = false; }
static void fxStep(int i, const Peer& c, float dt){
    Fx& f = gF[i];
    if (!gFx || !gGround || !c.live || c.fresh || dt <= 0.f || dt > 0.1f || TyreFx::gMarkVBO == 0){ fxOff(f); f.has = false; return; }
    if (!f.has || f.id != c.id){ f.has = true; f.id = c.id; f.lx = c.x; f.lz = c.z; f.vf = c.v; f.vl = 0; f.m = 0; fxOff(f); return; }
    const double dx = c.x - f.lx, dz = c.z - f.lz; f.lx = c.x; f.lz = c.z;
    if (std::hypot(dx, dz) > 8.0){ fxOff(f); f.vf = c.v; f.vl = 0; f.m = 0; return; }      // jumped (respawn / reset): no streak across the map
    const double sH = std::sin((double)c.h), cH = std::cos((double)c.h), vx = dx / dt, vz = dz / dt, sp = std::hypot(vx, vz);
    const float kv = 1.f - std::exp(-14.f * dt);
    f.vf += ((float)(vx * sH + vz * cH) - f.vf) * kv; f.vl += ((float)(vx * cH - vz * sH) - f.vl) * kv;    // velocity along / across the car (left = +), smoothed against packet jitter
    const double slip = sp > 4.0 ? std::min(1.0, std::max(0.0, (std::fabs(std::atan2((double)f.vl, std::max((double)f.vf, 2.5))) - 0.15) / 0.22)) : 0.0;
    f.m += ((float)slip - f.m) * (1.f - std::exp(-18.f * dt));
    for (int w = 0; w < 4; w++){
        const double fw = CarGL::wC[w][0], lw = -CarGL::wC[w][2]; const bool front = fw > 0;
        const double m = (front ? 0.55 : 1.0) * f.m, wx = c.x + sH * fw + cH * lw, wz = c.z + cH * fw - sH * lw;
        TyreFx::Contact k{}; k.x = wx; k.z = wz; gGround(wx, wz, k);
        TyreFx::Trail& t = f.t[w];
        if (m > 0.08 && k.onRoad && !k.onDeck && k.water < 0.05){                          // ---- black skid mark ----
            const double ux = cH, uz = -sH, al = std::min(0.9, std::max(0.0, (m - 0.06) * 1.7)), y = k.y + 0.012;
            if (!t.on){ t.on = true; t.x = k.x; t.z = k.z; t.y = y; t.a = 0; t.ux = ux; t.uz = uz; }
            else if ((k.x - t.x) * (k.x - t.x) + (k.z - t.z) * (k.z - t.z) > 0.22 * 0.22){ TyreFx::addSeg(t, k.x, k.z, y, al, ux, uz); t.x = k.x; t.z = k.z; t.y = y; t.a = al; t.ux = ux; t.uz = uz; }
        } else t.on = false;
        if (k.onRoad && !k.onDeck && m > 0.2 && k.water < 0.5){                           // ---- tyre smoke (core + billow), same recipe as my own tyres ----
            const double fr = front ? 0.06 : 0.55; const float fa = front ? 0.35f : 0.75f, fs = front ? 0.55f : 0.85f;
            f.acc[w] += dt * TyreFx::smokeK * (40 + 110 * m) * m * fr; while (f.acc[w] >= 1){ f.acc[w] -= 1;
                const float g = 0.86f + 0.10f * TyreFx::rnd();
                TyreFx::emit(k.x + (TyreFx::rnd() - .5) * 0.10, k.y + 0.03 + 0.05 * TyreFx::rnd(), k.z + (TyreFx::rnd() - .5) * 0.10, vx * 0.30 + (TyreFx::rnd() - .5) * 0.7, vz * 0.30 + (TyreFx::rnd() - .5) * 0.7,
                     0.50 + 0.60 * TyreFx::rnd(), 0.22 * fs, (1.2 + 0.8 * m + 0.6 * TyreFx::rnd()) * fs, (0.46 + 0.28 * m) * fa, g, g + 0.005f, g + 0.015f, 0.35f + 0.45f * TyreFx::rnd()); }
            f.acc2[w] += dt * TyreFx::smokeK * (16 + 60 * m) * m * fr; while (f.acc2[w] >= 1){ f.acc2[w] -= 1;
                const float g = 0.78f + 0.12f * TyreFx::rnd();
                TyreFx::emit(k.x + (TyreFx::rnd() - .5) * 0.22, k.y + 0.08 + 0.10 * TyreFx::rnd(), k.z + (TyreFx::rnd() - .5) * 0.22, vx * 0.24 + (TyreFx::rnd() - .5) * 1.0, vz * 0.24 + (TyreFx::rnd() - .5) * 1.0,
                     1.6 + 1.6 * TyreFx::rnd(), 0.40 * fs, (2.4 + 1.4 * m + 1.2 * TyreFx::rnd()) * fs, (0.24 + 0.28 * m) * (0.75f + 0.5f * TyreFx::rnd()) * fa, g, g + 0.005f, g + 0.015f, 0.30f + 0.60f * TyreFx::rnd()); }
        } else if (!k.onRoad && !k.onDeck && sp > 4.0 && k.water < 0.4){                  // ---- dust behind a tyre on the verge / grass / dirt ----
            const double soft = (k.onTrack ? 1.0 : 0.6) * (front ? 0.45 : 1.0);
            f.acc[w] += dt * TyreFx::smokeK * (12 + sp * 1.7 + 45 * m) * soft; while (f.acc[w] >= 1){ f.acc[w] -= 1;
                const float r = k.onTrack ? 0.64f : 0.50f, g = k.onTrack ? 0.56f : 0.52f, b = k.onTrack ? 0.42f : 0.36f, tone = 0.88f + 0.22f * TyreFx::rnd();
                TyreFx::emit(k.x + (TyreFx::rnd() - .5) * 0.5, k.y + 0.10, k.z + (TyreFx::rnd() - .5) * 0.5, -vx * 0.14 + (TyreFx::rnd() - .5) * 1.3, -vz * 0.14 + (TyreFx::rnd() - .5) * 1.3,
                     1.3 + 1.5 * TyreFx::rnd(), 0.6, 3.4 + 0.07 * sp, (k.onTrack ? 0.46 : 0.30) * std::min(1.0, std::max(0.35, sp / 14)), r * tone, g * tone, b * tone, 0.7f); }
        }
    }
}

static void getScr(float* out){ std::lock_guard<std::mutex> g(gLock); std::memcpy(out, gScr, sizeof(gScr)); }

static void draw(const float* VP, const float* eye, float night, const CarState& me, float dt){
    Peer copy[MAXP]; float scr[MAXP * 4]; std::memset(scr, 0, sizeof(scr));
    { std::lock_guard<std::mutex> g(gLock); for (int i = 0; i < MAXP; i++){ if (gP[i].live) step(gP[i], dt); copy[i] = gP[i]; } }
    for (int i = 0; i < MAXP; i++){ if (copy[i].live && std::hypot(copy[i].x - eye[0], copy[i].z - eye[2]) < 350.f) fxStep(i, copy[i], dt); else { fxOff(gF[i]); gF[i].has = false; } }   // friends' skid marks / smoke / dust
    float keep[3]; std::memcpy(keep, CarGL::gBodyCol, 12); const bool keepSet = CarGL::gBodySet;
    for (int i = 0; i < MAXP; i++){
        const Peer& c = copy[i]; if (!c.live || std::hypot(c.x - eye[0], c.z - eye[2]) > 600.f) continue;
        const float cy = std::cos(c.h - 1.5707963f), sy = std::sin(c.h - 1.5707963f), cp = std::cos(c.p), sp = std::sin(c.p);
        const float M[16] = { cy * cp, sp, -sy * cp, 0.f,   -cy * sp, cp, sy * sp, 0.f,   sy, 0.f, cy, 0.f,   c.x, c.y, c.z, 1.f };
        CarState s = me; s.steerAngle = 0;
        CarGL::hexLin((unsigned)c.color & 0xFFFFFF, CarGL::gBodyCol); CarGL::gBodySet = true;
        CarGL::draw(VP, M, eye, s, night);
        {   // name tag spot: 2 m above the car's origin
            const float px = c.x, py = c.y + 2.0f, pz = c.z;
            const float cx = VP[0]*px + VP[4]*py + VP[8]*pz + VP[12], cy = VP[1]*px + VP[5]*py + VP[9]*pz + VP[13], cw = VP[3]*px + VP[7]*py + VP[11]*pz + VP[15];
            if (cw > 0.01f){ const float u = cx / cw * 0.5f + 0.5f, v = cy / cw * 0.5f + 0.5f;
                if (u > -0.1f && u < 1.1f && v > -0.1f && v < 1.1f){ const float dx = c.x - eye[0], dy = c.y - eye[1], dz = c.z - eye[2]; scr[i * 4] = (float)c.id; scr[i * 4 + 1] = u; scr[i * 4 + 2] = v; scr[i * 4 + 3] = std::sqrt(dx*dx + dy*dy + dz*dz) + 0.01f; } }
        }
    }
    { std::lock_guard<std::mutex> g(gLock); std::memcpy(gScr, scr, sizeof(scr)); }
    std::memcpy(CarGL::gBodyCol, keep, 12); CarGL::gBodySet = keepSet;
}

} // namespace NetPlay

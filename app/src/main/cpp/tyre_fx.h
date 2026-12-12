// Sunny Drift - what the tyres leave behind: black skid marks on the tarmac, white tyre smoke when a tyre really slides,
// and a dust trail behind the wheels on the verge / grass / dirt track. Everything is driven by the real slip of the physics model
// (Veh::step) and by the surface under EACH tyre. Cheap: one ring-buffer mesh (skid marks) + <= 256 point sprites (smoke / dust), 2 draw calls.
#pragma once
#include <GLES3/gl3.h>
#include <cmath>
#include <cstdlib>
#include <vector>
#include "car_core.h"
#include "water_fx.h"

namespace TyreFx {

struct Contact { double x, z, y, clear, mu, rr; bool onRoad, onTrack, onDeck; double water = 0; };   // one tyre: world position, ground height, distance from the road edge, grip, surface class, standing water under it 0..1

static const char* MARK_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec2 ua; uniform mat4 uVP; out vec2 v; out vec2 vw;
void main(){ v = ua; vw = p.xz; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* MARK_FS = R"GLSL(#version 300 es
precision highp float; in vec2 v; in vec2 vw; out vec4 o;
uniform sampler2D uFbm; uniform float uWet;
void main(){
  float a = v.y * (1.0 - smoothstep(0.62, 1.0, abs(v.x)));
  // rubber streaks: fine noise in world space breaks the mark into tread lines + worn patches, edges a bit darker like a real tyre print
  float st = texture(uFbm, vw * vec2(5.0, 5.0) + 0.37).g * 0.5 + texture(uFbm, vw / 1.3 + 0.52).r * 0.5;
  a *= (0.72 + 0.5 * st) * (0.88 + 0.12 * smoothstep(0.2, 0.9, abs(v.x)));
  a = min(a * 1.25, 0.92);
  // same puddle field as the road shader (road_shaders.h): no tyre marks inside standing water
  float pn = texture(uFbm, vw / 31.0 + 0.19).r * 0.65 + texture(uFbm, vw / 9.0 + 0.71).g * 0.35;
  float pud = smoothstep(0.54, 0.61, pn) * uWet;
  a *= 1.0 - smoothstep(0.02, 0.20, pud);
  o = vec4(0.01, 0.01, 0.012, a); }
)GLSL";
static const char* PUFF_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in float sz; layout(location=2) in vec4 col; layout(location=3) in float sd;
uniform mat4 uVP; uniform float uScale; out vec4 vc; out float vsd;
void main(){ vec4 c = uVP * vec4(p, 1.0); vc = col; vsd = sd; gl_Position = c; gl_PointSize = clamp(sz * uScale / max(c.w, 0.5), 1.0, 128.0); }
)GLSL";
// every puff is a billowy cloud: its own rotation + two layers of value noise eat into the edge, a lighter top and a darker belly give it volume
static const char* PUFF_FS = R"GLSL(#version 300 es
precision highp float; in vec4 vc; in float vsd; out vec4 o;
float hh(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0 - 2.0*f);
  return mix(mix(hh(i), hh(i + vec2(1.0, 0.0)), f.x), mix(hh(i + vec2(0.0, 1.0)), hh(i + vec2(1.0, 1.0)), f.x), f.y); }
void main(){
  vec2 q = gl_PointCoord * 2.0 - 1.0; float d = length(q); if (d > 1.0) discard;
  float kd = floor(vsd + 0.001), sd = vsd - kd;                                  // seed + 1 = a flying water drop (round, bright core), otherwise a billowy puff
  if (kd > 1.5){                                                                 // exhaust flame (vc.r = heat, vc.g = 1: blue gas flame at the pipe, 0: orange fire further out)
    float n = vnoise(q * 3.0 + sd * 53.0) * 0.65 + vnoise(q * 7.0 + sd * 19.0) * 0.35;
    float t = clamp(1.0 - d - (n - 0.5) * 0.9 * d, 0.0, 1.0);                    // ragged, torn edge
    vec3 blu = mix(vec3(0.03, 0.12, 1.0), vec3(0.55, 0.85, 1.0), pow(t, 2.0));
    vec3 org = mix(mix(vec3(0.75, 0.08, 0.0), vec3(1.0, 0.45, 0.03), smoothstep(0.1, 0.55, t)), vec3(1.0, 0.92, 0.55), smoothstep(0.6, 1.0, t) * vc.r);
    float a = vc.a * smoothstep(0.02, 0.6, t);
    o = vec4(mix(org, blu, vc.g) * 1.35 * a, a * 0.35); return; }                // low coverage = mostly added light
  if (kd > 0.5){ float hi = pow(1.0 - d, 2.5); float wa = vc.a * (1.0 - smoothstep(0.30, 1.0, d)); o = vec4(mix(vc.rgb, vec3(1.0), 0.6 * hi) * wa, wa); return; }
  float cs = cos(sd * 6.2831853), sn = sin(sd * 6.2831853); vec2 r = vec2(cs*q.x - sn*q.y, sn*q.x + cs*q.y);
  float n = vnoise(r * 2.6 + sd * 37.0) * 0.62 + vnoise(r * 5.7 + sd * 11.0) * 0.38;
  float a = 1.0 - smoothstep(0.22, 1.0, d + (n - 0.5) * 0.80);
  a = a * a * (3.0 - 2.0 * a);
  float shade = 0.78 + 0.34 * n + 0.14 * (0.5 - gl_PointCoord.y);
  o = vec4(vc.rgb * shade * vc.a * a, vc.a * a);
}
)GLSL";

// ---------- skid mark ring buffer: one segment = quad (2 triangles) = 6 vertices of (x, y, z, across, alpha) ----------
static const int MARK_CAP = 20000, MARK_V = 6, MARK_F = 5;
static GLuint gMarkProg = 0, gMarkVAO = 0, gMarkVBO = 0, gPuffProg = 0, gPuffVAO = 0, gPuffVBO = 0;
static GLint uM_VP, uM_Fbm, uM_Wet, uP_VP, uP_Scale;
static GLuint gFbm = 0; static float gWet = 0.f;   // set by native-lib: the road shader's fbm texture + wetness (marks are hidden in puddles)
static int gMarkHead = 0, gMarkCount = 0;
struct Trail { bool on = false; double x = 0, z = 0, y = 0, a = 0, ux = 0, uz = 0; };   // last point of the mark being laid by one tyre (+ its side vector)
static Trail gTrail[4];

struct Puff { float x, y, z, vx, vy, vz, age, life, s0, s1, a0, r, g, b, seed, grav, dragH, gy, kind, follow; };   // follow: 0..1 share of the car's own velocity the sprite keeps (exhaust flames stay at the pipe at any speed)   // grav > 0: ballistic water drop (dies on the ground, gy), dragH 0 = the normal smoke drag
static const int PUFF_CAP = 4000; static Puff gPuff[PUFF_CAP]; static int gPuffN = 0; static double gAcc[4] = {0, 0, 0, 0}, gAccW[4][4] = {}, gRipAcc[4] = {0, 0, 0, 0}; static float gPrevW[4] = {0, 0, 0, 0}; static float smokeK = 1.f;   // smokeK: Super smooth = fewer smoke / dust puffs (1 = normal)
static uint32_t gRng = 12345u;
static double gExBack = 1.00, gExSide = 0.36, gExUp = 0.36;   // v119c: where the tailpipe mouths are, measured from the rear tyres' contact points (metres back / sideways / up); set per car by native-lib
static double gExBack2 = 0, gExSide2 = 0;   // second (outer) pair of tailpipes, same units; gExSide2 = 0 = the car has only one pair. GT-R Nismo: 4 pipes (set by native-lib loadCarModel)
static float rnd(){ gRng = gRng * 1664525u + 1013904223u; return (gRng >> 8) / 16777216.f; }

static void init(){
    auto sh = [](GLenum t, const char* s){ GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, nullptr); glCompileShader(h); return h; };
    auto prog = [&](const char* vs, const char* fs){ GLuint p = glCreateProgram(); glAttachShader(p, sh(GL_VERTEX_SHADER, vs)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, fs)); glLinkProgram(p); return p; };
    gMarkProg = prog(MARK_VS, MARK_FS); uM_VP = glGetUniformLocation(gMarkProg, "uVP"); uM_Fbm = glGetUniformLocation(gMarkProg, "uFbm"); uM_Wet = glGetUniformLocation(gMarkProg, "uWet");
    gPuffProg = prog(PUFF_VS, PUFF_FS); uP_VP = glGetUniformLocation(gPuffProg, "uVP"); uP_Scale = glGetUniformLocation(gPuffProg, "uScale");
    glGenVertexArrays(1, &gMarkVAO); glBindVertexArray(gMarkVAO);
    glGenBuffers(1, &gMarkVBO); glBindBuffer(GL_ARRAY_BUFFER, gMarkVBO); glBufferData(GL_ARRAY_BUFFER, (size_t)MARK_CAP * MARK_V * MARK_F * 4, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, MARK_F * 4, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, MARK_F * 4, (void*)12);
    glGenVertexArrays(1, &gPuffVAO); glBindVertexArray(gPuffVAO);
    glGenBuffers(1, &gPuffVBO); glBindBuffer(GL_ARRAY_BUFFER, gPuffVBO); glBufferData(GL_ARRAY_BUFFER, PUFF_CAP * 9 * 4, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 36, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, (void*)16);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 36, (void*)32);
    glBindVertexArray(0);
}
static void reset(){ for (Trail& t : gTrail) t.on = false; gPuffN = 0; WaterFx::reset(); for (float& w : gPrevW) w = 0.f; }          // (after "reset car": no mark joins the old and the new place)

static void addSeg(const Trail& a, double x, double z, double y, double alpha, double ux, double uz){
    const double hw = 0.15;                                                                   // tyre width ~ 0.3 m
    float v[MARK_V * MARK_F]; int k = 0;
    auto P = [&](double px, double py, double pz, float across, double al){ v[k++] = (float)px; v[k++] = (float)py; v[k++] = (float)pz; v[k++] = across; v[k++] = (float)al; };
    const double ax = a.x + a.ux * hw, az = a.z + a.uz * hw, bx = a.x - a.ux * hw, bz = a.z - a.uz * hw, cx = x + ux * hw, cz = z + uz * hw, dx = x - ux * hw, dz = z - uz * hw;
    P(ax, a.y, az, 1, a.a); P(bx, a.y, bz, -1, a.a); P(cx, y, cz, 1, alpha);
    P(bx, a.y, bz, -1, a.a); P(dx, y, dz, -1, alpha); P(cx, y, cz, 1, alpha);
    glBindBuffer(GL_ARRAY_BUFFER, gMarkVBO);
    glBufferSubData(GL_ARRAY_BUFFER, (size_t)gMarkHead * MARK_V * MARK_F * 4, sizeof(v), v);
    gMarkHead = (gMarkHead + 1) % MARK_CAP; if (gMarkCount < MARK_CAP) gMarkCount++;
}
// water spray: mist puff (kind 0) or a flying drop (kind 1)
static void emitW(double x, double y, double z, double vx, double vy, double vz, double life, double s0, double s1, double a0, float r, float g, float b, float grav, float dragH, int kind, float follow = 0.f){
    if (gPuffN >= PUFF_CAP) return;
    gPuff[gPuffN++] = {(float)x, (float)y, (float)z, (float)vx, (float)vy, (float)vz, 0.f, (float)life, (float)s0, (float)s1, (float)a0, r, g, b, rnd(), grav, dragH, (float)y - 0.02f, (float)kind, follow};
}
static int gPopCount = 0;   // +1 per backfire pop: the sound thread plays a bang when it changes
static void emitF(double x, double y, double z, double vx, double vy, double vz, double life, double s0, double s1, double heat, double blue = 0.0){
    if (gPuffN >= PUFF_CAP) return;
    gPuff[gPuffN++] = {(float)x, (float)y, (float)z, (float)vx, (float)vy, (float)vz, 0.f, (float)life, (float)s0, (float)s1, 0.95f, (float)heat, (float)blue, 0.f, rnd(), 0.f, 3.5f, (float)y - 0.5f, 2.f, 0.95f};
}
static void emit(double x, double y, double z, double vx, double vz, double life, double s0, double s1, double a0, float r, float g, float b, float rise = 0.35f, float follow = 0.f){
    if (gPuffN >= PUFF_CAP) return;
    gPuff[gPuffN++] = {(float)x, (float)y, (float)z, (float)vx, rise + 0.6f * rnd(), (float)vz, 0.f, (float)life, (float)s0, (float)s1, (float)a0, r, g, b, rnd(), 0.f, 0.f, 0.f, 0.f, follow};
}

// call once per physics step (after Veh::step). wheel[i]: i = 0..3 in CarGL's order; fl[i] / ll[i] = the tyre's metres forward / to the left of the car's centre
static void update(const CarState& S, double dt, const Contact* w, const double* fl, const double* ll, bool air){
    if (dt <= 0) return;
    const double sp = std::fabs(S.speed), uA = std::max(S.speed, 2.5);
    const double aF = std::fabs(std::atan2(S.vy + Veh::LA * S.yaw, uA) - S.steerAngle), aR = std::fabs(std::atan2(S.vy - Veh::LB * S.yaw, uA));
    const double latF = sp > 4 ? clampd((aF - 0.15) / 0.22, 0, 1) : 0, latR = sp > 4 ? clampd((aR - 0.15) / 0.22, 0, 1) : 0;
    const double hard = (S.brake > 0.9 && S.speed > 9) ? (Tune::absOn ? 0.2 : 0.4 + 0.6 * std::max(S.lockF, S.lockR)) : 0.0;   // braking at the grip limit: ABS keeps the tyres from smoking, without ABS a locking axle marks the road
    const double spin = std::max((S.throttle > 0.8 && S.speed > 0 && S.speed < 10 && S.gear <= 2) ? S.throttle * (1 - S.speed / 10) : 0.0,    // launch wheelspin
                        (S.gear > 0 && S.gear <= 3 && sp < 30) ? clampd((S.rearUse - 0.78) / 0.14, 0, 1) * S.throttle : 0.0);              // power wheelspin: the rear tyres are at their friction limit under power
    const double c = clampd(S.ay / 6, -1, 1), sH = std::sin(S.heading), cH = std::cos(S.heading); double sWater = 0;
    WaterFx::update((float)dt);
    {   // touchdown after a fall: a ring of dust / road haze bursts out of every tyre, bigger the harder the car hits (not in water: the splash covers that)
        static bool lastAirL = false;
        if (lastAirL && !air && S.landImpact > 4.0){
            const double I = clampd((S.landImpact - 4.0) / 18.0, 0.15, 1.0);
            for (int i = 0; i < 4; i++){ const Contact& k = w[i]; if (k.water > 0.4) continue;
                const bool hard = k.onRoad || k.onDeck;
                const float r = hard ? 0.62f : (k.onTrack ? 0.64f : 0.50f), g = hard ? 0.62f : (k.onTrack ? 0.56f : 0.52f), b = hard ? 0.60f : (k.onTrack ? 0.42f : 0.36f);
                const int n = 6 + (int)(16 * I);
                for (int q = 0; q < n; q++){ const double a = 6.2831853 * rnd(), v = (1.2 + 4.2 * I) * (0.4 + 0.6 * rnd()); const float tone = 0.88f + 0.22f * rnd();
                    emit(k.x + std::cos(a) * 0.25, k.y + 0.08, k.z + std::sin(a) * 0.25, std::cos(a) * v, std::sin(a) * v, 0.9 + 0.9 * rnd(), 0.5, 2.0 + 1.8 * I, (0.30 + 0.28 * I) * (hard ? 0.7 : 1.0), r * tone, g * tone, b * tone, 0.5f, 0.35f); }
            }
        }
        lastAirL = air;
    }
    for (int i = 0; i < 4; i++){
        const bool front = fl[i] > 0, left = ll[i] > 0;
        double m = front ? std::max(latF, 0.45 * hard) : std::max(std::max(latR, 0.9 * S.hb * (sp > 5 ? 1 : 0)), std::max(0.35 * hard, 0.5 * spin));
        m *= clampd(1 + (left ? -0.4 : 0.4) * c, 0.4, 1.4);                                    // the outer tyre carries more load, so it marks harder
        const double bo = front ? 0.0 : S.burn;                                               // burnout: only the rear tyres spin
        m = std::max(m, bo);
        if (air) m = 0; m = clampd(m, 0, 1);
        const Contact& k = w[i]; Trail& t = gTrail[i];
        // ---- skid mark on the tarmac ----
        static bool burnMarked[4] = {};
        if (bo < 0.2) burnMarked[i] = false;
        else if (bo > 0.45 && !burnMarked[i] && !air && k.onRoad && !k.onDeck && k.water < 0.05){        // standing burnout: a black rubber patch under the tyre
            burnMarked[i] = true; Trail p{}; p.on = true; p.x = k.x - sH * 0.32; p.z = k.z - cH * 0.32; p.y = k.y + 0.012; p.a = 0.25f; p.ux = cH; p.uz = -sH;
            addSeg(p, k.x + sH * 0.18, k.z + cH * 0.18, k.y + 0.012, 0.62, cH, -sH);
        }
        if (m > 0.08 && k.onRoad && !k.onDeck && k.water < 0.05){
            const double ux = cH, uz = -sH;                                                    // across the car (its left), unit
            const double al = clampd((m - 0.06) * 1.7, 0, 0.9), y = k.y + 0.012;
            if (!t.on){ t.on = true; t.x = k.x; t.z = k.z; t.y = y; t.a = 0; t.ux = ux; t.uz = uz; }       // starts with alpha 0: soft beginning
            else if ((k.x - t.x) * (k.x - t.x) + (k.z - t.z) * (k.z - t.z) > 0.22 * 0.22){
                addSeg(t, k.x, k.z, y, al, ux, uz); t.x = k.x; t.z = k.z; t.y = y; t.a = al; t.ux = ux; t.uz = uz; }
        } else if (t.on){ t.on = false; }
        // ---- tyre smoke where a tyre really slides on tarmac ----
        if (k.onRoad && m > 0.2 && k.water < 0.5){
            // v119: the smoke is born exactly in the contact patch of the sliding tyre (tight spawn, just above the tarmac), small + dense + visible at once, then billows up and rolls back behind the tyre.
            // 1) the dense core right at the tyre   2) the big billow that grows out of it   (both only from the tyre that really slides)
            const double fr = front ? 0.06 : 0.55; const float fa = front ? 0.35f : 0.75f, fs = front ? 0.55f : 0.85f;   // light smoke: a trace at the front, moderate at the rear
            gAcc[i] += dt * smokeK * (40 + 110 * m) * m * fr; while (gAcc[i] >= 1){ gAcc[i] -= 1;
                const float g = 0.86f + 0.10f * rnd();
                emit(k.x + (rnd() - .5) * 0.10, k.y + 0.03 + 0.05 * rnd(), k.z + (rnd() - .5) * 0.10, S.speed * sH * 0.30 + (rnd() - .5) * 0.7, S.speed * cH * 0.30 + (rnd() - .5) * 0.7,
                     0.50 + 0.60 * rnd(), 0.22 * fs, (1.2 + 0.8 * m + 0.6 * rnd()) * fs, (0.46 + 0.28 * m) * fa, g, g + 0.005f, g + 0.015f, 0.35f + 0.45f * rnd()); }
            gAccW[i][3] += dt * smokeK * (16 + 60 * m) * m * fr; while (gAccW[i][3] >= 1){ gAccW[i][3] -= 1;
                const float g = 0.78f + 0.12f * rnd();
                emit(k.x + (rnd() - .5) * 0.22, k.y + 0.08 + 0.10 * rnd(), k.z + (rnd() - .5) * 0.22, S.speed * sH * 0.24 + (rnd() - .5) * 1.0, S.speed * cH * 0.24 + (rnd() - .5) * 1.0,
                     1.6 + 1.6 * rnd(), 0.40 * fs, (2.4 + 1.4 * m + 1.2 * rnd()) * fs, (0.24 + 0.28 * m) * (0.75f + 0.5f * rnd()) * fa, g, g + 0.005f, g + 0.015f, 0.30f + 0.60f * rnd()); }
        }
        if (bo > 0.2 && !air && k.onRoad && k.water < 0.5){                              // burnout: thick smoke thrown back from the spinning tyre
            static double acc[4] = {}; acc[i] += dt * smokeK * 55 * bo; while (acc[i] >= 1){ acc[i] -= 1;
                const float g = 0.80f + 0.14f * rnd(); const double back = 1.0 + 3.5 * rnd(), out = (left ? 1.0 : -1.0) * (0.2 + 1.2 * rnd());
                emit(k.x + (rnd() - .5) * 0.25, k.y + 0.06 + 0.12 * rnd(), k.z + (rnd() - .5) * 0.25, -sH * back + cH * out, -cH * back - sH * out,
                     1.8 + 1.8 * rnd(), 0.35, 2.4 + 1.8 * rnd(), (0.22 + 0.20 * rnd()) * bo, g, g + 0.005f, g + 0.015f, 0.35f + 0.8f * rnd()); }
        }
        // ---- dust behind a tyre rolling on the verge / grass / dirt track (rear tyres + a little from the front when sliding) ----
        else if (!k.onRoad && (sp > 4 || bo > 0.4) && !air && k.water < 0.4){
            const double soft = (k.onTrack ? 1.0 : 0.6) * (front ? 0.45 : 1.0);                  // the dry dirt track throws up more dust than the meadow; the rears throw most
            gAcc[i] += dt * smokeK * (12 + sp * 1.7 + 45 * m) * soft; while (gAcc[i] >= 1){ gAcc[i] -= 1;
                const float r = k.onTrack ? 0.64f : 0.50f, g = k.onTrack ? 0.56f : 0.52f, b = k.onTrack ? 0.42f : 0.36f;
                const float tone = 0.88f + 0.22f * rnd();                                                              // some puffs a little paler / darker
                emit(k.x + (rnd() - .5) * 0.5, k.y + 0.10, k.z + (rnd() - .5) * 0.5, -S.speed * sH * 0.14 + (rnd() - .5) * 1.3, -S.speed * cH * 0.14 + (rnd() - .5) * 1.3,
                     1.3 + 1.5 * rnd(), 0.6, 3.4 + 0.07 * sp, (k.onTrack ? 0.46 : 0.30) * clampd(sp / 14, 0.35, 1.0), r * tone, g * tone, b * tone, 0.7f); }   // a long trail that billows up behind the car
        }
            // ---- standing water (puddle dips): Forza Horizon style spray. Mist sheets thrown out sideways by every tyre, a rooster tail from the rears, flying drops, a burst when a tyre hits the water, rings on the surface ----
        {
            const double wat = (air || sp < 1.5) ? 0.0 : k.water;
            if (wat > 0.08){
                const double side = left ? 1.0 : -1.0, ox = cH * side, oz = -sH * side, dir = S.speed >= 0 ? 1.0 : -1.0;       // ox, oz: outwards (to the left / right of the car), unit
                const double I = wat * clampd((sp - 1.5) / 14.0, 0, 1), spf = std::min(sp, 60.0);
                const double wy = k.y + 0.03;
                auto mist = [&](double mult){
                    const double vo = (1.0 + 0.07 * spf) * (0.6 + 0.8 * rnd()), vf = dir * spf * (front ? 0.10 : -0.20) * (0.5 + rnd());
                    const float t = 0.88f + 0.12f * rnd();
                    emitW(k.x + ox * 0.15 + (rnd() - .5) * 0.3, wy + 0.05, k.z + oz * 0.15 + (rnd() - .5) * 0.3, ox * vo + sH * vf, (front ? 1.0 : 1.7) + (front ? 0.05 : 0.10) * spf * rnd(), oz * vo + cH * vf,
                          0.8 + 0.7 * rnd(), 0.45, 1.9 + 0.025 * spf, (0.20 + 0.16 * I) * mult, 0.90f * t, 0.94f * t, 0.98f * t, 1.2f, 0.f, 0);
                };
                auto drop = [&](double mult){
                    const double vo = (1.2 + 0.08 * spf) * (0.4 + 1.0 * rnd()), vf = dir * spf * (front ? 0.40 : 0.22) * (0.6 + 0.6 * rnd());
                    emitW(k.x + ox * 0.15 + (rnd() - .5) * 0.2, wy + 0.04, k.z + oz * 0.15 + (rnd() - .5) * 0.2, ox * vo + sH * vf, 1.8 + (0.06 + 0.06 * rnd()) * spf * (0.4 + rnd()), oz * vo + cH * vf,
                          0.5 + 0.9 * rnd(), 0.07 + 0.07 * rnd(), 0.07 + 0.07 * rnd(), (0.55 + 0.3 * rnd()) * mult, 0.93f, 0.96f, 1.0f, 9.8f, 0.35f, 1);
                };
                // fast fine droplets that leave the wheel arch outwards + upwards and fall in a wide arc: the curtain of spray at BOTH sides of the car (the front tyres throw it forwards too: bow wave)
                auto plume = [&](){
                    const double vo = (2.4 + 0.21 * spf) * (0.55 + 0.7 * rnd()), vf = dir * spf * (front ? 0.55 : 0.10) * (0.5 + 0.7 * rnd());
                    emitW(k.x + ox * 0.35 + (rnd() - .5) * 0.2, wy + 0.10, k.z + oz * 0.35 + (rnd() - .5) * 0.2, ox * vo + sH * vf, 0.9 + (1.0 + 0.07 * spf) * (0.4 + rnd()), oz * vo + cH * vf,
                          0.7 + 0.8 * rnd(), 0.05 + 0.05 * rnd(), 0.05 + 0.05 * rnd(), 0.45 + 0.30 * rnd(), 0.95f, 0.97f, 1.0f, 9.8f, 0.25f, 1);
                };
                // soft thin veil that hangs in the air and drifts behind the car (spray turns into a cloud of fine mist; the rear tyres drag the most)
                auto veil = [&](){
                    const double vo = (0.6 + 0.035 * spf) * rnd(), vf = dir * spf * (front ? 0.02 : -0.06) * (0.5 + rnd());
                    emitW(k.x + ox * 0.3 + (rnd() - .5) * 0.6, wy + 0.2 + 0.4 * rnd(), k.z + oz * 0.3 + (rnd() - .5) * 0.6, ox * vo + sH * vf, 0.5 + 0.018 * spf * rnd(), oz * vo + cH * vf,
                          1.6 + 1.4 * rnd(), 0.9, 3.4 + 0.05 * spf, (0.07 + 0.09 * I) * (front ? 0.7 : 1.2), 0.93f, 0.96f, 1.0f, 0.f, 0.9f, 0);
                };
                gAccW[i][2] += dt * smokeK * (14 + 2.2 * spf) * wat; while (gAccW[i][2] >= 1){ gAccW[i][2] -= 1; plume(); }
                gAccW[i][3] += dt * smokeK * (6 + 0.8 * spf) * wat * (front ? 0.7 : 1.4); while (gAccW[i][3] >= 1){ gAccW[i][3] -= 1; veil(); }
                gAccW[i][0] += dt * smokeK * (10 + 1.7 * spf) * wat; while (gAccW[i][0] >= 1){ gAccW[i][0] -= 1; mist(1.0); }
                gAccW[i][1] += dt * smokeK * (16 + 2.4 * spf) * wat; while (gAccW[i][1] >= 1){ gAccW[i][1] -= 1; drop(1.0); }
                if (gPrevW[i] < 0.3f && wat >= 0.3 && sp > 6){                                                                  // the tyre slaps into the puddle: a burst
                    const int nb = (int)std::min(8.0 + 0.7 * spf, 36.0); for (int q = 0; q < nb; q++){ mist(1.5); drop(1.0); drop(1.0); plume(); plume(); }
                    WaterFx::add((float)k.x, (float)k.z, 1.0f);
                }
                gRipAcc[i] += dt; if (gRipAcc[i] > 0.10){ gRipAcc[i] = 0; WaterFx::add((float)k.x, (float)k.z, (float)(0.35 + 0.65 * I)); }   // rings spreading from the tyre
                sWater = std::max(sWater, I);
            }
            gPrevW[i] = (float)wat;
        }
}
    WaterFx::gSplash += ((float)sWater - WaterFx::gSplash) * (1.f - std::exp(-8.f * (float)dt));
    static double bfSmoke = 0, bfPuff = 0;   // thin dark smoke that leaves the pipes just after the fire
    // ---- exhaust backfire: flames + a pop when the throttle is lifted at high revs, on an upshift under power, and crackles on the overrun / rev limiter ----
    {
        static double bfRecent = 0, bfCool = 0, bfCrk = 0, bfHeat = 0, bfNext = 0; static int bfGear = 1, bfLeft = 0; static bool bfFirst = false, bfOver = false;
        bfRecent = std::max(S.throttle, bfRecent - dt * 3.0); bfCool -= dt; bfCrk -= dt;
        bool big = false, small = false;
        // v-new REALISTIC POP TIMING. Unburnt fuel needs a moment to reach the hot exhaust, so the pop is NOT in the same frame as the throttle lift:
        //  - lift-off at high revs: the first bang comes 70..170 ms later, then an irregular burst of 2..8 crackles (40..210 ms apart, longer gaps as it cools) that stops when the revs fall or the throttle is touched
        //  - upshift under power: one bang 40..120 ms after the gear changes (the ignition cut), sometimes followed by 1..2 crackles
        //  - overrun at high revs: only while the exhaust is still hot (it heats under load, cools in a few seconds), at random gaps
        //  - rev limiter: irregular rapid cracks
        bfHeat = std::min(1.0, std::max(0.0, bfHeat + (S.throttle * (S.rpm / 7000.0) * 0.9 - 0.18) * dt));
        if (!(Tune::backfire && !air && S.speed > 6 && S.gear > 0 && S.nosAct < 0.05)) bfLeft = 0;   // no orange backfire while the N2O flame is on
        else {
            if ((bfOver && S.throttle > 0.35) || S.rpm < 3000) bfLeft = 0;                                  // burst cancelled: throttle back on (lift-off burst only), or the revs have fallen too low
            if (bfLeft == 0 && bfCool <= 0){
                if (bfRecent > 0.55 && S.throttle < 0.15 && S.rpm > 3800 && bfHeat > 0.25){ bfLeft = 2 + (int)(rnd() * (2.0 + 6.0 * bfHeat)); bfNext = 0.07 + 0.10 * rnd(); bfFirst = true; bfOver = true; }
                else if (S.gear > bfGear && bfRecent > 0.6 && S.rpm > 3500 && bfHeat > 0.20){ bfLeft = 1 + (int)(rnd() * 2.6); bfNext = 0.04 + 0.08 * rnd(); bfFirst = true; bfOver = false; }
            }
            if (bfLeft > 0){
                bfNext -= dt;
                if (bfNext <= 0){
                    big = bfFirst || (bfHeat > 0.6 && rnd() < 0.12); small = !big; bfFirst = false; bfLeft--;      // the first bang is the loudest
                    bfNext = (0.04 + 0.17 * rnd()) * (1.0 + 0.8 * (1.0 - bfHeat));                      // irregular gaps, longer when the exhaust is cooler
                    if (bfLeft == 0) bfCool = 0.45 + 0.60 * rnd();
                }
            } else if (S.throttle < 0.12 && S.rpm > 4200 && bfHeat > 0.40 && bfCrk <= 0 && rnd() < dt * 6) { small = true; bfCrk = 0.08 + 0.22 * rnd(); }
            else if (S.limiter && bfCrk <= 0 && rnd() < dt * 12) { small = true; bfCrk = 0.07 + 0.14 * rnd(); }
        }
        bfGear = S.gear;
        double bx = 0, bz = 0, by = 0; int bn = 0;
        for (int i = 0; i < 4; i++) if (fl[i] < 0){ bx += w[i].x; bz += w[i].z; by += w[i].y; bn++; }
        if ((big || small) && bn > 0){
            bx /= bn; bz /= bn; by /= bn;
            const double fx = sH, fz = cH, lx = cH, lz = -sH;                         // forward / left of the car
            const double hot = big ? 1.0 : 0.65; const int cnt = big ? 16 : 7;
            const double ps = 0.35;   // pop flame size (length, width): half of before (was 0.70); the sprite counts below are raised so the smaller flame is denser
            const double blue = 0.0;   // sparks are always orange-hot
            for (int pp = 0; pp < 4; pp++){ const int side = (pp & 1) ? 1 : -1; const bool outer = pp >= 2; if (outer && gExSide2 <= 0) continue; const double eBack = outer ? gExBack2 : gExBack, eSide = outer ? gExSide2 : gExSide;   // pp 0,1 = inner pair (left, right), pp 2,3 = outer pair
                if (!big && rnd() < 0.35) continue;                                   // crackles: the two pipes do not always fire together
                const double px = bx - fx * eBack + lx * eSide * side, pz = bz - fz * eBack + lz * eSide * side, py = by + gExUp;   // v119: exactly the mouths of the R8's two tailpipes (car_render.h exhaustBuild)
                // v119b realistic pop: a narrow jet shot straight out of the pipe along its axis (backwards, slightly down), thin and bright at the mouth, wider + paler + fading along the jet;
                // then hot sparks that fly out and fall, and a puff of dark smoke that hangs behind the pipe
                const double jet = (big ? 7.0 : 4.5) * ps * (0.8 + 0.4 * rnd());
                for (int q = 0; q < cnt; q++){                                        // 1) blue flame: a tight, short cone right at the pipe mouth
                    const double f = (double)q / (cnt - 1), back = -0.03 + (big ? 0.30 : 0.20) * ps * f;
                    emitF(px - fx * back + lx * (rnd() - .5) * 0.02, py + (rnd() - .5) * 0.015, pz - fz * back + lz * (rnd() - .5) * 0.02,
                          -fx * jet * 0.25, 0.05 * rnd(), -fz * jet * 0.25,
                          0.07 + 0.05 * rnd(), (0.13 - 0.05 * f) * ps, (0.10 - 0.03 * f) * ps, hot * (1.0 - 0.3 * f), 1.0);
                }
                const int no = big ? 14 : 5;
                for (int q = 0; q < no; q++){                                         // 2) orange fire: starts where the blue ends, bursts outward, swells and curls up
                    const double f = rnd(), back = ((big ? 0.30 : 0.22) + (big ? 0.55 : 0.25) * f) * ps, v = jet * (0.35 + 0.35 * rnd());
                    const double wob = (rnd() - .5) * (0.5 + 1.4 * f);
                    emitF(px - fx * back + lx * (rnd() - .5) * 0.12 * f, py + (rnd() - .5) * 0.09 * f, pz - fz * back + lz * (rnd() - .5) * 0.12 * f,
                          -fx * v + lx * wob, -0.1 + 0.6 * rnd(), -fz * v + lz * wob,
                          0.08 + 0.14 * rnd(), (0.09 + 0.08 * f) * ps, ((big ? 0.36 : 0.20) + 0.22 * rnd()) * ps, hot * (1.0 - 0.55 * f), 0.0);
                }
                const int ns = big ? 8 : 3;
                for (int q = 0; q < ns; q++){                                         // sparks: tiny bright specks, thrown out of the jet, falling under gravity
                    const double sp = 5.0 + 9.0 * rnd();
                    emitW(px - fx * 0.02, py + (rnd() - .5) * 0.03, pz - fz * 0.02, - fx * sp + lx * (rnd() - .5) * 2.4 * side, 0.6 + 1.6 * rnd(), - fz * sp + lz * (rnd() - .5) * 2.4 * side,
                          0.25 + 0.35 * rnd(), 0.025 + 0.02 * rnd(), 0.02 + 0.015 * rnd(), 1.0, blue > 0.5 ? 0.45f : 1.0f, blue > 0.5 ? 0.70f + 0.15f * (float)rnd() : 0.62f + 0.25f * (float)rnd(), blue > 0.5 ? 1.0f : 0.18f, 9.8f, 0.5f, 1, 0.8f);
                }
            }
            bfSmoke = std::max(bfSmoke, big ? 0.70 : 0.30); gPopCount++; bfCrk = 0.06 + 0.10 * rnd(); if (big) bfRecent = 0;
        }
    }
    // ---- N2O flames: while the N2O button is held (boost active) a long steady blue-white flame streams out of both tailpipes ----
    if (S.nosAct > 0.30 && !air){
        static double nosAcc = 0;
        double bx = 0, bz = 0, by = 0; int bn = 0;
        for (int i = 0; i < 4; i++) if (fl[i] < 0){ bx += w[i].x; bz += w[i].z; by += w[i].y; bn++; }
        if (bn > 0){
            bx /= bn; bz /= bn; by /= bn;
            const double fx = sH, fz = cH, lx = cH, lz = -sH, k = std::min(1.0, S.nosAct);
            nosAcc += dt * 140.0; const int n = (int)nosAcc; nosAcc -= n;                   // ~140 flame sprites per second per pipe
            for (int pp = 0; pp < 4; pp++){ const int side = (pp & 1) ? 1 : -1; const bool outer = pp >= 2; if (outer && gExSide2 <= 0) continue; const double eBack = outer ? gExBack2 : gExBack, eSide = outer ? gExSide2 : gExSide;   // pp 0,1 = inner pair (left, right), pp 2,3 = outer pair
                const double px = bx - fx * eBack + lx * eSide * side, pz = bz - fz * eBack + lz * eSide * side, py = by + gExUp;
                for (int q = 0; q < n; q++){
                    const double f = rnd(), jet = 11.0 * (0.8 + 0.4 * rnd()) * k, back = -0.03 + 0.30 * f;
                    emitF(px - fx * back + lx * (rnd() - .5) * 0.02, py + (rnd() - .5) * 0.02, pz - fz * back + lz * (rnd() - .5) * 0.02,
                          -fx * jet * 0.30, 0.05 * rnd(), -fz * jet * 0.30, 0.09 + 0.05 * rnd(), 0.14 - 0.05 * f, 0.11 - 0.03 * f, k * (1.0 - 0.3 * f), 1.0);      // blue-white core
                    if (rnd() < 0.55){ const double g = rnd(), bk = 0.30 + 1.1 * g, v = jet * (0.40 + 0.35 * rnd()), wob = (rnd() - .5) * (0.4 + 1.0 * g);
                        emitF(px - fx * bk + lx * (rnd() - .5) * 0.10 * g, py + (rnd() - .5) * 0.08 * g, pz - fz * bk + lz * (rnd() - .5) * 0.10 * g,
                              -fx * v + lx * wob, -0.05 + 0.35 * rnd(), -fz * v + lz * wob, 0.10 + 0.12 * rnd(), 0.10 + 0.07 * g, 0.30 + 0.22 * rnd(), k * (1.0 - 0.5 * g), 1.0); }   // blue tail (no orange / red)
                }
            }
        }
    }
    {
        double bx = 0, bz = 0, by = 0; int bn = 0;
        for (int i = 0; i < 4; i++) if (fl[i] < 0){ bx += w[i].x; bz += w[i].z; by += w[i].y; bn++; }
        static double wait = 0;
        if (bfSmoke > 0 && bn > 0){
            bfSmoke -= dt; wait += dt; bfPuff -= dt;
            if (wait > 0.10 && bfPuff <= 0){                                           // starts ~0.1 s after the pop
                bfPuff = 0.05; bx /= bn; bz /= bn; by /= bn;
                for (int pp = 0; pp < 4; pp++){ const int side = (pp & 1) ? 1 : -1; const bool outer = pp >= 2; if (outer && gExSide2 <= 0) continue; const double eBack = outer ? gExBack2 : gExBack, eSide = outer ? gExSide2 : gExSide;   // pp 0,1 = inner pair (left, right), pp 2,3 = outer pair
                    const double px = bx - sH * (eBack + 0.08) + cH * eSide * side, pz = bz - cH * (eBack + 0.08) - sH * eSide * side;
                    emit(px, by + gExUp, pz, -sH * (0.8 + rnd()) + (rnd() - .5) * 0.4, -cH * (0.8 + rnd()) + (rnd() - .5) * 0.4,
                         0.6 + 0.5 * rnd(), 0.08, 0.45 + 0.30 * rnd(), 0.22, 0.30f, 0.30f, 0.32f, 0.30f, 0.45f);
                }
            }
        } else wait = 0;
    }
    // ---- advance the sprites ----
    const float cvx = (float)(S.speed * sH), cvz = (float)(S.speed * cH);   // the car's own velocity: pipe flames / sparks / smoke ride along with it
    for (int i = 0; i < gPuffN; ){
        Puff& p = gPuff[i]; p.age += (float)dt;
        if (p.age >= p.life || (p.grav > 0.f && p.vy < 0.f && p.y < p.gy)){ p = gPuff[--gPuffN]; continue; }          // a water drop that lands is gone
        p.x += (p.vx + 0.35f + p.follow * cvx) * (float)dt; p.y += p.vy * (float)dt; p.z += (p.vz + 0.15f + p.follow * cvz) * (float)dt;   // + a light breeze
        const float dh = p.dragH > 0.f ? p.dragH : 1.5f;
        p.vx *= 1 - dh * (float)dt; p.vz *= 1 - dh * (float)dt; p.vy *= 1 - (p.grav > 0.f ? 0.1f : 1.2f) * (float)dt; p.vy -= p.grav * (float)dt;
        i++;
    }
}

static void draw(const float* VP, int viewH){
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (gMarkCount){
        glUseProgram(gMarkProg); glUniformMatrix4fv(uM_VP, 1, GL_FALSE, VP); glUniform1i(uM_Fbm, 2); glUniform1f(uM_Wet, gWet);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gFbm); glActiveTexture(GL_TEXTURE0);
        glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-10.f, -10.f);                      // above the road + its centre line paint
        glBindVertexArray(gMarkVAO); glDrawArrays(GL_TRIANGLES, 0, gMarkCount * MARK_V);
        glDisable(GL_POLYGON_OFFSET_FILL);
    }
    if (gPuffN){
        float buf[PUFF_CAP * 9];
        for (int i = 0; i < gPuffN; i++){
            const Puff& p = gPuff[i]; const float k = p.age / p.life, e = 1 - (1 - k) * (1 - k);
            const float fin = (p.grav == 0.f && p.dragH == 0.f && p.kind < 0.5f) ? 0.04f : 0.15f;   // v119: tyre smoke is visible from the first moment (water mist keeps the soft fade-in)
            const float a = p.a0 * (k < fin ? k / fin : 1.f) * (1 - k);                       // quick fade-in, then thins out
            float* o = buf + i * 9; o[0] = p.x; o[1] = p.y; o[2] = p.z; o[3] = p.s0 + (p.s1 - p.s0) * e; o[4] = p.r; o[5] = p.g; o[6] = p.b; o[7] = a; o[8] = p.seed * 0.999f + p.kind;
        }
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(gPuffProg); glUniformMatrix4fv(uP_VP, 1, GL_FALSE, VP); glUniform1f(uP_Scale, viewH * 0.915f);    // fov 1.0 rad: pixels per metre at 1 m = H / (2 tan(0.5))
        glBindVertexArray(gPuffVAO); glBindBuffer(GL_ARRAY_BUFFER, gPuffVBO); glBufferSubData(GL_ARRAY_BUFFER, 0, gPuffN * 36, buf);
        glDrawArrays(GL_POINTS, 0, gPuffN);
    }
    glBindVertexArray(0); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
}

} // namespace TyreFx

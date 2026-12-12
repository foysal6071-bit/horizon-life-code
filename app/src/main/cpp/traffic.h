// Horizon Drift - TRAFFIC: small AI cars (sedans, hatchbacks, vans) that drive along the paved roads in their own lane (right-hand traffic).
//  * cars follow the road centre lines (Road::gNet), keep to the right lane, slow down a little in bends, and follow the hills / bridge decks
//  * only a handful exist at a time and they live around the player: a car that falls too far behind is re-placed on a road 140..320 m away
//  * tail lights glow red (brighter when braking and at night), headlights glow at night
//  * touching one slows the player and stops that car for a moment (momentum-style bump: shoved + spun by the impact, no damage)
//  * geometry is rebuilt every frame (a few hundred triangles), drawn with its own tiny shader
#pragma once
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "road.h"
#include "signals.h"      // traffic lights at the junctions (AI cars stop for them)

namespace Traffic {

static const int   MAXV = 14;               // cars alive at once
static bool        gOn = true;              // Settings switch (nTraffic)

struct Sample { int edge; double s; };
struct Veh {
    int edge = 0; double s = 0; int dir = 1;      // metres along the road, +1 / -1 = which way it drives
    double v = 0, vWant = 12, lane = 1.7;         // speed, cruising speed, offset (m) to the right of the centre line
    double x = 0, z = 0, y = 0, h = 0, pitch = 0; // pose
    float  col[3] = {0.7f, 0.1f, 0.1f}; int type = 0;
    double hitT = 0, brake = 0; bool live = false;
    double ox = 0, oz = 0, oh = 0;                // visual offset left over from a junction turn (decays), so the car swings round instead of jumping
};

static std::vector<Sample> gSamples;
static Veh gV[MAXV];
static uint32_t gRng = 0x9E3779B9u;
static inline double rnd(){ gRng = gRng * 1664525u + 1013904223u; return (double)(gRng >> 8) / 16777216.0; }

static GLuint gProg = 0, gVao = 0, gVbo = 0, gIbo = 0; static GLint uVP = -1, uCam = -1, uNight = -1; static bool gOk = false;
static std::vector<float> gVert; static std::vector<uint16_t> gIdx;

// height of the road surface at x, z: hills + bridge decks (the bridge helpers keep a little state, so it is saved and restored)
static double roadY(double x, double z){
    double y = Terrain::driveH(x, z) + Road::ROAD_SURF;
    const double s0 = Bridge::gS, t0 = Bridge::gTx, t1 = Bridge::gTz;
    double b = Bridge::lift(x, z); Bridge::gS = s0; Bridge::gTx = t0; Bridge::gTz = t1;
    const double st = Strait::lift(x, z);
    return y + std::max(0.0, std::max(b, st));
}

static void place(Veh& c){
    const Road::Curve& cv = Road::gNet.roads[c.edge]; const double len = std::max(1.0, cv.length());
    c.s = std::min(std::max(c.s, 1.0), len - 1.0);
    const double u = c.s / len; const Road::V3 p = cv.getPointAt(u); Road::V3 t = cv.getTangentAt(u);
    double tl = std::hypot(t.x, t.z); if (tl < 1e-6) tl = 1; const double tx = t.x / tl * c.dir, tz = t.z / tl * c.dir;
    c.h = std::atan2(tx, tz);
    c.x = p.x - tz * c.lane;                                   // right of the driving direction = (-tz, tx)
    c.z = p.z + tx * c.lane;
    const double yF = roadY(c.x + tx * 2.0, c.z + tz * 2.0), yR = roadY(c.x - tx * 2.0, c.z - tz * 2.0);
    c.y = (yF + yR) * 0.5; c.pitch = (yF - yR) / 4.0;
}

static void respawn(Veh& c, double px, double pz, bool anywhere){
    if (gSamples.empty()) { c.live = false; return; }
    for (int tries = 0; tries < 60; tries++){
        const Sample& sm = gSamples[(size_t)(rnd() * gSamples.size()) % gSamples.size()];
        const Road::Curve& cv = Road::gNet.roads[sm.edge]; const double len = cv.length(); if (sm.s < 8.0 || sm.s > len - 8.0) continue;
        const Road::V3 p = cv.getPointAt(sm.s / len); const double d = std::hypot(p.x - px, p.z - pz);
        if (!anywhere && (d < 140.0 || d > 320.0)) continue;
        if (anywhere && d < 60.0) continue;
        bool close = false; for (int j = 0; j < MAXV; j++){ const Veh& o = gV[j]; if (&o != &c && o.live && std::hypot(o.x - p.x, o.z - p.z) < 25.0){ close = true; break; } }
        if (close) continue;
        c.edge = sm.edge; c.s = sm.s; c.dir = rnd() < 0.5 ? 1 : -1; c.lane = std::max(1.2, cv.hw * 0.5);
        c.vWant = 9.0 + rnd() * 9.0; c.v = c.vWant; c.hitT = 0; c.brake = 0; c.ox = c.oz = c.oh = 0; c.live = true; c.type = (int)(rnd() * 3.0) % 3;
        static const float PAL[8][3] = {{0.75f,0.08f,0.08f},{0.10f,0.22f,0.62f},{0.88f,0.88f,0.86f},{0.12f,0.12f,0.13f},{0.55f,0.57f,0.60f},{0.85f,0.62f,0.10f},{0.10f,0.42f,0.24f},{0.45f,0.20f,0.55f}};
        const int k = (int)(rnd() * 8.0) & 7; for (int i = 0; i < 3; i++) c.col[i] = PAL[k][i];
        place(c); return;
    }
    c.live = false;
}

static void build(){
    gSamples.clear();
    for (size_t e = 0; e < Road::gNet.roads.size(); e++){
        if (Road::isDirt((int)e)) continue;                                   // paved roads only
        const Road::Curve& cv = Road::gNet.roads[e]; const double len = cv.length(); if (len < 60.0) continue;
        for (double s = 12.0; s < len - 12.0; s += 20.0){
            const Road::V3 p = cv.getPointAt(s / len);
            if (p.x > 1280.0) continue;                                       // not out on the sea bridge / Greenland
            gSamples.push_back({(int)e, s});
        }
    }
}

// ---- geometry: one oriented box = 24 vertices (pos 3, normal 3, colour 3, glow 1)
struct Frame { double px, py, pz; float F[3], L[3], U[3]; };
static void box(const Frame& fr, float cf, float cl, float cu, float hf, float hl, float hu, const float* col, float glow){
    const float* ax[3] = {fr.F, fr.U, fr.L}; const float hs[3] = {hf, hu, hl};
    const float c3[3] = {cf, cu, cl};      // local centre along F, U, L
    uint16_t base0 = (uint16_t)(gVert.size() / 10);
    for (int a = 0; a < 3; a++) for (int sgn = -1; sgn <= 1; sgn += 2){
        const int b = (a + 1) % 3, c = (a + 2) % 3;
        const float nx = ax[a][0] * sgn, ny = ax[a][1] * sgn, nz = ax[a][2] * sgn;
        const uint16_t base = (uint16_t)(gVert.size() / 10);
        for (int k = 0; k < 4; k++){
            const float sb = (k & 1) ? 1.f : -1.f, sc = (k & 2) ? 1.f : -1.f;
            float o[3]; for (int i = 0; i < 3; i++){
                const float cen = c3[0] * fr.F[i] + c3[1] * fr.U[i] + c3[2] * fr.L[i];
                o[i] = cen + ax[a][i] * hs[a] * sgn + ax[b][i] * hs[b] * sb + ax[c][i] * hs[c] * sc;
            }
            gVert.push_back((float)fr.px + o[0]); gVert.push_back((float)fr.py + o[1]); gVert.push_back((float)fr.pz + o[2]);
            gVert.push_back(nx); gVert.push_back(ny); gVert.push_back(nz);
            gVert.push_back(col[0]); gVert.push_back(col[1]); gVert.push_back(col[2]); gVert.push_back(glow);
        }
        gIdx.push_back(base); gIdx.push_back(base + 1); gIdx.push_back(base + 2); gIdx.push_back(base + 1); gIdx.push_back(base + 3); gIdx.push_back(base + 2);
    }
    (void)base0;
}

static void addCar(const Veh& c){
    Frame fr; fr.px = c.x; fr.py = c.y; fr.pz = c.z;
    const double sh = std::sin(c.h), ch = std::cos(c.h), cp = std::cos(c.pitch), sp = std::sin(c.pitch);
    float F[3] = {(float)(sh * cp), (float)sp, (float)(ch * cp)}; float L[3] = {(float)ch, 0.f, (float)-sh};
    float U[3] = {F[1] * L[2] - F[2] * L[1], F[2] * L[0] - F[0] * L[2], F[0] * L[1] - F[1] * L[0]};   // F x L = up
    const float ul = std::sqrt(U[0]*U[0] + U[1]*U[1] + U[2]*U[2]); for (int i = 0; i < 3; i++) U[i] /= ul;
    for (int i = 0; i < 3; i++){ fr.F[i] = F[i]; fr.L[i] = L[i]; fr.U[i] = U[i]; }
    const float glass[3] = {0.05f, 0.07f, 0.10f}, tyre[3] = {0.03f, 0.03f, 0.035f}, red[3] = {0.8f, 0.03f, 0.03f}, lamp[3] = {1.0f, 0.93f, 0.75f};
    float len = 2.15f, wid = 0.92f, bodyH = 0.30f, cabH = 0.27f, cabLen = 1.0f, cabF = -0.25f;
    if (c.type == 1){ cabLen = 1.45f; cabF = -0.45f; cabH = 0.36f; }                 // hatchback / estate: longer roof
    if (c.type == 2){ len = 2.45f; wid = 0.97f; cabLen = 1.9f; cabF = -0.1f; cabH = 0.55f; bodyH = 0.36f; }   // van: tall box
    const float yb = 0.30f + bodyH;                                                   // body centre height
    box(fr, 0.f, 0.f, yb, len, wid, bodyH, c.col, 0.f);                               // body
    const float yc = yb + bodyH + cabH;
    box(fr, cabF, 0.f, yc - 0.02f, cabLen, wid - 0.07f, cabH - 0.02f, glass, 0.f);   // cabin glass
    box(fr, cabF, 0.f, yc + cabH - 0.02f, cabLen - 0.05f, wid - 0.05f, 0.04f, c.col, 0.f);   // roof
    for (int i = 0; i < 4; i++){ const float f = (i & 1) ? -1.35f : 1.35f * (len / 2.15f), l = (i & 2) ? -wid : wid; box(fr, f, l, 0.30f, 0.30f, 0.12f, 0.30f, tyre, 0.f); }
    const float tg = 0.7f + 1.6f * (float)c.brake;                                    // tail light glow: brighter when braking
    box(fr, -len - 0.01f, 0.58f * wid, yb + 0.05f, 0.03f, 0.22f * wid, 0.07f, red, tg);
    box(fr, -len - 0.01f, -0.58f * wid, yb + 0.05f, 0.03f, 0.22f * wid, 0.07f, red, tg);
    box(fr, len + 0.01f, 0.60f * wid, yb + 0.05f, 0.03f, 0.20f * wid, 0.07f, lamp, 0.35f);
    box(fr, len + 0.01f, -0.60f * wid, yb + 0.05f, 0.03f, 0.20f * wid, 0.07f, lamp, 0.35f);
}

static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec4 cg;
uniform mat4 uVP; out vec3 vn; out vec3 wp; out vec4 vcg;
void main(){ wp = p; vn = n; vcg = cg; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision highp float;
in vec3 vn; in vec3 wp; in vec4 vcg; uniform vec3 uCam; uniform float uNight; out vec4 o;
void main(){
  vec3 N = normalize(vn); if (!gl_FrontFacing) N = -N;
  vec3 base = pow(vcg.rgb, vec3(2.2));
  vec3 L = SUNL; float d = max(dot(N, L), 0.0), wrap = max(dot(N, L) * 0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.20, 0.18, 0.13), vec3(0.32, 0.39, 0.50), N.y * 0.5 + 0.5);
  vec3 sun = vec3(1.0, 0.93, 0.78);
  vec3 lit = base * (amb + sun * (0.78 * d + 0.12 * wrap));
  float e = vcg.a * (0.6 + 1.8 * uNight);                                  // lamps glow stronger at night
  lit += base * e * 2.2;
  vec3 c = pow(lit, vec3(1.0 / 2.2));
  c = mix(c, vec3(0.62, 0.80, 0.95), clamp(length(uCam - wp) / 3750.0, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";
static GLuint sh(GLenum t, const char* s){ GLuint x = glCreateShader(t); SunLight::shaderSource(x, s); glCompileShader(x); return x; }

// call once with a current GL context, after Road::init()
static void init(){
    if (gOk) return;
    build(); if (gSamples.empty()) return;
    gProg = glCreateProgram(); glAttachShader(gProg, sh(GL_VERTEX_SHADER, VS)); glAttachShader(gProg, sh(GL_FRAGMENT_SHADER, FS)); glLinkProgram(gProg); SunLight::attach(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uCam = glGetUniformLocation(gProg, "uCam"); uNight = glGetUniformLocation(gProg, "uNight");
    glGenVertexArrays(1, &gVao); glBindVertexArray(gVao);
    glGenBuffers(1, &gVbo); glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 40, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 40, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 40, (void*)24);
    glGenBuffers(1, &gIbo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIbo);
    glBindVertexArray(0);
    for (int i = 0; i < MAXV; i++) gV[i].live = false;
    gOk = true;
}

// a car reaches the end of its road at a node: continue on one of the other roads there (mostly straight on). false = dead end -> caller respawns it
static bool turnAtNode(Veh& c){
    const auto& defs = Road::edgeDefs(); if ((size_t)c.edge >= defs.size()) return false;
    const int node = c.dir > 0 ? defs[c.edge].b : defs[c.edge].a;
    if (node < 0 || (size_t)node >= Signals::gExits.size()) return false;
    const std::vector<Signals::Exit>& ex = Signals::gExits[node];
    const double ix = std::sin(c.h), iz = std::cos(c.h);
    int cand[12]; double dots[12]; int n = 0;
    for (size_t k = 0; k < ex.size() && n < 12; k++){ if (ex[k].edge == c.edge) continue; const double d = ix * ex[k].ox + iz * ex[k].oz; if (d < -0.8) continue; cand[n] = (int)k; dots[n] = d; n++; }
    if (!n) return false;
    int pick = 0; for (int i = 1; i < n; i++) if (dots[i] > dots[pick]) pick = i;
    if (n > 1 && rnd() > 0.65) pick = (int)(rnd() * n) % n;
    const Signals::Exit& x = ex[cand[pick]];
    const double x0 = c.x, z0 = c.z, h0 = c.h;
    c.edge = x.edge; c.dir = x.dir; c.s = x.s; c.lane = std::max(1.2, Road::gNet.roads[x.edge].hw * 0.5);
    if (dots[pick] < 0.7) c.v *= 0.6;                                         // slow down for the turn
    place(c);
    c.ox = x0 - c.x; c.oz = z0 - c.z; c.oh = h0 - c.h; while (c.oh > 3.14159265) c.oh -= 6.2831853; while (c.oh < -3.14159265) c.oh += 6.2831853;
    return true;
}

// px, pz, pspeed, pheading: the player's car. Returns the speed factor the player keeps after a bump (1 = no contact).
static double update(double dt, double px, double pz, double pheading, double pspeed, bool& bumped){
    bumped = false; double keep = 1.0;
    Signals::tick(dt);                                  // the lights keep cycling even with traffic switched off
    if (!gOk || !gOn) return keep;
    for (int i = 0; i < MAXV; i++){
        Veh& c = gV[i];
        if (!c.live){ respawn(c, px, pz, true); continue; }
        const Road::Curve& cv = Road::gNet.roads[c.edge]; const double len = std::max(1.0, cv.length());
        // slow down in bends: look 25 m ahead and compare the headings
        { const double u0 = c.s / len, u1 = std::min(std::max((c.s + c.dir * 25.0) / len, 0.0), 1.0);
          const Road::V3 a = cv.getTangentAt(u0), b = cv.getTangentAt(u1);
          const double la = std::hypot(a.x, a.z), lb = std::hypot(b.x, b.z); double dot = (la > 1e-6 && lb > 1e-6) ? (a.x * b.x + a.z * b.z) / (la * lb) : 1.0;
          const double bend = std::min(std::max((1.0 - dot) * 6.0, 0.0), 1.0);
          double want = c.vWant * (1.0 - 0.55 * bend);
          // keep distance to a car or the player right ahead in the same lane
          for (int j = 0; j < MAXV + 1; j++){
              double ox, oz; if (j == MAXV){ ox = px; oz = pz; } else { const Veh& o = gV[j]; if (&o == &c || !o.live) continue; ox = o.x; oz = o.z; }
              const double fx = std::sin(c.h), fz = std::cos(c.h), dx = ox - c.x, dz = oz - c.z; const double along = dx * fx + dz * fz, side = std::fabs(dx * fz - dz * fx);
              if (along > 0.0 && along < 22.0 && side < 2.2){ want = std::min(want, std::max(0.0, (along - 6.0) * 0.5)); }
          }
          // traffic light ahead: stop at the line on red / amber (unless too close to stop comfortably), roll off again on green
          { double dl, rem; int col;
            if (Signals::ahead(c.edge, c.s, c.dir, dl, col, rem) && col != Signals::GRN){
                const double df = dl - 2.4;                                       // front bumper to the stop line
                if (df > -0.8 && c.v * c.v / (2.0 * std::max(df, 0.25)) < 6.5) want = std::min(want, df < 0.6 ? 0.0 : std::sqrt(2.0 * 3.0 * (df - 0.3)));
            } }
          if (c.hitT > 0.0){ c.hitT -= dt; want = 0.0; }
          const double a2 = (want < c.v) ? 9.0 : 3.0; const double nv = c.v + std::min(std::max(want - c.v, -a2 * dt), a2 * dt);
          c.brake += ((nv < c.v - 0.02 * dt * 60 ? 1.0 : 0.0) - c.brake) * std::min(1.0, 8.0 * dt);
          c.v = nv; }
        c.s += c.dir * c.v * dt;
        { const bool toA = c.dir < 0 && c.s < 8.0, toB = c.dir > 0 && c.s > len - 8.0;
          if (toA || toB){
              const auto& defs = Road::edgeDefs(); const int node = ((size_t)c.edge < defs.size()) ? (toB ? defs[c.edge].b : defs[c.edge].a) : -1;
              if (!Signals::hasExit(node, c.edge)){ respawn(c, px, pz, false); if (!c.live) continue; }                  // dead end: a new car appears elsewhere
              else if (c.s < 2.0 || c.s > len - 2.0){ if (!turnAtNode(c)){ respawn(c, px, pz, false); if (!c.live) continue; } }   // junction: drive on through it
          } }
        place(c);
        if (c.ox != 0.0 || c.oz != 0.0 || c.oh != 0.0){                                // swing out of the turn smoothly
            const double k = std::exp(-1.6 * dt); c.ox *= k; c.oz *= k; c.oh *= k;
            if (std::fabs(c.ox) + std::fabs(c.oz) < 0.02 && std::fabs(c.oh) < 0.01) c.ox = c.oz = c.oh = 0.0;
            c.x += c.ox; c.z += c.oz; c.h += c.oh; }
        const double d = std::hypot(c.x - px, c.z - pz);
        if (d > 360.0){ respawn(c, px, pz, false); continue; }
        if (d < 3.0 && c.hitT <= 0.0){           // contact: boxes are ~4.4 m long, a circle test is good enough here
            const double rvx = std::sin(pheading) * pspeed - std::sin(c.h) * c.v, rvz = std::cos(pheading) * pspeed - std::cos(c.h) * c.v;
            const double rel = std::hypot(rvx, rvz);
            if (rel > 1.5){
                // v-realism: impact strength scales with the closing speed (momentum-style), the AI car is shoved away and spun a little, then recovers
                const double sev = std::min(std::max((rel - 1.5) / 25.0, 0.0), 1.0);                      // 0 = tap, 1 = hard hit (>= ~95 km/h closing speed)
                keep = std::min(keep, 0.8 - 0.45 * sev); bumped = true;
                c.hitT = 1.5 + 2.0 * sev; c.v *= 0.35 - 0.2 * sev;
                const double ax = c.x - px, az = c.z - pz, al = std::max(1e-3, std::hypot(ax, az));
                const double push = 0.6 + 1.8 * sev;                                                       // metres the car is thrown sideways (decays smoothly via ox/oz/oh)
                c.ox += ax / al * push; c.oz += az / al * push;
                const double side = std::sin(pheading) * (az / al) - std::cos(pheading) * (ax / al);        // which side of the player's path it was hit on
                c.oh += (side >= 0.0 ? 1.0 : -1.0) * (0.12 + 0.45 * sev);
            }
        }
    }
    return keep;
}

static void draw(const float* VP, const float* eye, float night, float distScale){
    if (!gOk || !gOn) return;
    gVert.clear(); gIdx.clear();
    const double lim = 320.0 * distScale;
    for (int i = 0; i < MAXV; i++){ const Veh& c = gV[i]; if (!c.live) continue; const double dx = c.x - eye[0], dz = c.z - eye[2]; if (dx * dx + dz * dz > lim * lim) continue; addCar(c); }
    if (gIdx.empty()) return;
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uCam, 1, eye); glUniform1f(uNight, night);
    glBindVertexArray(gVao);
    glBindBuffer(GL_ARRAY_BUFFER, gVbo); glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(gVert.size() * 4), gVert.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIbo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(gIdx.size() * 2), gIdx.data(), GL_STREAM_DRAW);
    glDrawElements(GL_TRIANGLES, (GLsizei)gIdx.size(), GL_UNSIGNED_SHORT, 0);
    glBindVertexArray(0);
}

} // namespace Traffic

// Sunny Drift - grass: crossed alpha-tested 3D cards up to ~30 m, then the SAME tufts as camera-facing 2D billboards (v441), natural wind sway.
//  * a ring-buffer grid of tufts (0.195 m spacing = 8x denser, ~20 m radius) follows the camera: only cells that newly come into range are computed, a few hundred per frame,
//    so there is no stall. A cell gets a tuft only where the ground is really grass (colour test on the ground colour, away from road / dirt track / sand / river / lake).
//  * one instanced draw call; the blade shape, lean and wind sway are made in the vertex shader (no per-blade CPU work)
//  * tufts fade out by shrinking with distance and are pressed lower around the car
#pragma once
#include "pond.h"
#include "village.h"
#include <GLES3/gl3.h>
#include <cmath>
#include <climits>
#include <vector>
#include <algorithm>
#include "terrain.h"
#include "cablecar.h"
#include "sun_light.h"
#include "quality.h"
#include "grass_card.h"

namespace GrassGL {

static const int   N = 240;                // v388: near 3D grid 128 x 0.30 m = 38 m window (radius ~19 m); beyond that the cheap far layer takes over (was 400 = 60 m radius, mostly invisible/shrunk tufts = lag)
static const float S = 0.34f;              // v305: metres per cell (was 0.21; window = 40.8 m, 28 % fewer tufts, each one wider below): 8x as many tufts per m2 as the old 0.55 m grid (~130 blades / m2)
static const int   PER_FRAME = 3000;       // max new cells computed per frame
// second, coarse grid for the FAR grass: 240 x 0.5 m = 120 m window (radius 60 m), billboards only. The fine grid above ends at ~20 m, this one carries the lawn out to ~60 m.
static const int   N2 = 300;         // v388: far billboard grid 260 x 0.80 m = 208 m window, radius ~104 m
static const float S2 = 0.55f;        // sparser spacing, each far tuft is drawn bigger (uSz) to keep the lawn looking filled
static const int   PER_FRAME2 = 1000;
// graphics level (0 Low, 1 Normal, 2 High): grass is ALWAYS drawn, but Low gets a smaller 3D zone, thinner billboards and a shorter far range
static const float BB0 = 15.f, BB1 = 21.f;                    // v441: 3D cards -> 2D billboards (same tufts) between 25 and 30 m
static const float Q_NEAR[3]  = {28.0f, 28.0f, 28.0f};      // 3D-to-billboard transition radius
static const float Q_KEEP[3]  = {1.0f, 1.0f, 1.0f}; // share of fine-grid cells (beyond the 3D zone) that get a billboard
static const float Q_KEEP2[3] = {1.0f, 1.0f, 1.0f}; // share of coarse-grid cells that get a billboard
static const float Q_RANGE[3] = {0.75f, 1.00f, 1.20f}; // multiplies the far grass distance

static GLuint gProg = 0, gVbo = 0, gVao = 0; static GLint uVP, uCam, uTime, uFadeN, uWideN, uCardsN, uOutN = -1, uBillN = -1, uCardL = -1;
static std::vector<float> gData;            // N*N*8 : x, y, z, scale | r, g, b, seed
static std::vector<long> gKX, gKZ;
static std::vector<float> gData2; static std::vector<long> gKX2, gKZ2;   // coarse far grid
static bool gOk = false, gDirty = false;
static std::vector<float> gPress, gPDir;                 // v369: per-tuft 'flattened by a tyre' 0..1 (fine grid), fades back up slowly, reset when the cell is recomputed
static float gPrevW[6][2]; static bool gPrevOk[6] = {false, false, false, false, false, false}; static float gAccDt = 0.f, gLastT = -1.f;
static GLuint gVboF = 0, gVaoF = 0; static bool gOkF = false;   // far 3D layer

// 3D grass from alpha-tested texture cards: every tuft is a few crossed cards fixed in the world (they never turn to face the camera).
// Near tufts use NB_NEAR cards; distant tufts use NB_FAR.
static const int NB_NEAR = 3, NB_FAR = 2;
static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec4 aP; layout(location=1) in vec4 aC;
uniform mat4 uVP; uniform vec3 uCam; uniform float uTime; uniform vec4 uFade; uniform float uWide; uniform float uCards; uniform vec2 uOut; uniform float uBill;
out vec2 vUv; out float vT; out vec3 vCol; out float vD; out float vW; out float vS; 
float h(float n){ return fract(sin(n*91.345 + 17.7)*43758.5453); }
const vec2 Q[6] = vec2[6](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
void main(){
  float seed = aC.w*61.0; vec3 base = aP.xyz;
  float d = length(base.xz - uCam.xz);
  float r = h(seed + 5.1);
  // v441: every tuft has one hash r. The 3D cards dissolve OUT over uOut (25-30 m) while the SAME tuft appears as a camera-facing billboard over uFade (25-30 m): no gap, no density change.
  float inS = (uFade.x < 0.0) ? 1.0 : ((r < smoothstep(uFade.x, uFade.y, d)) ? 1.0 : 0.0);
  float outS = (r < smoothstep(uOut.x, uOut.y, d)) ? 0.0 : 1.0;
  float fade = inS*outS*(1.0 - smoothstep(uFade.z, uFade.w, d));
  // v442: aP.w = scale + 2 * code, code = press (4 bits) * 256 + direction (8 bits): the tuft is flattened by a tyre / the underbody and lies down along the direction the car went
  float pcode = floor(aP.w*0.5), pscale = aP.w - 2.0*pcode, ppq = floor(pcode/256.0);
  float press = ppq/15.0, pda = (pcode - ppq*256.0)*(6.2831853/256.0); vec2 pdir = vec2(cos(pda), sin(pda));
  if (pscale*fade < 0.01){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vUv = vec2(0.0); vT = 0.0; vCol = vec3(0.0); vD = 0.0; vW = 0.0; vS = 0.0; return; }
  int cd = gl_VertexID/6; vec2 q = Q[gl_VertexID - cd*6];
  float tall = h(seed + 2.7);
  float hgt = (0.10 + 0.30*tall*tall + 0.08*tall)*1.8*pscale*fade;                      // tuft height
  float hw = (0.07 + 0.26*hgt)*(0.9 + 0.3*h(seed + 1.1))*1.2*uWide;
  float ang = h(seed + 4.1)*3.14159265 + float(cd)*3.14159265/uCards;                // cards crossed evenly, fixed in the world
  vec2 side = vec2(cos(ang), sin(ang));
  if (uBill > 0.5){ vec2 vd = base.xz - uCam.xz; vd /= max(length(vd), 0.001); side = vec2(-vd.y, vd.x); }   // 2D billboard: one card that always squares up to the camera (stays upright)
  const vec2 WD = vec2(0.85, 0.53);
  float w = (sin(dot(base.xz, WD)*0.6 - uTime*1.2 + h(seed)*6.0)*0.5 + sin(base.x*0.31 + base.z*0.23 - uTime*0.8 + h(seed + 3.3)*6.0)*0.5)*0.05;
  float t = q.y;
  vec3 pos = base;
  float lie = press*(0.55 + 0.45*h(seed + 6.6));                                    // a few tufts lie down a little less than their neighbours
  float bend = lie*smoothstep(0.0, 1.0, t*1.15);                                       // 0 at the root .. lie at the tip
  pos.xz += side*q.x*hw*(1.0 - 0.25*lie) + WD*(w*0.5 + 0.09)*hgt*t*t*(1.0 - lie) + pdir*(hgt*t*0.95*bend + 0.04*lie*hgt);
  pos.y += t*hgt*(1.0 - 0.80*bend) - 0.02*(1.0 - t);
  vUv = vec2(q.x*0.5 + 0.5, t); vT = t; vCol = aC.rgb; vW = w; vD = length(pos - uCam); vS = h(seed + 8.3);
  gl_Position = uVP*vec4(pos, 1.0);
}
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision mediump float;
in vec2 vUv; in float vT; in vec3 vCol; in float vD; in float vW; in float vS; out vec4 o;
uniform sampler2D uCard;
void main(){
  vec4 tx = texture(uCard, vUv); if (tx.a < 0.36) discard;                           // ALPHA TEST: blades are cut out of the grass card texture
  vec3 tint = clamp(vec3((vCol.r/max(vCol.g, 0.01))/0.667, 1.0, (vCol.b/max(vCol.g, 0.01))/0.422), 0.7, 1.4);
  vec3 alb = tx.rgb * tint * clamp(vCol.g/0.534, 0.6, 1.3) * (0.86 + 0.28*vS);
  float dry = smoothstep(0.80, 0.96, vS);                                            // some tufts are older, yellowish-dry
  alb = mix(alb, vec3(0.71, 0.65, 0.42)*(0.60 + 0.50*vT), dry*0.55);
  vec3 L = SUNL;
  float ao = 0.45 + 0.65*pow(vT, 0.7);
  float nd = L.y; float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.22, 0.27, 0.15), vec3(0.50, 0.66, 0.95), 0.85)*0.85;
  vec3 c = alb*(amb + vec3(1.08, 1.0, 0.82)*(0.45*d + 0.40*wrap))*ao;
  c += vec3(0.05, 0.07, 0.01) * max(vW, 0.0) * vT;
  float fog = 1.0 - exp(-pow(vD/2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

static inline float hash2(long a, long b, int s){ unsigned x = (unsigned)(a*374761393L + b*668265263L + s*2246822519L); x = (x ^ (x >> 13)) * 1274126177u; x ^= x >> 16; return (x & 0xFFFFFF) / 16777216.f; }
static inline float ss(float a, float b, float x){ x = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return x*x*(3 - 2*x); }

static void init(){
    gData.assign((size_t)N*N*8, 0.f); gPress.assign((size_t)N*N, 0.f); gPDir.assign((size_t)N*N, 0.f); gData2.assign((size_t)N2*N2*8, 0.f); gKX2.assign((size_t)N2*N2, LONG_MIN); gKZ2.assign((size_t)N2*N2, LONG_MIN); gKX.assign((size_t)N*N, LONG_MIN); gKZ.assign((size_t)N*N, LONG_MIN);
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    SunLight::shaderSource(v, VS); glCompileShader(v); SunLight::shaderSource(f, FS); glCompileShader(f);
    gProg = glCreateProgram(); glAttachShader(gProg, v); glAttachShader(gProg, f); glLinkProgram(gProg);
    GLint ok = 0; glGetProgramiv(gProg, GL_LINK_STATUS, &ok); if (!ok){ gOk = false; return; }
    SunLight::attach(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uCam = glGetUniformLocation(gProg, "uCam"); uTime = glGetUniformLocation(gProg, "uTime"); uCardL = glGetUniformLocation(gProg, "uCard"); GrassCard::make();
    glGenVertexArrays(1, &gVao); glBindVertexArray(gVao);
    glGenBuffers(1, &gVbo); glBindBuffer(GL_ARRAY_BUFFER, gVbo); glBufferData(GL_ARRAY_BUFFER, gData.size()*4, gData.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
    glBindVertexArray(0); gOk = true;
    // far layer: same program, fewer cards per tuft
    uFadeN = glGetUniformLocation(gProg, "uFade"); uWideN = glGetUniformLocation(gProg, "uWide"); uCardsN = glGetUniformLocation(gProg, "uCards"); uOutN = glGetUniformLocation(gProg, "uOut"); uBillN = glGetUniformLocation(gProg, "uBill");
    glGenVertexArrays(1, &gVaoF); glBindVertexArray(gVaoF);
    glGenBuffers(1, &gVboF); glBindBuffer(GL_ARRAY_BUFFER, gVboF); glBufferData(GL_ARRAY_BUFFER, 32, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
    glBindVertexArray(0); gOkF = true;
}

// one cell: where its tuft stands, how big it is (0 = no grass here) and the ground colour under it
static void compute(long cx, long cz, float S, float* o){
    const double x = (cx + 0.1 + 0.8*hash2(cx, cz, 1)) * S, z = (cz + 0.1 + 0.8*hash2(cx, cz, 2)) * S;
    o[0] = (float)x; o[2] = (float)z; o[1] = 0; o[3] = 0; o[4] = o[5] = o[6] = 0; o[7] = hash2(cx, cz, 3);
    float cl = Road::clearance((float)x, (float)z);
    // The winding mountain road is generated by Terrain, not Road's road grid.
    // Include its actual edge distance too, otherwise meadow tufts can spawn on its asphalt.
    if (Terrain::TRK.on){
        const double td = Terrain::trackDist(x, z);
        if (td < 1e8) cl = std::min(cl, (float)(td - 0.5 * Terrain::TRK_W));
    }
    // Keep tall grass well clear of every carriageway and its verge. The extra
    // margin accounts for leaning blades, wide cards and the coarse placement grid.
    const float cut = S > 0.4f ? 3.0f : 2.3f; if (cl < cut) return;
    if (Terrain::summitCleared(x, z, 0.0) || CableCar::blocked(x, z, 1.0)) return;                                                 // the hilltop is paved / built over
    if (Terrain::gLake.on && Terrain::lakeDn(x, z) < 1.15) return;                                 // lake + beach
    if (Terrain::seaD(x, z) > 0 && Terrain::meshH(x, z) < 0.25) return;                            // v481: no grass in / under the sea
    if (Pond::waterAt(x, z) > 0) return;                                                           // v481: nor in a pond
    for (const Village::Building& b : Village::gB) if (std::fabs(x - b.x) < b.hx * 0.8 && std::fabs(z - b.z) < b.hx * 0.8) return;   // v481: nor inside a house
    if (x > 1280.0 && x < 2880.0){ double c = 0; if (x > 1560.0 && x < 2860.0){ const double u = (x - 1560.0) / 1300.0, q = std::sin(3.141592653589793 * u); c = 100.0 * std::sin(6.283185307179586 * u) * q * q; }
        if (std::fabs(z - c) < 17.0) return; }                                                     // v481: nor on the bridge approach road (same curve as strait_bridge.h)
    if (River::groundH(x, z) < -0.10) return;                                                      // river bed
    double r = 0.300, g = 0.450, b = 0.190; Terrain::grassColor(x, z, Terrain::fieldH(x, z), r, g, b);
    const float gk = ss(1.04f, 1.14f, (float)(g / std::max(r, 0.01))) * (g > b * 1.5 ? 1.f : 0.f);   // sand, dirt, rock and snow are not green
    if (gk <= 0.f) return;
    o[3] = gk * ss(cut, cut + 2.6f, cl) * (0.75f + 0.5f * hash2(cx, cz, 4));
    o[1] = (float)Terrain::meshH(x, z); o[4] = (float)r; o[5] = (float)g; o[6] = (float)b;
}

static void updateGrid(const float* eye, int N, float S, std::vector<float>& data, std::vector<long>& kx, std::vector<long>& kz, int budget, float nearM, int nearBudget){
    // v322: two passes. Pass 0 fills the cells close to the camera FIRST (big budget, nearest = what you actually see); pass 1 does the rest with the normal budget.
    const long ccx = (long)std::floor(eye[0] / S), ccz = (long)std::floor(eye[2] / S), x0 = ccx - N/2, z0 = ccz - N/2;
    const float nc = nearM / S, nc2 = nc * nc;
    for (int pass = 0; pass < 2; pass++){
        int& bud = pass == 0 ? nearBudget : budget;
        for (int j = 0; j < N; j++){
            const long cz = z0 + (((j - z0) % N) + N) % N;
            for (int i = 0; i < N; i++){
                const long cx = x0 + (((i - x0) % N) + N) % N; const size_t s = (size_t)j*N + i;
                if (kx[s] == cx && kz[s] == cz) continue;
                const float ddx = (float)(cx - ccx), ddz = (float)(cz - ccz); const bool isNear = ddx*ddx + ddz*ddz <= nc2;
                if (isNear != (pass == 0)) continue;
                if (bud <= 0) { if (kx[s] != LONG_MIN) data[s*8+3] = 0; continue; }                  // out of budget: hide the stale tuft until its turn
                compute(cx, cz, S, &data[s*8]); kx[s] = cx; kz[s] = cz; bud--; gDirty = true; if (&data == &gData){ gPress[s] = 0.f; gPDir[s] = 0.f; }
            }
        }
    }
}
static void update(const float* eye){
    if (!gOk) return;
    static bool first = true;                                                    // v322: first call (loading screen) fills the whole near area at once, so the grass is already there when the game starts
    const float ck = Quality::cellK;                                               // v487: fewer new cells per frame while the frame rate is low
    updateGrid(eye, N, S, gData, gKX, gKZ, first ? 1000000 : (int)(PER_FRAME * ck), 16.f, first ? 1000000 : (int)(3000 * ck));
    if (gOkF) updateGrid(eye, N2, S2, gData2, gKX2, gKZ2, first ? 1000000 : (int)(PER_FRAME2 * ck), 34.f, first ? 1000000 : (int)(1800 * ck));
    first = false;
}

// v366: fill the WHOLE grass area once during loading (CPU only), so the grass is already there at the first frame
static void prefill(float x, float z){ if (!gOk) return; const float e[3] = {x, 0.f, z}; update(e); }

// v369: tyres press the grass flat. Call once per frame for each wheel (world x, z); the path since last frame is filled in so fast driving leaves a continuous track.
static void stamp(float x, float z, float dirx, float dirz, float R, float k){
    const float ang = std::atan2(dirz, dirx);
    const long c0x = (long)std::floor((x - R)/S), c1x = (long)std::floor((x + R)/S), c0z = (long)std::floor((z - R)/S), c1z = (long)std::floor((z + R)/S);
    for (long cz = c0z; cz <= c1z; cz++) for (long cx = c0x; cx <= c1x; cx++){
        const size_t i = (size_t)(((cx % N) + N) % N), j = (size_t)(((cz % N) + N) % N), s = j*N + i;
        if (gKX[s] != cx || gKZ[s] != cz || gData[s*8+3] < 0.01f) continue;
        const float dx = gData[s*8] - x, dz = gData[s*8+2] - z, dd = std::sqrt(dx*dx + dz*dz); if (dd >= R) continue;
        const float p = k * ss(R, 0.45f * R, dd);                                          // full inside the contact patch, easing out to the edge of the track
        if (p >= gPress[s] * 0.8f){ gPDir[s] = ang < 0.f ? ang + 6.2831853f : ang; }       // it lies the way the latest wheel went
        if (p > gPress[s]) gPress[s] = p;
    }
}
// w = 0..3 the four tyres (R 0.55 m), 4 / 5 = the underbody between the front / rear tyres (R 0.95 m, a little less flat)
static void pressWheel(int w, float x, float z, float hx = 0.f, float hz = 1.f){
    if (!gOk || w < 0 || w > 5) return;
    const float R = w < 4 ? 0.55f : 0.95f, k = w < 4 ? 1.f : 0.75f;
    float ux = hx, uz = hz;                                                                  // direction of travel (the car's heading until it has moved)
    if (gPrevOk[w]){ const float dx = x - gPrevW[w][0], dz = z - gPrevW[w][1], dd = std::sqrt(dx*dx + dz*dz);
        if (dd > 0.02f){ ux = dx / dd; uz = dz / dd; }
        if (dd < 8.f){ const int n = (int)std::ceil(dd / 0.15f); for (int q = 1; q < n; q++){ const float t = (float)q / n; stamp(gPrevW[w][0] + dx*t, gPrevW[w][1] + dz*t, ux, uz, R, k); } } }
    stamp(x, z, ux, uz, R, k); gPrevW[w][0] = x; gPrevW[w][1] = z; gPrevOk[w] = true;
}

static void draw(const float* VP, const float* eye, const float* car, float tSec){
    if (!gOk) return;
    update(eye);
    { const float dt = gLastT < 0.f ? 0.f : std::min(0.1f, std::max(0.f, tSec - gLastT)); gLastT = tSec; gAccDt += dt; }
    // only tufts that exist and are inside the view are sent to the GPU (8x more tufts than before, so this keeps the draw cheap)
    float pl[5][4];
    for (int i = 0; i < 5; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) pl[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(pl[i][0]*pl[i][0] + pl[i][1]*pl[i][1] + pl[i][2]*pl[i][2]); if (l > 1e-6f) for (int j = 0; j < 4; j++) pl[i][j] /= l; }
    static std::vector<float> vis, visF, visC, visB; static int gCullTick = 0; const bool recull = (gCullTick++ & 1) == 0;   // visible lists are rebuilt every 2nd frame (wider margin below hides the edge), the other frames reuse them
    if (recull){ vis.clear(); visF.clear(); visC.clear(); visB.clear(); }
    const int lv = Quality::level < 0 ? 0 : (Quality::level > 2 ? 2 : Quality::level);
    const int gm = Quality::grassMode == 2 ? 2 : 0; // 2 = every tuft is one camera-facing card // v378: near grass stays 3D; distant grass uses matching 2D billboard cards
    const float nearR = gm == 2 ? 0.f : (gm == 1 ? 1000.f : Q_NEAR[lv]), nr2 = nearR*nearR, keep = gm == 2 ? 1.01f : Q_KEEP[lv], keep2 = gm == 2 ? 1.01f : Q_KEEP2[lv];
    const float rangeK = Q_RANGE[lv] * Quality::grassScale;                     // far grass distance factor (Low shorter, "Grass distance" setting still applies)
    const float fineR = N * S * 0.5f; // fine grid radius
    const float farR  = std::min(N2 * S2 * 0.5f * rangeK, N2 * S2 * 0.5f * 0.94f);   // v413: never past the coarse grid edge (a hard grid edge showed as a line)                                // coarse grid radius (up to ~60 m)
    const float farIn0 = 34.f, farIn1 = 41.f;                                   // v388: far billboards grow in while the 3D tufts shrink out (14-19 m)
    // fine grid: 3D blades near the camera / car, billboards beyond
    const float pressDecay = gAccDt * 0.04f; if (recull) gAccDt = 0.f;           // flattened grass springs back in ~25 s
    if (recull) for (size_t s = 0; s < (size_t)N*N; s++){
        float tmp[8]; const float* d = &gData[s*8]; if (d[3] < 0.01f) continue;
        if (gPress[s] > 0.f){ gPress[s] = std::max(0.f, gPress[s] - pressDecay); if (gPress[s] > 0.f){ const int pq = (int)std::lround(gPress[s] * 15.f); if (pq > 0){ for (int q = 0; q < 8; q++) tmp[q] = d[q];
            const int dq = (int)std::lround(gPDir[s] * (256.f / 6.2831853f)) & 255; tmp[3] = tmp[3] * (1.f - 0.12f * gPress[s]) + 2.f * (float)(pq * 256 + dq); d = tmp; } } }
        float q2 = 0.f; { const float gdx = d[0] - eye[0], gdz = d[2] - eye[2]; q2 = gdx*gdx + gdz*gdz; if (q2 > 41.f*41.f) continue; }
        bool out = false; const float cy = d[1] + 0.2f;
        for (int i = 0; i < 5 && !out; i++) if (pl[i][0]*d[0] + pl[i][1]*cy + pl[i][2]*d[2] + pl[i][3] < -2.5f) out = true;
        if (out) continue;
        const float ex = d[0] - eye[0], ez = d[2] - eye[2], cx = d[0] - car[0], cz = d[2] - car[2];
        (void)ex; (void)ez; (void)cx; (void)cz;
        if (gm != 2 && q2 < (BB1 + 1.f)*(BB1 + 1.f)) vis.insert(vis.end(), d, d + 8);                              // 3D cards (dissolve out 25-30 m)
        if (gm == 2 || q2 > (BB0 - 1.f)*(BB0 - 1.f)) visB.insert(visB.end(), d, d + 8);                           // the same tufts as 2D billboards (appear 25-30 m)                          // v388: fine grid = near 3D tufts only (the far layer handles distance)
    }
    const int cntNear = (int)(vis.size() / 8);
    // coarse grid: billboards only, from the end of the fine grid out to ~60 m
    if (recull && gOkF) for (size_t s = 0; s < (size_t)N2*N2; s++){
        const float* d = &gData2[s*8]; if (d[3] < 0.01f) continue;
        { const float gdx = d[0] - eye[0], gdz = d[2] - eye[2], q = gdx*gdx + gdz*gdz; if (q > farR*farR || q < (farIn0-1.f)*(farIn0-1.f)) continue; }
        { const float gx0 = d[0] - eye[0], gz0 = d[2] - eye[2], gd = std::sqrt(gx0*gx0 + gz0*gz0); const float kk = (keep2 + (1.f - keep2) * (1.f - ss(farIn0, farIn0 + 14.f, gd))) * (1.f - 0.65f * ss(farIn0 + 14.f, farR, gd)); if (d[7] >= keep2 * (1.f - 0.5f * ss(40.f, farR, gd))) continue; }   // v378: preserve the same tuft coverage; no distance thinning
        bool out = false; const float cy = d[1] + 0.2f;
        for (int i = 0; i < 5 && !out; i++) if (pl[i][0]*d[0] + pl[i][1]*cy + pl[i][2]*d[2] + pl[i][3] < -2.5f) out = true;
        if (out) continue;
        visC.insert(visC.end(), d, d + 8);
    }
    const int cntC = (int)(visC.size() / 8), cntB = (int)(visB.size() / 8);
    if (!cntNear && !cntC && !cntB) return;
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uCam, 1, eye); glUniform1f(uTime, tSec); GrassCard::bind(uCardL);
    if (cntNear){
        glUniform4f(uFadeN, -2.f, -1.f, 1000.f, 1001.f); glUniform2f(uOutN, BB0, BB1); glUniform1f(uBillN, 0.f); glUniform1f(uWideN, 1.0f); glUniform1f(uCardsN, (float)NB_NEAR);
        glBindVertexArray(gVao); glBindBuffer(GL_ARRAY_BUFFER, gVbo); glBufferData(GL_ARRAY_BUFFER, vis.size()*4, vis.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, NB_NEAR*6, cntNear);
    }
    if (gOkF && cntB){   // 25 .. 41 m: the same tufts as the 3D set, drawn as one camera-facing card (same texture, size, colour, wind, light)
        glUniform4f(uFadeN, gm == 2 ? -2.f : BB0, gm == 2 ? -1.f : BB1, 1000.f, 1001.f); glUniform2f(uOutN, farIn0, farIn1); glUniform1f(uBillN, 1.f); glUniform1f(uWideN, 0.96f); glUniform1f(uCardsN, 1.f);
        glBindVertexArray(gVaoF); glBindBuffer(GL_ARRAY_BUFFER, gVboF); glBufferData(GL_ARRAY_BUFFER, visB.size()*4, visB.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, cntB);
    }
    if (gOkF && cntC){   // beyond 41 m: coarse lawn, billboards
        glUniform4f(uFadeN, farIn0, farIn1, farR * 0.90f, farR); glUniform2f(uOutN, 100000.f, 100001.f); glUniform1f(uBillN, 1.f); glUniform1f(uWideN, 1.2f); glUniform1f(uCardsN, 1.f);
        glBindVertexArray(gVaoF); glBindBuffer(GL_ARRAY_BUFFER, gVboF); glBufferData(GL_ARRAY_BUFFER, visC.size()*4, visC.data(), GL_STREAM_DRAW);
        glDrawArraysInstanced(GL_TRIANGLES, 0, 6, cntC);
    }
    glBindVertexArray(0);
}

}   // namespace GrassGL

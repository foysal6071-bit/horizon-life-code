// Sunny Drift - Alpine meadow: wildflowers, tall meadow grass and shrubs (replaces the dense roadside forest).
//  Three ring-buffer layers that follow the camera, built exactly like GrassGL (only cells that newly come into range are computed, one instanced draw each):
//   * FLOWERS    - small wildflowers (daisy, buttercup, bellflower, pink, poppy, lilac) growing in colour patches, from ~2.5 m off the road edge outwards
//   * TALL GRASS - taller, swaying meadow grass clumps plus v419 fountain/foxtail grass with cream seed plumes in natural roadside and alpine patches
//   * BUSHES     - disabled in v398; meadow shrubs are not generated or drawn.
//                  about 14 % are SPIREA: a wide arching mound with fresh green leaves and flat white flower clusters (shader: sp = vSeed > 0.86)
//  Everything is made in the vertex shader from gl_VertexID (no meshes, no per-instance CPU work). Cells are only filled where the ground is real grass.
#pragma once
#include <GLES3/gl3.h>
#include <cmath>
#include <climits>
#include <vector>
#include <algorithm>
#include "sun_light.h"
#include "quality.h"
#include "terrain.h"
#include "road.h"
#include "river.h"
#include "village.h"
#include "tunnel.h"
#include "fence.h"
#include "wetland.h"
#include "cablecar.h"
#include <unordered_map>
#include <queue>
#include "nature_plan.h"
#include "grass_card.h"

namespace MeadowGL {

static inline float hash2(long a, long b, int s){ unsigned x = (unsigned)(a*374761393L + b*668265263L + s*2246822519L); x = (x ^ (x >> 13)) * 1274126177u; x ^= x >> 16; return (x & 0xFFFFFF) / 16777216.f; }
static inline float ss(float a, float b, float x){ x = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return x*x*(3 - 2*x); }
static inline float hs(float x, float y){ const float h = std::sin(x*127.1f + y*311.7f) * 43758.5453f; return h - std::floor(h); }
static float vn(float x, float y){ const float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy, u = fx*fx*(3 - 2*fx), v = fy*fy*(3 - 2*fy);
    return (hs(ix, iy)*(1-u) + hs(ix+1, iy)*u)*(1-v) + (hs(ix, iy+1)*(1-u) + hs(ix+1, iy+1)*u)*v; }

// ---------------------------------------------------------------------------------------------------------------------------------
// shaders
// ---------------------------------------------------------------------------------------------------------------------------------
#define MEADOW_WIND \
  "const vec2 WD = vec2(0.85, 0.53);\n" \
  "float windAt(vec3 b, float sd){ return (sin(dot(b.xz, WD)*0.6 - uTime*2.6 + sd*1.5)*0.5 + sin(b.x*0.31 + b.z*0.23 - uTime*1.7)*0.5)*0.2; }\n"

#define MEADOW_HEAD \
  "#version 300 es\n" \
  "layout(location=0) in vec4 aP; layout(location=1) in vec4 aC;\n" \
  "uniform mat4 uVP; uniform vec3 uCam; uniform vec3 uCar; uniform float uTime;\n" \
  "float h(float n){ return fract(sin(n*91.345 + 17.7)*43758.5453); }\n" \
  MEADOW_WIND

// ---- wildflowers: curved stem (9 v) + 2 leaves (6 v) + 10 petal slots (2 triangles each = 60 v) + centre disc (8 triangles = 24 v) = 99 vertices ----
// the species (0 daisy, 1 buttercup, 2 bellflower, 3 pink, 4 poppy, 5 cranesbill) is packed into aC.w: species = floor(aC.w*6)
static const char* FL_VS = MEADOW_HEAD R"GLSL(
out vec3 vCol; out float vPart; out float vR; out float vD; out float vH; out float vSp; out float vA; out vec3 vN; out vec3 vV; out float vU;
void main(){
  if (aP.w < 0.01){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vCol = vec3(0.0); vPart = 0.0; vR = 0.0; vD = 0.0; vH = 0.0; vSp = 0.0; vA = 0.0; vN = vec3(0.0, 1.0, 0.0); vV = vec3(0.0, 1.0, 0.0); vU = 0.0; return; }
  int k = gl_VertexID;
  float sp = floor(aC.w*10.0); float seed = fract(aC.w*10.0)*61.0;
  vec3 base = aP.xyz;
  float d = length(base.xz - uCam.xz);
  float fade = 1.0 - smoothstep(34.0, 43.0, d);                                       // v389: flowers visible further out
  float press = mix(0.25, 1.0, smoothstep(1.0, 2.6, length(base.xz - uCar.xz)));
  float hgt = (sp > 5.5 && sp < 7.5 ? 0.62 : (sp > 7.5 ? 0.48 : 0.36 + 0.40*h(seed + 2.7)))*aP.w*fade*press;                           // v389: taller stems so the heads rise above the grass instead of being hidden in it
  float w = windAt(base, h(seed));
  vec3 lean = vec3(WD.x, 0.0, WD.y)*(w*0.5 + 0.4)*hgt*0.30 + vec3(h(seed + 5.0) - 0.5, 0.0, h(seed + 6.0) - 0.5)*0.35*hgt;
  vec3 tip = base + vec3(0.0, hgt, 0.0) + lean;
  // per-species head: petal count, petal length / half-width, how far the petals cup upwards, size
  float nP = 8.0, pl = 1.0, hw = 0.20, cup = 0.05, size = 0.060;
  if (sp < 0.5){ nP = 10.0; pl = 1.0; hw = 0.30; cup = 0.04; size = 0.050; }        // daisy: many thin white rays
  else if (sp < 1.5){ nP = 5.0; pl = 0.88; hw = 0.60; cup = 0.72; size = 0.062; }   // buttercup: 5 broad glossy cups
  else if (sp < 2.5){ nP = 5.0; pl = 0.80; hw = 0.42; cup = 0.95; size = 0.062; }   // bellflower: deep nodding bell
  else if (sp < 3.5){ nP = 5.0; pl = 1.0; hw = 0.46; cup = 0.15; size = 0.052; }    // pink: flat, 5 wide petals
  else if (sp < 4.5){ nP = 4.0; pl = 1.15; hw = 0.80; cup = 0.60; size = 0.078; }   // poppy: 4 big papery cups
  else if (sp < 5.5){ nP = 5.0; pl = 1.0; hw = 0.50; cup = 0.30; size = 0.066; } // cranesbill
  else if (sp < 6.5){ nP = 0.0; pl = 0.1; hw = 0.2; cup = 0.0; size = 0.004; }  // fern: foliage only, no showy flower
  else if (sp < 7.5){ nP = 0.0; pl = 0.1; hw = 0.2; cup = 0.0; size = 0.004; }  // nettle: foliage only
  else if (sp < 8.5){ nP = 10.0; pl = 0.80; hw = 0.23; cup = 0.08; size = 0.070; } // dandelion: many narrow yellow rays
  else { nP = 10.0; pl = 0.95; hw = 0.32; cup = 0.55; size = 0.075; }            // thistle: clustered purple florets
  vec3 pos; float part = 0.0, rr = 0.0, hv = 0.0, uu = 0.0; vec3 nrm = vec3(0.0, 1.0, 0.0);
  float ang = h(seed + 4.1)*3.14159265;
  vec3 sv = vec3(cos(ang), 0.0, sin(ang));
  if (k < 9){                                                                       // curved stem: root -> mid -> head
    const int LV[9] = int[9](0, 0, 1, 0, 1, 1, 1, 1, 2);
    const int SD[9] = int[9](-1, 1, -1, 1, 1, -1, -1, 1, 0);
    int lv = LV[k]; float sd = float(SD[k]);
    float t = (lv == 0) ? 0.0 : ((lv == 1) ? 0.5 : 1.0);
    float wid = 0.0042*(1.0 - 0.35*t)*(lv == 2 ? 0.5 : 1.0);
    pos = base + sv*wid*sd + lean*t*t + vec3(0.0, hgt*t, 0.0) - vec3(0.0, 0.03*(1.0 - t), 0.0);
    hv = t; uu = sd; nrm = normalize(cross(sv, vec3(lean.x*2.0*t, hgt, lean.z*2.0*t)));
  } else if (k < 15){                                                               // two small leaves low on the stem
    int q = k - 9; int lf = q/3; int v = q - lf*3;
    float la = ang + float(lf)*3.14159265 + 0.6*h(seed + 11.0);
    vec3 dir = vec3(cos(la), 0.0, sin(la));
    vec3 at = base + vec3(0.0, hgt*(0.22 + 0.18*float(lf)), 0.0) + lean*0.05;
    float ll = (sp > 5.5 && sp < 6.5 ? 0.19 : (sp > 6.5 && sp < 7.5 ? 0.145 : 0.06 + 0.05*h(seed + 12.0)))*(0.6 + 0.4*aP.w)*fade;
    vec3 sd2 = vec3(-dir.z, 0.0, dir.x)*ll*0.16;
    if (v == 0) pos = at - sd2; else if (v == 1) pos = at + sd2; else pos = at + dir*ll + vec3(0.0, ll*0.35, 0.0);
    hv = (v == 2) ? 0.8 : 0.3; nrm = normalize(vec3(0.0, 1.0, 0.0) + dir*0.35); part = 3.0; rr = (v == 2) ? 1.0 : 0.0; uu = (v == 0) ? -1.0 : ((v == 1) ? 1.0 : 0.0);
  } else {
    float R = size*(0.6 + 0.4*aP.w)*fade*(0.85 + 0.30*h(seed + 9.1));
    if (sp > 5.5 && sp < 7.5) R *= 0.04;
    vec3 toCam = vec3(uCam.x - base.x, 0.0, uCam.z - base.z); toCam /= max(length(toCam), 0.001);
    float nod = (sp > 1.5 && sp < 2.5) ? 1.0 : 0.0;
    vec3 n = normalize(vec3(0.0, 0.70, 0.0) + toCam*(0.50 - 0.30*nod) + sv*(0.18 - 0.5*nod)*(h(seed + 7.0) - 0.2) + vec3(h(seed + 7.0) - 0.5, 0.0, h(seed + 8.0) - 0.5)*0.55 + lean*0.5);
    vec3 t1 = normalize(cross(n, vec3(0.0, 0.0, 1.0))); vec3 t2 = cross(n, t1);
    vec3 ctr = tip + n*0.004;
    int q = k - 15;
    if (q < 60){                                                                    // petal slots: kite = centre, left edge, tip, right edge
      int pi_ = q/6; int vv = q - pi_*6;
      if (float(pi_) >= nP){ pos = ctr; part = 1.0; rr = 0.0; }                     // unused slot collapses into the centre
      else {
        float a0 = float(pi_)*6.2831853/nP + h(seed + 3.3)*6.2831853 + 0.25*h(seed + float(pi_));
        float pw = 6.2831853/nP*hw;                                                 // half angular width of this petal
        float pj = pl*(0.90 + 0.20*h(seed + float(pi_)*1.7));                       // slightly uneven petal length
        float cupP = cup*(0.70 + 0.60*h(seed + float(pi_)*2.9));                    // every petal curls a little differently
        // petal = kite of 2 triangles: (centre, left edge, tip) + (centre, tip, right edge)
        int idx = (vv == 0 || vv == 3) ? 0 : ((vv == 1) ? 1 : ((vv == 2 || vv == 4) ? 4 : 3));
        float aa = a0; float rad = 0.0; float lift = 0.0; float ry = 0.0;
        if (idx == 1){ aa = a0 - pw; rad = 0.66*pj; lift = cupP*0.45*pj; ry = 0.55; uu = -1.0; }        // widest point, left
        else if (idx == 3){ aa = a0 + pw; rad = 0.66*pj; lift = cupP*0.45*pj; ry = 0.55; uu = 1.0; }   // widest point, right
        else if (idx == 4){ aa = a0; rad = pj; lift = cupP*pj; ry = 1.0; }                  // tip
        if (nod > 0.5) rad *= 0.75;
        pos = ctr + (t1*cos(aa) + t2*sin(aa))*R*rad + n*R*lift;
        part = 1.0; rr = ry; nrm = normalize(n*0.8 + (t1*cos(a0) + t2*sin(a0))*0.5);
      }
    } else {                                                                        // flower centre: 8-triangle fan, a little domed
      int qq = q - 60; int tr = qq/3; int vv = qq - tr*3;
      float Rc = R*((sp < 0.5) ? 0.36 : (sp > 3.5 && sp < 4.5) ? 0.30 : 0.22);
      pos = ctr + n*R*0.06;
      if (vv != 0){
        float aa = (float(tr) + float(vv - 1))*0.7853982;
        pos = ctr + (t1*cos(aa) + t2*sin(aa))*Rc + n*R*0.02;
      }
      part = 2.0; rr = (vv == 0) ? 0.0 : 1.0; nrm = n;
    }
    hv = 1.0;
  }
  vCol = aC.rgb; vPart = part; vR = rr; vH = hv; vD = length(pos - uCam); vSp = sp; vA = fade; vU = uu; vN = nrm; vV = normalize(uCam - pos);
  gl_Position = uVP*vec4(pos, 1.0);
}
)GLSL";
static const char* FL_FS = R"GLSL(#version 300 es
precision mediump float;
in vec3 vCol; in float vPart; in float vR; in float vD; in float vH; in float vSp; in float vA; in vec3 vN; in vec3 vV; in float vU; out vec4 o;
void main(){
  // petals and leaves are cut out of the kite / triangle they are built on: rounded tips, lanceolate leaves
  if (vPart > 2.5){
    float al = 0.90*sin(3.14159*pow(clamp(vR, 0.0, 1.0), 0.6)) + 0.05;
    if (abs(vU) > al) discard;
  } else if (vPart > 0.5 && vPart < 1.5){
    float rt = max(vR - 0.5, 0.0)*2.0;
    if (vU*vU*1.12 + rt*rt > 1.0) discard;
    if (vSp > 4.5 && rt > 0.80 && abs(vU) < 0.20*(rt - 0.80)*5.0*0.9) discard;      // cranesbill: notched petal tips
  }
  vec3 L = SUNL; vec3 V = normalize(vV);
  vec3 N = normalize(vN); if (dot(N, V) < 0.0) N = -N;
  float nd = dot(N, L); float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.26, 0.30, 0.20), vec3(0.55, 0.68, 0.95), N.y*0.5 + 0.5)*0.85;
  vec3 lit = amb + vec3(1.08, 1.0, 0.82)*(0.45*d + 0.40*wrap);
  vec3 c;
  if (vPart > 2.5){                                                                 // leaf: pale midrib, darker blade, glows when backlit
    vec3 g = mix(vec3(0.05, 0.17, 0.03), vec3(0.22, 0.46, 0.09), 0.30 + 0.70*vR);
    if (vSp > 5.5 && vSp < 6.5) g = mix(vec3(0.035,0.14,0.045), vec3(0.20,0.39,0.12), 0.25 + 0.65*vR); // fern fronds
    if (vSp > 6.5 && vSp < 7.5) g = mix(vec3(0.07,0.19,0.035), vec3(0.31,0.49,0.12), 0.25 + 0.65*vR); // nettle leaves
    g = mix(g, g*1.55 + vec3(0.03, 0.04, 0.0), smoothstep(0.12, 0.0, abs(vU))*(1.0 - 0.5*vR));
    c = g*lit + g*vec3(0.30, 0.34, 0.04)*pow(max(dot(-V, L), 0.0), 2.0);
  } else if (vPart < 0.5){                                                          // stem: darker at the root, a lit edge
    vec3 g = mix(vec3(0.07, 0.20, 0.04), vec3(0.26, 0.48, 0.11), vH);
    g *= 0.88 + 0.22*smoothstep(1.0, 0.0, abs(vU));
    c = g*lit;
  } else if (vPart < 1.5){                                                          // petals: colour deepens toward the throat, paler / thinner at the rim, fine veins
    vec3 pc = vCol;
    float edge = smoothstep(0.55, 1.0, vR);
    vec3 col = mix(pc*0.78, pc*1.04 + vec3(0.03), edge);                            // throat a bit darker, rim lighter
    float vein = 0.5 + 0.5*cos(vU/max(vR*0.9 + 0.12, 0.12)*9.0);                    // veins radiate from the throat
    col *= 1.0 - 0.11*vein*(1.0 - 0.6*edge);
    col = mix(col, col*0.86, smoothstep(0.85, 1.0, abs(vU))*0.7);                   // slightly darker, thinner side edges
    if (vSp > 1.5 && vSp < 2.5){                                                    // bellflower: deep violet bell, darker throat, paler ribbed lips
      col = mix(col*0.62, col*1.08 + vec3(0.04, 0.03, 0.05), edge);
      col *= 1.0 - 0.14*(0.5 + 0.5*cos(vU*14.0))*(1.0 - edge);
    }
    if (vSp > 0.5 && vSp < 1.5){                                                    // buttercup: saturated waxy yellow, paler satin rim, greener throat, faint radial grooves
      col = mix(vec3(0.95, 0.66, 0.02), vec3(1.0, 0.86, 0.10), smoothstep(0.10, 0.55, vR));
      col = mix(col, vec3(1.0, 0.95, 0.45), smoothstep(0.80, 1.0, vR)*0.55);
      col = mix(col, vec3(0.62, 0.58, 0.05), (1.0 - smoothstep(0.0, 0.22, vR))*0.55);
      col *= 1.0 - 0.07*(0.5 + 0.5*cos(vU*16.0));
    }
    if (vSp > 2.5 && vSp < 3.5) col = mix(col*0.55, col, smoothstep(0.15, 0.55, vR));   // pink: dark eye ring
    if (vSp > 4.5){                                                                 // cranesbill: violet petals, dark radiating veins, white throat
      float cv = pow(0.5 + 0.5*cos(vU/max(vR*0.9 + 0.10, 0.10)*7.0), 3.0);
      col = mix(col, col*vec3(0.52, 0.30, 0.78), cv*0.75*(1.0 - 0.5*edge));
      col = mix(col*0.60, col, smoothstep(0.10, 0.55, vR));
      col = mix(col, vec3(0.93, 0.90, 0.98), (1.0 - smoothstep(0.0, 0.20, vR))*0.80);
      col *= 0.92 + 0.14*smoothstep(0.6, 1.0, vR);
    }
    if (vSp > 3.5 && vSp < 4.5) col = mix(vec3(0.14, 0.02, 0.02), col, smoothstep(0.08, 0.30, vR));   // poppy: dark blotch at the base of every petal
    if (vSp > 7.5 && vSp < 8.5) col = mix(vec3(0.98, 0.80, 0.06), vec3(1.0, 0.94, 0.38), smoothstep(0.25, 0.85, vR)); // dandelion rays
    if (vSp > 8.5) col = mix(vec3(0.35, 0.12, 0.48), vec3(0.78, 0.48, 0.82), smoothstep(0.15, 0.85, vR)); // thistle florets
    float thin = (vSp > 3.5 && vSp < 4.5) ? 0.55 : 0.30;                            // poppy petals are papery: they glow most
    if (vSp > 5.5 && vSp < 6.5) col *= 0.82 + 0.18*sin(vU*18.0); // fern leaflet ribbing
    if (vSp > 6.5 && vSp < 7.5) col *= 0.78 + 0.22*sin(vU*22.0); // nettle serrated-leaf shading
    c = col*lit + col*vec3(thin, thin*0.88, thin*0.50)*pow(max(dot(-V, L), 0.0), 2.0);   // petals are thin: they glow when the sun is behind them
    if (vSp > 0.5 && vSp < 1.5){ float rf = max(dot(reflect(-L, N), V), 0.0); c += vec3(0.34, 0.28, 0.07)*pow(rf, 22.0) + vec3(0.55, 0.50, 0.25)*pow(rf, 90.0); c *= 1.0 + 0.10*pow(1.0 - max(dot(N, V), 0.0), 2.0); }   // buttercup: the famous glossy, mirror-like petals
    if (vSp > 4.5) c += vec3(0.05, 0.04, 0.07)*pow(max(dot(reflect(-L, N), V), 0.0), 10.0);              // cranesbill: soft satin sheen
    if (vSp > 3.5 && vSp < 4.5) c += vec3(0.06, 0.03, 0.02)*pow(max(dot(reflect(-L, N), V), 0.0), 8.0);    // poppy: silky sheen
  } else {                                                                          // flower centre: domed, darker rim, bright middle
    vec3 cc = vec3(0.96, 0.72, 0.08);                                               // daisy / default: golden disc
    if (vSp > 0.5 && vSp < 1.5) cc = mix(vec3(0.55, 0.60, 0.10), vec3(0.95, 0.72, 0.05), smoothstep(0.35, 0.95, vR));   // buttercup: green carpel head ringed by gold stamens
    else if (vSp > 1.5 && vSp < 2.5) cc = vec3(0.95, 0.92, 0.72);                   // bellflower: pale stamens
    else if (vSp > 2.5 && vSp < 3.5) cc = vec3(0.50, 0.08, 0.22);                   // pink: magenta eye
    else if (vSp > 3.5 && vSp < 4.5) cc = vec3(0.08, 0.06, 0.06);                   // poppy: black centre
    else if (vSp > 4.5) cc = mix(vec3(0.95, 0.93, 0.80), vec3(0.45, 0.30, 0.70), smoothstep(0.5, 1.0, vR));   // cranesbill: pale centre, violet-tipped anthers
    cc *= (0.80 + 0.35*(1.0 - vR))*mix(1.0, 0.62, smoothstep(0.65, 1.0, vR));
    c = cc*(0.55 + 0.55*lit);
  }
  float fog = 1.0 - exp(-pow(vD/2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

// ---- tall meadow grass: crossed grass cards plus optional crossed foxtail plumes (fountain grass) ----
static const char* TG_VS = MEADOW_HEAD R"GLSL(
out vec2 vUv; out float vT; out vec3 vCol; out float vD; out float vW; out float vS; out float vType;
const vec2 Q[6] = vec2[6](vec2(-1.0, 0.0), vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 0.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
void main(){
  if (aP.w < 0.01){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vUv = vec2(0.0); vT = 0.0; vCol = vec3(0.0); vD = 0.0; vW = 0.0; vS = 0.0; vType = 0.0; return; }
  int cd = gl_VertexID/6, k = gl_VertexID - cd*6;
  vec2 q = Q[k];
  float seed = aC.w*61.0;
  float fountain = step(0.84, aC.w);
  vec3 base = aP.xyz;
  float d = length(base.xz - uCam.xz);
  float fade = 1.0 - smoothstep(40.0, 54.0, d);
  float press = mix(0.30, 1.0, smoothstep(1.0, 2.8, length(base.xz - uCar.xz)));
  float ordinaryH = (0.40 + 0.52*h(seed + 2.7))*aP.w;
  float fountainH = (1.05 + 0.42*h(seed + 2.7))*aP.w;
  float hgt = mix(ordinaryH, fountainH, fountain)*fade*press;
  float hw = mix(0.12 + 0.30*ordinaryH, 0.18 + 0.26*hgt, fountain)*(0.9 + 0.3*h(seed + 1.1));
  float ang = h(seed + 4.1)*3.14159265 + float(cd == 1 || cd == 3 ? 1 : 0)*1.5708;
  vec3 sv = vec3(cos(ang), 0.0, sin(ang));
  float w = windAt(base, h(seed));
  vec3 over = vec3(WD.x, 0.0, WD.y)*(w*0.5 + 0.45)*0.40;
  vec3 pos;
  float t = q.y;
  if (cd < 2){
    pos = base + sv*q.x*hw;
    pos.y += t*hgt - 0.03*(1.0 - t);
    pos += over*hgt*t*t*1.2;
    pos.y -= hgt*0.08*abs(w)*t*t;
  } else {
    float stemY = hgt*(0.70 + 0.08*t);
    float plumeY = hgt*(0.70 + 0.42*t);
    float plumeW = (0.035 + 0.105*sin(3.14159265*pow(t, 0.72)))*(0.86 + 0.24*h(seed + 13.0));
    pos = base + sv*q.x*plumeW + over*plumeY*1.2;
    pos.y += mix(stemY, plumeY, fountain);
    pos.y += (fountain > 0.5 ? 0.0 : -80.0);
    pos.xz += vec2(-sv.z, sv.x)*(0.10*t*t*h(seed + 17.0));
  }
  vUv = vec2(q.x*0.5 + 0.5, t); vT = t; vCol = aC.rgb; vW = w; vD = length(pos - uCam);
  vS = fountain > 0.5 ? (0.86 + 0.14*h(seed + 8.3)) : (0.70*h(seed + 8.3));
  vType = cd >= 2 ? 1.0 : 0.0;
  gl_Position = uVP*vec4(pos, 1.0);
}
)GLSL";
static const char* TG_FS = R"GLSL(#version 300 es
precision mediump float;
in vec2 vUv; in float vT; in vec3 vCol; in float vD; in float vW; in float vS; in float vType; out vec4 o;
uniform sampler2D uCard;
float plumeHash(vec2 p){ return fract(sin(dot(p, vec2(127.1, 311.7)))*43758.5453); }
void main(){
  bool fountain = vS > 0.82;
  vec3 L = SUNL; vec3 V = vec3(0.0, 0.0, 1.0);
  vec3 alb;
  if (vType > 0.5){
    if (!fountain) discard;
    float t = clamp(vT, 0.0, 1.0), u = abs(vUv.x*2.0 - 1.0);
    float envelope = sin(3.14159265*pow(t, 0.72));
    float fibers = plumeHash(vec2(floor(vUv.x*95.0), floor(t*130.0)));
    float edge = envelope*(0.48 + 0.24*fibers);
    if (u > edge || (t < 0.12 && u > 0.08)) discard;
    float strand = 0.82 + 0.18*sin(vUv.x*240.0 + t*32.0);
    alb = mix(vec3(0.46,0.31,0.13), vec3(0.94,0.84,0.65), smoothstep(0.02,0.86,t));
    alb *= strand*(0.88 + 0.18*fibers);
  } else {
    vec4 tx = texture(uCard, vUv); if (tx.a < 0.36) discard;
    vec3 tint = clamp(vec3((vCol.r/max(vCol.g, 0.01))/0.667, 1.0, (vCol.b/max(vCol.g, 0.01))/0.422), 0.75, 1.35);
    alb = tx.rgb * tint * (0.88 + 0.28*vS);
    float dry = smoothstep(0.70, 0.92, vS);
    alb = mix(alb, vec3(0.85, 0.70, 0.16)*(0.55 + 0.55*vT), dry*0.60);
  }
  float ao = 0.42 + 0.70*pow(vT, 0.75);
  float nd = L.y; float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.22, 0.27, 0.15), vec3(0.50, 0.66, 0.95), 0.85)*0.85;
  vec3 c = alb*(amb + vec3(1.08, 1.0, 0.82)*(0.45*d + 0.40*wrap))*ao;
  c += vec3(0.05, 0.06, 0.01) * max(vW, 0.0) * vT;
  float fog = 1.0 - exp(-pow(vD/2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

// ---- bushes: 3 overlapping lumpy domes, each 8 x 4 quads = 192 vertices (576 per bush); leaf texture, ragged silhouette and blossom are done in the fragment shader ----
static const char* BU_VS = MEADOW_HEAD R"GLSL(
out vec3 vN; out vec3 vWp; out vec3 vCol; out float vSeed; out float vD; out float vY; out vec3 vV;
uniform int uNT; uniform int uNP;
void main(){
  int NT = uNT; int NP = uNP; int PER = NT*NP*6;
  if (aP.w < 0.01){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vN = vec3(0.0, 1.0, 0.0); vWp = vec3(0.0); vCol = vec3(0.0); vSeed = 0.0; vD = 0.0; vY = 0.0; vV = vec3(0.0, 1.0, 0.0); return; }
  int b = gl_VertexID/PER; int lv = gl_VertexID - b*PER; int q = lv/6; int v = lv - q*6;
  int i = q - (q/NT)*NT, j = q/NT;
  int ci = i + ((v == 1 || v == 2 || v == 4) ? 1 : 0);
  int cj = j + ((v == 2 || v == 4 || v == 5) ? 1 : 0);
  int cm = ci - (ci/NT)*NT; if (cj == NP) cm = 0;
  float seed = aC.w*61.0 + float(b)*13.7;
  float th = float(ci)*6.2831853/float(NT), ph = float(cj)*1.5707963/float(NP);
  // smooth, continuous lobes (sum of low-frequency waves in angle): round soft dome at any tessellation, no per-vertex spikes
  float k1 = 2.0 + floor(h(seed + 1.3)*2.0), k2 = 3.0 + floor(h(seed + 2.9)*3.0);
  float lump = 0.88 + 0.10*sin(th*k1 + h(seed)*6.28) + 0.06*sin(th*k2 + h(seed + 4.1)*6.28 + ph*2.0);
  lump += (0.075*sin(th*7.0 + h(seed + 6.1)*6.28)*sin(ph*5.0 + h(seed + 7.7)*6.28) + 0.04*sin(th*13.0 + ph*9.0 + h(seed + 8.3)*6.28))*smoothstep(0.0, 0.3, ph);   // leaf clumps / sprays: a bumpy, irregular outline, not a smooth dome
  if (cj == NP) lump = 0.90;
  float a1 = h(aC.w*61.0 + 3.3)*6.2831853;
  vec2 off = vec2(0.0); float Rb = 1.0;
  if (b == 1){ off = vec2(cos(a1), sin(a1))*0.75; Rb = 0.72; }
  else if (b == 2){ off = vec2(cos(a1 + 2.3), sin(a1 + 2.3))*0.70; Rb = 0.62; }
  float d0 = length(aP.xz - uCam.xz);
  float fade = 1.0 - smoothstep(150.0, 195.0, d0);                                   // bushes read from much farther away
  bool sp = aC.w > 0.86;                                                               // SPIREA: a wide, low, arching mound (drooping sprays) instead of the round dome
  float R = 0.95*aP.w*fade*Rb*(sp ? 1.18 : 1.0);
  vec3 dir = vec3(cos(ph)*cos(th), sin(ph), cos(ph)*sin(th));
  vec3 loc = vec3(dir.x, dir.y*(sp ? 0.60 : 0.80), dir.z)*R*lump;
  loc.y -= 0.10*R;
  vec3 lp = vec3(off.x, 0.0, off.y)*0.78*aP.w*fade + loc;                           // position relative to the bush root (no wind): the leaf pattern sticks to the bush
  vec3 pos = aP.xyz + lp;
  float w = windAt(pos, h(aC.w*61.0));
  pos.x += w*0.035*max(loc.y, 0.0); pos.z += w*0.022*max(loc.y, 0.0);
  vN = normalize(vec3(dir.x, dir.y*1.25 + 0.1, dir.z)); vWp = lp + vec3(aC.w*37.0, aC.w*11.0, aC.w*23.0); vCol = aC.rgb; vSeed = aC.w; vD = length(pos - uCam); vY = dir.y; vV = normalize(uCam - pos);
  gl_Position = uVP*vec4(pos, 1.0);
}
)GLSL";
static const char* BU_FS = R"GLSL(#version 300 es
precision highp float;
in vec3 vN; in vec3 vWp; in vec3 vCol; in float vSeed; in float vD; in float vY; in vec3 vV; out vec4 o;
float h3(vec3 p){ p = fract(p*0.1031); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y)*p.z); }
vec3 h33(vec3 p){ return vec3(h3(p), h3(p + 17.1), h3(p + 41.7)); }
void main(){
  vec3 V = normalize(vV); vec3 N0 = normalize(vN); vec3 L = SUNL; bool sp = vSeed > 0.86;   // sp = spirea
  float near = 1.0 - smoothstep(45.0, 100.0, vD);                                    // fine leaf detail fades out with distance (no shimmer far away)
  float rim = 1.0 - abs(dot(N0, V));
  float hole = h3(floor(vWp*44.0));                                                 // ragged, leafy silhouette: leaf-sized bits fall away near the edge, a few gaps inside
  if (hole < (0.02 + (sp ? 0.34 : 0.22)*smoothstep(0.55, 0.98, rim))*near) discard;   // fuller, more solid silhouette
  float inside = smoothstep(0.02, -0.20, dot(N0, V));                               // looking at the inside of the dome through a gap: dark
  vec3 cell = floor(vWp*30.0);
  vec3 N = normalize(N0 + (h33(cell) - 0.5)*0.40);                                  // every leaf cluster faces a slightly different way
  float nd = dot(N, L); float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);
  float lf = h3(cell + 3.7), lf2 = h3(floor(vWp*5.0));
  lf = mix(0.5, lf, 0.6);
  vec3 alb = vCol*mix(vec3(0.70, 0.80, 0.58), vec3(1.30, 1.25, 0.82), lf*0.7 + lf2*0.3);
  if (sp) alb = mix(alb, vec3(0.22, 0.43, 0.11)*(0.80 + 0.45*lf), 0.75);          // spirea: fresh, bright green leaves
  alb = mix(alb, alb*vec3(1.35, 1.30, 0.55) + vec3(0.02, 0.05, 0.0), smoothstep(0.78, 0.95, lf2)*smoothstep(0.2, 0.8, vY));   // young, yellow-green shoots on the sunny top
  // individual pointed leaves (random orientation per cluster) with a lighter midrib and a dark gap between neighbours; fades to a plain tone with distance
  vec3 Tt = normalize(cross(N0, abs(N0.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0))); vec3 Bt = cross(N0, Tt);
  vec3 lc = vWp*(13.0 + 11.0*fract(vSeed*7.3))*(sp ? 1.6 : 1.0);                                   // each shrub has its own leaf size
   vec3 lcell = floor(lc); vec3 lfr = fract(lc) - 0.5;
  float lan = h3(lcell + 5.1)*6.2831853; float ca = cos(lan), sa = sin(lan);
  vec2 lu = vec2(dot(lfr, Tt), dot(lfr, Bt)); lu = vec2(ca*lu.x - sa*lu.y, sa*lu.x + ca*lu.y);
  float lw = 0.23*max(1.0 - pow(abs(lu.x)/0.48, 2.0), 0.0);                           // leaf outline: widest in the middle, pointed at both ends
  float inLeaf = smoothstep(lw, lw*0.55, abs(lu.y))*step(abs(lu.x), 0.48);
  float rib = smoothstep(0.022, 0.0, abs(lu.y))*step(abs(lu.x), 0.44);
  float lt = h3(lcell + 11.3);
  alb *= 0.80 + 0.40*lt;                                                           // leaf-to-leaf colour variation
  alb = mix(alb, alb*1.30 + vec3(0.03, 0.04, 0.0), rib*0.55*near);                 // pale midrib
  alb = mix(alb, alb*vec3(1.15, 1.0, 0.75), step(0.9, lt)*0.5);                    // an odd yellowing leaf
  alb = mix(alb, vec3(0.12, 0.08, 0.05), (1.0 - inLeaf)*0.40*near);               // woody twigs and bark show between the leaves
  if (vSeed > 0.42 && vSeed < 0.56) alb = mix(alb, mix(vec3(0.62, 0.20, 0.06), vec3(0.78, 0.55, 0.08), lt), smoothstep(0.35, 0.65, lf2 + 0.25*vY)*0.75);   // a shrub turning autumn: orange / red / gold leaves
  float berry = 0.0; vec3 bcol = vec3(0.0);
  if (vSeed < 0.28 && near > 0.0){                                                  // fruiting shrub (blackberry / hawthorn): dark and red berries hanging in the foliage
    vec3 bq = vWp*17.0; vec3 bcl = floor(bq); vec3 bf = fract(bq) - 0.5 - (h33(bcl + 3.0) - 0.5)*0.4;
    float pres = step(0.86, h3(bcl + 1.7))*smoothstep(0.05, 0.5, vY);
    float dd2 = length(vec2(dot(bf, Tt), dot(bf, Bt))); berry = smoothstep(0.17, 0.13, dd2)*pres*near;
    bcol = (h3(bcl + 8.0) > 0.5) ? vec3(0.10, 0.02, 0.09) : vec3(0.60, 0.05, 0.04);
    bcol += vec3(0.5)*smoothstep(0.06, 0.0, length(vec2(dot(bf, Tt) + 0.05, dot(bf, Bt) - 0.05)))*0.6;   // tiny highlight
    alb = mix(alb, bcol, berry);
  }
  float leafShade = mix(1.0, 0.50 + 0.50*inLeaf, near);                            // dark gaps between leaves = depth
  float ao = (0.30 + 0.78*smoothstep(0.0, 0.85, vY))*(0.80 + 0.30*lf) * leafShade;   // darker underside + brighter crown = a clear, rounded shape              // deep inside dark, outer top bright
  if (vSeed > 0.60 && !sp){                                                         // flowering shrub: 5-petal blossoms in clusters (white spirea, pink rose, lilac, yellow broom)
    vec3 bp = vWp*11.0; vec3 bc = floor(bp); vec3 fb = fract(bp) - 0.5;
    vec3 ctr = (h33(bc + 7.0) - 0.5)*0.30;
    float present = step(0.70, h3(bc + 9.0))*smoothstep(0.03, 0.40, vY);               // denser than before, mostly on the sunny top
    vec2 bu = vec2(dot(fb - ctr, Tt), dot(fb - ctr, Bt)); float dd = length(bu);
    float rad = 0.30 + 0.10*h3(bc + 2.0); float ba = atan(bu.y, bu.x) + h3(bc + 3.0)*6.2831853;
    float pr = rad*(0.62 + 0.38*abs(cos(2.5*ba)));                                   // 5 rounded petals
    float pet = smoothstep(pr, pr*0.80, dd)*present;
    vec3 pcol = (vSeed > 0.80) ? vec3(0.98, 0.84, 0.18) : (vSeed > 0.70) ? vec3(0.93, 0.34, 0.50) : vec3(0.66, 0.50, 0.86);
    pcol *= 0.88 + 0.20*h3(bc + 5.0);
    pcol = mix(pcol, pcol*0.78, smoothstep(rad*0.25, rad*0.9, dd)*0.45);               // petals shade towards the tips and the throat is brighter
    pcol = mix(pcol, vec3(0.95, 0.76, 0.12), smoothstep(rad*0.26, rad*0.10, dd));      // yellow stamens
    float stam = step(0.80, h3(vec3(floor(bu*90.0), 0.0) + bc))*smoothstep(rad*0.5, rad*0.2, dd); // stamen dots around the centre
    pcol = mix(pcol, vec3(0.45, 0.30, 0.05), stam*0.6);
    alb = mix(alb, pcol, pet); ao = mix(ao, 1.0, pet*0.7);
    float bud = step(0.93, h3(bc + 21.0))*(1.0 - present)*smoothstep(0.05, 0.4, vY)*smoothstep(0.12, 0.06, dd);   // unopened buds
    alb = mix(alb, mix(pcol, vec3(0.25, 0.4, 0.15), 0.35), bud);
  }
  if (sp){                                                                          // SPIREA (like the photo): flat-topped clusters of tiny white 5-petal florets with yellow centres, spread over the whole arching mound
    vec3 bp = vWp*3.0; vec3 bc = floor(bp); vec3 fb = fract(bp) - 0.5;
    vec3 ctr = (h33(bc + 7.0) - 0.5)*0.34;
    vec2 bu = vec2(dot(fb - ctr, Tt), dot(fb - ctr, Bt)); float dd = length(bu);
    float present = step(0.36, h3(bc + 9.0))*smoothstep(-0.05, 0.30, vY);          // about 60 % of the cells carry a cluster, on the crown and the flanks
    float rad = 0.30 + 0.14*h3(bc + 2.0);
    float cl = smoothstep(rad, rad*0.72, dd)*present;                                // outline of one cluster (a slightly lumpy disc)
    float nr = 1.0 - smoothstep(22.0, 75.0, vD);                                     // florets resolve only near; far away a cluster is a soft white patch
    vec3 fp = vWp*26.0; vec3 fc = floor(fp); vec3 ff = fract(fp) - 0.5 - (h33(fc + 2.0) - 0.5)*0.40;
    vec2 fu = vec2(dot(ff, Tt), dot(ff, Bt)); float fd = length(fu); float fa = atan(fu.y, fu.x) + h3(fc + 3.0)*6.2831853;
    float fr = 0.40*(0.68 + 0.32*abs(cos(2.5*fa)));                                  // a floret = 5 rounded petals
    float flo = smoothstep(fr, fr*0.78, fd)*step(0.10, h3(fc + 4.4));
    float cover = mix(0.88, flo, nr);
    float fl = cl*cover;
    vec3 wcol = vec3(0.97, 0.97, 0.94)*(0.90 + 0.12*h3(fc + 5.0));
    wcol = mix(wcol, vec3(0.93, 0.80, 0.38), smoothstep(0.13, 0.04, fd)*nr*0.85);   // yellow stamens in the middle of each floret
    wcol = mix(wcol, vec3(0.80, 0.84, 0.70), smoothstep(rad*0.6, rad, dd)*0.25);   // cluster edge a touch greener / shaded
    alb = mix(alb, wcol, fl); ao = mix(ao, 1.0, fl*0.8);
    float bud = step(0.92, h3(bc + 21.0))*(1.0 - present)*smoothstep(0.0, 0.4, vY)*smoothstep(0.12, 0.05, dd)*nr;   // a few unopened cream buds
    alb = mix(alb, vec3(0.84, 0.88, 0.62), bud);
  }
  vec3 amb = mix(vec3(0.22, 0.28, 0.14), vec3(0.50, 0.66, 0.95), N.y*0.5 + 0.5)*0.85;
  vec3 c = alb*(amb*ao + vec3(1.08, 1.0, 0.82)*(0.55*d + 0.35*wrap)*mix(0.45, 1.0, ao));
  c += alb*vec3(0.55, 0.60, 0.10)*pow(max(dot(-V, L), 0.0), 3.0)*0.80*smoothstep(0.2, 0.9, vY);   // sunlight shining through the leaves
  c += vec3(0.16, 0.15, 0.10)*pow(max(dot(reflect(-L, N), V), 0.0), 24.0)*(0.4 + 0.6*lf)*near;    // glossy leaf glints
  c *= 1.0 - 0.60*inside;
  float fog = 1.0 - exp(-pow(vD/2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

// ---------------------------------------------------------------------------------------------------------------------------------
// ring-buffer layers
// ---------------------------------------------------------------------------------------------------------------------------------
struct Layer {
    int N = 0; float S = 1.f; int per = 0; int vpi = 0; float cull = 0.6f;
    const char* vs = nullptr; const char* fs = nullptr; void (*comp)(long, long, float*) = nullptr;
    GLuint prog = 0, vbo = 0, vao = 0; GLint uVP = -1, uCam = -1, uCar = -1, uTime = -1, uNT = -1, uNP = -1, uCard = -1;
    std::vector<float> data; std::vector<long> kx, kz; bool ok = false; std::vector<float> vis;
};
static Layer gFl, gTg, gBu, gLt;   // gLt = fallen leaves + cherry petals lying on the ground

// does a meadow plant stand here? true = the ground is real grass; cl = distance from the road edge, gk = greenness 0..1, r/g/b = ground colour
static bool grassHere(double x, double z, float& cl, float& gk, double& r, double& g, double& b){
    cl = Road::clearance((float)x, (float)z);
    if (Terrain::TRK.on){ const double td = Terrain::trackDist(x, z); if (td < 1e8) cl = std::min(cl, (float)(td - 0.5 * Terrain::TRK_W)); }   // the winding hill road (WINDING_ROAD_HILL) gets the same flowery / bushy roadsides as the ring roads
    if (cl < 1.6f) return false;
    if (Terrain::gLake.on && Terrain::lakeDn(x, z) < 1.30) return false;
    if (River::groundH(x, z) < -0.10) return false;
    r = 0.300; g = 0.450; b = 0.190; Terrain::grassColor(x, z, Terrain::fieldH(x, z), r, g, b);
    gk = ss(1.04f, 1.14f, (float)(g / std::max(r, 0.01))) * (g > b * 1.5 ? 1.f : 0.f);
    { const double av = Terrain::avenueDist(x, z); if (av < 20.0) gk = std::max(gk, 1.f - ss(13.f, 20.f, (float)av)); }   // CHERRY FLOOR: undergrowth grows under the cherry trees even on the muddy avenue ground
    return gk > 0.f;
}
static bool freeOfThings(double x, double z, float margin){
    if (Terrain::trackDist(x, z) < 2.5 + margin * 0.4) return false;                                // dirt track
    if (Village::blocked((float)x, (float)z, 2.5f + margin)) return false;                          // chalets + church
    if (Tunnel::blocked(x, z, 3.0 + margin)) return false;
    return true;
}

static void compFlower(long cx, long cz, float* o){
    const double S = gFl.S;
    const double x = (cx + 0.1 + 0.8*hash2(cx, cz, 11)) * S, z = (cz + 0.1 + 0.8*hash2(cx, cz, 12)) * S;
    o[0] = (float)x; o[2] = (float)z; o[1] = 0; o[3] = 0; o[4] = o[5] = o[6] = 0; o[7] = 0.f;
    // colour patches: big drifts of one species, like a real alpine meadow
    const float patch = vn((float)x*0.050f + 31.f, (float)z*0.050f + 17.f);
    const float dryK = (float)Terrain::dryW(x, z);                                                   // the 10 % dry-grass patches are also where the small flowers are thickest
    const float alp = (float)Terrain::alpineBand(x, z);                                              // alpine meadow on the middle slopes of the big mountain: flowers everywhere
    const float dens = std::max(std::max(0.17f + 0.75f * ss(0.46f, 0.68f, patch), 0.70f * dryK), 0.55f * alp)   // v389: base 0.04 -> 0.17: single flowers scattered everywhere between the grass, thicker drifts in the patches
        * (0.55f + 0.45f * ss(0.30f, 0.60f, patch + 0.35f * dryK + 0.5f * alp));
    const float cav = (float)Terrain::avenueDist(x, z), cherry = 1.f - ss(13.f, 20.f, cav);   // 1 under the cherry trees, 0 beyond ~20 m
    if (hash2(cx, cz, 14) > std::max(dens, cherry * (0.06f + 0.80f * ss(0.40f, 0.62f, vn((float)x*0.22f + 5.f, (float)z*0.22f + 13.f))))) return;
    float cl, gk; double r, g, b; if (!grassHere(x, z, cl, gk, r, g, b)) return;
    if (cl > 70.f && dryK < 0.3f && alp < 0.25f && hash2(cx, cz, 20) > 0.45f) return;   // v389: far fields keep some scattered flowers too                                                           // flowers near the roads, and out in the field wherever the dry / flowery patches are
    if (!freeOfThings(x, z, 0.f)) return;
    const float bandK = ss(1.8f, 3.0f, cl) * std::max(std::max(1.f - 0.55f * ss(35.f, 70.f, cl) * (cl > 70.f ? 0.f : 1.f), dryK), alp);
    if (hash2(cx, cz, 15) > bandK) return;
    float sp = vn((float)x*0.021f + 91.f, (float)z*0.021f + 5.f);
    int k = (sp < 0.26f) ? 1 : (sp < 0.46f) ? 0 : (sp < 0.64f) ? 2 : (sp < 0.78f) ? 3 : (sp < 0.90f) ? 5 : 4;
    int species = k;
    // Roadside wild plants form broken natural clumps just beyond the gravel: fern, nettle, dandelion and thistle.
    if (cl >= 1.8f && cl < 9.0f && hash2(cx, cz, 26) < 0.58f){
        const float weed = hash2(cx, cz, 27);
        species = weed < 0.28f ? 6 : (weed < 0.52f ? 7 : (weed < 0.78f ? 8 : 9));
    } else if (hash2(cx, cz, 16) < 0.12f) species = (int)(hash2(cx, cz, 17)*6.0f);
    if (species != 6 && species != 7) return;   // NO FLOWERS: only fern / nettle foliage stays in this layer
    static const float PAL[10][3] = {
      {0.97,0.96,0.90}, {1.00,0.80,0.06}, {0.44,0.34,0.92}, {0.96,0.46,0.68}, {0.95,0.26,0.14}, {0.62,0.38,0.86},
      {0.18,0.34,0.12}, {0.25,0.43,0.16}, {0.96,0.83,0.12}, {0.53,0.27,0.67}
    };
    const float j = 0.88f + 0.24f * hash2(cx, cz, 18);
    o[4] = PAL[species][0]*j; o[5] = PAL[species][1]*j; o[6] = PAL[species][2]*j;
    { o[7] = (species + 0.02f + 0.96f*hash2(cx, cz, 13)) / 10.f; }
    o[3] = gk * (0.75f + 0.55f * hash2(cx, cz, 19));
    o[1] = (float)Terrain::meshH(x, z);
}

static void compTall(long cx, long cz, float* o){
    const double S = gTg.S;
    const double x = (cx + 0.1 + 0.8*hash2(cx, cz, 21)) * S, z = (cz + 0.1 + 0.8*hash2(cx, cz, 22)) * S;
    o[0] = (float)x; o[2] = (float)z; o[1] = 0; o[3] = 0; o[4] = o[5] = o[6] = 0; o[7] = hash2(cx, cz, 23);
    const float alp = (float)Terrain::alpineBand(x, z);
    const float dens = std::max(0.30f + 0.65f * ss(0.28f, 0.62f, vn((float)x*0.035f + 7.f, (float)z*0.035f + 63.f)), 0.85f * alp);
    if (hash2(cx, cz, 24) > dens) return;
    float cl, gk; double r, g, b; if (!grassHere(x, z, cl, gk, r, g, b)) return;
    if (cl < 2.4f || (cl > 120.f && alp < 0.25f)) return;
    if (!freeOfThings(x, z, 0.f)) return;
    o[3] = gk * ss(2.4f, 5.0f, cl) * (0.65f + 0.60f * hash2(cx, cz, 25));
    // v419: fountain/foxtail grass in natural broken patches: strongest 3-26 m from roads, with scattered alpine-meadow groups.
    const float patch = vn((float)x*0.075f + 21.f, (float)z*0.075f - 9.f);
    const float roadside = ss(3.0f, 7.0f, cl) * (1.f - ss(25.f, 42.f, cl));
    const float alpineK = (0.25f + 0.75f*alp) * (0.35f + 0.65f*ss(0.42f, 0.72f, patch));
    const float fountainChance = std::max(0.08f*alpineK, 0.22f*roadside*ss(0.35f, 0.72f, patch));
    const float plantPick = hash2(cx, cz, 29);
    o[7] = plantPick < fountainChance ? (0.84f + 0.15f*hash2(cx, cz, 30)) : (0.01f + 0.70f*hash2(cx, cz, 31));
    o[1] = (float)Terrain::meshH(x, z); o[4] = (float)r; o[5] = (float)g; o[6] = (float)b;
}

static void compBush(long cx, long cz, float* o){
    const double S = gBu.S;
    const double x = (cx + 0.1 + 0.8*hash2(cx, cz, 31)) * S, z = (cz + 0.1 + 0.8*hash2(cx, cz, 32)) * S;
    o[0] = (float)x; o[2] = (float)z; o[1] = 0; o[3] = 0; o[4] = o[5] = o[6] = 0; o[7] = hash2(cx, cz, 33);
    float cl, gk; double r, g, b; if (!grassHere(x, z, cl, gk, r, g, b)) return;
    if (cl < 4.5f || gk < 0.5f) return;                                                              // never on the verge
    const float cav = (float)Terrain::avenueDist(x, z), cherry = 1.f - ss(13.f, 20.f, cav);
    if (cherry > 0.f && cl < 7.5f) return;                                                           // keep small shrubs off the cherry trunks (trunks stand ~5 m from the kerb)
    const float thick = 0.22f + 0.65f * ss(0.45f, 0.70f, vn((float)x*0.018f + 3.f, (float)z*0.018f + 44.f));   // shrubby patches
    const float dens = thick * ss(4.5f, 8.f, cl) * (1.f - 0.45f * ss(60.f, 140.f, cl)) * (1.f - 0.60f * (float)Terrain::alpineBand(x, z));   // open meadow on the mountain: few shrubs
    if (hash2(cx, cz, 34) > std::max(dens * 0.20f, 0.30f * cherry)) return;                                                    // far fewer shrubs (80 % fewer)
    if (CableCar::blocked(x, z, 3.0) || !freeOfThings(x, z, 2.f) || NatureFx::nearFall((float)x, (float)z, 6.f)) return;
    // v397: remove the orange / rust autumn-colour shrub type seen in gameplay.
    // The fragment shader uses aC.w (hash channel 33) as vSeed; exclude that seed band
    // at placement time so none of those orange shrubs are generated anywhere.
    const float bushSeed = hash2(cx, cz, 33);
    if (bushSeed > 0.42f && bushSeed < 0.56f) return;
    const float s = hash2(cx, cz, 35);
    static const float LEAF[6][3] = { {0.10,0.28,0.07}, {0.24,0.36,0.10}, {0.10,0.30,0.20}, {0.18,0.40,0.10}, {0.30,0.40,0.08}, {0.07,0.21,0.11} };
    const int k = s < 0.28f ? 0 : (s < 0.50f ? 1 : (s < 0.66f ? 2 : (s < 0.80f ? 3 : (s < 0.92f ? 4 : 5))));
    o[4] = LEAF[k][0]; o[5] = LEAF[k][1]; o[6] = LEAF[k][2];
    o[3] = (0.8f + 1.6f * hash2(cx, cz, 36)) * (1.f - 0.55f * cherry);   // under the cherry trees: small, low shrubs of mixed sizes
    o[1] = (float)Terrain::meshH(x, z);
}

// ---- FALLEN LEAVES + CHERRY PETALS lying flat on the ground under the cherry trees: 7 small leaves / petals per instance (6 vertices each = 42) ----
static const char* LT_VS = MEADOW_HEAD R"GLSL(
out vec3 vCol; out vec2 vUV; out float vK; out float vD; out vec3 vV;
void main(){
  if (aP.w < 0.01){ gl_Position = vec4(2.0, 2.0, 2.0, 1.0); vCol = vec3(0.0); vUV = vec2(0.0); vK = 0.0; vD = 0.0; vV = vec3(0.0, 1.0, 0.0); return; }
  int k = gl_VertexID / 6; int c = gl_VertexID - k*6;
  vec2 q = vec2((c == 1 || c == 4 || c == 5) ? 1.0 : 0.0, (c == 2 || c == 3 || c == 5) ? 1.0 : 0.0);
  float sd = aC.w*61.0 + float(k)*7.13;
  vec3 base = aP.xyz; float d = length(base.xz - uCam.xz);
  float fade = 1.0 - smoothstep(30.0, 44.0, d);
  float ang = h(sd)*6.2832, rad = 0.62*sqrt(h(sd + 1.0));
  vec2 cen = vec2(cos(ang), sin(ang))*rad;
  float isP = h(sd + 2.0) < 0.55 ? 1.0 : 0.0;                                       // 1 = cherry petal, 0 = fallen leaf
  float sz = isP > 0.5 ? 0.034 + 0.024*h(sd + 3.0) : 0.065 + 0.045*h(sd + 3.0);
  float w = sz*(isP > 0.5 ? 1.5 : 1.15), len = sz*(isP > 0.5 ? 2.0 : 3.0);          // width, length in metres
  float yaw = h(sd + 4.0)*6.2832; float cs = cos(yaw), sn = sin(yaw);
  vec2 l = vec2((q.x - 0.5)*w, (q.y - 0.5)*len)*fade*aP.w;
  vec2 rot = vec2(l.x*cs - l.y*sn, l.x*sn + l.y*cs);
  float curl = 0.020*h(sd + 5.0)*q.y*abs(q.x - 0.5)*2.0 + 0.012*h(sd + 5.5)*q.y;    // edges and tips curl up a little
  vec3 pos = vec3(base.x + cen.x + rot.x, base.y + 0.012 + curl*fade, base.z + cen.y + rot.y);
  gl_Position = uVP*vec4(pos, 1.0);
  vec3 col;
  if (isP > 0.5) col = mix(vec3(0.97, 0.78, 0.84), vec3(1.0, 0.94, 0.95), h(sd + 6.0));
  else { float t = h(sd + 7.0);
    col = t < 0.38 ? vec3(0.40, 0.25, 0.10) : (t < 0.66 ? vec3(0.70, 0.44, 0.10) : (t < 0.86 ? vec3(0.52, 0.16, 0.07) : vec3(0.34, 0.40, 0.10))); }
  col *= 0.80 + 0.30*h(sd + 8.0);                                                   // damp / dry variation
  vCol = col; vUV = q*2.0 - 1.0; vK = isP; vD = d; vV = uCam - pos;
}
)GLSL";
static const char* LT_FS = R"GLSL(#version 300 es
precision mediump float;
in vec3 vCol; in vec2 vUV; in float vK; in float vD; in vec3 vV; out vec4 o;
void main(){
  float t = vUV.y*0.5 + 0.5, u = vUV.x;
  float hw = sin(3.14159*pow(clamp(t, 0.0, 1.0), 0.75));                            // pointed leaf / rounded petal outline
  if (abs(u) > hw) discard;
  if (vK > 0.5 && t > 0.88 && abs(u) < 0.45*(t - 0.88)*8.0) discard;               // petal: notched tip
  vec3 c = vCol;
  if (vK < 0.5){                                                                    // leaf: pale midrib + fine side veins, darker edge
    c *= 1.0 + 0.45*smoothstep(0.12, 0.0, abs(u));
    c *= 0.90 + 0.10*sin((t*16.0 - abs(u)*4.0)*6.2832);
    c *= 0.82 + 0.18*smoothstep(1.0, 0.55, abs(u));
  } else {                                                                          // petal: deeper pink at the base, soft veins
    c = mix(c*vec3(1.0, 0.82, 0.88), c, smoothstep(0.0, 0.7, t));
    c *= 0.94 + 0.06*sin(u*18.0);
  }
  vec3 L = SUNL; vec3 V = normalize(vV);
  float d = max(L.y, 0.0), wrap = max(L.y*0.5 + 0.5, 0.0);
  vec3 amb = mix(vec3(0.26, 0.30, 0.20), vec3(0.55, 0.68, 0.95), 0.9)*0.85;
  vec3 lit = amb + vec3(1.08, 1.0, 0.82)*(0.45*d + 0.40*wrap);
  c = c*(0.55 + 0.55*lit*0.9);
  float fog = 1.0 - exp(-pow(vD/2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

static void compLitter(long cx, long cz, float* o){
    const double S = gLt.S;
    const double x = (cx + 0.1 + 0.8*hash2(cx, cz, 41)) * S, z = (cz + 0.1 + 0.8*hash2(cx, cz, 42)) * S;
    o[0] = (float)x; o[2] = (float)z; o[1] = 0; o[3] = 0; o[4] = o[5] = o[6] = 0; o[7] = hash2(cx, cz, 44);
    const float cav = (float)Terrain::avenueDist(x, z); if (cav > 20.f) return;
    const float zone = 1.f - ss(12.f, 20.f, cav);                                                   // only under / beside the cherry trees
    float cl, gk; double r, g, b; if (!grassHere(x, z, cl, gk, r, g, b)) return;
    if (cl < 1.8f || !freeOfThings(x, z, 0.f)) return;
    const float drift = vn((float)x*0.30f + 9.f, (float)z*0.30f + 71.f);                            // leaves pile up in drifts, bare patches between
    const float trunkRow = std::exp(-((cl - 5.2f)*(cl - 5.2f)) / 8.f);                              // a bit more right around the trunks
    const float dens = std::min(1.f, zone * ss(1.8f, 3.5f, cl) * (0.30f + 0.70f * ss(0.30f, 0.70f, drift)) * (1.f + 0.6f * trunkRow));
    if (hash2(cx, cz, 43) > dens) return;
    o[3] = 0.75f + 0.45f * hash2(cx, cz, 45);
    o[1] = (float)Terrain::meshH(x, z);
}

static bool build(Layer& L){
    L.data.assign((size_t)L.N*L.N*8, 0.f); L.kx.assign((size_t)L.N*L.N, LONG_MIN); L.kz.assign((size_t)L.N*L.N, LONG_MIN);
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    SunLight::shaderSource(v, L.vs); glCompileShader(v); SunLight::shaderSource(f, L.fs); glCompileShader(f);
    L.prog = glCreateProgram(); glAttachShader(L.prog, v); glAttachShader(L.prog, f); glLinkProgram(L.prog);
    GLint ok = 0; glGetProgramiv(L.prog, GL_LINK_STATUS, &ok); if (!ok){ L.ok = false; return false; }
    SunLight::attach(L.prog);
    L.uVP = glGetUniformLocation(L.prog, "uVP"); L.uCam = glGetUniformLocation(L.prog, "uCam"); L.uCar = glGetUniformLocation(L.prog, "uCar"); L.uTime = glGetUniformLocation(L.prog, "uTime"); L.uNT = glGetUniformLocation(L.prog, "uNT"); L.uNP = glGetUniformLocation(L.prog, "uNP"); L.uCard = glGetUniformLocation(L.prog, "uCard"); if (L.uCard >= 0) GrassCard::make();
    glGenVertexArrays(1, &L.vao); glBindVertexArray(L.vao);
    glGenBuffers(1, &L.vbo); glBindBuffer(GL_ARRAY_BUFFER, L.vbo); glBufferData(GL_ARRAY_BUFFER, L.data.size()*4, L.data.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0); glVertexAttribDivisor(0, 1);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(1, 1);
    glBindVertexArray(0); L.ok = true; return true;
}

static void init(){
    gFl.N = 120; gFl.S = 0.72f; gFl.per = 1100; gFl.vpi = 99;  gFl.cull = 0.5f; gFl.vs = FL_VS; gFl.fs = FL_FS; gFl.comp = compFlower; build(gFl);     // 70 m window
    gTg.N = 80;  gTg.S = 1.30f; gTg.per = 700;  gTg.vpi = 24;  gTg.cull = 1.2f; gTg.vs = TG_VS; gTg.fs = TG_FS; gTg.comp = compTall;   build(gTg);     // 105 m window
    gLt.N = 96;  gLt.S = 0.90f; gLt.per = 900;  gLt.vpi = 42;  gLt.cull = 0.6f; gLt.vs = LT_VS; gLt.fs = LT_FS; gLt.comp = compLitter; build(gLt);     // 86 m window
    // v398: Meadow shrubs disabled completely (includes the dark-green round bushes seen in gameplay).
}

static void update(Layer& L, const float* eye){
    if (!L.ok) return;
    const long ccx = (long)std::floor(eye[0] / L.S), ccz = (long)std::floor(eye[2] / L.S), x0 = ccx - L.N/2, z0 = ccz - L.N/2; int budget = std::max(40, (int)(L.per * Quality::cellK)); const int N = L.N;   // v487: budget follows the frame rate
    for (int j = 0; j < N; j++){
        const long cz = z0 + (((j - z0) % N) + N) % N;
        for (int i = 0; i < N; i++){
            const long cx = x0 + (((i - x0) % N) + N) % N; const size_t s = (size_t)j*N + i;
            if (L.kx[s] == cx && L.kz[s] == cz) continue;
            if (budget <= 0){ if (L.kx[s] == LONG_MIN) continue; L.data[s*8+3] = 0; continue; }          // out of budget: hide the stale plant until its turn
            L.comp(cx, cz, &L.data[s*8]); L.kx[s] = cx; L.kz[s] = cz; budget--;
        }
    }
}

static void drawLayer(Layer& L, const float* VP, const float* eye, const float* car, float tSec, float pl[5][4], float topY){
    if (!L.ok) return;
    update(L, eye);
    L.vis.clear(); L.vis.reserve((size_t)L.N*L.N*2);
    const size_t total = (size_t)L.N*L.N;
    for (size_t s = 0; s < total; s++){
        const float* d = &L.data[s*8]; if (d[3] < 0.01f) continue;
        if (&L != &gBu){ const float gdx = d[0] - eye[0], gdz = d[2] - eye[2], gr = L.N * L.S * 0.5f * Quality::grassScale; if (gdx*gdx + gdz*gdz > gr*gr) continue; }
        bool out = false; const float cy = d[1] + topY*0.5f, m = -(0.6f + L.cull + topY*d[3]*0.3f);
        for (int i = 0; i < 5 && !out; i++) if (pl[i][0]*d[0] + pl[i][1]*cy + pl[i][2]*d[2] + pl[i][3] < m) out = true;
        if (out) continue;
        L.vis.insert(L.vis.end(), d, d + 8);
    }
    const int cnt = (int)(L.vis.size() / 8); if (!cnt) return;
    glBindVertexArray(L.vao); glBindBuffer(GL_ARRAY_BUFFER, L.vbo); glBufferData(GL_ARRAY_BUFFER, L.vis.size()*4, L.vis.data(), GL_STREAM_DRAW);
    glUseProgram(L.prog); glUniformMatrix4fv(L.uVP, 1, GL_FALSE, VP); glUniform3fv(L.uCam, 1, eye); glUniform3fv(L.uCar, 1, car); glUniform1f(L.uTime, tSec);
    int vpi = L.vpi;
    if (L.uCard >= 0) GrassCard::bind(L.uCard);
    if (L.uNT >= 0){   // bush mesh detail follows Settings > Graphics: Low 8x4, Normal 12x6, High 16x8 segments per dome
        const int lvl = Quality::flat ? 0 : Quality::level; const int NT = lvl == 0 ? 8 : (lvl == 1 ? 12 : 16), NP = lvl == 0 ? 4 : (lvl == 1 ? 6 : 8);
        glUniform1i(L.uNT, NT); glUniform1i(L.uNP, NP); vpi = 3*NT*NP*6;
    }
    glDrawArraysInstanced(GL_TRIANGLES, 0, vpi, cnt);
    glBindVertexArray(0);
}

// level: -1 = grass switched off, 0 = Low (tall grass), 1 / 2 = tall grass + wildflowers
static void draw(const float* VP, const float* eye, const float* car, float tSec, int level){
    float pl[5][4];
    for (int i = 0; i < 5; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) pl[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(pl[i][0]*pl[i][0] + pl[i][1]*pl[i][1] + pl[i][2]*pl[i][2]); if (l > 1e-6f) for (int j = 0; j < 4; j++) pl[i][j] /= l; }
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    // v398: do not draw MeadowGL bushes on any graphics setting.
    if (level >= 0) drawLayer(gTg, VP, eye, car, tSec, pl, 1.0f);   // tall grass tufts + thickets now also on Low (they make the roadside look bushy)
    if (level > 0) drawLayer(gFl, VP, eye, car, tSec, pl, 0.5f);
    if (level > 0) drawLayer(gLt, VP, eye, car, tSec, pl, 0.1f);   // fallen leaves + petals under the cherry trees
}

}   // namespace MeadowGL

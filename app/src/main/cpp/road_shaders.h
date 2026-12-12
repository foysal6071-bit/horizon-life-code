// Sunny Drift - GLSL ES 3.00 shaders for the asphalt road (procedural tarmac + lane paint) and its gravel shoulder.
// Port of the HTML roadMat.onBeforeCompile (world-space "no puddle" mask, colour grading, wet roughness, bump map)
// and of the sand-verge material. Lighting uses the same sun / ambient / fog as the rest of this project.
#pragma once
#include "env_glsl.h"

#define LEAF_FN R"GLSL(
// one layer of fallen leaves: one random leaf per cell of size cs (pointed, slightly curled, random rotation / size / colour). Returns coverage, fills col (wet, saturated).
// tone = low-frequency value 0..1 (same tree -> same colour in a patch). Only texelFetch inside: safe in any branch.
float leafLayer(vec2 pos, float cs, vec2 seed, float dens, float dist, float tone, float scl, out vec3 col){
  col = vec3(0.0);
  vec2 gq = pos / cs; vec2 gid = floor(gq), fr = (fract(gq) - 0.5) * cs;
  vec4 hq  = texelFetch(uNoise, ivec2(mod(gid + seed, 256.0)), 0);
  if (hq.a > dens) return 0.0;
  vec4 hq2 = texelFetch(uNoise, ivec2(mod(gid + seed + vec2(113.0, 59.0), 256.0)), 0);
  vec2 dv = fr - (hq.rg - 0.5) * cs * 0.34; float an = hq2.r * 6.2831853; float ca = cos(an), sa = sin(an);
  vec2 lp = vec2(ca * dv.x + sa * dv.y, -sa * dv.x + ca * dv.y);
  float len = (0.085 + 0.085 * hq2.g) * scl, wid = len * (0.42 + 0.22 * hq2.b);
  float t = lp.x / len;
  lp.y -= (hq.b - 0.5) * 0.6 * t * t * len;                                             // curl: the leaf is not a flat ellipse
  float prof = wid * pow(max(1.0 - t * t, 0.0), 0.65) * (1.0 - 0.28 * t);              // pointed tip, rounder base
  float aa = 0.010 + dist * 0.0011;
  float a = clamp((prof - abs(lp.y)) / aa + 0.5, 0.0, 1.0) * step(abs(t), 1.0);
  if (a <= 0.0) return 0.0;
  float k = fract(tone * 1.7 + (hq2.a - 0.5) * 0.30);
  vec3 c = k < 0.25 ? vec3(0.46, 0.11, 0.045) : (k < 0.50 ? vec3(0.66, 0.28, 0.05) : (k < 0.75 ? vec3(0.66, 0.48, 0.09) : vec3(0.30, 0.17, 0.08)));
  c = mix(c, vec3(0.36, 0.38, 0.09), step(0.93, hq.b) * 0.8);                           // the odd green leaf
  float inner = clamp((prof - abs(lp.y)) / max(wid, 1e-3), 0.0, 1.0);
  c *= mix(0.55, 1.05, smoothstep(0.0, 0.55, inner));                                  // dark wet rim, lighter body
  c = mix(c, c * 1.5 + 0.04, smoothstep(0.045, 0.0, abs(lp.y)) * step(-0.9, t) * 0.55); // pale midrib
  c *= 0.80 + 0.4 * hq.b;
  col = c * 0.72; return a;
}
)GLSL"

static const char* ROAD_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec2 uv; layout(location=2) in vec3 n; layout(location=3) in vec2 aux;
uniform mat4 uVP;
out vec2 vUv; out vec3 vN; out vec3 wp; out vec2 vAux;
void main(){ vUv = uv; vN = n; wp = p; vAux = aux; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";

static const char* ROAD_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv; in vec3 vN; in vec3 wp; in vec2 vAux;   // vUv.x = metres from the centre line, vUv.y = road half width, vAux.x = metres along the road, vAux.y = bend curvature (1 / radius)
uniform vec3 uCam;
uniform float uOld;   // 1 = old, weathered asphalt (the cherry road): more cracks, patched repairs, transverse joints, moss + grass creeping in from the edge
uniform float uEndR, uEndL;   // connector road: no lane paint within uEndR metres (along the road) of either end = the junction mouths; uEndL = its length (uEndR = 0 elsewhere)
uniform vec2 uJn;   // side road mouths: half width of the road joined at the start / end of this road (0 = no zebra + stop line there)
uniform sampler2D uNoise;   // 256x256 RGBA white noise (1 texel = 1 stone chip at scale 1), mipmapped -> detail fades by itself, no shimmer
uniform sampler2D uAsp;     // baked tileable asphalt (4 m tile): R grain, G hairline cracks, BA bump gradient
uniform sampler2D uFbm;     // 256x256 RGBA tileable fbm (4 independent channels), smooth large-scale variation
uniform vec3 uPk;   // summit parking ring: centre x, z, radius (0 = none)
uniform float uLite;   // graphics level 0 / 1 / 2 (Low / Normal / High): scales how far the tarmac detail reaches and switches off the costliest fine details on Low
uniform vec4 uPz[16]; uniform int uPzN;   // puddle dips of this road: x / y = start / end (metres along), z = seed, w = depth (m)
uniform vec4 uRp[24]; uniform int uRpN;   // rings the wheels left on the water: x, z, age (s), strength
uniform float uWet, uRip, uSunK, uClk; uniform vec3 uRef, uSunD;   // weather: wetness, rain ripples, golden light, clock, reflection tint, direction to the sun
out vec4 o;

// value-noise lookups: 1 texture fetch each. They use textureGrad with the screen derivatives of the world position taken once at the top, so they may sit inside
// the distance branches below (far pixels skip most of them) without breaking the derivative rules.
vec2 gX, gY;
vec4 aTg(vec2 p, float sc){ return textureGrad(uNoise, p * (1.0 / 256.0), gX * (sc / 256.0), gY * (sc / 256.0)); }
vec4 aFg(vec2 p, float sc){ return textureGrad(uFbm, p, gX * sc, gY * sc); }
)GLSL" ENV_GLSL LEAF_FN R"GLSL(
// anti-aliased painted stripe: coverage of a line of half width hwl centred on c (metres across the road)
float stripe(float x, float c, float hwl, float aa){ return clamp((hwl - abs(x - c)) / aa + 0.5, 0.0, 1.0); }

void main(){
  vec2 rw = wp.xz; gX = dFdx(rw); gY = dFdy(rw);
  vec3 toCam = uCam - wp;
  float dist = length(toCam);
  float u = vUv.x, hw = vUv.y;
  float FH = uOld < 0.5 ? 1.0 : 0.0;                                                  // v17 Forza Horizon 5 grade: fresh, clean, dark tarmac with crisp bright paint (the weathered cherry / hill roads keep their character)
  float sEnd = uEndR > 0.0 ? min(vAux.x, uEndL - vAux.x) : 1e4;                       // connector: metres to the nearest junction
  float jn = smoothstep(6.0, 8.0, sEnd);                                              // 0 on the ring road itself (the connector only overlays it there), 1 outside the junction
  float edgeD = mix(6.0, hw - abs(u), jn);                                            // metres to the nearest road edge (no edge wear on the part that lies on the ring road)
  float aa = max(fwidth(u) * 1.0, 0.0007), aaS = max(fwidth(vAux.x) * 1.0, 0.0007);
  float sc = uLite < -0.5 ? 0.2 : (uLite < 0.5 ? 0.45 : (uLite > 1.5 ? 1.5 : 1.0));                         // detail distance scale: Low 0.45, Normal 1.0 (the original look), High 1.25
  bool hiDet = uLite > 0.5;                                                           // Low skips the finest chips / tar snakes / weeds (only visible within a few metres anyway)
  float w3 = 1.0 - smoothstep(2.5 * sc, 11.0 * sc, dist), w2 = 1.0 - smoothstep(6.0 * sc, 28.0 * sc, dist);   // fine chip detail fades sooner: it only shimmers once it gets close to the pixel size
  bool nearPix = dist < 38.0 * sc;
  bool farPix = dist > 230.0 * sc;                                                    // very far: the big soft patches are sub-pixel, skip their fetches
                                                          // detail tier: everything below fades to nothing by 90 m, so the switch is invisible

  // ---- asphalt: stone chips (3 scales from the baked noise), large patches, repair tone ----
  // two taps of the baked asphalt (second one rotated + other scale = no visible tiling); trilinear + aniso, mips fade the detail to neutral by themselves
  const float TS = 0.25;                                                              // 1 / tile size in metres
  const mat2 RM = mat2(0.8, -0.6, 0.6, 0.8);
  vec4 aA = textureGrad(uAsp, rw * TS, gX * TS * 1.4, gY * TS * 1.4);   // slightly soft grain: less shimmer
  vec4 aB = vec4(0.5, 0.0, 0.5, 0.5);
  if (hiDet && dist < 70.0 * sc) aB = textureGrad(uAsp, RM * rw * (TS * 0.37) + 0.37, RM * gX * (TS * 0.37), RM * gY * (TS * 0.37));
  float g1 = aA.r, g2 = aB.r, g3 = aB.r;
  float grain = hiDet ? 0.5 + (aA.r - 0.5) * 0.75 + (aB.r - 0.5) * 0.55 : 0.5 + (aA.r - 0.5) * 1.0;
  vec2 bumpG = (aA.ba - 0.5) + (hiDet ? transpose(RM) * (aB.ba - 0.5) * 0.7 : vec2(0.0));
  float crackT = max(aA.g, aB.g);                                                      // baked hairline cracks
  vec4 f1 = aFg(rw / 56.0, 1.0 / 56.0), f2 = vec4(0.5), f3 = vec4(0.5);
  if (!farPix){ f2 = aFg(rw / 360.0 + 0.31, 1.0 / 360.0); f3 = aFg(rw / 152.0 + 0.57, 1.0 / 152.0); }
  float pat = f1.r, big = f2.g;
  float repair = smoothstep(0.58, 0.64, f3.b);                                        // a few darker, fresher patches
  vec3 alb = L2(mix(vec3(0.47, 0.48, 0.505), vec3(0.34, 0.345, 0.36), FH));                                            // v306: old, sun-bleached tarmac (lighter grey, binder worn off)
  alb *= (0.70 + 0.60 * grain) * (0.93 + 0.14 * pat) * (0.96 + 0.08 * big);   // v306: exposed aggregate, uneven ageing
  alb *= mix(1.0, 0.91, repair);
  if (w2 > 0.0){   // v509 exposed aggregate: individual pale / warm / dark stones set in the black binder, only near the car
    vec4 st = aTg(rw * 9.0 + 2.7, 9.0);
    float lite = smoothstep(0.70, 0.82, st.r), dark = smoothstep(0.72, 0.86, st.g);
    vec3 stoneC = mix(L2(vec3(0.46, 0.46, 0.47)), L2(vec3(0.47, 0.41, 0.34)), smoothstep(0.35, 0.65, st.b));
    float worn9 = 0.55 + 0.45 * exp(-pow((abs(abs(u) - hw * 0.5) - 0.85) / 0.45, 2.0));   // tyres polish the binder off the stones
    alb = mix(alb, stoneC, lite * 0.38 * (1.0 - 0.40 * FH) * worn9 * w2);
    alb *= 1.0 - 0.14 * dark * w2;      // video look: smoother tarmac, fewer loose stone speckles
  }

  // ---- wear: polished wheel paths, dust on the edges, weeds in the edge cracks, hairline + sealed cracks ----
  float lane = abs(abs(u) - hw * 0.5);                                                // distance from a lane centre
  float wheel = exp(-pow((lane - 0.85) / 0.42, 2.0)) * (0.55 + 0.45 * f1.g) * jn;
  float wheel2 = exp(-pow(lane / 0.30, 2.0)) * 0.5 * f2.b * jn;                            // oil drip between the wheels
  // Standing water covers the rubber: do not let the dark wheel-path albedo show through puddles.
  float tyreWater = 0.0;
  if (uWet > 0.001 && dist < 260.0){
    float tyrePuddleNoise = aFg(rw / 31.0 + 0.19, 1.0 / 31.0).r * 0.65 + aFg(rw / 9.0 + 0.71, 1.0 / 9.0).g * 0.35;
    tyreWater = smoothstep(0.54 - 0.07 * wheel, 0.61 - 0.07 * wheel, tyrePuddleNoise) * uWet
              * (1.0 - smoothstep(0.0, 0.5, edgeD) * 0.8) * (1.0 - smoothstep(60.0, 220.0, dist) * 0.6);
  }
  // Also cover the explicit road puddle zones, not just rain-generated wet patches.
  float zoneWater = 0.0;
  for (int zi = 0; zi < 16; zi++){
    if (zi >= uPzN) break;
    vec4 pz = uPz[zi]; float tz = (vAux.x - pz.x) / (pz.y - pz.x);
    if (tz > 0.0 && tz < 1.0){
      float b = 0.5 - 0.5 * cos(6.2831853 * tz);
      float wob = sin(0.55 * vAux.x + 6.1 * pz.z + 2.3 * u) * sin(0.31 * vAux.x - 3.7 * pz.z + 1.7 * u);
      float q = b * (1.0 - 0.30 * abs(u) / hw) + 0.09 * wob;
      zoneWater = max(zoneWater, smoothstep(0.16, 0.26, q));
    }
  }
  tyreWater = max(tyreWater, zoneWater);
  float dryWheel = wheel * (1.0 - tyreWater), dryWheel2 = wheel2 * (1.0 - tyreWater);
  alb *= 1.0 - (0.15 + 0.12 * FH) * dryWheel - 0.06 * dryWheel2;                            // tyre / oil marks only on exposed asphalt
  {   // video look: cool dark-grey tarmac, long thin dark tyre lines running along the road, soft lighter dusty patches
    float tyreL = 0.5, dustP = 0.5; if (!farPix){ tyreL = aFg(vec2(vAux.x / 42.0, u / 0.55) + 0.7, 1.0 / 42.0).r; dustP = aFg(rw / 23.0 + 0.2, 1.0 / 23.0).b; }
    float tl = smoothstep(0.55, 0.78, tyreL) * (1.0 - smoothstep(40.0 * sc, 170.0 * sc, dist)) * jn * (1.0 - tyreWater);
    alb *= mix(vec3(1.0), vec3(0.90, 0.90, 0.95), 0.6);
    alb *= 1.0 - 0.28 * tl;
    alb = mix(alb, alb * 1.18, smoothstep(0.55, 0.80, dustP) * 0.5);
  }
  float dustN = 0.5; if (!farPix) dustN = aTg(rw * 1.7, 1.7).a;
  float dust = (1.0 - smoothstep(0.0, 1.6, edgeD)) * (0.35 + 0.65 * dustN);
  alb = mix(alb, L2(vec3(0.50, 0.49, 0.46)), 0.12 * (1.0 - 0.6 * FH) * dust);                          // sand / earth washed onto the tarmac
  alb = mix(alb, L2(vec3(0.34, 0.31, 0.27)), (1.0 - smoothstep(0.0, 0.25, edgeD)) * 0.18);   // faint rim
  float crack = 0.0, seal = 0.0;
  if (nearPix){
    vec4 f4 = aFg(rw / 224.0 + 0.83, 1.0 / 224.0);
    vec2 wq = rw * 0.1 + 0.6 * (aTg(rw * 2.3 + 5.0, 2.3).rg - 0.5);
    crack = (1.0 - smoothstep(0.0, 0.030, abs(aFg(wq, 0.1).a - 0.5))) * smoothstep(0.40, 0.60, f4.r) * (1.0 - smoothstep(8.0 * sc, 32.0 * sc, dist));
    // sealed cracks ("tar snakes"): long, thin, slightly glossy black lines the road crews pour over old cracks
    vec2 sq = rw * 0.06 + 0.9 * (aTg(rw * 0.7 + 9.0, 0.7).rg - 0.5);
    if (hiDet) seal = (1.0 - smoothstep(0.0, 0.016, abs(aFg(sq, 0.06).b - 0.5))) * smoothstep(0.42, 0.58, f3.r) * (1.0 - smoothstep(9.0 * sc, 34.0 * sc, dist));
    // weeds / moss creeping in from the verge where the edge has broken up (only in some stretches)
    float weed = !hiDet ? 0.0 : (1.0 - smoothstep(0.04, 0.12 + 0.55 * aTg(rw * 3.1 + 7.7, 3.1).b, edgeD)) * smoothstep(0.56, 0.70, f2.r) * (1.0 - smoothstep(15.0 * sc, 55.0 * sc, dist));
    alb = mix(alb, L2(vec3(0.20, 0.25, 0.10)) * (0.8 + 0.4 * g3), 0.10 * weed);
  }
  alb *= 1.0 - (0.22 + 0.20 * step(1.5, uOld)) * crack * (1.0 - 0.75 * FH);                                  // v450: hill road (uOld = 2) has deeper cracks
  alb *= 1.0 - 0.32 * seal * (1.0 - 0.6 * FH);
  alb *= 1.0 - (0.28 + 0.20 * step(1.5, uOld)) * crackT * (1.0 - 0.7 * FH) * (1.0 - smoothstep(14.0 * sc, 60.0 * sc, dist));          // v306: baked hairline cracks, now clearly visible
  {   // v306 light ageing on EVERY road: faded repair patches, rare transverse joints, ravelled (crumbling) edge, pale exposed stones
    float rp = smoothstep(0.62, 0.68, f3.g) * (1.0 - smoothstep(0.76, 0.84, f3.g));
    alb = mix(alb, L2(vec3(0.18, 0.182, 0.19)), rp * 0.22 * (1.0 - 0.7 * FH));
    float jt = (1.0 - smoothstep(0.0, 0.03, abs(fract(vAux.x / 11.0 + 0.5) - 0.5) * 11.0)) * smoothstep(0.45, 0.75, f1.b);
    alb *= 1.0 - 0.14 * (1.0 - 0.85 * FH) * jt * (1.0 - smoothstep(10.0 * sc, 40.0 * sc, dist));
    float rav = (1.0 - smoothstep(0.0, 0.55, edgeD)) * smoothstep(0.35, 0.70, f1.g);
    alb = mix(alb, L2(vec3(0.46, 0.45, 0.43)), 0.22 * (1.0 - 0.7 * FH) * rav);
    alb *= 1.0 + 0.10 * smoothstep(0.62, 0.80, g1) * w2;
  }
  if (uOld > 0.5){
    // ---- v293 OLD ASPHALT: faded surface, dark repair patches, transverse expansion joints, dense cracks, moss + grass at the edges, oil / tyre stains ----
    alb = mix(alb, L2(vec3(0.46, 0.465, 0.485)), 0.24 + 0.12 * step(1.5, uOld));                                                  // sun-bleached, greyer and lighter
    if (uOld < 1.5){   // v334 cherry road: fallen petals dust the tarmac pink - thick drifts near the edges, a faint scatter across the lanes
      float petE = (1.0 - smoothstep(0.0, 2.4, edgeD)) * smoothstep(0.42, 0.70, f2.g);
      float petL = smoothstep(0.60, 0.78, f1.r) * (0.35 + 0.65 * smoothstep(0.4, 0.7, f2.r));
      alb = mix(alb, L2(vec3(0.96, 0.70, 0.80)), clamp(0.30 * petE + 0.09 * petL, 0.0, 0.40));
    }
    alb *= 1.0 - (0.10 + 0.08 * step(1.5, uOld)) * smoothstep(0.50, 0.80, f1.g);                       // mottled ageing
    float pLo = 0.60 - 0.06 * step(1.5, uOld);                                                          // v450: more repair patches on the hill road
    float rpatch = smoothstep(pLo, pLo + 0.06, f3.g) * (1.0 - smoothstep(0.78, 0.86, f3.g));                 // darker, fresher repair patches (a hard rectangular-ish edge)
    alb = mix(alb, L2(vec3(0.20, 0.21, 0.22)), rpatch * 0.55);
    float joint = (1.0 - smoothstep(0.0, 0.035, abs(fract(vAux.x / 7.5 + 0.5) - 0.5) * 7.5)) * (1.0 - 0.6 * smoothstep(0.55, 0.85, f1.b));   // a thin dark line across the road every 7.5 m
    alb *= 1.0 - 0.22 * joint * (1.0 - smoothstep(10.0 * sc, 40.0 * sc, dist));
    if (nearPix){
      vec4 f5 = aFg(rw / 90.0 + 0.27, 1.0 / 90.0);
      vec2 cq = rw * 0.16 + 0.7 * (aTg(rw * 3.3 + 2.0, 3.3).rg - 0.5);
      float crk2 = (1.0 - smoothstep(0.0, 0.030, abs(aFg(cq, 0.16).g - 0.5))) * smoothstep(0.40, 0.62, f5.r) * (1.0 - smoothstep(8.0 * sc, 30.0 * sc, dist));   // extra long cracks (alligator-like near the edge)
      float alli = (1.0 - smoothstep(0.0, 1.2, edgeD)) * smoothstep(0.55, 0.75, f5.g);
      alb *= 1.0 - (0.28 + 0.12 * step(1.5, uOld)) * crk2 * (0.6 + 0.8 * alli);
      float mossN = aTg(rw * 2.2 + 3.3, 2.2).g;
      float mossBand = (1.0 - smoothstep(0.05, 0.35 + 0.75 * mossN, edgeD)) * smoothstep(0.38, 0.62, f2.r + 0.25 * mossN);   // moss / grass creeps in from the edge in irregular tongues
      alb = mix(alb, L2(vec3(0.17, 0.26, 0.08)) * (0.75 + 0.5 * g3), mossBand * 0.80 * (1.0 - smoothstep(20.0 * sc, 70.0 * sc, dist)));
      float tuft = (1.0 - smoothstep(0.02, 0.10, edgeD)) * step(0.80, aTg(rw * 5.1 + 1.7, 5.1).r) * (1.0 - smoothstep(12.0 * sc, 40.0 * sc, dist));   // single grass tufts in cracks right at the edge
      alb = mix(alb, L2(vec3(0.30, 0.42, 0.12)), tuft * 0.85);
      float oil = smoothstep(0.62, 0.78, f5.g) * dryWheel * (1.0 - smoothstep(10.0 * sc, 40.0 * sc, dist));   // oil marks only on exposed asphalt
      alb *= 1.0 - 0.25 * oil;
    }
  }

  {   // realism: long soft rubber streaks in the wheel tracks, broad weathering blotches, a slightly warmer worn binder (2 cheap fetches, near / mid range only)
    if (dist < 100.0 * sc){
      float rf = 1.0 - smoothstep(60.0 * sc, 100.0 * sc, dist);
      float streak = textureGrad(uFbm, vec2(u * 0.23, vAux.x * 0.0045), vec2(aa * 0.23, 0.0), vec2(0.0, aaS * 0.0045)).r;
      alb *= 1.0 - 0.20 * dryWheel * smoothstep(0.42, 0.68, streak) * rf;
      float blot = aFg(rw / 23.0 + 0.19, 1.0 / 23.0).b;
      alb *= mix(vec3(1.0), mix(vec3(0.90, 0.91, 0.94), vec3(1.10, 1.07, 1.01), smoothstep(0.32, 0.68, blot)), 0.85 * rf);
    }
  }
  // ---- lane paint: white edge lines + yellow centre line. Dashed (passing allowed) on straight stretches, solid double in bends / no-passing zones ----
  float zone = floor(vAux.x / 140.0), zh = fract(sin(zone * 12.9898 + 4.1) * 43758.5453);
  float passOK = step(0.38, zh) * (1.0 - smoothstep(1.0 / 320.0, 1.0 / 200.0, vAux.y));
  float dashCov = stripe(mod(vAux.x + 2.0, 12.0), 6.0, 2.0, aaS);                     // 4 m of paint, 8 m gap (like the alpine road)
  float cl = max(stripe(u, 0.0, 0.07, aa), 0.0);
  float yel = cl * mix(1.0, dashCov, max(passOK, 1.0 - smoothstep(1.0 / 320.0, 1.0 / 200.0, vAux.y)));   // single centre line: dashed on straights, solid in tight bends
  float whi = max(stripe(u, hw - 0.35, 0.09, aa), stripe(u, -(hw - 0.35), 0.09, aa));
  if (hw > 6.0){   // 4-lane highway: solid double yellow median, dashed white lane lines at the middle of each carriageway
    float lnD = stripe(mod(vAux.x + 2.0, 12.0), 6.0, 2.0, aaS);
    yel = max(stripe(u, -0.18, 0.07, aa), stripe(u, 0.18, 0.07, aa));
    whi = max(whi, max(stripe(u, hw * 0.5, 0.08, aa), stripe(u, -hw * 0.5, 0.08, aa)) * lnD);
  }
  float mask = uEndR > 0.0 ? smoothstep(uEndR, uEndR + 1.5, sEnd) : 1.0;     // measured along the road, so the flared fillets are covered too
  float zeb = 0.0;                                                                    // junction mouth: zebra crossing, stop line on the incoming lane, solid centre line before it
  for (int k = 0; k < 2; k++){
    float r = k == 0 ? uJn.x : uJn.y; if (r <= 0.0) continue;
    float d = k == 0 ? vAux.x : uEndL - vAux.x; if (d > r + 30.0) continue;
    float inU = k == 0 ? -u : u;                                                      // > 0 = the lane driving INTO this junction (right-hand traffic)
    // v521 ZEBRA SHIMMER FIX: 0.5 m bars / 0.5 m gaps fall below one pixel with distance and alias (the crosswalk crawled / flickered while driving).
    // Bars are band-limited: they fade to their average coverage (50 %) as one pixel grows past ~0.25 m, edges are analytic-AA instead of hard steps,
    // and the pattern is built from a continuous triangle wave (no mod() seam).
    float pxU = aa, pxD = aaS;                                                        // derivatives were taken once at the top (fwidth inside this loop would sit in non-uniform control flow)
    float barW = 1.0 - smoothstep(0.18, 0.42, pxU);                                   // 1 = bars resolvable, 0 = pure average grey
    float tri = abs(fract(u) - 0.5);                                                  // 0 at bar centre (u = 0.5), 0.5 at the gap centre
    float barRaw = clamp((0.25 - tri) / max(pxU, 0.0007) + 0.5, 0.0, 1.0);
    float barEdge = clamp((hw - 0.45 - abs(u)) / max(pxU, 0.0007) + 0.5, 0.0, 1.0);
    float bars = mix(0.5, barRaw, barW) * barEdge;
    float band = stripe(d, r + 4.0, 1.5, pxD);
    zeb = max(zeb, bars * band);
    float stopW = 1.0 - 0.45 * smoothstep(0.30, 0.80, pxD);                            // thin stop line: soften a little when it gets sub-pixel
    float stopL = stripe(d, r + 6.8, 0.22, pxD) * stopW * clamp((inU - 0.12) / pxU + 0.5, 0.0, 1.0) * clamp((hw - 0.35 - inU) / pxU + 0.5, 0.0, 1.0);
    zeb = max(zeb, stopL);
    float past = clamp((d - (r + 6.8)) / aaS + 0.5, 0.0, 1.0);
    yel *= past; whi *= past;
    if (d < r + 26.0) yel = max(yel, cl * past);
    mask = d < r + 12.0 ? 1.0 : mask;
  }
  whi *= mask; yel *= mask; whi = max(whi, zeb); mask = 1.0;
  float wornN = 0.5; if (!farPix) wornN = aFg(rw / 20.8 + 0.4, 1.0 / 20.8).g;
  {   // DRIFT ZONE paint (as drawn by the player): every lane has its own chevron bars. Left lane = "^" (apex ahead, in the middle of the lane), right lane = "v" (apex behind). Only in real bends, only in some stretches.
    float dBend = smoothstep(1.0 / 300.0, 1.0 / 180.0, abs(vAux.y));      // the whole bend (entry to exit), never the straights - in the video the straights and bridges are plain tarmac
    float dZone = step(0.12, fract(sin(floor(vAux.x / 160.0) * 7.31 + 2.7) * 43758.5453));   // nearly every bend has it (video), a few stay plain
    const float PER = 2.4;                                                             // metres per bar + gap
    const float dIn = 0.12; float dOut = hw - 0.30, dMid = 0.5 * (dIn + dOut);   // painted strip of each lane: from the centre line to the edge line; the V's tip sits exactly in its middle so both arms are equally long
    float dd = abs(abs(u) - dMid);                                                 // metres from the middle of this lane
    float sg = u < 0.0 ? 1.0 : -1.0;                                                   // +u = right-hand side of the driving direction
    float dg = 0.5, dsm = 0.5; if (!farPix){ dg = aTg(rw * 5.0 + 3.3, 5.0).r; dsm = aFg(vec2((vAux.x + sg * dd) / 11.0, u / 1.7) + 0.31, 1.0 / 11.0).g; }   // dg: stone-sized grain; dsm: long smears running along the bars
    float dT = abs(fract((vAux.x + sg * dd * 1.0 + (dg - 0.5) * 0.22 + (dsm - 0.5) * 0.5) / PER) - 0.5);   // ragged, brushed edges                       // 0 at a bar's centre line
    float dPx = max((aaS + aa) / PER, 0.0007);
    float dBar = mix(0.58, clamp((0.24 - dT) / (dPx + 0.02) + 0.5, 0.0, 1.0), 1.0 - smoothstep(0.16, 0.40, dPx));
    float dEdge = clamp((dOut - abs(u)) / max(aa, 0.0007) + 0.5, 0.0, 1.0) * clamp((abs(u) - dIn) / max(aa, 0.0007) + 0.5, 0.0, 1.0);
    float dWorn = (0.50 + 0.50 * smoothstep(0.20, 0.70, wornN)) * (0.70 + 0.30 * dg) * (1.0 - 0.45 * smoothstep(0.52, 0.80, dsm));   // video look: worn paint, asphalt grain showing through, dark rubber smears dragged over the bars
    whi = max(whi, dBar * dBend * dZone * dEdge * jn * dWorn * 0.82);
  }
  float worn = 1.0 - (0.30 - 0.22 * FH) * smoothstep(0.42, 0.74, wornN) - (0.10 - 0.06 * FH) * wheel;     // FH5: paint is fresh and crisp     // paint scuffed off, chips showing through
  float chip = mix(0.66 + 0.34 * smoothstep(0.25, 0.60, mix(0.5, grain, w2)), 0.94 + 0.06 * grain, 0.75 * FH);
  float py = yel * mask * worn * chip, pw = 0.0;   // v21: no white paint (edge lines, lane dashes, zebra, stop lines) anywhere
  alb = mix(alb, mix(L2(vec3(0.90, 0.91, 0.90)), L2(vec3(0.96, 0.74, 0.10)), FH) * (0.92 + 0.08 * pat), py);   // centre line: warm yellow on the fresh roads (FH5), white on the old ones
  alb = mix(alb, L2(mix(vec3(0.92, 0.93, 0.92), vec3(0.98, 0.98, 0.97), FH)) * (0.92 + 0.08 * pat), pw);             // traffic white (brighter, crisper on the fresh roads)
  float pk = 0.0;                                                                     // PARKING_AREA: painted bays along the outer side of the summit ring
  if (uPk.z > 0.0){
    vec2 q = wp.xz - uPk.xy; float d = length(q), nb = floor(6.2831853 * uPk.z / 3.2), cell = abs(fract(atan(q.y, q.x) / 6.2831853 * nb + 0.5) - 0.5) * 6.2831853 * d / nb;
    float aaP = max(fwidth(d), 0.02), inB = step(uPk.z + 1.0, d) * step(d, uPk.z + 6.6);
    pk = max(inB * (1.0 - smoothstep(0.05, 0.05 + aaP, cell)), (1.0 - smoothstep(0.06, 0.06 + aaP, abs(d - (uPk.z + 1.0)))) * step(d, uPk.z + 6.8));
  }
  alb = mix(alb, L2(vec3(0.92, 0.93, 0.92)), pk * 0.95);
  // ---- v307 mud / sand / dirt on the tarmac: sand drift + dust along the edges, mud smears dragged in from the verge, muddy tyre tracks, dried flaky mud, small clods ----
  float mudA = 0.0;
  const float DIRT_ON_ROAD = 0.0;   // 0 = tarmac stays clean (no soil / mud / sand texture on the road); set to 1.0 for the old muddy look
  if (DIRT_ON_ROAD > 0.0) {
    float nA = 0.5, nB = 0.5, nC = 0.5;
    if (nearPix){ nA = aTg(rw * 0.9 + 3.1, 0.9).r; nB = aTg(rw * 3.7 + 8.3, 3.7).g; if (dist < 18.0 * sc) nC = aTg(rw * 11.0 + 1.9, 11.0).b; }   // v309: fetches only near the car
    float mzone = smoothstep(0.40, 0.66, f2.b * 0.6 + f3.r * 0.4);                              // some stretches are muddy, others almost clean
    float zone2 = smoothstep(0.35, 0.62, f1.r);
    float edgeW = 1.0 - smoothstep(0.0, 1.0 + 2.6 * nA, edgeD + (nB - 0.5) * 0.7);              // ragged tongue of dirt spreading in from the edge
    float sandA = clamp(edgeW * (0.35 + 0.65 * zone2) * 0.85, 0.0, 1.0) * (uOld > 0.5 && uOld < 1.5 ? 0.5 : 1.0);   // v334: less sand on the cherry road
    float smear = smoothstep(0.50, 0.72, f3.g * 0.65 + nA * 0.35) * mzone * (1.0 - 0.5 * smoothstep(1.0, 4.0, edgeD));   // mud smears
    float track = wheel * smoothstep(0.35, 0.62, f1.b + 0.25 * nB) * mzone * 0.95;               // mud dragged along the wheel paths
    float mud = clamp(max(smear, track) + edgeW * mzone * 0.8, 0.0, 1.0);
    mud *= 1.0 - 0.85 * max(py, pw);                                                            // keep lane paint mostly readable, only dusted
    if (uOld > 0.5 && uOld < 1.5) mud *= 0.40;                                                                // v334 cherry road: clean, paved - far less mud on the tarmac
    if (uOld < 1.5){ mud *= 0.22 * (1.0 - 0.5 * FH); sandA *= 0.55 * (1.0 - 0.5 * FH); }                                                // v509: paved roads stay clean, earth only as a light dusting
    float wetK = max(uWet, 0.0);
    vec3 sandC = L2(vec3(0.58, 0.50, 0.37)) * (0.85 + 0.3 * nB);
    vec3 dryM = L2(vec3(0.30, 0.22, 0.14)) * (0.80 + 0.40 * nB);                                // dried mud, lighter and flaky
    vec3 wetM = L2(vec3(0.14, 0.095, 0.06)) * (0.85 + 0.3 * nB);                                // wet mud, dark
    vec3 mudC = mix(dryM, wetM, clamp(wetK * 1.4 + 0.25 * smear, 0.0, 1.0));
    float flake = smoothstep(0.62, 0.80, nC) * (1.0 - wetK);                                    // dried cracked plates
    mudC *= 1.0 + 0.22 * flake - 0.18 * (1.0 - flake) * smoothstep(0.3, 0.5, nC);
    float clod = step(0.94, nC) * (mud + sandA * 0.4) * (1.0 - smoothstep(10.0 * sc, 40.0 * sc, dist));   // small lumps of earth
    mudC = mix(mudC, L2(vec3(0.22, 0.15, 0.09)), clod);
    float fine = 1.0 - smoothstep(35.0 * sc, 130.0 * sc, dist);
    alb = mix(alb, sandC, sandA * 0.60);
    alb = mix(alb, mudC, clamp(mud * (0.70 + 0.3 * fine), 0.0, 0.92));
    mudA = max(mud, sandA * 0.6);
  }
  float paint = max(max(py, pw), pk);
  float rough = clamp(mix(0.86, 0.76, FH) - 0.12 * wheel - 0.10 * paint - 0.25 * seal, 0.5, 1.0);   // FH5: smoother, slightly glossy fresh tarmac that catches the sun
  if (uOld > 0.5) rough = max(rough, 0.86);
  rough = mix(rough, 0.97, mudA * 0.85);                                               // v307: mud / sand is matte                                           // old asphalt: duller, less polished

  // ---- standing water in the dips of the country roads (same bell + wobble as Road::zoneWater in road.h) ----
  float wat = 0.0, damp = 0.0;
  for (int zi = 0; zi < 16; zi++){
    if (zi >= uPzN) break;
    vec4 pz = uPz[zi]; float tz = (vAux.x - pz.x) / (pz.y - pz.x);
    if (tz > 0.0 && tz < 1.0){
      float b = 0.5 - 0.5 * cos(6.2831853 * tz);
      float wob = sin(0.55 * vAux.x + 6.1 * pz.z + 2.3 * u) * sin(0.31 * vAux.x - 3.7 * pz.z + 1.7 * u);
      float q = b * (1.0 - 0.30 * abs(u) / hw) + 0.09 * wob;
      wat = max(wat, smoothstep(0.16, 0.26, q)); damp = max(damp, smoothstep(0.02, 0.20, q));
    }
  }
  // ---- wet road (weather): darker asphalt, glossy sheen, standing puddles in the wheel ruts ----
  float lw = max(uWet, damp * 0.85);                                                  // the tarmac round a puddle is damp too
  float pud = 0.0;
  if (uWet > 0.001 && dist < 260.0){
    float pn = aFg(rw / 31.0 + 0.19, 1.0 / 31.0).r * 0.65 + aFg(rw / 9.0 + 0.71, 1.0 / 9.0).g * 0.35;
    pud = smoothstep(0.54 - 0.07 * wheel, 0.61 - 0.07 * wheel, pn) * uWet * (1.0 - smoothstep(0.0, 0.5, edgeD) * 0.8) * (1.0 - smoothstep(60.0, 220.0, dist) * 0.6);
  }
  pud = max(pud, wat);
  // ---- fallen leaves after the rain: two layers of leaves (big + small), clustered under "trees", thicker at the edges, swept out of the wheel ruts, stuck flat to the wet tarmac ----
  float leafA = 0.0; vec3 leafC = vec3(0.0); float stain = 0.0;
  {
    float clus = aFg(rw / 23.0 + 0.41, 1.0 / 23.0).r, tone = aFg(rw / 61.0 + 0.13, 1.0 / 61.0).g;
    float cl = smoothstep(0.48, 0.74, clus);   // 'under a tree' patches: thick litter there, almost bare tarmac elsewhere
    float dens = (0.012 + 0.95 * cl) * (0.40 + 1.4 * (1.0 - smoothstep(0.0, 2.6, edgeD))) * (1.0 - 0.85 * wheel) * min(uWet / 0.6, 1.2);
    stain = cl * 0.5 * (1.0 - smoothstep(40.0, 90.0, dist)) * min(uWet * 10.0, 1.0);                          // tannin-dark water stain under the leaf litter
    if (dist < 60.0){
      vec3 c1 = vec3(0.0), c2 = vec3(0.0); float a1 = leafLayer(rw, 0.85, vec2(37.0, 91.0), dens, dist, tone, 1.0, c1);
      float a2 = 0.0; if (dist < 26.0) a2 = leafLayer(rw + 0.31, 0.5, vec2(151.0, 17.0), dens * 0.8, dist, tone, 0.62, c2);
      float fade = 1.0 - smoothstep(35.0, 60.0, dist);
      a1 *= fade; a2 *= fade;
      leafC = c1; leafA = a1; if (a2 > 0.0){ leafC = mix(leafC, c2, a2); leafA = max(a1, a2); }
    } else leafC = vec3(0.0);
    float farTint = smoothstep(55.0, 100.0, dist) * dens * 0.30;                      // far away: just a brown tint, no popping
    
  }
  if (lw > 0.001){
    alb *= mix(1.0, 0.46, lw);
    alb *= mix(1.0, 0.62, pud);
    alb *= 1.0 - 0.22 * stain;
    rough = mix(rough, 0.09, lw * 0.9);
    rough = mix(rough, 0.03, pud);
  }
  if (leafA > 0.0){ alb = mix(alb, leafC, leafA); rough = mix(rough, 0.28, leafA); pud *= (1.0 - 0.55 * leafA); }   // leaves cover the sheen and the puddle surface

  if (uOld > 0.5 && uOld < 1.5 && uLite > 0.5 && dist < 110.0){   // v340 DAPPLED SUNLIGHT (v342 light: not on Low, not beyond 110 m = 2 texture fetches saved per far pixel) under the cherry canopy: warm sun patches + cool blue shade, drifting slowly in the breeze; daytime only, fades with rain / wet and with distance
    float sunUp = smoothstep(0.10, 0.45, uSunD.y) * (1.0 - 0.8 * clamp(lw, 0.0, 1.0));
    float dap = aFg(rw / 5.5 + vec2(uClk * 0.006, uClk * 0.004), 1.0 / 5.5).r * 0.55 + aFg(rw / 1.7 + vec2(uClk * 0.02, -uClk * 0.015) + 0.37, 1.0 / 1.7).g * 0.45;
    float lit = smoothstep(0.46, 0.60, dap);
    vec3 patt = mix(vec3(0.50, 0.55, 0.66), vec3(1.12, 1.05, 0.90), lit);
    patt = mix(patt, vec3(0.82, 0.82, 0.86), smoothstep(40.0, 120.0, dist));
    alb *= mix(vec3(1.0), patt, sunUp * 0.85);
  }

  // ---- micro relief -> bump. Derivatives are taken unconditionally (H is 0 beyond 90 m anyway, no extra fetches there) ----
  // ---- micro relief: baked, filtered gradient (smooth, no screen-space derivatives -> no 2x2 pixel blocks) ----
  vec3 N0 = normalize(vN);
  float bFade = 1.0 - smoothstep(3.0 * sc, 22.0 * sc, dist);
  vec3 N = normalize(N0 - vec3(bumpG.x, 0.0, bumpG.y) * 0.55 * bFade * (uLite < -0.5 ? 0.0 : (uLite > 1.5 ? 1.2 : 1.0)));
  if (pud > 0.001){
    N = normalize(mix(N, N0, clamp(pud * 1.2, 0.0, 1.0)));                            // standing water is flat
    if (uRip > 0.001 && dist < 60.0){                                                 // rain: expanding rings on the puddles
      vec2 gq = rw * 1.7; vec2 gid = floor(gq), fr = fract(gq) - 0.5;
      vec4 hq = texelFetch(uNoise, ivec2(mod(gid, 256.0)), 0);
      vec2 cc = (hq.rg - 0.5) * 0.6; float ph = fract(uClk * (0.8 + 0.5 * hq.b) + hq.a);
      vec2 dv = fr - cc; float rr = length(dv), q = rr - ph * 0.45;
      float qq = q * 14.0; float ring = exp(-qq * qq) * (1.0 - ph) * step(0.45, hq.b);
      vec2 dir = dv / max(rr, 1e-3);
      N = normalize(N + vec3(dir.x, 0.0, dir.y) * ring * 0.55 * uRip * pud * (1.0 - smoothstep(25.0, 60.0, dist)));
    }
    if (dist < 60.0){
      vec2 wv = aFg(rw / 2.6 + uClk * 0.012, 1.0 / 2.6).rg - 0.5;                       // a faint breeze on the surface
      vec2 gr = wv * 0.10;
      for (int i = 0; i < 24; i++){                                                     // the Forza Horizon wake: rings spreading from every tyre that rolled through the puddle
        if (i >= uRpN) break;
        vec4 rp = uRp[i]; vec2 dv = rw - rp.xy; float dd = length(dv);
        float rr0 = 0.25 + rp.z * 2.6, fade = rp.w * exp(-rp.z * 1.7);
        float k1 = (dd - rr0) * 6.0, k2 = (dd - rr0 * 0.6) * 8.0;
        float wave = exp(-k1 * k1) * sin((dd - rr0) * 22.0) + 0.5 * exp(-k2 * k2) * sin((dd - rr0 * 0.6) * 26.0);
        gr += dv / max(dd, 0.02) * wave * fade;
      }
      N = normalize(N + vec3(gr.x, 0.0, gr.y) * 0.55 * pud * (1.0 - smoothstep(30.0, 60.0, dist)));
    }
  }

  vec3 L = SUNL, V = toCam / dist, Hh = normalize(L + V);
  float d = max(dot(N, L), 0.0), smo = 1.0 - rough;
  float NoV = max(dot(N, V), 1e-3);
  float spec = pow(max(dot(N, Hh), 0.0), mix(6.0, 120.0, smo * smo * 4.0)) * (0.012 + 0.5 * smo * smo * smo);   // dry tarmac: faint sheen
  // sky reflection: full analytic env only close to the car; far away a cheap fresnel-weighted sky tint
  // near = full analytic sky; far = cheap fresnel sky tint. They are cross-faded over a band (no hard switch at a fixed distance, which showed up as a pale stripe that ran along with the car)
  vec3 Rf = reflect(-V, N);
  float fr = 0.04 + 0.96 * pow(1.0 - NoV, 5.0);
  vec3 reflFar = L2(vec3(0.62, 0.78, 0.95)) * fr * (1.0 - rough * 0.5);
  float dFar = hiDet ? 45.0 * sc : 25.0, dNear = dFar * 0.55;
  float wFar = smoothstep(dNear, dFar, dist);
  vec3 refl = reflFar;
  if (wFar < 1.0){ vec2 ab = envBRDF(rough, NoV); refl = mix(envC(Rf, rough) * (0.04 * ab.x + ab.y), reflFar, wFar); }
  // grazing-angle sheen: real tarmac turns glossy towards the horizon
  float graze = pow(1.0 - NoV, 4.0) * 0.12;
  float rl = dot(refl, vec3(0.299, 0.587, 0.114));
  refl = mix(refl, vec3(rl) * 0.85, uRip * 0.7) * uRef;                                // grey rainy sky / golden sky in the reflection
  float edgeRef = (1.0 - smoothstep(0.0, 3.5, edgeD)) * lw * 0.55 * (1.0 - NoV);   // dark tree-line / verge mirrored in the wet tarmac near the edges
  refl = mix(refl, L2(vec3(0.10, 0.15, 0.09)) * 0.7, clamp(edgeRef, 0.0, 0.6));
  refl *= 1.0 + 1.2 * pow(1.0 - NoV, 3.0) * lw;                                         // wet tarmac turns mirror-like towards the horizon
  float rScale = 0.32 + lw * 0.60 + pud * 1.0;
  vec3 glint = mix(vec3(1.0, 0.97, 0.92), vec3(1.0, 0.62, 0.28), uSunK) * pow(max(dot(Rf, uSunD), 0.0), mix(60.0, 600.0, 1.0 - rough)) * mix(0.55, 1.0, uSunK) * lw * (1.2 + 2.5 * pud);   // sun glittering on the wet tarmac / the puddle (white at noon, orange when low)   // low sun glittering on the wet tarmac
  vec3 streak = mix(vec3(1.0, 0.97, 0.92), vec3(1.0, 0.62, 0.28), uSunK) * pow(max(dot(Rf, uSunD), 0.0), 14.0) * lw * 0.35 * (1.0 - smoothstep(30.0, 250.0, dist) * 0.5);   // broad stretched sun streak on the wet road
  vec3 lin = alb * (0.35 + 0.75 * d) + vec3(spec) + refl * rScale + glint + streak + L2(vec3(0.7, 0.8, 0.95)) * graze * (1.0 - smoothstep(60.0, 400.0, dist)) * 0.5;
  vec3 c = pow(lin, vec3(1.0 / 2.2));
  c = mix(c, c * c * (3.0 - 2.0 * c), 0.22 * FH);                                      // FH5 grade: a touch more contrast
  c *= mix(vec3(1.0), vec3(0.985, 0.995, 1.03), FH);                                   // cool, slightly blue tarmac
  c = mix(c, vec3(0.62, 0.80, 0.95), clamp(dist / 3750.0, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

static const char* VERGE_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv; in vec3 vN; in vec3 wp;
uniform sampler2D uTex; uniform sampler2D uNoise; uniform vec3 uCam; uniform float uWet; uniform float uQ;   // uQ = graphics level 0 / 1 / 2
uniform float uForest;   // v349: 1 while the forest road is drawn -> red-brown mud road with wheel ruts and puddles (instead of grey gravel)
out vec4 o;
)GLSL" LEAF_FN R"GLSL(
void main(){
  vec4 tx = texture(uTex, vUv);
  float dist = length(uCam - wp);
  if (uForest > 1.5){   // PUDDLE WATER of the forest road (its own flat mesh; vUv.x = water depth over the mud, so the shore line is exact)
    float dep = vUv.x; float wa = smoothstep(0.0, 0.010, dep); if (wa < 0.01) discard;
    vec3 V = normalize(uCam - wp);
    vec3 Nw = normalize(vec3((texture(uNoise, wp.xz * (9.0 / 256.0)).r - 0.5) * 0.16, 1.0, (texture(uNoise, wp.xz * (9.0 / 256.0) + 0.31).g - 0.5) * 0.16));
    float fr = 0.04 + 0.96 * pow(1.0 - clamp(dot(V, Nw), 0.0, 1.0), 5.0);
    vec3 bed = mix(pow(vec3(0.34, 0.25, 0.17), vec3(2.2)), pow(vec3(0.17, 0.11, 0.07), vec3(2.2)), smoothstep(0.0, 0.09, dep));   // brown silty water: darker where it is deeper
    vec3 lin = mix(bed, pow(vec3(0.58, 0.72, 0.92), vec3(2.2)), min(fr * 0.9 + 0.10, 1.0));
    vec3 Rr = reflect(-V, Nw); float gl = pow(max(dot(Rr, SUNL), 0.0), 200.0) * 2.5;
    float dW = max(SUNL.y, 0.0);
    vec3 cw = pow(lin * (0.35 + 0.75 * dW) + vec3(1.0, 0.95, 0.85) * gl, vec3(1.0 / 2.2));
    cw = mix(cw, vec3(0.62, 0.80, 0.95), clamp(dist / 3750.0, 0.0, 1.0));
    o = vec4(cw, wa * 0.94); return;
  }
  vec3 soil = pow(tx.rgb, vec3(2.2));
  // asphalt shoulder: grey-tan gravel and dust (noise from the baked texture: 3 fetches instead of 12 sin-hashes)
  vec3 nz = vec3(0.5);
  float nzD = uQ < 0.5 ? 45.0 : (uQ > 1.5 ? 150.0 : 90.0);
  if (dist < nzD) nz = vec3(texture(uNoise, wp.xz * (5.0 / 256.0)).r, texture(uNoise, wp.xz * (31.0 / 256.0)).g, texture(uNoise, wp.xz * (1.0 / 6.0 / 256.0)).b);   // far shoulder: flat average tone, no fetches
  float gr = 0.75 + 0.3 * nz.x + 0.2 * nz.y * (1.0 - smoothstep(10.0, 50.0, dist));
  // realistic roadside: u = vUv.x runs from the tarmac edge (0) out to the meadow (1)
  float e = vUv.x;
  float fine = (dist < nzD) ? nz.y : 0.5;
  vec3 gravel = pow(vec3(0.43, 0.42, 0.39), vec3(2.2)) * gr * (0.85 + 0.3 * nz.z);
  // v393: narrow, compacted pebble shoulder immediately outside the asphalt.
  // World-space granular fields keep the stones attached to the ground while driving;
  // only three inexpensive noise reads are used and the detail fades with distance.
  float pebFine = (dist < nzD) ? texture(uNoise, wp.xz * 0.72).r : 0.5;
  float pebMid  = (dist < nzD) ? texture(uNoise, wp.xz * 0.24 + 0.37).g : 0.5;
  float pebWide = (dist < nzD) ? texture(uNoise, wp.xz * 0.075 + 0.61).b : 0.5;
  // v395: sharper, separated pebble chips rather than broad cloudy noise. The
  // high-frequency field makes small irregular stone faces; the mid field varies
  // their colour, while the broad field forms naturally sparse gravel clusters.
  float pebbleCore = smoothstep(0.60, 0.70, pebFine) * (1.0 - smoothstep(0.84, 0.94, pebFine));
  float pebbleEdge = smoothstep(0.53, 0.62, pebFine) * (1.0 - smoothstep(0.90, 0.98, pebFine));
  float pebbleShade = smoothstep(0.18, 0.84, pebMid);
  float pebblePatch = smoothstep(0.28, 0.74, pebWide);
  vec3 stoneLight = pow(vec3(0.62, 0.60, 0.55), vec3(2.2));
  vec3 stoneMid   = pow(vec3(0.43, 0.42, 0.39), vec3(2.2));
  vec3 stoneDark  = pow(vec3(0.23, 0.23, 0.21), vec3(2.2));
  vec3 stoneTone = mix(stoneDark, stoneLight, pebbleShade * 0.82 + 0.08);
  stoneTone = mix(stoneTone, stoneMid, 0.22 * (1.0 - pebblePatch));
  // Dark narrow seams around each chip create a grounded, embedded-stone look.
  gravel = mix(gravel * 0.70, stoneTone * (0.84 + 0.28 * pebblePatch), pebbleCore * 0.88);
  gravel = mix(gravel, stoneTone * 0.78, max(pebbleEdge - pebbleCore, 0.0) * 0.24);
  gravel *= 1.0 + 0.18 * step(0.84, fine) - 0.22 * step(fine, 0.14);                  // loose light chips + dark gaps
  vec3 dirt = mix(soil, pow(vec3(0.36, 0.28, 0.19), vec3(2.2)), 0.55) * (0.8 + 0.4 * nz.x);   // bare earth
  vec3 grassA = pow(vec3(0.20, 0.38, 0.10), vec3(2.2));                                      // lush, dark
  vec3 grassB = pow(vec3(0.42, 0.48, 0.17), vec3(2.2));                                      // sun-dried
  vec3 grass = mix(grassA, grassB, smoothstep(0.35, 0.8, nz.z)) * (0.62 + 0.75 * nz.x) * (0.8 + 0.4 * fine);   // clumps, blades, dry patches
  float rag = (nz.z - 0.5) * 0.12 + (nz.x - 0.5) * 0.06;                                      // small irregularities at the shoulder edge
  float gMask = 1.0 - smoothstep(0.19, 0.34, e + rag);                                        // narrow ~1 m pebble strip beside the asphalt
  float dMask = (1.0 - smoothstep(0.30, 0.70, e + rag * 1.6)) * 0.52;                         // thin dusty soil transition into natural grass
  float fRut = 0.0, fPudN = 0.5;
  vec3 fDry = vec3(0.0);
  if (uForest > 0.5){   // v349 MUD ROAD (like the reference photo): orange-brown earth, dark wet wheel ruts, grassy centre hump, loose clods, puddles in the ruts
    float ofs = (e < 0.05) ? mix(0.18, 0.55, clamp((e - 0.02) / 0.03, 0.0, 1.0)) : mix(0.55, 1.0, clamp((e - 0.05) / 0.05, 0.0, 1.0));   // 0.18 = crown of the road .. 1 = its edge
    // Layered earth: broad clay variation, compacted grit and fine granular breakup.
    fDry = pow(vec3(0.49, 0.285, 0.165), vec3(2.2)) * (0.78 + 0.42 * nz.x) * (0.90 + 0.20 * fine);
    float fPatch = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 9.0 / 256.0)).g : 0.5;
    float fMacro = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 27.0 / 256.0) + 0.17).r : 0.5;
    float fGrain = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 2.8 / 256.0)).b : 0.5;
    fDry *= 0.72 + 0.38 * fPatch + 0.18 * fMacro;
    fDry *= 0.88 + 0.24 * smoothstep(0.12, 0.88, fGrain); // fine grit and compacted soil speckle
    fDry *= 1.0 + 0.20 * step(0.88, fine) - 0.20 * step(fine, 0.10); // tiny clods and shallow pits
    // v387: layered road-surface realism: compacted longitudinal streaks, scattered grit,
    // irregular clay plates and shallow erosion marks. World-space noise keeps detail stable.
    float fMicro = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 1.35 / 256.0) + 0.37).r : 0.5;
    float fChip  = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 0.72 / 256.0) + 0.61).g : 0.5;
    float fPlate = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 5.5 / 256.0) + 0.23).b : 0.5;
    float compact = smoothstep(0.28, 0.78, fPatch * 0.62 + fPlate * 0.38);
    float grit = smoothstep(0.70, 0.94, fChip) * (1.0 - smoothstep(0.94, 0.995, fChip));
    float clayFlake = smoothstep(0.72, 0.92, fPlate) * (1.0 - smoothstep(0.92, 0.99, fPlate));
    fDry *= 0.90 + 0.18 * compact + 0.12 * grit - 0.08 * clayFlake;
    vec3 fWet = pow(vec3(0.255, 0.145, 0.082), vec3(2.2)) * (0.78 + 0.38 * nz.y);
    // Two irregular compacted wheel lanes with damp edges; keep the centre crown lighter.
    float laneNoise = (fPatch - 0.5) * 0.09 + (nz.z - 0.5) * 0.045;
    fRut = (1.0 - smoothstep(0.075, 0.235, abs(ofs - (0.58 + laneNoise)))) * (0.62 + 0.38 * smoothstep(0.20, 0.68, nz.z + 0.25 * (fPatch - 0.5)));
    // Subtle long compacted streaks inside each tyre lane, broken up by natural soil variation.
    float rutCore = 1.0 - smoothstep(0.025, 0.115, abs(ofs - (0.58 + laneNoise)));
    float rutStreak = smoothstep(0.34, 0.76, fMicro * 0.65 + fPlate * 0.35);
    fDry = mix(fDry, fDry * (0.82 + 0.12 * rutStreak), rutCore * 0.38);
    float rutEdge = (1.0 - smoothstep(0.18, 0.34, abs(ofs - (0.58 + laneNoise)))) * smoothstep(0.19, 0.30, abs(ofs - (0.58 + laneNoise)));
    fDry = mix(fDry, fDry * 0.78, rutEdge * 0.42); // raised, drier mud berm beside each tyre rut
    // Small exposed stones and clay clumps are strongest on the raised centre and road shoulders.
    float pebble = grit * (1.0 - fRut) * smoothstep(0.30, 0.62, ofs);
    fDry = mix(fDry, fDry * 1.22 + vec3(0.010, 0.008, 0.005), pebble * 0.24);
    gravel = mix(fDry, fWet, fRut * 0.84);
    dirt = mix(dirt, fDry * 0.92, 0.75);
    float hump = (1.0 - smoothstep(0.26, 0.38, ofs)) * smoothstep(0.52, 0.72, nz.z + 0.25 * (nz.x - 0.5));   // grass tufts along the crown
    gravel = mix(gravel, grass * 0.85, hump * 0.75);
    gMask = 1.0 - smoothstep(0.30, 0.50, e + rag);                                                // the mud runs a bit further into the verge
    float pn = (dist < nzD) ? texture(uNoise, wp.xz * (1.0 / 12.0 / 256.0)).r : 0.5;
    fPudN = pn * 0.6 + nz.z * 0.4;
  }
  vec3 alb = mix(grass, dirt, dMask);
  alb = mix(alb, gravel, gMask);
  float fPud = 0.0;
  if (uForest > 0.5){
    float th = 0.57 - 0.14 * uWet;
    fPud = 0.0;                                                                                  // puddles are real water geometry now (uForest = 2 pass)
    alb = mix(alb, pow(vec3(0.20, 0.12, 0.07), vec3(2.2)), smoothstep(0.108, 0.070, wp.y) * 0.75);   // wet, dark mud in the trenches and puddle bowls
  }
  if (uForest < 0.5) alb *= mix(0.74, 1.0, smoothstep(0.08, 0.30, e));                                           // dust / oil darkening right at the edge of the asphalt
  alb *= mix(1.0, 0.62, uWet);                                                          // wet shoulder
  {   // fallen leaves on the shoulder: clustered, densest at the tarmac edge, two sizes
    float clus = texture(uNoise, wp.xz * (1.0 / 23.0 / 256.0)).r, tone = texture(uNoise, wp.xz * (1.0 / 61.0 / 256.0)).g;
    float cl = smoothstep(0.48, 0.74, clus);
    float dens = (0.02 + 0.95 * cl) * (1.0 - 0.55 * smoothstep(0.2, 0.9, e));
    if (dist < 80.0){
      vec3 c1 = vec3(0.0), c2 = vec3(0.0); float fade = 1.0 - smoothstep(50.0, 80.0, dist);
      float a1 = leafLayer(wp.xz, 0.8, vec2(71.0, 13.0), dens, dist, tone, 1.0, c1) * fade;
      float a2 = 0.0; if (dist < 40.0) a2 = leafLayer(wp.xz + 0.27, 0.5, vec2(190.0, 77.0), dens * 0.8, dist, tone, 0.62, c2) * fade;
      alb = mix(alb, c1, a1); alb = mix(alb, c2, a2);
    }
    alb = mix(alb, vec3(0.20, 0.10, 0.04), smoothstep(45.0, 90.0, dist) * dens * 0.22);
  }
  vec3 N = normalize(vN);
  float d = max(dot(N, SUNL), 0.0);
  vec3 lin = alb;
  float aOut = tx.a;
  vec3 glintF = vec3(0.0);
  if (uForest > 0.5){
    vec3 V = normalize(uCam - wp);
    float fr = 0.06 + 0.94 * pow(1.0 - clamp(V.y, 0.0, 1.0), 4.0);
    vec3 puddC = mix(pow(vec3(0.40, 0.29, 0.21), vec3(2.2)), pow(vec3(0.58, 0.72, 0.92), vec3(2.2)), 0.35 + 0.55 * fr);   // brown water that mirrors the sky
    lin = mix(lin, puddC / (0.35 + 0.75 * d + 0.001), fPud * 0.92);
    vec3 Rr = reflect(-V, vec3(0.0, 1.0, 0.0));
    glintF = vec3(1.0, 0.95, 0.85) * pow(max(dot(Rr, SUNL), 0.0), 220.0) * fPud * 2.5;
    aOut = max(aOut, 1.0 - smoothstep(0.10, 0.14, e));                                            // the carriageway itself is fully opaque
  }
  vec3 c = pow(lin * (0.35 + 0.75 * d) + glintF, vec3(1.0 / 2.2));
  c = mix(c, vec3(0.62, 0.80, 0.95), clamp(dist / 3750.0, 0.0, 1.0));
  o = vec4(c, aOut);
}
)GLSL";

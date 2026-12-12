// Sunny Drift - OpenGL ES 3 rendering of the river (carved bed + water) and the concrete road bridges (see river.h / bridge.h).
//  draw order = HTML: river bed -> roads -> bridge deck / beams / rails / posts (opaque) -> water -> dirt + road-blend overlays (blended)
#pragma once
#include <GLES3/gl3.h>
#include <cstring>
#include "bridge.h"
#include "terrain_drawn.h"
#include "quality.h"
#include "grass_tex.h"       // HTML grass texture (blades + patches) painted on the CPU
#include "road_render.h"
#include "water_glsl.h"

namespace BridgeGL {

static const char* TER_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec3 c; layout(location=2) in vec3 n;
uniform mat4 uVP; out vec3 vC0; out vec3 vN0; out vec3 wp;
void main(){ vC0 = c; vN0 = n; wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* TER_FS = R"GLSL(#version 300 es
precision highp float;
in vec3 vC0; in vec3 vN0; in vec3 wp; uniform float uBake; uniform vec4 uBakeBox; uniform sampler2D uBakeC; uniform sampler2D uBakeN;   // uBake = 1: colour + normal come from the baked full-resolution ground texture (the mesh is thinned)
uniform vec3 uCam; uniform sampler2D uGrass; uniform sampler2D uSoil; uniform float uTime; uniform float uWet; out vec4 o;
uniform vec4 uAlp;       // x = alpenglow strength, y = snow-patch + glacier amount, z/w = unused
uniform vec3 uAlpCol;    // alpenglow colour (pink at sunrise, orange at sunset)
uniform vec3 uSunW;      // real sun direction (world)
uniform float uSoilAmt;  // Settings > Graphics > Soil texture: 0 .. 2
uniform float uTL;       // Valley texture economy: 1 = full detail, 0.5 = lite (detail ranges shrink, fewer texture / noise reads per pixel)
uniform float uMQ;       // Settings > Graphics level for the mountains: 0 Low (cheap), 1 Normal, 2 High
float RL(){ return 0.4 + 0.6*uTL; }                                               // softer range factor for the far layers (rock / macro colour)
float h21(vec2 p){ vec3 p3 = fract(vec3(p.xyx)*0.1031); p3 += dot(p3, p3.yzx + 33.33); return fract((p3.x + p3.y)*p3.z); }   // sin-free hash: pure ALU, cheaper on mobile GPUs
float vn(vec2 p){ vec2 i = floor(p), f = fract(p); f = f*f*(3.0 - 2.0*f);
  return mix(mix(h21(i), h21(i + vec2(1,0)), f.x), mix(h21(i + vec2(0,1)), h21(i + vec2(1,1)), f.x), f.y); }
float fbm2(vec2 p){ return vn(p)*0.667 + vn(p*2.03)*0.333; }                                   // cheap 2-octave noise
float fbm3(vec2 p){ return vn(p)*0.571 + vn(p*2.03)*0.286 + vn(p*4.12)*0.143; }               // 3-octave noise
void main(){
  vec3 vC = vC0; vec3 vN = vN0;
  if (uBake > 0.5){ vec2 bq = (wp.xz - uBakeBox.xy) * uBakeBox.zw; vC = texture(uBakeC, bq).rgb; vec2 bn = texture(uBakeN, bq).rg * 2.0 - 1.0; vN = vec3(bn.x, sqrt(max(0.0, 1.0 - dot(bn, bn))), bn.y); }
  float dist = length(uCam - wp);
  float near = 1.0 - smoothstep(60.0, 420.0, dist);
  vec2 q = wp.xz; vec2 dqx = dFdx(q), dqy = dFdy(q);                              // v505: screen derivatives taken in uniform flow (textureGrad inside branches)
  vec3 N = normalize(vN);
  float slope = 1.0 - clamp(N.y, 0.0, 1.0);
  float flatG = 1.0 - smoothstep(0.25, 0.6, slope);                                  // 1 on grass, 0 on steep rock
  float h0 = 0.5;
  // ---- fine relief + blade glitter: only within ~150 m (the expensive part is skipped for everything far away) ----
  float nearB = 0.0;
  if (dist < 90.0*uTL){
    float e = 0.35; h0 = fbm2(q*0.9); float hx = fbm2((q + vec2(e, 0.0))*0.9), hz = fbm2((q + vec2(0.0, e))*0.9);
    N = normalize(N + vec3(h0 - hx, 0.0, h0 - hz) * (1.6*near));
    nearB = (1.0 - smoothstep(12.0*uTL, 85.0*uTL, dist)) * flatG;
    if (nearB > 0.02){ float b1 = vn(q*17.0), b2 = vn(q*17.0 + vec2(7.3, 2.1));
      N = normalize(N + vec3(b1 - 0.5, 0.0, b2 - 0.5)*1.5*nearB); }                    // every blade leans a different way
  }
  // ---- mountain rock relief (Normal / High): ridged noise bends the normal on steep faces, so cliffs read as broken rock instead of smooth low-poly planes; fades far away (no shimmer) ----
  float rockK = 0.0, rockV = 0.5;
  if (uMQ > 0.5 && wp.y > 60.0 && dist > 90.0 && dist < 3200.0){
    rockK = smoothstep(0.16, 0.42, slope) * smoothstep(60.0, 150.0, wp.y) * (1.0 - smoothstep(1800.0, 3200.0, dist));
    if (rockK > 0.01){
      vec2 rp = wp.xz*0.055 + vec2(wp.y*0.11, -wp.y*0.07); const float e = 0.12;
      float r0 = 1.0 - abs(2.0*vn(rp) - 1.0), rx = 1.0 - abs(2.0*vn(rp + vec2(e, 0.0)) - 1.0), rz = 1.0 - abs(2.0*vn(rp + vec2(0.0, e)) - 1.0);
      if (uMQ > 1.5 && uTL > 0.7){ vec2 rp2 = rp*2.7 + 5.0; r0 += 0.5*(1.0 - abs(2.0*vn(rp2) - 1.0)); rx += 0.5*(1.0 - abs(2.0*vn(rp2 + vec2(e*2.7, 0.0)) - 1.0)); rz += 0.5*(1.0 - abs(2.0*vn(rp2 + vec2(0.0, e*2.7)) - 1.0)); }
      N = normalize(N + vec3(r0 - rx, 0.0, r0 - rz) * (2.2 + 1.2*(uMQ - 1.0)) * rockK);
      rockV = r0 * (uMQ > 1.5 ? 0.667 : 1.0);
    }
  }
  vec3 L = SUNL;
  float m1 = fbm3(q*0.045), m2 = (dist < 120.0*uTL) ? fbm2(q*0.35) : 0.5, m3 = (dist < 70.0*uTL) ? vn(q*3.1) : 0.5;
  mediump vec3 col = vC * (0.82 + 0.36*m1) * (0.92 + 0.16*m2) * (0.95 + 0.10*mix(0.5, m3, near));
  // ---- wind: gusts travel across the meadow as slow soft waves, with a faster ripple on top (0..1; 0.5 = calm). Only computed within ~450 m ----
  const vec2 WD = vec2(0.85, 0.53);
  float wv = 0.5;
  if (dist < 120.0*uTL && flatG > 0.02){
    float gust = fbm2(q*0.03 - WD*uTime*2.2);
    float rip = sin(dot(q, WD)*0.6 - uTime*2.6 + fbm2(q*0.11)*5.0)*0.5 + 0.5;
    wv = mix(0.5, gust*0.65 + rip*0.35, 1.0 - smoothstep(60.0*uTL, 120.0*uTL, dist));
  }
  vec2 wo = WD*(wv - 0.5)*0.01;                                                     // blades bend with the wind: the fine blade pattern leans / shimmers
  mediump vec3 gt = texture(uGrass, wp.xz*0.25).rgb * (0.72 + 0.56*texture(uGrass, wp.xz*0.0137 + 0.37).g);
  float nearD = 1.0 - smoothstep(10.0*uTL, 70.0*uTL, dist);
  if (nearD > 0.01) gt *= mix(vec3(1.0), texture(uGrass, wp.xz*1.13 + 0.5).rgb*1.22, 0.60*nearD);   // 4x finer blade tile close up
  {   // close up: individual SMALL blades (two rotated, finer samples of the blade tile, ~0.2 - 0.35 m per tile, only their light / dark pattern so the colour stays)
    float nearF = 1.0 - smoothstep(4.0*uTL, 32.0*uTL, dist);
    if (nearF > 0.01){
      const vec3 lw = vec3(0.299, 0.587, 0.114);
      float v = dot(texture(uGrass, wp.xz*4.3 + 0.21 + wo).rgb, lw) * dot(texture(uGrass, vec2(wp.z, -wp.x)*2.9 + 0.63 - wo).rgb, lw) / 0.37;
      gt *= mix(1.0, clamp(v, 0.35, 1.7), 0.60*nearF);
    }
  }
  float sw = 0.5;
  if (dist < 170.0*uTL){
    sw = fbm2(q*vec2(0.11, 0.045) + vec2(3.1, 8.7));                                 // long wind swaths: flattened grass is lighter / yellower
    col *= mix(vec3(0.93, 0.95, 0.86), vec3(1.12, 1.08, 0.82), smoothstep(0.35, 0.68, sw));
    col = mix(col, col*vec3(1.10, 0.98, 0.72), clamp((m1 - 0.52)*1.6, 0.0, 0.5));
  }
  float gk = (1.0 - smoothstep(0.55, 0.75, dot(vC, vec3(0.299,0.587,0.114)))) * smoothstep(-0.03, 0.02, vC.g - vC.r);   // no grass texture on snow / rock
  col *= mix(vec3(1.0), gt*1.08, (1.0 - smoothstep(0.25, 0.6, slope)) * gk);
  // ---- realistic mountain rock: side-projected stone grain, warped strata, dark fissures, moss on ledges ----
  {
    vec3 gN = normalize(vN); vec3 px = dFdx(wp), py = dFdy(wp);
    float lumV = dot(vC, vec3(0.299, 0.587, 0.114));
    float rk = smoothstep(0.18, 0.46, slope) * smoothstep(18.0, 55.0, wp.y) * (1.0 - smoothstep(0.62, 0.78, lumV)) * (1.0 - smoothstep(1100.0*RL(), 1800.0*RL(), dist));   // steep, high, not snow
    if (rk > 0.01){
      bool xs = abs(gN.x) > abs(gN.z);                                               // project along the face: no stretched texture on cliffs
      vec2 ru = xs ? wp.zy : wp.xy, rx = xs ? px.zy : px.xy, ry = xs ? py.zy : py.xy;
      const vec3 lw = vec3(0.299, 0.587, 0.114);
      float big = dot(textureGrad(uSoil, ru*0.021, rx*0.021, ry*0.021).rgb, lw);       // large boulders / blocks
      float mid = (dist < 280.0*uTL) ? dot(textureGrad(uSoil, ru*0.11 + 0.37, rx*0.11, ry*0.11).rgb, lw) : 0.49;   // stone grain close up
      float wrp = vn(wp.xz*0.021)*9.0 + vn(wp.xz*0.083)*2.5;
      float bed = vn(vec2((wp.y + wrp)*0.19, 3.7)), thinB = vn(vec2((wp.y + wrp)*0.71, 11.3));
      float lod = 1.0 - smoothstep(500.0*RL(), 1300.0*RL(), dist);
      mediump vec3 stone = mix(vec3(0.30, 0.29, 0.275), vec3(0.47, 0.43, 0.365), smoothstep(0.25, 0.75, bed));    // grey granite <-> warm sandstone beds
      stone *= mix(1.0, 0.84 + 0.32*thinB, lod);
      stone *= clamp(1.0 + (big - 0.49)*1.9, 0.62, 1.38) * clamp(1.0 + (mid - 0.49)*1.4, 0.70, 1.30);
      float fis = 1.0 - smoothstep(0.0, 0.07, abs(vn(vec2(ru.x*0.16 + vn(ru*0.09)*2.0, ru.y*0.035)) - 0.5));   // near-vertical fissures
      stone *= 1.0 - 0.38*fis*lod;
      float moss = smoothstep(0.52, 0.74, vn(wp.xz*0.047 + 17.0) + (big - 0.49)*0.5) * (1.0 - smoothstep(0.30, 0.55, slope)) * (1.0 - smoothstep(170.0, 330.0, wp.y));
      stone = mix(stone, vec3(0.17, 0.24, 0.09)*(0.7 + 0.6*mid), moss*0.8);
      {   // moss cushions + hanging creepers with small leaves (below ~330 m; leaves only close enough to be resolved, so no shimmer)
        float green = 1.0 - smoothstep(200.0, 330.0, wp.y);
        if (green > 0.01){
          float mp = vn(ru*0.13 + 41.0)*0.65 + vn(ru*0.47 + 3.0)*0.35;
          float cush = smoothstep(0.54, 0.70, mp + (mid - 0.49)*0.45) * green * (1.0 - smoothstep(600.0*RL(), 1200.0*RL(), dist));
          float fz = (dist < 160.0*uTL) ? vn(ru*3.3) : 0.5;
          stone = mix(stone, mix(vec3(0.11, 0.17, 0.045), vec3(0.27, 0.35, 0.09), fz) * (0.75 + 0.5*mid), cush*0.88);
          float patch1 = smoothstep(0.50, 0.68, vn(ru*vec2(0.085, 0.045) + 77.0)) * green;                    // where creepers grow
          if (patch1 > 0.01 && dist < 350.0*uTL){
            float sx = ru.x*0.55 + (vn(ru*vec2(0.30, 0.22)) - 0.5)*1.8;
            float strand = 1.0 - smoothstep(0.22, 0.50, abs(fract(sx) - 0.5));
            float hang = smoothstep(0.32, 0.55, vn(vec2(floor(sx)*7.31, ru.y*0.11)));                           // strands of different lengths
            float vine = strand * hang * patch1;
            float lf = 1.0 - smoothstep(60.0, 120.0, dist);
            vec2 lg = ru*1.9 + vec2(vn(ru*1.7), vn(ru*1.7 + 9.0)); vec2 li = floor(lg), lq = fract(lg) - 0.5;
            float r1 = h21(li + 2.3), r2 = h21(li + 8.9); lq -= (vec2(r1, r2) - 0.5)*0.35;
            float ang = r1*6.2831853; lq = vec2(cos(ang)*lq.x + sin(ang)*lq.y, -sin(ang)*lq.x + cos(ang)*lq.y);
            float leaf = 1.0 - smoothstep(0.36, 0.50, length(lq*vec2(1.0, 1.5)));
            vec3 lc = mix(vec3(0.12, 0.24, 0.05), vec3(0.36, 0.48, 0.12), r2) * (1.0 + 0.30*(1.0 - smoothstep(0.0, 0.05, abs(lq.y))));
            float cover = clamp(vine*1.7, 0.0, 1.0) * (1.0 - smoothstep(250.0, 350.0, dist));
            stone *= 1.0 - 0.30*cover;                                                                          // shade behind the foliage
            stone = mix(stone, lc, cover * mix(0.55, leaf*step(0.18, r2 + vine*0.5), lf));
          }
        }
      }
      col = mix(col, stone, rk*0.82);
    }
  }
  // ---- v322 realistic ground: macro colour drift + bare damp soil showing through the sward (thin patches, slopes, tracks of worn earth), pebbles, wet sheen ----
  float soilK = 0.0, mAO = 1.0;                                                      // v506: micro ambient occlusion / contact shadow from the soil relief
  {
    float grassOn = gk * (1.0 - smoothstep(0.55, 0.80, slope));
    float macro = 0.5, macro2 = 0.5;
    if (dist < 500.0*RL()){                                                              // v330 light: macro colour only within 500 m, soil within 200 m
      macro = vn(q*0.0065 + vec2(11.0, 4.0))*0.65 + vn(q*0.0131 + vec2(3.0, 8.0))*0.35; macro2 = vn(q*0.021 + vec2(2.0, 19.0));
      col *= mix(vec3(1.0), mix(vec3(0.84, 0.90, 0.70), vec3(1.10, 1.04, 0.80), smoothstep(0.30, 0.70, macro)), 0.65 * grassOn * (1.0 - smoothstep(300.0*RL(), 500.0*RL(), dist)));   // lush green <-> dry olive drifts
      col *= 1.0 - 0.14 * smoothstep(0.55, 0.80, macro2) * grassOn * (1.0 - smoothstep(300.0*RL(), 500.0*RL(), dist));
    }
    // v512 regions: the land changes from place to place (lush / dry / stony), with ragged borders
    vec2 rw = q + 90.0*vec2(vn(q*0.011), vn(q*0.011 + 19.0));
    float moist = vn(rw*0.0042 + vec2(7.0, 3.0))*0.72 + vn(rw*0.0125 + 31.0)*0.28;
    float stony = vn(rw*0.0058 + vec2(63.0, 41.0))*0.72 + vn(rw*0.019 + 5.0)*0.28;
    float lush = smoothstep(0.56, 0.74, moist), arid = 1.0 - smoothstep(0.26, 0.44, moist), rocky = smoothstep(0.60, 0.76, stony) * (1.0 - 0.6*lush);
    float regK = flatG * gk;
    col *= mix(vec3(1.0), vec3(0.70, 0.88, 0.66), lush * regK);                      // damp: deep green
    col *= mix(vec3(1.0), vec3(1.30, 1.08, 0.68), arid * regK);                      // dry: straw yellow
    float bare = smoothstep(0.60 + 0.10*lush - 0.12*arid, 0.72 + 0.10*lush - 0.12*arid, fbm3(q*0.017 + vec2(51.0, 13.0)) + 0.10*(vn(q*0.19 + 4.0) - 0.5));   // large, irregular open-earth areas (same field near + far)
    if (dist < 240.0*RL()){
      float thin = fbm2(q*0.11 + vec2(7.0, 23.0)) * 0.7 + vn(q*0.9) * 0.3;
      float sMask = smoothstep(0.50, 0.68, thin) * flatG                                // sparse grass -> earth patches
                  + smoothstep(0.14, 0.30, slope) * (1.0 - smoothstep(0.42, 0.62, slope)) * smoothstep(0.35, 0.65, vn(q*0.35)) * 0.85   // earth breaks through on slopes
                  + bare * flatG * 0.90;
      sMask = clamp(sMask, 0.0, 1.0) * gk * (1.0 - smoothstep(150.0*RL(), 240.0*RL(), dist));
      if (sMask > 0.01){
        // graphics level: qk = how far the soil detail reaches (Low 0.5x, Normal 1x, High 1.4x); Low also skips the crack cells, grit, height blend and bump
        float mqS = min(uMQ, 0.4);   /* cheap path on every level: keeps colour variation, two soil texture samples, humus ring and pebbles, drops the costly crack cells / grit / bump / height-blend layers */ float qk = 0.5 * (0.30 + 0.70*uTL); float sAmt = uSoilAmt;
        float cr = (dist < 50.0*qk) ? vn(q*6.0) : 0.5, fn = (dist < 50.0*qk) ? vn(q*28.0) : 0.5;
        float sr1 = vn(q*0.0024 + vec2(21.0, 8.0))*0.65 + vn(q*0.0061 + vec2(5.0, 33.0))*0.35, sr2 = vn(q*0.0031 + vec2(40.0, 2.0))*0.75 + vn(q*0.011 + vec2(8.0, 3.0))*0.25;   // v348 regional soil
        float nb = vn(q*0.045 + vec2(3.0, 71.0)) - 0.5, nf = vn(q*0.19 + vec2(55.0, 9.0)) - 0.5;   // v581: ragged natural borders - the soils interfinger instead of meeting along one smooth line
        sr1 += 0.13*nb + 0.07*nf; sr2 += 0.11*nb - 0.08*nf;
        mediump vec3 dry = mix(vec3(0.265, 0.232, 0.188), vec3(0.325, 0.248, 0.168), smoothstep(0.10, 0.80, sr1));   // grey-brown silt <-> tan loam
        dry = mix(dry, vec3(0.335, 0.190, 0.128), smoothstep(0.40, 0.90, sr2)*0.65);                        // red clay
        dry = mix(dry, vec3(0.200, 0.160, 0.112), (1.0 - smoothstep(0.10, 0.60, sr2))*0.18);               // dry humus (lighter, less dark)
        dry = mix(dry, vec3(0.425, 0.360, 0.255), smoothstep(0.48, 0.96, sr1)*0.55);                         // pale sandy soil
        dry = mix(dry, vec3(0.50, 0.42, 0.31), 0.32) * 1.14;                                              // dry, dusty, sun-baked earth: paler and less saturated
        mediump vec3 dmp = dry*0.80;
        mediump vec3 soil = mix(dry, dmp, clamp(uWet * (0.55 + 0.45 * smoothstep(0.35, 0.8, macro2)), 0.0, 1.0) * 0.2);   // stays dry: only a faint darkening in rain
        soil *= 0.82 + 0.30 * cr; soil *= 0.90 + 0.20 * fn;
        {   // v505 real soil texture: two differently scaled / rotated samples (no visible tiling), finer clods + pebbles close up, grit on High
          float sd = 1.0 - smoothstep(70.0*qk, 130.0*qk, dist);
          vec3 sA = textureGrad(uSoil, q*0.27, dqx*0.27, dqy*0.27).rgb, sB = textureGrad(uSoil, vec2(q.y, -q.x)*0.0931 + 0.41, vec2(dqx.y, -dqx.x)*0.0931, vec2(dqy.y, -dqy.x)*0.0931).rgb;
          soil *= mix(vec3(1.0), clamp(sA*sB*4.0, 0.0, 2.4), clamp(0.90*sd*sAmt, 0.0, 1.8));
          if (dist < 45.0*qk && mqS > 0.5){ float fnr = 1.0 - smoothstep(20.0*qk, 45.0*qk, dist); vec3 sC = textureGrad(uSoil, q*1.7 + 0.77, dqx*1.7, dqy*1.7).rgb; soil *= mix(vec3(1.0), clamp(sC*2.1, 0.0, 2.2), clamp(0.95*fnr*sAmt, 0.0, 1.9)); }
          if (dist < 14.0 && mqS > 1.5){ float fnh = 1.0 - smoothstep(6.0, 14.0, dist); float sD = textureGrad(uSoil, q*6.3 + 0.19, dqx*6.3, dqy*6.3).g; soil *= mix(1.0, clamp(sD*2.0, 0.3, 1.8), clamp(0.55*fnh*sAmt, 0.0, 1.1)); }
        }
        // v504 realistic earth: broad mottling, sun-baked cracked plates (cellular cracks, only when dry), sand grit, dark crevice occlusion and damp-mud darkening
        if (dist < 34.0*qk){
          float fadeD = 1.0 - smoothstep(17.0*qk, 34.0*qk, dist);
          soil *= mix(1.0, 0.88 + 0.24 * vn(q * 0.8 + vec2(5.0, 17.0)) + 0.09 * (vn(q * 2.1 + 3.0) - 0.5), fadeD);                 // large damp / dry blotches
          float d1 = 8.0, d2 = 8.0, plate = 0.5; vec2 qw = q + 0.35 * vec2(vn(q * 1.3), vn(q * 1.3 + 8.0)); vec2 cg = qw * 0.85 + vec2(3.7, 9.1), ci = floor(cg), cf = fract(cg);
          if (mqS > 0.5) for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++){
            vec2 g = vec2(float(i), float(j)); vec2 cid = ci + g;
            float dd = length(g + vec2(h21(cid + 1.7), h21(cid + 9.3)) - cf);
            if (dd < d1){ d2 = d1; d1 = dd; plate = h21(cid + 4.1); } else if (dd < d2) d2 = dd;
          }
          float dryK = (1.0 - clamp(uWet * 1.5, 0.0, 1.0)) * (1.0 - 0.8 * smoothstep(0.66, 0.80, sr1));
          float crk = (1.0 - smoothstep(0.006, 0.035 + 0.03 * fn, d2 - d1)) * dryK * fadeD * smoothstep(0.38, 0.62, vn(q * 2.7 + vec2(1.0, 6.0))) * step(0.5, mqS);                                      // hairline cracks between the plates
          soil *= 0.95 + 0.10 * plate;                                                                                           // every plate a slightly different tone
          soil *= 1.0 + 0.10 * dryK * smoothstep(0.10, 0.45, d2 - d1) * fadeD;                                                    // plate centres dry out lighter
          soil = mix(soil, soil * vec3(0.62, 0.58, 0.54), crk);
          if (dist < 18.0*qk && mqS > 0.5){ float grit = vn(q * 85.0), grit2 = vn(q * 150.0); soil *= 0.90 + 0.20 * grit; soil = mix(soil, soil * 1.45 + 0.02, smoothstep(0.80, 0.90, grit2) * 0.7); }   // sand grains + bright quartz specks
          soil *= 1.0 - 0.03 * uWet * smoothstep(0.35, 0.8, vn(q * 0.45 + 2.0));                                                  // wet patches turn dark brown
          N = normalize(N + vec3(plate - 0.5, 0.0, h21(ci + 7.7) - 0.5) * 0.35 * dryK * fadeD * (1.0 - crk) * step(0.5, mqS));   // plates tilt a little: they catch the sun differently
        }
        float peb = (dist < 35.0*qk) ? step(0.90, h21(floor(q*14.0))) * (1.0 - smoothstep(0.0, 1.0, length(fract(q*14.0) - 0.5) * 3.2)) : 0.0;   // small stones
        soil = mix(soil, vec3(0.42, 0.40, 0.36) * (0.8 + 0.4 * fn), peb * 0.8);
        // v507 height blend: earth fills the gaps between the blades first, tall tufts and high clods poke through the border
        float hMix = 0.0;
        if (dist < 70.0*qk && mqS > 0.5){
          float hS = textureGrad(uSoil, q*1.7 + 0.77, dqx*1.7, dqy*1.7).a;
          float hG = dot(textureGrad(uGrass, wp.xz*1.13 + 0.5, dqx*1.13, dqy*1.13).rgb, vec3(0.299, 0.587, 0.114));
          hMix = ((hS - 0.5) * 0.55 - (hG - 0.40) * 1.30) * (1.0 - smoothstep(35.0*qk, 70.0*qk, dist));
        }
        float edgeM = smoothstep(0.08, 0.58, sMask + 0.25 * (fn - 0.5) + hMix) * smoothstep(0.0, 0.15, sMask);
        col = mix(col, col * vec3(1.14, 0.99, 0.70), smoothstep(0.02, 0.35, sMask) * 0.75);   // grass thins out dry / straw coloured next to bare earth
        soil *= mix(vec3(0.95, 0.94, 0.88), vec3(1.0), smoothstep(0.25, 0.95, edgeM));        // damp humus ring where the roots still hold the earth
        col = mix(col, soil, edgeM);
        soilK = edgeM * (1.0 - peb);
        if (dist < 50.0*qk) N = normalize(N + vec3(cr - vn(q*6.0 + vec2(0.1, 0.0)), 0.0, cr - vn(q*6.0 + vec2(0.0, 0.1))) * 2.4 * soilK * (1.0 - smoothstep(20.0*qk, 50.0*qk, dist)));   // crumbly clods
        if (dist < 45.0*qk && mqS > 0.5){   // v505/v506 bump from the soil texture height (clods, pebbles, cracks catch the sun) + contact shadows on the side away from the sun
          vec2 uvb = q*1.7 + 0.77; float fb = 1.0 - smoothstep(18.0*qk, 45.0*qk, dist);
          float hb0 = textureGrad(uSoil, uvb, dqx*1.7, dqy*1.7).a, hbx = textureGrad(uSoil, uvb + vec2(0.004, 0.0), dqx*1.7, dqy*1.7).a, hbz = textureGrad(uSoil, uvb + vec2(0.0, 0.004), dqx*1.7, dqy*1.7).a;
          N = normalize(N + vec3(hb0 - hbx, 0.0, hb0 - hbz) * 16.0 * sAmt * soilK * fb);
          vec2 sdir = normalize(L.xz + vec2(1e-4)); float hsn = textureGrad(uSoil, uvb + sdir*0.014, dqx*1.7, dqy*1.7).a;
          mAO *= 1.0 - 0.60 * min(sAmt, 1.4) * smoothstep(0.015, 0.16, hsn - hb0) * soilK * fb;                          // a higher clod toward the sun shades this spot
          mAO *= 1.0 - 0.35 * min(sAmt, 1.4) * (1.0 - smoothstep(0.30, 0.55, hb0)) * soilK * fb;                                    // low spots (crevices, between clods) are darker
        }
      }
    }
    col = mix(col, vec3(0.31, 0.245, 0.165) * (0.85 + 0.30*macro2), bare * flatG * gk * smoothstep(200.0*RL(), 320.0*RL(), dist) * (1.0 - smoothstep(900.0, 1500.0, dist)) * 0.65);   // far: the open-earth areas stay visible
    {   // stony ground: gravel and loose rock in clumps; individual stones close up, an averaged tone far away
      float clump = smoothstep(0.42, 0.66, fbm2(q*0.07 + 77.0));
      float st = (dist < 90.0*uTL) ? mix(smoothstep(0.52, 0.70, vn(q*2.7 + 11.0)), 0.40, smoothstep(40.0*uTL, 90.0*uTL, dist)) : 0.40;
      float tone = (dist < 90.0*uTL) ? vn(q*9.0) : 0.5;
      col = mix(col, vec3(0.40, 0.375, 0.33) * (0.75 + 0.50*tone), rocky * clump * st * regK);
    }
    col *= 1.0 - 0.16 * uWet * grassOn;                                                // damp grass is a touch darker
  }
  col *= 1.0 + (wv - 0.5)*0.34*flatG*gk*vec3(1.0, 1.04, 0.86);                       // where a gust bends the blades the field turns lighter / silvery, in the lulls darker
  if (false && dist < 80.0){                                                          // wildflowers DISABLED: meadow clumps of small 5-petal flowers, grass only
    float gm = flatG * gk * (1.0 - smoothstep(150.0, 260.0, wp.y));
    float pn = fbm3(q*0.028 + vec2(5.0, 9.0))*0.8 + fbm2(q*0.30)*0.2;                    // ragged, irregular drifts
    float dens = max(smoothstep(0.50, 0.74, pn), 0.05*smoothstep(0.40, 0.55, pn)) * gm;  // dense in drifts, a few strays elsewhere
    if (dens > 0.01){
      vec2 pc = floor(q*0.035);
      float s1 = h21(pc + 4.7), s2 = h21(pc + 13.3);
      vec3 cY = vec3(0.98, 0.78, 0.08), cW = vec3(0.96, 0.96, 0.92), cP = vec3(0.50, 0.24, 0.78), cB = vec3(0.34, 0.36, 0.86);
      vec3 sp1 = s1 < 0.42 ? cY : (s1 < 0.74 ? cW : cP);                                // main species of this drift
      vec3 sp2 = s2 < 0.35 ? cY : (s2 < 0.65 ? cW : (s2 < 0.85 ? cP : cB));             // second species mixed in
      float fade = 1.0 - smoothstep(28.0, 62.0, dist);
      float cover = 0.0;
      if (fade > 0.01){
        vec3 fcol = vec3(0.0); float fa = 0.0;
        for (int L = 0; L < 2; L++){
          float cs = (L == 0) ? 0.32 : 0.85, Rr = (L == 0) ? 0.055 : 0.10;
          vec2 g = (q + WD*(wv - 0.5)*0.016 + WD*sin(uTime*2.3 + q.x*0.9 + q.y*0.7)*0.0024*(0.5 + wv))/cs, id = floor(g), f = fract(g) - 0.5;   // flowers sway in the gusts

          vec2 off = (vec2(h21(id + 3.1 + float(L)*5.0), h21(id + 7.7 + float(L)*5.0)) - 0.5)*0.6;
          float hs = h21(id + 1.3 + float(L)*9.0);
          float has = step(1.0 - dens*(L == 0 ? 0.85 : 0.5), hs);
          if (has > 0.5){
            vec2 dv = (f - off)*cs; float d = length(dv);
            float R = Rr*(0.7 + 0.6*h21(id + 2.2));
            float ang = (dist < 45.0) ? atan(dv.y, dv.x) : 0.0;
            float rr = d / (1.0 + ((dist < 45.0) ? 0.28*cos(5.0*ang + hs*6.0) : 0.0));  // 5 petals up close
            float pet = smoothstep(R, R*0.72, rr);
            vec3 pc2 = (h21(id + 9.1) < 0.7) ? ((L == 0) ? sp1 : sp2) : ((L == 0) ? sp2 : sp1);
            pc2 *= 0.85 + 0.25*h21(id + 6.6);                                                  // petal tone varies flower to flower
            vec3 cen = (pc2.b > 0.6 && pc2.r > 0.9) ? vec3(0.95, 0.72, 0.05) : pc2*0.55;      // daisy / bellflower centre
            pc2 = mix(pc2, cen, smoothstep(R*0.38, R*0.22, d));
            pc2 *= 0.80 + 0.20*smoothstep(0.0, R, d) ;                                          // slightly shadowed toward the middle
            if (pet > fa){ fa = pet; fcol = pc2; }
          }
        }
        col = mix(col, fcol, fa*fade);
      }
      cover = dens*0.22*smoothstep(25.0, 50.0, dist)*(1.0 - smoothstep(60.0, 80.0, dist)); // far away: the drift reads as a soft colour haze
      col = mix(col, col*0.82 + sp1*0.22, cover);
    }
  }
  // ---- v313 realistic mountain rock: layered strata, vertical water-stain streaks, iron-rust bands, lichen, light scree on the gentler slopes (snow is left alone) ----
  {
    float lumV = dot(vC, vec3(0.299, 0.587, 0.114));
    float rockA = smoothstep(0.20, 0.40, slope) * (1.0 - smoothstep(0.62, 0.82, lumV)) * smoothstep(25.0, 80.0, wp.y) * (1.0 - smoothstep(1800.0, 3200.0, dist));
    float screeA = smoothstep(0.10, 0.18, slope) * (1.0 - smoothstep(0.26, 0.38, slope)) * (1.0 - smoothstep(0.62, 0.82, lumV)) * smoothstep(90.0, 160.0, wp.y) * (1.0 - smoothstep(900.0, 1800.0, dist));
    if (rockA > 0.01 || screeA > 0.01){
      vec2 sp = vec2(dot(q, vec2(0.74, -0.67)), wp.y);                                // across the slope, height
      float layer = vn(vec2(sp.x*0.018, sp.y*0.30)) * 0.6 + vn(vec2(sp.x*0.05, sp.y*0.9)) * 0.4;        // horizontal strata bands
      float streak = vn(vec2(sp.x*0.45, sp.y*0.035));                                                   // long vertical water stains
      float fineR = (dist < 500.0) ? vn(q*1.9 + wp.y*0.8) * 0.6 + vn(q*6.3 - wp.y*2.1) * 0.4 : 0.5;
      float gA = vn(q*0.0016 + vec2(3.0, 17.0))*0.7 + vn(q*0.0041 + vec2(9.0, 1.0))*0.3, gB = vn(q*0.0023 + vec2(31.0, 6.0));   // v348 regional rock type
      vec3 lo = mix(vec3(0.34, 0.33, 0.33), vec3(0.48, 0.38, 0.28), smoothstep(0.40, 0.60, gA));           // granite -> sandstone
      vec3 hi = mix(vec3(0.52, 0.50, 0.47), vec3(0.68, 0.58, 0.44), smoothstep(0.40, 0.60, gA));
      lo = mix(lo, vec3(0.40, 0.25, 0.17), smoothstep(0.64, 0.78, gB)*0.85); hi = mix(hi, vec3(0.58, 0.38, 0.27), smoothstep(0.64, 0.78, gB)*0.85);   // red rock
      lo = mix(lo, vec3(0.24, 0.26, 0.30), (1.0 - smoothstep(0.26, 0.40, gB))*0.80); hi = mix(hi, vec3(0.40, 0.42, 0.46), (1.0 - smoothstep(0.26, 0.40, gB))*0.80);   // dark slate
      vec3 rc = mix(lo, hi, smoothstep(0.30, 0.70, layer));      // darker / lighter strata bands of the local rock
      rc = mix(rc, vec3(0.45, 0.30, 0.20), smoothstep(0.66, 0.80, vn(vec2(sp.x*0.03, sp.y*0.55) + 9.0)) * 0.55);   // rusty iron bands
      rc *= 0.72 + 0.56*fineR;
      rc *= 1.0 - 0.38*smoothstep(0.60, 0.82, streak);                                                  // dark wet streaks
      float lich = (dist < 700.0) ? smoothstep(0.70, 0.86, vn(q*0.30 + wp.y*0.25)) * (1.0 - smoothstep(0.4, 0.7, slope)) : 0.0;
      rc = mix(rc, vec3(0.55, 0.56, 0.30), lich * 0.45);                                                // yellow-green lichen on the gentler faces
      rc *= 0.62 + 0.9*lumV;                                                                           // keep the overall brightness of the original colouring
      col = mix(col, rc, rockA * 0.70);
      vec3 sc = mix(vec3(0.46, 0.44, 0.41), vec3(0.62, 0.59, 0.54), fineR) * (0.8 + 0.4*((dist < 250.0) ? vn(q*9.0) : 0.5));
      col = mix(col, sc, screeA * 0.45);
      if (dist < 150.0) N = normalize(N + vec3(vn(q*2.3) - vn(q*2.3 + 0.3), 0.0, vn(q*2.3 + vec2(0.0, 0.3)) - vn(q*2.3 + 0.0)) * 1.2 * rockA);   // chunky near-field relief
    }
  }
  // ---- v311 realistic river bank: dry grassy lip -> pale silt -> pebble / gravel shore -> dark wet mud at the water line (water level y = -1.3) ----
  float wetS = 0.0;
  {
    float dwl = wp.y + 1.3;                                                          // metres above the water surface
    float bz = (1.0 - smoothstep(1.7, 3.2, dwl)) * smoothstep(-3.6, -2.2, dwl) * (1.0 - smoothstep(380.0, 600.0, dist)) * smoothstep(0.55, 0.9, N.y + 0.25);
    if (bz > 0.01){
      float n1 = vn(q*0.7), n2 = (dist < 160.0) ? vn(q*3.3 + 4.0) : 0.5;
      float edge = dwl + (n1 - 0.5)*0.9 + (n2 - 0.5)*0.25;                          // ragged shoreline contours
      vec3 silt = vec3(0.47, 0.41, 0.30) * (0.85 + 0.3*n1);
      float peb = 0.5, peb2 = 0.5;
      if (dist < 90.0){ peb = vn(q*11.0); peb2 = vn(q*29.0 + 3.0); }
      float stone = smoothstep(0.58, 0.72, peb) * (0.6 + 0.4*peb2);                 // rounded pebbles
      vec3 gravel = mix(vec3(0.36, 0.34, 0.30), vec3(0.62, 0.59, 0.52), stone) * (0.80 + 0.40*peb2);
      gravel = mix(gravel, vec3(0.22, 0.20, 0.17), smoothstep(0.30, 0.18, peb) * 0.7);   // dark gaps between the stones
      float gz = 1.0 - smoothstep(0.5, 1.5, edge);                                 // gravel band along the water
      float mz = 1.0 - smoothstep(0.0, 0.45, edge);                                // dark wet mud right at the water line
      vec3 bank = mix(silt, gravel, gz);
      bank = mix(bank, vec3(0.16, 0.125, 0.085), mz * 0.85);
      float grassMix = smoothstep(1.0, 2.4, edge);                                 // above the shore it turns back to the meadow
      col = mix(col, bank, bz * (1.0 - grassMix * 0.85));
      wetS = bz * mz;
      if (dist < 70.0 && gz > 0.05){                                                // pebble relief
        N = normalize(N + vec3(vn(q*11.0 + 0.4) - peb, 0.0, vn(q*11.0 + vec2(0.0, 0.4)) - peb) * 1.6 * gz * bz);
      }
    }
  }
  col *= 1.0 + rockK*(rockV - 0.55)*0.55;                                              // rock texture: darker cracks, lighter ribs
  float strata = sin(wp.y*2.2 + m1*6.0)*0.5 + 0.5;
  col *= 1.0 - smoothstep(0.25, 0.6, slope) * (0.10 + 0.12*strata);
  // ---- alpine extras (mountain ring only: > 400 m from the camera and high up) ----
  float iceK = 0.0, snowK = 0.0;
  if (uAlp.y > 0.01 && wp.y > 90.0 && dist > 380.0){
    const vec3 lw2 = vec3(0.299, 0.587, 0.114);
    float farK = smoothstep(380.0, 700.0, dist);
    // snow patches: ragged drifts on the upper slopes, below the solid snow line, mostly on gentler / shaded ground
    float pn = fbm3(q*0.012 + vec2(17.0, 3.0))*0.75 + fbm2(q*0.05)*0.25;
    float alt = smoothstep(95.0, 240.0, wp.y + (pn - 0.5)*70.0);
    snowK = smoothstep(0.50, 0.60, pn) * alt * (1.0 - smoothstep(0.40, 0.75, slope)) * farK * uAlp.y;
    col = mix(col, vec3(0.92, 0.95, 1.00), snowK*0.92);
    // glacier: blue-white ice tongues in the snow zone, crevasses across the flow
    float sm = smoothstep(0.62, 0.82, dot(col, lw2));
    float gm = smoothstep(0.52, 0.64, fbm2(q*0.0042 + vec2(5.0, 31.0)));
    float galt = smoothstep(210.0, 290.0, wp.y) * (1.0 - smoothstep(560.0, 700.0, wp.y));
    float gsl = smoothstep(0.04, 0.12, slope) * (1.0 - smoothstep(0.34, 0.50, slope));
    iceK = gm * galt * gsl * sm * farK * uAlp.y;
    vec2 fl = normalize(N.xz + 1e-4);
    float cv = vn(vec2(dot(q, fl)*0.060, dot(q, vec2(-fl.y, fl.x))*0.40));
    float crev = (1.0 - smoothstep(0.0, 0.06, abs(cv - 0.5))) * 0.5;
    vec3 ice = mix(vec3(0.60, 0.80, 0.93), vec3(0.74, 0.90, 0.98), vn(q*0.05));
    ice *= 1.0 - crev*0.35;
    col = mix(col, ice, iceK*0.85);
  }
  float d = max(dot(N, L), 0.0);
  float wrap = max(dot(N, L)*0.5 + 0.5, 0.0);
  mediump vec3 sun = vec3(1.06, 0.97, 0.84), sky = vec3(0.50, 0.66, 0.95), gnd = vec3(0.30, 0.27, 0.20);   // v22: colour maths in half precision, positions / noise / normals stay highp
  mediump vec3 amb = mix(gnd, sky, N.y*0.5 + 0.5) * 0.55;
  float ao = (0.78 + 0.22*smoothstep(0.35, 0.65, h0*0.5 + m1*0.5)) * mAO;
  mediump vec3 c = col * (amb*ao + sun*(0.55*d + 0.20*wrap)*mix(1.0, mAO, 0.8));
  if (dist < 90.0 && flatG > 0.05){                                                   // grass sheen / back-light: mid-range only
    vec3 V = normalize(uCam - wp);
    float g2 = flatG * (0.35 + 0.65*near);
    float back = pow(max(dot(-V, L), 0.0), 3.0) * (0.4 + 0.6*clamp(N.y, 0.0, 1.0));
    c += col * vec3(0.85, 1.0, 0.20) * back * 0.55 * g2;
    float rim = pow(1.0 - max(dot(N, V), 0.0), 3.0);
    c += vec3(0.50, 0.68, 0.28) * rim * (0.10 + 0.14*sw) * g2 * (0.4 + d);
  }
  if (soilK > 0.01 && uWet > 0.01){ vec3 Vs = normalize(uCam - wp); float fs = pow(1.0 - max(dot(N, Vs), 0.0), 3.0); c += vec3(0.55, 0.65, 0.75) * (0.03 + 0.20*fs) * soilK * uWet * 0.2; }   // v322 damp earth sheen
  if (wetS > 0.01){ vec3 Vw = normalize(uCam - wp); float fw = pow(1.0 - max(dot(N, Vw), 0.0), 3.0); c += vec3(0.55, 0.68, 0.80) * (0.06 + 0.35*fw) * wetS; c *= 1.0 - 0.18*wetS; }   // wet, slightly glossy mud
  vec3 hzc = vec3(0.72, 0.87, 0.98);
  float fog = 1.0 - exp(-pow(dist/2850.0, 1.35));
  if (uMQ > 0.5 && wp.y > 40.0){                                                         // atmospheric perspective: far mountains fade to a cool blue-grey veil, lower slopes hazier than the summits
    float aer = smoothstep(900.0, 4200.0, dist) * (0.30 + 0.12*uMQ) * (1.0 - 0.45*clamp(wp.y/700.0, 0.0, 1.0));
    fog = clamp(fog + aer*(1.0 - fog), 0.0, 1.0);
  }
  c = mix(c, mix(hzc, vec3(0.66, 0.80, 0.96), clamp(wp.y/120.0, 0.0, 1.0)), clamp(fog, 0.0, 1.0));
  if (iceK > 0.01){                                                                    // ice is glossy: a cool sheen toward the sun
    vec3 Vv = normalize(uCam - wp); float sh = pow(max(dot(reflect(-L, N), Vv), 0.0), 18.0);
    c += vec3(0.55, 0.75, 0.90) * sh * 0.35 * iceK;
  }
  if (uAlp.x > 0.01 && wp.y > 120.0 && dist > 380.0){                                  // ALPENGLOW: sun-facing snow / ice glows pink-orange at sunrise + sunset
    float lum = dot(vC, vec3(0.299, 0.587, 0.114));
    float snowM = max(smoothstep(0.62, 0.82, lum), max(snowK, iceK));
    float hi = smoothstep(140.0, 330.0, wp.y);
    float face = smoothstep(-0.15, 0.55, dot(normalize(vN), normalize(vec3(uSunW.x, 0.25, uSunW.z))));
    float k = clamp(uAlp.x * snowM * hi * (0.25 + 0.75*face), 0.0, 1.0);
    c = mix(c, uAlpCol * (0.80 + 0.35*face), k * 0.72);
  }
  o = vec4(c, 1.0);
}
)GLSL";

static const char* TER_FS_SAFE = R"GLSL(#version 300 es
precision highp float;
in vec3 vC0; in vec3 vN0; in vec3 wp; uniform float uBake; uniform vec4 uBakeBox; uniform sampler2D uBakeC; uniform sampler2D uBakeN;   // uBake = 1: colour + normal come from the baked full-resolution ground texture (the mesh is thinned)
uniform vec3 uCam; uniform sampler2D uGrass; out vec4 o;
void main(){
  vec3 vC = vC0; vec3 vN = vN0;
  if (uBake > 0.5){ vec2 bq = (wp.xz - uBakeBox.xy) * uBakeBox.zw; vC = texture(uBakeC, bq).rgb; vec2 bn = texture(uBakeN, bq).rg * 2.0 - 1.0; vN = vec3(bn.x, sqrt(max(0.0, 1.0 - dot(bn, bn))), bn.y); }
  float dist = length(uCam - wp);
  vec3 N = normalize(vN); vec3 L = SUNL;
  vec3 gt = texture(uGrass, wp.xz * 0.25).rgb * (0.72 + 0.56 * texture(uGrass, wp.xz * 0.0137 + 0.37).g);
  float slope = 1.0 - clamp(vN.y, 0.0, 1.0);
  vec3 col = vC * mix(vec3(1.0), gt * 1.08, 1.0 - smoothstep(0.25, 0.6, slope));
  float d = max(dot(N, L), 0.0);
  vec3 c = col * (mix(vec3(0.30, 0.27, 0.20), vec3(0.55, 0.68, 0.90), N.y * 0.5 + 0.5) * 0.55 + vec3(1.0, 0.94, 0.82) * (0.55 * d + 0.2 * (d * 0.5 + 0.5)));
  float fog = 1.0 - exp(-pow(dist / 2850.0, 1.35));
  c = mix(c, vec3(0.70, 0.88, 0.97), clamp(fog, 0.0, 1.0));
  o = vec4(c, 1.0);
}
)GLSL";

static const char* WAT_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in float dep;
uniform mat4 uVP; out float vD; out vec3 wp;
void main(){ vD = dep; wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* WAT_FS = R"GLSL(#version 300 es
precision highp float;
in float vD; in vec3 wp; uniform vec3 uCam; uniform float uT; out vec4 o;
)GLSL" WATER_GLSL R"GLSL(
void main(){                                       // output is premultiplied alpha: light added by the water + how much of the river bed it hides
  float dist = length(uCam - wp); vec3 V = (uCam - wp) / dist;
  float px = max(length(fwidth(wp.xz)) * 0.6, 0.001);
  float dw = vD + 0.035 * sin(uT * 0.9 + wp.x * 0.35 + wp.z * 0.27);
  if (dw <= 0.0) discard;
  float calm = 0.45 + 0.55 * smoothstep(0.0, 1.4, dw);                                  // calmer against the bank
  float gust = 0.65 + 0.70 * wNoise(wp.xz * 0.025 - vec2(uT * 0.05, uT * 0.02)).x;      // patches of ruffled and glassy water
  vec2 g = wSlope(wp.xz, uT, px, vec2(0.75, 0.40)) * calm * gust * 0.68;
  vec3 N = normalize(vec3(-g.x, 1.0, -g.y));
  float ndv = clamp(dot(N, V), 0.02, 1.0), fr = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);
  vec3 R = reflect(-V, N); R.y = abs(R.y);
  float day = smoothstep(-0.08, 0.30, uSunR.y), lit = 0.18 + 0.82 * day;
  mediump vec3 refl = wSky(R, uT);
  float tl = wNoise(vec2(atan(R.z, R.x) * 22.0, 0.5)).x;                                // ragged tree line of the far bank, mirrored
  refl = mix(refl, vec3(0.07, 0.14, 0.07) * lit, (1.0 - smoothstep(0.02 + 0.07*tl, 0.08 + 0.12*tl, R.y)) * 0.62);
  // light that gets back to the surface through the water: red is absorbed first
  float path = dw * (0.55 + 0.45 / max(V.y, 0.30));
  vec3 T = exp(-vec3(1.25, 0.62, 0.70) * path);
  float hide = 1.0 - dot(T, vec3(0.25, 0.50, 0.25));
  mediump vec3 body = mix(vec3(0.16, 0.30, 0.21), vec3(0.025, 0.115, 0.115), smoothstep(0.3, 2.4, dw)) * lit;
  float cau = pow(1.0 - abs(wNoise(wp.xz * 1.15 + g * 4.0 + vec2(uT * 0.35, -uT * 0.22)).x * 2.0 - 1.0), 8.0)
            * (1.0 - smoothstep(0.15, 1.1, dw)) * (1.0 - smoothstep(20.0, 70.0, dist)) * day;
  mediump vec3 c = body * hide * (1.0 - fr) + refl * fr + wGlint(R) + vec3(0.55, 0.55, 0.35) * cau * 0.22 * (1.0 - fr);
  float a = clamp(hide * (1.0 - fr) + fr, 0.0, 1.0);
  // thin broken foam where the water laps the shore
  float fn = wNoise(wp.xz * 2.6 + vec2(uT * 0.25, -uT * 0.18)).x * 0.65 + wNoise(wp.xz * 7.0 - vec2(uT * 0.4)).x * 0.35;
  float lap = 0.5 + 0.5 * sin(dw * 22.0 - uT * 1.6 + fn * 4.0);
  float foam = (1.0 - smoothstep(0.02, 0.34, dw)) * smoothstep(0.48, 0.80, fn * 0.75 + lap * 0.25) * (1.0 - smoothstep(60.0, 180.0, dist)) * 0.75;
  c = mix(c, vec3(0.86, 0.90, 0.88) * lit, foam); a = mix(a, 1.0, foam);
  float edge = smoothstep(0.0, 0.14, dw); c *= edge; a *= edge;
  c = mix(c, vec3(0.62, 0.80, 0.95) * a, clamp(dist / 3750.0, 0.0, 1.0));
  o = vec4(c, a);
}
)GLSL";

static const char* BR_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec2 uv; layout(location=2) in vec3 n; layout(location=3) in float al;
uniform mat4 uVP; out vec2 vUv; out vec3 vN; out vec3 wp; out float vA;
void main(){ vUv = uv; vN = n; vA = al; wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
// uMode 0 = opaque, 1 = texture alpha * vertex alpha (dirt), 2 = vertex alpha only (road blend patch; its texture alpha is roughness)
static const char* BR_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 vUv; in vec3 vN; in vec3 wp; in float vA;
uniform sampler2D uTex; uniform vec3 uCam; uniform vec3 uTint; uniform int uMode; uniform float uMetal; out vec4 o;
void main(){
  vec4 tx = texture(uTex, vUv);
  vec3 N = normalize(vN); if (!gl_FrontFacing) N = -N;                                  // double sided, like three.js
  vec3 toC = uCam - wp; float dist = length(toC);
  float ao = 1.0, det = 1.0;
  if (uMode == 0){
    // v16 realism, nearly free: height map in alpha -> screen-space bump (no tangents) + cavity darkening + one extra fetch of a re-scaled copy of the texture as fine detail, all fading out with distance
    float nr = 1.0 - smoothstep(25.0, 90.0, dist);
    float hg = tx.a;
    if (nr > 0.0){ vec4 t2 = texture(uTex, vUv * 5.7 + vec2(0.37, 0.11)); hg += (t2.a - 0.5) * 0.45; det = mix(1.0, 0.70 + 0.60 * dot(t2.rgb, vec3(0.3333)) / max(dot(tx.rgb, vec3(0.3333)), 0.2), 0.55 * nr); }
    vec3 dpx = dFdx(wp), dpy = dFdy(wp); float dhx = dFdx(hg), dhy = dFdy(hg);
    vec3 r1 = cross(dpy, N), r2 = cross(N, dpx); float dt = dot(dpx, r1);
    vec3 grad = sign(dt) * (dhx * r1 + dhy * r2);
    N = normalize(abs(dt) * N - mix(0.0055, 0.0022, uMetal) * nr * grad);
    ao = mix(1.0, 0.62 + 0.55 * clamp(tx.a, 0.0, 1.0), 0.8 * nr + 0.2);               // pits, seams and joints are darker
  }
  vec3 alb = pow(tx.rgb * det, vec3(2.2)) * pow(uTint, vec3(2.2)) * ao;
  if (uMode == 0){ float h = 1.0 - smoothstep(-1.1, 0.1, wp.y); alb *= mix(vec3(1.0), vec3(0.34, 0.40, 0.24), h * (0.6 + 0.4 * tx.g)); }   // wet, algae-stained concrete just above the water
  float d = max(dot(N, SUNL), 0.0);
  vec3 V = toC / max(dist, 0.001); vec3 Hh = normalize(SUNL + V);
  float sp = uMode == 0 ? pow(max(dot(N, Hh), 0.0), mix(20.0, 80.0, uMetal)) * mix(0.03, 0.45, uMetal) * d : 0.0;   // concrete: faint sheen, galvanised steel: a real sun glint
  vec3 lin = alb * (0.35 + 0.75 * d) + vec3(sp);
  vec3 c = pow(lin, vec3(1.0 / 2.2));
  c = mix(c, vec3(0.62, 0.80, 0.95) * 0.95, pow(1.0 - max(dot(N, V), 0.0), 4.0) * 0.35 * uMetal);   // metal picks up the sky at grazing angles
  c = mix(c, vec3(0.62, 0.80, 0.95), clamp(dist / 3750.0, 0.0, 1.0));
  float a = uMode == 0 ? 1.0 : (uMode == 1 ? tx.a * vA : vA);
  o = vec4(c, a);
}
)GLSL";

struct Gpu { GLuint vao = 0, vbo = 0, ibo = 0; GLsizei count = 0; std::vector<RoadCull::Chunk> chunks; };
static Gpu gTer, gWat, gPart[Bridge::M_COUNT];
static GLint uT_Wet = -1, uT_Bake = -1, uT_BakeBox = -1, uT_BakeC = -1, uT_BakeN = -1;
static GLuint gBakeC = 0, gBakeN = 0;                 // baked colour (RGBA8) + normal (RG8) of the full 5 m ground grid
static GLuint gGrass = 0, gProgT = 0, gProgW = 0, gProgB = 0, gConcrete = 0, gSteel = 0;
static float gWindT = 0;     // seconds, drives the wind in the ground shader
static GLint uT_Alp = -1, uT_AlpCol = -1, uT_SunW = -1, uT_MQ = -1;
static GLuint gSoil = 0; static GLint uT_Soil = -1, uT_SoilAmt = -1, uT_TL = -1;
// v505: the soil texture lives on texture unit 3 of the terrain program (call right after glUseProgram(gProgT))
static void bindSoil(){ if (!gSoil || uT_Soil < 0) return; glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, gSoil); glUniform1i(uT_Soil, 3); glActiveTexture(GL_TEXTURE0); }
static GLint uT_Time, uT_VP, uT_Cam, uT_Grass, uW_VP, uW_Cam, uW_T, uB_VP, uB_Cam, uB_Tex, uB_Tint, uB_Mode, uB_Metal;

static Gpu upload(const void* v, size_t vbytes, const std::vector<uint32_t>& idx, int stride, const int* attrN, const int* attrOff, int nAttr){
    Gpu g; g.count = (GLsizei)idx.size(); if (!g.count) return g;
    glGenVertexArrays(1, &g.vao); glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo); glBindBuffer(GL_ARRAY_BUFFER, g.vbo); glBufferData(GL_ARRAY_BUFFER, vbytes, v, GL_STATIC_DRAW);
    for (int i = 0; i < nAttr; i++){ glEnableVertexAttribArray(i); glVertexAttribPointer(i, attrN[i], GL_FLOAT, GL_FALSE, stride, (void*)(intptr_t)attrOff[i]); }
    glGenBuffers(1, &g.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * 4, idx.data(), GL_STATIC_DRAW);
    glBindVertexArray(0);
    g.chunks = RoadCull::build((const float*)v, idx, (size_t)stride / 4, 3000);        // bounding boxes of index runs, for frustum culling (drawGpuCulled)
    return g;
}
// per-frame alpine look for the terrain shader (alpenglow strength, snow-patch / glacier amount, colour, sun); stays set on the program
static void setAlpine(float glow, float snow, const float* col, const float* sun){
    if (!gProgT) return; glUseProgram(gProgT);
    if (uT_Alp >= 0) glUniform4f(uT_Alp, glow, snow, 0.f, 0.f);
    if (uT_AlpCol >= 0) glUniform3fv(uT_AlpCol, 1, col);
    if (uT_SunW >= 0) glUniform3fv(uT_SunW, 1, sun);
}
static void drawGpu(const Gpu& g){ if (!g.count) return; glBindVertexArray(g.vao); glDrawElements(GL_TRIANGLES, g.count, GL_UNSIGNED_INT, (void*)0); glBindVertexArray(0); }
// same picture, but index runs that lie completely outside the camera frustum are skipped (they could not be seen anyway)
static float gCullPl[6][4]; static std::vector<std::pair<uint32_t,uint32_t>> gCullRanges;
static void setCullVP(const float* VP){ RoadCull::planes(VP, gCullPl); }
static void drawGpuCulled(const Gpu& g){
    if (!g.count) return;
    RoadCull::ranges(g.chunks, gCullPl, gCullRanges); if (gCullRanges.empty()) return;
    glBindVertexArray(g.vao);
    for (const auto& r : gCullRanges) glDrawElements(GL_TRIANGLES, (GLsizei)r.second, GL_UNSIGNED_INT, (void*)((size_t)r.first * 4));
    glBindVertexArray(0);
}

static GLuint texFromImg(const Bridge::Img& im, bool rgbOnly = false){
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (rgbOnly){
        // Grass shaders sample RGB only; do not reserve an unused alpha byte in GPU memory.
        std::vector<uint8_t> rgb((size_t)im.w * im.h * 3);
        for (size_t i = 0, j = 0, n = (size_t)im.w * im.h; i < n; ++i){ rgb[j++] = im.px[i*4]; rgb[j++] = im.px[i*4+1]; rgb[j++] = im.px[i*4+2]; }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, im.w, im.h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, im.w, im.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, im.px.data());
    }
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")){ GLfloat mx = 1; glGetFloatv(0x84FF, &mx); glTexParameterf(GL_TEXTURE_2D, 0x84FE, mx < 2.f ? mx : 2.f); }
    return t;
}

// ETC2 RGB8 is guaranteed by GLES 3.0. Compressed assets use an 8-byte width/height header
// followed by ETC2 4x4 blocks (the same container used by sky_atlas.etc2).
static GLuint texFromEtc2Rgb(const std::vector<char>& f){
    if (f.size() < 8) return 0;
    uint32_t w = 0, h = 0; memcpy(&w, f.data(), 4); memcpy(&h, f.data() + 4, 4);
    if (!w || !h || (w & 3u) || (h & 3u) || f.size() != 8 + (size_t)(w / 4) * (h / 4) * 8) return 0;
    GLuint t = 0; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    while (glGetError() != GL_NO_ERROR) {} // isolate this upload's error status
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, 0x9274 /* GL_COMPRESSED_RGB8_ETC2 */, (GLsizei)w, (GLsizei)h, 0, (GLsizei)(f.size() - 8), f.data() + 8);
    if (glGetError() != GL_NO_ERROR){ glDeleteTextures(1, &t); return 0; }
    glGenerateMipmap(GL_TEXTURE_2D);
    const bool hasMips = glGetError() == GL_NO_ERROR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, hasMips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")){ GLfloat mx = 1; glGetFloatv(0x84FF, &mx); glTexParameterf(GL_TEXTURE_2D, 0x84FE, mx < 2.f ? mx : 2.f); }
    return t;
}

static std::vector<char> gSoilAsset;   // filled by native-lib before init()
static std::vector<char> gGrassAsset;  // uncompressed fallback for the valley grass texture
static std::vector<char> gGrassEtcAsset; // ETC2 RGB8 version: RGB-only material, no alpha needed
static GLuint gGrassValley = 0;        // falls back to the procedural gGrass when the asset is missing

// Call once with a current GL context, after Road::init() and RoadGL::init().
static void init(){
    Bridge::init();
    gProgT = RoadGL::makeProg(TER_VS, TER_FS); if (!RoadGL::gLastOk) gProgT = RoadGL::makeProg(TER_VS, TER_FS_SAFE); gProgW = RoadGL::makeProg(WAT_VS, WAT_FS); gProgB = RoadGL::makeProg(BR_VS, BR_FS);
    uT_VP = glGetUniformLocation(gProgT, "uVP"); uT_Cam = glGetUniformLocation(gProgT, "uCam"); uT_Grass = glGetUniformLocation(gProgT, "uGrass"); uT_Time = glGetUniformLocation(gProgT, "uTime"); uT_Wet = glGetUniformLocation(gProgT, "uWet");
    uT_Alp = glGetUniformLocation(gProgT, "uAlp"); uT_AlpCol = glGetUniformLocation(gProgT, "uAlpCol"); uT_SunW = glGetUniformLocation(gProgT, "uSunW"); uT_MQ = glGetUniformLocation(gProgT, "uMQ"); uT_SoilAmt = glGetUniformLocation(gProgT, "uSoilAmt");
    uT_Bake = glGetUniformLocation(gProgT, "uBake"); uT_BakeBox = glGetUniformLocation(gProgT, "uBakeBox"); uT_BakeC = glGetUniformLocation(gProgT, "uBakeC"); uT_BakeN = glGetUniformLocation(gProgT, "uBakeN");
    uW_VP = glGetUniformLocation(gProgW, "uVP"); uW_Cam = glGetUniformLocation(gProgW, "uCam"); uW_T = glGetUniformLocation(gProgW, "uT");
    uB_VP = glGetUniformLocation(gProgB, "uVP"); uB_Cam = glGetUniformLocation(gProgB, "uCam"); uB_Tex = glGetUniformLocation(gProgB, "uTex");
    uB_Tint = glGetUniformLocation(gProgB, "uTint"); uB_Mode = glGetUniformLocation(gProgB, "uMode"); uB_Metal = glGetUniformLocation(gProgB, "uMetal");
    River::TerrainMesh tm; River::WaterMesh wm; River::buildTerrain(tm, wm, &River::gHooks);                      // river bed + hills (Terrain hooks) on the 4 m patch
    {   // bake colour + normal of EVERY grid vertex into two textures (texel centre = vertex), so thinning the mesh does not thin the look
        const int TW = River::PNX + 1, TH = River::PNZ + 1; std::vector<uint8_t> c((size_t)TW * TH * 4), nn((size_t)TW * TH * 2);
        auto q = [](float v){ return (uint8_t)std::lround(std::min(1.f, std::max(0.f, v)) * 255.f); };
        for (size_t k = 0; k < (size_t)TW * TH; k++){ const float* r = &tm.v[k * 9];
            c[k*4] = q(r[3]); c[k*4+1] = q(r[4]); c[k*4+2] = q(r[5]); c[k*4+3] = 255; nn[k*2] = q(r[6] * 0.5f + 0.5f); nn[k*2+1] = q(r[8] * 0.5f + 0.5f); }
        auto mk = [&](GLenum ifmt, GLenum fmt, const void* px){ GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, ifmt, TW, TH, 0, fmt, GL_UNSIGNED_BYTE, px); glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); return t; };
        gBakeC = mk(GL_RGBA8, GL_RGBA, c.data()); gBakeN = mk(GL_RG8, GL_RG, nn.data());
    }
    {   // remember the height of the drawn (simplified) triangles at every grid point, so the trees can stand exactly on them
        const int W = River::PNX + 1, H = River::PNZ + 1; std::vector<float>& D = Terrain::gDrawnH; D.assign((size_t)W * H, 0.f);
        for (size_t k = 0; k < (size_t)W * H; k++) D[k] = tm.v[k * 9 + 1];
        for (size_t t = 0; t + 2 < tm.idx.size(); t += 3){
            double X[3], Z[3], Y[3]; for (int c = 0; c < 3; c++){ const float* r = &tm.v[(size_t)tm.idx[t + c] * 9]; X[c] = (r[0] - River::GX0) / River::GCELL; Y[c] = r[1]; Z[c] = (r[2] - River::GZ0) / River::GCELL; }
            const double den = (Z[1] - Z[2]) * (X[0] - X[2]) + (X[2] - X[1]) * (Z[0] - Z[2]); if (std::fabs(den) < 1e-9) continue;
            const int i0 = std::max(0, (int)std::ceil(std::min({X[0], X[1], X[2]}) - 1e-4)), i1 = std::min(W - 1, (int)std::floor(std::max({X[0], X[1], X[2]}) + 1e-4));
            const int k0 = std::max(0, (int)std::ceil(std::min({Z[0], Z[1], Z[2]}) - 1e-4)), k1 = std::min(H - 1, (int)std::floor(std::max({Z[0], Z[1], Z[2]}) + 1e-4));
            for (int k = k0; k <= k1; k++) for (int i = i0; i <= i1; i++){
                const double a = ((Z[1] - Z[2]) * (i - X[2]) + (X[2] - X[1]) * (k - Z[2])) / den, b = ((Z[2] - Z[0]) * (i - X[2]) + (X[0] - X[2]) * (k - Z[2])) / den, c = 1 - a - b;
                if (a >= -1e-4 && b >= -1e-4 && c >= -1e-4) D[(size_t)k * W + i] = (float)(a * Y[0] + b * Y[1] + c * Y[2]);
            }
        }
    }
    { const int n[3] = {3, 3, 3}, o[3] = {0, 12, 24}; gTer = upload(tm.v.data(), tm.v.size() * 4, tm.idx, 36, n, o, 3); }
    { const int n[2] = {3, 1}, o[2] = {0, 12}; gWat = upload(wm.v.data(), wm.v.size() * 4, wm.idx, 16, n, o, 2); }
    for (int m = 0; m < Bridge::M_COUNT; m++){ const int n[4] = {3, 2, 3, 1}, o[4] = {0, 12, 20, 32}; gPart[m] = upload(Bridge::gMesh[m].v.data(), Bridge::gMesh[m].v.size() * 4, Bridge::gMesh[m].idx, 36, n, o, 4); }
    // General ground uses a lightweight procedural RGB texture. The detailed valley grass is
    // uploaded from ETC2 when available; the RGBA source remains as a compatibility fallback.
    gGrass = texFromImg(Bridge::makeGrassTex(), true);
    {
        int w = 0, h = 0; gGrassValley = 0;
        if (!gGrassEtcAsset.empty()) gGrassValley = texFromEtc2Rgb(gGrassEtcAsset);
        if (!gGrassValley && gGrassAsset.size() >= 8){ memcpy(&w, gGrassAsset.data(), 4); memcpy(&h, gGrassAsset.data() + 4, 4); }
        if (!gGrassValley && w > 0 && h > 0 && w <= 2048 && h <= 2048 && gGrassAsset.size() == 8 + (size_t)w * h * 4){
            Bridge::Img im(w, h); im.px.assign(gGrassAsset.begin() + 8, gGrassAsset.end()); gGrassValley = texFromImg(im, true);
        }
        if (!gGrassValley) gGrassValley = gGrass;
        std::vector<char>().swap(gGrassAsset); std::vector<char>().swap(gGrassEtcAsset);
    }
    uT_TL = glGetUniformLocation(gProgT, "uTL"); uT_Soil = glGetUniformLocation(gProgT, "uSoil"); {   // soil detail texture from assets/soil_det.rgba (int32 w, h, then RGBA: RGB mean luminance 0.5, A = height); procedural fallback
        Bridge::Img im(1, 1); int w = 0, h = 0;
        if (gSoilAsset.size() >= 8){ memcpy(&w, gSoilAsset.data(), 4); memcpy(&h, gSoilAsset.data() + 4, 4); }
        if (w > 0 && h > 0 && gSoilAsset.size() == 8 + (size_t)w * h * 4){ im.w = w; im.h = h; im.px.assign(gSoilAsset.begin() + 8, gSoilAsset.end()); }
        else im = Bridge::makeSoilTex();
        gSoil = texFromImg(im); std::vector<char>().swap(gSoilAsset);
    }
    gConcrete = texFromImg(Bridge::makeConcreteTex()); gSteel = texFromImg(Bridge::makeSteelTex());
}

// carved river bed (replaces the flat ground inside the river patch)
static void drawTerrain(const float* VP, const float* eye){
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(gProgT); glUniformMatrix4fv(uT_VP, 1, GL_FALSE, VP); glUniform3fv(uT_Cam, 1, eye); glUniform1f(uT_Time, gWindT); if (uT_Wet >= 0) glUniform1f(uT_Wet, Weather::wet); if (uT_SoilAmt >= 0) glUniform1f(uT_SoilAmt, Quality::soilTex); if (uT_TL >= 0) glUniform1f(uT_TL, Quality::texLite); if (uT_MQ >= 0) glUniform1f(uT_MQ, Quality::flat ? 0.f : (float)Quality::level);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gGrassValley); glUniform1i(uT_Grass, 0); bindSoil();
    const bool bake = gBakeC && gBakeN && uT_Bake >= 0;
    if (bake){ glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gBakeC); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gBakeN); glActiveTexture(GL_TEXTURE0);
        glUniform1i(uT_BakeC, 1); glUniform1i(uT_BakeN, 2); glUniform4f(uT_BakeBox, (float)(River::GX0 - River::GCELL * 0.5), (float)(River::GZ0 - River::GCELL * 0.5), (float)(1.0 / (River::GCELL * (River::PNX + 1))), (float)(1.0 / (River::GCELL * (River::PNZ + 1)))); glUniform1f(uT_Bake, 1.f); }
    setCullVP(VP); drawGpuCulled(gTer);
    if (bake) glUniform1f(uT_Bake, 0.f);                                                   // the hills / mountains drawn next with this program keep their own vertex colours
}

static void bridgePart(int mesh, GLuint tex, float r, float g, float b, int mode, float off){
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex); glUniform1i(uB_Tex, 0);
    glUniform3f(uB_Tint, r, g, b); glUniform1i(uB_Mode, mode); glUniform1f(uB_Metal, tex == gSteel ? 1.f : 0.f);
    if (off != 0.f){ glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(off, off); } else glDisable(GL_POLYGON_OFFSET_FILL);
    drawGpu(gPart[mesh]);
}
static inline float hx(int v){ return v / 255.f; }

// bridges + water; call after RoadGL::draw
static void draw(const float* VP, const float* eye, float timeSec){
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    // opaque concrete + steel (the asphalt roadway on top is part of the road mesh, drawn by RoadGL)
    glUseProgram(gProgB); glUniformMatrix4fv(uB_VP, 1, GL_FALSE, VP); glUniform3fv(uB_Cam, 1, eye);
    bridgePart(Bridge::M_DECK, gConcrete, 0.62f, 0.60f, 0.57f, 0, 0.f);
    bridgePart(Bridge::M_BEAM, gConcrete, 0.48f, 0.47f, 0.45f, 0, 0.f);
    bridgePart(Bridge::M_POST, gSteel,    0.92f, 0.96f, 1.00f, 0, 0.f);
    glDisable(GL_POLYGON_OFFSET_FILL);
    // water
    glUseProgram(gProgW); glUniformMatrix4fv(uW_VP, 1, GL_FALSE, VP); glUniform3fv(uW_Cam, 1, eye); glUniform1f(uW_T, timeSec); WaterEnv::apply(gProgW);
    glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
    setCullVP(VP); drawGpuCulled(gWat);
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
}

} // namespace BridgeGL

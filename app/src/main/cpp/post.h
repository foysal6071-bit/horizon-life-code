// Sunny Drift - post-processing: the whole scene is drawn into an off-screen texture, then one full-screen pass adds
//   * god rays (sun beams through the gaps in the trees, from the depth buffer)
//   * bloom (soft glow round the sun, bright sky and the car's lights; taken from the blurry high mip levels of the scene, so it is cheap)
//   * cinematic colour grading (gentle S-curve contrast, a little more saturation, cool shadows / warm highlights)
//   * a soft vignette
// Low / Normal / High each have their own bloom quality (see uBQ). If the off-screen buffer can not be created the game simply draws straight to the screen as before.
#pragma once
#include <GLES3/gl3.h>
#include "shadow.h"

namespace Post {

static GLuint gFbo = 0, gTex = 0, gDepth = 0, gProg = 0, gVao = 0; static int gW = 0, gH = 0; static bool gFailed = false;
static GLint uBloomL=-1,uBQL,uSpdL,uTimeL,uVanL,uCarUVL,uBTintL,uBPL,uRayL;
static GLint uS, uRes, uD, uWx, uNF, uCF, uCR, uCU, uTH, uSunD, uSunUV;
static GLint uJitL=-1, uSharpL=-1, uAOl=-1; static float ao = 0.f;   // ao = SSAO strength (set per frame; needs the world depth texture)
static GLint uSMl=-1, uLVPl=-1, uEyel=-1, uZNFl=-1, uShKl=-1, uLdl=-1;
// v456 shadows: strength 0..1 (0 = off), the scene camera (position + real near / far) and the light direction used for the shadow map
static float shK = 0.f, zNear = 2.5f, zFar = 6000.f, eyeP[3] = {0, 0, 0}, lDir[3] = {0.4f, 0.8f, 0.3f};
static bool wantShadow = false; static float carC[3] = {0, 0, 0}, carD[2] = {0, 1}; static GLint uCarCl = -1, uCarDl = -1;   // the car shades itself (car shader): the post pass skips its box
// time of day: the depth buffer is a texture while post effects are on, so god rays and warm haze can tell sky from trees / hills per pixel
static bool gDepthIsTex = false, wantDepth = false;
static float wx[3] = {0.f, 0.f, 0.f};                                    // unused, unused, warm low-sun light (0..1)
static float camF[3] = {0, 0, 1}, camR[3] = {1, 0, 0}, camU[3] = {0, 1, 0}, camTH[2] = {1.f, 1.f}, sunD[3] = {0, 1, 0}, sunUV[3] = {0.5f, 0.5f, 0.f};
static float bloom = 1.0f;                    // 0 = off, 1 = default
static int bloomQ = 1;                        // bloom quality = graphics level: 0 Low (cheap), 1 Normal, 2 High (smoothest)
static float bTint[3] = {1.1f, 1.f, .88f}, bThr = .66f, bGain = 1.35f, bSoft = .045f, bRad = 1.f;   // bloom look (set per time of day)
static float rays = 0.f;                      // god rays strength (0 = off, 1 = default); needs the depth texture
static float fxSpeed = 0.f, fxTime = 0.f, fxVan[2] = {0.5f, 0.55f}, fxCar[2] = {0.5f, 0.3f};   // speed effects: 0..1 speed, clock, vanishing point + car position on screen (0..1)

static const char* VS = R"GLSL(#version 300 es
void main(){ vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0); gl_Position = vec4(p, 0.0, 1.0); }
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision highp float;
uniform sampler2D uS; uniform mediump sampler2D uB; uniform highp sampler2D uD; uniform vec2 uRes; uniform float uBloom;
uniform vec4 uWx; uniform vec2 uNF; uniform vec3 uCF, uCR, uCU, uSunD, uSunUV; uniform vec2 uTH; uniform float uSpd; uniform float uTime; uniform vec2 uVan; uniform vec2 uCarUV; uniform float uRay; uniform vec3 uBTint; uniform vec4 uBP; uniform int uBQ; out vec4 o;
uniform highp sampler2D uSM; uniform highp mat4 uLVP; uniform vec3 uEye, uLd; uniform vec2 uZNF; uniform float uShK; uniform vec3 uCarC; uniform vec2 uCarD; uniform vec2 uJ; uniform float uSharp; uniform float uAO;   // TAAU: jitter of the scene picture (NDC), sharpen strength   // uBP = threshold, gain, softness, spread
float hs(float n){ return fract(sin(n*127.1 + 311.7)*43758.5453); }
vec3 shWP(ivec2 p, out float dz){
  vec2 q = (vec2(p) + 0.5) / vec2(textureSize(uD, 0));
  dz = texelFetch(uD, p, 0).r;
  vec3 v = normalize(uCF + ((q.x*2.0 - 1.0) - uJ.x)*uTH.x*uCR + ((q.y*2.0 - 1.0) - uJ.y)*uTH.y*uCU);
  float z = dz*2.0 - 1.0, ld = 2.0*uZNF.x*uZNF.y / (uZNF.y + uZNF.x - z*(uZNF.y - uZNF.x));
  return uEye + v*(ld / max(dot(v, uCF), 0.25));
}
void main(){
  vec2 uv = gl_FragCoord.xy / uRes;
  float asp = uRes.x / uRes.y;
  mediump vec3 c = texture(uS, uv).rgb;   // v22: colour maths in half precision (depth, shadow, world position and uv stay highp)
  // speed: radial motion blur towards the vanishing point of the road. The car itself (and its surroundings) stays sharp, the road and the sides streak.
  if (uSpd > 0.02){
    vec2 q = (uv - uCarUV) * vec2(asp, 1.35);
    float keep = smoothstep(0.17, 0.32, length(q));
    vec2 d = (uVan - uv) * (0.075 * uSpd * keep);
    vec3 acc = vec3(0.0);
    float mj = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    for (int i = 0; i < 6; i++) acc += textureLod(uS, uv + d * ((float(i) + mj) / 5.5), 0.0).rgb;
    c = acc * (1.0 / 6.0);
  }
  if (uAO > 0.0){   // screen-space ambient occlusion from the depth buffer: contact shadows in corners, under the car, at kerbs, walls, trees and fence posts
    ivec2 sz = textureSize(uD, 0), ip = ivec2(uv * vec2(sz));
    float d0 = texelFetch(uD, ip, 0).r;
    if (d0 < 0.99999){
      float z0 = 2.0*uZNF.x*uZNF.y / (uZNF.y + uZNF.x - (d0*2.0 - 1.0)*(uZNF.y - uZNF.x));
      float rpx = clamp(0.7 * float(sz.y) / (2.0 * z0 * uTH.y), 2.0, 26.0);       // 0.7 m radius in screen pixels
      float rn = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
      float occ = 0.0;
      for (int i = 0; i < 8; i++){
        float ang = (float(i) + rn) * 0.7853982 * 2.0 + float(i) * 2.399963;
        float rr = rpx * (0.25 + 0.75 * fract(rn + float(i) * 0.618034));
        ivec2 sp2 = clamp(ip + ivec2(vec2(cos(ang), sin(ang)) * rr), ivec2(0), sz - 1);
        float ds = texelFetch(uD, sp2, 0).r;
        float zs = 2.0*uZNF.x*uZNF.y / (uZNF.y + uZNF.x - (ds*2.0 - 1.0)*(uZNF.y - uZNF.x));
        float df = z0 - zs;                                                        // > 0: that neighbour is in front of this pixel
        occ += smoothstep(0.04, 0.20, df) * (1.0 - smoothstep(0.6, 1.4, df));      // ignore far-away objects (no dark halos round the car)
      }
      c *= 1.0 - uAO * 0.55 * (occ / 8.0);
    }
  }
  {   // real lens: red and blue focus a hair apart towards the corners (chromatic aberration), centre stays perfectly clean
    vec2 ca = (uv - 0.5) * (0.0016 * dot(uv - 0.5, uv - 0.5) * 4.0);
    c.r = mix(c.r, texture(uS, uv + ca).r, 0.85); c.b = mix(c.b, texture(uS, uv - ca).b, 0.85);
  }
  if (uSharp > 0.0){   // v93: RCAS-style contrast adaptive sharpen (FSR): strong where the picture is soft, none where an edge is already crisp (no halos)
    vec2 sp = 1.0 / uRes;
    vec3 sN = texture(uS, uv - vec2(0.0, sp.y)).rgb, sW = texture(uS, uv - vec2(sp.x, 0.0)).rgb, sE = texture(uS, uv + vec2(sp.x, 0.0)).rgb, sS = texture(uS, uv + vec2(0.0, sp.y)).rgb;
    vec3 mn4 = min(min(sN, sW), min(sE, sS)), mx4 = max(max(sN, sW), max(sE, sS));
    vec3 hitMin = mn4 / (4.0 * mx4 + 1e-4), hitMax = (1.0 - mx4) / (4.0 * mn4 - 4.0 - 1e-4);
    vec3 lobeV = max(-hitMin, hitMax);
    float lobe = max(-0.1875, min(max(lobeV.r, max(lobeV.g, lobeV.b)), 0.0)) * clamp(uSharp, 0.0, 1.0);   // 0 .. -3/16: how much to sharpen
    c = clamp((c + lobe * (sN + sW + sE + sS)) / (1.0 + 4.0 * lobe), 0.0, 1.0);
  }
  // ---- v456 sun shadows: world position of this pixel from the depth texture, looked up in the sun shadow map ----
  // v461: everything is taken from the SAME depth texel (exact texel centre, texelFetch). Sampling depth at the pixel's uv while the scene buffer is smaller
  // (dynamic resolution) put the rebuilt point a little in front of / behind the real surface in alternating rows = horizontal stripes on the ground.
  if (uShK > 0.003){
    ivec2 ip = ivec2(floor(uv*vec2(textureSize(uD, 0))));
    float dS, dR, dL, dU, dD;
    vec3 wp = shWP(ip, dS), pR = shWP(ip + ivec2(1, 0), dR), pL = shWP(ip - ivec2(1, 0), dL), pU = shWP(ip + ivec2(0, 1), dU), pD = shWP(ip - ivec2(0, 1), dD);
    if (dS < 0.99999){
      vec3 vdS = normalize(wp - uEye); float distS = length(wp - uEye);
      vec3 gx = (length(pR - wp) < length(wp - pL)) ? (pR - wp) : (wp - pL);
      vec3 gy = (length(pU - wp) < length(wp - pD)) ? (pU - wp) : (wp - pD);
      float gm = min(min(length(pR - wp), length(wp - pL)), min(length(pU - wp), length(wp - pD)));
      float cosT = 0.7, nl = 1.0; vec3 nS = vec3(0.0);
      vec3 nc = cross(gx, gy); float nLen = length(nc);
      if (nLen > 1e-9 && gm < 0.05*distS + 0.05){
        nS = nc / nLen; if (dot(nS, vdS) > 0.0) nS = -nS;
        cosT = clamp(dot(nS, uLd), 0.0, 1.0); nl = smoothstep(0.02, 0.30, dot(nS, uLd));
      }
      vec3 wq = wp + nS*(0.04 + 0.002*distS);                 // nudge along the normal: no self-shadow acne on slopes
      vec3 sp = (uLVP*vec4(wq, 1.0)).xyz*0.5 + 0.5;
      vec2 ce = sp.xy*2.0 - 1.0;
      float edgeF = 1.0 - smoothstep(0.70, 0.98, max(abs(ce.x), abs(ce.y)));
      vec3 dcar = wp - uCarC; float aCar = dot(dcar.xz, uCarD), sCar = dot(dcar.xz, vec2(-uCarD.y, uCarD.x));
      bool isCar = abs(aCar) < 2.5 && abs(sCar) < 1.15 && dcar.y > 0.40 && dcar.y < 1.7;   // above the tyre bottoms: the road beside / behind the car keeps its shadow
      if (!isCar && edgeF > 0.0 && sp.z > 0.0 && sp.z < 1.0){
        float bias = 0.0004 + 0.0008*(1.0 - cosT);
        vec2 tx = (1.5 + 1.5*uWx.z) / vec2(textureSize(uSM, 0));          // low sun (morning / evening): longer, softer shadow edges
        float sh = 0.0;                                                   // 5-tap soft filter (centre + 4 neighbours, slightly wider than before): about half the lookups of the old 3x3
        const vec2 SO[5] = vec2[5](vec2(0.0, 0.0), vec2(-1.2, 0.0), vec2(1.2, 0.0), vec2(0.0, -1.2), vec2(0.0, 1.2));
        for (int k = 0; k < 5; k++){
          float md = texture(uSM, sp.xy + SO[k]*tx).r;
          sh += (sp.z - bias > md) ? 1.0 : 0.0;
        }
        sh *= 0.2;
        float k = sh * nl * edgeF * uShK;
        c *= mix(vec3(1.0), mix(vec3(0.56, 0.62, 0.78), vec3(0.47, 0.55, 0.82), uWx.z), k);   // shade is lit by the blue sky: bluer when the sun is low
      }
    }
  }
  // ---- time of day: warm low sun (morning, afternoon, sunset): golden key light, soft haze that thickens with distance, glow round the sun ----
  float sunK = uWx.z;
  if (sunK > 0.002){
    float d0 = texture(uD, uv).r;
    bool sky = d0 > 0.99999;
    vec3 vd = normalize(uCF + (uv.x*2.0 - 1.0)*uTH.x*uCR + (uv.y*2.0 - 1.0)*uTH.y*uCU);
    float zn = d0*2.0 - 1.0;
    float ld = 2.0*uNF.x*uNF.y / (uNF.y + uNF.x - zn*(uNF.y - uNF.x));
    float dist = sky ? 7000.0 : ld / max(dot(vd, uCF), 0.25);
    float sd = max(dot(vd, uSunD), 0.0);
    float fa = sky ? 0.0 : 1.0 - exp(-dist*0.00040*sunK);
    vec3 fc = mix(vec3(0.78, 0.82, 0.86), vec3(1.00, 0.70, 0.42), sunK*(0.40 + 0.60*pow(sd, 3.0)));   // warm mist, brightest towards the sun
    fc += vec3(1.0, 0.82, 0.55)*pow(sd, 16.0)*0.35*sunK;
    c = mix(c, fc, fa);
    c *= mix(vec3(1.0), vec3(1.14, 0.96, 0.78), sunK);                                   // warm key light
    c += vec3(1.0, 0.60, 0.26)*pow(sd, 8.0)*0.30*sunK;                                   // glow round the low sun
  }
  // ---- god rays: sunlight streaming through the gaps between the trees ----
  // The depth buffer tells which pixels are open sky (depth = far plane). From every pixel we march towards the sun and count how much open sky we meet:
  // leaves / trunks / hills block it, the gaps let it through, so beams fan out from the sun between the branches. A little per-pixel jitter hides the banding.
  if (uRay > 0.001 && uSunUV.z > 0.0 && uSunD.y > -0.03){
    float dayK = smoothstep(-0.03, 0.08, uSunD.y) * (1.0 + 0.6*uWx.z);        // low sun = long strong beams
    vec2 toSun = uSunUV.xy - uv;
    float sdist = length(toSun * vec2(asp, 1.0));
    vec2 step1 = toSun * (0.92 / 7.0);
    float jit = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));   // interlaved-gradient noise
    vec2 sp = uv + step1 * jit; float acc = 0.0, w = 1.0, wsum = 0.0;
    for (int i = 0; i < 7; i++){
      sp += step1;
      float inside = step(0.0, sp.x) * step(sp.x, 1.0) * step(0.0, sp.y) * step(sp.y, 1.0);
      float open = step(0.99999, textureLod(uD, sp, 0.0).r) * inside;
      acc += open * w; wsum += w; w *= 0.85;
    }
    acc /= wsum;
    float here = step(0.99999, texture(uD, uv).r);                  // this pixel is open sky: shafts are only a faint glow there, so the sky does not wash out
    float reach = exp(-0.85*sdist) * 0.85 + 0.15;                    // strongest close to the sun, a soft tail far away
    // the beams belong in the air (trees / sky), never on the ground: a pixel whose view ray points down at the road would otherwise get a pale band
    // that is fixed on the screen (so it runs along with the car) wherever the march towards the sun happens to cross open sky
    vec3 vdR = normalize(uCF + (uv.x*2.0 - 1.0)*uTH.x*uCR + (uv.y*2.0 - 1.0)*uTH.y*uCU);
    float airK = smoothstep(-0.02, 0.12, vdR.y);
    float sh = acc * reach * uSunUV.z * dayK * uRay * mix(1.0, 0.22, here) * airK;
    vec3 rc = mix(vec3(1.00, 0.90, 0.70), vec3(1.00, 0.68, 0.38), uWx.z);   // warm white, golden at sunset
    c += rc * sh * 0.34;
  }
  // bloom (realistic glare): only the really bright parts glow - a tight halo plus a wide soft veil from blurry mips (both thresholded, so shadows and
  // the sky gradient stay clean), tinted only slightly by the light's colour and SCREEN-blended, so highlights roll off softly and never clip into flat white blobs
  vec2 px = 1.0 / uRes;
  const vec3 LW = vec3(0.299, 0.587, 0.114);
  mediump vec3 b = vec3(0.0);
  // bloom quality per graphics level:  Low (uBQ 0) = 1 tap on 2 blurred mips (cheap soft glow),  Normal (1) = 5 taps on 2 mips (the original),
  //                                    High (2) = 9 taps on 3 mips (smoother, rounder halo with a longer, softer falloff)
  // low-res bloom: uB is the 1/4-res thresholded + blurred-mip buffer built by a separate pass, so these taps hit a tiny texture (lod = old lod - 2)
  int nJ = (uBQ == 2) ? 3 : 2, nK = (uBQ == 0) ? 1 : 4;
  for (int j = 0; j < nJ; j++){
    float lod = (j == 0) ? 1.0 : ((j == 1) ? ((nJ == 3) ? 2.0 : 3.0) : 3.5);
    float rad = (((j == 0) ? 6.0 : ((j == 1) ? ((nJ == 3) ? 13.0 : 22.0) : 30.0))) * uBP.w;
    float wt = (nJ == 3) ? ((j == 0) ? 0.40 : ((j == 1) ? 0.33 : 0.27)) : ((j == 0) ? 0.55 : 0.45);
    mediump vec3 a = vec3(0.0);
    for (int k = 0; k < nK; k++){
      vec2 off = (nK == 1) ? vec2(0.0) : vec2(((k & 1) == 0) ? -1.0 : 1.0, (k < 2) ? -1.0 : 1.0) * 0.75;
      a += textureLod(uB, uv + off * rad * px, lod).rgb;
    }
    b += a * (wt / float(nK));
  }
  mediump vec3 bt = mix(vec3(1.0), uBTint, 0.30);                                    // mostly white glare, a hint of the light colour
  mediump vec3 wide = textureLod(uB, uv, 4.5).rgb;                        // the wide veil comes from bright areas only (no milky black level)
  mediump vec3 glow = (b * uBP.y * 0.50 + wide * uBP.z * 0.85) * bt * uBloom;
  glow = glow / (1.0 + glow * 1.6);                                          // soft shoulder: strong lights roll off gently instead of piling up into a flat artificial halo
  c = 1.0 - (1.0 - clamp(c, 0.0, 1.0)) * (1.0 - clamp(glow, 0.0, 0.55));    // screen blend
  // ---- look of each time of day (from the sun's height + side): morning cool/misty, noon clear and contrasty, afternoon golden, dusk blue-violet ----
  {
    float el = uSunD.y;
    float lowSun = 1.0 - smoothstep(0.10, 0.60, el);
    float noonK = smoothstep(0.55, 0.92, el);
    float morn = 1.0 - smoothstep(-0.25, 0.25, uSunD.x);
    float dayUp = smoothstep(-0.03, 0.10, el);
    float dusk = smoothstep(-0.24, -0.06, el) * (1.0 - smoothstep(-0.02, 0.06, el));
    float lm = dot(c, vec3(0.299, 0.587, 0.114));
    // morning: lifted, slightly bluish shadows + pale gold highlights, softer contrast
    float mK = lowSun * morn * dayUp;
    c = mix(c, c + vec3(0.020, 0.028, 0.040)*(1.0 - lm), mK*0.9);
    c *= mix(vec3(1.0), vec3(1.03, 1.00, 0.93), mK*smoothstep(0.35, 0.8, lm));
    // afternoon: rich golden light, warm shadows are kept deep
    float aK = lowSun * (1.0 - morn) * dayUp;
    c *= mix(vec3(1.0), vec3(1.08, 1.00, 0.86), aK*0.8);
    c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.0 + 0.10*aK);
    // noon: crisp, neutral-white light, a little more contrast and saturation
    c = mix(c, c*c*(3.0 - 2.0*c), noonK*0.20);
    c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.0 + 0.12*noonK);
    c *= 1.0 + 0.05*dayUp*(1.0 - dusk);                                         // bright sun: a little more exposure in daylight
    // dusk / blue hour: cool violet shadows, desaturated, a warm band is kept near the sun by the glow above
    float dl = dot(c, vec3(0.299, 0.587, 0.114));
    c = mix(c, vec3(dl)*vec3(0.78, 0.82, 1.12) + c*vec3(0.18, 0.14, 0.28)*0.5, dusk*0.55);
  }
  // colour grade
  c = mix(c, c*c*(3.0 - 2.0*c), 0.26);                                         // S-curve: deeper shadows, brighter highlights
  float l = dot(c, vec3(0.299, 0.587, 0.114));
  c = mix(vec3(l), c, 1.16);                                                   // a bit more colour
  c *= mix(vec3(0.96, 1.00, 1.05), vec3(1.04, 1.00, 0.94), smoothstep(0.20, 0.80, l));   // cool shadows, warm highlights
  c = mix(c, c*(2.51*c + 0.03) / (c*(2.43*c + 0.59) + 0.14), 0.30);            // filmic shoulder (ACES-like): sun and sky highlights roll off like a real camera sensor
  float r = length((uv - 0.5)*vec2(1.0, 0.9));
  c *= 1.0 - 0.22*smoothstep(0.40, 0.88, r);                                   // vignette
  {   // film grain + dither: fine, animated, strongest in the mid-tones; also hides colour banding in the sky
    float gl = dot(c, vec3(0.299, 0.587, 0.114));
    float g = fract(sin(dot(gl_FragCoord.xy + fract(uTime) * vec2(113.0, 57.0), vec2(12.9898, 78.233))) * 43758.5453) - 0.5;
    c += g * 0.030 * (1.0 - 0.7*abs(gl*2.0 - 1.0));
  }
  // speed lines: thin white streaks rushing outwards from the vanishing point, only near the edges of the screen, from ~100 km/h
  float lk = smoothstep(0.30, 0.85, uSpd);
  if (lk > 0.001){
    vec2 p = (uv - uVan) * vec2(asp, 1.0); float rr = length(p); float a = atan(p.y, p.x) * (64.0 / 6.2831853);
    float id = floor(a), f = fract(a);
    float h1 = hs(id), h2 = hs(id + 17.0), h3 = hs(id + 41.0), h4 = hs(id + 73.0);
    float t = fract(uTime * (1.1 + 1.6*h2) + h1);
    float head = mix(0.30, 1.35, t), len = 0.22 + 0.35*h3;
    float along = smoothstep(head - len, head, rr) * (1.0 - smoothstep(head, head + 0.03, rr));
    float lat = abs(f - 0.5) * (6.2831853 / 64.0) * rr;
    float line = (1.0 - smoothstep(0.0007, 0.0024, lat)) * along * step(0.42, h4);
    float edge = smoothstep(0.40, 0.80, rr);
    c += vec3(0.92, 0.96, 1.0) * line * edge * 0.40 * lk;
    c *= 1.0 - 0.14 * uSpd * smoothstep(0.35, 0.95, rr);                    // edges darken a little with speed
  }
  o = vec4(clamp(c, 0.0, 1.0), 1.0);
}
)GLSL";

static GLuint comp(GLenum t, const char* s){ GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &s, nullptr); glCompileShader(sh); return sh; }
static void freeFbo(){ if (gFbo) glDeleteFramebuffers(1, &gFbo); if (gTex) glDeleteTextures(1, &gTex); if (gDepth){ if (gDepthIsTex) glDeleteTextures(1, &gDepth); else glDeleteRenderbuffers(1, &gDepth); } gFbo = gTex = gDepth = 0; }

// ---- low-res bloom pass: bright-pass + downsample the scene to 1/4 size once per frame, then build mips of that small buffer ----
static const char* FSB = R"GLSL(#version 300 es
precision mediump float;   // v22
uniform sampler2D uS; uniform highp vec2 uPx; uniform highp vec2 uInv; uniform vec4 uBP;
out vec4 o;
void main(){
  highp vec2 uv = gl_FragCoord.xy * uInv;
  vec3 acc = vec3(0.0);
  for (int k = 0; k < 4; k++){
    highp vec2 off = vec2(((k & 1) == 0) ? -1.0 : 1.0, (k < 2) ? -1.0 : 1.0) * uPx;
    vec3 sm = texture(uS, uv + off).rgb;
    float kn = clamp((dot(sm, vec3(0.299, 0.587, 0.114)) - uBP.x) / 0.40, 0.0, 1.0);
    acc += sm * (kn * kn * (3.0 - 2.0*kn));
  }
  o = vec4(acc * 0.25, 1.0);
}
)GLSL";
static GLuint gBFbo = 0, gBTex = 0, gBProg = 0; static int gBW = 0, gBH = 0; static bool gBFailed = false;
static GLint uBL = -1, bS = -1, bPx = -1, bInv = -1, bBP = -1;
static bool ensureBloom(int W, int H){
    if (gBFailed) return false;
    const int bw = W / 4 > 16 ? W / 4 : 16, bh = H / 4 > 16 ? H / 4 : 16;
    if (!gBProg){
        gBProg = glCreateProgram(); glAttachShader(gBProg, comp(GL_VERTEX_SHADER, VS)); glAttachShader(gBProg, comp(GL_FRAGMENT_SHADER, FSB)); glLinkProgram(gBProg);
        GLint ok = 0; glGetProgramiv(gBProg, GL_LINK_STATUS, &ok); if (!ok){ gBFailed = true; return false; }
        bS = glGetUniformLocation(gBProg, "uS"); bPx = glGetUniformLocation(gBProg, "uPx"); bInv = glGetUniformLocation(gBProg, "uInv"); bBP = glGetUniformLocation(gBProg, "uBP");
    }
    if (gBFbo && gBW == bw && gBH == bh) return true;
    if (gBFbo) glDeleteFramebuffers(1, &gBFbo); if (gBTex) glDeleteTextures(1, &gBTex);
    gBW = bw; gBH = bh;
    glGenTextures(1, &gBTex); glBindTexture(GL_TEXTURE_2D, gBTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, bw, bh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &gBFbo); glBindFramebuffer(GL_FRAMEBUFFER, gBFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gBTex, 0);
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok){ gBFailed = true; return false; }
    return true;
}

static bool ensure(int W, int H){
    if (gFailed) return false;
    if (gFbo && gW == W && gH == H && gDepthIsTex == wantDepth) return true;
    if (!gProg){
        gProg = glCreateProgram(); glAttachShader(gProg, comp(GL_VERTEX_SHADER, VS)); glAttachShader(gProg, comp(GL_FRAGMENT_SHADER, FS)); glLinkProgram(gProg);
        GLint ok = 0; glGetProgramiv(gProg, GL_LINK_STATUS, &ok); if (!ok){ gFailed = true; return false; }
        uS = glGetUniformLocation(gProg, "uS"); uBL = glGetUniformLocation(gProg, "uB"); uRes = glGetUniformLocation(gProg, "uRes"); glGenVertexArrays(1, &gVao);
        uD = glGetUniformLocation(gProg, "uD"); uWx = glGetUniformLocation(gProg, "uWx"); uNF = glGetUniformLocation(gProg, "uNF"); uCF = glGetUniformLocation(gProg, "uCF");
        uCR = glGetUniformLocation(gProg, "uCR"); uCU = glGetUniformLocation(gProg, "uCU"); uTH = glGetUniformLocation(gProg, "uTH");
        uSunD = glGetUniformLocation(gProg, "uSunD"); uSunUV = glGetUniformLocation(gProg, "uSunUV");
        uBloomL = glGetUniformLocation(gProg, "uBloom"); uBQL = glGetUniformLocation(gProg, "uBQ"); uSpdL = glGetUniformLocation(gProg, "uSpd"); uTimeL = glGetUniformLocation(gProg, "uTime");
        uVanL = glGetUniformLocation(gProg, "uVan"); uCarUVL = glGetUniformLocation(gProg, "uCarUV"); uBTintL = glGetUniformLocation(gProg, "uBTint"); uBPL = glGetUniformLocation(gProg, "uBP"); uRayL = glGetUniformLocation(gProg, "uRay");
        uSMl = glGetUniformLocation(gProg, "uSM"); uLVPl = glGetUniformLocation(gProg, "uLVP"); uEyel = glGetUniformLocation(gProg, "uEye"); uZNFl = glGetUniformLocation(gProg, "uZNF"); uShKl = glGetUniformLocation(gProg, "uShK"); uLdl = glGetUniformLocation(gProg, "uLd"); uCarCl = glGetUniformLocation(gProg, "uCarC"); uCarDl = glGetUniformLocation(gProg, "uCarD"); uJitL = glGetUniformLocation(gProg, "uJ"); uAOl = glGetUniformLocation(gProg, "uAO"); uSharpL = glGetUniformLocation(gProg, "uSharp");
    }
    freeFbo(); gW = W; gH = H; gDepthIsTex = wantDepth;
    glGenTextures(1, &gTex); glBindTexture(GL_TEXTURE_2D, gTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &gFbo); glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gTex, 0);
    if (gDepthIsTex){      // weather: sampled depth (distance fog, sky mask)
        glGenTextures(1, &gDepth); glBindTexture(GL_TEXTURE_2D, gDepth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, W, H, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, gDepth, 0);
    } else {
        glGenRenderbuffers(1, &gDepth); glBindRenderbuffer(GL_RENDERBUFFER, gDepth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gDepth);
    }
    const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!ok){ freeFbo(); gFailed = true; return false; }
    return true;
}


// ================= TAAU: temporal anti-aliasing + upscaling =================
// The scene is drawn into the (smaller) off-screen buffer with a tiny sub-pixel shift of the camera every frame (Halton jitter).
// resolve() then rebuilds a full-size picture: it re-projects last frame's result with the depth buffer (camera motion; the car has its own motion),
// clamps it to what the new frame can plausibly show (no ghosts) and blends the new samples in. Result = smooth edges + more detail than the raw low-res picture.
// Not used in the cockpit views (the cabin pass wipes the depth buffer) and in the lobby: there the old plain upscale is used.
static bool taaWant = false;                   // Settings > Graphics > TAAU
static bool taaCapNow = false;                 // this frame TAAU is allowed (scene drawn at <= taaMax of the screen size, depth buffer kept)
static bool taaOn = false;                     // this frame is jittered and gets resolved
static bool taaFailed = false;
static float taaMax = 0.667f;                  // internal render scale, fixed by the TAAU mode (DLSS style): Native AA 1.0, Quality 0.667, Balanced 0.58, Performance 0.50, Ultra Performance 0.333
static float jit[2] = {0.f, 0.f}; static int jitI = 0;
static GLuint tProg = 0, hTex[2] = {0, 0}, hFbo[2] = {0, 0}; static int hW = 0, hH = 0, hCur = 0; static bool hValid = false;
static GLint tC = -1, tD, tH, tOut, tIn, tJ, tIVP, tPVP, tEyeD, tCarRel, tCarMv, tCarDir, tReset, tZ, tDc, tCab, tDynN, tDynC, tDynM;
static float curVPr[16], prvVPr[16], curEye[3] = {0, 0, 0}, prvEye[3] = {0, 0, 0}, prvCarC[3] = {0, 0, 0}; static bool camSet = false;

static int trN = 0; static float dynC[32], dynM[32];   // other moving cars (traffic): world position + heading, and how far each moved this frame
static void dynAdd(float x, float y, float z, float fx, float fz, float mx, float my, float mz){
    if (trN >= 8) return; float* c = dynC + trN*4; float* m = dynM + trN*4; c[0] = x; c[1] = y; c[2] = z; c[3] = fx; m[0] = mx; m[1] = my; m[2] = mz; m[3] = fz; trN++;
}
static GLuint wdTex = 0, wdFbo = 0; static int wdW = 0, wdH = 0; static bool taaCab = false;   // cockpit views: the cabin pass wipes the depth buffer, so the world's depth is copied away first
static void saveWorldDepth(){
    if (!taaOn || !gFbo || !gDepthIsTex) return;
    if (!wdFbo || wdW != gW || wdH != gH){
        if (wdFbo) glDeleteFramebuffers(1, &wdFbo); if (wdTex) glDeleteTextures(1, &wdTex);
        glGenTextures(1, &wdTex); glBindTexture(GL_TEXTURE_2D, wdTex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, gW, gH, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &wdFbo); glBindFramebuffer(GL_FRAMEBUFFER, wdFbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, wdTex, 0);
        const GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE);
        const bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
        if (!ok){ glDeleteFramebuffers(1, &wdFbo); glDeleteTextures(1, &wdTex); wdFbo = wdTex = 0; taaCab = false; return; }
        wdW = gW; wdH = gH;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, gFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, wdFbo);
    glBlitFramebuffer(0, 0, gW, gH, 0, 0, gW, gH, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, gFbo);
    taaCab = true;
}
static float halton(int i, int b){ float f = 1.f, r = 0.f; while (i > 0){ f /= (float)b; r += f * (float)(i % b); i /= b; } return r; }
static bool inv4(const float* m, float* out){          // 4x4 inverse in double (column-major in / out)
    double a[16], r[16]; for (int i = 0; i < 16; i++) a[i] = m[i];
    r[0]  =  a[5]*a[10]*a[15] - a[5]*a[11]*a[14] - a[9]*a[6]*a[15] + a[9]*a[7]*a[14] + a[13]*a[6]*a[11] - a[13]*a[7]*a[10];
    r[4]  = -a[4]*a[10]*a[15] + a[4]*a[11]*a[14] + a[8]*a[6]*a[15] - a[8]*a[7]*a[14] - a[12]*a[6]*a[11] + a[12]*a[7]*a[10];
    r[8]  =  a[4]*a[9]*a[15]  - a[4]*a[11]*a[13] - a[8]*a[5]*a[15] + a[8]*a[7]*a[13] + a[12]*a[5]*a[11] - a[12]*a[7]*a[9];
    r[12] = -a[4]*a[9]*a[14]  + a[4]*a[10]*a[13] + a[8]*a[5]*a[14] - a[8]*a[6]*a[13] - a[12]*a[5]*a[10] + a[12]*a[6]*a[9];
    r[1]  = -a[1]*a[10]*a[15] + a[1]*a[11]*a[14] + a[9]*a[2]*a[15] - a[9]*a[3]*a[14] - a[13]*a[2]*a[11] + a[13]*a[3]*a[10];
    r[5]  =  a[0]*a[10]*a[15] - a[0]*a[11]*a[14] - a[8]*a[2]*a[15] + a[8]*a[3]*a[14] + a[12]*a[2]*a[11] - a[12]*a[3]*a[10];
    r[9]  = -a[0]*a[9]*a[15]  + a[0]*a[11]*a[13] + a[8]*a[1]*a[15] - a[8]*a[3]*a[13] - a[12]*a[1]*a[11] + a[12]*a[3]*a[9];
    r[13] =  a[0]*a[9]*a[14]  - a[0]*a[10]*a[13] - a[8]*a[1]*a[14] + a[8]*a[2]*a[13] + a[12]*a[1]*a[10] - a[12]*a[2]*a[9];
    r[2]  =  a[1]*a[6]*a[15]  - a[1]*a[7]*a[14]  - a[5]*a[2]*a[15] + a[5]*a[3]*a[14] + a[13]*a[2]*a[7]  - a[13]*a[3]*a[6];
    r[6]  = -a[0]*a[6]*a[15]  + a[0]*a[7]*a[14]  + a[4]*a[2]*a[15] - a[4]*a[3]*a[14] - a[12]*a[2]*a[7]  + a[12]*a[3]*a[6];
    r[10] =  a[0]*a[5]*a[15]  - a[0]*a[7]*a[13]  - a[4]*a[1]*a[15] + a[4]*a[3]*a[13] + a[12]*a[1]*a[7]  - a[12]*a[3]*a[5];
    r[14] = -a[0]*a[5]*a[14]  + a[0]*a[6]*a[13]  + a[4]*a[1]*a[14] - a[4]*a[2]*a[13] - a[12]*a[1]*a[6]  + a[12]*a[2]*a[5];
    r[3]  = -a[1]*a[6]*a[11]  + a[1]*a[7]*a[10]  + a[5]*a[2]*a[11] - a[5]*a[3]*a[10] - a[9]*a[2]*a[7]   + a[9]*a[3]*a[6];
    r[7]  =  a[0]*a[6]*a[11]  - a[0]*a[7]*a[10]  - a[4]*a[2]*a[11] + a[4]*a[3]*a[10] + a[8]*a[2]*a[7]   - a[8]*a[3]*a[6];
    r[11] = -a[0]*a[5]*a[11]  + a[0]*a[7]*a[9]   + a[4]*a[1]*a[11] - a[4]*a[3]*a[9]  - a[8]*a[1]*a[7]   + a[8]*a[3]*a[5];
    r[15] =  a[0]*a[5]*a[10]  - a[0]*a[6]*a[9]   - a[4]*a[1]*a[10] + a[4]*a[2]*a[9]  + a[8]*a[1]*a[6]   - a[8]*a[2]*a[5];
    const double det = a[0]*r[0] + a[1]*r[4] + a[2]*r[8] + a[3]*r[12];
    if (fabs(det) < 1e-30) return false;
    const double id = 1.0 / det; for (int i = 0; i < 16; i++) out[i] = (float)(r[i] * id);
    return true;
}

static const char* FST = R"GLSL(#version 300 es
precision highp float;
precision highp int;
uniform highp sampler2D uC;     // this frame's scene colour (render size, jittered)
uniform highp sampler2D uDp;    // this frame's depth
uniform highp sampler2D uH;     // history: last resolved frame (screen size)
uniform vec2 uOut, uIn, uJ, uCarDir;
uniform mat4 uIVP, uPVP;        // inverse of this frame's (eye-relative) view-projection, previous frame's (eye-relative) view-projection
uniform vec3 uEyeD, uCarRel, uCarMv;   // eye - previous eye, car centre - eye, car movement since the last frame
uniform float uReset;
uniform int uDynN; uniform vec4 uDynC[8], uDynM[8];   // traffic cars: centre (xyz, heading x), movement this frame (xyz, heading z)
uniform highp sampler2D uDc; uniform float uCab;   // cockpit: uDc = the cabin's depth (marks cabin pixels), uDp then holds the world's depth
uniform vec2 uZ;                 // near / far of the scene projection
out vec4 o;
vec3 hist(vec2 uv){     // Catmull-Rom history lookup (5 bilinear taps): keeps the picture sharp while it is re-projected every frame
  vec2 pos = uv * uOut; vec2 c = floor(pos - 0.5) + 0.5; vec2 f = pos - c;
  vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f), w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f);
  vec2 w12 = w1 + w2, off = w2 / w12;
  vec2 t0 = (c - 1.0) / uOut, t3 = (c + 2.0) / uOut, t12 = (c + off) / uOut;
  vec3 r = textureLod(uH, vec2(t12.x, t0.y), 0.0).rgb * (w12.x*w0.y) + textureLod(uH, vec2(t0.x, t12.y), 0.0).rgb * (w0.x*w12.y)
         + textureLod(uH, t12, 0.0).rgb * (w12.x*w12.y)
         + textureLod(uH, vec2(t3.x, t12.y), 0.0).rgb * (w3.x*w12.y) + textureLod(uH, vec2(t12.x, t3.y), 0.0).rgb * (w12.x*w3.y);
  float ws = w12.x*w0.y + w0.x*w12.y + w12.x*w12.y + w3.x*w12.y + w12.x*w3.y;
  return max(r / ws, 0.0);
}
vec3 toY(vec3 c){ return vec3(dot(c, vec3(0.25, 0.5, 0.25)), dot(c, vec3(0.5, 0.0, -0.5)), dot(c, vec3(-0.25, 0.5, -0.25))); }     // RGB -> YCoCg
vec3 fromY(vec3 c){ return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }
vec3 tm(vec3 c){ return c / (1.0 + dot(c, vec3(0.25, 0.5, 0.25))); }      // blend in a tone-mapped space: a bright sun / lamp pixel can not flicker the whole neighbourhood
vec3 itm(vec3 c){ return c / max(1.0 - dot(c, vec3(0.25, 0.5, 0.25)), 0.02); }
vec3 clipBox(vec3 lo, vec3 hi, vec3 h){      // pull the old colour towards the middle of the plausible colour box (keeps detail, kills ghosts)
  vec3 ce = 0.5*(lo + hi), e = 0.5*(hi - lo) + 1e-4, v = h - ce, a = abs(v / e);
  float m = max(a.x, max(a.y, a.z)); return m > 1.0 ? ce + v / m : h;
}
void main(){
  vec2 uv = gl_FragCoord.xy / uOut;
  vec2 pin = (uv + 0.5*uJ) * uIn;
  ivec2 base = ivec2(floor(pin)), lim = ivec2(uIn) - 1;
  vec3 sum = vec3(0.0), m1 = vec3(0.0), m2 = vec3(0.0), mn = vec3(1e4), mx = vec3(-1e4), cmn = vec3(1e4), cmx = vec3(-1e4); float ws = 0.0, dmin = 1.0, wn = 0.0, dsum = 0.0, dsum2 = 0.0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++){
    ivec2 tq = base + ivec2(x, y), tp = clamp(tq, ivec2(0), lim);
    vec3 col = tm(texelFetch(uC, tp, 0).rgb);
    vec2 d = (vec2(tq) + 0.5) - pin; float x2 = min(dot(d, d), 4.0);
    float t1 = 0.4*x2 - 1.0, t2 = 0.25*x2 - 1.0; float w = (1.5625*t1*t1 - 0.5625) * t2*t2;   // v93: Lanczos-2 (FSR2-style) instead of a gaussian: sharper, keeps real detail from the jittered samples
    sum += col * w; ws += w; wn = max(wn, w); cmn = min(cmn, col); cmx = max(cmx, col);
    vec3 q = toY(col); m1 += q; m2 += q*q; mn = min(mn, q); mx = max(mx, q);
    float dz = texelFetch(uDp, tp, 0).r; dmin = min(dmin, dz); dsum += dz; dsum2 += dz*dz;
  }
  // v93 reactive mask: thin, leafy or fenced surfaces (grass, trees, wires, fences) show a lot of depth variation inside one 3x3 block and flicker when the
  // history is trusted too much. Linear depth variance is compared to the distance, so far-away flat ground does not trigger it.
  float dvar = max(dsum2 / 9.0 - (dsum / 9.0)*(dsum / 9.0), 0.0);
  float react = clamp(sqrt(dvar) * 900.0, 0.0, 1.0);
  vec3 cur = clamp(sum / max(ws, 1e-3), cmn, cmx);   // Lanczos has small negative lobes: keep the result inside the local colour range (no ringing)
  vec3 res = cur;
  if (uReset < 0.5){
    vec3 mean = m1 / 9.0, sd = sqrt(max(m2 / 9.0 - mean*mean, 0.0));
    float up = clamp(uOut.x / uIn.x, 1.0, 3.0);   // upscale ratio
    float gam = 1.15 + 0.22*(up - 1.0) + 0.35*react;   // reactive (leafy / thin) pixels: wider box = less flicker       // fewer real samples per pixel -> a wider colour box keeps the picture calm
    vec3 lo = max(mean - gam*sd, mn), hi = min(mean + gam*sd, mx);
    vec4 wr = uIVP * vec4(uv*2.0 - 1.0, dmin*2.0 - 1.0, 1.0);
    vec3 rel = wr.xyz / wr.w;
    vec3 rp = rel + uEyeD;
    bool cabPx = uCab > 0.5 && texelFetch(uDc, clamp(base, ivec2(0), lim), 0).r < 0.99999;   // the cockpit is bolted to the camera: it does not move on screen
    vec3 cc = rel - uCarRel; vec2 sdr = vec2(-uCarDir.y, uCarDir.x);
    if (abs(dot(cc.xz, uCarDir)) < 2.8 && abs(dot(cc.xz, sdr)) < 1.3 && cc.y > 0.12 && cc.y < 1.95) rp -= uCarMv;
    else for (int i = 0; i < 8; i++){      // other cars drive with themselves, not with the world: no ghost trail behind traffic
      if (i >= uDynN) break;
      vec3 dc = rel - uDynC[i].xyz; vec2 fw = vec2(uDynC[i].w, uDynM[i].w), sw = vec2(-fw.y, fw.x);
      if (abs(dot(dc.xz, fw)) < 3.2 && abs(dot(dc.xz, sw)) < 1.4 && dc.y > 0.12 && dc.y < 2.4){ rp -= uDynM[i].xyz; break; }
    }
    vec4 pc = uPVP * vec4(rp, 1.0);
    vec2 puv = pc.xy / pc.w * 0.5 + 0.5; if (cabPx) puv = uv;
    if ((pc.w > 0.0 || cabPx) && puv.x > 0.0 && puv.x < 1.0 && puv.y > 0.0 && puv.y < 1.0){
      // history depth (stored in alpha, log2 of view distance): if the old picture showed something at a very different distance, this pixel was just uncovered -> do not reuse it (no ghost trails behind cars, poles, trees)
      vec2 hp = puv * uOut - 0.5; ivec2 h0 = ivec2(floor(hp)), hl = ivec2(uOut) - 1; float lz = log2(max(pc.w, 0.1)), dd = 9.0;
      for (int k = 0; k < 4; k++) dd = min(dd, abs(lz - texelFetch(uH, clamp(h0 + ivec2(k & 1, k >> 1), ivec2(0), hl), 0).a * 13.0));   // 2x2 block: only a real depth jump counts, not a thin edge
      bool occl = !cabPx && pc.w < 3000.0 && dd > 0.16;
      vec3 h = tm(hist(puv)), hy = toY(h), hc = clipBox(lo, hi, hy);
      float mv = length((puv - uv) * uOut);                               // how far the picture moved (screen pixels)
      float a = 0.065 + clamp(mv / 24.0, 0.0, 0.12) + clamp(length(hy - hc) * 3.0, 0.0, 0.7);   // still picture: long accumulation = very clean edges; fast motion / disocclusion: new frame wins
      a *= mix(0.75, 1.3, wn);                     // the closer a real sample sits to this pixel's centre, the more it is trusted
      a = max(a, 0.18 * react);                    // v93: reactive pixels never accumulate for long
      res = mix(fromY(hc), cur, occl ? 0.90 : clamp(a, 0.05, 0.85));
    }
  }
  float zc = 2.0*uZ.x*uZ.y / (uZ.y + uZ.x - (dmin*2.0 - 1.0)*(uZ.y - uZ.x));
  o = vec4(clamp(itm(res), 0.0, 1.0), clamp(log2(max(zc, 0.1)) / 13.0, 0.0, 1.0));   // alpha = distance of this pixel (for the next frame's disocclusion test)
}
)GLSL";

static bool ensureTaa(int W, int H){
    if (taaFailed) return false;
    if (!tProg){
        GLuint vs = comp(GL_VERTEX_SHADER, VS), fs = comp(GL_FRAGMENT_SHADER, FST);
        tProg = glCreateProgram(); glAttachShader(tProg, vs); glAttachShader(tProg, fs); glLinkProgram(tProg);
        GLint ok = 0; glGetProgramiv(tProg, GL_LINK_STATUS, &ok); if (!ok){ glDeleteProgram(tProg); tProg = 0; return false; }
        tC = glGetUniformLocation(tProg, "uC"); tD = glGetUniformLocation(tProg, "uDp"); tH = glGetUniformLocation(tProg, "uH"); tOut = glGetUniformLocation(tProg, "uOut"); tIn = glGetUniformLocation(tProg, "uIn");
        tJ = glGetUniformLocation(tProg, "uJ"); tIVP = glGetUniformLocation(tProg, "uIVP"); tPVP = glGetUniformLocation(tProg, "uPVP"); tEyeD = glGetUniformLocation(tProg, "uEyeD");
        tCarRel = glGetUniformLocation(tProg, "uCarRel"); tCarMv = glGetUniformLocation(tProg, "uCarMv"); tCarDir = glGetUniformLocation(tProg, "uCarDir"); tReset = glGetUniformLocation(tProg, "uReset"); tZ = glGetUniformLocation(tProg, "uZ"); tDc = glGetUniformLocation(tProg, "uDc"); tDynN = glGetUniformLocation(tProg, "uDynN"); tDynC = glGetUniformLocation(tProg, "uDynC"); tDynM = glGetUniformLocation(tProg, "uDynM"); tCab = glGetUniformLocation(tProg, "uCab");
    }
    if (hFbo[0] && hW == W && hH == H) return true;
    for (int i = 0; i < 2; i++){ if (hFbo[i]) glDeleteFramebuffers(1, &hFbo[i]); if (hTex[i]) glDeleteTextures(1, &hTex[i]); hFbo[i] = hTex[i] = 0; }
    // v93: the history is kept in 16-bit float (8-bit rounds away the small corrections of a slow accumulation -> crawling / banding). Falls back to 8-bit when the phone can not render to it.
    for (int pass = ((long)W * H <= 2600000L ? 0 : 1); pass < 2; pass++){
        bool okAll = true;
        for (int i = 0; i < 2; i++){
            glGenTextures(1, &hTex[i]); glBindTexture(GL_TEXTURE_2D, hTex[i]);
            if (pass == 0) glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, W, H, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
            else glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glGenFramebuffers(1, &hFbo[i]); glBindFramebuffer(GL_FRAMEBUFFER, hFbo[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hTex[i], 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR){ okAll = false; break; }
        }
        if (okAll) break;
        for (int i = 0; i < 2; i++){ if (hFbo[i]) glDeleteFramebuffers(1, &hFbo[i]); if (hTex[i]) glDeleteTextures(1, &hTex[i]); hFbo[i] = hTex[i] = 0; }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if (pass == 1) return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (glGetError() == GL_OUT_OF_MEMORY){ for (int i = 0; i < 2; i++){ glDeleteFramebuffers(1, &hFbo[i]); glDeleteTextures(1, &hTex[i]); hFbo[i] = hTex[i] = 0; } return false; }   // low on memory: TAAU switches itself off instead of the app being killed
    hW = W; hH = H; hValid = false;
    return true;
}
// per frame, right after begin(): decides whether this frame is TAAU and picks the sub-pixel shift (16-phase Halton, in NDC of the render buffer)
static void taaFrame(bool on){
    taaCab = false;
    trN = 0;
    taaOn = on && taaWant && !taaFailed && gDepthIsTex && gFbo && gW > 0 && gH > 0;
    if (!taaOn){ jit[0] = jit[1] = 0.f; hValid = false; camSet = false; return; }
    jitI = (jitI + 1) & 63;                                            // v93: 64 phases (FSR2 asks for ~8*ratio^2): enough samples to rebuild even a 3x upscale
    jit[0] = (halton(jitI + 1, 2) - 0.5f) * 2.f / (float)gW; jit[1] = (halton(jitI + 1, 3) - 0.5f) * 2.f / (float)gH;
}
// VPr = projection (WITHOUT jitter) x view rotation (WITHOUT the eye translation): all maths stays near the camera, so it is precise on a 5 km map
static void taaSetCamera(const float* VPr, const float* eye){ memcpy(curVPr, VPr, 64); memcpy(curEye, eye, 12); camSet = true; }
// the TAAU pass: returns the texture the bloom / final pass should read (the resolved full-size picture, or the plain scene buffer)
static GLuint resolve(int W, int H){
    if (!taaOn || !camSet || !gDepthIsTex || !gDepth) return gTex;
    float ivp[16];
    if (!ensureTaa(W, H)){ taaFailed = true; hValid = false; taaOn = false; return gTex; }      // shader / buffer could not be created: TAAU stays off, the game keeps running
    if (!inv4(curVPr, ivp)){ hValid = false; return gTex; }
    const int wr = hCur, rd = hCur ^ 1;
    glBindFramebuffer(GL_FRAMEBUFFER, hFbo[wr]); glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_FALSE);
    glUseProgram(tProg);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gTex); glUniform1i(tC, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, (taaCab && wdTex) ? wdTex : gDepth); glUniform1i(tD, 1);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, gDepth); glUniform1i(tDc, 3); glUniform1f(tCab, (taaCab && wdTex) ? 1.f : 0.f);   // gDepth = the cabin's own depth: marks the cockpit pixels
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, hTex[rd]); glUniform1i(tH, 2);
    glUniform2f(tOut, (float)W, (float)H); glUniform2f(tIn, (float)gW, (float)gH); glUniform2f(tJ, jit[0], jit[1]);
    glUniformMatrix4fv(tIVP, 1, GL_FALSE, ivp); glUniformMatrix4fv(tPVP, 1, GL_FALSE, hValid ? prvVPr : curVPr);
    const float* pe = hValid ? prvEye : curEye;
    glUniform3f(tEyeD, curEye[0] - pe[0], curEye[1] - pe[1], curEye[2] - pe[2]);
    glUniform3f(tCarRel, carC[0] - curEye[0], carC[1] - curEye[1], carC[2] - curEye[2]);
    if (hValid) glUniform3f(tCarMv, carC[0] - prvCarC[0], carC[1] - prvCarC[1], carC[2] - prvCarC[2]); else glUniform3f(tCarMv, 0.f, 0.f, 0.f);
    glUniform2f(tCarDir, carD[0], carD[1]); glUniform1f(tReset, hValid ? 0.f : 1.f); glUniform2f(tZ, zNear, zFar);
    { float dc[32], dm[32]; for (int i = 0; i < 8; i++){ for (int k = 0; k < 4; k++){ dc[i*4+k] = dynC[i*4+k]; dm[i*4+k] = dynM[i*4+k]; } if (i < trN){ dc[i*4] -= curEye[0]; dc[i*4+1] -= curEye[1]; dc[i*4+2] -= curEye[2]; } }
      glUniform1i(tDynN, hValid ? trN : 0); glUniform4fv(tDynC, 8, dc); glUniform4fv(tDynM, 8, dm); }
    glBindVertexArray(gVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, W, H);
    memcpy(prvVPr, curVPr, 64); memcpy(prvEye, curEye, 12); memcpy(prvCarC, carC, 12); hValid = true; hCur = rd; camSet = false;
    return hTex[wr];
}

// start of the frame: redirect drawing into the off-screen buffer. Returns false when post-processing is off (then draw to the screen as usual).
// dynamic resolution: the off-screen buffer shrinks (85..100%) when frames run slow and grows back when there is headroom; the final pass upscales it to full size
// v14 mid-range governor: aims for 42-48 fps (not 60), so a mid-range phone settles at a steady 40-45 fps instead of stuttering at its limit.
//   stage 1: the render resolution drops (down to 70 %) while frames are slower than ~43 fps and rises again above ~50 fps
//   stage 2: if it is still slow at 70 %, the sun shadow pass is switched off (the most expensive extra); it only returns once the game runs at 55+ fps at full resolution
static float dynScale = 1.f; static float dynAvg = 0.0166f; static int dynN = 0, dynSlow = 0; static bool autoNoShadow = false;
static float lowFloor = 0.70f;                 // v621: lowest render scale. The straight highway sets 0.50: weak phones (e.g. Itel A80) can go further down to hold ~30+ fps
static bool liteFx = false; static int liteSlow = 0;   // v621: last resort on weak phones: bloom + god rays off (the cheapest-looking things to lose)
static void adapt(double dtReal){
    if (dtReal <= 0.0 || dtReal > 0.1) return;                                   // paused / hitch: ignore
    dynAvg += ((float)dtReal - dynAvg) * 0.06f;
    if (++dynN < 30) return; dynN = 0;
    // TAAU: the scene is drawn at <= 75 % and rebuilt to full size, so the governor may go lower (down to 55 %) before the shadows are sacrificed
    const float cap = taaCapNow ? taaMax : 1.f;
    const float fl = taaCapNow ? cap : ((lowFloor < 0.70f && autoNoShadow) ? lowFloor : 0.70f);   // below 70 % only once the sun shadows are already switched off
    if (dynAvg > 0.0235f && dynScale > fl + 0.001f) dynScale -= 0.05f;          // slower than ~43 fps: lower the resolution one step
    else if (dynAvg < 0.0200f && dynScale < cap - 0.001f) dynScale += 0.05f;    // faster than ~50 fps: raise it again
    if (dynScale > cap) dynScale = cap; if (dynScale < fl) dynScale = fl;
    const float slowAt = taaCapNow ? fl + 0.04f : 0.71f;
    if (!autoNoShadow){ dynSlow = (dynScale < slowAt && dynAvg > 0.0245f) ? dynSlow + 1 : 0; if (dynSlow >= 4){ autoNoShadow = true; dynSlow = 0; } }
    else if (dynScale > cap - 0.001f && dynAvg < 0.0180f){ if (++dynSlow >= 12){ autoNoShadow = false; dynSlow = 0; } } else dynSlow = 0;
    if (lowFloor >= 0.70f){ liteFx = false; liteSlow = 0; }                      // other maps never use the last-resort mode
    else if (!liteFx){ liteSlow = (autoNoShadow && dynScale <= lowFloor + 0.001f && dynAvg > 0.0245f) ? liteSlow + 1 : 0; if (liteSlow >= 4){ liteFx = true; liteSlow = 0; } }
    else { liteSlow = (dynScale >= 0.69f && dynAvg < 0.0180f) ? liteSlow + 1 : 0; if (liteSlow >= 12){ liteFx = false; liteSlow = 0; } }
}
static bool begin(int W, int H, bool wanted){
    if (!wanted || W < 16 || H < 16) return false;
    if (taaCapNow) dynScale = taaMax;                                            // TAAU modes use a fixed render scale
    const int fw = (int)(W * dynScale + 0.5f) & ~1, fh = (int)(H * dynScale + 0.5f) & ~1;
    if (!ensure(fw, fh)) return false;
    glBindFramebuffer(GL_FRAMEBUFFER, gFbo); glViewport(0, 0, fw, fh); return true;
}
// end of the frame: bloom + grade + vignette onto the screen
static void end(int W, int H){
    if (!gDepthIsTex && gFbo){ glBindFramebuffer(GL_FRAMEBUFFER, gFbo); const GLenum inv[1] = {GL_DEPTH_ATTACHMENT}; glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, inv); }   // depth is not needed after the scene: skip the memory write-back (tile GPUs)
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, W, H);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
    const GLuint srcTex = resolve(W, H);                       // TAAU: full-size, anti-aliased picture (or the plain scene buffer when TAAU is off)
    const bool taaRes = srcTex != gTex; const float srcW = taaRes ? (float)W : (float)gW, srcH = taaRes ? (float)H : (float)gH;
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, srcTex);
    const bool bloomOk = bloom > 0.f && ensureBloom(W, H);
    if (bloomOk){
        glBindFramebuffer(GL_FRAMEBUFFER, gBFbo); glViewport(0, 0, gBW, gBH);
        glUseProgram(gBProg); glUniform1i(bS, 0); glUniform2f(bPx, 1.f / srcW, 1.f / srcH); glUniform2f(bInv, 1.f / (float)gBW, 1.f / (float)gBH); glUniform4f(bBP, bThr, bGain, bSoft, bRad);
        glBindVertexArray(gVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, W, H);
        glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gBTex); glGenerateMipmap(GL_TEXTURE_2D); glActiveTexture(GL_TEXTURE0);
    }
    glUseProgram(gProg); glUniform1i(uS, 0); glUniform2f(uJitL, taaRes ? jit[0] : 0.f, taaRes ? jit[1] : 0.f); glUniform1f(uSharpL, taaRes ? fminf(0.80f, 0.40f + 0.30f * fmaxf((float)W / (float)gW - 1.f, 0.f) * 1.f) : 0.f); glUniform2f(uRes, (float)W, (float)H); glUniform1f(uBloomL, bloomOk ? bloom : 0.f); glUniform1i(uBL, 2); glUniform1i(uBQL, bloomQ);
    glUniform1f(uSpdL, fxSpeed); glUniform1f(uTimeL, fxTime);
    glUniform2f(uVanL, fxVan[0], fxVan[1]); glUniform2f(uCarUVL, fxCar[0], fxCar[1]);
    glUniform3fv(uBTintL, 1, bTint); glUniform4f(uBPL, bThr, bGain, bSoft, bRad);
    glUniform1f(uRayL, gDepthIsTex ? rays : 0.f);
    if (gDepthIsTex) glUniform4f(uWx, wx[0], wx[1], wx[2], 0.f); else glUniform4f(uWx, 0.f, 0.f, 0.f, 0.f); glUniform2f(uNF, 0.4f, 7000.f);
    glUniform3fv(uCF, 1, camF); glUniform3fv(uCR, 1, camR); glUniform3fv(uCU, 1, camU); glUniform2fv(uTH, 1, camTH); glUniform3fv(uSunD, 1, sunD); glUniform3fv(uSunUV, 1, sunUV);
    if (gDepthIsTex){ glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gDepth); glUniform1i(uD, 1); glActiveTexture(GL_TEXTURE0); }
    glUniform2f(uZNFl, zNear, zFar); glUniform1f(uAOl, (gDepthIsTex && taaRes) ? ao : 0.f);
    {   // v456 shadows: shadow map on unit 3 (only when this frame rendered one)
        const bool shOn = gDepthIsTex && shK > 0.f && Shadow::gTex;
        glUniform1f(uShKl, shOn ? shK : 0.f); glUniform1i(uSMl, 3);
        if (shOn){
            glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, Shadow::gTex); glActiveTexture(GL_TEXTURE0);
            glUniformMatrix4fv(uLVPl, 1, GL_FALSE, Shadow::lvp); glUniform3fv(uEyel, 1, eyeP); glUniform3fv(uLdl, 1, lDir); glUniform2f(uZNFl, zNear, zFar); glUniform3fv(uCarCl, 1, carC); glUniform2fv(uCarDl, 1, carD);
        }
    }
    glBindVertexArray(gVao); glDrawArrays(GL_TRIANGLES, 0, 3); glBindVertexArray(0);
    glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST);
}

}   // namespace Post

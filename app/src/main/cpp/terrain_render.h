// Sunny Drift - OpenGL ES 3 rendering of the rolling hills and the distant mountain ring (see terrain.h).
//  The hills next to the river patch are two strips of the same 4 m lattice; the river patch itself (BridgeGL::drawTerrain) already carries
//  the hills inside its area. Both use the river-bed shader (vertex colour x sun + haze). The dirt track is drawn by RoadGL (mud material).
#pragma once
#include "terrain.h"
#include "bridge_render.h"

namespace TerrainGL {

static BridgeGL::Gpu gSouth, gNorth, gMountains, gOuter, gGreen;
static void initLake();
static void stream(double);

// Call once with a current GL context, after Terrain::init() and BridgeGL::init() (it re-uses the bridge's terrain shader).
static bool gGreenOn = false, gMainOn = true;
static BridgeGL::Gpu upMesh(const Terrain::GMesh& m){ const int n[3] = {3, 3, 3}, o[3] = {0, 12, 24}; return BridgeGL::upload(m.v.data(), m.v.size() * 4, m.idx, 36, n, o, 3); }
static void freeGpu(BridgeGL::Gpu& g){ if (g.ibo) glDeleteBuffers(1, &g.ibo); if (g.vbo) glDeleteBuffers(1, &g.vbo); if (g.vao) glDeleteVertexArrays(1, &g.vao); g = BridgeGL::Gpu(); }
static void uploadMain(){ gSouth = upMesh(Terrain::gMeshes.southHills); gNorth = upMesh(Terrain::gMeshes.northHills); gMountains = upMesh(Terrain::gMeshes.mountains); gOuter = upMesh(Terrain::gMeshes.outer); gMainOn = true; }
static void init(){
    uploadMain(); stream(0.0);
    initLake();
}
// v469: only one island is in memory at a time. Greenland (CPU mesh built on demand, GPU buffers freed when leaving) loads when the car comes within ~700 m of the shore (x > 2200)
// and is freed again below x = 1900. The main island's GPU meshes are freed once the car is well out on Greenland's side (x > 3700) and re-uploaded below x = 3400.
static void stream(double){                                // v473: both islands are loaded once and stay (rebuilding while driving on the bridge caused stutter)
    if (!gGreenOn){ Terrain::gMeshes.greenland = Terrain::GMesh(); Terrain::buildGreenland(Terrain::gMeshes.greenland); gGreen = upMesh(Terrain::gMeshes.greenland); Terrain::gMeshes.greenland = Terrain::GMesh(); gGreenOn = true; }
}

static void draw(const float* VP, const float* eye){
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(BridgeGL::gProgT); glUniformMatrix4fv(BridgeGL::uT_VP, 1, GL_FALSE, VP); glUniform3fv(BridgeGL::uT_Cam, 1, eye); glUniform1f(BridgeGL::uT_Time, BridgeGL::gWindT); if (BridgeGL::uT_Wet >= 0) glUniform1f(BridgeGL::uT_Wet, Weather::wet);
    if (BridgeGL::uT_MQ >= 0) glUniform1f(BridgeGL::uT_MQ, Quality::flat ? 0.f : (float)Quality::level);   // mountain rock relief + haze follow Settings > Graphics
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, BridgeGL::gGrassValley); glUniform1i(BridgeGL::uT_Grass, 0); BridgeGL::bindSoil();
    BridgeGL::setCullVP(VP);
    BridgeGL::drawGpuCulled(gSouth); BridgeGL::drawGpuCulled(gNorth); BridgeGL::drawGpuCulled(gMountains); BridgeGL::drawGpuCulled(gOuter); BridgeGL::drawGpuCulled(gGreen);
}

// ---------- mountain lake: the river-water shader (ripples, fresnel, sun glint, shore foam) in turquoise, with the mountains mirrored in it ----------
static const char* LAKE_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in float dep;
uniform mat4 uVP; out float vD; out vec3 wp;
void main(){ vD = dep; wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* LAKE_FS = R"GLSL(#version 300 es
precision highp float;
in float vD; in vec3 wp; uniform vec3 uCam; uniform float uT; uniform sampler2D uSky; out vec4 o;
)GLSL" WATER_GLSL R"GLSL(
float wvn(vec2 p){ return wNoise(p).x; }
void main(){                                       // premultiplied alpha, see the river water
  float cd = length(uCam - wp); vec3 V = (uCam - wp) / cd;
  float px = max(length(fwidth(wp.xz)) * 0.6, 0.001);
  float dw = vD + 0.03*sin(uT*0.9 + wp.x*0.31 + wp.z*0.23);
  if (dw <= 0.0) discard;
  float gust = 0.35 + 1.05 * smoothstep(0.30, 0.75, wNoise(wp.xz * 0.018 - vec2(uT * 0.035, uT * 0.012)).x);     // glassy lanes + wind patches
  vec2 g = wSlope(wp.xz, uT * 0.75, px, vec2(0.30, 0.18)) * gust * (0.40 + 0.35 * smoothstep(0.0, 2.0, dw));
  vec3 N = normalize(vec3(-g.x, 1.0, -g.y));
  float ndv = clamp(dot(N, V), 0.02, 1.0), fr = 0.02 + 0.98 * pow(1.0 - ndv, 5.0);
  float day = smoothstep(-0.08, 0.30, uSunR.y), lit = 0.18 + 0.82 * day;
  // mirrored mountains: reflect the view ray, look the skyline up by azimuth
  vec3 R = reflect(-V, N); R.y = abs(R.y);
  vec3 Rm = normalize(mix(vec3(-V.x, V.y, -V.z), R, 0.55));          // softened ray for the mountain mirror
  float el = atan(Rm.y, length(Rm.xz)), az = atan(Rm.z, Rm.x)*0.15915494 + 0.5;
  float se = texture(uSky, vec2(az, 0.5)).r, crest = texture(uSky, vec2(az, 0.5)).g * 850.0;
  mediump vec3 hzc = vec3(0.75, 0.85, 0.93);
  mediump vec3 sky = wSky(R, uT);
  float v = clamp(el / max(se, 0.001), 0.0, 1.0);
  float hg = v*crest + (wvn(vec2(az*900.0, el*80.0)) - 0.5)*60.0;
  mediump vec3 mc = mix(vec3(0.13, 0.29, 0.11), vec3(0.45, 0.44, 0.42), smoothstep(240.0, 340.0, hg));                // grass -> rock -> snow, like the real slopes
  mc = mix(mc, vec3(0.94, 0.96, 0.99), smoothstep(520.0, 640.0, hg));
  mc *= 0.78 + 0.34*wvn(vec2(az*1800.0, el*160.0)); mc = mix(mc * lit, uSkyH, 0.28);
  float mm = smoothstep(0.0015, -0.0015, el - se) * step(0.002, se);
  mediump vec3 refl = mix(sky, mc, mm);
  float path = dw * (0.55 + 0.45 / max(V.y, 0.30));
  vec3 T = exp(-vec3(0.95, 0.34, 0.28) * path);
  float hide = 1.0 - dot(T, vec3(0.25, 0.50, 0.25));
  mediump vec3 body = mix(vec3(0.14, 0.50, 0.48), vec3(0.025, 0.17, 0.27), smoothstep(0.4, 4.5, dw)) * lit;           // alpine turquoise -> deep blue
  mediump vec3 c = body * hide * (1.0 - fr) + refl * fr + wGlint(R);
  float a = clamp(hide * (1.0 - fr) + fr, 0.0, 1.0);
  float fn = wNoise(wp.xz * 2.4 + vec2(uT * 0.2, -uT * 0.15)).x;
  float foam = (1.0 - smoothstep(0.02, 0.22, dw)) * smoothstep(0.45, 0.80, fn) * (1.0 - smoothstep(60.0, 180.0, cd)) * 0.65;
  c = mix(c, vec3(0.88, 0.93, 0.92) * lit, foam); a = mix(a, 1.0, foam);
  float edge = smoothstep(0.0, 0.18, dw); c *= edge; a *= edge;
  c = mix(c, hzc * a, clamp(cd / 3750.0, 0.0, 1.0));
  o = vec4(c, a);
}
)GLSL";
static BridgeGL::Gpu gLakeG; static GLuint gLakeProg = 0, gLakeSky = 0; static GLint uL_VP, uL_Cam, uL_T, uL_Sky;

// ---------- v467: the SEA: its own, very light ocean shader (no mesh: one thin strip along the shore + a small depth texture) ----------
//  3 wave octaves (fading out with distance), shallow turquoise -> deep blue by the baked depth, fresnel sky reflection, sun glitter, shore foam. River and lake keep their own water.
static const char* SEA_VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; uniform mat4 uVP; out vec3 wp;
void main(){ wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* SEA_FS = R"GLSL(#version 300 es
precision highp float;
in vec3 wp; uniform vec3 uCam; uniform float uT; uniform sampler2D uDep; uniform sampler2D uImg; uniform vec4 uBox; out vec4 o;
)GLSL" WATER_GLSL R"GLSL(
void main(){                                       // premultiplied alpha
  float cd = length(uCam - wp);
  float dv = texture(uDep, (wp.xz - uBox.xy) * uBox.zw).r; float dw = dv * dv * 12.0;
  if (dw <= 0.002) discard;
  float lit = 0.18 + 0.82 * smoothstep(-0.08, 0.30, uSunR.y);
  mediump vec3 c = texture(uImg, wp.xz / 96.0 + vec2(0.008, 0.003) * uT).rgb;              // low quality 2D water image, one sample
  c = mix(vec3(0.10, 0.52, 0.50) + (c - vec3(0.07, 0.33, 0.47)) * 0.6, c, smoothstep(0.5, 6.0, dw)) * lit;   // turquoise shallows
  float a = 1.0;                                      // v478: opaque water, nothing under the sea shows through
  c *= a;
  float edge = smoothstep(0.0, 0.14, dw); c *= edge; a *= edge;
  c = mix(c, vec3(0.75, 0.85, 0.93) * lit * a, clamp(cd / 3750.0, 0.0, 1.0));
  o = vec4(c, a);
}
)GLSL";
static std::vector<uint8_t> gSeaImgData; static std::vector<char> gSeaEtc2Data; static GLuint gSeaImg = 0; static const int SEA_IMG_N = 64;   // ETC2 RGB8 first; raw RGBA fallback
static GLuint gSeaProg = 0, gSeaVao = 0, gSeaVbo = 0, gSeaTex = 0; static GLsizei gSeaN = 0; static GLint uS_VP, uS_Cam, uS_T, uS_Dep, uS_Box;

// 7 m band of clear, rippled river-style water around the small island (drawn with the lake shader, on top of the sea)
static BridgeGL::Gpu gRing;
static void initIsleRing(){
    const int SEG = 720; const double cx = (Terrain::GL_X0 + Terrain::GL_X1) * 0.5;
    std::vector<float> v; std::vector<uint32_t> idx;
    for (int i = 0; i <= SEG; i++){
        const double a = 6.283185307179586 * (i % SEG) / SEG, ux = std::cos(a), uz = std::sin(a);
        double lo = 0, hi = 1500;                                           // the shore along this direction
        for (int k = 0; k < 40; k++){ const double m = (lo + hi) * 0.5; if (Terrain::glInset(cx + ux * m, uz * m) > 0) lo = m; else hi = m; }
        const double x = cx + ux * lo, z = uz * lo;
        double nx = Terrain::glInset(x - 3, z) - Terrain::glInset(x + 3, z), nz = Terrain::glInset(x, z - 3) - Terrain::glInset(x, z + 3);
        const double l = std::hypot(nx, nz); if (l > 1e-6){ nx /= l; nz /= l; } else { nx = ux; nz = uz; }        // outward = out to sea
        const double off[3] = {-1.0, 3.5, 7.0}; const float dep[3] = {0.15f, 1.4f, 0.05f};
        for (int j = 0; j < 3; j++){ const float row[4] = {(float)(x + nx * off[j]), 0.06f, (float)(z + nz * off[j]), dep[j]}; v.insert(v.end(), row, row + 4); }
    }
    for (int i = 0; i < SEG; i++) for (int j = 0; j < 2; j++){
        const uint32_t a = i * 3 + j, b = a + 3; const uint32_t q[6] = {a, b, a + 1, a + 1, b, b + 1}; idx.insert(idx.end(), q, q + 6); }
    const int n[2] = {3, 1}, o[2] = {0, 12};
    gRing = BridgeGL::upload(v.data(), v.size() * 4, idx, 16, n, o, 2);
}

static void initLake(){
    const bool hasLake = Terrain::gLake.on && !Terrain::LAKE_I.empty(), hasSea = !Terrain::SEA_POLY.empty() && !Terrain::SEA_TEX.empty();
    if (!hasLake && !hasSea) return;
    if (hasLake){
        gLakeProg = RoadGL::makeProg(LAKE_VS, LAKE_FS);
        uL_VP = glGetUniformLocation(gLakeProg, "uVP"); uL_Cam = glGetUniformLocation(gLakeProg, "uCam"); uL_T = glGetUniformLocation(gLakeProg, "uT"); uL_Sky = glGetUniformLocation(gLakeProg, "uSky");
        const int n[2] = {3, 1}, o[2] = {0, 12};
        gLakeG = BridgeGL::upload(Terrain::LAKE_V.data(), Terrain::LAKE_V.size() * 4, Terrain::LAKE_I, 16, n, o, 2);
        static const uint8_t zeroSky[Terrain::LAKE_SKY_N * 4] = {0};
        glGenTextures(1, &gLakeSky); glBindTexture(GL_TEXTURE_2D, gLakeSky); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Terrain::LAKE_SKY_N, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, Terrain::LAKE_SKY.empty() ? zeroSky : Terrain::LAKE_SKY.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    if (hasLake) initIsleRing();
    if (hasSea){
        gSeaProg = RoadGL::makeProg(SEA_VS, SEA_FS);
        gSeaImg = BridgeGL::texFromEtc2Rgb(gSeaEtc2Data);
        if (!gSeaImg){
            if (gSeaImgData.size() != (size_t)SEA_IMG_N * SEA_IMG_N * 4) gSeaImgData.assign((size_t)SEA_IMG_N * SEA_IMG_N * 4, 90);
            std::vector<uint8_t> rgb((size_t)SEA_IMG_N * SEA_IMG_N * 3);
            for (size_t i = 0, j = 0, n = (size_t)SEA_IMG_N * SEA_IMG_N; i < n; ++i){ rgb[j++] = gSeaImgData[i*4]; rgb[j++] = gSeaImgData[i*4+1]; rgb[j++] = gSeaImgData[i*4+2]; }
            glGenTextures(1, &gSeaImg); glBindTexture(GL_TEXTURE_2D, gSeaImg); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, SEA_IMG_N, SEA_IMG_N, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data()); glGenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        std::vector<char>().swap(gSeaEtc2Data); std::vector<uint8_t>().swap(gSeaImgData);
        uS_VP = glGetUniformLocation(gSeaProg, "uVP"); uS_Cam = glGetUniformLocation(gSeaProg, "uCam"); uS_T = glGetUniformLocation(gSeaProg, "uT"); uS_Dep = glGetUniformLocation(gSeaProg, "uDep"); uS_Box = glGetUniformLocation(gSeaProg, "uBox");
        glGenVertexArrays(1, &gSeaVao); glBindVertexArray(gSeaVao);
        glGenBuffers(1, &gSeaVbo); glBindBuffer(GL_ARRAY_BUFFER, gSeaVbo); glBufferData(GL_ARRAY_BUFFER, Terrain::SEA_POLY.size() * 4, Terrain::SEA_POLY.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 12, (void*)0); glBindVertexArray(0);
        gSeaN = (GLsizei)(Terrain::SEA_POLY.size() / 3);
        glGenTextures(1, &gSeaTex); glBindTexture(GL_TEXTURE_2D, gSeaTex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, Terrain::SEA_TN, Terrain::SEA_TN, 0, GL_RED, GL_UNSIGNED_BYTE, Terrain::SEA_TEX.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
}
// transparent: call after all opaque things (trees) are drawn
static void drawLake(const float* VP, const float* eye, float t){
    if (!gLakeG.count && !gSeaN) return;
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
    if (gLakeG.count){
        glUseProgram(gLakeProg); glUniformMatrix4fv(uL_VP, 1, GL_FALSE, VP); glUniform3fv(uL_Cam, 1, eye); glUniform1f(uL_T, t);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gLakeSky); glUniform1i(uL_Sky, 0); WaterEnv::apply(gLakeProg);
        BridgeGL::setCullVP(VP); BridgeGL::drawGpuCulled(gLakeG);
    }
    if (gSeaN){   // the ocean: one strip, its own shader
        glUseProgram(gSeaProg); glUniformMatrix4fv(uS_VP, 1, GL_FALSE, VP); glUniform3fv(uS_Cam, 1, eye); glUniform1f(uS_T, t);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gSeaTex); glUniform1i(uS_Dep, 0);
        glUniform4f(uS_Box, (float)Terrain::SEA_TX0, (float)Terrain::SEA_TZ0, (float)(1.0 / (Terrain::SEA_TX1 - Terrain::SEA_TX0)), (float)(1.0 / (Terrain::SEA_TZ1 - Terrain::SEA_TZ0)));
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gSeaImg); glUniform1i(glGetUniformLocation(gSeaProg, "uImg"), 1); glActiveTexture(GL_TEXTURE0);
        WaterEnv::apply(gSeaProg);
        glBindVertexArray(gSeaVao); glDrawArrays(GL_TRIANGLE_STRIP, 0, gSeaN); glBindVertexArray(0);
    }
    if (gRing.count){                                                        // after the sea, so it lies on top of it
        glUseProgram(gLakeProg); glUniformMatrix4fv(uL_VP, 1, GL_FALSE, VP); glUniform3fv(uL_Cam, 1, eye); glUniform1f(uL_T, t);
        glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gLakeSky); glUniform1i(uL_Sky, 0); WaterEnv::apply(gLakeProg);
        BridgeGL::drawGpu(gRing);
    }
    glDepthMask(GL_TRUE); glDisable(GL_BLEND);
}

} // namespace TerrainGL

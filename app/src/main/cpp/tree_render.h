// Sunny Drift - green trees: OpenGL ES 3 rendering + planting (C++ port of the HTML "Trees" + "Tree LOD" blocks).
//  * leaves: alpha-tested cards with the leaf texture, gentle wind sway (trSway in the HTML)
//  * bark: 6-sided tubes with the bark texture
//  * every tree is one instance (x, z, scale, rotation); trees within NEAR metres are drawn as the full model,
//    farther ones as a camera-facing billboard baked once from the model (same idea as bakeProto / updateTreeLOD)
#pragma once
#include <GLES3/gl3.h>
#include "sun_light.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <random>
#include <unordered_set>
#include <unordered_map>
#include "tree_model.h"
#include "road.h"
#include "terrain.h"
#include "village.h"        // houses: no trees on or next to them
#include "nature_plan.h"
#include "quality.h"
#include "tunnel.h"    // waterfall: no trees in the stream
#include "fence.h"
#include "pond.h"
#include "wetland.h"
#include "cablecar.h"
#include <unordered_map>
#include <queue>

namespace TreeGL {

// ---------- tunables (same numbers as the HTML) ----------
const float NEAR_DIST = 38.f, HYST = 8.f;            // low-poly LOD: full model only very close (was 70 / 14)
const float MAX_DIST = 600.f;                         // distance culling: nothing farther than this is drawn at all
const float CULL_R = 12.f;                             // bounding radius (m, before tree scale) used for frustum culling
const int   GREEN_TREES = 240, GROVE_TREES = 170;    // 400 total in the HTML = 330 green + 70 maple; maple is not part of this port

const int N_SP = 18;   // species 0..6 forest trees, 7..16 cherry variants, 17 European Aspen
                                   // tree species: 0 = spruce, 1 = pine, 2 = Norway spruce, 3 = silver fir, 4 = European larch, 5 = sycamore maple (yellow autumn leaves; texture cards, assets/maple_card.rgba); species 6 (rowan) disabled

struct Tree { float x, z, s, r, y; };                 // y = ground height (the hills)

static std::vector<Tree> gTrees;
static std::vector<uint8_t> gIsNear;
static GLuint gMeshProg = 0, gBillProg = 0, gNearVBO = 0, gFarVBO = 0;
static GLuint gLeafVAO = 0, gBarkVAO = 0, gBillVAO = 0, gLeafTex = 0, gBarkTex = 0, gBillTex = 0;
static GLuint gLeafVBO = 0, gLeafIBO = 0, gBarkVBO = 0, gBarkIBO = 0, gQuadVBO = 0;
static int gLeafIdx = 0, gBarkIdx = 0;
static float gBbHalfW = 1, gBbY0 = 0, gBbH = 1;
static GLint uM_VP, uM_Wind, uM_Sway, uM_Tex, uM_Cam, uM_Tint, uM_Emis, uM_Alpha, uM_Leaf;
static GLint uB_VP, uB_Right, uB_Size, uB_Tex, uB_Cam, uB_T;

static const char* MESH_VS =
    "#version 300 es\n"
    "layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec2 t; layout(location=3) in vec4 inst; layout(location=4) in float instY;\n"
    "uniform mat4 uVP; uniform float uWind; uniform float uSway;\n"
    "out vec2 vt; out vec3 vn; out vec3 wp;\n"
    "void main(){\n"
    " vec3 q = p;\n"
    " if (uSway > 0.5){\n"                                   // trSway(): wind moves the upper part of the crown
    "  float wv = sin(uWind*1.5 + inst.x*.11 + inst.y*.09)*.6 + sin(uWind*2.9 + q.x*1.3 + q.z*1.1 + inst.x*.2)*.4;\n"
    "  float hh = max(q.y - 1.5, 0.); float rw = smoothstep(0.35, 1.6, length(q.xz));\n"
    "  q.x += wv*(.045*hh + .05)*rw; q.z += wv*(.03*hh + .04)*rw;\n"
    " }\n"
    " q *= inst.z;\n"
    " float c = cos(inst.w), s = sin(inst.w);\n"
    " mat3 Ry = mat3(c,0.,-s, 0.,1.,0., s,0.,c);\n"
    " wp = Ry*q + vec3(inst.x, instY, inst.y); vn = Ry*n; vt = t;\n"
    " gl_Position = uVP*vec4(wp,1.);\n"
    "}";
static const char* MESH_FS =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec2 vt; in vec3 vn; in vec3 wp;\n"
    "uniform sampler2D uTex; uniform vec3 uCam, uTint, uEmis; uniform float uAlpha, uLeaf;\n"
    "out vec4 o;\n"
    "float h3(vec3 p){ p = fract(p*0.1031); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y)*p.z); }\n"
    "void main(){\n"
    " vec4 tx = texture(uTex, vt);\n"
    " vec3 V = uCam - wp; float dist = length(V); V /= dist;\n"
    " float cov = 1.0; if (uAlpha > 0.){ float th = uAlpha*(1.0 - 0.38*smoothstep(15.0, 140.0, dist)); cov = clamp((tx.a - th)/max(fwidth(tx.a), 0.0001) + 0.5, 0.0, 1.0); if (cov <= 0.0) discard; }\n"
    " vec3 L = SUNL;\n"
    " vec3 N = normalize(vn); vec3 c;\n"
    " if (uLeaf < .5){\n"
    "  if (!gl_FrontFacing) N = -N;\n"
    "  float d = max(dot(N, L), 0.0);\n"
    "  c = tx.rgb*uTint*(0.35 + 0.75*d) + uEmis;\n"
    " } else {\n"
    "  float v = h3(floor(wp*1.6));\n"
    "  vec3 alb = tx.rgb*uTint*mix(vec3(0.80,0.90,0.68), vec3(1.10,1.05,0.78), v);\n"
    "  alb *= 0.86 + 0.14*smoothstep(0.0, 0.5, vt.y);\n"
    "  N = normalize(N + vec3(0.0, 0.55, 0.0));\n"
    "  float nd = dot(N, L); float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);\n"
    "  vec3 amb = mix(vec3(0.24,0.29,0.16), vec3(0.50,0.66,0.95), N.y*0.5 + 0.5)*0.85;\n"
    "  c = alb*(amb + vec3(1.08,1.0,0.82)*(0.55*d + 0.35*wrap));\n"
    "  c += alb*vec3(0.75,0.95,0.25)*pow(max(dot(-V, L), 0.0), 3.0)*0.45;\n"
    "  c += uEmis;\n"
    " }\n"
    " c = mix(c, vec3(0.62,0.80,0.95), clamp(dist/3750.0, 0.0, 1.0));\n"
    " o = vec4(c,cov);\n"
    "}\n";
static const char* BILL_VS =
    "#version 300 es\n"
    "layout(location=0) in vec2 q; layout(location=3) in vec4 inst; layout(location=4) in float instY;\n"
    "uniform mat4 uVP; uniform vec3 uRight; uniform vec3 uSize; uniform float uT;\n"   // uSize = (half width, y0, height) of the baked model
    "out vec2 vt; out vec3 wp; out vec2 vw;\n"
    "void main(){\n"
    " vw = vec2(sin(uT*1.5 + inst.x*.11 + inst.y*.09), sin(uT*3.1 + inst.x*.23)); wp = vec3(inst.x, instY, inst.y) + uRight*(q.x*uSize.x*inst.z) + vec3(0., (uSize.y + q.y*uSize.z)*inst.z, 0.);\n"
    " vt = vec2(q.x*.5 + .5, q.y); gl_Position = uVP*vec4(wp,1.);\n"
    "}";
static const char* BILL_FS =
    "#version 300 es\nprecision mediump float;\n"
    "in vec2 vt; in vec3 wp; in vec2 vw; uniform sampler2D uTex; uniform vec3 uCam; out vec4 o;\n"
    "void main(){\n"
    " vec2 uvw = vt; float kq = smoothstep(0.30, 0.85, vt.y); uvw.x += (vw.x*0.014 + vw.y*0.006*sin(vt.y*9.0))*kq;\n"
    " vec4 tx = texture(uTex, uvw); if (tx.a < 0.52) discard;\n"
    " vec3 c = tx.rgb / max(tx.a, 0.001);\n"                                                                          // un-darken: the baked picture is black where empty, mip levels / filtering blend that black into the edge colour
    " c = mix(c, vec3(0.62,0.80,0.95), clamp(length(uCam-wp)/3750.0, 0.0, 1.0));\n"
    " o = vec4(c,1.);\n"
    "}";

static GLuint compileSh(GLenum t, const char* s){ GLuint sh = glCreateShader(t); SunLight::shaderSource(sh, s); glCompileShader(sh); return sh; }
static GLuint makeProg(const char* vs, const char* fs){
    GLuint p = glCreateProgram(); glAttachShader(p, compileSh(GL_VERTEX_SHADER, vs)); glAttachShader(p, compileSh(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p); SunLight::attach(p); return p;
}

// raw RGBA file: int32 width, int32 height, then w*h*4 bytes
static GLuint makeTexture(const std::vector<char>& f){
    if (f.size() < 8) return 0;
    int w, h; memcpy(&w, f.data(), 4); memcpy(&h, f.data() + 4, 4);
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, f.data() + 8);   // row 0 = v 0 (three.js flipY = false)
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 1);                 // low texture quality: start at mip 1 (half resolution, a quarter of the bandwidth)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    return t;
}

static void makePart(const TreeModel::Mesh& m, GLuint tex, GLuint& vao, GLuint& vbo, GLuint& ibo, int& idxCount){
    (void)tex;
    const int n = m.vertexCount();
    std::vector<float> vb((size_t)n * 8);
    for (int i = 0; i < n; i++){
        for (int k = 0; k < 3; k++){ vb[i*8+k] = m.pos[i*3+k]; vb[i*8+3+k] = m.nrm[i*3+k]; }
        vb[i*8+6] = m.uv[i*2]; vb[i*8+7] = m.uv[i*2+1];
    }
    glGenVertexArrays(1, &vao); glBindVertexArray(vao);
    glGenBuffers(1, &vbo); glBindBuffer(GL_ARRAY_BUFFER, vbo); glBufferData(GL_ARRAY_BUFFER, vb.size() * 4, vb.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 32, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 32, (void*)24);
    glGenBuffers(1, &ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.idx.size() * 2, m.idx.data(), GL_STATIC_DRAW);
    idxCount = (int)m.idx.size();
    glBindBuffer(GL_ARRAY_BUFFER, gNearVBO);                                   // per-instance (x, z, scale, rotation, y)
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 20, (void*)0); glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 20, (void*)16); glVertexAttribDivisor(4, 1);
    glBindVertexArray(0);
}

static void setMeshUniforms(const float* VP, const float* eye, float t){
    glUseProgram(gMeshProg);
    glUniformMatrix4fv(uM_VP, 1, GL_FALSE, VP); glUniform1f(uM_Wind, t); glUniform3fv(uM_Cam, 1, eye); glUniform1i(uM_Tex, 0);
}
static void drawModel(int instances){
    glActiveTexture(GL_TEXTURE0);
    // bark
    glBindTexture(GL_TEXTURE_2D, gBarkTex); glUniform1f(uM_Sway, 1); glUniform1f(uM_Alpha, 0); glUniform1f(uM_Leaf, 0);   // bark: trunk stays still (small radius), only branches sway
    glUniform3f(uM_Tint, 1.f, 1.f, 1.f); glUniform3f(uM_Emis, 0.04f, 0.04f, 0.035f);
    glBindVertexArray(gBarkVAO); glDrawElementsInstanced(GL_TRIANGLES, gBarkIdx, GL_UNSIGNED_SHORT, (void*)0, instances);
    // leaves (alpha-tested, swaying, slightly warm green tint + soft green glow like the HTML material)
    glBindTexture(GL_TEXTURE_2D, gLeafTex); glUniform1f(uM_Sway, 1); glUniform1f(uM_Alpha, 0.64f); glUniform1f(uM_Leaf, 1);
    glUniform3f(uM_Tint, 1.0f, 1.05f, 0.88f); glUniform3f(uM_Emis, 0.012f, 0.03f, 0.008f);
    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE); glBindVertexArray(gLeafVAO); glDrawElementsInstanced(GL_TRIANGLES, gLeafIdx, GL_UNSIGNED_SHORT, (void*)0, instances); glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    glBindVertexArray(0);
}

// ---------- planting (plantTree / plantGrove / randClear from the HTML) ----------
// Trees stand on the rolling ground (Terrain::fieldH). "Clear" = at least ~16 m from the edge of every road (like farFromRoad(16) in the HTML).
static std::mt19937 gRng(20260101);
static float rnd(){ return std::uniform_real_distribution<float>(0.f, 1.f)(gRng); }
static float gauss(){ return (rnd() + rnd() + rnd() - 1.5f) / 0.75f; }          // ~N(0,1)-ish, in [-2,2]
static bool treeOk(float x, float z, float roadHalfWidth){ (void)roadHalfWidth; return Road::clearance(x, z) > 16.5f && std::fabs(River::riverSd(x, z)) > 34.0 && Terrain::trackDist(x, z) > 12.0 && !Village::blocked(x, z, 5.f); }   // also off the dirt track (HTML isClear: trackDist > 12)   // also keep the river clear (HTML: |riverSd| < r+32)
// v435: no trees on or around the (removed) mountain and its zig-zag road
static bool noTreeZone(float x, float z){ if (Terrain::seaD(x, z) > -40.0) return true; return Terrain::PEAK.on && (std::hypot(x - Terrain::PEAK.x, z - Terrain::PEAK.z) < Terrain::PEAK.R * 1.8 || Terrain::trackDist(x, z) < 70.0); }
static void plant(float x, float z){ if (noTreeZone(x, z)) return; const float s = 0.8f + rnd() * 0.9f, r = rnd() * 6.2831853f; gTrees.push_back({x, z, s, r, (float)Terrain::renderH(x, z)}); }   // stands on the hill
static bool randClear(float rw, float& x, float& z){
    for (int t = 0; t < 60; t++){
        float a = rnd() * 6.2831853f, d = 30.f + rnd() * 640.f; x = std::cos(a) * d; z = std::sin(a) * d;
        if (treeOk(x, z, rw)) return true;
    }
    return false;
}
static int plantGrove(int n, float rad, float rw){
    float cx, cz; if (!randClear(rw, cx, cz)) return 0;
    int done = 0;
    for (int k = 0; k < n * 8 && done < n; k++){
        float x = cx + gauss() * rad * 0.5f, z = cz + gauss() * rad * 0.5f;
        if (!treeOk(x, z, rw)) continue;
        bool tooClose = false;
        for (const Tree& t : gTrees){ float dx = t.x - x, dz = t.z - z; if (dx*dx + dz*dz < 9.f){ tooClose = true; break; } }
        if (tooClose) continue;
        plant(x, z); done++;
    }
    return done;
}
static void plantAll(float roadHalfWidth){
    gTrees.clear(); int guard = 0;
    while ((int)gTrees.size() < GROVE_TREES && guard++ < 400) plantGrove(8 + (int)(rnd() * 11), 14.f + rnd() * 10.f, roadHalfWidth);   // groves of 8-18
    while ((int)gTrees.size() < GREEN_TREES && guard++ < 2000){ float x, z; if (randClear(roadHalfWidth, x, z)) plant(x, z); }          // lone trees
    gIsNear.assign(gTrees.size(), 0);
}

// ---------- billboard bake: render the tree once from the side into a texture ----------
static void bakeBillboard(const TreeModel::Model& M){
    gBbHalfW = M.halfWidth * 1.02f; gBbY0 = M.minY; float y1 = M.maxY * 1.01f; gBbH = y1 - gBbY0;
    const int W = 256; int H = std::max(64, (int)std::lround(W * gBbH / (2 * gBbHalfW) / 8.0) * 8); if (H > 512) H = 512;   // 256 px wide: a sharp picture of the real tree
    GLint oldFbo = 0, vp[4]; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo); glGetIntegerv(GL_VIEWPORT, vp);
    glGenTextures(1, &gBillTex); glBindTexture(GL_TEXTURE_2D, gBillTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLuint fbo, depth; glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gBillTex, 0);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, W, H);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE){
        glViewport(0, 0, W, H); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glEnable(GL_DEPTH_TEST);
        float P[16] = {0}; P[0] = 1.f / gBbHalfW; P[5] = 2.f / gBbH; P[10] = -0.01f; P[13] = -(y1 + gBbY0) / gBbH; P[15] = 1;   // side-on orthographic
        const float one[5] = {0, 0, 1, 0, 0}, eye[3] = {0, 0, 0};
        glBindBuffer(GL_ARRAY_BUFFER, gNearVBO); glBufferData(GL_ARRAY_BUFFER, sizeof(one), one, GL_STREAM_DRAW);
        setMeshUniforms(P, eye, 0.f); drawModel(1);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, oldFbo); glDeleteRenderbuffers(1, &depth); glDeleteFramebuffers(1, &fbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glBindTexture(GL_TEXTURE_2D, gBillTex); glGenerateMipmap(GL_TEXTURE_2D);
}

// ---------- public API ----------
static bool gReady = false;

// Call once with a current GL context. rawBlob = tree_raw.bin, meta = tree_meta.txt, leafTex/barkTex = *.rgba assets.
static bool init(const std::vector<char>& rawBlob, const std::vector<char>& meta, const std::vector<char>& leafTex,
                 const std::vector<char>& barkTex, float roadHalfWidth){
    TreeModel::Meta M; if (!TreeModel::parseMeta(std::string(meta.begin(), meta.end()), M)) return false;
    if (rawBlob.size() < (size_t)(M.t0 + M.t1)) return false;
    TreeModel::Model model;
    if (!TreeModel::parse((const uint8_t*)rawBlob.data(), rawBlob.size() - M.t0 - M.t1, M, model)) return false;

    gMeshProg = makeProg(MESH_VS, MESH_FS); gBillProg = makeProg(BILL_VS, BILL_FS);
    uM_VP = glGetUniformLocation(gMeshProg, "uVP"); uM_Wind = glGetUniformLocation(gMeshProg, "uWind"); uM_Sway = glGetUniformLocation(gMeshProg, "uSway");
    uM_Tex = glGetUniformLocation(gMeshProg, "uTex"); uM_Cam = glGetUniformLocation(gMeshProg, "uCam"); uM_Tint = glGetUniformLocation(gMeshProg, "uTint");
    uM_Emis = glGetUniformLocation(gMeshProg, "uEmis"); uM_Alpha = glGetUniformLocation(gMeshProg, "uAlpha"); uM_Leaf = glGetUniformLocation(gMeshProg, "uLeaf");
    uB_VP = glGetUniformLocation(gBillProg, "uVP"); uB_Right = glGetUniformLocation(gBillProg, "uRight"); uB_Size = glGetUniformLocation(gBillProg, "uSize");
    uB_Tex = glGetUniformLocation(gBillProg, "uTex"); uB_Cam = glGetUniformLocation(gBillProg, "uCam"); uB_T = glGetUniformLocation(gBillProg, "uT");

    glGenBuffers(1, &gNearVBO); glGenBuffers(1, &gFarVBO);
    gLeafTex = makeTexture(leafTex); gBarkTex = makeTexture(barkTex);
    makePart(model.leaf, gLeafTex, gLeafVAO, gLeafVBO, gLeafIBO, gLeafIdx);
    makePart(model.bark, gBarkTex, gBarkVAO, gBarkVBO, gBarkIBO, gBarkIdx);

    const float quad[8] = {-1, 0,  1, 0,  -1, 1,  1, 1};                       // billboard quad: x -1..1, y 0..1
    glGenVertexArrays(1, &gBillVAO); glBindVertexArray(gBillVAO);
    glGenBuffers(1, &gQuadVBO); glBindBuffer(GL_ARRAY_BUFFER, gQuadVBO); glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
    glBindBuffer(GL_ARRAY_BUFFER, gFarVBO);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 20, (void*)0); glVertexAttribDivisor(3, 1);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 20, (void*)16); glVertexAttribDivisor(4, 1);
    glBindVertexArray(0);

    bakeBillboard(model);
    plantAll(roadHalfWidth);
    gReady = true; return true;
}

// VP = projection*view (column-major), V = view matrix (for the billboard's right vector), eye = camera position
static void draw(const float* VP, const float* V, const float* eye, float timeSec){
    if (!gReady) return;
    static std::vector<float> nearB, farB; nearB.clear(); farB.clear();
    const float n2 = NEAR_DIST * NEAR_DIST, h2 = (NEAR_DIST + HYST) * (NEAR_DIST + HYST), m2 = MAX_DIST * MAX_DIST;
    float pl[6][4];                                                                   // frustum planes from the column-major view-projection matrix
    for (int i = 0; i < 6; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) pl[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(pl[i][0]*pl[i][0] + pl[i][1]*pl[i][1] + pl[i][2]*pl[i][2]); if (l > 1e-6f) for (int j = 0; j < 4; j++) pl[i][j] /= l; }
    for (size_t k = 0; k < gTrees.size(); k++){
        const Tree& t = gTrees[k]; float dx = t.x - eye[0], dz = t.z - eye[2], d2 = dx*dx + dz*dz;
        if (d2 > m2) { gIsNear[k] = 0; continue; }                                      // too far: culled
        { const float cy = t.y + 3.f * t.s, rad = CULL_R * t.s; bool out = false;      // outside the view: culled (no draw, no GPU upload)
          for (int i = 0; i < 6 && !out; i++) if (pl[i][0]*t.x + pl[i][1]*cy + pl[i][2]*t.z + pl[i][3] < -rad) out = true;
          if (out) continue; }
        bool near = gIsNear[k] ? d2 < h2 : d2 < n2; gIsNear[k] = near;               // hysteresis so trees do not flicker between LODs
        std::vector<float>& B = near ? nearB : farB; B.push_back(t.x); B.push_back(t.z); B.push_back(t.s); B.push_back(t.r); B.push_back(t.y);
    }
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glActiveTexture(GL_TEXTURE0);
    int nn = (int)(nearB.size() / 5), nf = (int)(farB.size() / 5);
    if (nn){
        glBindBuffer(GL_ARRAY_BUFFER, gNearVBO); glBufferData(GL_ARRAY_BUFFER, nearB.size() * 4, nearB.data(), GL_STREAM_DRAW);
        setMeshUniforms(VP, eye, timeSec); drawModel(nn);
    }
    if (nf){
        glBindBuffer(GL_ARRAY_BUFFER, gFarVBO); glBufferData(GL_ARRAY_BUFFER, farB.size() * 4, farB.data(), GL_STREAM_DRAW);
        glUseProgram(gBillProg); glUniformMatrix4fv(uB_VP, 1, GL_FALSE, VP); glUniform3fv(uB_Cam, 1, eye); glUniform1i(uB_Tex, 0); glUniform1f(uB_T, timeSec);
        float rx = V[0], rz = V[8], l = std::sqrt(rx*rx + rz*rz); if (l < 1e-6f) l = 1;                  // camera-right, kept horizontal
        glUniform3f(uB_Right, rx / l, 0.f, rz / l); glUniform3f(uB_Size, gBbHalfW, gBbY0, gBbH);
        glBindTexture(GL_TEXTURE_2D, gBillTex);
        glBindVertexArray(gBillVAO); glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, nf); glBindVertexArray(0);
    }
}

// =====================================================================================================================
// Pine & spruce forest: dark green cones planted densely on the mountain slopes, along the roads and on the foothills.
// Three levels of detail (full cones close, simple cones in the middle, 2-cone "needle" far away), all instanced:
// one draw call per species and level (6 in total), distance + frustum culled on the CPU.
// =====================================================================================================================
// v123 WIDER CROWNS: every branch / leaf that is more than ~2 m from the trunk axis is pushed outwards by CROWN_EXTRA (0.32 = 32 % wider). The trunk (inside 0.45 m) stays as it was, so only the
// branches and leaves spread. The far 2D picture is baked with the same shader and its frame is widened by the same factor. CROWN_EXTRA 0 = the old crowns.
#define CROWN_EXTRA 0.32
#define CROWN_STR2(x) #x
#define CROWN_STR(x) CROWN_STR2(x)
static const char* CO_VS =
    "#version 300 es\n"
    "layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec3 c; layout(location=3) in vec4 inst; layout(location=4) in float instY; layout(location=5) in vec2 uv; layout(location=6) in float fl; layout(location=7) in vec2 sway;\n"
    "uniform mat4 uVP; uniform float uTime; out vec3 vc; out vec3 vn; out vec3 wp; out vec2 vuv; out vec2 vsh; flat out float vfl; flat out float vgk; flat out float vlid;\n"
    "uniform vec3 uCam; uniform vec2 uXf; flat out float vXf;\n"
    "void main(){\n"
    " vXf = uXf.y > 0.0 ? smoothstep(uXf.x, uXf.y, length(uCam.xz - inst.xy)) : -1.0;\n"
    " vgk = inst.w > 50.0 ? 1.0 : 0.0;\n"
    " float cs = cos(inst.w), sn = sin(inst.w); mat3 Ry = mat3(cs,0.,-sn, 0.,1.,0., sn,0.,cs);\n"
    " vec3 q = p; float hh = max(q.y, 0.0)/16.0;\n"
    " q.xz *= 1.0 + " CROWN_STR(CROWN_EXTRA) " * smoothstep(0.45, 2.2, length(p.xz));\n"      // v123: wider crowns (branches + leaves spread out, the trunk does not)                                            // wind: the whole tree leans a little, branches also flutter
    " float ph = uTime*1.4 + inst.x*0.11 + inst.y*0.07;\n"
    " float tkw = (fl > 1.5 && fl < 2.5) ? 0.0 : smoothstep(0.12, 1.6, length(p.xz));\n"
    " q.x += (sin(ph)*0.50*hh*hh + sin(uTime*2.1 + p.y*0.9 + inst.x*0.3)*0.05*hh) * tkw; q.z += (cos(ph*0.8)*0.32*hh*hh + cos(uTime*1.7 + p.y*0.8 + inst.y*0.3)*0.04*hh) * tkw;\n"
    " if (fl > 2.5){ float fw = uTime*3.1 + p.x*1.9 + p.z*1.5 + inst.x*0.3; float gust = 0.6 + 0.4*sin(uTime*0.7 + inst.x*0.05 + inst.y*0.04); q.y += sin(fw)*0.10*gust; q.x += cos(fw*0.9)*0.07*gust; q.z += sin(fw*1.3 + 1.0)*0.05*gust; }\n"
     " if (fl > 0.5 && fl < 1.5) q.y += sin(uTime*2.6 + p.x*2.1 + p.z*1.7 + inst.x*0.3)*0.10*uv.x*uv.x;\n"
    " vsh = vec2(length(p.xz)/4.0, clamp(p.y/16.0, 0.0, 1.0));\n"
    " float k1 = fract(sin(dot(inst.xy, vec2(39.346, 11.135)))*24634.6345), k2 = fract(sin(dot(inst.xy, vec2(73.156, 52.235)))*13578.1459);\n"
    " vec3 shp = vec3(0.84 + 0.34*k1, 0.90 + 0.22*k2, 0.84 + 0.34*fract(k1*7.7 + k2*3.1));\n"                          // v288: every tree its own width / height / depth (+-15 %)
    " q.x += (k2 - 0.5)*0.06*q.y; q.z += (k1 - 0.5)*0.06*q.y;\n"                                                          // and a slight natural lean
    " if (inst.w > 50.0) shp.xz *= 0.68;\n"
    " wp = Ry*(q*shp*inst.z) + vec3(inst.x, instY, inst.y); vn = Ry*n; vuv = uv; vfl = fl;\n"
    " wp.xz += sway * (hh*hh);\n"                                                            // a tree hit by the car swings: the foot stays, the crown moves most
    " float v = fract(sin(dot(inst.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"      // each tree a slightly different green
    " vc = c * (0.85 + 0.32*v) * mix(vec3(1.0), vec3(1.08, 1.0, 0.86), fract(v*7.3));\n"
    " if (inst.w > 50.0 && fl > 2.5) vc = vec3(1.10, 0.66, 0.80) * (0.82 + 0.36*v);\n"
    " if (inst.w > 50.0 && fl > 1.5 && fl < 2.5) vc = vec3(0.24, 0.17, 0.15) * (0.85 + 0.30*v);\n"                   // ginkgo bark: grey-brown, deeply furrowed        // GINKGO avenue: golden autumn leaves (tree flagged by rotation >= 50)
    "vlid = 0.0; if (fl > 3.4){ vlid = c.x; float tt = clamp(0.60 + 0.55*(c.x - 0.5) + 0.35*(v - 0.5), 0.0, 1.0); vec3 g0 = vec3(0.80, 0.84, 0.22), g1 = vec3(1.05, 0.80, 0.10), g2 = vec3(1.05, 0.58, 0.06); vc = (tt < 0.45 ? mix(g0, g1, tt/0.45) : mix(g1, g2, (tt - 0.45)/0.55))*(0.5 + 0.75*c.y);\n"
    "   float fw2 = uTime*3.1 + p.x*1.9 + p.z*1.5 + inst.x*0.3; wp += Ry*(vec3(cos(fw2*1.3), sin(fw2*0.7)*0.8, sin(fw2*1.1))*0.035*uv.y*inst.z); }\n"
    " if (fl > 3.22 && fl < 3.4) vlid = fract(c.x*997.3 + c.y*131.7 + c.z*57.1);\n"                           // cluster card: a per-card number (all 4 corners equal) that drives the leaf pattern
    " gl_Position = uVP*vec4(wp,1.);\n"
    "}";
static const char* CO_FS =
    "#version 300 es\nprecision highp float;\n"
    "in vec3 vc; in vec3 vn; in vec3 wp; in vec2 vuv; in vec2 vsh; flat in float vfl; flat in float vgk; flat in float vlid; uniform vec3 uCam; uniform float uBake; uniform float uLow; out vec4 o;\n"
    "float h3(vec3 p){ p = fract(p*0.1031); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y)*p.z); }\n"
    // the sycamore maple leaf outline (5 lobes): su = -1..1 across the leaf, sv = 0..1 stalk to tip. Returns false outside the leaf. r = distance from the leaf centre, R = outline radius, vd = distance to the nearest lobe axis (veins)
    "bool mapleLeaf(float su, float sv, out float r, out float R, out float vd, out bool pet){\n"
    " vec2 q = vec2(su*0.52, sv) - vec2(0.0, 0.30); r = length(q); float an = atan(q.x, q.y); R = 0.0; vd = 9.0;\n"
    " for (int k = 0; k < 5; k++){ float a0 = (float(k) - 2.0)*0.78; float w = k == 2 ? 1.0 : ((k == 1 || k == 3) ? 0.84 : 0.56); float da = an - a0; R = max(R, w*pow(max(cos(min(abs(da), 1.43)*2.2), 0.0), 1.4)); vd = min(vd, abs(sin(da))*r); }\n"
    " R = (0.14 + 0.52*R) * (1.0 + 0.06*sin(an*34.0 + sv*3.0)); pet = abs(su*0.52) < 0.018 && sv < 0.30;\n"
    " return !(r > R && !pet);\n"
    "}\n"
    "float v3n(vec3 p){ vec3 i = floor(p), f = fract(p); f = f*f*(3.0 - 2.0*f); return mix(mix(mix(h3(i), h3(i + vec3(1,0,0)), f.x), mix(h3(i + vec3(0,1,0)), h3(i + vec3(1,1,0)), f.x), f.y), mix(mix(h3(i + vec3(0,0,1)), h3(i + vec3(1,0,1)), f.x), mix(h3(i + vec3(0,1,1)), h3(i + vec3(1,1,1)), f.x), f.y), f.z); }\n"
    "flat in float vXf;\n"
    "void main(){\n"
    " if (vXf >= 0.0 && fract(52.9829189*fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) < vXf) discard;\n"
    " vec3 V = uCam - wp; float dist = length(V); V /= dist;\n"
    " vec3 N = normalize(vn); if (!gl_FrontFacing) N = -N;\n"
    " vec3 L = (uBake > 0.5) ? normalize(vec3(0.4, 0.8, 0.3)) : SUNL;\n"
    " float nd = dot(N, L); float d = max(nd, 0.0), wrap = max(nd*0.5 + 0.5, 0.0);\n"
    " vec3 alb = vc; float nor = step(1.15, vfl)*step(vfl, 1.35); float fir = step(1.35, vfl)*step(vfl, 1.5); float lar = step(1.05, vfl)*step(vfl, 1.15);\n"
    " if (vfl > 3.4){\n"
    "float su = vuv.x, sv = clamp(vuv.y, 0.0, 1.0), lid = vlid; float lr1 = fract(lid*17.31), lr2 = fract(lid*5.77 + 0.3), lr3 = fract(lid*91.7);\n"
    " vec2 P2 = vec2(su*0.5, sv - 0.30); float gr = length(P2); float ph = atan(P2.x, P2.y) + 0.07*(lr1 - 0.5); float ap = abs(ph);\n"
    " float Rr = 1.0/sqrt(pow(sin(ph)/0.5, 2.0) + pow(cos(ph)/0.70, 2.0));\n"
    " Rr *= 1.0 + 0.040*sin(ph*23.0 + lid*40.0) + 0.025*sin(ph*47.0 + lid*9.0);\n"
    " Rr *= 1.0 - (0.28 + 0.45*lr2)*exp(-pow(ph/0.085, 2.0));\n"
    " Rr *= 1.0 - 0.12*lr3*exp(-pow((ap - 0.62)/0.07, 2.0));\n"
    " bool blade = ap < 1.22 && gr < Rr; bool stalk = sv < 0.36 && abs(su) < 0.045*(1.0 + sv);\n"
    " if (!blade && !stalk) discard;\n"
    " float s0 = 0.27; float d0 = abs(fract(ph/s0 + 0.5) - 0.5)*s0*gr, d1 = abs(fract(ph/(s0*0.5) + 0.5) - 0.5)*s0*0.5*gr, d2 = abs(fract(ph/(s0*0.25) + 0.5) - 0.5)*s0*0.25*gr;\n"
    " float aa = fwidth(d0) + 1e-5;\n"
    " float v0 = 1.0 - smoothstep(0.0036, 0.0036 + aa*1.2, d0);\n"
    " float v1 = (1.0 - smoothstep(0.0026, 0.0026 + aa*1.2, d1))*smoothstep(0.20, 0.28, gr);\n"
    " float v2 = (1.0 - smoothstep(0.0020, 0.0020 + aa*1.2, d2))*smoothstep(0.36, 0.44, gr);\n"
    " float vein = max(v0, max(v1*0.8, v2*0.6))*(1.0 - smoothstep(0.5, 2.0, aa/0.0036))*step(0.04, gr)*(blade ? 1.0 : 0.0);\n"
    " float df = 1.0 - smoothstep(40.0, 120.0, dist);\n"
    " float hb = vein*0.006 + 0.003*(0.5 - abs(fract(ph/s0 + 0.5) - 0.5))*step(0.04, gr);\n"
    " { vec3 dpx = dFdx(wp), dpy = dFdy(wp); vec3 r1 = cross(dpy, N), r2 = cross(N, dpx); float det = dot(dpx, r1); vec3 gb = sign(det)*(dFdx(hb)*r1 + dFdy(hb)*r2); N = normalize(abs(det)*N - gb*df); nd = dot(N, L); d = max(nd, 0.0); wrap = max(nd*0.5 + 0.5, 0.0); }\n"
    " float rel = gr/max(Rr, 0.01);\n"
    " float strip = h3(vec3(floor(ph/s0 + 0.5), lid*50.0, 1.0)); float grain = h3(floor(vec3(P2*38.0, lid*30.0)));\n"
    " alb *= (0.94 + 0.12*strip)*(0.95 + 0.10*grain*df + 0.05*(1.0 - df));\n"
    " alb = mix(alb, alb*vec3(0.80, 1.0, 0.55) + vec3(0.0, 0.03, 0.0), (1.0 - smoothstep(0.0, 0.35, gr))*0.55);\n"
    " alb = mix(alb, alb*vec3(1.12, 0.86, 0.55), smoothstep(0.82, 1.0, rel)*0.55);\n"
    " if (lr3 > 0.78){ float sp = 1.0 - smoothstep(0.55, 0.62, h3(floor(vec3(P2*14.0, lid*7.0)))); alb = mix(alb, vec3(0.45, 0.26, 0.07), sp*smoothstep(0.7, 1.0, rel)*0.7); }\n"
    " alb = mix(alb, alb*vec3(1.22, 1.10, 0.70), vein*0.55);\n"
    " if (!blade) alb = vc*mix(vec3(0.62, 0.80, 0.45), vec3(1.0), vgk)*(0.8 + 0.2*sv);\n"
    " alb *= mix(0.62 + 0.26*vgk, 1.0, smoothstep(0.0, 0.9, vsh.x))*(0.85 + 0.25*vsh.y);\n"
    " } else if (vfl > 3.3 && vfl < 3.4){\n"                                                                          // EUROPEAN ASPEN: rounded triangular leaf, fine serrations and branching veins
    "   float sv = clamp(vuv.y, 0.0, 1.0), su = vuv.x; float taper = sin(3.1415926*pow(sv, 0.72)); float halfW = 0.035 + 0.48*taper*(0.88 + 0.12*sv); float serr = 0.012*sin(sv*78.0 + 0.6)*smoothstep(0.12,0.30,sv); halfW += serr;\n"
    "   float edge = abs(su); bool pet = sv < 0.20 && edge < 0.055*(1.0 + sv); if (edge > halfW && !pet) discard;\n"
    "   float midrib = 1.0 - smoothstep(0.012, 0.030, abs(su)*(0.42 + 0.58*sv));\n"
    "   float veinDist = 9.0; for (int side = 0; side < 2; side++){ for (int k = 0; k < 4; k++){ float t = 0.24 + 0.17*float(k); float x0 = (side == 0 ? -1.0 : 1.0)*(0.035 + 0.42*sin(3.1415926*pow(t,0.72))); float x1 = (side == 0 ? -1.0 : 1.0)*(0.035 + 0.46*sin(3.1415926*pow(min(t+0.16,0.94),0.72))); vec2 a = vec2(x0,t), b = vec2(x1,min(t+0.16,0.94)), p = vec2(su,sv); vec2 ab=b-a; float h=clamp(dot(p-a,ab)/max(dot(ab,ab),0.0001),0.0,1.0); veinDist=min(veinDist,length(p-(a+h*ab))); }}\n"
    "   float sideVeins = 1.0 - smoothstep(0.006,0.015,veinDist); float grain = h3(floor(vec3(su*95.0,sv*115.0,vlid*37.0))); float mottling = h3(floor(vec3(su*34.0,sv*43.0,vlid*13.0)));\n"
    "   alb *= 0.88 + 0.18*sv; alb *= 0.94 + 0.10*(grain-0.5) + 0.08*(mottling-0.5); alb = mix(alb, alb*vec3(0.78,0.92,0.70), smoothstep(0.72,1.0,edge/max(halfW,0.01))*0.42);\n"
    "   alb = mix(alb, vec3(1.00,0.72,0.08)*(0.80+0.30*sv)*(0.90+0.20*mottling), 0.90);\n"                       // golden autumn aspen (like the photo): yellow leaves on white trunks
    "   alb = mix(alb, alb*vec3(0.66,0.82,0.54), midrib*0.30); alb = mix(alb, alb*vec3(0.76,0.91,0.67), sideVeins*0.22);\n"
    "   alb = mix(alb, vec3(0.36,0.47,0.20), pet ? 0.72 : 0.0);\n"
    " } else if (vfl > 3.1){\n"                                                                          // SYCAMORE MAPLE leaf (3.2) or a CLUSTER card of G x G leaves (3.24 = 2 x 2, 3.26 = 3 x 3)
      " float sv = vuv.y, su = vuv.x; float r = 0.0, R = 0.0, vd = 9.0; bool pet = false;\n"
      " if (vfl > 3.22){\n"
      "   float G = vfl > 3.27 ? 4.0 : (vfl > 3.25 ? 3.0 : 2.0); vec2 g = vec2(vuv.x*0.5 + 0.5, vuv.y)*G; vec2 c0 = floor(g), f = g - c0; vec2 dn = vec2(f.x < 0.5 ? -1.0 : 1.0, f.y < 0.5 ? -1.0 : 1.0);\n"
      "   float best = -1.0, bid = 0.0; bool found = false;\n"
      "   for (int k = 0; k < 4; k++){\n"                                                                  // this cell and the 3 neighbours towards the nearest corner: a leaf may reach over into them
      "     vec2 cc = c0 + vec2((k & 1) == 1 ? dn.x : 0.0, k >= 2 ? dn.y : 0.0); if (cc.x < 0.0 || cc.y < 0.0 || cc.x >= G || cc.y >= G) continue;\n"
      "     float h1 = h3(vec3(cc, vlid*61.0 + 1.0)), h2 = h3(vec3(cc, vlid*47.0 + 5.0)), h4 = h3(vec3(cc, vlid*29.0 + 9.0)), h5 = h3(vec3(cc, vlid*13.0 + 3.0));\n"
      "     vec2 d = g - (cc + 0.5 + (vec2(h1, h2) - 0.5)*0.34); float rot = (h5 - 0.5)*3.2, cr = cos(rot), sr = sin(rot); d = vec2(cr*d.x + sr*d.y, -sr*d.x + cr*d.y);\n"
      "     float ls = 0.86 + 0.30*h4; float lsu = d.x/(0.52*ls), lsv = d.y/ls + 0.5; if (abs(lsu) > 1.0 || lsv < -0.05 || lsv > 1.05) continue;\n"
      "     float r2, R2, vd2; bool pet2; if (!mapleLeaf(lsu, lsv, r2, R2, vd2, pet2)) continue;\n"
      "     float zz = h2*0.7 + h4*0.3; if (zz > best){ best = zz; found = true; su = lsu; sv = lsv; r = r2; R = R2; vd = vd2; pet = pet2; bid = h1*3.1 + h4; }\n"
      "   }\n"
      "   if (!found) discard;\n"
      "   alb *= 0.84 + 0.32*fract(bid*7.1); if (fract(bid*13.7) > 0.88) alb *= vec3(1.9, 1.25, 1.0);\n"      // every leaf its own tone; ~12 % turn yellow, like the single-leaf model
      " } else { bool inLeaf = mapleLeaf(su, sv, r, R, vd, pet); if (!inLeaf) discard; }\n"
      " float vein = (1.0 - smoothstep(0.0, 0.014, vd)) * step(r, R*0.97) * step(0.0, sv - 0.05);\n"
      " alb *= (0.88 + 0.20*sv) * (1.0 - 0.16*smoothstep(0.80, 1.0, r/max(R, 0.01)));\n"
      " alb = mix(alb, alb*vec3(1.40, 1.28, 0.90) + vec3(0.02, 0.03, 0.0), vein*0.55);\n"
      " if (pet && r > R) alb = vec3(0.34, 0.40, 0.16);\n"
     " } else if (vfl > 2.5){\n"                                                                          // broadleaf leaf card: lobed leaf outline, midrib, side veins
     "   float sv = vuv.y, su = vuv.x; float wd = sin(3.14159*pow(clamp(sv, 0.0, 1.0), 0.75)) * (0.80 + 0.20*cos(sv*13.0 + 1.0)) * (1.0 - 0.12*abs(sin(sv*40.0)));\n"
     "   if (vgk > 0.5){\n"                                                                              // GINKGO leaf: a fan with a notch at the top edge, fine veins fanning out from the stalk
     "     float fsv = clamp(sv, 0.0, 1.0); vec2 q = vec2(su*0.92, (fsv - 0.52)*1.15); if (dot(q, q) > 1.05 || (fsv < 0.03 && abs(su) > 0.05)) discard;\n"
     "     vec2 g = q*2.9 + vec2(3.7, 1.3); vec2 gi = floor(g); float hh = h3(vec3(gi, 1.0)); float h2v = h3(vec3(gi, 7.0)); vec2 f = fract(g) - 0.5; f -= (vec2(hh, h2v) - 0.5)*0.30;\n"
     "     float an = atan(f.y, f.x) + hh*6.2831853; float rr = length(f); bool bud = hh > 0.88;\n"
     "     float R = bud ? 0.34 : 0.60*(0.86 + 0.14*abs(cos(2.5*an)))*(0.92 + 0.20*h2v);\n"
     "     if (!bud) R *= 1.0 - 0.17*(1.0 - smoothstep(0.0, 0.11, abs(sin(2.5*an))));\n"                  // every one of the 5 petals gets the little notch at its tip
     "     bool yl = hh > 0.80 && hh < 0.87;\n"                                                            // ~7 % of the cells: a young bronze-green leaf between the blossoms
     "     float lca = cos(hh*80.0), lsa = sin(hh*80.0); vec2 lf = vec2(lca*f.x + lsa*f.y, -lsa*f.x + lca*f.y);\n"
     "     if (yl){ rr = length(vec2(lf.x*1.9, lf.y*0.80)); R = 0.58; if (rr > R) discard; }\n"
     "     if (rr > R*1.12 && h3(floor(vec3(gi, 3.0))) > 0.85) discard;\n"
     "     float tt = rr/R; float fbr = clamp(dot(alb, vec3(0.333))/0.85, 0.82, 1.22); float tn = clamp(0.50*h2v + 0.35*fract(hh*11.3) + 0.45*h3(floor(wp*0.4)) - 0.10, 0.0, 1.0); vec3 pk = mix(vec3(1.02, 0.91, 0.94), vec3(0.97, 0.50, 0.68), tn*tn*1.15)*fbr;\n"
     "     vec3 fc = mix(pk, vec3(1.0, 0.94, 0.96), smoothstep(0.55, 1.0, tt)*(0.55 + 0.35*h2v));\n"
     "     fc *= 1.0 - 0.10*smoothstep(0.0, 0.10, abs(fract(an*5.0/6.2831853) - 0.5) - 0.0)*smoothstep(0.2, 0.7, tt);\n"
     "     fc = mix(fc, vec3(0.93, 0.46, 0.62), (1.0 - smoothstep(0.04, 0.17, tt))*0.50);\n"
     "     float stm = step(0.82, fract(an*7.0/6.2831853 + hh))*step(0.20, tt)*step(tt, 0.42); fc = mix(fc, vec3(0.95, 0.80, 0.35), stm*0.8);\n"
     "     if (bud) fc = mix(vec3(0.86, 0.38, 0.58), vec3(0.98, 0.68, 0.80), tt);\n"
     "     fc *= 1.0 - 0.09*(1.0 - smoothstep(0.0, 0.09, abs(fract(an*5.0/6.2831853 + 0.1) - 0.5)*2.0 - 0.80))*smoothstep(0.15, 0.5, tt);\n"   // faint dark veins running to each petal
     "     if (yl){ vec3 lc = mix(vec3(0.46, 0.34, 0.18), vec3(0.40, 0.52, 0.20), h2v); fc = lc*(1.0 + 0.30*(1.0 - smoothstep(0.0, 0.07, abs(lf.y)))*step(0.0, lf.x + 0.3))*fbr; }\n"      // bronze leaf with a pale midrib

     "     alb = fc*(0.82 + 0.30*fsv);\n"
     "   } else if (vfl > 3.30 && vfl < 3.40){\n"
     "     float t = clamp(sv, 0.0, 1.0); float u = clamp((t - 0.13)/0.87, 0.0, 1.0); float au = abs(su);\n"
     "     float bw = pow(sin(3.14159*pow(u, 0.62)), 0.80) * (1.0 - 0.38*smoothstep(0.62, 1.0, u));\n"
     "     float tooth = 0.93 + 0.07*abs(fract(u*11.0 + 0.5*h3(floor(vec3(wp.x*3.0, wp.y*3.0, wp.z*3.0))))*2.0 - 1.0);\n"
     "     bool stalk = t < 0.13; float edge = (stalk ? 0.035 : bw*tooth*0.98);\n"
     "     if (au > edge) discard;\n"
     "     float lt = h3(floor(wp*vec3(2.3, 2.3, 2.3))); float lt2 = h3(floor(wp*vec3(5.1, 4.7, 5.3)));\n"
     "     vec3 top = mix(vec3(0.20, 0.36, 0.11), vec3(0.34, 0.50, 0.15), lt*0.9 + 0.1*lt2);\n"
     "     if (lt2 > 0.93) top = mix(top, vec3(0.62, 0.55, 0.14), 0.7);\n"
     "     float rib = (1.0 - smoothstep(0.0, 0.07, au)) * step(t, 0.96);\n"
     "     float vn = 1.0 - smoothstep(0.0, 0.09, abs(fract(u*7.0 - au*1.7) - 0.5)*2.0 - 0.80); vn *= step(0.10, u) * step(au, edge*0.88);\n"
     "     float rim = smoothstep(0.62, 1.0, au/max(edge, 0.05));\n"
     "     vec3 lc = top*(0.82 + 0.30*u);\n"
     "     lc = mix(lc, lc*vec3(1.30, 1.28, 0.95) + vec3(0.03, 0.04, 0.0), max(rib*0.60, vn*0.40));\n"
     "     lc = mix(lc, lc*vec3(1.22, 1.20, 0.70), rim*0.40);\n"
     "     if (stalk) lc = vec3(0.62, 0.58, 0.34);\n"
     "     alb = lc;\n"
     "   } else {\n"
     "   if (abs(su) > wd) discard;\n"
     "   float rib = 1.0 - smoothstep(0.0, 0.10, abs(su)); float vein = 1.0 - smoothstep(0.0, 0.10, abs(fract(sv*7.0 - abs(su)*1.6) - 0.5)*2.0 - 0.80);\n"
     "   alb *= (0.90 + 0.22*sv) * (1.0 + 0.30*rib) * (1.0 + 0.08*vein);\n"
     "   alb = mix(alb, alb*vec3(0.80, 0.95, 0.75), smoothstep(0.55, 1.0, abs(su)/max(wd, 0.05))*0.5);\n"
     "   }\n"
     " } else if (vfl > 1.5){\n"                                                                          // trunk: vertical bark furrows
    "  float br = h3(floor(vec3(wp.x*7.0, wp.y*0.7, wp.z*7.0))); float pl = h3(floor(vec3(wp.x*3.0, wp.y*2.2, wp.z*3.0))); alb *= mix((0.65 + 0.7*br) * (0.80 + 0.40*pl), 0.97, vgk); float sbn = h3(floor(vec3(wp.x*18.0, wp.y*1.1, wp.z*18.0))); float sbv = h3(floor(vec3(wp.x*4.2, wp.y*2.0, wp.z*4.2))); float sbl = abs(sin(wp.x*17.0 + wp.z*13.0 + sbn*4.0 + wp.y*0.8)); float sbr = smoothstep(0.62, 0.91, sbl); float sbf = smoothstep(0.68, 0.91, h3(floor(vec3(wp.x*8.0, wp.y*3.8, wp.z*8.0)))); float sbg = 0.84 + 0.30*h3(floor(vec3(wp.x*34.0, wp.y*1.5, wp.z*34.0))); vec3 spruceBark = vec3(0.34,0.25,0.19)*(0.78+0.42*sbv)*sbg; spruceBark = mix(spruceBark, vec3(0.48,0.39,0.29)*(0.82+0.30*sbv), sbf*0.48); spruceBark *= 1.0 - 0.58*sbr; float resin = smoothstep(0.94,0.985,h3(floor(vec3(wp.x*21.0,wp.y*5.0,wp.z*21.0))))*(1.0-sbr); spruceBark = mix(spruceBark, vec3(0.62,0.35,0.12), resin*0.55); float mossBand = 1.0-smoothstep(0.0,0.42,vsh.y); spruceBark = mix(spruceBark, vec3(0.18,0.25,0.12), mossBand*0.20*(0.5+0.5*sbv));\n"
    // Silver-fir-inspired conifer bark finish: cool grey-taupe plates, fine vertical seams and subtle pale lichen flecks.
      "float fN = h3(floor(vec3(wp.x*5.2, wp.y*2.6, wp.z*5.2)));\n"
      "float fFine = h3(floor(vec3(wp.x*28.0, wp.y*1.0, wp.z*28.0)));\n"
      "float fStripe = abs(sin(wp.x*12.0 + wp.z*10.0 + h3(floor(wp*vec3(7.0,1.3,7.0)))*3.2));\n"
      "float fSeam = smoothstep(0.78,0.96,fStripe);\n"
      "float fPlate = smoothstep(0.52,0.82,h3(floor(vec3(wp.x*3.8,wp.y*3.1,wp.z*3.8))));\n"
      "vec3 firBark = vec3(0.39,0.36,0.31)*(0.82+0.32*fN)*(0.90+0.18*fFine);\n"
      "firBark = mix(firBark, vec3(0.53,0.49,0.42)*(0.86+0.22*fN), fPlate*0.42);\n"
      "firBark *= 1.0-0.38*fSeam;\n"
      "float lichen = smoothstep(0.88,0.98,h3(floor(vec3(wp.x*11.0,wp.y*2.0,wp.z*11.0))))*(1.0-fSeam);\n"
      "firBark = mix(firBark, vec3(0.59,0.57,0.49), lichen*0.18);\n"
      "spruceBark = mix(spruceBark, firBark, 0.38);\n"
    // European larch-inspired bark: warm reddish-brown plates, deep narrow fissures and subtle scaly texture.
      "float larchMask = smoothstep(0.315, 0.345, vc.r) * (1.0 - smoothstep(0.235, 0.265, vc.g));\n"
      "float lN = h3(floor(vec3(wp.x*4.6, wp.y*2.0, wp.z*4.6)));\n"
      "float lFine = h3(floor(vec3(wp.x*31.0, wp.y*1.1, wp.z*31.0)));\n"
      "float lPlate = smoothstep(0.48, 0.82, h3(floor(vec3(wp.x*5.5, wp.y*3.6, wp.z*5.5))));\n"
      "float lCrackWave = abs(sin(wp.x*15.0 + wp.z*12.0 + h3(floor(wp*vec3(5.0,1.4,5.0)))*3.5));\n"
      "float lCrack = smoothstep(0.70, 0.94, lCrackWave);\n"
      "vec3 larchBark = vec3(0.38,0.205,0.125)*(0.78+0.42*lN)*(0.88+0.20*lFine);\n"
      "larchBark = mix(larchBark, vec3(0.53,0.32,0.205)*(0.82+0.28*lN), lPlate*0.48);\n"
      "larchBark *= 1.0-0.48*lCrack;\n"
      "float lScale = smoothstep(0.78,0.94,h3(floor(vec3(wp.x*12.0,wp.y*5.0,wp.z*12.0)))) * (1.0-lCrack);\n"
      "larchBark = mix(larchBark, vec3(0.62,0.40,0.27), lScale*0.16);\n"
      "spruceBark = mix(spruceBark, larchBark, larchMask);\n"
      "float aspM = smoothstep(0.60, 0.64, vc.r);\n"
      "float aN = h3(floor(vec3(wp.x*6.0, wp.y*1.2, wp.z*6.0)));\n"
      "float aFine = h3(floor(vec3(wp.x*26.0, wp.y*3.0, wp.z*26.0)));\n"
      "float aRow = fract(wp.y*2.1 + h3(floor(vec3(wp.x*8.0, 0.0, wp.z*8.0)))*3.0);\n"
      "float aMark = step(0.84, h3(floor(vec3(wp.x*8.0, wp.y*2.1, wp.z*8.0)))) * smoothstep(0.0, 0.10, aRow) * (1.0 - smoothstep(0.10, 0.30, aRow));\n"
      "vec3 aspenBark = vec3(0.76, 0.75, 0.69)*(0.90 + 0.16*aN)*(0.94 + 0.08*aFine);\n"
      "aspenBark = mix(aspenBark, vec3(0.52, 0.56, 0.47), smoothstep(0.68, 0.95, aFine)*0.30);\n"
      "aspenBark = mix(aspenBark, vec3(0.10, 0.09, 0.08), aMark*0.88);\n"
      "spruceBark = mix(spruceBark, aspenBark, aspM);\n"
      "alb = mix(alb, spruceBark, max(0.68, aspM)*(1.0-vgk)); if (vgk > 0.5 && vfl < 2.15){ float cw1 = wp.x*13.0 + wp.z*9.0; float cn1 = h3(floor(vec3(wp.x*10.0, wp.y*0.6, wp.z*10.0))); float cn2 = h3(floor(vec3(wp.x*3.5, wp.y*1.6, wp.z*3.5))); float cfis = abs(sin(cw1 + 4.0*cn1 + wp.y*0.45)); float cfur = smoothstep(0.50, 0.92, 1.0 - cfis); float clen = abs(fract(wp.y*9.0 + cn2*3.0) - 0.5); float clent = (1.0 - smoothstep(0.0, 0.06, clen))*step(0.45, cn1); float ccrk = step(0.80, h3(floor(vec3(wp.x*7.0, wp.y*4.0, wp.z*7.0)))); vec3 cbark = vc*vec3(1.0, 0.96, 0.92)*(0.80 + 0.40*cn2); cbark = mix(cbark, cbark*0.32, cfur*0.85); cbark *= 1.0 - 0.30*ccrk; cbark = mix(cbark, vec3(0.52, 0.45, 0.42), clent*0.55*(1.0 - cfur)); float cdamp = 1.0 - smoothstep(0.0, 0.30, vsh.y); float cmp = smoothstep(0.50, 0.80, h3(floor(vec3(wp.x*2.2, wp.y*1.1, wp.z*2.2))) + 0.35*cdamp); vec3 cmoss = vec3(0.17, 0.27, 0.08)*(0.7 + 0.6*cn1); cbark = mix(cbark, cmoss, clamp(cmp*(0.30 + 0.70*cdamp), 0.0, 1.0)*(0.35 + 0.65*(1.0 - cfur))); cbark = mix(cbark, cbark*0.60, cdamp*0.50); float ca = wp.x*8.0 + wp.z*6.0; float row = floor(wp.y*16.0); float rf = fract(wp.y*16.0); float cell = floor(ca*0.9 + h3(vec3(row, 3.0, 1.0))*5.0); float cu = fract(ca*0.9 + h3(vec3(row, 3.0, 1.0))*5.0); float lh = h3(vec3(row, cell, 7.0)); float lent = step(0.62, lh)*(1.0 - smoothstep(0.10, 0.22, abs(rf - 0.5)))*smoothstep(0.0, 0.15, cu)*(1.0 - smoothstep(0.55, 0.85, cu)*step(0.0, 1.0)); float peel = smoothstep(0.78, 0.92, h3(floor(vec3(wp.x*2.0, wp.y*3.2, wp.z*2.0)))) * (0.6 + 0.4*sin(wp.y*40.0 + ca)); float grain = 0.82 + 0.34*h3(floor(vec3(wp.x*32.0, wp.y*1.35, wp.z*32.0))); vec3 sb = vc*vec3(0.98, 0.96, 0.92)*grain*(0.78 + 0.38*h3(floor(vec3(wp.x*3.8, wp.y*1.8, wp.z*3.8)))); sb = mix(sb, vec3(0.48, 0.43, 0.36)*(0.78 + 0.42*lh), lent*0.82); sb = mix(sb, sb*vec3(1.42, 1.34, 1.24), peel*0.52); sb *= 1.0 - 0.22*(1.0 - smoothstep(0.0, 0.12, abs(rf - 0.5)))*step(0.62, lh)*(1.0 - lent); float cm2 = clamp(cmp*(0.30 + 0.70*cdamp), 0.0, 1.0); sb = mix(sb, cmoss, cm2*0.55); alb = mix(cbark, sb, 0.80); } if (vfl > 2.15 && vfl < 2.3){ float w1 = wp.x*11.0 + wp.z*7.0; float n1 = h3(floor(vec3(wp.x*9.0, wp.y*0.5, wp.z*9.0))); float n2 = h3(floor(vec3(wp.x*3.0, wp.y*1.4, wp.z*3.0))); float rg = abs(sin(w1 + 3.5*n1 + wp.y*0.35)); float fur = smoothstep(0.55, 0.95, 1.0 - rg); float crk = step(0.82, h3(floor(vec3(wp.x*6.0, wp.y*5.0, wp.z*6.0)))); alb = vc*vec3(1.0, 0.97, 0.92)*(0.80 + 0.40*n2); alb = mix(alb, alb*0.38, fur*0.85); alb *= 1.0 - 0.35*crk; alb = mix(alb, alb*vec3(1.25, 1.22, 1.18), (1.0 - fur)*0.25*n1); alb = mix(alb, vec3(0.28, 0.33, 0.16), (1.0 - smoothstep(0.0, 0.10, vsh.y))*0.30*n2); alb = mix(alb, vec3(0.55, 0.58, 0.45), smoothstep(0.55, 0.9, n2)*0.18*(1.0 - fur)); }"
    " } else if (dist < 160.0 && uLow < 0.5){ float nz = h3(floor(wp*vec3(2.2, 3.4, 2.2))) * 0.6 + h3(floor(wp*vec3(5.5, 8.0, 5.5))) * 0.4;\n"   // needle clumps / branch lumps
    "   alb *= mix(1.0, 0.80 + 0.45*nz, 1.0 - smoothstep(60.0, 160.0, dist)); }\n"
    " if (vfl > 3.1 && vfl < 3.3 && vgk < 0.5) alb = mix(alb, alb*vec3(1.38, 1.32, 1.12) + vec3(0.035, 0.045, 0.012), 0.85);\n"          // maple leaves: lighter, fresher green
    // realism: soft light / shade clumps through the crown, natural hue drift, mossy darker trunk foot (smooth noise = no shimmer; skipped far away and in low quality)
    " if (vgk < 0.5 && uLow < 0.5 && dist < 90.0){ float rk = 1.0 - smoothstep(50.0, 90.0, dist);\n"
    "   float c1 = v3n(wp*0.85), c2 = v3n(wp*0.31 + 7.0);\n"
    "   if (vfl > 1.5 && vfl <= 2.5){ float up = vsh.y; alb *= mix(1.0, 0.82 + 0.36*v3n(wp*vec3(5.0, 1.1, 5.0)), rk);\n"
    "     float moss = smoothstep(0.50, 0.72, c1) * (1.0 - smoothstep(0.03, 0.22, up)); float fis = 1.0 - smoothstep(0.02, 0.13, abs(v3n(wp*vec3(7.0, 0.9, 7.0)) - 0.5)); alb *= 1.0 - 0.34*fis*(1.0 - vgk)*(1.0 - smoothstep(25.0, 60.0, dist));\n"
    "     alb = mix(alb, vec3(0.20, 0.29, 0.08)*(0.7 + 0.6*c2)*(0.8 + 0.4*v3n(wp*14.0)), moss*0.80*rk);\n"
    "     alb *= mix(1.0, 0.68 + 0.32*smoothstep(0.0, 0.06, up), rk); }\n"
    "   else if (vfl > 0.5){ alb *= mix(1.0, 0.74 + 0.52*c1, rk); alb *= mix(vec3(1.0), mix(vec3(0.90, 0.98, 1.06), vec3(1.12, 1.03, 0.82), smoothstep(0.28, 0.72, c2)), 0.75*rk); }\n"
    " }\n"
    " if (vfl > 3.1 && vfl < 3.3 && vgk < 0.5){ float tw = v3n(wp*2.4 + 31.0); alb *= mix(vec3(0.90, 0.97, 0.92), vec3(1.16, 1.08, 0.80), smoothstep(0.35, 0.75, tw)); }\n"   // maple: neighbouring leaf bunches differ in hue
    " if (vgk < 0.5 && (vfl > 2.5 || (vfl > 0.5 && vfl <= 1.5))) alb = mix(alb, vc*(vfl > 3.1 && vfl < 3.3 ? vec3(1.30, 1.26, 1.08) : vec3(0.92)), 0.40*smoothstep(25.0, 75.0, dist));\n"   // soft leaf detail at range: less shimmer
    " if (vfl > 1.5 && vfl <= 2.5 && vgk < 0.5){ float bw = (1.0 - smoothstep(25.0, 60.0, dist))*(uLow > 0.5 ? 0.0 : 1.0); vec3 bp = wp*vec3(9.0, 1.4, 9.0);\n"
    "   float rd = 1.0 - abs(v3n(bp)*2.0 - 1.0); rd *= rd; float rd2 = 1.0 - abs(v3n(bp*2.3 + 5.0)*2.0 - 1.0);\n"
    "   float hb2 = (rd*0.7 + rd2*0.3)*0.05*bw; vec3 dpx2 = dFdx(wp), dpy2 = dFdy(wp); vec3 q1 = cross(dpy2, N), q2 = cross(N, dpx2); float dt2 = dot(dpx2, q1);\n"
    "   vec3 gb2 = sign(dt2)*(dFdx(hb2)*q1 + dFdy(hb2)*q2); N = normalize(abs(dt2)*N - gb2); nd = dot(N, L); d = max(nd, 0.0); wrap = max(nd*0.5 + 0.5, 0.0);\n"
    "   alb *= 1.0 - 0.38*(1.0 - rd)*bw; }\n"
    " vec3 sky = vec3(0.50, 0.66, 0.95), gnd = vec3(0.26, 0.30, 0.18);\n"
    " vec3 amb = mix(gnd, sky, N.y*0.5 + 0.5) * 0.95 + vec3(0.06, 0.09, 0.05);\n"
    " if (vgk > 0.5 && vfl > 3.4) amb = mix(amb, vec3(0.86, 0.66, 0.72), 0.65);\n"            // ginkgo: leaves seen from below must not take the dark ground colour as their ambient light
    " vec3 col = alb * (amb + vec3(1.10, 1.00, 0.82)*(0.62*d + 0.32*wrap));\n"
    " col += alb * vec3(0.70, 0.85, 0.20) * lar * pow(max(dot(-V, L), 0.0), 2.0) * 0.18;\n"
    " if (vfl > 1.15 && vfl < 1.35) col += vec3(0.55, 0.62, 0.45) * pow(max(dot(reflect(-L, N), V), 0.0), 14.0) * 0.07 * max(nd, 0.0);\n"
    " if (vfl > 2.9 && vfl < 3.3 && vgk < 0.5) col += vec3(0.60, 0.70, 0.50) * pow(max(dot(reflect(-L, N), V), 0.0), 22.0) * 0.14 * max(nd, 0.0);\n"                // glossy ivy leaves
    " if (vgk > 0.5 && vfl > 2.5 && vfl < 3.1){ float bk = max(-nd, 0.0); col += alb*vec3(1.0, 0.55, 0.70)*(bk*0.55 + pow(max(dot(-V, L), 0.0), 2.0)*0.70); }\n"
    " if (vfl > 3.4){ float back = max(-nd, 0.0); col += alb*vec3(1.0, 0.62, 0.74)*back*(0.55 + 0.55*vgk); col += alb*vec3(1.0, 0.66, 0.78)*vgk*0.22; col += alb*vec3(1.0, 0.62, 0.72)*pow(max(dot(-V, L), 0.0), 3.0)*0.45; col += vec3(0.7, 0.65, 0.45)*pow(max(dot(reflect(-L, N), V), 0.0), 18.0)*0.10*max(nd, 0.0); }\n"
    " col += alb * vec3(0.78, 0.92, 0.32) * pow(max(dot(-V, L), 0.0), 2.5) * 0.20;\n"                  // sun shining through the needles
    " col += vec3(0.34, 0.44, 0.32) * pow(1.0 - max(dot(N, V), 0.0), 3.0) * 0.06;\n"                     // soft sky rim
    " float lum = dot(col, vec3(0.299, 0.587, 0.114)); col = mix(vec3(lum), col, 0.90);\n col = pow(col, vec3(0.97));\n"
    " float fog = 1.0 - exp(-pow(dist/2850.0, 1.35));\n"
    " col = mix(col, vec3(0.72, 0.87, 0.98), clamp(fog, 0.0, 1.0));\n"
    " o = vec4(col, 1.0);\n"
    "}";

// ---- far trees as camera-facing billboards (Normal quality): the tree is baked once from the side into a texture and drawn as one quad that always turns to the camera ----
static const char* CB_VS =
    "#version 300 es\n"
    "layout(location=0) in vec2 q; layout(location=3) in vec4 inst; layout(location=4) in float instY;\n"
    "uniform mat4 uVP; uniform vec3 uCam; uniform vec3 uSize; uniform float uTime; out vec2 vuv; out vec3 vtint; out float vdist; out vec2 vwd; flat out vec2 vlay; flat out float vmix;\n"      // uSize = half width, bottom y, height (tree scale 1)
    "uniform vec2 uXf; flat out float vXf;\n"
    "void main(){\n"
    " vXf = uXf.y > 0.0 ? smoothstep(uXf.x, uXf.y, length(uCam.xz - inst.xy)) : -1.0;\n"
    " vec2 d = uCam.xz - inst.xy; float l = max(length(d), 1e-3); vec2 f = d / l;\n"
    " vec3 right = vec3(f.y, 0., -f.x);\n"                                                                      // upright, turns round the vertical axis to face the camera
    " vec3 base = vec3(inst.x, instY, inst.y);\n"
    " float k1 = fract(sin(dot(inst.xy, vec2(39.346, 11.135)))*24634.6345), k2 = fract(sin(dot(inst.xy, vec2(73.156, 52.235)))*13578.1459);\n"
    " vec3 wp = base + right * (q.x * uSize.x * inst.z * (0.84 + 0.34*k1)) + vec3(0., uSize.y + q.y * uSize.z, 0.) * inst.z * (0.90 + 0.22*k2);\n"
    " { float hh = max(uSize.y + q.y * uSize.z, 0.0) / 16.0; float ph = uTime*1.4 + inst.x*0.11 + inst.y*0.07;\n"          // same wind lean as the 3D tree
    "   vec2 sw = vec2(sin(ph)*0.35, cos(ph*0.8)*0.22) * hh*hh * inst.z; float cs = cos(inst.w), sn = sin(inst.w);\n"
    "   wp.x += 0.0*(cs*sw.x + sn*sw.y); wp.z += 0.0*(-sn*sw.x + cs*sw.y); }\n"
    " vuv = vec2(q.x * 0.5 + 0.5, q.y); vwd = vec2(sin(uTime*1.5 + inst.x*0.11 + inst.y*0.09), sin(uTime*3.1 + inst.x*0.23));\n"
    // which of the 8 baked views (taken from 8 directions round the tree) looks like the real tree from here: the two nearest are cross-faded
    " float ang = atan(f.x, f.y); if (ang < 0.) ang += 6.2831853;\n"
    " float u = ang * (8.0 / 6.2831853); float l0 = floor(u); vmix = u - l0; if (l0 >= 8.) l0 -= 8.;\n"
    " vlay = vec2(l0, (l0 >= 7.) ? 0. : l0 + 1.);\n"
    " float v = fract(sin(dot(inst.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"                                  // same per-tree green variation as the 3D trees
    " vtint = (0.85 + 0.32 * v) / 0.85 * mix(vec3(1.0), vec3(1.08, 1.0, 0.86), fract(v * 7.3));\n"
    " vdist = length(uCam - base);\n"
    " gl_Position = uVP * vec4(wp, 1.);\n"
    "}";
static const char* CB_FS =
    "#version 300 es\nprecision highp float; precision mediump sampler2DArray;\n"
    "in vec2 vuv; in vec3 vtint; in float vdist; in vec2 vwd; flat in vec2 vlay; flat in float vmix; uniform sampler2DArray uTex; uniform float uLeafy; out vec4 o;\n"
    "flat in float vXf;\n"
    "void main(){\n"
    " if (vXf >= 0.0 && fract(52.9829189*fract(dot(floor(gl_FragCoord.xy), vec2(0.06711056, 0.00583715)))) >= vXf) discard;\n"
    " vec2 uvw = vuv; float kq = smoothstep(0.30, 0.85, vuv.y); uvw.x += (vwd.x*0.014 + vwd.y*0.006*sin(vuv.y*9.0))*kq;\n"
    " vec4 t = mix(texture(uTex, vec3(uvw, vlay.x)), texture(uTex, vec3(uvw, vlay.y)), vmix);\n"
    " float nz = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);\n"      // dither: soft, leafy edge instead of a hard cut-out
    " if (t.a < mix(0.25 + 0.3 * nz, 0.32 + 0.14 * nz, uLeafy)) discard;\n"
    " vec3 c = t.rgb / max(t.a, 0.001) * vtint;\n"
    " float lum = dot(c, vec3(0.33));\n"
    " c *= mix(0.72, 1.12, smoothstep(0.0, 0.9, vuv.y));\n"                                          // darker low inside the crown, lighter at the top = depth like a 3D tree
    " c = mix(c, c * (0.82 + 0.5 * lum) * vec3(1.02, 1.0, 0.94), 0.5);\n"                           // extra leaf-contrast so it is not a flat colour
    " c *= 0.9 + 0.2 * fract(sin(dot(floor(vuv * vec2(46., 92.)), vec2(12.9898, 78.233))) * 43758.5453);\n"
    " vec2 cl = floor(vuv * vec2(9., 18.)); float cn = fract(sin(dot(cl, vec2(41.3, 17.7))) * 9341.7);\n"   // big leaf clumps: some lit, some in shade
    " c *= 0.8 + 0.4 * cn;\n"
    " c = mix(vec3(dot(c, vec3(0.33))), c, 1.15);\n"                                                  // slightly richer colour
    " c += vec3(0.05, 0.045, 0.02) * smoothstep(0.55, 1.0, vuv.y) * (1.0 - t.a * 0.3);\n"              // sunlit top edge   // fine leaf/needle speckle
    " if (uLeafy > 0.5){ vec3 b = t.rgb / max(t.a, 0.001) * vtint; float side = (vuv.x - 0.5) * 2.0;\n"                  // maple: keep the baked leaves and branches (no square speckle / blocks)
    "   c = b * mix(0.78, 1.10, smoothstep(0.15, 0.95, vuv.y)) * (1.0 - 0.10 * side); c = mix(vec3(dot(c, vec3(0.33))), c, 1.08); }\n"
    " float fg = 1.0 - exp(-pow(vdist / 2000.0, 1.25));\n"
    " o = vec4(mix(c, vec3(0.72, 0.87, 0.98), clamp(fg, 0.0, 1.0)), 1.0);\n"
    "}";
const int CB_VIEWS = 8, CB_W = 256, CB_H = 512;   // 8 views round the tree, each a lit 384x768 picture (keep CB_VIEWS = 8 in sync with the shader)
static GLuint gCbProg = 0, gCbTex[N_SP] = {0}, gCbVAO[N_SP] = {0}, gCbInst[N_SP] = {0}, gCbQuad = 0;
static float gCbHW[N_SP] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}, gCbY0[N_SP] = {0}, gCbH[N_SP] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
static GLint uCb_VP = -1, uCb_Cam = -1, uCb_Size = -1, uCb_Tex = -1, uCb_Time = -1;
static bool gCbReady = false;
const float CO_BB_DIST = 330.f;   // billboards start where the 3D tree has already faded to its flat far colour, so there is no visible switch

struct CoTree { float x, z, s, r, y; uint8_t sp; float lx = 0.f, lz = 0.f; uint8_t bk = 0; float fallT = -1.f, fdx = 0.f, fdz = 0.f; };   // bk = 1: young roadside tree that SNAPS when the car hits it fast (like Forza Horizon 5); fallT = seconds since it broke (-1 = standing)   // lx, lz = permanent lean of the crown (metres at 16 m height): the ginkgo avenue leans over the road
// v452: position-based hash 0..1 (NOT the planting RNG, so no tree moves): gives every tree its own height without changing the layout
static const float TREE_SIZE_MIN = 0.60f, TREE_SIZE_MAX = 1.50f;   // v124: size of every tree = its species size x a random factor in this range
static inline float hgtHash(float x, float z, float k){ const float v = std::sin(x * 12.9898f + z * 78.233f + k * 37.719f) * 43758.5453f; return v - std::floor(v); }
static inline float coCrown(uint8_t sp){ return sp == 0 ? 2.7f : (sp == 2 ? 2.5f : (sp == 3 ? 3.2f : (sp == 4 ? 2.3f : (sp == 5 ? 4.2f : (sp == 6 ? 2.8f : (sp >= 7 && sp <= 16 ? 6.0f : (sp == 17 ? 2.8f : 3.5f))))))); }   // crown radius (m, scale 1) for the trunk / crown collision
static std::vector<CoTree> gCo;
static GLuint gCoProg = 0, gCoVAO[N_SP][5], gCoVBO[N_SP][5], gCoIBO[N_SP][5], gCoInst[N_SP][5]; static int gCoIdx[N_SP][5]; static GLint uCo_VP = -1, uCo_Cam = -1, uCo_Time = -1, uCo_Bake = -1, uCo_Low = -1;
static bool gCoReady = false;
const float CO_MAX_DIST = 2300.f, CO_LOD0 = 36.f, CO_LOD1 = 70.f;

// Planting is spread over many frames (time-sliced) so the game starts at once instead of freezing while ~28000 trees are placed.
// Trees that are planted but not "loaded" yet (planting still running) are drawn as 2D pictures (billboards) only; the 3D models switch on when loading is done.
static bool gCoDone = false;                       // true once every tree is planted (3D models + collision are enabled then)
struct CoPlanter { std::mt19937 rng{0x5eed1234u}; std::unordered_set<long long> used; int phase = 0, t = 0, n = 0; bool gk = false; };
static CoPlanter gPl;

// plant for at most budgetSec seconds; returns true when ALL trees are planted
static bool coPlantStep(double budgetSec){
    using Clk = std::chrono::steady_clock; const Clk::time_point t0 = Clk::now();
    auto over = [&]{ return std::chrono::duration<double>(Clk::now() - t0).count() > budgetSec; };
    CoPlanter& P = gPl; auto U = [&]{ return std::uniform_real_distribution<float>(0.f, 1.f)(P.rng); };
    auto freeCell = [&](float x, float z, float cell){ const long long k = ((long long)std::floor(x / cell) << 32) ^ (long long)(std::floor(z / cell) + 100000); return P.used.insert(k).second; };
    auto hs = [](float x, float y){ const float h = std::sin(x*127.1f + y*311.7f) * 43758.5453f; return h - std::floor(h); };
    auto vn = [&](float x, float y){ const float ix = std::floor(x), iy = std::floor(y), fx = x - ix, fy = y - iy, u = fx*fx*(3 - 2*fx), v = fy*fy*(3 - 2*fy);
        return (hs(ix, iy)*(1-u) + hs(ix+1, iy)*u)*(1-v) + (hs(ix, iy+1)*(1-u) + hs(ix+1, iy+1)*u)*v; };
    auto clump = [&](float x, float z){ return 0.65f*vn(x*0.012f + 9.f, z*0.012f + 4.f) + 0.35f*vn(x*0.05f, z*0.05f); };   // forest patches with glades
    auto sstep = [](float a, float b, float x){ x = std::min(1.f, std::max(0.f, (x - a) / (b - a))); return x*x*(3 - 2*x); };
    auto ground = [&](float x, float z){ return (float)Terrain::renderH(x, z); };      // the DRAWN ground (mesh triangles), so no tree sinks into it
    auto add = [&](float x, float z, float y, float s){ // species by place (altitude + distance to the river), like a real Swiss valley: broadleaf sycamore maple on the valley floor and by the water,
        //   spruce + silver fir on the lower slopes, spruce + larch higher up, larch + pine (+ a few spruce) at the tree line
        //   species: 0 spruce, 1 pine, 2 Norway spruce, 3 silver fir, 4 larch, 5 sycamore maple, 6 rowan
        static const float W[4][7] = { {0.03f,0.02f,0.21f,0.22f,0.10f,0.38f,0.04f},     // valley floor / river bank (< 35 m), a few rowans
                                       {0.04f,0.04f,0.28f,0.40f,0.06f,0.14f,0.04f},     // lower slopes (35 - 110 m): silver fir is now the commonest tree here
                                       {0.06f,0.10f,0.31f,0.12f,0.31f,0.06f,0.04f},     // upper slopes (110 - 190 m)
                                       {0.08f,0.22f,0.15f,0.00f,0.49f,0.05f,0.01f} };   // tree line (> 190 m)
        const float rdw = (float)std::fabs(River::riverSd(x, z));
        const int band = (y < 35.f || rdw < 60.f) ? 0 : (y < 110.f ? 1 : (y < 190.f ? 2 : 3));
        const float q = U(); float acc = 0.f; uint8_t sp = 2;
        const bool wet = rdw < 60.f || Terrain::lakeDn(x, z) < 2.6;   // v498: river bank / lake shore
        if ((wet || band <= 1) && U() < (wet ? 0.45f : 0.16f)) sp = 17; // European Aspen: scattered small groups on open valley meadows and woodland edges
        else for (int k = 0; k < 7; k++){ acc += W[band][k]; if (q < acc){ sp = (uint8_t)k; break; } }
        if (band >= 2) s *= 1.f - 0.25f * sstep(110.f, 230.f, y);                         // smaller trees higher up
        if (sp == 2) s *= 1.12f; else if (sp == 3) s *= 1.15f; else if (sp == 4) s *= 1.08f; else if (sp == 5) s *= 0.95f; else if (sp == 6) s *= 0.78f; else if (sp == 17) s *= 1.08f;   // Norway spruce / silver fir / larch grow a little taller
        s *= 0.70f + 0.50f * hgtHash(x, z, 1.f) + (hgtHash(x, z, 2.f) > 0.92f ? 0.20f : 0.f);          // v452: every tree its own height: 70-120 % of its species size, and about 1 in 12 grows into a giant (up to 140 %)
        gCo.push_back({x, z, s, U() * 6.2831853f, y, sp}); };
    int& t = P.t; int& n = P.n;

    static const double CHERRY_GAP = 9.5;       // metres between neighbouring cherry trees along the road (v278: was 5.5)
    static const double CHERRY_SETBACK = 5.2;   // metres from the kerb edge to the cherry trunks (v277: moved further from the road)
    // 0) CHERRY BLOSSOM AVENUE along the player's new road (Road::NEW_EDGE): a row of pink cherry blossom trees on both sides (the sycamore model with yellow leaves; rotation >= 50 = ginkgo flag)
    // 0) AVENUE of European aspen (17) and European larch (4) along the new road, both sides; runs of 2-3 of the same species alternate, every tree its own size
    if (!P.gk){
        const Road::Curve& cv = Road::gNet.roads[Road::NEW_EDGE]; const double len = cv.length(), off = cv.hw + CHERRY_SETBACK;
        int run[2] = {0, 0}; uint8_t cur[2] = {17, 4};   // per side: current species + how many in a row
        for (double s = 20.0; s < len - 20.0; s += CHERRY_GAP){
            const Road::V3 p = cv.getPointAt(s / len), tg = cv.getTangentAt(s / len); const double nl = std::hypot(tg.x, tg.z); if (nl == 0) continue;
            if (Tunnel::inRoadTunnel(p.x, p.z)) continue;
            const double nx = -tg.z / nl, nz = tg.x / nl;
            for (int sd = -1; sd <= 1; sd += 2){
                const int si = (sd + 1) >> 1;
                const float x = (float)(p.x + nx * off * sd) + (U() - 0.5f) * 1.2f, z = (float)(p.z + nz * off * sd) + (U() - 0.5f) * 1.2f;
                if (std::fabs(River::riverSd(x, z)) < River::RIVER_WALL + 12.0) continue;
                if (Village::blocked(x, z, 4.f) || Tunnel::blocked(x, z, 4.0) || Road::clearance(x, z) < 1.2f) continue;
                if (++run[si] > 2 + (int)(U() * 2.f)){ cur[si] = cur[si] == 17 ? 4 : 17; run[si] = 1; }
                const uint8_t spp = cur[si];
                const float sc = (spp == 17 ? 0.95f : 1.10f) * (0.80f + 0.35f * U());
                CoTree ct = {x, z, sc, U() * 6.2831853f, ground(x, z), spp};
                ct.lx = (float)(-nx * sd) * 0.4f * U(); ct.lz = (float)(-nz * sd) * 0.4f * U();   // a very slight lean towards the road
                gCo.push_back(ct);
            }
        }
        P.gk = true;
    }

    // 1) along the roads: only a few scattered groves now (was dense bands of forest) - the roadsides are open alpine meadow
    //    with grass, wildflowers and shrubs (meadow_render.h). Trees stay >= 22 m off the road edge and only grow in the thickest forest patches.
    if (P.phase == 0){
        for (; t < 400000 && n < 1300; t++){
            if ((t & 63) == 0 && over()) return false;
            const float x = (U() * 2 - 1) * 1350.f, z = (U() * 2 - 1) * 960.f;
            const float c = Road::clearance(x, z); if (c < 11.f || c > 75.f) continue;
            if (c < 22.f){                                                                                  // a lone big larch / maple now and then close to the road: an eye-catcher
                if (U() > 0.010f) continue;
                if (Village::blocked(x, z, 8.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 40.f)) continue;
                if (std::fabs(River::riverSd(x, z)) < 36.0 || Terrain::trackDist(x, z) < 14.0) continue;
                gCo.push_back({x, z, 1.25f + U() * 0.30f, U() * 6.2831853f, ground(x, z), (uint8_t)(U() < 0.5f ? 4 : 5)}); n++; continue;
            }
            const float p = (0.03f + 0.55f * sstep(0.50f, 0.68f, clump(x, z))) * (1.f - 0.5f * sstep(40.f, 75.f, c)) * 0.45f; if (U() > p) continue;   // seeds of little groves
            if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 5.f)) continue;
            if (std::fabs(River::riverSd(x, z)) < 36.0 || Terrain::trackDist(x, z) < 9.0) continue;
            const float gs = 0.75f + U() * 0.65f; const int before = (int)gCo.size(); add(x, z, ground(x, z), gs); n++;
            const uint8_t gsp = gCo.back().sp; const int extra = 2 + (int)(U() * 4.f);                       // 3-6 trees of ONE species per grove, then open meadow
            for (int e = 0; e < extra; e++){
                const float ang = U() * 6.2831853f, rr = 6.f + U() * 4.f, ex = x + std::cos(ang) * rr, ez = z + std::sin(ang) * rr;
                if (Road::clearance(ex, ez) < 22.f || Village::blocked(ex, ez, 6.f) || Tunnel::blocked(ex, ez, 8.0) || !freeCell(ex, ez, 5.f)) continue;
                if (std::fabs(River::riverSd(ex, ez)) < 36.0 || Terrain::trackDist(ex, ez) < 9.0) continue;
                gCo.push_back({ex, ez, gs * (0.7f + U() * 0.8f), U() * 6.2831853f, ground(ex, ez), gsp}); n++;
            }
            (void)before;
        }
        P.phase = 1; t = 0; n = 0;
    }
    // 2) foothills between the playable ground and the mountain ring
    if (P.phase == 1){
        for (; t < 90000 && n < 3600; t++){
            if ((t & 63) == 0 && over()) return false;
            const float a = U() * 6.2831853f, r = 960.f + U() * 360.f, x = std::cos(a) * r, z = std::sin(a) * r;
            if (clump(x, z) < 0.40f && U() > 0.25f) continue;
            if (Terrain::lakeDn(x, z) < 1.95) continue;                                                    // no trees in the lake
            if (Road::clearance(x, z) < 12.f || Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 6.f)) continue;
            if (std::fabs(River::riverSd(x, z)) < 40.0 || Terrain::trackDist(x, z) < 9.0) continue;
            add(x, z, ground(x, z), 0.9f + U() * 0.8f); n++;
        }
        P.phase = 2; t = 0; n = 0;
    }
    // 3) mountain slopes: forest up to the tree line (~230 m), thinning out; none on cliffs
    if (P.phase == 2){
        for (; t < 240000 && n < 19000; t++){
            if ((t & 63) == 0 && over()) return false;
            const float a = U() * 6.2831853f, r = (float)Terrain::MTN_R0 + 15.f + U() * (float)(Terrain::MTN_R1 - Terrain::MTN_R0 - 30.f), x = std::cos(a) * r, z = std::sin(a) * r;
            if (Terrain::seaD(x, z) > -40.0) continue;                                                                                   // v464: no forest in / at the new sea
            const float h = (float)Terrain::mtnH(x, z); if (h < 0.f) continue;
            const float tl = 1.f - sstep(150.f, 250.f, h + (vn(x*0.02f, z*0.02f) - 0.5f) * 90.f); if (U() > tl) continue;              // tree line
            const float cl = clump(x, z); if (U() > 0.35f + 0.65f * sstep(0.30f, 0.55f, cl)) continue;                                   // glades
            const float sx = (float)(Terrain::mtnH(x + 10, z) - Terrain::mtnH(x - 10, z)) / 20.f, sz = (float)(Terrain::mtnH(x, z + 10) - Terrain::mtnH(x, z - 10)) / 20.f;
            if (std::sqrt(sx*sx + sz*sz) > 1.15f) continue;                                                                               // too steep for trees
            if (Terrain::lakeDn(x, z) < 1.95) continue;
            if (NatureFx::nearFall(x, z, 9.f)) continue;                                                                                  // keep the waterfall clear
            if (!freeCell(x, z, 7.f)) continue;
            if (std::fabs(River::riverSd(x, z)) < 40.0) continue;
            add(x, z, ground(x, z), 1.2f + U() * 1.0f); n++;                                                                                  // bigger trees: still readable from 1 km
        }
        P.phase = 3; t = 0; n = 0;
    }
    // 4) PINE FOREST on the foot of the big (drivable) mountain: dense at the bottom, thinning out as the slope climbs, none on the upper meadow / summit.
    //    Mostly pine (species 1) with some spruce / fir; kept clear of the road, the summit pad, the river, the lake, the village, the tunnel and the dirt track.
    if (P.phase == 3){
        if (!Terrain::PEAK.on){ P.phase = 4; return true; }
        const float pr = (float)Terrain::PEAK.R * 1.62f;
        for (; t < 400000 && n < 4200; t++){
            if ((t & 63) == 0 && over()) return false;
            const float x = (float)Terrain::PEAK.x + (U() * 2 - 1) * pr, z = (float)Terrain::PEAK.z + (U() * 2 - 1) * pr;
            const float hp = (float)Terrain::peakH(x, z); if (hp <= 0.5f) continue;
            const float f = hp / std::max(1.f, (float)Terrain::PEAK.H);                                                   // 0 = foot .. 1 = summit
            const float dens = 1.f - sstep(0.10f, 0.52f, f + (vn(x*0.03f, z*0.03f) - 0.5f) * 0.14f);       // dense below ~10 % of the height, fading out by ~half way up
            if (U() > dens) continue;
            const float cl = clump(x, z); if (U() > 0.55f + 0.45f * sstep(0.25f, 0.50f, cl)) continue;     // a few glades, mostly solid forest
            if (Terrain::summitCleared(x, z, 10.0)) continue;
            const float c = Road::clearance(x, z); if (c < 14.f) continue;                                // stay off the tarmac and its verge
            if (Terrain::fieldClear(x, z) < 16.0) continue;                                                // the raised road mound / run-out
            const float sx = (float)(Terrain::peakH(x + 8, z) - Terrain::peakH(x - 8, z)) / 16.f, sz = (float)(Terrain::peakH(x, z + 8) - Terrain::peakH(x, z - 8)) / 16.f;
            if (std::sqrt(sx*sx + sz*sz) > 1.15f) continue;                                                // too steep
            if (Terrain::lakeDn(x, z) < 1.95) continue;
            if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 5.f)) continue;
            if (std::fabs(River::riverSd(x, z)) < 36.0 || Terrain::trackDist(x, z) < 8.0) continue;   // the hill road itself is Terrain::TRK (not in Road::clearance)
            if (NatureFx::nearFall(x, z, 9.f)) continue;
            // species by height on the mountain (f = 0 foot .. 1 summit): mixed spruce / fir / maple forest at the foot, spruce + larch in the middle, larch + pine near the top
            static const float WM[3][7] = { {0.04f,0.08f,0.32f,0.34f,0.06f,0.16f,0.00f}, {0.06f,0.12f,0.30f,0.26f,0.22f,0.04f,0.00f}, {0.06f,0.30f,0.14f,0.00f,0.46f,0.04f,0.00f} };
            const int mb = f < 0.25f ? 0 : (f < 0.50f ? 1 : 2);
            const float q = U(); float ac = 0.f; uint8_t sp = 2;
            for (int k = 0; k < 7; k++){ ac += WM[mb][k]; if (q < ac){ sp = (uint8_t)k; break; } }         // 62 % pine, 16 % spruce, 12 % Norway spruce, 10 % silver fir
            float sc = (0.95f + U() * 0.85f) * (1.f - 0.25f * sstep(0.15f, 0.50f, f)); if (sp == 2) sc *= 1.12f; else if (sp == 3) sc *= 1.15f;   // smaller trees higher up
            sc *= 0.80f + 0.40f * hgtHash(x, z, 3.f) + (hgtHash(x, z, 4.f) > 0.93f ? 0.15f : 0.f);       // v452: extra individual height spread on the mountain forest
            gCo.push_back({x, z, sc, U() * 6.2831853f, ground(x, z), sp}); n++;
        }
        P.phase = 4; t = 0; n = 0;
    }
    // 5) ROADSIDE TREES where a real road would have them (placed in two passes, spaced so they read as planted / natural rather than a wall):
    //    a) village roads: broad-leaved avenue trees (sycamore maple, larch) 8-12 m from the tarmac edge in stretches, never closer than 22 m to the next one
    //    b) hill road: a forest edge of pine / spruce / fir 9-15 m from the edge on both sides, thinning out higher up; clear of the guardrail, verge, summit and car park
    if (P.phase == 4){
        for (; t < 700000 && n < 2600; t++){
            if ((t & 63) == 0 && over()) return false;
            if (t < 300000){                                                                                // a) avenue / roadside trees along the village roads
                if (n >= 560) { t = 299999; continue; }
                const float x = (U() * 2 - 1) * 1350.f, z = (U() * 2 - 1) * 960.f;
                const float c = Road::clearance(x, z); if (c < 8.f || c > 12.f) continue;
                if (clump(x * 0.6f + 31.f, z * 0.6f - 17.f) < 0.42f) continue;                              // stretches with trees, stretches without
                if (Village::blocked(x, z, 7.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 22.f)) continue;
                if (std::fabs(River::riverSd(x, z)) < 40.0 || Terrain::trackDist(x, z) < 14.0 || NatureFx::nearFall(x, z, 9.f)) continue;
                if (Terrain::PEAK.on && Terrain::summitCleared(x, z, 10.0)) continue;
                const float q = U(); const uint8_t sp = q < 0.50f ? 5 : (q < 0.82f ? 4 : 2); // Rowan removed; sycamore maple, larch, Norway spruce
                gCo.push_back({x, z, (sp == 2 ? 0.95f : 1.05f) + U() * 0.35f, U() * 6.2831853f, ground(x, z), sp}); n++;
            } else {                                                                                        // b) forest edge along the hill road
                if (!Terrain::PEAK.on || !Terrain::TRK.on) break;
                const float pr = (float)Terrain::PEAK.R * 1.62f;
                const float x = (float)Terrain::PEAK.x + (U() * 2 - 1) * pr, z = (float)Terrain::PEAK.z + (U() * 2 - 1) * pr;
                const double td = Terrain::trackDist(x, z), hwT = Terrain::TRK_W * 0.5; if (td < hwT + 5.0 || td > hwT + 40.0) continue;
                const float hp = (float)Terrain::peakH(x, z); if (hp <= 0.5f) continue;
                const float f = hp / std::max(1.f, (float)Terrain::PEAK.H); if (U() > 1.f - sstep(0.30f, 0.62f, f)) continue;   // thins out towards the summit (none on the upper meadow)
                if (clump(x * 0.8f + 5.f, z * 0.8f + 9.f) < 0.30f) continue;
                if (Terrain::summitCleared(x, z, 12.0) || Terrain::fieldClear(x, z) < 16.0) continue;
                if (Road::clearance(x, z) < 14.f || Terrain::lakeDn(x, z) < 1.95) continue;
                const float sx = (float)(Terrain::peakH(x + 8, z) - Terrain::peakH(x - 8, z)) / 16.f, sz = (float)(Terrain::peakH(x, z + 8) - Terrain::peakH(x, z - 8)) / 16.f;
                if (std::sqrt(sx*sx + sz*sz) > 1.15f) continue;
                if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || !freeCell(x, z, 7.f)) continue;
                if (std::fabs(River::riverSd(x, z)) < 36.0 || NatureFx::nearFall(x, z, 9.f)) continue;
                const float q = U(); const uint8_t sp = q < 0.55f ? 1 : (q < 0.72f ? 0 : (q < 0.88f ? 2 : 3));
                const float sc = (0.90f + U() * 0.70f) * (1.f - 0.25f * sstep(0.15f, 0.50f, f));
                gCo.push_back({x, z, sc * (0.80f + 0.40f * hgtHash(x, z, 6.f)), U() * 6.2831853f, ground(x, z), sp}); n++;   // v452: individual heights
            }
        }
        P.phase = 5;
    }
    if (P.phase == 5){   // v401: a few LONE BIG TREES standing alone in the open meadows (big sycamore maple, scale ~2), visible from the road
        int made = 0;
        for (int tr = 0; tr < 8000 && made < 5; tr++){
            const float x = (U() * 2 - 1) * 1000.f, z = (U() * 2 - 1) * 700.f;
            const float c = Road::clearance(x, z); if (c < 28.f || c > 75.f) continue;                    // near enough to be seen from the road, never on it
            if (clump(x * 0.6f + 31.f, z * 0.6f - 17.f) > 0.50f) continue;                              // only in open glades (few other trees)
            if (Village::blocked(x, z, 14.f) || Tunnel::blocked(x, z, 14.0) || NatureFx::nearFall(x, z, 20.f)) continue;
            if (std::fabs(River::riverSd(x, z)) < 60.0 || Terrain::trackDist(x, z) < 25.0 || Terrain::lakeDn(x, z) < 1.95) continue;
            if (Terrain::PEAK.on && Terrain::peakH(x, z) > 0.5) continue;                                // not on the big mountain
            const float gy = ground(x, z);
            const float sx = (ground(x + 8, z) - ground(x - 8, z)) / 16.f, sz = (ground(x, z + 8) - ground(x, z - 8)) / 16.f;
            if (std::sqrt(sx*sx + sz*sz) > 0.25f) continue;                                              // gentle ground only
            bool lone = true; for (const CoTree& o : gCo){ const float dx = o.x - x, dz = o.z - z; if (dx*dx + dz*dz < 45.f*45.f){ lone = false; break; } }
            if (!lone) continue;
            gCo.push_back({x, z, 1.9f + U() * 0.35f, U() * 6.2831853f, gy, 5}); made++;
        }
        gCo.erase(std::remove_if(gCo.begin(), gCo.end(), [](const CoTree& t){ return noTreeZone(t.x, t.z); }), gCo.end());   // v435
        // v443: a few PINES beside the hill road, now and then (one every ~25-75 m on either side, 5-12 m from the road edge; the mountain around it stays open)
        if (Terrain::TRK.on && Terrain::PEAK.on){
            const Terrain::Track& T = Terrain::TRK; const double hwT = Terrain::TRK_W * 0.5; double acc = 10.0 + U() * 25.0, sAcc = 0.0;
            for (int i = 0; i + 1 < T.n; i++){
                sAcc += T.L[i]; if (sAcc < acc) continue; acc = sAcc + 25.0 + U() * 50.0;
                if (T.clr[i] < 16.f) continue;                                                           // not near the tarmac junction
                double tx = (double)T.pts[i*2+2] - T.pts[i*2], tz = (double)T.pts[i*2+3] - T.pts[i*2+1]; const double tl = std::hypot(tx, tz); if (tl < 1e-6) continue; tx /= tl; tz /= tl;
                const int cnt = U() < 0.22f ? 2 : 1;                                                      // sometimes a pair
                const double side = U() < 0.5f ? -1.0 : 1.0;
                for (int k = 0; k < cnt; k++){
                    const double off = hwT + 5.0 + U() * 7.0, al = k * (3.0 + U() * 4.0);
                    const float x = (float)(T.pts[i*2] + tx * al - tz * side * off), z = (float)(T.pts[i*2+1] + tz * al + tx * side * off);
                    if (Terrain::trackDist(x, z) < hwT + 4.5) continue;                                   // never nearer to another leg of the zig-zag
                    if (Terrain::summitCleared(x, z, 12.0) || Road::clearance(x, z) < 14.f || Terrain::lakeDn(x, z) < 1.95) continue;
                    if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || NatureFx::nearFall(x, z, 9.f) || !freeCell(x, z, 9.f)) continue;
                    if (std::fabs(River::riverSd(x, z)) < 36.0) continue;
                    if (std::sqrt(std::pow(ground(x + 4, z) - ground(x - 4, z), 2.f) + std::pow(ground(x, z + 4) - ground(x, z - 4), 2.f)) / 8.f > 1.2f) continue;
                    const float hv = 0.82f + 0.36f * hgtHash(x, z, 5.f);   // v452: roadside trees differ in height too
                    if (U() < 0.45f) gCo.push_back({x, z, 1.15f * (0.95f + U() * 0.50f) * hv, U() * 6.2831853f, ground(x, z), 3});   // v451: silver fir, the tallest tree, also beside the hill road
                    else gCo.push_back({x, z, (1.0f + U() * 0.65f) * hv, U() * 6.2831853f, ground(x, z), 1});          // species 1 = pine
                }
            }
        }
        // v453: small roadside shrubs + field-edge hedgerows. Cheap: small instances of the existing tree models (no new mesh / draw call), own RNG so nothing else moves.
        {
            uint32_t rs = 0x9E3779B9u; auto R = [&]() -> float { rs = rs * 1664525u + 1013904223u; return (float)(rs >> 8) * (1.0f / 16777216.0f); };
            if (Terrain::TRK.on && Terrain::PEAK.on){   // hill road verge: juniper-like low conifers (species 0) and dwarf pines (species 1), 2-6 m behind the rail
                const Terrain::Track& T = Terrain::TRK; const double hwT = Terrain::TRK_W * 0.5; double acc = 4.0 + R() * 8.0, sAcc = 0.0; int made = 0;
                for (int i = 0; i + 1 < T.n && made < 220; i++){
                    sAcc += T.L[i]; if (sAcc < acc) continue; acc = sAcc + 7.0 + R() * 16.0;
                    if (T.clr[i] < 16.f) continue;
                    double tx = (double)T.pts[i*2+2] - T.pts[i*2], tz = (double)T.pts[i*2+3] - T.pts[i*2+1]; const double tl = std::hypot(tx, tz); if (tl < 1e-6) continue; tx /= tl; tz /= tl;
                    const int cnt = 1 + (int)(R() * 3.f); const double side = R() < 0.5f ? -1.0 : 1.0;
                    for (int k = 0; k < cnt; k++){
                        const double off = hwT + 2.4 + R() * 3.6, al = k * (1.2 + R() * 1.8);
                        const float x = (float)(T.pts[i*2] + tx * al - tz * side * off), z = (float)(T.pts[i*2+1] + tz * al + tx * side * off);
                        if (Terrain::trackDist(x, z) < hwT + 2.2) continue;
                        if (Terrain::summitCleared(x, z, 12.0) || Road::clearance(x, z) < 14.f || Terrain::lakeDn(x, z) < 1.95) continue;
                        if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || NatureFx::nearFall(x, z, 9.f) || !freeCell(x, z, 1.4f)) continue;
                        if (std::fabs(River::riverSd(x, z)) < 36.0) continue;
                        if (std::sqrt(std::pow(ground(x + 4, z) - ground(x - 4, z), 2.f) + std::pow(ground(x, z + 4) - ground(x, z - 4), 2.f)) / 8.f > 1.2f) continue;
                        const bool dwarf = R() < 0.40f; (void)dwarf;   // dwarf pines removed: only the juniper-like conifer stays
                        { const float sc = 0.30f + R() * 0.22f; const float yr = R(); gCo.push_back({x, z, sc, yr * 6.2831853f, ground(x, z), (uint8_t)0}); gCo.back().bk = 1; } made++;   // young breakable conifers beside the hill road
                    }
                }
            }
            int rows = 0;   // hedgerows: 7-12 small broadleaf shrubs in a line beside the valley roads, 5-6.5 m from the edge, in stretches (not everywhere)
            for (int tr = 0; tr < 60000 && rows < 40; tr++){
                const float x0 = (R() * 2 - 1) * 1350.f, z0 = (R() * 2 - 1) * 960.f;
                const float c0 = Road::clearance(x0, z0); if (c0 < 5.f || c0 > 6.5f) continue;
                if (clump(x0 * 0.45f + 7.f, z0 * 0.45f - 3.f) < 0.55f) continue;
                if (Village::blocked(x0, z0, 8.f) || Tunnel::blocked(x0, z0, 8.0) || std::fabs(River::riverSd(x0, z0)) < 40.0 || Terrain::trackDist(x0, z0) < 14.0 || NatureFx::nearFall(x0, z0, 9.f)) continue;
                if (Terrain::PEAK.on && Terrain::summitCleared(x0, z0, 10.0)) continue;
                const float e = 2.f, gx = Road::clearance(x0 + e, z0) - Road::clearance(x0 - e, z0), gz = Road::clearance(x0, z0 + e) - Road::clearance(x0, z0 - e), gl = std::hypot(gx, gz); if (gl < 0.3f) continue;
                const float tx = -gz / gl, tz = gx / gl; const int len = 7 + (int)(R() * 6.f); int placed = 0;
                for (int k = 0; k < len; k++){
                    const float x = x0 + tx * k * 1.7f, z = z0 + tz * k * 1.7f, c = Road::clearance(x, z); if (c < 4.2f || c > 7.5f) break;
                    if (Village::blocked(x, z, 6.f) || Tunnel::blocked(x, z, 8.0) || std::fabs(River::riverSd(x, z)) < 36.0 || NatureFx::nearFall(x, z, 9.f)) break;
                    if (!freeCell(x, z, 1.3f)) continue;
                    { const float sc = 0.32f + R() * 0.26f, pk = R(), yr = R(); const uint8_t spp = pk < 0.75f ? 17 : (pk < 0.85f ? 5 : (uint8_t)(7 + (int)(R() * 10.f))); gCo.push_back({x, z, sc, yr * 6.2831853f, ground(x, z), spp}); gCo.back().bk = 1; } placed++;   // young breakable trees (aspen / maple / cherry) in rows beside the valley roads
                }
                if (placed >= 4) rows++;
            }
        }
        // v124 EVERY TREE ITS OWN SIZE: once all trees are planted, each one is scaled by its own random factor (TREE_SIZE_MIN .. TREE_SIZE_MAX, a fixed hash of its position, so no two
        // neighbours are alike and the forest looks the same on every start). The scale is part of the tree itself, so the trunk collision, the far 2D picture and the shadow follow it.
        // TREE_SIZE_MIN = TREE_SIZE_MAX = 1 gives the old sizes back.
        for (CoTree& t : gCo) t.s *= TREE_SIZE_MIN + (TREE_SIZE_MAX - TREE_SIZE_MIN) * hgtHash(t.x, t.z, 9.f);
        P.phase = 6;
    }
    return true;
}

// =====================================================================================================================
// Trunk collision + sway + falling needles
//  * every pine / spruce trunk is solid (3 circles along the car vs a circle for the trunk, found through a 16 m grid)
//  * a hit makes that tree swing (damped oscillation, the crown moves most) and shakes needles loose, which flutter down to the ground
// =====================================================================================================================
static std::unordered_map<long long, std::vector<int>> gCoGrid; static const float CO_CELL = 16.f;
static inline long long coCell(long cx, long cz){ return ((long long)(cx + 100000) << 32) ^ (long long)(cz + 100000); }
struct CoChunk { std::vector<int> idx; float x0, x1, z0, z1, y0, y1; };
static std::vector<CoChunk> gChunks; static bool gChunkBuilt = false;
static void coBuildGrid(){
    gCo.erase(std::remove_if(gCo.begin(), gCo.end(), [](const CoTree& t){ return Terrain::lakeDn(t.x, t.z) < 0.97 || Pond::waterAt(t.x, t.z) > 0; }), gCo.end());   // v480: no trees standing in the lake / ponds
    gCoGrid.clear(); for (size_t k = 0; k < gCo.size(); k++) gCoGrid[coCell((long)std::floor(gCo[k].x / CO_CELL), (long)std::floor(gCo[k].z / CO_CELL))].push_back((int)k); }

struct Sway { int idx = -1; float t = 0, A = 0, dx = 0, dz = 0; };
static Sway gSw[16]; static std::vector<uint8_t> gSwSlot; static int gSwN = 0; static float gSwOff[16][2];
static inline void pushInst(std::vector<float>& v, const CoTree& t, bool withSway){
    v.push_back(t.x); v.push_back(t.z); v.push_back(t.s); v.push_back(t.r); v.push_back(t.y);
    if (!withSway) return;
    float sx = t.lx, sz = t.lz;
    if (gSwN){ const size_t k = (size_t)(&t - gCo.data()); if (k < gSwSlot.size() && gSwSlot[k]){ sx += gSwOff[gSwSlot[k] - 1][0]; sz += gSwOff[gSwSlot[k] - 1][1]; } }
    v.push_back(sx); v.push_back(sz);
}
static void swayOffsets(){                       // crown displacement now (metres): damped swing along the push direction
    for (int i = 0; i < 16; i++){ const Sway& w = gSw[i]; if (w.idx < 0) continue;
        const float a = w.A * std::exp(-0.9f * w.t) * std::sin(3.4f * w.t) + 0.12f * w.A * std::exp(-1.6f * w.t) * std::sin(8.5f * w.t);
        gSwOff[i][0] = w.dx * a; gSwOff[i][1] = w.dz * a; }
}

// ---- falling needles / leaves: a small pool of point sprites ----
struct Leaf { float x, y, z, vx, vy, vz, age, life, size, ph, spin; uint8_t kind; bool landed; };
static const int LEAF_MAX = 700; static Leaf gLeaf[LEAF_MAX]; static int gLeafHead = 0, gLeafAlive = 0;
static GLuint gLfProg = 0, gLfVAO = 0, gLfVBO = 0; static GLint uLf_VP = -1, uLf_Scale = -1;
static uint32_t gLfRng = 0x9e3779b9u;
static inline float frnd(){ gLfRng ^= gLfRng << 13; gLfRng ^= gLfRng >> 17; gLfRng ^= gLfRng << 5; return (gLfRng >> 8) / 16777216.f; }
static const char* LF_VS =
    "#version 300 es\n"
    "layout(location=0) in vec4 pa; layout(location=1) in vec4 pc; uniform mat4 uVP; uniform float uScale; out vec3 vcol; out float vrot;\n"
    "void main(){ gl_Position = uVP * vec4(pa.xyz, 1.0); float d = max(gl_Position.w, 0.5);\n"
    " gl_PointSize = (pa.w > 0.001) ? clamp(pa.w * uScale / d, 1.5, 26.0) : 0.0; vcol = pc.rgb; vrot = pc.a; }";
static const char* LF_FS =
    "#version 300 es\nprecision mediump float;\n"
    "in vec3 vcol; in float vrot; out vec4 o;\n"
    "void main(){ vec2 c = gl_PointCoord * 2.0 - 1.0; float cs = cos(vrot), sn = sin(vrot); vec2 r = vec2(cs*c.x - sn*c.y, sn*c.x + cs*c.y);\n"
    " float pet = step(0.7, vcol.r);\n"                                                                  // pink colours = cherry petal, green / brown = needle tuft
    " float tum = 0.40 + 0.60 * abs(cos(vrot * 2.3));\n"                                              // a tumbling petal is seen edge-on now and then
    " float e = (r.x*r.x) / 0.30 + r.y*r.y * 3.2;\n"
    " if (pet > 0.5){ vec2 q = vec2(r.x, r.y / tum); q.y += 0.10 * q.x * q.x; e = q.x*q.x * 1.15 + q.y*q.y * 1.35 * (q.y > 0.0 ? 1.0 : 1.6); if (q.y > 0.55 && abs(q.x) < 0.20 * (q.y - 0.55) * 3.0) discard; }\n"   // heart-shaped petal, notch at the tip
    " if (e > 1.0) discard;\n"                                                                          // a thin leaf / needle tuft
    " vec3 cc = vcol * (0.72 + 0.38 * (r.x * 0.5 + 0.5));\n"
    " if (pet > 0.5) cc = mix(vcol, vec3(0.93, 0.46, 0.62), smoothstep(-0.2, 0.9, -r.y) * 0.40) * (0.86 + 0.20 * tum);\n"   // deeper pink at the base
    " o = vec4(cc, 1.0); }";
static void leafInit(){
    gLfProg = makeProg(LF_VS, LF_FS); uLf_VP = glGetUniformLocation(gLfProg, "uVP"); uLf_Scale = glGetUniformLocation(gLfProg, "uScale");
    glGenVertexArrays(1, &gLfVAO); glBindVertexArray(gLfVAO); glGenBuffers(1, &gLfVBO); glBindBuffer(GL_ARRAY_BUFFER, gLfVBO);
    glBufferData(GL_ARRAY_BUFFER, LEAF_MAX * 8 * 4, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glBindVertexArray(0);
    for (Leaf& l : gLeaf) l.life = 0;
    gSwSlot.assign(gCo.size(), 0); for (Sway& w : gSw) w.idx = -1; gSwN = 0;
}
static void spawnLeaves(const CoTree& t, float vx, float vz, int n){
    const float s = t.s, crownR = coCrown(t.sp) * s;
    const bool cherry = t.sp >= 7 && t.sp <= 16;      // cherry tree: pink petals shaken out of the wide, flat-topped crown (not green needles)
    for (int i = 0; i < n; i++){
        Leaf& l = gLeaf[gLeafHead]; gLeafHead = (gLeafHead + 1) % LEAF_MAX;
        float h = (2.0f + frnd() * 11.5f) * s, rho = crownR * (1.f - h / (16.f * s)) * (0.2f + 0.9f * frnd()); const float th = frnd() * 6.2831853f;
        if (cherry){ h = (5.5f + frnd() * 5.0f) * s; rho = crownR * (0.15f + 0.85f * std::sqrt(frnd())); }   // petals come from the blossom canopy 5.5..10.5 m up, spread over the whole crown width
        l.x = t.x + std::cos(th) * rho; l.z = t.z + std::sin(th) * rho; l.y = t.y + h;
        l.vx = (frnd() - 0.5f) * 1.2f + vx * 0.10f; l.vz = (frnd() - 0.5f) * 1.2f + vz * 0.10f; l.vy = (frnd() - 0.3f) * 1.0f;
        l.age = 0; l.life = 4.0f + frnd() * 3.5f; l.size = 0.11f + frnd() * 0.10f; l.ph = frnd() * 6.2831853f; l.spin = (frnd() - 0.5f) * 8.f; l.landed = false;
        const float k = frnd(); l.kind = k < 0.45f ? 0 : (k < 0.80f ? 1 : 2);
        if (cherry){ l.kind = k < 0.40f ? 3 : (k < 0.75f ? 4 : 5); l.size = 0.13f + frnd() * 0.10f; l.life = 7.0f + frnd() * 6.0f; l.vy = frnd() * 0.6f; l.spin = (frnd() - 0.5f) * 6.f; }
    }
}
static void hitTree(int k, float nx, float nz, float vx, float vz, float vn){
    const CoTree& t = gCo[k]; if (gSwSlot.size() != gCo.size()) return;
    int slot = gSwSlot[k] ? gSwSlot[k] - 1 : -1;
    if (slot >= 0 && gSw[slot].t < 0.35f) return;                         // still shaking from the last hit: no new burst every frame
    float dl = std::sqrt(vx*vx + vz*vz); float dx = dl > 0.05f ? vx / dl : -nx, dz = dl > 0.05f ? vz / dl : -nz;
    const float A = std::min(1.8f, 0.25f + vn * 0.09f) / (0.6f + 0.4f * t.s);
    if (slot < 0){ int best = 0; slot = -1; for (int i = 0; i < 16; i++){ if (gSw[i].idx < 0){ slot = i; break; } if (gSw[i].t > gSw[best].t) best = i; }
        if (slot < 0){ slot = best; gSwSlot[gSw[slot].idx] = 0; gSwN--; } gSw[slot].idx = k; gSwSlot[k] = (uint8_t)(slot + 1); gSwN++; gSwOff[slot][0] = gSwOff[slot][1] = 0; }
    Sway& w = gSw[slot]; w.t = 0; w.A = A; w.dx = dx; w.dz = dz;
    spawnLeaves(t, vx, vz, (int)std::min((t.sp >= 7 && t.sp <= 16) ? 110.f : 70.f, ((t.sp >= 7 && t.sp <= 16) ? 20.f : 8.f) + vn * ((t.sp >= 7 && t.sp <= 16) ? 5.0f : 2.4f)));   // a hit cherry tree rains petals
}

// young trees snap: the trunk tips over in the direction of travel (animated in drawConifers), leaves / petals burst out, then the tree is gone
static std::vector<int> gFalling;
static void breakTree(int k, float vx, float vz, float vn){
    CoTree& t = gCo[k]; if (t.fallT >= 0.f) return;
    t.fallT = 0.f; const float dl = std::sqrt(vx*vx + vz*vz); t.fdx = dl > 0.05f ? vx / dl : 0.f; t.fdz = dl > 0.05f ? vz / dl : 1.f;
    gFalling.push_back(k); spawnLeaves(t, vx, vz, 40 + (int)std::min(40.f, vn * 3.f));
}
// the trunks are solid
static void collide(CarState& S){
    if (!gCoReady || !gCoDone) return;
    const double sH = std::sin(S.heading), cH = std::cos(S.heading), R = 1.05; static const double OFS[3] = {-1.5, 0.0, 1.5};
    for (double o : OFS){
        const double px = S.x + sH * o, pz = S.z + cH * o; const long cx = (long)std::floor(px / CO_CELL), cz = (long)std::floor(pz / CO_CELL);
        for (long i = cx - 1; i <= cx + 1; i++) for (long j = cz - 1; j <= cz + 1; j++){
            auto it = gCoGrid.find(coCell(i, j)); if (it == gCoGrid.end()) continue;
            for (int k : it->second){
                const CoTree& t = gCo[k]; if (t.fallT >= 0.f) continue;   // already snapped: nothing to hit
                const double qx = S.x + sH * o - t.x, qz = S.z + cH * o - t.z, r = R + 0.43 * t.s, d2 = qx*qx + qz*qz;
                if (d2 >= r * r) continue;
                const double d = std::sqrt(d2); const double nx = d > 1e-4 ? qx / d : -sH, nz = d > 1e-4 ? qz / d : -cH, pen = r - d;
                const double vx = S.speed * sH + S.vy * cH, vz = S.speed * cH - S.vy * sH, vn = -(vx * nx + vz * nz);
                if (t.bk && vn > 3.0){ breakTree(k, (float)vx, (float)vz, (float)vn); S.speed *= 0.95; continue; }   // young tree: snaps, the car only loses a little speed
                S.x += nx * pen; S.z += nz * pen;
                if (vn > 0){ Fence::bounceOff(S, nx, nz, 0.12, 0.35); if (vn > 1.2) hitTree(k, (float)nx, (float)nz, (float)vx, (float)vz, (float)vn); }
            }
        }
    }
}

// camera line of sight: walking from a (the look-at point) towards b (the eye), the distance to the first pine / spruce (trunk or cone-shaped crown)
// that stands in the way, or -1 when the view is clear.  The first 2.5 m are skipped (trees right next to the car are not "in front of" it).
static float camBlock(const float* a, const float* b){
    if (!gCoReady || !gCoDone) return -1.f;
    const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2], L = std::sqrt(dx*dx + dy*dy + dz*dz); if (L < 1e-3f) return -1.f;
    for (float s = 2.5f; s <= L; s += 0.6f){
        const float k = s / L, x = a[0] + dx * k, y = a[1] + dy * k, z = a[2] + dz * k;
        const long cx = (long)std::floor(x / CO_CELL), cz = (long)std::floor(z / CO_CELL);
        for (long i = cx - 1; i <= cx + 1; i++) for (long j = cz - 1; j <= cz + 1; j++){
            auto it = gCoGrid.find(coCell(i, j)); if (it == gCoGrid.end()) continue;
            for (int q : it->second){
                const CoTree& t = gCo[q]; if (t.fallT >= 0.f) continue; const float h = y - t.y; if (h < 0.f || h > 15.5f * t.s) continue;
                const float ex = x - t.x, ez = z - t.z, d2 = ex*ex + ez*ez;
                const float crownR = coCrown(t.sp) * t.s * 0.85f;
                float r = 0.45f * t.s;                                                      // trunk
                if (t.sp >= 5 && t.sp <= 6){ const bool rw = t.sp == 6; const float u = (h / t.s - (rw ? 9.0f : 10.2f)) / (rw ? 4.4f : 5.4f); if (std::fabs(u) < 1.f) r = std::max(r, (rw ? 4.0f : 6.2f) * t.s * std::sqrt(1.f - u*u)); }   // maple / rowan: ROUND crown
                else if (h > 2.0f * t.s) r = std::max(r, crownR * (1.f - h / (16.f * t.s)));     // cone-shaped crown
                if (d2 < r * r) return s;
            }
        }
    }
    return -1.f;
}
// ---- v498: BIRDS: a few small flocks circling in the sky near the player. One point-sprite draw call, 16 birds, no models, no textures. ----
//  dark raptors / crows soar high over the land (mostly gliding), pale gulls flap lower over the lake and the sea. A flock that ends up far behind the car is re-placed ahead of it.
struct Flock { float cx, cz, h, R, w, ph; int kind; };
static const int FLOCKS = 4, BPF = 4, BIRD_N = FLOCKS * BPF;
static Flock gFlock[FLOCKS]; static float gBirdT = 0.f; static bool gBirdReady = false;
static GLuint gBdProg = 0, gBdVAO = 0, gBdVBO = 0; static GLint uBd_VP = -1, uBd_Scale = -1;
static const char* BD_VS =
    "#version 300 es\n"
    "layout(location=0) in vec4 pa; layout(location=1) in vec4 pc; uniform mat4 uVP; uniform float uScale; out vec3 vcol; out float vflap;\n"
    "void main(){ gl_Position = uVP * vec4(pa.xyz, 1.0); float d = max(gl_Position.w, 0.5); float ps = pa.w * uScale / d;\n"
    " gl_PointSize = (ps < 3.5) ? 0.0 : min(ps, 42.0); vcol = pc.rgb; vflap = pc.a; }";
static const char* BD_FS =
    "#version 300 es\nprecision mediump float;\n"
    "in vec3 vcol; in float vflap; out vec4 o;\n"
    "void main(){ vec2 c = gl_PointCoord * 2.0 - 1.0; c.y = -c.y; float ax = abs(c.x);\n"
    " float yc = vflap * 0.42 * ax - 0.30 * ax * ax - 0.05;\n"                                   // wing line: a flap lifts the tips, the wing bends like a gull's
    " float th = 0.15 * (1.0 - ax) + 0.04;\n"                                                      // thick at the body, thin at the tip
    " float w = 1.0 - smoothstep(th * 0.6, th, abs(c.y - yc)); w *= 1.0 - smoothstep(0.86, 1.0, ax);\n"
    " float e = (c.x * c.x) / 0.012 + ((c.y + 0.02) * (c.y + 0.02)) / 0.04; float body = 1.0 - smoothstep(0.7, 1.0, e);\n"
    " float a = max(w, body); if (a < 0.05) discard; o = vec4(vcol, a); }";
static void birdInit(){
    gBdProg = makeProg(BD_VS, BD_FS); uBd_VP = glGetUniformLocation(gBdProg, "uVP"); uBd_Scale = glGetUniformLocation(gBdProg, "uScale");
    glGenVertexArrays(1, &gBdVAO); glBindVertexArray(gBdVAO); glGenBuffers(1, &gBdVBO); glBindBuffer(GL_ARRAY_BUFFER, gBdVBO);
    glBufferData(GL_ARRAY_BUFFER, BIRD_N * 8 * 4, nullptr, GL_STREAM_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, 32, (void*)16);
    glBindVertexArray(0);
}
static void birdPlace(Flock& f, const CarState* C){
    const float a = frnd() * 6.2831853f, r = 220.f + frnd() * 260.f, bx = C ? (float)C->x : 0.f, bz = C ? (float)C->z : 0.f;
    f.cx = bx + std::cos(a) * r; f.cz = bz + std::sin(a) * r;
    const float g = std::max(0.f, (float)Terrain::meshH(f.cx, f.cz));
    const bool water = Terrain::seaD(f.cx, f.cz) > -250.0 || Terrain::lakeDn(f.cx, f.cz) < 3.0;
    f.kind = water ? 1 : 0;
    f.h = g + (water ? 22.f + frnd() * 25.f : 45.f + frnd() * 60.f);
    f.R = 55.f + frnd() * 90.f; f.w = (7.f + frnd() * 5.f) / f.R * (frnd() < 0.5f ? -1.f : 1.f); f.ph = frnd() * 6.2831853f;
}
static void birdsUpdate(float d, const CarState* C){
    if (!gBdProg || !C) return; gBirdT += d;
    if (!gBirdReady){ for (Flock& f : gFlock) birdPlace(f, C); gBirdReady = true; }
    for (Flock& f : gFlock){ f.ph += f.w * d; const float dx = f.cx - (float)C->x, dz = f.cz - (float)C->z; if (dx*dx + dz*dz > 700.f * 700.f) birdPlace(f, C); }
}
static void drawBirds(const float* VP, float pixelScale){
    if (!gBdProg || !gBirdReady) return;
    static float buf[BIRD_N * 8]; int n = 0;
    for (const Flock& f : gFlock) for (int i = 0; i < BPF; i++){
        float* o = buf + n * 8;
        const float th = f.ph + i * 0.55f + 0.25f * std::sin(i * 2.1f), rr = f.R * (1.f + 0.06f * std::sin(i * 3.7f + gBirdT * 0.2f));
        o[0] = f.cx + std::cos(th) * rr; o[2] = f.cz + std::sin(th) * rr; o[1] = f.h + 3.f * std::sin(i * 1.9f + gBirdT * 0.35f) + 1.5f * i;
        const float s = 0.5f + 0.5f * std::sin(gBirdT * 0.4f + i * 2.0f + f.ph), glide = s * s * (3.f - 2.f * s);          // flap in bursts, glide in between
        const float flap = f.kind ? (0.15f + 0.85f * (1.f - glide) * std::sin(gBirdT * 7.f + i * 1.3f)) : (0.10f + 0.55f * (1.f - glide) * std::sin(gBirdT * 4.5f + i * 1.3f));
        o[3] = f.kind ? 1.5f : 2.2f;                                                                                          // wing span in metres
        if (f.kind){ o[4] = 0.92f; o[5] = 0.92f; o[6] = 0.90f; } else { o[4] = 0.08f; o[5] = 0.07f; o[6] = 0.07f; }
        o[7] = flap; n++;
    }
    glUseProgram(gBdProg); glUniformMatrix4fv(uBd_VP, 1, GL_FALSE, VP); glUniform1f(uBd_Scale, pixelScale);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDisable(GL_CULL_FACE);
    glBindVertexArray(gBdVAO); glBindBuffer(GL_ARRAY_BUFFER, gBdVBO); glBufferData(GL_ARRAY_BUFFER, n * 32, buf, GL_STREAM_DRAW);
    glDrawArrays(GL_POINTS, 0, n); glBindVertexArray(0);
    glDisable(GL_BLEND); glDepthMask(GL_TRUE);
}

static void updateFx(double dt, const CarState* C = nullptr){
    const float d = (float)dt;
    birdsUpdate(d, C);
    // drive-by: a fast car shakes the blossom of the cherry trees it passes (even without touching them), a few petals per second
    if (C && std::fabs(C->speed) > 6.0 && gCoReady && gCoDone){
        const float spd = (float)std::fabs(C->speed), vx = (float)(C->speed * std::sin(C->heading)), vz = (float)(C->speed * std::cos(C->heading));
        const long cx = (long)std::floor(C->x / CO_CELL), cz = (long)std::floor(C->z / CO_CELL);
        for (long i = cx - 1; i <= cx + 1; i++) for (long j = cz - 1; j <= cz + 1; j++){
            auto it = gCoGrid.find(coCell(i, j)); if (it == gCoGrid.end()) continue;
            for (int k : it->second){ const CoTree& t = gCo[k]; if (t.sp < 7) continue;
                const float ex = (float)C->x - t.x, ez = (float)C->z - t.z, d2 = ex*ex + ez*ez; if (d2 > 64.f) continue;     // within 8 m of the trunk
                if (frnd() < d * (0.8f + 0.12f * spd) * (1.f - d2 / 64.f)) spawnLeaves(t, vx, vz, 1 + (frnd() < 0.35f ? 1 : 0)); }
        }
    }
    for (int i = 0; i < 16; i++){ Sway& w = gSw[i]; if (w.idx < 0) continue; w.t += d;
        if (w.A * std::exp(-0.9f * w.t) < 0.012f){ if (w.idx < (int)gSwSlot.size()) gSwSlot[w.idx] = 0; w.idx = -1; gSwN--; } }
    gLeafAlive = 0;
    for (Leaf& l : gLeaf){
        if (l.life <= 0) continue; l.age += d; if (l.age >= l.life){ l.life = 0; continue; } gLeafAlive++;
        // slipstream of the car: air pushed aside + lifted; petals / leaves lying within ~2.5 m of a moving car are blown up again
        float wx = 0.f, wz = 0.f, wy = 0.f;
        if (C && std::fabs(C->speed) > 2.0){
            const float ex = l.x - (float)C->x, ez = l.z - (float)C->z, r2 = ex*ex + ez*ez;
            if (r2 < 36.f){ const float sp = (float)std::fabs(C->speed), w = std::exp(-r2 / 9.f) * std::min(1.f, sp / 18.f), r = std::sqrt(r2) + 0.05f;
                wx = ex / r * 3.2f * w + (float)(C->speed * std::sin(C->heading)) * 0.10f * w; wz = ez / r * 3.2f * w + (float)(C->speed * std::cos(C->heading)) * 0.10f * w; wy = 2.2f * w;
                if (l.landed && l.kind >= 3 && r2 < 6.f && l.age < l.life - 1.f){ l.landed = false; l.vy = 1.0f + frnd() * 1.5f; l.vx = wx * 0.6f; l.vz = wz * 0.6f; } }
        }
        if (l.landed) continue;
        const bool pt = l.kind >= 3;       // petals: slower, more fluttering fall than needles
        const float k = 1.f - std::exp(-2.2f * d);
        if (pt){
            l.vy += ((-0.55f - 0.30f * std::sin(l.age * 3.1f + l.ph) + wy) - l.vy) * k;
            l.vx += ((0.30f + 0.9f * std::sin(l.age * 2.3f + l.ph) + wx) - l.vx) * (1.f - std::exp(-1.6f * d));
            l.vz += ((0.12f + 0.9f * std::cos(l.age * 2.0f + l.ph * 1.7f) + wz) - l.vz) * (1.f - std::exp(-1.6f * d));
            l.x += l.vx * d; l.y += l.vy * d; l.z += l.vz * d;
            const float gy = (float)Terrain::meshH(l.x, l.z) + 0.02f; if (l.y <= gy){ l.y = gy; l.landed = true; }
            continue; }
        l.vy += ((-1.5f - 0.5f * std::sin(l.age * 4.f + l.ph)) - l.vy) * k;                                  // drifts down at ~1.5 m/s, bobbing
        l.vx += ((0.35f + 0.5f * std::sin(l.age * 5.3f + l.ph)) - l.vx) * (1.f - std::exp(-1.1f * d));        // slow sideways flutter + a little wind
        l.vz += ((0.15f + 0.5f * std::cos(l.age * 4.7f + l.ph)) - l.vz) * (1.f - std::exp(-1.1f * d));
        l.vx += wx * 0.5f * d * 6.f; l.vz += wz * 0.5f * d * 6.f; l.vy += wy * 0.5f * d * 6.f;
        l.x += l.vx * d; l.y += l.vy * d; l.z += l.vz * d;
        const float gy = (float)Terrain::meshH(l.x, l.z) + 0.03f; if (l.y <= gy){ l.y = gy; l.landed = true; }
    }
}

// pixelScale = viewport height / (2 tan(fov/2)): converts a world size at distance d into pixels
static void drawLeaves(const float* VP, float pixelScale){
    if (!gLfProg || gLeafAlive <= 0) return;
    static float buf[LEAF_MAX * 8]; int n = 0;
    static const float COL[6][3] = {{0.14f, 0.33f, 0.15f}, {0.22f, 0.42f, 0.16f}, {0.36f, 0.25f, 0.12f}, {1.00f, 0.72f, 0.82f}, {1.00f, 0.86f, 0.91f}, {0.96f, 0.60f, 0.74f}};   // 3..5 = cherry petals: soft pink, near white, deeper pink
    for (const Leaf& l : gLeaf){
        if (l.life <= 0) continue; float* o = buf + n * 8; const float fade = std::min(1.f, (l.life - l.age) / 0.8f);
        o[0] = l.x; o[1] = l.y; o[2] = l.z; o[3] = l.size * fade; o[4] = COL[l.kind][0]; o[5] = COL[l.kind][1]; o[6] = COL[l.kind][2]; o[7] = l.ph + (l.landed ? 0.f : l.age * l.spin); n++;
    }
    if (!n) return;
    glUseProgram(gLfProg); glUniformMatrix4fv(uLf_VP, 1, GL_FALSE, VP); glUniform1f(uLf_Scale, pixelScale);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glBindVertexArray(gLfVAO); glBindBuffer(GL_ARRAY_BUFFER, gLfVBO); glBufferData(GL_ARRAY_BUFFER, n * 32, buf, GL_STREAM_DRAW);
    glDrawArrays(GL_POINTS, 0, n); glBindVertexArray(0);
}


// render each species once from the side into a texture (flat far-distance colour, like the 3D tree has beyond 330 m), then build the billboard quad buffers
static void coBakeBillboards(){
    gCbProg = makeProg(CB_VS, CB_FS);
    uCb_VP = glGetUniformLocation(gCbProg, "uVP"); uCb_Cam = glGetUniformLocation(gCbProg, "uCam"); uCb_Size = glGetUniformLocation(gCbProg, "uSize"); uCb_Tex = glGetUniformLocation(gCbProg, "uTex"); uCb_Time = glGetUniformLocation(gCbProg, "uTime");
    const float quad[8] = {-1, 0,  1, 0,  -1, 1,  1, 1};
    glGenBuffers(1, &gCbQuad); glBindBuffer(GL_ARRAY_BUFFER, gCbQuad); glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    GLint oldFbo = 0, vp[4]; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFbo); glGetIntegerv(GL_VIEWPORT, vp);
    bool ok = true;
    for (int sp = 7; sp < N_SP; sp++){      // species 0-6 (spruce / pine / fir / larch / sycamore maple / rowan) are texture cards, no baked picture
        int levels = 1; for (int m = std::max(CB_W, CB_H); m > 1; m >>= 1) levels++;
        glGenTextures(1, &gCbTex[sp]); glBindTexture(GL_TEXTURE_2D_ARRAY, gCbTex[sp]);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, CB_W, CB_H, CB_VIEWS);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        GLuint fbo, depth; glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, CB_W, CB_H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        for (int k = 0; k < CB_VIEWS; k++){
            glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, gCbTex[sp], 0, k);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE){ ok = false; continue; }
            glViewport(0, 0, CB_W, CB_H); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
            const float hw = gCbHW[sp], y0 = gCbY0[sp], hh = gCbH[sp];
            // the camera orbits the tree (the sun stays where it is in the world, so every view is lit exactly like the real 3D tree):
            // view k looks from direction (sin a, cos a); screen-x = (cos a, -sin a) . p, as the billboard quad's "right" vector at run time
            const float ang = 6.2831853f * (float)k / (float)CB_VIEWS, sa = std::sin(ang), ca = std::cos(ang);
            float P[16] = {0}; P[0] = ca / hw; P[8] = -sa / hw; P[2] = -0.01f * sa; P[10] = -0.01f * ca; P[5] = 2.f / hh; P[13] = -(2.f * y0 + hh) / hh; P[15] = 1;
            const float one[7] = {0, 0, 1, 0, 0, 0, 0}, eye[3] = {sa * 22.f, 8.f, ca * 22.f};      // viewer in the right direction (specular / needle glow use it)
            glUseProgram(gCoProg); glUniformMatrix4fv(uCo_VP, 1, GL_FALSE, P); glUniform3fv(uCo_Cam, 1, eye); glUniform1f(uCo_Time, 0.f); glUniform1f(uCo_Bake, 1.f); glUniform1f(uCo_Low, 0.f);
            const int bl = 1;   // (the sycamore maple is a texture card now: no baked picture of it)
            glBindVertexArray(gCoVAO[sp][bl]); glBindBuffer(GL_ARRAY_BUFFER, gCoInst[sp][bl]); glBufferData(GL_ARRAY_BUFFER, sizeof(one), one, GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, gCoIdx[sp][bl], GL_UNSIGNED_SHORT, (void*)0, 1);
            glUniform1f(uCo_Bake, 0.f); glBindVertexArray(0);
        }
        glBindTexture(GL_TEXTURE_2D_ARRAY, gCbTex[sp]); glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        glBindFramebuffer(GL_FRAMEBUFFER, oldFbo); glDeleteRenderbuffers(1, &depth); glDeleteFramebuffers(1, &fbo);
        glGenVertexArrays(1, &gCbVAO[sp]); glBindVertexArray(gCbVAO[sp]);
        glBindBuffer(GL_ARRAY_BUFFER, gCbQuad); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
        glGenBuffers(1, &gCbInst[sp]); glBindBuffer(GL_ARRAY_BUFFER, gCbInst[sp]);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 20, (void*)0); glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 20, (void*)16); glVertexAttribDivisor(4, 1);
        glBindVertexArray(0);
    }
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    gCbReady = ok;
}


static void coLoadStep(double budgetSec);   // defined below: coInit plants every tree during the loading screen
static void coInit(){
    gCoProg = makeProg(CO_VS, CO_FS); uCo_VP = glGetUniformLocation(gCoProg, "uVP"); uCo_Cam = glGetUniformLocation(gCoProg, "uCam"); uCo_Time = glGetUniformLocation(gCoProg, "uTime"); uCo_Bake = glGetUniformLocation(gCoProg, "uBake"); uCo_Low = glGetUniformLocation(gCoProg, "uLow"); glUseProgram(gCoProg);
    struct LodDef { int tiers, seg; bool jag; }; const LodDef L[3] = {{6, 10, true}, {6, 9, true}, {2, 5, false}};
    for (int sp = 0; sp < N_SP; sp++) for (int l = 0; l < 5; l++){      // l = 4: hand-made star-tier tree (Normal graphics); l = 3 unused
        if (sp <= 6) continue;     // species 0-6 (old mesh pine / spruce / fir / larch / sycamore maple / rowan) are deleted for good: those trees are drawn as texture cards
        if (l == 3) continue;      // slot 3 is unused (the low-poly tree was removed: Low keeps the same tree)
        TreeModel::ConiferMesh m; if (l == 4) TreeModel::buildConiferMid(m, sp); else TreeModel::buildConifer(m, sp, L[l].tiers, L[l].seg, L[l].jag); TreeModel::thinForBudget(m); gCoIdx[sp][l] = m.count();
        if (l == 1){ float mx = 0.f, y0 = 1e9f, y1 = -1e9f;   // size of the detailed model (scale 1): used to bake the far 2D picture
            for (size_t i = 0; i + 2 < m.v.size(); i += 12){ mx = std::max(mx, std::max(std::fabs(m.v[i]), std::fabs(m.v[i + 2]))); y0 = std::min(y0, m.v[i + 1]); y1 = std::max(y1, m.v[i + 1]); }
            gCbHW[sp] = mx * 1.03f * (1.f + (float)CROWN_EXTRA); gCbY0[sp] = y0; gCbH[sp] = (y1 - y0) * 1.01f; }   // v123: the baked picture frame uses the widened crown
        glGenVertexArrays(1, &gCoVAO[sp][l]); glBindVertexArray(gCoVAO[sp][l]);
        glGenBuffers(1, &gCoVBO[sp][l]); glBindBuffer(GL_ARRAY_BUFFER, gCoVBO[sp][l]); glBufferData(GL_ARRAY_BUFFER, m.v.size() * 4, m.v.data(), GL_STATIC_DRAW);
        for (int a = 0; a < 3; a++){ glEnableVertexAttribArray(a); glVertexAttribPointer(a, 3, GL_FLOAT, GL_FALSE, 48, (void*)(size_t)(a * 12)); }
        glEnableVertexAttribArray(5); glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, 48, (void*)36);
        glEnableVertexAttribArray(6); glVertexAttribPointer(6, 1, GL_FLOAT, GL_FALSE, 48, (void*)44);
        glGenBuffers(1, &gCoIBO[sp][l]); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gCoIBO[sp][l]); glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.idx.size() * 2, m.idx.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &gCoInst[sp][l]); glBindBuffer(GL_ARRAY_BUFFER, gCoInst[sp][l]);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 28, (void*)0); glVertexAttribDivisor(3, 1);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 1, GL_FLOAT, GL_FALSE, 28, (void*)16); glVertexAttribDivisor(4, 1);
        glEnableVertexAttribArray(7); glVertexAttribPointer(7, 2, GL_FLOAT, GL_FALSE, 28, (void*)20); glVertexAttribDivisor(7, 1);   // sway offset x, z
        glBindVertexArray(0);
    }
    gCo.clear(); gFalling.clear(); gCo.reserve(34000); gCoReady = true; coBakeBillboards(); leafInit(); birdInit();
    // v257: plant the WHOLE forest right here, while the loading screen is still up (about 25000 trees, a fraction of a second of CPU). Before, it was planted a few ms per frame
    // after the game started, so for many seconds every tree (the cherry avenue too) was only a flat 2D picture. Now all trees are 3D from the first frame.
    for (int guard = 0; guard < 400 && !gCoDone; guard++) coLoadStep(0.25);
}

// call after Terrain::init() (needs the mountain heights) with a current GL context
static void initConifers(){ coInit(); }

// plant a few ms of trees per frame; when everything is planted: build the collision grid and allow the 3D models
// put every tree on the surface that is really drawn (the simplified mesh differs from the exact terrain by metres on slopes)
static bool gSnapped = false;
static void snapTrees(){
    if (gSnapped || Terrain::gDrawnH.empty()) return; gSnapped = true;
    for (CoTree& t : gCo){ double h; if (!Terrain::drawnPatchH(t.x, t.z, h)) continue;
        const double m = Terrain::mtnMeshH(t.x, t.z); if (m > h) h = m;
        t.y += (float)(h - Terrain::renderH(t.x, t.z)) - 0.12f; }
    gChunkBuilt = false;
}
static void coLoadStep(double budgetSec){
    if (gCoDone) return;
    if (coPlantStep(budgetSec)){ coBuildGrid(); gSwSlot.assign(gCo.size(), 0); gCoDone = true; snapTrees();
        { std::vector<char> used(N_SP, 0); for (const CoTree& t : gCo) if (t.sp < N_SP) used[t.sp] = 1;   // MEMORY: the far-tree picture of a species that is not planted on this map is never drawn -> give its GPU memory back
          for (int sp = 0; sp < N_SP; sp++) if (!used[sp] && gCbTex[sp]){ glDeleteTextures(1, &gCbTex[sp]); gCbTex[sp] = 0; } } }
}

static std::vector<float> gCardNear, gCardFar;   // the former pines / spruces / firs / larches / sycamore maples (species 0-5) of this frame, drawn as broadleaf card trees by StraightMap::drawCards
static void drawConifers(const float* VP, const float* eye, float timeSec = 0.f){
    gCardNear.clear(); gCardFar.clear();
    if (!gCoReady) return;
    {   // the forest is planted a little each frame. A fixed 4 ms per frame made the far forest take very long to appear on a slow phone (low fps = few planting
        // steps per second), so the not-yet-planted far trees were missing for many seconds. Now the planting budget grows with the frame time (about 40 % of it,
        // 4..20 ms): planted trees are shown at once as 2D pictures (all2D below), and the whole forest is there much sooner. Nothing changes once loading is done.
        static std::chrono::steady_clock::time_point lastT = std::chrono::steady_clock::now();
        const std::chrono::steady_clock::time_point nowT = std::chrono::steady_clock::now();
        const double fdt = std::chrono::duration<double>(nowT - lastT).count(); lastT = nowT;
        if (!gCoDone) coLoadStep(std::min(0.020, std::max(0.004, fdt * 0.40)));
    }
    {   // snapped young trees: tip over in 0.9 s (lean grows quadratically), stay visible a moment, then vanish
        static std::chrono::steady_clock::time_point lt = std::chrono::steady_clock::now();
        const std::chrono::steady_clock::time_point nt = std::chrono::steady_clock::now();
        const float dtF = std::min(0.1f, (float)std::chrono::duration<double>(nt - lt).count()); lt = nt;
        for (size_t i = 0; i < gFalling.size();){ CoTree& t = gCo[gFalling[i]]; t.fallT += dtF;
            const float a = std::min(1.f, (t.fallT / 0.9f) * (t.fallT / 0.9f)); t.lx = t.fdx * 22.f * a; t.lz = t.fdz * 22.f * a;
            if (t.fallT > 1.3f){ gFalling[i] = gFalling.back(); gFalling.pop_back(); } else i++; }
    }
    static std::vector<float> B[N_SP][5], BB[N_SP]; for (auto& a : B) for (auto& b : a) b.clear(); for (auto& a : BB) a.clear();
    const bool useBb = gCbReady && Quality::billboards();     // Normal quality: far trees are camera-facing pictures
    const bool all2D = useBb && (!gCoDone || Quality::flat);    // still loading (or Super smooth mode): EVERY tree is only a 2D picture
    float pl[6][4];
    for (int i = 0; i < 6; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) pl[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(pl[i][0]*pl[i][0] + pl[i][1]*pl[i][1] + pl[i][2]*pl[i][2]); if (l > 1e-6f) for (int j = 0; j < 4; j++) pl[i][j] /= l; }
    const float qs = Quality::distScale(), m2 = Quality::treeDist * Quality::treeDist, a2 = CO_LOD0 * qs * CO_LOD0 * qs, b2 = CO_LOD1 * qs * CO_LOD1 * qs, bb2 = Quality::bbDist * Quality::bbDist;
    const bool low = Quality::level == 0;                                                      // Low graphics: the SAME trees, only the needles are simpler (see uLow in CO_FS)
    const bool mid = Quality::level == 1;                                                      // Normal graphics: the star-tier tree between 30 m and the 2D-picture distance
    static std::vector<std::pair<float, const CoTree*>> nearL; nearL.clear();
    // coarse 128 m chunks: whole chunks outside the view / tree distance are skipped (same trees are drawn as before, only the per-tree tests are saved)
    static std::vector<int> cand; cand.clear();
    if (gCoDone){
        if (!gChunkBuilt){ gChunks.clear(); std::unordered_map<long long, int> id;
            for (size_t k = 0; k < gCo.size(); k++){ const CoTree& t = gCo[k]; const long long key = coCell((long)std::floor(t.x / 128.f), (long)std::floor(t.z / 128.f));
                auto it = id.find(key); if (it == id.end()){ it = id.emplace(key, (int)gChunks.size()).first; CoChunk c; c.x0 = c.x1 = t.x; c.z0 = c.z1 = t.z; c.y0 = t.y; c.y1 = t.y + 17.f * t.s; gChunks.push_back(c); }
                CoChunk& c = gChunks[it->second]; c.idx.push_back((int)k); c.x0 = std::min(c.x0, t.x - 9.f * t.s); c.x1 = std::max(c.x1, t.x + 9.f * t.s); c.z0 = std::min(c.z0, t.z - 9.f * t.s); c.z1 = std::max(c.z1, t.z + 9.f * t.s); c.y0 = std::min(c.y0, t.y); c.y1 = std::max(c.y1, t.y + 17.f * t.s); }
            gChunkBuilt = true; }
        for (const CoChunk& c : gChunks){
            const float cx = (c.x0 + c.x1) * 0.5f, cy = (c.y0 + c.y1) * 0.5f, cz = (c.z0 + c.z1) * 0.5f, hx = (c.x1 - c.x0) * 0.5f, hy = (c.y1 - c.y0) * 0.5f, hz = (c.z1 - c.z0) * 0.5f, r = std::sqrt(hx*hx + hy*hy + hz*hz);
            const float ddx = cx - eye[0], ddz = cz - eye[2], dd = std::sqrt(ddx*ddx + ddz*ddz); if (dd - r > Quality::treeDist) continue;
            bool out = false; for (int i = 0; i < 6 && !out; i++) if (pl[i][0]*cx + pl[i][1]*cy + pl[i][2]*cz + pl[i][3] < -r) out = true;
            if (out) continue; cand.insert(cand.end(), c.idx.begin(), c.idx.end()); }
    } else { cand.resize(gCo.size()); for (size_t k = 0; k < cand.size(); k++) cand[k] = (int)k; }
    for (const int ti : cand){ const CoTree& t = gCo[ti]; if (t.fallT > 1.3f) continue;   // snapped and gone
        const float dx = t.x - eye[0], dz = t.z - eye[2], d2 = dx*dx + dz*dz; if (d2 > m2) continue;
        const float cy = t.y + 8.f * t.s, rad = 9.f * t.s; bool out = false;
        for (int i = 0; i < 6 && !out; i++) if (pl[i][0]*t.x + pl[i][1]*cy + pl[i][2]*t.z + pl[i][3] < -rad) out = true;
        if (out) continue;
        if (t.sp <= 6){
            float hv = std::sin(t.x * 12.9898f + t.z * 78.233f) * 43758.5453f; hv -= std::floor(hv);
            const bool maple = t.sp == 5, rowan = t.sp == 6;   // the yellow-leaf sycamore maple: the autumn-tree picture on six cards (card pictures 10 / 11)
            // v-new EVERY MAPLE ITS OWN BUILD: height, crown width (slim .. broad), size and colour each come from their own position hash, so no two trees look alike
            auto hsh = [&](float k){ float q = std::sin(t.x * (12.9898f + k) + t.z * (78.233f - k * 0.7f) + k * 4.17f) * 43758.5453f; return q - std::floor(q); };
            const float hM = 0.70f + 0.60f * hsh(3.1f) + (hsh(8.7f) > 0.94f ? 0.22f : 0.f);              // height factor 0.70 .. 1.30 (+ the odd giant)
            const float wR = 0.33f + 0.22f * hsh(5.3f) * (0.75f + 0.5f * hsh(1.9f));                       // half width / height 0.33 .. 0.58: tall and slim up to low and broad
            const float h = (maple ? 16.5f * hM : (rowan ? 12.5f * hM : 13.5f)) * t.s * (0.9f + 0.2f * hv), nr = Quality::level == 2 ? 300.f : (Quality::level == 0 ? (maple || rowan ? 28.f : 35.f) : (maple || rowan ? 55.f : 75.f)) * qs;   // High graphics: every tree within 300 m keeps its six cards   // maple: six cards only within 55 m (far = one card): the big alpha-tested cards are the costly part
            std::vector<float>& v = (!Quality::flat && d2 < nr * nr) ? gCardNear : gCardFar;
            const float in[8] = {t.x, t.y - 0.3f, t.z, h, h * (maple ? wR : (rowan ? 0.44f + 0.14f * hsh(5.3f) : 0.46f)), t.r, (float)((int)(hv * 997.f) % 2) + (maple ? 10.f : (rowan ? 12.f : 0.f)), maple ? 0.72f + 0.32f * hsh(11.3f) : (rowan ? 0.80f + 0.26f * hsh(11.3f) : 0.85f + 0.25f * hv)};
            v.insert(v.end(), in, in + 8); continue; }
        float bbT = std::min(bb2, 36.f * qs * 36.f * qs);              // V422: only foreground trees stay 3D; all farther forest trees use camera-facing billboards
        const bool fade = useBb && !all2D;                              // cross-fade 3D <-> picture over 75 %..135 % of the switch distance
        const float swD = std::sqrt(bbT), f0 = swD * 0.75f, f1 = swD * 1.35f;
        if (fade){ bbT = f1 * f1; if (d2 > f0 * f0 && d2 < f1 * f1) pushInst(BB[t.sp], t, false); }   // inside the band both are drawn, with complementary pixels
        if (mid && !all2D){ if (d2 < 30.f * 30.f){ nearL.push_back({d2, &t}); continue; } if (d2 < bbT){ pushInst(B[t.sp][4], t, true); continue; } }   // only the closest trees keep the full needle-branch model
        if (!all2D && !mid && d2 < a2){ nearL.push_back({d2, &t}); continue; }                                   // close: full branch model (capped below)
        const bool toBb = useBb && (all2D || d2 >= bbT);          // Low: everything outside the nearest full trees is the baked picture of the real tree, always facing the camera
        std::vector<float>& v = toBb ? BB[t.sp] : B[t.sp][(d2 < b2 || useBb) ? 1 : 2];
        pushInst(v, t, !toBb);
    }
    // the detailed branch model is the costly one: only the nearest MAX_DETAIL trees get it, the rest use the cheaper mid-distance model
    const size_t MAX_DETAIL = low ? 4 : (mid ? 4 : 12);        // Low: only the nearest few trees get the full needle-branch model
    if (nearL.size() > MAX_DETAIL) std::nth_element(nearL.begin(), nearL.begin() + MAX_DETAIL, nearL.end(), [](const std::pair<float, const CoTree*>& a, const std::pair<float, const CoTree*>& b){ return a.first < b.first; });
    for (size_t k = 0; k < nearL.size(); k++){ const CoTree& t = *nearL[k].second;
        std::vector<float>& v = B[t.sp][k < MAX_DETAIL ? 0 : 1];
        pushInst(v, t, true); }
    swayOffsets();
    const float swAll = std::sqrt(std::min(bb2, 36.f * qs * 36.f * qs)); const bool fadeAll = useBb && !all2D;
    const float xf0 = fadeAll ? swAll * 0.75f : 0.f, xf1 = fadeAll ? swAll * 1.35f : 0.f;
    const GLint xCo = glGetUniformLocation(gCoProg, "uXf"), xCb = glGetUniformLocation(gCbProg, "uXf");
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(gCoProg); glUniform2f(xCo, xf0, xf1); glUniformMatrix4fv(uCo_VP, 1, GL_FALSE, VP); glUniform3fv(uCo_Cam, 1, eye); glUniform1f(uCo_Time, timeSec); glUniform1f(uCo_Bake, 0.f); glUniform1f(uCo_Low, low ? 1.f : 0.f);
    for (int sp = 0; sp < N_SP; sp++) for (int l = 0; l < 5; l++){
        const int cnt = (int)(B[sp][l].size() / 7); if (!cnt) continue;
        glBindVertexArray(gCoVAO[sp][l]);
        glBindBuffer(GL_ARRAY_BUFFER, gCoInst[sp][l]); glBufferData(GL_ARRAY_BUFFER, B[sp][l].size() * 4, B[sp][l].data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, gCoIdx[sp][l], GL_UNSIGNED_SHORT, (void*)0, cnt);
    }
    glUniform2f(xCo, 0.f, 0.f);
    if (useBb){
        glUseProgram(gCbProg); glUniform2f(xCb, xf0, xf1); glUniformMatrix4fv(uCb_VP, 1, GL_FALSE, VP); glUniform3fv(uCb_Cam, 1, eye); glUniform1i(uCb_Tex, 0); glUniform1f(uCb_Time, timeSec); glActiveTexture(GL_TEXTURE0);
        for (int sp = 0; sp < N_SP; sp++){
            const int cnt = (int)(BB[sp].size() / 5); if (!cnt) continue;
            glUniform3f(uCb_Size, gCbHW[sp], gCbY0[sp], gCbH[sp]); glBindTexture(GL_TEXTURE_2D_ARRAY, gCbTex[sp]);
            glUniform1f(glGetUniformLocation(gCbProg, "uLeafy"), 0.f);
            glBindVertexArray(gCbVAO[sp]);
            glBindBuffer(GL_ARRAY_BUFFER, gCbInst[sp]); glBufferData(GL_ARRAY_BUFFER, BB[sp].size() * 4, BB[sp].data(), GL_STREAM_DRAW);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, cnt);
        }
    }
    if (useBb){ glUseProgram(gCbProg); glUniform2f(xCb, 0.f, 0.f); }
    glBindVertexArray(0);
}

} // namespace TreeGL

// Sunny Drift - OpenGL ES 3 rendering of the Swiss village (chalets + church), see village.h (layout) and village_mesh.h (models).
//  * one static vertex buffer per model (chalet, church); every house is one INSTANCE (x, z, scale, yaw, ground y, width factor, colour variant),
//    so the whole village is 2 draw calls no matter how many houses; houses outside the view / too far away are skipped on the CPU
//  * materials (log walls, stone, shingles, glass, shutters, plaster) come from a per-vertex material id + procedural noise: no textures
//  * at night the window glass lights up warm yellow
#pragma once
#include <GLES3/gl3.h>
#include <cstring>
#include "village.h"
#include "village_mesh.h"
#include "surf_tex.h"
#include "stone_wall.h"
#include "farm.h"
#include "river_life.h"
#include "bridge.h"
#ifdef __ANDROID__
#include <android/log.h>
#endif

#include "quality.h"
#include "sun_light.h"
namespace VillageGL {

static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec3 n; layout(location=2) in vec3 c; layout(location=3) in float mat;
layout(location=4) in vec4 ia; layout(location=5) in vec4 ib;           // ia = (x, z, scale, yaw)   ib = (ground y, width factor, variant, -)
uniform mat4 uVP;
out vec3 vc; out vec3 vn; out vec3 wp; flat out float vm; out float vv; out vec3 lp; flat out float vpz;
void main(){
  float cs = cos(ia.w), sn = sin(ia.w); mat3 Ry = mat3(cs, 0., -sn, 0., 1., 0., sn, 0., cs);
  vec3 q = vec3(p.x * ib.y, p.y, p.z) * ia.z;
  wp = Ry * q + vec3(ia.x, ib.x, ia.y); vn = Ry * n; vc = c; vm = mat; vv = ib.z;
  lp = p; vpz = ib.w;
  gl_Position = uVP * vec4(wp, 1.0);
}
)GLSL";

static const char* FS = R"GLSL(#version 300 es
precision mediump float;   // v22: colour maths in half precision; everything that depends on world position stays highp
in vec3 vc; in vec3 vn; in highp vec3 wp; flat in float vm; in highp float vv; in highp vec3 lp; flat in float vpz;
uniform highp vec3 uCam; uniform float uNight;
uniform mediump sampler2DArray uTex;
out vec4 o;
highp float h3(highp vec3 p){ p = fract(p * 0.1031); p += dot(p, p.yzx + 33.33); return fract((p.x + p.y) * p.z); }
void main(){
  highp vec3 V = uCam - wp; highp float dist = length(V); V /= dist;
  vec3 N = normalize(vn); if (!gl_FrontFacing) N = -N;
  vec3 alb = vc; float emis = 0.0; float spec = 0.0; int m = int(vm + 0.5);
  float tone = fract(vv * 3.7);
  vec3 an = abs(N); highp vec2 uv = an.y > 0.65 ? wp.xz : vec2(an.x > an.z ? wp.z : wp.x, wp.y);
  float layer = m == 1 ? 0.0 : m == 2 ? 1.0 : m == 3 ? 2.0 : m == 7 ? 3.0 : m == 11 ? 4.0 : 5.0;
  float tx = texture(uTex, vec3(uv * (m == 7 ? 0.45 : m == 2 ? 0.8 : 0.7), layer)).r;          // one mipmapped fetch: cheaper than per-pixel noise
  if (m == 1 || m == 2 || m == 3 || m == 7 || m == 11 || m == 12){
    alb *= 2.0 * tx;
    if (m == 1) alb *= vec3(0.80 + 0.45 * tone, 0.82 + 0.38 * tone, 0.86 + 0.28 * tone);
  } else if (m == 4){                                             // glass: dark sky reflection by day, warm lit windows at night
    float fr = pow(1.0 - max(dot(N, V), 0.0), 2.0);
    alb = mix(vec3(0.13, 0.18, 0.25), vec3(0.55, 0.70, 0.88), fr); spec = 1.0;
    float lit = step(0.35, h3(vec3(floor(wp.xz * 0.8), floor(wp.y * 0.45)) + vv * 17.0));
    emis = uNight * lit * 2.2;
  } else if (m == 5){                                             // painted shutters: red / green / blue by house
    float a = fract(vv * 7.13);
    alb = a < 0.40 ? vec3(0.60, 0.11, 0.09) : (a < 0.75 ? vec3(0.13, 0.34, 0.16) : vec3(0.18, 0.30, 0.50));
  } else if (m == 6){                                             // plaster
    alb *= 0.93 + 0.10 * h3(floor(wp * vec3(6.0, 6.0, 6.0)));
  } else if (m == 7){                                             // summit car park asphalt: grain + patches
    float g = h3(floor(wp * vec3(14.0, 1.0, 14.0))) * 0.45 + h3(floor(wp * vec3(3.0, 1.0, 3.0))) * 0.55;
    alb *= 0.80 + 0.36 * g;
  } else if (m == 8){                                             // painted bay lines (a little worn)
    alb *= 0.88 + 0.12 * h3(floor(wp * vec3(18.0, 1.0, 18.0)));
  }
  if (m == 9) emis = uNight * 2.0;                                // lamps
  vec3 L = SUNL;
  float nd = dot(N, L); float d = max(nd, 0.0), wrap = max(nd * 0.6 + 0.4, 0.0);
  vec3 sky = vec3(0.50, 0.66, 0.95), gnd = vec3(0.26, 0.30, 0.18);
  vec3 amb = mix(gnd, sky, N.y * 0.5 + 0.5) * 0.85;
  vec3 col = alb * (amb + vec3(1.00, 0.93, 0.80) * (0.85 * d + 0.24 * wrap));
  col += spec * vec3(0.9, 0.95, 1.0) * pow(max(dot(reflect(-L, N), V), 0.0), 40.0) * 0.5;
  col += vec3(1.0, 0.72, 0.32) * emis;
  if (vpz > 0.5){                                                 // rest area ground: pools of light under the canopy and the lamps at night
    float g = exp(-dot((lp.xz - vec2(-13.0, 3.0)) * vec2(0.11, 0.14), (lp.xz - vec2(-13.0, 3.0)) * vec2(0.11, 0.14)));
    vec2 lm[4] = vec2[4](vec2(3.0, -12.0), vec2(15.0, -12.0), vec2(27.0, -12.0), vec2(27.4, 5.4));
    for (int i = 0; i < 4; i++){ vec2 d = lp.xz - lm[i]; g += exp(-dot(d, d) / 18.0); }
    col += alb * vec3(1.0, 0.82, 0.55) * g * uNight * 1.3;
  }
  col = pow(col, vec3(0.92));
  float fog = 1.0 - exp(-pow(dist / 2850.0, 1.35));
  col = mix(col, vec3(0.72, 0.87, 0.98), clamp(fog, 0.0, 1.0));
  o = vec4(col, 1.0);
}
)GLSL";

struct Model { GLuint vao = 0, vbo = 0, ibo = 0, inst = 0; GLsizei count = 0; };
static Model gM[Village::NTYPES]; static Model gPad;     // chalet, church, restaurant, petrol station, pump island + the summit car park (one instance)
static std::vector<Model> gSW; static Model gWake;
static GLuint gTex = 0;
static GLuint gProg = 0; static GLint uVP = -1, uCam = -1, uNight = -1; static bool gReady = false;
const float MAX_DIST = 1100.f;

static GLuint compile(GLenum t, const char* s){
    GLuint x = glCreateShader(t); SunLight::shaderSource(x, s); glCompileShader(x);
#ifdef __ANDROID__
    GLint ok = 0; glGetShaderiv(x, GL_COMPILE_STATUS, &ok); if (!ok){ char log[1024]; glGetShaderInfoLog(x, sizeof log, nullptr, log); __android_log_print(ANDROID_LOG_ERROR, "village", "shader: %s", log); }
#endif
    return x;
}
static void build(Model& M, const VillageMesh::Mesh& m){
    glGenVertexArrays(1, &M.vao); glBindVertexArray(M.vao);
    glGenBuffers(1, &M.vbo); glBindBuffer(GL_ARRAY_BUFFER, M.vbo); glBufferData(GL_ARRAY_BUFFER, m.v.size() * 4, m.v.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 40, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 40, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, 40, (void*)24);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, 40, (void*)36);
    glGenBuffers(1, &M.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, M.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.i.size() * 2, m.i.data(), GL_STATIC_DRAW);
    M.count = (GLsizei)m.i.size();
    glGenBuffers(1, &M.inst); glBindBuffer(GL_ARRAY_BUFFER, M.inst);                                   // per-instance data, 8 floats
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 32, (void*)0);  glVertexAttribDivisor(4, 1);
    glEnableVertexAttribArray(5); glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, 32, (void*)16); glVertexAttribDivisor(5, 1);
    glBindVertexArray(0);
}

// call once with a current GL context, after Village::plan()
static void init(){
    if (Village::gB.empty() && !Village::gSummit.on) return;
    gProg = glCreateProgram(); glAttachShader(gProg, compile(GL_VERTEX_SHADER, VS)); glAttachShader(gProg, compile(GL_FRAGMENT_SHADER, FS)); glLinkProgram(gProg); SunLight::attach(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uCam = glGetUniformLocation(gProg, "uCam"); uNight = glGetUniformLocation(gProg, "uNight");
    {   const std::vector<uint8_t> px = SurfTex::make(); glActiveTexture(GL_TEXTURE5); glGenTextures(1, &gTex); glBindTexture(GL_TEXTURE_2D_ARRAY, gTex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_R8, SurfTex::S, SurfTex::S, SurfTex::LAYERS, 0, GL_RED, GL_UNSIGNED_BYTE, px.data()); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glActiveTexture(GL_TEXTURE0); glUseProgram(gProg); glUniform1i(glGetUniformLocation(gProg, "uTex"), 5); }
    VillageMesh::Mesh ch, ck; VillageMesh::buildChalet(ch); VillageMesh::buildChurch(ck);
    build(gM[Village::CHALET], ch); build(gM[Village::CHURCH], ck);
    { VillageMesh::Mesh cb; VillageMesh::buildCabin(cb); build(gM[Village::CABIN], cb); }
    if (Terrain::gPlazaOn){
        VillageMesh::Mesh pe, pu, bs, pl; VillageMesh::buildPetrol(pe); VillageMesh::buildPump(pu); VillageMesh::buildBusStop(bs);
        for (const Village::Building& b : Village::gB) if (b.type == Village::PLAZA)
            VillageMesh::buildPlaza(pl, [&b](float lx, float lz){ float wx, wz; Village::toWorldDir(b, lx, lz, wx, wz); return Village::groundAt(b.x + wx, b.z + wz) - b.y; });
        build(gM[Village::PETROL], pe); build(gM[Village::PUMP], pu); build(gM[Village::BUSSTOP], bs); build(gM[Village::PLAZA], pl);
    }
    if (Village::gSummit.on){
        VillageMesh::Mesh rs, pe, pu, pd; VillageMesh::buildRestaurant(rs); VillageMesh::buildPetrol(pe); VillageMesh::buildPump(pu); { const float cx = (float)Village::gSummit.x, cz = (float)Village::gSummit.z;
            VillageMesh::buildPad(pd, (float)Village::gSummit.R, (float)Village::gSummit.a, [](double a, double& r){ return Village::edgeKind(a, r); },
                [cx, cz](float x, float z){ return Village::roadClr(cx + x, cz + z); }, (float)Village::PAD_VIEW_REL); }
        build(gM[Village::RESTAURANT], rs); build(gM[Village::PETROL], pe); build(gM[Village::PUMP], pu); build(gPad, pd);
    }
    StoneWall::build(); Farm::build(); RiverLife::build([](float x, float z){ for (const Bridge::B& b : Bridge::gBridges) if (std::hypot(x - b.cx, z - b.cz) < 55.0) return true; return false; }); gSW.assign(StoneWall::gChunks.size(), Model());
    for (size_t i = 0; i < gSW.size(); i++){ build(gSW[i], StoneWall::gChunks[i].m);
        const float f[8] = {0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f}; glBindBuffer(GL_ARRAY_BUFFER, gSW[i].inst); glBufferData(GL_ARRAY_BUFFER, sizeof f, f, GL_STATIC_DRAW); }
    gReady = true;
}

static void draw(const float* VP, const float* eye, float night){
    if (!gReady) return;
    static std::vector<float> B[Village::NTYPES]; for (auto& v : B) v.clear();
    float pl[6][4];                                                                       // frustum planes from the column-major view-projection matrix
    for (int i = 0; i < 6; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) pl[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(pl[i][0]*pl[i][0] + pl[i][1]*pl[i][1] + pl[i][2]*pl[i][2]); if (l > 1e-6f) for (int j = 0; j < 4; j++) pl[i][j] /= l; }
    for (const Village::Building& b : Village::gB){
        const float dx = b.x - eye[0], dz = b.z - eye[2]; if (dx*dx + dz*dz > MAX_DIST * Quality::distScale() * MAX_DIST * Quality::distScale()) continue;
        const bool church = b.type == Village::CHURCH;
        static const float CYO[Village::NTYPES] = {4.f, 14.f, 6.f, 3.f, 1.f, 3.f, 2.f, 0.f}, RAD[Village::NTYPES] = {9.f, 22.f, 18.f, 24.f, 4.f, 15.f, 6.f, 36.f};         // frustum sphere per model (summit ones are bigger)
        const float cy = b.y + CYO[b.type] * b.scale, rad = RAD[b.type] * b.scale * (b.type == Village::CHALET ? std::max(1.f, b.ws) : 1.f); bool out = false;
        (void)church;
        for (int i = 0; i < 6 && !out; i++) if (pl[i][0]*b.x + pl[i][1]*cy + pl[i][2]*b.z + pl[i][3] < -rad) out = true;
        if (out) continue;
        std::vector<float>& v = B[b.type];
        const float f[8] = {b.x, b.z, b.scale, b.rot, b.y, b.ws, b.var, b.type == Village::PLAZA ? 1.f : 0.f}; v.insert(v.end(), f, f + 8);
    }
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D_ARRAY, gTex); glActiveTexture(GL_TEXTURE0);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uCam, 1, eye); glUniform1f(uNight, night);
    for (int t = 0; t < Village::NTYPES; t++){
        const int cnt = (int)(B[t].size() / 8); if (!cnt) continue;
        if (t == Village::PLAZA) glDisable(GL_CULL_FACE); else { glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW); }   // v22: back-face culling for the solid buildings (the meshes' winding was fixed in village_mesh.h); the flat plaza stays two-sided
        glBindVertexArray(gM[t].vao);
        glBindBuffer(GL_ARRAY_BUFFER, gM[t].inst); glBufferData(GL_ARRAY_BUFFER, B[t].size() * 4, B[t].data(), GL_STREAM_DRAW);
        glDrawElementsInstanced(GL_TRIANGLES, gM[t].count, GL_UNSIGNED_SHORT, (void*)0, cnt);
    }
    glDisable(GL_CULL_FACE);                                                               // everything drawn after this point stays two-sided, as before
    for (size_t i = 0; i < gSW.size(); i++){                                              // Stone Wall, landslides, signs
        const StoneWall::Chunk& c = StoneWall::gChunks[i]; const float reach = 200.f * Quality::distScale() + 60.f + c.far, dx = c.x - eye[0], dz = c.z - eye[2];
        if (dx*dx + dz*dz > reach * reach) continue;
        bool out = false; for (int k = 0; k < 6 && !out; k++) if (pl[k][0]*c.x + pl[k][1]*c.y + pl[k][2]*c.z + pl[k][3] < -75.f) out = true;
        if (out) continue;
        glBindVertexArray(gSW[i].vao); glDrawElementsInstanced(GL_TRIANGLES, gSW[i].count, GL_UNSIGNED_SHORT, (void*)0, 1);
    }
    {   VillageMesh::Mesh wm; RiverLife::wakeMesh(wm);                                   // car wake on the water (rebuilt every frame)
        if (!wm.i.empty()){
            if (!gWake.vao) build(gWake, wm);
            glBindVertexArray(gWake.vao);
            glBindBuffer(GL_ARRAY_BUFFER, gWake.vbo); glBufferData(GL_ARRAY_BUFFER, wm.v.size() * 4, wm.v.data(), GL_STREAM_DRAW);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gWake.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, wm.i.size() * 2, wm.i.data(), GL_STREAM_DRAW);
            const float f[8] = {0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f}; glBindBuffer(GL_ARRAY_BUFFER, gWake.inst); glBufferData(GL_ARRAY_BUFFER, sizeof f, f, GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, (GLsizei)wm.i.size(), GL_UNSIGNED_SHORT, (void*)0, 1);
        } }
    if (gPad.count > 0 && Village::gSummit.on){                                          // the car park: one flat disc, drawn with a small depth bias so it never flickers against the (equally flat) ground
        const Village::SummitT& S = Village::gSummit; const float dx = (float)S.x - eye[0], dz = (float)S.z - eye[2], reach = MAX_DIST * Quality::distScale() + (float)S.R + 24.f;
        bool out = dx*dx + dz*dz > reach * reach;
        for (int i = 0; i < 6 && !out; i++) if (pl[i][0]*(float)S.x + pl[i][1]*(float)S.y + pl[i][2]*(float)S.z + pl[i][3] < -((float)S.R + 24.f)) out = true;
        if (!out){
            const float f[8] = {(float)S.x, (float)S.z, 1.f, 0.f, (float)S.y + 0.06f, 1.f, 0.f, 0.f};
            glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.f, -2.f);
            glBindVertexArray(gPad.vao); glBindBuffer(GL_ARRAY_BUFFER, gPad.inst); glBufferData(GL_ARRAY_BUFFER, sizeof f, f, GL_STREAM_DRAW);
            glDrawElementsInstanced(GL_TRIANGLES, gPad.count, GL_UNSIGNED_SHORT, (void*)0, 1);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }
    }
    glBindVertexArray(0);
}

} // namespace VillageGL

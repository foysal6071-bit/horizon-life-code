// Sunny Drift - FALLING CHERRY PETALS (v333).
// Pink petals drift down through the air around the camera while the player is on / near the cherry avenue (Terrain::avenueDist).
// No CPU simulation and no vertex buffer: every petal's position is a pure function of (instance id, time) in the vertex shader
// (fall + sideways sway + tumbling), wrapped inside a box that follows the camera, so the petals stay fixed in the world as the car passes.
#pragma once
#include <GLES3/gl3.h>
#include <cmath>
#include <algorithm>
#include "sun_light.h"
#include "terrain.h"
#include "quality.h"

namespace PetalFallGL {

static const char* PF_VS = R"GLSL(#version 300 es
precision highp float;
uniform mat4 uVP; uniform vec3 uEye; uniform float uT; uniform float uAmt; uniform vec4 uCarW; uniform float uCarY;   // uAmt 0..1 = how deep inside the cherry avenue we are
out vec2 vq; out float vSeed; out vec3 vN; out vec3 wp; out float vFade;
const vec2 C[6] = vec2[6](vec2(0.,0.), vec2(1.,0.), vec2(0.,1.), vec2(1.,0.), vec2(1.,1.), vec2(0.,1.));
float h(float n){ return fract(sin(n * 12.9898 + 4.1414) * 43758.5453); }
void main(){
  float id = float(gl_InstanceID); vec2 c = C[gl_VertexID % 6];
  float s1 = h(id), s2 = h(id + 11.3), s3 = h(id + 27.7), s4 = h(id + 51.9);
  const float BX = 44.0, BH = 11.0;                                   // box: 44 m wide, 11 m high, centred on the camera
  float fallV = 0.55 + 0.55 * s3;                                     // petals fall slowly, each at its own speed
  float t = uT * fallV + s4 * BH;
  float fy = BH - mod(t, BH);                                         // 0 = bottom, BH = top
  float ph = uT * (0.5 + 0.6 * s2) + s1 * 6.2831;
  vec2 base = vec2(s1, s2) * BX + vec2(sin(ph), cos(ph * 0.8)) * (0.9 + 1.3 * s3) + vec2(0.55, 0.20) * uT * (0.4 + s2);   // sway + a gentle breeze
  vec2 rel = mod(base - uEye.xz + BX * 0.5, BX) - BX * 0.5;           // wrapped around the camera
  vec3 centre = vec3(uEye.x + rel.x, uEye.y - 1.4 + fy, uEye.z + rel.y);
  // slipstream of the car: petals near it are pushed aside, dragged along and lifted, and spin faster
  vec2 dc = centre.xz - uCarW.xy; float rc = length(dc) + 0.05; float spd = length(uCarW.zw);
  float wk = exp(-rc * rc / 12.0) * exp(-pow((centre.y - uCarY) / 2.2, 2.0)) * clamp(spd / 18.0, 0.0, 1.0);
  centre.xz += dc / rc * 1.6 * wk + uCarW.zw * 0.07 * wk; centre.y += 1.1 * wk;
  float edge = 1.0 - smoothstep(BX * 0.30, BX * 0.5, max(abs(rel.x), abs(rel.y)));   // fade out at the box rim: no popping
  float ends = smoothstep(0.0, 1.0, fy) * smoothstep(0.0, 1.5, BH - fy);             // shrink to nothing at the ground and at the top
  float a = uT * (1.5 + 2.0 * s3) + s1 * 20.0 + wk * 7.0 * s2, b = uT * (1.1 + 1.5 * s2) + s4 * 20.0;   // tumbling
  vec3 X = vec3(cos(a), 0.0, sin(a));
  vec3 Y = normalize(vec3(-sin(a) * sin(b), cos(b), cos(a) * sin(b)));
  float size = (0.075 + 0.06 * s4) * edge * ends * uAmt;
  vec2 q = (c - 0.5) * vec2(0.8, 1.15) * size * 2.0;
  vec3 pos = centre + X * q.x + Y * q.y;
  vq = c; vSeed = s1; vN = normalize(cross(X, Y)); wp = pos; vFade = size;
  gl_Position = (size < 0.002) ? vec4(2.0, 2.0, 2.0, 1.0) : uVP * vec4(pos, 1.0);   // too small / outside: clipped away
}
)GLSL";

static const char* PF_FS = R"GLSL(#version 300 es
precision highp float;
in vec2 vq; in float vSeed; in vec3 vN; in vec3 wp; in float vFade; uniform vec3 uCam; uniform float uNight; out vec4 o;
void main(){
  vec2 p = (vq - 0.5) * 2.0;                                          // -1..1, base of the petal at y = -1, tip at y = +1
  float wy = mix(0.42, 1.0, smoothstep(-1.0, 0.55, p.y));            // narrow at the base, widest near the tip (real cherry petal)
  vec2 e = vec2(p.x / wy, p.y * 0.92); e.y += 0.08 * e.x * e.x;     // slightly asymmetric
  if (dot(e, e) > 1.0) discard;                                       // oval outline
  if (p.y > 0.55 && abs(p.x) < 0.24 * (p.y - 0.55) * 3.2) discard;   // the notch cut into the tip
  vec3 V = normalize(uCam - wp); vec3 N = normalize(vN); if (dot(N, V) < 0.0) N = -N;
  float curl = p.x * 0.45; N = normalize(N + cross(N, vec3(0.0, 1.0, 0.0)) * curl * 0.35);   // petals are cupped: light changes across them
  vec3 pink = mix(vec3(1.00, 0.70, 0.80), vec3(1.00, 0.90, 0.94), vSeed);        // soft pink .. nearly white
  float rim = smoothstep(0.55, 1.0, length(e));                       // paler thin edge
  vec3 col = mix(pink, vec3(0.93, 0.45, 0.62), smoothstep(0.0, 1.0, 1.0 - vq.y) * 0.50);   // deeper pink at the base
  col = mix(col, vec3(1.0, 0.93, 0.96), rim * 0.45);
  float vein = 1.0 - smoothstep(0.0, 0.06, abs(p.x) * (0.4 + 0.6 * (p.y * 0.5 + 0.5)));   // faint centre vein
  col *= 1.0 - 0.07 * vein * step(p.y, 0.5);
  vec3 L = SUNL;
  float d = max(dot(N, L), 0.0), trans = pow(max(dot(-V, L), 0.0), 2.0) * 0.55;  // thin: glows with the sun behind it
  col *= 0.70 + 0.40 * d + trans;
  col *= 1.0 - 0.65 * uNight;
  o = vec4(col, 1.0);
}
)GLSL";

static GLuint gProg = 0, gVAO = 0; static GLint uCarW = -1, uCarY = -1, uVP = -1, uEye = -1, uT = -1, uAmt = -1, uCam = -1, uNight = -1; static bool gOk = false;

static void init(){
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER);
    SunLight::shaderSource(v, PF_VS); glCompileShader(v); SunLight::shaderSource(f, PF_FS); glCompileShader(f);
    gProg = glCreateProgram(); glAttachShader(gProg, v); glAttachShader(gProg, f); glLinkProgram(gProg);
    GLint ok = 0; glGetProgramiv(gProg, GL_LINK_STATUS, &ok); if (!ok) return;
    SunLight::attach(gProg);
    uVP = glGetUniformLocation(gProg, "uVP"); uEye = glGetUniformLocation(gProg, "uEye"); uT = glGetUniformLocation(gProg, "uT");
    uAmt = glGetUniformLocation(gProg, "uAmt"); uCarW = glGetUniformLocation(gProg, "uCarW"); uCarY = glGetUniformLocation(gProg, "uCarY"); uCam = glGetUniformLocation(gProg, "uCam"); uNight = glGetUniformLocation(gProg, "uNight");
    glGenVertexArrays(1, &gVAO); gOk = true;
}

// call once per frame after the opaque scene (depth-tested, no blending). night = NightGL::night (0..1), level = Quality::level
static void draw(const float* VP, const float* eye, double tSec, float night, int level, float carX = 0.f, float carZ = 0.f, float carVx = 0.f, float carVz = 0.f, float carY = 0.f){
    if (!gOk || Quality::flat) return;
    const double d = Terrain::avenueDist(eye[0], eye[2]); if (d > 60.0) return;     // only in / near the cherry avenue
    float x = (float)((d - 14.0) / 14.0); x = std::min(1.f, std::max(0.f, x)); const float amt = 1.f - x * x * (3.f - 2.f * x);   // full under the trees, gone beyond ~28 m
    if (amt < 0.01f) return;
    const int cnt = level >= 2 ? 420 : (level == 1 ? 250 : 100);
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uEye, 1, eye); glUniform3fv(uCam, 1, eye);
    glUniform1f(uT, (float)std::fmod(tSec, 3600.0)); glUniform1f(uAmt, amt); glUniform4f(uCarW, carX, carZ, carVx, carVz); glUniform1f(uCarY, carY); glUniform1f(uNight, night);
    glBindVertexArray(gVAO); glDrawArraysInstanced(GL_TRIANGLES, 0, 6, cnt); glBindVertexArray(0);
}

} // namespace PetalFallGL

// Lightweight screen-space rain streaks. Uses one tiny dynamic VBO and one draw call;
// no textures, depth pass, per-particle objects, or extra render target.
#pragma once
#include <GLES3/gl3.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <vector>
#include "weather.h"

namespace RainFX {
static GLuint prog = 0, vao = 0, vbo = 0;
static GLint uStrength = -1;
static bool ready = false;
static std::vector<float> vertices;

static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec2 p;
layout(location=1) in float a;
out float vA;
void main(){ gl_Position=vec4(p,0.0,1.0); vA=a; }
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision mediump float;
in float vA;
uniform float uStrength;
out vec4 o;
void main(){ o=vec4(0.72,0.84,0.94,vA*uStrength); }
)GLSL";

static GLuint compile(GLenum type, const char* src){
    GLuint s=glCreateShader(type); glShaderSource(s,1,&src,nullptr); glCompileShader(s);
    GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
    if(!ok){ glDeleteShader(s); return 0; } return s;
}
static void init(){
    if(ready) return;
    GLuint vs=compile(GL_VERTEX_SHADER,VS), fs=compile(GL_FRAGMENT_SHADER,FS);
    if(!vs || !fs){ if(vs) glDeleteShader(vs); if(fs) glDeleteShader(fs); return; }
    prog=glCreateProgram(); glAttachShader(prog,vs); glAttachShader(prog,fs); glLinkProgram(prog);
    glDeleteShader(vs); glDeleteShader(fs); GLint ok=0; glGetProgramiv(prog,GL_LINK_STATUS,&ok);
    if(!ok){ glDeleteProgram(prog); prog=0; return; }
    uStrength=glGetUniformLocation(prog,"uStrength");
    glGenVertexArrays(1,&vao); glGenBuffers(1,&vbo); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER,vbo);
    glBufferData(GL_ARRAY_BUFFER, 260u*6u*3u*sizeof(float), nullptr, GL_DYNAMIC_DRAW);
    vertices.reserve(260u*18u);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1,1,GL_FLOAT,GL_FALSE,3*sizeof(float),(void*)(2*sizeof(float)));
    glBindVertexArray(0); ready=true;
}
static inline float hash(unsigned x){ x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; x^=x>>16; return (x&0x00ffffffu)/16777215.0f; }
static void draw(float timeSeconds, int quality){
    const float k=std::max(0.f,std::min(1.f,Weather::rain));
    if(!ready || k<0.015f) return;
    const int count=quality<=0?72:(quality==1?132:220);
    vertices.clear();
    const float t=timeSeconds;
    for(int i=0;i<count;i++){
        const unsigned s=(unsigned)i*747796405u+2891336453u;
        const float x=hash(s)*2.f-1.f;
        const float speed=0.55f+hash(s+23u)*0.55f;
        const float y0=std::fmod(hash(s+11u)*2.4f-std::fmod(t*speed,2.4f)+2.4f,2.4f)-1.2f;
        const float len=0.025f+hash(s+31u)*0.075f;
        const float dx=0.006f+hash(s+47u)*0.012f;
        const float a=(0.12f+hash(s+59u)*0.20f)*k;
        const float x0=x, x1=x+dx, y1=y0-len;
        const float q[18]={x0,y0,a, x1,y0,a, x0+dx,y1,a, x1,y0,a, x1+dx,y1,a, x0+dx,y1,a};
        vertices.insert(vertices.end(),q,q+18);
    }
    glBindBuffer(GL_ARRAY_BUFFER,vbo); glBufferSubData(GL_ARRAY_BUFFER,0,(GLsizeiptr)(vertices.size()*sizeof(float)),vertices.data());
    glUseProgram(prog); glUniform1f(uStrength,0.72f+0.28f*k); glBindVertexArray(vao);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLES,0,count*6);
    glBindVertexArray(0); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST);
}
}

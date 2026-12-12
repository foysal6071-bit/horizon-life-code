// Sunny Drift - OpenGL ES 3 rendering of the asphalt road network (see road.h for the geometry).
//  draw order = HTML: ring roads (depth bias -2) + dirt track (-2) -> connector road (-5) -> ring verges (-4, blended) -> connector verges (-7, blended) + track verges (-4)
#pragma once
#include <GLES3/gl3.h>
#include <cstring>
#include <vector>
#include <android/log.h>
#include "road.h"
#include "road_shaders.h"
#include "weather.h"
#include "road_cull.h"
#include "sun_light.h"
#include "quality.h"
#include "water_fx.h"
#include "asphalt_tex.h"

namespace RoadGL {
static GLint uR_Pz = -1, uR_PzN = -1, uR_Rp = -1, uR_RpN = -1;                                                              // puddle zones of the road being drawn + wheel ripples
static GLint uR_Old = -1;   // v293: 1 on the cherry-blossom road (older asphalt: cracks, patches, moss), 0 on every other road
static GLint uR_Lite = -1, uR_Wet = -1, uR_Rip = -1, uR_SunK = -1, uR_Clk = -1, uR_Ref = -1, uR_SunD = -1, uV_Wet = -1;      // weather uniforms

struct GpuMesh { GLuint vao = 0, vbo = 0, ibo = 0; GLsizei count = 0; std::vector<RoadCull::Chunk> chunks; };
static GpuMesh gRoad, gVerge, gTrk, gTrkV, gForest, gForestW;
static std::vector<GpuMesh> gEdges;                 // one asphalt ribbon per road of the web (own length -> paint stops 9 m before each junction)
static GLuint gProgRoad = 0, gProgVerge = 0;
static GLuint gAspTex = 0; static int gAspLv = -1; static GLint uR_Asp = -1;
static GLuint gColA = 0, gVergeTex = 0, gNoiseTex = 0, gFbmTex = 0;                   // gColA = small grey grain texture, only used for the bridge's asphalt blend patch
static GLint uR_Pk = -1, uV_Q = -1, uV_Forest = -1; static int gAnisoLv = -1;
static GLint uR_Jn = -1;
static GLint uR_VP, uR_Cam, uR_EndL, uR_EndR, uR_Noise, uR_Fbm, uV_VP, uV_Cam, uV_Tex, uV_Noise;
static float gPlanes[6][4]; static std::vector<std::pair<uint32_t,uint32_t>> gRanges;   // frustum of the current frame

static bool gLastOk = true;                       // did the last makeProg() compile + link?
static GLuint compileSh(GLenum t, const char* s){
    GLuint sh = glCreateShader(t); SunLight::shaderSource(sh, s); glCompileShader(sh);
    GLint ok = 0; glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok){ char log[1024]; GLsizei n = 0; glGetShaderInfoLog(sh, sizeof log - 1, &n, log); log[n] = 0; gLastOk = false;
              __android_log_print(ANDROID_LOG_ERROR, "SunnyDrift", "%s shader compile failed: %s", t == GL_VERTEX_SHADER ? "vertex" : "fragment", log); }
    return sh;
}
static GLuint makeProg(const char* vs, const char* fs){
    gLastOk = true;
    GLuint p = glCreateProgram(); glAttachShader(p, compileSh(GL_VERTEX_SHADER, vs)); glAttachShader(p, compileSh(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p); SunLight::attach(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok){ gLastOk = false; char log[1024]; GLsizei n = 0; glGetProgramInfoLog(p, sizeof log - 1, &n, log); log[n] = 0; __android_log_print(ANDROID_LOG_ERROR, "SunnyDrift", "program link failed: %s", log); }
    return p;
}

// asset = int32 width, int32 height, then pixels (row 0 = texture v 0, like three.js with flipY)
static GLuint makeTex(const std::vector<char>& f, bool oneChannel){
    if (f.size() < 8) return 0;
    int w, h; memcpy(&w, f.data(), 4); memcpy(&h, f.data() + 4, 4);
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    if (oneChannel) glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, f.data() + 8);
    else            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, f.data() + 8);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")){                    // sharp tarmac at grazing angles
        GLfloat mx = 1; glGetFloatv(0x84FF, &mx); glTexParameterf(GL_TEXTURE_2D, 0x84FE, mx < 4.f ? mx : 8.f);
    }
    return t;
}

static GpuMesh upload(const Road::Mesh& m){
    GpuMesh g; g.count = (GLsizei)m.idx.size(); if (!g.count) return g;
    glGenVertexArrays(1, &g.vao); glBindVertexArray(g.vao);
    glGenBuffers(1, &g.vbo); glBindBuffer(GL_ARRAY_BUFFER, g.vbo); glBufferData(GL_ARRAY_BUFFER, m.v.size() * 4, m.v.data(), GL_STATIC_DRAW);
    const GLsizei ST = Road::VSTRIDE * 4;                                                  // pos3 uv2 normal3 along1 curvature1
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, ST, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, ST, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, ST, (void*)20);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, ST, (void*)32);
    glGenBuffers(1, &g.ibo); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ibo); glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.idx.size() * 4, m.idx.data(), GL_STATIC_DRAW);
    glBindVertexArray(0); g.chunks = RoadCull::build(m.v.data(), m.idx, Road::VSTRIDE); return g;
}
static void drawMesh(const GpuMesh& g){   // only the index ranges whose bounding box is inside the camera frustum
    if (!g.count) return;
    RoadCull::ranges(g.chunks, gPlanes, gRanges); if (gRanges.empty()) return;
    glBindVertexArray(g.vao);
    for (const auto& r : gRanges) glDrawElements(GL_TRIANGLES, (GLsizei)r.second, GL_UNSIGNED_INT, (void*)((size_t)r.first * 4));
    glBindVertexArray(0);
}

// RGBA8 texture from raw pixels (repeat + mipmaps + a little anisotropy)
static GLuint makeTexRaw(const std::vector<uint8_t>& px, int w, int h, float aniso){
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (aniso > 1.f && ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")){ GLfloat mx = 1; glGetFloatv(0x84FF, &mx); glTexParameterf(GL_TEXTURE_2D, 0x84FE, mx < aniso ? mx : aniso); }
    return t;
}

// Real roadside drainage: shallow cast-concrete U channels and occasional transverse culverts.
// Geometry is sampled from the actual road curves, so it follows bends and grades without
// adding per-frame CPU work. The low-poly mesh is deliberately modest for mobile GPUs.
static GpuMesh gDrain;
static GLuint gProgDrain = 0;
static GLint uD_VP = -1, uD_Cam = -1, uD_Wet = -1;
static const char* DRAIN_VS = R"(#version 300 es
precision highp float; layout(location=0) in vec3 aP; layout(location=1) in vec2 aUV; layout(location=2) in vec3 aN;
uniform mat4 uVP; out vec3 vP; out vec3 vN; out float vMat;
void main(){ vP=aP; vN=aN; vMat=aUV.x; gl_Position=uVP*vec4(aP,1.0); })";
static const char* DRAIN_FS = R"(#version 300 es
precision highp float; in vec3 vP; in vec3 vN; in float vMat; uniform vec3 uCam; uniform float uWet; out vec4 o;
float hash(vec3 p){ return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453); }
void main(){ vec3 N=normalize(vN), L=normalize(SUNL); float d=max(dot(N,L),0.0);
 float n=hash(floor(vP*vec3(19.0,31.0,19.0)))*.10 + hash(floor(vP*7.0))*.06;
 vec3 concrete=mix(vec3(.27,.285,.27),vec3(.43,.42,.38),clamp(n*3.0,0.0,1.0));
 if(vMat>1.5) concrete=vec3(.075,.085,.082); else if(vMat>0.5) concrete*=.72;
 float stain=hash(floor(vP*vec3(5.0,2.0,5.0))); concrete*=.88+stain*.16;
 float light=.38+.68*d; vec3 c=concrete*light; c=mix(c,c*vec3(.72,.82,.86),uWet*.28);
 float fog=clamp(length(uCam-vP)/3100.0,0.0,1.0); c=mix(c,vec3(.70,.79,.84),fog*.42); o=vec4(c,1.0); })";
static void drainTri(Road::Mesh& m, const float* a, const float* b, const float* c, float mat){
    float ux=b[0]-a[0], uy=b[1]-a[1], uz=b[2]-a[2], vx=c[0]-a[0], vy=c[1]-a[1], vz=c[2]-a[2];
    float nx=uy*vz-uz*vy, ny=uz*vx-ux*vz, nz=ux*vy-uy*vx; float ll=sqrtf(nx*nx+ny*ny+nz*nz); if(ll<1e-6f) ll=1; nx/=ll; ny/=ll; nz/=ll;
    const float* q[3]={a,b,c}; uint32_t base=(uint32_t)(m.v.size()/Road::VSTRIDE);
    for(int k=0;k<3;k++){ float v[Road::VSTRIDE]={q[k][0],q[k][1],q[k][2],mat,0,nx,ny,nz,0,0}; m.v.insert(m.v.end(),v,v+Road::VSTRIDE); m.idx.push_back(base+k); }
}
static void drainQuad(Road::Mesh& m, const float* a,const float* b,const float* c,const float* d,float mat){ drainTri(m,a,b,c,mat); drainTri(m,a,c,d,mat); }
static Road::Mesh buildDrainage(){
    Road::Mesh m;
    for(size_t e=0;e<Road::gNet.roads.size();++e){ const Road::Curve& cv=Road::gNet.roads[e]; if(cv.length()<34.0 || (int)e>=Road::EDGE_N) continue;
        const double hw=cv.hw; int steps=(int)ceil(cv.length()/5.0); steps=std::max(2,steps);
        for(int side=-1;side<=1;side+=2){
            for(int i=1;i<steps-2;i++){ double s0=(double)i/steps, s1=(double)(i+1)/steps;
                Road::V3 p0=cv.getPointAt(s0),p1=cv.getPointAt(s1),t0=cv.getTangentAt(s0),t1=cv.getTangentAt(s1);
                double l0=hypot(t0.x,t0.z),l1=hypot(t1.x,t1.z); if(l0<1e-5||l1<1e-5) continue; double nx0=-t0.z/l0*side,nz0=t0.x/l0*side,nx1=-t1.z/l1*side,nz1=t1.x/l1*side;
                // Channel sits just outside the gravel shoulder; a 0.78 m opening and 0.30 m invert.
                double base0=hw+1.35,base1=hw+1.35, y0=p0.y-.24,y1=p1.y-.24;
                float A[3]={(float)(p0.x+nx0*base0),(float)y0,(float)(p0.z+nz0*base0)};
                float B[3]={(float)(p0.x+nx0*(base0+.82)),(float)y0,(float)(p0.z+nz0*(base0+.82))};
                float C[3]={(float)(p1.x+nx1*(base1+.82)),(float)y1,(float)(p1.z+nz1*(base1+.82))};
                float D[3]={(float)(p1.x+nx1*base1),(float)y1,(float)(p1.z+nz1*base1)};
                float E[3]={(float)(p0.x+nx0*(base0+.16)),(float)(y0-.30),(float)(p0.z+nz0*(base0+.16))};
                float F[3]={(float)(p0.x+nx0*(base0+.66)),(float)(y0-.30),(float)(p0.z+nz0*(base0+.66))};
                float G[3]={(float)(p1.x+nx1*(base1+.66)),(float)(y1-.30),(float)(p1.z+nz1*(base1+.66))};
                float H[3]={(float)(p1.x+nx1*(base1+.16)),(float)(y1-.30),(float)(p1.z+nz1*(base1+.16))};
                drainQuad(m,A,E,H,D,.0f); drainQuad(m,E,F,G,H,.0f); drainQuad(m,F,B,C,G,.0f);
            }
        }
        // A small number of genuine transverse concrete culverts on longer rural stretches.
        // Their barrel is represented by a dark, recessed mouth at each shoulder; the opening
        // is visible from the roadside without placing a solid pipe across bridge decks.
        if(cv.length()>190.0 && (e%4)==1){
            double u=.50; Road::V3 p=cv.getPointAt(u),t=cv.getTangentAt(u); double tl=hypot(t.x,t.z); if(tl<1e-5) continue;
            double nx=-t.z/tl,nz=t.x/tl;
            // Barrel shell: a short concrete pipe crossing below the carriageway.
            const int seg=12, rings=4; double rad=.40, y=p.y-.64;
            for(int j=0;j<rings-1;j++){ double a=-hw-1.35 + (2.0*hw+2.70)*j/(rings-1), b=-hw-1.35 + (2.0*hw+2.70)*(j+1)/(rings-1);
                for(int k=0;k<seg;k++){ double q0=2.0*3.141592653589793*k/seg,q1=2.0*3.141592653589793*(k+1)/seg;
                    auto pt=[&](double along,double ang,float* out){ out[0]=(float)(p.x+nx*along+t.x/tl*cos(ang)*rad); out[1]=(float)(y+sin(ang)*rad); out[2]=(float)(p.z+nz*along+t.z/tl*cos(ang)*rad); };
                    float A[3],B[3],C[3],D[3]; pt(a,q0,A); pt(a,q1,B); pt(b,q1,C); pt(b,q0,D); drainQuad(m,A,B,C,D,.55f);
                }
            }
            for(int side=-1;side<=1;side+=2){ double along=side*(hw+1.35), x=p.x+nx*along, z=p.z+nz*along;
                // Dark recessed opening and a raised concrete collar; circle lies in the road-tangent/vertical plane.
                float center[3]={(float)x,(float)y,(float)z};
                for(int k=0;k<seg;k++){ double a0=2.0*3.141592653589793*k/seg,a1=2.0*3.141592653589793*(k+1)/seg;
                    auto mouth=[&](double a,double rr,float* out){ out[0]=(float)(x+t.x/tl*cos(a)*rr); out[1]=(float)(y+sin(a)*rr); out[2]=(float)(z+t.z/tl*cos(a)*rr); };
                    float q0[3],q1[3],r0[3],r1[3]; mouth(a0,.37,q0); mouth(a1,.37,q1); mouth(a0,.45,r0); mouth(a1,.45,r1);
                    drainTri(m,center,q0,q1,2.0f); drainQuad(m,q0,r0,r1,q1,.55f);
                }
            }
        }
    }
    return m;
}

// Call once with a current GL context (after Road::init()).
static void init(const std::vector<char>& colA, const std::vector<char>& hgtA, const std::vector<char>& colB,
                 const std::vector<char>& hgtB, const std::vector<char>& verge){
    Road::finish();                                                                       // (normally already done by the caller, with the village veto) builds the road meshes
    gProgRoad = makeProg(ROAD_VS, ROAD_FS); gProgVerge = makeProg(ROAD_VS, VERGE_FS);
    uR_VP = glGetUniformLocation(gProgRoad, "uVP"); uR_Cam = glGetUniformLocation(gProgRoad, "uCam");
    uR_Pk = glGetUniformLocation(gProgRoad, "uPk"); uR_EndL = glGetUniformLocation(gProgRoad, "uEndL"); uR_EndR = glGetUniformLocation(gProgRoad, "uEndR"); uR_Jn = glGetUniformLocation(gProgRoad, "uJn");
    uR_Wet = glGetUniformLocation(gProgRoad, "uWet"); uR_Rip = glGetUniformLocation(gProgRoad, "uRip"); uR_SunK = glGetUniformLocation(gProgRoad, "uSunK"); uR_Clk = glGetUniformLocation(gProgRoad, "uClk");
    uR_Ref = glGetUniformLocation(gProgRoad, "uRef"); uR_SunD = glGetUniformLocation(gProgRoad, "uSunD"); uV_Wet = glGetUniformLocation(gProgVerge, "uWet");
    uR_Pz = glGetUniformLocation(gProgRoad, "uPz[0]"); uR_PzN = glGetUniformLocation(gProgRoad, "uPzN"); uR_Rp = glGetUniformLocation(gProgRoad, "uRp[0]"); uR_RpN = glGetUniformLocation(gProgRoad, "uRpN");
    uR_Old = glGetUniformLocation(gProgRoad, "uOld"); uR_Lite = glGetUniformLocation(gProgRoad, "uLite"); uR_Noise = glGetUniformLocation(gProgRoad, "uNoise"); uR_Fbm = glGetUniformLocation(gProgRoad, "uFbm"); uR_Asp = glGetUniformLocation(gProgRoad, "uAsp"); uV_Noise = glGetUniformLocation(gProgVerge, "uNoise");
    uV_VP = glGetUniformLocation(gProgVerge, "uVP"); uV_Cam = glGetUniformLocation(gProgVerge, "uCam"); uV_Tex = glGetUniformLocation(gProgVerge, "uTex"); uV_Q = glGetUniformLocation(gProgVerge, "uQ"); uV_Forest = glGetUniformLocation(gProgVerge, "uForest");
    {   // 64x64 grey tarmac grain (the old mud textures are no longer used)
        std::vector<char> g(8 + 64 * 64 * 4); int w = 64; memcpy(g.data(), &w, 4); memcpy(g.data() + 4, &w, 4);
        uint32_t s = 12345; for (int i = 0; i < 64 * 64; i++){ s = s * 1664525u + 1013904223u; int v = 98 + (int)((s >> 24) % 22);
            g[8 + i*4] = (char)v; g[9 + i*4] = (char)(v + 1); g[10 + i*4] = (char)(v + 2); g[11 + i*4] = (char)255; }
        gColA = makeTex(g, false);
    }
    (void)colA; (void)hgtA; (void)colB; (void)hgtB;
    gVergeTex = makeTex(verge, false);
    gNoiseTex = makeTexRaw(RoadCull::whiteNoise(256), 256, 256, 4.f);                    // baked once: replaces ~100 per-pixel sin() hashes in the tarmac shader
    gFbmTex   = makeTexRaw(RoadCull::tileFbm(256), 256, 256, 2.f);
    gAspTex = 0; gAspLv = -1;                                                              // (re)built on the first draw for the current graphics level
    gRoad = upload(Road::gNet.road); gVerge = upload(Road::gNet.verge);
    { Road::Mesh dm=buildDrainage(); gDrain=upload(dm); gProgDrain=makeProg(DRAIN_VS,DRAIN_FS); uD_VP=glGetUniformLocation(gProgDrain,"uVP"); uD_Cam=glGetUniformLocation(gProgDrain,"uCam"); uD_Wet=glGetUniformLocation(gProgDrain,"uWet"); }                    // bridge decks / sand shoulders of the whole web
    gEdges.clear(); for (const Road::Mesh& m : Road::gNet.roadM) gEdges.push_back(upload(m));
    gTrk = upload(Road::gNet.trk); gTrkV = upload(Road::gNet.trkV); gForest = upload(Road::gNet.forestM); gForestW = upload(Road::gNet.forestW);                       // hill road (same asphalt material as the other roads)
}

// texture sharpness at grazing angles follows the graphics level: Low 2x, Normal 4x, High 8x anisotropy (set again only when the level changes)
static void applyAniso(int lv){
    if (lv == gAnisoLv) return; gAnisoLv = lv;
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (!ext || !strstr(ext, "GL_EXT_texture_filter_anisotropic")) return;
    GLfloat mx = 1; glGetFloatv(0x84FF, &mx); const float want = lv == 0 ? 1.f : (lv == 1 ? 2.f : 4.f); const float a = mx < want ? mx : want;
    const GLuint ts[3] = {gNoiseTex, gFbmTex, gVergeTex};
    for (GLuint t : ts) if (t){ glBindTexture(GL_TEXTURE_2D, t); glTexParameterf(GL_TEXTURE_2D, 0x84FE, t == gFbmTex ? (a < 2.f ? a : 2.f) : a); }
}

// baked asphalt texture: size follows Settings > Graphics (Low 512 / Normal 1024 / High 2048), rebuilt only when the level changes. Trilinear + anisotropy 4/8/16.
static void ensureAsphalt(int lv){
    if (lv == gAspLv && gAspTex) return; gAspLv = lv;
    if (gAspTex){ glDeleteTextures(1, &gAspTex); gAspTex = 0; }
    const int S = AsphaltTex::sizeFor(lv); std::vector<uint8_t> px = AsphaltTex::build(S);
    glActiveTexture(GL_TEXTURE3); glGenTextures(1, &gAspTex); glBindTexture(GL_TEXTURE_2D, gAspTex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    const char* ext = (const char*)glGetString(GL_EXTENSIONS);
    if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")){ GLfloat mx = 1; glGetFloatv(0x84FF, &mx); const float want = lv == 0 ? 2.f : (lv == 1 ? 4.f : 8.f); glTexParameterf(GL_TEXTURE_2D, 0x84FE, mx < want ? mx : want); }
    glActiveTexture(GL_TEXTURE0);
}

static void draw(const float* VP, const float* eye){
    const int lv = Quality::level < 0 ? 0 : (Quality::level > 2 ? 2 : Quality::level); const int tl = Quality::texQ < 0 ? lv : Quality::texQ; applyAniso(tl); ensureAsphalt(tl);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glEnable(GL_POLYGON_OFFSET_FILL);
    RoadCull::planes(VP, gPlanes);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, gNoiseTex); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, gFbmTex); glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, gAspTex); glActiveTexture(GL_TEXTURE0);
    // --- asphalt road (procedural tarmac + white edge lines + double yellow centre line) ---
    glUseProgram(gProgRoad); glUniformMatrix4fv(uR_VP, 1, GL_FALSE, VP); glUniform3fv(uR_Cam, 1, eye); glUniform1i(uR_Noise, 1); glUniform1i(uR_Fbm, 2); glUniform1i(uR_Asp, 3);
    glUniform1f(uR_Wet, lv == 0 ? 0.5f * Weather::wet : Weather::wet); glUniform1f(uR_Rip, Weather::rain); glUniform1f(uR_SunK, Weather::sun); glUniform1f(uR_Clk, Weather::clock);
    glUniform3f(uR_Ref, 1.f + 0.35f * Weather::sun, 1.f - 0.12f * Weather::sun, 1.f - 0.45f * Weather::sun); glUniform3fv(uR_SunD, 1, Weather::sunDir);
    glUniform3f(uR_Pk, Road::gPark[0], Road::gPark[1], Road::gPark[2]);
    glUniform2f(uR_Jn, 0.f, 0.f); glUniform1f(uR_EndR, 0.f); glUniform1f(uR_EndL, 0.f); glUniform1f(uR_Lite, Quality::flat ? -1.f : (float)lv); glUniform1f(uR_Old, 0.f);
    glUniform1i(uR_PzN, 0);                                                               // bridge decks / hill road: no puddles
    { float rp[WaterFx::MAXR * 4]; for (int i = 0; i < WaterFx::N; i++){ const WaterFx::Rip& q = WaterFx::R[i]; rp[i*4] = q.x; rp[i*4+1] = q.z; rp[i*4+2] = q.age; rp[i*4+3] = q.amp; }
      glUniform1i(uR_RpN, WaterFx::N); if (WaterFx::N) glUniform4fv(uR_Rp, WaterFx::N, rp); }
    glPolygonOffset(-4.f, -9.f); drawMesh(gRoad);
    glUniform1f(uR_Old, 2.f); glPolygonOffset(-4.f, -9.f); drawMesh(gTrk); glUniform1f(uR_Old, 0.f);   // v439: hill road = old, weathered asphalt (uOld = 2: no cherry petals)
    glPolygonOffset(-9.f, -21.f);                                                         // every road of the web: paint stops 9 m before each end (= the junction mouths)
    for (size_t e = 0; e < gEdges.size() && e < Road::gNet.roads.size(); e++){
        glUniform1f(uR_EndL, (float)Road::gNet.roads[e].length()); glUniform1f(uR_EndR, 9.f); glUniform1f(uR_Old, (int)e == Road::NEW_EDGE ? 1.f : 0.f);
        int nz = 0; float pz[Road::MAXZ * 4];                                             // this road's puddle dips (start, end, seed, depth)
        if (e < Road::gEdgeZ.size()) for (int zi : Road::gEdgeZ[e]){ if (nz >= Road::MAXZ) break; const Road::Zone& z = Road::gZones[zi]; pz[nz*4] = (float)z.s0; pz[nz*4+1] = (float)z.s1; pz[nz*4+2] = z.seed; pz[nz*4+3] = z.depth; nz++; }
        if (lv == 0) nz = 0; glUniform1i(uR_PzN, nz); if (nz) glUniform4fv(uR_Pz, nz, pz);
        const Road::Curve& jc = Road::gNet.roads[e]; const bool paved = !Road::isDirt((int)e);   // only the side road (kerb returns on both corners) gives way
glUniform2f(uR_Jn, paved && jc.fA == 3 ? (float)jc.rA : 0.f, paved && jc.fB == 3 ? (float)jc.rB : 0.f);
        // v521: a side road's mouth overlaps the main road's ribbon at exactly the same height; with an identical polygon offset the two coplanar surfaces
        // z-fought (flickering paint at the junction). The side road now sits 1 offset unit lower so the through road always wins the overlap.
        glPolygonOffset(-9.f, (paved && (jc.fA == 3 || jc.fB == 3)) ? -20.f : -21.f);
        drawMesh(gEdges[e]); }
    glUniform2f(uR_Jn, 0.f, 0.f);
    glUniform1i(uR_PzN, 0); glUniform1f(uR_Old, 0.f);
    // --- sand verge (alpha blended, no depth write) ---
    glUseProgram(gProgVerge); glUniformMatrix4fv(uV_VP, 1, GL_FALSE, VP); glUniform3fv(uV_Cam, 1, eye); glUniform1f(uV_Wet, lv == 0 ? 0.5f * Weather::wet : Weather::wet); glUniform1f(uV_Q, (float)lv);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gVergeTex); glUniform1i(uV_Tex, 0); glUniform1i(uV_Noise, 1);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
    glPolygonOffset(-10.f, -27.f); drawMesh(gVerge);
    glPolygonOffset(-6.f, -15.f); drawMesh(gTrkV); glPolygonOffset(-11.f, -29.f); if (uV_Forest >= 0) glUniform1f(uV_Forest, 1.f); drawMesh(gForest);
    if (uV_Forest >= 0){ glUniform1f(uV_Forest, 2.f); glPolygonOffset(-13.f, -33.f); drawMesh(gForestW); glUniform1f(uV_Forest, 0.f); }   // puddle water in the wheel ruts   // forest MUD road (v349)
    // Concrete roadside drains and recessed culvert mouths sit above the verge pass.
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
    if(gProgDrain && gDrain.count){ glUseProgram(gProgDrain); glUniformMatrix4fv(uD_VP,1,GL_FALSE,VP); glUniform3fv(uD_Cam,1,eye); glUniform1f(uD_Wet,Weather::wet); drawMesh(gDrain); }
                                            // dirt track verges (renderOrder 1)
    glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_POLYGON_OFFSET_FILL);
    glActiveTexture(GL_TEXTURE0);
}

} // namespace RoadGL

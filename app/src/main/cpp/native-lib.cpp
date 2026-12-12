#include <jni.h>
#include <GLES3/gl3.h>
#include <android/asset_manager.h>
#include <android/asset_manager_jni.h>
#include <chrono>
#include <atomic>
#include <sstream>
#include "car_core.h"
#include "sun_light.h"
#include "weather.h"       // rain, wet road, fog, golden sunset light (Settings > Graphics > Weather)
#include "shadow.h"        // v456: sun shadow map
#include "post.h"          // bloom + colour grading + vignette (off-screen scene -> one full-screen pass)
#include "night.h"           // night mode + headlight light pool (ported from the HTML game)
#include "car_render.h"      // Audi R8 look (materials, glass, lights), rolling / steering wheels, body roll + pitch (ported from the HTML game)
#include "road.h"             // winding mud roads: geometry (ported from the HTML game)
#include "sky.h"              // HTML sky: gradient, sun glow, drifting clouds, dramatic cube-map, photo mountains, night stars + moon
#include "control.h"          // car controls: keys / pedals / steering wheel / sensitivity / reset (ported from the HTML game)
#include "road_render.h"      // winding mud roads: textures + shaders
#include "bridge_render.h"    // river bed + water + wooden bridges (ported from the HTML game)
#include "terrain.h"          // rolling hills, distant mountains, dirt track (ported from the HTML game)
#include "terrain_render.h"
#include "tree_render.h"      // green trees (ported from the HTML game)
#include "village_render.h"   // Swiss village: wooden chalets + church (instanced)
#include "nature_fx.h"        // light extras: mountain waterfall + low valley cloud
#include "alpine_fx.h"        // valley fog, summit clouds, alpenglow, snow patches, glacier
#include "pond_render.h"      // shallow meadow ponds (drivable)
#include "tyre_fx.h"          // skid marks, tyre smoke, dust behind the wheels
#include "grass_render.h"    // real 3D grass blades round the camera, swaying in the wind
#include "stones_render.h"     // small stones on the alpine meadow of the big mountain
#include "meadow_render.h"   // alpine meadow: wildflowers, tall grass and shrubs along the roads
#include "falling_petals.h"  // v333: cherry petals drifting down through the air on the cherry avenue
#include "tunnel.h"           // tunnel portals at the dead ends of the dirt track + invisible wall
#include "beach_render.h"
#include "interchange.h"   // flyover interchange over the highway
#include "strait_bridge.h"     // v463: red-tower suspension bridge main island <-> Greenland     // lake beach (pier, palms, parasols ...) + the world boundary fence
#include "wetland.h"
#include "cablecar.h"          // cable car: two stations, pylons, steel ropes up the big mountain          // reeds, cattails, ferns and bushes along the river and round the ponds
#include "roadsigns.h"        // km stones, curve warning signs, chevron boards, reflector posts
#include "powerline.h"        // electric poles beside the roads + sagging wires between them
#include "fence_render.h"     // roadside post-and-rope fence (breakable) + wooden lamp poles (ported from the HTML game)
#include "traffic.h"
#include "net_play.h"       // friends' cars (local Wi-Fi play)
#include "lowpoly_map.h"     // map 4: Low Poly Racing (closed 2 km loop, very light)
#include "race.h"             // friends race: 2 loops, 1st / 2nd / 3rd ...
#include "straight_map.h"   // map 1: straight road + solid guardrails          // AI traffic: small cars driving along the paved roads

// ---------- model ----------
struct Group { int start, count; float r, g, b; };
static vector<Group> gGroups;
static GLuint gVBO = 0, gIBO = 0, gProg = 0; static BridgeGL::Gpu gGroundG;
static GLint uMVP, uModel, uColor, uCam;
static int gW = 1, gH = 1, gInputMask = 0, gN = 0;
static CarState gCar; static Surface gSurf; static Input gIn;
static chrono::steady_clock::time_point gLast;
static bool gReady = false, gResetReq = false, gBridgeSpawn = false;
static bool gTpGo = false; static volatile bool gTpReq = false; static volatile float gTpX = 0.f, gTpZ = 0.f;   // v560: map pin -> drive there (car is put on the nearest road to the pin)
#include <exception>
#include <android/log.h>
#include <stdio.h>
#include "map_satellite.h"   // satellite-style minimap picture
static int gSkipMask = 0;
static void loadLog(int pct){   // HD_LOAD log: loading step done + memory used (VmRSS). If the game dies, the LAST line shows which step it died after
    long rss = 0; FILE* f = fopen("/proc/self/status", "r");
    if (f){ char l[128]; while (fgets(l, sizeof l, f)) if (!strncmp(l, "VmRSS:", 6)) { rss = atol(l + 6); break; } fclose(f); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "step done: %d%%  RAM used: %ld MB", pct, rss / 1024);
}
static std::atomic<int> gLoadPct{0}; static std::atomic<bool> gInitFail{false};   // loading screen: 0..100 progress, failure flag
// free camera: finger drag orbits the camera around the car; after a short idle it eases back behind the car
static std::atomic<int> gMap{0};   // 0 = Horizon Valley, 1 = Straight Highway, 4 = Low Poly Racing
static inline bool flatMap() { return gMap == 1 || gMap == 4; }   // maps with flat ground and tarmac only (no valley world)

// surface under one point of the current map, for the tyre marks of the friends' cars (the player's own tyres do the same inside the physics step)
static void peerGround(double x, double z, TyreFx::Contact& k){
    k.x = x; k.z = z; k.water = 0; k.onTrack = false; k.onDeck = false; k.mu = 1.15; k.rr = 0.028;
    if (flatMap()){ k.y = (gMap == 4 ? 0.0 : StraightMap::hy(z)) + Road::ROAD_SURF; k.clear = -1.0; k.onRoad = true; return; }
    const float wx = (float)x, wz = (float)z; Road::SurfaceInfo q = Road::surfaceAt(wx, wz); float cl = Road::clearance(wx, wz);
    if (Village::onPad(wx, wz)){ cl = -1.f; q.dip = 0; q.bank = 0; q.water = 0; }
    if (cl > 1.5f){ Terrain::trackQ(wx, wz); if (Terrain::tkD < 3.4) k.onTrack = (1 - River::sstep(2.1, 3.4, Terrain::tkD)) > 0.5; }
    if (Quality::level == 0) q.water = 0.0;
    { const double pw = Pond::waterAt(wx, wz); if (pw > q.water) q.water = pw; }
    k.water = q.water; k.clear = cl; k.onRoad = cl < -0.15f; k.onDeck = Bridge::lift(x, z) > 0.002;
    k.y = Terrain::driveH(wx, wz) + Road::ROAD_SURF - q.dip + q.bank;
}
static struct PeerGroundInit { PeerGroundInit(){ NetPlay::gGround = peerGround; } } gPeerGroundInit;
static void lpSpawn(CarState& c){ double x, z, h; LowPoly::startPose(x, z, h); c.x = x; c.z = z; c.heading = h; }
static std::atomic<bool> gLobby{false};   // home lobby: the camera slowly circles the car (turntable)
static std::atomic<int> gDragDX{0}, gDragDY{0}; static std::atomic<bool> gDragging{false};
static float gCamYaw = 0, gCamPitch = 0, gCamIdle = 0, gCamBack = 0, gTreeZoom = 1;
// settings (Java side: Settings > Graphics / Control)
static bool gBloomOn = true;   // Settings > Graphics > "Bloom": off = no bright-pass / mip pass at all and no glow in the final pass
static float gSndLoose = 0.f, gSndWet = 0.f;   // v323 tyre sound: share of tyres on gravel / dirt / grass / snow, wet tarmac or standing water
static bool gSpeedFx = true; static float gSpeedK = 0.f, gDriftK = 0.f, gShakeT = 0.f;   // speed effects (0..1 speed, 0..1 drift)
// camera system (modes: 0 chase, 1 close chase, 2 bonnet, 3 cockpit, 4 dashboard) - see CAMERA_REPORT.md
static int gCamMode = 0; static float gCamSmooth = 1.f, gCamDistK = 1.f, gCamHeightK = 1.f, gLookSens = 1.f, gCamShakeK = 1.f; static bool gCamShake = false;
static float gYawS = 0.f, gLonS = 0.f, gLatS = 0.f, gLookYaw = 0.f, gLookPitch = 0.f, gWheelRad = 0.f, gCamCol = 1.f, gCamLift = 0.f; static float gBrkIn = 0.f;   // 0..1: the camera moves a little closer to the car while braking
static float gThrBack = 0.f;   // 0..1: the camera drops back while the gas is held, and eases forward again slowly when it is released
static bool gYawInit = false; static float gDrift2 = 0.f;   // gDrift2: 0..1 how much the car is sliding (the chase camera lags behind the nose so you see the car's side, like Ace Racer)
static float gFov = 1.0f, gCamSens = 1.f; static bool gTyreFxOn = true, gNatureFxOn = true, gCamAuto = true, gCamInv = false; static std::atomic<bool> gPaused{false};

// v405: the car starts on the mountain hill road (and the reset button keeps it there while it is on the hill road)
static bool hillStartPose(double& x, double& z, double& hd){
    const Terrain::Track& T = Terrain::TRK; if (!T.on || T.n < 120) return false;
    const int i = 100, j = i + 3; x = T.pts[i*2]; z = T.pts[i*2+1]; hd = atan2((double)T.pts[j*2] - x, (double)T.pts[j*2+1] - z); return true;
}
static bool hillNearestPose(double cx, double cz, double curHd, double& x, double& z, double& hd){
    const Terrain::Track& T = Terrain::TRK; if (!T.on || T.n < 10 || Terrain::trackDist(cx, cz) > 25.0) return false;
    int bi = 0; double bd = 1e18;
    for (int i = 0; i < T.n - 3; i++){ const double dx = T.pts[i*2] - cx, dz = T.pts[i*2+1] - cz, d = dx*dx + dz*dz; if (d < bd){ bd = d; bi = i; } }
    x = T.pts[bi*2]; z = T.pts[bi*2+1]; hd = atan2((double)T.pts[(bi+3)*2] - x, (double)T.pts[(bi+3)*2+1] - z);
    if (cos(hd - curHd) < 0) hd += M_PI;                      // keep facing the way you were going
    return true;
}
static vector<char> readAsset(AAssetManager* am, const char* name){
    AAsset* a = AAssetManager_open(am, name, AASSET_MODE_BUFFER);
    vector<char> d; if (!a) return d;
    d.resize(AAsset_getLength(a)); AAsset_read(a, d.data(), d.size()); AAsset_close(a); return d;
}

static GLuint compile(GLenum t, const char* s){
    GLuint sh = glCreateShader(t); SunLight::shaderSource(sh, s); glCompileShader(sh); return sh;
}

static void loadModel(AAssetManager* am){
    vector<char> meta = readAsset(am, "r8_meta.txt"), raw = readAsset(am, "r8.bin");
    istringstream mf(string(meta.begin(), meta.end()));
    int n, ni, ng; double mn[3], sz[3];
    mf >> n >> ni >> mn[0] >> mn[1] >> mn[2] >> sz[0] >> sz[1] >> sz[2] >> ng;
    gGroups.clear();
    for (int i = 0; i < ng; i++){
        string name, col; int s, c, em; mf >> name >> s >> c >> col >> em;
        unsigned r = 128, g = 128, b = 128; sscanf(col.c_str(), "#%02x%02x%02x", &r, &g, &b);
        if (c == 0) continue;                               // skip empty groups
        gGroups.push_back({s, c, r / 255.f, g / 255.f, b / 255.f});
    }
    const uint16_t* pos = (const uint16_t*)raw.data();
    const int8_t* nor = (const int8_t*)(raw.data() + n * 6);
    const double S = 2.8 / 2643.1, ZC = -104.45;
    vector<float> vb(n * 6);
    for (int i = 0; i < n; i++){
        double rx = mn[0] + pos[i*3]   / 65535.0 * sz[0];
        double ry = mn[1] + pos[i*3+1] / 65535.0 * sz[1];
        double rz = mn[2] + pos[i*3+2] / 65535.0 * sz[2];
        vb[i*6] = (float)((rz - ZC) * S); vb[i*6+1] = (float)(ry * S); vb[i*6+2] = (float)(-rx * S);
        double nx = nor[i*4] / 127.0, ny = nor[i*4+1] / 127.0, nz = nor[i*4+2] / 127.0;
        double l = sqrt(nx*nx + ny*ny + nz*nz); if (l == 0) l = 1;
        vb[i*6+3] = (float)(nz / l); vb[i*6+4] = (float)(ny / l); vb[i*6+5] = (float)(-nx / l);
    }
    glGenBuffers(1, &gVBO); glBindBuffer(GL_ARRAY_BUFFER, gVBO);
    glBufferData(GL_ARRAY_BUFFER, vb.size() * 4, vb.data(), GL_STATIC_DRAW);
    glGenBuffers(1, &gIBO); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gIBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * 2, raw.data() + n * 10, GL_STATIC_DRAW);
    gN = n;
    // ground: flat quads around the hilly area (normal up). Inside it the ground is the river patch (BridgeGL) + two hill strips (TerrainGL).
    {
        const float G = 4500, X0 = (float)River::GX0, X1 = (float)River::GX1, Z0 = (float)River::GZ0, Z1 = (float)River::PZ1;
        const float HX0 = (float)Terrain::LX0, HX1 = (float)(Terrain::LX0 + Terrain::LNX * Terrain::LC), HZ0 = (float)Terrain::LZ0, HZ1 = (float)(Terrain::LZ0 + Terrain::LNZ * Terrain::LC);
        const float R[8][4] = {{-G, -G, X0, G}, {X1, -G, G, G}, {X0, -G, X1, HZ0}, {X0, HZ1, X1, G},                 // x0 z0 x1 z1
                               {X0, HZ0, HX0, Z0}, {HX1, HZ0, X1, Z0}, {X0, Z1, HX0, HZ1}, {HX1, Z1, X1, HZ1}};
        vector<float> gv; vector<uint32_t> gi;                       // vertex = pos(3) colour(3) normal(3): the same layout / grass shader as the hills
        for (auto& r : R){
            const float q[6][2] = {{r[0], r[1]}, {r[2], r[1]}, {r[0], r[3]}, {r[2], r[1]}, {r[2], r[3]}, {r[0], r[3]}};
            for (auto& p : q){ const float v[9] = {p[0], -0.06f, p[1], 0.57f, 0.67f, 0.13f, 0, 1, 0}; gv.insert(gv.end(), v, v + 9); gi.push_back((uint32_t)gi.size()); }
        }
        { const int an[3] = {3, 3, 3}, ao[3] = {0, 12, 24}; gGroundG = BridgeGL::upload(gv.data(), gv.size() * 4, gi, 36, an, ao, 3); }
    }
}

// ---------- tiny matrix helpers (column-major) ----------
typedef float M4[16];
static void ident(M4 m){ memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1; }
static void mul(M4 o, const M4 a, const M4 b){
    M4 t; for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++){
        float s = 0; for (int k = 0; k < 4; k++) s += a[k*4+r] * b[c*4+k]; t[c*4+r] = s; }
    memcpy(o, t, 64);
}
static void persp(M4 m, float fov, float asp, float n, float f){
    float t = 1.f / tanf(fov / 2); memset(m, 0, 64);
    m[0] = t / asp; m[5] = t; m[10] = (f + n) / (n - f); m[11] = -1; m[14] = 2 * f * n / (n - f);
}
static void lookAt(M4 m, const float* e, const float* c){
    float f[3] = {c[0]-e[0], c[1]-e[1], c[2]-e[2]}; float l = sqrtf(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]);
    for (float& v : f) v /= l;
    float s[3] = {f[1]*0 - f[2]*1, f[2]*0 - f[0]*0, f[0]*1 - f[1]*0};           // f x up(0,1,0)
    l = sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]); for (float& v : s) v /= l;
    float u[3] = {s[1]*f[2]-s[2]*f[1], s[2]*f[0]-s[0]*f[2], s[0]*f[1]-s[1]*f[0]};
    ident(m);
    m[0]=s[0]; m[4]=s[1]; m[8]=s[2];  m[1]=u[0]; m[5]=u[1]; m[9]=u[2];  m[2]=-f[0]; m[6]=-f[1]; m[10]=-f[2];
    m[12] = -(s[0]*e[0]+s[1]*e[1]+s[2]*e[2]); m[13] = -(u[0]*e[0]+u[1]*e[1]+u[2]*e[2]); m[14] = f[0]*e[0]+f[1]*e[1]+f[2]*e[2];
}
static void lookAtU(M4 m, const float* e, const float* c, const float* up){   // general look-at (camera may roll with the car body)
    float f[3] = {c[0]-e[0], c[1]-e[1], c[2]-e[2]}; float l = sqrtf(f[0]*f[0]+f[1]*f[1]+f[2]*f[2]); for (float& v : f) v /= l;
    float s[3] = {f[1]*up[2]-f[2]*up[1], f[2]*up[0]-f[0]*up[2], f[0]*up[1]-f[1]*up[0]}; l = sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]); for (float& v : s) v /= l;
    float u[3] = {s[1]*f[2]-s[2]*f[1], s[2]*f[0]-s[0]*f[2], s[0]*f[1]-s[1]*f[0]};
    ident(m); m[0]=s[0]; m[4]=s[1]; m[8]=s[2]; m[1]=u[0]; m[5]=u[1]; m[9]=u[2]; m[2]=-f[0]; m[6]=-f[1]; m[10]=-f[2];
    m[12] = -(s[0]*e[0]+s[1]*e[1]+s[2]*e[2]); m[13] = -(u[0]*e[0]+u[1]*e[1]+u[2]*e[2]); m[14] = f[0]*e[0]+f[1]*e[1]+f[2]*e[2];
}
static void rotY(M4 m, float a, float tx, float tz){
    ident(m); float c = cosf(a), s = sinf(a); m[0] = c; m[2] = -s; m[8] = s; m[10] = c; m[12] = tx; m[14] = tz;
}

static void drawMesh(GLuint vbo){
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 24, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 24, (void*)12);
}

// ---------- tunnel portals (geometry from tunnel.h): one VBO per material, drawn with the plain lit program ----------
static GLuint gTunVBO[Tunnel::PARTS] = {0}; static int gTunN[Tunnel::PARTS] = {0};
static void tunnelInit(){
    std::vector<float> parts[Tunnel::PARTS]; Tunnel::build(parts);
    for (int i = 0; i < Tunnel::PARTS; i++){
        gTunN[i] = (int)(parts[i].size() / 6); if (!gTunN[i]) continue;
        glGenBuffers(1, &gTunVBO[i]); glBindBuffer(GL_ARRAY_BUFFER, gTunVBO[i]); glBufferData(GL_ARRAY_BUFFER, parts[i].size() * 4, parts[i].data(), GL_STATIC_DRAW);
    }
}
static void tunnelDraw(const float* VP, const float* eye){
    bool decals = false; for (int i = Tunnel::PART_LEAF0; i < Tunnel::PARTS; i++) if (gTunN[i]) decals = true;      // ginkgo road details (leaves, mud, puddles, fruit, posts...)
    if (Tunnel::gP.empty() && Tunnel::gSeg.empty() && !decals) return;
    bool near = decals || !Tunnel::gSeg.empty(); for (const Tunnel::Portal& P : Tunnel::gP){ const float dx = (float)P.x - eye[0], dz = (float)P.z - eye[2]; if (dx*dx + dz*dz < 1500.f * 1500.f) near = true; }
    if (!near) return;
    float I[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    glUseProgram(gProg); glBindVertexArray(0);
    glUniformMatrix4fv(uMVP, 1, GL_FALSE, VP); glUniformMatrix4fv(uModel, 1, GL_FALSE, I); glUniform3fv(uCam, 1, eye);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDepthMask(GL_TRUE);
    for (int i = 0; i < Tunnel::PARTS; i++){
        if (!gTunN[i]) continue;
        glUniform3f(uColor, Tunnel::PART_COL[i][0], Tunnel::PART_COL[i][1], Tunnel::PART_COL[i][2]);
        const bool flat = (i >= Tunnel::PART_LEAF0 && i <= Tunnel::PART_PUDDLE);                                   // flat decals on the tarmac: pulled towards the camera so they never flicker
        if (flat){ glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(i == Tunnel::PART_MUD || i == Tunnel::PART_MUD2 ? -1.f : (i == Tunnel::PART_PUDDLE ? -2.f : -3.f), -2.f); }
        drawMesh(gTunVBO[i]); glDrawArrays(GL_TRIANGLES, 0, gTunN[i]);
        if (flat) glDisable(GL_POLYGON_OFFSET_FILL);
    }
}

// valley-only graphics (distant mountains, grass, houses, fences ...). Must run on the GL thread, once per GL context.
static bool gValleyGfx = false;
static void initValleyGfx(){
    gValleyGfx = true;
    { GrassGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "GrassGL"); loadLog(98);
    { MeadowGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "MeadowGL"); loadLog(98);
    { PetalFallGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "PetalFallGL"); loadLog(98);
    { StonesGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "StonesGL"); loadLog(98);
    { TerrainGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "TerrainGL"); loadLog(98);
    { BeachGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "BeachGL"); loadLog(98);
    if (!(gSkipMask & 1)) VillageGL::init();
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "VillageGL"); loadLog(98);
    if (!(gSkipMask & 2)) NatureFxGL::init();
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "NatureFxGL"); loadLog(98);
    { PondGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "PondGL"); loadLog(98);
    { tunnelInit(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "tunnelInit"); loadLog(98);
    { FenceGL::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "FenceGL"); loadLog(98);
    { PowerLine::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "PowerLine"); loadLog(98);
    { Wetland::init(); CableCar::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "Wetland+CableCar"); loadLog(98);
    { Signals::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "Signals"); loadLog(98);
    { Traffic::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "Traffic"); loadLog(98);
    { RoadSigns::init(); }
    __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "valley gfx: %s done", "RoadSigns"); loadLog(98);
    GrassGL::prefill((float)gCar.x, (float)gCar.z);   // grass round the car is built now
}
extern "C" {
static AAssetManager* gAMgr = nullptr;
// Car selection (lobby > Car). The model is (re)built on the GL thread: initLobbyStage loads the saved one, applyCar() switches later.
static void loadCarModel(AAssetManager* am, int id){
    CarGL::gCarId = id; CarGL::gPendingCar = id; if (id != 0) CarGL::gLowPoly = false;
    if (id == 2){}
    else if (id == 1){ TyreFx::gExBack = 1.22; TyreFx::gExSide = 0.46; TyreFx::gExUp = 0.36; }   // v119c: where the backfire flames leave the tailpipes (Jaguar: mouths x = -2.52, rear axle x = -1.30)
    else { TyreFx::gExBack = 0.70; TyreFx::gExSide = 0.70; TyreFx::gExUp = 0.29; }          // R8 (v126c): mouths x = -2.10 (v129), 0.70 m from the centre line, 0.30 m high; rear axle x = -1.40
    TyreFx::gExBack2 = 0; TyreFx::gExSide2 = 0;   // only the GT-R has a second pair of tailpipes
    if (id == 2){ TyreFx::gExBack = 0.93; TyreFx::gExSide = 0.585; TyreFx::gExUp = 0.27; TyreFx::gExBack2 = 0.885; TyreFx::gExSide2 = 0.723; }   // GT-R Nismo: 4 tailpipes measured in gtr.bin: inner pair z = +-0.585 (mouth x = -2.29), outer pair z = +-0.723 (mouth x = -2.245), rear axle x = -1.40
    if (id == 2){ NightGL::LAMP_X = 2.10f; NightGL::LAMP_Y = 0.62f; NightGL::LAMP_Z = 0.75f; }   // GT-R head-lamp centres
    else if (id == 1){ NightGL::LAMP_X = 1.93f; NightGL::LAMP_Y = 0.60f; NightGL::LAMP_Z = 0.71f; }   // Jaguar head-lamp centres (measured from the lamp meshes)
    else { NightGL::LAMP_X = 2.04f; NightGL::LAMP_Y = 0.595f; NightGL::LAMP_Z = 0.75f; }
    if (id == 2) CarGL::init(readAsset(am, "gtr.bin"), readAsset(am, "gtr_meta.txt"), readAsset(am, "gtr_groups.txt"));
    else if (id == 1) CarGL::init(readAsset(am, "jag.bin"), readAsset(am, "jag_meta.txt"), readAsset(am, "jag_groups.txt"));
    else { CarGL::gLowPoly = (gMap == 4);   // Low Poly Racing: the R8 turns low poly by itself (about 3.8k triangles instead of 12k, smooth shading)
        if (CarGL::gLowPoly) CarGL::init(readAsset(am, "r8lp.bin"), readAsset(am, "r8lp_meta.txt"), readAsset(am, "r8lp_groups.txt"));
        else CarGL::init(readAsset(am, "r8.bin"), readAsset(am, "r8_meta.txt"), readAsset(am, "r8_groups.txt")); }
}
static bool gStage1 = false;   // lobby stage done: shader, sky, night, car are built (the showroom can draw); the rest of the world is built when PLAY is pressed
static void initLobbyStage(AAssetManager* am){
    gAMgr = am;
    const char* vs = "#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec3 n;\n"
        "uniform mat4 uMVP, uModel; out vec3 vn; out vec3 wp;\n"
        "void main(){ vn = mat3(uModel)*n; wp = (uModel*vec4(p,1)).xyz; gl_Position = uMVP*vec4(p,1); }";
    const char* fs = "#version 300 es\nprecision mediump float; in vec3 vn; in vec3 wp;\n"
        "uniform vec3 uColor, uCam; out vec4 o;\n"
        "void main(){ vec3 N = normalize(vn), L = SUNL, V = normalize(uCam-wp);\n"
        " float d = max(dot(N,L),0.0); float s = pow(max(dot(N,normalize(L+V)),0.0), 48.0);\n"
        " vec3 c = uColor*(0.35 + 0.75*d) + vec3(0.35)*s;\n"
        " c = mix(c, vec3(0.70,0.88,0.97), clamp(length(uCam-wp)/3750.0, 0.0, 1.0));\n"
        " o = vec4(c,1); }";
    gProg = glCreateProgram();
    glAttachShader(gProg, compile(GL_VERTEX_SHADER, vs)); glAttachShader(gProg, compile(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(gProg); SunLight::attach(gProg);
    uMVP = glGetUniformLocation(gProg, "uMVP"); uModel = glGetUniformLocation(gProg, "uModel");
    uColor = glGetUniformLocation(gProg, "uColor"); uCam = glGetUniformLocation(gProg, "uCam");
    { gLoadPct = 5; loadLog(5); }
    loadModel(am);
    { const vector<char> ae = readAsset(am, "sky_atlas.etc2"); if (!ae.empty()) SkyGL::setCompressedAtlas((const uint8_t*)ae.data(), ae.size()); }   // v22: compressed sky atlas (if the asset is there Java did not decode the JPEGs)
    SkyGL::init();                                           // sky pictures were handed over by Java (nSkyImg) before this call
    { gLoadPct = 10; loadLog(10); }
    NightGL::init();
    { gLoadPct = 20; loadLog(20); }
    loadCarModel(am, CarGL::gPendingCar);   // HTML car materials + separate wheels (R8 or Jaguar, as chosen in the lobby)
    { gLoadPct = 26; loadLog(26); }
    gStage1 = true;
}
static bool gWorldBuilt = false;   // the valley world (terrain, roads, forest, river, bridges, sea bridge): NOT built when Low Poly Racing is the map (it needs none of it), built on the first frame of any other map
static void buildValleyWorld(AAssetManager* am){
    Road::init();                                            // ring roads + connector (centre lines, meshes, clearance grid)
    { gLoadPct = 32; loadLog(32); }
    Terrain::init(2026u); Tunnel::plan(); Tunnel::planRoad();   // hills + dirt track + mountains: FIXED seed = the same Swiss valley on every launch
    NatureFx::plan();                                        // waterfall site on a mountain flank (before the trees, so none stands in the stream)
    Beach::plan();                                           // beach on the lake shore + boundary fence (needs the terrain; the trees keep off the sand)
    Village::plan();                                         // where the chalets + church stand (before the trees, so they keep clear of the houses)
    Village::planCabins();                                   // lone log cabins on knolls of the meadow
    Village::planHamlets();
    Village::purgeNearAvenue(80.0);                          // no houses anywhere near the ginkgo avenue
    Pond::plan();                                            // shallow ponds on flat low spots of the meadow (after the houses)                                  // farmhouses + small groups of chalets beside the country roads
    { gLoadPct = 40; loadLog(40); }
    Village::planSummit();                                   // hilltop: restaurant + petrol station + big car park (also keeps every tree / flower off the summit)
    Village::gB.clear();   // v483: all buildings removed (houses, cabins, summit restaurant + petrol station)
    Village::planPlaza();    // roadside rest area: petrol pump, parking, bus stop
    Farm::plan();            // crop fields (before grass and trees, so they stay clear)
    { gLoadPct = 46; loadLog(46); }
    Road::finish([](double x, double z){                     // road meshes + puddle dips: the country roads only (no dip within 55 m of a house / cabin / the summit)
        for (const Village::Building& b : Village::gB){ const double dx = x - b.x, dz = z - b.z; if (dx * dx + dz * dz < 55.0 * 55.0) return true; }
        return false; });
    Bridge::init();                                          // bridges first: their asphalt deck is appended to the ring-road mesh that RoadGL uploads below
    Terrain::gOnDeck = [](double x, double z) -> bool { const double s0 = Bridge::gS, t0 = Bridge::gTx, t1 = Bridge::gTz; const bool on = Bridge::lift(x, z) > 0.002; Bridge::gS = s0; Bridge::gTx = t0; Bridge::gTz = t1; return on; };   // river bed carve is skipped on bridge decks
    {   // the old mud / height textures (road_a / road_b, ~10 MB) were never sampled any more: not read from the APK at start-up, not shipped
        const std::vector<char> none;
        RoadGL::init(none, none, none, none, readAsset(am, "road_verge.rgba"));
    }
    { gLoadPct = 58; loadLog(58); }
    StraightMap::gSpruceAsset = readAsset(am, "spruce_card.rgba");   // the one spruce picture (six cards per tree)
    StraightMap::gMapleAsset = readAsset(am, "maple_card.rgba");     // the one yellow-leaf maple picture (six cards per tree)
    StraightMap::gRowanAsset = readAsset(am, "rowan_card.rgba");     // the one rowan picture (six cards per tree)
    TreeGL::initConifers();                                  // pine + spruce forest: mountain slopes, roadsides, foothills (needs Terrain::init)
    { gLoadPct = 64; loadLog(64); }
    BridgeGL::gSoilAsset = readAsset(am, "soil_det.rgba");
        BridgeGL::gGrassAsset = readAsset(am, "grass_det.rgba");
    BridgeGL::init();                                        // river bed (with the hills) + water + bridges (needs the road textures)
    if (TreeGL::gCoDone) TreeGL::snapTrees();
    { gLoadPct = 70; loadLog(70); }
    { gLoadPct = 76; loadLog(76); }
    { gLoadPct = 82; loadLog(82); }
    Bridge::gExtraLift = [](double x, double z){ return std::max({(double)Strait::lift(x, z), (double)Farm::viaLift(x, z), Interchange::lift(x, z)}); }; Strait::gExtraGeom = Interchange::geometry; Strait::init();                                          // v463: bridge to Greenland
    { const vector<char> w = readAsset(am, "sea_water.rgba"); TerrainGL::gSeaImgData.assign(w.begin(), w.end()); }   // 2D sea water image
    { gLoadPct = 87; loadLog(87); }
    { gLoadPct = 88; loadLog(88); }                                       // chalet + church models (2 instanced draw calls)
    { gLoadPct = 92; loadLog(92); }
    AlpineFx::init();                                        // valley fog + summit cloud sheets
    gWorldBuilt = true;
}
static void initWorld(AAssetManager* am){
    if (!gStage1) initLobbyStage(am);
    const bool valley = gMap == 0; gValleyGfx = false;   // only the selected map: the Straight Highway skips the valley-only graphics (the choice is set before nInit)
    // Keep the shared Horizon Valley world initialization even when Low Poly is
    // selected. The earlier combined-load path was slower but stable; skipping
    // it can leave shared world-side systems only partially initialized on some
    // devices. Low Poly still renders its own lightweight scene below.
    if (!gWorldBuilt) buildValleyWorld(am);
    if (!RoadGL::gFbmTex) RoadGL::gFbmTex = RoadGL::makeTexRaw(RoadCull::tileFbm(256), 256, 256, 2.f);
    gLoadPct = 90; loadLog(90);
    TyreFx::init();                                          // skid-mark ring buffer + smoke / dust sprites
    { gLoadPct = 95; loadLog(95); }
    { gLoadPct = 98; loadLog(98); }
    Fence::gGuardVeto = [](double x, double z){                // no guardrail in front of a house: a gap for the driveway
        if (Terrain::onPlaza(x, z, 6.0)) return true;
        for (const Village::Building& b : Village::gB){ if (b.type == Village::PUMP) continue; const double dx = x - b.x, dz = z - b.z; if (dx * dx + dz * dz < 15.0 * 15.0) return true; }
        return false; };
    gCar = CarState(); if (gMap == 4){ lpSpawn(gCar); gBridgeSpawn = false; } else {   Road::startPose(gCar.x, gCar.z, gCar.heading);
    gCar.x = 3050.0; gCar.z = 0.0; gCar.heading = 1.5707963267948966; gBridgeSpawn = true;   // v463g: the game starts on the strait bridge (middle of the main span), facing Greenland
    { double hx, hz, hh; if (hillStartPose(hx, hz, hh)){ gCar.x = hx; gCar.z = hz; gCar.heading = hh; gBridgeSpawn = false; } } }   // match start: on the mountain road
    // Build Low Poly mesh / grass / bird GPU buffers while nInit is still inside its
    // guarded loading phase. Previously this happened lazily in LowPoly::draw() on
    // the first gameplay frame; a bad_alloc there escaped the JNI loader's catch and
    // terminated the whole app on the GL thread.
    if (gMap == 4){ __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "LowPoly init begin"); LowPoly::init(); SkyGL::initLowPoly(); __android_log_print(ANDROID_LOG_INFO, "HD_LOAD", "LowPoly mesh and sky ready"); }
    if (valley) initValleyGfx();   // after every plan above; if the Straight Highway was loaded first, nDraw calls it on the first switch to the valley
    { gLoadPct = 100; loadLog(100); } gLast = chrono::steady_clock::now(); gReady = true;
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nPreMap(JNIEnv*, jclass, jint m){ gMap = m; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSkip(JNIEnv*, jclass, jint m){ gSkipMask = m; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nInitLobby(JNIEnv* env, jclass, jobject amgr){   // GL thread, at start-up: only what the showroom needs (the car), so the lobby is ready in a moment
    if (gStage1 || gReady) return;
    AAssetManager* am = AAssetManager_fromJava(env, amgr);
    try { initLobbyStage(am); } catch (...) { __android_log_print(ANDROID_LOG_ERROR, "HD_LOAD", "LOBBY FAILED"); gInitFail = true; }
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nInit(JNIEnv* env, jclass, jobject amgr){
    if (gReady) return;                                      // already built (never build twice)
    AAssetManager* am = AAssetManager_fromJava(env, amgr);
    try { initWorld(am); } catch (const std::exception& e) { __android_log_print(ANDROID_LOG_ERROR, "HD_LOAD", "FAILED: %s", e.what()); gInitFail = true; } catch (...) { __android_log_print(ANDROID_LOG_ERROR, "HD_LOAD", "FAILED"); gInitFail = true; }   // out of memory etc.: the loading screen offers a restart instead of a crash
}
JNIEXPORT jint JNICALL Java_com_sunny_car_MainActivity_nLoadProgress(JNIEnv*, jclass){ return gInitFail ? -1 : (gReady ? 100 : (int)gLoadPct); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nResize(JNIEnv*, jclass, jint w, jint h){ gW = w; gH = h; glViewport(0, 0, w, h); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nInput(JNIEnv*, jclass, jint m){ gInputMask = m; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nPedals(JNIEnv*, jclass, jfloat t, jfloat b){ Ctrl::gThr = t; Ctrl::gBrk = b; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nAssists(JNIEnv*, jclass, jint abs_, jint tcs_, jint esc_, jfloat thrCurve, jfloat brkCurve){ Tune::absOn = abs_ != 0; Tune::tcsOn = tcs_ != 0; Tune::escOn = esc_ != 0; Tune::throttleCurve = thrCurve < 0.7f ? 0.7 : (thrCurve > 2.5f ? 2.5 : thrCurve); Tune::brakeCurve = brkCurve < 0.7f ? 0.7 : (brkCurve > 2.5f ? 2.5 : brkCurve); }
// driving options (Settings -> Controls): drift assist, steering assist, manual gearbox, road condition (0 dry, 1 wet, 2 snow, 3 ice), brake fade, handbrake strength 0.2..1, counter-steer assist 0..1
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nDriveCfg(JNIEnv*, jclass, jint drift, jint steerAs, jint manual, jint road, jint fade, jfloat hbStr, jfloat counter){
    Tune::driftAssist = drift != 0; Tune::steerAssist = steerAs != 0; Tune::manualBox = manual != 0; Tune::roadCond = road < 0 ? 0 : (road > 3 ? 3 : road); Tune::brakeFadeOn = fade != 0;
    Tune::handbrakeStrength = hbStr < 0.2f ? 0.2 : (hbStr > 1.0f ? 1.0 : hbStr); Tune::counterSteer = counter < 0.f ? 0.0 : (counter > 1.f ? 1.0 : counter);
}
JNIEXPORT jfloat JNICALL Java_com_sunny_car_MainActivity_nNosLevel(JNIEnv*, jclass){ return (jfloat)gCar.nos; }     // N2O tank 0..1 for the button gauge
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nShift(JNIEnv*, jclass, jint dir){ Ctrl::gShiftReq = dir > 0 ? 1 : (dir < 0 ? -1 : 0); }     // manual gearbox: +1 up, -1 down
// development telemetry (Settings -> Controls -> Telemetry overlay): 18 values, see MainActivity.telemetryText()
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTelemetry(JNIEnv* env, jclass, jfloatArray out){
    jfloat v[18] = {0};
    if (gReady){
        const CarState& c = gCar; const double beta = atan2(c.vy - Veh::LB * c.yaw, max(c.speed, 2.5));
        v[0] = (jfloat)(c.speed * 3.6); v[1] = (jfloat)c.rpm; v[2] = (jfloat)c.gear; v[3] = (jfloat)(c.throttle * 100.0); v[4] = (jfloat)(c.brake * 100.0);
        v[5] = (jfloat)(c.steerAngle * 57.29577951308232); v[6] = (jfloat)(beta * 57.29577951308232);
        v[7] = (jfloat)(c.aFr * 57.29577951308232); v[8] = (jfloat)(c.aRr * 57.29577951308232);                       // relaxed front / rear tyre slip angle (deg)
        v[9] = (jfloat)c.latG; v[10] = (jfloat)c.lonG; v[11] = (jfloat)c.muNow;
        v[12] = (jfloat)c.tcsAct; v[13] = (jfloat)c.absAct; v[14] = (jfloat)c.escAct; v[15] = (jfloat)c.brakeTemp; v[16] = (jfloat)c.hb; v[17] = (jfloat)c.rearUse;
    }
    env->SetFloatArrayRegion(out, 0, 18, v);
}
// time of day: 0 morning, 1 noon, 2 afternoon, 3 sunset, 4 dusk, 5 night (glides there smoothly)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nRainRoad(JNIEnv*, jclass, jboolean on){ Weather::rainRoad = on; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTimeOfDay(JNIEnv*, jclass, jint idx){ SkyGL::setTimeOfDay(idx); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSkyImg(JNIEnv* env, jclass, jint id, jint w, jint h, jobject buf){
    const uint8_t* p = (const uint8_t*)env->GetDirectBufferAddress(buf); if (p) SkyGL::setImage(id, w, h, p);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSens(JNIEnv*, jclass, jfloat v){ Ctrl::setSens(v); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nReset(JNIEnv*, jclass){ gResetReq = true; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTeleport(JNIEnv*, jclass, jfloat x, jfloat z){ gTpX = x; gTpZ = z; gTpReq = true; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nWheelMode(JNIEnv*, jclass, jint on){ Ctrl::wheel.setMode(on != 0); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nWheelDown(JNIEnv*, jclass, jfloat a){ Ctrl::wheel.down(a); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nWheelMove(JNIEnv*, jclass, jfloat a){ Ctrl::wheel.move(a); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nWheelUp(JNIEnv*, jclass){ Ctrl::wheel.release(); }
JNIEXPORT jfloat JNICALL Java_com_sunny_car_MainActivity_nWheelRot(JNIEnv*, jclass){ return (jfloat)Ctrl::wheel.rot; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCamDrag(JNIEnv*, jclass, jfloat dx, jfloat dy){ gDragging = true; gDragDX += (int)(dx * 16.f); gDragDY += (int)(dy * 16.f); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCamRelease(JNIEnv*, jclass){ gDragging = false; }
// camera: mode 0..4 (chase, close chase, bonnet, cockpit, dashboard); settings: smoothing 0.3..2, chase distance / height scale 0.6..1.6, cockpit look sensitivity 0.3..2, camera shake on / off
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCamMode(JNIEnv*, jclass, jint m){ const int mx = (CarGL::gCarId == 0 && !CarGL::gLowPoly) ? 4 : 1;   // the low poly R8 has no interior: chase views only
    const int n = m < 0 ? 0 : (m > mx ? mx : m); if (n != gCamMode){ gCamMode = n; gLookYaw = gLookPitch = gCamYaw = gCamPitch = 0.f; gCamIdle = 0.f; } }
JNIEXPORT jint JNICALL Java_com_sunny_car_MainActivity_nCamGetMode(JNIEnv*, jclass){ return gCamMode; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCamSet(JNIEnv*, jclass, jfloat smooth, jfloat dist, jfloat height, jfloat look, jint shake){
    gCamSmooth = smooth < 0.3f ? 0.3f : (smooth > 2.f ? 2.f : smooth); gCamDistK = dist < 0.6f ? 0.6f : (dist > 1.6f ? 1.6f : dist); gCamHeightK = height < 0.6f ? 0.6f : (height > 1.6f ? 1.6f : height);
    gLookSens = look < 0.3f ? 0.3f : (look > 2.f ? 2.f : look); gCamShake = false; (void)shake; }   // v440: camera shake / body movement is always off (steady camera)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSpeedFx(JNIEnv*, jclass, jint on){ gSpeedFx = on != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nBloom(JNIEnv*, jclass, jint on){ gBloomOn = on != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTaau(JNIEnv*, jclass, jint on){ static const float sc[6] = {1.f, 1.f, 0.667f, 0.58f, 0.50f, 0.333f}; const int m = on < 0 ? 0 : (on > 5 ? 5 : on); Post::taaWant = m > 0; Post::taaMax = sc[m]; }   // 0 Off, 1 Native AA, 2 Quality, 3 Balanced, 4 Performance, 5 Ultra Performance   // settings: TAAU (temporal anti-aliasing + upscaling)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nShadows(JNIEnv*, jclass, jint on){ CarGL::gShadowsOn = on != 0; }   // settings: all shadows on / off
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nGfx(JNIEnv*, jclass, jfloat fov, jint tyre, jint nature){ gFov = fov < 0.6f ? 0.6f : (fov > 1.6f ? 1.6f : fov); gTyreFxOn = tyre != 0; NetPlay::gFx = tyre != 0; gNatureFxOn = nature != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSuperSmooth(JNIEnv*, jclass, jint on){ Quality::flat = on != 0; TyreFx::smokeK = on ? 0.2f : 1.f; }   // Super smooth: flat 2D trees, no grass / flowers, ~1/5 of the tyre smoke
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nViewDist(JNIEnv*, jclass, jfloat f){ Quality::viewScale = f < 0.4f ? 0.4f : (f > 2.f ? 2.f : f); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nGrassOff(JNIEnv*, jclass, jint off){ Quality::grassOff = off != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nGrassMode(JNIEnv*, jclass, jint m){ Quality::grassMode = m < 0 ? 0 : (m > 2 ? 2 : m); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nGrassDist(JNIEnv*, jclass, jfloat f){ Quality::grassScale = f < 0.1f ? 0.1f : (f > 1.f ? 1.f : f); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSoilTex(JNIEnv*, jclass, jfloat f){ Quality::soilTex = f < 0.f ? 0.f : (f > 2.f ? 2.f : f); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTexQ(JNIEnv*, jclass, jint q){ Quality::texQ = q < -1 ? -1 : (q > 2 ? 2 : q); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nQuality(JNIEnv*, jclass, jint q){ Quality::level = q < 0 ? 0 : (q > 2 ? 2 : q); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTreeDist(JNIEnv*, jclass, jfloat d, jfloat nearD){ Quality::treeDist = d < 200.f ? 200.f : (d > 6500.f ? 6500.f : d); Quality::bbDist = nearD < 60.f ? 60.f : (nearD > 600.f ? 600.f : nearD); }   // settings: how far trees are drawn (m)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCarColor(JNIEnv*, jclass, jint rgb){ CarGL::hexLin((unsigned)rgb & 0xFFFFFF, CarGL::gBodyCol); CarGL::gBodySet = true; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCarModel(JNIEnv*, jclass, jint id){ CarGL::gPendingCar = id == 2 ? 2 : (id == 1 ? 1 : 0); }   // 0 Audi R8, 1 Jaguar XKR GT2, 2 Nissan GT-R Nismo
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nWing(JNIEnv*, jclass, jint m){ CarGL::gWingMode = m < 0 || m > 3 ? 0 : m; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nLobby(JNIEnv*, jclass, jint on){ gLobby = on != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nRally(JNIEnv*, jclass, jboolean on){ Road::gRally = on; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nDense(JNIEnv*, jclass, jboolean on){ Farm::gDense = on; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nShore(JNIEnv*, jclass, jboolean on){ Farm::gShore = on; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSnowIsle(JNIEnv*, jclass, jboolean on){ Terrain::gSnowIsle = on; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nMap(JNIEnv*, jclass, jint m){ gMap = m; if (m == 4){ lpSpawn(gCar); gBridgeSpawn = false; } if (m == 1){ gCar.z = 2000.0; gCar.x = StraightMap::cx(2000.0); gCar.heading = StraightMap::heading(2000.0); gBridgeSpawn = false; } gResetReq = true; }
// showroom picture drawn by GL behind the car while the lobby is open
static std::vector<uint8_t> gLbPix; static int gLbW = 0, gLbH = 0; static std::atomic<bool> gLbNew{false}; static GLuint gLbTex = 0, gLbProg = 0, gLbVao = 0;
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nLobbyBg(JNIEnv* env, jclass, jint w, jint h, jobject buf){
    const uint8_t* p = (const uint8_t*)env->GetDirectBufferAddress(buf); if (!p) return;
    gLbPix.assign(p, p + (size_t)w * h * 4); gLbW = w; gLbH = h; gLbNew = true;
}
static void lobbyDrawBg(){
    if (gLbNew.exchange(false) && !gLbPix.empty()){
        if (!gLbTex) glGenTextures(1, &gLbTex);
        glBindTexture(GL_TEXTURE_2D, gLbTex); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, gLbW, gLbH, 0, GL_RGBA, GL_UNSIGNED_BYTE, gLbPix.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gLbPix.clear(); gLbPix.shrink_to_fit();
    }
    if (!gLbTex) return;
    if (!gLbProg){
        const char* vs = "#version 300 es\nuniform vec2 uF; out vec2 vT; void main(){ vec2 p = vec2((gl_VertexID & 1) * 2 - 1, (gl_VertexID >> 1) * 2 - 1); gl_Position = vec4(p, 0.0, 1.0); vT = vec2(0.5 + p.x * 0.5 * uF.x, 0.5 - p.y * 0.5 * uF.y); }";
        const char* fs = "#version 300 es\nprecision mediump float; uniform sampler2D uT; in vec2 vT; out vec4 o; void main(){ o = vec4(texture(uT, vT).rgb, 1.0); }";
        GLuint v = glCreateShader(GL_VERTEX_SHADER); glShaderSource(v, 1, &vs, nullptr); glCompileShader(v);
        GLuint f = glCreateShader(GL_FRAGMENT_SHADER); glShaderSource(f, 1, &fs, nullptr); glCompileShader(f);
        gLbProg = glCreateProgram(); glAttachShader(gLbProg, v); glAttachShader(gLbProg, f); glLinkProgram(gLbProg); glGenVertexArrays(1, &gLbVao);
    }
    const float s = max((float)gW / gLbW, (float)gH / gLbH);   // centre-crop like the picture view
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glUseProgram(gLbProg); glUniform2f(glGetUniformLocation(gLbProg, "uF"), gW / (gLbW * s), gH / (gLbH * s));
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gLbTex); glUniform1i(glGetUniformLocation(gLbProg, "uT"), 0);
    glBindVertexArray(gLbVao); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glBindVertexArray(0);
    glEnable(GL_DEPTH_TEST); glClear(GL_DEPTH_BUFFER_BIT);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nTraffic(JNIEnv*, jclass, jint on){ Traffic::gOn = on != 0; }   // settings: traffic on / off
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nPause(JNIEnv*, jclass, jint on){ gPaused = on != 0; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCamCfg(JNIEnv*, jclass, jfloat sens, jint autoReturn, jint invertY){ gCamSens = sens; gCamAuto = autoReturn != 0; gCamInv = invertY != 0; }
// engine / tyre sound inputs: out[0] = rpm, out[1] = throttle 0..1 (dips while the gearbox shifts), out[2] = tyre skid 0..1 (sliding, locking, ABS chatter, wheelspin), out[3] = speed km/h,
//                              out[4] = brake 0..1, out[5] = gear-change flash 0..1 (+ up / - down), out[6] = gear, out[7] = rev limiter 0 / 1, out[8] = water spray 0..1 (tyres in a puddle)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nSound(JNIEnv* env, jclass, jfloatArray out){
    jfloat v[14] = {900.f, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f, 0.f};
    if (gReady){
        const double sp = fabs(gCar.speed);
        v[0] = (jfloat)gCar.rpm; v[3] = (jfloat)(sp * 3.6);
        const double shift = gCar.shiftT > 0 ? 1.0 : 0.0;
        v[1] = (jfloat)(gCar.throttle * (1.0 - 0.75 * shift));                                                       // torque interruption is audible
        const double slide = clampd((max(gCar.drift, gCar.hb) - 0.2) * 1.5, 0.0, 1.0) * clampd(sp / 8.0, 0.0, 1.0);
        const double lockS = max(gCar.lockF, gCar.lockR) * clampd(sp / 6.0, 0.0, 1.0);
        const double absS = gCar.absAct * 0.30 * clampd((sp - 4.0) / 8.0, 0.0, 1.0);
        const double spinS = max(gCar.tcsAct * 0.35, clampd((gCar.rearUse - 0.8) / 0.15, 0.0, 1.0) * gCar.throttle * 0.5) * clampd(sp / 3.0, 0.0, 1.0);
        const double brkS = clampd(gCar.brake, 0.0, 1.0) * clampd((sp - 3.0) / 6.0, 0.0, 1.0);          // braking makes the same tyre sound as drifting
        v[2] = (jfloat)clampd(max(max(max(slide, lockS), max(absS, spinS)), max(brkS, 0.9 * gCar.burn)), 0.0, 1.0);
        v[4] = (jfloat)gCar.brake; v[5] = (jfloat)(shift * (gCar.shiftDir >= 0 ? 1.0 : -1.0)); v[6] = (jfloat)gCar.gear; v[7] = gCar.limiter ? 1.f : 0.f; v[8] = WaterFx::gSplash;
        v[9] = (jfloat)slide; v[10] = gSndLoose; v[11] = gSndWet; v[12] = (jfloat)gCar.absAct;                                                  // v323: drift amount, loose surface, wet surface
    }
    v[13] = (jfloat)(TyreFx::gPopCount & 1023);                                                                                          // backfire pops (counter)
    env->SetFloatArrayRegion(out, 0, 14, v);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nBackfire(JNIEnv*, jclass, jint on){ Tune::backfire = on != 0; }   // settings: exhaust flames + pops
// drift score inputs: out[0] = drift amount 0..1, out[1] = speed km/h (signed, < 0 = reverse), out[2] = rear slip angle in degrees (signed: + / - = which way the tail hangs out),
//                     out[3] = handbrake 0..1
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nDrift(JNIEnv* env, jclass, jfloatArray out){
    jfloat v[4] = {0.f, 0.f, 0.f, 0.f};
    if (gReady){
        const double beta = atan2(gCar.vy - Veh::LB * gCar.yaw, max(gCar.speed, 2.5));
        v[0] = (jfloat)gCar.drift; v[1] = (jfloat)(gCar.speed * 3.6); v[2] = (jfloat)(beta * 57.29577951308232); v[3] = (jfloat)gCar.hb;
    }
    env->SetFloatArrayRegion(out, 0, 4, v);
}
JNIEXPORT jfloat JNICALL Java_com_sunny_car_MainActivity_nSpeed(JNIEnv*, jclass){ return (jfloat)fabs(gCar.speed * 3.6); }

// ---------- minimap data (read by the Java MiniMapView) ----------
// layout: repeated [kind, n, payload...]  kind 0 = ring road (closed), 1 = connector road, 2 = river, 3 = dirt track, 4 = lake (x, z, r),
//         5 = chalets (n x,z pairs), 6 = church (n x,z pairs), 7 = world boundary, (8-11 unused: railway removed),
//         12 = cable car rope, 13 = cable car towers, 14 = cable car stations (south, north), 20 = points of interest (x,z,type triples), 21 = mountain footprints (x,z,rx,rz).  Rings: A, B, D; connectors: C, E; rivers: main + 2 tributaries (one block each)
JNIEXPORT jfloatArray JNICALL Java_com_sunny_car_MainActivity_nMapData(JNIEnv* env, jclass){
    if (!gReady || !gWorldBuilt) return nullptr;             // world not built yet (the GL thread is still in nInit)
    vector<float> o;
    auto curve = [&](const Road::Curve& c, int kind){
        const int cnt = max(8, (int)ceil(c.length() / 8.0)); o.push_back((float)kind); o.push_back((float)(cnt + 1));
        for (int i = 0; i <= cnt; i++){
            const double u = c.open ? min((double)i / cnt, 0.99999) : (double)(i % cnt) / cnt;
            const Road::V3 p = c.getPointAt(u); o.push_back((float)p.x); o.push_back((float)p.z);
        }
    };
    auto laneOf = [](const Road::Curve& c){ return std::max(1, std::min(9, (int)std::lround(c.hw * 2.0 / 3.5))); };   // lanes (3.5 m each): the map draws a road thicker the more lanes it has
    auto seg = [&](double x0, double z0, double x1, double z1, int lanes = 2){   // straight map segment that closes a gap (bridge span / road mouth)
        o.push_back((float)(30 + lanes)); o.push_back(2.f); o.push_back((float)x0); o.push_back((float)z0); o.push_back((float)x1); o.push_back((float)z1); };
    { int ri = 0; for (const Road::Curve& c : Road::gNet.roads){ curve(c, Road::isDirt(ri) ? 3 : 30 + laneOf(c)); ri++; } }
    {   // MAP FIX: some roads stop 35-45 m short of their junction node (the river bridge spans the gap) -> draw the missing piece so the roads are continuous
        const std::vector<Road::EdgeDef>& defs = Road::edgeDefs();
        for (size_t e = 0; e < Road::gNet.roads.size() && e < defs.size(); e++){
            if (Road::isDirt((int)e)) continue;
            const Road::Curve& c = Road::gNet.roads[e];
            const Road::V3 p0 = c.getPointAt(0.0), p1 = c.getPointAt(0.99999);
            const double ax = Road::NODES[defs[e].a][0], az = Road::NODES[defs[e].a][1], bx = Road::NODES[defs[e].b][0], bz = Road::NODES[defs[e].b][1];
            const double ga = std::hypot(p0.x - ax, p0.z - az), gb = std::hypot(p1.x - bx, p1.z - bz);
            if (ga > 1.0 && ga < 120.0) seg(p0.x, p0.z, ax, az, laneOf(c));
            if (gb > 1.0 && gb < 120.0) seg(p1.x, p1.z, bx, bz, laneOf(c));
        }
    }   // the gravel forest road is drawn like the dirt track (own colour), the rest as main roads              // the road web: every road is an open curve, drawn as a main road
    for (const std::vector<float>& L : River::RV_LINES){ const int n = (int)(L.size() / 2); if (n > 1){ o.push_back(2.f); o.push_back((float)n); o.insert(o.end(), L.begin(), L.end()); } }      // main river + the two tributaries
    if (Terrain::TRK.n > 1){ o.push_back(40.f); o.push_back((float)Terrain::TRK.n); for (int i = 0; i < Terrain::TRK.n * 2; i++) o.push_back(Terrain::TRK.pts[i]); }
    {   // MAP FIX 2: any road end that stops 3-30 m short of another road (e.g. the gravel forest road) is joined to it
        const size_t NR = Road::gNet.roads.size();
        for (size_t i = 0; i < NR; i++) for (int e = 0; e < 2; e++){
            const Road::V3 pe = Road::gNet.roads[i].getPointAt(e ? 0.99999 : 0.0);
            double best = 1e18, bx = 0, bz = 0;
            for (size_t j = 0; j < NR; j++){ if (j == i) continue; const Road::Curve& c = Road::gNet.roads[j];
                const int cnt = std::max(8, (int)std::ceil(c.length() / 2.0));
                for (int k = 0; k <= cnt; k++){ const Road::V3 q = c.getPointAt(std::min((double)k / cnt, 0.99999)); const double d = std::hypot(q.x - pe.x, q.z - pe.z); if (d < best){ best = d; bx = q.x; bz = q.z; } } }
            if (best > 3.0 && best < 30.0) seg(pe.x, pe.z, bx, bz, laneOf(Road::gNet.roads[i]));
        }
    }
    if (Terrain::TRK.n > 1){   // MAP FIX: hill road start -> nearest paved road, so it does not begin in mid-air
        const double sx = Terrain::TRK.pts[0], sz = Terrain::TRK.pts[1]; double best = 1e18, bx = 0, bz = 0;
        for (const Road::Curve& c : Road::gNet.roads){ const int cnt = std::max(8, (int)std::ceil(c.length() / 4.0));
            for (int i = 0; i <= cnt; i++){ const Road::V3 q = c.getPointAt(std::min((double)i / cnt, 0.99999)); const double d = std::hypot(q.x - sx, q.z - sz); if (d < best){ best = d; bx = q.x; bz = q.z; } } }
        if (best > 2.0 && best < 200.0){ o.push_back(40.f); o.push_back(2.f); o.push_back((float)sx); o.push_back((float)sz); o.push_back((float)bx); o.push_back((float)bz); }
    }
    if (Terrain::gLake.on){ o.push_back(4.f); o.push_back(1.f); o.push_back((float)Terrain::gLake.x); o.push_back((float)Terrain::gLake.z); o.push_back((float)Terrain::gLake.r); }
    if (Beach::gBoundOk){ o.push_back(7.f); o.push_back(180.f); for (int k = 0; k < 180; k++){ const double a = k * 6.283185307179586 / 180.0, r = Beach::boundR(a); o.push_back((float)(r * cos(a))); o.push_back((float)(r * sin(a))); } }   // world boundary (closed)
    for (int kind = 0; kind < 2; kind++){
        vector<float> q; for (const Village::Building& b : Village::gB) if (b.type == kind){ q.push_back(b.x); q.push_back(b.z); }
        if (!q.empty()){ o.push_back(kind == 0 ? 5.f : 6.f); o.push_back((float)(q.size() / 2)); o.insert(o.end(), q.begin(), q.end()); }
    }
    {   // points of interest [x, z, type] (kind 20) and mountain footprints [x, z, rx, rz] (kind 21)
        vector<float> poi; auto add = [&](double x, double z, int t){ poi.push_back((float)x); poi.push_back((float)z); poi.push_back((float)t); };
        double vx = 0, vz = 0; int vn = 0;
        for (const Village::Building& b : Village::gB){
            if (b.type == Village::CHALET){ vx += b.x; vz += b.z; vn++; }
            else if (b.type == Village::CHURCH) add(b.x, b.z, 2);
            else if (b.type == Village::RESTAURANT) add(b.x, b.z, 3);
            else if (b.type == Village::PETROL) add(b.x, b.z, 4);
            else if (b.type == Village::CABIN) add(b.x, b.z, 12);
        }
        if (vn > 0) add(vx / vn, vz / vn, 1);
        if (Road::gPark[2] > 0.f) add(Road::gPark[0], Road::gPark[1], 5);
        if (Terrain::PEAK.on) add(Terrain::PEAK.x, Terrain::PEAK.z, 6);
        add(Terrain::HILLS[0].x, Terrain::HILLS[0].z, 7); add(Terrain::HILLS[1].x, Terrain::HILLS[1].z, 8);
        if (Terrain::gLake.on) add(Terrain::gLake.x, Terrain::gLake.z, 9);
        for (const Pond::P& pd : Pond::gP) add(pd.x, pd.z, 10);
        for (const Bridge::B& br : Bridge::gBridges) add(br.cx, br.cz, 11);
        for (const Tunnel::Portal& tp : Tunnel::gP) add(tp.x, tp.z, 13);
        if (!River::RV_LINES.empty() && River::RV_LINES[0].size() >= 4){ const std::vector<float>& L = River::RV_LINES[0]; const size_t m = (L.size() / 4) * 2; add(L[m], L[m + 1], 15); }
        if (Terrain::TRK.n > 10){ const int m = Terrain::TRK.n / 2; add(Terrain::TRK.pts[m * 2], Terrain::TRK.pts[m * 2 + 1], 16); }
        if (!poi.empty()){ o.push_back(20.f); o.push_back((float)(poi.size() / 3)); o.insert(o.end(), poi.begin(), poi.end()); }
        vector<float> mt;
        if (Terrain::PEAK.on){ mt.push_back((float)(Terrain::PK_CX - 45.0)); mt.push_back((float)(Terrain::PK_CZ + 40.0)); mt.push_back((float)(Terrain::PK_AX * 1.4)); mt.push_back((float)(Terrain::PK_AZ * 1.4)); }   // v561: the mountain is wider towards the south-west
        for (const Terrain::HillT& h : Terrain::HILLS){ mt.push_back((float)h.x); mt.push_back((float)h.z); mt.push_back((float)h.R); mt.push_back((float)h.R); }
        o.push_back(21.f); o.push_back((float)(mt.size() / 4)); o.insert(o.end(), mt.begin(), mt.end());
    }
    if (std::hypot(CableCar::gB.x - CableCar::gA.x, CableCar::gB.z - CableCar::gA.z) > 10.0){   // cable car: rope, 3 pylons (same fractions as the model), two stations
        const double ax = CableCar::gA.x, az = CableCar::gA.z, bx = CableCar::gB.x, bz = CableCar::gB.z;
        o.push_back(12.f); o.push_back(2.f); o.push_back((float)ax); o.push_back((float)az); o.push_back((float)bx); o.push_back((float)bz);
        o.push_back(13.f); o.push_back(2.f); for (int k = 0; k < 2; k++){ o.push_back((float)CableCar::gTow[k][0]); o.push_back((float)CableCar::gTow[k][1]); }   // the two support towers
        o.push_back(14.f); o.push_back(2.f); o.push_back((float)ax); o.push_back((float)az); o.push_back((float)bx); o.push_back((float)bz);
    }
    jfloatArray a = env->NewFloatArray((jsize)o.size()); env->SetFloatArrayRegion(a, 0, (jsize)o.size(), o.data()); return a;
}

// minimap relief: N x N ground heights over [-half, half] (row = z, col = x)
JNIEXPORT jfloatArray JNICALL Java_com_sunny_car_MainActivity_nMapHeights(JNIEnv* env, jclass, jint N, jfloat half){
    if (!gReady || !gWorldBuilt || N < 8) return nullptr;
    vector<float> o((size_t)N * N);
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++){
        const double x = -half + 2.0 * half * (i + 0.5) / N, z = -half + 2.0 * half * (j + 0.5) / N;
        o[(size_t)j * N + i] = (float)(Terrain::inLattice(x, z) ? Terrain::fieldH(x, z) : Terrain::outerH(x, z));
    }
    jfloatArray a = env->NewFloatArray((jsize)o.size()); env->SetFloatArrayRegion(a, 0, (jsize)o.size(), o.data()); return a;
}
// satellite picture of the world for the minimap (ARGB, row = z, col = x). Read-only, so Java calls it from a background thread.
static void mapSatPaint(int w, int h, double x0, double z0, double x1, double z1, vector<uint32_t>& px){
    vector<MapSat::Dot> t; t.reserve(TreeGL::gTrees.size() + TreeGL::gCo.size());
    for (const auto& q : TreeGL::gTrees) t.push_back({q.x, q.z, 3.0f * q.s});
    for (const auto& q : TreeGL::gCo) t.push_back({q.x, q.z, TreeGL::coCrown(q.sp) * q.s});
    MapSat::paint(w, h, x0, z0, x1, z1, t, px);
}
JNIEXPORT jintArray JNICALL Java_com_sunny_car_MainActivity_nMapSatellite(JNIEnv* env, jclass, jint w, jint h, jfloat x0, jfloat z0, jfloat x1, jfloat z1){
    if (!gReady || !gWorldBuilt || w < 8 || h < 8 || w > 4096 || h > 4096) return nullptr;
    vector<uint32_t> px; mapSatPaint(w, h, x0, z0, x1, z1, px);
    jintArray a = env->NewIntArray((jsize)px.size()); if (a) env->SetIntArrayRegion(a, 0, (jsize)px.size(), (const jint*)px.data()); return a;
}

// local Wi-Fi play: my car for the others, the others' cars for me, and my place in the starting line
static float gNetY = 0.f, gNetPitch = 0.f;
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nNetPose(JNIEnv* env, jclass, jfloatArray out){
    if (!gReady) return;
    const jfloat v[6] = {(jfloat)gCar.x, gNetY, (jfloat)gCar.z, (jfloat)gCar.heading, gNetPitch, (jfloat)gCar.speed}; env->SetFloatArrayRegion(out, 0, 6, v);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nPeers(JNIEnv* env, jclass, jfloatArray in){
    float a[NetPlay::MAXP * NetPlay::STRIDE]; int len = env->GetArrayLength(in); if (len > NetPlay::MAXP * NetPlay::STRIDE) len = NetPlay::MAXP * NetPlay::STRIDE;
    env->GetFloatArrayRegion(in, 0, len, a); NetPlay::set(a, len / NetPlay::STRIDE);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nRaceReset(JNIEnv*, jclass, jint on){ Race::reset(on); }   // friends race: 1 = a new race starts now, 0 = no race
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nRace(JNIEnv* env, jclass, jfloatArray out){ float a[32]; Race::get(a); env->SetFloatArrayRegion(out, 0, 32, a); }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nNetSpawn(JNIEnv*, jclass, jint slot){ NetPlay::gSpawn = slot; }
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nPeerScreen(JNIEnv* env, jclass, jfloatArray out){   // name tags: where each friend's car is on the screen
    float a[NetPlay::MAXP * 4]; NetPlay::getScr(a); env->SetFloatArrayRegion(out, 0, NetPlay::MAXP * 4, a);
}

// car pose for the minimap: out[0] = x, out[1] = z, out[2] = heading (rad, 0 = +Z)
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nCarPose(JNIEnv* env, jclass, jfloatArray out){
    if (!gReady) return;
    const jfloat v[3] = {(jfloat)gCar.x, (jfloat)gCar.z, (jfloat)gCar.heading}; env->SetFloatArrayRegion(out, 0, 3, v);
}


// showroom frame without the world: same camera / turntable maths as the lobby branch of nDraw, using only the car + the picture
static void applyCar(){   // GL thread, start of every frame: a car change from the lobby rebuilds the model
    if (gAMgr && CarGL::gCarId == 0 && CarGL::gPendingCar == 0 && CarGL::gLowPoly != (gMap == 4)) { loadCarModel(gAMgr, 0); if (CarGL::gLowPoly && gCamMode > 1) gCamMode = 1; }   // map changed to / from Low Poly Racing: swap the R8 model (the light one has no interior: chase views only)
    if (gAMgr && CarGL::gPendingCar != CarGL::gCarId){ loadCarModel(gAMgr, CarGL::gPendingCar); if (CarGL::gCarId != 0 && gCamMode > 1) gCamMode = 1; }
}
static void lobbyOnlyFrame(){
    static auto last = chrono::steady_clock::now(); const auto now = chrono::steady_clock::now();
    const float dtf = min(max((float)chrono::duration<double>(now - last).count(), 0.f), 0.1f); last = now;
    const int ddx = gDragDX.exchange(0), ddy = gDragDY.exchange(0); (void)ddy;
    if (ddx){ gCamYaw -= ddx / 16.f * 0.0065f * gCamSens; gCamIdle = 0; }
    if (gDragging) gCamIdle = 0; else gCamIdle += dtf;
    while (gCamYaw >  3.14159265f) gCamYaw -= 6.2831853f;
    while (gCamYaw < -3.14159265f) gCamYaw += 6.2831853f;
    if (!gDragging && gCamIdle > 1.2f) gCamYaw += 0.35f * dtf;
    glClearColor(0.70f, 0.88f, 0.97f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    lobbyDrawBg();
    float lift, midX, midZ; CarGL::lobbyPose(lift, midX, midZ);
    const float DIST = 12.5f, EYE_H = 1.6f, STAGE_H = 0.227f;
    const float iw = gLbW > 0 ? (float)gLbW : 1672.f, ih = gLbH > 0 ? (float)gLbH : 941.f;
    const float sc = max((float)gW / iw, (float)gH / ih), ux = gW / (iw * sc), uy = gH / (ih * sc);
    const float px = 0.f, pz = 0.f;
    M4 L; rotY(L, -0.60f - gCamYaw - 1.5707963f, px, pz);
    L[12] -= L[0] * midX + L[8] * midZ; L[14] -= L[2] * midX + L[10] * midZ; L[13] = lift + STAGE_H;
    const float le[3] = {px, EYE_H, pz + DIST}, lc[3] = {px, EYE_H, pz}, lu[3] = {0.f, 1.f, 0.f};
    M4 LP, LV, LVP; persp(LP, 2.f * atanf(uy / 3.985f), (float)gW / gH, 1.0f, 100.f); lookAtU(LV, le, lc, lu); mul(LVP, LP, LV);
    const float offX = (897.f / 1672.f - 0.5f) * 2.f / ux, offY = (0.5f - 390.f / 941.f) * 2.f / uy;
    for (int c = 0; c < 4; c++){ LVP[c * 4] += offX * LVP[c * 4 + 3]; LVP[c * 4 + 1] += offY * LVP[c * 4 + 3]; }
    SunLight::update(SkyGL::gEnv.sun);
    glUseProgram(gProg); glUniform3fv(uCam, 1, le);
    CarGL::draw(LVP, L, le, gCar, 0.f); glUseProgram(gProg);
}
JNIEXPORT void JNICALL Java_com_sunny_car_MainActivity_nDraw(JNIEnv*, jclass){
    if (gStage1) applyCar();
    if (!gReady){ if (gStage1 && gLobby) lobbyOnlyFrame(); return; }   // world not built yet: the lobby shows the picture + the car only
    if (gMap != 4 && !gWorldBuilt){ buildValleyWorld(gAMgr); gLast = chrono::steady_clock::now(); }   // v92: loaded with Low Poly Racing, now another map: build the valley once
    if (gMap == 0 && !gValleyGfx) initValleyGfx();   // loaded with the Straight Highway selected, then switched to Horizon Valley
    auto now = chrono::steady_clock::now();
    // The game runs on REAL time: however slow the phone draws (even 5 fps) the car moves exactly as far as it would at 60 fps. A long frame is simulated
    // as several equal steps of at most 1/60 s (physics stays stable and accurate); only a stall longer than 0.5 s (app in the background...) is not caught up.
    const double dtReal = min(max(chrono::duration<double>(now - gLast).count(), 0.0), 1.0); gLast = now;
    { static float ck = 1.f; const float tgt = (float)min(1.0, max(0.12, 0.030 / max(dtReal, 0.001))); ck += (tgt - ck) * 0.5f; Quality::cellK = ck; }   // v487: grass / meadow cell budget follows the frame time
    Ctrl::wheel.frame(dtReal);                                             // HTML spring(): the steering wheel self-centres
    Ctrl::build(gIn, gInputMask);                                          // HTML input: pedals, keys, wheel (analog), steerSens 1.8
    static double carGy = 0, gyV = 0, tRoll = 0, ptT = 0, bridgeY = 0, pitchS = 0, airGrip = 1.0, gPrevRide = 0, gGroundVs = 0; static bool gyAir = false, gGroundInit = false;   // follow-the-hills state (kept between steps and frames)
    if (gBridgeSpawn){ gBridgeSpawn = false; bridgeY = Strait::lift(gCar.x, gCar.z); carGy = Terrain::driveH(gCar.x, gCar.z); }   // v463g: start already on the deck (no 40 m jump)
    Road::SurfaceInfo si = {1.15, 0.028, Road::ROAD_SURF};                  // surface under the car (average of the four tyres), used by the renderer below
    const int nSubWant = (int)ceil(dtReal / (1.0 / 60.0) - 1e-9), nSub = gPaused ? 0 : min(60, max(1, nSubWant)); const double dt = nSub > 0 ? (nSubWant > nSub ? 1.0 / 60.0 : dtReal / nSub) : 0.0;   // at most 6 steps per frame: below ~10 fps the game slows down a little instead of spiralling (more steps = more CPU = lower fps)   // settings open = game paused
    for (int sub = 0; sub < nSub; sub++){
    // every tyre reads the surface under ITS OWN contact patch (the model's real wheel positions): tarmac / verge / grass / dirt track.
    // Grip, rolling resistance and ride height are the average of the four; each axle and each side keeps its own grip (partly on the grass = partly less grip, the car is pulled).
    static TyreFx::Contact wc[4]; static double wf[4], wl[4], wb[4]; for (int i = 0; i < 4; i++) wb[i] = 0; si = {1.15, 0.028, Road::ROAD_SURF};
    if (flatMap()){   // straight highway / low poly loop: dry tarmac under all four tyres
        const double sHw = sin(gCar.heading), cHw = cos(gCar.heading);
        for (int i = 0; i < 4; i++){ const double f = CarGL::wC[i][0], l = -CarGL::wC[i][2]; wf[i] = f; wl[i] = l;
            wc[i] = {gCar.x + sHw * f + cHw * l, gCar.z + cHw * f - sHw * l, (gMap == 4 ? 0.0 : StraightMap::hy(gCar.z + cHw * f - sHw * l)) + (double)Road::ROAD_SURF, -1.0, 1.15, 0.028, true, false, false, 0.0}; }
        gSurf.mu = 1.15; gSurf.rr = 0.028; gSurf.muF = -1; gSurf.muR = -1; gSurf.muSide = 0; gSurf.pull = 0;
    } else {
        const double sHw = sin(gCar.heading), cHw = cos(gCar.heading);
        double mu = 0, rr = 0, ry = 0, muFa = 0, muRa = 0, muL = 0, muRt = 0, rrL = 0, rrRt = 0; int nF = 0, nR = 0, nL = 0, nRt = 0;
        for (int i = 0; i < 4; i++){
            const double f = CarGL::wC[i][0], l = -CarGL::wC[i][2]; wf[i] = f; wl[i] = l;
            const float wx = (float)(gCar.x + sHw * f + cHw * l), wz = (float)(gCar.z + cHw * f - sHw * l);
            Road::SurfaceInfo q = Road::surfaceAt(wx, wz); double m = q.mu, r = q.rr; float cl = Road::clearance(wx, wz); bool trk = false;
            if (Village::onPad(wx, wz)){ q = {1.15, 0.028, Road::ROAD_SURF}; m = q.mu; r = q.rr; cl = -1.f; }       // summit car park = tarmac (full grip, no dust)
            if (cl > 1.5f){                                             // packed dirt track: more grip than grass, less than tarmac
                Terrain::trackQ(wx, wz);
                if (Terrain::tkD < 3.4){ const double k = 1 - River::sstep(2.1, 3.4, Terrain::tkD); m = m * (1 - k) + 1.05 * k; r = r * (1 - k) + 0.032 * k; trk = k > 0.5; }
            }
            if (Quality::level == 0) q.water = 0.0;                    // Low graphics: no road puddles (they are not drawn either)
            { const double pw = Pond::waterAt(wx, wz); if (pw > q.water) q.water = pw; }                        // meadow pond under this tyre
            if (q.water > 0.0){                                         // standing water in a puddle dip: less grip (aquaplaning grows with speed) + the drag of pushing through it
                const double hyd = 0.14 + 0.22 * clampd(fabs(gCar.speed) / 45.0, 0.0, 1.0); m *= 1.0 - q.water * hyd; r += 0.040 * q.water; }
            mu += m; rr += r; ry += q.rideY + q.bank; wb[i] = q.bank;
            if (f > 0){ muFa += m; nF++; } else { muRa += m; nR++; }
            if (l > 0){ muL += m; rrL += r; nL++; } else { muRt += m; rrRt += r; nRt++; }
            wc[i] = {(double)wx, (double)wz, Terrain::driveH(wx, wz) + Road::ROAD_SURF - q.dip + q.bank, (double)cl, m, r, cl < -0.15f, trk, false, q.water};
        }
        si.mu = mu / 4; si.rr = rr / 4; si.rideY = ry / 4;
        gSurf.mu = si.mu; gSurf.rr = si.rr; gSurf.muF = nF ? muFa / nF : -1; gSurf.muR = nR ? muRa / nR : -1;
        if (nL && nRt){ const double a = muL / nL, b = muRt / nRt; gSurf.muSide = (a - b) / (a + b); gSurf.pull = rrL / nL - rrRt / nRt; } else { gSurf.muSide = 0; gSurf.pull = 0; }
    }
    // 4 wheels sample the hills: ride height, pitch, roll and the pull of gravity come from where the tyres really are (HTML "vehicle dynamics")
    double terrG = 0, tRollT = 0, gRide = 0;
    if (gMap == 0 || flatMap()) {
        const double sH = sin(gCar.heading), cH = cos(gCar.heading), A = 1.4, B = 0.85;
        auto hw = [&](double f, double l){ return gMap == 4 ? 0.0 : gMap == 1 ? StraightMap::hy(gCar.z + cH * f - sH * l) : Terrain::driveH(gCar.x + sH * f + cH * l, gCar.z + cH * f - sH * l); };      // f = metres forward, l = metres to the LEFT
        const double hFL = hw(A, B), hFR = hw(A, -B), hRL = hw(-A, B), hRR = hw(-A, -B);
        const double hF = (hFL + hFR) / 2, hR = (hRL + hRR) / 2, hLf = (hFL + hRL) / 2, hRt = (hFR + hRR) / 2, avg = (hF + hR) / 2;
        const double g = (hF - hR) / (2 * A); double sl = (hLf - hRt) / (2 * B);                  // slope along the car (+ = uphill) and across it (+ = left side higher)
        const double lift = max(0.0, max(max(hFL - (avg + A*g + B*sl), hFR - (avg + A*g - B*sl)), max(hRL - (avg - A*g + B*sl), hRR - (avg - A*g - B*sl))));   // no tyre may sink into the ground
        { double bL = 0, bR = 0; int nBl = 0, nBr = 0; if (gMap == 0) for (int i = 0; i < 4; i++){ if (wl[i] > 0){ bL += wb[i]; nBl++; } else { bR += wb[i]; nBr++; } }
          if (nBl && nBr) sl += (bL / nBl - bR / nBr) / (2 * B); }                      // banked bend: the body leans with the tilted road
        gRide = avg + lift; terrG = g; tRollT = atan(sl);
    }
    // bridge deck under the tyres: height + slope along the car (HTML carGroundH / bridgeLift); gravity pulls on the slope
    double bhAvg = 0, bridgeG = 0;
    if (gMap == 0 || flatMap()) {
        const double sH0 = sin(gCar.heading), cH0 = cos(gCar.heading), A = 1.4;
        const double hF = flatMap() ? 0.0 : Bridge::lift(gCar.x + sH0 * A, gCar.z + cH0 * A), hR = flatMap() ? 0.0 : Bridge::lift(gCar.x - sH0 * A, gCar.z - cH0 * A);
        bridgeG = (hF - hR) / (2 * A); bhAvg = (hF + hR) / 2;
        const double gT = (gyAir ? 0 : terrG) + bridgeG, sn = gT / sqrt(1 + gT * gT); gCar.slope += (sn - gCar.slope) * (1 - exp(-10 * dt));
        bridgeY += (bhAvg - bridgeY) * (1 - exp(-(bhAvg > 0.002 || bridgeY > 0.002 ? 45 : 10) * dt));
        const double pt = gyAir ? clampd(atan2(gyV, max(fabs(gCar.speed), 4.0)), -0.55, 0.55) : atan(bridgeG + terrG);
        ptT = pt; pitchS += (pt - pitchS) * (1 - exp(-12 * dt));
    }
    {   // follow the hills: stuck to the ground on slopes, but flies off steep drops and crests and lands again
        const double idt = max(dt, 0.001);
        // vertical speed of the GROUND under the car (smoothed), kept up to date also while airborne: a steep slope moves down / up at 20-40 m/s and the car has to
        // leave and land relative to THAT, not relative to zero. (Landing used to reset gyV to 0 while the ground still fell away at ~30 m/s -> the very next frame
        // counted as "ground dropped away" again -> the car hopped / bounced all the way down a steep hill. Also: tiny terrain facets at 100+ km/h are absorbed by
        // the suspension and no longer launch the car, and gyV is clamped so a seam in the ground height cannot throw the car into the sky.)
        if (!gGroundInit){ gPrevRide = gRide; gGroundVs = 0; gGroundInit = true; }
        const double gvNow = (gRide - gPrevRide) / idt; gPrevRide = gRide; gGroundVs += (clampd(gvNow, -60.0, 60.0) - gGroundVs) * (1 - exp(-25 * dt));
        if (!gyAir){
            const double vg = (gRide - carGy) / idt;
            if (gCar.speed > 4 && vg < gyV - 18 * dt - 4.5) gyAir = true;
            else { gyV += (vg - gyV) * (1 - exp(-25 * dt)); gyV = clampd(gyV, -45.0, 25.0); carGy = gRide; }
        }
        if (gyAir){
            gyV -= 18 * dt; carGy += gyV * dt;
            if (carGy <= gRide){ carGy = gRide; gyAir = false; const double imp = std::max(0.0, gGroundVs - gyV); gCar.landImpact = imp;   // fall speed RELATIVE to the ground: drives the suspension crash, the bounce and the dust (car_render.h, tyre_fx.h)
                if (imp > 8) gCar.speed *= 1.0 - std::min(0.06, (imp - 8) * 0.004);   // a soft penalty that grows with the impact (max 6 %)
                gyV = clampd(gGroundVs, -35.0, 12.0); }   // landing penalty by the speed RELATIVE to the ground
        }
        tRoll += ((gyAir ? 0 : tRollT) - tRoll) * (1 - exp(-16 * dt));
    }
    if (NetPlay::gSpawn > 0 && !gResetReq && !gTpReq){   // friends' game: everyone starts together in one open place, each in an own spot (after the map's own reset)
        const int k = NetPlay::gSpawn - 1; NetPlay::gSpawn = 0; Ctrl::reset(gCar);
        if (gMap == 1){ const double z = 2000.0 - 12.0 * k, h = StraightMap::heading(z), side = -1.9;   // highway: one behind the other in the same lane (slot 0 = host in front, 12 m between cars)
            gCar.z = z - sin(h) * side; gCar.x = StraightMap::cx(z) + cos(h) * side; gCar.heading = h; gBridgeSpawn = false; }
        else if (gMap == 4){ double x, z, h; LowPoly::pose(-14.0 - 8.0 * (k / 2), (k & 1) ? 2.6 : -2.6, x, z, h); gCar.x = x; gCar.z = z; gCar.heading = h; gBridgeSpawn = false; }   // low poly loop: two columns behind the line
        else { gCar.x = 3050.0; gCar.z = -10.0 + 4.0 * k; gCar.heading = 1.5707963267948966; gBridgeSpawn = true; }   // valley: side by side on the wide strait bridge (deck 26 m)
    }
    if (gTpReq){ gTpReq = false; gCar.x = gTpX; gCar.z = gTpZ; gResetReq = true; gTpGo = true; }   // map pin: jump to the pin, the reset below snaps the car to the nearest road
    if (gResetReq){   // HTML resetCar(): nearest road point, everything at rest
        gResetReq = false; const bool tpGo = gTpGo; gTpGo = false; const double rsx = gCar.x, rsz = gCar.z, rsh = gCar.heading; { double hx, hz, hh; const bool onHill = hillNearestPose(gCar.x, gCar.z, gCar.heading, hx, hz, hh); Ctrl::reset(gCar); if (onHill){ gCar.x = hx; gCar.z = hz; gCar.heading = hh; }
            if (rsx > 1300.0 && (!tpGo || rsx > 2880.0 || std::fabs(rsz) < 60.0)){ gCar.x = std::min(rsx, 4560.0); gCar.z = 0.0; gCar.heading = cos(rsh - 1.5707963267948966) >= 0 ? 1.5707963267948966 : -1.5707963267948966; gBridgeSpawn = true; } }   // v463g: reset on the bridge / Greenland = stay there, centred, along the road
        if (tpGo && gMap == 0){   // v566: map pin = go exactly there when it is dry land and far from a road; otherwise the car stands on the nearest road
            const bool bridgeSnap = rsx > 1300.0 && (rsx > 2880.0 || std::fabs(rsz) < 60.0);
            const double dpx = rsx - gCar.x, dpz = rsz - gCar.z;
            bool land = false;
            if (rsx > 4300.0) land = std::hypot((rsx - 5047.0) / 675.0, rsz / 828.0) < 0.85;
            else if (rsx < 2800.0) land = Terrain::seaD(rsx, rsz) < -60.0 && Terrain::coastDist(rsx, rsz) < -60.0 && Terrain::lakeDn(rsx, rsz) > 1.15 && std::fabs(River::riverSd(rsx, rsz)) > 30.0;
            if (!bridgeSnap && land && std::hypot(dpx, dpz) > 30.0){ gCar.x = rsx; gCar.z = rsz; }
        }
        if (gMap == 4){ double x, z, h; LowPoly::nearestPose(rsx, rsz, x, z, h); if (hypot(rsx, rsz) > 3000.0) LowPoly::startPose(x, z, h); gCar.x = x; gCar.z = z; gCar.heading = h; gBridgeSpawn = false; }
        if (gMap == 1){ if (gCar.z < 500.0 || gCar.z > 9000.0) gCar.z = 2000.0; gCar.x = StraightMap::cx(gCar.z); gCar.heading = StraightMap::heading(gCar.z); gBridgeSpawn = false; }
        carGy = 0; gyV = 0; gyAir = false; airGrip = 1.0; gGroundInit = false; gGroundVs = 0; bridgeY = 0; pitchS = 0; ptT = 0; tRoll = 0;
        CarGL::suspRoll = CarGL::suspRollV = CarGL::suspPitch = CarGL::suspPitchV = CarGL::suspHeave = CarGL::suspHeaveV = 0; CarGL::resetWheels(); TyreFx::reset();
    }
    if (dt > 0 && gMap != 4) TreeGL::updateFx(dt, &gCar);                            // swinging trees + falling needles
    // airborne (flew off a crest / drop): the tyres touch nothing, so steering, braking and drive have almost no effect until the car lands.
    // The grip scale eases down fast and comes back over ~0.2 s after touchdown (no snap on landing).
    airGrip += ((gyAir ? 0.05 : 1.0) - airGrip) * (1 - exp(-dt * (gyAir ? 25.0 : 9.0)));
    Surface gSurfStep = gSurf; if (airGrip < 0.999){ gSurfStep.mu *= airGrip; gSurfStep.rr *= airGrip; if (gSurfStep.muF > 0) gSurfStep.muF *= airGrip; if (gSurfStep.muR > 0) gSurfStep.muR *= airGrip; }
    if (dt > 0){ Veh::step(gCar, gIn, gSurfStep, dt); gIn.shift = 0; CarGL::update(gCar, dt, gyAir, pitchS, ptT, tRoll, tRollT); }   // (a manual shift pulse is used by the first sub-step only)
    { float lo = 0.f, wa = 0.f; for (int i = 0; i < 4; i++){ lo += (!wc[i].onRoad || wc[i].onTrack) ? 0.25f : 0.f; wa += wc[i].water > 0.02 ? 0.25f : 0.f; }
      gSndLoose = std::max(lo, Tune::roadCond == 2 ? 0.7f : 0.f); gSndWet = std::max(wa, Tune::roadCond == 1 ? 1.f : (Tune::roadCond == 3 ? 0.5f : 0.f)); }
    { for (int i = 0; i < 4; i++) wc[i].onDeck = bridgeY > 0.002; TyreFx::Contact fx[4]; bool wet = false;
      for (int i = 0; i < 4; i++){ fx[i] = wc[i];                                          // wheels in the river: spray at the water surface
          if (gMap == 0 && !wc[i].onDeck && !gyAir && Terrain::driveH(wc[i].x, wc[i].z) < River::WATER_Y - 0.05){ fx[i].y = River::WATER_Y; fx[i].water = 1.0; fx[i].onRoad = true; fx[i].onTrack = false; wet = true; } }
      if (wet){ RiverLife::wake((float)gCar.x, (float)gCar.z, (float)gCar.heading, (float)gCar.speed); gCar.speed *= std::max(0.0, 1.0 - 0.35 * dt); }   // + water drag
      TyreFx::update(gCar, dt, fx, wf, wl, gyAir); gCar.landImpact = 0; }   // skid marks / smoke / dust from the real slip + surface of every tyre
    NightGL::update(dt);   // + suspension springs, wheel roll / steer, brake light
    NetPlay::collide(gCar, dt);                                  // friends' cars are solid: no driving through each other
    if (gMap == 4){ LowPoly::collide(gCar, dt); Race::update(dt, gCar.x, gCar.z); } else if (gMap == 1) StraightMap::collide(gCar, dt); else {
    Fence::update(gCar, dt);                                     // posts / ropes are knocked over, lamp poles are solid (HTML fencePosts + lampCollide)
    Village::collide(gCar);                                      // the houses are solid
    StoneWall::collide(gCar);                                    // mountain road: stone wall + fallen rocks
    TreeGL::collide(gCar);                                       // pine / spruce trunks are solid; a hit makes the tree swing and shakes needles loose
    CableCar::collide(gCar);                                     // station halls + support towers are solid
    Tunnel::collide(gCar);                                       // invisible wall in front of the tunnel mouths at the ends of the dirt track
    Bridge::collide(gCar);                                       // rails, bridge mouth, river walls
    Beach::collide(gCar);                                        // beach: the shallows are the limit, props + pier + lifeguard tower are solid
    if (dt > 0 && Farm::viaUpdate(gCar.x, gCar.z)) Fence::bounceOff(gCar, gCar.x > Farm::VX ? -1.0 : 1.0, 0.0, 0.25, 0.30);   // viaduct parapet
    if (dt > 0 && gMap == 0) Interchange::step(gCar);
    if (dt > 0 && !Strait::step(gCar)) Beach::edge(gCar, dt);                           // world boundary (the red / white fence): smooth slow-down, then a clean bounce - no more teleport / half-speed wall
    }

    }   // end of the simulation steps

    Weather::update((float)dtReal);
    SkyGL::stepTod((float)dtReal);                                                // time of day -> sun / moon / sky colours
    NightGL::target = SkyGL::gEnv.night;                                          // darkening + headlights follow how dark the sky is
    AlpineFx::update();                                                           // fog / cloud / alpenglow amounts for this time of day
    Weather::sun = SkyGL::warmK();                                                // golden light when the sun is low
    memcpy(Weather::sunDir, SkyGL::gEnv.sun, sizeof(float) * 3);
    memcpy(WaterEnv::hor, SkyGL::gEnv.hor, 12); memcpy(WaterEnv::mid, SkyGL::gEnv.mid, 12); memcpy(WaterEnv::zen, SkyGL::gEnv.zen, 12);   // water mirrors the live sky
    memcpy(WaterEnv::sun, SkyGL::gEnv.sun, 12); WaterEnv::warm = SkyGL::warmK();
    SunLight::update(SkyGL::gEnv.sun);                                            // every lit surface follows the real sun
    { const SkyGL::BloomFx bf = SkyGL::bloomFx(SkyGL::gTod);                   // every time of day has its own bloom + beam strength
      memcpy(Post::bTint, bf.tint, 12); Post::bThr = bf.thr; Post::bGain = bf.gain; Post::bSoft = bf.soft; Post::bRad = bf.rad;
      if (gMap == 1){   // Straight Highway: realistic lens glare - catches the sun, sky, yellow centre line, white kerbs, metal fence glints, brake / N2O flames; dark tarmac and shadows stay clean
          Post::bThr = std::max(0.40f, bf.thr - 0.20f); Post::bGain = bf.gain * 1.30f; Post::bSoft = bf.soft * 1.20f; Post::bRad = bf.rad * 1.15f;
          for (int i = 0; i < 3; i++) Post::bTint[i] = 0.5f * (Post::bTint[i] + 1.0f) + (i == 0 ? 0.04f : (i == 2 ? -0.03f : 0.f)); }   // tint pulled towards neutral white with a hint of warmth
      Post::rays = (Quality::level == 2 && !Post::liteFx) ? 1.15f * bf.ray : 0.f; }   // god rays: High only
    const bool lowPolyMap = (gMap == 4);
    Post::wantShadow = !lowPolyMap && CarGL::gShadowsOn && Quality::level > 0 && !Quality::flat && !Post::autoNoShadow;   // Low Poly has no shadow pass: do not allocate a full-screen depth texture for it
    Post::rays = lowPolyMap ? 0.f : Post::rays;
    Post::taaCapNow = Post::taaWant && !Post::taaFailed && !gLobby && !lowPolyMap;   // TAAU buffers are not used on the low-memory Low Poly map
    Post::wantDepth = !lowPolyMap && (Post::rays > 0.f || Post::wantShadow || Post::taaCapNow);
    Post::bloomQ = Quality::level; Post::lowFloor = (gMap == 1 || lowPolyMap) ? 0.50f : 0.70f;
    Post::bloom = (lowPolyMap || !gBloomOn || Post::liteFx) ? 0.f : (Quality::level == 0 ? 0.65f : (Quality::level == 2 ? 0.85f : 0.75f)); if (gMap == 1) Post::bloom *= 1.25f;
    // Low Poly is deliberately rendered directly to the screen. It has no shadow,
    // TAAU or bloom pass, so allocating the full-resolution post FBO/depth/bloom
    // chain here only wastes GPU memory on entry-level Android devices.
    if (!lowPolyMap) Post::adapt(gPaused ? 0.0 : dtReal);
    const bool postOn = (!gLobby && !lowPolyMap) ? Post::begin(gW, gH, true) : false;
    Post::taaFrame(postOn && Post::taaCapNow);
    Post::ao = (Post::taaOn && gCamMode < 2 && Quality::level >= 1 && !Quality::flat) ? 1.f : 0.f;   // ambient occlusion rides on the TAAU depth buffer (Normal + High)                    // TAAU: this frame's sub-pixel camera shift (0 when TAAU is off)
    glClearColor(0.70f, 0.88f, 0.97f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glUseProgram(gProg);

    float h = (float)gCar.heading, fx = sinf(h), fz = cosf(h);
    const float baseY = (float)(carGy + bridgeY);                // the camera rides on the hills with the car
    M4 Mdl;
    // chassis matrix (computed first: the cockpit cameras are attached to it). Car model nose is +X, game heading 0 = +Z  ->  rotation (heading - 90 deg)
    rotY(Mdl, h - 1.5707963f, (float)gCar.x, (float)gCar.z);
    {   // pitch along the bridge arch / hill (about the model Z axis) and roll with the cross slope (about the nose axis): M = Ry * Rz(pitch) * Rx(roll)
        const float cp = (float)cos(pitchS - CarGL::suspPitch), sp = (float)sin(pitchS - CarGL::suspPitch), cr = (float)cos(tRoll + CarGL::suspRoll), sr = (float)sin(tRoll + CarGL::suspRoll);   // slope + suspension (HTML car.rotation.x / .z)
        const float c = Mdl[0], s_ = -Mdl[2];                    // cos / sin of the heading rotation (Mdl[0] = c, Mdl[2] = -s)
        Mdl[0] = c * cp;                 Mdl[1] = sp;       Mdl[2] = -s_ * cp;
        Mdl[4] = -c * cr * sp + s_ * sr; Mdl[5] = cr * cp;  Mdl[6] = s_ * cr * sp + c * sr;
        Mdl[8] = c * sr * sp + s_ * cr;  Mdl[9] = -sr * cp; Mdl[10] = -s_ * sr * sp + c * cr;
    }
    Mdl[13] = (float)(si.rideY + bridgeY + carGy + CarGL::suspHeave);               // tyres rest on the road / bridge deck / hill (sink to the grass off-road)
    gNetY = Mdl[13]; gNetPitch = (float)pitchS;

    // ---------------------------------------------------------------------------------------------------------------
    //  CAMERA SYSTEM. mode 0 chase, 1 close chase, 2 bonnet, 3 cockpit, 4 dashboard.
    //  Chase cameras orbit a point just ahead of the car (finger drag = orbit, glides back after 2 s). Cockpit cameras are fixed to the chassis
    //  at the driver's eye (finger drag = look around, limited, returns to forward). All smoothing is frame-rate independent (exp(-k dt)).
    // ---------------------------------------------------------------------------------------------------------------
    const float dtf = (float)dtReal; const bool cabCam = gCamMode >= 2;
    {
        const int ddx = gDragDX.exchange(0), ddy = gDragDY.exchange(0);
        const float invY = gCamInv ? -1.f : 1.f;
        if (cabCam){   // look around inside the car: drag right = look right, drag up = look up; never past realistic head limits
            if (ddx || ddy){ gLookYaw += ddx / 16.f * 0.0042f * gCamSens * gLookSens; gLookPitch -= ddy / 16.f * 0.0032f * gCamSens * gLookSens * invY; gCamIdle = 0; }
            gLookYaw = min(max(gLookYaw, -1.9f), 1.9f); gLookPitch = min(max(gLookPitch, -0.45f), 0.55f);
            if (gDragging) gCamIdle = 0; else gCamIdle += dtf;
            if (gCamAuto && gCamIdle > 1.2f){ const float k = 1.f - expf(-5.0f * dtf); gLookYaw -= gLookYaw * k; gLookPitch -= gLookPitch * k; }
        } else {
            if (ddx || ddy){ gCamYaw -= ddx / 16.f * 0.0065f * gCamSens; gCamPitch += ddy / 16.f * 0.0045f * gCamSens * invY; gCamIdle = 0; }
            gCamPitch = min(max(gCamPitch, -0.20f), 1.20f);
            if (gDragging) gCamIdle = 0; else gCamIdle += dtf;
            while (gCamYaw >  3.14159265f) gCamYaw -= 6.2831853f;
            while (gCamYaw < -3.14159265f) gCamYaw += 6.2831853f;
            if (gLobby){   // lobby turntable: the camera circles the car by itself (a finger drag takes over, it carries on 1.2 s after you let go)
                gCamPitch = 0.f;   // side-to-side only
                if (!gDragging && gCamIdle > 1.2f) gCamYaw += 0.35f * dtf;
            } else if (gCamAuto && gCamIdle > 2.0f){ const float k = 1.f - expf(-3.0f * dtf); gCamYaw -= gCamYaw * k; gCamPitch -= gCamPitch * k; }
        }
    }
    // smoothed driving signals: smoothed heading (camera lag), acceleration / braking, cornering
    if (!gYawInit){ gYawS = h; gYawInit = true; }
    if (gResetReq || fabsf(atan2f(sinf(h - gYawS), cosf(h - gYawS))) > 2.6f) gYawS = h;     // reset / teleport: no swing round the car
    { const float spd0 = (float)fabs(gCar.speed), slip0 = (float)fabs(gCar.vy) / max(spd0, 6.f);
      const float dTgt = min(1.f, max(0.f, (slip0 - 0.12f) / 0.30f)) * min(1.f, max(0.f, (spd0 - 7.f) / 9.f));
      gDrift2 += (dTgt - gDrift2) * (1.f - expf(-4.f * dtf));
      const float d = atan2f(sinf(h - gYawS), cosf(h - gYawS)); gYawS += d * (1.f - expf(-(9.f / gCamSmooth) * (1.f - 0.55f * gDrift2) * dtf)); }   // drifting: the camera follows slower, so the car turns side-on like an arcade racer
    { const float lon = (float)clampd(gCar.lonG, -1.2, 1.2), lat = (float)clampd(gCar.yaw * gCar.speed / 9.81, -1.5, 1.5);   // lat: + = cornering to the left
      gLonS += (lon - gLonS) * (1.f - expf(-3.5f * dtf)); gLatS += (lat - gLatS) * (1.f - expf(-3.5f * dtf)); }
    { const float t = (float)clampd(gCar.steerAngle * CarGL::WHEEL_RATIO, -CarGL::WHEEL_MAX, CarGL::WHEEL_MAX); gWheelRad += (t - gWheelRad) * (1.f - expf(-32.f * dtf)); }   // steering wheel follows the real steering angle
    { const float spd = (float)fabs(gCar.speed), x = min(1.f, max(0.f, (spd - 14.f) / 56.f)), tgt = x * x * (3.f - 2.f * x);
      gCamBack += (tgt - gCamBack) * (1.f - expf(-1.2f * dtf)); }
    float eye[3], ctr[3], upv[3] = {0.f, 1.f, 0.f}, eyeL[3] = {0, 0, 0}, ctrL[3] = {1, 0, 0}, upL[3] = {0, 1, 0};   // *L = chassis-local (cockpit pass)
    float nearP = 2.5f, fovBase = gFov;
    if (!cabCam){
        const bool close = gCamMode == 1 || gLobby;
        const float dBase = (close ? 6.0f : 9.5f) * gCamDistK, hBase = (close ? 1.05f : 1.7f) * gCamHeightK, ctrUp = close ? 0.75f : 0.9f;
        const float kAhead = 0.5f * (1.f + cosf(gCamYaw));           // 1 behind the car ... 0 in front of it: the look-at point slides back onto the car
        const float lean = (gCamShake ? 1.f : 0.f) * gLatS * (close ? 0.30f : 0.45f);   // cornering lean: the camera looks a little into the turn
        const float ya = gYawS + gCamYaw, lx = cosf(ya), lz = -sinf(ya);              // (lx, lz) = to the left of the camera heading
        ctr[0] = (float)gCar.x + fx * (close ? 1.2f : 2.0f) * kAhead + lx * lean; ctr[1] = baseY + ctrUp; ctr[2] = (float)gCar.z + fz * (close ? 1.2f : 2.0f) * kAhead + lz * lean;
        const float e0 = atan2f(hBase, dBase), el = e0 + gCamPitch - 0.025f * gLonS, dist0 = sqrtf(dBase * dBase + hBase * hBase);
        // the faster the car, the further (up to +40 %) and slightly higher the camera sits; accelerating pulls it back, braking brings it closer
        { const float thrT = gPaused ? 0.f : min(1.f, max(0.f, (float)gCar.throttle)); gThrBack += (thrT - gThrBack) * (1.f - expf(-(thrT > gThrBack ? 3.0f : 0.8f) * dtf)); }   // quick pull-back on the gas, slow return when released
        { const float brT = gPaused ? 0.f : min(1.f, max(0.f, (float)gCar.brake)) * min(1.f, max(0.f, ((float)fabs(gCar.speed) - 2.f) / 6.f)); gBrkIn += (brT - gBrkIn) * (1.f - expf(-(brT > gBrkIn ? 5.0f : 1.5f) * dtf)); }   // quick zoom-in on the brake, eases back when released
        const float dist = dist0 * (1.f + 0.10f * gCamBack + 0.04f * gDrift2) * (1.f + 0.03f * gLonS) * (1.f + 0.15f * gThrBack) * (1.f - 0.12f * gBrkIn);   // faster = further back (up to +50 %), a drift pulls back a little more, launch pulls back, braking comes closer
        eye[0] = ctr[0] - sinf(ya) * cosf(el) * dist; eye[1] = ctr[1] + sinf(el) * dist * (1.f + 0.03f * gCamBack); eye[2] = ctr[2] - cosf(ya) * cosf(el) * dist;
        // collision: trees (existing query), terrain / bridge deck along the line, houses. Pull in fast, restore slowly.
        float tgt = 1.f;
        const bool flatMap = ::flatMap();   // straight highway: flat ground; the valley's hills / trees / houses must not move the camera
        if (!flatMap){ const float bd = TreeGL::camBlock(ctr, eye); if (bd >= 0.f) tgt = min(1.f, max(0.6f, (bd - 0.9f) / dist)); }
        float liftN = 0.f;   // terrain: lift the camera over the hill instead of dragging it into the car
        for (int i = 1; !flatMap && i <= 16; i++){
            const float t = i / 16.f, px = ctr[0] + (eye[0] - ctr[0]) * t, py = ctr[1] + (eye[1] - ctr[1]) * t, pz = ctr[2] + (eye[2] - ctr[2]) * t;
            const float gnd = (Tunnel::inRoadTunnel(px, pz) ? 0.f : (float)Terrain::driveH(px, pz)) + 0.55f + (float)max(0.0, Bridge::lift(px, pz));
            bool hit = false;
            if (py < gnd) liftN = max(liftN, (gnd - py) / t);
            for (const Village::Building& b : Village::gB){ const float dx = px - b.x, dz = pz - b.z, r = b.hx + max(fabsf(b.zMin), fabsf(b.zMax)) + 0.4f; if (dx*dx + dz*dz < r*r && py < b.y + 11.f * b.scale){ hit = true; break; } }
            if (hit){ tgt = min(tgt, max(0.6f, (i - 1) / 16.f)); break; }
        }
        gCamCol += (tgt - gCamCol) * (1.f - expf(-(tgt < gCamCol ? 10.f : 1.6f) * dtf));
        gCamLift += (min(liftN, 6.f) - gCamLift) * (1.f - expf(-(liftN > gCamLift ? 6.f : 2.f) * dtf));
        for (int c = 0; c < 3; c++) eye[c] = ctr[c] + (eye[c] - ctr[c]) * gCamCol;
        eye[1] += gCamLift;
        if (flatMap) eye[1] = max(eye[1], (gMap == 4 ? 0.f : (float)StraightMap::hy(eye[2])) + 1.4f);   // v625: never under the rolling road
        if (!flatMap){ auto gh = [](float x, float z){ return (Tunnel::inRoadTunnel(x, z) ? 0.f : (float)Terrain::driveH(x, z)) + (float)max(0.0, Bridge::lift(x, z)); };   // ground (+ bridge deck); v466: driveH like the bridge lift (meshH was -9 on Greenland / in the sea)
          float gm = gh(eye[0], eye[2]);                       // highest ground within 4 m of the camera (slopes / near plane)
          for (int k = 0; k < 8; k++){ const float a = k * 0.7854f; gm = max(gm, gh(eye[0] + cosf(a) * 4.f, eye[2] + sinf(a) * 4.f)); }
          eye[1] = max(eye[1], gm + (close ? 1.5f : 2.8f)); }          // never inside a hill behind the car
        nearP = close ? 1.2f : 2.5f;
        // drift shake (kept from the old camera), switchable
        auto sstep = [](float a, float b, float x){ x = min(1.f, max(0.f, (x - a) / (b - a))); return x*x*(3.f - 2.f * x); };
        const float spd = (float)fabs(gCar.speed), slip = (float)fabs(gCar.vy) / max(spd, 6.f);
        const float tgtD = gSpeedFx && gCamShake ? max(sstep(0.10f, 0.40f, slip), sstep(0.30f, 0.90f, (float)gCar.drift)) * sstep(7.f, 16.f, spd) : 0.f;
        gDriftK += (tgtD - gDriftK) * (1.f - expf(-(tgtD > gDriftK ? 8.f : 3.f) * dtf));
        if (!gPaused) gShakeT += dtf;
        if (gDriftK > 0.01f){
            const float t = gShakeT, A = 0.07f * gDriftK;
            const float sx = sinf(t*37.f)*0.6f + sinf(t*23.3f + 1.7f)*0.4f, sy = sinf(t*41.f + 0.6f)*0.6f + sinf(t*29.f + 2.9f)*0.4f;
            eye[0] += lx * sx * A; eye[2] += lz * sx * A; eye[1] += sy * A * 0.7f;
            ctr[0] += lx * sx * A * 2.2f; ctr[2] += lz * sx * A * 2.2f; ctr[1] += sy * A * 1.6f;
        }
        {   // slight roll of the horizon into the corner / drift (arcade racer feel): rotate the up vector round the view axis
            float fv[3] = {ctr[0] - eye[0], ctr[1] - eye[1], ctr[2] - eye[2]}; const float fl = sqrtf(fv[0]*fv[0] + fv[1]*fv[1] + fv[2]*fv[2]) + 1e-6f; fv[0] /= fl; fv[1] /= fl; fv[2] /= fl;
            float rt[3] = {fv[1]*0.f - fv[2]*1.f, fv[2]*0.f - fv[0]*0.f, fv[0]*1.f - fv[1]*0.f}; const float rl = sqrtf(rt[0]*rt[0] + rt[1]*rt[1] + rt[2]*rt[2]) + 1e-6f; rt[0] /= rl; rt[1] /= rl; rt[2] /= rl;
            const float ro = gCamShake ? min(0.045f, max(-0.045f, gLatS * 0.020f)) : 0.f;
            upv[0] = rt[0] * sinf(ro); upv[1] = cosf(ro); upv[2] = rt[2] * sinf(ro);
        }
        fovBase = gFov;
    } else {
        // driver's eye in the chassis frame (x forward, y up, z right; the R8 wheel is on the +z side): cockpit = behind the wheel, dashboard = just behind the cluster, bonnet = on the bonnet
        static const float EYE[3][3] = {{1.62f, 0.99f, 0.0f}, {0.13f, 1.03f, 0.375f}, {0.40f, 1.00f, 0.375f}};
        static const float PIT[3] = {-0.10f, -0.035f, -0.06f}, FOVK[3] = {1.06f, 1.14f, 1.28f};
        const int mi = gCamMode - 2; const float sk = gCamShake ? gCamShakeK : 0.f;
        const float lat = max(-1.f, min(1.f, gLatS));
        eyeL[0] = EYE[mi][0] - 0.030f * gLonS * sk;                         // acceleration: head moves back, braking: forward
        eyeL[1] = EYE[mi][1] + (mi == 0 ? 0.f : -0.004f * fabsf(gLonS) * sk);
        eyeL[2] = EYE[mi][2] + 0.035f * lat * sk;                           // cornering: head sways to the outside of the turn
        const float yw = gLookYaw + 0.020f * lat * sk, pt = gLookPitch + PIT[mi] - 0.022f * gLonS * sk, cp = cosf(pt), sp_ = sinf(pt), cy = cosf(yw), sy = sinf(yw);
        const float fl[3] = {cp * cy, sp_, cp * sy}, ul[3] = {-sp_ * cy, cp, -sp_ * sy};
        for (int c = 0; c < 3; c++){ ctrL[c] = eyeL[c] + fl[c] * 10.f; upL[c] = ul[c]; }
        const float* X = Mdl; const float* Y = Mdl + 4; const float* Zv = Mdl + 8;
        for (int c = 0; c < 3; c++){
            eye[c] = Mdl[12 + c] + X[c] * eyeL[0] + Y[c] * eyeL[1] + Zv[c] * eyeL[2];
            ctr[c] = eye[c] + (X[c] * fl[0] + Y[c] * fl[1] + Zv[c] * fl[2]) * 10.f;
            upv[c] = X[c] * ul[0] + Y[c] * ul[1] + Zv[c] * ul[2];
        }
        nearP = 1.6f; fovBase = gFov * FOVK[mi];
        const float spd = (float)fabs(gCar.speed); (void)spd;
        gDriftK = 0.f; if (!gPaused) gShakeT += dtf;
    }
    // ---- speed effects: the field of view widens with speed (cockpit: half as much) ----
    {
        auto sstep = [](float a, float b, float x){ x = min(1.f, max(0.f, (x - a) / (b - a))); return x*x*(3.f - 2.f*x); };
        const float spd = (float)fabs(gCar.speed);
        const float tgtS = gSpeedFx ? sstep(14.f, 80.f, spd) : 0.f;                                                   // ~50 km/h ... ~290 km/h
        gSpeedK += (tgtS - gSpeedK) * (1.f - expf(-2.5f * dtf));
    }
    const float fovEff = cabCam ? fovBase + 0.09f * gSpeedK : fovBase + 0.07f * gCamBack + 0.02f * gSpeedK + 0.015f * min(1.f, max(-0.8f, gLonS)) * gCamBack;   // chase: the view opens up with speed and punches wider when you launch (works with Speed effects off too)
    M4 P, V, VP, I, MVP; persp(P, fovEff, (float)gW / gH, nearP, 6000);   // chase near 2.5 (finer depth steps: the road does not z-fight with the ground); cockpit world pass 1.6, the cabin has its own pass (near 3 cm)
    M4 P0; memcpy(P0, P, 64); if (Post::taaOn){ P[8] -= Post::jit[0]; P[9] -= Post::jit[1]; }   // TAAU: shift the whole picture by a fraction of a pixel (P0 = the same projection without the shift)
    lookAtU(V, eye, ctr, upv); mul(VP, P, V);
    if (Post::taaOn){ M4 Vr, VPr; memcpy(Vr, V, 64); Vr[12] = Vr[13] = Vr[14] = 0.f; mul(VPr, P0, Vr); Post::taaSetCamera(VPr, eye); }   // eye-relative, unjittered view-projection for the temporal re-projection
    if (gLobby){   // showroom: only the picture + the car (no world)
        lobbyDrawBg(); glDisable(GL_CULL_FACE);
        // The picture never moves, so the camera is fixed to match its perspective and only the car turns (about the vertical axis):
        // the tyres stay on the turntable at every angle. Numbers are measured on lobby_bg.jpg (1672 x 941):
        // stage base centre (897, 632), top face centre (897, 596), horizon y = 390.
        float lift, midX, midZ; CarGL::lobbyPose(lift, midX, midZ);
        const float DIST = 12.5f, EYE_H = 1.6f, STAGE_H = 0.227f;     // metres (STAGE_H = the raised stage, 36 px at the picture centre)
        const float iw = gLbW > 0 ? (float)gLbW : 1672.f, ih = gLbH > 0 ? (float)gLbH : 941.f;
        const float s = max((float)gW / iw, (float)gH / ih), ux = gW / (iw * s), uy = gH / (ih * s);   // same centre-crop as the picture
        const float px = (float)gCar.x, pz = (float)gCar.z;
        M4 L; rotY(L, -0.60f - gCamYaw - 1.5707963f, px, pz);          // start: front three-quarter view, nose to the left
        L[12] -= L[0] * midX + L[8] * midZ; L[14] -= L[2] * midX + L[10] * midZ; L[13] = lift + STAGE_H;
        const float le[3] = {px, EYE_H, pz + DIST}, lc[3] = {px, EYE_H, pz}, lu[3] = {0.f, 1.f, 0.f};
        M4 LP, LV, LVP; persp(LP, 2.f * atanf(uy / 3.985f), (float)gW / gH, 1.0f, 100.f); lookAtU(LV, le, lc, lu); mul(LVP, LP, LV);
        const float offX = (897.f / 1672.f - 0.5f) * 2.f / ux, offY = (0.5f - 390.f / 941.f) * 2.f / uy;   // move the view centre onto the picture's turntable / horizon
        for (int c = 0; c < 4; c++){ LVP[c * 4] += offX * LVP[c * 4 + 3]; LVP[c * 4 + 1] += offY * LVP[c * 4 + 3]; }
        glUseProgram(gProg); glUniform3fv(uCam, 1, le);
        CarGL::draw(LVP, L, le, gCar, 0.f); glUseProgram(gProg);
        return;
    }
    {   // where the road's vanishing point and the car are on screen (0..1), for the blur / speed lines
        auto proj = [&](float x, float y, float z, float* uv){ const float cx = VP[0]*x + VP[4]*y + VP[8]*z + VP[12], cy = VP[1]*x + VP[5]*y + VP[9]*z + VP[13], cw = VP[3]*x + VP[7]*y + VP[11]*z + VP[15];
            if (cw < 0.01f) return; uv[0] = min(0.8f, max(0.2f, cx / cw * 0.5f + 0.5f)); uv[1] = min(0.85f, max(0.15f, cy / cw * 0.5f + 0.5f)); };
        float van[2] = {0.5f, 0.55f}, cr[2] = {0.5f, 0.3f};
        proj(eye[0] + fx * 300.f, ctr[1], eye[2] + fz * 300.f, van); proj((float)gCar.x, baseY + 0.6f, (float)gCar.z, cr);
        Post::fxVan[0] = van[0]; Post::fxVan[1] = van[1]; Post::fxCar[0] = cr[0]; Post::fxCar[1] = cr[1]; Post::fxSpeed = (gCar.x > 1280.0 && gCar.x < 4880.0) ? 0.f : gSpeedK;     // v477: no speed blur / lines on the bridge
    }
    // ---- v456 real-time sun shadows: render the casters into one sun shadow map round the car; the post pass then darkens whatever the sun cannot see ----
    static const auto t0 = chrono::steady_clock::now();
    const float tSec = (float)chrono::duration<double>(now - t0).count();
    if (gMap == 4){   // low poly loop: one cheap static mesh, no shadow pass
        Post::shK = 0.f; CarGL::gShK = 0.f; Post::carC[0] = (float)gCar.x; Post::carC[1] = baseY; Post::carC[2] = (float)gCar.z; Post::carD[0] = fx; Post::carD[1] = fz; Post::zNear = nearP; Post::zFar = 6000.f; memcpy(Post::eyeP, eye, 12); memcpy(Post::lDir, SunLight::gL, 12);
        LowPoly::draw(VP, eye, SkyGL::gEnv.hor, tSec);
        glUseProgram(gProg); glUniform3fv(uCam, 1, eye);
        if (!cabCam) CarGL::draw(VP, Mdl, eye, gCar, NightGL::night);
        NetPlay::draw(VP, eye, NightGL::night, gCar, (float)dtReal);
        glUseProgram(gProg);
    } else if (gMap == 1){   // straight highway: only the road, the guardrails, the sky and the car
        Post::shK = 0.f; CarGL::gShK = 0.f; Post::carC[0] = (float)gCar.x; Post::carC[1] = baseY; Post::carC[2] = (float)gCar.z; Post::carD[0] = fx; Post::carD[1] = fz; Post::zNear = nearP; Post::zFar = 6000.f; memcpy(Post::eyeP, eye, 12); memcpy(Post::lDir, SunLight::gL, 12);
        // v540: sunlight through the gaps of the leaves: the roadside trees (+ the car) throw real sun shadows on the road and the grass, same system as the valley map.
        // Only the trees and the car go into the shadow map (the ground is flat, the guardrails are thin), so this costs little. The leaf cut-outs of the 3D / baked trees leave
        // the bright flecks of light; the post pass adds the god rays on top.
        if (postOn && Post::gDepthIsTex && Post::wantShadow && !cabCam && Weather::sunDir[1] > 0.02f){
            const float cc[3] = {(float)gCar.x, baseY, (float)gCar.z};
            float Lsh[3] = {SunLight::gL[0], std::min(SunLight::gL[1], 0.70f), SunLight::gL[2]};
            { const float h0 = sqrtf(SunLight::gL[0]*SunLight::gL[0] + SunLight::gL[2]*SunLight::gL[2]), h1 = sqrtf(std::max(0.f, 1.f - Lsh[1]*Lsh[1])), k = h0 > 1e-4f ? h1 / h0 : 0.f; Lsh[0] = SunLight::gL[0] * k; Lsh[2] = SunLight::gL[2] * k; }
            const int shSz = Quality::level >= 2 ? 1024 : 640;
            const bool shReuse = Shadow::canReuse(Lsh, cc, shSz, 70.f, Mdl);                // slow car: the previous frame's map is still exact enough
            if (shReuse || Shadow::begin(Lsh, cc, shSz, 70.f)){
                if (!shReuse){
                Shadow::remember(Lsh, cc, 70.f, Mdl);
                const float* LV = Shadow::lvp;
                CarGL::draw(LV, Mdl, eye, gCar, NightGL::night);                         // the car itself
                Shadow::end(Post::gFbo, Post::gW, Post::gH);
                glUseProgram(gProg);
                }
                const float ke = min(1.f, max(0.f, (Weather::sunDir[1] - 0.02f) / 0.16f)); Post::shK = (1.f - min(1.f, max(0.f, SkyGL::gEnv.night))) * ke * ke * (3.f - 2.f * ke) * (0.92f - 0.22f * Weather::sun);
            }
        }
        StraightMap::draw(VP, eye, SkyGL::gEnv.hor, tSec);
        glUseProgram(gProg); glUniform3fv(uCam, 1, eye);
        if (!cabCam) CarGL::draw(VP, Mdl, eye, gCar, NightGL::night);
        NetPlay::draw(VP, eye, NightGL::night, gCar, (float)dtReal);
        glUseProgram(gProg);
    } else {
    TerrainGL::stream(gCar.x);                                   // v469: one island in memory at a time
    const bool overSea = gCar.x > 1600.0 && gCar.x < 4400.0;     // v477: the whole sea part of the bridge: no shadow pass, no ground vegetation
    const bool lite = overSea || (gCar.x > 1280.0 && gCar.x <= 1600.0 && fabs(gCar.z) < 120.0);   // v487: the bridge approach (causeway on the island, looking out over the sea) is as heavy as the bridge itself: same light mode for shadows + meadow / stones / petals / reeds
    Post::shK = 0.f; CarGL::gShK = 0.f; Post::carC[0] = (float)gCar.x; Post::carC[1] = baseY; Post::carC[2] = (float)gCar.z; Post::carD[0] = fx; Post::carD[1] = fz; Post::zNear = nearP; Post::zFar = 6000.f; memcpy(Post::eyeP, eye, 12); memcpy(Post::lDir, SunLight::gL, 12);
    if (!lite && postOn && Post::gDepthIsTex && Post::wantShadow && !cabCam && Weather::sunDir[1] > 0.02f){      // cockpit views: the cabin pass overwrites the depth buffer, so no shadows there
        static const auto tS0 = now; const float tShadow = (float)chrono::duration<double>(now - tS0).count();
        const float cc[3] = {(float)gCar.x, baseY, (float)gCar.z};
        // the shadow light is never higher than ~44 deg (the shading light can be 62 deg at noon): the car and every object throw a shadow you can SEE beside them, not one hidden underneath
        float Lsh[3] = {SunLight::gL[0], std::min(SunLight::gL[1], 0.70f), SunLight::gL[2]};
        { const float h0 = sqrtf(SunLight::gL[0]*SunLight::gL[0] + SunLight::gL[2]*SunLight::gL[2]), h1 = sqrtf(std::max(0.f, 1.f - Lsh[1]*Lsh[1])), k = h0 > 1e-4f ? h1 / h0 : 0.f; Lsh[0] = SunLight::gL[0] * k; Lsh[2] = SunLight::gL[2] * k; }
        const int shSz = Quality::level >= 2 ? 1024 : 640;
        const bool shReuse = Shadow::canReuse(Lsh, cc, shSz, 70.f, Mdl);                    // slow car: the previous frame's map is still exact enough
        if (shReuse || Shadow::begin(Lsh, cc, shSz, 70.f)){
            if (!shReuse){
            Shadow::remember(Lsh, cc, 70.f, Mdl);
            const float* LV = Shadow::lvp;
            TerrainGL::draw(LV, eye);                                // hills + mountains
            BridgeGL::draw(LV, eye, tShadow);                        // bridges
            Strait::draw(LV, eye);                                   // v463: strait bridge
            FenceGL::draw(LV, V, eye);                               // guardrails, posts, lamp poles
            if (Quality::level >= 2){ RoadSigns::draw(LV, eye); CableCar::draw(LV, eye, tShadow); }   // thin casters: High only
            tunnelDraw(LV, eye); BeachGL::draw(LV, eye); VillageGL::draw(LV, eye, NightGL::night);
            TreeGL::drawConifers(LV, eye, tShadow); StraightMap::drawCards(TreeGL::gCardNear, TreeGL::gCardFar, LV, eye, SkyGL::gEnv.hor, Quality::level == 0, tShadow);                  // forest
            CarGL::draw(LV, Mdl, eye, gCar, NightGL::night);         // the car itself
            Shadow::end(Post::gFbo, Post::gW, Post::gH);
            glUseProgram(gProg);
            }
            const float ke = min(1.f, max(0.f, (Weather::sunDir[1] - 0.02f) / 0.16f)); Post::shK = (1.f - min(1.f, max(0.f, SkyGL::gEnv.night))) * ke * ke * (3.f - 2.f * ke) * (0.92f - 0.22f * Weather::sun);   // weaker contrast in the warm low-sun light CarGL::gShK = Post::shK;   // fades out at dusk / night
        }
    }
    glUniform3fv(uCam, 1, eye);

    // ground
    ident(I); mul(MVP, VP, I);
    glUniformMatrix4fv(uMVP, 1, GL_FALSE, MVP); glUniformMatrix4fv(uModel, 1, GL_FALSE, I);
    { static const auto tW0 = now; BridgeGL::gWindT = (float)chrono::duration<double>(now - tW0).count(); }     // wind clock for the grass
    AlpineFx::applyTerrain();                                    // alpenglow + snow patches + glacier uniforms for the terrain shader
    glUseProgram(BridgeGL::gProgT); glUniformMatrix4fv(BridgeGL::uT_VP, 1, GL_FALSE, VP); glUniform3fv(BridgeGL::uT_Cam, 1, eye); glUniform1f(BridgeGL::uT_Time, BridgeGL::gWindT);          // far ground: same grass shader as the hills
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, BridgeGL::gGrass); glUniform1i(BridgeGL::uT_Grass, 0); BridgeGL::bindSoil(); BridgeGL::setCullVP(VP); BridgeGL::drawGpuCulled(gGroundG);   // far ground: only the parts inside the camera view
    BridgeGL::drawTerrain(VP, eye);                              // carved river bed (grass -> wet mud -> gravel) + hills inside the patch
    Strait::draw(VP, eye);                                       // v463: bridge to Greenland
    TerrainGL::draw(VP, eye);                                    // hill strips north / south of the patch + the distant mountain ring
    // winding mud roads + sand verges (own shaders / VAOs), then back to the car program
    RoadGL::draw(VP, eye);
    PondGL::draw(VP, eye);                                       // meadow ponds (blended, after the ground + roads)
    BridgeGL::draw(VP, eye, tSec);                               // bridges (timber, dirt, road blend) + river water
    FenceGL::draw(VP, V, eye);
    // PowerLine removed
    if (!Quality::flat) RoadSigns::draw(VP, eye);
    { bool bump = false; const double kp = Traffic::update(gPaused ? 0.0 : dtReal, gCar.x, gCar.z, gCar.heading, gCar.speed, bump); if (bump) gCar.speed *= kp; }   // traffic drives; touching a car slows you down
    if (Post::taaOn && Traffic::gOn && !gPaused){   // TAAU: tell the temporal pass which traffic cars are moving (nearest 8), so they do not smear
        for (int i = 0; i < Traffic::MAXV; i++){ const Traffic::Veh& c = Traffic::gV[i]; if (!c.live) continue;
            const float cx = (float)(c.x + c.ox), cz = (float)(c.z + c.oz), dx = cx - eye[0], dz = cz - eye[2]; if (dx*dx + dz*dz > 120.f*120.f) continue;
            const float fx2 = sinf((float)c.h), fz2 = cosf((float)c.h), mv = (float)(c.v * dtReal) * (c.dir < 0 ? 1.f : 1.f);
            Post::dynAdd(cx, (float)c.y, cz, fx2, fz2, fx2 * mv, 0.f, fz2 * mv); }
    }
    if (!lite) Traffic::draw(VP, eye, NightGL::night, Quality::distScale());
    // signals removed               // traffic lights at the junctions (poles, heads, lit lamps, stop lines, zebra crossings)
    if (!lite && !Quality::flat) Wetland::draw(VP, eye, BridgeGL::gWindT); CableCar::draw(VP, eye, BridgeGL::gWindT);                    // reeds, ferns, bushes (swaying)                                    // road signs + markers                                    // electric poles + wires
    if (!overSea && Quality::level > 0 && !Quality::flat && !Quality::grassOff){ const float carP[3] = {(float)gCar.x, 0.f, (float)gCar.z}; { const double sH = sin(gCar.heading), cH = cos(gCar.heading); for (int wi = 0; wi < 4; wi++){ const double f = CarGL::wC[wi][0], l = -CarGL::wC[wi][2]; GrassGL::pressWheel(wi, (float)(gCar.x + sH * f + cH * l), (float)(gCar.z + cH * f - sH * l), (float)sH, (float)cH); }
        { double fa = 0, ra = 0; int nf = 0, nr = 0; for (int wi = 0; wi < 4; wi++){ if (CarGL::wC[wi][0] > 0){ fa += CarGL::wC[wi][0]; nf++; } else { ra += CarGL::wC[wi][0]; nr++; } }   // v442: the underbody between the tyres also presses the grass
          if (nf) GrassGL::pressWheel(4, (float)(gCar.x + sH * fa / nf), (float)(gCar.z + cH * fa / nf), (float)sH, (float)cH); if (nr) GrassGL::pressWheel(5, (float)(gCar.x + sH * ra / nr), (float)(gCar.z + cH * ra / nr), (float)sH, (float)cH); } } GrassGL::draw(VP, eye, carP, BridgeGL::gWindT); }   // grass blades (after ground + roads, before the car)
    if (!lite && !Quality::flat) StonesGL::draw(VP, eye);                                             // small stones on the alpine meadow
    if (!lite && !Quality::flat){ const float carM[3] = {(float)gCar.x, 0.f, (float)gCar.z}; MeadowGL::draw(VP, eye, carM, BridgeGL::gWindT, Quality::grassOff ? -1 : Quality::level); }   // meadow flowers / tall grass / bushes (bushes also on Low)
    if (!lite && !Quality::flat) PetalFallGL::draw(VP, eye, (double)BridgeGL::gWindT, NightGL::night, Quality::level, (float)gCar.x, (float)gCar.z, (float)(gCar.speed * sin(gCar.heading)), (float)(gCar.speed * cos(gCar.heading)), eye[1] - 1.4f);   // v333: petals drift down on the cherry avenue
    tunnelDraw(VP, eye);                                         // tunnel mouths (arch + earth mound + dark tube)                                   // fence posts + ropes + flying dirt + lamp poles
    glUseProgram(gProg);

    if (!cabCam) CarGL::draw(VP, Mdl, eye, gCar, NightGL::night);                             // body, glass, lights, 4 wheels, contact shadow (own shader)
    NetPlay::draw(VP, eye, NightGL::night, gCar, (float)dtReal);                              // friends' cars
    glUseProgram(gProg);

    // green trees (full model nearby, baked billboard far away); wind time in seconds
    TreeGL::drawConifers(VP, eye, tSec); StraightMap::drawCards(TreeGL::gCardNear, TreeGL::gCardFar, VP, eye, SkyGL::gEnv.hor, Quality::level == 0, tSec);                               // pine / spruce forest (3 levels of detail, instanced)
    if (Quality::level > 0) TreeGL::drawLeaves(VP, gH / (2.f * tanf(fovEff * 0.5f)));          // needles shaken loose by the car
    if (Quality::level > 0 && !Quality::flat) TreeGL::drawBirds(VP, gH / (2.f * tanf(fovEff * 0.5f)));   // v498: birds circling in the sky
    BeachGL::draw(VP, eye);                                      // beach props + boundary fence
    VillageGL::draw(VP, eye, NightGL::night);                    // chalets + church (instanced, culled)
    TerrainGL::drawLake(VP, eye, tSec);                          // mountain lake (transparent: after the trees)
    if (Quality::level > 0) NatureFxGL::drawShafts(VP, eye, tSec);                  // sun shafts between the ginkgo trees (additive)
    if (gNatureFxOn) NatureFxGL::draw(VP, eye, tSec);                             // waterfall + low valley cloud (transparent)
    }   // end of the valley world
    if (gTyreFxOn){ TyreFx::gFbm = RoadGL::gFbmTex; TyreFx::gWet = Quality::level == 0 ? 0.5f * Weather::wet : Weather::wet; } if (gTyreFxOn) TyreFx::draw(VP, (int)(gH * tanf(0.5f) / tanf(fovEff * 0.5f)));                                        // skid marks + tyre smoke + dust (transparent)

    // night: darken the picture, then the headlight pool and the car lights glow on top of it
    NightGL::overlay();
    if (gMap == 4) SkyGL::drawLowPoly(eye, ctr, fovEff * (1.0f / 0.995f), (float)gW / gH, tSec, upv);   // map 4: faceted low poly sky
    else SkyGL::draw(eye, ctr, fovEff * (1.0f / 0.995f), (float)gW / gH, tSec, upv);
    if (gMap == 0 && !Quality::flat) AlpineFx::draw(VP, eye, tSec);                                                // valley fog + summit clouds (blended over ground and sky)
    NightGL::pool(VP, eye, Mdl, gCar.x, gCar.z, gCar.heading, carGy + bridgeY);
    if (gMap == 0) FenceGL::drawLights(VP, V, eye, NightGL::night);
    if (gMap == 0 && !((gCar.x > 1600.0 && gCar.x < 4400.0) || (gCar.x > 1280.0 && gCar.x <= 1600.0 && fabs(gCar.z) < 120.0))) (void)0; // distScale());   // traffic lamps bloom
    if (gMap == 0 && !Quality::flat) RoadSigns::drawNight(VP, eye, NightGL::night);               // reflector posts glow at night                              // street lamps: glowing lens, light pool on the ground, haze cone, halo
    if (!cabCam) CarGL::drawGlow(NightGL::night);
    Post::fxTime = tSec;
    if (cabCam){   // cockpit / dashboard / bonnet: the part of the car round the driver, drawn last in its own projection (near 3 cm), attached to the chassis
        M4 Pc, Vc, VPc; persp(Pc, fovEff, (float)gW / gH, 0.03f, 40.f); if (Post::taaOn){ Pc[8] -= Post::jit[0]; Pc[9] -= Post::jit[1]; }   // the cabin gets the same sub-pixel shift as the world lookAtU(Vc, eyeL, ctrL, upL); mul(VPc, Pc, Vc);
        Post::saveWorldDepth();   // TAAU: keep the world's depth before the cabin pass wipes it
        CarGL::drawCabin(VPc, Mdl, eye, gCar, NightGL::night, gCamMode, gWheelRad);
    }
    if (postOn){   // weather inputs for the post pass: camera basis (same convention as the sky), where the sun is on screen
        float f[3] = {ctr[0] - eye[0], ctr[1] - eye[1], ctr[2] - eye[2]}; { const float l = sqrtf(f[0]*f[0] + f[1]*f[1] + f[2]*f[2]); if (l > 0) for (int i = 0; i < 3; i++) f[i] /= l; }
        const float rt[3] = {V[0], V[4], V[8]}, up[3] = {V[1], V[5], V[9]};   // real camera basis (the cockpit camera rolls with the car)
        const float th = tanf(fovEff * 0.5f);
        memcpy(Post::camF, f, 12); memcpy(Post::camR, rt, 12); memcpy(Post::camU, up, 12); Post::camTH[0] = th * (float)gW / gH; Post::camTH[1] = th;
        memcpy(Post::sunD, Weather::sunDir, 12);
        Post::wx[0] = 0.f; Post::wx[1] = 0.f; Post::wx[2] = Weather::sun * 0.85f;
        const float sx = eye[0] + Weather::sunDir[0] * 1000.f, sy = eye[1] + Weather::sunDir[1] * 1000.f, sz = eye[2] + Weather::sunDir[2] * 1000.f;
        const float cx = VP[0]*sx + VP[4]*sy + VP[8]*sz + VP[12], cy = VP[1]*sx + VP[5]*sy + VP[9]*sz + VP[13], cw = VP[3]*sx + VP[7]*sy + VP[11]*sz + VP[15];
        if (cw > 0.01f){ Post::sunUV[0] = cx / cw * 0.5f + 0.5f; Post::sunUV[1] = cy / cw * 0.5f + 0.5f; Post::sunUV[2] = min(1.f, max(0.f, (f[0]*Weather::sunDir[0] + f[1]*Weather::sunDir[1] + f[2]*Weather::sunDir[2] + 0.1f) * 2.5f)); }
        else Post::sunUV[2] = 0.f;
        Post::end(gW, gH);                                       // bloom + grading + vignette + weather
    }
}
}

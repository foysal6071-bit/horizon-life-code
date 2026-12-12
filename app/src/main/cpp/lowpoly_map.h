// Map 4 "Low Poly Racing": a closed 2 km loop (the shape drawn by the player, scaled to 2 km and smoothed), flat, with very few flat-shaded triangles so any low-end phone runs it smoothly.
// Everything is one static vertex buffer (about 7000 base triangles plus sparse static low-poly woodland, chunked draw calls, no tree textures or shadows). Flat ground, so the physics needs no height lookups.
#pragma once
#include <cstring>
#include <GLES3/gl3.h>
#include <vector>
#include <cmath>
#include <cstdint>
#include <algorithm>
#include "car_core.h"
#include "frustum.h"
namespace LowPoly {
static const int N = 500;
static const float CL[N][2] = {
    {326.85f,175.18f}, {328.03f,171.36f}, {329.10f,167.51f}, {330.10f,163.63f}, {331.01f,159.74f}, {331.85f,155.82f},
    {332.61f,151.90f}, {333.29f,147.95f}, {333.90f,144.00f}, {334.45f,140.04f}, {334.92f,136.06f}, {335.32f,132.08f},
    {335.67f,128.10f}, {335.96f,124.11f}, {336.19f,120.11f}, {336.38f,116.12f}, {336.51f,112.12f}, {336.59f,108.12f},
    {336.61f,104.12f}, {336.58f,100.12f}, {336.51f,96.11f}, {336.40f,92.12f}, {336.24f,88.12f}, {336.05f,84.12f},
    {335.81f,80.13f}, {335.53f,76.14f}, {335.21f,72.15f}, {334.87f,68.16f}, {334.49f,64.18f}, {334.07f,60.20f},
    {333.62f,56.22f}, {333.13f,52.25f}, {332.60f,48.29f}, {332.04f,44.33f}, {331.45f,40.37f}, {330.84f,36.41f},
    {330.20f,32.47f}, {329.52f,28.52f}, {328.81f,24.58f}, {328.08f,20.65f}, {327.31f,16.72f}, {326.51f,12.80f},
    {325.69f,8.89f}, {324.84f,4.98f}, {323.96f,1.08f}, {323.06f,-2.82f}, {322.12f,-6.71f}, {321.16f,-10.60f},
    {320.17f,-14.47f}, {319.15f,-18.34f}, {318.11f,-22.20f}, {317.03f,-26.06f}, {315.94f,-29.91f}, {314.81f,-33.75f},
    {313.66f,-37.58f}, {312.48f,-41.40f}, {311.27f,-45.21f}, {310.02f,-49.02f}, {308.75f,-52.81f}, {307.45f,-56.59f},
    {306.13f,-60.37f}, {304.78f,-64.13f}, {303.40f,-67.89f}, {301.98f,-71.63f}, {300.53f,-75.36f}, {299.04f,-79.07f},
    {297.53f,-82.78f}, {295.98f,-86.47f}, {294.41f,-90.15f}, {292.81f,-93.81f}, {291.17f,-97.47f}, {289.51f,-101.10f},
    {287.81f,-104.73f}, {286.08f,-108.33f}, {284.32f,-111.93f}, {282.51f,-115.50f}, {280.67f,-119.05f}, {278.79f,-122.58f},
    {276.89f,-126.10f}, {274.95f,-129.60f}, {272.97f,-133.08f}, {270.95f,-136.53f}, {268.89f,-139.96f}, {266.80f,-143.37f},
    {264.66f,-146.75f}, {262.49f,-150.11f}, {260.28f,-153.45f}, {258.03f,-156.76f}, {255.75f,-160.04f}, {253.42f,-163.30f},
    {251.05f,-166.52f}, {248.64f,-169.72f}, {246.19f,-172.88f}, {243.69f,-176.01f}, {241.15f,-179.10f}, {238.56f,-182.14f},
    {235.92f,-185.15f}, {233.24f,-188.12f}, {230.51f,-191.04f}, {227.73f,-193.93f}, {224.91f,-196.76f}, {222.04f,-199.54f},
    {219.11f,-202.27f}, {216.13f,-204.95f}, {213.11f,-207.56f}, {210.03f,-210.12f}, {206.90f,-212.61f}, {203.71f,-215.03f},
    {200.47f,-217.38f}, {197.17f,-219.64f}, {193.82f,-221.82f}, {190.40f,-223.91f}, {186.94f,-225.90f}, {183.42f,-227.80f},
    {179.84f,-229.60f}, {176.21f,-231.27f}, {172.52f,-232.83f}, {168.79f,-234.27f}, {165.01f,-235.57f}, {161.18f,-236.75f},
    {157.31f,-237.77f}, {153.41f,-238.64f}, {149.47f,-239.35f}, {145.51f,-239.90f}, {141.53f,-240.29f}, {137.53f,-240.51f},
    {133.53f,-240.57f}, {129.53f,-240.46f}, {125.54f,-240.18f}, {121.57f,-239.74f}, {117.61f,-239.13f}, {113.68f,-238.37f},
    {109.79f,-237.47f}, {105.93f,-236.42f}, {102.10f,-235.24f}, {98.31f,-233.95f}, {94.57f,-232.55f}, {90.86f,-231.05f},
    {87.19f,-229.45f}, {83.56f,-227.76f}, {79.97f,-226.00f}, {76.41f,-224.18f}, {72.88f,-222.29f}, {69.37f,-220.37f},
    {65.88f,-218.42f}, {62.40f,-216.44f}, {58.93f,-214.45f}, {55.47f,-212.45f}, {52.00f,-210.44f}, {48.52f,-208.47f},
    {45.04f,-206.50f}, {41.53f,-204.57f}, {37.99f,-202.71f}, {34.43f,-200.90f}, {30.82f,-199.17f}, {27.15f,-197.56f},
    {23.45f,-196.04f}, {19.69f,-194.68f}, {15.87f,-193.50f}, {12.00f,-192.49f}, {8.08f,-191.70f}, {4.11f,-191.15f},
    {0.13f,-190.83f}, {-3.87f,-190.77f}, {-7.87f,-190.99f}, {-11.84f,-191.48f}, {-15.78f,-192.19f}, {-19.66f,-193.14f},
    {-23.49f,-194.31f}, {-27.26f,-195.63f}, {-30.97f,-197.14f}, {-34.62f,-198.78f}, {-38.23f,-200.50f}, {-41.79f,-202.32f},
    {-45.32f,-204.22f}, {-48.82f,-206.14f}, {-52.30f,-208.13f}, {-55.77f,-210.11f}, {-59.25f,-212.08f}, {-62.74f,-214.04f},
    {-66.27f,-215.93f}, {-69.82f,-217.76f}, {-73.42f,-219.52f}, {-77.08f,-221.13f}, {-80.80f,-222.61f}, {-84.58f,-223.92f},
    {-88.43f,-224.98f}, {-92.35f,-225.80f}, {-96.31f,-226.35f}, {-100.31f,-226.55f}, {-104.30f,-226.41f}, {-108.28f,-225.94f},
    {-112.19f,-225.10f}, {-116.01f,-223.91f}, {-119.73f,-222.45f}, {-123.35f,-220.75f}, {-126.85f,-218.81f}, {-130.25f,-216.70f},
    {-133.56f,-214.45f}, {-136.77f,-212.06f}, {-139.92f,-209.60f}, {-143.01f,-207.06f}, {-146.05f,-204.46f}, {-149.07f,-201.84f},
    {-152.08f,-199.19f}, {-155.07f,-196.53f}, {-158.07f,-193.89f}, {-161.08f,-191.26f}, {-164.12f,-188.65f}, {-167.20f,-186.10f},
    {-170.31f,-183.58f}, {-173.47f,-181.13f}, {-176.69f,-178.75f}, {-179.95f,-176.44f}, {-183.28f,-174.22f}, {-186.69f,-172.12f},
    {-190.15f,-170.12f}, {-193.68f,-168.24f}, {-197.28f,-166.49f}, {-200.93f,-164.86f}, {-204.64f,-163.36f}, {-208.40f,-161.97f},
    {-212.19f,-160.71f}, {-216.03f,-159.57f}, {-219.89f,-158.55f}, {-223.79f,-157.64f}, {-227.71f,-156.81f}, {-231.64f,-156.09f},
    {-235.59f,-155.46f}, {-239.55f,-154.88f}, {-243.52f,-154.38f}, {-247.50f,-153.93f}, {-251.48f,-153.52f}, {-255.46f,-153.15f},
    {-259.45f,-152.82f}, {-263.43f,-152.50f}, {-267.43f,-152.20f}, {-271.42f,-151.91f}, {-275.40f,-151.60f}, {-279.39f,-151.29f},
    {-283.38f,-150.95f}, {-287.36f,-150.59f}, {-291.35f,-150.20f}, {-295.32f,-149.77f}, {-299.30f,-149.29f}, {-303.26f,-148.77f},
    {-307.22f,-148.18f}, {-311.17f,-147.52f}, {-315.10f,-146.80f}, {-319.02f,-145.99f}, {-322.92f,-145.10f}, {-326.80f,-144.12f},
    {-330.65f,-143.02f}, {-334.47f,-141.83f}, {-338.25f,-140.52f}, {-341.98f,-139.08f}, {-345.66f,-137.52f}, {-349.29f,-135.83f},
    {-352.84f,-133.99f}, {-356.32f,-132.02f}, {-359.71f,-129.89f}, {-362.99f,-127.60f}, {-366.17f,-125.16f}, {-369.20f,-122.56f},
    {-372.09f,-119.80f}, {-374.83f,-116.88f}, {-377.39f,-113.80f}, {-379.76f,-110.58f}, {-381.92f,-107.21f}, {-383.86f,-103.72f},
    {-385.58f,-100.10f}, {-387.05f,-96.38f}, {-388.27f,-92.57f}, {-389.24f,-88.69f}, {-389.96f,-84.76f}, {-390.43f,-80.79f},
    {-390.66f,-76.79f}, {-390.65f,-72.79f}, {-390.43f,-68.80f}, {-389.98f,-64.82f}, {-389.35f,-60.87f}, {-388.54f,-56.95f},
    {-387.55f,-53.08f}, {-386.41f,-49.24f}, {-385.12f,-45.45f}, {-383.69f,-41.72f}, {-382.16f,-38.02f}, {-380.53f,-34.37f},
    {-378.80f,-30.76f}, {-376.99f,-27.19f}, {-375.09f,-23.67f}, {-373.12f,-20.19f}, {-371.11f,-16.73f}, {-369.04f,-13.30f},
    {-366.92f,-9.91f}, {-364.77f,-6.54f}, {-362.57f,-3.19f}, {-360.35f,0.13f}, {-358.09f,3.44f}, {-355.81f,6.72f},
    {-353.51f,10.00f}, {-351.22f,13.27f}, {-348.91f,16.54f}, {-346.59f,19.80f}, {-344.26f,23.06f}, {-341.93f,26.31f},
    {-339.59f,29.55f}, {-337.25f,32.80f}, {-334.90f,36.04f}, {-332.57f,39.29f}, {-330.24f,42.54f}, {-327.91f,45.80f},
    {-325.59f,49.06f}, {-323.28f,52.32f}, {-320.97f,55.59f}, {-318.66f,58.85f}, {-316.35f,62.12f}, {-314.04f,65.39f},
    {-311.74f,68.66f}, {-309.44f,71.94f}, {-307.14f,75.21f}, {-304.84f,78.48f}, {-302.54f,81.76f}, {-300.23f,85.02f},
    {-297.91f,88.28f}, {-295.58f,91.53f}, {-293.23f,94.77f}, {-290.87f,98.00f}, {-288.49f,101.22f}, {-286.09f,104.43f},
    {-283.68f,107.62f}, {-281.24f,110.79f}, {-278.77f,113.93f}, {-276.26f,117.05f}, {-273.72f,120.14f}, {-271.14f,123.20f},
    {-268.52f,126.22f}, {-265.85f,129.21f}, {-263.14f,132.15f}, {-260.38f,135.05f}, {-257.57f,137.89f}, {-254.71f,140.69f},
    {-251.79f,143.42f}, {-248.81f,146.09f}, {-245.77f,148.70f}, {-242.68f,151.23f}, {-239.53f,153.70f}, {-236.33f,156.10f},
    {-233.07f,158.42f}, {-229.75f,160.67f}, {-226.38f,162.82f}, {-222.96f,164.89f}, {-219.49f,166.88f}, {-215.96f,168.77f},
    {-212.39f,170.57f}, {-208.78f,172.29f}, {-205.12f,173.92f}, {-201.43f,175.46f}, {-197.70f,176.92f}, {-193.95f,178.29f},
    {-190.16f,179.59f}, {-186.35f,180.80f}, {-182.51f,181.94f}, {-178.65f,182.99f}, {-174.77f,183.97f}, {-170.87f,184.87f},
    {-166.96f,185.70f}, {-163.04f,186.47f}, {-159.10f,187.18f}, {-155.15f,187.83f}, {-151.19f,188.41f}, {-147.23f,188.95f},
    {-143.25f,189.43f}, {-139.28f,189.86f}, {-135.30f,190.25f}, {-131.31f,190.60f}, {-127.32f,190.91f}, {-123.33f,191.18f},
    {-119.33f,191.41f}, {-115.34f,191.60f}, {-111.34f,191.76f}, {-107.34f,191.90f}, {-103.34f,192.02f}, {-99.34f,192.12f},
    {-95.34f,192.19f}, {-91.34f,192.24f}, {-87.34f,192.29f}, {-83.34f,192.32f}, {-79.34f,192.35f}, {-75.34f,192.36f},
    {-71.34f,192.37f}, {-67.34f,192.36f}, {-63.33f,192.36f}, {-59.33f,192.36f}, {-55.33f,192.36f}, {-51.33f,192.37f},
    {-47.33f,192.39f}, {-43.33f,192.41f}, {-39.33f,192.45f}, {-35.33f,192.50f}, {-31.33f,192.56f}, {-27.33f,192.64f},
    {-23.33f,192.74f}, {-19.33f,192.86f}, {-15.33f,193.00f}, {-11.33f,193.17f}, {-7.34f,193.36f}, {-3.34f,193.59f},
    {0.65f,193.86f}, {4.64f,194.14f}, {8.63f,194.46f}, {12.62f,194.80f}, {16.60f,195.18f}, {20.58f,195.60f},
    {24.55f,196.05f}, {28.52f,196.55f}, {32.49f,197.09f}, {36.45f,197.68f}, {40.40f,198.29f}, {44.34f,198.95f},
    {48.29f,199.65f}, {52.22f,200.38f}, {56.14f,201.15f}, {60.06f,201.97f}, {63.97f,202.83f}, {67.87f,203.73f},
    {71.76f,204.66f}, {75.64f,205.63f}, {79.51f,206.63f}, {83.38f,207.67f}, {87.23f,208.74f}, {91.07f,209.85f},
    {94.91f,210.99f}, {98.74f,212.16f}, {102.55f,213.36f}, {106.37f,214.57f}, {110.17f,215.81f}, {113.97f,217.07f},
    {117.76f,218.35f}, {121.54f,219.66f}, {125.32f,220.97f}, {129.10f,222.28f}, {132.88f,223.60f}, {136.65f,224.93f},
    {140.43f,226.26f}, {144.20f,227.59f}, {147.97f,228.92f}, {151.75f,230.24f}, {155.53f,231.55f}, {159.32f,232.83f},
    {163.11f,234.11f}, {166.91f,235.36f}, {170.72f,236.57f}, {174.55f,237.76f}, {178.38f,238.91f}, {182.22f,240.02f},
    {186.08f,241.09f}, {189.94f,242.12f}, {193.83f,243.08f}, {197.72f,243.99f}, {201.64f,244.83f}, {205.56f,245.58f},
    {209.51f,246.26f}, {213.46f,246.85f}, {217.43f,247.36f}, {221.41f,247.78f}, {225.40f,248.07f}, {229.40f,248.25f},
    {233.40f,248.31f}, {237.40f,248.24f}, {241.40f,248.05f}, {245.38f,247.71f}, {249.35f,247.21f}, {253.30f,246.56f},
    {257.22f,245.75f}, {261.09f,244.77f}, {264.93f,243.63f}, {268.71f,242.31f}, {272.42f,240.82f}, {276.06f,239.16f},
    {279.62f,237.34f}, {283.09f,235.35f}, {286.46f,233.20f}, {289.73f,230.89f}, {292.88f,228.41f}, {295.90f,225.80f},
    {298.81f,223.05f}, {301.60f,220.18f}, {304.27f,217.20f}, {306.81f,214.11f}, {309.22f,210.91f}, {311.50f,207.63f},
    {313.67f,204.27f}, {315.71f,200.83f}, {317.63f,197.32f}, {319.44f,193.75f}, {321.13f,190.12f}, {322.72f,186.45f},
    {324.20f,182.73f}, {325.57f,178.98f}
};

static const float HW = 6.0f;          // standard asphalt half-width: 12 m total
static const float KERB = 4.0f;        // gravel runoff shoulder beyond the white edge line
static const float BAR = HW + KERB + 0.5f;   // W-beam inner face / collision boundary (10.5 m)
static const float ROADY = 0.06f, GROUNDY = -0.20f;
struct V { float x, y, z; uint8_t r, g, b, a; };
// ---- v88 speed-up: the loop is cut into NCH chunks of CHS road points (~115 m each). Each chunk is one range of the single vertex buffer; only chunks that are near AND in view are drawn ----
static const int CHS = 25, NCH = (N + CHS - 1) / CHS; static int gCh = 0;
static const float DRAWD = 460.f, GRASSD = 125.f;                    // map draw distance (fog is fully opaque by 480 m) / grass draw distance
struct Chunk { GLint first; GLsizei count; float cx, cy, cz, r; };
static Chunk gCk[NCH], gGCk[NCH]; static std::vector<V> gVc[NCH];
template<class T> static void packChunks(std::vector<T>* src, std::vector<T>& dst, Chunk* ck){
    dst.clear(); size_t tot = 0; for (int k = 0; k < NCH; k++) tot += src[k].size(); dst.reserve(tot);
    for (int k = 0; k < NCH; k++){ Chunk& c = ck[k]; c.first = (GLint)dst.size(); c.count = (GLsizei)src[k].size(); c.cx = c.cy = c.cz = c.r = 0.f; if (src[k].empty()) continue;
        float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
        for (const T& v : src[k]){ mn[0] = std::min(mn[0], v.x); mx[0] = std::max(mx[0], v.x); mn[1] = std::min(mn[1], v.y); mx[1] = std::max(mx[1], v.y); mn[2] = std::min(mn[2], v.z); mx[2] = std::max(mx[2], v.z); }
        c.cx = 0.5f * (mn[0] + mx[0]); c.cy = 0.5f * (mn[1] + mx[1]); c.cz = 0.5f * (mn[2] + mx[2]);
        const float hx = 0.5f * (mx[0] - mn[0]), hy = 0.5f * (mx[1] - mn[1]), hz = 0.5f * (mx[2] - mn[2]); c.r = std::sqrt(hx * hx + hy * hy + hz * hz) + 1.f;
        dst.insert(dst.end(), src[k].begin(), src[k].end()); std::vector<T>().swap(src[k]); }
}
static bool chunkVisible(const Chunk& c, const Frustum::Planes& fp, const float* eye, float maxD){
    if (c.count <= 0) return false; const float dx = c.cx - eye[0], dy = c.cy - eye[1], dz = c.cz - eye[2];
    if (std::sqrt(dx * dx + dy * dy + dz * dz) - c.r > maxD) return false; return !Frustum::outSphere(fp, c.cx, c.cy, c.cz, c.r);
}
static std::vector<V> gV; static GLuint gProg = 0, gVao = 0, gVbo = 0; static GLsizei gCount = 0; static bool gBuilt = false; static bool gInitFailed = false; static GLint uVP = -1, uFog = -1, uEye = -1;
static float TX[N], TZ[N], SEGL[N], CUM[N + 1]; static bool gPrep = false;    // unit tangent of segment i (point i -> i+1) and its length
static void prep(){
    if (gPrep) return; gPrep = true; CUM[0] = 0;
    for (int i = 0; i < N; i++){ const int j = (i + 1) % N; const float dx = CL[j][0] - CL[i][0], dz = CL[j][1] - CL[i][1], l = std::sqrt(dx * dx + dz * dz); SEGL[i] = l; TX[i] = dx / l; TZ[i] = dz / l; CUM[i + 1] = CUM[i] + l; }
}
// smooth tangent at a point (average of the two neighbouring segments)
static void ptTan(int i, float& tx, float& tz){ const int p = (i + N - 1) % N; float x = TX[p] + TX[i], z = TZ[p] + TZ[i]; const float l = std::sqrt(x * x + z * z); tx = x / l; tz = z / l; }
/** a spot on the loop: s metres along from the start / finish line (negative = behind it), side metres to the +n side; fills x, z and the heading along the road */
static void pose(double s, double side, double& x, double& z, double& h){
    prep(); const double L = CUM[N]; s = std::fmod(s, L); if (s < 0) s += L;
    int i = 0; while (i < N - 1 && CUM[i + 1] <= s) i++;
    const double t = s - CUM[i]; x = CL[i][0] + TX[i] * t + TZ[i] * side; z = CL[i][1] + TZ[i] * t - TX[i] * side; h = std::atan2((double)TX[i], (double)TZ[i]);
}
static void startPose(double& x, double& z, double& h){ pose(-14.0, 0.0, x, z, h); }
/** nearest point of the centre line: segment, position on it, signed lateral distance d (positive = on the +n side, n = (tz, -tx)) */
static void nearest(double px, double pz, int& seg, double& fx, double& fz, double& d){
    prep();
    double best = 1e30; seg = 0; fx = CL[0][0]; fz = CL[0][1]; d = 0;
    for (int i = 0; i < N; i++){
        const int j = (i + 1) % N; const double ax = CL[i][0], az = CL[i][1], rx = px - ax, rz = pz - az;
        double t = rx * TX[i] + rz * TZ[i]; t = std::max(0.0, std::min((double)SEGL[i], t));
        const double qx = ax + TX[i] * t, qz = az + TZ[i] * t, dd = (px - qx) * (px - qx) + (pz - qz) * (pz - qz);
        if (dd < best){ best = dd; seg = i; fx = qx; fz = qz; }
        (void)j;
    }
    d = (px - fx) * TZ[seg] + (pz - fz) * (-TX[seg]);
}
/** reset: the nearest road point, heading along the driving direction */
static void nearestPose(double px, double pz, double& x, double& z, double& h){ int s; double fx, fz, d; nearest(px, pz, s, fx, fz, d); x = fx; z = fz; h = std::atan2((double)TX[s], (double)TZ[s]); }
// ---- mesh helpers: every triangle is flat-shaded by a fixed sun (baked into the colour) with a tiny per-triangle tint = the "low poly" look ----
static uint32_t gSeed = 12345u; static float rnd(){ gSeed = gSeed * 1664525u + 1013904223u; return (gSeed >> 8) / 16777216.f; }
static uint8_t cl(float v){ return (uint8_t)std::max(0.f, std::min(255.f, v)); }
static void tri(const float* a, const float* b, const float* c, float r, float g, float bl, float jit = 0.f, bool lit = true){
    float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx; const float l = std::sqrt(nx * nx + ny * ny + nz * nz); float k = 1.f;
    if (lit && l > 1e-9f){ nx /= l; ny /= l; nz /= l; if (ny < 0){ nx = -nx; ny = -ny; nz = -nz; } const float d = nx * 0.42f + ny * 0.80f + nz * 0.43f; k = 0.58f + 0.52f * std::max(0.f, d); }
    k *= 1.f + jit * (rnd() - 0.5f);
    const uint8_t R = cl(r * k), G = cl(g * k), B = cl(bl * k);
    std::vector<V>& o = gVc[gCh]; o.push_back({a[0], a[1], a[2], R, G, B, 255}); o.push_back({b[0], b[1], b[2], R, G, B, 255}); o.push_back({c[0], c[1], c[2], R, G, B, 255});
}
static void quad(const float* a, const float* b, const float* c, const float* d, float r, float g, float bl, float jit = 0.f, bool lit = true){ tri(a, b, c, r, g, bl, jit, lit); tri(a, c, d, r, g, bl, jit, lit); }
static void P(float* o, float x, float y, float z){ o[0] = x; o[1] = y; o[2] = z; }
// point at lateral offset off from centre point i (smooth normal), height y
static float gw(int i){ return 40.f + 40.f * (0.5f + 0.5f * std::sin(6.2831853f * 5.f * (float)(i % N) / N + 0.7f)); }   // ground width beside the barrier: 40 .. 80 m
// ground height: flat at the barrier, rolling hills / hollows (about -2 .. +4 m) further out
static float gh(int i, int side, float off){
    const float t = std::max(0.f, std::min(1.f, (off - BAR) / gw(i))), k = t * t * (3.f - 2.f * t); const float ii = (float)(i % N), sd = (float)side;
    const float n = 0.55f * std::sin(ii * 0.047f + sd * 1.7f + off * 0.045f) + 0.45f * std::sin(ii * 0.113f - sd * 0.8f + off * 0.11f + 1.3f);
    return GROUNDY + k * (1.0f + 3.0f * n);
}
static void rp(float* o, int i, float off, float y){ float tx, tz; ptTan(i % N, tx, tz); o[0] = CL[i % N][0] + tz * off; o[1] = y; o[2] = CL[i % N][1] - tx * off; }
static void cone(float cx, float cy, float cz, float rad, float h, int sides, float r, float g, float b, float jit, float rot){
    float tip[3] = {cx, cy + h, cz}; for (int k = 0; k < sides; k++){
        const float a0 = rot + 6.2831853f * k / sides, a1 = rot + 6.2831853f * (k + 1) / sides; float p0[3] = {cx + std::cos(a0) * rad, cy, cz + std::sin(a0) * rad}, p1[3] = {cx + std::cos(a1) * rad, cy, cz + std::sin(a1) * rad};
        tri(p0, p1, tip, r, g, b, jit); }
}
// a rounded low poly blob (squashed ball): 6 sides, bottom cap + middle band + top cap = 24 triangles
static void blob(float cx, float cy, float cz, float rx, float ry, float r, float g, float b, float jit, float rot){
    const int SD = 6; const float lat[4] = {-1.f, -0.5f, 0.5f, 1.f};                 // sine of the latitude of each ring
    for (int k = 0; k < SD; k++){
        const float a0 = rot + 6.2831853f * k / SD, a1 = rot + 6.2831853f * (k + 1) / SD;
        auto P = [&](float* o, int ring, float ang){ const float sl = lat[ring], cl = std::sqrt(std::max(0.f, 1.f - sl * sl)); const float rr = (ring == 0 || ring == 3) ? 0.f : cl * rx;
            o[0] = cx + std::cos(ang) * rr; o[1] = cy + ry * (1.f + sl); o[2] = cz + std::sin(ang) * rr; };
        float b0[3], b1[3], m0[3], m1[3], bot[3], top[3];
        P(bot, 0, a0); P(top, 3, a0); P(b0, 1, a0); P(b1, 1, a1); P(m0, 2, a0); P(m1, 2, a1);
        tri(bot, b1, b0, r * 0.78f, g * 0.78f, b * 0.78f, jit);                         // underside, darker
        quad(b0, b1, m1, m0, r * 0.95f, g * 0.95f, b * 0.95f, jit);                     // the belly
        tri(m0, m1, top, r * 1.10f, g * 1.10f, b * 1.05f, jit);                         // the sunny top
    }
}

// Compact, low-triangle tree silhouettes for the Low Poly map.
// Species use the same static chunked vertex buffer: no per-frame tree objects,
// textures, alpha blending, shadows, or additional draw calls.
static void lowTree(int species, float x, float y, float z, float sc, float rot, float tint){
    if (species == 0){ // Birch: pale slim trunk + two compact green crowns
        cone(x, y, z, 0.17f*sc, 4.7f*sc, 5, 218, 218, 198, 0.015f, rot);
        blob(x, y+3.35f*sc, z, 1.45f*sc, 1.35f*sc, 54+18*tint, 126+30*tint, 62+16*tint, 0.035f, rot);
        blob(x+0.18f*sc, y+4.65f*sc, z-0.12f*sc, 1.12f*sc, 1.05f*sc, 66+18*tint, 145+28*tint, 72+15*tint, 0.035f, rot+0.7f);
    } else if (species == 1){ // Cypress: narrow upright evergreen, kept away from the road edge
        cone(x, y, z, 0.16f*sc, 7.0f*sc, 5, 112, 91, 66, 0.01f, rot);
        cone(x, y+0.8f*sc, z, 1.05f*sc, 5.9f*sc, 6, 34+10*tint, 91+22*tint, 66+12*tint, 0.025f, rot);
    } else if (species == 2){ // Autumn Maple: warm orange / gold faceted canopy
        // Carry the brown trunk well inside the canopy so it visibly joins
        // the orange crown instead of stopping underneath its outer surface.
        cone(x, y, z, 0.23f*sc, 4.35f*sc, 5, 112, 76, 48, 0.02f, rot);
        const float r = 178+38*tint, g = 78+46*tint, b = 24+18*tint;
        blob(x, y+3.15f*sc, z, 2.0f*sc, 1.65f*sc, r, g, b, 0.035f, rot);
        blob(x+0.12f*sc, y+4.35f*sc, z+0.12f*sc, 1.35f*sc, 1.15f*sc, r+8, g+18, b+8, 0.035f, rot+0.8f);
    } else { // Pine: three simple tiers, six-sided and inexpensive
        cone(x, y, z, 0.18f*sc, 1.45f*sc, 4, 96, 68, 46, 0.01f, rot);
        cone(x, y+0.85f*sc, z, 1.8f*sc, 2.8f*sc, 5, 30+12*tint, 82+28*tint, 58+18*tint, 0.025f, rot);
        cone(x, y+2.25f*sc, z, 1.25f*sc, 2.55f*sc, 5, 35+12*tint, 96+26*tint, 65+18*tint, 0.025f, rot+0.4f);
    }
}
static void lowBush(float x, float y, float z, float sc, float tint, bool fern){
    if (fern){
        // three short fronds, represented by tiny faceted cones
        for (int k=0;k<3;k++){ float a=2.0943951f*k;
            cone(x+std::cos(a)*0.22f*sc, y, z+std::sin(a)*0.22f*sc,
                 0.34f*sc, 0.62f*sc, 4, 58+18*tint, 112+30*tint, 48+14*tint, 0.02f, a);
        }
    } else {
        blob(x, y+0.28f*sc, z, 0.78f*sc, 0.48f*sc,
             48+18*tint, 112+32*tint, 48+16*tint, 0.025f, tint*3.f);
    }
}
// ---- tropical zone: a stretch of the loop (points TZ0..TZ1, with a soft ramp) is a beach / palm section: coconut trees only, sandier ground ----
static float tropW(int i){ const int Z0 = 300, Z1 = 400, R = 20; i %= N; if (i < Z0 - R || i > Z1 + R) return 0.f; if (i < Z0) return (float)(i - (Z0 - R)) / R; if (i > Z1) return (float)((Z1 + R) - i) / R; return 1.f; }
// a low poly coconut palm: a leaning trunk of 4 tapered segments (4 sides), 8 drooping leaves, 3 coconuts (about 75 triangles)
static void palm(int i, int side, float off, float lean, float sc, float rot){
    const float GY = gh(i, side, off); const float H = 7.5f * sc; float ring[5][4][3], ctr[5][3];
    for (int t = 0; t < 5; t++){
        const float u = t / 4.f, L = lean * u * u; const float rad = 0.34f * sc * (1.f - 0.45f * u);
        rp(ctr[t], i, side * (off + L), GY + H * u);
        for (int k = 0; k < 4; k++){ const float a = rot + 1.5707963f * k; ring[t][k][0] = ctr[t][0] + std::cos(a) * rad; ring[t][k][1] = ctr[t][1]; ring[t][k][2] = ctr[t][2] + std::sin(a) * rad; }
    }
    for (int t = 0; t < 4; t++){ const float sh = (t & 1) ? 0.86f : 1.f; for (int k = 0; k < 4; k++){ const int k2 = (k + 1) & 3; quad(ring[t][k], ring[t][k2], ring[t + 1][k2], ring[t + 1][k], 156 * sh, 116 * sh, 74 * sh, 0.05f); } }
    const float* T = ctr[4]; const float tint = rnd();
    for (int n = 0; n < 8; n++){
        const float a = rot + 6.2831853f * n / 8.f + (rnd() - 0.5f) * 0.3f, dx = std::cos(a), dz = std::sin(a), len = (2.9f + rnd() * 0.8f) * sc;
        float M[3] = {T[0] + dx * len * 0.5f, T[1] + 0.5f * sc, T[2] + dz * len * 0.5f}, tip[3] = {T[0] + dx * len, T[1] - 0.9f * sc, T[2] + dz * len};
        const float w = 0.6f * sc; float ML[3] = {M[0] - dz * w, M[1], M[2] + dx * w}, MR[3] = {M[0] + dz * w, M[1], M[2] - dx * w}, base[3] = {T[0], T[1] + 0.1f * sc, T[2]};
        const float r = 52 + 28 * tint, g = 150 + 40 * tint, b = 52 + 20 * tint;
        tri(base, ML, MR, r, g, b, 0.10f); tri(ML, tip, MR, r * 0.9f, g * 0.92f, b * 0.9f, 0.10f);
    }
    for (int n = 0; n < 3; n++){                                                    // coconuts hanging under the crown
        const float a = rot + 2.1f * n, cx = T[0] + std::cos(a) * 0.35f * sc, cz = T[2] + std::sin(a) * 0.35f * sc, cy = T[1] - 0.55f * sc;
        cone(cx, cy, cz, 0.22f * sc, 0.26f * sc, 4, 112, 74, 42, 0.05f, a); cone(cx, cy, cz, 0.22f * sc, -0.26f * sc, 4, 92, 60, 34, 0.05f, a);
    }
}
// ---- low poly cottage (like the reference picture): stone base, yellow walls, red gable roof, chimney, brown door + red awning, blue windows, picket fence behind, a sandy path to the road (about 90 triangles) ----
static void house(int i, int side, float off, float sc){
    i %= N; gCh = i / CHS; float tx, tz; ptTan(i, tx, tz); const float ox = side * tz, oz = -side * tx;        // ox, oz = direction away from the road
    float C[3]; rp(C, i, side * off, 0.f); float GY; { const float e0 = 3.2f * sc; GY = std::min(std::min(gh(i + N - 1, side, off - e0), gh(i + N - 1, side, off + e0)), std::min(std::min(gh(i + 1, side, off - e0), gh(i + 1, side, off + e0)), gh(i, side, off))) + 0.35f; }   // on the lowest height of the footprint, the deep stone base hides the slope
    auto W = [&](float* o, float x, float y, float z){ x *= sc; y *= sc; z *= sc; o[0] = C[0] + tx * x + ox * z; o[1] = GY + y; o[2] = C[2] + tz * x + oz * z; };
    const float a = 3.0f, b = 2.5f, YB = -3.2f, YP = 0.5f, YW = 3.3f, YE = 3.1f, YR = 5.4f;
    float p0[3], p1[3], p2[3], p3[3];
    auto Q = [&](float x0, float y0, float z0, float x1, float y1, float z1, float x2, float y2, float z2, float x3, float y3, float z3, float r, float g, float bl, float jit, bool lit){
        W(p0, x0, y0, z0); W(p1, x1, y1, z1); W(p2, x2, y2, z2); W(p3, x3, y3, z3); quad(p0, p1, p2, p3, r, g, bl, jit, lit); };
    const float sr = 150, sg = 150, sb = 158, wr = 244, wg = 192, wb = 92;
    // stone base (4 faces), yellow walls (4 faces)
    Q(-a-.1f,YB,-b-.1f,  a+.1f,YB,-b-.1f,  a+.1f,YP,-b-.1f,  -a-.1f,YP,-b-.1f, sr,sg,sb, .08f, true);
    Q(-a-.1f,YB, b+.1f,  a+.1f,YB, b+.1f,  a+.1f,YP, b+.1f,  -a-.1f,YP, b+.1f, sr*.9f,sg*.9f,sb*.9f, .08f, true);
    Q(-a-.1f,YB,-b-.1f, -a-.1f,YB, b+.1f, -a-.1f,YP, b+.1f, -a-.1f,YP,-b-.1f, sr*.85f,sg*.85f,sb*.85f, .08f, true);
    Q( a+.1f,YB,-b-.1f,  a+.1f,YB, b+.1f,  a+.1f,YP, b+.1f,  a+.1f,YP,-b-.1f, sr*.85f,sg*.85f,sb*.85f, .08f, true);
    Q(-a,YP,-b,  a,YP,-b,  a,YW,-b,  -a,YW,-b, wr,wg,wb, .04f, true);
    Q(-a,YP, b,  a,YP, b,  a,YW, b,  -a,YW, b, wr*.92f,wg*.92f,wb*.92f, .04f, true);
    Q(-a,YP,-b, -a,YP, b, -a,YW, b, -a,YW,-b, wr*.88f,wg*.88f,wb*.88f, .04f, true);
    Q( a,YP,-b,  a,YP, b,  a,YW, b,  a,YW,-b, wr*.88f,wg*.88f,wb*.88f, .04f, true);
    for (int e = -1; e <= 1; e += 2){ W(p0, e * a, YW, -b); W(p1, e * a, YW, b); W(p2, e * a, YR, 0.f); tri(p0, p1, p2, wr * .9f, wg * .9f, wb * .9f, .04f, true); }   // gable ends
    // roof: two red slopes with an overhang
    Q(-a-.5f,YE,-b-.5f,  a+.5f,YE,-b-.5f,  a+.5f,YR,0.f,  -a-.5f,YR,0.f, 208,54,52, .06f, true);
    Q(-a-.5f,YE, b+.5f,  a+.5f,YE, b+.5f,  a+.5f,YR,0.f,  -a-.5f,YR,0.f, 176,42,46, .06f, true);
    // chimney (orange box + dark cap)
    { const float cx = 1.6f, cz = 1.0f, h = 0.5f, y0 = 4.2f, y1 = 6.7f;
      Q(cx-h,y0,cz-h, cx+h,y0,cz-h, cx+h,y1,cz-h, cx-h,y1,cz-h, 232,164,72, .05f, true); Q(cx-h,y0,cz+h, cx+h,y0,cz+h, cx+h,y1,cz+h, cx-h,y1,cz+h, 206,142,60, .05f, true);
      Q(cx-h,y0,cz-h, cx-h,y0,cz+h, cx-h,y1,cz+h, cx-h,y1,cz-h, 214,148,64, .05f, true); Q(cx+h,y0,cz-h, cx+h,y0,cz+h, cx+h,y1,cz+h, cx+h,y1,cz-h, 214,148,64, .05f, true);
      Q(cx-h-.1f,y1,cz-h-.1f, cx+h+.1f,y1,cz-h-.1f, cx+h+.1f,y1,cz+h+.1f, cx-h-.1f,y1,cz+h+.1f, 90,84,86, .04f, true); }
    // front (road side, z = -b): door + red awning, big window with white frame
    Q(-1.7f,YP,-b-.03f, -.6f,YP,-b-.03f, -.6f,2.7f,-b-.03f, -1.7f,2.7f,-b-.03f, 112,62,38, .03f, false);
    Q(-1.95f,2.75f,-b-.9f, -.35f,2.75f,-b-.9f, -.35f,3.2f,-b-.02f, -1.95f,3.2f,-b-.02f, 214,56,56, .03f, true);
    Q(.45f,1.35f,-b-.02f, 2.35f,1.35f,-b-.02f, 2.35f,3.0f,-b-.02f, .45f,3.0f,-b-.02f, 246,246,240, 0.f, false);
    Q(.6f,1.5f,-b-.04f, 2.2f,1.5f,-b-.04f, 2.2f,2.85f,-b-.04f, .6f,2.85f,-b-.04f, 120,194,236, .04f, false);
    for (int e = -1; e <= 1; e += 2){   // side windows + attic window on the gable
        Q(e*(a+.04f),1.6f,-.7f, e*(a+.04f),1.6f,.7f, e*(a+.04f),2.9f,.7f, e*(a+.04f),2.9f,-.7f, 120,194,236, .04f, false);
        Q(e*(a+.04f),3.9f,-.4f, e*(a+.04f),3.9f,.4f, e*(a+.04f),4.7f,.4f, e*(a+.04f),4.7f,-.4f, 120,194,236, .04f, false); }
    // picket fence behind the house (flat pickets, a rail at two heights)
    { const float fz = b + 2.4f; for (int k = 0; k < 11; k++){ const float x = -5.f + k * 1.0f, h = (k & 1) ? 1.15f : 1.0f; Q(x-.2f,-0.9f,fz, x+.2f,-0.9f,fz, x+.2f,h-.1f,fz, x-.2f,h-.1f,fz, 98,60,44, .08f, false); }
      Q(-5.2f,0.15f,fz-.02f, 5.2f,0.15f,fz-.02f, 5.2f,.4f,fz-.02f, -5.2f,.4f,fz-.02f, 80,48,38, 0.f, false); Q(-5.2f,.75f,fz-.02f, 5.2f,.75f,fz-.02f, 5.2f,1.0f,fz-.02f, -5.2f,1.0f,fz-.02f, 80,48,38, 0.f, false); }
    // trees beside the house (like the reference): a big round tree on the left, a smaller one on the right, and two bushes in front (about 130 triangles)
    { auto tree = [&](float lx, float lz, float k, float rot, float tone){ float q[3]; W(q, lx, 0.f, lz); const float tg = gh(i, side, off + lz * sc) - 0.15f, z = k * sc;
          cone(q[0], tg, q[2], 0.34f * z, 3.4f * z, 5, 104, 70, 48, 0.05f, rot);                                                                          // trunk
          blob(q[0], tg + 2.1f * z, q[2], 2.7f * z, 2.1f * z, 64 + 30 * tone, 168 + 24 * tone, 56 + 20 * tone, 0.10f, rot);                              // big round crown
          blob(q[0] + 0.9f * z, tg + 3.9f * z, q[2] - 0.5f * z, 1.5f * z, 1.2f * z, 76 + 30 * tone, 184 + 22 * tone, 62 + 20 * tone, 0.10f, rot + 0.6f); };   // smaller top
      tree(-6.8f, 0.8f, 1.35f, 0.3f, 0.2f); tree(7.0f, -0.6f, 0.95f, 1.1f, 0.7f);
      for (int bsh = 0; bsh < 2; bsh++){ float q[3]; W(q, bsh ? 4.0f : -4.2f, 0.f, bsh ? -3.6f : -3.9f); const float tg = gh(i, side, off - 3.7f * sc) - 0.1f;
          blob(q[0], tg, q[2], 1.1f * sc, 0.7f * sc, 56, 164, 78, 0.12f, 0.4f + bsh); blob(q[0] + 0.8f * sc * tx, tg + 0.05f, q[2] + 0.8f * sc * tz, 0.7f * sc, 0.5f * sc, 70, 182, 86, 0.12f, 1.2f + bsh); } }
    // sandy path from the door to the road edge
    { const float d0 = b * sc + 0.4f, d1 = off - (BAR + 1.0f); const int seg = std::max(2, (int)((d1 - d0) / 4.f)); const float step = (d1 - d0) / seg, hw = 0.75f, xo = -1.15f * sc;
      for (int k = 0; k < seg; k++){ float q[4][3]; const float dd[2] = {d0 + k * step, d0 + (k + 1) * step};
          for (int e = 0; e < 2; e++){ const float lat = off - dd[e], y = gh(i, side, lat) + 0.14f;
              for (int sd = 0; sd < 2; sd++){ const float xx = xo + (sd ? hw : -hw), zz = -dd[e] * 1.f + 0.f; (void)zz;
                  float* o = q[e == 0 ? (sd ? 1 : 0) : (sd ? 2 : 3)]; o[0] = C[0] + tx * xx + ox * (-dd[e]); o[1] = y; o[2] = C[2] + tz * xx + oz * (-dd[e]); } }
          quad(q[0], q[1], q[2], q[3], 214, 186, 124, 0.06f, false); } }
    // trees beside the house (a big round one on the left, a smaller one on the right) + low poly bushes by the front corners, like the reference picture
    auto at = [&](float x, float z, float* o3){ const float wx = x * sc, wz = z * sc; o3[0] = C[0] + tx * wx + ox * wz; o3[2] = C[2] + tz * wx + oz * wz;
        o3[1] = gh((i + N + (int)std::lround(wx / 4.6f)) % N, side, off + wz); };
    auto tree = [&](float x, float z, float s, float r, float g, float bl){ float p3[3]; at(x, z, p3); const float y = p3[1] - 0.3f, k = rnd() * 3.f;
        cone(p3[0], y, p3[2], 0.30f * s, 2.3f * s, 5, 104, 70, 46, 0.04f, 0.f);
        blob(p3[0], y + 1.5f * s, p3[2], 2.3f * s, 2.0f * s, r, g, bl, 0.10f, k);
        blob(p3[0] + 0.4f * s, y + 3.9f * s, p3[2] - 0.2f * s, 1.5f * s, 1.3f * s, r * 1.06f, g * 1.06f, bl * 1.03f, 0.10f, k + 1.f); };
    tree(-7.4f, 0.8f, 1.35f * sc, 62, 176, 64); tree(7.6f, -0.4f, 1.0f * sc, 70, 168, 58);
    for (int k = 0; k < 4; k++){ const float bx[4] = {-4.6f, -3.6f, 4.4f, 5.2f}, bz[4] = {-3.6f, -2.2f, -3.2f, -2.4f}; float p3[3]; at(bx[k], bz[k], p3);
        blob(p3[0], p3[1] - 0.15f, p3[2], (0.95f + 0.2f * (k & 1)) * sc, 0.6f * sc, 52 + 12 * (k & 1), 168, 66, 0.12f, rnd() * 3.f); }
}
static void houses(){
    const int ids[8] = {14, 75, 136, 197, 258, 319, 380, 441};
    for (int k = 0; k < 8; k++){ const int i = ids[k]; if (tropW(i) > 0.05f) continue;
        float t0x, t0z, t1x, t1z; ptTan((i + N - 6) % N, t0x, t0z); ptTan((i + 6) % N, t1x, t1z);
        const float nx = t0z, nz = -t0x, dT = nx * (t1x - t0x) + nz * (t1z - t0z); const int side = (std::fabs(dT) < 0.02f) ? ((k & 1) ? 1 : -1) : (dT > 0.f ? -1 : 1);   // house on the OUTSIDE of a bend
        house(i, side, BAR + 30.f + (k & 1) * 3.f, 1.0f + 0.12f * (k % 3)); }
}



// Faceted roadside rocks and boulders, placed on the rolling verge terrain.
// They are static scenery only and deliberately have no collision.
static void lowPolyBoulder(int i, int side, float along, float off,
                           float rx, float ry, float shade, float rot){
    float tx,tz; ptTan(i,tx,tz);
    const float x=CL[i][0]+tx*along+tz*side*off;
    const float z=CL[i][1]+tz*along-tx*side*off;
    const float y=gh(i,side,off);
    blob(x,y+0.015f,z,rx,ry,shade,shade*1.01f,shade*0.94f,0.025f,rot);
}
// Signed corner amount over roughly 24 m. Positive = right-hand bend,
// matching the sign convention used by RoadSigns; the outer side is opposite.
static float lowPolyCornerTurn(int i){
    float ax,az,bx,bz; ptTan((i+N-3)%N,ax,az); ptTan((i+3)%N,bx,bz);
    const float cr=az*bx-ax*bz, dt=ax*bx+az*bz;
    return -std::atan2(cr,dt);
}
// Widen selected medium/tight drift corners smoothly from 12 m to 15 m.
// A 16 m width is reserved for the strongest corners, without abrupt steps.
static float roadHalfWidth(int i){
    const float c=std::fabs(lowPolyCornerTurn(i));
    const float t=std::max(0.f,std::min(1.f,(c-0.10f)/0.30f));
    const float smooth=t*t*(3.f-2.f*t);
    return 6.0f + 2.0f*smooth;
}
// Small visual banking only (maximum about 0.20 m edge-to-edge); physics remains flat.
static float roadSurfaceY(int i, float lateral){
    const float bank=std::max(-0.025f,std::min(0.025f,lowPolyCornerTurn(i)*0.055f));
    return ROADY + bank*lateral;
}
// Static triangular curve-warning sign, placed before a corner and facing approaching traffic.
static void lowPolyCurveSign(int i, int side, bool right){
    float tx,tz; ptTan(i,tx,tz);
    const float off=roadHalfWidth(i)+1.8f, gy=GROUNDY;
    const float x=CL[i][0]+tz*side*off, z=CL[i][1]-tx*side*off;
    cone(x,gy,z,0.045f,2.15f,5,112,119,128,0.f,0.2f);
    // Board plane faces against the driving direction; width follows the road normal.
    const float wx=tz, wz=-tx, fx=-tx, fz=-tz;
    const float cy=gy+1.82f, depth=0.045f, half=0.58f, h=0.52f;
    // Red warning triangle and smaller white inset.
    { float A[3]={x+fx*depth,cy+h,z+fz*depth};
      float B[3]={x-wx*half+fx*depth,cy-h*0.55f,z-wz*half+fz*depth};
      float C[3]={x+wx*half+fx*depth,cy-h*0.55f,z+wz*half+fz*depth}; tri(A,B,C,220,48,42,0.f,false);
      float ia[3]={x+fx*(depth+0.008f),cy+h*0.68f,z+fz*(depth+0.008f)};
      float ib[3]={x-wx*half*0.72f+fx*(depth+0.008f),cy-h*0.42f,z-wz*half*0.72f+fz*(depth+0.008f)};
      float ic[3]={x+wx*half*0.72f+fx*(depth+0.008f),cy-h*0.42f,z+wz*half*0.72f+fz*(depth+0.008f)}; tri(ia,ib,ic,245,245,238,0.f,false);
      // Bold black bent-arrow mark, built as two slim bars.
      float p0[3]={x+fx*(depth+0.02f)-wx*0.06f,cy-0.25f,z+fz*(depth+0.02f)-wz*0.06f};
      float p1[3]={x+fx*(depth+0.02f)-wx*0.06f,cy-0.02f,z+fz*(depth+0.02f)-wz*0.06f};
      const float arrowSide=right?1.f:-1.f;
      float p2[3]={x+fx*(depth+0.02f)+wx*0.14f*arrowSide,cy+0.13f,z+fz*(depth+0.02f)+wz*0.14f*arrowSide};
      auto bar=[&](float* q,float* r){ float vx=r[0]-q[0], vz=r[2]-q[2], ll=std::sqrt(vx*vx+vz*vz); float nx=-vz/ll*0.035f,nz=vx/ll*0.035f;
        float q0[3]={q[0]+nx,q[1],q[2]+nz},q1[3]={q[0]-nx,q[1],q[2]-nz},r0[3]={r[0]-nx,r[1],r[2]-nz},r1[3]={r[0]+nx,r[1],r[2]+nz}; quad(q0,q1,r0,r1,22,24,25,0.f,false); };
      bar(p0,p1); bar(p1,p2);
    }
}

// Simple low-poly wooden utility poles and sagging overhead wires.
// All geometry is static and is added to the existing map chunk buffers.
static void lowPolyPowerPole(int i, int side, float off){
    float base[3]; rp(base,i,side*off,gh(i,side,off));
    cone(base[0],base[1],base[2],0.16f,7.1f,5,92,70,48,0.01f,0.18f);
    float tx,tz; ptTan(i,tx,tz);
    // Crossarm perpendicular to the road direction.
    float a[3]={base[0]-tx*1.15f,base[1]+6.75f,base[2]-tz*1.15f};
    float b[3]={base[0]+tx*1.15f,base[1]+6.75f,base[2]+tz*1.15f};
    float c[3]={b[0],b[1]+0.13f,b[2]}, d[3]={a[0],a[1]+0.13f,a[2]};
    quad(a,b,c,d,105,82,57,0.005f,false);
    for(int k=-1;k<=1;k++){
        float x=base[0]+tx*(float)k*0.78f, z=base[2]+tz*(float)k*0.78f;
        cone(x,base[1]+6.88f,z,0.055f,0.28f,4,65,65,62,0.002f,0.1f);
    }
}
static void lowPolyPowerWire(int i, int j, int side, float off, float lateral){
    float tx0,tz0,tx1,tz1; ptTan(i,tx0,tz0); ptTan(j,tx1,tz1);
    float p0[3],p1[3]; rp(p0,i,side*off,gh(i,side,off)); rp(p1,j,side*off,gh(j,side,off));
    // Three short quads approximate a gently sagging cable.
    float prev[3]={p0[0]+tx0*lateral,p0[1]+7.02f,p0[2]+tz0*lateral};
    for(int seg=1;seg<=3;seg++){
        float t=(float)seg/3.0f;
        float cur[3]={p0[0]+(p1[0]-p0[0])*t+(tx0+(tx1-tx0)*t)*lateral,
                      p0[1]+7.02f+(p1[1]-p0[1])*t-0.52f*4.0f*t*(1.0f-t),
                      p0[2]+(p1[2]-p0[2])*t+(tz0+(tz1-tz0)*t)*lateral};
        float a[3]={prev[0],prev[1]-0.012f,prev[2]-0.012f};
        float b[3]={cur[0],cur[1]-0.012f,cur[2]-0.012f};
        float c[3]={cur[0],cur[1]+0.012f,cur[2]+0.012f};
        float d[3]={prev[0],prev[1]+0.012f,prev[2]+0.012f};
        quad(a,b,c,d, 48,48,52,0.001f,false);
        for(int k=0;k<3;k++) prev[k]=cur[k];
    }
}

// Short rustic roadside fence sections. Built from a few faceted posts and
// two plank rails in the existing static chunk buffer; no collision or draw pass.
static void lowPolyWoodFence(int i, int side, float off){
    float tx,tz; ptTan(i,tx,tz);
    const float half=8.0f;
    auto at=[&](float* p,float along,float y){
        const int idx=(i+(int)(along+N*1000))%N;
        float px[3]; rp(px,idx,side*off,gh(idx,side,off));
        p[0]=px[0]; p[1]=px[1]+y; p[2]=px[2];
    };
    // Posts at both ends and at the centre.
    for(int k=0;k<3;k++){
        const float along=-half+k*half;
        float base[3],top[3];
        at(base,along,0.04f); at(top,along,1.32f);
        cone(base[0],base[1],base[2],0.13f,1.28f,4,104,68,39,0.01f,0.25f);
        // Small pale cut cap.
        blob(top[0],top[1],top[2],0.14f,0.07f,150,112,72,0.005f,0.2f);
    }
    // Two sturdy horizontal rails between adjacent posts.
    for(int seg=0;seg<2;seg++){
        const float x0=-half+seg*half, x1=x0+half;
        for(int level=0;level<2;level++){
            const float y=level?0.96f:0.48f, thick=0.14f;
            float a[3],b[3],c[3],d[3];
            at(a,x0,y); at(b,x1,y); at(c,x1,y+thick); at(d,x0,y+thick);
            quad(a,b,c,d,level?132:118,level?88:76,level?49:42,0.01f,false);
            // A slim darker reverse face gives the plank a little thickness.
            at(a,x0,y); at(b,x0,y+thick); at(c,x1,y+thick); at(d,x1,y);
            quad(a,b,c,d,86,56,34,0.005f,false);
        }
    }
}

// Small static creek crossing: a timber footbridge, shallow blue stream,
// faceted waterfall lip and a few low-poly rocks. All geometry is baked into
// the existing road chunk buffer (no extra textures, shaders or draw calls).
static void lowPolyCreekBridge(int i, int side){
    float tx, tz; ptTan(i, tx, tz);
    const float offC = BAR + 25.0f;
    const float ground = gh(i, side, offC);
    const float waterY = ground + 0.035f;
    auto at = [&](float* p, float along, float off, float y){
        p[0] = CL[i][0] + tx * along + tz * side * off;
        p[1] = y;
        p[2] = CL[i][1] + tz * along - tx * side * off;
    };

    // Narrow stream running away from the road, with darker banks.
    float a[3], b[3], c[3], d[3];
    at(a,-2.15f,BAR+14.0f,waterY); at(b,2.15f,BAR+14.0f,waterY);
    at(c,2.15f,BAR+38.0f,waterY-0.02f); at(d,-2.15f,BAR+38.0f,waterY-0.02f);
    quad(a,b,c,d,48,142,184,0.015f,false);
    at(a,-2.5f,BAR+14.0f,ground+0.045f); at(b,-2.12f,BAR+14.0f,ground+0.045f);
    at(c,-2.12f,BAR+38.0f,ground+0.025f); at(d,-2.5f,BAR+38.0f,ground+0.025f);
    quad(a,b,c,d,86,104,82,0.02f,false);
    at(a,2.12f,BAR+14.0f,ground+0.045f); at(b,2.5f,BAR+14.0f,ground+0.045f);
    at(c,2.5f,BAR+38.0f,ground+0.025f); at(d,2.12f,BAR+38.0f,ground+0.025f);
    quad(a,b,c,d,92,108,80,0.02f,false);

    // Wooden deck laid across the stream; the deck sits above the water.
    const float deckY = ground + 0.62f;
    at(a,-4.25f,offC-2.9f,deckY); at(b,4.25f,offC-2.9f,deckY);
    at(c,4.25f,offC+2.9f,deckY); at(d,-4.25f,offC+2.9f,deckY);
    quad(a,b,c,d,126,82,48,0.015f,false);
    // Individual plank seams / lighter boards.
    for(int k=0;k<8;k++){
        const float o0=offC-2.72f+k*0.77f, o1=o0+0.61f;
        at(a,-4.08f,o0,deckY+0.018f); at(b,4.08f,o0,deckY+0.018f);
        at(c,4.08f,o1,deckY+0.018f); at(d,-4.08f,o1,deckY+0.018f);
        quad(a,b,c,d,(k&1)?150:164,(k&1)?101:112,(k&1)?58:66,0.01f,false);
    }
    // Four short legs and two simple handrails.
    for(int u=-1;u<=1;u+=2) for(int v=-1;v<=1;v+=2){
        const float x=u*3.82f, o=offC+v*2.52f;
        at(a,x-0.12f,o-0.12f,ground-0.05f); at(b,x+0.12f,o-0.12f,ground-0.05f);
        at(c,x+0.12f,o+0.12f,ground-0.05f); at(d,x-0.12f,o+0.12f,ground-0.05f);
        float top[3]; at(top,x,o,deckY+0.72f);
        tri(a,b,top,96,62,39,0.01f,false); tri(b,c,top,96,62,39,0.01f,false);
        tri(c,d,top,96,62,39,0.01f,false); tri(d,a,top,96,62,39,0.01f,false);
    }
    for(int v=-1;v<=1;v+=2){
        const float o=offC+v*2.52f;
        at(a,-4.05f,o,deckY+0.72f); at(b,4.05f,o,deckY+0.72f);
        at(c,4.05f,o,deckY+0.98f); at(d,-4.05f,o,deckY+0.98f);
        quad(a,b,c,d,112,72,43,0.01f,false);
    }

    // Small waterfall at the far end of the creek and a lower blue plunge pool.
    const float lip=BAR+37.5f;
    at(a,-2.12f,lip,ground+0.22f); at(b,2.12f,lip,ground+0.22f);
    at(c,2.12f,lip,ground-0.82f); at(d,-2.12f,lip,ground-0.82f);
    quad(a,b,c,d,72,174,207,0.01f,false);
    at(a,-2.8f,lip+0.4f,ground-0.78f); at(b,2.8f,lip+0.4f,ground-0.78f);
    at(c,2.8f,lip+4.2f,ground-0.78f); at(d,-2.8f,lip+4.2f,ground-0.78f);
    quad(a,b,c,d,42,126,170,0.02f,false);

    // Faceted boulders frame the crossing without entering the road corridor.
    blob(CL[i][0]+tx*(-3.1f)+tz*side*(BAR+16.0f),ground+0.02f,
         CL[i][1]+tz*(-3.1f)-tx*side*(BAR+16.0f),1.0f,0.72f,104,108,104,0.02f,0.4f);
    blob(CL[i][0]+tx*(3.2f)+tz*side*(BAR+35.0f),ground+0.01f,
         CL[i][1]+tz*(3.2f)-tx*side*(BAR+35.0f),1.25f,0.82f,116,112,100,0.02f,1.1f);
}

static void build(){
    prep(); for (int k = 0; k < NCH; k++) gVc[k].clear(); gCh = 0;
    // ---- road: asphalt, kerbs, edge lines, dashed centre line, start line ----
    for (int i = 0; i < N; i++){
        const int j = i + 1; gCh = (i % N) / CHS; float a[3], b[3], c[3], d[3];
        // v101: dark charcoal asphalt, crisp continuous white edge lines and broken white centre line.
        const float hwi=roadHalfWidth(i), hwj=roadHalfWidth(j);
        rp(a, i, -hwi, roadSurfaceY(i,-hwi)); rp(b, i, hwi, roadSurfaceY(i,hwi));
        rp(c, j, hwj, roadSurfaceY(j,hwj)); rp(d, j, -hwj, roadSurfaceY(j,-hwj)); quad(a, b, c, d, 48, 50, 55, 0.055f, false);
        for (int side = -1; side <= 1; side += 2){
            const float eo = side * (hwi - 0.18f), ei = side * (hwi - 0.42f);
            const float eoj = side * (hwj - 0.18f), eij = side * (hwj - 0.42f);
            rp(a, i, ei, roadSurfaceY(i,ei) + 0.014f); rp(b, i, eo, roadSurfaceY(i,eo) + 0.014f);
            rp(c, j, eoj, roadSurfaceY(j,eoj) + 0.014f); rp(d, j, eij, roadSurfaceY(j,eij) + 0.014f);
            quad(a, b, c, d, 242, 244, 246, 0.f, false);
        }
        // 2.4 m white dash / 3.6 m gap; aligned to the road tangent, not the world axes.
        if ((i % 3) == 0){
            rp(a, i, -0.13f, roadSurfaceY(i,-0.13f) + 0.016f); rp(b, i, 0.13f, roadSurfaceY(i,0.13f) + 0.016f);
            rp(c, i, 0.13f, roadSurfaceY(i,0.13f) + 0.016f); rp(d, i, -0.13f, roadSurfaceY(i,-0.13f) + 0.016f);
            float t0x, t0z; ptTan(i, t0x, t0z);
            c[0] += t0x * 2.4f; c[2] += t0z * 2.4f; d[0] += t0x * 2.4f; d[2] += t0z * 2.4f;
            quad(a, b, c, d, 246, 247, 248, 0.f, false);
        }
    }
    { gCh = 0;   // start / finish: a black and white chequered strip across the road at point 0 (2 rows of 10 squares) + a low gantry
        const float startHW = roadHalfWidth(0); const float sq = 2.f * startHW / 10.f; float tx, tz; ptTan(0, tx, tz);
        for (int row = 0; row < 2; row++) for (int k = 0; k < 10; k++){
            const float o0 = -startHW + k * sq, o1 = o0 + sq, f0 = (row - 1) * 0.9f, f1 = f0 + 0.9f; const bool w = ((row + k) & 1) != 0; float a[3], b[3], c[3], d[3];
            auto at = [&](float* o, float off, float fw){ o[0] = CL[0][0] + tz * off + tx * fw; o[1] = ROADY + 0.02f; o[2] = CL[0][1] - tx * off + tz * fw; };
            at(a, o0, f0); at(b, o1, f0); at(c, o1, f1); at(d, o0, f1); quad(a, b, c, d, w ? 245.f : 30.f, w ? 245.f : 30.f, w ? 245.f : 34.f, 0.f, false); }
        for (int s = -1; s <= 1; s += 2){ float a[3], b[3], c[3], d[3]; const float o = s * (HW + KERB + 0.2f), w = 0.35f;
            auto at = [&](float* p, float off, float y, float fw){ p[0] = CL[0][0] + tz * off + tx * fw; p[1] = y; p[2] = CL[0][1] - tx * off + tz * fw; };
            at(a, o - w, 0, -w); at(b, o + w, 0, -w); at(c, o + w, 5.2f, -w); at(d, o - w, 5.2f, -w); quad(a, b, c, d, 230, 60, 60, 0.f);
            at(a, o - w, 0, w); at(b, o + w, 0, w); at(c, o + w, 5.2f, w); at(d, o - w, 5.2f, w); quad(a, b, c, d, 200, 45, 50, 0.f);
            at(a, o - w, 0, -w); at(b, o - w, 0, w); at(c, o - w, 5.2f, w); at(d, o - w, 5.2f, -w); quad(a, b, c, d, 215, 52, 56, 0.f);
            at(a, o + w, 0, -w); at(b, o + w, 0, w); at(c, o + w, 5.2f, w); at(d, o + w, 5.2f, -w); quad(a, b, c, d, 215, 52, 56, 0.f); }
        float a[3], b[3], c[3], d[3]; const float o = HW + KERB + 0.2f;
        auto at = [&](float* p, float off, float y, float fw){ p[0] = CL[0][0] + tz * off + tx * fw; p[1] = y; p[2] = CL[0][1] - tx * off + tz * fw; };
        at(a, -o, 4.6f, -0.6f); at(b, o, 4.6f, -0.6f); at(c, o, 5.6f, -0.6f); at(d, -o, 5.6f, -0.6f); quad(a, b, c, d, 250, 250, 250, 0.f);
        at(a, -o, 5.6f, -0.6f); at(b, o, 5.6f, -0.6f); at(c, o, 5.6f, 0.6f); at(d, -o, 5.6f, 0.6f); quad(a, b, c, d, 40, 44, 56, 0.f);
        at(a, -o, 4.6f, 0.6f); at(b, o, 4.6f, 0.6f); at(c, o, 5.6f, 0.6f); at(d, -o, 5.6f, 0.6f); quad(a, b, c, d, 60, 110, 230, 0.f);
    }
    // ---- broad gravel shoulder: 4 m of usable runoff between asphalt edge and W-beam ----
    for (int i = 0; i < N; i++){
        const int j = i + 1; gCh = (i % N) / CHS; float a[3], b[3], c[3], d[3];
        for (int s = -1; s <= 1; s += 2){
            const float o0 = roadHalfWidth(i) + 0.20f, o1 = BAR + 0.5f;
            rp(a, i, s * o0, ROADY + 0.008f); rp(b, i, s * o1, ROADY + 0.008f); rp(c, j, s * o1, ROADY + 0.008f); rp(d, j, s * o0, ROADY + 0.008f);
            quad(a, b, c, d, 104.f, 106.f, 114.f, 0.06f, false);
        }
    }
    // ---- corner-specific drift runoff, tyre marks and advance warning signs.
    // These are static triangles in the existing chunk buffers (no new draw calls).
    for (int i=0;i<N;i++){
        const int j=(i+1)%N; const float turn=lowPolyCornerTurn(i);
        if (std::fabs(turn) < 0.18f) continue;
        gCh=(i%N)/CHS; const int outer=(turn>0.f)?-1:1;
        // Wide, textured gravel apron on the outside of the bend, ending before the rail.
        const float o0=roadHalfWidth(i)+0.24f, o1=BAR-0.24f;
        float a[3],b[3],c[3],d[3];
        rp(a,i,outer*o0,ROADY+0.012f); rp(b,i,outer*o1,ROADY+0.012f);
        rp(c,j,outer*o1,ROADY+0.012f); rp(d,j,outer*o0,ROADY+0.012f);
        const float grit= (i%5)*1.4f;
        quad(a,b,c,d,132.f+grit,124.f+grit,108.f+grit,0.045f,false);
        // A few subtle scattered gravel flecks; deterministic and very low triangle count.
        if ((i%3)==0){
            float tx,tz; ptTan(i,tx,tz); const float mid=(o0+o1)*0.5f;
            const float px=CL[i][0]+tz*outer*mid+tx*0.7f, pz=CL[i][1]-tx*outer*mid+tz*0.7f;
            blob(px,ROADY+0.025f,pz,0.18f,0.018f,91,88,82,0.f,(float)i*0.13f);
        }
        // Twin dark tyre traces across the asphalt in selected drift sections.
        for(int lane=0;lane<2;lane++){
            const float center=outer*(2.65f+(lane?0.42f:-0.42f)), half=0.075f;
            rp(a,i,center-half,ROADY+0.022f); rp(b,i,center+half,ROADY+0.022f);
            rp(c,j,center+half,ROADY+0.022f); rp(d,j,center-half,ROADY+0.022f);
            quad(a,b,c,d,31.f,32.f,34.f,0.f,false);
        }
        // Sign only at the beginning of each bend run; placed about 45 m in advance.
        const float prev=std::fabs(lowPolyCornerTurn((i+N-1)%N));
        if (prev < 0.18f){ const int si=(i+N-11)%N; gCh=(si%N)/CHS; lowPolyCurveSign(si,outer,turn>0.f); }
    }
    // ---- silver/grey W-beam guardrail: continuous corrugated steel rail, regular steel posts and visible mounting brackets.
    // Rail top is 0.80 m; the corrugated beam itself is 0.30 m tall. Inner beam face remains at BAR for matching collision.
    for (int i = 0; i < N; i++){
        const int j = (i + 1) % N; gCh = i / CHS;
        for (int side = -1; side <= 1; side += 2){
            // W-beam's folded profile: five height stations create two shallow outward ribs.
            const float yy[5] = {0.50f, 0.575f, 0.65f, 0.725f, 0.80f};
            const float oo[5] = {0.00f, 0.075f, 0.015f, 0.075f, 0.00f};
            for (int k = 0; k < 4; ++k){
                float a[3], b[3], c[3], d[3];
                rp(a, i, side * (BAR + oo[k]), yy[k]); rp(b, j, side * (BAR + oo[k]), yy[k]);
                rp(c, j, side * (BAR + oo[k+1]), yy[k+1]); rp(d, i, side * (BAR + oo[k+1]), yy[k+1]);
                const float shade = (k == 1 || k == 3) ? 1.0f : 0.84f;
                quad(a, b, c, d, 174.f*shade, 181.f*shade, 190.f*shade, 0.f, false);
            }
            // Thin bright upper edge catches light without becoming a bulky wall.
            { float a[3], b[3], c[3], d[3];
              rp(a,i,side*(BAR+0.005f),0.80f); rp(b,j,side*(BAR+0.005f),0.80f);
              rp(c,j,side*(BAR+0.035f),0.80f); rp(d,i,side*(BAR+0.035f),0.80f);
              quad(a,b,c,d,218.f,222.f,228.f,0.f,false); }
        }
    }
    // Steel C-channel posts every ~4 m (one track sample), with a mounting plate and short support arm.
    for (int i = 0; i < N; i++){
        gCh = i / CHS;
        for (int side = -1; side <= 1; side += 2){
            const float pc = BAR + 0.22f, halfT = 0.075f, halfN = 0.065f;
            auto postPt = [&](float* p, float tangent, float normal, float y){
                float tx, tz; ptTan(i, tx, tz);
                p[0] = CL[i][0] + tz * (side * normal) + tx * tangent;
                p[1] = y;
                p[2] = CL[i][1] - tx * (side * normal) + tz * tangent;
            };
            float a[3],b[3],c[3],d[3];
            // Four faces of a slim galvanized steel post, 0.80 m high.
            postPt(a,-halfT,pc-halfN,GROUNDY); postPt(b, halfT,pc-halfN,GROUNDY); postPt(c, halfT,pc-halfN,0.80f); postPt(d,-halfT,pc-halfN,0.80f); quad(a,b,c,d,112,120,130,0,false);
            postPt(a, halfT,pc+halfN,GROUNDY); postPt(b,-halfT,pc+halfN,GROUNDY); postPt(c,-halfT,pc+halfN,0.80f); postPt(d, halfT,pc+halfN,0.80f); quad(a,b,c,d,82,90,101,0,false);
            postPt(a,-halfT,pc-halfN,0.80f); postPt(b,-halfT,pc+halfN,0.80f); postPt(c, halfT,pc+halfN,0.80f); postPt(d, halfT,pc-halfN,0.80f); quad(a,b,c,d,158,165,174,0,false);
            // Short steel spacer/bracket joins post to the W-beam; visible as a grey mounting plate.
            postPt(a,-0.10f,BAR+0.015f,0.645f); postPt(b,0.10f,BAR+0.015f,0.645f);
            postPt(c,0.10f,BAR+0.205f,0.685f); postPt(d,-0.10f,BAR+0.205f,0.685f);
            quad(a,b,c,d,126,134,145,0,false);
            // Small paired fastener heads on the rail face at each post.
            for (int bolt = 0; bolt < 2; ++bolt){
                const float by = bolt ? 0.735f : 0.565f; float tx,tz; ptTan(i,tx,tz);
                const float bx = CL[i][0] + tz * side * (BAR + 0.018f), bz = CL[i][1] - tx * side * (BAR + 0.018f);
                blob(bx, by, bz, 0.025f, 0.018f, 218,222,228,0.f,0.f);
            }
        }
    }
    // ---- ground: ONLY a strip along the road, 40 .. 80 m wide each side (measured from the barrier, the width wanders smoothly), nothing else is drawn (optimisation) ----
    { const int COLS = 4;      // 4 patches across each side
      for (int i = 0; i < N; i++){ const int j = i + 1; gCh = (i % N) / CHS;
          for (int sd = -1; sd <= 1; sd += 2) for (int cI = 0; cI < COLS; cI++){
              const float f0 = (float)cI / COLS, f1 = (float)(cI + 1) / COLS; float a[3], b[3], c[3], d[3];
              { const float o0 = BAR + gw(i) * f0, o1 = BAR + gw(i) * f1, o2 = BAR + gw(j) * f1, o3 = BAR + gw(j) * f0;
              rp(a, i, sd * o0, gh(i, sd, o0)); rp(b, i, sd * o1, gh(i, sd, o1)); rp(c, j, sd * o2, gh(j, sd, o2)); rp(d, j, sd * o3, gh(j, sd, o3)); }
              const float cx = (a[0] + c[0]) * 0.5f, cz = (a[2] + c[2]) * 0.5f;           // colour by place, so overlapping patches inside tight bends match
              uint32_t h = (uint32_t)((int)std::floor(cx / 24.f) * 73856093 ^ (int)std::floor(cz / 24.f) * 19349663); h ^= h >> 13; h *= 1274126177u; const float k = ((h >> 8) & 0xffff) / 65535.f;
              const float tw = tropW(i), r = (74 + 28 * k) * (1.f - 0.62f * tw) + 214.f * 0.62f * tw, g = (170 + 36 * k) * (1.f - 0.62f * tw) + 196.f * 0.62f * tw, bl = (82 + 22 * k) * (1.f - 0.62f * tw) + 128.f * 0.62f * tw;   // sandy in the tropical zone
              tri(a, b, c, r, g, bl, 0.f, false); tri(a, c, d, r * 0.93f, g * 0.95f, bl * 0.93f, 0.f, false); } } }
    // ---- three small wooden creek crossings and waterfalls, placed on
    // broad outer verges and assigned to the same static chunk as their road point.
    { const int creekPts[3] = {72, 238, 402}; const int creekSides[3] = {1, -1, 1};
      for(int q=0;q<3;q++){ const int i=creekPts[q]; gCh=(i%N)/CHS;
          if(gw(i) > 48.0f) lowPolyCreekBridge(i,creekSides[q]);
      }
    }
    // ---- low-poly boulder groups on selected open verges. Each group has
    // one larger anchor rock and one smaller companion; all remain beyond rails.
    { const int rockPts[10]={52,94,146,194,256,370,430,466,490,22};
      const int rockSides[10]={1,-1,1,-1,1,-1,1,-1,1,-1};
      for(int q=0;q<10;q++){
          const int i=rockPts[q]; gCh=(i%N)/CHS;
          if(tropW(i)>0.25f || gw(i)<43.0f) continue;
          const int side=rockSides[q];
          const float off=BAR+10.5f+(q%3)*3.2f;
          lowPolyBoulder(i,side,-1.8f,off,1.65f+(q%3)*0.35f,0.72f+(q%2)*0.18f,104.f+(q%4)*5.f,q*0.37f);
          lowPolyBoulder(i,side, 2.4f,off+2.1f,0.88f+(q%2)*0.22f,0.46f,126.f+(q%3)*4.f,q*0.61f);
      }
    }
    // ---- outer-corner rock faces and boulders; the inside of each corner stays open for sightlines.
    { const int crPts[8]={42,88,142,188,244,316,388,452};
      for(int q=0;q<8;q++){ const int i=crPts[q]; const float turn=lowPolyCornerTurn(i); if(std::fabs(turn)<0.16f) continue;
        const int side=turn>0.f?-1:1; gCh=(i%N)/CHS; const float off=BAR+18.f+(q%2)*4.f;
        lowPolyBoulder(i,side,-2.5f,off,3.4f+(q%3)*0.55f,1.45f+(q%2)*0.25f,94.f+(q%4)*5.f,q*0.41f);
        lowPolyBoulder(i,side, 3.0f,off+3.0f,1.65f,0.82f,118.f+(q%3)*4.f,q*0.63f);
        // Faceted mountain shoulder behind the rocks, well outside the barrier.
        float tx,tz; ptTan(i,tx,tz); const float mx=CL[i][0]+tz*side*(off+10.f), mz=CL[i][1]-tx*side*(off+10.f), my=gh(i,side,off+10.f);
        cone(mx,my,mz,5.8f,7.5f,5,91,91,88,0.035f,q*0.29f);
      }
    }
    // ---- roadside utility line: spaced timber poles with three sagging cables.
    // Kept on the outer verge, away from tight bends and the driving sightline.
    { const int polePts[9]={12,68,124,180,236,292,348,404,460};
      const int poleSides[9]={1,1,-1,-1,1,1,-1,-1,1};
      for(int q=0;q<9;q++){
          const int i=polePts[q], side=poleSides[q]; gCh=(i%N)/CHS;
          if(tropW(i)>0.25f || gw(i)<43.0f) continue;
          const float off=BAR+24.0f;
          lowPolyPowerPole(i,side,off);
          if(q<8){
              const int j=polePts[q+1];
              if(tropW(j)<=0.25f && gw(j)>=43.0f){
                  lowPolyPowerWire(i,j,side,off,-0.78f);
                  lowPolyPowerWire(i,j,side,off,0.0f);
                  lowPolyPowerWire(i,j,side,off,0.78f);
              }
          }
      }
    }
    // ---- sparse rustic wooden fences beside open verges; kept well outside
    // the guardrail and away from the creek crossing display areas.
    { const int fencePts[8]={34,118,166,214,286,334,454,478};
      const int fenceSides[8]={-1,1,-1,1,1,-1,1,-1};
      for(int q=0;q<8;q++){ const int i=fencePts[q]; gCh=(i%N)/CHS;
          if(tropW(i)<0.5f && gw(i)>42.0f) lowPolyWoodFence(i,fenceSides[q],BAR+19.0f+(q%2)*3.0f);
      }
    }
    // ---- mixed low-poly woodland. Sparse, staggered rows begin well beyond the
    // guardrail so the driving sightline stays open; only static triangles are added.
    for (int side = -1; side <= 1; side += 2) for (int i = 2; i < N; i += 8){
        gCh = (i % N) / CHS;
        if (tropW(i) >= 0.5f || rnd() < 0.16f) continue;
        const float ct=lowPolyCornerTurn(i); const bool corner=std::fabs(ct)>=0.18f; const int outer=ct>0.f?-1:1;
        if(corner && side!=outer) continue; // keep the inside of corners visually open
        const float off = BAR + (corner ? 22.0f : 12.0f) + rnd()*(corner ? 15.0f : 18.0f);
        const float GY = gh(i, side, off); float p[3]; rp(p, i, side*off, GY);
        const float sc = 0.82f + rnd()*0.48f, tint = rnd();
        // Rotate the three featured species through the loop, with more Birch/Pine
        // in the quieter stretches and Cypress concentrated around tighter bends.
        float tx0,tz0,tx1,tz1; ptTan(i,tx0,tz0); ptTan((i+8)%N,tx1,tz1);
        const float bend = 1.f - std::max(-1.f,std::min(1.f,tx0*tx1+tz0*tz1));
        const float pick = rnd();
        int species = (bend > 0.045f && pick < 0.34f) ? 1 : (pick < 0.58f ? 2 : (pick < 0.76f ? 3 : 0));
        lowTree(species,p[0],GY,p[2],sc,rnd()*3.0f,tint);
    }
    // ---- small understory: widely spaced Bushes and Ferns, never in the
    // immediate shoulder / guardrail corridor; no animated particles.
    for (int side = -1; side <= 1; side += 2) for (int i = 5; i < N; i += 16){
        gCh = (i % N) / CHS; if (tropW(i) >= 0.5f || rnd() < 0.28f) continue;
        const float ct=lowPolyCornerTurn(i); if(std::fabs(ct)>=0.18f && side!=(ct>0.f?-1:1)) continue;
        const float off = BAR + 13.0f + rnd()*8.0f, GY = gh(i,side,off);
        float p[3]; rp(p,i,side*off,GY);
        lowBush(p[0],GY,p[2],0.72f+rnd()*0.32f,rnd(),(i%3)==0);
    }
    // ---- coconut palms in the tropical zone, both sides, close to the road and a second row behind ----
    for (int side = -1; side <= 1; side += 2) for (int i = 0; i < N; i += 6){
        gCh = (i % N) / CHS; if (tropW(i) < 0.5f) continue; if (rnd() < 0.12f) continue;
        const float off = BAR + 9.0f + rnd() * 5.0f, sc = 0.82f + rnd() * 0.38f;
        palm(i, side, off, (0.25f + rnd() * 0.75f), sc, rnd() * 3.f);                                  // leaning towards the road
        if (rnd() < 0.38f) palm((i + 1) % N, side, BAR + 18.f + rnd() * 8.f, (rnd() - 0.5f) * 1.0f, 0.78f + rnd() * 0.35f, rnd() * 3.f);   // second row
    }
    houses();
}
// ================= low poly GRASS: alpha-tested texture tufts =================
// The texture is generated here at start-up (128x128 RGBA, no asset file): 7 sharp faceted blades fanning out of one root, every blade split into a light and a dark half. Transparent texels are discarded in the fragment shader (alpha test).
// Each tuft is two crossed vertical quads (4 triangles). Tufts are scattered on the ground strip beside the road and are skipped beyond 170 m.
struct GV { float x, y, z, u, v; uint8_t r, g, b, a; };
static std::vector<GV> gGV; static std::vector<GV> gGVc[NCH]; static GLuint gGTex = 0, gGProg = 0, gGVao = 0, gGVbo = 0; static GLsizei gGCount = 0; static GLint uGVP = -1, uGEye = -1, uGFog = -1, uGTex = -1;
static bool inPoly(const float* px, const float* py, int n, float x, float y){ bool in = false; for (int i = 0, j = n - 1; i < n; j = i++) if (((py[i] > y) != (py[j] > y)) && (x < (px[j] - px[i]) * (y - py[i]) / (py[j] - py[i]) + px[i])) in = !in; return in; }
static void grassTexture(std::vector<uint8_t>& out, int S){
    // blade: base x, half width, mid (x, y), tip (x, y), left half colour, right half colour. Drawn back to front.
    struct Bl { float bx, w, mx, my, tx, ty; uint8_t cl[3], cr[3]; };
    const Bl B[7] = {
        {0.43f, 0.040f, 0.41f, 0.50f, 0.37f, 0.96f, {150, 205, 78}, {120, 182, 62}},     // inner left, upright
        {0.50f, 0.045f, 0.52f, 0.55f, 0.50f, 1.00f, {170, 214, 92}, {132, 190, 70}},     // inner middle
        {0.57f, 0.042f, 0.62f, 0.48f, 0.69f, 0.82f, {160, 208, 84}, {124, 184, 64}},     // inner right, leaning
        {0.33f, 0.070f, 0.21f, 0.44f, 0.03f, 0.86f, {146, 196, 84}, {118, 172, 64}},     // outer left, long, curved outwards
        {0.66f, 0.075f, 0.81f, 0.40f, 0.98f, 0.80f, {128, 214, 80}, {84, 160, 52}},      // outer right, long
        {0.41f, 0.060f, 0.45f, 0.30f, 0.30f, 0.58f, {96, 164, 66}, {66, 130, 48}},       // dark front blade, short
        {0.56f, 0.085f, 0.69f, 0.26f, 0.88f, 0.54f, {140, 224, 88}, {90, 168, 56}}};      // bright front blade
    out.assign((size_t)S * S * 4, 0);
    for (int i = 0; i < S * S; i++){ out[i * 4] = 110; out[i * 4 + 1] = 176; out[i * 4 + 2] = 64; out[i * 4 + 3] = 0; }   // transparent texels keep a green colour (no dark fringes when filtered / mipmapped)
    for (int k = 0; k < 7; k++){ const Bl& b = B[k];
        const float lx[5] = {b.bx - b.w, b.bx, b.mx, b.tx, b.mx - b.w * 0.8f}, ly[5] = {0.f, 0.f, b.my, b.ty, b.my};
        const float rx[5] = {b.bx, b.bx + b.w, b.mx + b.w * 0.8f, b.tx, b.mx}, ry[5] = {0.f, 0.f, b.my, b.ty, b.my};
        for (int yy = 0; yy < S; yy++) for (int xx = 0; xx < S; xx++){
            const float x = (xx + 0.5f) / S, y = 1.f - (yy + 0.5f) / S; const uint8_t* c = nullptr;
            if (inPoly(lx, ly, 5, x, y)) c = b.cl; else if (inPoly(rx, ry, 5, x, y)) c = b.cr; if (!c) continue;
            const float sh = 0.72f + 0.28f * std::min(1.f, y * 1.6f); uint8_t* o = &out[((size_t)yy * S + xx) * 4]; o[0] = cl(c[0] * sh); o[1] = cl(c[1] * sh); o[2] = cl(c[2] * sh); o[3] = 255; }
    }
}
static void buildGrass(){
    for (int k = 0; k < NCH; k++) gGVc[k].clear();
    for (int side = -1; side <= 1; side += 2) for (int i = 0; i < N; i++) for (int n = 0; n < 3; n++){
        gCh = i / CHS; const float wd = 1.0f + rnd() * 1.3f; const float off = BAR + 0.45f + 0.35f + wd * 0.5f + std::pow(rnd(), 1.5f) * 34.f; if (off - BAR > gw(i) - 2.f) continue;   // always OUTSIDE the guardrail (0.45 m thick) with the whole tuft width clear of it, never on the road side
        float p[3]; rp(p, i, side * off, 0.f); float tx, tz; ptTan(i, tx, tz); const float al = rnd() * 4.f; p[0] += tx * al; p[2] += tz * al;
        const int ii = ((i % N) + 0) % N; const float GY = gh(ii, side, off);
        const float ht = (0.65f + rnd() * 0.75f) * (0.6f + 0.4f * wd), a0 = rnd() * 3.14159f, br = 0.86f + rnd() * 0.30f, tw = tropW(i);
        const uint8_t R = cl(255 * br), G = cl(255 * br * (1.f - 0.10f * tw)), Bc = cl(255 * br * (1.f - 0.50f * tw));      // yellower in the tropical zone
        for (int q = 0; q < 2; q++){ const float a = a0 + q * 1.5707963f, dx = std::cos(a) * wd * 0.5f, dz = std::sin(a) * wd * 0.5f; const float fl = (rnd() < 0.5f) ? 0.f : 1.f;
            const float u0 = fl, u1 = 1.f - fl; const float y0 = GY - 0.04f, y1 = GY + ht;
            const GV v0 = {p[0] - dx, y0, p[2] - dz, u0, 1.f, R, G, Bc, 255}, v1 = {p[0] + dx, y0, p[2] + dz, u1, 1.f, R, G, Bc, 255}, v2 = {p[0] + dx, y1, p[2] + dz, u1, 0.f, R, G, Bc, 255}, v3 = {p[0] - dx, y1, p[2] - dz, u0, 0.f, R, G, Bc, 255};   // v: the texture's first row (the blade tips) is v = 0, so the tips go on the TOP edge of the quad (was upside down)
            std::vector<GV>& go = gGVc[gCh]; go.push_back(v0); go.push_back(v1); go.push_back(v2); go.push_back(v0); go.push_back(v2); go.push_back(v3); }
    }
}
static void initGrass(){
    buildGrass(); packChunks(gGVc, gGV, gGCk); gGCount = (GLsizei)gGV.size();
    const int S = 64; std::vector<uint8_t> px; grassTexture(px, S);
    glGenTextures(1, &gGTex); glBindTexture(GL_TEXTURE_2D, gGTex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    const char* vs = "#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec2 t; layout(location=2) in vec4 c; uniform mat4 uVP; out vec2 vT; out vec3 vC; out vec3 vW; void main(){ vW = p; vT = t; vC = c.rgb; gl_Position = uVP * vec4(p, 1.0); }";
    const char* fs = "#version 300 es\nprecision mediump float; in vec2 vT; in vec3 vC; in vec3 vW; uniform sampler2D uTex; uniform vec3 uEye; uniform vec3 uFog; out vec4 o; void main(){ vec4 tx = texture(uTex, vT); if (tx.a < 0.5) discard; float dd = length(vW - uEye); if (dd > 170.0) discard; float f = smoothstep(150.0, 480.0, dd); o = vec4(mix(tx.rgb * vC, uFog, f), 1.0); }";
    auto mk = [](GLenum t, const char* s){ GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &s, nullptr); glCompileShader(sh); return sh; };
    GLuint v = mk(GL_VERTEX_SHADER, vs), f = mk(GL_FRAGMENT_SHADER, fs); gGProg = glCreateProgram(); glAttachShader(gGProg, v); glAttachShader(gGProg, f); glLinkProgram(gGProg); glDeleteShader(v); glDeleteShader(f);
    uGVP = glGetUniformLocation(gGProg, "uVP"); uGFog = glGetUniformLocation(gGProg, "uFog"); uGEye = glGetUniformLocation(gGProg, "uEye"); uGTex = glGetUniformLocation(gGProg, "uTex");
    glGenVertexArrays(1, &gGVao); glGenBuffers(1, &gGVbo); glBindVertexArray(gGVao); glBindBuffer(GL_ARRAY_BUFFER, gGVbo); glBufferData(GL_ARRAY_BUFFER, gGV.size() * sizeof(GV), gGV.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GV), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(GV), (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(GV), (void*)20);
    glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0); gGV.clear(); gGV.shrink_to_fit();
}
// ================= low poly BIRDS: flocks gliding over the loop =================
// Every bird is 16 flat-shaded triangles (body, 2 x 2-piece wings that flap, tail, beak). Flocks fly along the loop in a V shape at 15..45 m, some the same way as the car, some against it.
// The vertices are rebuilt on the CPU every frame (a few hundred at most: only birds within 450 m of the camera) and drawn with the same flat colour shader as the map.
static const int NFLOCK = 7, FSIZE = 5;
static GLuint gBVao = 0, gBVbo = 0; static std::vector<V> gBV;
struct Flock { float s0, speed, lat, alt, ph; int dir; float r, g, b, wr, wg, wb; };
static const Flock FL[NFLOCK] = {
    {  150.f, 12.f,  22.f, 26.f, 0.3f,  1, 245, 245, 248,  70,  78,  96},    // white gulls, dark wing tips
    {  620.f, 15.f, -30.f, 34.f, 1.9f, -1, 236, 150, 120, 120,  70,  70},    // coral birds
    { 1100.f, 11.f,  40.f, 22.f, 3.1f,  1, 120, 170, 225,  60,  90, 150},    // blue birds
    { 1500.f, 14.f, -18.f, 40.f, 4.4f,  1, 250, 214,  96, 160, 110,  40},    // yellow birds
    {  900.f, 13.f,  16.f, 30.f, 2.2f, -1, 240, 240, 236,  96, 100, 110},    // white gulls again
    { 1800.f, 10.f, -45.f, 18.f, 5.2f,  1, 168, 140, 214,  96,  80, 150},    // purple birds
    {  380.f, 16.f,  34.f, 44.f, 0.9f, -1, 255, 255, 255, 110, 120, 140}};   // high, fast, white
static void btri(const float* a, const float* b, const float* c, float r, float g, float bl){
    float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2], vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx; const float l = std::sqrt(nx * nx + ny * ny + nz * nz); float k = 1.f;
    if (l > 1e-9f){ nx /= l; ny /= l; nz /= l; if (ny < 0){ nx = -nx; ny = -ny; nz = -nz; } const float d = nx * 0.42f + ny * 0.80f + nz * 0.43f; k = 0.62f + 0.52f * std::max(0.f, d); }
    const uint8_t R = cl(r * k), G = cl(g * k), B = cl(bl * k);
    gBV.push_back({a[0], a[1], a[2], R, G, B, 255}); gBV.push_back({b[0], b[1], b[2], R, G, B, 255}); gBV.push_back({c[0], c[1], c[2], R, G, B, 255});
}
// one bird at world position (px,py,pz), heading h (forward = (sin h, cos h)), roll in radians, flap -1..1, size sc
static void bird(float px, float py, float pz, float h, float roll, float flap, float sc, const Flock& f){
    const float sh = std::sin(h), ch = std::cos(h), sr = std::sin(roll), cr = std::cos(roll);
    // local (x = right, y = up, z = forward) -> world
    auto W = [&](float* o, float x, float y, float z){ const float xr = x * cr - y * sr, yr = x * sr + y * cr; x = xr * sc; y = yr * sc; z *= sc;
        o[0] = px + x * ch + z * sh; o[1] = py + y; o[2] = pz - x * sh + z * ch; };
    float N[3], T[3], Tp[3], B[3], L[3], R[3];
    W(N, 0, 0, 0.7f); W(T, 0, 0, -0.7f); W(Tp, 0, 0.2f, 0.1f); W(B, 0, -0.16f, 0.1f); W(L, -0.15f, 0, 0.1f); W(R, 0.15f, 0, 0.1f);
    btri(N, R, Tp, f.r, f.g, f.b); btri(N, Tp, L, f.r, f.g, f.b); btri(T, Tp, R, f.r * 0.92f, f.g * 0.92f, f.b * 0.92f); btri(T, L, Tp, f.r * 0.92f, f.g * 0.92f, f.b * 0.92f);
    btri(N, B, R, f.r * 0.85f, f.g * 0.85f, f.b * 0.85f); btri(N, L, B, f.r * 0.85f, f.g * 0.85f, f.b * 0.85f); btri(T, R, B, f.r * 0.8f, f.g * 0.8f, f.b * 0.8f); btri(T, B, L, f.r * 0.8f, f.g * 0.8f, f.b * 0.8f);
    for (int s = -1; s <= 1; s += 2){   // wings: inner piece follows the flap, the outer piece lags behind and moves more
        float rf[3], rb[3], mf[3], mb[3], tip[3];
        W(rf, s * 0.12f, 0.02f, 0.38f); W(rb, s * 0.12f, 0.02f, -0.42f);
        W(mf, s * 0.95f, 0.45f * flap, 0.30f); W(mb, s * 0.95f, 0.45f * flap, -0.50f);
        W(tip, s * 1.85f, 1.05f * flap - 0.10f, -0.20f);
        btri(rf, mf, mb, f.r, f.g, f.b); btri(rf, mb, rb, f.r * 0.95f, f.g * 0.95f, f.b * 0.95f);
        btri(mf, tip, mb, f.wr, f.wg, f.wb);
    }
    float t0[3], t1[3], t2[3]; W(t0, 0, 0, -0.55f); W(t1, -0.32f, 0.0f, -1.15f); W(t2, 0.32f, 0.0f, -1.15f); btri(t0, t1, t2, f.wr, f.wg, f.wb);          // tail
    float b0[3], b1[3], b2[3]; W(b0, -0.07f, 0.0f, 0.62f); W(b1, 0.07f, 0.0f, 0.62f); W(b2, 0.0f, -0.03f, 1.0f); btri(b0, b1, b2, 255, 170, 40);          // beak
}
// ---- an airliner crossing the sky now and then: one pass every PERIOD seconds, on a straight line near where the camera was when the pass began (so it flies past, it does not follow the car) ----
static void plane(const float* eye, float t){
    const float PERIOD = 55.f, SPEED = 70.f, LEN = 1500.f, DUR = LEN / SPEED;
    static int lastIdx = -1; static float ax = 0.f, az = 0.f;
    const int idx = (int)std::floor(t / PERIOD); const float u = t - idx * PERIOD;
    if (idx != lastIdx){ lastIdx = idx; ax = eye[0]; az = eye[2]; }       // the pass is fixed in the world from here on
    if (u > DUR || t < 6.f) return;                                       // not on screen between passes (and none in the first seconds)
    const float ang = idx * 2.399963f, dx = std::sin(ang), dz = std::cos(ang), side = (idx & 1) ? 1.f : -1.f, lat = 230.f + 60.f * std::sin(idx * 1.3f);
    const float x = ax + dz * lat * side + dx * (u * SPEED - LEN * 0.5f), z = az - dx * lat * side + dz * (u * SPEED - LEN * 0.5f), y = 105.f + 28.f * std::sin(idx * 1.7f);
    const float h = std::atan2(dx, dz), sc = 12.f, sh = std::sin(h), ch = std::cos(h);
    auto W = [&](float* o, float lx, float ly, float lz){ lx *= sc; ly *= sc; lz *= sc; o[0] = x + lx * ch + lz * sh; o[1] = y + ly; o[2] = z - lx * sh + lz * ch; };
    float nose[3], tail[3]; W(nose, 0, 0, 1.0f); W(tail, 0, 0.05f, -1.0f);
    const float rx[4] = {0.09f, 0.f, -0.09f, 0.f}, ry[4] = {0.f, 0.09f, 0.f, -0.09f}; float A[4][3], B[4][3];
    for (int k = 0; k < 4; k++){ W(A[k], rx[k], ry[k], 0.55f); W(B[k], rx[k] * 0.8f, ry[k] * 0.8f + 0.03f, -0.7f); }
    for (int k = 0; k < 4; k++){ const int n = (k + 1) & 3; const float top = (ry[k] + ry[n]) > 0.f ? 1.f : ((ry[k] + ry[n]) < 0.f ? 0.8f : 0.92f);
        btri(nose, A[k], A[n], 244 * top, 246 * top, 250 * top);
        btri(A[k], A[n], B[n], 240 * top, 242 * top, 246 * top); btri(A[k], B[n], B[k], 240 * top, 242 * top, 246 * top);
        btri(B[k], B[n], tail, 226 * top, 230 * top, 238 * top); }
    for (int s = -1; s <= 1; s += 2){
        float a[3], b[3], c[3], d[3];
        W(a, s * 0.06f, -0.03f, 0.22f); W(b, s * 0.06f, -0.03f, -0.18f); W(c, s * 1.0f, 0.04f, -0.46f); W(d, s * 1.0f, 0.04f, -0.60f);    // swept main wing
        btri(a, c, d, 170, 178, 192); btri(a, d, b, 150, 158, 172);
        float e[3], f[3], g[3], hh[3]; W(e, s * 0.04f, 0.05f, -0.76f); W(f, s * 0.04f, 0.05f, -0.95f); W(g, s * 0.36f, 0.07f, -1.02f); W(hh, s * 0.36f, 0.07f, -1.08f);   // tail plane
        btri(e, g, hh, 176, 184, 198); btri(e, hh, f, 160, 168, 182);
        float en0[3], en1[3], en2[3]; W(en0, s * 0.36f, -0.10f, 0.10f); W(en1, s * 0.36f, -0.10f, -0.14f); W(en2, s * 0.36f, -0.01f, -0.02f); btri(en0, en1, en2, 90, 96, 108);   // engine
    }
    float f0[3], f1[3], f2[3]; W(f0, 0, 0.08f, -0.55f); W(f1, 0, 0.08f, -0.95f); W(f2, 0, 0.40f, -1.02f); btri(f0, f1, f2, 214, 56, 60);   // red tail fin
}
static void initBirds(){
    glGenVertexArrays(1, &gBVao); glGenBuffers(1, &gBVbo); glBindVertexArray(gBVao); glBindBuffer(GL_ARRAY_BUFFER, gBVbo);
    glBufferData(GL_ARRAY_BUFFER, (size_t)(NFLOCK * FSIZE * 48 + 160) * sizeof(V), nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*)12);
    glBindVertexArray(0); gBV.reserve((size_t)NFLOCK * FSIZE * 48 + 160);
}
static void drawBirds(const float* eye, float t){
    prep(); gBV.clear();
    for (int fi = 0; fi < NFLOCK; fi++){ const Flock& f = FL[fi];
        for (int k = 0; k < FSIZE; k++){
            const int m = k - FSIZE / 2;                                  // -2..2: V formation, leader in front
            const double back = std::abs(m) * 3.6 + 0.9 * (k & 1), side = m * 3.4;
            const double s = f.s0 + f.dir * (f.speed * t) - f.dir * back;
            const float ph = f.ph + k * 1.7f;
            const double lat = f.lat + 9.0 * std::sin(0.11 * t + f.ph) + side * f.dir;
            double x, z, h; pose(s, lat, x, z, h); if (f.dir < 0) h += 3.14159265;
            const float y = f.alt + 2.2f * std::sin(0.8f * t + ph) + 0.6f * m;
            const float dx = (float)x - eye[0], dz = (float)z - eye[2], dy = y - eye[1]; if (dx * dx + dy * dy + dz * dz > 450.f * 450.f) continue;
            const float glide = 0.5f + 0.5f * std::sin(0.35f * t + ph * 0.5f);               // 0 = gliding, 1 = flapping hard
            const float fl = std::sin((7.5f + 0.4f * k) * t + ph) * (0.25f + 0.75f * std::min(1.f, glide * 1.6f)) - 0.15f * (1.f - glide);
            const float roll = 0.18f * std::cos(0.11f * t + f.ph) * (float)f.dir;      // leans a little into the lazy S-curve of the flight path
            bird((float)x, y, (float)z, (float)h, roll, fl, 2.3f + 0.12f * (k & 1), f);
        }
    }
    plane(eye, t);
    if (gBV.empty()) return;
    glBindVertexArray(gBVao); glBindBuffer(GL_ARRAY_BUFFER, gBVbo); glBufferSubData(GL_ARRAY_BUFFER, 0, gBV.size() * sizeof(V), gBV.data());
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)gBV.size()); glBindVertexArray(0);
}
static void init(){
    if (gBuilt) return;
    // Keep this flag false until every CPU mesh and GPU resource is ready. The
    // caller runs this during nInit, where allocation failures are caught.
    build(); packChunks(gVc, gV, gCk); gCount = (GLsizei)gV.size();
    const char* vs = "#version 300 es\nlayout(location=0) in vec3 p; layout(location=1) in vec4 c; uniform mat4 uVP; out vec3 vC; out vec3 vW; void main(){ vW = p; vC = c.rgb; gl_Position = uVP * vec4(p, 1.0); }";
    const char* fs = "#version 300 es\nprecision mediump float; in vec3 vC; in vec3 vW; uniform vec3 uEye; uniform vec3 uFog; out vec4 o; void main(){ float dd = length(vW - uEye); float f = smoothstep(150.0, 480.0, dd); o = vec4(mix(vC, uFog, f), 1.0); }";
    auto mk = [](GLenum t, const char* s){ GLuint sh = glCreateShader(t); glShaderSource(sh, 1, &s, nullptr); glCompileShader(sh); return sh; };
    GLuint v = mk(GL_VERTEX_SHADER, vs), f = mk(GL_FRAGMENT_SHADER, fs); gProg = glCreateProgram(); glAttachShader(gProg, v); glAttachShader(gProg, f); glLinkProgram(gProg); glDeleteShader(v); glDeleteShader(f);
    uVP = glGetUniformLocation(gProg, "uVP"); uFog = glGetUniformLocation(gProg, "uFog"); uEye = glGetUniformLocation(gProg, "uEye");
    glGenVertexArrays(1, &gVao); glGenBuffers(1, &gVbo); glBindVertexArray(gVao); glBindBuffer(GL_ARRAY_BUFFER, gVbo);
    glBufferData(GL_ARRAY_BUFFER, gV.size() * sizeof(V), gV.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(V), (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*)12);
    glBindVertexArray(0); gV.clear(); gV.shrink_to_fit();
    initGrass(); initBirds();
    gBuilt = true;
}
static void draw(const float* VP, const float* eye, const float* fog, float tSec = 0.f){
    // A map can also be selected after the world has already been loaded. Keep
    // that late-init path guarded too, so a memory allocation failure never
    // escapes GLSurfaceView's render callback and kills the process.
    if (!gBuilt){ if (gInitFailed) return; try { init(); } catch (...) { gInitFailed = true; return; } }
    glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glUseProgram(gProg); glUniformMatrix4fv(uVP, 1, GL_FALSE, VP); glUniform3fv(uFog, 1, fog); glUniform3fv(uEye, 1, eye);
    Frustum::Planes fp; Frustum::build(VP, fp);
    glBindVertexArray(gVao); for (int k = 0; k < NCH; k++) if (chunkVisible(gCk[k], fp, eye, DRAWD)) glDrawArrays(GL_TRIANGLES, gCk[k].first, gCk[k].count); glBindVertexArray(0);
    drawBirds(eye, tSec);                                          // flocks of low poly birds (same shader, dynamic buffer)
    // grass tufts (alpha test: transparent texels are discarded in the shader, so they need no sorting and no blending)
    glUseProgram(gGProg); glUniformMatrix4fv(uGVP, 1, GL_FALSE, VP); glUniform3fv(uGFog, 1, fog); glUniform3fv(uGEye, 1, eye);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, gGTex); glUniform1i(uGTex, 0);
    glBindVertexArray(gGVao); for (int k = 0; k < NCH; k++) if (chunkVisible(gGCk[k], fp, eye, GRASSD)) glDrawArrays(GL_TRIANGLES, gGCk[k].first, gGCk[k].count); glBindVertexArray(0); glBindTexture(GL_TEXTURE_2D, 0);
}
// barrier collision: rigid-body corner impulses with reduced tangential scrape drag, so a glancing hit slides along the rail instead of sticking
static void collide(CarState& S, double dt){
    int seg; double fx, fz, d; nearest(S.x, S.z, seg, fx, fz, d);
    const double nx = TZ[seg], nz = -TX[seg];
    const double LIM = BAR - 0.04, SKIN = 0.05, HL = 2.25, HWd = 0.95;
    const double M = Veh::MASS, IZ = Veh::IZ, MU = 0.16, YAWK = 0.34;
    if (std::fabs(d) < LIM - 2.5) return;
    const double sH = std::sin(S.heading), cH = std::cos(S.heading);
    for (int sg = 1; sg >= -1; sg -= 2){
        const double wx = -sg * nx, wz = -sg * nz; double deep = -1e9;
        for (int c = 0; c < 4; c++){ const double f = (c & 1) ? -HL : HL, l = (c & 2) ? -HWd : HWd, rx = f * sH + l * cH, rz = f * cH - l * sH; deep = std::max(deep, sg * (d + rx * nx + rz * nz) - LIM); }
        if (deep <= -SKIN) continue;
        if (deep > 0){ S.x += wx * deep; S.z += wz * deep; }
        const double pushed = deep > 0 ? deep : 0.0;
        for (int c = 0; c < 4; c++){
            const double f = (c & 1) ? -HL : HL, l = (c & 2) ? -HWd : HWd, rx = f * sH + l * cH, rz = f * cH - l * sH;
            if (sg * (d + rx * nx + rz * nz) - LIM - pushed <= -SKIN) continue;
            const double vcx = S.speed * sH + S.vy * cH, vcz = S.speed * cH - S.vy * sH, vx = vcx + S.yaw * rz, vz = vcz - S.yaw * rx;
            const double vn = vx * wx + vz * wz, tx = -wz, tz = wx, vt = vx * tx + vz * tz, k = rz * wx - rx * wz, kt = rz * tx - rx * tz;
            double jn = 0; if (vn < 0){ const double e = 0.03 + 0.12 * std::exp(vn / 9.0); jn = -(1.0 + e) * vn / (1.0 / M + k * k / IZ); }
            double jt = -vt / (1.0 / M + kt * kt / IZ); const double jmax = MU * (jn + M * 1.25 * std::max(dt, 0.0)); jt = std::max(-jmax, std::min(jmax, jt));
            const double dvx = (jn * wx + jt * tx) / M, dvz = (jn * wz + jt * tz) / M;
            S.speed += dvx * sH + dvz * cH; S.vy += dvx * cH - dvz * sH; S.yaw += YAWK * (jn * k + jt * kt) / IZ;
        }
        S.yaw = std::max(-1.8, std::min(1.8, S.yaw));
    }
}
}

#pragma once
// Camera frustum helpers: skip objects that are completely outside the view (behind the camera / off to the side / above / below).
// Planes are normalised, inside = a*x + b*y + c*z + d >= 0. VP = column-major view-projection matrix.
#include <cmath>
namespace Frustum {
struct Planes { float p[6][4]; };
static inline void build(const float* VP, Planes& f){
    for (int i = 0; i < 6; i++){ const int a = i >> 1; const float sg = (i & 1) ? 1.f : -1.f;
        for (int j = 0; j < 4; j++) f.p[i][j] = VP[j*4 + 3] + sg * VP[j*4 + a];
        const float l = std::sqrt(f.p[i][0]*f.p[i][0] + f.p[i][1]*f.p[i][1] + f.p[i][2]*f.p[i][2]);
        if (l > 1e-6f) for (int j = 0; j < 4; j++) f.p[i][j] /= l; }
}
// true when the sphere (centre x,y,z, radius r) is entirely outside the frustum (never culls anything that could be seen)
static inline bool outSphere(const Planes& f, float x, float y, float z, float r){
    for (int i = 0; i < 6; i++) if (f.p[i][0]*x + f.p[i][1]*y + f.p[i][2]*z + f.p[i][3] < -r) return true;
    return false;
}
// same, for a chunk known only by its ground position: horizontal radius r, and a height somewhere within +-yHalf of cy (conservative: never culls what could be seen)
static inline bool outChunkXZ(const Planes& f, float x, float z, float r, float cy, float yHalf){
    for (int i = 0; i < 6; i++){ const float d = f.p[i][0]*x + f.p[i][1]*cy + f.p[i][2]*z + f.p[i][3]; if (d < -(r + std::fabs(f.p[i][1]) * yHalf)) return true; }
    return false;
}
}   // namespace Frustum

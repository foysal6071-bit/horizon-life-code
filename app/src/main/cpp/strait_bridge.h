// Sunny Drift v463 - red-tower suspension bridge between the main island (x = 2880) and Greenland (x = 4380), along z = 0.
// Look: like the 1915 Canakkale bridge photo (red twin-leg towers, white box deck, main cables + hangers). Scaled down: deck 40 m, towers 150 m.
// Drivable: lift() gives the deck height, step() keeps the car on the deck. Own tiny shader (vertex colour x sun + haze). 
#pragma once
#include "terrain_render.h"
#include "sun_light.h"

namespace Strait {
static const double X0 = 2880.0, X1 = 4380.0;                 // the sea gap
static const double DECK_Y = 50.0, DECK_W = 26.0, DECK_T = 3.0, TOW_H = 130.0, TOW_X1 = 3255.0, TOW_X2 = 4005.0, CAB_Z = 16.0, LEG_Z = 17.4, CROWN = 3.0;   // v491: deck 60 m above the sea (was 40; real bridges 55-70 m shipping clearance), towers 140 m. v490: towers 120 m (was 150) = real tower/span ratio ~1:6.8->sag 1:10; CROWN = vertical curve (deck rises 3 m towards mid-span like a real suspension bridge)
static const double XS = 1280.0, XW = 1560.0, XE = Terrain::GL_ROAD_END;     // XS = start of the road on the main island, XW / XE = foot of the ramps (west / Greenland)
static double GW = 0, GE = 0;                                  // road height at XW (west) / ground height at XE (Greenland)
static std::vector<double> PROF;                               // road height every 8 m from XS to XW (follows the ground, always a little above it)
static const double PSTEP = 8.0;
static std::vector<float> V; static std::vector<uint32_t> I;
// v474: gentle S curve on the west viaduct (x = 1560..2860); the suspension spans stay straight. Same formula in MainActivity.java if the minimap draws the bridge.
static const double CUR_X0 = 1560.0, CUR_X1 = 2860.0, CUR_A = 100.0;      // peak offset about 65 m
static double curveZ(double x){
    if (x <= CUR_X0 || x >= CUR_X1) return 0.0; const double u = (x - CUR_X0) / (CUR_X1 - CUR_X0), s = std::sin(3.141592653589793 * u);
    return CUR_A * std::sin(6.283185307179586 * u) * s * s;
}
static double profY(double x){
    if (PROF.empty()) return 0; double f = (x - XS) / PSTEP; if (f <= 0) return PROF[0]; const int n = (int)PROF.size(); if (f >= n - 1) return PROF[n - 1];
    const int i = (int)f; const double u = f - i; return PROF[i] * (1 - u) + PROF[i + 1] * u;
}
// v493: eased vertical curve (parabolic ends, constant grade between) - no kink where the ramp meets the ground or the deck
static double rampEase(double u, double e){ u = u < 0 ? 0 : (u > 1 ? 1 : u); return u < e ? u*u / (2*e*(1-e)) : (u > 1-e ? 1 - (1-u)*(1-u) / (2*e*(1-e)) : (u - e/2) / (1-e)); }
static double deckY(double x){
    if (x <= XW) return profY(x);
    if (x < X0) return GW + (DECK_Y - GW) * rampEase((x - XW) / (X0 - XW), 0.08);
    if (x <= X1){ const double u = (x - X0) / (X1 - X0); return DECK_Y + CROWN * 4.0 * u * (1.0 - u); }
    if (x < XE) return Terrain::glRoadY(x);
    return GE;
}
static void makeProfile(){
    const int n = (int)((XW - XS) / PSTEP) + 1; std::vector<double> e(n), t(n);
    for (int i = 0; i < n; i++){ const double x = XS + i * PSTEP; double m = -1e9; for (int k = -2; k <= 2; k++) m = std::max(m, Terrain::driveH(x, k * 7.0)); e[i] = m + 0.35; }
    t = e; for (int pass = 0; pass < 3; pass++){ std::vector<double> u = t; for (int i = 0; i < n; i++){ double a = 0; int c = 0; for (int d = -6; d <= 6; d++){ const int j = i + d; if (j >= 0 && j < n){ a += t[j]; c++; } } u[i] = a / c; } t = u; }
    for (int i = 0; i < n; i++) t[i] = std::max(t[i], e[i]);                                   // never below the ground
    { std::vector<double> u = t; for (int i = 0; i < n; i++){ double a = 0; int c = 0; for (int d = -2; d <= 2; d++){ const int j = i + d; if (j >= 0 && j < n){ a += t[j]; c++; } } u[i] = std::max(e[i], a / c); } t = u; }
    const double g0 = Terrain::driveH(XS, 0.0);                                                // starts flush with the meadow
    for (int i = 0; i < n; i++){ const double w = std::min(1.0, i * PSTEP / 80.0), q = w * w * (3 - 2 * w); t[i] = g0 * (1 - q) + t[i] * q; }
    for (int i = 0; i < n; i++){                                     // v486: no ground may show through the road, also at the start (checked every metre, full width)
        double m = -1e9; for (double dx = -8.0; dx <= 8.0; dx += 1.0) for (double z = -15.0; z <= 15.0; z += 1.0){ const double x = XS + i * PSTEP + dx; m = std::max(m, std::max(Terrain::driveH(x, z), Terrain::renderH(x, z))); }
        t[i] = std::max(t[i], m + 0.2);
    }
    PROF = t;
}
static void vtx(double x, double y, double z, const double* c, double nx, double ny, double nz){ const float r[9] = {(float)x,(float)y,(float)z,(float)c[0],(float)c[1],(float)c[2],(float)nx,(float)ny,(float)nz}; V.insert(V.end(), r, r + 9); }
// axis-aligned box, centre + half sizes; hx0/hx1 = half size of the x-ends is the same for all (simple box)
static void box(double cx, double cy, double cz, double hx, double hy, double hz, const double* c){
    static const int F[6][3] = {{1,0,0},{-1,0,0},{0,1,0},{0,-1,0},{0,0,1},{0,0,-1}};
    for (int f = 0; f < 6; f++){
        const double nx = F[f][0], ny = F[f][1], nz = F[f][2]; const uint32_t b = (uint32_t)(V.size() / 9);
        for (int q = 0; q < 4; q++){
            const double s = (q & 1) ? 1 : -1, t = (q & 2) ? 1 : -1; double x, y, z;
            if (nx){ x = cx + nx*hx; y = cy + s*hy; z = cz + t*hz; } else if (ny){ x = cx + s*hx; y = cy + ny*hy; z = cz + t*hz; } else { x = cx + s*hx; y = cy + t*hy; z = cz + nz*hz; }
            vtx(x, y, z, c, nx, ny, nz);
        }
        const uint32_t k[6] = {b, b+1, b+2, b+1, b+3, b+2}; I.insert(I.end(), k, k + 6);
    }
}
// sloped slab: top line (xa,ya)->(xb,yb), th thick below it, centre zc, half width hz
static void slab(double xa, double ya, double xb, double yb, double zc, double hz, double th, const double* c){
    const double sl = (yb - ya) / (xb - xa), l = std::sqrt(sl*sl + 1), z0 = zc - hz, z1 = zc + hz;
    auto quad = [&](const double* a, const double* b, const double* d, const double* e, double nx, double ny, double nz){
        const uint32_t k = (uint32_t)(V.size() / 9); vtx(a[0],a[1],a[2],c,nx,ny,nz); vtx(b[0],b[1],b[2],c,nx,ny,nz); vtx(d[0],d[1],d[2],c,nx,ny,nz); vtx(e[0],e[1],e[2],c,nx,ny,nz);
        const uint32_t q[6] = {k, k+1, k+2, k+1, k+3, k+2}; I.insert(I.end(), q, q + 6); };
    const double A0[3]={xa,ya,z0},B0[3]={xb,yb,z0},A1[3]={xa,ya,z1},B1[3]={xb,yb,z1},a0[3]={xa,ya-th,z0},b0[3]={xb,yb-th,z0},a1[3]={xa,ya-th,z1},b1[3]={xb,yb-th,z1};
    quad(A0,B0,A1,B1,-sl/l,1/l,0); quad(a0,b0,a1,b1,sl/l,-1/l,0); quad(A0,B0,a0,b0,0,0,-1); quad(A1,B1,a1,b1,0,0,1);
}
// thin square rod from a to b (cables, hangers, braces)
static void rod(double ax, double ay, double az, double bx, double by, double bz, double r, const double* c){
    double dx = bx-ax, dy = by-ay, dz = bz-az; const double L = std::sqrt(dx*dx+dy*dy+dz*dz); if (L < 1e-6) return; dx/=L; dy/=L; dz/=L;
    double ux = 0, uy = 1, uz = 0; if (std::fabs(dy) > 0.95){ ux = 1; uy = 0; }
    double sx = dy*uz - dz*uy, sy = dz*ux - dx*uz, sz = dx*uy - dy*ux; const double sl = std::sqrt(sx*sx+sy*sy+sz*sz); sx/=sl; sy/=sl; sz/=sl;
    const double tx = sy*dz - sz*dy, ty = sz*dx - sx*dz, tz = sx*dy - sy*dx;
    const uint32_t b = (uint32_t)(V.size() / 9);
    const double cs[4][2] = {{-1,-1},{1,-1},{1,1},{-1,1}};
    for (int e = 0; e < 2; e++) for (int q = 0; q < 4; q++){
        const double px = (e ? bx : ax) + (sx*cs[q][0] + tx*cs[q][1]) * r, py = (e ? by : ay) + (sy*cs[q][0] + ty*cs[q][1]) * r, pz = (e ? bz : az) + (sz*cs[q][0] + tz*cs[q][1]) * r;
        double nx = sx*cs[q][0] + tx*cs[q][1], ny = sy*cs[q][0] + ty*cs[q][1], nz = sz*cs[q][0] + tz*cs[q][1]; const double nl = std::sqrt(nx*nx+ny*ny+nz*nz); vtx(px, py, pz, c, nx/nl, ny/nl, nz/nl);
    }
    for (int q = 0; q < 4; q++){ const int q2 = (q + 1) & 3; const uint32_t k[6] = {b+(uint32_t)q, b+4+(uint32_t)q, b+(uint32_t)q2, b+(uint32_t)q2, b+4+(uint32_t)q, b+4+(uint32_t)q2}; I.insert(I.end(), k, k + 6); }
}

// ---- v468 realism helpers ----
struct P3 { double x, y, z; };
static void quadOut(const P3& a, const P3& b, const P3& c, const P3& d, const P3& ref, const double* col){   // one planar quad, normal turned away from ref (inside point)
    double ux = b.x-a.x, uy = b.y-a.y, uz = b.z-a.z, vx = c.x-a.x, vy = c.y-a.y, vz = c.z-a.z;
    double nx = uy*vz - uz*vy, ny = uz*vx - ux*vz, nz = ux*vy - uy*vx; const double l = std::sqrt(nx*nx + ny*ny + nz*nz); if (l < 1e-12) return; nx /= l; ny /= l; nz /= l;
    const double mx = (a.x+b.x+c.x+d.x)*0.25 - ref.x, my = (a.y+b.y+c.y+d.y)*0.25 - ref.y, mz = (a.z+b.z+c.z+d.z)*0.25 - ref.z;
    if (nx*mx + ny*my + nz*mz < 0){ nx = -nx; ny = -ny; nz = -nz; }
    const uint32_t k = (uint32_t)(V.size() / 9); vtx(a.x,a.y,a.z,col,nx,ny,nz); vtx(b.x,b.y,b.z,col,nx,ny,nz); vtx(c.x,c.y,c.z,col,nx,ny,nz); vtx(d.x,d.y,d.z,col,nx,ny,nz);
    const uint32_t q[6] = {k, k+1, k+2, k, k+2, k+3}; I.insert(I.end(), q, q + 6);
}
// tapered four-sided prism: bottom (cx0, y0, cz0, half x hx0, half z hz0) -> top (cx1, y1, cz1, hx1, hz1); caps optional
static void frust(double cx0, double y0, double cz0, double hx0, double hz0, double cx1, double y1, double cz1, double hx1, double hz1, const double* col, bool caps = true){
    const P3 B[4] = {{cx0-hx0,y0,cz0-hz0},{cx0+hx0,y0,cz0-hz0},{cx0+hx0,y0,cz0+hz0},{cx0-hx0,y0,cz0+hz0}};
    const P3 T[4] = {{cx1-hx1,y1,cz1-hz1},{cx1+hx1,y1,cz1-hz1},{cx1+hx1,y1,cz1+hz1},{cx1-hx1,y1,cz1+hz1}};
    const P3 ref = {(cx0+cx1)*0.5, (y0+y1)*0.5, (cz0+cz1)*0.5};
    for (int i = 0; i < 4; i++){ const int j = (i + 1) & 3; quadOut(B[i], B[j], T[j], T[i], ref, col); }
    if (caps){ quadOut(T[0], T[1], T[2], T[3], ref, col); quadOut(B[0], B[1], B[2], B[3], ref, col); }
}
// n-sided round tube a -> b (cables, hangers, poles), smooth radial normals
static void tube(double ax, double ay, double az, double bx, double by, double bz, double r, const double* c, int N = 8){
    double dx = bx-ax, dy = by-ay, dz = bz-az; const double L = std::sqrt(dx*dx+dy*dy+dz*dz); if (L < 1e-6) return; dx/=L; dy/=L; dz/=L;
    double ux = 0, uy = 1, uz = 0; if (std::fabs(dy) > 0.95){ ux = 1; uy = 0; }
    double sx = dy*uz - dz*uy, sy = dz*ux - dx*uz, sz = dx*uy - dy*ux; const double sl = std::sqrt(sx*sx+sy*sy+sz*sz); sx/=sl; sy/=sl; sz/=sl;
    const double tx = sy*dz - sz*dy, ty = sz*dx - sx*dz, tz = sx*dy - sy*dx;
    const uint32_t b = (uint32_t)(V.size() / 9);
    for (int e = 0; e < 2; e++) for (int q = 0; q < N; q++){
        const double an = 6.283185307179586 * q / N, ca = std::cos(an), sa = std::sin(an);
        const double nx = sx*ca + tx*sa, ny = sy*ca + ty*sa, nz = sz*ca + tz*sa;
        vtx((e ? bx : ax) + nx*r, (e ? by : ay) + ny*r, (e ? bz : az) + nz*r, c, nx, ny, nz);
    }
    for (int q = 0; q < N; q++){ const int q2 = (q + 1) % N; const uint32_t k[6] = {b+(uint32_t)q, b+(uint32_t)N+(uint32_t)q, b+(uint32_t)q2, b+(uint32_t)q2, b+(uint32_t)N+(uint32_t)q, b+(uint32_t)N+(uint32_t)q2}; I.insert(I.end(), k, k + 6); }
}
// closed cross-section (z, dy) extruded along x from (xa, ya) to (xb, yb); col[i] = colour of edge i; flat normals
static void extrude(const std::vector<std::pair<double,double>>& Pf, const std::vector<const double*>& col, double xa, double ya, double xb, double yb){
    const int n = (int)Pf.size(); double cz = 0, cd = 0; for (auto& p : Pf){ cz += p.first; cd += p.second; } cz /= n; cd /= n;
    for (int i = 0; i < n; i++){
        const int j = (i + 1) % n; const double z0 = Pf[i].first, d0 = Pf[i].second, z1 = Pf[j].first, d1 = Pf[j].second;
        double nz = d1 - d0, nd = -(z1 - z0); const double mz = (z0 + z1) * 0.5 - cz, md = (d0 + d1) * 0.5 - cd; if (nz*mz + nd*md < 0){ nz = -nz; nd = -nd; }
        const double l = std::sqrt(nz*nz + nd*nd); if (l < 1e-9) continue; nz /= l; nd /= l;
        const double sl = (yb - ya) / (xb - xa), ll = std::sqrt(sl*sl + 1);        // tilt the normal with the slope of the ramp
        const double nx = -sl * nd / ll, ny = nd / ll, nzz = nz;
        const uint32_t k = (uint32_t)(V.size() / 9);
        vtx(xa, ya + d0, z0, col[i], nx, ny, nzz); vtx(xb, yb + d0, z0, col[i], nx, ny, nzz); vtx(xa, ya + d1, z1, col[i], nx, ny, nzz); vtx(xb, yb + d1, z1, col[i], nx, ny, nzz);
        const uint32_t q[6] = {k, k+1, k+2, k+1, k+3, k+2}; I.insert(I.end(), q, q + 6);
    }
}
// tower leg geometry: centre z, half x, half z at height y (leans inward, tapers upwards)
static const double LEG_Y0 = 44.0;
static double legU(double y){ const double u = (y - LEG_Y0) / (TOW_H - LEG_Y0); return u < 0 ? 0 : (u > 1 ? 1 : u); }
static double legZc(double y){ return LEG_Z - (LEG_Z - CAB_Z) * legU(y); }
static double legHx(double y){ const double u = legU(y); return 5.2 - 2.4 * u; }
static double legHz(double y){ const double u = legU(y); return 3.5 - 1.5 * u; }

// main cable height: parabola between the tower saddles (main span), shallow sagging line to the anchorages (side spans)
static double cableY(double x){
    const double top = TOW_H + 0.9, mid = DECK_Y + CROWN + 6.0, endY = DECK_Y + 5.0;
    if (x >= TOW_X1 && x <= TOW_X2){ const double u = (x - TOW_X1) / (TOW_X2 - TOW_X1); return top - 4.0 * u * (1 - u) * (top - mid); }
    const double u = (x < TOW_X1) ? (TOW_X1 - x) / (TOW_X1 - X0) : (x - TOW_X2) / (X1 - TOW_X2);   // 0 at the tower, 1 at the anchorage
    return top + (endY - top) * u - 4.0 * 16.0 * u * (1 - u);
}
static void (*gExtraGeom)() = nullptr;                        // more road geometry for the same mesh (interchange.h)
static void build(){
    if (!V.empty()) return;
    if (gExtraGeom) gExtraGeom();
    const double RED[3] = {0.74, 0.10, 0.09}, REDD[3] = {0.55, 0.07, 0.07}, STEEL[3] = {0.78, 0.79, 0.80}, STEELD[3] = {0.58, 0.60, 0.63}, ROAD[3] = {0.23, 0.235, 0.25}, CAB[3] = {0.80, 0.82, 0.84};
    const double WHITE[3] = {0.92, 0.92, 0.90}, YEL[3] = {0.93, 0.74, 0.12}, CONC[3] = {0.66, 0.66, 0.64}, CONCD[3] = {0.52, 0.52, 0.50}, RAIL[3] = {0.72, 0.74, 0.77}, EMB[3] = {0.50, 0.46, 0.40}, JOINT[3] = {0.035, 0.035, 0.04}, GUARD[3] = {0.57, 0.60, 0.60}, GALV[3] = {0.72, 0.75, 0.79}, GALVD[3] = {0.54, 0.58, 0.64}, PANEL[3] = {0.18, 0.30, 0.58};
    makeProfile(); GW = PROF.back(); GE = Terrain::glApronH(XE, 0.0) + 0.1;
    const double AH = 12.0;                                                                         // asphalt half width
    // ---- one road section: asphalt + continuous lines + concrete barrier + steel railing; (xa,ya)->(xb,yb) = road surface ----
    auto roadTop = [&](double xa, double ya, double xb, double yb){
        slab(xa, ya + 0.02, xb, yb + 0.02, 0, AH, 0.14, ROAD);
        slab(xa, ya + 0.07, xb, yb + 0.07, 0, 0.10, 0.05, WHITE);                               // centre line
        for (int s2 = -1; s2 <= 1; s2 += 2){
            slab(xa, ya + 0.07, xb, yb + 0.07, s2 * 11.2, 0.10, 0.05, WHITE);                      // edge line
            slab(xa, ya + 0.07, xb, yb + 0.07, s2 * 5.6, 0.09, 0.05, WHITE);                       // lane line
            const double z = s2 * (AH + 0.45), zb = s2 * (AH + 0.36);                                // z = kerb centre, zb = face of the thrie-beam
            slab(xa, ya + 0.30, xb, yb + 0.30, z, 0.45, 0.30, CONC);                                // low light-concrete kerb (flat strip, like the photo)
            slab(xa, ya + 1.12, xb, yb + 1.12, zb, 0.03, 0.52, GALV);                               // galvanised THRIE-BEAM: three-corrugation steel beam, 0.52 m tall, 0.3 m above the kerb
            slab(xa, ya + 0.81, xb, yb + 0.81, zb, 0.032, 0.045, GALVD);                             // the two grooves between the three corrugations
            slab(xa, ya + 0.99, xb, yb + 0.99, zb, 0.032, 0.045, GALVD);
            tube(xa, ya + 1.45, zb, xb, yb + 1.45, zb, 0.065, GALV, 8);                              // round steel top rail, 1.45 m above the deck
        }
    };
    auto posts = [&](double x){ const double y = deckY(x); for (int s2 = -1; s2 <= 1; s2 += 2){   // galvanised square post + curved arch bracket that carries the top rail (like the photo)
        const double zp = s2 * (AH + 0.52), zr = s2 * (AH + 0.36), d = zp - zr, h = 0.35;
        box(x, y + 0.70, zp, 0.07, 0.40, 0.07, GALV);
        double pz = zp, py = y + 1.10;
        for (int k = 1; k <= 3; k++){ const double t = 1.5707963 * k / 3.0, qz = zp - d * (1.0 - std::cos(t)), qy = y + 1.10 + h * std::sin(t); tube(x, py, pz, x, qy, qz, 0.05, GALV, 6); pz = qz; py = qy; }
    } };
    // ---- causeway over the main island: embankment + road, one section per 8 m ----
    for (size_t i = 0; i + 1 < PROF.size(); i++){
        const double xa = XS + i * PSTEP, xb = xa + PSTEP, ya = PROF[i], yb = PROF[i + 1];
        slab(xa, ya - 0.05, xb, yb - 0.05, 0, DECK_W/2 + 2.0, 4.0, EMB);
        roadTop(xa, ya, xb, yb);
        posts(xa); posts(xa + 4.0);
    }
    // ---- deck: streamlined steel box girder (sloping sides + nose fairings), 10 m sections from the west foot to the Greenland shore ----
    {
        const std::vector<std::pair<double,double>> G = {{-13.2,-0.12},{13.2,-0.12},{14.7,-0.55},{13.2,-1.0},{7.6,-3.7},{-7.6,-3.7},{-13.2,-1.0},{-14.7,-0.55}};
        const std::vector<const double*> GC = {STEELD, STEEL, STEEL, STEEL, STEELD, STEELD, STEEL, STEEL};
        for (double x = XW; x < XE - 0.01; x += 10.0){
            const double xb = x + 10.0, ya = deckY(x), yb = deckY(xb);
            extrude(G, GC, x, ya, xb, yb);
            roadTop(x, ya, xb, yb);
            posts(x); posts(x + 2.5); posts(x + 5.0); posts(x + 7.5);
            if ((((int)((x - XW) / 10.0 + 0.5)) % 5) == 0) slab(x, ya + 0.05, x + 0.4, ya + (yb - ya) * 0.04 + 0.05, 0, AH, 0.05, JOINT);   // v489: expansion joint across the road every 50 m
        }
        // diaphragm / outrigger beams under the deck edge every 20 m (hangers land on them)
        for (double x = X0 + 20.0; x < X1 - 1.0; x += 20.0){
            for (int s2 = -1; s2 <= 1; s2 += 2) box(x, deckY(x) - 0.55, s2 * 15.2, 0.45, 0.22, 1.3, STEEL);
        }
    }
    // ---- dashed white lane lines (6 m dash / 18 m period) ----
    for (double x = XS + 6.0; x < XE - 18.0; x += 18.0){
        const double ya = deckY(x), yb = deckY(x + 6.0);
        (void)ya; (void)yb;   // v21: dashed white lane lines removed
    }
    // ---- v468: sea piers under the viaduct: tapered column + flared cap + footing, every 80 m ----
    for (double x = XW + 80.0; x < X0 - 20.0; x += 80.0){
        const double dy = deckY(x) - 3.7; if (dy < 1.5) continue;
        const double colTop = dy - 1.6;
        frust(x, -12.0, 0, 3.0, 5.4, x, colTop, 0, 2.0, 3.6, CONC);
        frust(x, colTop, 0, 2.0, 3.6, x, dy, 0, 3.2, 8.0, CONCD);                                   // flared hammer-head cap
        frust(x, -1.0, 0, 3.8, 6.4, x, 1.6, 0, 3.2, 5.8, CONCD);                                    // footing collar at the water line
    }
    for (double x = X1 + 40.0; x <= X1 + 80.0; x += 40.0){ const double dy = deckY(x) - 3.7; frust(x, -12.0, 0, 3.0, 5.4, x, dy, 0, 2.2, 7.0, CONC); }   // v476: piers at the Greenland shore
    // ---- anchor blocks at both ends of the suspended span ----
    {
        const double ax[2] = {X0, X1};
        for (int k = 0; k < 2; k++){
            const double dy = DECK_Y - 3.7;
            frust(ax[k], -12.0, 0, 9.0, 17.0, ax[k], dy, 0, 8.0, 15.0, CONC);
            for (int s2 = -1; s2 <= 1; s2 += 2) frust(ax[k], DECK_Y - 1.0, s2 * CAB_Z, 5.0, 2.6, ax[k], DECK_Y + 9.0, s2 * CAB_Z, 3.6, 2.2, CONCD);
        }
    }
    // ---- street lamps on both barriers, every 50 m ----
    {
        const double POLE[3] = {0.70, 0.72, 0.75}, LAMP[3] = {1.0, 0.92, 0.70};
        for (double x = XS + 40.0; x < XE - 20.0; x += 50.0){
            const double y = deckY(x) + 0.30; for (int s2 = -1; s2 <= 1; s2 += 2){
                const double z = s2 * (AH + 0.75);
                tube(x, y, z, x, y + 8.5, z, 0.13, POLE, 6); tube(x, y + 8.5, z, x, y + 9.4, z - s2 * 2.4, 0.09, POLE, 6); box(x, y + 9.3, z - s2 * 2.7, 0.55, 0.07, 0.28, LAMP); }
        }
    }
    // ---- v494: speed-limit signs every 500 m and green direction gantries over the road ----
    {
        const double POLEC[3] = {0.62, 0.64, 0.67}, SRED[3] = {0.78, 0.08, 0.08}, SWHITE[3] = {0.93, 0.93, 0.92}, SBLK[3] = {0.06, 0.06, 0.07}, GREEN[3] = {0.03, 0.40, 0.22};
        for (double x = XS + 250.0; x < XE - 60.0; x += 500.0){
            const double y = deckY(x) + 0.95;
            for (int s2 = -1; s2 <= 1; s2 += 2){
                const double z = s2 * (AH + 0.75), xs = x + (s2 > 0 ? 0.0 : 250.0), ys2 = deckY(xs) + 0.30;
                tube(xs, ys2, z, xs, ys2 + 5.0, z, 0.07, POLEC, 6);
                box(xs, ys2 + 4.9, z - s2 * 0.15, 0.04, 0.95, 0.95, SRED);                                      // red ring
                box(xs + 0.0, ys2 + 4.9, z - s2 * 0.15, 0.065, 0.72, 0.72, SWHITE);                              // white face
                box(xs, ys2 + 4.9, z - s2 * 0.15, 0.085, 0.42, 0.10, SBLK); box(xs, ys2 + 5.12, z - s2 * 0.15, 0.085, 0.07, 0.38, SBLK); box(xs, ys2 + 4.68, z - s2 * 0.15, 0.085, 0.07, 0.38, SBLK);   // blocky "0" / "8" mark
                (void)y;
            }
        }
        const double gx[3] = {1500.0, 2400.0, 4500.0};
        for (int g = 0; g < 3; g++){
            const double x = gx[g], y = deckY(x) + 0.30, zl = AH + 0.75;
            for (int s2 = -1; s2 <= 1; s2 += 2) tube(x, y, s2 * zl, x, y + 8.0, s2 * zl, 0.28, STEELD, 8);
            tube(x, y + 7.6, -zl, x, y + 7.6, zl, 0.24, STEEL, 8); tube(x, y + 6.4, -zl, x, y + 6.4, zl, 0.14, STEEL, 6);
            for (int s2 = -1; s2 <= 1; s2 += 2){ box(x, y + 6.9, s2 * 6.2, 0.10, 1.05, 3.4, GREEN); box(x, y + 6.9, s2 * 6.2, 0.105, 0.97, 3.28, WHITE); box(x, y + 6.9, s2 * 6.2, 0.115, 0.85, 3.10, GREEN); }
        }
    }
    // ---- towers: two tapering red legs that lean inward, portal beams, concrete pier + sea footing ----
    const double tx[2] = {TOW_X1, TOW_X2};
    for (int t = 0; t < 2; t++){
        for (int s = -1; s <= 1; s += 2){
            const double z = s * LEG_Z;
            frust(tx[t], -12.0, z, 8.0, 6.0, tx[t], LEG_Y0, z, 5.6, 3.8, CONC);                                   // pier from the sea bed to the deck level
            frust(tx[t], -1.0, z, 10.0, 6.8, tx[t], 3.0, z, 8.8, 6.0, CONCD);                                     // wide sea footing / fender
            const int N = 12;
            for (int k = 0; k < N; k++){                                                                          // leg in 12 slightly different pieces (smooth taper + lean)
                const double y0 = LEG_Y0 + (TOW_H - LEG_Y0) * k / N, y1 = LEG_Y0 + (TOW_H - LEG_Y0) * (k + 1) / N;
                frust(tx[t], y0, s * legZc(y0), legHx(y0), legHz(y0), tx[t], y1, s * legZc(y1), legHx(y1), legHz(y1), (k & 1) ? RED : REDD, k == N - 1);
            }
            frust(tx[t], TOW_H, s * CAB_Z, 2.9, 1.7, tx[t], TOW_H + 0.9, s * CAB_Z, 3.2, 2.0, REDD);              // saddle housing
            { const double LT[3] = {1.0, 0.15, 0.10}; box(tx[t], TOW_H + 2.2, s * CAB_Z, 0.5, 0.5, 0.5, LT); }       // aircraft warning light
        }
        const double ys[3] = {TOW_H - 10.0, TOW_H - 38.0, TOW_H - 66.0};                                           // three portal beams, lowest ~10 m over the deck
        for (int k = 0; k < 3; k++){
            const double y = ys[k], zin = legZc(y) - legHz(y) + 0.3, hh = 2.2 + 0.6 * k;
            frust(tx[t], y - hh, 0, legHx(y) * 0.8, zin, tx[t], y + hh, 0, legHx(y) * 0.8, zin, RED);
        }
        for (int k = 0; k < 2; k++){                                                                               // v489: X bracing between the portal beams (like a real steel tower)
            const double ylo = ys[k + 1] + 3.0, yhi = ys[k] - 3.0, zl = legZc(ylo) - legHz(ylo), zh = legZc(yhi) - legHz(yhi);
            tube(tx[t], ylo, -zl, tx[t], yhi, zh, 0.55, REDD, 8); tube(tx[t], ylo, zl, tx[t], yhi, -zh, 0.55, REDD, 8);
        }
    }
    // ---- main cables: round, 0.6 m radius, every 10 m; clamps + hangers every 20 m ----
    for (int s = -1; s <= 1; s += 2){
        const double z = s * CAB_Z; double px = X0, py = cableY(X0);
        std::vector<double> xs; xs.push_back(X0); for (double x = X0 + 10.0; x < X1 - 0.01; x += 10.0) xs.push_back(x); xs.push_back(X1);
        for (double x : xs){ if (x == X0) continue;
            tube(px, py, z, x, cableY(x), z, 0.6, CAB, 8); px = x; py = cableY(x); }
        // extra points exactly on the tower tops so the cable touches the saddles
        for (int t = 0; t < 2; t++) tube(tx[t] - 6.0, cableY(tx[t]) + 0.0, z, tx[t] + 6.0, cableY(tx[t]) + 0.0, z, 0.62, CAB, 8);
        for (double x = X0 + 10.0; x < X1 - 1.0; x += 10.0){                                                     // v489: hangers every 10 m (was 20), following the crowned deck
            if (std::fabs(x - TOW_X1) < 9.0 || std::fabs(x - TOW_X2) < 9.0) continue;
            const double y = cableY(x), dyk = deckY(x); if (y - dyk < 2.5) continue;
            tube(x, y, z, x, dyk - 0.35, z, 0.11, CAB, 6);                                                        // hanger rope
            box(x, y, z, 0.50, 0.42, 0.50, STEELD);                                                               // cable band
        }
    }
}
// ---------------- GL ----------------
static const char* VS = R"GLSL(#version 300 es
layout(location=0) in vec3 p; layout(location=1) in vec3 c; layout(location=2) in vec3 n;
uniform mat4 uVP; out vec3 vC; out vec3 vN; out vec3 wp;
void main(){ vC = c; vN = n; wp = p; gl_Position = uVP * vec4(p, 1.0); }
)GLSL";
static const char* FS = R"GLSL(#version 300 es
precision highp float;
in vec3 vC; in vec3 vN; in vec3 wp; uniform vec3 uCam; uniform vec3 uL; uniform sampler2D uAsp; out vec4 o;   // uAsp = the baked tileable asphalt of the normal roads (road_render.h)
float h21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vn(vec2 p){ vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f); i = mod(i, 289.0);
  return mix(mix(h21(i), h21(i + vec2(1.0, 0.0)), f.x), mix(h21(i + vec2(0.0, 1.0)), h21(i + vec2(1.0, 1.0)), f.x), f.y); }
void main(){
  vec2 gX = dFdx(wp.xz), gY = dFdy(wp.xz);                                // screen derivatives in uniform flow (textureGrad is used inside the branches below)
  vec3 N = normalize(vN); vec3 L = normalize(uL);
  vec3 V = normalize(uCam - wp); float cd = length(uCam - wp);
  vec3 alb = vC; float gloss = 0.18, shin = 40.0, metal = 0.0;
  float near = 1.0 - smoothstep(70.0, 230.0, cd);                         // v489: surface detail fades out with distance (no shimmer far away)
  if (vC.r > 0.22 && vC.r < 0.34 && vC.b > vC.r && N.y > 0.8){            // asphalt: grain, patches, loose chippings
    // same baked asphalt as the normal roads: two taps (second one rotated + other scale = no visible tiling), mips fade the grain by themselves
    const float TS = 0.25; const mat2 RM = mat2(0.8, -0.6, 0.6, 0.8);
    vec4 aA = textureGrad(uAsp, wp.xz * TS, gX * TS, gY * TS);
    vec4 aB = textureGrad(uAsp, RM * wp.xz * (TS * 0.37) + 0.37, RM * gX * (TS * 0.37), RM * gY * (TS * 0.37));
    float grain = 0.5 + (aA.r - 0.5) * 0.75 + (aB.r - 0.5) * 0.55, crackT = max(aA.g, aB.g);
    float pat = vn(wp.xz / 56.0), big = vn(wp.xz / 360.0 + 0.31);
    vec2 bumpG = (aA.ba - 0.5) + transpose(RM) * (aB.ba - 0.5) * 0.7;
    float cz = 0.0; if (wp.x > 1560.0 && wp.x < 2860.0){ float u = (wp.x - 1560.0) / 1300.0, sn = sin(3.14159265 * u); cz = 100.0 * sin(6.2831853 * u) * sn * sn; }   // same S curve as curveZ()
    float l = abs(wp.z - cz), dl = min(abs(l - 1.95), min(abs(l - 5.55), abs(l - 9.3)));       // distance to the nearest lane centre
    float wear = exp(-pow((dl - 0.8) / 0.38, 2.0)), oil = exp(-pow(dl / 0.22, 2.0));            // polished wheel tracks + oil drip between them
    float crack = 1.0 - smoothstep(0.0, 0.025, abs(vn(wp.xz * 1.7) - 0.5)), patch = step(0.955, h21(floor(wp.xz / 6.0)));
    alb = vC * (0.72 + 0.56 * grain) * (0.93 + 0.14 * pat) * (0.96 + 0.08 * big);          // exposed aggregate, uneven ageing: same recipe as road_shaders.h
    alb *= 1.0 - 0.28 * crackT * (1.0 - smoothstep(14.0, 60.0, cd));                         // baked hairline cracks
    N = normalize(N + vec3(-bumpG.x, 0.0, -bumpG.y) * 0.35 * (1.0 - smoothstep(6.0, 45.0, cd)));   // baked bump: chips catch the sun
    alb *= mix(1.0, (1.0 - 0.14 * wear - 0.04 * oil) * (1.0 - 0.05 * crack) * (1.0 - 0.03 * patch), near);   // cleaner, newer bridge deck
    gloss = 0.10 + 0.22 * wear * near; shin = 22.0;
  } else if (vC.b > vC.r + 0.015 && vC.r > 0.5){                          // steel / cables / rails: brushed, reflects the sky
    metal = 1.0; gloss = 0.55; shin = 70.0;
    alb = vC * mix(1.0, 0.90 + 0.14 * vn(vec2((wp.x + wp.z) * 0.8, wp.y * 6.0)), near);
  } else if (vC.r > 0.45 && vC.r < 0.70 && abs(vC.r - vC.g) < 0.03 && vC.b <= vC.r){   // concrete: weathering, rain streaks, wet waterline
    float st = vn(vec2((wp.x + wp.z) * 1.7, wp.y * 0.22)), mt = vn(wp.xz * 2.3 + wp.y * 1.3);
    float wet = 1.0 - smoothstep(0.8, 5.5, wp.y);
    alb = vC * mix(1.0, 0.80 + 0.30 * st + 0.10 * mt, near);
    alb = mix(alb, alb * vec3(0.50, 0.58, 0.46), wet * 0.65); gloss = 0.07;
  } else if ((vC.r > 0.88 && vC.g > 0.88 && vC.b > 0.85) || (vC.r > 0.9 && vC.g > 0.7 && vC.b < 0.2)){   // road paint: worn, chipped, slightly reflective
    float w = vn(wp.xz * 9.0) * 0.6 + vn(wp.xz * 41.0) * 0.4;
    alb = vC * mix(1.0, 0.70 + 0.38 * w, near); gloss = 0.22; shin = 30.0;
  } else if (vC.r > 0.5 && vC.g < 0.2){                                   // red tower paint: slight gloss, faint streaks
    alb = vC * mix(1.0, 0.92 + 0.12 * vn(vec2((wp.x + wp.z) * 1.1, wp.y * 0.3)), near); gloss = 0.30; shin = 55.0;
  }
  float d = max(dot(N, L), 0.0), day = clamp(uL.y * 3.0 + 0.25, 0.15, 1.0);
  vec3 amb = mix(vec3(0.30, 0.29, 0.28), vec3(0.46, 0.53, 0.64), clamp(N.y * 0.5 + 0.5, 0.0, 1.0));
  vec3 H = normalize(L + V);
  float spec = pow(max(dot(N, H), 0.0), shin) * gloss * d;
  vec3 col = (alb * (amb + vec3(1.0, 0.96, 0.88) * d * 0.85) + vec3(spec)) * day;
  if (metal > 0.5){                                                       // fresnel sky reflection on steel
    vec3 R = reflect(-V, N); float fr = pow(1.0 - clamp(dot(N, V), 0.0, 1.0), 3.0) * 0.45 + 0.08;
    col += mix(vec3(0.50, 0.58, 0.68), vec3(0.82, 0.90, 1.0), clamp(R.y * 0.5 + 0.5, 0.0, 1.0)) * fr * day;
  }
  col = mix(col, vec3(0.75, 0.85, 0.93) * day, clamp(cd / 6000.0, 0.0, 0.85));
  o = vec4(col, 1.0);
}
)GLSL";
static BridgeGL::Gpu gG; static GLuint gProg = 0; static GLint uVPl, uCaml, uLl, uAspl = -1;
static void init(){
    build();
    for (size_t i = 0; i + 8 < V.size(); i += 9){                     // bend road, barriers, lamps and piers; normals turn with the road
        const double x = V[i], k = (curveZ(x + 0.5) - curveZ(x - 0.5)), l = std::sqrt(1 + k * k), nx = V[i+6], nz = V[i+8];
        V[i+2] += (float)curveZ(x); V[i+6] = (float)((nx - k * nz) / l); V[i+8] = (float)((k * nx + nz) / l);
    }
    gProg = RoadGL::makeProg(VS, FS); uVPl = glGetUniformLocation(gProg, "uVP"); uCaml = glGetUniformLocation(gProg, "uCam"); uLl = glGetUniformLocation(gProg, "uL"); uAspl = glGetUniformLocation(gProg, "uAsp");
    const int n[3] = {3, 3, 3}, o[3] = {0, 12, 24}; gG = BridgeGL::upload(V.data(), V.size() * 4, I, 36, n, o, 3);
}
static void draw(const float* VP, const float* eye){
    if (!gProg || !gG.count) return;
    glUseProgram(gProg); glUniformMatrix4fv(uVPl, 1, GL_FALSE, VP); glUniform3fv(uCaml, 1, eye); glUniform3fv(uLl, 1, SunLight::gL);
    { const int lv = Quality::level < 0 ? 0 : (Quality::level > 2 ? 2 : Quality::level); RoadGL::ensureAsphalt(lv);   // the normal roads' baked asphalt texture on unit 3
      glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, RoadGL::gAspTex); glActiveTexture(GL_TEXTURE0); if (uAspl >= 0) glUniform1i(uAspl, 3); }
    glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); BridgeGL::setCullVP(VP); BridgeGL::drawGpuCulled(gG);
}
// ---------------- driving ----------------
static double lift(double x, double z){                        // metres of road / deck above the ground under the car (0 = not on it)
    if (x < XS || x > XE || std::fabs(z - curveZ(x)) > DECK_W * 0.5) return 0.0;
    const double l = deckY(x) - Terrain::driveH(x, z); return l > 0.002 ? l : 0.0;
}
// Called every frame instead of Beach::edge. Returns true when the car is on the road corridor / bridge / Greenland (then Beach::edge must be skipped).
static bool step(CarState& S){
    if (S.x < 1200.0 || (S.x < XS + 30.0 && std::fabs(S.z) > 60.0)) return false;                 // main island: the normal world boundary
    if (S.x <= XE){
        if (S.x < XS + 30.0) return true;                                                           // mouth of the road: free
        const double kk = curveZ(S.x + 0.5) - curveZ(S.x - 0.5), ll = std::sqrt(1 + kk * kk);       // road direction (1, kk) / ll
        const double sH = std::sin(S.heading), cH = std::cos(S.heading), cc = std::fabs((sH + cH * kk) / ll), sn = std::fabs((sH * kk - cH) / ll);
        const double reach = 1.05 * cc + 2.4 * sn;                                                  // how far the car body sticks out sideways (same footprint as Bridge::reach)
        const double lim = std::max(5.0, 12.0 + 0.33 - 0.05 - reach * ll);                          // inner face of the thrie-beam (AH + 0.33), z offset = perpendicular * ll
        const double off = S.z - curveZ(S.x);
        if (std::fabs(off) > lim){ const double o = off > 0 ? 1.0 : -1.0, k = curveZ(S.x + 0.5) - curveZ(S.x - 0.5), l = std::sqrt(1 + k * k); S.z = curveZ(S.x) + o * lim; Fence::bounceOff(S, o * k / l, -o / l, 0.25, 0.30); }
    } else {
        const double d = Terrain::glInset(S.x, S.z);
        if (d < 3.0){
            double gx = Terrain::glInset(S.x + 1, S.z) - Terrain::glInset(S.x - 1, S.z), gz = Terrain::glInset(S.x, S.z + 1) - Terrain::glInset(S.x, S.z - 1);
            const double gl = std::hypot(gx, gz); if (gl > 1e-6){ gx /= gl; gz /= gl; S.x += gx * (3.0 - d); S.z += gz * (3.0 - d); Fence::bounceOff(S, gx, gz, 0.25, 0.30); }
        }
    }
    return true;
}
} // namespace Strait

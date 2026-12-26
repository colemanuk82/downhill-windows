// DOWNHILL (playable) - layouts, noise and terrain functions shared by the C++ host and the Metal shaders.
// The host #includes this file, and prepends its text to Shaders.metal at launch.
// World: x right, y up, z down the run, metres. cross(x,y)=z.
#ifndef DOWNHILL_SHARED
#define DOWNHILL_SHARED

#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
#define DEV device
#define GEOREF constant Geo&
typedef float4 F4;
#else
#include <cmath>
#include <cstdint>
typedef unsigned int uint;
struct alignas(16) F4 {
    float x, y, z, w;
};
#define DEV
#define GEOREF const Geo&
#endif
#define FN static inline

// ---------------------------------------------------------------- constants
#define NC 5        // course table: 0 height  1 centre x  2 half width  3 left bank  4 right bank
#define FZS 1100.0f // the eroded range sits this much further down-valley than in its own frame
#define FARZ(g) ((g).rnx > 0 ? 0.0f : FZS) // a surveyed range is already where it belongs
#define PCZ g.pcz  // centre of the polar sheet that carries the distant world
#define NEARZ 0.08f
#define MAXTILE 24
#define TRAIL_N 2048
#define TRAIL_C 0.04f
#define TRAIL_MIPS 5 // levels kept fresh below the base
#define GX 128       // powder lattice
#define GY 80
#define GZ 160
#define GH 0.09f
#define GSHEAR 0.42f
#define BRICK 8
#define EM_RATE 120.0f
#define EM_LIFE 2.4f
#define GRAIN_LIFE 1.35f
#define GRAIN_RATIO 5.0f
#define IMP_W 384 // tree portraits: one tile per variety and bearing
#define IMP_H 1024
#define IMP_AZ 8
#define SDX0 -1160.0f // shade cast by the outer forest, one map over our own mountain
#define SDZ0 -110.0f
#define SDW 2320.0f
#define SDH(g) ((g).zFar + 130.0f)

struct Geo {
    float z0, dz;
    int nz;
    float zEnd; // course table
    float fx0, fz0, fcell;
    int fn; // eroded range map
    float cx0, cz0, ccell;
    int cnx; // course height grid
    int cnz;
    float wx0, wz0, wcell; // wide grid around our own mountain
    int wn, pad0, pad1, pad2;
    // A surveyed course: a grid of real heights follows the course table. rnx is 0 on Halden, which is made up from start to finish.
    int rofs, rnx, rnz;
    float rx0, rz0, rcell;
    float lo, span;                       // range of heights in the far map
    float river, treeline, zFar, pcz;    // heights that decide what grows and what freezes; how far down the forest is planted; middle of the polar sheet
};

// Each tile collects a conservative superset of possible ray hits in primitive order.
#define MAXRIV 7
#define RIDER_TILE 16
#define RIDER_WORDS 3
struct RiderTile {
    uint bits[RIDER_WORDS];
};

struct Prim { // rider signed-distance primitive
    F4 o;     // origin, length / half length
    F4 X;     // side axis, x scale / half x
    F4 Y;     // long axis, r1 / rounding
    F4 Z;     // front axis, z scale / half z
    F4 m;     // type, material, smooth k, fold amplitude
    F4 e;     // group, r2, seed, bounding radius
};

#define MAXDOWN 12
#define MAXLAMP 16 // lights on the snow at once (Night.h)
struct FrameU {
    F4 camP;          // w time
    F4 camR;          // w tangent of half width
    F4 camU;          // w tangent of half height
    F4 camF;          // w pixel angle
    F4 sun, sunF;     // key on the run; key over the far range
    F4 shA, shB, shP; // baked sun map: run axis + origin; cross axis + tile count; stride, extent, depth range, texel
    F4 tile[MAXTILE];
    F4 rsO, rsR, rsU; // rider sun map: centre + half extent; basis
    F4 grid;          // powder lattice origin in voxels, w first grain ID modulo 65536
    F4 bb0, bb1;      // rider bounds
    F4 trail;         // live trench window: centre x z, valid radius, w grain stride
    F4 clip;          // terrain clipmap outer square: x0 z0 extent
    F4 rider;         // position, how sunlit the snow round it is
    F4 cvel;          // camera velocity, w shutter seconds
    F4 misc;          // next gate, gate glow, speed 0..1, live powder on
    F4 jit;            // sub-pixel offset of this frame in clip units, z a dither shift. Zero without temporal upscaling
    F4 mood; // x how bright lit windows look
    F4 lamp; // the piste groomer's headlights: where on the snow (x z), and which way; no length, no light
    F4 pP, pR, pU, pF; // the previous frame's camera, for motion vectors
    F4 own;     // which figure this draw is: its tile map's corner in pixels and its width; 0 the player, 1 a rival, 2 a ghost
    F4 suit[3]; // jacket, trousers, helmet and board; w 1 to use them
    F4 wear[4]; // what the figure is wearing (Wardrobe.h): packed colours and pieces; wear[3].w 0 for the plain kit
    F4 wx;     // weather: cloud, snowfall, storm (each 0..1); haze per metre, 0 none
    F4 wind;   // how far the falling snow has been carried, m (wrapped); w gust 0..1
    F4 gale;   // how fast it is going, m/s; w the last frame's length, s
    F4 fx;     // landing spray to clear from the view; wind streaks at speed; dusk and night fill; 0
    F4 slope;  // the ground under the rider: fall per metre in x and z; 0 0
    F4 downA[MAXDOWN], downB[MAXDOWN]; // flags ridden over, the nearest few: the foot of each, and which way it went; how far it falls, how long ago (s, less than none if unused), and how wide it is
    F4 riv[MAXRIV]; // rivals near enough to throw a shadow: where they stand, and how tall
    F4 night;       // lamps on the snow; 1 when the lamps that stand are burning; 0 0
    F4 gradeLo, gradeHi; // the hour's grade, as finalF has it (PostU n and m): w how much of it; w how much colour it takes
    F4 spot[MAXLAMP * 3]; // the lamps: where and how far; which way and the cosine of its edge; colour and how sharp the edge is
    F4 aur;         // the northern lights: how strong, 0..1 (nothing: not there at all); 1 for calm; how much of night it is; how high the lowest hem hangs
    int W, Hh, nPrim, frame;
};

struct EmState {
    F4 p, v, s, u;
}; // contact+strength, velocity+burst, outward+nose shift, up+carried fraction
struct PartU {
    uint first, count;
    float t0, time;
    int n;
    float scale, pxAngle, stride;
    F4 cam;
    F4 grid;
}; // stride: every nth particle, for the lighter tiers
struct StampU {
    F4 a, b;
}; // x0 z0 x1 z1; signed edge, penetration (m), extra skid half width (m), loose snow fraction
struct TrailU {
    int ox, oz, n, pad;
};
struct PatchI {
    float ox, oz, cell, lx, lz, ext, pad0, pad1;
};
struct TInst {
    F4 p, r, m;
}; // xyz scale; cos sin tiltx tiltz; seed fade height variety (-1 for props)
struct LInst { // something alive (Life.h), with where it was a frame ago
    F4 p, r, a, q, s;
}; // xyz scale; yaw pitch roll phase; amp pose, pose amp before; xyz yaw before; pitch roll phase before, seed
struct PostU {
    F4 a, b;
    F4 s;    // the smear of speed: what a frame of motion (render pixels) is worth in picture widths and heights, the longest allowed, and 1 if there is motion to read
    F4 m, n; // the light of the hour: gain in the highlights, w how much colour is lost; gain in the shadows, w how much of all this
    F4 f;    // Focus: where the rider is in the picture (-1..1, up positive), and how far in, 0..1
}; // exposure, frame, vignette, desat; sun ndc xy, sun visible, fade
struct UIQ {
    F4 r, uv, c, k, t; // t: turned (radians), leaning, and two numbers the kind reads
};

enum {
    M_SNOW = 0,
    M_NEEDLE = 1,
    M_BARK = 2,
    M_DEAD = 3,
    M_ROCK = 4,
    M_FAN = 5,
    M_JACKET = 10,
    M_PANTS = 11,
    M_GLOVE = 12,
    M_HELMET = 13,
    M_PACK = 14,
    M_BOOT = 15,
    M_LUMP = 16,
    M_GOLD = 17,
    M_GOGGLE = 19,
    M_STRAP = 20,
    M_BUCKLE = 21,
    M_FLAG = 30,
    M_POLE = 31,
    M_BANNER = 32,
    M_NET = 33,
    M_NATION = 34,
    M_CROWD = 35,
    M_PAINT = 36,
    M_ICE = 37, // the inside of a glacier: var is how much day comes through it
    M_AD = 38   // artwork of a made-up firm (Sponsors.h): var picks it, uv runs across it
};

// ---------------------------------------------------------------- scalar maths
FN float mn(float a, float b) {
    return a < b ? a : b;
}
FN float mx(float a, float b) {
    return a > b ? a : b;
}
FN float sat(float a) {
    return mn(1.0f, mx(0.0f, a));
}
FN float lrp(float a, float b, float t) {
    return a + (b - a) * t;
}
FN float ss(float a, float b, float x) {
    float t = sat((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
FN uint hashu(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}
FN uint hash2(int x, int y, uint s) {
    return hashu((uint)x * 0x9E3779B1u ^ hashu((uint)y * 0x85EBCA77u + s));
}
FN float u01(uint h) {
    return (float)(h & 0xffffffu) * (1.0f / 16777216.0f);
}

FN float gcorner(uint h, float fx, float fy) {
    float a = (float)(h & 0xffffu) * (2.0f / 65535.0f) - 1.0f;
    float b = (float)(h >> 16) * (2.0f / 65535.0f) - 1.0f;
    return a * fx + b * fy;
}
FN float gn(float x, float y, uint s) { // gradient noise, about -1..1
    float fx = floor(x), fy = floor(y);
    int ix = (int)fx, iy = (int)fy;
    fx = x - fx;
    fy = y - fy;
    float u = fx * fx * fx * (fx * (fx * 6.0f - 15.0f) + 10.0f);
    float v = fy * fy * fy * (fy * (fy * 6.0f - 15.0f) + 10.0f);
    float a = gcorner(hash2(ix, iy, s), fx, fy), b = gcorner(hash2(ix + 1, iy, s), fx - 1.0f, fy);
    float c = gcorner(hash2(ix, iy + 1, s), fx, fy - 1.0f), d = gcorner(hash2(ix + 1, iy + 1, s), fx - 1.0f, fy - 1.0f);
    return 1.7f * lrp(lrp(a, b, u), lrp(c, d, u), v);
}
// The same deposit drives the board contact model and the baked surface texture.
// dx is lateral distance from the fall line. The lee bank collects crosswind deposits;
// convex windward shoulders carry patches of glazed, exposed base. The grooming pass
// shifts toward the faster right-hand line at the fork.
FN F4 haldenSnow(float x, float z, float dx) {
    float lee = ss(1.0f, 9.5f, -dx), edge = ss(4.6f, 12.0f, fabs(dx));
    float drift = gn(.066f * x - .021f * z, .032f * z, 831u);
    float gust = gn(.171f * x - .053f * z, .094f * z, 832u);
    float fork = ss(445.0f, 477.0f, z) * (1.0f - ss(518.0f, 564.0f, z));
    float swath = 1.0f - ss(3.0f, 6.5f, fabs(dx - 2.6f * fork + 1.35f * drift + .40f * gust));
    float wind = .28f + .30f * ss(0.0f, 9.0f, dx) - .45f * lee - .64f * drift - .18f * gust;
    float ice = ss(.44f, .89f, wind) * (1.0f - .75f * swath);
    float groom = swath * (1.0f - ss(.10f, .72f, drift + .22f * gust)) * (1.0f - ice);
    float powder = sat(.55f + .25f * lee + .14f * edge + .48f * drift + .14f * gust);
    powder *= sat(1.0f - groom - ice);
    float depth = (.034f + .40f * powder * powder + .035f * powder) * (1.0f - .88f * ice);
    F4 snow = {powder, ice, groom, depth};
    return snow;
}

// band limit: contribution of wavelength l when filtered at width w
FN float ow(float l, float w) {
    return 1.0f - ss(0.22f, 0.55f, w / l);
}

FN float crumbs(float x, float z, float cell, float prob, uint s) { // rounded lumps scattered on a surface
    float gx = x / cell, gz = z / cell;
    int ix = (int)floor(gx), iz = (int)floor(gz);
    float best = 0.0f;
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            uint h = hash2(ix + i, iz + j, s);
            if (u01(h) > prob)
                continue;
            uint k = hashu(h + 17u);
            float cx = (float)(ix + i) + 0.2f + 0.6f * u01(k), cz = (float)(iz + j) + 0.2f + 0.6f * u01(hashu(k));
            float r = 0.22f + 0.42f * u01(hashu(k + 5u)), dx = gx - cx, dz = gz - cz, q = r * r - dx * dx - dz * dz;
            if (q > 0.0f)
                best = mx(best, sqrt(q));
        }
    return best * cell;
}

// ---------------------------------------------------------------- course table
FN float tabv(DEV const float* T, GEOREF g, float z, int c) {
    float u = mx(0.0f, mn((z - g.z0) / g.dz, (float)g.nz - 1.01f));
    int i = (int)u;
    float f = u - (float)i;
    return T[i * NC + c] * (1.0f - f) + T[(i + 1) * NC + c] * f;
}
FN float tabP(DEV const float* T, GEOREF g, float z) {
    float u = (z - g.z0) / g.dz, hi = (float)g.nz - 3.0f, ext = 0.0f;
    if (u < 1.0f) {
        ext = 0.5f * (1.0f - u) * g.dz;
        u = 1.0f;
    }
    if (u > hi) {
        ext = -0.5f * (u - hi) * g.dz;
        u = hi;
    }
    int i = (int)u;
    float f = u - (float)i;
    float a = T[(i - 1) * NC], b = T[i * NC], c = T[(i + 1) * NC], d = T[(i + 2) * NC];
    return ext + b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
}

FN float bsp(DEV const float* M, int nx, int nz, float u, float v);
FN float snowRelief(float x, float z, float w, float out) { // what the wind does to a surveyed slope, finer than the survey
    float y = (0.02f + 0.16f * out) * gn(x * 0.060f + 3.1f, z * 0.055f, 2u) * ow(17.0f, w);
    if (w < 3.5f) {
        y += (0.010f + 0.20f * out) * gn(x * 0.17f, z * 0.15f, 3u) * ow(6.2f, w);
        y += 0.42f * out * (fabs(gn(x * 0.12f + 7.0f, z * 0.10f, 13u)) - 0.22f) * ow(8.5f, w);
    }
    return y;
}
FN float realH(float x, float z, float w, DEV const float* T, GEOREF g) {
    float hw = tabv(T, g, z, 2), ad = fabs(x - tabv(T, g, z, 1));
    return bsp(T + g.rofs, g.rnx, g.rnz, (x - g.rx0) / g.rcell, (z - g.rz0) / g.rcell) +
           snowRelief(x, z, w, ss(hw * 0.80f, hw + 13.0f, ad));
}

// Our own mountain. The corridor stays smooth enough to hold an edge at speed; the ground round it does not.
FN float nearH(float x, float z, float w, DEV const float* T, GEOREF g) {
    if (g.rnx > 0)
        return realH(x, z, w, T, g);
    float hw = tabv(T, g, z, 2), dx = x - tabv(T, g, z, 1), ad = fabs(dx);
    float out = ss(hw * 0.80f, hw + 13.0f, ad);
    float y = tabP(T, g, z + 2.4f * out * gn(x * 0.05f, z * 0.04f, 11u));
    float e = mx(0.0f, ad - hw * 0.70f), q = e * e / (e + 7.0f);
    float bank = dx < 0.0f ? tabv(T, g, z, 3) : tabv(T, g, z, 4);
    y += bank * 12.0f * (1.0f - exp(-q / 12.0f));
    // open valley on the left, treed rib on the right
    float l = mx(0.0f, -dx - hw - 12.0f), r = mx(0.0f, dx - hw - 9.0f);
    y += 0.018f * dx / (1.0f + ad * 0.004f);
    y -= 0.17f * l * l / (l + 25.0f);
    y += 0.13f * r * r / ((r + 24.0f) * (1.0f + r * 0.004f));
    y += (0.17f + 1.70f * out) * gn(x * 0.022f, z * 0.022f, 1u) * ow(45.0f, w);
    y += (0.055f + 0.62f * out) * gn(x * 0.060f + 3.1f, z * 0.055f, 2u) * ow(17.0f, w);
    if (w < 3.5f) {
        y += (0.010f + 0.30f * out) * gn(x * 0.17f, z * 0.15f, 3u) * ow(6.2f, w);
        y += 0.85f * out * (fabs(gn(x * 0.12f + 7.0f, z * 0.10f, 13u)) - 0.22f) * ow(8.5f, w);
    }
    return y;
}

// quadratic B-spline of a grid
FN float bsp(DEV const float* M, int nx, int nz, float u, float v) {
    u = mx(2.0f, mn(u, (float)nx - 3.0f));
    v = mx(2.0f, mn(v, (float)nz - 3.0f));
    int i = (int)floor(u + 0.5f), j = (int)floor(v + 0.5f);
    float fx = u - (float)i, fy = v - (float)j;
    float ax = 0.5f * (0.5f - fx) * (0.5f - fx), cx = 0.5f * (0.5f + fx) * (0.5f + fx), bx = 1.0f - ax - cx;
    float ay = 0.5f * (0.5f - fy) * (0.5f - fy), cy = 0.5f * (0.5f + fy) * (0.5f + fy), by = 1.0f - ay - cy;
    int k = j * nx + i;
    return ay * (ax * M[k - nx - 1] + bx * M[k - nx] + cx * M[k - nx + 1]) +
           by * (ax * M[k - 1] + bx * M[k] + cx * M[k + 1]) +
           cy * (ax * M[k + nx - 1] + bx * M[k + nx] + cx * M[k + nx + 1]);
}
FN float mapS(float x, float z, DEV const float* M, GEOREF g) {
    return bsp(M, g.fn, g.fn, (x - g.fx0) / g.fcell, (z - g.fz0) / g.fcell);
}
// second plane of the map: baked cliff exposure
FN float cliffS(float x, float zz, DEV const float* M, GEOREF g) {
    float z = zz - FARZ(g);
    float k = g.rnx > 0 ? 0.0f : 60.0f; // real mountains stay where they are
    float wx = k * gn(x * 0.0031f, z * 0.0031f, 21u), wz = k * gn(x * 0.0031f, z * 0.0031f, 22u);
    return mapS(x + wx, z + wz, M + g.fn * g.fn, g);
}
FN float farH(float x, float zz, float w, DEV const float* M, GEOREF g) {
    float z = zz - FARZ(g);
    float k = g.rnx > 0 ? 0.0f : 60.0f;
    float wx = k * gn(x * 0.0031f, z * 0.0031f, 21u), wz = k * gn(x * 0.0031f, z * 0.0031f, 22u);
    float h = mapS(x + wx, z + wz, M, g);
    float rel = 0.09f + 0.95f * mapS(x + wx, z + wz, M + g.fn * g.fn, g);
    float d = 0.0f, px = x + wx * 0.6f, pz = z + wz * 0.6f;
    d += 30.0f * (0.45f - fabs(gn(px / 260.0f, pz / 260.0f, 23u))) * ow(260.0f, w);
    d += 17.0f * (0.45f - fabs(gn(pz / 118.0f, px / 118.0f, 24u))) * ow(118.0f, w);
    if (w < 28.0f)
        d += 9.0f * (0.45f - fabs(gn(px / 53.0f, pz / 53.0f, 25u))) * ow(53.0f, w);
    if (w < 13.0f)
        d += 4.2f * (0.45f - fabs(gn(pz / 24.0f, px / 24.0f, 26u))) * ow(24.0f, w);
    if (w < 6.0f)
        d += 1.7f * gn(px / 11.0f, pz / 11.0f, 27u) * ow(11.0f, w);
    return h + d * rel;
}
FN float farBlend(float x, float z, GEOREF g) {
    float dz = z < 0.0f ? -z : (z > g.zEnd ? z - g.zEnd : 0.0f);
    return ss(240.0f, 1000.0f, sqrt(x * x + dz * dz));
}
// How far the coarse range has taken over from the ground we ride on.
FN float farMix(float x, float z, GEOREF g) {
    if (g.rnx <= 0)
        return farBlend(x, z, g);
    float hx = 0.5f * (float)g.rnx * g.rcell, hz = 0.5f * (float)g.rnz * g.rcell;
    return ss(-260.0f, -30.0f, mx(fabs(x - g.rx0 - hx) - hx, fabs(z - g.rz0 - hz) - hz));
}
FN float groundW(float x, float z, float w, DEV const float* T, DEV const float* M, GEOREF g) {
    float b = farMix(x, z, g), y = 0.0f;
    if (b < 1.0f)
        y += (1.0f - b) * nearH(x, z, w, T, g);
    if (b > 0.0f)
        y += b * farH(x, z, w, M, g);
    return y;
}

// radial spacing of the distant sheet: rows are spent where the big faces stand
FN float ringR(float v) {
    if (v < 0.20f)
        return 120.0f * pow(15.0f, v / 0.20f);
    if (v < 0.86f)
        return 1800.0f * pow(7.7777778f, (v - 0.20f) / 0.66f);
    return 14000.0f * pow(3.1428571f, (v - 0.86f) / 0.14f);
}
FN float ringV(float r) {
    if (r < 1800.0f)
        return 0.20f * log(mx(r, 1.0f) / 120.0f) / 2.7080502f;
    if (r < 14000.0f)
        return 0.20f + 0.66f * log(r / 1800.0f) / 2.0512706f;
    return 0.86f + 0.14f * log(r / 14000.0f) / 1.1451323f;
}

#endif

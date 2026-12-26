// DOWNHILL - the mountain: course, surface, eroded range, flora, props and baked detail. Everything here is generated in RAM.
#pragma once
#ifdef _WIN32
#include "../windows/Compat.h"
#include <atomic>
#include "Sponsors.h"
#include <thread>
#else
#include <dispatch/dispatch.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>
#include "Shared.metal"

// ================================================================ small maths
struct V3 {
    float x, y, z;
};
static inline V3 v3(float x, float y, float z) {
    return {x, y, z};
}
static inline V3 operator+(V3 a, V3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
static inline V3 operator-(V3 a, V3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
static inline V3 operator*(V3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
static inline float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static inline V3 cross(V3 a, V3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline float len(V3 a) {
    return std::sqrt(dot(a, a));
}
static inline V3 norm(V3 a) {
    float l = len(a);
    return l > 1e-9f ? a * (1.0f / l) : v3(0, 1, 0);
}
static inline V3 mixv(V3 a, V3 b, float t) {
    return a + (b - a) * t;
}
static inline F4 f4(V3 a, float w) {
    return {a.x, a.y, a.z, w};
}
static const V3 UP = {0, 1, 0};
static const float PI = 3.14159265f, GRAV = 9.81f;
static inline float wrapA(float a) {
    while (a > PI)
        a -= 2 * PI;
    while (a < -PI)
        a += 2 * PI;
    return a;
}
static inline V3 rightOf(float yaw) {
    return v3(std::cos(yaw), 0, -std::sin(yaw));
}
static inline V3 headOf(float yaw) {
    return v3(std::sin(yaw), 0, std::cos(yaw));
}

struct Rng {
    uint s;
    float operator()() {
        s = hashu(s + 0x9E3779B9u);
        return u01(s);
    }
    float r(float a, float b) { return a + (b - a) * (*this)(); }
};

template <class F> static void par(int n, F f) {
#ifdef _WIN32
    std::atomic<int> next{0};
    auto work = [&] {
        for (int i; (i = next++) < n;)
            f(i);
    };
    std::vector<std::thread> t;
    for (int k = std::min(n, (int)std::max(1u, std::thread::hardware_concurrency())) - 1; k > 0; k--)
        t.emplace_back(work);
    work();
    for (auto& x : t)
        x.join();
#else
    dispatch_apply((size_t)n, dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(size_t i) {
      f((int)i);
    });
#endif
}

static float vnc(V3 p, uint s) { // value noise, host side
    float fx = std::floor(p.x), fy = std::floor(p.y), fz = std::floor(p.z);
    int ix = (int)fx, iy = (int)fy, iz = (int)fz;
    float u = ss(0, 1, p.x - fx), v = ss(0, 1, p.y - fy), w = ss(0, 1, p.z - fz), c[2];
    for (int k = 0; k < 2; k++) {
        uint q = s + hashu((uint)(iz + k) * 0xC2B2AE3Du + 7u);
        c[k] = lrp(lrp(u01(hash2(ix, iy, q)), u01(hash2(ix + 1, iy, q)), u),
                   lrp(u01(hash2(ix, iy + 1, q)), u01(hash2(ix + 1, iy + 1, q)), u), v);
    }
    return 2.0f * lrp(c[0], c[1], w) - 1.0f;
}
static float gnp(float x, float y, int px, int py, uint s) { // gradient noise that tiles
    float fx = std::floor(x), fy = std::floor(y);
    int ix = (int)fx, iy = (int)fy;
    fx = x - fx;
    fy = y - fy;
    auto H = [&](int i, int j) {
        i %= px;
        if (i < 0)
            i += px;
        j %= py;
        if (j < 0)
            j += py;
        return hash2(i, j, s);
    };
    float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    float a = gcorner(H(ix, iy), fx, fy), b = gcorner(H(ix + 1, iy), fx - 1, fy),
          c = gcorner(H(ix, iy + 1), fx, fy - 1), d = gcorner(H(ix + 1, iy + 1), fx - 1, fy - 1);
    return 1.7f * lrp(lrp(a, b, u), lrp(c, d, u), v);
}

// ================================================================ the line
struct Key {
    float t, v;
};
template <int N> static float keys(const Key (&k)[N], float t) {
    if (t <= k[0].t)
        return k[0].v;
    for (int i = 0; i + 1 < N; i++)
        if (t < k[i + 1].t)
            return lrp(k[i].v, k[i + 1].v, ss(k[i].t, k[i + 1].t, t));
    return k[N - 1].v;
}
static const Key K_SLOPE[] = {{-150, -.50f}, {-14, -.44f},  {-6, -.07f},   {5, -.10f},    {20, -.46f},   {70, -.42f},
                              {125, -.36f},  {165, -.35f},  {215, -.46f},  {290, -.37f},  {400, -.41f},  {470, -.36f},
                              {560, -.46f},  {640, -.38f},  {790, -.42f},  {870, -.35f},  {980, -.46f},  {1040, -.36f},
                              {1140, -.45f}, {1200, -.36f}, {1350, -.40f}, {1430, -.24f}, {1475, -.12f}, {1530, -.12f},
                              {1590, -.32f}, {1700, -.50f}};
static const Key K_X[] = {{-150, 0},  {70, 0},    {165, 13}, {262, -9},  {352, -25}, {450, 0},  {540, 21},  {640, 8},
                          {745, -17}, {845, -29}, {950, -7}, {1060, 19}, {1165, 23}, {1290, 1}, {1400, -5}, {1560, 0}};
static const Key K_HW[] = {{-20, 9},    {40, 11},   {150, 10},     {260, 9.5f}, {350, 9},
                           {470, 9.5f}, {540, 13},  {690, 10},     {780, 12},   {860, 9},
                           {930, 10},   {1040, 13}, {1140, 10.5f}, {1250, 13},  {1430, 14}};
static const Key K_BL[] = {{0, .12f},   {240, .12f}, {360, .34f},  {460, .30f},  {540, .10f}, {800, .12f},
                           {850, .30f}, {930, .16f}, {1150, .16f}, {1220, .08f}, {1450, .12f}};
static const Key K_BR[] = {{0, .16f},   {240, .20f}, {360, .42f},  {460, .36f},  {540, .16f}, {800, .20f},
                           {850, .36f}, {930, .20f}, {1150, .24f}, {1220, .14f}, {1450, .16f}};

// Halden as it is played: twice the length, all of it made up. The first 1350 m are the tables above; below them a wide
// gully, a bare rib and then tight timber to the new finish. The arrays above stay as they were for the pinned self-test.
static const Key K_SLOPE2[] = {{-150, -.50f}, {-14, -.44f},  {-6, -.07f},   {5, -.10f},    {20, -.46f},   {70, -.42f},
                               {125, -.36f},  {165, -.35f},  {215, -.46f},  {290, -.37f},  {400, -.41f},  {470, -.36f},
                               {560, -.46f},  {640, -.38f},  {790, -.42f},  {870, -.35f},  {980, -.46f},  {1040, -.36f},
                               {1140, -.45f}, {1200, -.36f}, {1350, -.40f}, {1500, -.46f}, {1580, -.38f}, {1660, -.47f},
                               {1760, -.36f}, {1880, -.43f}, {1980, -.33f}, {2070, -.45f}, {2180, -.36f}, {2300, -.44f},
                               {2400, -.35f}, {2520, -.45f}, {2640, -.36f}, {2760, -.40f}, {2854, -.24f}, {2899, -.12f},
                               {2954, -.12f}, {3014, -.32f}, {3124, -.50f}};
static const Key K_X2[] = {{-150, 0},  {70, 0},    {165, 13},  {262, -9},   {352, -25}, {450, 0},   {540, 21},  {640, 8},
                           {745, -17}, {845, -29}, {950, -7},  {1060, 19},  {1165, 23}, {1290, 1},  {1400, -5}, {1520, 14},
                           {1640, -4}, {1760, -18}, {1890, 2}, {2020, 22},  {2150, 6},  {2250, -20}, {2360, -30}, {2480, -6},
                           {2600, 18}, {2720, 8},  {2848, 0},  {2990, 0}};
static const Key K_HW2[] = {{-20, 9},     {40, 11},     {150, 10},     {260, 9.5f},  {350, 9},      {470, 9.5f}, {540, 13},
                            {690, 10},    {780, 12},    {860, 9},      {930, 10},    {1040, 13},    {1140, 10.5f},
                            {1250, 13},   {1380, 10},   {1450, 12},    {1560, 14},   {1720, 13.5f}, {1860, 11},  {1980, 13},
                            {2100, 9.5f}, {2220, 10},   {2340, 9},     {2480, 10.5f}, {2600, 9},    {2720, 11},  {2848, 14}};
static const Key K_BL2[] = {{0, .12f},    {240, .12f},  {360, .34f},  {460, .30f},  {540, .10f},  {800, .12f},  {850, .30f},
                            {930, .16f},  {1150, .16f}, {1220, .08f}, {1350, .14f}, {1450, .30f}, {1560, .46f}, {1720, .44f},
                            {1860, .06f}, {1960, -.10f}, {2100, .18f}, {2300, .30f}, {2500, .16f}, {2700, .24f}, {2848, .12f}};
static const Key K_BR2[] = {{0, .16f},    {240, .20f},  {360, .42f},  {460, .36f},  {540, .16f},  {800, .20f},  {850, .36f},
                            {930, .20f},  {1150, .24f}, {1220, .14f}, {1350, .20f}, {1450, .34f}, {1580, .50f}, {1720, .46f},
                            {1860, .08f}, {1960, -.08f}, {2100, .22f}, {2300, .38f}, {2500, .20f}, {2700, .32f}, {2848, .16f}};

struct Drop {
    float z, lip, d, w, land, len;
    std::string name;
};
struct Kick {
    float z, dx, h, L, hw;
};
struct GateK {
    float z, dx;
};
enum RailType { RAIL_STEEL, RAIL_BOX, RAIL_LOG, RAIL_PIPE, RAIL_FENCE, RAIL_ROOF };
struct RailK { // something to grind: from (z0, dx0) to (z1, dx1), its riding edge h0 and h1 above the snow
    int type;
    float z0, dx0, h0, z1, dx1, h1, w;
};
enum MarkKind { MK_SHIP, MK_PLANE, MK_MINE, MK_ICEFALL, MK_FALL, MK_TOWERS };
struct MarkK { // a landmark of our own building (Landmarks.h). The middle and the way it points; the rest by kind:
    int kind = 0;
    float z = 0, x = 0, yaw = 0;
    float a = 0, b = 0; // half length and half width of an icefall; width and height of a frozen fall; gap and height of a pair of towers
    std::string name;
};
struct CaveK { // a tunnel: the tool has cut its trench in the ground, and the engine lays the roof
    std::string name;
    float w = 12, h = 9;
    std::vector<V3> p; // z, x
};
struct PipeK { // a superpipe on the centre line: flat bottom, round transitions, two walls
    float z0, z1, flat, R, h;
    int way = -1; // a canyon on an open mountain: the ground is shaped already, and it follows this run, not the centre line
    float rise() const { return mn(h, .94f * R); }
    float reach() const { return std::sqrt(mx(0, R * R - (R - rise()) * (R - rise()))); } // flat bottom to lip, across
    float lip() const { return flat + reach(); }
};
struct HouseK {
    float z, dx, yaw, w, d, h;
};
// An open mountain (Open.h) and what is written about it in the .course
struct RouteK { // a named run: z, x and half width of each point
    std::string name;
    int grade = 1; // 0 easy .. 3 expert
    std::vector<V3> p;
};
struct DropAtK { // where the helicopter sets you down
    std::string name;
    float z, x, yaw;
};
struct FeatureK { // a natural feature with a name
    std::string name;
    float z, x, r;
};
enum CourseMode { MODE_RACE, MODE_PARK, MODE_PIPE, MODE_AIR };
// how many goals a mountain asks (Goals.h): a pipe and a big air hill have less on them to ask about
static int goalsOffered(int mode) { return mode == MODE_PIPE ? 7 : mode == MODE_AIR ? 8 : 10; }
// A goal's name for good, whatever its words say. The record book keeps "goal_NAME_BOOK" for each one done, and elsewhere it
// is known as "BOOK/NAME": never rename one, only add to the end
static const char* const GOAL_KEYS[] = {"snowmen", "rails", "drops", "kickers", "flags", "rivals", "score1", "score2", "score3", "spot",
                                        "combo", "grind", "speed", "clean", "air", "letters", "secret", "top3", "first",
                                        "places", "cairns", "gorge", "trap", "runs"};
static const int NGOALKEY = (int)(sizeof GOAL_KEYS / sizeof *GOAL_KEYS);
// Everything that makes one course. Halden is written here. The others are surveyed mountains, read from courses/NAME.course (text) and
// courses/NAME.dhc (heights, range, trees); windows/tools/bake_course.py makes both.
struct Course {
    int asMade = -1; // the light the map was made with, once the player has asked for another
    int light = 0; // 0 day, 1 golden hour, 2 dusk, 3 moonlight
    std::string level = "Medium", id = "halden", name = "Halden East Face", place = "Invented, in the spirit of the high Alps";
    float finish = 1424.0f, end = 1500.0f;
    int fork = 7; // gate with two openings before the twin kickers, one scoring plane
    float sun[2] = {11.8f, -31.5f}, sunFar[2] = {22.f, -98.f}, river = -982.f, treeline = -40.f, fog = 0;
    std::vector<Drop> drops = {{330, -.16f, 1.4f, 3.0f, .48f, 42, "WINDLIP"},
                               {705, -.12f, 2.6f, 3.5f, .52f, 66, "THE STEP"},
                               {1245, -.09f, 3.0f, 4.0f, .53f, 88, "THE EDGE"}};
    std::vector<Kick> kicks = {{172, 0, 1.35f, 12, 3.4f}, {505, 5.0f, 1.5f, 12, 3.0f},  {505, -5.6f, 2.3f, 14, 2.6f},
                               {905, 0, 1.9f, 13, 3.4f},  {1070, 5.0f, 1.6f, 12, 3.0f}, {1070, -5.6f, 2.5f, 14, 2.6f}};
    int mode = MODE_RACE;
    std::vector<RailK> rails;
    std::vector<PipeK> pipes;
    std::vector<HouseK> houses;
    std::vector<GateK> gates = {{62, 0},   {114, -3.5f}, {156, 0},      {252, 4},  {302, -2}, {402, -3.5f}, {447, 3.5f},
                                {487, 5},  {592, -4},    {642, 4},      {686, 0},  {802, -4}, {847, 3},     {889, 0},
                                {986, -5}, {1050, 5},    {1137, -4.5f}, {1187, 4}, {1229, 0}, {1366, -3},   {1402, 1}};
    std::vector<std::string> credits;
    // Every turn of the run as it was laid: the line down it (lineX), which timber, width and worn snow are built round. Gates
    // stand at only some of them (thinGates). Empty: as written, a gate at every one
    std::vector<GateK> line;
    bool thinned() const { return !line.empty(); }
    const std::vector<GateK>& turns() const { return line.empty() ? gates : line; }
    static constexpr int GATES_LEAST = 20; // a knockout needs one for each rider to go, and five over (Field.h)
    // Keeps the turns that mean something: before a lip, at the top of a bend, the fork; and well apart. A dynamic programme over
    // which to keep, so the spacing is judged as a whole and not from the top down
    void thinGates() {
        const int n = (int)gates.size();
        if (open || n <= 8)
            return;
        const int k = mode == MODE_RACE ? std::min(n, std::max(GATES_LEAST, (int)std::lround(n * .44f))) : std::max(8, (int)std::lround(n * .45f));
        if (k >= n)
            return;
        line = gates;
        std::vector<float> worth((size_t)n, 0.f);
        for (int i = 0; i < n; i++) {
            const GateK& g = gates[(size_t)i];
            float w = 0;
            auto ahead = [&](float z, float from, float to, float much) {
                if (z - g.z > from && z - g.z < to)
                    w = mx(w, much);
            };
            for (auto& q : kicks)
                ahead(q.z, 14, 70, 1.4f);
            for (auto& q : drops)
                ahead(q.z, 14, 70, 1.2f);
            for (auto& q : rails)
                ahead(q.z0, 8, 55, .8f);
            if (i > 0 && i + 1 < n) { // how far it stands off the straight line between its neighbours: the more, the more of a turn
                const GateK &a = gates[(size_t)i - 1], &b = gates[(size_t)i + 1];
                w += mn(1.5f, std::fabs(g.dx - lrp(a.dx, b.dx, (g.z - a.z) / mx(1.f, b.z - a.z))) * .22f);
            }
            worth[(size_t)i] = w + (i == fork ? 100.f : 0.f);
        }
        const float mean = finish / (k + .6f);
        auto apart = [&](float gap) { const float d = (gap - mean) / mean; return 3.f * d * d + (gap < .55f * mean ? 20.f : 0.f); };
        std::vector<float> best((size_t)n * k, -1e9f);
        std::vector<int> from((size_t)n * k, -1);
        for (int i = 0; i < n; i++) // the first within reach of the start: a checkpoint's bank has to get him there
            best[(size_t)i * k] = worth[(size_t)i] - apart(gates[(size_t)i].z * 1.5f) - (gates[(size_t)i].z > 125 ? 30.f : 0.f);
        for (int c = 1; c < k; c++)
            for (int i = c; i < n; i++)
                for (int j = c - 1; j < i; j++) {
                    const float v = best[(size_t)j * k + c - 1] + worth[(size_t)i] - apart(gates[(size_t)i].z - gates[(size_t)j].z);
                    if (v > best[(size_t)i * k + c])
                        best[(size_t)i * k + c] = v, from[(size_t)i * k + c] = j;
                }
        int at = -1;
        float top = -1e9f;
        for (int i = k - 1; i < n; i++)
            if (const float v = best[(size_t)i * k + k - 1] - apart(finish - gates[(size_t)i].z); v > top)
                top = v, at = i;
        std::vector<GateK> kept((size_t)k);
        int split = -1;
        for (int c = k - 1; c >= 0 && at >= 0; c--, at = from[(size_t)at * k + c + 1]) {
            kept[(size_t)c] = gates[(size_t)at];
            if (at == fork)
                split = c;
        }
        gates = kept;
        fork = split;
    }
    int crowd = -1; // people at the finish; -1: by the course
    int edition = 0; // goes up when a mountain is re-laid: times, scores, ghosts and finds on the old one no longer count
    std::string book() const { return edition ? id + "~" + std::to_string(edition) : id; } // its page of the record book
    bool open = false, hidden = false; // ridden anywhere; reached only from the mountain above it
    float side = 850;                  // how far either side of x = 0
    std::vector<RouteK> routes;
    std::vector<DropAtK> dropAts;
    std::vector<FeatureK> features;
    std::vector<GateK> secrets;        // z, and x itself
    struct GorgeK { // a cut right across: jumped, or crossed by the bridge beside
        float z, gap, x0, x1, bx, bw; // the near edge and how wide it is; from x0 to x1 its edges run straight; the bridge
        std::string name;
        int feature = -1;
    };
    std::vector<GorgeK> gorges;
    std::vector<GateK> traps;          // speed traps: z, and x itself
    struct GroupK {
        float z, x;
        int n;
    };
    std::vector<GroupK> groups;        // people standing about
    std::vector<CaveK> caves;
    std::vector<MarkK> marks;
    struct CanyonK {
        std::string run, name;
        PipeK pipe{};
    };
    std::vector<CanyonK> canyons;      // where the walls of a gully throw a rider like those of a pipe
    std::string nextId, stageName;     // a descent too long for one course goes on in another
    int stage = 0, stages = 0;
    float whole[4] = {};               // on the first of them: how many times its own par the whole descent takes, by time with and without tricks, and by score with and without flips
    bool wild() const { return open && routes.empty(); } // no runs, no people: a mountain as it is
    bool goesOn() const { return !nextId.empty(); }      // its foot is the top of another: nothing stands there
    // the survey
    float nx0 = 0, nz0 = 0, ncell = 0, flo = 0;
    int nnx = 0, nnz = 0;
    std::vector<float> near_, range, cliff, xc, hw;
    struct Plant {
        float x, z, h;
    };
    std::vector<Plant> trees, stones;
    bool real() const { return nnx > 0; }
    bool zigzag = false; // real switchbacks, legs across the hill: distances and gates are square to the line, not along x
    bool bendy = false; // linked bends far off the fall line (make_world.py): the line between gates follows the course
    bool longRun() const { return finish > 1560; } // the original's sizes hold up to here
    // Halden comes in two lengths: as first written, which only the pinned self-test rides, and twice that, which everyone else does.
    float sink = 0; // how far the made-up range is set down, so that the longer run still finishes well above the valley
    bool haldenLong() const { return !real() && edition > 0; }
    static Course halden() {
        Course c;
        c.edition = 3;
        c.finish = 2848;
        c.end = c.finish + 76;
        c.sink = 575;
        c.river -= c.sink;
        c.treeline -= c.sink * .5f;
        c.drops.push_back({1715, -.14f, 2.2f, 3.5f, .50f, 60, "GULLY GAP"});
        c.drops.push_back({2130, -.13f, 2.6f, 3.5f, .52f, 66, "TIMBER LINE"});
        c.drops.push_back({2610, -.10f, 3.0f, 4.0f, .53f, 80, "LAST LEDGE"});
        for (const Kick& k : {Kick{1540, 0, 1.8f, 13, 3.4f}, {1880, 5.0f, 1.6f, 12, 3.0f}, {1880, -5.6f, 2.4f, 14, 2.6f}, {2290, 0, 2.0f, 13, 3.2f},
                              {2490, 0, 2.2f, 14, 3.0f}, {2730, 0, 1.9f, 13, 3.4f}})
            c.kicks.push_back(k);
        c.gates.resize(c.gates.size() - 2); // the two that led to the old finish
        for (const GateK& g : {GateK{1322, -3}, {1376, 3}, {1436, -4}, {1490, 0}, {1615, 4}, {1665, -4}, {1790, 3}, {1850, 0}, {1955, -5},
                               {2010, 4}, {2070, -3}, {2205, 4}, {2260, 0}, {2365, -4}, {2420, 3}, {2468, 0}, {2565, -3}, {2678, 4},
                               {2712, 0}, {2800, -3}, {2830, 1}})
            c.gates.push_back(g);
        c.thinGates();
        return c;
    }

    // The text alone, for the list of courses.
    template <class P> bool describe(const P& path) {
        std::ifstream f(path);
        if (!f)
            return false;
        *this = Course();
        drops.clear();
        kicks.clear();
        gates.clear();
        place.clear();
        fork = -1;
        std::string line, k;
        while (std::getline(f, line)) {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            std::istringstream in(line);
            if (!(in >> k) || k[0] == '#')
                continue;
            auto rest = [&] {
                std::string s;
                std::getline(in >> std::ws, s);
                return s;
            };
            if (k == "id")
                in >> id;
            else if (k == "name")
                name = rest();
            else if (k == "place")
                place = rest();
            else if (k == "credit")
                credits.push_back(rest());
            else if (k == "level")
                level = rest();
            else if (k == "finish")
                in >> finish;
            else if (k == "fork")
                in >> fork;
            else if (k == "sun")
                in >> sun[0] >> sun[1];
            else if (k == "sunfar")
                in >> sunFar[0] >> sunFar[1];
            else if (k == "river")
                in >> river;
            else if (k == "zigzag")
                zigzag = true;
            else if (k == "edition")
                in >> edition;
            else if (k == "crowd")
                in >> crowd;
            else if (k == "treeline")
                in >> treeline;
            else if (k == "fog")
                in >> fog;
            else if (k == "open")
                in >> open;
            else if (k == "hidden")
                in >> hidden;
            else if (k == "side")
                in >> side;
            else if (k == "whole")
                in >> whole[0] >> whole[1] >> whole[2] >> whole[3];
            else if (k == "next")
                in >> nextId;
            else if (k == "stage") {
                std::string of;
                in >> stage >> of >> stages;
                const std::string s = rest();
                stageName = s.empty() || s[0] != '|' ? s : s.substr(1);
            } else if (k == "route" || k == "drop_at" || k == "feature") {
                std::vector<std::string> q(1);
                for (char c : rest())
                    if (c == '|')
                        q.emplace_back();
                    else
                        q.back() += c;
                q.resize(4);
                auto num = [&](int i) { return (float)atof(q[(size_t)i].c_str()); };
                if (k == "route") {
                    static const char* const G[4] = {"easy", "medium", "hard", "expert"};
                    RouteK t;
                    t.name = q[0];
                    for (int g = 0; g < 4; g++)
                        if (q[1] == G[g])
                            t.grade = g;
                    routes.push_back(t);
                } else if (k == "drop_at")
                    dropAts.push_back({q[0], num(1), num(2), num(3)});
                else
                    features.push_back({q[0], num(1), num(2), mx(5.f, num(3))});
            } else if (k == "rp") {
                V3 q{};
                if (in >> q.x >> q.y >> q.z && !routes.empty() && (routes.back().p.empty() || q.x > routes.back().p.back().x + .5f))
                    routes.back().p.push_back(q);
            } else if (k == "gorge") {
                GorgeK g{};
                if (in >> g.z >> g.gap >> g.x0 >> g.x1 >> g.bx >> g.bw && g.gap > 3 && g.x1 > g.x0) {
                    g.name = rest();
                    gorges.push_back(g);
                }
            } else if (k == "ship" || k == "plane" || k == "mine") {
                MarkK q;
                q.kind = k == "ship" ? MK_SHIP : k == "plane" ? MK_PLANE : MK_MINE;
                if (in >> q.z >> q.x >> q.yaw) {
                    q.yaw *= PI / 180;
                    q.name = rest();
                    marks.push_back(q);
                }
            } else if (k == "icefall") {
                MarkK q;
                float z0, z1, x0, x1;
                q.kind = MK_ICEFALL;
                if (in >> z0 >> z1 >> x0 >> x1 && z1 > z0 && x1 > x0) {
                    q.z = .5f * (z0 + z1), q.x = .5f * (x0 + x1), q.a = .5f * (z1 - z0), q.b = .5f * (x1 - x0);
                    q.name = rest();
                    marks.push_back(q);
                }
            } else if (k == "frozenfall" || k == "towers") {
                MarkK q;
                q.kind = k == "towers" ? MK_TOWERS : MK_FALL;
                if (in >> q.z >> q.x >> q.a >> q.b) {
                    q.name = rest();
                    marks.push_back(q);
                }
            } else if (k == "speedtrap") {
                GateK g{};
                if (in >> g.z >> g.dx)
                    traps.push_back(g);
            } else if (k == "crowd_at") {
                GroupK g{};
                if (in >> g.z >> g.x >> g.n)
                    groups.push_back(g);
            } else if (k == "cave") {
                float a, b, c, d;
                CaveK q;
                if (in >> a >> b >> c >> d >> q.w >> q.h && c > a + 10) {
                    q.name = rest();
                    q.p = {v3(a, b, 0), v3(c, d, 0)};
                    caves.push_back(q);
                }
            } else if (k == "cp") {
                V3 q{};
                if (in >> q.x >> q.y && !caves.empty() && q.x > caves.back().p[caves.back().p.size() - 2].x && q.x < caves.back().p.back().x)
                    caves.back().p.insert(caves.back().p.end() - 1, q);
            } else if (k == "canyon") {
                CanyonK q;
                if (in >> q.pipe.z0 >> q.pipe.z1 >> q.pipe.flat >> q.pipe.R >> q.pipe.h >> q.run && q.pipe.R > 1) {
                    std::replace(q.run.begin(), q.run.end(), '_', ' ');
                    q.name = rest();
                    canyons.push_back(q);
                }
            } else if (k == "secret") {
                GateK g{};
                if (in >> g.z >> g.dx)
                    secrets.push_back(g);
            } else if (k == "gate") {
                GateK g{};
                if (in >> g.z >> g.dx)
                    gates.push_back(g);
            } else if (k == "mode") {
                std::string s;
                in >> s;
                mode = s == "park" ? MODE_PARK : s == "pipe" ? MODE_PIPE : s == "air" ? MODE_AIR : MODE_RACE;
            } else if (k == "light") {
                std::string s;
                in >> s;
                light = s == "golden" ? 1 : s == "dusk" ? 2 : s == "night" ? 3 : 0;
            } else if (k == "rail") {
                RailK q{};
                std::string s;
                if (in >> s >> q.z0 >> q.dx0 >> q.h0 >> q.z1 >> q.dx1 >> q.h1 >> q.w && q.z1 > q.z0 + .5f) {
                    q.type = s == "box" ? RAIL_BOX : s == "log" ? RAIL_LOG : s == "pipe" ? RAIL_PIPE : s == "fence" ? RAIL_FENCE : s == "roof" ? RAIL_ROOF : RAIL_STEEL;
                    rails.push_back(q);
                }
            } else if (k == "pipe") {
                PipeK q{};
                if (in >> q.z0 >> q.z1 >> q.flat >> q.R >> q.h && q.R > 1)
                    pipes.push_back(q);
            } else if (k == "house") {
                HouseK q{};
                if (in >> q.z >> q.dx >> q.yaw >> q.w >> q.d >> q.h)
                    houses.push_back(q);
            } else if (k == "kick") {
                Kick q{};
                if (in >> q.z >> q.dx >> q.h >> q.L >> q.hw)
                    kicks.push_back(q);
            } else if (k == "drop") {
                Drop d{0, 0, 0, 2.2f, 0, 0, ""};
                if (in >> d.z >> d.d >> d.len) {
                    d.name = rest();
                    drops.push_back(d);
                }
            }
        }
        end = finish + 76;
        for (auto& q : caves) // each is a place worth a name, reached a little way in
            if (!q.name.empty() && features.size() < 32) {
                const float u = mn(.4f, 25 / mx(1.f, q.p[1].x - q.p[0].x));
                features.push_back({q.name, lrp(q.p[0].x, q.p[1].x, u), lrp(q.p[0].y, q.p[1].y, u), .6f * q.w});
            }
        for (auto& q : marks)
            if (!q.name.empty() && features.size() < 32 && std::none_of(features.begin(), features.end(), [&](const FeatureK& f) { return f.name == q.name; }))
                features.push_back({q.name, q.z, q.x, q.kind == MK_ICEFALL ? mx(q.a, q.b) : 35.f});
        for (auto& q : gorges)
            if (features.size() < 32) { // found by clearing it, not by going there: no radius
                q.feature = (int)features.size();
                features.push_back({q.name.empty() ? "The Gorge" : q.name, q.z + .5f * q.gap, .5f * (q.x0 + q.x1), 0});
            }
        for (auto& q : canyons)
            for (auto& t : routes)
                for (size_t i = 0; t.name == q.run && !q.name.empty() && features.size() < 32 && i + 1 < t.p.size(); i++)
                    if (const float z = q.pipe.z0 + 50; t.p[i].x <= z && t.p[i + 1].x > z)
                        features.push_back({q.name, z, lrp(t.p[i].y, t.p[i + 1].y, (z - t.p[i].x) / (t.p[i + 1].x - t.p[i].x)), q.pipe.lip()});
        if (mode == MODE_RACE && !open) // he comes down further along now that it is steeper, so a gate just past a landing stands nearer the lip's own line
            for (GateK& g : gates) {
                auto settle = [&](float z, float dx) {
                    if (g.z > z + 15 && g.z < z + 85)
                        g.dx = lrp(g.dx, dx, .55f);
                };
                for (auto& q : drops)
                    settle(q.z, 0);
                for (auto& q : kicks)
                    if (std::fabs(q.dx) < 2)
                        settle(q.z, q.dx);
            }
        edition += mode == MODE_RACE || mode == MODE_PARK; // steepened, below
        if (fork >= (int)gates.size())
            fork = -1;
        const bool ok = gates.size() >= 2 && gates.size() <= 60 && finish > 200 && finish < 7100;
        if (ok)
            thinGates();
        return ok;
    }
    // The surveyed runs are gentler than they feel on snow, so a race or a park is tipped further downhill: the whole mountain is
    // sheared with it, near ground and far, so nothing comes apart. The start and the finish keep their own slope.
    static constexpr float STEEP = .42f; // the grade a race is brought up towards
    float steeper = 0;                   // added grade
    float shear(float z) const {         // metres to take off the height at z
        const float a = 18, b = 85, c = finish - 210, d = finish - 120; // eased in over a..b and out over c..d
        auto in = [](float t, float w) { t = mx(0.f, mn(t, w)); return w * (t / w) * (t / w) * (t / w) * (1 - .5f * t / w); }; // the integral of a smoothstep
        return steeper * (in(z - a, b - a) + mx(0.f, z - b) - in(z - c, d - c) - mx(0.f, z - d));
    }
    void steepen() {
        if ((mode != MODE_RACE && mode != MODE_PARK) || zigzag || open) // a switchback's pitch is all its own, and an open face joins on to others
            return;
        auto at = [&](float x, float z) {
            const int i = std::clamp((int)((x - nx0) / ncell), 0, nnx - 1), j = std::clamp((int)((z - nz0) / ncell), 0, nnz - 1);
            return near_[(size_t)j * (size_t)nnx + (size_t)i];
        };
        const float grade = (at(xc[320], 0) - at(xc[(size_t)((finish + 160) * 2)], finish)) / finish;
        steeper = mode == MODE_PARK ? .05f : mn(.11f, mx(0.f, STEEP - grade)) * (1 - ss(.375f, .40f, grade)); // one that was steep already is left so
        for (int j = 0; j < nnz; j++) {
            const float y = shear(nz0 + (float)j * ncell);
            for (int i = 0; i < nnx; i++)
                near_[(size_t)j * (size_t)nnx + (size_t)i] -= y;
        }
        const float cell = 36000.f / 2048;
        for (size_t j = 0; j < 2048; j++) {
            const float y = shear(-2000 + (float)j * cell);
            for (size_t i = 0; i < 2048; i++)
                range[j * 2048 + i] -= y;
        }
        const float all = shear(finish + 100);
        river -= all;
        treeline -= .5f * all;
        if (fog != 0)
            fog -= all;
    }
    // And the mountain.
    template <class P> bool survey(const P& path) {
        std::ifstream f(path, std::ios::binary);
        char magic[4] = {};
        f.read(magic, 4);
        if (!f || memcmp(magic, "DHC1", 4))
            return false;
        auto num = [&](auto& v) { f.read((char*)&v, sizeof v); };
        auto heights = [&](std::vector<float>& o, size_t n) {
            float lo = 0, step = 0;
            num(lo);
            num(step);
            std::vector<uint16_t> q(n);
            f.read((char*)q.data(), (std::streamsize)(n * 2));
            o.resize(n);
            for (size_t i = 0; i < n; i++)
                o[i] = lo + step * q[i];
        };
        int nx = 0, nz = 0, n = 0;
        num(nx0);
        num(nz0);
        num(ncell);
        num(nx);
        num(nz);
        if (!f || nx < 64 || nz < 64 || nx > 8192 || nz > 8192 || ncell <= 0)
            return false;
        heights(near_, (size_t)nx * nz);
        float x0 = 0, z0 = 0, cell = 0;
        num(n);
        num(x0);
        num(z0);
        num(cell);
        if (!f || n != 2048 || x0 != -19000 || z0 != -2000)
            return false;
        heights(range, (size_t)n * n);
        std::vector<uint8_t> c((size_t)n * n);
        f.read((char*)c.data(), (std::streamsize)c.size());
        cliff.assign(c.begin(), c.end());
        for (float& v : cliff)
            v /= 255;
        int m = 0;
        num(m);
        if (!f || m < 5900 || m > 24000)
            return false;
        xc.resize((size_t)m);
        hw.resize((size_t)m);
        f.read((char*)xc.data(), m * 4);
        f.read((char*)hw.data(), m * 4);
        for (auto* p : {&trees, &stones}) {
            num(m);
            if (!f || m < 0 || m > 200000)
                return false;
            p->resize((size_t)m);
            f.read((char*)p->data(), m * (std::streamsize)sizeof(Plant));
        }
        if (!f)
            return false;
        nnx = nx;
        nnz = nz;
        bendy = false; // over 1.2 m sideways in 2 m of fall line: beyond what the other mountains ever do
        for (size_t i = 320; i + 4 < xc.size() && (float)i * .5f - 160 < finish; i += 4)
            bendy |= std::fabs(xc[i + 4] - xc[i]) > 1.2f;
        if (open) {
            zigzag = bendy = false;
            side = mx(120.f, mn(side, -nx0 - 40));
        }
        steepen();
        return true;
    }
};
static Course CO; // the course in play
struct Hour {
    float hi[3], fade, lo[3], amount, window;
};
static const Hour HOURS[4] = {{{1, 1, 1}, 0, {1, 1, 1}, 0, 1},
                              {{1.20f, .93f, .58f}, .06f, {.96f, .84f, .80f}, 1, 1.2f},
                              {{.74f, .47f, .50f}, .22f, {.40f, .36f, .56f}, 1, 1.9f},
                              {{.165f, .225f, .37f}, .45f, {.170f, .215f, .36f}, 1, 6.f}};
#define Z_FINISH (CO.finish)
#define Z_END (CO.end)
#define DROPS (CO.drops)
#define KICKS (CO.kicks)
#define GATES (CO.gates)
#define PIPES (CO.pipes)
#define COURSE (CO.name)
#define NGATE ((int)CO.gates.size())
#define NDROP ((int)CO.drops.size())
#define FORK_GATE (CO.fork)
static std::string dropName(int i) {
    std::string s = DROPS[(size_t)i].name;
    for (size_t k = 1; k < s.size(); k++)
        if (s[k - 1] != ' ' && s[k] >= 'A' && s[k] <= 'Z')
            s[k] = (char)(s[k] + 32);
    return s;
}
static const float GATE_HALF = 3.6f;
// Where one stage of a long descent hands over to the next: metres before the foot of the one and past the head of the other. A ride
// begun at the head of a lower stage starts from its camp, clear of the cloud.
static const float JOIN_FOOT = 110, JOIN_HEAD = 90, CAMP_Z = 265;

struct Gate {
    float x, y, z;
    V3 v() const { return v3(x, y, z); }
};
static constexpr float POLE_HALF = 2.6f; // half the opening of a slalom gate
struct Obst {
    float x, y, z, r, h;
    int kind;
}; // 0 tree, 1 rock, 2 house, 3 the timbers and plates of a landmark, 4 ice
struct Tree {
    float x, y, z, yaw, s, tx, tz, H;
    int var;
};
struct MV {
    float p[3];
    uint32_t n;
    uint16_t u, v;
    uint8_t m[4];
}; // material, variation, occlusion, flex
struct Mesh {
    std::vector<MV> v;
    std::vector<uint32_t> i;
};
struct Bake {
    int w, h;
    std::vector<std::vector<uint8_t>> mip;
};

static const float TREE_H[6] = {13.5f, 12.f, 15.f, 11.f, 4.6f, 12.5f},
                   TREE_R[6] = {2.05f, 1.75f, 2.2f, 1.55f, 1.0f, 1.15f};
static const float TREE_W[6] = {
    2.70f, 2.20f, 3.0f, 2.25f,
    1.35f, 1.30f}; // reach of the boughs as drawn. TREE_R spaces the planting, and with it the colliders, so it stays put

// What the mountain is covered in today. Natural is the original mix, left alone to the last bit; the others lean on it, so that
// drifts, wind crust and the groomed strip still show through.
enum SnowDay { SNOW_NATURAL, SNOW_POWDER, SNOW_ICY, SNOW_SLUSH, NSNOW };
static int SNOWDAY = SNOW_NATURAL;
static const char* const SNOW_NAMES[NSNOW] = {"Natural snow", "Fresh powder", "Icy hardpack", "Spring slush"};
static const char* const SNOW_NOTES[NSNOW] = {"A bit of everything", "Deep, soft and slow to turn", "Fast, loud, little grip", "Heavy and wet, drags on the flats"};
static F4 snowToday(F4 s) { // loose, ice, groomed, depth
    if (SNOWDAY == SNOW_POWDER)
        return {mn(1.f, .74f + .26f * s.x), 0, .06f * s.z, .24f + .62f * s.w};
    if (SNOWDAY == SNOW_ICY) {
        const float ice = mn(1.f, .52f + .55f * s.y + .12f * s.z);
        return {s.x * .22f, ice, s.z * .45f * (1 - ice), s.w * .20f};
    }
    if (SNOWDAY == SNOW_SLUSH)
        return {.40f + .22f * s.x, 0, .25f * s.z, .085f + .16f * s.w};
    return s;
}

// The weather over the run. All of it is looks: nothing the physics, the rivals' times or the random numbers read.
enum Weather { SKY_CLEAR, SKY_CLOUD, SKY_SNOWFALL, SKY_STORM, NWEATHER };
static int WEATHER = SKY_CLEAR;
static int WEATHER_TURN = 0; // 0 holds all the way; 1 clearing on the way down; -1 closing in
static const char* const WEATHER_NAMES[NWEATHER] = {"Clear", "High cloud", "Snowfall", "Storm"};
static const char* const WEATHER_NOTES[NWEATHER] = {"Sharp sun and long shadows", "Flat light and soft shadows", "Steady snow and a shorter view",
                                                    "Driven snow and gusts, gates show late"};
struct SkyNow {
    float cloud, fall, storm; // each 0..1: sun hidden, snow falling, gale
};
static SkyNow skyAt(float z) { // what it is like z metres down the course
    float k = (float)WEATHER;
    if (WEATHER_TURN)
        k = lrp(k, mx(0.f, k - 2), WEATHER_TURN > 0 ? ss(.15f, .8f, z / Z_FINISH) : 1 - ss(.15f, .8f, z / Z_FINISH));
    return {sat(k), sat(k - 1), sat(k - 2)};
}
static float gustAt(double t) { // 0..1, slow
    return sat(.5f + .28f * (float)std::sin(t * .37) + .24f * (float)std::sin(t * .91 + 1.7 * std::sin(t * .13)));
}
static float windAt(float z, double t) { // 0 still air .. 1 the worst gust of a storm; for sound and rivals
    const SkyNow k = skyAt(z);
    return sat(.10f + .08f * k.cloud + .17f * k.fall + k.storm * (.25f + .40f * gustAt(t)));
}
static float visibilityAt(float z, double t) { // 1 the whole range .. about 0.1 in the thick of a storm
    const SkyNow k = skyAt(z);
    return sat(1 - .06f * k.cloud - .54f * k.fall - k.storm * (.25f + .08f * gustAt(t)));
}

struct World;
static void planScenery(World&); // Scenery.h
struct Mesh;
static void (*hideThings)(World&) = nullptr;                    // Goals.h: where the snowmen stand
static void (*buildThings)(Mesh&, const World&) = nullptr;
struct Life;                     // Life.h
struct Tree;
static void planLift(World&);
static void planBuildings(World&); // Buildings.h
static void clearForBuildings(const World&, std::vector<Tree>&);
static void buildingColliders(World&);
static void planLife(World&);
static void clearLift(const World&, std::vector<Tree>&);
#include "Rough.h"
#include "Open.h"
struct World {
    struct Net { // safety netting along the outside of a bend: its posts, and which side of the line (+1: +x)
        std::vector<V3> p;
        float side;
    };
    struct Spot { // someone watching
        float x, z, yaw;
        int row;
    };
    std::vector<Net> nets;
    std::vector<Spot> crowd;
    std::shared_ptr<Life> life; // everything else that moves (Life.h)
    std::vector<V3> crowdAt; // a few centres of the crowd, for the noise it makes
    int crowdN = 0;
    std::vector<F4> men; // snowmen to smash: where, and which way each looks
    // What a run takes away or throws about (Goals.h): their vertices as built and as they should look now, one list of part
    // boundaries for each thing, where they start in the fixed props, and a number that changes whenever `things` does
    mutable std::vector<MV> thingsBuilt, things;
    mutable std::vector<std::vector<uint32_t>> thingParts;
    mutable uint32_t thingsAt = 0, thingsSerial = 0;
    mutable uint32_t thingsFrom = ~0u, thingsTo = 0; // the stretch of `things` rewritten and not yet sent to the card
    Geo G;
    std::vector<float> T, MAP, C, AO, DYE;
    Rough rough; // worn line, ruts and bumps, already in C
    Open open; // the runs and the lines of an open mountain
    std::vector<float> LEE; // 1 where one of those hides the snow from the sun
    std::vector<Tree> nearT, farT, rocks;
    std::vector<Obst> obst;
    std::vector<std::vector<int>> bins;
    Gate gates[64], alternate;
    std::vector<Gate> turns; // every turn of the line, gate or not (Course::turns)
    std::vector<Gate> poles; // the slalom, laid over the last stretch of the run: the middle of each pair
    float poleZ = 0;         // where it starts
    // ---- flags that go down when somebody rides over them: gates, slalom panels and the markers at the lips
    struct Post {
        V3 p;       // its foot, the middle of the pair of poles
        float half; // half its width
        int kind;   // 0 gates, 1 slalom, 2 lips
    };
    struct Down {
        int post;
        float yaw, fall, at; // which way, how far over it goes for the ground there, and when (Sim::time)
    };
    std::vector<Post> posts;              // in order down the run
    mutable std::vector<Down> down;       // since the start of the ride
    mutable std::vector<uint8_t> isDown;
    void standUp() const {
        down.clear();
        isDown.assign(posts.size(), 0);
    }
    void plantFlags() {
        posts.clear();
        auto pair = [&](float x, float z, float half, float wide, int kind) {
            const float a = gateYaw(z), c = std::cos(a), s = std::sin(a); // 1 and 0 but on a switchback
            for (int sd = -1; sd <= 1; sd += 2) {
                const float r0 = sd * half, r1 = r0 + sd * wide, rm = .5f * (r0 + r1);
                posts.push_back({v3(x + rm * c, mx(H(x + r0 * c, z - r0 * s), H(x + r1 * c, z - r1 * s)), z - rm * s), .5f * wide, kind});
            }
        };
        for (int g = 0; g < NGATE; g++)
            pair(gates[g].x, gates[g].z, gateHalf(), 1.f, 0);
        if (FORK_GATE >= 0)
            pair(alternate.x, alternate.z, gateHalf(), 1.f, 0);
        for (auto& q : poles)
            pair(q.x, q.z, POLE_HALF, .72f, 1);
        for (auto& k : KICKS)
        {
            const V3 m = atLip(k, -.8f, 0);
            pair(m.x, m.z, k.hw + .25f, .34f, 2);
        }
        std::sort(posts.begin(), posts.end(), [](const Post& a, const Post& b) { return a.p.z < b.p.z; });
        standUp();
    }
    // somebody has gone from a to b with his board this far off the snow: what he took with him, or -1
    int runOver(V3 a, V3 b, float height, bool slalom, float time) const {
        if (b.z <= a.z || height > 1.5f)
            return -1;
        auto it = std::lower_bound(posts.begin(), posts.end(), a.z, [](const Post& q, float z) { return q.p.z < z; });
        for (; it != posts.end() && it->p.z < b.z; ++it) {
            const int i = (int)(it - posts.begin());
            if (isDown[(size_t)i] || (it->kind < 2 && (it->kind == 1) != slalom))
                continue;
            const float x = lrp(a.x, b.x, (it->p.z - a.z) / (b.z - a.z));
            if (std::fabs(x - it->p.x) > it->half + .30f)
                continue;
            const float yaw = std::atan2(b.x - a.x, b.z - a.z), dx = std::sin(yaw), dz = std::cos(yaw);
            const float rise = (H(it->p.x + dx * 1.6f, it->p.z + dz * 1.6f) - H(it->p.x, it->p.z)) / 1.6f;
            down.push_back({i, yaw, PI * .5f - std::atan(rise) - .02f, time});
            isDown[(size_t)i] = 1;
            return i;
        }
        return -1;
    }
    struct Rail {
        V3 a, b;      // ends of the riding edge
        V3 d;         // along it, in plan
        float L, w;   // length in plan
        int type;
        bool rideOn;  // low enough at the start to be ridden straight on to
        float top(float s) const { return lrp(a.y, b.y, sat(s / L)); }
    };
    std::vector<Rail> rails;
    // ---- tunnels
    struct Cave {
        float z0, z1, half, h;
        std::vector<float> x, floor, left, right; // every metre from z0: its middle, its floor, and the ground at either rim
        std::vector<float> holes;                 // z of each gap in the roof
        static constexpr float RIM = 4;           // how far past its walls the roof rests on the ground
        float at(const std::vector<float>& v, float z) const {
            const float u = mx(0.f, mn(z - z0, (float)v.size() - 1.001f));
            return lrp(v[(size_t)u], v[(size_t)u + 1], u - std::floor(u));
        }
        float yaw(float z) const { return std::atan2(at(x, z + 3) - at(x, z - 3), 6.f); }
        bool hole(float z, float d) const {
            for (float q : holes)
                if (const float a = (z - q) / 3.f, b = d / (half * .5f); a * a + b * b < 1)
                    return true;
            return false;
        }
        float ceiling(float z, float d) const {
            const float u = mn(1.15f, std::fabs(d) / half);
            return at(floor, z) + h * (1 - .42f * u * u);
        }
        float top(float z, float d) const { // of the roof, as it is ridden over
            const float u = mx(-1.f, mn(1.f, d / (half + RIM))), g = lrp(at(left, z), at(right, z), .5f + .5f * u);
            return mx(g + .7f * (1 - u * u), lrp(at(floor, z) + h + 1, g, u * u * u * u));
        }
    };
    std::vector<Cave> caves;
    int caveAt(float x, float z, float& d) const { // the one whose roof is over or under this spot; d: right of its middle
        for (size_t i = 0; i < caves.size(); i++) {
            const Cave& c = caves[i];
            if (z <= c.z0 || z >= c.z1)
                continue;
            d = (x - c.at(c.x, z)) * std::cos(c.yaw(z));
            if (std::fabs(d) < c.half + Cave::RIM)
                return (int)i;
        }
        return -1;
    }
    bool nearCave(float x, float z, float pad) const {
        for (auto& c : caves)
            if (z > c.z0 - 12 && z < c.z1 + 12 && std::fabs(x - c.at(c.x, z)) * std::cos(c.yaw(z)) < c.half + Cave::RIM + pad)
                return true;
        return false;
    }
    float inCave(V3 p) const { // 0 out in the open .. 1 well inside
        float d;
        const int i = caves.empty() ? -1 : caveAt(p.x, p.z, d);
        if (i < 0 || p.y > caves[(size_t)i].top(p.z, d) - .3f)
            return 0;
        const Cave& c = caves[(size_t)i];
        return ss(0, 9, p.z - c.z0) * ss(0, 9, c.z1 - p.z);
    }
    void layCaves() { // once the ground is down
        caves.clear();
        for (auto& q : CO.caves) {
            Cave c;
            c.z0 = q.p.front().x, c.z1 = q.p.back().x;
            c.half = q.w * .5f, c.h = q.h;
            const int n = (int)(c.z1 - c.z0) + 2;
            std::vector<float> mid((size_t)n);
            size_t k = 0;
            for (int i = 0; i < n; i++) {
                const float z = c.z0 + (float)i;
                while (k + 2 < q.p.size() && q.p[k + 1].x < z)
                    k++;
                mid[(size_t)i] = lrp(q.p[k].y, q.p[k + 1].y, sat((z - q.p[k].x) / (q.p[k + 1].x - q.p[k].x)));
            }
            auto smooth = [&](std::vector<float>& v, int by) {
                std::vector<float> o(v.size());
                for (int i = 0; i < n; i++) {
                    const int m = std::min({by, i, n - 1 - i}); // the ends stay where they are
                    float t = 0;
                    for (int j = i - m; j <= i + m; j++)
                        t += v[(size_t)j];
                    o[(size_t)i] = t / (float)(2 * m + 1);
                }
                v.swap(o);
            };
            smooth(mid, 6);
            c.x = mid;
            for (auto* v : {&c.floor, &c.left, &c.right})
                v->resize((size_t)n);
            for (int i = 0; i < n; i++) {
                const float z = c.z0 + (float)i, a = c.yaw(z), cs = std::cos(a), sn = std::sin(a);
                auto g = [&](float d) { return H(c.x[(size_t)i] + d * cs, z - d * sn); };
                c.floor[(size_t)i] = (g(0) + g(-c.half * .35f) + g(c.half * .35f)) / 3;
                c.left[(size_t)i] = g(-c.half - Cave::RIM), c.right[(size_t)i] = g(c.half + Cave::RIM);
            }
            smooth(c.floor, 5);
            if (c.z1 - c.z0 > 90)
                for (float z = c.z0 + 38; z < c.z1 - 25; z += 45)
                    c.holes.push_back(z);
            caves.push_back(c);
        }
        for (auto& c : caves) { // ice underfoot and up the walls, and hardly any of the sky
            const int j0 = std::max(0, (int)(c.z0 - G.cz0)), j1 = std::min(G.cnz - 1, (int)(c.z1 - G.cz0) + 1);
            for (int j = j0; j <= j1; j++)
                for (int i = 0; i < G.cnx; i++) {
                    const float x = G.cx0 + (float)i * G.ccell, z = G.cz0 + (float)j * G.ccell;
                    if (z <= c.z0 || z >= c.z1 || std::fabs(x - c.at(c.x, z)) > c.half * 2 + 8)
                        continue;
                    const float d = (x - c.at(c.x, z)) * std::cos(c.yaw(z)), in = ss(0, 10, z - c.z0) * ss(0, 10, c.z1 - z);
                    if (std::fabs(d) > c.half + 2)
                        continue;
                    float day = 0;
                    for (float q : c.holes)
                        day = mx(day, 1 - ss(2, 13, std::fabs(z - q)));
                    const size_t k = (size_t)j * (size_t)G.cnx + (size_t)i;
                    AO[k] = -lrp(.9f, .30f + .32f * day, in); // under nought: as it stands, however dark (Renderer::upload)
                    DYE[k] = lrp(.25f, .44f, ss(.6f, 1.f, std::fabs(d) / c.half)) + .05f * gn(x * .13f, z * .13f, 71u);
                }
        }
    }
    // ---- gorges, and the bridges over them
    struct Deck {
        float z0, z1, x, half, y0, y1;
        float at(float z) const { return lrp(y0, y1, sat((z - z0) / (z1 - z0))); }
        // or part of a landmark: any way round, up and down, and leaning. Along s from (x, z0), then d to the right of that
        struct Pt {
            float s, y, half, lean;
        };
        std::vector<Pt> pts;
        float yaw = 0, wall0 = 0, wall1 = -1; // walled from one to the other
        int mark = -1;
        void local(float px, float pz, float& s, float& d) const {
            if (pts.empty()) {
                s = pz - z0, d = px - x;
                return;
            }
            const V3 f = headOf(yaw), r = rightOf(yaw);
            s = (px - x) * f.x + (pz - z0) * f.z, d = (px - x) * r.x + (pz - z0) * r.z;
        }
        Pt spot(float s) const {
            size_t i = 0;
            while (i + 2 < pts.size() && s > pts[i + 1].s)
                i++;
            const Pt &a = pts[i], &b = pts[i + 1];
            const float u = sat((s - a.s) / (b.s - a.s));
            return {s, lrp(a.y, b.y, u), lrp(a.half, b.half, u), lrp(a.lean, b.lean, u)};
        }
        float top(float px, float pz) const {
            if (pts.empty())
                return at(pz);
            float s, d;
            local(px, pz, s, d);
            const Pt q = spot(s);
            return q.y + d * q.lean;
        }
        bool on(float px, float pz, float pad) const {
            if (pts.empty())
                return pz > z0 && pz < z1 && std::fabs(px - x) < half + pad;
            float s, d;
            local(px, pz, s, d);
            return s > pts.front().s && s < pts.back().s && std::fabs(d) < spot(s).half + pad;
        }
    };
    std::vector<Deck> decks;       // one to a gorge, then those of the landmarks
    std::vector<float> leapSpeed;  // how fast the edge must be left to land beyond it, m/s
    int deckAt(float x, float z, float pad = 0) const {
        for (size_t i = 0; i < decks.size(); i++)
            if (decks[i].on(x, z, pad))
                return (int)i;
        return -1;
    }
    int gorgeAt(float x, float z, float pad = 0) const { // over one, or in it
        for (size_t i = 0; i < CO.gorges.size(); i++)
            if (const auto& g = CO.gorges[i]; z > g.z - pad && z < g.z + g.gap + pad && x > g.x0 - pad && x < g.x1 + pad)
                return (int)i;
        return -1;
    }
    float rim(int i) const { return mn(decks[(size_t)i].y0, decks[(size_t)i].y1); }
    // ---- landmarks: what of them can be ridden and what is solid. Landmarks.h draws them by the same numbers
    struct Mark {
        MarkK k;
        V3 f, r;      // the way it points, and to the right of that, in plan
        float slope;  // of the ground along it
        V3 o;         // the middle, on the snow
        std::vector<float> n; // sizes by kind
        V3 plan(float s, float d) const { return v3(o.x + f.x * s + r.x * d, 0, o.z + f.z * s + r.z * d); }
    };
    struct Serac {
        V3 p; // its foot
        float r, h, yaw;
        uint seed;
        bool down; // one that has come down and lies on its side along its yaw
    };
    std::vector<Mark> marks;
    std::vector<Obst> markSolid;
    struct Build { // one of the buildings of Buildings.h: its plot, and what it stands on
        int kind = 0, floors = 1;
        float x = 0, z = 0, yaw = 0, w = 0, d = 0, side = 0, front = 0, hu = 0, hv = 0, rad = 0, floor = 0, lo = 0, hi = 0;
        uint seed = 0;
    };
    std::vector<Build> builds;
    int buildTris = 0;
    std::vector<Rail> markRails;
    std::vector<Serac> seracs;
    std::vector<V3> fallTop, fallFoot; // a frozen fall, a metre or so apart: where it comes over, and where it lands
    static constexpr float SHIP_DECK = 3.5f, SHIP_LEAN = .2126f; // over the ice amidships; twelve degrees
    static float shipHalf(float s) { // half the beam at the deck, along the hull
        return s > 6 ? 5.3f * std::sqrt(mx(.02f, 1 - .93f * (s - 6) * (s - 6) / 400)) : s < -14 ? lrp(5.3f, 3.9f, ss(-14, -26, s)) : 5.3f;
    }
    bool onMark(float x, float z, float pad) const {
        for (auto& q : marks) {
            const float s = (x - q.o.x) * q.f.x + (z - q.o.z) * q.f.z, d = (x - q.o.x) * q.r.x + (z - q.o.z) * q.r.z;
            const int k = q.k.kind;
            const float back = k == MK_SHIP ? 62.f : k == MK_ICEFALL ? q.k.a : k == MK_FALL ? 12.f : k == MK_TOWERS ? .32f * q.k.b : 24.f, on = k == MK_SHIP ? 58.f : k == MK_FALL ? 25.f : k == MK_PLANE ? 40.f : k == MK_MINE ? 30.f : back,
                        wide = k == MK_SHIP ? 9.f : k == MK_ICEFALL ? q.k.b : k == MK_FALL ? .5f * q.k.a : k == MK_TOWERS ? .5f * q.k.a + .32f * q.k.b : 17.f;
            if (s > -back - pad && s < on + pad && std::fabs(d) < wide + pad)
                return true;
        }
        return false;
    }
    void layMarks() {
        marks.clear(), markSolid.clear(), markRails.clear(), seracs.clear(), fallTop.clear(), fallFoot.clear();
        for (size_t mi = 0; mi < CO.marks.size(); mi++) {
            const MarkK& k = CO.marks[mi];
            Mark q;
            q.k = k;
            q.f = headOf(k.yaw), q.r = rightOf(k.yaw);
            q.o = v3(k.x, H(k.x, k.z), k.z);
            q.slope = 0;
            auto ground = [&](float s, float d) {
                const V3 p = q.plan(s, d);
                return H(p.x, p.z);
            };
            auto solid = [&](float s, float d, float r, float h, int kind, float up = 0) { // h over the snow, or over `up` metres above it
                const V3 p = q.plan(s, d);
                markSolid.push_back({p.x, H(p.x, p.z) + up, p.z, r, h, kind});
            };
            auto deck = [&](std::vector<Deck::Pt> pts, float w0, float w1) {
                Deck t{};
                t.x = q.o.x, t.z0 = q.o.z;
                t.yaw = k.yaw;
                t.pts = std::move(pts);
                t.wall0 = w0, t.wall1 = w1;
                t.mark = (int)mi;
                decks.push_back(t);
            };
            if (k.kind == MK_SHIP) {
                q.slope = (ground(26, 0) - ground(-26, 0)) / 52;
                const float mid = .5f * (ground(26, 0) + ground(-26, 0));
                q.o.y = mid;
                auto deckY = [&](float s) { return mid + q.slope * s + SHIP_DECK + .9f * ss(8, 25, s) + .5f * ss(-12, -26, s); };
                std::vector<Deck::Pt> p;
                for (int i = 0; i <= 6; i++) { // the snow that has drifted up against her stern
                    const float u = (float)i / 6, s = -52 + 26 * u, e = u * u * (3 - 2 * u) * .5f + u * .5f;
                    p.push_back({s, mx(ground(s, 0) + .04f, lrp(ground(-52, 0) + .04f, deckY(-26), e)), lrp(6.f, 3.7f, u), SHIP_LEAN * ss(.3f, 1, u)});
                }
                for (float s = -20; s <= 24.1f; s += 4)
                    p.push_back({s, deckY(s), shipHalf(s) - .25f, SHIP_LEAN});
                deck(p, -25, 19);
                const Deck& t = decks.back();
                for (float s = -46; s <= 22; s += 1.5f) { // the drift and the hull under it, up to just short of the deck
                    const float half = s < -26 ? t.spot(s).half * .9f : shipHalf(s), r = s < -26 ? 1.2f : mn(1.1f, half * .6f);
                    for (float d : {-1.f, -.34f, .34f, 1.f}) {
                        const float at_ = d * (half - r), top = t.spot(s).y + at_ * t.spot(s).lean, g = ground(s, at_);
                        if (top - g > 1.3f)
                            solid(s, at_, r, top - g - .55f, 3);
                    }
                }
                q.n = {deckY(-26), deckY(0), deckY(26)};
                for (float s : {-13.f, 3.f, 16.f})
                    solid(s, 0, .42f, 14, 3);
            } else if (k.kind == MK_PLANE) {
                q.slope = (ground(9, 0) - ground(-9, 0)) / 18;
                for (float s = -8.5f; s <= 7; s += .8f) // the two sides of the hold
                    for (float d : {-2.05f, 2.05f})
                        solid(s, d, .2f, 2.7f, 3);
                for (float d = -14; d < -3; d += 1.6f) // the wing still on her
                    solid(-.3f, d, 1.1f, 1.5f, 3);
                solid(15, -7.5f, 1.9f, 2.6f, 3), solid(-16, -7, 1.6f, 2.6f, 3), solid(-18.5f, -7, .6f, 6, 3), solid(9.5f, 13.5f, 1.1f, 1.6f, 3);
                std::vector<Deck::Pt> p;
                for (int i = 0; i <= 8; i++) { // the other wing, torn off and lying up the hill's own ramp
                    const float u = (float)i / 8, s = -10 + 16 * u;
                    p.push_back({s, ground(s, 8) + .03f + 2.0f * std::pow(u, 1.5f), 1.4f + .75f * u, 0});
                }
                // its own line, eight metres to the right of the hull
                const V3 at_ = q.plan(0, 8);
                deck(p, 0, -1);
                decks.back().x = at_.x, decks.back().z0 = at_.z;
                for (float s = 1.5f; s < 6; s += 1)
                    for (float d : {7.f, 9.f})
                        solid(s, d, .7f, mx(.2f, 2.0f * std::pow((s + 10) / 16, 1.5f) - .6f), 3);
            } else if (k.kind == MK_MINE) {
                for (float s : {-2.8f, 2.8f})
                    for (float d : {-2.6f, 2.6f})
                        solid(s, d, .4f, 11, 3);
                solid(0, 0, 1.7f, 1.6f, 3);
                for (float s = -4.5f; s <= 4.6f; s += 2.2f)
                    solid(s, -12, 3.2f, 4.2f, 3), solid(s, -10.8f, 3.2f, 4.2f, 3);
                for (float s : {-7.f, -4.6f, 3.f})
                    solid(s, 12.4f, .95f, 1.6f, 3);
                Rail r; // the near rail of the ore track
                const V3 a = q.plan(-13, 9), b = q.plan(13, 9);
                r.a = v3(a.x, H(a.x, a.z) + .32f, a.z), r.b = v3(b.x, H(b.x, b.z) + .32f, b.z);
                r.d = v3(b.x - a.x, 0, b.z - a.z), r.L = len(r.d), r.d = r.d * (1 / r.L);
                r.w = .6f, r.type = RAIL_STEEL, r.rideOn = true;
                markRails.push_back(r);
            } else if (k.kind == MK_ICEFALL) {
                // cells wide enough that the lanes across a row stay at least 6 m open, even with the jitter and the lean
                const float cell = 13.5f;
                Rng R{(uint)(int)(k.z * 3 + k.x) + 77u};
                for (float z = -k.a + 5; z < k.a - 3; z += cell * .92f)
                    for (float x = -k.b + 5 + 4 * std::sin(z * .11f); x < k.b - 3; x += cell) { // rows that wander, so that the lanes between them do
                        const float edge = mn(mn(k.a - std::fabs(z), k.b - std::fabs(x)) / 25, 1.f), big = std::pow(R(), 1.4f);
                        const float h = lrp(2.5f, 10.f, big) * lrp(.55f, 1.f, edge), rad = mn(2.8f, .8f + .2f * h), px = k.x + x + R.r(-.8f, .8f), pz = k.z + z + R.r(-1.f, 1.f), yw = R.r(-.5f, .5f);
                        const bool down = R() < .13f; // and here and there one has come down, lying along its yaw
                        seracs.push_back({v3(px, H(px, pz), pz), rad, down ? rad * 2.2f + R.r(0.f, 4.f) : h, yw, R.s, down});
                        markSolid.push_back({px, H(px, pz), pz, rad * 1.02f, down ? rad * 1.1f : h * .93f, 4});
                    }
            } else if (k.kind == MK_TOWERS) {
                for (float d : {-1.f, 1.f})
                    solid(0, d * .5f * k.a, .25f * k.b, k.b, 1);
            } else if (k.kind == MK_FALL) {
                for (float x = k.x - .5f * k.a; x <= k.x + .5f * k.a + .01f; x += 1) {
                    float z = k.z, most = 0;
                    for (float t = k.z - 25; t < k.z + 25; t += .5f)
                        if (const float fall = H(x, t) - H(x, t + 3); fall > most)
                            most = fall, z = t + 1.5f;
                    if (most < 4.5f) // no cliff here to hang from
                        continue;
                    float a = z, b = z;
                    while (a > z - 14 && H(x, a - 1) - H(x, a) > .8f)
                        a -= .5f;
                    while (b < z + 14 && H(x, b) - H(x, b + 1) > .8f)
                        b += .5f;
                    fallTop.push_back(v3(x, H(x, a), a)), fallFoot.push_back(v3(x, H(x, b), b));
                    if ((int)fallTop.size() % 2)
                        markSolid.push_back({x, H(x, b), b + .6f, .9f, .35f * (H(x, a) - H(x, b)), 4});
                }
            }
            marks.push_back(q);
        }
    }
    void layDecks() {
        decks.clear();
        leapSpeed.clear();
        for (auto& g : CO.gorges) {
            // from sound ground to sound ground: the edges are rounded, and the far one may stand higher
            auto sound = [&](float z, float to) { return std::fabs(H(g.bx, z + to * 1.5f) - H(g.bx, z)) < 1.2f && std::fabs(H(g.bx, z + to * 3) - H(g.bx, z)) < 2.2f; };
            float z0 = g.z - 2, z1 = g.z + g.gap + 2;
            for (int k = 0; k < 20 && !sound(z0, -1); k++)
                z0 -= .5f;
            for (int k = 0; k < 20 && !sound(z1, 1); k++)
                z1 += .5f;
            decks.push_back({z0, z1, g.bx, g.bw * .5f, H(g.bx, z0) + .06f, H(g.bx, z1) + .06f});
            // off the end of whatever stands at the edge, on to the far side: how far down that is, and which way he is thrown
            float need = 99, x = .5f * (g.x0 + g.x1);
            for (auto& k : KICKS)
                if (std::fabs(k.z - g.z) < 12 && xc(k.z) + k.dx > g.x0 && xc(k.z) + k.dx < g.x1)
                    x = xc(k.z) + k.dx;
            // The lip has been rounded off a little by the grid, and he leaves it where it serves him: the least speed from any point of it
            for (float at_ = g.z - 7; at_ <= g.z; at_ += .25f) {
                const float up = (H(x, at_) - H(x, at_ - 1.5f)) / 1.5f, D = g.z + g.gap + 4 - at_, down = H(x, at_) - H(x, g.z + g.gap + 4) + D * up;
                if (down > .5f)
                    need = mn(need, D * std::sqrt(GRAV / (2 * down)) * std::sqrt(1 + up * up));
            }
            need *= 1.06f;
            leapSpeed.push_back(need);
        }
    }
    // the middle of a pipe or a canyon, and which way it runs
    float pipeX(const PipeK* q, float z) const { return q->way < 0 ? xc(z) : open.x(q->way, z); }
    float pipeYaw(const PipeK* q, float z) const { return q->way < 0 ? spineYaw(z) : open.yaw(q->way, z); }
    const PipeK* pipeAt(float x, float z, float pad = 0) const { // the superpipe round this point
        for (auto& p : PIPES)
            if (z > p.z0 + 8 && z < p.z1 - 6 && std::fabs(x - xc(z)) < p.lip() + 1.5f + pad)
                return &p;
        for (auto& q : CO.canyons)
            if (const PipeK& p = q.pipe; p.way >= 0 && z > p.z0 + 8 && z < p.z1 - 6 && std::fabs(x - open.x(p.way, z)) * std::cos(open.yaw(p.way, z)) < p.lip() + 1.5f + pad)
                return &p;
        return nullptr;
    }
    float pipeH(float x, float z) const {
        float b = 0;
        for (auto& p : PIPES) {
            if (z <= p.z0 || z >= p.z1)
                continue;
            const float t = ss(p.z0, p.z0 + 12, z) * (1 - ss(p.z1 - 12, p.z1, z)), r = std::fabs(x - xc(z)) - p.flat;
            if (r <= 0)
                continue;
            const float w = p.reach(), top = p.rise();
            b = mx(b, t * (r < w ? p.R - std::sqrt(p.R * p.R - r * r) : mx(0, top - mx(0, r - w - 4) / 2.4f)));
        }
        return b;
    }

    // ------------------------------------------------ course and surface
    float xc(float z) const { return tabv(T.data(), G, z, 1); }
    F4 snowAt(float x, float z) const {
        if (CO.open) {
            float in;
            if (const int c = caves.empty() ? -1 : caveAt(x, z, in); c >= 0 && std::fabs(in) < caves[(size_t)c].half)
                return snowToday({.14f, .46f, 0, .045f});
            return snowToday(open.snow(x, z));
        }
        const float d = x - xc(z);
        F4 s = snowToday(haldenSnow(x, z, d));
        rough.wear(s, x, z, d);
        return s;
    }
    float zRun() const { return CO.longRun() ? Z_FINISH + 150 : 1575.f; } // ground looked after for the rider
    float hw(float z) const { return tabv(T.data(), G, z, 2); }
    // half the opening of a gate: on an open mountain they are wide marks where runs meet
    static float gateHalf() { return CO.open ? 9.f : GATE_HALF; }
    // How far right of the middle of the piste, and half its width: of the main line, or on an open mountain of the nearest run
    float across(float x, float z, float& half) const {
        if (CO.open) {
            float d;
            open.run(x, z, d, half);
            return d;
        }
        half = hw(z);
        return x - xc(z);
    }
    // which way the hill draws a rider: along the piste, or down the slope where there is none
    float drawTo(float x, float z) const {
        if (!CO.open)
            return spineYaw(z);
        float d, half;
        if (const int r = open.run(x, z, d, half); r >= 0 && std::fabs(d) < half + 3)
            return open.yaw(r, z);
        float gx, gz;
        grad(x, z, 7, gx, gz);
        return mx(-1.f, mn(1.f, std::atan2(-gx, mx(.05f, -gz))));
    }
    // clear and even enough to be put down on, near a spot
    V3 safeSpot(float x, float z) const {
        x = mx(-CO.side + 45, mn(CO.side - 45, x));
        z = mx(3.f, mn(z, Z_FINISH - 20));
        V3 best = v3(x, 0, z);
        float least = 1e9f;
        for (int k = 0; k < 60; k++) { // round and outwards
            const float r = 1.9f * std::sqrt((float)k), a = (float)k * 2.39996f, px = x + r * std::cos(a), pz = mx(2.f, z + r * std::sin(a));
            float gx, gz, bad = r * .12f;
            grad(px, pz, 1.5f, gx, gz);
            bad += 6 * mx(0.f, std::sqrt(gx * gx + gz * gz) - .95f) + (gz > -.02f ? 3.f : 0.f);
            const int b = (int)((pz + 60) / 8);
            for (int q = std::max(0, b - 1); q <= std::min((int)bins.size() - 1, b + 1); q++)
                for (int i : bins[(size_t)q]) {
                    const Obst& o = obst[(size_t)i];
                    const float dz = o.z - pz, dx = std::fabs(o.x - px); // some way on as well as here
                    if (dz > -1.2f - o.r && dz < 9 && dx < o.r + 1.3f)
                        bad += dz < 2 ? 40 : 6;
                }
            if (bad < least)
                least = bad, best = v3(px, 0, pz);
        }
        best.y = H(best.x, best.z);
        return best;
    }
    float spineYaw(float z) const { return std::atan2(xc(z + 4) - xc(z - 4), 8.f); }
    // a metre along x is this much square to a switchback's line; 1 on every other mountain
    float square(float z) const { return CO.zigzag ? std::cos(spineYaw(z)) : 1.f; }
    float gateYaw(float z) const { return CO.zigzag ? spineYaw(z) : 0.f; }
    // metres ridden to z: down the hill, except on a switchback, where its legs run across it
    std::vector<float> ridden; // every half metre from G.z0; empty unless zigzag
    float along(float z) const {
        if (ridden.empty())
            return z;
        const float u = mx(0.f, mn((z - G.z0) / G.dz, (float)ridden.size() - 1.001f));
        return lrp(ridden[(size_t)u], ridden[(size_t)u + 1], u - std::floor(u));
    }
    // where (x, z) lies from a lip: metres past it down the run, and across from its middle
    void fromLip(const Kick& k, float x, float z, float& past, float& side) const {
        const float dx = x - xc(k.z) - k.dx, dz = z - k.z, a = gateYaw(k.z);
        past = CO.zigzag ? dx * std::sin(a) + dz * std::cos(a) : dz;
        side = CO.zigzag ? dx * std::cos(a) - dz * std::sin(a) : dx;
    }
    V3 atLip(const Kick& k, float past, float side) const { // and back again, on the snow
        const float a = gateYaw(k.z), x = xc(k.z) + k.dx + past * std::sin(a) + side * std::cos(a), z = k.z + past * std::cos(a) - side * std::sin(a);
        return v3(x, H(x, z), z);
    }
    float H(float x, float z) const {
        float u = (x - G.cx0) / G.ccell, v = (z - G.cz0) / G.ccell;
        if (!C.empty() && u > 3 && v > 3 && u < G.cnx - 4 && v < G.cnz - 4)
            return bsp(C.data(), G.cnx, G.cnz, u, v);
        return nearH(x, z, .5f, T.data(), G);
    }
    // how much of H(x, z) is what Rough laid: the same nine grid points and weights, so that the rest is the hill as it was
    float fineH(float x, float z) const {
        const float u = (x - G.cx0) / G.ccell, v = (z - G.cz0) / G.ccell;
        if (!rough.on() || !(u > 3 && v > 3 && u < G.cnx - 4 && v < G.cnz - 4))
            return 0;
        const int i = (int)std::floor(u + .5f), j = (int)std::floor(v + .5f);
        const float fx = u - (float)i, fy = v - (float)j,
                    wx[3] = {.5f * (.5f - fx) * (.5f - fx), 0, .5f * (.5f + fx) * (.5f + fx)},
                    wy[3] = {.5f * (.5f - fy) * (.5f - fy), 0, .5f * (.5f + fy) * (.5f + fy)};
        float y = 0;
        for (int b = 0; b < 3; b++)
            for (int a = 0; a < 3; a++) {
                const float px = G.cx0 + (float)(i + a - 1) * G.ccell, pz = G.cz0 + (float)(j + b - 1) * G.ccell;
                y += (a == 1 ? 1 - wx[0] - wx[2] : wx[a]) * (b == 1 ? 1 - wy[0] - wy[2] : wy[b]) * rough.height(px, pz, px - xc(pz));
            }
        return y;
    }
    void grad(float x, float z, float e, float& gx, float& gz) const {
        gx = (H(x + e, z) - H(x - e, z)) / (2 * e);
        gz = (H(x, z + e) - H(x, z - e)) / (2 * e);
    }
    // the line that threads every turn of the run, used to keep timber off it and to steer the test rider
    float lineX(float z) const {
        if (CO.open)
            return open.ways.empty() ? xc(z) : open.x(0, z);
        if (turns.empty())
            return xc(z);
        const int n = (int)turns.size();
        if (z <= turns[0].z)
            return lrp(xc(z), turns[0].x, ss(turns[0].z - 45, turns[0].z, z));
        for (int i = 0; i + 1 < n; i++)
            if (z < turns[i + 1].z && (turns[i + 1].z - turns[i].z > 130 || CO.bendy)) // few gates, or bends: follow the course between them
                return xc(z) + lrp(turns[i].x - xc(turns[i].z), turns[i + 1].x - xc(turns[i + 1].z), ss(turns[i].z, turns[i + 1].z, z));
            else if (z < turns[i + 1].z)
                return lrp(turns[i].x, turns[i + 1].x, ss(turns[i].z, turns[i + 1].z, z));
        return lrp(turns[n - 1].x, xc(z), ss(turns[n - 1].z, turns[n - 1].z + 30, z));
    }
    float kickH(float x, float z) const {
        float b = 0;
        for (auto& k : KICKS) {
            float past, side;
            fromLip(k, x, z, past, side);
            float u = (past + k.L) / k.L;
            if (u <= 0 || past > 1.2f)
                continue;
            float lat = 1 - ss(k.hw, k.hw + 1.7f, std::fabs(side));
            b = mx(b, lat * k.h * (u <= 1 ? u * u : 1 - ss(0, 1.0f, past)));
        }
        return b;
    }
    // on a surveyed course the named drops are wind lips built where the ground really rolls over
    float lipH(float x, float z) const {
        float b = 0;
        if (CO.real())
            for (auto& d : DROPS) {
                float u = (z - (d.z - d.len)) / d.len;
                if (u <= 0 || z > d.z + d.w)
                    continue;
                float e = hw(d.z) * .85f, lat = 1 - ss(e, e + 3.5f, std::fabs(x - xc(d.z)));
                b = mx(b, lat * d.d * (u <= 1 ? u * u : 1 - ss(0, d.w, z - d.z)));
            }
        return b;
    }
    // Every run was cut much the same width all the way down. This opens it into bowls and closes it into chutes, by long smooth
    // turns, and leaves room for whatever was built: gates, lips, landings, rails, houses, pipes, the start and the finish.
    std::vector<float> was; // half the width as it was cut, at every step of the table
    float cutWidth(float z) const {
        const float u = mx(0.f, mn((z - G.z0) / G.dz, (float)was.size() - 1.001f));
        return was.empty() ? hw(z) : lrp(was[(size_t)u], was[(size_t)u + 1], u - std::floor(u));
    }
    void varyWidth() {
        was.clear();
        if (CO.zigzag || CO.open || (CO.mode != MODE_RACE && CO.mode != MODE_PARK) || (!CO.real() && !CO.haldenLong()))
            return;
        uint seed = 5381;
        for (char c : CO.id)
            seed = seed * 33u ^ (uint8_t)c;
        const size_t n = (size_t)G.nz;
        std::vector<float> least(n, 6.4f), most(n, 24.f), w(n);
        was.resize(n);
        auto zone = [&](std::vector<float>& v, float a, float b, float x, bool low) {
            for (int i = std::max(0, (int)((a - G.z0) / G.dz)); i <= std::min((int)n - 1, (int)((b - G.z0) / G.dz)); i++)
                v[(size_t)i] = low ? mx(v[(size_t)i], x) : mn(v[(size_t)i], x);
        };
        for (auto& g : CO.turns())
            zone(least, g.z - 14, g.z + 14, std::fabs(g.dx) + 5.6f, true);
        if (FORK_GATE >= 0)
            zone(least, GATES[(size_t)FORK_GATE].z - 40, GATES[(size_t)FORK_GATE].z + 130, 11.5f, true);
        for (auto& k : KICKS)
            zone(least, k.z - 34, k.z + 70, mx(8.5f, std::fabs(k.dx) + k.hw + 3), true);
        for (auto& d : DROPS)
            zone(least, d.z - 26, d.z + 75, 8.5f, true), zone(most, d.z - 30, d.z + 20, 15.f, false); // the lip runs from side to side
        for (auto& r : CO.rails)
            zone(least, r.z0 - 26, r.z1 + 26, mx(std::fabs(r.dx0), std::fabs(r.dx1)) + 4, true);
        for (auto& h : CO.houses)
            zone(most, h.z - 24, h.z + 24, mx(6.f, std::fabs(h.dx) - .6f * mx(h.w, h.d) - 1.5f), false);
        if (CO.mode == MODE_RACE) // the slalom's turns
            zone(least, Z_FINISH - 575, Z_FINISH, 9, true);
        for (size_t i = 0; i < n; i++) {
            const float z = G.z0 + (float)i * G.dz;
            was[i] = T[i * NC + 2];
            const float bend = std::fabs(xc(z + 14) - 2 * xc(z) + xc(z - 14)) / 196, // tight bends were cut, and banked, to their width
                        free = ss(35, 110, z) * (1 - ss(Z_FINISH - 170, Z_FINISH - 100, z)) * (1 - ss(.006f, .014f, bend));
            const float a = 1.25f * gn(z / 105.f, 4.f, seed) + .7f * gn(z / 260.f, 8.f, seed + 1u), f = a > 0 ? 1 + 1.15f * a : 1 / (1 - 1.15f * a);
            bool cut = false; // a pipe keeps its walls
            for (auto& p : PIPES)
                cut |= z > p.z0 - 60 && z < p.z1 + 60;
            const float to = mn(mx(was[i] * f, least[i]), mx(most[i], least[i]));
            w[i] = cut ? was[i] : lrp(was[i], to, free);
        }
        for (int pass = 0; pass < 2; pass++) { // no steps in the edge
            std::vector<double> sum(n + 1, 0);
            for (size_t i = 0; i < n; i++)
                sum[i + 1] = sum[i] + w[i];
            for (size_t i = 0; i < n; i++) {
                const size_t a = i > 20 ? i - 20 : 0, b = std::min(n - 1, i + 20);
                w[i] = (float)((sum[b + 1] - sum[a]) / (double)(b + 1 - a));
            }
        }
        for (size_t i = 0; i < n; i++)
            T[i * NC + 2] = w[i];
    }
    void buildCourse() {
        memset(&G, 0, sizeof G);
        G.z0 = -160;
        G.dz = .5f;
        G.nz = CO.real() ? (int)CO.xc.size() : mx(5900, (int)(Z_FINISH + 1340) * 2);
        G.zEnd = Z_END;
        T.assign((size_t)G.nz * NC, 0);
        std::vector<double> y(G.nz);
        double acc = 0;
        int i0 = (int)((0 - G.z0) / G.dz);
        for (int i = 0; i < G.nz; i++) {
            float z = G.z0 + i * G.dz, s = CO.haldenLong() ? keys(K_SLOPE2, z) : keys(K_SLOPE, z), step = 0;
            for (auto& d : DROPS) {
                if (z <= d.z)
                    s = lrp(s, d.lip, ss(d.z - 19, d.z - 1.5f, z));
                else
                    s = lrp(s, -d.land, 1 - ss(d.z + d.len, d.z + d.len + 26, z));
                step -= d.d * ss(d.z, d.z + d.w, z);
            }
            y[i] = acc + step;
            acc += (s - (CO.haldenLong() ? .045f * ss(18, 85, z) * (1 - ss(Z_FINISH - 210, Z_FINISH - 120, z)) : 0.f)) * G.dz;
        }
        for (int i = 0; i < G.nz; i++) {
            float z = G.z0 + i * G.dz, *r = &T[(size_t)i * NC];
            r[0] = (float)(y[i] - y[i0]);
            const bool two = CO.haldenLong();
            r[1] = two ? keys(K_X2, z) : keys(K_X, z);
            r[2] = two ? keys(K_HW2, z) : keys(K_HW, z);
            r[3] = two ? keys(K_BL2, z) : keys(K_BL, z);
            r[4] = two ? keys(K_BR2, z) : keys(K_BR, z);
            if (CO.real()) {
                r[1] = CO.xc[(size_t)i];
                r[2] = CO.hw[(size_t)i];
            }
        }
        varyWidth();
        open.clear();
        if (CO.open)
            open.lay(*this);
        for (auto& q : CO.canyons) {
            q.pipe.way = -1;
            for (int k = 0; k < open.runs; k++)
                if (open.ways[(size_t)k].name == q.run)
                    q.pipe.way = k;
        }
        ridden.clear();
        if (CO.zigzag) {
            ridden.resize((size_t)G.nz);
            double run = G.z0;
            for (int i = 0; i < G.nz; i++) {
                ridden[(size_t)i] = (float)run;
                const float d = (T[(size_t)mn(i + 1, G.nz - 1) * NC + 1] - T[(size_t)i * NC + 1]) / G.dz;
                run += std::sqrt(1 + d * d) * G.dz;
            }
        }
        G.lo = -1100 - CO.sink;
        G.span = 4000;
        if (CO.real()) { // room for the lowest valley and the highest summit in sight
            const auto [a, b] = std::minmax_element(CO.range.begin(), CO.range.end());
            G.lo = mn(-1800, *a - 60);
            G.span = mx(3400, *b + 60) - G.lo;
        }
        G.river = CO.river;
        G.treeline = CO.treeline;
        if (CO.real()) {
            G.rofs = (int)T.size();
            G.rnx = CO.nnx;
            G.rnz = CO.nnz;
            G.rx0 = CO.nx0;
            G.rz0 = CO.nz0;
            G.rcell = CO.ncell;
            T.insert(T.end(), CO.near_.begin(), CO.near_.end());
            for (int i = 0; i < G.nz; i++) // the profile, for whoever asks the table
                T[(size_t)i * NC] = realH(T[(size_t)i * NC + 1], G.z0 + i * G.dz, .5f, T.data(), G);
        }
        G.fx0 = -19000;
        G.fz0 = -2000;
        G.fcell = 36000.f / 2048;
        G.fn = 2048;
        G.cx0 = CO.zigzag ? -330.f : CO.real() ? -240.f : -160.f;
        G.cz0 = -120;
        G.ccell = .5f;
        G.cnx = CO.zigzag ? 1320 : CO.real() ? 960 : 640;
        G.cnz = CO.longRun() ? (int)(Z_FINISH + 396) * 2 : 3640;
        if (CO.open) { // from edge to edge, at a coarser grain: the survey is 2 m, and it costs no more than the others then
            G.ccell = 1;
            G.cx0 = -std::ceil(CO.side + 48);
            G.cnx = (int)(-2 * G.cx0) + 1;
            G.cnz = (int)(Z_FINISH + 396);
        }
        // the wide grid is 4 km square; a run past 3 km takes it at half the grain so that both ends stay on it
        const bool vast = Z_FINISH > 3000;
        G.wcell = vast ? 4.f : 2.f;
        G.wn = 2048;
        G.wx0 = -1024 * G.wcell;
        G.wz0 = vast ? .5f * Z_FINISH - 4096 : CO.longRun() ? -1350 + .55f * (Z_FINISH - 1450) : -1350.f;
        G.zFar = CO.longRun() ? mn(Z_FINISH + 1200, G.wz0 + G.wn * G.wcell - 96) : 2650.f;
        G.pcz = CO.longRun() ? 450 + .5f * (Z_FINISH - 1450) : 450.f;
        for (int i = 0; i < NGATE; i++)
            gates[i] = {xc(GATES[(size_t)i].z) + GATES[i].dx, 0, GATES[i].z};
        turns.clear();
        for (auto& g : CO.turns())
            turns.push_back({xc(g.z) + g.dx, 0, g.z});
        // Leave room for two inner flag panels without colliding. Aim uphill of the big lip.
        alternate = FORK_GATE < 0 ? Gate{0, 0, -500} : Gate{xc(gates[FORK_GATE].z) - 5.0f, 0, gates[FORK_GATE].z};
    }
    void buildSurface() {
        size_t n = (size_t)G.cnx * G.cnz;
        std::vector<float> c(n);
        rough.build(*this);
        AO.assign(n, 1.f);
        DYE.assign(n, 0.f);
        LEE.assign(n, 0.f);
        par(G.cnz, [&, this](int j) {
            float z = G.cz0 + j * G.ccell;
            bool built = !CO.open; // a wide mountain is mostly rows with nothing made on them
            for (auto& k : KICKS)
                built |= std::fabs(z - k.z) < k.L + 6;
            for (int i = 0; i < G.cnx; i++) {
                float x = G.cx0 + i * G.ccell, dye = 0;
                if (CO.open) { // smooth on the runs, wind-worked everywhere else
                    float half;
                    const float d = std::fabs(across(x, z, half));
                    c[(size_t)j * G.cnx + i] = bsp(T.data() + G.rofs, G.rnx, G.rnz, (x - G.rx0) / G.rcell, (z - G.rz0) / G.rcell) +
                                               snowRelief(x, z, 1.f, ss(half * .8f, half + 13, d)) + (built ? kickH(x, z) : 0.f) + lipH(x, z) + pipeH(x, z);
                    if (!built && DROPS.empty())
                        continue;
                } else
                c[(size_t)j * G.cnx + i] = nearH(x, z, .5f, T.data(), G) + kickH(x, z) + lipH(x, z) + pipeH(x, z) + rough.lie(x - xc(z), z) + rough.height(x, z, x - xc(z));
                for (
                    auto& k :
                    KICKS) { // dyed lip and side rails, and the shade that gathers along the cut flanks: paint only, the shape is untouched
                    float past, s;
                    fromLip(k, x, z, past, s);
                    s = std::fabs(s);
                    const float u = (past + k.L) / k.L;
                    if (u < 0 || u > 1.1f || s > k.hw + 4)
                        continue;
                    if (std::fabs(past + .9f) < .3f && s < k.hw)
                        dye = 1;
                    if (u > .22f && past < -.6f && std::fabs(s - k.hw + .30f) < .26f)
                        dye = mx(dye, .8f);
                    if (s > k.hw)
                        AO[(size_t)j * G.cnx + i] *= 1 - .38f * mn(1, u) * ss(4.0f, 1.2f, s - k.hw);
                }
                for (auto& d : DROPS)
                    if (std::fabs(z - d.z + 1.2f) < .3f && std::fabs(x - xc(d.z)) < hw(d.z) * .9f &&
                        std::fmod(std::fabs(x), 3.f) < 1.9f)
                        dye = 1;
                DYE[(size_t)j * G.cnx + i] = dye;
            }
        });
        C.swap(c);
        if (CO.open)
            open.weather(), layCaves(), layDecks(), layMarks();
        shadeRough();
        rails.clear();
        for (auto& k : CO.rails) {
            Rail r;
            r.a = v3(xc(k.z0) + k.dx0, 0, k.z0);
            r.b = v3(xc(k.z1) + k.dx1, 0, k.z1);
            r.a.y = H(r.a.x, r.a.z) + k.h0;
            r.b.y = H(r.b.x, r.b.z) + k.h1;
            r.d = v3(r.b.x - r.a.x, 0, r.b.z - r.a.z);
            r.L = len(r.d);
            r.d = r.d * (1 / r.L);
            r.w = k.w;
            r.type = k.type;
            r.rideOn = k.h0 <= .36f;
            rails.push_back(r);
        }
        rails.insert(rails.end(), markRails.begin(), markRails.end());
        for (int i = 0; i < NGATE; i++)
            gates[i].y = H(gates[i].x, gates[i].z);
        alternate.y = H(alternate.x, alternate.z);
        layPoles();
        plantFlags();
    }

    // Low sun over bumps and ruts: the troughs are a little darker, and what a top hides from the sun is marked for the snow
    // shader to take out of the direct light. Only where something was laid.
    void shadeRough() {
        if (!rough.on())
            return;
        const float el = CO.sun[0] * PI / 180, az = CO.sun[1] * PI / 180, hx = std::sin(az), hz = std::cos(az), te = std::tan(el);
        auto box = [&](float z0, float z1, float x0, float x1) {
            const int j0 = std::max(0, (int)((z0 - G.cz0) / G.ccell)), j1 = std::min(G.cnz - 1, (int)((z1 - G.cz0) / G.ccell));
            for (int j = j0; j <= j1; j++) {
                const float z = G.cz0 + j * G.ccell, mid = xc(z);
                const int i0 = std::max(0, (int)((mid + x0 - G.cx0) / G.ccell)), i1 = std::min(G.cnx - 1, (int)((mid + x1 - G.cx0) / G.ccell));
                for (int i = i0; i <= i1; i++) {
                    const float x = G.cx0 + i * G.ccell, h = H(x, z), made = rough.height(x, z, x - mid);
                    float over = 0; // how far the ground toward the sun stands above the ray
                    for (float t = .5f; t <= 3.5f; t += .5f)
                        over = mx(over, H(x + hx * t, z + hz * t) - h - te * t);
                    const size_t k = (size_t)j * G.cnx + i;
                    AO[k] = mn(AO[k], 1 - .28f * sat(-made / .14f));
                    LEE[k] = mx(LEE[k], sat(over / .05f) * sat(std::fabs(made) / .03f + (over > .1f ? 1.f : 0.f)));
                }
            }
        };
        for (auto& p : rough.patches)
            box(p.z0, p.z1, p.d0 - 1, p.d1 + 1);
        for (auto& r : rough.ruts)
            for (float z = r.z0; z < r.z1; z += 5) {
                const float d = rough.lineAt(z) - xc(z) + r.off;
                box(z, mn(r.z1, z + 4.9f), d - 1.6f, d + 1.6f);
            }
    }

    // Pairs of poles, a turn to each side, down the last half kilometre and into the finish. Kickers, rails and drops are left room.
    void layPoles() {
        poles.clear();
        if (CO.mode != MODE_RACE || CO.zigzag || CO.open) // no slalom across the hill
            return;
        poleZ = mx(20.f, Z_FINISH - 560);
        int sd = 1;
        for (float z = poleZ + 38; z < Z_FINISH - 24 && poles.size() < 60;) {
            const float room = mx(1.f, mn(4.3f, hw(z) - POLE_HALF - 1.2f));
            float x = 0;
            bool ok = false;
            for (int k = 0; k < 4 && !ok; k++) { // this side, the other side, then nearer the middle
                x = xc(z) + (k & 1 ? -sd : sd) * room * (k < 2 ? 1.f : .45f);
                ok = true;
                for (auto& q : KICKS)
                    ok &= !(z > q.z - q.L - 9 && z < q.z + 26 && std::fabs(x - xc(q.z) - q.dx) < q.hw + POLE_HALF + .6f);
                for (auto& q : DROPS)
                    ok &= !(z > q.z - 12 && z < q.z + 30);
                for (auto& q : rails)
                    ok &= !(z > q.a.z - 12 && z < q.b.z + 8 && mn(std::fabs(x - q.a.x), std::fabs(x - q.b.x)) < POLE_HALF + 1);
            }
            if (!ok) {
                z += 6;
                continue;
            }
            poles.push_back({x, H(x, z), z});
            sd = x > xc(z) ? -1 : 1;
            z += 31 + 4.5f * u01(hashu((uint)poles.size() * 97u + 5u)); // a quarter fewer than there were, in the same rhythm
        }
        if (poles.size() < 8)
            poles.clear();
    }

    // ------------------------------------------------ planting beside the run
    void addTree(std::vector<V3>& placed, Rng& R, float x, float z, int var, float s) {
        float cr = TREE_R[var] * s;
        for (size_t k = placed.size(), c = 0; k-- > 0 && c < 260; c++)
            if (std::hypot(placed[k].x - x, placed[k].z - z) < (cr + placed[k].y) * .60f)
                return;
        placed.push_back(v3(x, cr, z));
        nearT.push_back(
            {x, H(x, z) - .20f, z, R.r(0, 6.283f), s, R.r(-.035f, .035f), R.r(-.035f, .035f), TREE_H[var] * s, var});
    }
    // the drawn tree nearest to a surveyed height, and the scale that makes it right
    static float fitTree(const Course::Plant& t, int& var) {
        uint h = hash2((int)(t.x * 8), (int)(t.z * 8), 77u);
        float k = u01(h);
        var = t.h < 5.5f ? (k < .35f ? 4 : (int)(k * 3.99f)) : k < .05f ? 5 : (int)(u01(hashu(h)) * 3.99f);
        return mx(.22f, mn(1.75f, t.h / TREE_H[var]));
    }
    void plantNear() {
        Rng R{4242};
        std::vector<V3> placed;
        if (CO.real()) // where the survey found them, as tall as it found them
            for (auto& t : CO.trees) {
                if (CO.open) {
                    float half;
                    const float d = std::fabs(across(t.x, t.z, half));
                    if (std::fabs(t.x) > CO.side + 40 || t.z < -60 || t.z > zRun() || d < half + 1 || nearCave(t.x, t.z, 3))
                        continue;
                    int var;
                    const float s = fitTree(t, var);
                    addTree(placed, R, t.x, t.z, var, s);
                    continue;
                }
                const float off = std::fabs(t.x - xc(t.z));
                if (off > 97 || t.z < -60 || t.z > zRun())
                    continue;
                // felled where the run was opened out, but for one here and there to ride round
                if (off > cutWidth(t.z) - 1 && off < hw(t.z) + 1.3f && (std::fabs(t.x - lineX(t.z)) < 6.5f || hash2((int)(t.x * 4), (int)(t.z * 4), 91u) % 22u))
                    continue;
                int var;
                float s = fitTree(t, var);
                addTree(placed, R, t.x, t.z, var, s);
            }
        if (CO.real() && !was.empty() && !CO.trees.empty()) { // and the wood closes in where it was narrowed
            std::vector<uint16_t> wood((size_t)(Z_FINISH / 12 + 2) * 2, 0); // how much of it there is each side, by the dozen metres
            for (auto& t : CO.trees)
                if (const float d = t.x - xc(t.z); t.z > 0 && t.z < Z_FINISH && std::fabs(d) < cutWidth(t.z) + 14)
                    wood[(size_t)(t.z / 12) * 2 + (d > 0)]++;
            Rng Q{90210};
            for (float z = 60; z < Z_FINISH - 90; z += 1.7f)
                for (int sd = 0; sd < 2; sd++) {
                    const float in = hw(z) + 1.6f, room = cutWidth(z) + 1.5f - in, k = Q(), u = Q(), v = Q();
                    if (room < 1 || k > .10f * room || wood[(size_t)(z / 12) * 2 + (size_t)sd] < 3)
                        continue;
                    const float x = xc(z) + (sd ? 1.f : -1.f) * (in + room * u);
                    addTree(placed, R, x, z, v < .3f ? 0 : v < .6f ? 1 : v < .8f ? 3 : 4, .62f + .4f * Q());
                }
        }
        // timber islands inside the corridor, nudged clear of the gate line
        static const float ISL[][4] = {{274, -6.2f, 0, .82f},  {283, 7.2f, 1, .8f},    {419, 6.6f, 3, .75f},
                                       {429, -7.6f, 0, .8f},   {463, -4.6f, 4, .9f},   {613, 5.4f, 1, .8f},
                                       {620, 9.4f, 0, .95f},   {617, -8.6f, 2, .8f},   {664, -6.4f, 4, 1.0f},
                                       {667, -8.4f, 0, .8f},   {826, 5.6f, 3, .8f},    {830, -8.4f, 1, .85f},
                                       {866, -5.0f, 4, .85f},  {1012, 3.8f, 0, .85f},  {1017, -9.8f, 2, .8f},
                                       {1022, 6.6f, 5, .8f},   {1160, 5.0f, 1, .8f},   {1164, -7.2f, 0, .85f},
                                       {1208, -5.6f, 4, 1.0f}, {1384, -8.6f, 3, .85f}, {1386, 8.8f, 0, .9f},
                                       // the longer Halden's
                                       {1500, 8.4f, 4, .9f},   {1650, -9.0f, 0, .8f},  {1960, 6.6f, 4, 1.0f},  {2040, -6.0f, 1, .8f},
                                       {2180, 5.4f, 0, .85f},  {2190, -6.8f, 3, .8f},  {2340, -5.2f, 1, .85f}, {2405, 6.0f, 0, .9f},
                                       {2545, -5.8f, 3, .8f},  {2550, 6.2f, 4, 1.0f},  {2690, -6.6f, 2, .8f},  {2770, 6.0f, 0, .85f}};
        for (auto& q : ISL) {
            if (CO.real() || q[0] > Z_FINISH)
                break;
            float x = xc(q[0]) + q[1], l = lineX(q[0]), d = x - l;
            if (std::fabs(d) < 4.2f)
                x = l + (d < 0 ? -4.2f : 4.2f);
            addTree(placed, R, x, q[0], (int)q[2], q[3]);
        }
        for (float z = -34; z < Z_FINISH + 156 && !CO.real(); z += 4.1f)
            for (float dx = -98; dx < 98; dx += 4.1f) {
                float zz = z + R.r(-1.8f, 1.8f), x = xc(zz) + dx + R.r(-1.8f, 1.8f), a = std::fabs(x - xc(zz)),
                      h = hw(zz), k = R();
                int var = R() < .06f ? 5 : R() < .15f ? 4 : (int)(R() * 3.99f);
                float s = R.r(.45f, 1.12f);
                if (R() < .2f)
                    s *= .58f;
                float den = a < h + 1.6f ? 0 : a < h + 9 ? .30f : .46f;
                den *= ss(-.45f, .30f, gn(x * .032f, zz * .032f, 320u) + .10f);
                if (dx < 0)
                    den *= a > h + 20 ? .42f : .62f; // the valley side stays open
                if (zz < 24)
                    den *= x < 5 ? 0.f : .8f; // nothing between the start and the view
                if (zz > Z_FINISH - 188)
                    den *= dx < 0 ? .35f : .7f;
                if (CO.haldenLong()) { // the gully and the rib stand open; below them the timber closes in
                    den *= 1 - .85f * ss(1430, 1520, zz) * (1 - ss(1990, 2110, zz));
                    den *= 1 + .7f * ss(2070, 2200, zz) * (1 - ss(Z_FINISH - 220, Z_FINISH - 150, zz));
                }
                if (k < den)
                    addTree(placed, R, x, zz, var, s);
            }
        auto rock = [&](float x, float z, float s, int v, float sink) {
            rocks.push_back({x, H(x, z) - sink * s, z, R.r(0, 6.28f), s, R.r(-.2f, .2f), R.r(-.2f, .2f), s, v});
        };
        for (auto& d : DROPS)
            for (int k = 0; k < 7; k++) { // outcrops shouldering each drop
                float side = k & 1 ? 1 : -1, dx = side * (hw(d.z) + R.r(1.8f, 8.5f)), z = d.z + R.r(-1, 5);
                rock(xc(z) + dx, z, R.r(1.2f, 2.6f), k % 3, .45f);
            }
        static const float RK[][3] = {{238, 7.6f, 1.1f},  {436, 1.2f, .9f},   {655, 7.6f, 1.2f},
                                      {838, -5.6f, 1.0f}, {1000, 7.4f, 1.2f}, {1176, -4.4f, 1.0f}, {1470, -6.0f, 1.0f},
                                      {1760, 7.8f, 1.2f},  {1940, -5.0f, 1.1f}, {2030, 8.0f, 1.3f},  {2395, -7.0f, 1.0f}};
        for (auto& q : RK) {
            if (CO.real() || q[0] > Z_FINISH)
                break;
            float x = xc(q[0]) + q[1], l = lineX(q[0]), d = x - l;
            if (std::fabs(d) < 4.0f)
                x = l + (d < 0 ? -4.0f : 4.0f);
            rock(x, q[0], q[2], (int)q[0] % 3, .35f);
        }
        if (CO.open)
            for (auto& t : CO.stones) {
                float half;
                if (std::fabs(t.x) < CO.side + 40 && t.z > 10 && t.z < zRun() - 15 && std::fabs(across(t.x, t.z, half)) > half + 1 && !nearCave(t.x, t.z, t.h + 1))
                    rock(t.x, t.z, t.h, (int)(R() * 2.99f), R.r(.25f, .5f));
            }
        else if (CO.real())
            for (auto& t : CO.stones)
                if (std::fabs(t.x - xc(t.z)) < 97 && std::fabs(t.x - xc(t.z)) > hw(t.z) + 1 && t.z > 10 && t.z < zRun() - 15)
                    rock(t.x, t.z, t.h, (int)(R() * 2.99f), R.r(.25f, .5f));
        for (int i = 0; i < (CO.open ? 0 : CO.real() ? (int)(Z_END / 38) : (int)(170 * mx(1.f, Z_FINISH / 1424))); i++) {
            float z = R.r(20, CO.longRun() ? Z_END : 1500), dx = (hw(z) + R.r(2.5f, 45)) * (R() < .5f ? -1 : 1), s = R.r(.5f, 2.1f);
            rock(xc(z) + dx, z, s, i % 3, R.r(.25f, .55f));
            for (int k = 0; k < 2; k++)
                rock(xc(z) + dx + R.r(-1.6f, 1.6f) * s, z + R.r(.7f, 1.9f) * s, s * R.r(.25f, .6f), (i + k) % 3, .4f);
        }
        // tall framing timber beyond the recovery boundary: never in the way, but its shade reaches the run
        Rng Q{977};
        for (float z = 70; z < Z_FINISH - 24 && !CO.real(); z += 31) {
            float zz = z + Q.r(-9, 9), k = Q(), sd = Q() < .62f ? -1.f : 1.f,
                  x = xc(zz) + sd * (hw(zz) + Q.r(40.5f, 47)), s = Q.r(1.12f, 1.38f);
            int var = Q() < .6f ? 0 : 2;
            bool clear = k > .30f;
            for (auto& t : nearT)
                if (std::hypot(t.x - x, t.z - zz) < (TREE_R[t.var] * t.s + TREE_R[var] * s) * .60f)
                    clear = false;
            if (clear)
                addTree(placed, Q, x, zz, var, s);
        }
        planLift(*this); // no timber under the chairlift
        clearLift(*this, nearT);
        planBuildings(*this); // the plots, and no timber on them
        clearForBuildings(*this, nearT), clearForBuildings(*this, rocks);
        // nothing to hit in the way round a patch of bumps (Rough.h)
        for (auto* v : {&nearT, &rocks})
            v->erase(std::remove_if(v->begin(), v->end(),
                                    [this](const Tree& t) {
                                        for (auto& q : rough.patches)
                                            if (t.z > q.z0 - 12 && t.z < q.z1 + 8 && std::fabs(t.x - xc(t.z) - q.clean) < 2.2f + .9f * t.s)
                                                return true;
                                        return false;
                                    }),
                     v->end());
        if (!CO.marks.empty())
            for (auto* v : {&nearT, &rocks})
                v->erase(std::remove_if(v->begin(), v->end(), [this](const Tree& t) { return onMark(t.x, t.z, 2 + t.s); }), v->end());
        // colliders
        for (auto& t : nearT)
            obst.push_back({t.x, t.y, t.z, (t.var == 4 ? .55f : .30f) * t.s + .10f, t.H, 0});
        for (auto& t : rocks)
            obst.push_back({t.x, t.y, t.z, .80f * t.s, .85f * t.s, 1});
        for (auto& h : CO.houses) { // solid from the ground to the eaves: a row of rounds along the longer side
            const float yw = h.yaw * PI / 180, a = mx(h.w, h.d), r = mn(h.w, h.d) * .5f, x = xc(h.z) + h.dx;
            const V3 along = h.w > h.d ? rightOf(yw) : headOf(yw);
            const int n = std::max(1, (int)std::ceil((a - 2 * r) / (r * .8f)) + 1);
            for (int i = 0; i < n; i++) {
                const float t = n > 1 ? lrp(-(a * .5f - r), a * .5f - r, (float)i / (n - 1)) : 0;
                const float px = x + along.x * t, pz = h.z + along.z * t;
                obst.push_back({px, H(px, pz), pz, r * 1.04f, h.h, 2});
            }
        }
        obst.insert(obst.end(), markSolid.begin(), markSolid.end());
        buildingColliders(*this);
        const int nb = CO.longRun() ? (int)(zRun() + 185) / 8 : 220;
        bins.assign((size_t)nb, {});
        for (size_t i = 0; i < obst.size(); i++) {
            int b = (int)((obst[i].z + 60) / 8);
            if (b >= 0 && b < nb)
                bins[b].push_back((int)i);
        }
        // drifts banked against trunks, and the shade that gathers under each crown
        auto stamp = [&](float x, float z, float rad, float up, float dark) {
            int i0 = (int)((x - rad * 2 - G.cx0) / G.ccell), i1 = (int)((x + rad * 2 - G.cx0) / G.ccell) + 1,
                j0 = (int)((z - rad * 2 - G.cz0) / G.ccell), j1 = (int)((z + rad * 2 - G.cz0) / G.ccell) + 1;
            for (int j = std::max(0, j0); j <= std::min(G.cnz - 1, j1); j++)
                for (int i = std::max(0, i0); i <= std::min(G.cnx - 1, i1); i++) {
                    float dx = G.cx0 + i * G.ccell - x, dz = G.cz0 + j * G.ccell - z,
                          q = (dx * dx + dz * dz) / (rad * rad), e = std::exp(-q * 1.3f);
                    size_t k = (size_t)j * G.cnx + i;
                    C[k] += up * e;
                    AO[k] *= 1 - dark * e;
                }
        };
        for (auto& t : nearT)
            stamp(t.x, t.z, TREE_R[t.var] * t.s * .95f, .34f * t.s, t.var == 5 ? .15f : .46f);
        for (auto& t : rocks)
            stamp(t.x, t.z, t.s * 1.25f, .14f * t.s, .34f);
        if (CO.open)
            open.survey(*this);
        planScenery(*this);
        if (hideThings)
            hideThings(*this);
    }
    void plantFar() { // forests over the rest of our mountain
        const float cell = 6.9f;
        int n = (int)((G.zFar + 50) / cell);
        std::vector<std::vector<Tree>> rows(2 * n + 1);
        par(2 * n + 1, [&, this](int jj) {
            int j = jj - n;
            for (int i = -n; i <= n; i++) { // lattice turned off the line of sight, so its rows never stack
                uint h = hash2(i, j, 338u);
                float a = (i + .95f * u01(h)) * cell, b0 = (j + .95f * u01(hashu(h))) * cell,
                      x = .829f * a - .559f * b0, z = 900 + .5f * (G.zFar - 2650) + .559f * a + .829f * b0;
                if (z < -20 || z > G.zFar || std::fabs(x) > 1150)
                    continue;
                if (CO.real() && farMix(x, z, G) < .5f) // the survey has the trees here
                    continue;
                float dx = x - xc(z);
                if (z < zRun() && std::fabs(dx) < 97)
                    continue;
                float dz = z > Z_END ? z - Z_END : 0, d = std::hypot(dx, dz), dens = d < 420 ? .58f : .44f;
                if (u01(hashu(h + 3)) >
                    dens * ss(-.75f, .05f, gn(x / 330, z / 330, 89u) + .5f * gn(x / 90, z / 90, 331u)))
                    continue;
                float y = groundW(x, z, 9, T.data(), MAP.data(), G);
                if (CO.real() && y > G.treeline + 40 * gn(x / 90, z / 90, 332u)) // bare above the tree line
                    continue;
                if (std::hypot(groundW(x + 12, z, 9, T.data(), MAP.data(), G) - y,
                               groundW(x, z + 12, 9, T.data(), MAP.data(), G) - y) /
                        12 >
                    1.12f)
                    continue;
                float q = u01(hashu(h + 4)), s = .60f + .75f * u01(hashu(h + 5));
                int var = (int)(q * 3.99f);
                rows[jj].push_back(
                    {x, groundW(x, z, 4, T.data(), MAP.data(), G) - .8f, z, q * 40, s, 0, 0, TREE_H[var] * s, var});
            }
        });
        for (auto& r : rows)
            farT.insert(farT.end(), r.begin(), r.end());
        if (CO.real()) {
            for (auto& t : CO.trees) {
                if (std::fabs(t.x) > 1150 || t.z > G.zFar || farMix(t.x, t.z, G) >= .5f ||
                    (CO.open && std::fabs(t.x) <= CO.side + 40 && t.z >= -60 && t.z <= zRun()) || (!CO.open && std::fabs(t.x - xc(t.z)) <= 97 && t.z >= -60 && t.z <= zRun()))
                    continue;
                int var;
                float s = fitTree(t, var), y = H(t.x, t.z);
                farT.push_back({t.x, y - .35f, t.z, u01(hash2((int)t.x, (int)t.z, 5u)) * 6.283f, s, 0, 0, TREE_H[var] * s, var});
            }
            std::sort(farT.begin(), farT.end(), [](const Tree& a, const Tree& b) { return a.z < b.z; });
            return;
        }
        // the wood behind the wood: tall firs, saplings and buried bushes, all past the line where a rider is brought back, so none needs a collider
        Rng R{8181};
        std::vector<Tree> deep;
        for (float z = -34; z < Z_FINISH + 148; z += 3.5f)
            for (float dx = -96; dx < 96; dx += 3.5f) {
                float zz = z + R.r(-1.6f, 1.6f), x = xc(zz) + dx + R.r(-1.6f, 1.6f), a = std::fabs(x - xc(zz)), k = R(),
                      q = R(), s = R.r(.62f, 1.22f), yaw = R.r(0, 6.283f), sm = R();
                if (a < hw(zz) + 39 || a > 96.5f)
                    continue;
                float den = (dx > 0 ? .60f : .30f) * ss(-.60f, .10f, gn(x * .030f, zz * .030f, 321u));
                if (zz < 24 && x < 5)
                    den = 0;
                if (zz > Z_FINISH - 188 && dx < 0)
                    den *= .5f;
                if (k > den)
                    continue;
                int var = q < .10f ? 4 : q < .13f ? 5 : (int)((q - .13f) / .87f * 3.99f);
                if (sm < .32f)
                    s *= .38f;
                bool clear = true;
                for (auto& t : nearT)
                    if (std::fabs(t.z - zz) < 4 &&
                        std::hypot(t.x - x, t.z - zz) < (TREE_R[t.var] * t.s + TREE_R[var] * s) * .55f) {
                        clear = false;
                        break;
                    }
                if (clear)
                    deep.push_back({x, H(x, zz) - .22f, zz, yaw, s, 0, 0, TREE_H[var] * s, var});
            }
        farT.insert(farT.end(), deep.begin(), deep.end());
        clearLift(*this, farT);
        clearForBuildings(*this, farT);
        std::sort(farT.begin(), farT.end(),
                  [](const Tree& a, const Tree& b) { return a.z < b.z; }); // nearest first when looking down the run
    }

    // ------------------------------------------------ landscape simulation, from the film
    static float segD(float x, float z, float ax, float az, float bx, float bz) {
        float dx = bx - ax, dz = bz - az, u = sat(((x - ax) * dx + (z - az) * dz) / (dx * dx + dz * dz)),
              a = x - ax - u * dx, b = z - az - u * dz;
        return std::sqrt(a * a + b * b);
    }
    static float uplift(float x, float z) {
        static const float R[][6] = {{300, 9200, 2600, 6400, 1900, .85f},     {2600, 6400, 6200, 5600, 2100, 1.0f},
                                     {6200, 5600, 13000, 6200, 2500, .85f},   {2600, 6400, 2300, 4900, 1000, .55f},
                                     {-9200, 2800, -12200, 9000, 2400, .72f}, {-12200, 9000, -13800, 21000, 2600, .78f},
                                     {-3600, 15500, 3000, 13000, 2300, .72f}, {3000, 13000, 13000, 14500, 2600, .80f},
                                     {-5200, 24500, 6500, 25500, 2800, .85f}, {-14500, 30500, 500, 32000, 2800, .95f},
                                     {-2500, 9800, -3400, 13000, 1300, .42f}, {6500, 25500, 16000, 23000, 2800, .8f}};
        float u = .11f;
        for (auto& r : R) {
            float d = segD(x, z, r[0], r[1], r[2], r[3]) / r[4];
            if (d > 3.2f)
                continue;
            float e = r[5] * std::exp(-d * d);
            u = mx(u, e) + .12f * e;
        }
        return mx(.03f, u * (1 + .38f * (gn(x / 2900, z / 2900, 301u) + .5f * gn(x / 1300, z / 1300, 302u))));
    }
    static float valleyD(float x, float z) {
        static const float V[][2] = {{17500, 1500}, {6000, 1950},   {0, 2300},     {-3300, 4300},
                                     {-6200, 9500}, {-8000, 17000}, {-9500, 34500}};
        float d = 1e9f;
        for (int i = 0; i < 6; i++)
            d = mn(d, segD(x, z, V[i][0], V[i][1], V[i + 1][0], V[i + 1][1]));
        return d + 170 * gn(x / 900, z / 900, 303u);
    }
    // implicit stream-power incision with a talus limit: dendritic valleys, true ridgelines
    void erode(std::vector<float>& h, int n, float dx, int iters) const {
        const float K = .42f, up = 42;
        int N = n * n;
        std::vector<float> U(N), A(N);
        std::vector<int> rec(N), nd(N + 1), don(N), q(N), at(N + 1);
        std::vector<uint8_t> fix(N);
        par(n, [&, this](int j) {
            for (int i = 0; i < n; i++) {
                float x = G.fx0 + i * dx, z = G.fz0 + j * dx;
                int k = j * n + i;
                U[k] = uplift(x, z) * up;
                fix[k] = i < 2 || j < 2 || i > n - 3 || j > n - 3 || valleyD(x, z) < 190;
                if (fix[k])
                    h[k] = 0;
            }
        });
        const int ox[8] = {1, -1, 0, 0, 1, 1, -1, -1}, oz[8] = {0, 0, 1, -1, 1, -1, 1, -1};
        for (int it = 0; it < iters; it++) {
            par(n, [&](int j) {
                for (int i = 0; i < n; i++) {
                    int k = j * n + i;
                    rec[k] = k;
                    if (fix[k])
                        continue;
                    float b = 0;
                    for (int c = 0; c < 8; c++) {
                        int m = k + oz[c] * n + ox[c];
                        float s = (h[k] - h[m]) * (c < 4 ? 1.f : .70710678f);
                        if (s > b) {
                            b = s;
                            rec[k] = m;
                        }
                    }
                }
            });
            std::fill(nd.begin(), nd.end(), 0);
            std::fill(A.begin(), A.end(), dx * dx);
            for (int k = 0; k < N; k++)
                if (rec[k] != k)
                    nd[rec[k] + 1]++;
            for (int k = 0; k < N; k++)
                nd[k + 1] += nd[k];
            std::copy(nd.begin(), nd.end(), at.begin());
            for (int k = 0; k < N; k++)
                if (rec[k] != k)
                    don[at[rec[k]]++] = k;
            int e = 0;
            for (int k = 0; k < N; k++)
                if (rec[k] == k)
                    q[e++] = k;
            for (int i = 0; i < e; i++)
                for (int d = nd[q[i]]; d < nd[q[i] + 1]; d++)
                    q[e++] = don[d];
            for (int i = e - 1; i >= 0; i--)
                if (rec[q[i]] != q[i])
                    A[rec[q[i]]] += A[q[i]];
            for (int i = 0; i < e; i++) {
                int k = q[i], r = rec[k];
                if (fix[k])
                    continue;
                if (r == k) {
                    h[k] += U[k];
                    continue;
                }
                int d = std::abs(k - r);
                float dist = (d == 1 || d == n) ? dx : dx * 1.41421356f, F = K * std::sqrt(A[k]) / dist;
                h[k] = mn((h[k] + U[k] + F * h[r]) / (1 + F), h[r] + .94f * dist);
            }
        }
    }
    void buildRange() {
        if (CO.real()) { // surveyed too
            MAP = CO.range;
            MAP.insert(MAP.end(), CO.cliff.begin(), CO.cliff.end());
            return;
        }
        const float W = 36000;
        int n = 512;
        std::vector<float> h((size_t)n * n);
        par(n, [&, this](int j) {
            for (int i = 0; i < n; i++) {
                float x = G.fx0 + i * W / n, z = G.fz0 + j * W / n;
                h[j * n + i] =
                    mx(0, 160 * uplift(x, z) + 45 * gn(x / 700, z / 700, 310u) + 20 * gn(x / 240, z / 240, 311u) + 30);
            }
        });
        erode(h, n, W / n, 60);
        for (int lv = 0; lv < 2; lv++) {
            int m = n * 2;
            std::vector<float> g((size_t)m * m);
            par(m, [&](int j) {
                for (int i = 0; i < m; i++) {
                    float u = mn(i * .5f, n - 1.001f), v = mn(j * .5f, n - 1.001f);
                    int a = (int)u, b = (int)v;
                    float fu = u - a, fv = v - b;
                    float y = lrp(lrp(h[b * n + a], h[b * n + a + 1], fu),
                                  lrp(h[(b + 1) * n + a], h[(b + 1) * n + a + 1], fu), fv);
                    g[(size_t)j * m + i] = y + (lv ? 5.f : 12.f) * gn(i * .37f, j * .37f, 312u + lv) * sat(y / 120);
                }
            });
            h.swap(g);
            n = m;
            erode(h, n, W / n, lv ? 3 : 11);
        }
        const float fc = G.fcell;
        auto top = [&]() {
            float t = 1;
            for (int j = 0; j < n; j++)
                for (int i = 0; i < n; i++) {
                    float a = G.fx0 + i * fc - 2700, b = G.fz0 + j * fc - 6300;
                    if (a * a + b * b < 2600.f * 2600.f)
                        t = mx(t, h[j * n + i]);
                }
            return t;
        };
        float sc = 1350 / top();
        par(n, [&, this](int j) {
            for (int i = 0; i < n; i++) {
                float x = G.fx0 + i * fc, z = G.fz0 + j * fc, e = mx(0, mn(1.2f, (uplift(x, z) - .10f) / .9f)),
                      &v = h[j * n + i];
                v = v * sc + 1150 * std::pow(e, 1.2f) * ss(120, 1500, valleyD(x, z));
            }
        });
        // eroded ribs ride on broad shoulders, so high ground opens into snowfields instead of spikes
        std::vector<float> b(h.size()), sm(h.size()), rib(h.size());
        const float sg = 3.2f;
        const int Rk = 9;
        float w[Rk + 1], s = 0;
        for (int i = 0; i <= Rk; i++) {
            w[i] = std::exp(-.5f * i * i / (sg * sg));
            s += i ? 2 * w[i] : w[i];
        }
        for (float& q : w)
            q /= s;
        const float* wp = w;
        par(n, [&, wp](int j) {
            for (int i = 0; i < n; i++) {
                float q = 0;
                for (int d = -Rk; d <= Rk; d++)
                    q += wp[std::abs(d)] * h[j * n + std::max(0, std::min(n - 1, i + d))];
                b[j * n + i] = q;
            }
        });
        par(n, [&, wp](int j) {
            float* o = &sm[(size_t)j * n];
            std::fill(o, o + n, 0.f);
            for (int d = -Rk; d <= Rk; d++) {
                const float* src = &b[(size_t)std::max(0, std::min(n - 1, j + d)) * n];
                float q = wp[std::abs(d)];
                for (int i = 0; i < n; i++)
                    o[i] += q * src[i];
            }
        });
        par(n, [&](int j) {
            for (int i = 0; i < n; i++) {
                int k = j * n + i;
                rib[k] = h[k] - sm[k];
                h[k] = sm[k] + lrp(.17f, .58f, ss(-.32f, .38f, gn(i * .019f, j * .019f, 316u))) * rib[k];
            }
        });
        float s2 = 2450 / top();
        for (float& v : h)
            v *= s2;
        // cliff exposure: steep ground and convex ribs shed snow, gullies and benches keep it
        std::vector<float> m(h.size(), 0.f), pick;
        par(n - 4, [&](int jj) {
            int j = jj + 2;
            for (int i = 2; i < n - 2; i++) {
                int k = j * n + i;
                float gx = (h[k + 2] - h[k - 2]) / (4 * fc), gz = (h[k + 2 * n] - h[k - 2 * n]) / (4 * fc);
                m[k] = std::sqrt(gx * gx + gz * gz) + .009f * rib[k] + .20f * gn(i * .11f, j * .11f, 314u) +
                       .13f * gn(i * .31f, j * .31f, 315u) + .28f * gn(i * .021f, j * .021f, 317u);
            }
        });
        for (size_t k = 0; k < h.size(); k += 37)
            if (h[k] > 950)
                pick.push_back(m[k]);
        float th = 1.0f;
        if (pick.size() > 100) {
            size_t q = (size_t)(pick.size() * .64);
            std::nth_element(pick.begin(), pick.begin() + q, pick.end());
            th = pick[q];
        }
        size_t N2 = h.size();
        MAP.resize(2 * N2);
        par(n, [&, this](int j) {
            for (int i = 0; i < n; i++) {
                size_t k = (size_t)j * n + i;
                MAP[k] = h[k] - 1000 - CO.sink;
                MAP[N2 + k] = ss(th - .17f, th + .17f, m[k]);
            }
        });
    }
};

// ================================================================ meshes
static uint32_t oct(V3 n) {
    float s = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
    if (s < 1e-9f)
        return 0x7fff0000u;
    n = n * (1 / s);
    float x = n.x, y = n.y;
    if (n.z < 0) {
        x = (1 - std::fabs(n.y)) * (n.x >= 0 ? 1.f : -1.f);
        y = (1 - std::fabs(n.x)) * (n.y >= 0 ? 1.f : -1.f);
    }
    int a = (int)std::lround(x * 32767), b = (int)std::lround(y * 32767);
    return ((uint32_t)a & 0xffffu) | ((uint32_t)(b & 0xffff) << 16);
}
static uint32_t vtx(Mesh& m, V3 p, V3 n, int mat, float var, float ao, float u = 0, float v = 0, float flex = 0) {
    MV q;
    q.p[0] = p.x;
    q.p[1] = p.y;
    q.p[2] = p.z;
    q.n = oct(n);
    q.u = (uint16_t)(sat(u) * 65535);
    q.v = (uint16_t)(sat(v) * 65535);
    q.m[0] = (uint8_t)mat;
    q.m[1] = (uint8_t)(sat(var) * 255);
    q.m[2] = (uint8_t)(sat(ao) * 255);
    q.m[3] = (uint8_t)(sat(flex) * 255);
    m.v.push_back(q);
    return (uint32_t)m.v.size() - 1;
}
static void tri3(Mesh& m, uint32_t a, uint32_t b, uint32_t c) {
    m.i.push_back(a);
    m.i.push_back(b);
    m.i.push_back(c);
}
static void quad4(Mesh& m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    tri3(m, a, b, d);
    tri3(m, a, d, c);
} // a b over c d
static void sheet(Mesh& m, const std::vector<V3>& p, const std::vector<V3>& spine, int nu, int nv, int mat, float var,
                  float ao0, float ao1) { // closed tube of rings
    uint32_t base = (uint32_t)m.v.size();
    for (int i = 0; i < nu; i++)
        for (int j = 0; j < nv; j++) {
            V3 q = cross(p[std::min(nu - 1, i + 1) * nv + j] - p[std::max(0, i - 1) * nv + j],
                         p[i * nv + (j + 1) % nv] - p[i * nv + (j + nv - 1) % nv]),
               o = p[i * nv + j] - spine[i];
            if (len(q) < 1e-10f)
                q = o;
            q = norm(q);
            if (dot(q, o) < 0)
                q = q * -1.f;
            vtx(m, p[i * nv + j], q, mat, var, lrp(ao0, ao1, (float)i / (nu - 1)));
        }
    for (int i = 0; i + 1 < nu; i++)
        for (int j = 0; j < nv; j++)
            quad4(m, base + i * nv + j, base + (i + 1) * nv + j, base + i * nv + (j + 1) % nv,
                  base + (i + 1) * nv + (j + 1) % nv);
}
static void tube(Mesh& m, const std::vector<V3>& c, const std::vector<float>& r, int nv, int mat, float var,
                 float rough, uint seed, float ao = 1) {
    int nu = (int)c.size();
    std::vector<V3> p(nu * nv);
    for (int i = 0; i < nu; i++) {
        V3 t = norm(c[std::min(nu - 1, i + 1)] - c[std::max(0, i - 1)]),
           s = norm(cross(std::fabs(t.y) > .9f ? v3(1, 0, 0) : UP, t)), u = cross(t, s);
        for (int j = 0; j < nv; j++) {
            float a = 2 * PI * j / nv;
            V3 d = s * std::cos(a) + u * std::sin(a);
            p[i * nv + j] = c[i] + d * (r[i] * (1 + rough * vnc((c[i] + d * .4f) * 4.f, seed)));
        }
    }
    sheet(m, p, c, nu, nv, mat, var, ao, ao);
}
enum { FIR, GHOST, SNAG };
// textured, drooping fans under heavy sculpted snow, round a dark ragged heart. Anything further off is a portrait of lod 0
static Mesh makeTree(int lod, int kind, uint seed, float H, float Rm) {
    Mesh m;
    Rng R{seed * 7919u + 13u};
    float bx = R.r(-.35f, .35f), bz = R.r(-.35f, .35f), ph = R.r(0, 6);
    auto axis = [&](float y) {
        float u = y / H, c = kind == SNAG ? .17f * mn(1, y * .4f) : 0;
        return v3(bx * u * u + .07f * std::sin(y * .9f + ph) + c * std::sin(y * .62f + 2 * ph), y,
                  bz * u * u + .07f * std::cos(y * .7f + ph) + c * std::cos(y * .47f + ph));
    };
    {
        int n = lod == 0 ? 16 : 8;
        std::vector<V3> c;
        std::vector<float> r;
        float tr = kind == SNAG ? .21f : .19f;
        for (int i = 0; i <= n; i++) {
            float u = (float)i / n, y = -1.2f + (H + 1.2f) * u;
            c.push_back(axis(mx(y, 0)) + v3(0, mn(y, 0), 0));
            r.push_back(tr * std::pow(1.02f - u, .8f) + .10f * std::exp(-mx(y, 0) * 2.5f) + .006f);
        }
        tube(m, c, r, lod == 0 ? 10 : 6, kind == SNAG ? M_DEAD : M_BARK, .5f, .16f, seed, kind == SNAG ? .95f : .55f);
    }
    if (kind != SNAG) { // the unlit inside of the crown, so no daylight shows through it
        const int nu = 14, nv = lod == 0 ? 12 : 8;
        std::vector<V3> p(nu * nv), sp(nu);
        for (int i = 0; i < nu; i++) {
            float u = (float)i / (nu - 1), y = H * (.05f + .90f * u),
                  rr = Rm * std::pow(1 - u, .82f) * .40f * (i & 1 ? 1.12f : .74f) + .03f;
            sp[i] = axis(y);
            for (int j = 0; j < nv; j++) {
                float a = 2 * PI * (j + .5f * (i & 1)) / nv;
                V3 d = v3(std::cos(a), 0, std::sin(a));
                p[i * nv + j] = sp[i] + d * (rr * (1 + .45f * vnc((sp[i] + d) * 2.7f, seed + 21))) - UP * (.25f * rr);
            }
        }
        sheet(m, p, sp, nu, nv, M_NEEDLE, .12f, .16f, .42f);
    }
    static const int NB[3][2] = {{152, 86}, {74, 48}, {50, 30}};
    int nb = NB[kind][lod];
    const float burden =
        .78f + .55f * u01(hashu(seed * 31u + 5u)); // some firs carry far more snow than their neighbours
    for (int b = 0; b < nb; b++) {
        float u = (b + R()) / nb, y = H * (.035f + .955f * u),
              prof = std::pow(mx(0, 1 - u), .72f) * (1 - .20f * std::exp(-u * 14));
        float L = Rm * prof * R.r(.66f, 1.18f) + .24f, az = b * 2.39996f + R.r(-.45f, .45f);
        if (kind == SNAG)
            L = Rm * R.r(.12f, .62f) * (1.1f - u);
        V3 out = v3(std::cos(az), 0, std::sin(az)), side = v3(-out.z, 0, out.x), b0 = axis(y);
        float drop = (kind == GHOST ? .95f : .56f + .32f * (1 - u)) * R.r(.65f, 1.3f),
              lift = R.r(.02f, .28f) * (u > .75f ? 2.2f : 1.f), hook = R.r(-.12f, .12f), crook = R.r(-.10f, .10f);
        auto P = [&](float q) {
            return b0 + out * (L * q * (1 - .12f * drop * q)) + side * (L * (hook * q * q + crook * std::sin(q * 5))) +
                   UP * (L * (lift * q - drop * q * q + .22f * drop * q * q * q));
        };
        auto Wd = [&](float q) {
            return L * .40f * std::pow(mx(0, std::sin(PI * mn(1, q * .86f + .10f))), .75f) + .02f;
        };
        float bvar = R.r(.1f, .8f);
        if (kind == SNAG) {
            std::vector<V3> c;
            std::vector<float> r;
            int n = lod == 0 ? 6 : lod == 1 ? 3 : 2;
            for (int i = 0; i <= n; i++) {
                float q = (float)i / n;
                c.push_back(P(q));
                r.push_back(lrp(.028f, .006f, q));
            }
            tube(m, c, r, lod == 0 ? 5 : 3, M_DEAD, .5f, .1f, seed + b);
        } else {
            int ns = lod == 0 ? 5 : 3;
            float W = L * .54f + .09f, roll = R.r(-.22f, .22f), ends = R.r(.42f, .72f);
            uint32_t a = (uint32_t)m.v.size();
            float ao0 = .26f + .25f * u;
            for (int i = 0; i <= ns; i++) { // the fan itself, folded along its stem
                float q = .03f + 1.02f * i / ns;
                V3 c = P(q);
                float ao = lrp(ao0, 1, std::pow(sat(q), .8f));
                vtx(m, c - side * (W * .93f) - UP * (W * (.34f + roll)), norm(UP * .7f - side * .55f + out * .3f),
                    M_FAN, bvar, ao, 0, q, q);
                vtx(m, c + UP * .015f, norm(UP * .85f + out * .4f), M_FAN, bvar, ao * .85f, .5f, q, q);
                vtx(m, c + side * (W * .93f) - UP * (W * (.34f - roll)), norm(UP * .7f + side * .55f + out * .3f),
                    M_FAN, bvar, ao, 1, q, q);
            }
            for (int i = 0; i < ns; i++)
                for (int j = 0; j < 2; j++)
                    quad4(m, a + i * 3 + j, a + i * 3 + j + 1, a + i * 3 + 3 + j, a + i * 3 + 4 + j);
            for (int sd = -1; sd <= 1; sd += 2) { // twigs hanging beneath it
                if (lod == 1 && sd > 0)
                    break;
                float f = lod == 1 ? 0.f : (float)sd;
                a = (uint32_t)m.v.size();
                for (int i = 0; i <= ns; i++) {
                    float q = .06f + .95f * i / ns;
                    V3 c = P(q), n = norm(side * (f * .8f) + out * .55f + UP * .2f);
                    float ao = lrp(ao0, .85f, q);
                    vtx(m, c + side * (f * W * .20f) - UP * (.05f * W), n, M_FAN, bvar * .8f, ao, .5f, q, q);
                    vtx(m, c + side * (f * W * .52f) - UP * (W * ends * (1.15f - .5f * q)), n, M_FAN, bvar * .8f,
                        ao * .8f, sd > 0 ? 1.f : 0.f, q, q);
                }
                for (int i = 0; i < ns; i++)
                    quad4(m, a + i * 2, a + i * 2 + 1, a + i * 2 + 2, a + i * 2 + 3);
            }
            if (lod == 0) {
                std::vector<V3> c;
                std::vector<float> r;
                for (int i = 0; i <= 3; i++) {
                    float q = i / 3.f;
                    c.push_back(P(q));
                    r.push_back(lrp(.018f + .008f * L, .003f, q));
                }
                tube(m, c, r, 3, M_BARK, .5f, 0, seed + b, .5f);
            }
        }
        // settled snow draped along the fan, broken by dark gaps
        if (R() < (kind == GHOST ? .99f : kind == SNAG ? .35f : .90f)) {
            float at = R.r(.05f, .26f), load = kind == GHOST ? 1.6f : kind == SNAG ? .22f : burden;
            int parts = 0;
            while (at < .86f && parts++ < 3) {
                float end = mn(1.0f, at + R.r(.24f, .66f)), th = load * R.r(.08f, .23f) * mn(1, .35f + L * .50f),
                      wf = kind == SNAG    ? .12f
                           : kind == GHOST ? R.r(.75f, 1.05f)
                                           : R.r(.50f, .98f);
                int nu = lod == 0 ? 8 : 5, nv = lod == 0 ? 8 : 6;
                std::vector<V3> p(nu * nv), sp(nu);
                float sd = R.r(-.22f, .22f);
                for (int i = 0; i < nu; i++) {
                    float q = (float)i / (nu - 1), w = lrp(at, end, q),
                          pr = std::pow(mx(0, std::sin(PI * lrp(.02f, .98f, q))), .50f);
                    V3 o = P(w), t = norm(P(w + .03f) - P(w - .03f)), s = norm(cross(UP, t)), n = cross(t, s);
                    float hw = Wd(w) * wf * pr + .006f;
                    o = o + s * (sd * hw);
                    sp[i] = o + n * (th * pr * .3f);
                    for (int j = 0; j < nv; j++) {
                        float a = 2 * PI * j / nv, ca = std::cos(a), sa = std::sin(a),
                              k = 1 + .34f * vnc((o + s * (ca * hw)) * 5.5f, seed + 3) +
                                  .24f * vnc((o + s * (ca * hw) + n * (sa * .1f)) * 14.f, seed + 4);
                        p[i * nv + j] = o + s * (ca * hw * k) +
                                        n * (sa > 0 ? sa * th * pr * k + .014f : sa * th * pr * .20f) -
                                        UP * (.36f * hw * ca * ca);
                    }
                }
                sheet(m, p, sp, nu, nv, M_SNOW, 0, lrp(.5f, 1, at), 1);
                at = end + R.r(.04f, .20f);
            }
        }
    }
    if (kind != SNAG) {
        std::vector<V3> c;
        std::vector<float> r;
        for (int i = 0; i <= 5; i++) {
            float q = i / 5.f;
            c.push_back(axis(H - .5f + .62f * q));
            r.push_back(.105f * std::sqrt(mx(0, std::sin(PI * lrp(.06f, .99f, q)))) * (kind == GHOST ? 1.9f : 1.f));
        }
        tube(m, c, r, 7, M_SNOW, 0, .4f, seed + 9);
    }
    return m;
}
static Mesh makeRock(uint seed, int nu, int nv) {
    Mesh m;
    Rng R{seed};
    V3 pn[17];
    float pd[17];
    for (int i = 0; i < 17; i++) {
        pn[i] = norm(v3(R.r(-1, 1), R.r(-.8f, 1), R.r(-1, 1)));
        pd[i] = R.r(.62f, 1.0f);
    }
    std::vector<V3> p(nu * nv), sp(nu, v3(0, 0, 0));
    for (int i = 0; i < nu; i++)
        for (int j = 0; j < nv; j++) {
            float a = PI * lrp(.002f, .998f, (float)i / (nu - 1)), b = 2 * PI * j / nv;
            V3 d = v3(std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b));
            float r = 1.25f;
            for (int k = 0; k < 17; k++) {
                float c = dot(d, pn[k]);
                if (c > .05f)
                    r = mn(r, pd[k] / c);
            }
            r *= 1 + .07f * vnc(d * 3.1f, seed) - .05f * std::fabs(vnc(d * 7.f, seed + 1)) +
                 .025f * vnc(v3(d.x * 9, d.y * 26, d.z * 9), seed + 2);
            p[i * nv + j] = v3(d.x * r, d.y * r * .92f, d.z * r);
        }
    sheet(m, p, sp, nu, nv, M_ROCK, 0, 1, .5f);
    for (int i = 0; i < nu; i++)
        for (int j = 0; j < nv; j++) { // deep settled snow over the crown
            V3 q = p[i * nv + j];
            float r = len(q);
            V3 d = q * (1 / r);
            float c = ss(.34f, .74f, d.y + .20f * vnc(d * 2.6f, seed + 7) + .09f * vnc(d * 7.f, seed + 8)),
                  th = -.07f + .33f * std::sqrt(c) * (1 + .22f * vnc(d * 4.f, seed + 9));
            p[i * nv + j] = d * lrp(r, .5f * (r + .84f), .55f * c) + v3(0, th * .72f, 0) + d * (th * .45f);
        }
    sheet(m, p, sp, nu, nv, M_SNOW, 0, 1, 1);
    return m;
}

#include "Scenery.h"
#include "Life.h"

// gates, lip markers and the finish, in world space
enum PropPart { PROP_FIXED, PROP_GATES, PROP_POLES, PROP_ALL }; // the course gates and the slalom are drawn or left out by the mode
static Mesh makeProps(const World& W, PropPart part = PROP_ALL) {
    Mesh m;
    auto pole = [&](V3 b, float h, float r, float var) {
        tube(m, {b - UP * .5f, b + UP * (h * .5f), b + UP * h}, {r, r, r * .8f}, 7, M_POLE, var, 0, 1);
    };
    auto cloth = [&](V3 a, V3 b, float y0, float y1, int nx, int ny, int mat, float var, float flex) {
        uint32_t s = (uint32_t)m.v.size();
        V3 n = norm(cross(UP, b - a));
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                float u = (float)i / nx, v = (float)j / ny;
                vtx(m, mixv(a, b, u) + UP * lrp(y1, y0, v), n, mat, var, 1, u, v, flex * std::sin(PI * u));
            }
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                uint32_t a0 = s + j * (nx + 1) + i;
                quad4(m, a0, a0 + 1, a0 + nx + 1, a0 + nx + 2);
            }
    };
    auto gateFlags = [&](const Gate& gate, int g) {
        for (int sd = -1; sd <= 1; sd += 2) {
            const float yw = W.gateYaw(gate.z), c = std::cos(yw), s = std::sin(yw), r0 = sd * W.gateHalf(), r1 = r0 + sd * 1.0f;
            const float x0 = gate.x + r0 * c, x1 = gate.x + r1 * c, z0 = gate.z - r0 * s, z1 = gate.z - r1 * s;
            V3 a = v3(x0, W.H(x0, z0), z0), b = v3(x1, W.H(x1, z1), z1);
            a.y = b.y = mx(a.y, b.y);
            pole(a, 2.15f, .020f, .2f);
            pole(b, 2.15f, .020f, .2f);
            cloth(a, b, .95f, 1.95f, 6, 4, M_FLAG, (g + .5f) / 255.f, .5f);
        }
    };
    if (part == PROP_POLES) {
        for (size_t g = 0; g < W.poles.size(); g++) { // two short panels, blue and orange by turns; the inner pole of each is the one to round
            const Gate& q = W.poles[g];
            const float turn = q.x > W.xc(q.z) ? -1.f : 1.f;
            for (int sd = -1; sd <= 1; sd += 2) {
                const float x0 = q.x + sd * POLE_HALF, x1 = x0 + sd * .72f;
                V3 a = v3(x0, W.H(x0, q.z), q.z), b = v3(x1, W.H(x1, q.z), q.z);
                a.y = b.y = mx(a.y, b.y);
                pole(a, 1.75f, .019f, .2f);
                pole(b, sd == turn ? 1.75f : 1.15f, .019f, .2f);
                cloth(a, b, .55f, sd == turn ? 1.62f : 1.05f, 4, 4, M_FLAG, ((g & 1 ? 128 : 0) + (float)std::min<size_t>(g, 120) + .5f) / 255.f, .35f);
            }
        }
        return m;
    }
    if (part != PROP_FIXED) {
        for (int g = 0; g < NGATE; g++)
            gateFlags(W.gates[g], g);
        if (FORK_GATE >= 0)
            gateFlags(W.alternate, FORK_GATE + 128);       // high bit selects the freestyle flags
        if (part == PROP_GATES)
            return m;
    }
    auto block = [&](V3 c, V3 s, float yaw, uint sd) { // a shovel-cut block of snow, corners worn round
        const int nu = 8, nv = 12;
        std::vector<V3> p(nu * nv), sp(nu, c);
        V3 r = rightOf(yaw), f = headOf(yaw);
        for (int i = 0; i < nu; i++)
            for (int j = 0; j < nv; j++) {
                float a = PI * lrp(.03f, .97f, (float)i / (nu - 1)), b = 2 * PI * j / nv;
                V3 d = v3(std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b));
                auto p5 = [](float q) {
                    q = std::fabs(q);
                    return q * q * q * q * q;
                };
                float k = std::pow(p5(d.x) + p5(d.y) + p5(d.z), -.2f) * (1 + .11f * vnc(d * 2.3f, sd));
                p[i * nv + j] = c + r * (d.x * k * s.x) + UP * (d.y * k * s.y) + f * (d.z * k * s.z);
            }
        sheet(m, p, sp, nu, nv, M_SNOW, 0, 1, .5f);
    };
    // an oriented box, faces only
    auto crate = [&](V3 c, V3 x, V3 y, V3 z, int mat, float var, float ao = 1) { // centre and three half axes
        const V3 ax[3] = {x, y, z};
        for (int f = 0; f < 3; f++)
            for (int s = -1; s <= 1; s += 2) {
                const V3 n = norm(ax[f]) * (float)s, u = ax[(f + 1) % 3], v = ax[(f + 2) % 3], o = c + ax[f] * (float)s;
                const uint32_t a0 = vtx(m, o - u - v, n, mat, var, ao, 0, 0), a1 = vtx(m, o + u - v, n, mat, var, ao, 1, 0),
                               a2 = vtx(m, o - u + v, n, mat, var, ao, 0, 1), a3 = vtx(m, o + u + v, n, mat, var, ao, 1, 1);
                if (s > 0)
                    quad4(m, a0, a1, a2, a3);
                else
                    quad4(m, a1, a0, a3, a2);
            }
    };
    for (auto& r : W.rails) {
        const V3 e = r.b - r.a, side = rightOf(std::atan2(r.d.x, r.d.z));
        const int n = std::max(2, (int)std::ceil(r.L / 2.4f));
        auto at = [&](float t) { return r.a + e * t; };
        auto bar = [&](float down, float rad, float var, int mat, float off = 0) {
            std::vector<V3> c;
            std::vector<float> q;
            for (int i = 0; i <= n; i++) {
                c.push_back(at((float)i / n) - UP * (down + rad) + side * off);
                q.push_back(rad);
            }
            tube(m, c, q, mat == M_POLE && rad < .1f ? 8 : 16, mat, var, 0, 1);
        };
        auto legs = [&](float every, float rad, float drop, float var, float off = 0) {
            const int k = std::max(1, (int)std::lround(r.L / every));
            for (int i = 0; i <= k; i++) {
                V3 t = at(lrp(.03f, .97f, (float)i / k)) + side * off;
                const float g = W.H(t.x, t.z);
                t.y -= drop;
                if (t.y > g + .05f)
                    tube(m, {v3(t.x, g - .4f, t.z), t}, {rad, rad}, 7, M_POLE, var, 0, 1);
            }
        };
        if (r.type == RAIL_STEEL) {
            bar(0, .05f, .40f, M_POLE);
            legs(3.2f, .035f, .06f, .40f);
        } else if (r.type == RAIL_FENCE) {
            bar(0, .055f, .70f, M_POLE);
            bar(.38f, .045f, .70f, M_POLE);
            legs(2.2f, .06f, -.12f, .70f);
        } else if (r.type == RAIL_LOG) {
            bar(0, mx(.18f, r.w * .5f), 0, M_DEAD);
        } else if (r.type == RAIL_PIPE) {
            bar(0, mx(.25f, r.w * .5f), .62f, M_POLE);
            legs(9.f, .09f, r.w * .5f, .40f, .0f);
        } else if (r.type == RAIL_ROOF) {
            bar(0, .10f, .70f, M_POLE);
        } else { // a wide deck
            const V3 u = norm(cross(e, side)) * -1.f, up = u.y < 0 ? u * -1.f : u;
            const float th = r.type == RAIL_BOX ? .10f : .07f;
            crate(at(.5f) - up * th, side * (r.w * .5f), up * th, e * .5f, M_POLE, r.type == RAIL_BOX ? .52f : .70f);
            for (int s = -1; s <= 1; s += 2)
                crate(at(.5f) + side * (s * r.w * .5f) - up * .03f, side * .025f, up * .035f, e * .501f, M_POLE, .40f);
            legs(2.6f, .05f, th * 2, .40f, r.w * .36f);
            legs(2.6f, .05f, th * 2, .40f, -r.w * .36f);
        }
    }
    for (auto& p : PIPES) // the lip, marked in blue as a pipe crew sprays it
        for (int s = -1; s <= 1; s += 2)
            for (float z = p.z0 + 14; z < p.z1 - 14; z += 12) {
                const float x = W.xc(z) + s * (p.lip() + 3.2f);
                V3 a = v3(x, W.H(x, z), z);
                pole(a, 1.3f, .02f, .8f);
                cloth(a, a + v3(0, 0, .5f), .95f, 1.25f, 3, 2, M_FLAG, 254.5f / 255.f, .3f);
            }
    Rng Q{5150};
    for (auto& k : KICKS)
        for (int sd = -1; sd <= 1; sd += 2)
            for (float z = k.z - k.L * .74f; z < k.z - .2f;
                 z += Q.r(.86f, 1.02f)) { // both flanks faced with blocks, stepping up to the lip
                float u = (z - k.z + k.L) / k.L, off = sd * (k.hw + .62f + Q.r(-.05f, .08f)),
                      h = .16f + .20f * u;
                const float yw = W.gateYaw(k.z);
                block(W.atLip(k, z - k.z, off) + UP * (h * .55f), v3(.34f + .10f * u, h, .45f), yw + Q.r(-.10f, .10f), Q.s);
                if (u > .55f) {
                    off += sd * Q.r(.62f, .80f);
                    block(W.atLip(k, z - k.z + Q.r(-.2f, .2f), off) + UP * (h * .35f), v3(.38f, h * .95f, .44f), yw + Q.r(-.25f, .25f),
                          Q.s);
                }
            }
    for (auto& k : KICKS)
        for (int sd = -1; sd <= 1; sd += 2) {
            V3 a = W.atLip(k, -.8f, sd * (k.hw + .25f));
            pole(a, 1.35f, .014f, .8f);
            cloth(a, a + rightOf(W.gateYaw(k.z)) * (sd * .34f), 1.02f, 1.32f, 3, 2, M_FLAG, 254.5f / 255.f, .3f);
        }
    {
        float z = Z_FINISH, c = W.xc(z), hw = 9.5f;
        if (!CO.goesOn()) {
        V3 a = v3(c - hw, W.H(c - hw, z), z), b = v3(c + hw, W.H(c + hw, z), z);
        float y = mx(a.y, b.y);
        pole(a, y - a.y + 6.4f, .11f, .0f);
        pole(b, y - b.y + 6.4f, .11f, .0f);
        a.y = b.y = y;
        cloth(a, b, 4.5f, 6.2f, 30, 4, M_BANNER, 0, .4f);
        }
    }
    buildScenery(m, W);
    if (buildThings)
        buildThings(m, W);
    return m;
}

// ================================================================ baked textures
// one fir bough seen flat: stem, paired twigs, thousands of separate needles. R shade, G lodged rime, B depth, A cover
static Bake makeBough() {
    const int W = 512, H = 1024;
    Bake t;
    t.w = W;
    t.h = H;
    std::vector<float> a((size_t)W * H, 0.f), sh((size_t)W * H, .35f), rm((size_t)W * H, 0.f), dp((size_t)W * H, .5f);
    Rng R{777};
    const float SX = W / .96f, SY = (float)H; // pixels per branch length, across and along
    auto line = [&](float x0, float y0, float x1, float y1, float w0, float w1, float shade, float rime, float depth) {
        float px0 = x0 * SX + W * .5f, py0 = y0 * SY, px1 = x1 * SX + W * .5f, py1 = y1 * SY, dx = px1 - px0,
              dy = py1 - py0, l2 = dx * dx + dy * dy + 1e-6f, mw = mx(w0, w1) * SY + 1.5f;
        int i0 = std::max(0, (int)(mn(px0, px1) - mw)), i1 = std::min(W - 1, (int)(mx(px0, px1) + mw)),
            j0 = std::max(0, (int)(mn(py0, py1) - mw)), j1 = std::min(H - 1, (int)(mx(py0, py1) + mw));
        for (int j = j0; j <= j1; j++)
            for (int i = i0; i <= i1; i++) {
                float u = sat(((i + .5f - px0) * dx + (j + .5f - py0) * dy) / l2), ex = i + .5f - px0 - u * dx,
                      ey = j + .5f - py0 - u * dy,
                      c = sat(lrp(w0, w1, u) * SY * .5f + .5f - std::sqrt(ex * ex + ey * ey));
                if (c <= .02f)
                    continue;
                size_t k = (size_t)j * W + i;
                if (c >= a[k] * .7f) {
                    sh[k] = lrp(sh[k], shade * (.75f + .35f * u), c);
                    rm[k] = lrp(rm[k], rime * u, c);
                    dp[k] = lrp(dp[k], depth, c);
                }
                a[k] = mx(a[k], c);
            }
    };
    line(0, 0, 0, .97f, .016f, .004f, .22f, 0, .5f);
    struct Tw {
        float x, y, dx, dy, l;
    };
    std::vector<Tw> tw;
    for (int k = 0; k < 30; k++)
        for (int s = -1; s <= 1; s += 2) {
            float v = .03f + .90f * (k + R.r(.1f, .9f)) / 30,
                  l = .44f * std::pow(mx(0, std::sin(PI * mn(1, v * .84f + .12f))), .72f) * R.r(.78f, 1.10f) + .03f,
                  an = R.r(.62f, 1.02f);
            tw.push_back({0, v, s * std::sin(an), std::cos(an), l});
            for (int c = 0; c < 3; c++) {
                float q = R.r(.25f, .8f), a2 = an + R.r(-.75f, .75f);
                tw.push_back({s * std::sin(an) * l * q, v + std::cos(an) * l * q, s * std::sin(a2), std::cos(a2),
                              l * R.r(.25f, .5f)});
            }
        }
    tw.push_back({0, .80f, 0, 1, .19f});
    std::sort(tw.begin(), tw.end(), [](const Tw& p, const Tw& q) { return p.l < q.l; });
    for (auto& t2 : tw) {
        float depth = R.r(.35f, 1.f), snowy = R() < .42f ? R.r(.3f, 1.f) : 0;
        line(t2.x, t2.y, t2.x + t2.dx * t2.l, t2.y + t2.dy * t2.l, .0055f, .0025f, .20f, 0, depth);
        int n = (int)(t2.l / .0052f);
        for (int i = 0; i < n; i++)
            for (int s = -1; s <= 1; s += 2) {
                float q = (i + R()) / n, an = R.r(.45f, 1.05f) * s, ca = std::cos(an), sa = std::sin(an),
                      nl = R.r(.020f, .036f) * (1.05f - .45f * q), ox = t2.x + t2.dx * t2.l * q,
                      oy = t2.y + t2.dy * t2.l * q;
                line(ox, oy, ox + (t2.dx * ca - t2.dy * sa) * nl, oy + (t2.dx * sa + t2.dy * ca) * nl, .0030f, .0014f,
                     depth * R.r(.45f, 1.f), snowy * R(), depth);
            }
    }
    // chain of mips that keeps its cover, so distant boughs do not dissolve
    std::vector<float> px((size_t)W * H * 4);
    double ms = 0, mr = 0, md = 0, ma = 0, cov = 0;
    for (size_t k = 0; k < a.size(); k++) {
        ms += sh[k] * a[k];
        mr += rm[k] * a[k];
        md += dp[k] * a[k];
        ma += a[k];
        cov += a[k] > .5f;
    }
    ms /= ma;
    mr /= ma;
    md /= ma;
    cov /= a.size();
    for (size_t k = 0; k < a.size(); k++) {
        float e = mn(1, a[k] * 3);
        px[k * 4] = lrp((float)ms, sh[k], e);
        px[k * 4 + 1] = lrp((float)mr, rm[k], e);
        px[k * 4 + 2] = lrp((float)md, dp[k], e);
        px[k * 4 + 3] = a[k];
    }
    int w = W, h = H;
    while (true) {
        size_t n = (size_t)w * h;
        float sc = 1;
        if (w < W) {
            float lo = .3f, hi = 8;
            for (int it = 0; it < 14; it++) {
                sc = .5f * (lo + hi);
                size_t c = 0;
                for (size_t k = 0; k < n; k++)
                    c += px[k * 4 + 3] * sc > .5f;
                if ((double)c / n < cov)
                    lo = sc;
                else
                    hi = sc;
            }
        }
        std::vector<uint8_t> o(n * 4);
        for (size_t k = 0; k < n; k++)
            for (int c = 0; c < 4; c++)
                o[k * 4 + c] = (uint8_t)(sat(px[k * 4 + c] * (c == 3 ? sc : 1)) * 255 + .5f);
        t.mip.push_back(o);
        if (w == 1 && h == 1)
            break;
        int w2 = std::max(1, w / 2), h2 = std::max(1, h / 2);
        std::vector<float> q((size_t)w2 * h2 * 4);
        for (int j = 0; j < h2; j++)
            for (int i = 0; i < w2; i++)
                for (int c = 0; c < 4; c++) {
                    int a0 = std::min(w - 1, i * 2), a1 = std::min(w - 1, i * 2 + 1), b0 = std::min(h - 1, j * 2),
                        b1 = std::min(h - 1, j * 2 + 1);
                    q[((size_t)j * w2 + i) * 4 + c] =
                        .25f * (px[((size_t)b0 * w + a0) * 4 + c] + px[((size_t)b0 * w + a1) * 4 + c] +
                                px[((size_t)b1 * w + a0) * 4 + c] + px[((size_t)b1 * w + a1) * 4 + c]);
                }
        px.swap(q);
        w = w2;
        h = h2;
    }
    return t;
}
// twelve metres of wind-worked snow that tiles: slopes, height, crust. a runs across the wind, b along it
static std::vector<__fp16> makeSnowTile(int N) {
    std::vector<float> h((size_t)N * N), c((size_t)N * N);
    par(N, [&](int j) {
        for (int i = 0; i < N; i++) {
            float U = (i + .5f) / N, V = (j + .5f) / N, pt = .25f + .75f * ss(-.25f, .45f, gnp(3 * U, 2 * V, 3, 2, 4u)),
                  y = 0;
            float q = gnp(18 * U + .5f * gnp(8 * V, 8 * U, 8, 8, 5u), 5 * V, 18, 5, 6u);
            y += .046f * pt * (.5f - std::fabs(q));
            y += .017f * (.30f + .70f * pt) * (.45f - std::fabs(gnp(35 * U + .6f * q, 9 * V, 35, 9, 20u)));
            y += .032f * (1.15f - pt) * gnp(10 * U + .7f * gnp(3 * V, 4 * U, 3, 4, 18u), 2 * V, 10, 2, 19u);
            y += .013f * pt * gnp(62 * U, 15 * V, 62, 15, 7u);
            y +=
                .034f * pt * (ss(-.05f, .06f, gnp(7 * U + .6f * gnp(6 * V, 6 * U, 6, 6, 14u), 2 * V, 7, 2, 15u)) - .5f);
            y += .012f * pt *
                 (ss(-.07f, .07f, gnp(23 * U + .5f * gnp(17 * V, 17 * U, 17, 17, 16u), 7 * V, 23, 7, 17u)) - .5f);
            y += .0036f * gnp(204 * U, 108 * V, 204, 108, 8u) + .0016f * gnp(400 * U, 400 * V, 400, 400, 9u);
            h[(size_t)j * N + i] = y;
            c[(size_t)j * N + i] = gnp(11 * U + 6 * V, 4 * V, 11, 4, 164u) + .4f * gnp(49 * U, 27 * V, 49, 27, 165u);
        }
    });
    std::vector<__fp16> o((size_t)N * N * 4);
    float k = N / 24.f;
    par(N, [&](int j) {
        for (int i = 0; i < N; i++) {
            size_t p = ((size_t)j * N + i) * 4;
            int l = (i + N - 1) % N, r = (i + 1) % N, u = (j + N - 1) % N, d = (j + 1) % N;
            o[p] = (h[(size_t)j * N + r] - h[(size_t)j * N + l]) * k;
            o[p + 1] = (h[(size_t)d * N + i] - h[(size_t)u * N + i]) * k;
            o[p + 2] = h[(size_t)j * N + i];
            o[p + 3] = c[(size_t)j * N + i];
        }
    });
    return o;
}
static std::vector<__fp16> makeFbm(int N) { // four independent tiling fields for mist, lanes and drift
    std::vector<__fp16> o((size_t)N * N * 4);
    par(N, [&](int j) {
        for (int i = 0; i < N; i++)
            for (int c = 0; c < 4; c++) {
                float s = 0, a = 1;
                int f = 4;
                for (int k = 0; k < 6; k++) {
                    s += a * gnp(f * (i + .5f) / N, f * (j + .5f) / N, f, f, 500u + c * 16 + k);
                    a *= .54f;
                    f *= 2;
                }
                o[((size_t)j * N + i) * 4 + c] = s;
            }
    });
    return o;
}

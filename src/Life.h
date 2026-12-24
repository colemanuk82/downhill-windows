// DOWNHILL - life on the mountain: a chairlift, wildlife, people, machines, things in the air and snow that stirs on its own.
// planLift() runs before the colliders are made (it clears the timber under the line), planLife() once the scenery is planned; both are
// deterministic from the course. update() poses everything that moves and feeds the renderer each frame. None of it can be hit.
// Included by World.h after Scenery.h.
#pragma once
#include <memory>

enum LifeMesh {
    LM_STATIC, // lift towers, cables, stations and snow guns: world space, drawn by chunks
    LM_CHAIR0, LM_CHAIR1, LM_CHAIR2, LM_CHAIR3, LM_CHAIRFAR,
    LM_SPECT, LM_BELL, LM_PATROL, LM_PHOTO, LM_SKIER,
    LM_HARE, LM_FOX, LM_CHAMOIS, LM_IBEX,
    LM_BIRD, LM_EAGLE,
    LM_GROOMER, LM_HELI, LM_GLIDER, LM_BALLOON,
    LM_N
};
// how a vertex moves about its pivot: lifeV in Shaders.metal
enum { LA_NONE, LA_WING, LA_TIP, LA_LEG_A, LA_LEG_B, LA_HEAD, LA_ARM, LA_ROTOR, LA_TAILROTOR };
struct LifePose {
    V3 p;
    float yaw, pitch, roll, phase, amp, pose;
};
struct LifeChunk {
    uint32_t first, count;
    V3 c;
    float r;
};
struct LifePuff {
    V3 p;
    float r, a, spin;
};
struct LifeSound {
    float dist = 1e9f, pan = 0; // metres from the camera; -1 left, +1 right
};
struct LifeSounds {
    LifeSound lift, birds, heli, groomer;
};
struct Life {
    enum { HARE, FOX, CHAMOIS, IBEX };
    struct Animal {
        int kind;
        V3 home;
        float homeYaw, seed;
        V3 p;
        float yaw, phase = 0, gait = 0, head = 1, fled = 0, spray = 0;
        int state = 0; // 0 at ease, 1 watching, 2 away
        LifePose was{};
    };
    struct Person {
        V3 p;
        float yaw, seed;
        int mesh;
        float cheer = 0, turn = 0;
        LifePose was{};
    };
    struct Skier { // carving slowly down a clear strip beside the run, then resting at the foot of it
        float z0, z1, side, off, seed, z;
        LifePose was{};
    };
    struct Flock {
        V3 c;
        float rad, speed, seed;
        int n;
    };
    struct Groomer {
        float z, x, side, travel, seed;
    };
    struct Fall { // a bough letting go of its snow
        V3 p;
        double t = -1e9;
        float seed = 0;
    };
    // ---- planned
    std::vector<V3> towers;      // feet of the lift, top station first
    std::vector<float> towerH;   // cable height over each
    std::vector<V3> loop;        // the moving cable, closed: up one side and down the other
    std::vector<float> loopS;    // metres along it
    float liftSide = 0;
    std::vector<Animal> animals;
    std::vector<Person> people;
    std::vector<Skier> skiers;
    std::vector<Flock> flocks;
    std::vector<Groomer> groomers;
    std::vector<V3> guns, chimneys, ridges;
    float valley = -1, windy = 0;
    bool forested = true;
    Mesh mesh[LM_N];
    std::vector<LifeChunk> chunks;
    // ---- per frame
    std::vector<LInst> draw[LM_N];
    std::vector<uint32_t> visible; // chunks of the static mesh
    std::vector<LifePuff> puffs;
    F4 lamp = {0, 0, 0, 0}; // the groomer's headlights on the snow: where, and which way; no length, no light
    LifeSounds sounds;
    double last = -1;
    float lastZ = -1e9f, heliT = 1e9f;
    double heliAt = -1;
    float heliZ = 0;
    Fall falls[5];
    double nextFall = 0;
    int fallN = 0;
    size_t treeAt = 0;
    struct Flyer { // where the last frame drew the drifting things, for proofs and sound
        V3 balloon{}, glider{}, heli{}, bird{}, eagle{}, fall{};
    } seenAt;

    const LifeSounds& lifeSounds() const { return sounds; }
    V3 chairAt(float s) const {
        const float L = loopS.back();
        s = std::fmod(s, L);
        if (s < 0)
            s += L;
        const size_t i = std::min(loopS.size() - 1, (size_t)(std::upper_bound(loopS.begin(), loopS.end(), s) - loopS.begin()));
        const float u = (s - loopS[i - 1]) / mx(1e-3f, loopS[i] - loopS[i - 1]);
        return mixv(loop[i - 1], loop[i], u);
    }
    template <class Seen> void update(const World& W, V3 eye, V3 right, V3 player, float speed, double now, Seen seen);
};

// ---------------------------------------------------------------- the lift line
static uint lifeSeed() {
    uint h = 2166136261u;
    for (char c : CO.id)
        h = (h ^ (uint)(uint8_t)c) * 16777619u;
    return h;
}
static float liftX(const Life& L, float z) { // x of the line at z, far away where there is none
    const auto& t = L.towers;
    if (t.empty() || z < t.front().z - 6 || z > t.back().z + 6)
        return 1e9f;
    size_t i = 1;
    while (i + 1 < t.size() && t[i].z < z)
        i++;
    return lrp(t[i - 1].x, t[i].x, sat((z - t[i - 1].z) / (t[i].z - t[i - 1].z)));
}
// no timber under the cables: called before the colliders are built, so nothing unseen is left to hit
static void clearLift(const World& W, std::vector<Tree>& trees) {
    if (!W.life)
        return;
    trees.erase(std::remove_if(trees.begin(), trees.end(), [&](const Tree& t) { return std::fabs(t.x - liftX(*W.life, t.z)) < 5.5f; }), trees.end());
}
static void planLift(World& W) {
    W.life = std::make_shared<Life>();
    Life& L = *W.life;
    if (CO.mode == MODE_PIPE)
        return;
    const float za = 34, zb = Z_FINISH - 62;
    if (zb - za < 120)
        return;
    auto clearOf = [&](float z) { // how far from the centre the line must stand here
        float d = W.hw(z) + 16.5f;
        for (auto& p : PIPES)
            if (z > p.z0 - 20 && z < p.z1 + 20)
                d = mx(d, p.lip() + 18);
        for (auto& k : KICKS)
            if (z > k.z - k.L - 10 && z < k.z + 35)
                d = mx(d, std::fabs(k.dx) + k.hw + 14);
        return d;
    };
    float rough[2] = {0, 0};
    for (int s = 0; s < 2; s++)
        for (float z = za; z < zb; z += 25) {
            const float x = W.xc(z) + (s ? 1 : -1) * clearOf(z);
            rough[s] += std::fabs(W.H(x, z) - W.H(W.xc(z), z)) + (std::fabs(W.H(x + 3, z) - W.H(x - 3, z)) > 6 ? 20 : 0);
            for (auto& h : CO.houses)
                if (std::fabs(h.z - z) < 14 && (s ? h.dx > 0 : h.dx < 0))
                    rough[s] += 6;
        }
    const float side = rough[1] < rough[0] ? 1.f : -1.f;
    L.liftSide = side;
    const int n = std::max(3, (int)std::ceil((zb - za) / 36) + 1);
    const float step = (zb - za) / (n - 1);
    for (int i = 0; i < n; i++) {
        const float z = za + i * step;
        float c = 0, far = -1e9f;
        for (int k = -4; k <= 4; k++)
            c += W.xc(z + k * 18.f) / 9;
        float x = c + side * (W.hw(z) + 19);
        for (float zz = z - step; zz <= z + step; zz += 4) // the straight span must clear the run too
            far = mx(far, side * W.xc(zz) + clearOf(zz));
        x = side * mx(side * x, far);
        for (int k = 0; k < 30; k++) { // and any roofs
            bool hit = false;
            for (auto& h : CO.houses)
                hit |= std::fabs(h.z - z) < step * .5f + .5f * h.d + 3 && std::fabs(W.xc(h.z) + h.dx - x) < .5f * std::hypot(h.w, h.d) + 5;
            if (!hit)
                break;
            x += side * 3;
        }
        L.towers.push_back(v3(x, 0, z));
    }
    for (auto& t : L.towers)
        t.y = W.H(t.x, t.z);
    L.towerH.assign((size_t)n, 11.5f);
    L.towerH.front() = L.towerH.back() = 4.9f;
    for (int pass = 0; pass < 4; pass++) // raise towers until every chair clears the snow
        for (int i = 0; i + 1 < n; i++)
            for (int k = 1; k < 8; k++) {
                const float u = k / 8.f;
                const V3 a = L.towers[(size_t)i], b = L.towers[(size_t)i + 1], p = mixv(a, b, u);
                const float y = lrp(a.y + L.towerH[(size_t)i], b.y + L.towerH[(size_t)i + 1], u) - 3.2f * u * (1 - u);
                const bool end = i == 0 || i == n - 2;
                const float lack = W.H(p.x, p.z) + (end ? 4.6f : 9.0f) - y;
                if (lack > 0) {
                    if (i > 0)
                        L.towerH[(size_t)i] += lack;
                    if (i + 1 < n - 1)
                        L.towerH[(size_t)i + 1] += lack;
                }
            }
}

// ---------------------------------------------------------------- meshes
struct LifeB { // small shapes, each able to hang from a pivot
    Mesh& m;
    int mat = M_CROWD;
    size_t mark = 0;
    void box(V3 c, V3 x, V3 y, V3 z, int col) { // centre and three half axes
        const V3 ax[3] = {x, y, z};
        for (int f = 0; f < 3; f++)
            for (int s = -1; s <= 1; s += 2) {
                const V3 n = norm(ax[f]) * (float)s, u = ax[(f + 1) % 3], v = ax[(f + 2) % 3], o = c + ax[f] * (float)s;
                const uint32_t a0 = vtx(m, o - u - v, n, mat, paint(col), 1), a1 = vtx(m, o + u - v, n, mat, paint(col), 1),
                               a2 = vtx(m, o - u + v, n, mat, paint(col), 1), a3 = vtx(m, o + u + v, n, mat, paint(col), 1);
                quad4(m, a0, a1, a2, a3);
            }
    }
    void cube(float x, float y, float z, float hx, float hy, float hz, int col) { box(v3(x, y, z), v3(hx, 0, 0), v3(0, hy, 0), v3(0, 0, hz), col); }
    void rod(V3 a, V3 b, float r0, float r1, int sides, int col) { tube(m, {a, b}, {r0, r1}, sides, mat, paint(col), 0, 1); }
    void body(const std::vector<V3>& c, const std::vector<float>& r, int sides, int col) { tube(m, c, r, sides, mat, paint(col), 0, 1); }
    void ball(V3 c, float r, int col) {
        tube(m, {c - UP * r, c - UP * (r * .6f), c, c + UP * (r * .6f), c + UP * r}, {r * .15f, r * .8f, r, r * .8f, r * .15f}, 7, mat, paint(col), 0, 1);
    }
    void tri(V3 a, V3 b, V3 c, int col) {
        const V3 n = norm(cross(b - a, c - a));
        const uint32_t i = vtx(m, a, n, mat, paint(col), 1), j = vtx(m, b, n, mat, paint(col), 1), k = vtx(m, c, n, mat, paint(col), 1);
        tri3(m, i, j, k);
    }
    void begin() { mark = m.v.size(); }
    void end(int kind, float py, float pz = 0) { // everything since begin() turns about (py, pz)
        for (size_t i = mark; i < m.v.size(); i++) {
            m.v[i].u = (uint16_t)(sat((py + 8) / 16) * 65535 + .5f);
            m.v[i].v = (uint16_t)(sat((pz + 8) / 16) * 65535 + .5f);
            m.v[i].m[3] = (uint8_t)kind;
        }
        mark = m.v.size();
    }
};
// colours past PT_NETPOST, then codes that lifeV swaps for a colour picked by each instance's seed
enum { PT_BROWN = 18, PT_DARKFUR, PT_CREAM, PT_RUSSET, PT_RAVEN, PT_BEACON, PT_LAMP, PT_REDLAMP, PT_STEEL };
enum { PT_COAT = 200, PT_TROUSER = 210, PT_GEAR = 220 };

static void chairMesh(Mesh& m, int riders, bool far) {
    LifeB b{m};
    b.cube(0, -.06f, 0, .09f, .09f, .22f, PT_SLATE); // the grip
    b.rod(v3(0, -.1f, 0), v3(0, -1.0f, -.34f), .05f, .05f, far ? 3 : 6, PT_STEEL);
    b.rod(v3(0, -1.0f, -.34f), v3(0, -2.25f, -.36f), .05f, .05f, far ? 3 : 6, PT_STEEL);
    b.cube(0, -2.25f, -.36f, 1.22f, .04f, .04f, PT_STEEL);
    b.cube(0, -2.9f, .02f, 1.22f, .045f, .25f, PT_SLATE); // seat
    b.cube(0, -2.52f, -.30f, 1.22f, .22f, .035f, PT_NAVY);
    for (int s = -1; s <= 1; s += 2) {
        b.rod(v3(s * 1.2f, -2.25f, -.36f), v3(s * 1.2f, -2.9f, -.22f), .035f, .035f, far ? 3 : 5, PT_STEEL);
        if (!far)
            b.rod(v3(s * 1.2f, -2.62f, -.25f), v3(s * 1.2f, -2.62f, .45f), .022f, .022f, 4, PT_STEEL);
    }
    if (!far) {
        b.cube(0, -2.62f, .45f, 1.2f, .022f, .022f, PT_STEEL);
        b.cube(0, -3.42f, .50f, 1.0f, .02f, .02f, PT_METAL); // foot rest
    }
    for (int i = 0; i < riders; i++) {
        const float x = riders == 1 ? -.55f : riders == 2 ? (i ? .62f : -.62f) : -.78f + .78f * i;
        const int coat = PT_COAT + i, legs = PT_TROUSER + i, gear = PT_GEAR + i;
        if (far) {
            b.cube(x, -2.5f, -.08f, .24f, .38f, .2f, coat);
            b.cube(x, -1.98f, -.04f, .13f, .13f, .13f, gear);
            b.cube(x, -3.2f, .42f, .17f, .34f, .1f, legs);
            continue;
        }
        b.body({v3(x, -2.86f, -.05f), v3(x, -2.55f, -.10f), v3(x, -2.26f, -.08f), v3(x, -2.16f, -.06f)}, {.19f, .23f, .22f, .07f}, 7, coat);
        b.ball(v3(x, -1.99f, -.03f), .125f, PT_SKIN);
        b.ball(v3(x, -1.92f, -.05f), .135f, i == 1 ? PT_BLACK : coat); // helmet
        b.cube(x, -1.98f, .09f, .10f, .028f, .02f, PT_METAL);          // goggles
        for (int s = -1; s <= 1; s += 2) {
            const float lx = x + s * .10f;
            b.rod(v3(lx, -2.82f, -.02f), v3(lx, -2.86f, .40f), .09f, .08f, 5, legs);
            b.rod(v3(lx, -2.86f, .40f), v3(lx, -3.36f, .46f), .075f, .065f, 5, legs);
            b.cube(lx, -3.41f, .50f, .06f, .06f, .11f, PT_BLACK);
            b.body({v3(x + s * .24f, -2.3f, -.08f), v3(x + s * .29f, -2.55f, .06f), v3(x + s * .12f, -2.62f, .40f)}, {.075f, .06f, .045f}, 5, coat);
        }
        if (i != 1) { // skis, tips up
            for (int s = -1; s <= 1; s += 2) {
                b.cube(x + s * .10f, -3.50f, .55f, .045f, .014f, .68f, gear);
                b.box(v3(x + s * .10f, -3.45f, 1.31f), v3(.045f, 0, 0), v3(0, .012f, -.006f), v3(0, .055f, .09f), gear);
            }
        } else
            b.box(v3(x, -3.50f, .52f), v3(.72f, 0, .2f), v3(0, .016f, 0), v3(-.04f, 0, .145f), gear); // a board, hung across
    }
}
// someone standing, facing +z. kind 0 watching, 1 with a cowbell, 2 patroller, 3 photographer crouched, 4 skier
static void personMesh(Mesh& m, int kind) {
    LifeB b{m};
    const bool crouch = kind == 3, ski = kind == 4;
    const int coat = kind == 2 ? (int)PT_RED : (int)PT_COAT, legs = kind == 2 ? (int)PT_BLACK : (int)PT_TROUSER;
    const float hip = crouch ? .42f : ski ? .74f : .82f, lean = crouch ? .16f : ski ? .14f : .02f, sh = hip + .52f;
    for (int s = -1; s <= 1; s += 2) {
        if (crouch) {
            const V3 knee = v3(s * .15f, s > 0 ? .50f : .12f, s > 0 ? .34f : .22f);
            b.rod(v3(s * .09f, hip, -.05f), knee, .095f, .08f, 6, legs);
            b.rod(knee, v3(s * .15f, .03f, s > 0 ? .30f : -.20f), .08f, .07f, 6, legs);
        } else if (ski) {
            b.rod(v3(s * .10f, hip, -.04f), v3(s * .15f, .46f, .16f), .095f, .08f, 6, legs);
            b.rod(v3(s * .15f, .46f, .16f), v3(s * .15f, .12f, .02f), .08f, .072f, 6, legs);
            b.cube(s * .15f, .085f, .05f, .065f, .065f, .13f, PT_BLACK);
            b.cube(s * .15f, .02f, .05f, .048f, .014f, .82f, PT_GEAR);
            b.box(v3(s * .15f, .07f, .94f), v3(.048f, 0, 0), v3(0, .012f, -.007f), v3(0, .05f, .09f), PT_GEAR);
        } else
            b.rod(v3(s * .12f, 0, 0), v3(s * .09f, hip, 0), .08f, .095f, 6, legs);
    }
    b.body({v3(0, hip - .06f, 0), v3(0, hip + .2f, lean * .4f), v3(0, sh, lean), v3(0, sh + .12f, lean)}, {.17f, .22f, .235f, .06f}, 8, coat);
    if (kind == 2) { // a white cross front and back, and a radio
        for (int s = -1; s <= 1; s += 2) {
            b.cube(0, sh - .2f, lean * .7f + s * .235f, .035f, .11f, .01f, PT_WHITE);
            b.cube(0, sh - .2f, lean * .7f + s * .236f, .11f, .035f, .01f, PT_WHITE);
        }
        b.cube(.17f, sh - .12f, lean + .18f, .04f, .08f, .03f, PT_BLACK);
    }
    const float hy = sh + .27f;
    b.begin();
    b.ball(v3(0, hy, lean), .12f, PT_SKIN);
    b.ball(v3(0, hy + .07f, lean - .012f), .128f, kind == 2 ? (int)PT_RED : (int)PT_GEAR);
    b.cube(0, hy + .015f, lean + .112f, .085f, .025f, .015f, PT_BLACK);
    b.end(LA_HEAD, hy - .1f, lean);
    for (int s = -1; s <= 1; s += 2) {
        const V3 top = v3(s * .23f, sh, lean);
        b.begin();
        const V3 el = crouch ? v3(s * .27f, sh - .2f, lean + .18f) : ski ? v3(s * .36f, sh - .26f, lean + .12f) : v3(s * .31f, sh - .29f, .03f);
        const V3 hand = crouch ? v3(s * .10f, sh + .16f, lean + .30f) : ski ? v3(s * .38f, sh - .34f, lean + .40f) : v3(s * .30f, sh - .55f, .08f);
        b.body({top, el, hand}, {.085f, .066f, .048f}, 6, coat);
        b.ball(hand, .055f, PT_BLACK);
        if (ski) {
            b.rod(hand + UP * .05f, v3(s * .50f, .05f, -.18f), .012f, .010f, 4, PT_METAL);
            b.cube(s * .50f, .09f, -.17f, .05f, .006f, .05f, PT_BLACK);
        }
        if (kind == 1 && s > 0)
            b.rod(hand - UP * .03f, hand - UP * .24f, .04f, .095f, 7, PT_NETPOST), b.cube(hand.x, hand.y - .01f, hand.z, .03f, .05f, .015f, PT_RED);
        if (kind < 3)
            b.end(LA_ARM, sh, lean);
        else
            b.end(LA_NONE, 0);
    }
    if (crouch) { // the camera and its long lens
        b.cube(0, sh + .2f, lean + .34f, .09f, .065f, .05f, PT_BLACK);
        b.rod(v3(0, sh + .2f, lean + .38f), v3(0, sh + .2f, lean + .66f), .05f, .062f, 8, PT_BLACK);
        b.cube(-.34f, .16f, -.22f, .16f, .16f, .1f, PT_SLATE); // the bag beside them
    }
}
// four-legged, nose to +z. All sizes in metres at scale 1
static void beastMesh(Mesh& m, int kind) {
    LifeB b{m};
    const bool hare = kind == Life::HARE, fox = kind == Life::FOX, ibex = kind == Life::IBEX;
    const int coat = hare ? (int)PT_CREAM : fox ? (int)PT_RUSSET : ibex ? (int)PT_TAN : (int)PT_BROWN, dark = hare ? (int)PT_WHITE : (int)PT_DARKFUR;
    // body: height of the back, half length, girth
    const float hy = hare ? .26f : fox ? .38f : ibex ? .72f : .68f, hl = hare ? .22f : fox ? .34f : .46f, g = hare ? .14f : fox ? .14f : ibex ? .24f : .21f;
    b.body({v3(0, hy + .02f, -hl - .06f), v3(0, hy + .02f, -hl * .7f), v3(0, hy, 0), v3(0, hy + .03f, hl * .65f), v3(0, hy + .04f, hl)},
           {g * .35f, g * (hare ? 1.15f : .95f), g * .9f, g, g * .55f}, 9, coat);
    const float ny = hy + (hare ? .06f : fox ? .08f : .12f), nz = hl * .85f;
    b.begin(); // neck and head
    const V3 head = v3(0, hy + (hare ? .22f : fox ? .20f : .34f), hl + (hare ? .07f : fox ? .16f : .19f));
    b.body({v3(0, ny, nz), mixv(v3(0, ny, nz), head, .55f), head}, {g * .6f, g * .42f, g * .36f}, 7, coat);
    const float hr = hare ? .095f : fox ? .095f : .115f;
    b.body({head - v3(0, 0, hr), head, head + v3(0, -.02f, hr * 1.1f), head + v3(0, -.045f, hr * (fox ? 2.3f : 1.9f))},
           {hr * .5f, hr, hr * .72f, hr * .25f}, 8, kind == Life::CHAMOIS ? PT_CREAM : coat);
    b.ball(head + v3(0, -.048f, hr * (fox ? 2.3f : 1.9f)), hr * .24f, PT_BLACK);
    for (int s = -1; s <= 1; s += 2) {
        b.ball(head + v3(s * hr * .8f, .02f, hr * .45f), hr * .17f, PT_BLACK); // eyes
        if (kind == Life::CHAMOIS)
            b.body({head + v3(s * hr * .75f, .03f, hr * .2f), head + v3(s * hr * .35f, -.02f, hr * 1.6f)}, {hr * .22f, hr * .12f}, 4, PT_DARKFUR); // the mask
        const V3 ear = head + v3(s * hr * .55f, hr * .8f, -hr * .25f);
        const float eh = hare ? .23f : fox ? .13f : .11f;
        b.body({ear, ear + v3(s * eh * .2f, eh * .55f, -eh * .1f), ear + v3(s * eh * .35f, eh, -eh * .25f)}, {hare ? .032f : .038f, hare ? .036f : .026f, .006f}, 5, coat);
        if (hare || fox)
            b.ball(ear + v3(s * eh * .35f, eh, -eh * .25f), .019f, PT_BLACK);
        const V3 horn = head + v3(s * .045f, hr * .85f, hr * .1f);
        if (ibex) // swept back in a long curve
            b.body({horn, horn + v3(s * .05f, .24f, -.06f), horn + v3(s * .12f, .34f, -.26f), horn + v3(s * .18f, .26f, -.46f)}, {.040f, .033f, .022f, .007f}, 6, PT_SLATE);
        else if (kind == Life::CHAMOIS) // short, upright, hooked
            b.body({horn, horn + v3(s * .012f, .16f, .01f), horn + v3(s * .025f, .21f, -.045f)}, {.019f, .013f, .004f}, 5, PT_BLACK);
    }
    b.end(LA_HEAD, ny, nz);
    for (int front = 0; front < 2; front++)
        for (int s = -1; s <= 1; s += 2) {
            const float z = front ? hl * .72f : -hl * .72f, x = s * g * .55f, top = hy - g * .2f;
            b.begin();
            if (hare && !front) { // the big hind legs
                b.body({v3(x, top, z), v3(x * 1.25f, top * .5f, z + .09f), v3(x * 1.15f, .035f, z - .05f)}, {.075f, .045f, .026f}, 6, coat);
                b.body({v3(x * 1.15f, .035f, z - .05f), v3(x * 1.15f, .028f, z + .14f)}, {.028f, .022f}, 5, coat);
            } else {
                const V3 knee = v3(x, top * .52f, z + (front ? .025f : -.07f));
                const float r = hare ? .036f : fox ? .042f : .058f;
                b.body({v3(x, top, z), knee}, {r * 1.5f, r * .8f}, 6, coat);
                b.body({knee, v3(x, .03f, z + (front ? .02f : -.02f))}, {r * .75f, r * .55f}, 5, hare ? PT_CREAM : dark);
                b.ball(v3(x, .03f, z + (front ? .03f : 0)), r * .72f, hare ? PT_WHITE : PT_BLACK);
            }
            b.end(front ? LA_LEG_A : LA_LEG_B, top, z);
        }
    if (fox) { // the brush, white tipped
        b.body({v3(0, hy + .03f, -hl), v3(0, hy - .02f, -hl - .22f), v3(0, hy - .06f, -hl - .44f)}, {.05f, .11f, .085f}, 8, coat);
        b.body({v3(0, hy - .06f, -hl - .44f), v3(0, hy - .08f, -hl - .60f)}, {.085f, .008f}, 8, PT_WHITE);
    } else
        b.ball(v3(0, hy + (hare ? .06f : .08f), -hl - .06f), hare ? .065f : .055f, hare ? PT_WHITE : dark);
}
static void birdMesh(Mesh& m, bool eagle) {
    LifeB b{m};
    const int col = eagle ? PT_DARKFUR : PT_RAVEN;
    const float k = eagle ? 2.2f : 1.0f;
    b.body({v3(0, 0, -.2f * k), v3(0, 0, -.06f * k), v3(0, .01f * k, .1f * k), v3(0, .03f * k, .2f * k)}, {.02f * k, .07f * k, .065f * k, .032f * k}, 6, col);
    b.ball(v3(0, .035f * k, .22f * k), .048f * k, eagle ? PT_TAN : col);
    b.rod(v3(0, .03f * k, .25f * k), v3(0, .015f * k, .32f * k), .02f * k, .003f, 4, eagle ? PT_SLATE : PT_YELLOW);
    for (int i = -2; i <= 2; i++) // the fan of the tail
        b.tri(v3(0, 0, -.16f * k), v3(i * .055f * k, 0, -.40f * k), v3((i + .9f) * .055f * k, 0, -.39f * k), col);
    for (int s = -1; s <= 1; s += 2) {
        auto p = [&](float x, float z) { return v3(s * x * k, .015f * k, z * k); };
        b.begin();
        b.tri(p(.04f, .11f), p(.30f, .14f), p(.30f, -.09f), col);
        b.tri(p(.04f, .11f), p(.30f, -.09f), p(.04f, -.11f), col);
        b.end(LA_WING, .015f * k);
        b.tri(p(.30f, .14f), p(.52f, .08f), p(.30f, -.09f), col);
        for (int f = 0; f < 4; f++) // fingered primaries
            b.tri(p(.34f + f * .045f, .10f - f * .045f), p(.66f - f * .035f, .07f - f * .075f), p(.32f + f * .045f, .045f - f * .048f), col);
        b.end(LA_TIP, .015f * k, .30f * k);
    }
}
static void groomerMesh(Mesh& m) {
    LifeB b{m};
    for (int s = -1; s <= 1; s += 2) { // tracks and their wheels
        b.cube(s * 1.35f, .48f, 0, .38f, .28f, 1.9f, PT_BLACK);
        for (int i = -2; i <= 2; i++)
            b.rod(v3(s * .95f, .46f, i * .82f), v3(s * 1.76f, .46f, i * .82f), .36f, .36f, 10, PT_SLATE);
        for (float z = -1.85f; z < 1.9f; z += .25f)
            b.cube(s * 1.35f, .80f, z, .44f, .035f, .05f, PT_SLATE);
    }
    b.cube(0, 1.05f, -.1f, 1.15f, .32f, 1.75f, PT_RED);
    b.cube(0, 1.45f, -1.2f, 1.0f, .22f, .6f, PT_RED);
    b.cube(0, 1.85f, .55f, .95f, .50f, .78f, PT_SLATE);      // cab glass
    b.cube(0, 2.40f, .50f, 1.02f, .07f, .86f, PT_RED);        // roof
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            b.cube(sx * .96f, 1.86f, .55f + sz * .79f, .045f, .52f, .045f, PT_RED);
    b.rod(v3(-.5f, 2.46f, .2f), v3(-.5f, 2.66f, .2f), .09f, .07f, 8, PT_BEACON);
    for (int s = -1; s <= 1; s += 2) {
        b.cube(s * .72f, 2.42f, 1.36f, .14f, .07f, .04f, PT_LAMP);
        b.cube(s * .8f, 1.12f, 1.66f, .14f, .09f, .03f, PT_LAMP);
        b.cube(s * .9f, 1.35f, -1.83f, .08f, .05f, .03f, PT_REDLAMP);
        b.rod(v3(s * .7f, .8f, 1.6f), v3(s * .9f, .55f, 2.55f), .09f, .09f, 6, PT_SLATE);
    }
    b.cube(0, .48f, 2.68f, 2.35f, .36f, .07f, PT_METAL); // blade
    for (int s = -1; s <= 1; s += 2)
        b.box(v3(s * 2.5f, .48f, 2.86f), v3(.20f, 0, .2f), v3(0, .40f, 0), v3(-.04f, 0, .04f), PT_METAL);
    b.cube(0, .55f, -2.55f, 1.9f, .18f, .34f, PT_SLATE); // tiller and comb
    b.cube(0, .26f, -2.98f, 1.95f, .045f, .2f, PT_BLACK);
}
static void heliMesh(Mesh& m) {
    LifeB b{m};
    b.body({v3(0, 0, -1.6f), v3(0, -.05f, -.6f), v3(0, -.1f, .6f), v3(0, -.2f, 1.5f), v3(0, -.35f, 2.1f)}, {.45f, 1.0f, 1.05f, .8f, .2f}, 12, PT_RED);
    b.body({v3(0, -.05f, .9f), v3(0, -.05f, 1.6f), v3(0, -.2f, 2.05f)}, {.8f, .72f, .3f}, 10, PT_SLATE); // the glazing
    b.rod(v3(0, .15f, -1.4f), v3(0, .4f, -5.4f), .36f, .14f, 8, PT_RED);
    b.cube(0, .95f, -5.45f, .05f, .75f, .35f, PT_WHITE);
    b.cube(0, .35f, -4.6f, .9f, .04f, .22f, PT_RED);
    for (int s = -1; s <= 1; s += 2) {
        b.cube(s * 1.02f, -.05f, -.1f, .03f, .42f, .12f, PT_WHITE);
        b.cube(s * 1.03f, -.05f, -.1f, .03f, .12f, .42f, PT_WHITE);
        b.rod(v3(s * .95f, -1.55f, -1.2f), v3(s * .95f, -1.55f, 1.6f), .07f, .07f, 6, PT_SLATE);
        for (int z = -1; z <= 1; z += 2)
            b.rod(v3(s * .95f, -1.55f, z * .6f), v3(s * .55f, -.8f, z * .5f), .055f, .055f, 5, PT_SLATE);
    }
    b.rod(v3(0, .9f, 0), v3(0, 1.35f, 0), .14f, .1f, 8, PT_SLATE);
    b.begin();
    b.cube(0, 1.36f, 0, 5.2f, .025f, .15f, PT_BLACK);
    b.cube(0, 1.36f, 0, .15f, .025f, 5.2f, PT_BLACK);
    b.end(LA_ROTOR, 1.36f, 0);
    b.begin();
    b.cube(.22f, .9f, -5.45f, .02f, .95f, .08f, PT_BLACK);
    b.cube(.22f, .9f, -5.45f, .02f, .08f, .95f, PT_BLACK);
    b.end(LA_TAILROTOR, .9f, -5.45f);
    b.cube(0, -1.12f, .2f, .14f, .07f, .14f, PT_BEACON);
}
static void gliderMesh(Mesh& m) {
    LifeB b{m};
    const int cells = 18;
    V3 was[2];
    for (int i = 0; i <= cells; i++) { // an arched canopy, cell by cell
        const float u = (float)i / cells * 2 - 1, a = u * 1.05f, chord = 2.4f * std::sqrt(mx(.08f, 1 - u * u * .9f));
        const V3 c = v3(std::sin(a) * 5.6f, std::cos(a) * 3.6f + 2.2f, 0), f = c + v3(0, 0, chord * .5f), r = c - v3(0, .15f, chord * .5f);
        if (i) {
            const int col = i <= 3 || i > cells - 3 ? PT_GEAR : (i % 4 < 2 ? PT_COAT : PT_TROUSER + 4);
            b.tri(was[0], f, r, col);
            b.tri(was[0], r, was[1], col);
        }
        was[0] = f;
        was[1] = r;
        if (i % 3 == 0)
            b.rod(v3(0, 0, 0), c - v3(0, .08f, 0), .012f, .012f, 3, PT_SLATE);
    }
    b.cube(0, -.35f, 0, .22f, .34f, .26f, PT_COAT + 2);
    b.ball(v3(0, .14f, .04f), .14f, PT_WHITE);
    b.rod(v3(0, -.6f, .1f), v3(0, -.75f, .75f), .12f, .09f, 6, PT_BLACK);
}
static void balloonMesh(Mesh& m) {
    const int rings = 12, gores = 16;
    static const float R[rings + 1] = {1.1f, 2.0f, 3.1f, 4.3f, 5.5f, 6.5f, 7.15f, 7.4f, 7.2f, 6.55f, 5.35f, 3.6f, .1f};
    LifeB b{m};
    auto at = [&](int i, int j) {
        const float a = 2 * PI * j / gores;
        return v3(std::cos(a) * R[i], 3.2f + i * 1.22f - (i == rings ? .55f : 0), std::sin(a) * R[i]);
    };
    for (int i = 0; i < rings; i++)
        for (int j = 0; j < gores; j++) {
            const int col = i >= 5 && i <= 6 ? (int)PT_CREAM : (j % 2 ? (int)PT_COAT : (int)PT_GEAR);
            b.tri(at(i, j), at(i, j + 1), at(i + 1, j + 1), col);
            b.tri(at(i, j), at(i + 1, j + 1), at(i + 1, j), col);
        }
    b.cube(0, 0, 0, .8f, .6f, .8f, PT_TAN);
    b.cube(0, .62f, 0, .86f, .07f, .86f, PT_DARKFUR);
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
            b.rod(v3(sx * .76f, .6f, sz * .76f), v3(sx * .78f, 3.25f, sz * .78f), .03f, .03f, 4, PT_SLATE);
    b.cube(0, 2.2f, 0, .12f, .25f, .12f, PT_LAMP); // the burner
}
// the lift and the snow guns, which never move
static void staticMesh(Life& L) {
    Mesh& m = L.mesh[LM_STATIC];
    LifeB b{m, M_PAINT};
    auto chunk = [&](size_t from, V3 c, float r) { L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, r}); };
    const int n = (int)L.towers.size();
    std::vector<V3> normal((size_t)n);
    for (int i = 0; i < n; i++) {
        const V3 d = L.towers[(size_t)std::min(n - 1, i + 1)] - L.towers[(size_t)std::max(0, i - 1)];
        normal[(size_t)i] = norm(v3(d.z, 0, -d.x)); // to +x of a line heading +z
    }
    auto head = [&](int i) { return L.towers[(size_t)i] + UP * L.towerH[(size_t)i]; };
    std::vector<std::vector<V3>> span[2];
    for (int s = 0; s < 2; s++)
        for (int i = 0; i + 1 < n; i++) {
            std::vector<V3> c;
            const float side = s ? -2.7f : 2.7f;
            for (int k = 0; k <= 8; k++) {
                const float u = k / 8.f;
                c.push_back(mixv(head(i) + normal[(size_t)i] * side, head(i + 1) + normal[(size_t)i + 1] * side, u) - UP * (3.2f * u * (1 - u)));
            }
            span[s].push_back(c);
        }
    for (int i = 0; i + 1 < n; i++) {
        const size_t from = m.i.size();
        for (int s = 0; s < 2; s++)
            tube(m, span[s][(size_t)i], std::vector<float>(9, .05f), 4, M_PAINT, paint(PT_BLACK), 0, 1);
        if (i > 0) { // a tower: tapered mast, crossarm, wheel trains
            const V3 foot = L.towers[(size_t)i], top = head(i), x = normal[(size_t)i], f = norm(cross(x, UP));
            b.rod(foot - UP * 1.2f, top - UP * .35f, .42f, .24f, 8, PT_STEEL);
            b.rod(foot - UP * .6f, foot + UP * .25f, .75f, .62f, 8, PT_SLATE);
            b.box(top - UP * .42f, x * 3.1f, UP * .14f, f * .2f, PT_STEEL);
            for (int s = -1; s <= 1; s += 2) {
                const V3 w = top + x * (s * 2.7f);
                b.box(w - UP * .24f, x * .09f, UP * .07f, f * .95f, PT_SLATE);
                for (int k = -2; k <= 2; k++)
                    b.rod(w + f * (k * .4f) - UP * .17f - x * .08f, w + f * (k * .4f) - UP * .17f + x * .08f, .17f, .17f, 8, PT_BLACK);
                b.box(w + x * (s * .45f) - UP * .1f, x * .04f, UP * .35f, f * .04f, PT_YELLOW);
            }
            for (float y = 1.0f; y < L.towerH[(size_t)i] - 1; y += .55f) // the ladder
                b.box(foot + UP * y - f * .5f, x * .18f, UP * .02f, f * .02f, PT_SLATE);
            b.box(foot + UP * 2.3f - f * .46f, x * .28f, UP * .2f, f * .02f, PT_YELLOW);
        }
        const V3 mid = (head(i) + head(i + 1)) * .5f;
        chunk(from, mid - UP * 5, len(head(i + 1) - head(i)) * .5f + 12);
    }
    for (int e = 0; e < 2 && n > 1; e++) { // the stations
        const size_t from = m.i.size();
        const int i = e ? n - 1 : 0;
        const V3 g = L.towers[(size_t)i], top = head(i), x = normal[(size_t)i], f = norm(cross(x, UP)) * -1.f;
        const V3 out = dot(f, v3(0, 0, e ? 1.f : -1.f)) < 0 ? f * -1.f : f; // away from the line
        b.rod(top + UP * .1f, top + UP * .28f, 2.65f, 2.65f, 24, PT_YELLOW);  // the bull wheel
        b.rod(top + UP * .28f, top + UP * .9f, .25f, .25f, 8, PT_SLATE);
        for (int sx = -1; sx <= 1; sx += 2) {
            const V3 p = g + x * (sx * 4.0f) + out * 2.6f;
            b.rod(v3(p.x, g.y - 2.5f, p.z), v3(p.x, top.y + 1.0f, p.z), .2f, .2f, 8, PT_SLATE);
            b.rod(v3(p.x, top.y + 1.0f, p.z), top + x * (sx * 4.0f) - out * 1.5f + UP * 1.0f, .14f, .14f, 6, PT_SLATE);
        }
        b.box(top + out * .6f + UP * 1.55f, x * 4.4f, UP * .55f, out * 3.4f, PT_RED);
        b.box(top + out * .6f + UP * 1.35f, x * 4.42f, UP * .09f, out * 3.42f, PT_WHITE);
        b.box(top + out * .6f + UP * 2.28f, x * 4.55f, UP * .18f, out * 3.55f, PT_WHITE); // snow on the roof
        const V3 hut = g + x * 6.6f + out * 1.0f;                                         // the liftie's hut
        b.box(hut + UP * .6f, x * 1.3f, UP * 1.8f, out * 1.5f, PT_TAN);
        b.box(hut + UP * 2.55f, x * 1.6f, UP * .16f, out * 1.8f, PT_WHITE);
        b.box(hut + UP * .35f - out * 1.52f, x * .42f, UP * 1.0f, out * .03f, PT_SLATE); // its door
        b.box(hut + UP * 1.4f - x * 1.32f, x * .03f, UP * .42f, out * .7f, PT_LAMP);
        chunk(from, top, 12);
    }
    for (size_t i = 0; i < L.guns.size(); i++) { // snow guns: a leaning lance on a splayed foot
        const size_t from = m.i.size();
        const V3 g = L.guns[i], nozzle = g + UP * 2.6f;
        for (int k = 0; k < 3; k++)
            b.rod(g + v3(std::cos(k * 2.09f) * .7f, -.1f, std::sin(k * 2.09f) * .7f), g + UP * .9f, .05f, .05f, 5, PT_SLATE);
        b.rod(g + UP * .8f, nozzle, .09f, .09f, 6, PT_STEEL);
        b.box(nozzle, v3(.36f, 0, 0), v3(0, .36f, 0), v3(0, 0, .28f), PT_YELLOW);
        b.box(nozzle, v3(.28f, 0, 0), v3(0, .28f, 0), v3(0, 0, .30f), PT_BLACK);
        chunk(from, g + UP, 3);
    }
}

// ---------------------------------------------------------------- planning
static void planLife(World& W) {
    if (!W.life)
        W.life = std::make_shared<Life>();
    Life& L = *W.life;
    Rng R{lifeSeed() ^ 0x51f3u};
    const float zf = Z_FINISH;
    const bool pipe = CO.mode == MODE_PIPE;
    L.forested = CO.treeline > -500;
    L.windy = !L.forested ? 1.f : CO.treeline < 0 ? .5f : 0.f;
    float zm = zf * .5f, lo[2];
    for (int s = 0; s < 2; s++)
        lo[s] = W.H(W.xc(zm) + (s ? 260 : -260), zm);
    L.valley = lo[1] < lo[0] - 8 ? 1.f : -1.f;
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    auto free = [&](float x, float z, float pad) {
        return std::fabs(x - W.xc(z)) > W.hw(z) + 1.0f && std::fabs(x - liftX(L, z)) > 4 && sceneryClear(W, x, z, pad);
    };
    auto person = [&](float x, float z, float yaw, int m) {
        if (free(x, z, 1.1f))
            L.people.push_back({ground(x, z), yaw, R(), m});
    };
    // ---- watchers behind the nets, and someone from the patrol
    int patrols = 0;
    for (auto& net : W.nets) {
        for (size_t i = 3 + (size_t)(R() * 3); i + 1 < net.p.size() && L.people.size() < 70; i += 4 + (size_t)(R() * 5)) {
            const int n = R() < .5f ? 2 : 3;
            for (int k = 0; k < n; k++) {
                const float x = net.p[i].x + net.side * R.r(1.1f, 1.9f), z = net.p[i].z + (k - 1) * .75f + R.r(-.15f, .15f);
                person(x, z, std::atan2(-net.side, -R.r(.2f, .9f)), R() < .3f ? LM_BELL : LM_SPECT);
            }
        }
        if (patrols < 3 && net.p.size() > 2 && (patrols++, true))
            person(net.p[1].x + net.side * 1.4f, net.p[1].z - 1.2f, std::atan2(-net.side, -.6f), LM_PATROL);
    }
    // ---- and beside the kickers
    int big = -1;
    for (size_t i = 0; i < KICKS.size(); i++)
        if (big < 0 || KICKS[i].h > KICKS[(size_t)big].h)
            big = (int)i;
    for (size_t i = 0; i < KICKS.size() && L.people.size() < 110; i++) {
        const Kick& k = KICKS[i];
        const float side = R() < .5f ? -1.f : 1.f, z = k.z + R.r(1, 8);
        const float x = W.xc(z) + side * (W.hw(z) + R.r(1.8f, 3.2f));
        const int n = R() < .5f ? 2 : 3;
        for (int q = 0; q < n; q++)
            person(x + side * R.r(0, .5f), z + (q - 1) * .8f, std::atan2(-side, -.7f), R() < .35f ? LM_BELL : LM_SPECT);
    }
    { // the photographer crouches by the biggest jump, or the first drop
        const float kz = big >= 0 ? KICKS[(size_t)big].z + 9 : DROPS.empty() ? zf * .5f : DROPS[0].z + 8;
        for (int t = 0; t < 24; t++) {
            const float side = t & 1 ? -1.f : 1.f, z = kz + (t / 2) * 3.f, x = W.xc(z) + side * (W.hw(z) + 1.6f);
            if (free(x, z, 2.9f)) {
                person(x, z, std::atan2(-side, -1.2f), LM_PHOTO);
                break;
            }
        }
    }
    // ---- leisurely skiers well outside the run, wherever there is a clear strip
    if (!pipe)
        for (float z = 70; z < zf - 90 && L.skiers.size() < 6; z += R.r(45, 90)) {
            if (!L.skiers.empty() && z < L.skiers.back().z1 + 40)
                continue;
            for (int t = 0; t < 4; t++) {
                const float side = (t & 1 ? -1.f : 1.f) * (R() < .5f ? -1.f : 1.f), off = R.r(7.0f, 13.f), len = 60;
                bool ok = true;
                for (float q = z; q < z + len && ok; q += 2.5f) {
                    const float x = W.xc(q) + side * (W.hw(q) + off);
                    ok = free(x - 1.6f, q, 1.2f) && free(x + 1.6f, q, 1.2f) && std::fabs(W.H(x + 2, q) - W.H(x - 2, q)) < 3.5f;
                }
                if (ok) {
                    L.skiers.push_back({z, z + len, side, off, R(), z + R.r(0, 50)});
                    break;
                }
            }
        }
    // ---- wildlife: little and seldom
    const bool high = CO.treeline < 0;
    for (float z = R.r(70, 120); z < zf - 70 && L.animals.size() < 44; z += R.r(75, 150)) {
        const float q = R();
        const int kind = q < .34f ? Life::HARE : q < .46f ? Life::FOX : high && q < .72f ? Life::IBEX : Life::CHAMOIS;
        const int n = kind == Life::HARE ? 1 + (int)(R() * 1.9f) : kind == Life::FOX ? 1 : 3 + (int)(R() * 2.9f);
        float side = R() < .5f ? -1.f : 1.f;
        for (int t = 0; t < 6; t++, side = -side) {
            const float x = W.xc(z) + side * (W.hw(z) + R.r(3.5f, 11.f));
            if (!free(x, z, 1.8f) || std::fabs(W.H(x + 2, z) - W.H(x - 2, z)) > 4)
                continue;
            for (int i = 0; i < n; i++) {
                const float ax = x + side * R.r(0, 4) + (i ? R.r(-1.5f, 1.5f) : 0), az = z + (i ? R.r(-4, 4) : 0);
                if (!free(ax, az, 1.4f))
                    continue;
                Life::Animal a{};
                a.kind = kind;
                a.home = ground(ax, az);
                a.homeYaw = R.r(0, 6.283f);
                a.seed = R();
                a.p = a.home;
                a.yaw = a.homeYaw;
                L.animals.push_back(a);
            }
            break;
        }
    }
    // ---- birds: choughs in small flocks
    for (int i = 0; i < 4; i++) {
        const float z = zf * (.06f + .25f * i) + R.r(-30, 30), x = W.xc(z) + R.r(-35, 35);
        L.flocks.push_back({v3(x, W.H(W.xc(z), z) + R.r(17, 34), z), R.r(14, 30), R.r(.24f, .42f) * (R() < .5f ? -1 : 1), R(), 5 + (int)(R() * 4.9f)});
    }
    // ---- a groomer: working, or parked with its beacon turning
    for (int g = 0; g < (zf > 1600 ? 2 : 1); g++) {
        const float want = pipe ? zf * .3f : zf * (g ? .66f : .2f);
        for (int t = 0; t < 70; t++) {
            const float side = (t & 1 ? -1.f : 1.f), z = want + (t / 2) * 9.f;
            float d = W.hw(z) + 8;
            for (auto& p : PIPES)
                if (z > p.z0 - 20 && z < p.z1 + 20)
                    d = mx(d, p.lip() + 9);
            const float x = W.xc(z) + side * d;
            const float pad = t < 24 ? 4.2f : 3.2f, run = g == 0 && !pipe ? 12.f : 3.f;
            bool lane = true;
            for (float q = -run; q <= run && lane; q += 3)
                lane = free(x + W.xc(z + q) - W.xc(z), z + q, pad);
            if (lane && std::fabs(W.H(x + 2.5f, z) - W.H(x - 2.5f, z)) < (t < 24 ? 2.6f : 3.8f)) {
                bool room = true;
                for (auto& a : L.animals)
                    room &= std::hypot(a.home.x - x, a.home.z - z) > 8;
                for (auto& p : L.people)
                    room &= std::hypot(p.p.x - x, p.p.z - z) > 6;
                for (auto& q : L.skiers)
                    room &= !(q.side == side && z > q.z0 - 10 && z < q.z1 + 10);
                if (room) {
                    L.groomers.push_back({z, x, side, g == 0 && !pipe ? 10.f : 0.f, R()});
                    break;
                }
            }
        }
    }
    // ---- snow guns on the gentle and the park courses
    if (CO.level == "Easy" || CO.mode == MODE_PARK)
        for (float z = 110; z < zf - 120 && L.guns.size() < 8; z += R.r(70, 130)) {
            const float side = L.liftSide > 0 ? -1.f : 1.f, x = W.xc(z) + side * (W.hw(z) + 3.6f);
            if (free(x, z, 1.0f))
                L.guns.push_back(ground(x, z));
        }
    for (auto& h : CO.houses) {
        const float yw = h.yaw * PI / 180, x = W.xc(h.z) + h.dx;
        const V3 r = rightOf(yw) * (h.w * .22f), c = v3(x + r.x, 0, h.z + r.z);
        L.chimneys.push_back(v3(c.x, W.H(x, h.z) + h.h + h.w * .24f + .6f, c.z));
    }
    // ---- where the wind lifts snow: lips, and the crests either side
    for (auto& d : DROPS)
        for (int i = -2; i <= 2; i++)
            L.ridges.push_back(ground(W.xc(d.z) + i * W.hw(d.z) * .42f, d.z - .3f));
    for (float z = 60; z < zf; z += 85)
        for (int s = -1; s <= 1; s += 2) {
            float best = 0, bx = 0;
            for (float d = 14; d < 70; d += 4) { // a convex edge
                const float x = W.xc(z) + s * d, c = W.H(x, z) - .5f * (W.H(x - 5, z) + W.H(x + 5, z));
                if (c > best)
                    best = c, bx = x;
            }
            if (best > (L.windy > 0 ? .5f : 1.4f))
                L.ridges.push_back(ground(bx, z));
        }

    staticMesh(L);
    chairMesh(L.mesh[LM_CHAIR0], 0, false);
    chairMesh(L.mesh[LM_CHAIR1], 1, false);
    chairMesh(L.mesh[LM_CHAIR2], 2, false);
    chairMesh(L.mesh[LM_CHAIR3], 3, false);
    chairMesh(L.mesh[LM_CHAIRFAR], 2, true);
    for (int k = 0; k < 5; k++)
        personMesh(L.mesh[LM_SPECT + k], k);
    for (int k = 0; k < 4; k++)
        beastMesh(L.mesh[LM_HARE + k], k);
    birdMesh(L.mesh[LM_BIRD], false);
    birdMesh(L.mesh[LM_EAGLE], true);
    groomerMesh(L.mesh[LM_GROOMER]);
    heliMesh(L.mesh[LM_HELI]);
    gliderMesh(L.mesh[LM_GLIDER]);
    balloonMesh(L.mesh[LM_BALLOON]);
    // the cable the chairs ride: from the bottom station up one side, round the top wheel, down the other and round again
    if (L.towers.size() > 1) {
        const int n = (int)L.towers.size();
        auto ahead = [&](int i) { // along the line, down the hill
            const V3 d = L.towers[(size_t)std::min(n - 1, i + 1)] - L.towers[(size_t)std::max(0, i - 1)];
            return norm(v3(d.x, 0, d.z));
        };
        auto side = [&](int i) { return v3(ahead(i).z, 0, -ahead(i).x) * 2.7f; };
        auto head = [&](int i) { return L.towers[(size_t)i] + UP * L.towerH[(size_t)i]; };
        auto run = [&](int i, float s, float u) {
            return mixv(head(i) + side(i) * s, head(i + 1) + side(i + 1) * s, u) - UP * (3.2f * u * (1 - u));
        };
        auto wheel = [&](int i, V3 from, V3 ahead) { // half a turn from 'from' round to the other side
            for (int k = 1; k < 12; k++) {
                const float a = PI * k / 12;
                L.loop.push_back(head(i) + from * std::cos(a) + ahead * (std::sin(a) * 2.7f));
            }
        };
        for (int i = n - 2; i >= 0; i--)
            for (int k = 8; k > 0; k--)
                L.loop.push_back(run(i, 1, k / 8.f));
        L.loop.push_back(run(0, 1, 0));
        wheel(0, side(0), ahead(0) * -1.f);
        for (int i = 0; i < n - 1; i++)
            for (int k = 0; k < 8; k++)
                L.loop.push_back(run(i, -1, k / 8.f));
        L.loop.push_back(run(n - 2, -1, 1));
        wheel(n - 1, side(n - 1) * -1.f, ahead(n - 1));
        L.loop.push_back(L.loop.front());
        L.loopS.push_back(0);
        for (size_t i = 1; i < L.loop.size(); i++)
            L.loopS.push_back(L.loopS.back() + len(L.loop[i] - L.loop[i - 1]));
    }
}

// ---------------------------------------------------------------- every frame
static const float CHAIR_GAP = 18, CHAIR_SPEED = 2.5f;
static LInst lifeInst(const LifePose& c, const LifePose& w, float scale, float seed) {
    return {{c.p.x, c.p.y, c.p.z, scale},
            {c.yaw, c.pitch, c.roll, c.phase},
            {c.amp, c.pose, w.pose, w.amp},
            {w.p.x, w.p.y, w.p.z, w.yaw},
            {w.pitch, w.roll, w.phase, seed}};
}
template <class Seen> void Life::update(const World& W, V3 eye, V3 right, V3 player, float speed, double now, Seen seen) {
    float dt = last < 0 ? 0 : (float)(now - last);
    const bool jump = dt < 0 || dt > .25f;
    if (jump)
        dt = 0;
    const double was = dt > 0 ? last : now;
    last = now;
    if (player.z < lastZ - 30) { // a fresh start: everyone back where they were
        for (auto& a : animals)
            a.p = a.home, a.yaw = a.homeYaw, a.state = 0, a.fled = 0, a.gait = 0, a.was = {};
        for (auto& s : skiers)
            s.was = {};
    }
    lastZ = player.z;
    for (auto& d : draw)
        d.clear();
    puffs.clear();
    visible.clear();
    sounds = LifeSounds();
    lamp = {0, 0, 0, 0};
    const float t = (float)std::fmod(now, 3600), tw = t - (float)(now - was);
    auto away = [&](V3 p) { return len(p - eye); };
    auto hear = [&](LifeSound& s, V3 p) {
        const float d = away(p);
        if (d < s.dist)
            s = {d, std::max(-1.f, std::min(1.f, dot(p - eye, right) / mx(1.f, d)))};
    };
    auto put = [&](int m, const LifePose& c, LifePose w, float seed, float scale, float rad, float far) {
        if (jump || w.p.x == 0)
            w = c;
        if (away(c.p) < far && seen(c.p + UP * (rad * .5f), rad))
            draw[m].push_back(lifeInst(c, w, scale, seed));
    };
    auto puff = [&](V3 p, float r, float a, float spin, float far = 130) {
        if (puffs.size() < 340 && a > .01f && away(p) < far && seen(p, r + .5f))
            puffs.push_back({p, r, a, spin});
    };
    auto h01 = [](uint a) { return u01(hashu(a)); };
    for (size_t i = 0; i < chunks.size(); i++)
        if (away(chunks[i].c) < 1100 + chunks[i].r && seen(chunks[i].c, chunks[i].r))
            visible.push_back((uint32_t)i);

    // ---- chairs
    if (!loopS.empty()) {
        const float total = loopS.back(), travel = (float)std::fmod(now * CHAIR_SPEED, total), back = (float)(now - was) * CHAIR_SPEED;
        const int n = std::max(1, (int)(total / CHAIR_GAP));
        const float gap = total / n;
        for (int i = 0; i < n; i++) {
            const float s = i * gap + travel;
            const V3 p = chairAt(s);
            const float d = away(p);
            if (d > 650 || !seen(p - UP * 2.4f, 2.6f))
                continue;
            auto pose = [&](float at, float time) {
                const V3 q = chairAt(at), f = chairAt(at + .6f) - chairAt(at - .6f);
                return LifePose{q, std::atan2(f.x, f.z), .030f * std::sin(time * 1.15f + i * 2.1f), .026f * std::sin(time * 1.4f + i), 0, 0, 0};
            };
            const bool up = std::fmod(s, total) < total * .5f;
            const float q = h01((uint)i * 31u + 7u);
            const int load = up ? (q < .22f ? 0 : q < .42f ? 1 : q < .74f ? 2 : 3) : (q < .84f ? 0 : q < .94f ? 1 : 2);
            const LifePose c = pose(s, t);
            draw[d > 140 ? (load ? LM_CHAIRFAR : LM_CHAIR0) : LM_CHAIR0 + load].push_back(
                lifeInst(c, jump ? c : pose(s - back, tw), 1, h01((uint)i * 97u + 3u)));
        }
        hear(sounds.lift, towers.front() + UP * 4);
        hear(sounds.lift, towers.back() + UP * 4);
    }
    // ---- animals
    for (auto& a : animals) {
        const float dx = a.p.x - player.x, dz = a.p.z - player.z, d = std::hypot(dx, dz);
        const float flee = 27 + std::min(13.f, speed * .55f);
        if (a.state < 2 && d < flee && dz > -12 && dt > 0)
            a.state = 2, a.fled = 0;
        else if (a.state == 0 && d < flee + 22)
            a.state = 1;
        else if (a.state == 1 && d > flee + 30)
            a.state = 0;
        const float out = a.p.x > W.xc(a.p.z) ? 1.f : -1.f;
        float v = 0, pose = 0;
        if (a.state == 0) { // grazing, with a look round now and then
            const float c = std::fmod(t * .16f + a.seed * 7, 1.f);
            pose = c < .62f ? (a.kind == FOX ? .5f : .95f) : -.05f;
        } else if (a.state == 1) {
            pose = -.12f;
            const float want = std::atan2(-dx, -dz);
            if (a.seed < .6f)
                a.yaw += wrapA(want - a.yaw) * std::min(1.f, dt * 1.6f);
        } else {
            v = (a.kind == HARE ? 9.5f : a.kind == FOX ? 8.0f : 7.0f) * sat(1.2f - a.fled / 45);
            float want = std::atan2(out * 1.3f + dx / mx(1.f, d) * .7f, dz / mx(1.f, d) + (a.seed - .5f) * .8f);
            if (a.kind == HARE) // jinking
                want += .5f * std::sin(a.fled * .55f + a.seed * 6);
            a.yaw += wrapA(want - a.yaw) * std::min(1.f, dt * 7);
            pose = .12f;
            V3 q = a.p + headOf(a.yaw) * (v * dt);
            const float c = W.xc(q.z), inner = W.hw(q.z) + 2.5f, off = (q.x - c) * out;
            q.x = c + out * std::max(inner, std::min(inner + 40, off));
            a.p = q;
            a.fled += v * dt;
            if (a.fled > 42 || v < 1.2f)
                a.state = 1;
        }
        a.gait += ((v > 1 ? 1.f : 0.f) - a.gait) * std::min(1.f, dt * 8);
        a.head += (pose - a.head) * std::min(1.f, dt * 3.5f);
        const float rate = a.kind == HARE ? 17.f : a.kind == FOX ? 15.f : 11.f;
        a.phase = std::fmod(a.phase + dt * rate * a.gait, 2 * PI * 64);
        a.p.y = W.H(a.p.x, a.p.z);
        const float hop = std::fabs(std::sin(a.phase * .5f)) * a.gait;
        const float breathe = .004f * std::sin(t * 2.2f + a.seed * 9);
        LifePose c{a.p + UP * (hop * (a.kind == HARE ? .34f : a.kind == FOX ? .14f : .30f) + breathe), a.yaw,
                   std::cos(a.phase * .5f) * (std::sin(a.phase * .5f) > 0 ? .22f : -.22f) * a.gait, 0, a.phase, .85f * a.gait, a.head};
        const float scale = (a.kind == HARE ? 1.15f : a.kind == FOX ? 1.1f : 1.0f) * (.88f + .24f * a.seed);
        put(LM_HARE + a.kind, c, a.was, a.seed, scale, 1.3f, 260);
        a.was = c;
        if (a.gait > .5f) { // snow kicked up behind
            const V3 b = a.p - headOf(a.yaw) * .4f;
            for (int k = 0; k < 4; k++) {
                const float age = std::fmod(t * 2.6f + k * .25f + a.seed, 1.f);
                puff(b - headOf(a.yaw) * (age * 1.6f) + UP * (.12f + .4f * age - .3f * age * age), .12f + .38f * age, .65f * (1 - age) * a.gait, k * 1.7f);
            }
        }
    }
    // ---- people
    for (auto& p : people) {
        const float dx = player.x - p.p.x, dz = player.z - p.p.z, d = std::hypot(dx, dz);
        if (d > 300 && away(p.p) > 320)
            continue;
        p.cheer += ((d < 38 && dz < 12 ? 1.f : 0.f) - p.cheer) * std::min(1.f, dt * (d < 38 ? 5.f : 1.2f));
        const float want = d < 55 ? wrapA(std::atan2(dx, dz) - p.yaw) : 0;
        p.turn += (std::max(-1.1f, std::min(1.1f, want)) - p.turn) * std::min(1.f, dt * 4);
        const float ph = p.seed * 6.283f, sway = std::sin(t * 1.3f + ph);
        LifePose c{p.p, p.yaw + p.turn * (p.mesh == LM_PHOTO ? 1.f : .85f), 0, .012f * sway, 0, 0, 0};
        if (p.mesh == LM_SPECT || p.mesh == LM_BELL) {
            c.pose = -(.10f + .06f * sway) * (1 - p.cheer) - (2.55f + .35f * std::sin(t * 9 + ph)) * p.cheer;
            if (p.mesh == LM_BELL && p.cheer < .5f && std::sin(t * .8f + ph) > .4f) // ringing it while they wait
                c.pose = -.9f - .35f * std::sin(t * 12);
            c.p.y += std::fabs(std::sin(t * 7.5f + ph)) * .12f * p.cheer * (p.seed > .5f ? 1.f : 0.f);
        } else if (p.mesh == LM_PATROL)
            c.pose = -.06f - (d < 30 && dz < 8 ? .9f : 0.f) * p.cheer;
        put(p.mesh, c, p.was, p.seed, .93f + .14f * p.seed, 1.4f, 300);
        p.was = c;
    }
    // ---- leisure skiers
    for (auto& s : skiers) {
        const float v = 4.2f + 2 * s.seed;
        auto at = [&](float z) {
            const float x = W.xc(z) + s.side * (W.hw(z) + s.off) + 1.6f * std::sin(z / 6.5f + s.seed * 7);
            return v3(x, W.H(x, z) + .02f, z);
        };
        V3 here = at(s.z);
        if (s.z >= s.z1 && away(here) > 150 && !seen(here + UP, 2))
            s.z = s.z0, s.was = {};
        const bool going = s.z < s.z1;
        if (going)
            s.z += v * dt * mn(1.f, (s.z1 - s.z) / 8 + .1f);
        here = at(s.z);
        const V3 f = at(s.z + 1) - here;
        const float turn = going ? std::cos(s.z / 6.5f + s.seed * 7) : 0;
        LifePose c{here, std::atan2(f.x, f.z), std::atan2(f.y, std::hypot(f.x, f.z)), .34f * std::sin(s.z / 6.5f + s.seed * 7) * (going ? 1.f : 0.f), 0, 0, .12f * turn};
        put(LM_SKIER, c, s.was, s.seed, 1, 1.6f, 320);
        s.was = c;
        if (going && std::fabs(turn) < .7f)
            for (int k = 0; k < 4; k++) {
                const float age = std::fmod(t * 1.8f + k * .25f + s.seed, 1.f);
                puff(at(s.z - .5f - age * v * .5f) + UP * (.15f + .25f * age), .18f + .5f * age, .4f * (1 - age), k * 2.3f);
            }
    }
    // ---- birds
    auto wing = [](float time, float seed, float often) { // flapping in bursts, gliding between
        return sat(std::sin(time * often + seed * 17) * 2.2f);
    };
    for (size_t f = 0; f < flocks.size(); f++) {
        const Flock& k = flocks[f];
        if (away(k.c) > 420)
            continue;
        for (int i = 0; i < k.n; i++) {
            const float s = h01((uint)(f * 41 + i) + 5u), s2 = h01((uint)(f * 43 + i) + 9u);
            auto at = [&](float time) {
                const float a = time * k.speed + k.seed * 6 + i * .38f + s * .8f, r = k.rad * (.7f + .5f * s2) + 3 * std::sin(time * .31f + s * 9);
                return k.c + v3(std::cos(a) * r, std::sin(time * .7f + s * 6) * 2.4f + (s2 - .5f) * 7, std::sin(a) * r);
            };
            auto pose = [&](float time) {
                const V3 p = at(time), v = at(time + .1f) - p;
                const float flap = wing(time, s, 1.1f);
                return LifePose{p, std::atan2(v.x, v.z), std::atan2(v.y, std::hypot(v.x, v.z)), k.speed > 0 ? .35f : -.35f,
                                std::fmod(time * (10 + 3 * s), 2 * PI), .75f * flap, .16f * (1 - flap)};
            };
            const LifePose c = pose(t);
            put(LM_BIRD, c, pose(tw), s, 1.15f, 1.2f, 420);
            if (i == 0) {
                seenAt.bird = c.p;
                hear(sounds.birds, c.p);
            }
        }
    }
    { // the eagle, high over the middle of the run, wherever you are
        const float zc = Z_FINISH * .45f;
        auto pose = [&](float time) {
            const float a = time * .075f;
            const V3 p = v3(W.xc(zc) + 90 * std::cos(a) + 20 * valley, W.H(W.xc(zc), zc) + 105 + 6 * std::sin(time * .11f), player.z * .6f + 100 + 90 * std::sin(a));
            return LifePose{p, std::atan2(-std::sin(a), std::cos(a)), 0, .2f, std::fmod(time * 4.5f, 2 * PI), .5f * sat(std::sin(time * .23f) * 4 - 3), .12f};
        };
        const LifePose c = pose(t);
        put(LM_EAGLE, c, pose(tw), .5f, 1.25f, 3, 900);
        seenAt.eagle = c.p;
    }
    // ---- the groomer
    for (size_t i = 0; i < groomers.size(); i++) {
        const Groomer& g = groomers[i];
        auto pose = [&](float time) {
            const float c = time * .16f + g.seed * 6, z = g.z + g.travel * std::sin(c);
            const float x = g.x + (W.xc(z) - W.xc(g.z)), slope = std::atan2(W.H(x, z + 2) - W.H(x, z - 2), 4.f);
            const float roll = std::atan2(W.H(x + 1.4f, z) - W.H(x - 1.4f, z), 2.8f);
            const float y = .25f * (W.H(x + 1.3f, z + 1.6f) + W.H(x - 1.3f, z + 1.6f) + W.H(x + 1.3f, z - 1.6f) + W.H(x - 1.3f, z - 1.6f));
            return LifePose{v3(x, y - .06f, z), 0, slope, roll, 0, 0, 0};
        };
        const LifePose c = pose(t);
        put(LM_GROOMER, c, pose(tw), g.seed, 1, 4, 650);
        hear(sounds.groomer, c.p);
        if (CO.light >= 2 && away(c.p) < 170) {
            const float k = CO.light == 3 ? 1.f : .5f;
            const float x = c.p.x, z = c.p.z + 2.4f;
            lamp = {x, z, 0, k};
        }
    }
    // ---- things in the air
    const float zc = std::max(150.f, std::min(Z_FINISH - 150, player.z + 260));
    if (CO.light != 3) {
        for (int i = 0; i < (CO.light == 2 ? 1 : 2); i++) { // paragliders, wheeling slowly over the valley
            const float z0 = Z_FINISH * (i ? .72f : .3f) + 120, base = W.H(W.xc(z0), z0);
            auto pose = [&](float time) {
                const float a = time * (i ? -.085f : .07f) + i * 2.4f;
                const V3 p = v3(W.xc(z0) + valley * (105 + i * 60) + 55 * std::cos(a), base + 38 + i * 22 + 5 * std::sin(time * .17f + i), z0 + 55 * std::sin(a));
                return LifePose{p, std::atan2(-std::sin(a) * (i ? -1.f : 1.f), std::cos(a) * (i ? -1.f : 1.f)), 0, i ? .2f : -.2f, 0, 0, 0};
            };
            const LifePose c = pose(t);
            put(LM_GLIDER, c, pose(tw), .13f + .41f * i, 1, 9, 900);
            if (i == 0)
                seenAt.glider = c.p;
        }
        const float z0 = Z_FINISH * .55f + 260, base = W.H(W.xc(z0), z0);
        auto pose = [&](float time) {
            return LifePose{v3(W.xc(z0) + valley * 240 + 40 * std::sin(time * .011f), base + 70 + 9 * std::sin(time * .05f), z0 + 60 * std::sin(time * .017f)),
                            time * .02f, 0, 0, 0, 0, 0};
        };
        const LifePose c = pose(t);
        put(LM_BALLOON, c, pose(tw), .77f, 1.3f, 16, 1400);
        seenAt.balloon = c.p;
    }
    { // the rescue helicopter: across the valley every minute and a half or so
        const double period = 95, k = std::floor((now + 70) / period);
        if (k != heliAt)
            heliAt = k, heliZ = zc + 120;
        const float u = (float)((now + 70) - k * period) / 24;
        if (u < 1) {
            const float base = W.H(W.xc(heliZ), heliZ);
            auto pose = [&](float q, float time) {
                const V3 p = v3(W.xc(heliZ) - 420 + 840 * q + valley * 60, base + 62 + 8 * std::sin(q * 5), heliZ + 90 - 110 * q);
                return LifePose{p, std::atan2(840.f, -110.f), -.09f, 0, std::fmod(time * 31, 2 * PI), 0, 0};
            };
            const LifePose c = pose(u, t);
            put(LM_HELI, c, pose(u - (float)(now - was) / 24, tw), .4f, 1, 9, 900);
            seenAt.heli = c.p;
            hear(sounds.heli, c.p);
        }
    }
    // ---- snow and smoke that stirs
    const V3 wind = v3(1, 0, .35f);
    for (size_t i = 0; i < chimneys.size(); i++)
        for (int k = 0; k < 6; k++) {
            const float age = std::fmod(t + k * .9f + i * .37f, 5.4f);
            puff(chimneys[i] + UP * (age * .75f) + wind * (age * age * .11f), .24f + age * .28f, .34f * (1 - age / 5.4f) * ss(0, .4f, age), k + i * 1.3f, 190);
        }
    for (size_t i = 0; i < guns.size(); i++) // a plume of new snow, thrown downwind
        for (int k = 0; k < 16; k++) {
            const float age = std::fmod(t * .9f + k * .1125f + i * .23f, 1.8f);
            const V3 aim = v3(guns[i].x > W.xc(guns[i].z) ? -1.f : 1.f, 0, .45f);
            puff(guns[i] + UP * 2.6f + aim * (age * 6.5f) + UP * (age * 1.9f - age * age * 1.7f) +
                     v3(0, (h01(k * 7u + 1u) - .5f) * age, (h01(k * 13u + 2u) - .5f) * age * 1.6f),
                 .16f + age * .75f, .55f * (1 - age / 1.8f), k * 1.9f, 180);
        }
    for (size_t i = 0; i < ridges.size(); i++) { // spindrift off lips and crests, in gusts
        const V3 r = ridges[i];
        if (std::fabs(r.z - eye.z) > 150)
            continue;
        const float g = std::sin(t * .55f + i * 1.7f) * .5f + std::sin(t * .23f + i * .9f) * .5f, gust = sat(g + .15f + .5f * windy);
        for (int k = 0; k < 6; k++) {
            const float age = std::fmod(t * .7f + k / 6.f + i * .13f, 1.f);
            puff(r + wind * (age * 6) + UP * (.2f + 1.5f * age - .7f * age * age) + v3(0, 0, (h01((uint)(i * 9 + k)) - .5f) * 3), .25f + 1.1f * age,
                 .30f * gust * (1 - age) * ss(0, .15f, age), k + i * .7f, 150);
        }
    }
    if (windy > 0) // snow snaking along the ground
        for (int k = 0; k < 44; k++) {
            const float cell = 46, s = h01(k * 29u + 11u), q = h01(k * 53u + 7u), v = 4 + 4 * s;
            float x = s * cell + t * v, z = q * cell + t * v * .3f;
            x = eye.x + std::fmod(std::fmod(x - eye.x, cell) + cell, cell) - cell * .5f;
            z = eye.z + std::fmod(std::fmod(z - eye.z, cell) + cell, cell) - cell * .5f + 8;
            const float edge = 1 - ss(cell * .3f, cell * .5f, mx(std::fabs(x - eye.x), std::fabs(z - eye.z - 8)));
            const float a = .26f * windy * edge * sat(std::sin(t * .9f + q * 30) + .35f);
            if (a > .01f)
                for (int j = 0; j < 3; j++)
                    puff(v3(x - j * .7f, W.H(x - j * .7f, z) + .10f + .05f * j, z - j * .2f), .34f - .07f * j, a * (1 - .25f * j), q * 9 + j, 40);
        }
    // ---- snow sliding off the boughs near the rider
    const std::vector<Tree>& trees = W.nearT;
    if (now > nextFall && !trees.empty()) {
        nextFall = now + .7 + 1.6 * h01((uint)(++fallN) * 77u);
        for (int tries = 0; tries < 90; tries++) {
            treeAt = (treeAt + 1 + hashu((uint)(fallN * 131 + tries)) % 97) % trees.size();
            const Tree& tr = trees[treeAt];
            const float dz = tr.z - player.z;
            if (tr.var < 4 && dz > 8 && dz < 55 && std::fabs(tr.x - player.x) < 24 && seen(v3(tr.x, tr.y + tr.H * .5f, tr.z), 2)) {
                Fall& f = falls[fallN % 5];
                const float a = h01((uint)fallN * 3u) * 6.283f, out = TREE_W[tr.var] * tr.s * .55f;
                f.p = v3(tr.x + std::cos(a) * out, tr.y + tr.H * (.45f + .3f * h01((uint)fallN * 5u)), tr.z + std::sin(a) * out);
                f.t = now;
                f.seed = h01((uint)fallN * 11u);
                break;
            }
        }
    }
    for (auto& f : falls) {
        const float since = (float)(now - f.t);
        if (since < 0 || since > 3.2f)
            continue;
        seenAt.fall = f.p;
        for (int k = 0; k < 18; k++) {
            const float a = since - k * .045f, s = h01((uint)(k * 17) + (uint)(f.seed * 9999)), s2 = h01((uint)(k * 23) + (uint)(f.seed * 7777));
            if (a < 0 || a > 2.3f)
                continue;
            const float drop = std::min(a * a * 2.4f + a * .4f, a * 3.4f);
            puff(f.p + v3((s - .5f) * (.5f + a * .9f) + a * .35f, -drop * (.7f + .3f * s2), (s2 - .5f) * (.5f + a * .9f)),
                 .10f + .52f * a * (.5f + .5f * s), .6f * (1 - a / 2.3f), k * 2.1f, 90);
        }
    }
}

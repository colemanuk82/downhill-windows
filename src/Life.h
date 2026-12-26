// DOWNHILL - life on the mountain: a chairlift, wildlife, people, machines, things in the air and snow that stirs on its own.
// planLift() runs before the colliders are made (it clears the timber under the line), planLife() once the scenery is planned; both are
// deterministic from the course. update() poses everything that moves and feeds the renderer each frame. None of it can be hit.
// Included by World.h after Scenery.h.
#pragma once
#include <memory>

enum LifeMesh {
    LM_STATIC, // lift towers, cables, stations and snow guns: world space, drawn by chunks
    LM_CHAIR0, LM_CHAIR1, LM_CHAIR2, LM_CHAIR3, LM_CHAIRFAR,
    LM_SPECT, LM_WAVE, LM_CLAP, LM_BELL, LM_PHONE, LM_FLAGFAN, LM_FAN, // six close up, one for all of them far off
    LM_PATROL, LM_PHOTO, LM_SKIER,
    LM_LAMPOFF, LM_LAMPRED, LM_LAMPGREEN, LM_WAND, LM_SEG, LM_CONFETTI,
    LM_HARE, LM_FOX, LM_CHAMOIS, LM_IBEX,
    LM_BIRD, LM_EAGLE,
    LM_GROOMER, LM_HELI, LM_GLIDER, LM_BALLOON,
    LM_DRONE, LM_DRONEROT, LM_DRONECAM, // the camera drones of an open mountain (Air.h)
    LM_RIDER0, LM_RIDER1, LM_RIDER2, LM_RIDER3, LM_RIDER4, LM_RIDER5, // Company.h: skiers 0..2, boarders 3..5, one jacket each
    LM_DRONELAMPRED, LM_DRONELAMPGREEN, LM_SNOWMO, LM_HELI2, LM_HELIDISC, LM_HELILIGHT, // and their lamps, the snowmobiles and the machines of Air.h
    LM_HELIPARK, // the rotors of the helicopter that stands (its body is in LM_STATIC)
    LM_SLED, LM_SIT0, LM_SIT1, LM_SIT2,                                // Company.h: a rescue sled and people sitting in the snow, set down
    LM_FARFOLK0, LM_FARFOLK1, LM_FARFOLK2,                             // the far crowd of an open mountain: three jackets, past 30 m
    LM_FLAREFAN,                                                       // a spectator holding a flare (Night.h)
    LM_PARCEL0, LM_PARCEL1, LM_PARCEL2, LM_RING, LM_PADLIT, LM_PADDIM, LM_SNOWBALL, LM_GUM, LM_SLICK, LM_SHEENV, LM_SHEENT, LM_WOLF, LM_STAR, // ItemMesh.h
    LM_N
};
// how a vertex moves about its pivot: lifeV in Shaders.metal
enum { LA_NONE, LA_WING, LA_TIP, LA_LEG_A, LA_LEG_B, LA_HEAD, LA_ARM, LA_ROTOR, LA_TAILROTOR, LA_SIDE };
struct LifePose {
    V3 p;
    float yaw, pitch, roll, phase, amp, pose;
};
struct LifeChunk {
    uint32_t first, count;
    V3 c;
    float r;
    float far_ = 1100; // not drawn past this
};
struct LifePuff {
    V3 p;
    float r, a, spin;
    float dye = 0, hot = 0; // coloured smoke: red, green and blue packed in bytes (0 is snow), and how much its flare lights it
};
struct LifeSound {
    float dist = 1e9f, pan = 0; // metres from the camera; -1 left, +1 right
};
struct LifeSounds {
    LifeSound lift, birds, heli, groomer, drone, snowmobile; // snowmobile: left unset, it is silent
    float bang = 0, bangSide = 0, whistle = 0, whistleSide = 0; // a firework heard this frame: how loud 0..1, and where
};
// A spot of light in the air, drawn over the scene (glowV in Shaders.metal): a lamp's glass, a flare, a spark, a shaft in snowfall
struct LifeGlow {
    float x, y, z, r;          // where, and its radius in metres
    float cr, cg, cb, shape;   // colour as it should look after the hour's grade; 0 a point, 1 a soft halo, 2 a streak, 3 a shaft
    float dx, dy, dz, r1;      // the far end of a streak or a shaft, from the near one, and its radius there
};
struct AirPlan; // Air.h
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
        float size = 1;
        bool fin = false; // part of the crowd at the finish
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
    struct Rider { // another boarder or skier on a run of an open face (Company.h): seen, never hit
        int run = 0, kind = 0, suit = 0; // kind 0 skier, 1 boarder; suit picks one of three jackets
        float z = 0, v = 0, sp = 0, base = 0, amp = 0, period = 30, phase = 0, seed = 0, shove = 0, stopT = 0, nextStop = 0, cool = 0;
        float wob = 0, knockT = 0; // off balance after a knock (seconds left), and no second knock until knockT runs out
        int role = 0, pair = 0, n = 0; // Company.h: what he plays (CR_*), the pair he belongs to, how many times he has been set down
        bool stand = false, placed = false;
        LifePose was{};
    };
    struct Groomer {
        float z, x, side, travel, seed;
    };
    struct Fall { // a bough letting go of its snow
        V3 p;
        double t = -1e9;
        float seed = 0;
    };
    // A light that stands where it is put: a floodlight's head, a lantern over a door, a window's spill. Anyone may add one while
    // the course is planned; they are lit at dusk and by night only, and the renderer takes the nearest few each frame (Night.h).
    struct Lamp {
        V3 p;           // where the light leaves from: clear of the wall or lamp glass it comes out of
        V3 dir;         // which way it points (unit); of no account for one that shines all round
        float range;    // metres at which it has died away
        float cone;     // half angle, radians; PI or more shines all round
        V3 col;         // 1 lights white snow facing it, close by, about as brightly as the day does; warm is (1, .8, .55)
    };
    std::vector<Lamp> lamps;
    // ---- the night (Night.h). Set by the renderer before update()
    struct Torch {
        V3 head, way; // a rider's head, and which way they are going
        int who;      // the same one from frame to frame
        bool own;     // the player's
    };
    std::vector<Torch> torches;
    int torchMode = 0;   // the option: 0 at dusk and by night, 1 always, 2 never
    int torchOwn = -1;   // the player's own, turned on or off on the run: -1 while torchMode has the say
    bool calm = false;   // no camera flashes and no fireworks
    float haze = 0;      // 0..1: falling snow or mist, which shows a beam
    V3 gale = {1, -1, .35f}; // the wind, m/s, which the smoke goes with
    // planned: where coloured flares burn, and for how long of how often
    struct Flare {
        V3 p;                       // the burning end
        int colour;
        float offset, period, burn; // seconds
    };
    std::vector<Flare> flares;
    // made by update() each frame
    std::vector<Lamp> moving; // head torches, flares
    std::vector<Lamp> passing; // a camera flash, a firework: these always have their place
    std::vector<LifeGlow> glows, sparks; // sparks move, and say so to the upscaler
    struct Night {
        struct Head { // a lamp's glass, for its own glow: how far it throws to the snow (0 a lantern)
            V3 p, dir;
            float reach, cone;
            V3 colour;
        };
        std::vector<Head> heads;
        std::vector<V3> posts; // where a mast, a lantern or a flare stands in the snow
        int trialKind = -1; // a firework of this kind alone, from trialAt: only the pictures ask
        double trialAt = 0;
        V3 way[24] = {};                       // where each torch is looking, eased
        double flashAt = -1e9, nextFlash = 0;  // the last camera flash, and no other before this
        V3 flashP{};
        double airAt = -1e9, trickAt = -1e9;   // last high off the snow, last landed
        double finishAt = -1e9;                // the line crossed, or -1e9
        double heardFrom = -1;                 // fireworks up to here have been heard
    } night;
    // ---- planned
    std::vector<V3> towers;      // feet of the lift, top station first
    std::vector<float> towerH;   // cable height over each
    std::vector<V3> loop;        // the moving cable, closed: up one side and down the other
    std::vector<float> loopS;    // metres along it
    float liftSide = 0;
    std::vector<Animal> animals;
    std::vector<Person> people;
    size_t folkFrom = SIZE_MAX; // where Company.h's own people begin in it
    std::vector<Skier> skiers;
    std::vector<Rider> riders; // Company.h
    float riderLastZ = -1e9f;  // where the player was last frame: a fresh start sets them all down again
    bool company = true;       // off in a race or a knockout, where the rivals are (Field.h)
    std::vector<Flock> flocks;
    std::vector<Groomer> groomers;
    std::vector<V3> guns, chimneys, ridges;
    float valley = -1, windy = 0;
    // ---- the start and finish. Set by the race and the player's Sim; -1: nothing to show
    float countdown = -1; // seconds to a race start, as Field::count
    float finishTime = -1; // the player's time on the board
    int medal = 0;         // 1..3: the confetti goes up once the line is crossed
    std::vector<V3> lampAt; // tops of the two start posts
    V3 boardAt{};
    double partyAt = -1e9, goAt = -1e9;
    float wandOpen = 0;
    bool forested = true;
    Mesh mesh[LM_N];
    std::vector<LifeChunk> chunks;
    std::vector<V3> standing; // the ground every sign, net, rope, pole and flag takes, in order down the hill (Safety.h)
    // the sponsors' things (Adverts.h): the middle of its foot, half its length along the ground, what it is, whose, and where it belongs
    struct Advert {
        V3 p, half;
        int kind, firm, group;
    };
    std::vector<Advert> adverts;
    size_t adTris = 0;
    size_t adStart = ~(size_t)0; // the chunk of those round the start, left off with its posts and hut
    // ---- per frame
    std::vector<LInst> draw[LM_N];
    std::vector<uint32_t> visible; // chunks of the static mesh
    bool bare = false;             // the start left off, for the rider and board screen
    size_t gateChunk = ~(size_t)0; // its posts and hut
    std::vector<LifePuff> puffs;
    F4 lamp = {0, 0, 0, 0}; // the groomer's headlights on the snow: where, and which way; no length, no light
    LifeSounds sounds;
    std::shared_ptr<AirPlan> air; // the drones over an open mountain; null everywhere else
    double last = -1;
    float lastZ = -1e9f, heliT = 1e9f;
    double heliAt = -1;
    V3 setDown{};             // on a wild mountain: where the helicopter has just left the rider, and when, or -1; -2 now
    double setDownAt = -1;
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
    template <class Put> void stage(const World& W, V3 player, float speed, double now, float dt, bool past, Put put);
};

// ---------------------------------------------------------------- the lift line
static uint lifeSeed() {
    uint h = 2166136261u;
    for (char c : CO.id)
        h = (h ^ (uint)(uint8_t)c) * 16777619u;
    return h;
}
// is something of Safety.h's within d metres of this spot, or a board of Adverts.h's? People and machines step aside for it
static bool signNear(const Life& L, float x, float z, float d) {
    for (auto& a : L.adverts)
        if (a.group < 3 && std::fabs(a.p.z - z) < d + 4) { // AG_BUILT is on a ramp or a deck
            const float hl = std::hypot(a.half.x, a.half.z), t = hl > 0 ? std::max(-hl, std::min(hl, ((x - a.p.x) * a.half.x + (z - a.p.z) * a.half.z) / hl)) : 0;
            if (std::hypot(a.p.x + (hl > 0 ? a.half.x / hl * t : 0) - x, a.p.z + (hl > 0 ? a.half.z / hl * t : 0) - z) < d)
                return true;
        }
    auto it = std::lower_bound(L.standing.begin(), L.standing.end(), z - d, [](const V3& p, float v) { return p.z < v; });
    for (; it != L.standing.end() && it->z < z + d; ++it)
        if (std::fabs(it->x - x) < d && std::hypot(it->x - x, it->z - z) < d)
            return true;
    return false;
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
    if (CO.mode == MODE_PIPE || CO.wild())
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
    void drum(V3 a, V3 b, float r, int sides, int col); // a rod with its ends closed
    void tri(V3 a, V3 b, V3 c, int col) {
        const V3 n = norm(cross(b - a, c - a));
        const uint32_t i = vtx(m, a, n, mat, paint(col), 1), j = vtx(m, b, n, mat, paint(col), 1), k = vtx(m, c, n, mat, paint(col), 1);
        tri3(m, i, j, k);
    }
    // a sponsor's artwork (Sponsors.h) facing cross(up, right): middle, half width, half height. Seen from behind it is mirrored, so give
    // a board two. Not for a part that turns about a pivot of its own (begin, end): the pivot is kept where the picture would go
    void ad(V3 c, V3 right, V3 up, int code) {
        const V3 n = norm(cross(up, right));
        const float t = (code + .25f) / 255.f;
        const uint32_t i = vtx(m, c - right + up, n, M_AD, t, 1, 0, 0), j = vtx(m, c + right + up, n, M_AD, t, 1, 1, 0),
                       k = vtx(m, c - right - up, n, M_AD, t, 1, 0, 1), l = vtx(m, c + right - up, n, M_AD, t, 1, 1, 1);
        quad4(m, i, j, k, l);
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
inline void LifeB::drum(V3 a, V3 b, float r, int sides, int col) {
    rod(a, b, r, r, sides, col);
    const V3 d = norm(b - a), u = norm(cross(d, std::fabs(d.y) > .9f ? v3(1, 0, 0) : v3(0, 1, 0))), w = cross(d, u);
    for (int i = 0; i < sides; i++) {
        const float p = 2 * PI * i / sides, q = 2 * PI * (i + 1) / sides;
        const V3 x = u * (std::cos(p) * r) + w * (std::sin(p) * r), y = u * (std::cos(q) * r) + w * (std::sin(q) * r);
        tri(a, a + y, a + x, col);
        tri(b, b + x, b + y, col);
    }
}
// colours past PT_NETPOST, then codes that lifeV swaps for a colour picked by each instance's seed
enum { PT_BROWN = 18, PT_DARKFUR, PT_CREAM, PT_RUSSET, PT_RAVEN, PT_BEACON, PT_LAMP, PT_REDLAMP, PT_STEEL, PT_STRAW, PT_GREENLAMP, PT_PLOUGH, PT_STARTRED };
enum { PT_COAT = 200, PT_TROUSER = 210, PT_GEAR = 220 };
enum { PT_FLOOD = 40 }; // lamp glass: dull by day, burning at dusk and by night (treeF)
static const float FLARE_ARM = 2.2f, FLARE_STICK = .28f; // how far out a held flare's arm goes, radians, and how long it is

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
// a spectator, facing +z. v: 0 cheering, 1 waving, 2 clapping, 3 cowbell, 4 filming, 5 a little flag. v < 0: the far-off one
static void fanMesh(Mesh& m, int v) {
    LifeB b{m};
    const bool far = v < 0;
    const int coat = PT_COAT, legs = PT_TROUSER, hat = PT_GEAR, scarf = PT_GEAR + 1;
    const float hip = .84f, sh = 1.36f, hy = 1.62f;
    for (int s = -1; s <= 1; s += 2) {
        b.rod(v3(s * .13f, .05f, 0), v3(s * .095f, hip, 0), far ? .09f : .072f, .098f, far ? 3 : 6, legs);
        if (!far)
            b.cube(s * .132f, .065f, .035f, .068f, .068f, .12f, PT_BLACK); // boots
    }
    if (far) {
        b.body({v3(0, hip - .06f, 0), v3(0, 1.14f, 0), v3(0, sh + .08f, 0)}, {.19f, .23f, .11f}, 5, coat);
        b.body({v3(0, hy - .12f, 0), v3(0, hy, 0), v3(0, hy + .03f, 0)}, {.07f, .12f, .12f}, 4, PT_SKIN);
        b.body({v3(0, hy + .03f, 0), v3(0, hy + .17f, 0)}, {.13f, .03f}, 4, hat);
    } else { // hips, a waist and shoulders wider than it is deep
        b.body({v3(0, hip - .10f, 0), v3(0, hip + .02f, 0), v3(0, 1.04f, .01f)}, {.12f, .19f, .165f}, 8, legs);
        b.body({v3(0, .93f, .01f), v3(0, 1.02f, .01f), v3(0, 1.24f, .02f), v3(0, sh + .02f, .02f), v3(0, sh + .13f, .02f)},
               {.19f, .185f, .215f, .205f, .055f}, 9, coat);
        for (int s = -1; s <= 1; s += 2)
            b.ball(v3(s * .17f, sh - .02f, .01f), .095f, coat); // the shoulders
        b.rod(v3(0, sh + .08f, .015f), v3(0, hy - .06f, .02f), .055f, .05f, 6, PT_SKIN);
        b.ball(v3(0, hy, .025f), .112f, PT_SKIN);
        for (int s = -1; s <= 1; s += 2)
            b.cube(s * .04f, hy + .012f, .134f, .016f, .012f, .006f, PT_BLACK); // eyes
        const int head = v < 0 ? 0 : v % 5;
        if (head == 0) { // a beanie with its bobble
            b.body({v3(0, hy + .045f, .015f), v3(0, hy + .11f, .01f), v3(0, hy + .165f, 0)}, {.122f, .10f, .025f}, 9, hat);
            b.ball(v3(0, hy + .20f, 0), .042f, PT_WHITE);
        } else if (head == 1) { // hood up
            b.body({v3(0, sh + .10f, -.06f), v3(0, hy - .03f, -.05f), v3(0, hy + .07f, -.035f), v3(0, hy + .15f, -.01f)}, {.10f, .145f, .14f, .045f}, 9, coat);
            b.cube(0, hy + .098f, .07f, .08f, .02f, .05f, PT_WHITE); // its fur edge
        } else if (head == 2) { // ear flaps
            b.body({v3(0, hy + .05f, .015f), v3(0, hy + .11f, .015f), v3(0, hy + .13f, .01f)}, {.13f, .11f, .02f}, 9, hat);
            for (int s = -1; s <= 1; s += 2)
                b.cube(s * .112f, hy - .005f, .005f, .02f, .065f, .055f, hat);
            b.cube(0, hy + .075f, .12f, .075f, .026f, .018f, PT_CREAM);
        } else if (head == 3) { // long hair and a headband
            b.body({v3(0, hy - .14f, -.07f), v3(0, hy - .02f, -.05f), v3(0, hy + .08f, -.01f), v3(0, hy + .13f, .005f)}, {.06f, .12f, .122f, .045f}, 8, PT_BROWN);
            b.body({v3(0, hy + .045f, .022f), v3(0, hy + .08f, .02f)}, {.118f, .112f}, 9, hat);
        } else { // a helmet and goggles
            b.body({v3(0, hy + .03f, .01f), v3(0, hy + .10f, .005f), v3(0, hy + .155f, 0)}, {.133f, .11f, .03f}, 9, hat);
            b.cube(0, hy + .015f, .13f, .09f, .03f, .014f, PT_SLATE);
        }
        if (v % 3 != 1) { // a scarf, one end hanging
            b.body({v3(0, sh + .075f, .025f), v3(0, sh + .145f, .025f)}, {.098f, .074f}, 8, scarf);
            b.cube(.055f, sh - .05f, .215f, .035f, .14f, .014f, scarf);
        }
    }
    for (int s = -1; s <= 1; s += 2) {
        const V3 top = v3(s * .21f, sh, .01f);
        const bool one = s > 0 && (v == 1 || v == 3 || v == 5 || v == 6);
        V3 el = v3(s * .28f, sh - .28f, .02f), hand = v3(s * .30f, sh - .54f, .07f);
        if (v == 2) // hands together in front
            el = v3(s * .27f, sh - .24f, .14f), hand = v3(s * .075f, sh - .13f, .38f);
        else if (v == 4) // holding a phone up
            el = v3(s * .30f, sh - .12f, .24f), hand = v3(s * .085f, sh + .17f, .34f);
        else if (v == 3 && one)
            el = v3(s * .32f, sh - .16f, .14f), hand = v3(s * .30f, sh + .06f, .34f);
        b.begin();
        b.body({top, el, hand}, {far ? .08f : .082f, far ? .065f : .062f, .042f}, far ? 3 : 6, coat);
        if (!far) {
            const V3 d = norm(hand - el);
            b.body({hand, hand + d * .05f, hand + d * .10f}, {.042f, .052f, .02f}, 6, PT_BLACK); // mitts
        }
        if (v == 3 && one) {
            b.rod(hand - UP * .02f, hand - UP * .22f, .038f, .095f, 8, PT_NETPOST);
            b.cube(hand.x, hand.y - .24f, hand.z, .02f, .025f, .02f, PT_SLATE);
        }
        if (v == 6 && one) // a road flare, held by its foot: it points on along the arm
            b.rod(hand, hand - UP * FLARE_STICK, .026f, .022f, 6, PT_RED);
        if (v == 5 && one) {
            const V3 tip = hand - UP * .62f; // hangs from the hand at rest: flies over the head when the arm goes up
            b.rod(hand + UP * .08f, tip, .012f, .012f, 4, PT_SLATE);
            b.cube(hand.x + .17f, tip.y + .09f, hand.z, .17f, .09f, .006f, PT_GEAR + 2);
            b.cube(hand.x + .17f, tip.y + .09f, hand.z, .175f, .028f, .009f, PT_WHITE);
        }
        // the arms of the one far off all move; on the others only the ones doing something
        if (far || v == 0 || v == 2 || v == 4 || one)
            b.end(LA_SIDE, sh, .01f);
        else
            b.end(LA_NONE, 0);
    }
    if (v == 4) {
        b.begin();
        b.cube(0, sh + .20f, .37f, .08f, .045f, .008f, PT_BLACK);
        b.cube(0, sh + .20f, .36f, .07f, .036f, .004f, PT_LAMP); // the screen, toward its owner
        b.end(LA_NONE, 0);
    }
}
// start lights, the wand, a bar of the timing board and a cloud of confetti
static void stageMeshes(Life& L) {
    for (int k = 0; k < 3; k++) {
        LifeB b{L.mesh[LM_LAMPOFF + k]};
        b.drum(v3(0, 0, -.07f), v3(0, 0, .05f), .11f, 10, PT_BLACK);
        b.drum(v3(0, 0, -.095f), v3(0, 0, -.07f), .092f, 10, k == 0 ? (int)PT_SLATE : k == 1 ? (int)PT_STARTRED : (int)PT_GREENLAMP);
    }
    LifeB w{L.mesh[LM_WAND]}; // hinged at x = 0, reaching to +x
    w.rod(v3(0, -.55f, 0), v3(0, .07f, 0), .035f, .03f, 6, PT_SLATE); // its post
    w.rod(v3(0, 0, 0), v3(1.1f, 0, 0), .018f, .018f, 5, PT_RED);
    for (float x = .25f; x < 1.05f; x += .34f)
        w.rod(v3(x, 0, 0), v3(x + .17f, 0, 0), .022f, .022f, 5, PT_WHITE);
    LifeB g{L.mesh[LM_SEG]};
    g.cube(0, 0, 0, .15f, .035f, .012f, PT_LAMP);
    LifeB c{L.mesh[LM_CONFETTI]};
    Rng R{5150};
    for (int i = 0; i < 70; i++) {
        const V3 p = v3(R.r(-2.2f, 2.2f), R.r(-1.6f, 1.6f), R.r(-2.2f, 2.2f));
        const V3 a = norm(v3(R.r(-1, 1), R.r(-1, 1), R.r(-1, 1))) * .085f, q = norm(cross(a, v3(R.r(-1, 1), 1, R.r(-1, 1)))) * .055f;
        c.tri(p - a, p + q, p + a, PT_GEAR + i % 8);
        c.tri(p - a, p + a, p - q, PT_GEAR + i % 8);
    }
}
// someone standing, facing +z. kind 2 patroller, 1 with a cowbell, 2 patroller, 3 photographer crouched, 4 skier, 5 boarder
// (a board across the feet, both feet on it), coatCol: the jacket, if not the usual one
static void personMesh(Mesh& m, int kind, int coatCol = -1) {
    LifeB b{m};
    const bool crouch = kind == 3, ski = kind == 4, board = kind == 5;
    const int coat = coatCol >= 0 ? coatCol : kind == 2 ? (int)PT_RED : (int)PT_COAT, legs = kind == 2 ? (int)PT_BLACK : (int)PT_TROUSER;
    const float hip = crouch ? .42f : ski || board ? .74f : .82f, lean = crouch ? .16f : ski || board ? .14f : .02f, sh = hip + .52f;
    for (int s = -1; s <= 1; s += 2) {
        if (crouch) {
            const V3 knee = v3(s * .15f, s > 0 ? .50f : .12f, s > 0 ? .34f : .22f);
            b.rod(v3(s * .09f, hip, -.05f), knee, .095f, .08f, 6, legs);
            b.rod(knee, v3(s * .15f, .03f, s > 0 ? .30f : -.20f), .08f, .07f, 6, legs);
        } else if (board) { // knees bent, feet side by side on the board
            b.rod(v3(s * .10f, hip, -.04f), v3(s * .16f, .50f, .10f), .095f, .08f, 6, legs);
            b.rod(v3(s * .16f, .50f, .10f), v3(s * .13f, .11f, .00f), .08f, .072f, 6, legs);
            b.cube(s * .13f, .075f, .0f, .07f, .05f, .12f, PT_BLACK);
        } else if (ski) {
            b.rod(v3(s * .10f, hip, -.04f), v3(s * .15f, .46f, .16f), .095f, .08f, 6, legs);
            b.rod(v3(s * .15f, .46f, .16f), v3(s * .15f, .12f, .02f), .08f, .072f, 6, legs);
            b.cube(s * .15f, .085f, .05f, .065f, .065f, .13f, PT_BLACK);
            b.cube(s * .15f, .02f, .05f, .048f, .014f, .82f, PT_GEAR);
            b.box(v3(s * .15f, .07f, .94f), v3(.048f, 0, 0), v3(0, .012f, -.007f), v3(0, .05f, .09f), PT_GEAR);
        } else
            b.rod(v3(s * .12f, 0, 0), v3(s * .09f, hip, 0), .08f, .095f, 6, legs);
    }
    if (board) // a snowboard: 1.5 m, 25 cm wide, its top a little above the snow
        b.box(v3(0, .05f, 0), v3(.125f, 0, 0), v3(0, .018f, 0), v3(0, 0, .78f), PT_GEAR);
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
static void heliMesh(Mesh& m, int body = PT_RED, int boom = PT_RED) { // the body and the boom in their colours; Air.h paints a second one white and blue
    LifeB b{m};
    b.body({v3(0, 0, -1.6f), v3(0, -.05f, -.6f), v3(0, -.1f, .6f), v3(0, -.2f, 1.5f), v3(0, -.35f, 2.1f)}, {.45f, 1.0f, 1.05f, .8f, .2f}, 12, body);
    b.body({v3(0, -.05f, .9f), v3(0, -.05f, 1.6f), v3(0, -.2f, 2.05f)}, {.8f, .72f, .3f}, 10, PT_SLATE); // the glazing
    b.rod(v3(0, .15f, -1.4f), v3(0, .4f, -5.4f), .36f, .14f, 8, boom);
    b.cube(0, .95f, -5.45f, .05f, .75f, .35f, PT_WHITE);
    b.cube(0, .35f, -4.6f, .9f, .04f, .22f, boom);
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
            b.rod(foot - UP * .2f, foot + UP * 1.75f, .62f, .58f, 12, PT_BLUE); // the crash pad
            b.rod(foot + UP * .75f, foot + UP * .95f, .635f, .63f, 12, PT_WHITE);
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
        // the canopy: a housing over the wheel, a band of windows and a snow-loaded pitched roof
        const V3 mid = top + out * .6f;
        auto roof = [&](V3 c, float hw, float hd, float rise, int under) { // gables to +-out, eaves along out
            const V3 ridge = c + UP * rise, o = out * hd, w = x * hw;
            for (int s = -1; s <= 1; s += 2) {
                const V3 e = c + w * (float)s;
                b.tri(e - o, e + o, ridge + o, PT_PLOUGH);
                b.tri(e - o, ridge + o, ridge - o, PT_PLOUGH);
                b.box((e + ridge) * .5f - UP * .09f, x * (hw * .5f) - UP * (s * rise * .5f), UP * .06f, o, under);
                b.tri(c - w + o * (float)s, c + w + o * (float)s, ridge + o * (float)s, under);
            }
        };
        b.box(mid + UP * 1.5f, x * 4.4f, UP * .55f, out * 3.4f, PT_RED);
        b.box(mid + UP * 1.02f, x * 4.42f, UP * .07f, out * 3.42f, PT_WHITE);
        for (int k = -3; k <= 3; k++)
            for (int s = -1; s <= 1; s += 2) {
                b.box(mid + UP * 1.6f + x * (k * 1.15f) + out * (s * 3.42f), x * .42f, UP * .24f, out * .02f, PT_NAVY);
                if (std::abs(k) < 3)
                    b.box(mid + UP * 1.6f + out * (k * 1.0f) + x * (s * 4.42f), x * .02f, UP * .24f, out * .36f, PT_NAVY);
            }
        roof(mid + UP * 2.1f, 4.75f, 3.7f, 1.25f, PT_RED);
        b.drum(top + UP * .5f, top + UP * 1.0f, 2.8f, 20, PT_SLATE); // the bull wheel's housing
        const V3 hut = g + x * 6.6f + out * 1.0f;                         // the liftie's hut
        b.box(hut + UP * .6f, x * 1.3f, UP * 1.8f, out * 1.5f, PT_TAN);
        for (float y = -.9f; y < 2.3f; y += .42f) // boards
            b.box(hut + UP * y, x * 1.31f, UP * .015f, out * 1.51f, PT_BROWN);
        roof(hut + UP * 2.4f, 1.65f, 1.85f, .9f, PT_BROWN);
        b.rod(hut + x * .8f + UP * 2.6f, hut + x * .8f + UP * 3.55f, .13f, .13f, 7, PT_SLATE);
        b.box(hut + UP * .35f - out * 1.52f - x * .55f, x * .44f, UP * 1.0f, out * .03f, PT_DARKFUR); // its door
        b.box(hut + UP * .35f - out * 1.56f - x * .27f, x * .03f, UP * .08f, out * .03f, PT_METAL);
        for (int face = 0; face < 4; face++) { // windows: one beside the door and one on each other wall
            const V3 c = face == 0 ? hut + UP * 1.05f - out * 1.53f + x * .55f : face == 2 ? hut + UP * 1.05f + out * 1.53f
                                                                                        : hut + UP * 1.0f + x * (face == 1 ? -1.33f : 1.33f);
            const V3 a = face == 0 ? x * .48f : face == 2 ? x * .7f : out * .62f;
            const V3 n = face == 0 ? out * -.015f : face == 2 ? out * .015f : x * (face == 1 ? -.015f : .015f);
            b.box(c, a, UP * .45f, n, PT_CREAM);
            b.box(c + n * 1.5f, a * .86f, UP * .37f, n, face ? (int)PT_LAMP : (int)PT_NAVY);
            b.box(c + n * 3, a * .04f, UP * .37f, n * .6f, PT_CREAM);
            b.box(c - UP * .48f + n * 3, a * 1.1f, UP * .05f, n * 5, PT_PLOUGH);
        }
        chunk(from, top, 12);
    }
    for (size_t i = 0; i < L.guns.size(); i++) { // snow guns: a leaning lance on a splayed foot
        const size_t from = m.i.size();
        const V3 g = L.guns[i], nozzle = g + UP * 2.6f;
        for (int k = 0; k < 3; k++)
            b.rod(g + v3(std::cos(k * 2.09f) * .7f, -.1f, std::sin(k * 2.09f) * .7f), g + UP * .9f, .05f, .05f, 5, PT_SLATE);
        b.rod(g + UP * .8f, nozzle, .09f, .09f, 6, PT_STEEL);
        b.rod(g - UP * .1f, g + UP * 1.5f, .26f, .24f, 9, PT_ORANGE); // padded
        b.box(nozzle, v3(.36f, 0, 0), v3(0, .36f, 0), v3(0, 0, .28f), PT_YELLOW);
        b.box(nozzle, v3(.28f, 0, 0), v3(0, .28f, 0), v3(0, 0, .30f), PT_BLACK);
        chunk(from, g + UP, 3);
    }
}

static int fanPick(float q) { // more arms in the air than anything, a few of everything else
    return q < .30f ? LM_SPECT : q < .48f ? LM_WAVE : q < .66f ? LM_CLAP : q < .76f ? LM_BELL : q < .88f ? LM_PHONE : LM_FLAGFAN;
}
#include "Dressing.h"
#include "Air.h"
#include "Night.h"
#include "ItemMesh.h"

// ---------------------------------------------------------------- planning
static void planCompany(World&, Life&); // Company.h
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
        if (!CO.wild() && free(x, z, 1.1f))
            L.people.push_back({ground(x, z) - UP * .05f, yaw, R(), m});
    };
    // ---- watchers behind the nets, and someone from the patrol
    int patrols = 0;
    for (auto& net : W.nets) {
        if (CO.open) // a rider could be knocked over the drop: nobody stands beyond an open mountain's net
            continue;
        for (size_t i = 3 + (size_t)(R() * 3); i + 1 < net.p.size() && L.people.size() < 70; i += 4 + (size_t)(R() * 5)) {
            const int n = R() < .5f ? 2 : 3;
            for (int k = 0; k < n; k++) {
                const float x = net.p[i].x + net.side * R.r(1.1f, 1.9f), z = net.p[i].z + (k - 1) * .75f + R.r(-.15f, .15f);
                person(x, z, std::atan2(-net.side, -R.r(.2f, .9f)), fanPick(R()));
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
            person(x + side * R.r(0, .5f), z + (q - 1) * .8f, std::atan2(-side, -.7f), fanPick(R()));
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
    for (auto& g : CO.groups) { // people of a village, or round a trap: standing where there is room, turned to the run
        int left = std::min(g.n, 90);
        for (int t = 0; t < g.n * 14 && left > 0; t++) {
            const float a = R() * 6.283f, q = 3 + 26 * std::sqrt(R()), x = g.x + q * std::cos(a), z = g.z + q * std::sin(a);
            float d, half;
            const int run = W.open.run(x, z, d, half);
            if (run >= 0 && std::fabs(d) > half + 9)
                continue;
            const size_t had = L.people.size();
            person(x, z, run < 0 ? R.r(0, 6.283f) : std::atan2(d > 0 ? -1.f : 1.f, R.r(-.8f, .3f)), fanPick(R()));
            left -= L.people.size() > had;
        }
    }
    // ---- leisurely skiers well outside the run, wherever there is a clear strip
    if (!pipe && !CO.wild())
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
    for (int g = 0; g < (CO.wild() ? 0 : zf > 1600 ? 2 : 1); g++) {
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
    if ((CO.level == "Easy" && !CO.open) || CO.mode == MODE_PARK)
        for (float z = 110; z < zf - 120 && L.guns.size() < 8; z += R.r(70, 130)) {
            const float side = L.liftSide > 0 ? -1.f : 1.f, x = W.xc(z) + side * (W.hw(z) + 3.6f);
            if (free(x, z, 1.0f))
                L.guns.push_back(ground(x, z));
        }
    for (auto& h : CO.houses) {
        if (CO.id == "longfall3" && h.z < 5500) // the empty hamlet: no one's fire is lit
            continue;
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

    // ---- the crowd at the finish, where planCrowd put them
    Rng Q{lifeSeed() ^ 0x77u};
    for (auto& who : W.crowd) {
        Life::Person p{v3(who.x, W.H(who.x, who.z) - .07f, who.z), who.yaw, Q(), fanPick(Q())};
        p.size = Q.r(.92f, 1.08f) * (Q() < .10f ? .72f : 1.f);
        p.fin = true;
        L.people.push_back(p);
    }
    staticMesh(L);
    roofCaves(W, L);
    stageBuild(W, L);
    dressCourse(W, L);
    raiseBuildings(W, L);
    dressAdverts(W, L);
    planNight(W, L);
    stageMeshes(L);
    chairMesh(L.mesh[LM_CHAIR0], 0, false);
    chairMesh(L.mesh[LM_CHAIR1], 1, false);
    chairMesh(L.mesh[LM_CHAIR2], 2, false);
    chairMesh(L.mesh[LM_CHAIR3], 3, false);
    chairMesh(L.mesh[LM_CHAIRFAR], 2, true);
    for (int k = 0; k < 6; k++)
        fanMesh(L.mesh[LM_SPECT + k], k);
    fanMesh(L.mesh[LM_FAN], -1);
    fanMesh(L.mesh[LM_FLAREFAN], 6);
    for (int k = 2; k < 5; k++)
        personMesh(L.mesh[LM_PATROL + k - 2], k);
    for (int k = 0; k < 4; k++)
        beastMesh(L.mesh[LM_HARE + k], k);
    birdMesh(L.mesh[LM_BIRD], false);
    birdMesh(L.mesh[LM_EAGLE], true);
    groomerMesh(L.mesh[LM_GROOMER]);
    heliMesh(L.mesh[LM_HELI]);
    gliderMesh(L.mesh[LM_GLIDER]);
    balloonMesh(L.mesh[LM_BALLOON]);
    planAir(W, L);
    itemMeshes(L);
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
    planCompany(W, L); // Company.h: the other riders on an open face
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
template <class Seen> static void nightFrame(const World& W, Life& L, V3 eye, V3 player, float speed, double now, float dt, Seen seen); // Night.h
template <class Put> void Life::stage(const World& W, V3 player, float speed, double now, float dt, bool past, Put put) {
    // ---- the start: red lights as the count runs down, green with the off, and the wand swinging out of the way
    const bool waiting = countdown > 0 || (player.z < 3 && speed < .5f);
    if (waiting)
        goAt = now;
    wandOpen = waiting ? 0 : mn(1.f, wandOpen + dt * 7);
    const bool green = !waiting && now - goAt < 6;
    const int reds = !waiting ? 0 : countdown < 0 ? 3 : std::max(0, std::min(3, 4 - (int)std::ceil(countdown)));
    for (V3 post : bare ? std::vector<V3>() : lampAt)
        for (int i = 0; i < 3; i++) {
            const LifePose c{post + v3(0, -.26f * i, -.12f), 0, 0, 0, 0, 0, 0};
            put(green ? (int)LM_LAMPGREEN : i < reds ? (int)LM_LAMPRED : (int)LM_LAMPOFF, c, c, 0, 1, .3f, 200);
        }
    const bool six = countdown >= 0;
    const float gap = mn(1.9f, (2 * W.hw(1.5f) - 1.4f) / 5);
    for (int i = six ? 0 : 3; !bare && i < (six ? 6 : 4); i++) { // lanes as Field lays them out
        const float x = (six ? W.xc(1.5f) + (i - 2.5f) * gap : W.xc(1.5f)) - .55f, z = 2.35f;
        const LifePose c{v3(x, W.H(x + .55f, z) + .42f, z), -1.45f * wandOpen, 0, 0, 0, 0, 0};
        put(LM_WAND, c, c, 0, 1, 1.2f, 90);
    }
    // ---- the timing board: minutes, seconds and tenths in bars
    static const uint8_t SEG[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    static const float BAR[7][3] = {{0, .34f, 0}, {.17f, .17f, 1}, {.17f, -.17f, 1}, {0, -.34f, 0}, {-.17f, -.17f, 1}, {-.17f, .17f, 1}, {0, 0, 0}};
    const int tenths = finishTime < 0 ? -1 : std::min(5999, (int)(finishTime * 10));
    const int digit[4] = {tenths / 600, tenths / 100 % 6, tenths / 10 % 10, tenths % 10};
    static const float AT[4] = {-1.14f, -.40f, .16f, .98f};
    for (int k = 0; k < 4; k++) {
        const uint8_t on = tenths < 0 ? 0x40 : SEG[digit[k]];
        for (int i = 0; i < 7; i++)
            if (on >> i & 1) {
                const LifePose c{boardAt + v3(AT[k] + BAR[i][0], BAR[i][1], 0), 0, 0, BAR[i][2] * PI * .5f, 0, 0, 0};
                put(LM_SEG, c, c, 0, 1, .2f, 260);
            }
    }
    if (tenths >= 0)
        for (V3 dot : {v3(-.77f, .14f, 0), v3(-.77f, -.14f, 0), v3(.57f, -.33f, 0)}) {
            const LifePose c{boardAt + dot, 0, 0, 0, 0, 0, 0};
            put(LM_SEG, c, c, 0, .26f, .1f, 260);
        }
    // ---- confetti for a medal: thrown up round the rider, then drifting down
    const float age = (float)(now - partyAt);
    if (past && partyAt > 0 && age < 11)
        for (int i = 0; i < 26; i++) {
            const float a = u01(hashu((uint)i * 61u + 1u)), b = u01(hashu((uint)i * 67u + 2u)), q = u01(hashu((uint)i * 71u + 3u));
            const float x = player.x + (a - .5f) * 22, z = player.z + (b - .5f) * 26 - 2;
            auto pose = [&](float when) {
                const float rise = sat(when / .8f), y = W.H(x, z) + 1 + rise * (3 + 6 * q) - mx(0, when - .8f - q) * (.75f + .5f * a);
                return LifePose{v3(x + .5f * std::sin(when * 1.7f + i), y, z), when * (q - .5f) * 2, .3f * std::sin(when * 2.3f + i), .3f * std::sin(when * 2.9f + i * 2), 0, 0, 0};
            };
            const LifePose c = pose(age);
            if (c.p.y > W.H(c.p.x, c.p.z) - 1.2f)
                put(LM_CONFETTI, c, pose(mx(0, age - dt)), q, .4f + .6f * sat(age * 2), 3, 200);
        }
}
template <class Away, class Seen, class Put, class Puff>
void companyFrame(const World& W, Life& L, V3 player, float speed, float dt, float t, Away away, Seen seen, Put put, Puff puff); // Company.h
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
        partyAt = -1e9;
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
        if (!(bare && (i == gateChunk || i == adStart)) && away(chunks[i].c) < chunks[i].far_ + chunks[i].r && seen(chunks[i].c, chunks[i].r))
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
        for (const V3& foot : towers) // the sheaves knock at every tower
            hear(sounds.lift, foot + UP * 4);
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
            // round the trees and rocks: look a few strides ahead and turn away from whatever stands there
            const int k0 = (int)((a.p.z + 60) / 8);
            for (int k = std::max(0, k0 - 1); k <= std::min((int)W.bins.size() - 1, k0 + 1); k++)
                for (int i : W.bins[(size_t)k]) {
                    const Obst& o = W.obst[(size_t)i];
                    const V3 h = headOf(a.yaw), e = v3(o.x - a.p.x, 0, o.z - a.p.z);
                    const float f = dot(e, h), l = dot(e, rightOf(a.yaw)), room = o.r + .6f;
                    if (f > -.3f && f < 4.5f && std::fabs(l) < room)
                        a.yaw += (l > 0 ? -1.f : 1.f) * std::min(1.f, dt * 9) * (1 - f / 6);
                }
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
        const V3 ah = headOf(a.yaw) * .35f, side = rightOf(a.yaw) * .2f; // stand square on the slope, feet on it
        const float slope = std::atan2(W.H(a.p.x + ah.x, a.p.z + ah.z) - W.H(a.p.x - ah.x, a.p.z - ah.z), .7f);
        const float tilt = std::atan2(W.H(a.p.x + side.x, a.p.z + side.z) - W.H(a.p.x - side.x, a.p.z - side.z), .4f);
        LifePose c{a.p + UP * (hop * (a.kind == HARE ? .34f : a.kind == FOX ? .14f : .30f) + breathe - .035f), a.yaw,
                   slope + std::cos(a.phase * .5f) * (std::sin(a.phase * .5f) > 0 ? .22f : -.22f) * a.gait, tilt, a.phase, .85f * a.gait, a.head};
        const float scale = (a.kind == HARE ? 1.0f : a.kind == FOX ? .72f : 1.0f) * (.88f + .24f * a.seed);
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
    const bool past = player.z >= Z_FINISH;
    if (medal > 0 && past && partyAt < 0)
        partyAt = now;
    const float party = partyAt > 0 ? sat((float)(partyAt + 14 - now) / 3) : 0;
    for (auto& p : people) {
        const float dx = player.x - p.p.x, dz = player.z - p.p.z, d = std::hypot(dx, dz), far = p.fin ? 650.f : 320.f;
        if (d > far && away(p.p) > far)
            continue;
        if (p.mesh >= LM_SLED && p.mesh <= LM_SIT2) { // set down where it lies: it does not turn, sway or wave
            float pitch = 0;
            if (p.mesh == LM_SLED) { // it lies along the slope, nose first
                const V3 f = headOf(p.yaw);
                pitch = std::atan2(W.H(p.p.x + f.x * .7f, p.p.z + f.z * .7f) - W.H(p.p.x - f.x * .7f, p.p.z - f.z * .7f), 1.4f);
            }
            const LifePose c{p.p, p.yaw, pitch, 0, 0, 0, 0};
            put(p.mesh, c, p.was, p.seed, 1, 1.4f, far);
            p.was = c;
            continue;
        }
        // a wave: up as the rider comes level, held a moment, down behind. Everyone at the finish joins in once the line is crossed
        float want = d < 30 && dz < 9 && speed > 1 ? 1.f : 0.f;
        if (p.fin && past)
            want = mx(want, mx(party, d < 45 ? .8f : 0.f));
        p.cheer += (want - p.cheer) * std::min(1.f, dt * (want > p.cheer ? 4.f + 4 * p.seed : .7f + p.seed));
        const float face = d < 55 ? wrapA(std::atan2(dx, dz) - p.yaw) : 0;
        p.turn += (std::max(-1.1f, std::min(1.1f, face)) - p.turn) * std::min(1.f, dt * 4);
        const float ph = p.seed * 6.283f, sway = std::sin(t * 1.3f + ph), k = p.cheer;
        const bool busy = std::sin(t * .55f + ph * 3) > .6f; // something to do while they wait
        LifePose c{p.p, p.yaw + p.turn * (p.mesh == LM_PHOTO || p.mesh == LM_PHONE ? 1.f : .85f), 0, .014f * sway, 0, 0, 0};
        float& phase = c.phase;
        float &out = c.amp, &fwd = c.pose;
        if (p.mesh == LM_SPECT) {
            out = lrp(.04f * sway, 2.45f + .3f * std::sin(t * 9 + ph), k);
            fwd = -.30f * k;
        } else if (p.mesh == LM_WAVE) {
            const float w = mx(k, busy ? .9f : 0.f);
            out = lrp(.03f, 2.35f + .5f * std::sin(t * 7 + ph), w);
        } else if (p.mesh == LM_CLAP) {
            const float w = mx(k, busy ? .7f : 0.f);
            phase = .16f * w * (std::sin(t * 17 + ph) * .5f + .5f);
            fwd = -.75f * k + .25f * (1 - w);
        } else if (p.mesh == LM_BELL) {
            const float w = mx(k, busy ? 1.f : 0.f);
            fwd = .55f * (1 - w) - .45f * k + .32f * w * std::sin(t * 13 + ph);
        } else if (p.mesh == LM_PHONE) {
            fwd = .04f * sway - .12f * k;
        } else if (p.mesh == LM_FLAGFAN) {
            out = 1.9f + .25f * std::sin(t * 2.4f + ph) + k * (.35f + .45f * std::sin(t * 8 + ph));
        } else if (p.mesh == LM_FLAREFAN) {
            out = FLARE_ARM;
            fwd = 0;
        } else if (p.mesh == LM_PATROL)
            fwd = -.06f - (d < 30 && dz < 8 ? .9f : 0.f) * k;
        if (p.mesh == LM_FLAREFAN) // held steady: the light is where the hand was planned to be
            c.yaw = p.yaw, c.roll = 0, p.turn = 0;
        if (p.mesh != LM_PHOTO && p.mesh != LM_PATROL && p.mesh != LM_SKIER && p.mesh != LM_FLAREFAN) // some of them jump; a ski tourer stands
            c.p.y += std::fabs(std::sin(t * 7.5f + ph)) * .16f * k * (p.seed > .55f ? 1.f : 0.f);
        const bool fan = p.mesh <= LM_FLAGFAN;
        // the far crowd of an open mountain has its own jackets (other maps keep LM_FAN)
        put(fan && away(p.p) > 30 ? (CO.open ? (int)LM_FARFOLK0 + (int)(p.seed * 2.99f) : (int)LM_FAN) : p.mesh, c, p.was, p.seed, p.size, 1.4f, far);
        p.was = c;
    }
    stage(W, player, speed, now, dt, past, put);
    if (air) { // camera drones and machines, on open mountains only
        airFrame(W, *air, sounds, countdown, eye, right, player, speed, now, dt, put);
        airMachines(W, *air, sounds, eye, right, now, dt, put, puff);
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
    companyFrame(W, *this, player, speed, dt, t, away, seen, put, puff); // the other riders on an open face (Company.h)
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
    if (setDownAt != -1) { // it lifts off him and swings away down the valley
        if (setDownAt == -2)
            setDownAt = now;
        const float u = (float)(now - setDownAt);
        if (u >= 0 && u < 11) {
            auto pose = [&](float q, float time) {
                const float k = mx(0, q - 1.1f), go = k * k;
                const V3 p = setDown + v3(3.5f + 1.5f * go, 6.5f + 1.2f * q + .55f * go, 4 + 2.6f * go);
                return LifePose{p, .5f - .25f * sat(k / 3), -.16f * sat(k / 1.5f), -.10f * sat(k / 2), std::fmod(time * 31, 2 * PI), 0, 0};
            };
            const LifePose c = pose(u, t);
            put(LM_HELI, c, pose(mx(0, u - (float)(now - was)), tw), .4f, 1, 9, 900);
            seenAt.heli = c.p;
            hear(sounds.heli, c.p);
            if (u < 4) // the snow its rotor throws about
                for (int k = 0; k < 14; k++) {
                    const float age = std::fmod(t * 1.3f + k / 14.f, 1.f), a = k * 2.4f;
                    const V3 q = setDown + v3(3 + std::cos(a) * (2 + 7 * age), 0, 3 + std::sin(a) * (2 + 7 * age));
                    puff(v3(q.x, W.H(q.x, q.z) + .3f + .8f * age, q.z), .5f + 1.4f * age, .45f * (1 - age) * (1 - u / 4), k * 1.3f, 60);
                }
        }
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
    if (windy > 0 && W.inCave(eye) < .3f) // snow snaking along the ground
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
    nightFrame(W, *this, eye, player, speed, now, dt, seen);
}

#include "Company.h" // the other riders on an open face: planned by planLife(), posed in update()

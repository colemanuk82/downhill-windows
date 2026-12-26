// DOWNHILL - Mad Racing's pick-ups: wrapped parcels that bob over the snow and give something to throw, drop or let loose, and
// painted chevrons that give a short push. Header only, no GPU and no window:
// deterministic from the course, so the same race plays the same. It reads and nudges the Sims; Sim itself is as it was.
// ItemMesh.h has the shapes, ItemDraw below poses them, windows/ItemsHud.h draws the slot and the warning.
#pragma once
#include "Field.h"

namespace items {

enum Kind { NONE, SNOWBALL, GUM, SLICK, WOLF, CANDY, NKIND };
static const char* const NAMES[NKIND] = {"", "Snowballs", "Sticky boards", "Oil slick", "Wolf", "Candy cane"};
static const char* const HOW[NKIND] = {"", "Throw them one at a time. Hold back to throw behind you", "Everyone ahead of you is gummed up",
                                       "Left on the snow behind you. Mind it yourself", "Off after the next rider ahead", "Fills the boost, and a kick with it"};
// what happened, for the sound and the picture
enum Cue { C_BURST, C_GOT, C_THROW, C_SPLAT, C_GUM, C_SLICK, C_SLIP, C_HOWL, C_GROWL, C_CANDY, C_PAD, NCUE };
struct Event {
    int cue;
    V3 p;
    bool mine; // the player's doing, or done to him
};

struct Pose { // where something was last drawn, so that the picture knows how it moved
    LifePose was{};
    bool set = false;
};
struct Crate {
    V3 p;          // where it bobs: the middle of the parcel
    float back = 0; // seconds till it is there again
    int look = 0;
    Pose pose, ring;
};
struct Pad {
    V3 p;
    float yaw;
};
struct Ball {
    V3 p, v;
    int from, to; // to: who it is after, or -1
    float age = 0;
    Pose pose;
};
struct Patch {
    V3 p;
    float yaw, age = 0;
    int from;
    unsigned long long had = 0; // who has been over it
};
struct Wolf {
    V3 p, way;
    int from, to;
    float age = 0, arrive = 4, gone = -1, phase = 0; // gone: seconds since it had him, or gave up
    Pose pose;
};
struct Holder {
    int item = NONE, count = 0, got = 0; // got: pick-ups so far, for the draw
    float think = 0, held = 0, shuffle = 0;
    float gum = 0, gumFrom = 0; // seconds left of it, and the speed he had
    float slip = 0, slipSide = 1;
    float stars = 0; // circling his head after a tumble
    bool onPad = false;
    Pose strings, star[3];
};
struct Threat {
    int kind = NONE; // SNOWBALL or WOLF on its way to the player
    float bearing = 0, dist = 0; // radians off his heading, to the right
};

static const int NSLOT = 16;       // the player, then PEOPLE in order
static const int COMPANY = 100;    // and from here the riders of an open face
static constexpr float BACK_IN = 8, SHIELD = 8, PATCH_LIFE = 15;

struct Items {
    bool on = false, crates_ = false;
    std::vector<Crate> crates;
    std::vector<Pad> pads;
    std::vector<Ball> balls;
    std::vector<Patch> patches;
    std::vector<Wolf> wolves;
    Holder h[NSLOT];
    std::vector<Event> events; // cleared by whoever hears them
    std::vector<Puff> puffs;
    World* W = nullptr;
    int level = 1;
    uint seed = 1, tick = 0;
    float cool = 0;    // the player cannot be hit while this runs
    float since = 99;  // since anybody last set something on him
    int hitsMe = 0, hitsThem = 0, used = 0, picked = 0;
    bool botPicks = true; // the tests: whether the player takes parcels and pads
    Pose padPose[3 * 64];

    static float quietFor(int level) { return level == 0 ? 55.f : level == 2 ? 24.f : 42.f; } // rivals leave the player alone this long
    static uint seedOf() {
        uint h = 2166136261u;
        for (char c : CO.id)
            h = (h ^ (uint)(uint8_t)c) * 16777619u;
        return h;
    }
    static bool racing(int play) { return play == PLAY_RACE || play == PLAY_KNOCKOUT || play == PLAY_PRACTICE; }
    static bool face(const World& W) { return W.life && companyOn(W); }

    // ------------------------------------------------------------ placing
    // A spot a rider can take at speed and see coming: on the snow of the piste, clear of everything, and not in a landing
    bool clear(const World& W, float x, float z, float room, const std::vector<V3>& avoid) const {
        if (z < 60 || z > Z_FINISH - 60 || W.pipeAt(x, z, 4.f) || W.gorgeAt(x, z, 12.f) >= 0 || W.deckAt(x, z, 4.f) >= 0 || W.onMark(x, z, 3.f))
            return false;
        float in = 0;
        if (!W.caves.empty() && W.caveAt(x, z, in) >= 0)
            return false;
        if (!CO.open && std::fabs(x - W.xc(z)) > W.hw(z) - 1.2f)
            return false;
        float gx, gz;
        W.grad(x, z, .8f, gx, gz);
        if (gx * gx + gz * gz > .6f)
            return false;
        for (const Obst& o : W.obst)
            if (std::fabs(o.z - z) < 12 && std::hypot(x - o.x, z - o.z) - o.r < room)
                return false;
        for (const World::Rail& q : W.rails) {
            const float rx = x - q.a.x, rz = z - q.a.z, t = mn(q.L, mx(0.f, rx * q.d.x + rz * q.d.z));
            if (std::hypot(rx - q.d.x * t, rz - q.d.z * t) - q.w * .5f < room)
                return false;
        }
        for (const Kick& k : KICKS) { // the ramp, and everything it throws a rider over
            float past, side;
            W.fromLip(k, x, z, past, side);
            if (past > -k.L - 3 && past < 16 + 8 * k.h && std::fabs(side) < k.hw + 2)
                return false;
        }
        for (const Drop& d : DROPS)
            if (z > d.z - 14 && z < d.z + d.len + 10 && std::fabs(x - W.xc(d.z)) < W.hw(d.z) + 6)
                return false;
        for (const auto& q : W.posts)
            if (std::fabs(q.p.z - z) < 3 && std::hypot(q.p.x - x, q.p.z - z) < q.half + 1.2f && std::fabs(std::fabs(q.p.x - x) - q.half) < 1.2f)
                return false;
        if (W.life)
            for (const V3& q : W.life->standing)
                if (std::fabs(q.z - z) < 2.5f && std::fabs(q.x - x) < 2.5f)
                    return false;
        for (const V3& q : avoid)
            if (std::hypot(q.x - x, q.z - z) < 3)
                return false;
        return true;
    }
    // seen from `back` metres up the line, from a rider's height: no roll of the ground and no trunk in between
    static bool seenFrom(const World& W, V3 at, float ex, float ez) {
        const V3 eye = v3(ex, W.H(ex, ez) + 2.2f, ez), d = at - eye;
        for (int i = 1; i < 20; i++) {
            const V3 p = eye + d * (i / 20.f);
            if (W.H(p.x, p.z) > p.y - .1f)
                return false;
        }
        const float len2 = mx(1.f, d.x * d.x + d.z * d.z);
        for (const Obst& o : W.obst)
            if (o.z > mn(eye.z, at.z) - 3 && o.z < mx(eye.z, at.z) + 3) {
                const float u = ((o.x - eye.x) * d.x + (o.z - eye.z) * d.z) / len2;
                if (u > .05f && u < .98f && std::hypot(eye.x + d.x * u - o.x, eye.z + d.z * u - o.z) < o.r + .15f)
                    return false;
            }
        return true;
    }
    static float lineAt(const World& W, int way, float z) { return CO.open && !W.open.ways.empty() ? W.open.x(way, z) : W.lineX(z); }
    static float yawAt(const World& W, int way, float z) { return CO.open && !W.open.ways.empty() ? W.open.yaw(way, z) : W.spineYaw(z); }
    bool near_(V3 p, float d) const {
        for (const Crate& c : crates)
            if (std::hypot(c.p.x - p.x, c.p.z - p.z) < d)
                return true;
        for (const Pad& c : pads)
            if (std::hypot(c.p.x - p.x, c.p.z - p.z) < d)
                return true;
        return false;
    }
    void addCrate(V3 ground, float up) {
        Crate c;
        c.p = ground + UP * up;
        c.look = (int)(hashu(seed + (uint)crates.size() * 37u) % 3u);
        crates.push_back(c);
    }
    bool row(const World& W, int way, float z, int want, const std::vector<V3>& avoid) {
        const float yaw = yawAt(W, way, z), cx = lineAt(W, way, z);
        const V3 across = rightOf(yaw), ahead = headOf(yaw);
        std::vector<V3> got;
        const float bx = lineAt(W, way, mx(2.f, z - 35));
        for (int i = 0; i < want; i++) {
            const float o = (i - (want - 1) * .5f) * 2.5f;
            const float x = cx + across.x * o, zz = z + across.z * o;
            if (!clear(W, x, zz, 1.7f, avoid) || !clear(W, x - ahead.x * 3, zz - ahead.z * 3, 1.f, avoid))
                continue;
            const V3 p = v3(x, W.H(x, zz), zz);
            if (near_(p, 8) || !seenFrom(W, p + UP * .75f, bx, mx(2.f, z - 35)))
                continue;
            got.push_back(p);
        }
        if ((int)got.size() < 3)
            return false;
        for (const V3& p : got)
            addCrate(p, .75f);
        return true;
    }
    bool padRow(const World& W, int way, float z, int want, float side, const std::vector<V3>& avoid) {
        std::vector<Pad> got;
        for (int i = 0; i < want; i++) {
            const float zz = z + 9 * i, yaw = yawAt(W, way, zz), half = CO.open ? (way < (int)W.open.ways.size() ? W.open.half(way, zz) : 8.f) : W.hw(zz);
            const V3 across = rightOf(yaw), ahead = headOf(yaw);
            const float o = side * mn(3.2f, .3f * half), x = lineAt(W, way, zz) + across.x * o, pz = zz + across.z * o;
            const V3 p = v3(x, W.H(x, pz), pz);
            bool ok = !near_(p, 6) && std::fabs(W.fineH(x, pz)) < .07f; // not on the bumps
            for (int k = -1; k <= 1 && ok; k++) // the whole length of it, and no sharp roll under it
                ok = clear(W, x + ahead.x * 2 * k, pz + ahead.z * 2 * k, 1.8f, avoid) &&
                     std::fabs(W.H(x + ahead.x * 2 * k, pz + ahead.z * 2 * k) - p.y - (W.H(x + ahead.x * 2, pz + ahead.z * 2) - W.H(x - ahead.x * 2, pz - ahead.z * 2)) * .5f * k) < .25f;
            if (ok && seenFrom(W, p + UP * .15f, lineAt(W, way, mx(2.f, zz - 22)), mx(2.f, zz - 22)))
                got.push_back({p, yaw});
        }
        if (got.empty())
            return false;
        pads.insert(pads.end(), got.begin(), got.end());
        return true;
    }
    // `avoid`: what Goals has put on the snow
    void plan(World& w, const std::vector<V3>& avoid = {}) {
        W = &w;
        seed = seedOf();
        crates.clear();
        pads.clear();
        Rng R{seed * 3u + 17u};
        const int ways = CO.open ? std::max(1, w.open.ways.empty() ? 1 : w.open.runs) : 1;
        // on a short course, closer together: every race ought to meet two rows
        const float apart = mn(430.f, mx(160.f, (Z_FINISH - 200) / 2.5f));
        for (int way = 0; way < ways; way++) {
            const float from = CO.open && !w.open.ways.empty() ? mx(0.f, w.open.ways[(size_t)way].z0) : 0.f,
                        to = CO.open && !w.open.ways.empty() ? mn(Z_FINISH, w.open.ways[(size_t)way].z1) : Z_FINISH;
            int n = 0;
            for (float z = from + mn(190.f, (to - from) * .3f) + R.r(0, 30); z < to - 90; z += apart + R.r(-apart * .15f, apart * .15f)) {
                const int want = 3 + (int)(R() * 2.99f);
                for (float d : {0.f, 14.f, -14.f, 28.f, -28.f, 45.f, -45.f, 62.f, 80.f, 100.f, 125.f})
                    if (row(w, way, z + d, want, avoid)) {
                        n++;
                        break;
                    }
            }
            // boost chevrons between the rows, one to three in a line, now this side of the line and now that
            for (float z = from + mn(100.f, (to - from) * .2f) + R.r(0, 40); z < to - 80; z += apart * .9f + R.r(-40, 40)) {
                const int want = 1 + (int)(R() * 2.99f);
                const float side = R() < .5f ? -1.f : 1.f;
                bool done = false;
                for (float d : {0.f, 18.f, -18.f, 36.f, -36.f, 60.f, -60.f, 85.f, 120.f})
                    for (float s : {side, -side, 0.f})
                        if (!done && pads.size() < 60)
                            done = padRow(w, way, z + d, want, s, avoid);
            }
        }
        // the harder lines: a parcel in the air off a kicker or two, and one over the far half of a rail or two
        int air = 0, rail = 0;
        for (size_t i = 0; i < KICKS.size() && air < 3; i += 2) {
            const Kick& k = KICKS[i];
            if (k.z < 60 || k.z > Z_FINISH - 80 || W->gorgeAt(W->xc(k.z), k.z, 25) >= 0)
                continue;
            const V3 lip = w.atLip(k, 0, 0), over = w.atLip(k, 3.5f, 0);
            const float up = mx(.9f, lip.y - over.y + .7f);
            if (!near_(over, 8))
                addCrate(over, mn(up, 2.6f)), air++;
        }
        for (size_t i = 0; i < w.rails.size() && rail < 3; i += 3) {
            const auto& q = w.rails[i];
            const V3 m = q.a + q.d * (q.L * .65f);
            const float top = q.top(q.L * .65f);
            if (!q.rideOn || m.z < 60 || m.z > Z_FINISH - 80 || near_(m, 8) || top - w.H(m.x, m.z) > 2.2f)
                continue;
            addCrate(v3(m.x, w.H(m.x, m.z), m.z), mx(.75f, top - w.H(m.x, m.z) + .65f)), rail++;
        }
    }

    // ------------------------------------------------------------ a run
    // plan() first. `play` decides what there is: parcels where there is somebody to use them on, chevrons there and in free ride
    void begin(int play, int lv, bool wanted) {
        on = wanted && play == PLAY_RACE; // Mad Racing is a race; no other way of riding has any of this
        crates_ = on;
        level = lv;
        balls.clear(), patches.clear(), wolves.clear(), events.clear(), puffs.clear();
        for (auto& q : h)
            q = Holder();
        for (auto& c : crates)
            c.back = 0, c.pose = c.ring = Pose();
        for (auto& p : padPose)
            p = Pose();
        cool = 0;
        since = 99;
        tick = 0;
        hitsMe = hitsThem = used = picked = 0;
    }
    void stop() { begin(PLAY_SCORE, 1, false); }

    // ------------------------------------------------------------ everybody on the snow
    struct Who {
        int id;
        Sim* s;           // null for a rider of the face
        Life::Rider* c;   // and him
        V3 p, v;
        float dir, spd, along;
        bool air, ok; // ok: riding, and there to be hit
    };
    std::vector<Who> who;
    void roll(Sim& me, Field& f) {
        who.clear();
        auto add = [&](int id, Sim& s, bool out) {
            who.push_back({id, &s, nullptr, s.p, headOf(s.dir) * s.spd, s.dir, s.spd, W->along(s.p.z), s.air, !out && s.phase == RIDE});
        };
        add(0, me, me.out);
        for (auto& q : f.r)
            add(1 + q.who, q.s, q.out);
        if (crates_ && face(*W) && W->life->company)
            for (size_t i = 0; i < W->life->riders.size(); i++) {
                Life::Rider& q = W->life->riders[i];
                if (!q.placed || std::fabs(q.z - me.p.z) > 200)
                    continue;
                const V3 p = riderAt(*W, q, q.z), n = riderAt(*W, q, q.z + 1);
                const float dir = std::atan2(n.x - p.x, n.z - p.z);
                who.push_back({COMPANY + (int)i, nullptr, &q, p, headOf(dir) * q.sp, dir, q.sp, p.z, false, true});
            }
    }
    Who* find(int id) {
        for (auto& q : who)
            if (q.id == id)
                return &q;
        return nullptr;
    }
    static std::string nameOf(int id) { return id == 0 ? std::string("you") : id < NSLOT ? std::string(PEOPLE[id - 1].name) : std::string("a rider"); }
    Holder* holder(int id) { return id >= 0 && id < NSLOT ? &h[id] : nullptr; }
    void event(int cue, V3 p, bool mine) {
        if (events.size() < 32)
            events.push_back({cue, p, mine});
    }

    // ------------------------------------------------------------ puffs: snow, and scraps of wrapping paper
    static float dyed(V3 c) { return (float)(((int)(sat(c.x) * 255 + .5f) << 16) | ((int)(sat(c.y) * 255 + .5f) << 8) | (int)(sat(c.z) * 255 + .5f)); }
    void spray(V3 p, V3 v, float r, float a, float life, float dye = 0, float hot = 0) {
        if (puffs.size() >= 260)
            return;
        Puff q{p, v, r, a, 6.28f * u01(hashu(seed + (uint)puffs.size() * 131u + tick)), 0, life};
        q.dye = dye, q.hot = hot;
        puffs.push_back(q);
    }
    void burst(V3 p, V3 on_, int snow, int paper) {
        uint k = hashu(tick * 977u + (uint)p.z);
        auto r = [&] { return u01(k = hashu(k + 1)) * 2 - 1; };
        for (int i = 0; i < snow; i++)
            spray(p + v3(r(), r(), r()) * .25f, on_ * (.45f + .2f * r()) + v3(r() * 3, 1.2f + r() * 2, r() * 3), .22f + .14f * r(), .85f, .7f + .25f * r());
        static const V3 PAPER[4] = {{.95f, .08f, .35f}, {1.f, .55f, .02f}, {.1f, .75f, .3f}, {.98f, .95f, .4f}};
        for (int i = 0; i < paper; i++)
            spray(p + v3(r(), r(), r()) * .2f, on_ * (.55f + .2f * r()) + v3(r() * 4.5f, 2.5f + r() * 2, r() * 4.5f), .06f + .025f * r(), 1, .9f + .3f * r(),
                  dyed(PAPER[i % 4]), .35f);
    }

    // ------------------------------------------------------------ what a hit does
    // a chevron's free push: a clean landing's own shove
    static void kick(Sim& s, float k, float secs) {
        s.shoveK = s.shove > 0 ? mx(k, s.shoveK) : k;
        s.shove = mx(s.shove, secs);
    }
    // the candy cane: the meter full and the turbo lit with its whole kick, as a press would light it (Sim::nitroStep), in the
    // air waiting for the snow. It burns the least a kick costs and leaves him the rest
    static void turbo(Sim& s) {
        s.boost = 1;
        if (!s.deep) {
            kick(s, 1, 2.2f);
            return;
        }
        s.burning = s.burnLatch = true;
        s.burnSpent = s.burnT = s.burnGap = 0;
        s.burnOwed = .35f; // a good second of it
        s.kickLeft = Sim::NITRO_KICK;
        s.pulse.nitro = true;
    }
    // a fall by the game's own rules, up again sooner than from one of his own, and half the meter left to him
    static bool fell(Sim& s, const char* why, float tumble) {
        if (s.tumbleT > 0 || s.phase != RIDE || s.invuln > 1)
            return false;
        const float had = s.boost;
        const int was = s.crashes;
        s.crash(why);
        if (s.crashes == was)
            return false;
        s.boost = had * .5f;
        s.tumbleT = tumble / s.kit.tough;
        s.invuln = mx(s.invuln, tumble + 1);
        return true;
    }
    // where rider `id` stands among Field's rivals, or -1
    static int rivalAt(const Field& f, int id) {
        for (size_t i = 0; i < f.r.size(); i++)
            if (1 + f.r[i].who == id)
                return (int)i;
        return -1;
    }
    // what is not a knock-over still pays the player: points where the score counts, then glow, then turbo
    static void payMine(Sim& me, long pts, float shine, float fuel, const std::string& line) {
        me.earn(pts, shine, fuel);
        me.say(line, me.scores() ? "+" + Sim::commas(pts) : "", 1);
    }
    bool shielded() const { return cool > 0; }
    void hitPlayer() {
        cool = SHIELD;
        hitsMe++;
    }
    // a snowball or a wolf has reached somebody. False if it could not have him
    bool knockOver(Sim& me, Field& f, Who& t, int from, int kind) {
        const bool wolf = kind == WOLF;
        if (t.id == 0) {
            if (shielded() || me.invuln > 1 || me.tumbleT > 0)
                return false;
            const std::string by = from == 0 ? "" : nameOf(from);
            if (wolf || me.wobble > .2f) {
                const float had = me.spd;
                if (!fell(me, wolf ? "Bowled over by a wolf" : from ? "Snowballed" : "Ran into your own", .7f))
                    return false;
                const float k = mx(1.f, had * .6f / mx(.1f, me.spd)); // he slides on: more of his speed is left than after a fall of his own
                me.spd *= k, me.v.x *= k, me.v.z *= k;
                h[0].stars = 1.4f;
            } else { // a stumble: ride it out, or go down by the game's own rules
                me.wobble = 1.3f;
                me.spd *= .84f;
                me.v = me.v * .84f;
                me.pulse.hit = true;
                me.pulse.knock = KNOCK_SNOWMAN;
                me.say(by.empty() ? "Snowballed" : "Snowballed by " + by, "Ride it out", 2);
                h[0].stars = .9f;
            }
            hitPlayer();
            return true;
        }
        if (t.s) { // Field pays the player and says who is down
            const int i = rivalAt(f, t.id);
            if (i < 0 || !f.floorRider(me, i, wolf ? "Wolf" : "Snowballed", from == 0))
                return false;
            f.r[(size_t)i].ridden = 0; // his own next mistake is put off
            if (Holder* q = holder(t.id))
                q->stars = 1.5f;
        } else {
            if (t.c->stopT > 0)
                return false;
            t.c->stopT = 3.5f, t.c->wob = 1, t.c->knockT = 1;
            if (from == 0)
                payMine(me, 1000, .08f, .12f, "A rider down");
        }
        hitsThem++;
        if (from != 0 && len(t.p - me.p) < 40 && me.phase == RIDE)
            me.say(nameOf(t.id) + " is down", "", 0);
        return true;
    }

    // ------------------------------------------------------------ using one
    // who is next ahead of `from`, along the hill
    Who* nextAhead(const Who& from, float within) {
        Who* best = nullptr;
        for (auto& q : who)
            if (q.ok && q.id != from.id && q.along > from.along - 1 && q.along - from.along < within && (!best || q.along < best->along))
                best = &q;
        return best;
    }
    // the one in a narrow cone before (or behind) him: what a snowball homes on
    Who* inCone(const Who& from, V3 way, float within, float cone) {
        Who* best = nullptr;
        float least = 1e9f;
        for (auto& q : who) {
            if (!q.ok || q.id == from.id)
                continue;
            const V3 d = q.p - from.p;
            const float dist = std::hypot(d.x, d.z);
            if (dist > within || dist < .5f)
                continue;
            const float c = (d.x * way.x + d.z * way.z) / dist;
            if (c > cone && dist * (1.2f - c) < least)
                least = dist * (1.2f - c), best = &q;
        }
        return best;
    }
    // so many times in one run and no more, however long it is: a race is not to be lost to parcels
    bool spared() const { return hitsMe >= (level == 0 ? 1 : level == 2 ? 3 : 2); }
    bool mayAim(int from, int to) const { return from == 0 || to != 0 || (!spared() && cool <= 0 && since > quietFor(level) && !onTheWay()); }
    bool onTheWay() const {
        for (auto& b : balls)
            if (b.to == 0 && b.from != 0)
                return true;
        for (auto& w : wolves)
            if (w.to == 0 && w.gone < 0)
                return true;
        return false;
    }
    // id's item, used. `back`: thrown behind. False if there is nothing to use it on, and it is kept
    bool use(Sim& me, Field& f, int id, bool back) {
        Holder* q = holder(id);
        Who* m = find(id);
        if (!q || !m || !q->item || !m->ok || (m->s && m->s->tumbleT > 0))
            return false;
        Sim& s = *m->s;
        const V3 ahead = headOf(s.dir), rt = rightOf(s.dir);
        const bool mine = id == 0;
        switch (q->item) {
        case SNOWBALL: {
            const V3 way = back ? ahead * -1 : ahead;
            Who* t = inCone(*m, way, back ? 22.f : 40.f, .93f);
            if (t && !mayAim(id, t->id))
                t = nullptr;
            float gx, gz;
            W->grad(s.p.x, s.p.z, 2.f, gx, gz);
            const float speed = back ? mx(4.f, 20 - s.spd) : s.spd + 20; // over the ground: a throw behind is left for them to ride into
            const V3 dir = back && s.spd > 20 ? ahead : way;
            Ball b{s.p + UP * 1.15f + way * .6f, dir * speed, id, t ? t->id : -1};
            b.v.y = (gx * dir.x + gz * dir.z) * speed + 1.2f;
            balls.push_back(b);
            if (t && t->id == 0)
                since = 0;
            event(C_THROW, b.p, mine);
            break;
        }
        case GUM: {
            int got = 0;
            for (auto& t : who)
                if (t.ok && t.id != id && t.along > m->along) {
                    if (t.id == 0) {
                        if (shielded() || spared() || since <= quietFor(level))
                            continue;
                        since = 0;
                        hitPlayer();
                        me.say("Sticky boards from " + nameOf(id), "", 2);
                    }
                    if (Holder* o = holder(t.id))
                        o->gum = t.id ? 4.2f : 2.6f, o->gumFrom = t.spd; // a breath shorter on the player: it is less fun to sit through
                    else
                        t.c->sp *= .5f;
                    event(C_GUM, t.p, mine || t.id == 0);
                    got++;
                }
            if (!got)
                return false;
            if (mine) {
                payMine(me, 250 * got, mn(.1f, .02f * got), mn(.15f, .03f * got), got == 1 ? "1 rider gummed up" : std::to_string(got) + " riders gummed up");
            }
            event(C_GUM, s.p, mine);
            break;
        }
        case SLICK: {
            const V3 p = s.p - ahead * 2.6f;
            patches.push_back({v3(p.x, W->H(p.x, p.z), p.z), s.dir, 0, id});
            event(C_SLICK, p, mine);
            break;
        }
        case WOLF: {
            Who* t = nextAhead(*m, 220);
            if (!t || !mayAim(id, t->id)) {
                if (mine)
                    me.say("Nobody ahead to chase", "", 0);
                return false;
            }
            // out of whichever side has the nearer trees
            float side = (hashu(tick + (uint)id) & 1u) ? 1.f : -1.f;
            if (!CO.open)
                side = s.p.x + rt.x * 5 > W->xc(s.p.z) ? (rt.x > 0 ? 1.f : -1.f) : (rt.x > 0 ? -1.f : 1.f);
            V3 p = s.p + rt * (side * 8) - ahead * 2.f;
            p.y = W->H(p.x, p.z);
            Wolf w{p, ahead, id, t->id};
            w.arrive = mx(3.f, mn(5.f, len(t->p - p) / 14));
            wolves.push_back(w);
            if (t->id == 0)
                since = 0;
            event(C_HOWL, p, mine || t->id == 0);
            burst(p + UP * .5f, ahead * 6, 14, 0);
            break;
        }
        case CANDY:
            turbo(s);
            event(C_CANDY, s.p, mine);
            burst(s.p + UP * .9f, m->v, 0, 14);
            break;
        }
        used++;
        if (--q->count <= 0)
            q->item = NONE, q->count = 0;
        else
            q->think = .5f + 1.2f * u01(hashu(seed + tick)) + (level == 0 ? 3.f : 0.f);
        return true;
    }

    // what a parcel holds, by where he is in the running: 0 leading .. 1 last. Leading it is mostly something to keep them off
    static Kind deal(float back, float roll) {
        static const float LEAD[NKIND] = {0, 40, 4, 38, 4, 14}, LAST[NKIND] = {0, 16, 26, 6, 27, 25};
        float sum = 0, w[NKIND] = {};
        for (int k = 1; k < NKIND; k++)
            sum += w[k] = lrp(LEAD[k], LAST[k], back);
        float at = roll * sum;
        for (int k = 1; k < NKIND; k++)
            if ((at -= w[k]) <= 0)
                return (Kind)k;
        return CANDY;
    }
    float backOf(const Who& m) const { // 0 in front .. 1 last; the middle with nobody to race
        int ahead = 0, of = 0;
        for (auto& q : who)
            if (q.id != m.id && q.id < NSLOT && q.ok)
                of++, ahead += q.along > m.along;
        return of ? (float)ahead / of : .5f;
    }
    void give(int id, Kind k) {
        if (Holder* q = holder(id)) {
            q->item = k;
            q->count = k == SNOWBALL ? 3 : 1;
            q->shuffle = id ? 0 : .7f;
            q->held = 0;
            const float u = u01(hashu(seed + tick * 7u + (uint)id));
            q->think = level == 0 ? 6 + 8 * u : level == 2 ? .8f + u : 1.3f + 1.6f * u;
        }
    }

    // ------------------------------------------------------------ one tick, after the player's and the field's
    void step(Sim& me, Field& f, float dt) {
        if (!on || !W)
            return;
        tick++;
        cool = mx(0.f, cool - dt);
        since += dt;
        for (size_t i = 0; i < puffs.size();) {
            Puff& p = puffs[i];
            p.age += dt;
            p.v = p.v * (1 - 2.2f * dt) - UP * ((p.dye > 0 ? 6.f : 3.f) * dt);
            p.p = p.p + p.v * dt;
            if (p.age >= p.life)
                p = puffs.back(), puffs.pop_back();
            else
                i++;
        }
        if (f.holding() || me.lined)
            return;
        roll(me, f);

        // ---- parcels and chevrons
        if (crates_)
            for (auto& c : crates) {
                if (c.back > 0) {
                    c.back -= dt;
                    continue;
                }
                for (auto& t : who) {
                    if (!t.s || !t.ok || std::fabs(t.p.z - c.p.z) > 3 || (t.id == 0 && !botPicks))
                        continue;
                    const float dx = t.p.x - c.p.x, dz = t.p.z - c.p.z;
                    if (dx * dx + dz * dz > 1.15f * 1.15f || std::fabs(t.p.y + .75f - c.p.y) > 1.5f || t.s->tumbleT > 0)
                        continue;
                    c.back = BACK_IN;
                    burst(c.p, t.v, t.id == 0 ? 10 : 6, t.id == 0 ? 22 : 12);
                    event(C_BURST, c.p, t.id == 0);
                    Holder& q = h[t.id];
                    if (!q.item) { // one at a time
                        const Kind k = deal(backOf(t), u01(hashu(seed + (uint)(&c - crates.data()) * 7919u + (uint)t.id * 271u + (uint)q.got++ * 31u)));
                        give(t.id, k);
                        picked++;
                        if (t.id == 0)
                            event(C_GOT, c.p, true);
                    }
                    break;
                }
            }
        for (auto& t : who) {
            if (!t.s || (t.id == 0 && !botPicks))
                continue;
            bool over = false;
            if (t.ok && !t.air && t.s->tumbleT <= 0)
                for (auto& p : pads) {
                    if (std::fabs(t.p.z - p.p.z) > 3 || std::fabs(t.p.y - p.p.y) > 1)
                        continue;
                    const V3 d = t.p - p.p;
                    if (std::fabs(dot(d, rightOf(p.yaw))) < 1.5f && std::fabs(dot(d, headOf(p.yaw))) < 2.4f) {
                        over = true;
                        break;
                    }
                }
            Holder& q = h[t.id];
            if (over && !q.onPad) {
                kick(*t.s, .75f, 1.2f);
                event(C_PAD, t.p, t.id == 0);
                if (t.id == 0)
                    burst(t.p + UP * .1f, t.v, 8, 0);
            }
            q.onPad = over;
        }

        // ---- the rivals think
        for (auto& t : who) {
            if (t.id <= 0 || t.id >= NSLOT || !t.ok)
                continue;
            Holder& q = h[t.id];
            if (!q.item)
                continue;
            q.held += dt;
            if ((q.think -= dt) > 0)
                continue;
            bool back = false, go = false;
            if (q.item == SNOWBALL) {
                const V3 way = headOf(t.dir);
                Who* a = inCone(t, way, 30, .95f);
                Who* b = a ? nullptr : inCone(t, way * -1, 14, .93f);
                Who* at = a ? a : b;
                go = at && mayAim(t.id, at->id);
                back = b != nullptr;
                if (!go && q.held > 14)
                    q.count = 1, go = !inCone(t, way, 40, .93f); // the last one into the snow
            } else if (q.item == GUM) {
                for (auto& o : who)
                    go |= o.ok && o.id != t.id && o.along > t.along + 3;
            } else if (q.item == SLICK) {
                for (auto& o : who)
                    go |= o.ok && o.id != t.id && o.along < t.along - 4 && o.along > t.along - 30;
                go |= q.held > 9;
                // with the player close behind it is set at him, and rationed like anything else that is
                if (Who* p = find(0); go && p && p->along < t.along && p->along > t.along - 60) {
                    if (!mayAim(t.id, 0))
                        go = false;
                    else
                        since = 0;
                }
            } else if (q.item == WOLF) {
                Who* a = nextAhead(t, 90);
                go = a && mayAim(t.id, a->id);
            } else
                go = std::fabs(t.s->steerS) < .4f && !t.air;
            if (go)
                use(me, f, t.id, back);
            else if (q.held > 20)
                q.item = NONE, q.count = 0;
            else
                q.think = .25f;
        }

        // ---- gum and oil under boards
        for (auto& t : who) {
            Holder* q = holder(t.id);
            if (!q)
                continue;
            q->stars = mx(0.f, q->stars - dt);
            q->shuffle = mx(0.f, q->shuffle - dt);
            if (!t.s || !t.ok) {
                q->gum = q->slip = 0;
                continue;
            }
            Sim& s = *t.s;
            if (q->gum > 0) {
                q->gum -= dt;
                const float cap = q->gumFrom * (1 - .3f * sat(q->gum / 1.5f));
                if (s.spd > cap) {
                    const float to = mx(cap, s.spd - 12 * dt), k = to / mx(.01f, s.spd);
                    s.spd = to;
                    s.v.x *= k, s.v.z *= k;
                }
                if ((tick + (uint)t.id * 5u) % 14 == 0 && !s.air)
                    spray(s.p + UP * .06f, t.v * .6f, .07f, .9f, .35f, dyed(v3(1, .32f, .62f)), .15f);
            }
            if (q->slip > 0) {
                q->slip -= dt;
                s.spd *= 1 - .22f * dt;
                if (!s.air) {
                    s.dir += q->slipSide * .22f * dt * (q->slip > .5f ? 1.f : -1.f);
                    s.wobble = mx(s.wobble, .5f);
                }
            }
        }
        // ---- the patches
        for (size_t i = 0; i < patches.size(); i++) {
            Patch& p = patches[i];
            p.age += dt;
            for (auto& t : who) {
                if (!t.ok || t.air || std::fabs(t.p.z - p.p.z) > 2 || std::hypot(t.p.x - p.p.x, t.p.z - p.p.z) > 1.15f || std::fabs(t.p.y - p.p.y) > 1)
                    continue;
                const unsigned long long bit = 1ull << (t.id < NSLOT ? t.id : NSLOT + (t.id - COMPANY) % 48);
                if ((p.had & bit) || (t.id == p.from && p.age < 1.5f) || (t.s && (t.s->grind >= 0 || t.s->tumbleT > 0)) || (t.id == 0 && (shielded() || (spared() && p.from != 0))))
                    continue;
                p.had |= bit;
                event(C_SLIP, t.p, t.id == 0 || p.from == 0);
                burst(t.p + UP * .2f, t.v, 8, 0);
                if (Holder* q = holder(t.id)) {
                    q->slip = 1.1f;
                    q->slipSide = (hashu(tick + (uint)t.id) & 1u) ? 1.f : -1.f;
                    if (const int i = t.id ? rivalAt(f, t.id) : -1; i >= 0)
                        f.hinder(i, .86f, 1.f);
                    else {
                        t.s->spd *= .92f;
                        t.s->wobble = mx(t.s->wobble, 1.f);
                    }
                    t.s->v = t.s->v * (t.id ? .86f : .92f);
                } else {
                    t.c->stopT = mx(t.c->stopT, 2.f), t.c->wob = 1;
                }
                if (t.id == 0) {
                    hitPlayer();
                    me.say(p.from == 0 ? "Your own oil" : "Oil from " + nameOf(p.from), "Ride it out", 2);
                } else {
                    hitsThem++;
                    if (p.from == 0)
                        payMine(me, 500, .05f, .1f, "Slicked " + nameOf(t.id));
                }
            }
        }
        patches.erase(std::remove_if(patches.begin(), patches.end(), [](const Patch& p) { return p.age > PATCH_LIFE; }), patches.end());

        // ---- snowballs
        for (size_t i = 0; i < balls.size();) {
            Ball& b = balls[i];
            b.age += dt;
            bool done = b.age > 2.6f;
            if (Who* t = b.to >= 0 ? find(b.to) : nullptr; t && t->ok) {
                // gentle homing: it can come round only so fast, and gives up on one who has got out of its way
                const V3 aim = t->p + UP * .8f + t->v * .08f;
                const V3 d = aim - b.p;
                const float flat = std::hypot(d.x, d.z), sp = std::hypot(b.v.x, b.v.z);
                if (flat > .3f && sp > 1) {
                    const float now = std::atan2(b.v.x, b.v.z), want = std::atan2(d.x, d.z);
                    const float off = wrapA(want - now);
                    if (std::fabs(off) < .32f) {
                        const float turned = now + mx(-.5f * dt, mn(.5f * dt, off));
                        b.v.x = std::sin(turned) * sp, b.v.z = std::cos(turned) * sp;
                        b.v.y += mx(-25.f, mn(25.f, (d.y * sp / mx(1.f, flat) - b.v.y) * 6)) * dt;
                    } else
                        b.to = -1;
                }
            } else
                b.v.y -= 7 * dt;
            const V3 was = b.p;
            b.p = b.p + b.v * dt;
            if (b.to >= 0) { // one after somebody rides up over a roll in the snow; a bank still stops it
                const float g = W->H(b.p.x, b.p.z);
                if (b.p.y < g + .45f && b.p.y > g - .5f)
                    b.p.y = g + .45f;
            }
            if (!done)
                for (auto& t : who) {
                    if (!t.ok || (t.id == b.from && b.age < .5f) || std::fabs(t.p.z - b.p.z) > 3)
                        continue;
                    const V3 c = t.p + UP * .75f, step_ = b.p - was;
                    const float u = sat(dot(c - was, step_) / mx(1e-6f, dot(step_, step_)));
                    const V3 near__ = was + step_ * u - c;
                    if (std::hypot(near__.x, near__.z) < .75f && std::fabs(near__.y) < 1.f && knockOver(me, f, t, b.from, SNOWBALL)) {
                        burst(b.p, t.v, 16, 0);
                        event(C_SPLAT, b.p, t.id == 0 || b.from == 0);
                        done = true;
                        break;
                    }
                }
            if (!done) { // the ground, or a trunk
                bool splat = b.p.y < W->H(b.p.x, b.p.z) + .1f;
                const int k = (int)((b.p.z + 60) / 8);
                for (int q = std::max(0, k - 1); !splat && q <= std::min((int)W->bins.size() - 1, k + 1); q++)
                    for (int n : W->bins[(size_t)q]) {
                        const Obst& o = W->obst[(size_t)n];
                        if (std::hypot(b.p.x - o.x, b.p.z - o.z) < o.r + .15f && b.p.y < o.y + o.h) {
                            splat = true;
                            break;
                        }
                    }
                if (splat) {
                    burst(b.p, {0, 0, 0}, 10, 0);
                    event(C_SPLAT, b.p, b.from == 0);
                    done = true;
                }
            }
            if (!done && tick % 3 == 0)
                spray(b.p, b.v * .1f, .13f, .55f, .28f);
            if (done)
                balls.erase(balls.begin() + (long)i);
            else
                i++;
        }

        // ---- wolves
        for (size_t i = 0; i < wolves.size();) {
            Wolf& w = wolves[i];
            w.age += dt;
            const V3 was = w.p;
            Who* t = w.gone < 0 ? find(w.to) : nullptr;
            if (w.gone < 0 && (!t || !t->ok))
                w.gone = 0;
            if (w.gone < 0) {
                // it keeps the pace of its man and closes what is left in the time it has, so that it is there when it said
                const float left = mx(dt, w.arrive - w.age);
                const V3 gap = t->p - w.p;
                w.p.x += t->v.x * dt + gap.x * mn(1.f, dt / mx(.12f, left));
                w.p.z += t->v.z * dt + gap.z * mn(1.f, dt / mx(.12f, left));
                if (std::hypot(t->p.x - w.p.x, t->p.z - w.p.z) < 1.1f && w.age > 2) {
                    if (knockOver(me, f, *t, w.from, WOLF))
                        burst(t->p + UP * .5f, t->v * .7f, 20, 0), event(C_GROWL, t->p, t->id == 0 || w.from == 0);
                    w.gone = 0;
                } else if (w.age > w.arrive + 3)
                    w.gone = 0;
            } else { // off into the forest, on its own side of the run
                const float out = w.p.x > lineAt(*W, 0, w.p.z) ? 1.f : -1.f;
                const V3 to = norm(v3(out * 1.6f, 0, .8f));
                w.way = norm(w.way + (to - w.way) * mn(1.f, 4 * dt));
                w.p = w.p + w.way * ((14 + 10 * mx(0.f, 1 - w.gone)) * dt);
                w.gone += dt;
            }
            // round the trunks as the animals go
            const int k = (int)((w.p.z + 60) / 8);
            for (int q = std::max(0, k - 1); q <= std::min((int)W->bins.size() - 1, k + 1); q++)
                for (int n : W->bins[(size_t)q]) {
                    const Obst& o = W->obst[(size_t)n];
                    const float dx = w.p.x - o.x, dz = w.p.z - o.z, d = std::hypot(dx, dz), room = o.r + .45f;
                    if (d < room && d > .01f)
                        w.p.x = o.x + dx / d * room, w.p.z = o.z + dz / d * room;
                }
            w.p.y = W->H(w.p.x, w.p.z);
            const V3 moved = v3(w.p.x - was.x, 0, w.p.z - was.z);
            if (w.gone < 0 && len(moved) > 1e-4f)
                w.way = norm(w.way + (norm(moved) - w.way) * mn(1.f, 10 * dt));
            w.phase = std::fmod(w.phase + mn(16.f, len(moved) / dt * .9f + 6) * dt, 2 * PI * 64);
            if (tick % 4 == 0)
                spray(w.p - w.way * .5f + UP * .15f, w.way * 3 + UP * .9f, .2f, .7f, .5f);
            if (w.gone > 3.2f)
                wolves.erase(wolves.begin() + (long)i);
            else
                i++;
        }
    }
    // the player's button
    bool useMine(Sim& me, Field& f, bool back) {
        if (!on || !h[0].item || h[0].shuffle > 0 || me.phase != RIDE || f.holding())
            return false;
        roll(me, f);
        return use(me, f, 0, back);
    }
    Threat threat(const Sim& me) const {
        Threat t;
        float near__ = 1e9f;
        auto look = [&](V3 p, int kind) {
            const V3 d = p - me.p;
            const float dist = std::hypot(d.x, d.z);
            if (dist < near__)
                near__ = dist, t = {kind, wrapA(std::atan2(d.x, d.z) - me.dir), dist};
        };
        for (auto& b : balls)
            if (b.to == 0 && b.from != 0)
                look(b.p, SNOWBALL);
        for (auto& w : wolves)
            if (w.to == 0 && w.gone < 0)
                look(w.p, WOLF);
        return t;
    }
    // how far round a slicked rider is, for the picture: one whole turn
    float spin(int id) const {
        if (id < 0 || id >= NSLOT || h[id].slip <= 0)
            return 0;
        return h[id].slipSide * 2 * PI * ss(0, 1, 1 - h[id].slip / 1.1f);
    }
};
} // namespace items

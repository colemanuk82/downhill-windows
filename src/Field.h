// DOWNHILL - the others on the mountain: five named riders who race, train and hold the records, the ghost of your best run, and the
// medals and the tour built out of them. No GPU and no window in here; every rival is a Sim of his own, ridden by the autopilot.
#pragma once
#include <array>
#include <cstdio>
#include "Sim.h"

struct Suit {
    F4 jacket, pants, helmet;
};
struct Person {
    const char* name;
    const char* country;
    Suit suit;
    float speed;  // m/s^2 on top of what the hill gives
    float slalom; // share of the reference time
    float tricks; // share of the reference score
    float hud[3]; // the same jacket, as the interface draws it
};
static const int NRIVAL = 5;
static const Person PEOPLE[NRIVAL] = {
    {"Mika", "Finland", {{.020f, .150f, .62f, 1}, {.52f, .54f, .56f, 1}, {.75f, .78f, .80f, 1}}, .34f, .985f, .95f, {.30f, .60f, 1.f}},
    {"Yuna", "Japan", {{.62f, .035f, .24f, 1}, {.055f, .050f, .075f, 1}, {.66f, .64f, .66f, 1}}, .22f, 1.010f, 1.45f, {1.f, .42f, .70f}},
    {"Bastien", "France", {{.055f, .40f, .075f, 1}, {.16f, .12f, .070f, 1}, {.045f, .20f, .060f, 1}}, .10f, .965f, .80f, {.40f, .90f, .42f}},
    {"Dax", "United States", {{.74f, .47f, .010f, 1}, {.030f, .055f, .16f, 1}, {.030f, .031f, .034f, 1}}, -.02f, 1.050f, 1.20f, {1.f, .84f, .20f}},
    {"Ingrid", "Norway", {{.25f, .060f, .50f, 1}, {.36f, .37f, .40f, 1}, {.40f, .10f, .62f, 1}}, -.12f, 1.020f, .65f, {.74f, .50f, 1.f}},
};
static const int NLEVELS = 3;
static const char* const LEVEL_NAMES[NLEVELS] = {"Cruising rivals", "Quick rivals", "Fierce rivals"};

static const char* const PLAY_NAMES[NPLAY] = {"Score run", "Race", "Time trial", "Slalom", "Practice", "Freeride"};
static const char* const PLAY_NOTES[NPLAY] = {
    "Gates, tricks and the clock, all for points",
    "Six riders, one line. Gates and clean landings give you speed",
    "You against the clock and the ghost of your best run",
    "Between every pair of poles. A miss costs three seconds",
    "Others on the hill, no result. Mark a spot and ride it again",
    "The mountain to yourself, on or off the piste"};
static bool canPlay(int play, const World& W) {
    if (play == PLAY_SLALOM)
        return !W.poles.empty();
    if (play == PLAY_RACE)
        return CO.mode == MODE_RACE || CO.mode == MODE_PARK;
    return true;
}

// ---------------------------------------------------------------- medals: what a tidy machine run does here today, and how far past it
struct Par {
    float race = 0, slalom = 0;
    long score = 0;
    static Sim ride(World& W, int play, bool tricks) {
        Sim s;
        s.rival = s.deep = true;
        s.play = play;
        s.reset(&W);
        s.start();
        for (int i = 0; s.phase == RIDE && i < 120 * 260; i++) {
            s.step(autopilot(s, tricks));
            s.stamps.clear();
            s.pulse = Pulse();
        }
        return s;
    }
    void measure(World& W) {
        race = ride(W, PLAY_TRIAL, false).clock;
        const Sim s = ride(W, PLAY_SCORE, true);
        score = s.score;
        slalom = 0;
        if (!W.poles.empty()) {
            const Sim q = ride(W, PLAY_SLALOM, false);
            slalom = q.clock + q.penalty;
        }
    }
    // 1 gold, 2 silver, 3 bronze, 0 nothing yet
    int medal(int play, float time, long pts) const {
        if (play == PLAY_SCORE)
            return pts <= 0 ? 0 : pts >= target(1) ? 1 : pts >= target(2) ? 2 : pts >= target(3) ? 3 : 0;
        if (play != PLAY_TRIAL && play != PLAY_SLALOM)
            return 0;
        return time <= 0 ? 0 : time <= limit(play, 1) ? 1 : time <= limit(play, 2) ? 2 : time <= limit(play, 3) ? 3 : 0;
    }
    long target(int m) const { return std::lround(score * (m == 1 ? 1.15 : m == 2 ? .75 : .40) / 500) * 500; }
    float limit(int play, int m) const {
        const float r = play == PLAY_SLALOM ? slalom : race;
        return std::round(r * (m == 1 ? .97f : m == 2 ? 1.03f : 1.13f) * 10) / 10;
    }
};
static const char* const MEDALS[4] = {"", "Gold", "Silver", "Bronze"};

// ---------------------------------------------------------------- the ghost
struct Ghost {
    static constexpr float HZ = 30;
    std::vector<Body> track, best;
    float bestTime = 0;
    void begin() { track.clear(); }
    void record(const Sim& s) {
        if (s.phase == RIDE && track.size() < 30 * 400 && s.clock * HZ >= (float)track.size())
            track.push_back(s.cur);
    }
    bool at(float clock, Body& b) const {
        const float f = clock * HZ;
        const size_t i = (size_t)mx(0, f);
        if (best.size() < 2 || i + 1 >= best.size())
            return false;
        b = blend(best[i], best[i + 1], f - (float)i);
        return true;
    }
    // seconds behind (+) or ahead (-) of the ghost at this point of the hill
    bool gap(const Sim& s, float& g) const {
        if (best.size() < 2 || s.p.z > best.back().p.z)
            return false;
        size_t a = 0, b = best.size() - 1;
        while (b - a > 1) {
            const size_t m = (a + b) / 2;
            (best[m].p.z <= s.p.z ? a : b) = m;
        }
        g = s.clock - ((float)a + sat((s.p.z - best[a].p.z) / mx(.01f, best[b].p.z - best[a].p.z))) / HZ;
        return true;
    }
    void keep(float time) {
        best = track;
        bestTime = time;
    }
    static constexpr uint32_t MAGIC = 0x31474844; // DHG1
    void write(FILE* f) const {
        const uint32_t h[3] = {MAGIC, (uint32_t)sizeof(Body), (uint32_t)best.size()};
        fwrite(h, sizeof h, 1, f);
        fwrite(&bestTime, 4, 1, f);
        fwrite(best.data(), sizeof(Body), best.size(), f);
    }
    bool read(FILE* f) {
        uint32_t h[3];
        best.clear();
        bestTime = 0;
        float t = 0;
        if (fread(h, sizeof h, 1, f) != 1 || h[0] != MAGIC || h[1] != sizeof(Body) || h[2] > 30 * 400 || fread(&t, 4, 1, f) != 1)
            return false;
        std::vector<Body> b(h[2]);
        if (fread(b.data(), sizeof(Body), b.size(), f) != b.size())
            return false;
        for (const Body& q : b)
            for (size_t i = 0; i < sizeof(Body) / 4; i++)
                if (!std::isfinite(((const float*)&q)[i]))
                    return false;
        best.swap(b);
        bestTime = t;
        return true;
    }
};

// ---------------------------------------------------------------- the riders
struct Puff {
    V3 p, v;
    float r, a, spin, age, life;
};
struct Rival {
    Sim s;
    Body body{};
    int who = 0;
    float lane = 0, wander = 0, skill = 0;
    float finish = -1; // his time over the line
    float puffAt = 0;
};
struct Standing {
    int who; // -1 the player
    float time;
    bool home; // over the line already, not a forecast
};
struct Field {
    std::vector<Rival> r;
    std::vector<Puff> puffs;
    World* W = nullptr;
    int play = PLAY_SCORE, level = 1;
    float count = 0; // to the start, in a race
    int place = 1, bestPlace = 0;
    Rng R{90210};
    int bumped = -1; // who the player just ran into

    void clear() {
        r.clear();
        puffs.clear();
        count = 0;
        place = 1;
        bumped = -1;
    }
    static float push(int level) { return level == 0 ? -.75f : level == 2 ? .65f : 0.f; }
    void begin(World* w, Sim& me, int kind, int lv) {
        clear();
        W = w;
        play = kind;
        level = lv;
        if (play == PLAY_RACE) {
            count = 3.2f;
            // Abreast on the line, the player in the middle of the right-hand half
            const float gap = mn(1.9f, (2 * W->hw(1.5f) - 1.4f) / 5), at0 = W->xc(1.5f) - 2.5f * gap;
            static const int LANE[NRIVAL] = {2, 4, 1, 0, 5};
            r.resize(NRIVAL);
            for (int i = 0; i < NRIVAL; i++) {
                Rival& q = r[(size_t)i];
                make(q, i);
                q.s.reset(W);
                q.s.standAt(at0 + gap * LANE[i], 1.5f);
                q.lane = (LANE[i] - 2.5f) * .95f;
                q.body = q.s.cur;
            }
            me.standAt(at0 + gap * 3, 1.5f);
            me.lined = true;
        } else if (play == PLAY_PRACTICE) {
            r.resize(NRIVAL);
            for (int i = 0; i < NRIVAL; i++) {
                Rival& q = r[(size_t)i];
                make(q, i);
                q.s.reset(W);
                q.s.start();
                q.lane = R.r(-3, 3);
                const float z = mn(15.f + 34 * i + R.r(0, 14), Z_FINISH * .8f);
                q.s.dropIn(W->lineX(z) + q.lane * .5f, z, W->spineYaw(z), 7 + R.r(0, 5));
                q.body = q.s.cur;
            }
        }
    }
    void make(Rival& q, int i) {
        q = Rival();
        q.who = i;
        q.s.rival = q.s.deep = true;
        q.s.play = play;
        q.wander = R.r(0, 100);
        q.skill = PEOPLE[i].speed + push(level) + (play == PLAY_PRACTICE ? R.r(-1.5f, .1f) : R.r(-.10f, .10f));
    }
    bool holding() const { return count > 0; }
    // one tick of everyone, after the player's own
    void step(Sim& me, float dt) {
        bumped = -1;
        if (count > 0) {
            count -= dt;
            for (auto& q : r)
                q.s.step(Input());
            if (count <= 0) {
                me.lined = false;
                me.start();
                for (auto& q : r)
                    q.s.start();
            }
            return;
        }
        for (auto& q : r) {
            const float gap = me.p.z - q.s.p.z;
            q.s.urge = q.skill;
            if (play == PLAY_RACE && me.phase == RIDE) // the pack stays a pack: no one is out of it, no one is away
                q.s.urge += .85f * mx(-1, mn(1, gap / 110));
            const float lane = q.lane + 1.7f * gn(q.s.p.z * .013f + q.wander, 0, 611u);
            Input in = autopilot(q.s, true, lane);
            if (q.s.phase == RIDE && !q.s.air) { // room for whoever is just ahead or alongside
                auto give = [&](const Sim& o) {
                    const V3 d = o.p - q.s.p, h = headOf(q.s.dir), rt = rightOf(q.s.dir);
                    const float f = dot(d, h), l = dot(d, rt);
                    if (f > -1 && f < 9 && std::fabs(l) < 1.7f && std::fabs(d.y) < 4)
                        in.steer = mx(-1, mn(1, in.steer + (l > 0 ? -1 : 1) * .55f * (1 - std::fabs(l) / 1.7f)));
                };
                give(me);
                for (auto& o : r)
                    if (&o != &q)
                        give(o.s);
            }
            if (q.s.air && in.jump) { // each has his favourites
                const uint h = hashu((uint)q.who * 71u + (uint)q.s.landings * 13u);
                in.up = h & 1u ? 1.f : 0.f;
                in.brake = h & 6u ? 0.f : 1.f;
            }
            q.s.step(in);
            q.s.bumpT += dt;
            q.s.pulse = Pulse();
            if (q.finish < 0 && q.s.phase == DONE)
                q.finish = q.s.clock;
            // his track goes down in the same snow, near enough to be seen
            for (auto& st : q.s.stamps)
                if (me.stamps.size() < 480 && std::hypot(q.s.p.x - me.p.x, q.s.p.z - me.p.z) < 36)
                    me.stamps.push_back(st);
            q.s.stamps.clear();
            if (play == PLAY_PRACTICE && me.phase == RIDE) { // someone new comes along
                const bool behind = gap > 70, away = gap < -330 || q.s.phase == DONE;
                const float z = me.p.z + (behind ? 190.f + R.r(0, 60) : -45.f);
                if ((behind && z < Z_FINISH - 90) || (away && z > 10 && q.s.doneT > 4)) {
                    const float w = q.who;
                    make(q, (int)w);
                    q.s.reset(W);
                    q.s.start();
                    q.lane = R.r(-3.2f, 3.2f);
                    if (!behind)
                        q.skill += 1.3f;
                    q.s.dropIn(W->lineX(z) + q.lane * .5f, z, W->spineYaw(z), behind ? 11.f : me.spd + 3);
                }
            }
            spray(q, dt);
        }
        me.bumpT += dt;
        for (size_t i = 0; i < r.size(); i++) {
            if (knock(me, r[i].s))
                bumped = r[i].who;
            for (size_t j = i + 1; j < r.size(); j++)
                knock(r[i].s, r[j].s);
        }
        if (me.phase == RIDE) {
            place = 1;
            for (auto& q : r)
                place += q.finish >= 0 || q.s.p.z > me.p.z;
        }
        size_t k = 0;
        for (auto& p : puffs) {
            p.age += dt;
            p.v = p.v * (1 - 2.6f * dt) + v3(.35f * dt, -1.6f * dt, 0);
            p.p = p.p + p.v * dt;
            p.r += (1.1f - .5f * p.age) * dt;
            if (p.age < p.life)
                puffs[k++] = p;
        }
        puffs.resize(k);
    }
    // shoulders: both are pushed apart, and the faster one pays
    static bool knock(Sim& a, Sim& b) {
        if (a.phase == READY || b.phase == READY || a.grind >= 0 || b.grind >= 0 || a.invuln > 1 || b.invuln > 1)
            return false;
        const float dx = b.p.x - a.p.x, dz = b.p.z - a.p.z, d = std::hypot(dx, dz), room = .82f;
        if (d > room || std::fabs(a.p.y - b.p.y) > 1.3f)
            return false;
        const V3 rt = rightOf(a.dir);
        const float side = dx * rt.x + dz * rt.z >= 0 ? 1.f : -1.f, give = (room - d) * .5f + .01f;
        auto shove = [&](Sim& s, float k) {
            s.p.x += rt.x * k;
            s.p.z += rt.z * k;
            s.lastStamp.x += rt.x * k;
            s.lastStamp.z += rt.z * k;
            const float y = s.W->H(s.p.x, s.p.z);
            if (!s.air || s.p.y < y)
                s.p.y = y;
        };
        shove(a, -side * give);
        shove(b, side * give);
        if (a.bumpT < .7f && b.bumpT < .7f)
            return false;
        a.bumpT = b.bumpT = 0;
        const float close = std::fabs(a.spd - b.spd);
        Sim& fast = a.spd > b.spd ? a : b;
        fast.spd -= mn(3.f, .45f * close);
        for (Sim* s : {&a, &b})
            if (!s->air) {
                const float k = (s == &a ? -1.f : 1.f) * side * .055f;
                s->dir += k;
                s->yaw += k;
            }
        a.pulse.hit = b.pulse.hit = true;
        return true;
    }
    void spray(Rival& q, float dt) {
        const Sim& s = q.s;
        const float edge = sat(std::fabs(s.lean) / .8f), sp = sat(s.spd / 14);
        float rate = s.air || s.phase == READY || s.grind >= 0 ? 0 : (2 + 30 * edge * edge + 26 * s.brakeS + (s.tumbleT > 0 ? 40 : 0)) * sp;
        const bool hit = !s.air && s.groundT < .10f && s.landA > .10f;
        if (hit)
            rate += 160 * s.landA;
        rate *= .45f + .8f * s.snow.x;
        for (q.puffAt += rate * dt; q.puffAt >= 1; q.puffAt -= 1) {
            if (puffs.size() >= 420)
                continue;
            const V3 rt = rightOf(s.dir), hd = headOf(s.dir);
            Puff p;
            p.p = s.p + hd * R.r(-.6f, .3f) + rt * R.r(-.3f, .3f) + UP * .05f;
            p.v = hd * (s.spd * R.r(.25f, .5f)) + rt * (-s.lean * R.r(1.5f, 5.f) + (hit ? R.r(-2.5f, 2.5f) : 0)) + UP * R.r(.5f, 1.4f + 2.2f * edge + (hit ? 1.6f : 0));
            p.r = R.r(.10f, .24f);
            p.a = R.r(.30f, .60f) * (.5f + .5f * mx(edge, hit ? 1.f : 0.f));
            p.spin = R.r(0, 6.28f);
            p.age = 0;
            p.life = R.r(.5f, 1.1f);
            puffs.push_back(p);
        }
    }
    // for the picture, between two ticks
    void show(float alpha) {
        for (auto& q : r)
            q.body = blend(q.s.prev, q.s.cur, alpha);
    }
    // the order now; those still on the hill are forecast from where they are
    std::vector<Standing> order(const Sim& me) const {
        std::vector<Standing> o;
        auto guess = [](const Sim& s) { return s.phase == DONE ? s.clock : s.clock + mx(0, Z_FINISH - s.p.z) / mx(9.f, .6f * s.spd + .4f * s.p.z / mx(1.f, s.clock)); };
        o.push_back({-1, guess(me), me.phase == DONE});
        for (auto& q : r)
            o.push_back({q.who, q.finish >= 0 ? q.finish : mx(guess(q.s), me.phase == DONE ? me.clock + .1f : 0), q.finish >= 0});
        std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time < b.time; });
        return o;
    }
};
// How the others did in an event run one at a time. The same event on the same day gives the same table.
static std::vector<Standing> slalomTable(const Par& par, float mine, int level, uint seed) {
    std::vector<Standing> o{{-1, mine, true}};
    for (int i = 0; i < NRIVAL; i++) {
        const float luck = u01(hashu(seed * 31u + (uint)i * 977u)) - .5f;
        o.push_back({i, par.slalom * PEOPLE[i].slalom * (level == 0 ? 1.09f : level == 2 ? .955f : 1.01f) + luck * .05f * par.slalom + (u01(hashu(seed + (uint)i * 7919u)) < .16f ? 3.f : 0.f), true});
    }
    std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time < b.time; });
    return o;
}
static std::vector<Standing> trickTable(const Par& par, long mine, int level, uint seed) { // time holds points
    std::vector<Standing> o{{-1, (float)mine, true}};
    for (int i = 0; i < NRIVAL; i++) {
        const float luck = .75f + .5f * u01(hashu(seed * 37u + (uint)i * 613u));
        o.push_back({i, std::round(par.score * PEOPLE[i].tricks * luck * (level == 0 ? .55f : level == 2 ? 1.2f : .85f) / 10) * 10, true});
    }
    std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time > b.time; });
    return o;
}

// ---------------------------------------------------------------- the tour
struct TourStop {
    const char* course;
    int play, snow;
};
static const TourStop TOUR[] = {
    {"halden", PLAY_RACE, SNOW_NATURAL}, {"bruson", PLAY_SLALOM, SNOW_NATURAL},    {"amberwood", PLAY_SCORE, SNOW_NATURAL}, {"saasblue", PLAY_RACE, SNOW_POWDER},
    {"moonpipe", PLAY_SCORE, SNOW_ICY},  {"grindelwald", PLAY_SLALOM, SNOW_SLUSH}, {"skyhook", PLAY_SCORE, SNOW_POWDER},     {"zermatt", PLAY_RACE, SNOW_ICY},
};
static const int NTOUR = (int)std::size(TOUR);
static const int TOUR_POINTS[6] = {10, 7, 5, 3, 2, 1};
struct Tour {
    int at = 0;                // the next event
    int pts[NRIVAL + 1] = {};  // the player first, then PEOPLE in order
    bool over() const { return at >= NTOUR; }
    void award(const std::vector<Standing>& o) {
        for (size_t i = 0; i < o.size() && i < 6; i++)
            pts[o[i].who + 1] += TOUR_POINTS[i];
        at++;
    }
    std::vector<int> table() const { // who, best first
        std::vector<int> t;
        for (int i = -1; i < NRIVAL; i++)
            t.push_back(i);
        std::stable_sort(t.begin(), t.end(), [&](int a, int b) { return pts[a + 1] > pts[b + 1]; });
        return t;
    }
};

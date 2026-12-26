// DOWNHILL for Windows - the intro film. Played in the engine on the mountain already up: fast cuts of scripted riding with film
// cameras and sprayed title cards, ending on the name, which the menu then takes over. It rides its own Sims, never the player's Game,
// and puts back the little it borrows (the sky, the hour, the crowd's cues). It writes nothing. Read by Game.cpp after Game.
#pragma once

namespace intro {
enum Kind { DRONE, LAUNCH, SPIN, RAIL, SPRAY, PACK, SHOVE, NITRO, NIGHT, BURST, LAND, LOGO, NSHOT };
static const char* const NAMES[NSHOT] = {"drone", "launch", "spin", "rail", "spray", "pack", "shove", "nitro", "night", "burst", "land", "logo"};
static const float SECS[NSHOT] = {3.4f, 3.2f, 3.4f, 3.4f, 2.8f, 4.0f, 3.0f, 3.6f, 4.8f, 2.8f, 4.0f, 4.4f};
static const int HOUR_OF[NSHOT] = {1, 0, 1, 0, 0, 0, 0, 2, 3, 0, 1, 2}; // HOURS: day, golden, dusk, night
static const float IDLE_AFTER = 30; // seconds without a touch on the front page
static const float DEAD = .35f;     // a stick inside this is drift, and is nothing

// does this controller state count as somebody there? A button skips; a stick or trigger only puts the idle clock back.
static bool padPressed(const Pad& p) { return p.taps & ~(unsigned)(PadReport::NavUp | PadReport::NavDown) || p.held; }
static bool padStirred(const Pad& p) {
    return padPressed(p) || std::fabs(p.steer) > DEAD || std::fabs(p.lookX) > DEAD || std::fabs(p.lookY) > DEAD || p.brake > DEAD || p.tuck > DEAD || std::fabs(p.lean) > DEAD;
}

// when the film is due: once at the start, and after a long enough quiet. opt: 0 on, 1 at the start only, 2 off
struct Gate {
    bool pending = true;
    float idle = 0;
    void stir() { idle = 0, pending = false; }
    // may: the front page, in front, with nothing laid over it. 1: play the opening; 2: play it again, after the quiet
    int tick(int opt, bool may, bool mayStart, float dt) {
        if (opt >= 2)
            pending = false;
        if (pending) {
            if (!mayStart)
                return 0;
            pending = false;
            idle = 0;
            return 1;
        }
        if (opt || !may) {
            idle = 0;
            return 0;
        }
        idle += mn(dt, .25f);
        if (idle < IDLE_AFTER)
            return 0;
        idle = 0;
        return 2;
    }
};

// what one rider is told to do, from nothing but where they are: the same ride every time
struct Script {
    int kind = DRONE;
    float kickX = 0, kickZ = -1e9f, lane = 0;
    int rail = -1;
    bool flips = false;
    Input input(const Sim& s, int step) const {
        Input in = autopilot(s, true, lane, flips);
        const World& w = *s.W;
        auto toward = [&](float x, float z) { in.steer = std::clamp(wrapA(std::atan2(x - s.p.x, mx(1.f, z - s.p.z)) - s.yaw) * 3.2f, -1.f, 1.f); };
        const float t = step * Sim::DT;
        if (s.air)
            return in;
        if (s.p.z < kickZ) // straight at the kicker
            toward(kickX, mx(s.p.z + 6, kickZ));
        if (rail >= 0 && s.grind < 0 && rail < (int)w.rails.size()) {
            const auto& q = w.rails[(size_t)rail];
            const float along = dot(s.p - q.a, q.d);
            if (along < q.L * .5f) {
                const V3 aim = q.a + q.d * mx(0.f, along + 5);
                toward(aim.x, aim.z);
                in.brake = 0;
                in.jump = !q.rideOn && along > -5.5f && along < -1.2f;
            }
        }
        if (kind == RAIL && rail < 0) { // no rail on this mountain: right over on one edge and then the other
            in.steer = std::sin(t * 2.3f) > 0 ? .85f : -.85f;
            in.jump = false;
        }
        if (kind == SPRAY) { // hard one way and the other, throwing snow
            in.steer = std::sin(t * 3.4f) > 0 ? .9f : -.9f;
            in.brake = .45f;
            in.jump = false;
        }
        if (kind == BURST && t > 1.3f) { // and sideways to a stop, in a cloud of it
            in.brake = 1;
            in.up = 0;
            in.jump = false;
            in.steer = .5f;
        }
        if (kind == NITRO)
            in.boost = t > .5f, in.brake = 0, in.up = 1;
        return in;
    }
};

struct Take {
    Sim me;
    Field field;
    bool pack = false, armed = false; // armed: the parcels are out, and snowballs may fly
    items::Items loot;
    int throwAt = -1; // the step the player's first snowball goes
    Script script;
    std::vector<Sim> mates; // others on the hill with them
    std::vector<Script> mateScript;
    int step = 0;
    std::vector<V3> path; // where the rider goes, every sixtieth of the shot
    float side = 1, reach = 1;
    int slowFrom = 1 << 30, slowTo = 1 << 30; // steps ridden slowly
    float slow = 1;
    float rate(int at) const { return at >= slowFrom && at < slowTo ? slow : 1.f; }
    void advance() {
        const Input in = script.input(me, step);
        me.step(in);
        me.pulse.gate = false;
        if (pack)
            field.step(me, Sim::DT);
        if (armed) {
            loot.hitsMe = 99; // the star of the film is left alone
            if (step == throwAt)
                loot.give(0, items::SNOWBALL);
            if (throwAt >= 0 && step >= throwAt && step < throwAt + 300 && (step - throwAt) % 90 == 1)
                loot.use(me, field, 0, false);
            loot.step(me, field, Sim::DT);
        }
        for (size_t i = 0; i < mates.size(); i++)
            mates[i].step(mateScript[i].input(mates[i], step));
        step++;
    }
};

// ---------------------------------------------------------------- finding the shots on whatever mountain is up
struct Planner {
    World* W = nullptr;
    const std::atomic<bool>* quit = nullptr;

    Sim fresh(int play) const {
        Sim s;
        s.W = W;
        s.play = play;
        s.deep = true;
        s.meets = false;
        s.rival = true; // the timing board is left alone
        s.kit = makeKit(0, 0);
        s.reset(W);
        s.start();
        return s;
    }
    Sim at(float x, float z, float speed, float dir) const {
        Sim s = fresh(PLAY_SCORE);
        x = std::isfinite(x) ? x : W->xc(z);
        s.p = v3(x, W->H(x, z), z);
        s.dir = s.yaw = dir;
        s.spd = speed;
        s.air = false;
        s.vy = 0;
        s.nextGate = 0;
        while (s.nextGate < NGATE && W->gates[s.nextGate].z <= z)
            s.nextGate++;
        s.pose(Sim::DT);
        s.prev = s.cur;
        s.stamps.clear();
        return s;
    }
    Sim down(float z, float speed, float aside = 0) const {
        const float x = W->lineX(z) + aside;
        return at(x, z, speed, std::atan2(W->lineX(z + 12) + aside - x, 12.f));
    }
    static int steps(float secs) { return (int)(secs / Sim::DT); }

    struct Jump {
        float z = 0, air = 0;
        Script script;
        Sim from;
        int take = 0, land = 0;
    };
    // every kicker there is, ridden once to see which throws them highest
    std::vector<Jump> jumps() const {
        std::vector<Jump> out;
        std::vector<std::pair<float, float>> lips;
        for (auto& k : KICKS)
            lips.push_back({k.z, W->xc(k.z) + k.dx});
        for (float f : {.18f, .33f, .47f, .61f, .76f}) // a mountain may have its air elsewhere
            lips.push_back({Z_FINISH * f, 1e9f});
        for (size_t n = 0; n < lips.size() && !*quit; n++) {
            const float z = lips[n].first;
            if (z < 60 || z > Z_FINISH - 30 || (lips[n].second > 1e8f && out.size() >= 3))
                continue;
            for (float speed : {19.f, 15.f}) {
                Jump j;
                j.z = z;
                const float start = z - 45;
                const bool lip = lips[n].second < 1e8f;
                if (lip)
                    j.script.kickZ = z, j.script.kickX = lips[n].second;
                const float x = lip ? lips[n].second : W->lineX(start);
                j.from = at(x, start, speed, lip ? 0.f : std::atan2(W->lineX(start + 12) - x, 12.f));
                Sim s = j.from;
                int up = -1;
                bool fell = false;
                for (int i = 0; i < steps(6.5f); i++) {
                    s.step(j.script.input(s, i));
                    fell |= s.tumbleT > 0;
                    if (s.air && up < 0)
                        up = i;
                    else if (!s.air && up >= 0) {
                        if (i - up > steps(.6f) && (i - up) * Sim::DT > j.air)
                            j.air = (i - up) * Sim::DT, j.take = up, j.land = i;
                        up = -1;
                    }
                }
                if (!fell && j.air > 0) {
                    out.push_back(std::move(j));
                    break;
                }
            }
        }
        std::stable_sort(out.begin(), out.end(), [](const Jump& a, const Jump& b) { return a.air > b.air; });
        return out;
    }
    // ridden on to the moment the shot begins
    static void skip(Take& t, int n) {
        for (int i = 0; i < n; i++)
            t.advance();
    }
    // the camera's way, from a copy ridden through the shot, and the side of it with the clearest sight
    void survey(Take& t, float secs) const {
        Take c = t;
        float left = 0;
        const int frames = (int)(secs * 60 * 1.5f) + 8;
        for (int f = 0; f < frames; f++) {
            t.path.push_back(c.me.cur.p);
            left += 2 * c.rate(c.step);
            for (; left >= 1; left -= 1)
                c.advance();
        }
    }
    // a stretch ridden without a fall, for the shots that need no feature
    Take stretch(int kind, float frac, float speed, float warm, float secs) const {
        Take best;
        float most = -1;
        for (float shift : {0.f, .07f, -.06f, .15f, -.13f}) {
            Take t;
            t.script.kind = kind;
            const float z = std::clamp(Z_FINISH * (frac + shift), 30.f, mx(40.f, Z_FINISH - 90));
            t.me = down(z, speed);
            if (kind == NITRO)
                t.me.boost = 1;
            skip(t, steps(warm));
            Take c = t;
            float pace = 0;
            bool fell = false;
            const int n = steps(secs);
            for (int i = 0; i < n; i++) {
                c.advance();
                fell |= c.me.tumbleT > 0;
                pace += c.me.spd;
            }
            pace = fell ? pace / n * .1f : pace / n;
            if (pace > most)
                most = pace, best = std::move(t);
            if (!fell && pace > speed * .7f)
                break;
        }
        return best;
    }
    Take jumpTake(int kind, const Jump& j, float before, float secs) const {
        Take t;
        t.script = j.script;
        t.script.kind = kind;
        t.me = j.from;
        if (kind == SPIN) {
            t.slow = .45f, t.slowFrom = j.take, t.slowTo = j.land;
            skip(t, mx(0, j.take - steps(before)));
        } else if (kind == LAND) {
            t.slow = .32f, t.slowFrom = j.land - steps(.35f), t.slowTo = j.land + steps(.3f);
            skip(t, mx(0, j.land - steps(before)));
        } else
            skip(t, mx(0, j.take - steps(before)));
        (void)secs;
        return t;
    }
    Take railTake() const {
        for (int n = 0, tried = 0; n < (int)W->rails.size() && tried < 24 && !*quit; n++) {
            const auto& q = W->rails[(size_t)n];
            if (q.L < 4 || q.a.z < 40 || q.a.z > Z_FINISH)
                continue;
            tried++;
            for (float speed : {11.f, 8.5f, 14.f}) {
                Take t;
                t.script.kind = RAIL;
                t.script.rail = n;
                const float back = q.rideOn ? 12.f : 18.f;
                const V3 from = q.a - q.d * back;
                t.me = at(from.x, from.z, speed, std::atan2(q.d.x, q.d.z));
                Sim s = t.me;
                int on = -1, held = 0;
                for (int i = 0; i < steps(4) && held < steps(.6f) && s.tumbleT <= 0; i++) {
                    s.step(t.script.input(s, i));
                    if (s.grind >= 0) {
                        if (on < 0)
                            on = i;
                        held++;
                    }
                }
                if (held >= steps(.45f)) {
                    skip(t, mx(0, on - steps(.8f)));
                    t.slow = .55f, t.slowFrom = on, t.slowTo = on + held + steps(.4f);
                    return t;
                }
            }
        }
        Take t = stretch(RAIL, .42f, 15, 1, 3.4f);
        t.script.rail = -1;
        return t;
    }
    // the moment the pack is thickest round the player: ahead of them for the chase, at their elbow for the shoving
    Take packTake(int kind) const {
        Take t;
        t.script.kind = kind;
        t.pack = true;
        t.armed = kind == SHOVE; // parcels and snowballs for the Mad Racing shot only
        t.me = fresh(PLAY_RACE);
        t.me.reset(W);
        t.field.begin(W, t.me, PLAY_RACE, 2);
        if (t.armed) {
            t.loot.plan(*W);
            t.loot.begin(PLAY_RACE, 2, true);
            t.loot.botPicks = false;
        }
        if (!t.field.holding())
            t.me.start();
        for (int i = 0; i < steps(8) && t.field.holding() && !*quit; i++)
            t.advance();
        skip(t, steps(1.5f));
        Take best = t;
        float most = -1;
        for (int i = 0; i < 70 && !*quit; i++) { // half a second at a time
            skip(t, steps(.5f));
            float n = 0;
            for (auto& q : t.field.r) {
                const float dz = q.s.p.z - t.me.p.z, dx = std::fabs(q.s.p.x - t.me.p.x);
                n += kind == SHOVE ? (dz > 4 && dz < 22 && dx < .25f * dz + 1 ? 1.5f - dz / 22 : 0) : dz > 1 && dz < 18 ? 1 - dz / 24 : 0;
            }
            if (t.me.tumbleT > 0 || t.me.spd < 7 || t.me.p.z > Z_FINISH - 80)
                n *= .1f;
            if (kind == SHOVE && n > .2f) { // try the throw from here: a moment where it lands is what is wanted
                Take c = t;
                c.throwAt = c.step + steps(.35f);
                const int had = c.loot.hitsThem;
                skip(c, steps(2.6f));
                if (c.loot.hitsThem > had)
                    n += 10;
                if (n > most)
                    most = n, best = t, best.throwAt = t.step + steps(.35f);
                if (n > 10)
                    break;
            } else if (n > most)
                most = n, best = t;
        }
        best.loot.events.clear();
        return best;
    }
    Take plan(int kind, const std::vector<Jump>& j) const {
        const float secs = SECS[kind];
        auto jump = [&](size_t n) { return &j[n % j.size()]; };
        Take t;
        switch (kind) {
        case LAUNCH:
            t = j.empty() ? stretch(kind, .2f, 18, 1, secs) : jumpTake(kind, *jump(0), 1.2f, secs);
            break;
        case SPIN:
            if (j.empty())
                t = stretch(kind, .55f, 18, 1, secs);
            else {
                Jump g = *jump(1);
                g.script.flips = true;
                Sim s = g.from;
                bool fell = false;
                for (int i = 0; i < g.land + steps(1); i++)
                    s.step(g.script.input(s, i)), fell |= s.tumbleT > 0;
                t = jumpTake(kind, fell ? *jump(1) : g, .45f, secs);
            }
            break;
        case LAND:
            t = j.empty() ? stretch(kind, .65f, 18, 1, secs) : jumpTake(kind, *jump(2), .8f, secs);
            break;
        case RAIL:
            t = railTake();
            break;
        case PACK:
            t = packTake(kind);
            break;
        case SHOVE:
            t = packTake(kind);
            break;
        case DRONE:
            t = stretch(kind, .06f, 15, 1.2f, secs);
            break;
        case SPRAY:
            t = stretch(kind, .28f, 17, .7f, secs);
            break;
        case NITRO:
            t = stretch(kind, .38f, 14, .2f, secs);
            break;
        case BURST:
            t = stretch(kind, .5f, 18, .5f, secs);
            break;
        case NIGHT: { // over the line, where the fireworks go up
            t.script.kind = kind;
            t.me = down(mx(20.f, Z_FINISH - 12), 14);
            for (int i = 0; i < 2; i++) {
                t.mates.push_back(down(mx(20.f, Z_FINISH - 7 + 2.f * i), 14, i ? -2.8f : 3.0f));
                Script m;
                m.lane = i ? -2.8f : 3.0f;
                t.mateScript.push_back(m);
            }
            break;
        }
        default:
            t = stretch(kind, .72f, 16, 1.5f, secs);
        }
        survey(t, secs);
        return t;
    }
};

// ---------------------------------------------------------------- the film
struct Film {
    bool on = false, calm = false, again = false; // again: after the quiet, not the opening
    float t = 0;                                  // seconds into the whole of it
    int shot = -1;                                // the place in order
    float tail = 9;                               // since it ran out: the name stays while the menu comes in
    float shotT = 0;
    World* W = nullptr;
    std::vector<int> order;
    std::vector<Take> takes; // by kind
    Take live;
    items::Picture lootAt;
    std::thread planner;
    std::atomic<bool> quit{false};
    std::atomic<int> ready{0}; // how many of the order are planned
    Cam cam{};
    Body body{};
    float left = 0;
    bool cutNow = false;
    double wall = 0;
    static const int NBURST = 140;
    Puff burst_[NBURST];
    int spewed = 0;
    // what it borrows
    struct {
        int weather, turn, light;
        bool company;
        float countdown, finishTime;
        int medal;
    } was{};
    const Game* game = nullptr;

    float secs(int i) const { return SECS[order[(size_t)i]] * (calm ? 1.35f : 1.f); }
    float length() const {
        float s = 0;
        for (size_t i = 0; i < order.size(); i++)
            s += secs((int)i);
        return s;
    }
    ~Film() { join(); }
    void join() {
        quit = true;
        if (planner.joinable())
            planner.join();
    }
    // wait: everything planned before it returns, for the tests and pictures
    void begin(World& w, const Game& g, bool quiet, bool repeat, bool wait = false) {
        join();
        W = &w;
        game = &g;
        calm = quiet;
        again = repeat;
        was = {WEATHER, WEATHER_TURN, CO.light, true, -1, -1, 0};
        if (W->life)
            was.company = W->life->company, was.countdown = W->life->countdown, was.finishTime = W->life->finishTime, was.medal = W->life->medal;
        WEATHER = SKY_CLEAR, WEATHER_TURN = 0;
        order = {DRONE, LAUNCH, SPIN, RAIL, SPRAY, PACK, SHOVE, NITRO, NIGHT, BURST, LAND, LOGO};
        if (calm) // slower cuts, and fewer of them
            order = {DRONE, LAUNCH, RAIL, PACK, NITRO, NIGHT, LAND, LOGO};
        takes.assign(NSHOT, Take());
        t = shotT = left = 0;
        shot = -1;
        tail = 9;
        spewed = 0;
        quit = false;
        ready = 0;
        wall = g.wall + 1;
        on = true;
        planner = std::thread([this] {
            Planner p;
            p.W = W;
            p.quit = &quit;
            const auto j = p.jumps();
            for (size_t i = 0; i < order.size() && !quit; i++) {
                takes[(size_t)order[i]] = p.plan(order[i], j);
                ready = (int)i + 1;
            }
        });
        if (wait)
            planner.join();
        while (ready < 1) // the first is a few hundred steps
            std::this_thread::yield();
        cutTo(0);
        frameCamera(0);
    }
    // everything borrowed, handed back. The caller tells the renderer its history is stale.
    void stop() {
        if (!on)
            return;
        on = false;
        join();
        WEATHER = was.weather, WEATHER_TURN = was.turn, CO.light = was.light;
        if (W->life) {
            Life& L = *W->life;
            L.company = was.company, L.countdown = was.countdown, L.finishTime = was.finishTime, L.medal = was.medal;
            L.partyAt = -1e9, L.goAt = -1e9, L.night.finishAt = -1e9;
        }
    }
    void cutTo(int i) {
        shot = i;
        shotT = left = 0;
        const int k = order[(size_t)i];
        live = takes[(size_t)k];
        live.me.trailReset = true;
        cutNow = true;
        spewed = 0;
        CO.light = HOUR_OF[k];
        if (W->life) {
            Life& L = *W->life;
            L.countdown = -1, L.finishTime = -1, L.medal = k == NIGHT ? 1 : 0, L.partyAt = -1e9;
            L.company = k != PACK && k != SHOVE;
            L.night.finishAt = -1e9;
        }
    }
    // false once it has run its length (stop() has then been called)
    bool update(float dt) {
        if (!on)
            return false;
        dt = mn(dt, .05f);
        t += dt;
        shotT += dt;
        wall += dt;
        const int k = order[(size_t)shot];
        if (shotT >= secs(shot) && (shot + 1 >= (int)order.size() || ready > shot + 1)) {
            if (shot + 1 >= (int)order.size()) {
                stop();
                tail = 0;
                return false;
            }
            const float over = mn(shotT - secs(shot), .02f);
            cutTo(shot + 1);
            frameCamera(0);
            shotT = over;
            return true;
        }
        left += dt / Sim::DT * live.rate(live.step) * (calm && (k == SPRAY) ? .8f : 1.f);
        for (; left >= 1; left -= 1) {
            live.advance();
            if ((k == BURST || k == SPRAY) && !live.me.air && live.me.spd > 2.5f && live.step % (k == BURST ? 2 : 5) == 0 &&
                live.script.input(live.me, live.step).brake > .4f)
                puff(k == BURST ? 1.f : .6f);
        }
        for (int i = 0; i < std::min(spewed, (int)NBURST); i++) {
            auto& p = burst_[i];
            p.age += dt;
            p.v = p.v * std::exp(-2.2f * dt) - UP * (2.f * dt);
            p.p = p.p + p.v * dt;
            p.r += .5f * dt;
        }
        frameCamera(shotT / secs(shot));
        return true;
    }
    void puff(float big) { // snow thrown off the edge, on ahead of them
        const uint h = hashu((uint)live.step);
        auto f = [&](int i) { return (float)((h >> (i * 7)) & 127) / 127 - .5f; };
        const Body& b = live.me.cur;
        const V3 ahead = headOf(live.me.dir);
        burst_[spewed++ % NBURST] = {b.p + UP * .2f + ahead * .3f + v3(f(0) * .8f, 0, f(1) * .8f), ahead * (live.me.spd * .5f) + v3(f(0) * 5, 4.f + f(1) * 4, f(2) * 5), .55f * big,
                                     .9f, f(3) * 6, 0, 1.1f};
    }
    V3 pathAt(float secsIn) const {
        if (live.path.empty())
            return body.p;
        const float f = std::clamp(secsIn * 60, 0.f, (float)live.path.size() - 1.001f);
        const int i = (int)f;
        return mixv(live.path[(size_t)i], live.path[(size_t)std::min(i + 1, (int)live.path.size() - 1)], f - (float)i);
    }
    float headingAt(float s) const {
        const V3 d = pathAt(s + .6f) - pathAt(s - .6f);
        return std::hypot(d.x, d.z) > .5f ? std::atan2(d.x, d.z) : live.me.dir;
    }
    // where the lens would be u of the way through, on the given side and at the given reach
    void lens(float u, float side, float reach, V3 rider, V3& eye, V3& aim, float& wide, float& roll) const {
        const int k = order[(size_t)shot];
        const float now = u * secs(shot), y = headingAt(now);
        const V3 H = headOf(y), R = rightOf(y) * side;
        aim = rider + UP * .8f;
        wide = .62f;
        roll = 0;
        auto ride = [&](float ahead, float across, float up) { eye = rider + H * (ahead * reach) + R * (across * reach) + UP * up; };
        auto stand = [&](float when, float ahead, float across, float up) { // a lens on a tripod by a place the rider comes to
            const float yy = headingAt(when);
            const V3 p = pathAt(when);
            eye = p + headOf(yy) * (ahead * reach) + rightOf(yy) * (side * across * reach);
            eye.y = mx(p.y, W->H(eye.x, eye.z)) + up;
        };
        switch (k) {
        case DRONE:
            ride(lrp(-9, -4.5f, u), lrp(5, 2.4f, u), lrp(5.5f, 1.9f, u));
            aim = rider + H * lrp(5, .5f, u) + UP * .9f;
            wide = .70f;
            break;
        case LAUNCH:
            ride(lrp(3.0f, -1.5f, u), 5.2f, .15f); // low alongside, so that they stand against the sky
            aim = rider + UP * .7f;
            wide = lrp(.58f, .50f, u);
            roll = .05f * side;
            break;
        case SPIN: {
            const float a = lrp(1.9f, .5f, ss(0, 1, u)); // round them, from the side to the front
            eye = rider + (H * std::cos(a) + R * std::sin(a)) * (4.4f * reach) + UP * lrp(.5f, 1.3f, u);
            wide = .56f;
            roll = -.07f * side;
            break;
        }
        case RAIL:
            ride(lrp(5.0f, .5f, u), 3.6f, 1.1f);
            aim = rider + UP * .65f;
            roll = .08f * side;
            break;
        case SPRAY:
            ride(lrp(4.6f, 3.0f, u), 1.7f, .45f);
            aim = rider + UP * .7f;
            wide = .60f;
            break;
        case PACK:
            ride(-6.2f, lrp(3.4f, 1.2f, u), lrp(2.8f, 1.8f, u));
            aim = rider + H * 4 + UP * .6f;
            wide = .72f;
            break;
        case SHOVE:
            ride(lrp(-4.4f, -3.4f, u), lrp(2.2f, 1.4f, u), 1.9f); // over the shoulder of whoever is throwing
            aim = rider + H * 8 + UP * .5f;
            wide = .60f;
            break;
        case NITRO:
            ride(lrp(-1.4f, -2.8f, u), lrp(3.0f, 2.0f, u), .65f); // off the tail, to see the flame
            aim = rider + H * .9f + UP * .55f;
            wide = .72f;
            break;
        case NIGHT: {
            const float to = std::atan2(W->xc(Z_FINISH + 125) - rider.x, Z_FINISH + 125 - rider.z); // where the shells go up
            eye = rider - headOf(to) * (lrp(3.2f, 4.0f, u) * reach) + rightOf(to) * (side * 1.3f * reach) + UP * 1.35f;
            aim = rider + headOf(to) * 9 + UP * lrp(.8f, 4.2f, ss(.3f, .6f, u));
            wide = .82f;
            break;
        }
        case BURST:
            stand(1.9f, 3.4f, 2.0f, .5f);
            wide = lrp(.30f, .60f, ss(0, .8f, u)); // zoomed in while they are still a way off
            break;
        case LAND:
            ride(lrp(3.6f, 1.6f, u), lrp(3.6f, 4.4f, u), .25f);
            aim = rider + UP * .6f;
            wide = .56f;
            roll = -.04f * side;
            break;
        default:
            ride(lrp(-7, -18, u), lrp(2, 6, u), lrp(2.4f, 10, u));
            aim = rider + H * lrp(3, 16, u) + UP * 1;
            wide = .76f;
        }
    }
    void clearGround(V3& eye, V3 aim) const {
        eye.y = mx(eye.y, W->H(eye.x, eye.z) + .4f);
        for (float a : {.2f, .4f, .6f}) {
            const V3 q = mixv(eye, aim, a);
            eye.y += mx(0, (W->H(q.x, q.z) + .25f - q.y) / (1 - a));
        }
    }
    float sight(V3 eye, V3 aim) const {
        float s = replay::Director::clearSight(*W, eye, aim);
        for (int i = 1; i < 10; i++) { // and no snow wall or lip between
            const V3 q = mixv(eye, aim, i / 10.f);
            if (W->H(q.x, q.z) > q.y - .1f)
                s -= .12f;
        }
        if (const int i = W->deckAt(eye.x, eye.z); i >= 0)
            s *= .3f;
        return s;
    }
    void choose() {
        float best = -1e9f, side = 1, reach = 1;
        for (float r : {1.f, .75f, .55f})
            for (float s : {1.f, -1.f}) {
                float sum = 0, worst = 1;
                for (int i = 0; i <= 8; i++) {
                    V3 eye, aim;
                    float wide, roll;
                    const float u = i / 8.f;
                    const V3 p = pathAt(u * secs(shot) * (live.slow < 1 ? .7f : 1.f));
                    lens(u, s, r, p, eye, aim, wide, roll);
                    const float flat = eye.y;
                    clearGround(eye, aim);
                    const float q = sight(eye, aim) - .05f * mn(6.f, eye.y - flat);
                    sum += q, worst = mn(worst, q);
                }
                const float score = sum / 9 + worst + .25f * r;
                if (score > best)
                    best = score, side = s, reach = r;
            }
        live.side = side, live.reach = reach;
    }
    void frameCamera(float u) {
        u = sat(u);
        body = blend(live.me.prev, live.me.cur, sat(left));
        if (u <= 0)
            choose();
        V3 eye, aim;
        float wide, roll;
        lens(u, live.side, live.reach, body.p, eye, aim, wide, roll);
        clearGround(eye, aim);
        if (!calm) { // held by hand
            const float s = .012f * sat(live.me.spd / 20);
            eye = eye + v3(std::sin(t * 31) * s, std::sin(t * 43) * s, 0);
        }
        const V3 d = aim - eye;
        const float len_ = mx(.01f, len(d));
        cam = CamRig::make(eye, std::atan2(d.x, d.z), std::asin(std::clamp(d.y / len_, -1.f, 1.f)), calm ? 0 : roll, wide);
    }
    // the picture. The renderer is told of a cut, as the replay's would be
    void draw(Renderer& r, MTLCommandBuffer cb, MTLTexture target, const UIBatch& ui) {
        if (cutNow) {
            r.weatherChanged();
            cutNow = false;
        }
        const float aspect = (float)target.width / target.height;
        Cam view = cam; // framed for 16:9: a narrower screen keeps the width, a wider one the height
        view.tanH *= aspect < 16.f / 9 ? mx(.84f, aspect / (16.f / 9)) : aspect / (16.f / 9);
        auto rider = [&](int card) {
            r.worn = game->wornNow(card);
            r.suit = r.worn.suit;
            r.board = game->board;
            r.size = RIDERS[card].size;
        };
        rider(game->rider);
        r.deck = false;
        if (W->life)
            W->life->bare = false;
        r.bank = 0;
        auto guest = [&](const Body& b, int who) {
            const int card = cardOf(who);
            const Worn k = Game::wornBy(PEOPLE[who].name, PEOPLE[who].suit);
            r.guests.push_back({b, k.suit, false, who, card < 0 ? 0 : RIDERS[card].board, card < 0 ? 1.f : RIDERS[card].size, k});
        };
        if (live.pack) {
            for (auto& q : live.field.r) {
                q.body = blend(q.s.prev, q.s.cur, sat(left));
                guest(q.body, q.who);
            }
            r.puffs = live.field.puffs;
        }
        for (size_t i = 0; i < live.mates.size(); i++)
            guest(blend(live.mates[i].prev, live.mates[i].cur, sat(left)), (int)i);
        if (live.armed) {
            std::vector<items::Seen> seen{{0, body.p, body.yaw}};
            for (auto& q : live.field.r)
                if (!q.out)
                    seen.push_back({1 + q.who, q.body.p, q.body.yaw});
            items::pose(live.loot, wall, view.p, seen, lootAt);
            r.extra = lootAt.inst, r.extraGlow = lootAt.glow;
            r.puffs.insert(r.puffs.begin(), live.loot.puffs.begin(), live.loot.puffs.end());
        }
        for (int i = 0; i < std::min(spewed, (int)NBURST); i++)
            if (burst_[i].age < burst_[i].life)
                r.puffs.push_back(burst_[i]);
        const int torch = r.torchOwn;
        if (order[(size_t)shot] == NIGHT)
            r.torchOwn = 1;
        const float fade = ss(0, .5f, t);
        const double simT = live.me.time - (1 - sat(left)) * Sim::DT;
        r.frame(cb, target, live.me, body, view, simT, wall, fade, ui);
        r.torchOwn = torch;
    }

    // ---------------------------------------------------------------- the lettering
    static void card(UI& ui, float y, float size, const char* text, Col c, float age, float angle = -.06f) {
        ui.stamp(ui.W * .5f, y, text, c, 1, age, ui.shoutFit(size, text, ui.W * .82f), angle);
    }
    // the name. at: 0 large in the middle, 1 where the front page has it
    static void name(UI& ui, float at, float a) {
        const float big = ui.shoutFit(280, "DOWNHILL", ui.W * .82f), size = lrp(big, 138, at);
        const float wide = ui.shoutWide(size, "DOWNHILL", loud::BANGERS, .03f);
        drawName(ui, lrp((ui.W - wide) * .5f, 72, at), lrp(500, 146, at), size, a);
    }
    void overlay(UI& ui) const {
        if (!on)
            return;
        const int k = order[(size_t)shot];
        const float s = shotT, S = secs(shot);
        if (!calm && shot > 0 && s < .12f)
            ui.quad(0, 0, ui.W, 900, WHITE, .45f * (1 - s / .12f), 0);
        switch (k) {
        case DRONE:
            if (s > .5f)
                card(ui, 690, 130, "THE MOUNTAIN IS OPEN", loud::CYAN, s - .5f, -.04f);
            break;
        case LAUNCH:
            if (s > 1.3f)
                card(ui, 750, 170, "SEND IT!", loud::YELLOW, s - 1.3f, -.1f);
            break;
        case SHOVE:
            if (s > 1.3f)
                card(ui, 170, 140, "MAD RACING", loud::YELLOW, s - 1.3f, .05f);
            break;
        case RAIL:
            if (s > 1.0f)
                card(ui, 180, 150, live.script.rail >= 0 ? "GRIND IT" : "LAY IT OVER", loud::LIME, s - 1.0f, .06f);
            break;
        case PACK:
            if (s > 1.2f)
                card(ui, 190, 140, "NO QUEUEING", loud::ORANGE, s - 1.2f, -.05f);
            break;
        case NITRO:
            if (s > .7f)
                card(ui, 180, 180, "NITRO!", loud::PINK, s - .7f, -.09f);
            break;
        case NIGHT:
            if (s > 1.2f)
                card(ui, 140, 110, "AFTER DARK", loud::CYAN, s - 1.2f, .04f);
            break;
        case LAND:
            if (s > S * .62f)
                card(ui, 200, 170, "STOMPED!", loud::LIME, s - S * .62f, -.08f);
            break;
        case LOGO: {
            const float in = calm ? ss(0, .8f, s) : ss(0, .15f, s), go = ss(S - 1.1f, S - .15f, s);
            ui.quad(0, 0, ui.W, 900, INK, .28f * in * (1 - go), 0);
            name(ui, go, in);
            if (s > .9f && go < .05f)
                card(ui, 650, 80, "FOR WINDOWS", loud::PINK, s - .9f, -.03f);
            break;
        }
        }
        const float beat = calm ? 1.f : .78f + .22f * std::sin(t * 4);
        if (k != LOGO || s < S - 1.1f)
            ui.chip(ui.W - 40, 862, "PRESS ANY BUTTON", loud::YELLOW, beat * ss(.3f, 1.f, t), 30, 2);
    }
    // laid over the menu while it fades in under the name
    void after(UI& ui) const {
        if (on || tail > 1.15f)
            return;
        name(ui, 1, 1 - ss(.7f, 1.15f, tail));
    }
};
} // namespace intro

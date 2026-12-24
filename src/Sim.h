// DOWNHILL - the ride: fixed-step, deterministic, no graphics. 120 Hz.
#pragma once
#include "World.h"
#include <map>

struct Input {
    float steer = 0;
    float up = 0, brake = 0; // trigger pressure, digital inputs use 0 or 1
    bool jump = false;
    float flip = 0;
}; // flip: -1 back, +1 front; only a fresh press counts
struct Pulse {
    float landing = 0;
    bool hit = false, gate = false, finish = false;
};
struct Callout {
    std::string a, b;
    float t = 9;
    int tone = 0;
}; // tone 0 plain, 1 good, 2 bad
enum Phase { READY, RIDE, DONE };

// everything the picture needs, laid out as floats so two instants can be blended
struct Body {
    V3 p, v, n;
    float yaw, spin, drift, lean, ant, stance, grab, trick, land, pop, tuck, brake, tumble, cork, air, load, height,
        speed;
    float flip, whip, ftuck, sink,
        flex; // somersault angle, how hard it is turning (signed), knees to chest, depth in the powder, legs working over bumps
    float hold, bone, press; // which grab, how far it is boned out, weight on the nose (+) or tail (-)
};
static Body blend(const Body& a, const Body& b, float t) {
    Body o;
    const float *x = (const float*)&a, *y = (const float*)&b;
    float* q = (float*)&o;
    for (size_t i = 0; i < sizeof(Body) / 4; i++)
        q[i] = lrp(x[i], y[i], t);
    o.n = norm(o.n);
    return o;
}

// Board contact is evaluated at the simulation rate. Keep the support height separate
// from the undisturbed surface so sinking into a soft drift never counts as a jump.
struct SnowContact {
    float sink, resistance, grip, braking, release, throwRate, lift;
};

static SnowContact boardSnow(F4 pack, float speed, float edge, float skid, float impact) {
    // A flat running board planes on loose snow. An edge concentrates load onto a
    // smaller patch, cutting through the supported surface. Landing briefly overloads it.
    const float loose = pack.x, ice = pack.y;
    const float support = 1.f / (1.f + speed * speed / 214.f);
    const float pressure = .15f + .27f * support + .17f * edge + .26f * impact;
    float sink = .006f + (.009f + .015f * edge + .012f * impact) * (1 - ice);
    sink += pack.w * pressure;
    sink = mn(.19f, sink);
    // Ploughing losses grow with the cross section of snow displaced by the tail.
    // On hard ice the board runs fast, but a sideways board sheds less speed.
    const float effort = sat(speed / 10) * loose;
    float resistance = effort * (1.8f + 3.8f * skid) * sink + .19f * loose - .12f * ice;
    float grip = 1.f - ice * (.55f - .18f * edge) + .08f * loose;
    float braking = 1.f - .35f * ice + .19f * loose;
    float release = 1.f - .13f * loose * sat(sink / .1f);
    float throwRate = (.57f + .90f * loose + .28f * sat(sink / .14f)) * (1 - .84f * ice);
    return {sink, resistance, grip, braking, release, throwRate, .84f + .32f * loose - .29f * ice};
}

// What a run is for. The first is the original score attack.
enum Play { PLAY_SCORE, PLAY_RACE, PLAY_TRIAL, PLAY_SLALOM, PLAY_PRACTICE, PLAY_FREE, NPLAY };

struct Sim {
    static constexpr float DT = 1.f / 120.f;
    World* W = nullptr;
    int play = PLAY_SCORE;
    bool rival = false;      // ridden by the machine: throws no powder of its own and reads no one's callouts
    bool lined = false;      // on the line, waiting for the start
    float urge = 0;          // rivals only, m/s^2: how hard this one pushes
    float boost = 0;         // seconds of extra push left, from gates and landed tricks in a race
    float bumpT = 0;         // since the last knock from another rider
    float landHelp = 0;      // the player's assists, nothing by default: 0..1 wider landings,
    bool railHelp = false;   // and a calmer balance on rails
    float penalty = 0;       // seconds added for missed slalom gates
    int missed = 0, nextPole = 0;
    Phase phase = READY;
    double time = 0;
    float clock = 0, doneT = 0;
    V3 p{}, v{};
    float yaw = 0, dir = 0, spd = 0, vy = 0;
    int forkSide = 0; // -1 freestyle, +1 speed, 0 missed or not reached
    F4 snow{};        // loose, ice, groomed, depth. While airborne this is the snow left on the board.
    SnowContact contact{};
    void readSnow(F4 surface) {
        snow = surface;
        float impact = landA * std::exp(-groundT * groundT * 42.f);
        float skid = std::fabs(std::sin(drift + wrapA(yaw - dir)));
        contact = boardSnow(snow, spd, sat(std::fabs(lean) / .8f), skid, impact);
        if (SNOWDAY == SNOW_POWDER)
            contact.throwRate *= .74f; // plenty of snow in the air, but not so much that the landing is hidden
        if (SNOWDAY == SNOW_SLUSH) { // wet snow holds an edge and lets nothing run
            contact.resistance += .34f + .30f * sat(spd / 20);
            contact.throwRate *= .72f;
        }
    }
    float steerS = 0, lean = 0, ant = 0, tuckS = 0, brakeS = 0, load = 0, drift = 0;
    bool air = false, big = false, prevJump = false, popped = false;
    float airT = 0, est = 0, spin = 0, spinRate = 0, grabS = 0, grabT = 0, groundT = 9, landA = 0, popT = 9, ttg = 9,
          height = 0, trickS = 0;
    float tumbleT = 0, invuln = 0, stuckT = 0, fade = 0, offT = 0;
    bool offLine = false;
    int dropAt = -1, bestAt = -1; // which named drop this air, and the best trick, came off
    int sinceGate = 0;            // tricks landed since the last gate made
    int nextGate = 0, streak = 0, gatesHit = 0, crashes = 0, landings = 0, bestTrick = 0, close = 0, respawns = 0;
    long score = 0, trickScore = 0, timeBonus = 0, cleanBonus = 0;
    float maxSpeed = 0, longestAir = 0, gateGlow = 0;
    std::string bestName;
    Callout call;
    Pulse pulse;
    Body prev{}, cur{};
    std::vector<StampU> stamps;
    bool trailReset = true;
    std::vector<uint8_t> passed;
    V3 lastStamp{};
    bool stampOn = false;
    std::vector<EmState> em;
    std::vector<double> cum;
    double cumT = 0, emT = 0;
    // somersaults. flip is the live angle in radians, + forwards, - backwards; it returns to about 0 on touchdown
    static constexpr float FLIP_MAX = 10.5f, FLIP_SETTLE = .24f, FLIP_MIN_AIR = .50f, FLIP_ASK = .60f;
    float flip = 0, flipRate = 0, flipAskT = 9, prevFlip = 0;
    int flipN = 0, flipDir = 0, flipAsk = 0,
        flips = 0; // flipN: turns committed to in this air; flips: turns landed this run
    float flipS = 0, whipS = 0, sinkS = 0, flexX = 0, flexV = 0, vyLast = 0; // picture only

    // on a rail. bal runs from -1 to 1 and falls off either end; the rider holds it with left and right
    int grind = -1, lastRail = -1, grinds = 0, tricks = 0;
    bool slide = false; // board across the rail
    float grindS = 0, grindT = 0, bal = 0, balV = 0, grindYaw = 0, railWait = 0, longestGrind = 0, clipT = 0, grindPts = 0;
    V3 grindOff{};
    std::map<std::string, int> done; // how often each trick has been landed this run; a repeat is worth less
    const PipeK* pipe = nullptr;     // the superpipe the rider is in
    bool pipeAir = false;
    bool racing() const { return CO.mode == MODE_RACE; }

    float mult() const { return 1.f + .5f * (float)std::min(8, streak / 2); }
    void say(const std::string& a, const std::string& b, int tone) {
        call.a = a;
        call.b = b;
        call.t = 0;
        call.tone = tone;
    }
    static std::string commas(long n) {
        char b[32];
        snprintf(b, sizeof b, "%ld", n);
        std::string s = b;
        for (int i = (int)s.size() - 3; i > 0; i -= 3)
            s.insert((size_t)i, ",");
        return s;
    }

    void reset(World* w) {
        std::vector<EmState> e0;
        std::vector<double> c0;
        std::vector<uint8_t> pa;
        std::vector<StampU> st;
        double keep = time;
        const int kind = play;
        const bool more = deep;
        const bool machine = rival;
        const float push = urge;
        *this = Sim();
        play = kind;
        deep = more;
        rival = machine;
        urge = push;
        W = w;
        time = keep;
        em.swap(e0);
        cum.swap(c0);
        passed.assign(w->obst.size(), 0);
        stamps.swap(st);
        (void)pa;
        p = v3(W->xc(1.5f), 0, 1.5f);
        if (play == PLAY_SLALOM && !W->poles.empty())
            p = v3(W->xc(W->poleZ), 0, W->poleZ);
        p.y = W->H(p.x, p.z);
        yaw = dir = W->spineYaw(p.z + 4.5f);
        while (nextGate < NGATE && W->gates[nextGate].z <= p.z)
            nextGate++;
        trailReset = true;
        readSnow(W->snowAt(p.x, p.z));
        sinkS = contact.sink;
        pose(DT);
        prev = cur;
        emT = time;
    }
    void start() {
        if (phase != READY)
            return;
        phase = RIDE;
        spd = 3.0f;
        vy = 0;
        clock = 0;
    }

    // ------------------------------------------------ moves
    // run-out braking, on snow or in flight: firm enough to stop short of Z_END from any speed, easing off at the end
    float settle(float s) const {
        return sat(doneT / .4f) * mx(s * s / (2 * mx(12.f, Z_END - 28 - p.z)), lrp(1.f, 4.f, sat(s / 4)));
    }
    float estimate(V3 a, V3 q) const {
        for (float t = .05f; t < 6; t += .05f) {
            q.y -= GRAV * .05f;
            a = a + q * .05f;
            if (a.y < W->H(a.x, a.z))
                return t;
        }
        return 6;
    }
    // grabs, by where the stick points as the hand goes down
    enum Hold { MELON, INDY, METHOD, STALEFISH, NOSE, TAIL, MUTE, NHOLD };
    static const char* holdName(int h) {
        static const char* N[NHOLD] = {"melon", "indy", "method", "stalefish", "nose grab", "tail grab", "mute"};
        return N[h];
    }
    bool deep = false;       // the player's fuller set of tricks: named grabs, presses, chains. Off in the tests, whose scores are pinned
    int hold = MELON;
    float bone = 0, boneT = 0; // held over in the grab's direction
    bool boned = false;
    float pressS = 0, pressT = 0, pressPts = 0, pressTurn = 0; // on the nose + or tail -
    int pressDir = 0, presses = 0;
    float railPress = 0;       // seconds of this grind on the nose or tail
    int chain = 0, bestChain = 0;
    float chainT = 0;          // time left to add to it, on the snow
    int lookOf(const Input& in) const {
        const bool side = std::fabs(in.steer) > .45f, up = in.up > .5f, down = in.brake > .5f;
        return up && down ? METHOD : up ? (side ? MUTE : NOSE) : down ? (side ? STALEFISH : TAIL) : side ? INDY : MELON;
    }
    std::string trickNow(int halves, int turns) const { // for the interface, in flight
        return trickName(spin, halves, turns, flipDir > 0, grabT > .20f ? hold : -1, boned);
    }
    static std::string trickName(float turned, int halves, int turns, bool front, int grab, bool out) {
        std::string n = trickName(turned, halves, turns, front, false);
        if (grab < 0)
            return n;
        std::string g = std::string(out ? "boned " : "") + holdName(grab);
        if (n.empty()) {
            if (grab != NOSE && grab != TAIL)
                g += grab == MELON ? " grab" : "";
            g[0] = (char)std::toupper(g[0]);
            return g;
        }
        return n + " " + g;
    }
    static std::string trickName(float turned, int halves, int turns, bool front, bool grab) {
        std::string n;
        if (turns) {
            n = turns > 2 ? "Triple " : turns > 1 ? "Double " : "";
            n += front ? "frontflip" : "backflip";
            if (turns == 1)
                n[0] = front ? 'F' : 'B';
            if (halves)
                n += " " + std::to_string(halves * 180);
        } else if (halves)
            n = (turned < 0 ? "Frontside " : "Backside ") + std::to_string(halves * 180);
        if (grab)
            n += n.empty() ? "Melon grab" : " melon";
        return n;
    }
    float flipNeed(int n) const {
        return (2 * PI * n - flip * flipDir) / FLIP_MAX + FLIP_SETTLE;
    } // seconds to bring n turns round to the feet
    void dropFlip() {
        float w = wrapA(flip);
        prev.flip += w - flip;
        cur.flip += w - flip;
        flip = w;
        flipRate = 0;
        flipN = flipAsk = 0;
    } // whole turns are forgotten; what is left eases out
    // a fresh tap. The first needs air to turn in; another is taken once the last is well round, even when there is not quite time for it
    bool startFlip(int d) {
        if (phase != RIDE || !air || !big || tumbleT > 0)
            return false;
        float left = est - airT;
        if (!flipN) {
            if (left < FLIP_MIN_AIR)
                return false;
            flipDir = d;
            flipN = 1;
            return true;
        }
        if (d != flipDir || flipN >= 3 || flip * flipDir - 2 * PI * (flipN - 1) < 2.2f ||
            left < flipNeed(flipN + 1) * .62f)
            return false;
        flipN++;
        return true;
    }
    void flipStep(const Input& in, float dt) {
        if (flipAsk && flipAskT < FLIP_ASK && popped && !flipN && startFlip(flipAsk))
            flipAsk = 0; // asked for while loading the pop
        if (!flipN)
            return;
        const float left = est - airT;
        const bool held = in.flip * flipDir > .5f;
        if (held && flipN < 3 && flip * flipDir - 2 * PI * (flipN - 1) > 4.2f && left > flipNeed(flipN + 1))
            flipN++; // held on: round again, but only where it fits
        const float rem = 2 * PI * flipN - flip * flipDir;
        float w = mx(held ? 8.4f : 4.6f, rem / mx(.06f, left - FLIP_SETTLE));
        w = mn(mn(w, FLIP_MAX), rem * 7); // big air turns slow and long; opening up brakes it
        float r = flipRate * flipDir;
        r += mx(-120 * dt, mn(42 * dt, w - r));
        flipRate = r * flipDir;
        flip += flipRate * dt;
    }
    // rails: how a board gets on, stays on and comes off
    static const char* railName(int type, bool slide) {
        static const char* N[][2] = {{"50-50", "Boardslide"}, {"Box glide", "Box slide"}, {"Log ride", "Log slide"}, {"Pipe ride", "Pipe slide"}, {"Fence grind", "Fence slide"}, {"Roof ride", "Roof slide"}};
        return N[type][slide];
    }
    bool tryRail() {
        if (phase != RIDE || tumbleT > 0 || railWait > 0 || invuln > 1.2f)
            return false;
        for (int i = 0; i < (int)W->rails.size(); i++) {
            const World::Rail& q = W->rails[(size_t)i];
            const float rx = p.x - q.a.x, rz = p.z - q.a.z, t = rx * q.d.x + rz * q.d.z;
            if (t < -.3f || t > q.L - .4f)
                continue;
            const float lat = rx * q.d.z - rz * q.d.x, hs = std::hypot(v.x, v.z), al = hs > .1f ? (v.x * q.d.x + v.z * q.d.z) / hs : 1;
            if (std::fabs(lat) > q.w * .5f + (air ? .75f : .5f) || al < .6f)
                continue;
            const float over = p.y - q.top(t), slope = (q.b.y - q.a.y) / q.L;
            if (air) { // coming down on to it, with a little help from just above
                const float fall = v.y - slope * hs;
                if (fall > 1.6f || over < -.6f || over > (fall < .5f ? .55f : .25f))
                    continue;
            } else if (!q.rideOn || t > 2.5f)
                continue;
            if (air && big && !award(true))
                return false;
            grind = lastRail = i;
            grindS = mx(0, t);
            grindOff = v3(p.x - (q.a.x + q.d.x * t), over, p.z - (q.a.z + q.d.z * t));
            const float quarter = std::round(spin / (PI / 2));
            slide = ((int)std::fabs(quarter) & 1) || brakeS > .4f;
            grindYaw = slide ? (spin < 0 ? -PI / 2 : PI / 2) : 0;
            prev.spin += wrapA(spin) - spin;
            cur.spin += wrapA(spin) - spin;
            spin = wrapA(spin);
            spinRate = 0;
            dropFlip();
            spd = mx(3.f, hs * al * std::sqrt(1 + slope * slope));
            bal = mx(-.45f, mn(.45f, lat * .35f + wrapA(spin - grindYaw) * .22f));
            const float tip = u01(hash2(i, (int)(p.x * 50), 77u)) - .5f; // nobody lands dead centre
            bal += tip * .30f;
            balV = 0;
            grindT = 0;
            grindPts = 0;
            railPress = 0;
            grinds++;
            pulse.landing = mx(pulse.landing, .16f);
            air = big = popped = false;
            airT = 0;
            load = 0;
            pipeAir = false;
            return true;
        }
        return false;
    }
    float railGrip() const { // how twitchy it is
        const World::Rail& q = W->rails[(size_t)grind];
        const float wide = q.type == RAIL_BOX || q.type == RAIL_ROOF ? .55f : q.type == RAIL_LOG ? .85f : q.type == RAIL_PIPE ? .75f : 1.f;
        return wide * (slide ? 1.2f : 1.f) * (1 + .22f * mn(6.f, grindT));
    }
    void bankGrind() {
        if (grindT > longestGrind)
            longestGrind = grindT;
        if (grindT > .18f)
            pay(std::string(railPress > .5f && railPress > .4f * grindT ? (pressDir > 0 ? "Nose press " : "Tail press ") : "") + (railPress > .5f && railPress > .4f * grindT ? (slide ? "slide" : "grind") : railName(W->rails[(size_t)grind].type, slide)),
                120 + (int)grindPts, false);
    }
    void leaveRail(float up, bool pop) {
        const World::Rail& q = W->rails[(size_t)grind];
        const float slope = (q.b.y - q.a.y) / q.L, hs = spd / std::sqrt(1 + slope * slope), keep = wrapA(spin);
        bankGrind();
        pressDir = 0;
        pressT = 0;
        dir = yaw = std::atan2(q.d.x, q.d.z);
        grind = -1;
        railWait = .35f;
        takeoff(hs, slope * hs + up);
        prev.spin = cur.spin = spin = slide ? 0 : keep;
        if (slide)
            prev.spin = cur.spin = spin = grindYaw * .999f; // the board is still across: turn it on or back
        popped = pop;
    }
    void grindStep(const Input& in, float dt) {
        const World::Rail* q = &W->rails[(size_t)grind];
        const float slope = (q->b.y - q->a.y) / q->L, c = 1 / std::sqrt(1 + slope * slope);
        const float rub = q->type == RAIL_LOG ? .9f : q->type == RAIL_FENCE ? .6f : .25f;
        spd = mx(0, spd + (-GRAV * slope * c - rub - .0035f * spd * spd - (slide ? .5f : 0)) * dt);
        grindS += spd * c * dt;
        grindT += dt;
        grindPts += (slide ? 520.f : 380.f) * dt;
        const int lean2 = deep && grindT > .15f ? (in.up > .5f && in.brake < .5f) - (in.brake > .5f && in.up < .5f) : 0; // weight over one end: worth more, harder to hold
        if (lean2)
            pressDir = lean2;
        pressS += (lean2 - pressS) * (1 - std::exp(-9 * dt));
        if (lean2) {
            railPress += dt;
            grindPts += 260.f * dt;
        }
        const float t = (float)time, g = railGrip() * (1 + .32f * std::fabs(pressS));
        // an inverted pendulum with a gust under it
        balV += ((railHelp ? 3.6f : 5.4f) * g * bal + (railHelp ? 1.3f : 2.7f) * g * (gn(t * 1.7f, lastRail * 3.1f, 140u) + .5f * gn(t * 4.3f, lastRail * 7.7f, 141u)) + 9.5f * in.steer - (railHelp ? 2.6f : 1.5f) * balV) * dt;
        bal += balV * dt;
        grindOff = grindOff * std::exp(-13 * dt);
        while (grindS >= q->L) { // on to the next piece, if it starts where this one stops
            int next = -1;
            for (int i = 0; i < (int)W->rails.size(); i++)
                if (i != grind && len(W->rails[(size_t)i].a - q->b) < .6f)
                    next = i;
            if (next < 0)
                break;
            const float over = grindS - q->L, bend = wrapA(std::atan2(W->rails[(size_t)next].d.x, W->rails[(size_t)next].d.z) - std::atan2(q->d.x, q->d.z));
            balV -= bend * mn(20.f, spd) * .11f; // a bend throws the rider outwards
            grind = lastRail = next;
            q = &W->rails[(size_t)grind];
            grindS = over;
        }
        const float s = mn(grindS, q->L), sl2 = (q->b.y - q->a.y) / q->L;
        p = v3(q->a.x + q->d.x * s, q->top(s), q->a.z + q->d.z * s) + grindOff;
        dir = yaw = std::atan2(q->d.x, q->d.z);
        const float hs = spd / std::sqrt(1 + sl2 * sl2);
        vy = sl2 * hs;
        v = v3(q->d.x * hs, vy, q->d.z * hs);
        spin += wrapA(grindYaw - spin) * (1 - std::exp(-14 * dt));
        height = p.y - W->H(p.x, p.z);
        groundT = 1;
        landA = 0;
        stampOn = false;
        if (std::fabs(bal) > 1) {
            const float sd = bal > 0 ? 1.f : -1.f;
            const float up = vy + .8f;
            grind = -1;
            railWait = .9f;
            takeoff(hs, up);
            v = v + rightOf(dir) * (sd * 2.4f);
            crash("Lost balance");
            return;
        }
        const bool rel = !in.jump && prevJump && load > 0;
        load = in.jump ? mn(1, load + dt / .30f) : 0;
        if (rel)
            leaveRail(2.9f + 2.1f * mx(.35f, loadLast), true);
        else if (grindS >= q->L)
            leaveRail(.4f, false);
        else if (spd < 1.6f)
            leaveRail(1.2f, false);
        loadLast = load;
    }
    float loadLast = 0, railGone = 9;
    void railSide() { // rode into the side of one
        if (air || grind >= 0 || clipT > 0 || phase != RIDE || invuln > 0)
            return;
        for (auto& q : W->rails) {
            const float rx = p.x - q.a.x, rz = p.z - q.a.z, t = rx * q.d.x + rz * q.d.z, lat = rx * q.d.z - rz * q.d.x;
            if (t < .5f || t > q.L || std::fabs(lat) > q.w * .5f + .16f)
                continue;
            const float up = q.top(t) - p.y;
            if (up < .30f || up > 1.5f + (q.type == RAIL_PIPE ? q.w : 0))
                continue;
            const float sd = lat < 0 ? -1.f : 1.f;
            p.x += q.d.z * sd * .35f;
            p.z -= q.d.x * sd * .35f;
            p.y = W->H(p.x, p.z);
            spd *= .74f;
            dir += sd * .10f;
            yaw = dir;
            clipT = .6f;
            pulse.hit = true;
            say("Clipped the rail", "", 2);
            return;
        }
    }

    // Safety netting, one way only: it catches a rider crossing from the piste side below its top, so nobody is ever held outside.
    // The fences of the finish pen keep a rider out of the crowd the same way. `from` is where this step began.
    void netCatch(V3 from) {
        if (phase == READY)
            return;
        for (auto& net : W->nets) {
            if (p.z < net.p.front().z || p.z > net.p.back().z)
                continue;
            size_t i = 1;
            while (i + 1 < net.p.size() && net.p[i].z < p.z)
                i++;
            const V3 a = net.p[i - 1], b = net.p[i];
            const float slope = (b.x - a.x) / mx(.01f, b.z - a.z);
            auto past = [&](V3 q) { return (q.x - (a.x + slope * (q.z - a.z))) * net.side + .35f; };
            if (past(from) > 0 || past(p) <= 0 || p.y - W->H(p.x, p.z) >= 1.9f)
                continue;
            const float speed = air ? std::hypot(v.x, v.z) : spd, k = 1 / std::sqrt(1 + slope * slope);
            const float headOn = (std::sin(dir) - slope * std::cos(dir)) * net.side * k; // 1: square into it
            p.x = a.x + slope * (p.z - a.z) - net.side * .75f;
            dir = yaw = std::atan2(W->xc(p.z + 18) - p.x, 18.f);
            stampOn = false;
            pulse.hit = true;
            if (speed > 21 && headOn > .85f && tumbleT <= 0 && phase == RIDE)
                crash("Into the netting");
            else if (phase == RIDE && (call.t > .5f || call.a != "Into the netting")) {
                streak = std::max(0, streak - 4);
                say("Into the netting", "", 2);
            }
            caught(mx(speed * .45f, mn(speed, 4.f)));
            return;
        }
        if (W->crowdN && p.z > Z_FINISH - PEN_BEFORE) {
            const float za = Z_FINISH + PEN_ARC_Z, off = penOff(*W, mn(p.z, za)) - .6f, c = W->xc(mn(p.z, za));
            const float ex = (p.x - c) / off, ez = mx(0, p.z - za) / (PEN_ARC_R - .6f), r = std::sqrt(ex * ex + ez * ez);
            const float fx = (from.x - W->xc(mn(from.z, za))) / off, fz = mx(0, from.z - za) / (PEN_ARC_R - .6f);
            if (r > 1 && fx * fx + fz * fz <= 1.001f && p.y - W->H(p.x, p.z) < 1.2f) {
                p.x = c + ex / r * off * .999f;
                if (p.z > za)
                    p.z = za + ez / r * (PEN_ARC_R - .6f) * .999f;
                dir = yaw = std::atan2(c - p.x, za - 20 - p.z);
                stampOn = false;
                caught((air ? std::hypot(v.x, v.z) : spd) * .5f);
            }
        }
    }
    void caught(float speed) {
        if (air) {
            v.x = std::sin(dir) * speed;
            v.z = std::cos(dir) * speed;
        } else {
            spd = speed;
            p.y = W->H(p.x, p.z);
            v = headOf(dir) * speed;
        }
    }

    void takeoff(float hs, float up) {
        if (tumbleT <= 0) {
            prev.flip -= cur.flip;
            cur.flip = 0;
            flip = 0;
        }
        flipRate = 0;
        flipN = 0;
        if (pressDir && grind < 0) { // popped out of a press: it counts, and links
            if (pressT > .35f)
                pay(pressDir > 0 ? "Nose press" : "Tail press", 60 + (int)pressPts, false);
            pressDir = 0;
        }
        air = true;
        airT = 0;
        v = v3(std::sin(dir) * hs, up, std::cos(dir) * hs);
        pipeAir = false;
        if (const PipeK* q = grind < 0 ? W->pipeAt(p.x, p.z) : nullptr) { // off the lip of a pipe: up, and back down the same wall
            const float dx = p.x - W->xc(p.z), sd = dx < 0 ? -1.f : 1.f;
            if (std::fabs(dx) > q->flat + q->reach() * .55f && v.x * sd > -.2f) {
                const float room = mx(0, std::fabs(dx) - (q->lip() - .75f));
                v.x = -sd * (.22f + .5f * room);
                if (v.y > 8)
                    v.y = 8 + (v.y - 8) * .30f; // high enough to spin, low enough to come back to the wall
                pipeAir = true;
            }
        }
        spin = 0;
        prev.spin -= cur.spin;
        cur.spin = 0;
        spinRate = 0;
        grabT = 0;
        boned = false;
        bone = 0;
        popped = false;
        stampOn = false;
        est = estimate(p, v);
        big = est > .55f;
        if (est > .3f)
            popT = 0;
        dropAt = -1;
        for (int i = 0; i < NDROP; i++)
            if (p.z > DROPS[i].z - 14 && p.z < DROPS[i].z + 12)
                dropAt = i;
    }
    void crash(const char* why) {
        if (tumbleT > 0 || phase != RIDE)
            return;
        dropFlip();
        tumbleT = 1.35f;
        streak = 0;
        chain = pressDir = 0;
        chainT = 0;
        crashes++;
        pulse.hit = true;
        spd *= .38f;
        v.x *= .38f;
        v.z *= .38f;
        v.y = mn(v.y, 1);
        prev.spin -= cur.spin;
        cur.spin = 0;
        spin = 0;
        spinRate = 0;
        big = false;
        grabS = 0;
        load = 0;
        say(why, "Streak lost", 2);
    }
    void respawn() {
        const float z = mn(p.z + 4, Z_FINISH - 20);
        dropIn(W->lineX(z), z, W->spineYaw(z), 8);
        say("Back on line", "", 0);
    }
    void standAt(float x, float z) { // moved along the line, before the start
        p = v3(x, W->H(x, z), z);
        pose(DT);
        prev = cur;
    }
    void dropIn(float x, float z, float heading, float speed) { // put down on the snow, already moving
        p = v3(x, 0, z);
        p.y = W->H(p.x, p.z);
        dir = yaw = heading;
        spd = speed;
        grind = -1;
        // A rescue starts on the local tangent. Reusing vertical velocity or a stale
        // edge from the previous line causes an immediate hop or a sideways plume.
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        V3 forward = headOf(dir);
        v = norm(forward + UP * (gx * forward.x + gz * forward.z)) * spd;
        vyLast = vy = v.y;
        air = big = popped = false;
        airT = height = load = grabS = grabT = 0;
        groundT = popT = ttg = 9;
        spin = spinRate = 0;
        flip = flipRate = flipS = whipS = 0;
        flipN = flipAsk = 0;
        lean = drift = ant = steerS = brakeS = flexX = flexV = 0;
        tumbleT = 0;
        invuln = 2;
        stuckT = offT = 0;
        streak = 0;
        fade = 1;
        stampOn = false;
        respawns++;
        trailReset = true;
        em.clear();
        cum.clear();
        stamps.clear();
        landA = 0;
        readSnow(W->snowAt(p.x, p.z));
        sinkS = contact.sink;
        while (nextGate < NGATE && W->gates[nextGate].z <= p.z)
            nextGate++; // carried past these: missed, never scored
        if (play == PLAY_SLALOM)
            while (nextPole < (int)W->poles.size() && W->poles[(size_t)nextPole].z <= p.z)
                missPole();
        pose(DT);
        prev = cur;
    }
    struct {
        float turned;
        int halves, turns;
        bool front;
        float err, ferr;
    } landed{};
    // points for a trick by name. In a race repeats wear off between gates; elsewhere each trick pays best the first time
    void pay(std::string name, int pts, bool sketchy) {
        int worn = racing() && !deep ? std::max(1, sinceGate++) : 1 + std::min(3, done[name]++);
        float linked = 1;
        if (deep) { // one trick into the next: every link is worth more, as long as the chain holds
            chain = chainT > 0 && !sketchy ? chain + 1 : 1;
            chainT = sketchy ? 0 : 2.6f;
            bestChain = std::max(bestChain, chain);
            linked = 1 + .25f * (float)std::min(8, chain - 1);
        }
        pts = std::max(1, (int)std::lround(pts * mult() * linked / (10 * worn))) * 10;
        score += pts;
        trickScore += pts;
        tricks++;
        if (!racing() && !sketchy)
            streak++; // a clean trick keeps the chain going
        if (pts > bestTrick) {
            bestTrick = pts;
            bestName = name;
            bestAt = dropAt;
        }
        if (contest() && !sketchy)
            boost = mn(2.6f, boost + .5f + pts * .00035f);
        say(name,
            std::string(sketchy    ? "Sketchy  +"
                        : worn > 1 ? "Repeat  +"
                                   : "+") +
                commas(pts) + (chain > 1 ? "   " + std::to_string(chain) + " linked" : ""),
            sketchy || worn > 1 ? 0 : 1);
    }
    // the flight just ended, on snow or on a rail. False if it ended badly
    bool award(bool onRail) {
        if (onRail) {
            const int quarters = (int)std::lround(std::fabs(spin) / (PI / 2));
            landed = {spin, quarters / 2, (int)std::lround(std::fabs(flip) / (2 * PI)), flip > 0, 0, std::fabs(wrapA(flip))};
            longestAir = mx(longestAir, airT);
        }
        const auto [turned, halves, turns, front, err, ferr] = landed;
        if (ferr > 1.05f + .45f * landHelp) {
            crash("Under-rotated");
            return false;
        }
        if (err > 1.12f + .45f * landHelp) {
            crash("Caught an edge");
            return false;
        }
        static const int SP[] = {0, 250, 650, 1150, 1800, 2600, 3500, 4500, 5600}, FL[] = {0, 900, 2600, 5200};
        int pts = SP[std::min(8, halves)] + FL[std::min(3, turns)] + (front ? 100 * turns : 0);
        std::string name = deep ? trickName(turned, halves, turns, front, grabT > .20f ? hold : -1, boned) : trickName(turned, halves, turns, front, grabT > .20f);
        if (turns && halves)
            pts = pts * 5 / 4; // turning on two axes at once
        if (grabT > .20f)
            pts += 180 + (int)(grabT * 340) + (deep ? (hold == MELON ? 0 : hold == METHOD || hold == STALEFISH ? 160 : 80) + (boned ? 260 : 0) : 0);
        flips += turns;
        if (airT > .75f) {
            pts += (int)(airT * 130);
            if (name.empty() && !onRail)
                name = airT > 1.7f ? "Huge air" : "Clean air";
        }
        if (!pts || name.empty())
            return true;
        bool sketchy = err > .50f || ferr > .42f;
        if (sketchy) {
            pts /= 2;
            spd *= .82f;
        } else if ((halves || turns) && err < .16f && ferr < .14f)
            pts = pts * 23 / 20;
        pay(name, pts, sketchy);
        return true;
    }
    void land() {
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        V3 n = norm(v3(-gx, 1, -gz));
        float vg = gx * v.x + gz * v.z, imp = mx(0, (vg - v.y) * n.y), str = sat((imp - 1.2f) / 9.5f),
              hs = std::hypot(v.x, v.z);
        V3 t = norm(v3(v.x, vg, v.z));
        float s = dot(v, t);
        air = false;
        F4 surface = W->snowAt(p.x, p.z);
        spd = mx(s, hs * .8f) * (1 - (.05f + .035f * surface.x) * str);
        vy = vg;
        if (W->pipeAt(p.x, p.z) && gx * gx > .12f) { // on the wall: the drop turns into speed down it
            const float into = -dot(v, n);
            const V3 along = v + n * into;
            str = sat((into - 2.2f) / 9.5f);
            spd = len(along) * (1 - .06f * str);
            dir = yaw = std::atan2(along.x, along.z);
            vy = along.y;
        }
        pipeAir = false;
        groundT = 0;
        lastStamp = p; // the next cut starts at touchdown, with no line drawn through the air
        stampOn = true;
        landA = str;
        readSnow(surface);
        if (airT > .22f)
            crater(mx(str, .12f));
        int halves = (int)std::lround(std::fabs(spin) / PI);
        float err = std::fabs(std::fabs(spin) - halves * PI), w = wrapA(spin);
        prev.spin += w - spin;
        cur.spin += w - spin;
        float turned = spin;
        spin = w;
        spinRate = 0;
        const int turns = (int)std::lround(std::fabs(flip) / (2 * PI));
        const bool front = flip > 0;
        const float ferr = std::fabs(wrapA(flip));
        dropFlip();
        if (airT > .25f || str > .15f) {
            pulse.landing = mx(pulse.landing, mx(.08f, str));
            if (phase == RIDE)
                landings++;
        }
        if (phase != RIDE)
            return;
        longestAir = mx(longestAir, airT);
        if (tumbleT > 0 || !big) {
            load = 0;
            return;
        }
        landed = {turned, halves, turns, front, err, ferr};
        award(false);
    }
    // Nose and tail presses: both triggers on open snow. The board pivots on its end with left and right; hold it too long and it washes out.
    bool pressing(const Input& in, float dt) {
        const bool can = deep && phase == RIDE && tumbleT <= 0 && !pipe && spd > 4 && grind < 0;
        const bool want = can && in.up > .5f && in.brake > .5f;
        if (want && !pressDir) {
            if (groundT < .12f && landA > .5f)
                return false;
            pressDir = tuckS >= brakeS ? 1 : -1; // whichever was held first is the end he leans on
            pressT = pressPts = pressTurn = 0;
        }
        if (!pressDir)
            return false;
        if (want && pressT < 2.8f) {
            pressT += dt;
            pressPts += (210 + 70 * std::fabs(in.steer)) * dt;
            const float turn = in.steer * 4.6f * sat(pressT * 4) * dt;
            spin += turn;
            pressTurn += turn;
            pressS += (pressDir - pressS) * (1 - std::exp(-9 * dt));
            chainT = mx(chainT, .4f);
            return true;
        }
        const bool late = want;
        const int halves = (int)std::lround(std::fabs(pressTurn) / PI);
        const float err = std::fabs(std::fabs(pressTurn) - halves * PI);
        if (pressT > .35f) {
            static const int SP[] = {0, 180, 420, 760, 1100};
            const char* end = pressDir > 0 ? "Nose" : "Tail";
            presses++;
            if (late) {
                spd *= .72f;
                chainT = 0;
                say("Washed out", "Held too long", 2);
                pulse.hit = true;
            } else
                pay(halves ? std::string(end) + " butter " + std::to_string(halves * 180) : std::string(end) + " press", 60 + (int)pressPts + SP[std::min(4, halves)], halves && err > .75f);
        }
        const float w = wrapA(spin);
        prev.spin += w - spin;
        cur.spin += w - spin;
        spin = w;
        pressDir = 0;
        return false;
    }
    void groundStep(const Input& raw, float dt) {
        Input in = raw;
        if (pressing(raw, dt)) {
            in.up = in.brake = 0;
            in.steer *= .22f; // the stick turns the board under him, not his line
        } else if (grind < 0)
            pressS *= std::exp(-10 * dt);
        if (chainT > 0 && !pressDir)
            chainT = mx(0, chainT - dt);
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        float sd = std::sin(dir), cd = std::cos(dir), sl = gx * sd + gz * cd, c = 1 / std::sqrt(1 + sl * sl),
              side = std::fabs(p.x - W->xc(p.z)) - W->hw(p.z);
        readSnow(W->snowAt(p.x, p.z));
        float acc = -GRAV * sl * c - .40f - contact.resistance - lrp(.0072f, .0050f, tuckS) * spd * spd -
                    .7f * lean * lean - brakeS * contact.braking * (6.6f + .05f * spd) -
                    .011f * spd * spd * sat((side - 3) / 10);
        if (phase == RIDE && spd < 7 && !in.brake) {
            // Push harder to get moving after a fall in deep snow.
            float push = tumbleT > 0 ? 0.f : ss(.04f, .14f, contact.sink) * snow.x;
            acc += (lrp(3.0f, 4.2f, in.up) + push) * (1 - spd / 7);
        }
        if (rival && phase == RIDE && tumbleT <= 0)
            acc += urge;
        if (boost > 0 && phase == RIDE && tumbleT <= 0) {
            acc += 2.6f * sat(boost * 2) * (1 - .5f * ss(24, 34, spd));
            boost = mx(0, boost - dt);
        }
        if (pipe && phase == RIDE && tumbleT <= 0 && !in.brake)
            acc += 4.2f * mx(0, 1 - spd / 17); // pumping through the transitions
        float slip = wrapA(yaw - dir);
        acc -= std::fabs(std::sin(slip)) * spd * .50f;
        if (tumbleT > 0)
            acc -= 3.0f * mx(0, spd - (6.f - 1.5f * snow.x)); // a fall slides farther on a firm surface
        if (phase == DONE)
            acc = -settle(spd);
        spd = mx(0, spd + acc * dt);
        float rate = lrp(2.5f, 1.30f, sat((spd - 5) / 21)) * lrp(1, .74f, tuckS) * lrp(1, 1.3f, brakeS);
        pipe = W->pipeAt(p.x, p.z);
        if (pipe)
            rate = mx(rate, 2.1f);
        if (steerS * yaw > 0)
            rate *= 1 - (pipe ? ss(1.25f, 1.50f, std::fabs(yaw)) : ss(.75f, 1.25f, std::fabs(yaw)));
        if (tumbleT > 0)
            rate *= .15f;
        float away = wrapA(yaw - W->spineYaw(p.z + 6));
        if (steerS * away < 0)
            rate *= 1 + .15f * sat(std::fabs(away) * 3); // coming back to the line is a touch quicker than leaving it
        yaw += steerS * rate * dt;
        yaw += wrapA(W->spineYaw(p.z + 6) - yaw) * (1 - std::fabs(steerS)) * (pipe ? .25f : .75f) * dt;
        if (pipe) { // the walls pull the board round and back down
            const V3 rt = rightOf(dir);
            const float cross = gx * rt.x + gz * rt.z, pull = -GRAV * cross / (1 + cross * cross + sl * sl) / mx(5.f, spd) * dt;
            yaw += pull;
            dir += pull;
        }
        const float response = lrp(lrp(9.5f, 6.8f, sat(spd / 26)), 3.0f, brakeS);
        dir += wrapA(yaw - dir) * (1 - std::exp(-response * contact.grip * dt));
        float hs = spd * c, nx = p.x + std::sin(dir) * hs * dt, nz = p.z + std::cos(dir) * hs * dt, ny = W->H(nx, nz),
              vg = (ny - p.y) / dt;
        bool rel = phase == RIDE && !in.jump && prevJump && load > 0;
        if (in.jump && tumbleT <= 0 && phase == RIDE)
            load = mn(1, load + dt / .36f);
        if (rel && spd > 1.5f) {
            float up = mx(vg, -2.f + .9f * vg) + (2.6f + 2.5f * load) * contact.release;
            load = 0;
            takeoff(hs, up);
            popped = true;
            p = p + v * dt;
            if (p.y < W->H(p.x, p.z))
                p.y = W->H(p.x, p.z) + .01f;
            return;
        }
        // Let the legs absorb a hard impact before testing for another natural lip.
        // The immediate change from free-flight to the slower ground tangent can
        // otherwise launch the board again one tick after an ordinary landing.
        // A deliberately loaded pop or a sharp drop still releases the board.
        bool supported = groundT < .20f * ss(.15f, .75f, landA) && load == 0 && vy - vg < 3.f;
        if (phase == RIDE && !supported && vg < vy - (GRAV + 7) * dt && spd > 5) {
            float up = vy;
            bool pop = load > 0;
            if (pop)
                up += (1.6f + 1.9f * load) * contact.release;
            load = 0;
            takeoff(hs, up);
            popped = pop;
            p = p + v * dt;
            return;
        }
        if (!in.jump)
            load = phase == DONE ? mx(0, load - dt * 4) : 0; // a crouch held over the line stands up smoothly
        p = v3(nx, ny, nz);
        vy = vg;
        v = v3(std::sin(dir) * hs, vg, std::cos(dir) * hs);
        height = 0;
        groundT += dt;
        if (!pressDir)
            spin *= std::exp(-dt * 7);
        flip *= std::exp(-dt * 7);
        if (tumbleT <= 0 || spd > 2) {
            if (stampOn) {
                float cut = sat(spd / 3) * contact.sink,
                      sk = tumbleT > 0 ? .5f : .70f * std::fabs(std::sin(drift + wrapA(yaw - dir)));
                if (cut > .001f && stamps.size() < 512)
                    stamps.push_back({{lastStamp.x, lastStamp.z, p.x, p.z},
                                      {sat(std::fabs(lean) / .8f) * (lean < 0 ? -1.f : 1.f), furrow(cut, sk), sk, snow.x}});
            }
            lastStamp = p;
            stampOn = true;
        }
    }
    // How deep the snow is left cut, which is more than the board sinks: an edge ploughs a turn out sideways and a braking board
    // shovels. Only the picture reads it; the ride goes by contact.sink.
    float furrow(float cut, float skid) const {
        const float edge = sat(std::fabs(lean) / .8f), soft = .25f + .75f * snow.x;
        return mn(mn(.27f, cut + .10f), cut * (1 + .75f * edge * edge + .8f * sat(skid)) + soft * (1 - snow.y) * sat(spd / 9) * (.050f * edge * edge + .045f * sat(skid)));
    }
    void crater(float str) { // the hole a landing leaves, and what it throws up round itself
        const float soft = (.30f + .70f * snow.x) * (1 - .85f * snow.y), depth = mn(.27f, (.05f + .24f * str) * soft);
        if (depth < .012f || stamps.size() >= 512)
            return;
        const V3 h = headOf(dir) * (.75f + .45f * str + .012f * spd);
        stamps.push_back({{p.x - h.x * .55f, p.z - h.z * .55f, p.x + h.x, p.z + h.z}, {9, depth, .34f + .42f * str, snow.x}}); // 9: a crater, not a cut
    }
    void airStep(const Input& in, float dt) {
        if (phase == DONE) {
            float hs = std::hypot(v.x, v.z), k = hs > .01f ? mx(0, hs - settle(hs) * dt) / hs : 1;
            v.x *= k;
            v.z *= k;
        }
        airT += dt;
        v.y -= GRAV * dt;
        if (!pipeAir)
            v = v + rightOf(dir) * (steerS * (big ? 1.6f : 3.0f) * dt);
        dir = std::atan2(v.x, v.z);
        yaw += wrapA(dir - yaw) * 5 * dt;
        spd = len(v);
        p = p + v * dt;
        float g = W->H(p.x, p.z), gx, gz;
        W->grad(p.x, p.z, .6f, gx, gz);
        height = p.y - g;
        float cl = gx * v.x + gz * v.z - v.y;
        ttg = cl > .1f ? mx(0, height) / cl : 9;
        if (in.jump && !prevJump && !popped && airT < .15f) {
            v.y += 2.4f;
            popped = true;
            est = airT + estimate(p, v);
            big = est > .55f;
        }
        if (big && tumbleT <= 0) {
            float tgt = std::round((spin + spinRate * .20f) / PI) * PI;
            bool settle = std::fabs(in.steer) < .3f || (ttg < .24f && std::fabs(tgt - spin) < 1.0f);
            if (settle)
                spinRate += ((tgt - spin) * 62 - spinRate * 15) * dt;
            else if (airT > .08f)
                spinRate += mx(-26 * dt, mn(26 * dt, in.steer * 6.8f - spinRate));
            spin += spinRate * dt;
            bool g2 = in.jump && airT > .18f && ttg > .16f;
            if (deep && g2) {
                if (grabS <= .02f) {
                    hold = lookOf(in);
                    boneT = 0;
                }
                const bool out = grabS > .7f && (in.up > .5f || in.brake > .5f);
                boneT += out ? dt : 0;
                bone += ((out ? 1.f : 0.f) - bone) * (1 - std::exp(-7 * dt));
                boned |= boneT > .35f;
            } else
                bone *= std::exp(-7 * dt);
            grabS = mx(0, mn(1, grabS + (g2 ? dt / .16f : -dt / .16f)));
            if (grabS > .7f)
                grabT += dt;
            flipStep(in, dt);
        } else
            flip *= std::exp(-dt * 7);
        if (airT > .06f && tryRail())
            return;
        if (p.y <= g && airT > .02f) {
            p.y = g;
            height = 0;
            land();
        }
    }
    void obstacles() {
        if (invuln > 0 || phase == READY)
            return;
        int b = (int)((p.z + 60) / 8);
        for (int k = std::max(0, b - 1); k <= std::min((int)W->bins.size() - 1, b + 1); k++)
            for (int i : W->bins[k]) {
                const Obst& o = W->obst[i];
                float dx = p.x - o.x, dz = p.z - o.z, d = std::sqrt(dx * dx + dz * dz), R = o.r + .30f;
                if (p.y > o.y + o.h)
                    continue;
                if (phase == DONE) { // slide round it: no hit, and no push once stopped
                    if (d < R && d > .001f) {
                        float k = mn(R - d, spd * DT) / d;
                        p.x += dx * k;
                        p.z += dz * k;
                        if (!air)
                            p.y = W->H(p.x, p.z);
                    }
                    continue;
                }
                if (d < R) {
                    V3 r = rightOf(dir);
                    float lat = dx * r.x + dz * r.z, sg = lat < 0 ? -1.f : 1.f;
                    p.x = o.x + r.x * sg * (R + .12f);
                    p.z = o.z + r.z * sg * (R + .12f);
                    if (!air)
                        p.y = W->H(p.x, p.z);
                    invuln = .5f;
                    stampOn = false;
                    passed[i] = 1;
                    if (std::fabs(lat) > R * .72f) {
                        spd *= .70f;
                        v.x *= .7f;
                        v.z *= .7f;
                        dir += sg * .12f;
                        yaw = dir;
                        pulse.hit = true;
                        streak = std::max(0, streak - 4);
                        if (phase == RIDE)
                            say(o.kind == 2 ? "Clipped the wall" : o.kind ? "Clipped the rock" : "Brushed the trunk", "", 2);
                    } else {
                        dir = yaw = std::atan2(W->xc(p.z + 25) - p.x, 25.f);
                        crash(o.kind == 2 ? "Hit the house" : o.kind ? "Hit the rock" : "Hit the timber");
                        invuln = 2.2f;
                    }
                    return;
                }
                if (!passed[i] && p.z > o.z && dz < 1.5f && d < o.r + 1.35f && spd > 11 && phase == RIDE &&
                    tumbleT <= 0) {
                    passed[i] = 1;
                    close++;
                    int pts = (int)(100 * mult());
                    score += pts;
                    if (call.t > .8f)
                        say("Threaded it", "+" + commas(pts), 1);
                }
            }
    }
    void missPole() {
        nextPole++;
        missed++;
        penalty += 3;
        streak = 0;
        say("Missed gate", "+3 seconds", 2);
        pulse.hit = true;
    }
    bool contest() const { return play == PLAY_RACE || play == PLAY_TRIAL; } // against others or the clock: gates and tricks give speed
    void gatesStep(V3 a) {
        const auto& poles = W->poles;
        while (play == PLAY_SLALOM && nextPole < (int)poles.size() && p.z >= poles[(size_t)nextPole].z) {
            const Gate& g = poles[(size_t)nextPole];
            const float t = p.z > a.z ? sat((g.z - a.z) / (p.z - a.z)) : 0, x = lrp(a.x, p.x, t);
            if (std::fabs(x - g.x) < POLE_HALF + .20f) {
                nextPole++;
                gatesHit++;
                gateGlow = 1;
                pulse.gate = true;
            } else
                missPole();
        }
        while (nextGate < NGATE && (play == PLAY_FREE || play == PLAY_SLALOM) && p.z >= W->gates[nextGate].z)
            nextGate++; // nobody is counting these
        while (nextGate < NGATE && p.z >= W->gates[nextGate].z) {
            const Gate& g = W->gates[nextGate];
            float t = p.z > a.z ? sat((g.z - a.z) / (p.z - a.z)) : 0, x = lrp(a.x, p.x, t);
            const bool fork = nextGate == FORK_GATE;
            const bool left = fork && std::fabs(x - W->alternate.x) < GATE_HALF + .25f;
            const bool hit = left || std::fabs(x - g.x) < GATE_HALF + .25f || grind >= 0 || (lastRail >= 0 && railGone < .9f); // a grind past a gate is through it
            if (fork && hit)
                forkSide = left ? -1 : 1;
            nextGate++;
            if (hit) {
                streak++;
                gatesHit++;
                sinceGate = 0;
                gateGlow = 1;
                int pts = (int)(150 * mult());
                score += pts;
                pulse.gate = true;
                if (contest())
                    boost = mn(2.6f, boost + .55f);
                else if (call.t > 1.2f || call.tone == 2) {
                    char m[32];
                    snprintf(m, sizeof m, "Gate  x%.1f", mult());
                    say(m, "+" + commas(pts), 1);
                }
            } else {
                if (streak >= 2)
                    say("Missed gate", "Streak lost", 2);
                streak = 0;
            }
        }
        if (phase == RIDE && p.z >= Z_FINISH) {
            phase = DONE;
            doneT = 0;
            invuln = 0;
            pulse.finish = true;
            if (grind >= 0)
                leaveRail(.4f, false);
            timeBonus = racing() && play == PLAY_SCORE ? (long)(mx(0, 92 * mx(1.f, Z_FINISH / 1450) - clock) * 90) / 10 * 10 : 0;
            cleanBonus = crashes + respawns == 0 ? 2000 : 0;
            score += timeBonus + cleanBonus;
        }
    }

    // ------------------------------------------------ what the picture reads
    void pose(float dt) {
        auto to = [&](float& a, float b, float k) { a += (b - a) * (1 - std::exp(-k * dt)); };
        bool idle = phase == READY;
        const bool rail = grind >= 0;
        float dl = idle ? -.10f : air ? steerS * .12f : steerS * lrp(.30f, .92f, sat(spd / 17));
        if (rail)
            dl = bal * .62f;
        dl = lrp(dl, -.48f, rail ? 0 : brakeS * (air ? 0 : 1) * sat(spd / 6));
        to(lean, dl, 11);
        to(ant, air ? steerS * .5f : steerS, 18);
        to(drift,
           rail ? 0.f : idle || (phase == DONE && spd < 3)
               ? -1.12f
               : brakeS * -1.10f * (air ? 0 : 1) + .16f * lean + (air ? 0 : wrapA(yaw - dir) * .5f),
           8);
        to(trickS, air && big && tumbleT <= 0 && ttg > .22f && airT > .10f ? 1 : 0, 8);
        popT += dt;
        float land = 0;
        if (groundT < 1.4f && !air)
            land = landA * (groundT / .20f) * std::exp(1 - groundT / .20f);
        { // tucked while there is turning left to do, opening early to spot the snow
            const float a = flip * flipDir, rem = 2 * PI * flipN - a;
            to(flipS,
               air && flipN && a > .35f && rem > 1.5f ? lrp(.55f, 1, sat((std::fabs(flipRate) - 4.5f) / 4.5f)) : 0, 9);
            to(whipS, air ? mx(-1, mn(1, flipRate / 7)) : 0, 14);
            // the legs are a damped spring under the rider's weight: they fold into rises and reach for hollows
            const float q = !air && !rail && !idle && groundT > .06f ? mx(-28, mn(28, (vy - vyLast) / dt)) : 0;
            vyLast = vy;
            flexV += (-196 * flexX - 17 * flexV - 1.2f * q) * dt;
            flexX = mx(-.13f, mn(.06f, flexX + flexV * dt));
            to(sinkS, air || rail ? 0.f : contact.sink, air || groundT < .12f ? 33.f : 20.f);
        }
        float h = .60f - .165f * ss(.12f, .72f, std::fabs(lean));
        h = lrp(h, .41f, load);
        if (!air)
            h += flexX;
        h -= .15f * tuckS;
        h -= .09f * brakeS;
        if (air)
            h = lrp(h, .62f, sat(airT * 5));
        if (rail)
            h = lrp(.50f, .38f, load) - .05f * std::fabs(bal);
        h += .08f * std::exp(-popT * popT / .02f) - .28f * land;
        if (idle)
            h = .72f + .008f * std::sin((float)time * 1.7f);
        prev = cur;
        if (tumbleT <= 0)
            prev.tumble = 0; // a finished fall must not blend back through half a somersault
        Body& b = cur;
        float gx, gz;
        W->grad(p.x, p.z, .5f, gx, gz);
        V3 n = norm(v3(-gx, 1, -gz));
        if (air) {
            float s = v.y / mx(3, std::hypot(v.x, v.z));
            n = norm(headOf(dir) * -(s * .55f + gz * .25f) + UP);
        }
        if (rail)
            n = norm(headOf(dir) * -(vy / mx(3, std::hypot(v.x, v.z))) + UP);
        V3 n0 = cur.n;
        if (len(n0) < .5f)
            n0 = n;
        b.n = norm(mixv(n0, n, 1 - std::exp(-dt * (air ? 6 : 18))));
        b.p = p;
        b.v = v3(v.x, air ? v.y : vy, v.z);
        b.yaw = air ? yaw : lrp(dir, yaw, .6f);
        if (!air)
            b.yaw = dir + wrapA(yaw - dir) * .6f;
        b.spin = spin;
        b.drift = drift;
        b.lean = lean;
        b.ant = ant;
        b.stance = mx(.30f, h);
        b.grab = grabS * grabS * (3 - 2 * grabS);
        b.trick = trickS;
        b.land = land;
        b.pop = std::exp(-popT * popT / .017f);
        b.tuck = tuckS;
        b.brake = brakeS;
        b.air = air ? sat(airT / .15f) : 0;
        b.load = load;
        b.height = height;
        b.speed = spd;
        b.tumble = tumbleT > 0 ? 1 - tumbleT / 1.35f : 0;
        b.cork = trickS * mx(-1, mn(1, spinRate / 6.8f)) * (1 - .6f * flipS);
        b.flip = flip;
        b.whip = whipS;
        b.ftuck = flipS;
        b.sink = sinkS;
        b.flex = flexX;
        b.hold = (float)hold;
        b.bone = bone;
        b.press = pressS;
    }
    void emit(float dt) { // powder thrown by this instant
        if (rival)
            return;
        emT += dt;
        float e = mn(1, std::fabs(lean) / .8f), sp = sat(spd / 14), rate = 0, str = 0, burst = 0, vf = .42f,
              nose = -.25f;
        V3 rt = rightOf(dir), hd = headOf(dir), side = rt * mx(-1, mn(1, -lean * 5)), up = cur.n;
        V3 src = p + up * .08f;
        float kUp = 1;
        if (phase == READY) {
            rate = .10f + .08f * std::sin((float)time * .9f);
            str = .55f;
            side = v3(.9f, 0, .3f);
            vf = 0;
            kUp = .35f;
        } else if (!air) {
            rate = (.24f + 2.1f * e * e) * sp;
            str = (.28f + 1.12f * e) * sp;
            vf = lrp(.42f, .30f, e);
            rate += 2.0f * brakeS * sp;
            str = mn(1.6f, str + .50f * brakeS * sp);
            if (brakeS > .1f)
                side = norm(side * (1 - brakeS) + hd * brakeS + rt * .1f);
            if (tumbleT > 0) {
                rate = 4.5f * sat(spd / 5);
                str = .9f;
                burst = .8f;
            }
            if (groundT < .16f && landA > .04f) {
                float q = 1 - groundT / .16f;
                rate += landA * 10.5f * (.35f + .65f * q);
                str = mx(str, .60f + 1.15f * landA);
                burst = 1;
                vf = .50f;
                nose = .05f;
            } else if (groundT < .5f)
                rate += landA * 1.8f * (1 - groundT / .5f);
        } else if (airT < .42f && est > .4f) {
            rate = 2.4f * (1 - airT / .42f) * sat(est) * sp;
            str = .60f;
            vf = .62f;
            nose = -.55f;
            kUp = .15f;
            src = src - UP * .02f;
        } // loose snow pouring off the tail
        if (grind >= 0)
            rate = .05f, str = .3f; // a dusting off the base, no more
        if (phase != READY) {
            // Airborne snow is carried off the takeoff surface, even over an ice patch.
            rate *= contact.throwRate;
            str *= mn(1.22f, .68f + .39f * contact.throwRate);
            kUp *= contact.lift;
            // A hard impact chips the crust even when there is little loose
            // powder. Keep that initial low, fast fan separate from the wake.
            if (!air && groundT < .16f && landA > .04f && tumbleT <= 0) {
                float hit = landA * (1 - groundT / .16f);
                rate = mx(rate, hit * (4.2f + 3.8f * snow.x));
                str = mx(str, .60f + 1.2f * hit);
                kUp = mx(kUp, .85f + .23f * hit);
            }
            if (!air) {
                // Include skid dissipation, even when a hard change of edge leaves
                // the rider leaning one way but sliding in a different direction.
                float slip = std::sin(wrapA(yaw - dir));
                float skid = std::fabs(slip) * sp;
                rate += 1.3f * skid * contact.throwRate * contact.grip;
                str = mn(2.2f, str + .4f * skid);
                side = mixv(side, rt * (slip < 0 ? 1.f : -1.f), sat(2.5f * skid) * (1 - brakeS));
                src = src - up * (sinkS * .48f);
            }
        }
        side = side - up * dot(side, up);
        em.push_back({f4(src, str), f4(v, burst), f4(side, nose), f4(up * kUp, vf)});
        cumT += rate * 40000.0 * dt;
        cum.push_back(cumT);
        if (em.size() > 900) {
            em.erase(em.begin(), em.begin() + 500);
            cum.erase(cum.begin(), cum.begin() + 500);
        }
    }
    void step(const Input& raw) {
        const float dt = DT;
        time += dt;
        Input in = raw;
        auto to = [&](float& a, float b, float k) { a += (b - a) * (1 - std::exp(-k * dt)); };
        if (phase == READY) {
            pose(dt);
            emit(dt);
            prevJump = true;
            prevFlip = raw.flip;
            return;
        }
        if (phase == RIDE)
            clock += dt;
        else {
            doneT += dt;
            in = Input();
            in.brake = doneT > .35f && spd > .2f;
            in.steer = mx(-1, mn(1, (W->xc(p.z) - p.x) * .10f - yaw));
            if (spd < 6)
                in.steer = 0;
        }
        if (tumbleT > 0) {
            tumbleT -= dt;
            in = Input();
            if (tumbleT <= 0 && phase == RIDE) {
                spd = mx(spd, 4);
                invuln = mx(invuln, 1);
            }
        }
        invuln = mx(0, invuln - dt);
        fade = mx(0, fade - dt * 1.6f);
        gateGlow = mx(0, gateGlow - dt * 1.4f);
        call.t += dt;
        to(steerS, in.steer,
           std::fabs(in.steer) > std::fabs(steerS) || in.steer * steerS < 0
               ? 13
               : 18); // bites at once, lets go cleanly: a tap turns as far as before, only sooner
        const bool both = deep && in.up > .5f && in.brake > .5f; // a press, not a tuck and not a stop
        if (!both || !pressDir) {
            to(tuckS, in.brake ? 0 : in.up, 6);
            to(brakeS, air ? 0 : in.brake, 7);
        } else {
            to(tuckS, 0, 9);
            to(brakeS, 0, 12);
        }
        // a flip starts from a new press only: in the air, or just before the lip with the jump loaded. A key held from earlier does nothing
        auto sgn = [](float f) { return f > .5f ? 1 : f < -.5f ? -1 : 0; };
        const int tap = sgn(in.flip);
        flipAskT += dt;
        if (tap && tap != sgn(prevFlip) && !(air && startFlip(tap)) && !flipN && (air || in.jump || prevJump)) {
            flipAsk = tap;
            flipAskT = 0;
        }
        prevFlip = raw.flip;
        V3 a = p;
        railWait = mx(0, railWait - dt);
        railGone = grind >= 0 ? 0 : railGone + dt;
        clipT = mx(0, clipT - dt);
        if (grind >= 0)
            grindStep(in, dt);
        else if (air)
            airStep(in, dt);
        else if (!tryRail()) {
            groundStep(in, dt);
            grabS = mx(0, grabS - dt / .12f);
        }
        if (grind < 0) {
            obstacles();
            railSide();
        } else
            grabS = mx(0, grabS - dt / .12f);
        if (phase == RIDE)
            maxSpeed = mx(maxSpeed, spd);
        netCatch(a);
        gatesStep(a);
        float side = std::fabs(p.x - W->xc(p.z)) - W->hw(p.z);
        offLine = side > 11;
        if (phase == RIDE) {
            if (side > (play == PLAY_FREE ? 60 : 34))
                respawn();
            stuckT = spd < 1.2f && !in.brake ? stuckT + dt : 0;
            if (stuckT > 2.5f)
                respawn();
        }
        prevJump = in.jump;
        pose(dt);
        emit(dt);
    }
};

// A sensible rider: reads the gates, keeps off the timber, pops the lips. Drives the self-test, the proofs and the benchmark.
// lane shifts his line across the run, metres.
static Input autopilot(const Sim& s, bool tricks, float lane = 0) {
    Input in;
    const World& W = *s.W;
    if (s.phase != RIDE)
        return in;
    float look = 9 + s.spd * .55f, z = s.p.z + look, tx = W.lineX(z), push = 0;
    if (lane != 0)
        tx += lane * sat((mx(4.f, W.hw(z)) - 2.5f) / 5);
    if (s.play == PLAY_SLALOM && s.nextPole < (int)W.poles.size()) { // at the middle of the next pair, and past it early to the one after
        size_t g = (size_t)s.nextPole;
        if (W.poles[g].z - s.p.z < 4.5f && g + 1 < W.poles.size())
            g++;
        look = mx(5.f, W.poles[g].z - s.p.z);
        tx = W.poles[g].x;
    }
    int b = (int)((s.p.z + 60) / 8);
    V3 h = headOf(s.dir), r = rightOf(s.dir);
    for (int k = std::max(0, b); k <= std::min((int)W.bins.size() - 1, b + 4); k++)
        for (int i : W.bins[k]) {
            const Obst& o = W.obst[i];
            float dx = o.x - s.p.x, dz = o.z - s.p.z, f = dx * h.x + dz * h.z, l = dx * r.x + dz * r.z, c = o.r + 1.5f;
            if (f > 0 && f < 24 && std::fabs(l) < c)
                push += (l > 0 ? -1 : 1) * (c - std::fabs(l)) * (1 - f / 26);
        }
    if (s.grind >= 0) { // hold it steady, and hop off near the end
        in.steer = mx(-1, mn(1, -(2.4f * s.bal + .9f * s.balV)));
        in.jump = tricks && s.grindT > .5f && std::fmod(s.grindT, 1.f) < .4f && W.rails[(size_t)s.grind].L - s.grindS < 9;
        return in;
    }
    if (const PipeK* q = W.pipeAt(s.p.x, s.p.z)) { // wall to wall
        const float dx = s.p.x - W.xc(s.p.z);
        if (s.air) {
            const float left = s.est - s.airT, goal = s.est > 1.3f ? 2 * PI : PI;
            if (tricks && s.big && std::fabs(s.spin) < goal - 1.2f && left > .35f)
                in.steer = dx < 0 ? 1.f : -1.f;
            in.jump = tricks && s.big && left > .45f && s.airT > .2f;
            return in;
        }
        if (std::fabs(dx) < q->flat + 1.2f) {
            const float to = std::sin(s.dir) >= 0 ? 1.f : -1.f, goal = to * (s.spd > 13 ? 1.02f : .74f);
            in.steer = mx(-1, mn(1, wrapA(goal - s.yaw) * 3));
        }
        in.up = 1;
        return in;
    }
    if (s.railWait <= 0 && !s.air && s.play != PLAY_SLALOM) { // something to grind, just ahead and within reach
        float best = 1e9f;
        for (auto& r : W.rails) {
            const float dz = r.a.z - s.p.z, dx = r.a.x - s.p.x;
            if (dz > 1.5f && dz < 34 && std::fabs(dx) < 1.f + dz * .16f && std::fabs(dx) + dz * .2f < best) {
                best = std::fabs(dx) + dz * .2f;
                look = mx(3.f, dz);
                tx = r.a.x;
            }
        }
    }
    float want = std::atan2(tx - s.p.x, look);
    in.steer = mx(-1, mn(1, wrapA(want - s.yaw) * 3.2f + push * 1.1f));
    in.up = std::fabs(in.steer) < .35f && s.spd < 24;
    if (!s.air) {
        float lip = 1e9f;
        for (auto& d : DROPS)
            if (d.z > s.p.z)
                lip = mn(lip, d.z - s.p.z);
        for (auto& k : KICKS)
            if (k.z > s.p.z && k.h >= 1 && std::fabs(s.p.x - W.xc(k.z) - k.dx) < k.hw + 1)
                lip = mn(lip, k.z - s.p.z);
        in.jump = lip < 13;
        if (s.play == PLAY_SLALOM) { // stays on the snow, and scrubs speed when the next pair is too far across
            in.jump = false;
            lip = 1e9f;
            in.brake = sat((std::fabs(wrapA(want - s.dir)) - .22f) * 3) * (s.spd > 11 ? .8f : 0);
        }
        if (lip < 7)
            in.steer *= .4f;
    } else {
        in.steer = 0;
        if (tricks && s.big) {
            float left = s.est - s.airT;
            in.jump = left > .45f && s.est > .9f;
            float goal = s.est > 1.95f ? 4 * PI : s.est > 1.15f ? 2 * PI : 0;
            if (std::fabs(s.spin) < goal - 1.35f && left > .35f)
                in.steer = s.nextGate & 1 ? 1.f : -1.f;
        }
    }
    return in;
}

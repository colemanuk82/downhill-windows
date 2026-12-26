// DOWNHILL - the ride: fixed-step, deterministic, no graphics. 120 Hz.
#pragma once
#include "Specials.h"
#include "World.h"
#include <map>

struct Input {
    float steer = 0;
    float up = 0, brake = 0; // trigger pressure, digital inputs use 0 or 1
    bool jump = false;
    float flip = 0;
    bool boost = false; // held: spend the meter
    bool stance = false; // pressed: turn the board round and ride the other foot first
    float lean = 0;     // weight: -1 on the tail .. +1 on the nose
    bool focus = false; // pressed: Focus on, and pressed again off
}; // flip: -1 back, +1 front; only a fresh press counts
// What a hit was, so that each mistake has its own sound. Nothing in the ride reads any of this.
enum { KNOCK_SLAM, KNOCK_TREE, KNOCK_ROCK, KNOCK_NET, KNOCK_CLIP, KNOCK_WASH, KNOCK_POLE, KNOCK_SNOWMAN };
struct Pulse {
    float landing = 0;
    bool hit = false, gate = false, finish = false;
    int knock = KNOCK_SLAM, trick = 0; // trick: its place in the chain, or -1 sketchy
    float brush = 0;                   // something threaded: which side, -1 or +1
    bool miss = false, back = false;   // a streak lost at a gate; put back on the line
    bool nitro = false, blow = false;  // the turbo lit with a kick; and let off
    bool lit = false;                  // the Aurora came up
    int special = 0;                   // a special trick was landed: its number + 1
    int focus = 0;                     // Focus came on (1) or went off (-1)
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
    float fore;              // where he carries his weight: forward (+) or back (-)
    float reach;             // an arm thrown out at somebody: left (-) or right (+)
    float mirror;            // 1 for a goofy rider: the other foot forward
    // Special tricks. Kept at the end: ghosts saved before these read back with them at nothing
    float spk, spa, spu;     // the pose: its number + 1 (0 none), how far into it, how far round its turn
    float glow;              // the Aurora about him
    float nitro;             // the turbo burning, 0..1: the jet off the tail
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
enum Play { PLAY_SCORE, PLAY_RACE, PLAY_TRIAL, PLAY_SLALOM, PLAY_PRACTICE, PLAY_FREE, PLAY_CHECKPOINT, PLAY_KNOCKOUT, PLAY_LESSONS, NPLAY }; // new ones go at the end: records are kept by number

// What the rider and the board on his feet do to the ride: factors on the numbers below. As it stands it changes nothing,
// bit for bit, and that is what the medals are measured on. Riders and boards are in Kit.h.
struct Kit {
    float drag = 1;  // of the air: less is faster
    float turn = 1;  // how fast the board comes round
    float grip = 1;  // how fast the line follows the board,
    float scrub = 1; // and what a turn costs in speed
    float pop = 1, spin = 1, flip = 1;
    float tough = 1; // against shoves and falls: up again sooner, and harder to knock over
    float flt = 0;   // float in loose snow: -1 ploughs, +1 rides on top
    float land = 0;  // radians more (or less) that a landing forgives
    float rail = 1;  // how hard a rail tries to throw him
    float shake = 1; // what bumps and ruts do to him
};
struct Sim {
    static constexpr float DT = 1.f / 120.f;
    World* W = nullptr;
    // the snow he is over: the hill, or while he is on top of a tunnel, its roof
    bool onTop = false, under = false;
    bool onDeck = false;    // or on a bridge
    V3 leftAt{};            // where he last left the snow
    int leaping = -1;       // the gorge he is over, in the air
    float leapt = 0;        // metres, on the tick he clears one
    float Hh(float x, float z) const {
        float d;
        if (onDeck)
            if (const int i = W->deckAt(x, z, .6f); i >= 0)
                return W->decks[(size_t)i].top(x, z);
        if (const int c = onTop ? W->caveAt(x, z, d) : -1; c >= 0)
            return W->caves[(size_t)c].top(z, d);
        return W->H(x, z);
    }
    void grd(float x, float z, float e, float& gx, float& gz) const {
        if (!onTop && !onDeck)
            return W->grad(x, z, e, gx, gz);
        gx = (Hh(x + e, z) - Hh(x - e, z)) / (2 * e);
        gz = (Hh(x, z + e) - Hh(x, z - e)) / (2 * e);
    }
    void bridges() { // on to a bridge at either end, and off it; its railings keep him there
        const int i = W->deckAt(p.x, p.z);
        if (i < 0) {
            if (onDeck && W->deckAt(p.x, p.z, .6f) < 0)
                onDeck = false;
        } else if (!onDeck)
            onDeck = p.y > W->decks[(size_t)i].top(p.x, p.z) - (W->decks[(size_t)i].mark < 0 ? 1.2f : .7f);
        if (!onDeck)
            return;
        const int k = W->deckAt(p.x, p.z, .6f);
        const World::Deck& q = W->decks[(size_t)k];
        if (q.mark >= 0) { // a landmark's, at its own angle
            float s, d_;
            q.local(p.x, p.z, s, d_);
            const float half = q.spot(s).half - .35f;
            if (s > q.wall0 && s < q.wall1 && std::fabs(d_) > half && p.y < q.top(p.x, p.z) + 1.2f) {
                const V3 r = rightOf(q.yaw) * ((d_ > 0 ? half : -half) - d_);
                p.x += r.x, p.z += r.z;
                if (wrapA(dir - q.yaw) * d_ > 0)
                    dir = q.yaw + wrapA(dir - q.yaw) * .5f, yaw = dir;
                if (!air)
                    p.y = q.top(p.x, p.z);
            }
            return;
        }
        const float d = p.x - q.x, most = q.half - .35f;
        if (std::fabs(d) > most && p.y < q.at(p.z) + 1.2f && p.z > q.z0 + 1.5f && p.z < q.z1 - 1.5f) {
            p.x = q.x + (d > 0 ? most : -most);
            if (dir * d > 0)
                dir *= .7f, yaw = dir;
            if (!air)
                p.y = q.at(p.z);
        }
    }
    // Over the gorge in one, or into it
    void gorge(bool was) {
        leapt = 0;
        if (air) {
            if (leaping < 0 && !onDeck)
                if (const int i = W->gorgeAt(p.x, p.z); i >= 0 && leftAt.z < CO.gorges[(size_t)i].z + 1)
                    leaping = i;
            return;
        }
        if (!was || leaping < 0)
            return;
        const auto& g = CO.gorges[(size_t)leaping];
        const float low = W->rim(leaping) - p.y;
        if (p.z > g.z + g.gap - 1.5f && low < 9 + .9f * (p.z - g.z - g.gap) && !onDeck && tumbleT <= 0 && phase == RIDE) {
            leapt = std::hypot(p.x - leftAt.x, p.z - leftAt.z);
            const int pts = (int)((1500 + 40 * (leapt - g.gap)) * mult());
            score += pts;
            if (g.feature >= 0 && !((features >> g.feature) & 1u))
                features |= 1u << g.feature, featureNow = g.feature;
            char b[24];
            snprintf(b, sizeof b, ", %.0f m", leapt);
            if (!rival)
                say("Cleared " + CO.features[(size_t)std::max(0, g.feature)].name + b, "+" + commas(pts), 1);
        } else if (p.z < g.z + g.gap && low > 7 && phase == RIDE)
            crash("Into the gorge"); // and on along the bed of it
        leaping = -1;
    }
    void roofs() { // in at the mouth of a tunnel, or over the top of it; and once inside, its walls and its ceiling
        float d;
        const int i = W->caveAt(p.x, p.z, d);
        if (i < 0) {
            onTop = under = false;
            return;
        }
        const World::Cave& c = W->caves[(size_t)i];
        if (!onTop && !under) {
            onTop = p.y > c.top(p.z, d) - 1.6f;
            under = !onTop;
        }
        if (onTop && c.hole(p.z, d)) { // a hole in the roof is a way in
            onTop = false, under = true;
            if (!air)
                takeoff(spd, mn(0.f, vy));
        }
        if (!under)
            return;
        const float most = c.half - .5f, a = c.yaw(p.z);
        if (std::fabs(d) > most) {
            const float sd = d > 0 ? 1.f : -1.f, by = std::fabs(d) - most;
            p.x -= sd * by * std::cos(a), p.z += sd * by * std::sin(a);
            if (const float turn = wrapA(a - dir); turn * sd < 0)
                dir += turn * .12f, yaw += wrapA(a - yaw) * .12f;
            if (!air)
                p.y = W->H(p.x, p.z);
            d = sd * most;
        }
        const float room = c.ceiling(p.z, d) - 1.75f;
        if (air && p.y > room && !c.hole(p.z, d)) {
            p.y = mx(room, W->H(p.x, p.z));
            v.y = mn(v.y, -.5f);
        }
    }
    int play = PLAY_SCORE;
    bool rival = false;      // ridden by the machine: throws no powder of its own and reads no one's callouts
    bool lined = false;      // on the line, waiting for the start
    float urge = 0;          // rivals only, m/s^2: how hard this one pushes
    float draft = 0;         // 0..1, set from outside: in another rider's slipstream
    int joined = 0; // stages ridden before this one, in one descent
    float spentZ = 0, respawnWait = 0, landedAgo = 9; // the respawn button: see respawn()
    static constexpr float RESPAWN_COST = 4;          // seconds: more than a good line regained can give back
    // without deep, seconds of extra push left, earned in a race. With deep, a meter from 0 to 1 that the rider spends by holding boost
    float boost = 0;
    bool boosting = false;   // being pushed this tick, by the meter or a landing, for the picture and the sound
    // The turbo (only with deep). A press with NITRO_MIN or more in the meter kicks him on at once, then thrust carries him
    // well past anything the hill gives. Every burn spends NITRO_MIN at least, so tapping buys nothing for free
    static constexpr float NITRO_MIN = .2f,   // of the meter: the least a kick costs
        NITRO_TIME = 2.75f,                   // seconds a full one lasts, twice that in the Aurora
        NITRO_KICK = 3.2f, NITRO_TOP = 43.f,   // m/s at once on top of the thrust, and where the thrust leaves off
        NITRO_PUSH = 10.5f, NITRO_POP = 1.3f, // m/s^2 at most; m/s more off a pop
        NITRO_FRESH = 1.5f;                   // seconds off it before a kick is whole again
    bool burning = false, burnLatch = false;  // alight; and this press of the button has had its burn
    float burnSpent = 0, burnOwed = 0, burnT = 0, burnGap = 9, kickLeft = 0, nitroS = 0;
    float eager = .3f;       // rivals only: what they want in the meter before lighting it
    float shove = 0, shoveK = 0; // a clean landing's own push: seconds of it left, and how big (0..1, up to 15% over)
    float bumpT = 0;         // since the last knock from another rider
    Kit kit;                 // the player's rider and board; rivals and the measuring rides are on the neutral one
    float landHelp = 0;      // the player's assists, nothing by default: 0..1 wider landings,
    bool railHelp = false;   // and a calmer balance on rails
    int guide = 1;           // with deep, how hard the run draws the board back to its line: 0 barely, 1 a little, 2 as the original did
    float fined = 0;         // seconds already added to the clock for gates missed in a race or a time trial
    // Where the flags have been thinned (Course::thinGates) there are under half as many, so each counts for two: in the chain,
    // in points and in the seconds a miss costs
    static int gateWorth() { return CO.thinned() ? 2 : 1; }
    float penalty = 0;       // seconds added for missed slalom gates
    int missed = 0, nextPole = 0;
    // Checkpoint: the clock runs down, and each gate made buys what `give` holds for it. Null in every other mode
    const std::vector<float>* give = nullptr;
    static constexpr float CENTRE_TIME = .2f, TRICK_TIME = .3f; // a gate taken through the middle, a trick landed
    float left = 0, earned = 0, gain = 0, gainT = 9; // seconds in hand; all the small extras; the latest addition and its age
    bool out = false;        // ended before the line: out of time, or knocked out
    float aside = 0;         // and which side he pulls up on
    Phase phase = READY;
    double time = 0;
    float clock = 0, doneT = 0;
    V3 p{}, v{};
    float yaw = 0, dir = 0, spd = 0, vy = 0;
    // an open mountain (Open.h)
    int way = 0;            // the way down that a machine follows
    int dropAtTop = 0;      // which of the places the helicopter goes this ride starts from
    float offPiste = 0;     // metres ridden off the runs
    int paidOff = 0;        // and what has been paid for of them
    uint32_t features = 0, secrets = 0; // named features and hidden things reached this ride, a bit each
    int featureNow = -1, secretNow = -1; // reached on this tick
    float trapNow = 0;      // m/s: through a speed trap on this tick
    bool warned = false;    // of the edge
    int forkSide = 0; // -1 freestyle, +1 speed, 0 missed or not reached
    F4 snow{};        // loose, ice, groomed, depth. While airborne this is the snow left on the board.
    SnowContact contact{};
    void readSnow(F4 surface) {
        snow = surface;
        float impact = landA * std::exp(-groundT * groundT * 42.f);
        float skid = std::fabs(std::sin(drift + wrapA(yaw - dir)));
        contact = boardSnow(snow, spd, sat(std::fabs(lean) / .8f), skid, impact);
        if (kit.flt != 0) { // a board that floats sits higher in loose snow and runs on; one that does not digs in
            contact.sink *= 1 - .3f * kit.flt * sat(snow.x);
            contact.resistance -= .55f * kit.flt * sat(snow.x) * sat(spd / 10);
        }
        if (SNOWDAY == SNOW_POWDER)
            contact.throwRate *= .74f; // plenty of snow in the air, but not so much that the landing is hidden
        if (SNOWDAY == SNOW_SLUSH) { // wet snow holds an edge and lets nothing run
            contact.resistance += .34f + .30f * sat(spd / 20);
            contact.throwRate *= .72f;
        }
    }
    // Weight along the board (lean, above, is the edge he is on). Only with deep, and at zero it changes nothing at all.
    float fore = 0, leanHeld = 0, washT = 0;
    float manual = 0, manualV = 0;      // balance of a press held with the stick: over 1 and it goes
    bool leanPress = false, leanSpent = false; // this press is the stick's; and the stick must come back before it starts another
    float softness() const { return mx(sat(snow.x), SNOWDAY == SNOW_SLUSH ? .7f : 0.f); }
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
        const int pull = guide;
        const float loose = careless, keen = eager;
        const bool feet = goofy;
        const Kit gear = kit;
        const uint32_t habits = style;
        const int path = way, top = dropAtTop;
        *this = Sim();
        careless = loose;
        eager = keen;
        guide = pull;
        goofy = feet;
        kit = gear;
        style = habits;
        way = path, dropAtTop = top;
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
        p.y = Hh(p.x, p.z);
        yaw = dir = W->spineYaw(p.z + 4.5f);
        if (CO.stage > 1) { // from the camp
            p = v3(W->xc(CAMP_Z), Hh(W->xc(CAMP_Z), CAMP_Z), CAMP_Z);
            yaw = dir = W->drawTo(p.x, p.z);
        }
        if (CO.open && !CO.dropAts.empty()) {
            const DropAtK& q = CO.dropAts[(size_t)std::clamp(dropAtTop, 0, (int)CO.dropAts.size() - 1)];
            p = v3(q.x, Hh(q.x, q.z), q.z);
            yaw = dir = q.yaw * PI / 180;
        }
        while (nextGate < NGATE && W->gates[nextGate].z <= p.z)
            nextGate++;
        trailReset = true;
        readSnow(W->snowAt(p.x, p.z));
        sinkS = contact.sink;
        pose(DT);
        prev = cur;
        emT = time;
        if (meets)
            companyReset(*W); // Company.h: the other riders back to their plan for a new ride, so the same ride gives the same riders
    }
    void start() {
        if (phase != READY)
            return;
        phase = RIDE;
        spd = 3.0f;
        vy = 0;
        clock = 0;
        if (!rival && W->life) // the timing board and the confetti are wiped for the new run
            W->life->finishTime = -1, W->life->medal = 0;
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
            if (a.y < Hh(a.x, a.z))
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
    bool meets = false;      // the player's own ride: other people on the mountain are in his way. Not the machines that measure it, several at a time
    bool deep = false;       // the player's fuller set of tricks: named grabs, presses, chains. Off in the tests, whose scores are pinned
    int hold = MELON;
    float bone = 0, boneT = 0; // held over in the grab's direction
    bool boned = false;
    float pressS = 0, pressT = 0, pressPts = 0, pressTurn = 0; // on the nose + or tail -
    int pressDir = 0, presses = 0;
    float railPress = 0;       // seconds of this grind on the nose or tail
    int chain = 0, bestChain = 0;
    float chainT = 0;          // time left to add to it, on the snow
    bool linkOpen = false;     // a real trick is waiting: one press may link on to it
    bool bridged = false;      // and this chain has had its press: it gets no other
    bool pressHolds = false;   // this press is the one carrying the chain, so the chain's clock waits for it
    bool pressLinked = false;  // the chain stands on a press
    long pressScore = 0;       // what pressing has added to the score: the presses, and the links they made
    static constexpr float PRESS_MIN = .8f; // a press shorter than this is a wobble, not a trick
    static constexpr int PRESS_BASE = 500;
    float wobble = 0, strain = 0;           // knocked off balance: seconds left of it, and of fighting it with the stick hard over
    float shake = 0, rutWait = 0, hopWait = 0, lumpy = 0, fineV = 0; // on bumps and ruts (Rough.h): what they have done to his balance
    float careless = 0;                     // rivals only: the share of bump patches ridden straight into
    bool sw = false, swTake = false;        // riding switch (board back to front), and whether this air left the snow that way
    float swA = 0, swCarve = 0;             // the half turns the picture carries for it, and carving done towards coming back
    // The stance button: switch by choice, and there he stays. Harder to ride and worth half as much again
    bool stanceSet = false, prevStance = false;
    float stanceTurn = 0, stanceWait = 0, swFor = 0; // radians of the slide-turn still to show; seconds spent switch
    float catchT = 0;                                // switch: hard carving at speed, until the wrong edge catches
    static constexpr float CATCH_AT = 1.3f;
    int barge = 0;        // the way of the last shove: -1 left, 1 right
    float bargeT = 9;     // since it
    bool barging = false; // just pressed, for Field to find out who is there
    int beside = 0;       // somebody near enough to shove, and on which side
    float besideT = 9;    // since there was
    static constexpr float BARGE_WAIT = .9f;
    bool topples = false; // rides in a world where flags fall over: the player and his rivals, not the measuring rides
    int flags = 0;        // how many he has flattened
    bool goofy = false; // right foot forward as his own way: only how he looks
    uint32_t style = 0; // rivals only: tells one's habits from another's
    bool switched() const { return sw; }
    static constexpr float SWITCH_PAYS = 1.5f;
    // switch for long enough that it was ridden and not just flicked through
    bool switchEarns() const { return deep && sw && swFor > 1; }
    float glide(float tuck) const { return lrp(.0072f, .0050f, tuck) * (deep ? .90f : 1.f) * kit.drag; } // the drag of the air; the pinned run keeps its own
    void takeStance(const Input& in) {
        const bool tap = in.stance && !prevStance;
        prevStance = in.stance;
        float gx = 0, gz = 0;
        if (tap && pipe)
            grd(p.x, p.z, .45f, gx, gz);
        if (!tap || !deep || phase != RIDE || lined || air || grind >= 0 || tumbleT > 0 || pressDir || stanceWait > 0 || gx * gx > .04f)
            return;
        sw = !sw;
        stanceSet = sw;
        swCarve = 0;
        swA += PI; // the picture ends half a turn on, and gets there over the next third of a second
        stanceTurn -= PI;
        if (swA > 1.5f * PI) {
            swA -= 2 * PI;
            prev.spin -= 2 * PI;
            cur.spin -= 2 * PI;
        }
        stanceWait = .9f;
        spd *= .95f;
    }
    bool kind() const { return !deep || landHelp > 0; } // the old forgiveness: for the tests, and for anyone who asks for landing help

    // ---- the special meter and the special tricks (Specials.h). Only with deep: the pinned run has none of it
    float glowM = 0;        // 0..1, five steps
    float aurora = 0;       // seconds of it left, once full
    float plainT = 0;       // riding with nothing going on: after a few seconds the meter runs back
    uint32_t recent[4] = {}; // the last tricks that fed it
    int recentAt = 0;
    int sp = -1;            // the air special under way
    float spT = 0, spIn = -1, spHeld = 0; // since it began; since the way out began (-1 not yet); how long the pose was held
    int spDone = -1;        // finished in this air and waiting for the snow
    float spDoneHeld = 0;
    int railSp = -1;        // a special grind, 0 or 1
    float railSpT = 0;
    float butterT = -1;     // the special butter, seconds into it
    float plantT = -1, plantSide = 1; // the hand on the lip of a pipe
    bool plantDone = false, prevPlant = false;
    uint32_t specials = 0;  // bit per air special landed this run
    int specialsLanded = 0; // every special landed this run, rails and butter too
    int auroras = 0;        // times the meter filled this run
    int poseK = -1;         // picture only: the last pose shown, so that it can be eased out of
    static constexpr float SP_WHOLE = SP_OUT + SP_HOLD + SP_IN, BUTTER_NEEDS = .9f, RAILSP_NEEDS = .8f, PLANT_TIME = .8f;
    // the rider and board's pop and spin with the Aurora's on top. The two together stop just past the best a kit can be
    // on its own, so that a maxed rider with the Aurora up can still get round and land
    float popK() const { return mn(kit.pop * (lit() ? 1.18f : 1.f), mx(kit.pop, 1.45f)); }
    float spinRateMax() const { return mn((lit() ? 8.4f : 6.8f) * kit.spin, 6.8f * mx(kit.spin, 1.45f)); }
    float airPop() const { return mn((lit() ? 2.8f : 2.4f) * kit.pop, 2.4f * mx(kit.pop, 1.45f)); }
    bool lit() const { return deep && aurora > 0; }
    void stoke(float k) { // the machine has no meter: what is measured with it must stay as it was
        if (deep && !rival && aurora <= 0 && phase == RIDE)
            glowM = sat(glowM + k);
    }
    // Focus: for a few seconds the world goes slowly and the board is easier to keep. Whoever runs the steps feeds them
    // time * timeK(), so everything slows alike (rivals, the clock) and a step is still a step. Its own times are real
    // seconds, so they are counted in steps divided by the rate. Only the player has it
    static constexpr float FOCUS_RATE = .4f, FOCUS_MIN = 2, FOCUS_MAX = 5, FOCUS_COOL = 12, FOCUS_EASE = .25f;
    bool focusOn = false, prevFocus = false;
    float focusLeft = 0, focusFor = 0, focusCool = 0, focusS = 0; // focusS: how far in, 0..1, eased
    float timeK() const { return 1 + (FOCUS_RATE - 1) * focusS; }
    float focusShare() const { return focusOn && focusFor > 0 ? sat(focusLeft / focusFor) : 0.f; }
    void focusStep(const Input& in, float dt) {
        const bool press = in.focus && !prevFocus;
        prevFocus = in.focus;
        if (!deep || rival)
            return;
        const float real = dt / timeK();
        if (focusOn) {
            focusLeft -= real;
            if (focusLeft <= 0 || press || phase != RIDE || tumbleT > 0) { // cut short, it is ready again that much sooner
                focusCool = FOCUS_COOL * mx(.25f, 1 - mx(0, focusLeft) / focusFor);
                focusOn = false;
                pulse.focus = -1;
            }
        } else if (focusCool > 0)
            focusCool = mx(0, focusCool - real);
        else if (press && phase == RIDE && tumbleT <= 0) {
            focusOn = true;
            focusFor = focusLeft = FOCUS_MIN + (FOCUS_MAX - FOCUS_MIN) * sat(glowM); // the glow is read, never spent
            pulse.focus = 1;
        }
        focusS = mx(0, mn(1, focusS + (focusOn ? real : -real) / FOCUS_EASE));
    }
    // For what is done to the others (Field::felled, Items): points where the score is what counts, then glow, then turbo
    bool scores() const { return play == PLAY_SCORE || play == PLAY_FREE || play == PLAY_PRACTICE; }
    void earn(long pts, float shine, float fuel) {
        if (scores())
            score += pts;
        stoke(shine);
        if (deep && !rival && !scores())
            boost = mn(1.f, boost + fuel);
    }
    void feed(const std::string& key, int bare) { // a landed trick. Something different is worth far more than the same again
        uint32_t h = 2166136261u;
        for (char c : key)
            h = (h ^ (uint8_t)c) * 16777619u;
        int seen = 0;
        for (uint32_t r : recent)
            seen += r == h;
        recent[recentAt++ & 3] = h;
        stoke((.07f + mn(.08f, bare * .000025f)) * (seen == 0 ? 1.f : seen == 1 ? .3f : .08f) * (1 + .15f * (float)std::min(4, std::max(0, chain - 1))));
    }
    void dropSpecial() { // whatever was under way is off
        sp = spDone = railSp = -1;
        spT = spHeld = spDoneHeld = railSpT = 0;
        spIn = butterT = plantT = -1;
        plantDone = false;
    }
    bool startSpecial(int k) { // in the air, with room for most of it
        if (!deep || !air || !big || tumbleT > 0 || sp >= 0 || spDone >= 0 || plantT >= 0 || estimate(p, v) < SP_NEEDS)
            return false;
        sp = k;
        spT = spHeld = 0;
        spIn = -1;
        return true;
    }
    // hold the grab, tap a flip button: which one, and which way he points
    int specialAsked(const Input& in, int tap) const {
        const bool fwd = in.up > .5f || in.lean > .6f, back = in.brake > .5f || in.lean < -.6f;
        const int dir = fwd && !back ? 3 : back && !fwd ? 4 : in.steer < -.45f ? 1 : in.steer > .45f ? 2 : 0;
        return dir * 2 + (tap > 0 ? 1 : 0);
    }
    void specialStep(const Input& in, float dt) {
        if (sp < 0)
            return;
        spT += dt;
        if (spIn < 0) {
            if (spT >= SP_OUT + SP_HOLD && !in.jump)
                spIn = 0;
            else if (spT > SP_OUT)
                spHeld += dt;
        } else if ((spIn += dt) >= SP_IN) {
            spDone = sp;
            spDoneHeld = spHeld;
            sp = -1;
        }
    }
    void meterStep(float dt) {
        if (aurora > 0) {
            aurora = mx(0, aurora - dt);
            glowM = aurora / AURORA_SECONDS;
            boost = mn(1, boost + .08f * dt);
            return;
        }
        if (glowM >= .999f) {
            aurora = AURORA_SECONDS;
            glowM = 1;
            pulse.lit = true;
            auroras++;
            return;
        }
        const bool plain = phase == RIDE && !air && grind < 0 && !pressDir && chainT <= 0;
        plainT = plain ? plainT + dt : 0;
        if (plainT > 3)
            glowM = mx(0, glowM - .012f * dt);
    }
    void quench() { // the turbo out, and whatever it had still to cost
        if (!burning)
            return;
        boost = mx(0, boost - mx(0, burnOwed - burnSpent));
        burning = false;
        pulse.blow = burnT > .3f;
        burnGap = kickLeft = 0;
    }
    void nitroStep(const Input& in, float dt) {
        if (!deep)
            return;
        const bool can = phase == RIDE && tumbleT <= 0 && in.brake < .35f;
        if (!in.boost)
            burnLatch = false;
        if (!burning) {
            burnGap += dt;
            // lit on the snow only: a press in the air is kept for the landing
            if (in.boost && !burnLatch && can && !air && grind < 0 && boost > .01f) {
                burning = burnLatch = true;
                burnSpent = burnT = 0;
                burnOwed = boost >= NITRO_MIN ? NITRO_MIN : 0; // the dregs push, but do not kick
                kickLeft = burnOwed > 0 ? NITRO_KICK * sat(burnGap / NITRO_FRESH) : 0.f;
                pulse.nitro = kickLeft > 1;
            }
        }
        if (burning) {
            if (!can)
                quench();
            else if (!air && grind < 0) { // nothing to push on up there: the meter waits
                const float k = mn(boost, dt / (NITRO_TIME * (lit() ? 2.f : 1.f)));
                boost -= k;
                burnSpent += k;
                burnT += dt;
                if (boost <= 1e-4f)
                    boost = 0, quench();
                else if (!in.boost && burnSpent >= burnOwed)
                    quench();
            }
        }
    }
    // The board is now back to front under him: the half turn moves into swA, so nothing jumps in the picture.
    void turnRound() {
        const float step = spin >= 0 ? PI : -PI;
        spin -= step;
        swA += step;
        if (std::fabs(swA) > 1.5f * PI) {
            const float whole = swA > 0 ? 2 * PI : -2 * PI;
            swA -= whole;
            prev.spin -= whole;
            cur.spin -= whole;
        }
        sw = !sw;
        stanceSet = false;
        swCarve = 0;
    }
    int lookOf(const Input& in) const {
        const bool side = std::fabs(in.steer) > .45f, up = in.up > .5f || in.lean > .6f, down = in.brake > .5f || in.lean < -.6f;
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
        float w = mx((held ? 8.4f : 4.6f) * kit.flip, rem / mx(.06f, left - FLIP_SETTLE));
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
            const bool backwards = deep && ((int)std::fabs(quarter) & 3) == 2;
            slide = ((int)std::fabs(quarter) & 1) || brakeS > .4f;
            grindYaw = slide ? (spin < 0 ? -PI / 2 : PI / 2) : 0;
            prev.spin += wrapA(spin) - spin;
            cur.spin += wrapA(spin) - spin;
            spin = wrapA(spin);
            if (backwards)
                turnRound();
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
            railSp = -1;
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
        if (railSp >= 0 && railSpT >= RAILSP_NEEDS) {
            const int k = SP_TIGHTROPE + railSp;
            pay(specialName(k), 3000 + (int)grindPts, false);
            landedSpecial(k);
        } else if (grindT > .18f)
            pay(std::string(railPress > .5f && railPress > .4f * grindT ? (pressDir > 0 ? "Nose press " : "Tail press ") : "") + (railPress > .5f && railPress > .4f * grindT ? (slide ? "slide" : "grind") : railName(W->rails[(size_t)grind].type, slide)),
                120 + (int)grindPts, false);
    }
    void leaveRail(float up, bool pop) {
        const World::Rail& q = W->rails[(size_t)grind];
        const float slope = (q.b.y - q.a.y) / q.L, hs = spd / std::sqrt(1 + slope * slope), keep = wrapA(spin);
        bankGrind();
        railSp = -1;
        pressDir = 0;
        pressT = 0;
        dir = yaw = std::atan2(q.d.x, q.d.z);
        grind = -1;
        railWait = .35f;
        takeoff(hs, slope * hs + up);
        spin = slide ? grindYaw * .999f : keep; // if the board is still across: turn it on or back
        prev.spin = cur.spin = spin + swA + stanceTurn;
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
        const bool fwd = in.up > .5f || in.lean > .6f, aft = in.brake > .5f || in.lean < -.6f;
        const int lean2 = deep && grindT > .15f ? (fwd && !aft) - (aft && !fwd) : 0; // weight over one end: worth more, harder to hold
        if (lean2)
            pressDir = lean2;
        pressS += (lean2 - pressS) * (1 - std::exp(-9 * dt));
        if (lean2) {
            railPress += dt;
            grindPts += 260.f * dt;
        }
        if (railSp >= 0) { // worth a lot more, and a little harder to stay on
            railSpT += dt;
            grindPts += 900.f * dt;
        }
        const float t = (float)time, g = railGrip() * (1 + .32f * std::fabs(pressS)) * (railSp >= 0 ? 1.2f : 1.f);
        // an inverted pendulum with a gust under it
        const float still = 1 - .65f * focusS; // in Focus the balance wanders far less
        balV += (still * ((railHelp ? 3.6f : 5.4f) * g * kit.rail * bal + (railHelp ? 1.3f : 2.7f) * g * kit.rail * (gn(t * 1.7f, lastRail * 3.1f, 140u) + .5f * gn(t * 4.3f, lastRail * 7.7f, 141u))) + 9.5f * in.steer - (railHelp ? 2.6f : 1.5f) * balV) * dt;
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
        height = p.y - Hh(p.x, p.z);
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
            leaveRail((2.9f + 2.1f * mx(.35f, loadLast)) * (lit() ? 1.15f : 1.f), true);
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
            p.y = Hh(p.x, p.z);
            spd *= .74f;
            dir += sd * .10f;
            yaw = dir;
            clipT = .6f;
            pulse.hit = true;
            pulse.knock = KNOCK_CLIP;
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
            if (past(from) > 0 || past(p) <= 0 || p.y - Hh(p.x, p.z) >= 1.9f)
                continue;
            const float speed = air ? std::hypot(v.x, v.z) : spd, k = 1 / std::sqrt(1 + slope * slope);
            const float headOn = (std::sin(dir) - slope * std::cos(dir)) * net.side * k; // 1: square into it
            p.x = a.x + slope * (p.z - a.z) - net.side * .75f;
            dir = yaw = std::atan2(W->xc(p.z + 18) - p.x, 18.f);
            stampOn = false;
            pulse.hit = true;
            pulse.knock = KNOCK_NET;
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
            if (r > 1 && fx * fx + fz * fz <= 1.001f && p.y - Hh(p.x, p.z) < 1.2f) {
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
            p.y = Hh(p.x, p.z);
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
            if (pressT > PRESS_MIN)
                payPress(pressDir > 0 ? "Nose press" : "Tail press", PRESS_BASE + (int)pressPts);
            pressDir = 0;
        }
        air = true;
        airT = 0;
        dropSpecial();
        leftAt = p;
        v = v3(std::sin(dir) * hs, up, std::cos(dir) * hs);
        pipeAir = false;
        if (const PipeK* q = grind < 0 ? W->pipeAt(p.x, p.z) : nullptr) { // off the lip of a pipe: up, and back down the same wall
            if (q->way >= 0) { // a canyon bends: the same, measured square to it
                const float a = W->pipeYaw(q, p.z), c = std::cos(a), sn = std::sin(a), off = (p.x - W->pipeX(q, p.z)) * c, sd = off < 0 ? -1.f : 1.f;
                const float over = v.x * c - v.z * sn, on = v.x * sn + v.z * c;
                if (std::fabs(off) > q->flat + q->reach() * .55f && over * sd > -.2f) {
                    const float back = -sd * (.22f + .5f * mx(0, std::fabs(off) - (q->lip() - .75f)));
                    v.x = back * c + on * sn, v.z = on * c - back * sn;
                    if (v.y > 9)
                        v.y = 9 + (v.y - 9) * .30f;
                    pipeAir = true;
                }
            }
            const float dx = p.x - W->xc(p.z), sd = dx < 0 ? -1.f : 1.f;
            if (q->way < 0 && std::fabs(dx) > q->flat + q->reach() * .55f && v.x * sd > -.2f) {
                const float room = mx(0, std::fabs(dx) - (q->lip() - .75f));
                v.x = -sd * (.22f + .5f * room);
                if (v.y > 8)
                    v.y = 8 + (v.y - 8) * .30f; // high enough to spin, low enough to come back to the wall
                pipeAir = true;
            }
        }
        spin = 0;
        prev.spin -= cur.spin - swA - stanceTurn;
        cur.spin = swA + stanceTurn;
        swTake = sw;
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
        tumbleT = 1.35f / kit.tough;
        streak = 0;
        if (deep)
            boost = shove = shoveK = 0, boosting = burning = false, kickLeft = 0;
        chain = pressDir = 0;
        chainT = 0;
        linkOpen = false;
        wobble = strain = 0;
        glowM = aurora > 0 ? 0.f : mx(0, glowM - .4f);
        aurora = 0;
        dropSpecial();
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
        sw = swTake = stanceSet; // a chosen stance is got up in
        swA = stanceSet ? PI : 0;
        stanceTurn = 0;
        big = false;
        grabS = 0;
        load = 0;
        say(why, "Streak lost", 2);
    }
    // The button: back on the line a little way up, for time, the meter and the chain. False, and nothing happens, when it
    // will not be had: before the start and after the finish, in the air, straight after a landing, or just after the last one
    bool respawn() {
        if (!deep || phase != RIDE || lined || respawnWait > 0 || (air && tumbleT <= 0) || landedAgo < .3f)
            return false;
        if (play != PLAY_FREE && play != PLAY_PRACTICE)
            spentZ = mx(spentZ, p.z + 6); // ridden once already: nothing above here is paid for a second time
        const float z = mx(3.f, mn(p.z - (CO.open ? 3 : 10), Z_FINISH - 20));
        const float down = tumbleT, going = mn(8.f, mx(4.f, spd)); // no faster than he was, and a fall still has to be got up from
        if (CO.open)
            putDown(z, going);
        else
            dropIn(W->lineX(z), z, W->spineYaw(z), going);
        tumbleT = down;
        clock += RESPAWN_COST;
        fined += RESPAWN_COST;
        if (give)
            left = mx(0, left - RESPAWN_COST);
        boost = shove = shoveK = manual = manualV = 0;
        glowM = aurora = 0;
        boosting = burning = false;
        kickLeft = 0;
        chain = pressDir = 0;
        chainT = 0;
        linkOpen = false;
        wobble = strain = 0;
        respawnWait = 2;
        say("Back on line", "+4 seconds", 2);
        pulse.back = true;
        return true;
    }
    // of its own accord, off the course or stuck fast
    void recover() {
        const float z = mn(p.z + 4, Z_FINISH - 20);
        if (CO.open)
            putDown(z, 8);
        else
            dropIn(W->lineX(z), z, W->spineYaw(z), 8);
        say(CO.open ? "Turned back" : "Back on line", "", 0);
        pulse.back = true;
    }
    void putDown(float z, float speed) { // on an open mountain: where he is, on clear snow, facing the best way down
        const V3 q = W->safeSpot(p.x, z);
        dropIn(q.x, q.z, std::atan2(W->open.ahead(q.x, q.z, 24) - q.x, 24.f), speed);
    }
    // Out of the foot of one stage and into the head of the next, inside the cloud: the same ride, on other ground
    void cross(World* w, float z) {
        W = w;
        const V3 to = v3(p.x, w->H(p.x, z) + (air ? mx(0, height) : 0.f), z), by = to - p;
        p = to;
        prev.p = prev.p + by;
        cur.p = cur.p + by;
        lastStamp = p;
        passed.assign(w->obst.size(), 0);
        stamps.clear();
        em.clear();
        cum.clear();
        emT = time;
        trailReset = true;
        stampOn = offLine = warned = false;
        pipe = nullptr;
        grind = lastRail = dropAt = bestAt = featureNow = secretNow = -1;
        features = secrets = 0;
        onTop = under = onDeck = false;
        leaping = -1;
        spentZ = 0;
        joined++;
        way = w->open.ways.empty() ? 0 : w->open.nearest(p.x, z);
        nextGate = 0;
        while (nextGate < NGATE && w->gates[nextGate].z <= z)
            nextGate++;
        readSnow(w->snowAt(p.x, p.z));
    }
    void buy(float t) { // time on the checkpoint clock; additions close together are shown as one
        if (!give || phase != RIDE)
            return;
        left += t;
        gain = gainT < .6f ? gain + t : t;
        gainT = 0;
    }
    void retire() { // the run is over where he is: he pulls up at the side
        if (phase != RIDE)
            return;
        phase = DONE;
        out = true;
        doneT = 0;
        invuln = 0;
        aside = p.x > W->xc(p.z) ? 1.f : -1.f;
        if (grind >= 0)
            leaveRail(.4f, false);
    }
    void standAt(float x, float z) { // moved along the line, before the start
        p = v3(x, Hh(x, z), z);
        pose(DT);
        prev = cur;
    }
    void dropIn(float x, float z, float heading, float speed) { // put down on the snow, already moving
        onTop = under = onDeck = false;
        leaping = -1;
        burning = false;
        kickLeft = nitroS = 0;
        p = v3(x, 0, z);
        p.y = Hh(p.x, p.z);
        dir = yaw = heading;
        spd = speed;
        grind = -1;
        // A rescue starts on the local tangent. Reusing vertical velocity or a stale
        // edge from the previous line causes an immediate hop or a sideways plume.
        float gx, gz;
        grd(p.x, p.z, .45f, gx, gz);
        V3 forward = headOf(dir);
        v = norm(forward + UP * (gx * forward.x + gz * forward.z)) * spd;
        vyLast = vy = v.y;
        air = big = popped = false;
        airT = height = load = grabS = grabT = 0;
        dropSpecial();
        groundT = popT = ttg = 9;
        spin = spinRate = 0;
        sw = swTake = stanceSet;
        swA = stanceSet ? PI : 0;
        swCarve = stanceTurn = 0;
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
        while (nextGate < NGATE && W->gates[nextGate].z <= p.z) {
            nextGate++; // carried past these: missed, never scored
            fine();
        }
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
        const int bare = pts; // how much trick it was, before anything multiplies it
        landedAgo = 0;
        std::string key = name;
        const bool other = deep && name.rfind("Switch ", 0) == 0;
        if (other) {
            key = name.substr(7);
            key[0] = (char)std::toupper(key[0]);
        }
        int worn = racing() && !deep ? std::max(1, sinceGate++) : 1 + std::min(3, done[key]++);
        float linked = 1;
        if (deep) { // one trick into the next: every link is worth more, as long as the chain holds
            linkOpen = !sketchy;
            chain = chainT > 0 && !sketchy ? chain + 1 : 1;
            chainT = sketchy ? 0 : 2.6f;
            if (chain == 1)
                bridged = pressLinked = false;
            bestChain = std::max(bestChain, chain);
            linked = 1 + .25f * (float)std::min(8, chain - 1);
        }
        pts = std::max(1, (int)std::lround(pts * mult() * linked / (10 * worn))) * 10;
        score += pts;
        trickScore += pts;
        tricks++;
        if (pressLinked && chain > 1)
            pressScore += std::lround(pts * (1 - 1 / linked));
        if (!racing() && !sketchy)
            streak++; // a clean trick keeps the chain going
        if (play == PLAY_CHECKPOINT && !sketchy && !(name.size() > 3 && name.compare(name.size() - 4, 4, " air") == 0)) {
            earned += TRICK_TIME;
            buy(TRICK_TIME);
        }
        if (pts > bestTrick) {
            bestTrick = pts;
            bestName = name;
            bestAt = dropAt;
        }
        if (deep) { // speed comes from landing things: a shove at once, sized by the trick, and some in the meter for later
            if (!sketchy && !(name.size() > 3 && name.compare(name.size() - 4, 4, " air") == 0)) { // just being up there is not a trick
                charge(mn(.45f, .18f + pts * .000015f) * (other ? 1.25f : 1.f));
                const float k = sat(.3f + bare / 3500.f) * (other ? 1.25f : 1.f) / (1 + .2f * (worn - 1));
                shoveK = shove > 0 ? mx(k, shoveK) : k;
                shove = mx(shove, 1.5f + shoveK);
            }
        } else if (contest() && !sketchy)
            boost = mn(2.6f, boost + .5f + pts * .00035f);
        pulse.trick = sketchy ? -1 : std::max(1, chain);
        if (deep && !sketchy && !(name.size() > 3 && name.compare(name.size() - 4, 4, " air") == 0))
            feed(key, bare);
        say(name,
            std::string(sketchy    ? "Sketchy  +"
                        : worn > 1 ? "Repeat  +"
                                   : "+") +
                commas(pts) + (chain > 1 ? "   " + std::to_string(chain) + " linked" : ""),
            sketchy || worn > 1 ? 0 : 1);
    }
    void charge(float k) {
        if (deep)
            boost = mn(1, boost + k);
    }
    void landedSpecial(int k) {
        if (k < NSPECIAL)
            specials |= 1u << k;
        specialsLanded++;
        pulse.special = k + 1;
        boost = 1;
        shoveK = 1;
        shove = mx(shove, 2.5f);
    }
    // A press is for linking, not for points: no streak, no speed, and one press in a chain may carry it on to the next jump, adding
    // no link of its own. Each time round it is worth half as much, until it is worth nothing and nothing is said.
    void payPress(const std::string& name, int pts) {
        if (p.z < spentZ)
            return;
        const bool links = linkOpen && chainT > 0 && !bridged;
        if (links) {
            linkOpen = false;
            bridged = pressLinked = true;
            chainT = 3.2f; // a little longer to get to the next jump with it
        }
        int& n = done[name];
        if (n == 0)
            stoke(.04f);
        pts = n < 3 ? (int)std::lround(pts / (double)(10 << n)) * 10 : 0;
        n++;
        if (pts <= 0)
            return;
        if (switchEarns())
            pts = (int)(pts * SWITCH_PAYS);
        score += pts;
        pressScore += pts;
        trickScore += pts;
        tricks++;
        if (pts > bestTrick) {
            bestTrick = pts;
            bestName = name;
            bestAt = dropAt;
        }
        say(name, "+" + commas(pts) + (links ? "   linking" : ""), 1);
    }
    // the flight just ended, on snow or on a rail. False if it ended badly
    bool award(bool onRail) {
        if (onRail) {
            const int quarters = (int)std::lround(std::fabs(spin) / (PI / 2));
            landed = {spin, quarters / 2, (int)std::lround(std::fabs(flip) / (2 * PI)), flip > 0, 0, std::fabs(wrapA(flip))};
            longestAir = mx(longestAir, airT);
        }
        const auto [turned, halves, turns, front, err, ferr] = landed;
        if (!kind() && !onRail && grabS > .75f) { // the hand never came off the board. A rail comes up early, so there it is only sketchy
            crash("Still holding the board");
            return false;
        }
        const bool late = !kind() && grabS > .25f; // let go under 0.12 s before the snow
        if (sp >= 0 && spIn >= SP_IN * .6f) // all but put away
            spDone = sp, spDoneHeld = spHeld, sp = -1;
        if (sp >= 0) {
            crash("Landed mid-trick");
            return false;
        }
        if (plantT >= 0 && !plantDone) {
            crash("Still on your hand");
            return false;
        }
        const float unsure = deep && swTake ? .30f : 0.f; // less forgiving, if that is how he left the snow
        if (ferr > 1.05f - unsure + .45f * landHelp + .35f * focusS + kit.land) {
            crash("Under-rotated");
            return false;
        }
        if (err > 1.12f - unsure + .45f * landHelp + .35f * focusS + kit.land) {
            crash("Caught an edge");
            return false;
        }
        if (p.z < spentZ) { // this ground has been paid for
            if (late)
                spd *= .82f;
            return true;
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
        const int special = spDone;
        if (special >= 0 || plantDone) { // the signature of the thing comes first, and whatever was turned round it after
            const std::string turning = trickName(turned, halves, turns, front, -1, false);
            const char* own = special >= 0 ? SPECIALS[special].name : specialName(SP_LIPSTAND);
            name = turning.empty() ? std::string(own) : std::string(own) + " + " + turning;
            pts += special >= 0 ? SPECIALS[special].points + (int)(mn(1.f, spDoneHeld) * 600) : 900;
        }
        if (!pts || name.empty()) {
            if (late)
                spd *= .82f;
            return true;
        }
        if (deep && swTake) {
            name[0] = (char)std::tolower(name[0]);
            name = "Switch " + name;
            pts = (int)(pts * SWITCH_PAYS);
        }
        bool sketchy = late || err > .50f || ferr > .42f;
        if (sketchy) {
            pts /= 2;
            spd *= .82f;
        } else if ((halves || turns) && err < .16f && ferr < .14f)
            pts = pts * 23 / 20;
        pay(name, pts, sketchy);
        if (special >= 0 && !sketchy)
            landedSpecial(special);
        spDone = -1;
        plantDone = false;
        plantT = -1;
        return true;
    }
    void land() {
        float gx, gz;
        grd(p.x, p.z, .45f, gx, gz);
        if (const float steep = std::hypot(gx, gz); CO.open && !pipe && !onTop && !onDeck && steep > 1.6f && phase == RIDE) { // the face of a cliff is no landing: off it, and on down
            const float ox = -gx / steep, oz = -gz / steep, into = -(v.x * ox + v.z * oz);
            if (into > 0)
                v.x += ox * into, v.z += oz * into; // what drove him into it is gone
            if (into > 6 && tumbleT <= 0)
                crash("Into the rock");
            v.x = v.x * .7f + ox * 1.6f, v.z = v.z * .7f + oz * 1.6f;
            p.x += ox * .25f, p.z += oz * .25f;
            const float floor_ = W->H(p.x, p.z);
            if (p.y > floor_ + .02f || v.y < -1) {
                p.y = mx(p.y, floor_ + .03f);
                v.y = mn(v.y, -1.f) * .92f;
                return; // still in the air
            }
            p.y = floor_;
        }
        V3 n = norm(v3(-gx, 1, -gz));
        float vg = gx * v.x + gz * v.z, imp = mx(0, (vg - v.y) * n.y), str = sat((imp - 1.2f) / 9.5f),
              hs = std::hypot(v.x, v.z);
        V3 t = norm(v3(v.x, vg, v.z));
        float s = dot(v, t);
        // Where the weight ought to be for what is coming up to meet him: forward on a steep face, back on the flat
        float matched = 0;
        if (deep) {
            const float steep = -(gx * std::sin(dir) + gz * std::cos(dir)), want = mx(-1, mn(1, (steep - .35f) * 2.5f));
            if (phase == RIDE && tumbleT <= 0 && big && fore > .9f && want <= 0 && str > .45f) {
                air = false;
                spd = hs * .8f;
                crash("Over the nose");
            }
            matched = mx(0, mn(1, fore * want * 2.5f));
            str *= 1 - .4f * matched;
        }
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
        float ferr = std::fabs(wrapA(flip));
        if (matched > .5f)
            err *= .75f, ferr *= .75f; // and the board meets it square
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
            if (sw && !stanceSet && tumbleT <= 0 && popped && std::fabs(steerS) > .5f)
                turnRound(); // a hop with the stick over brings him back
            load = 0;
            return;
        }
        landed = {turned, halves, turns, front, err, ferr};
        const bool clean = award(false);
        spDone = -1;
        if (clean && deep && (halves & 1))
            turnRound(); // landed backwards: ride it away
    }
    // Nose and tail presses: both triggers on open snow. The board pivots on its end with left and right; hold it too long and it washes out.
    bool pressing(const Input& in, float dt) {
        const bool can = deep && phase == RIDE && tumbleT <= 0 && !pipe && spd > 4 && grind < 0;
        const bool both = can && in.up > .5f && in.brake > .5f;
        // or the stick held right back (a manual) or right forward (a nose press) with quiet hands, for long enough to mean it
        if (std::fabs(in.lean) < .5f)
            leanSpent = false;
        if (!pressDir)
            leanHeld = can && !leanSpent && std::fabs(in.lean) > .92f && std::fabs(in.steer) < .35f && !in.jump && groundT > .15f ? leanHeld + dt : 0;
        const bool want = pressDir && leanPress ? can && in.lean * pressDir > .35f && !in.jump : both || leanHeld > .4f;
        if (want && !pressDir) {
            if (groundT < .12f && landA > .5f)
                return false;
            leanPress = !both;
            pressDir = leanPress ? (in.lean > 0 ? 1 : -1) : tuckS >= brakeS ? 1 : -1; // whichever was held first is the end he leans on
            leanSpent |= leanPress;
            leanHeld = manual = manualV = 0;
            pressT = pressPts = pressTurn = 0;
            pressHolds = linkOpen && chainT > 0 && !bridged;
            butterT = -1;
        }
        if (!pressDir)
            return false;
        bool over = false;
        if (leanPress) { // fine balance: hard over tips him off in a second and a half, eased a little it sits
            manualV += ((1 - .65f * focusS) * (1.6f * manual * kit.rail + 2.2f * (in.lean * pressDir - .75f) + .8f * kit.rail * gn((float)time * 2.3f, 1.7f, 612u)) - 1.8f * manualV) * dt;
            manual = mx(-1, manual + manualV * dt);
            if (manual <= -1)
                manualV = mx(0, manualV);
            over = manual > 1;
        }
        if (want && !over && pressT < 2.8f) {
            pressT += dt;
            pressPts += (210 + 70 * std::fabs(in.steer)) * dt;
            float turn = in.steer * 4.6f * sat(pressT * 4) * dt;
            if (butterT >= 0) { // it goes round by itself, once and a half at least
                butterT += dt;
                turn = butterT < BUTTER_NEEDS * 1.05f ? 10.f * (in.steer < -.3f ? -1.f : 1.f) * dt : 0.f;
            }
            spin += turn;
            pressTurn += turn;
            pressS += (pressDir - pressS) * (1 - std::exp(-9 * dt));
            if (pressHolds)
                chainT = mx(chainT, .4f); // a press holds the last trick's chain open, once
            return true;
        }
        const bool late = want || over;
        const int halves = (int)std::lround(std::fabs(pressTurn) / PI);
        const float err = std::fabs(std::fabs(pressTurn) - halves * PI);
        if (pressT > PRESS_MIN) {
            static const int SP[] = {0, 180, 420, 760, 1100};
            const char* end = pressDir > 0 ? "Nose" : "Tail";
            presses++;
            if (late) {
                spd *= .72f;
                chainT = 0;
                say("Washed out", over ? "Too far over" : "Held too long", 2);
                pulse.hit = true;
                pulse.knock = KNOCK_WASH;
            } else if (butterT >= BUTTER_NEEDS) {
                pay(specialName(SP_WHIRLPOOL), 3000 + (int)pressPts, false);
                landedSpecial(SP_WHIRLPOOL);
            } else
                payPress(halves ? std::string(end) + " butter " + std::to_string(halves * 180) : std::string(end) + " press", PRESS_BASE + (int)pressPts + SP[std::min(4, halves)] / (halves && err > .75f ? 2 : 1));
        }
        const float w = wrapA(spin);
        prev.spin += w - spin;
        cur.spin += w - spin;
        spin = w;
        if (pressT > .2f && (halves & 1) && err < .75f)
            turnRound(); // a half butter is the quick way in to switch, and out of it
        pressDir = 0;
        butterT = -1;
        manual = manualV = 0;
        return false;
    }
    void groundStep(const Input& raw, float dt) {
        Input in = raw;
        if (pressing(raw, dt)) {
            in.up = in.brake = 0;
            in.steer *= .22f; // the stick turns the board under him, not his line
        } else if (grind < 0)
            pressS *= std::exp(-10 * dt);
        if (chainT > 0 && !(pressDir && pressHolds))
            chainT = mx(0, chainT - dt);
        float gx, gz;
        grd(p.x, p.z, .45f, gx, gz);
        float sd = std::sin(dir), cd = std::cos(dir), sl = gx * sd + gz * cd, c = 1 / std::sqrt(1 + sl * sl),
              side = CO.open ? 0.f : (std::fabs(p.x - W->xc(p.z)) - W->hw(p.z)) * W->square(p.z);
        readSnow(W->snowAt(p.x, p.z));
        float acc = -GRAV * sl * c - .40f - contact.resistance - glide(tuckS) * spd * spd -
                    .7f * lean * lean * kit.scrub * (burning ? .5f : 1.f) - brakeS * contact.braking * (6.6f + .05f * spd) -
                    .011f * spd * spd * sat((side - 3) / 10);
        if (phase == RIDE && spd < 7 && !in.brake) {
            // Push harder to get moving after a fall in deep snow.
            float push = tumbleT > 0 ? 0.f : ss(.04f, .14f, contact.sink) * snow.x;
            acc += (lrp(3.0f, 4.2f, in.up) + push) * (1 - spd / 7);
        }
        if (rival && phase == RIDE && tumbleT <= 0)
            acc += urge;
        if (deep && phase == RIDE && tumbleT <= 0)
            acc += .0009f * draft * spd * spd - (sw ? .0004f * spd * spd : 0.f); // switch never runs quite as fast
        boosting = burning;
        if (!deep) {
            if (boost > 0 && phase == RIDE && tumbleT <= 0) {
                acc += 2.6f * sat(boost * 2) * (1 - .5f * ss(24, 34, spd));
                boost = mx(0, boost - dt);
            }
        } else if (phase == RIDE && tumbleT <= 0 && !in.brake) {
            // A push that fades out so far over what this slope would give him tucked: faster, but not another kind of fast
            const float drag = glide(tuckS), top2 = mx(18.f * 18.f, (-GRAV * sl * c - .40f - contact.resistance) / drag);
            auto push = [&](float over, float most, float eager) {
                const float limit = (1 + over) * std::sqrt(top2);
                return spd < limit ? mn(most, ((1 + over) * (1 + over) - 1) * drag * top2 + eager * (limit - spd)) : 0.f;
            };
            float more = 0;
            if (shove > 0) {
                more = mx(more, push(.15f * shoveK, 4.5f, .7f) * sat(shove * 3));
                shove = mx(0, shove - dt);
                boosting = true;
            }
            acc += more;
        }
        // weight forward runs faster on firm snow and ploughs in soft; weight back floats the soft and drags a little on firm
        const float fwd = mx(0, fore), aft = mx(0, -fore), soft = softness();
        if (deep && phase == RIDE && tumbleT <= 0) {
            // most of the gain is had well short of hard over, and on a straight board: in a turn the nose only hooks
            acc += mn(.8f, fwd) * (1 - .8f * std::fabs(steerS)) * (1 - soft) * (.27f * sat(1 - spd / 30) + .00025f * spd * spd) - 1.8f * fwd * sat((soft - .15f) / .85f) * sat(spd / 12);
            acc += .55f * aft * mx(0, contact.resistance) - .35f * aft * (1 - soft) * sat(spd / 10);
            washT = aft > .85f && std::fabs(steerS) > .85f && spd > 14 && !pressDir ? washT + dt : mx(0, washT - 2 * dt);
            if (washT > .45f) {
                washT = 0;
                spd *= .75f;
                chain = 0;
                streak = std::max(0, streak - 4);
                pulse.hit = true;
                pulse.knock = KNOCK_WASH;
                say("Washed out", "Too far back", 2);
            }
        }
        if (pipe && phase == RIDE && tumbleT <= 0 && !in.brake)
            acc += 4.2f * mx(0, 1 - spd / 17); // pumping through the transitions
        // the wrong foot forward is slow to feel an edge: lean on it hard and long at speed and it catches. Easing off lets it go
        const float caught = catchT;
        catchT = deep && sw && phase == RIDE && tumbleT <= 0 ? mx(0, catchT + (steerS * steerS * sat((spd - 9) / 9) * (burning ? .4f : 1.f) - .035f) * dt) : 0;
        if (caught < .65f * CATCH_AT && catchT >= .65f * CATCH_AT && !rival)
            say("Edge catching", "Ease off", 2); // fair warning
        if (catchT > CATCH_AT && !rival) {
            catchT = 0;
            crash("Caught an edge");
            return;
        }
        float slip = wrapA(yaw - dir);
        acc -= std::fabs(std::sin(slip)) * spd * .50f;
        if (tumbleT > 0)
            acc -= 3.0f * mx(0, spd - (6.f - 1.5f * snow.x)); // a fall slides farther on a firm surface
        if (burning) { // the turbo: uphill, from a crawl or out of deep snow, it gets him on towards its own top
            const float top = mx(NITRO_TOP, mn(46.f, 1.25f * std::sqrt(mx(0.f, (-GRAV * sl * c) / glide(tuckS)))));
            if (spd < top) {
                acc = mx(acc, mn(NITRO_PUSH, 1.8f * (top - spd)));
                const float k = mn(mn(kickLeft, 24 * dt), top - spd); // the kick, over a quarter of a second
                if (k > 0)
                    spd += k, kickLeft -= k;
            }
        }
        if (phase == DONE)
            acc = -(out ? mx(settle(spd), 4.5f * sat(doneT / .4f)) : settle(spd));
        spd = mx(0, spd + acc * dt);
        float rate = lrp(2.5f, 1.30f, sat((spd - 5) / 21)) * lrp(1, .74f, tuckS) * lrp(1, 1.3f, brakeS);
        rate *= 1 + .12f * fwd - .18f * aft; // quick onto the nose, long and slow off the tail
        pipe = onTop ? nullptr : W->pipeAt(p.x, p.z);
        if (pipe)
            rate = mx(rate, 2.1f);
        if (steerS * yaw > 0)
            rate *= 1 - (pipe ? ss(1.25f, 1.50f, std::fabs(yaw))
                             : CO.zigzag || CO.open ? ss(1.45f, 1.75f, std::fabs(yaw)) : ss(.75f, 1.25f, std::fabs(yaw))); // legs run well across the hill
        if (tumbleT > 0)
            rate *= .15f;
        rate *= 1 - .35f * sat(wobble);
        if (sw) {
            rate *= .85f; // heavier, riding switch
            if (std::fabs(steerS) > .35f || spd < 5)
                swCarve += dt;
            if (swCarve > 1.6f && !stanceSet && !pressDir && std::fabs(spin) < .3f)
                turnRound(); // and after a while of carving he has come back round without trying
        }
        const float home = CO.open ? W->drawTo(p.x, p.z + 6) : W->spineYaw(p.z + 6);
        float away = wrapA(yaw - home);
        if (steerS * away < 0)
            rate *= 1 + .15f * sat(std::fabs(away) * 3); // coming back to the line is a touch quicker than leaving it
        rate *= kit.turn * (burning ? 1.22f : 1.f); // and a little more edge to steer it by
        yaw += steerS * rate * dt;
        static const float GUIDE[3] = {.10f, .35f, .75f};
        yaw += wrapA(home - yaw) * (1 - std::fabs(steerS)) * (pipe ? .25f : deep ? GUIDE[std::clamp(guide, 0, 2)] : .75f) * dt;
        if (pipe) { // the walls pull the board round and back down
            const V3 rt = rightOf(dir);
            const float cross = gx * rt.x + gz * rt.z, pull = -GRAV * cross / (1 + cross * cross + sl * sl) / mx(5.f, spd) * dt;
            yaw += pull;
            dir += pull;
        }
        const float response = lrp(lrp(9.5f, 6.8f, sat(spd / 26)), 3.0f, brakeS) * (deep && sw ? .85f : 1.f); // less edge to stand on
        dir += wrapA(yaw - dir) * (1 - std::exp(-response * (1 + .18f * fwd - .22f * aft) * contact.grip * kit.grip * (burning ? 1.3f : 1.f) * dt));
        if (roughRide(in, dt))
            return;
        float hs = spd * c, nx = p.x + std::sin(dir) * hs * dt, nz = p.z + std::cos(dir) * hs * dt, ny = Hh(nx, nz),
              vg = (ny - p.y) / dt;
        if (CO.open) // however steep the step up, no more of his speed can go into it than he has
            vg = mn(vg, .75f * spd);
        // an open mountain has walls to it, and nobody rides up one: he is stopped by it, and goes on along its foot
        if (CO.open && !pipe && !onTop && !onDeck && ny - p.y > 1.5f * hs * dt + .06f) {
            float wx, wz;
            W->grad(nx, nz, 1.f, wx, wz);
            const float steep = std::hypot(wx, wz);
            if (steep > 1.2f) {
                const float one = std::atan2(wz, -wx), two = wrapA(one + PI); // the two ways along it
                const float to1 = std::cos(wrapA(one - dir)), to2 = std::cos(wrapA(two - dir));
                const V3 a1 = headOf(one) * 3, a2 = headOf(two) * 3;
                const bool first = std::fabs(to1) > .35f ? to1 > to2 : W->H(p.x + a1.x, p.z + a1.z) < W->H(p.x + a2.x, p.z + a2.z); // square on: the way that goes down
                const float way = first ? one : two, glance = mx(0.f, first ? to1 : to2);
                if (spd * (1 - glance) > 5 && phase == RIDE && tumbleT <= 0)
                    crash("Into the rock");
                spd *= glance * .9f;
                dir = yaw = way;
                p.x -= wx / steep * .12f, p.z -= wz / steep * .12f; // and a hand's breadth clear of it
                p.y = W->H(p.x, p.z);
                v = headOf(dir) * spd;
                vy = 0;
                fineV = 0;
                groundT += dt;
                stampOn = false;
                return;
            }
        }
        // hard over the nose, a bump does not fold into the legs: it throws him over the front
        if (deep && phase == RIDE && tumbleT <= 0 && fore > .9f && spd > 15 && groundT > .5f && (vg - vy) / dt > lrp(26.f, 13.f, soft)) {
            crash("Over the nose");
            return;
        }
        bool rel = phase == RIDE && !in.jump && prevJump && load > 0;
        if (in.jump && tumbleT <= 0 && phase == RIDE)
            load = mn(1, load + dt / .36f);
        if (rel && spd > 1.5f) {
            float up = mx(vg, -2.f + .9f * vg) + (2.6f + 2.5f * load) * contact.release * (deep && sw ? .85f : 1.f) * popK() + (burning ? NITRO_POP : 0.f);
            load = 0;
            takeoff(hs, up);
            popped = true;
            p = p + v * dt;
            if (p.y < Hh(p.x, p.z))
                p.y = Hh(p.x, p.z) + .01f;
            return;
        }
        // Let the legs absorb a hard impact before testing for another natural lip.
        // The immediate change from free-flight to the slower ground tangent can
        // otherwise launch the board again one tick after an ordinary landing.
        // A deliberately loaded pop or a sharp drop still releases the board.
        bool supported = groundT < .20f * ss(.15f, .75f, landA) && load == 0 && vy - vg < 3.f;
        supported |= lumpy > .3f && load == 0; // the legs take each bump; only a pop, or the odd kick at speed, leaves the snow
        if (lumpy > .5f && load == 0 && spd > 18 && hopWait <= 0 && fore > -.35f && phase == RIDE && tumbleT <= 0 && vg < vy - 2.5f) {
            hopWait = .9f;
            takeoff(hs, mx(-1.f, mn(vy, 1.1f)));
            popped = false;
            p = p + v * dt;
            return;
        }
        // what was laid on the snow is too small to launch anyone: the lip test is made on the ground without it
        const float fine = (W->fineH(nx, nz) - W->fineH(p.x, p.z)) / dt,
                    was = fineV;
        fineV = fine;
        if (phase == RIDE && !supported && vg - fine < vy - was - (GRAV + 7) * dt && spd > 5) {
            float up = vy;
            bool pop = load > 0;
            if (pop)
                up += (1.6f + 1.9f * load) * contact.release * popK() + (burning ? NITRO_POP : 0.f);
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
    // Bumps and ruts (Rough.h). Soaked up by crouching or sitting back they only cost speed; stood up on at pace they knock him
    // off balance, and a full tuck straight into them throws him. A rut holds a board that runs with it and trips one that
    // crosses it. True if it has put him down.
    bool roughRide(const Input& in, float dt) {
        lumpy = 0;
        rutWait = mx(0, rutWait - dt);
        hopWait = mx(0, hopWait - dt);
        shake = mx(0, shake - 1.2f * dt);
        if (!W->rough.on() || phase != RIDE || tumbleT > 0)
            return false;
        lumpy = W->rough.bumps(p.x - W->xc(p.z), p.z);
        if (lumpy > .2f && spd < 7 && !in.brake) // slow, he picks his way over them and does not stick in a trough
            spd += (7 - spd) * 1.2f * dt;
        const bool soak = in.jump || fore < -.35f;
        if (lumpy > 0) {
            spd = mx(0, spd - lumpy * (soak ? .7f : 2.6f) * sat(spd / 10) * dt);
            shake += lumpy * sat((spd - 8) / 12) * (soak ? .4f : 2.3f + 2.2f * tuckS) * dt * kit.shake * (burning ? .5f : 1.f);
            if (shake > 1) {
                if (tuckS > .7f && spd > 18 && std::fabs(steerS) < .25f) {
                    crash("Caught a bump");
                    return true;
                }
                shake = .4f;
                wobble = mx(wobble, .9f);
                spd *= .93f;
                pulse.hit = true;
            }
        }
        float off, head, k;
        if (!W->rough.rut(p.x, p.z, off, head, k) || k <= 0)
            return false;
        const float rel = wrapA(dir - head);
        if (std::fabs(off) < .75f && std::fabs(rel) < .30f) { // in it and along it: it steers a little
            const float pull = k * (1 - .75f * std::fabs(steerS)) * 2.4f * dt, to = wrapA(head - mx(-.12f, mn(.12f, off * .3f)) - dir);
            dir += to * pull;
            yaw += wrapA(head - yaw) * pull * .7f;
        } else if (std::fabs(off) < .5f && spd > 13 && std::fabs(rel) >= .30f && rutWait <= 0 && k > .5f) {
            rutWait = 1;
            wobble = mx(wobble, (.35f + .45f * sat((spd - 13) / 10)) * kit.shake);
            spd *= .97f;
            pulse.hit = true;
        }
        return false;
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
        float g = Hh(p.x, p.z), gx, gz;
        grd(p.x, p.z, .6f, gx, gz);
        height = p.y - g;
        float cl = gx * v.x + gz * v.z - v.y;
        ttg = cl > .1f ? mx(0, height) / cl : 9;
        if (in.jump && !prevJump && !popped && airT < .15f) {
            v.y += airPop() + (burning ? .6f : 0.f);
            popped = true;
            est = airT + estimate(p, v);
            big = est > .55f;
        }
        if (big && tumbleT <= 0) {
            float tgt = std::round((spin + spinRate * .20f) / PI) * PI;
            const bool soft = !kind() && focusS < .5f; // without help the board squares itself about half as hard
            bool settle = std::fabs(in.steer) < .3f || (ttg < .24f && std::fabs(tgt - spin) < (soft ? .55f : 1.0f));
            if (settle)
                spinRate += ((tgt - spin) * (soft ? 34 : 62) - spinRate * (soft ? 11.5f : 15)) * dt;
            else if (airT > .08f)
                spinRate += mx(-(lit() ? 34 : 26) * (1 + focusS) * dt, mn((lit() ? 34 : 26) * (1 + focusS) * dt, in.steer * spinRateMax() - spinRate));
            spin += spinRate * dt;
            specialStep(in, dt);
            bool g2 = in.jump && airT > .18f && (!kind() || ttg > .16f) && sp < 0; // without help, letting go is up to him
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
            if (grabS > .7f && sp < 0 && spDone < 0)
                grabT += dt;
            if (plantT >= 0 && (plantT += dt) >= PLANT_TIME)
                plantDone = true;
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
                            p.y = Hh(p.x, p.z);
                    }
                    continue;
                }
                if (d < R) {
                    V3 r = rightOf(dir);
                    float lat = dx * r.x + dz * r.z, sg = lat < 0 ? -1.f : 1.f;
                    p.x = o.x + r.x * sg * (R + .12f);
                    p.z = o.z + r.z * sg * (R + .12f);
                    if (!air)
                        p.y = Hh(p.x, p.z);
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
                        pulse.knock = o.kind ? KNOCK_ROCK : KNOCK_TREE;
                        streak = std::max(0, streak - 4);
                        if (phase == RIDE)
                            say(o.kind == 4 ? "Clipped the ice" : o.kind == 3 ? "Clipped the wreck" : o.kind == 2 ? "Clipped the wall" : o.kind ? "Clipped the rock" : "Brushed the trunk", "", 2);
                    } else {
                        dir = yaw = CO.open ? W->drawTo(p.x, p.z) : std::atan2(W->xc(p.z + 25) - p.x, 25.f);
                        pulse.knock = o.kind ? KNOCK_ROCK : KNOCK_TREE;
                        crash(o.kind == 4 ? "Hit the ice" : o.kind == 3 ? "Hit the wreck" : o.kind == 2 ? "Hit the house" : o.kind ? "Hit the rock" : "Hit the timber");
                        invuln = 2.2f;
                    }
                    return;
                }
                if (!passed[i] && p.z > o.z && dz < 1.5f && d < o.r + 1.35f && spd > 11 && phase == RIDE &&
                    tumbleT <= 0 && p.z >= spentZ) {
                    passed[i] = 1;
                    close++;
                    stoke(.05f);
                    pulse.brush = dx * std::cos(dir) - dz * std::sin(dir) < 0 ? 1.f : -1.f;
                    int pts = (int)(100 * mult() * (switchEarns() ? SWITCH_PAYS : 1.f));
                    score += pts;
                    if (call.t > .8f)
                        say("Threaded it", "+" + commas(pts), 1);
                }
            }
    }
    // Out on an open mountain: what is found, and how far from the runs he has been. Finds are only counted here; the caller, who
    // knows which are new, says so
    void roam(float dt) {
        featureNow = secretNow = -1;
        trapNow = 0;
        if (phase != RIDE)
            return;
        for (auto& q : CO.traps)
            if (p.z >= q.z && p.z - v.z * dt < q.z && std::fabs(p.x - q.dx) < 20)
                trapNow = spd;
        for (size_t i = 0; i < CO.features.size() && i < 32; i++) {
            const FeatureK& q = CO.features[i];
            const float dx = p.x - q.x, dz = p.z - q.z;
            if ((features >> i) & 1u || dx * dx + dz * dz > q.r * q.r)
                continue;
            features |= 1u << i;
            featureNow = (int)i;
            const int pts = (int)(500 * mult());
            score += pts;
            if (!rival)
                say(q.name, "+" + commas(pts), 1);
        }
        for (size_t i = 0; i < CO.secrets.size() && i < 32; i++) {
            const float dx = p.x - CO.secrets[i].dx, dz = p.z - CO.secrets[i].z;
            if ((secrets >> i) & 1u || rival || dx * dx + dz * dz > 6.f)
                continue;
            secrets |= 1u << i;
            secretNow = (int)i;
            const int pts = (int)(1000 * mult());
            score += pts;
            say("Something hidden", "+" + commas(pts), 1);
        }
        const float room = CO.side - std::fabs(p.x);
        if (room < 60 && !warned && !rival)
            say("Edge of the mountain", "Turn back", 2), warned = true;
        else if (room > 110)
            warned = false;
        float d, half;
        if (tumbleT > 0 || p.z < spentZ || (W->open.run(p.x, p.z, d, half) >= 0 && std::fabs(d) < half + 2))
            return;
        offPiste += spd * dt;
        if (const int n = (int)(offPiste / 250); n > paidOff && W->open.runs) {
            paidOff = n;
            const int pts = (int)(150 * mult());
            score += pts;
            if (call.t > 1.2f && !rival)
                say("Off piste, " + std::to_string(n * 250) + " m", "+" + commas(pts), 1);
        }
    }
    // a gate gone by in a race or against the clock costs time, so steering is worth something
    void fine() {
        if (!deep || !contest() || phase != RIDE || CO.open)
            return;
        const int cost = gateWorth();
        fined += cost;
        clock += cost;
        missed++;
        streak = 0;
        say("Missed gate", cost > 1 ? "+2 seconds" : "+1 second", 2);
    }
    void missPole() {
        nextPole++;
        missed++;
        penalty += 3;
        streak = 0;
        say("Missed gate", "+3 seconds", 2);
        pulse.hit = true;
        pulse.knock = KNOCK_POLE;
    }
    bool contest() const { return play == PLAY_RACE || play == PLAY_TRIAL || play == PLAY_KNOCKOUT; } // against others or the clock: gates and tricks give speed
    void gatesStep(V3 a) {
        const auto& poles = W->poles;
        if (topples && grind < 0 && tumbleT <= 0) {
            const int post = W->runOver(a, p, air ? height : 0.f, play == PLAY_SLALOM, time);
            if (post >= 0) { // it gives, but not for nothing
                flags += W->posts[(size_t)post].kind != 3; // a marker pole is not one of the flags that are counted
                spd *= .96f;
                pulse.hit = true;
                pulse.knock = KNOCK_POLE;
                if (call.t > .8f)
                    say(W->posts[(size_t)post].kind == 3 ? "Marker down" : "Flag down", "", 2);
            }
        }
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
        while (nextGate < NGATE && play != PLAY_FREE && play != PLAY_SLALOM) {
            const Gate& g = W->gates[nextGate];
            float x = 0;
            if (!CO.zigzag) {
                if (p.z < g.z)
                    break;
                const float t = p.z > a.z ? sat((g.z - a.z) / (p.z - a.z)) : 0;
                x = lrp(a.x, p.x, t);
            } else { // a gate stands square to the line: it is crossed along the line, and x is measured along the gate
                const float yw = W->gateYaw(g.z);
                const V3 ahead = headOf(yw), over = rightOf(yw);
                const float s0 = dot(a - g.v(), ahead), s1 = dot(p - g.v(), ahead);
                if (!(p.z > g.z + 25 || (s1 >= 0 && p.z > g.z - 30)))
                    break;
                const float t = s1 > s0 ? sat(-s0 / (s1 - s0)) : 1;
                x = g.x + dot(a + (p - a) * t - g.v(), over);
            }
            const bool fork = nextGate == FORK_GATE;
            const float wideHalf = W->gateHalf();
            const bool left = fork && std::fabs(x - W->alternate.x) < GATE_HALF + .25f;
            const bool railed = grind >= 0 || (lastRail >= 0 && railGone < .9f); // a grind past a gate is through it,
            const float near_ = deep && (air || groundT < 1) ? wideHalf + 1.5f : wideHalf + .25f; // out of a landing, through the flag will do
            const bool hit = left || std::fabs(x - g.x) < near_ || (railed && (!deep || std::fabs(x - g.x) < wideHalf + 2.5f)); // if the rail runs by it
            if (fork && hit)
                forkSide = left ? -1 : 1;
            nextGate++;
            if (hit) {
                streak += gateWorth();
                gatesHit++;
                sinceGate = 0;
                gateGlow = 1;
                int pts = (int)(150 * gateWorth() * mult() * (switchEarns() ? SWITCH_PAYS : 1.f));
                score += pts;
                pulse.gate = true;
                if (play == PLAY_CHECKPOINT) { // the seconds are the news here, not the points
                    const float extra = std::fabs(x - g.x) < .6f ? CENTRE_TIME * gateWorth() : 0;
                    earned += extra;
                    if (give && nextGate - 1 < (int)give->size())
                        buy((*give)[(size_t)(nextGate - 1)] + extra);
                } else if (contest()) {
                    if (!deep)
                        boost = mn(2.6f, boost + .55f);
                } else if (call.t > 1.2f || call.tone == 2) {
                    char m[32];
                    snprintf(m, sizeof m, "Gate  x%.1f", mult());
                    say(m, "+" + commas(pts), 1);
                }
            } else if (CO.open) { // another way down is not a mistake
            } else if (deep && contest()) {
                pulse.miss = true;
                if (play == PLAY_KNOCKOUT) // there is no clock to fine, so it is paid in speed
                    spd *= gateWorth() > 1 ? .5f : .70f; // twice as dear where they are half as many
                fine();
            } else {
                if (streak >= 2) {
                    say("Missed gate", "Streak lost", 2);
                    pulse.miss = true;
                }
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
            timeBonus = racing() && play == PLAY_SCORE ? (long)(mx(0, 92 * mx(1.f, W->along(Z_FINISH) * (float)(1 + joined) / 1450) - clock) * 90) / 10 * 10 : 0;
            cleanBonus = crashes + respawns == 0 ? 2000 : 0;
            score += timeBonus + cleanBonus;
            if (!rival && W->life)
                W->life->finishTime = clock + penalty;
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
        if (wobble > 0 && !air)
            dl += .5f * std::sin((float)time * 19) * sat(wobble); // arms out, board rocking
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
        grd(p.x, p.z, .5f, gx, gz);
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
        b.spin = spin + swA + stanceTurn;
        b.mirror = goofy ? 1.f : 0.f;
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
        { // the special he is in, if any: into it, round with it, out of it
            int k = -1;
            float a = 0, u = 0;
            if (sp >= 0)
                k = sp, a = ss(0, SP_OUT, spT) * (1 - (spIn < 0 ? 0.f : ss(0, SP_IN, spIn))), u = ss(.05f, SP_WHOLE - .05f, spT);
            else if (grind >= 0 && railSp >= 0)
                k = SP_TIGHTROPE + railSp, a = ss(0, SP_OUT, railSpT), u = ss(0, .7f, railSpT);
            else if (!air && pressDir && butterT >= 0)
                k = SP_WHIRLPOOL, a = ss(0, .2f, butterT) * (1 - ss(BUTTER_NEEDS, BUTTER_NEEDS + .25f, butterT)), u = ss(0, BUTTER_NEEDS, butterT);
            else if (air && plantT >= 0)
                k = SP_LIPSTAND, a = ss(0, .25f, plantT) * (1 - ss(PLANT_TIME - .25f, PLANT_TIME, plantT)), u = plantSide;
            if (tumbleT > 0)
                k = -1, a = 0;
            if (k >= 0 && a > 0) {
                poseK = k;
                if ((int)prev.spk != k + 1)
                    prev.spk = (float)(k + 1), prev.spa = 0, prev.spu = u;
            }
            b.spk = k >= 0 ? (float)(k + 1) : 0.f;
            b.spa = a;
            b.spu = u;
            if (k < 0 && prev.spa > .01f) // eased out, not snapped
                b.spk = prev.spk, b.spa = prev.spa * std::exp(-14 * dt), b.spu = prev.spu;
            to(b.glow, lit() ? sat(aurora / 1.5f) : 0.f, 6);
            b.nitro = nitroS;
        }
        b.hold = phase == DONE && crashes + respawns > 1 ? -1.f : (float)hold; // -1: a run to hang your head over
        b.bone = bone;
        b.press = pressS;
        b.fore = fore;
        b.reach = float(barge) * ss(0, .07f, bargeT) * (1 - ss(.20f, .46f, bargeT)) * (tumbleT > 0 || air ? 0.f : 1.f);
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
        if (lit() && !air && grind < 0 && phase == RIDE) // the Aurora leaves a wake to see it by, even on a straight board
            rate += 1.1f * sp, str = mx(str, .55f);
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
        gainT += dt;
        if (phase == RIDE) {
            clock += dt;
            if (give && (left -= dt) <= 0) {
                left = 0;
                retire();
                say("Out of time", "", 2);
            }
        }
        if (phase == DONE) {
            doneT += dt;
            in = Input();
            in.brake = doneT > .35f && spd > .2f;
            const float to_ = W->xc(p.z) + (out ? aside * mx(0, W->hw(p.z) - 1.2f) : 0.f);
            in.steer = mx(-1, mn(1, (to_ - p.x) * .10f - yaw));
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
        respawnWait = mx(0, respawnWait - dt);
        landedAgo += dt;
        stanceWait = mx(0, stanceWait - dt);
        swFor = sw ? swFor + dt : 0;
        const bool plantTap = in.stance && !prevPlant;
        prevPlant = in.stance;
        if (plantTap && deep && air && pipeAir && airT < .7f && plantT < 0 && sp < 0 && big && estimate(p, v) > PLANT_TIME) {
            plantT = 0; // one hand on the coping, the board over his head
            plantSide = p.x > W->xc(p.z) ? 1.f : -1.f;
        }
        stanceTurn = stanceTurn < 0 ? mn(0, stanceTurn + PI / .35f * dt) : mx(0, stanceTurn - PI / .35f * dt);
        takeStance(in);
        if (wobble > 0) { // ride it out: throwing the stick about while off balance puts him down
            wobble = mx(0, wobble - dt);
            strain = std::fabs(in.steer) > .85f ? strain + dt : mx(0, strain - dt);
            if (strain > .45f && !rival)
                crash("Lost your balance");
        }
        fade = mx(0, fade - dt * 1.6f);
        gateGlow = mx(0, gateGlow - dt * 1.4f);
        call.t += dt;
        to(steerS, in.steer,
           (std::fabs(in.steer) > std::fabs(steerS) || in.steer * steerS < 0 ? 13 : 18) * (1 + 1.2f * focusS)); // bites at once, lets go cleanly: a tap turns as far as before, only sooner
        const bool both = deep && in.up > .5f && in.brake > .5f; // a press, not a tuck and not a stop
        if (!both || !pressDir) {
            to(tuckS, in.brake ? 0 : in.up, 6);
            to(brakeS, air ? 0 : in.brake, 7);
        } else {
            to(tuckS, 0, 9);
            to(brakeS, 0, 12);
        }
        to(fore, deep ? mx(-1, mn(1, in.lean)) : 0.f, 9);
        // a flip starts from a new press only: in the air, or just before the lip with the jump loaded. A key held from earlier does nothing
        auto sgn = [](float f) { return f > .5f ? 1 : f < -.5f ? -1 : 0; };
        const int tap = sgn(in.flip);
        flipAskT += dt;
        bool taken = false; // the tap went to a special, and is nothing else
        if (tap && tap != sgn(prevFlip) && lit()) {
            if (air && (sp >= 0 || (in.jump && grabS > .3f))) {
                taken = true;
                if (sp < 0)
                    startSpecial(specialAsked(in, tap));
            } else if (grind >= 0) {
                taken = true;
                if (railSp < 0)
                    railSp = tap > 0 ? 1 : 0, railSpT = 0;
            } else if (!air && pressDir) {
                taken = true;
                if (butterT < 0)
                    butterT = 0;
            }
        }
        if (tap && tap != sgn(prevFlip) && !taken && !(air && startFlip(tap)) && !flipN && (air || in.jump || prevJump)) {
            flipAsk = tap;
            flipAskT = 0;
        }
        // on the snow the same buttons are elbows: left and right
        bargeT += dt;
        besideT += dt;
        barging = topples && !rival && phase == RIDE && tap && tap != sgn(prevFlip) && !taken && !air && !in.jump && !prevJump && grind < 0 && tumbleT <= 0 && bargeT > BARGE_WAIT;
        if (barging)
            barge = tap, bargeT = 0;
        prevFlip = raw.flip;
        focusStep(in, dt);
        nitroStep(in, dt);
        to(nitroS, burning ? 1.f : 0.f, burning ? 20.f : 5.f);
        V3 a = p;
        const bool airWas = air;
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
        if (meets && phase == RIDE) // Company.h: the other riders on an open face, only there
            companyKnock(*this, *W, dt);
        if (deep)
            meterStep(dt);
        if (phase == RIDE)
            maxSpeed = mx(maxSpeed, spd);
        netCatch(a);
        gatesStep(a);
        if (!W->caves.empty())
            roofs();
        if (!W->decks.empty())
            bridges();
        if (CO.open)
            roam(dt);
        if (!W->decks.empty())
            gorge(airWas);
        float side = CO.open ? std::fabs(p.x) - CO.side : (std::fabs(p.x - W->xc(p.z)) - W->hw(p.z)) * W->square(p.z);
        offLine = side > (CO.open ? -40 : 11);
        if (phase == RIDE) {
            if (side > (CO.open ? 0 : play == PLAY_FREE ? 60 : CO.zigzag ? 22 : 34)) // on a switchback the next leg down is not far
                recover();
            stuckT = spd < 1.2f && !in.brake ? stuckT + dt : 0;
            if (CO.open && p.z < -20)
                recover();
            if (stuckT > 2.5f)
                recover();
        }
        prevJump = in.jump;
        pose(dt);
        emit(dt);
    }
};

// A sensible rider: reads the gates, keeps off the timber, pops the lips. Drives the self-test, the proofs and the benchmark.
// lane shifts his line across the run, metres; flips lets him turn over where there is the air for it, which is what gold asks of a player.
static Input autopilot(const Sim& s, bool tricks, float lane = 0, bool flips = false) {
    Input in;
    const World& W = *s.W;
    if (s.phase != RIDE)
        return in;
    // the machine uses its turbo on the straight with room before the next lip, except when the run it is setting is a score to be matched
    const bool spends = s.deep && s.rival && (s.style || s.contest()) && !s.air && s.grind < 0 && (s.burning || s.boost >= mx(Sim::NITRO_MIN, s.eager));
    float look = 9 + s.spd * .55f;
    int turn = 0; // the next turn of the run ahead, with a gate on it or not (Course::turns)
    while (turn < (int)W.turns.size() && W.turns[(size_t)turn].z <= s.p.z)
        turn++;
    if (CO.bendy) // the same distance ahead along the run, which is less far down the hill: or it cuts every bend
        look /= std::hypot(1.f, (W.xc(s.p.z + 10) - W.xc(s.p.z)) / 10);
    float z = s.p.z + look, tx = W.lineX(z), push = 0;
    const bool wide = CO.open && !W.open.ways.empty();
    if (wide) { // his own way down, or if he has been knocked far off it, whatever leads down from here until he meets one
        const int w = std::clamp(s.way, 0, (int)W.open.ways.size() - 1);
        const float off = std::fabs(W.open.x(w, s.p.z) - s.p.x);
        tx = W.open.x(w, z);
        const int pit = W.gorgeAt(s.p.x, s.p.z);
        for (size_t i = 0; i < CO.gorges.size() && !s.air; i++) { // with the speed for it, straight at the edge; without, over the bridge
            const auto& g = CO.gorges[i];
            const float wx = W.open.x(w, g.z), dz = g.z - s.p.z;
            if (wx < g.x0 || wx > g.x1 || dz > 130 || z > g.z + g.gap + 60 || dz < -g.gap - 40)
                continue;
            float jx = wx; // the take-off
            for (auto& k : KICKS)
                if (std::fabs(k.z - g.z) < 12 && std::fabs(W.xc(k.z) + k.dx - wx) < 25)
                    jx = W.xc(k.z) + k.dx;
            const bool go = dz > 48 ? s.spd > W.leapSpeed[i] * 1.03f : std::fabs(s.p.x - jx) < std::fabs(s.p.x - g.bx) && (dz < 14 || s.spd > W.leapSpeed[i] * .98f);
            const float k = ss(g.z - 105, g.z - 45, z) * (1 - ss(g.z + g.gap + 8, g.z + g.gap + 60, z));
            tx = lrp(tx, go ? jx : g.bx, k);
        }
        if (pit >= 0 && !s.onDeck && !s.air && s.p.y < W.rim(pit) - 7) // down in it: along the bed, wherever that goes
        { // as the water goes
            float gx, gz;
            W.grad(s.p.x, s.p.z, 5, gx, gz);
            tx = s.p.x + look * std::tan(mx(-1.42f, mn(1.42f, std::atan2(-gx, mx(.01f, -gz)))));
        }
        else if (off > 14 && W.gorgeAt(s.p.x, s.p.z, 110) < 0)
            tx = lrp(W.open.ahead(s.p.x, s.p.z, look), tx, sat(.35f - off / 400));
    }
    if (lane != 0)
        tx += lane * sat((mx(4.f, wide ? W.open.half(std::clamp(s.way, 0, (int)W.open.ways.size() - 1), z) : W.hw(z)) - 2.5f) / 5);
    if (s.play == PLAY_SLALOM && s.nextPole < (int)W.poles.size()) { // at the middle of the next pair, and past it early to the one after
        size_t g = (size_t)s.nextPole;
        if (W.poles[g].z - s.p.z < 4.5f && g + 1 < W.poles.size())
            g++;
        look = std::clamp((W.poles[g].z - s.p.z) * .8f, 5.f, 22.f); // across early, though the pair is far down: left late it is a swerve
        tx = W.poles[g].x;
    }
    // with deep a gate missed costs time, so go at the next one itself once it is close, and do not cut the corner past it
    if (!wide && s.deep && (s.contest() || s.play == PLAY_CHECKPOINT) && s.nextGate < NGATE) { // and seconds are at stake at a checkpoint
        const float dz = W.gates[s.nextGate].z - s.p.z;
        const bool cp = s.play == PLAY_CHECKPOINT; // where a gate is worth seconds it is lined up from much further out
        if (dz > (cp ? 0.f : 3.f) && dz < (cp ? mx(look, 48.f) : look)) {
            look = mx(cp ? 7.f : 8.f, dz);
            tx = W.gates[s.nextGate].x + lane * .2f;
        }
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
    if (const PipeK* q = W.pipeAt(s.p.x, s.p.z); q && q->way < 0) { // wall to wall
        const float dx = s.p.x - W.xc(s.p.z);
        if (s.air) {
            const float left = s.est - s.airT, goal = s.est > 1.3f ? 2 * PI : PI;
            if (tricks && s.big && std::fabs(s.spin) < goal - 1.2f && left > .35f)
                in.steer = dx < 0 ? 1.f : -1.f;
            in.jump = tricks && s.big && left > .45f && s.airT > .2f && (!s.deep || s.estimate(s.p, s.v) > .3f);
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
            float dz = r.a.z - s.p.z, dx = r.a.x - s.p.x, deep_ = mx(3.f, dz); // how far on and across, and how far down
            if (CO.zigzag) { // ahead and across are the rail's own, not the hill's
                const float yw = W.spineYaw(r.a.z), ax = dx, az = dz;
                dz = ax * std::sin(yw) + az * std::cos(yw), dx = ax * std::cos(yw) - az * std::sin(yw);
                deep_ = mx(.5f, az);
            }
            if (dz > 1.5f && dz < 34 && std::fabs(dx) < 1.f + dz * .16f && std::fabs(dx) + dz * .2f < best) {
                best = std::fabs(dx) + dz * .2f;
                look = deep_;
                tx = r.a.x;
            }
        }
    }
    // the worn line is slick: the best riding (flips) aims at the next gate itself once it is close, not at the line beyond it
    if (!wide && flips && W.rough.on() && s.play != PLAY_SLALOM && turn < (int)W.turns.size()) {
        const float dz = W.turns[(size_t)turn].z - s.p.z;
        if (dz > 6 && dz < look) {
            look = dz;
            tx = W.turns[(size_t)turn].x;
        }
    }
    // round the next patch of bumps, once the gate before it is made; a careless rider sometimes does not bother
    if (s.play != PLAY_SLALOM && s.play != PLAY_CHECKPOINT && !s.air)
        if (const Rough::Patch* q = W.rough.ahead(s.p.z + 5, 45)) {
            const bool first = turn < (int)W.turns.size() && W.turns[(size_t)turn].z < q->z0 &&
                               std::fabs(W.turns[(size_t)turn].x - W.xc(W.turns[(size_t)turn].z) - q->clean) > 3.4f,
                       blunder = u01(hash2((int)q->seed, (int)s.style, 77u)) < s.careless;
            const float at = mx(s.p.z + mn(look, 14.f), q->z0 + 3), d = tx - W.xc(s.p.z + look);
            if (!first && !blunder && d > q->d0 - 2 && d < q->d1 + 2) {
                look = mx(5.f, at - s.p.z);
                tx = W.xc(at) + q->clean;
            }
        }
    float want = std::atan2(tx - s.p.x, look);
    in.steer = mx(-1, mn(1, wrapA(want - s.yaw) * 3.2f + push * 1.1f));
    in.up = std::fabs(in.steer) < .35f && (s.spd < 24 || (s.deep && (s.shove > 0 || s.boosting))); // stays low to make the most of a push
    if (s.lumpy > .3f && s.careless == 0) // caught on them after all: stands up out of the tuck
        in.up = 0;
    if (!s.air) {
        float lip = 1e9f;
        for (auto& d : DROPS)
            if (d.z > s.p.z && (!wide || std::fabs(s.p.x - W.xc(d.z)) < W.hw(d.z)))
                lip = mn(lip, d.z - s.p.z);
        for (auto& k : KICKS)
            if (k.h >= 1) {
                float past, side;
                W.fromLip(k, s.p.x, s.p.z, past, side);
                if (past < 0 && std::fabs(side) < k.hw + 1)
                    lip = mn(lip, -past);
            }
        in.jump = lip < 13;
        in.boost = spends && (s.burning ? std::fabs(in.steer) < .5f
                                        : lip > 30 && std::fabs(in.steer) < .2f && std::fabs(wrapA(want - s.dir)) < .15f && s.spd < 34 && !s.lumpy);
        if (s.play == PLAY_SLALOM) { // stays on the snow, and scrubs speed when the next pair is too far across
            in.jump = false;
            lip = 1e9f;
            in.brake = sat((std::fabs(wrapA(want - s.dir)) - .22f) * 3) * (s.spd > 11 ? .8f : 0);
        }
        else if (wide) { // a turn, timber or steep ground ahead: not all of it can be taken flat out
            if (s.spd > 9)
                in.brake = sat(mx((std::fabs(wrapA(want - s.dir)) - .26f) * 3.2f, mx(mn(1.f, std::fabs(push)) * (s.spd - 12) / 8, (s.spd - (s.burning ? 40 : 31)) / 5))) * .85f;
        } else if (s.deep && s.spd > 17 && lip > 9) // too fast for the turn ahead: scrub some off
            in.brake = mx(in.brake, sat((std::fabs(wrapA(want - s.dir)) - .26f) * 3.2f) * .85f);
        if (lip < 7)
            in.steer *= .4f;
        if (s.deep && s.rival && s.style && std::fabs(in.steer) < .25f) // the pace-setter the medals come from has no style // now and then one takes a lip switch, for show, and turns back after
            in.stance = !s.sw ? lip > 20 && lip < 45 && hashu((uint)((s.p.z + lip) / 8) * 31u + s.style) % 7 == 0
                              : s.stanceSet && lip > 60 && s.groundT > 1;
        if (s.deep && lip >= 13 && std::fabs(in.steer) < .15f) // back in the soft, a little forward on the firm
            in.lean = s.softness() > .6f ? -.5f : s.contest() ? .55f : s.spd < 22 ? .4f : 0.f; // hard over only when it is time that counts
    } else {
        in.steer = 0;
        if (s.deep) { // weight for what is below
            float gx, gz;
            s.grd(s.p.x, s.p.z, .6f, gx, gz);
            in.lean = mx(-.55f, mn(.55f, (-(gx * std::sin(s.dir) + gz * std::cos(s.dir)) - .35f) * 2.5f));
        }
        if (tricks && s.big) {
            float left = s.est - s.airT;
            in.jump = left > .45f && s.est > .9f && (!s.deep || s.estimate(s.p, s.v) > .3f); // let go by what is left to fall now, not by the guess made at the lip
            float goal = s.est > 1.95f ? 4 * PI : s.est > 1.15f ? 2 * PI : 0;
            if (flips && in.jump)
                in.up = in.brake = 1; // a method, boned
            if (flips && s.est > 1.1f) { // over once, and again where it fits, spinning less
                goal = s.est > 1.6f ? 2 * PI : 0;
                const bool again = s.est > 2.f && s.airT > .70f && s.airT < .74f;
                if ((s.airT > .04f && s.airT < .08f) || again)
                    in.flip = -1;
            }
            if (std::fabs(s.spin) < goal - 1.35f && left > .35f)
                in.steer = turn & 1 ? 1.f : -1.f;
        }
    }
    return in;
}

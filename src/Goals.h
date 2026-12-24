// DOWNHILL - goals for a mountain: five things to do on it, and the snowmen hidden off the line.
// Planned from the course alone, so the same mountain always asks the same things. Header only. Reads the ride, never changes it.
#pragma once
#include "Sim.h"
#include <cstdarg>
#include <cstdio>

struct Snowman {
    V3 p;
    float yaw;
    uint seed;
};
enum GoalKind { GOAL_SNOWMEN, GOAL_GAP, GOAL_GRIND, GOAL_TRICK, GOAL_SPEED, GOAL_CLEAN, GOAL_GATES, GOAL_AIR };
struct Goal {
    GoalKind kind;
    std::string text;
    float need; // in the unit the text names: m/s for speed (the text says km/h), metres, seconds, degrees, a count
    int at;     // drop index, 100 + kicker index for a kicker, or -1
};

static const int TRICK_DEG[4] = {540, 720, 900, 1080}; // what each level asks for
static const char* const TRICK_TXT[4] = {"540", "720", "900", "1080"}; // how a landed spin is named in Sim::done
static const char* const COUNT_WORD[6] = {"no", "one", "two", "three", "four", "five"};

static std::string fmtText(const char* f, ...) {
    char b[128];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
static int levelIndex() { return CO.level == "Easy" ? 0 : CO.level == "Hard" ? 2 : CO.level == "Expert" ? 3 : 1; }
// order down the list: easiest first
static int rankOf(GoalKind k) { return k == GOAL_SNOWMEN ? 0 : k == GOAL_SPEED ? 1 : k == GOAL_GAP || k == GOAL_GRIND ? 2 : k == GOAL_CLEAN || k == GOAL_AIR ? 3 : 4; }
static int countBits(uint m, size_t n) {
    int c = 0;
    for (size_t i = 0; i < n; i++)
        c += (int)((m >> i) & 1u);
    return c;
}

// A snowman spot: clear of pipes, timber, rocks, rails, kickers and drops, and not on a steep slope. Off the line is checked by the caller.
static bool snowSpotOK(const World& W, float x, float z) {
    if (W.pipeAt(x, z, 3.f))
        return false;
    float gx, gz;
    W.grad(x, z, .45f, gx, gz);
    if (gx * gx + gz * gz >= .49f) // slope of 0.7 or more
        return false;
    for (const Obst& o : W.obst)
        if (std::hypot(x - o.x, z - o.z) - o.r < 3.f)
            return false;
    for (const World::Rail& q : W.rails) { // distance to the riding edge, less half its width
        const float rx = x - q.a.x, rz = z - q.a.z, t = mn(q.L, mx(0.f, rx * q.d.x + rz * q.d.z));
        if (std::hypot(rx - q.d.x * t, rz - q.d.z * t) - q.w * .5f < 3.f)
            return false;
    }
    for (const Kick& k : KICKS)
        if (std::fabs(z - k.z) < k.L + 3 && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + 3)
            return false;
    for (const Drop& d : DROPS)
        if (std::fabs(z - d.z) < d.len + 3 && std::fabs(x - W.xc(d.z)) < W.hw(d.z) + 6)
            return false;
    return true;
}

struct Goals {
    std::vector<Snowman> men;  // five to a mountain
    std::vector<Goal> list;    // five to a mountain
    uint done = 0, found = 0;  // bit per goal, bit per snowman; saved by the caller as two ints
    int foundNow = -1;         // snowman reached on this tick, or -1
    void plan(const World& W); // deterministic from CO.id; same course, same goals. Clears done and found: restore them afterwards
    void tune(World& W);       // after plan(): rides the mountain itself, and sets every number to one a good rider can reach here
    void begin(const Sim& s);  // a run starts: forget what was measured in the last one
    int step(const Sim& s);    // once per tick (120 Hz) after Sim::step. Index of a goal completed on this tick, or -1
    float progress(int i, const Sim& s) const; // 0..1 for the HUD
    bool all() const;

private:
    bool achieved(size_t g, const Sim& s) const;
    void gapStep(const Sim& s);
    int gapGoal = -1, gapPhase = 0, tricks0 = 0, crash0 = 0; // gapPhase: 0 idle, 1 armed on the snow, 2 in the air, 3 landed and waiting
    float gapX = 0, gapZ = 0, gapW = 0, gapSX = 0, gapSZ = 0, gapDist = 0, gapWait = 0, gapBest = 0, trickDeg = 0;
};

inline void Goals::plan(const World& W) {
    men.clear();
    list.clear();
    done = found = 0;
    foundNow = -1;
    gapGoal = -1;
    uint seed = 0x5b3u;
    for (char c : CO.id)
        seed = hashu(seed * 31u + (uint)(unsigned char)c);
    const auto rnd = [seed](uint k) { return u01(hashu(seed + k * 0x9E3779B1u)); };
    const int lv = levelIndex();

    // snowmen: one in each fifth of the run, off the line and clear of everything. None in the pipe or big air parks
    if (CO.mode != MODE_PIPE && CO.mode != MODE_AIR) {
        const float z0 = 60, span = (Z_FINISH - 120 - z0) / 5;
        for (uint f = 0; f < 5; f++)
            for (uint t = 0; t < 60; t++) { // 60 tries, then this fifth has none
                const uint k = 1000u * f + 4u * t;
                const float z = z0 + span * (f + rnd(k));
                const float d = W.hw(z) + 2.5f + 11.5f * rnd(k + 1);
                const float x = W.xc(z) + (rnd(k + 2) < .5f ? -d : d);
                if (!snowSpotOK(W, x, z))
                    continue;
                men.push_back({v3(x, W.H(x, z), z), 6.2832f * rnd(k + 3), hashu(seed + k)});
                break;
            }
    }

    // the other goals: what this course can really offer, each kind at most once
    int gapAt = -1;
    float gapH = 0;
    for (size_t i = 0; i < DROPS.size(); i++)
        if (DROPS[i].d >= 2.f && DROPS[i].d > gapH) {
            gapH = DROPS[i].d;
            gapAt = (int)i;
        }
    const bool bigAir = CO.mode == MODE_PIPE || CO.mode == MODE_AIR;
    bool bigJump = bigAir;
    for (size_t i = 0; i < KICKS.size(); i++) {
        if (KICKS[i].h >= 1.5f && KICKS[i].h > gapH) {
            gapH = KICKS[i].h;
            gapAt = 100 + (int)i;
        }
        bigJump |= KICKS[i].h >= 1.5f;
    }
    for (const Drop& d : DROPS)
        bigJump |= d.d >= 2.5f;
    float longest = 0;
    for (const World::Rail& r : W.rails)
        longest = std::max(longest, r.L);
    std::vector<GoalKind> pool = {GOAL_SPEED, GOAL_CLEAN};
    if (gapAt >= 0)
        pool.push_back(GOAL_GAP);
    if (longest >= 10)
        pool.push_back(GOAL_GRIND);
    if (bigJump) {
        pool.push_back(GOAL_TRICK);
        pool.push_back(GOAL_AIR);
    }
    if (NGATE >= 8 && gapAt < 0) // the autopilot takes every gate, so only where no gap goal would be a free second point
        pool.push_back(GOAL_GATES);
    for (size_t i = pool.size(); i > 1; i--) // deterministic shuffle
        std::swap(pool[i - 1], pool[std::min(i - 1, (size_t)(rnd(500u + (uint)i) * (float)i))]);
    const size_t want = men.empty() ? 5 : 4;
    std::vector<GoalKind> pick(pool.begin(), pool.begin() + std::min(want, pool.size()));
    while (pick.size() < want) // too few kinds on this course: a second, faster speed goal
        pick.push_back(GOAL_SPEED);

    std::vector<std::pair<int, Goal>> out; // rank, goal; sorted by rank below
    if (!men.empty()) {
        const size_t n = men.size();
        const std::string text = n == 1 ? std::string("Find the snowman") : fmtText("Find the %s snowmen", COUNT_WORD[std::min<size_t>(n, 5)]);
        out.push_back({0, {GOAL_SNOWMEN, text, (float)n, -1}});
    }
    int speeds = 0;
    for (GoalKind k : pick) {
        Goal g{k, "", 0.f, -1};
        int rank = rankOf(k);
        switch (k) {
        case GOAL_SPEED: { // a longer run lets him go faster
            const float base[4] = {105, 130, 145, 160}; // autopilot tops out near 125 km/h: these sit above it
            const float kmh = 5.f * std::round((base[lv] * std::clamp(Z_FINISH / 1424.f, .85f, 1.15f) + 25.f * (float)speeds) / 5.f);
            g.text = fmtText("Reach %d km/h", (int)kmh);
            g.need = kmh / 3.6f;
            speeds++;
            break;
        }
        case GOAL_GAP: // metres, from the lip of the biggest jump to where he lands
            g.at = gapAt;
            g.need = std::round((6.f + 6.f * gapH) * (.75f + .1f * (float)lv));
            g.text = gapAt >= 100 ? fmtText("Clear %d m off the kicker", (int)g.need) : fmtText("Clear %d m off %s", (int)g.need, dropName(gapAt).c_str());
            break;
        case GOAL_GRIND: {
            const float secs[4] = {4, 5, 6, 7};
            g.need = secs[lv];
            g.text = fmtText("Grind for %d seconds in one go", (int)g.need);
            break;
        }
        case GOAL_TRICK: {
            const int tl = std::min(3, lv + (bigAir ? 1 : 0)); // the big air parks ask one step more
            g.need = (float)TRICK_DEG[tl];
            g.text = fmtText("Land a %d", TRICK_DEG[tl]);
            break;
        }
        case GOAL_AIR: {
            const float secs[4] = {2.5f, 3.f, 3.5f, 4.f};
            g.need = secs[std::min(3, lv + (bigAir ? 1 : 0))];
            g.text = fmtText("Stay up for %g seconds", g.need);
            break;
        }
        case GOAL_CLEAN:
            g.text = "Finish without a fall";
            break;
        case GOAL_GATES:
            g.need = (float)NGATE;
            g.text = "Make every gate";
            break;
        default:
            break;
        }
        out.push_back({rank, g});
    }
    std::stable_sort(out.begin(), out.end(), [](const std::pair<int, Goal>& a, const std::pair<int, Goal>& b) { return a.first < b.first; });
    for (auto& o : out)
        list.push_back(o.second);

    // where the gap goal's take-off zone is, so the ride can be measured from it
    for (size_t i = 0; i < list.size(); i++)
        if (list[i].kind == GOAL_GAP) {
            gapGoal = (int)i;
            if (list[i].at >= 100) {
                const Kick& k = KICKS[(size_t)(list[i].at - 100)];
                gapZ = k.z;
                gapX = W.xc(k.z) + k.dx;
                gapW = k.hw + 1.5f;
            } else {
                gapZ = DROPS[(size_t)list[i].at].z;
                gapX = W.xc(gapZ);
                gapW = W.hw(gapZ) + 1.5f;
            }
        }
}

inline void Goals::tune(World& W) {
    float fast = 0, up = 0, gap = 0;
    for (int way = 0; way < 3; way++) { // as the machine rides; tucked all the way; tucked, with its tricks
        Goals g = *this;
        g.done = 0;
        Sim s;
        s.rival = s.deep = true;
        s.play = PLAY_SCORE;
        s.reset(&W);
        s.start();
        g.begin(s);
        for (Goal& q : g.list)
            q.need = 1e9f; // measured, not won
        for (int i = 0; s.phase == RIDE && i < 120 * 260; i++) {
            Input in = autopilot(s, way != 1);
            if (way)
                in.up = in.jump && s.air ? 0.f : 1.f;
            s.step(in);
            s.stamps.clear();
            g.step(s);
        }
        fast = mx(fast, s.maxSpeed);
        up = mx(up, s.longestAir);
        gap = mx(gap, g.gapBest);
    }
    float line = 0; // the longest unbroken run of rails
    for (size_t i = 0; i < W.rails.size(); i++) {
        float L = W.rails[i].L;
        V3 end = W.rails[i].b;
        for (int hop = 0; hop < 40; hop++) {
            int next = -1;
            for (size_t j = 0; j < W.rails.size(); j++)
                if (j != i && len(W.rails[j].a - end) < .6f)
                    next = (int)j;
            if (next < 0)
                break;
            L += W.rails[(size_t)next].L;
            end = W.rails[(size_t)next].b;
        }
        line = mx(line, L);
    }
    int speeds = 0;
    for (Goal& q : list) {
        if (q.kind == GOAL_SPEED) {
            const float kmh = 5 * std::floor(fast * 3.6f * (speeds++ ? .985f : .93f) / 5);
            q.need = kmh / 3.6f;
            q.text = fmtText("Reach %d km/h", (int)kmh);
        } else if (q.kind == GOAL_AIR) {
            q.need = mn(q.need, mx(.8f, .1f * std::floor(up * 9.4f)));
            q.text = fmtText("Stay up for %g seconds", std::round(q.need * 10) / 10);
        } else if (q.kind == GOAL_GAP && gap > 4) {
            q.need = std::floor(gap * .94f);
            q.text = q.at >= 100 ? fmtText("Clear %d m off the kicker", (int)q.need) : fmtText("Clear %d m off %s", (int)q.need, dropName(q.at).c_str());
        } else if (q.kind == GOAL_TRICK) {
            const int most = std::max(2, (int)((up - .45f) * 6.6f / PI)); // half turns there is time for
            q.need = (float)std::min((int)q.need, std::max(360, most * 180));
            q.text = fmtText("Land a %d", (int)q.need);
        } else if (q.kind == GOAL_GRIND) {
            q.need = mn(q.need, mx(1.5f, std::floor(line / 17 * 2) / 2));
            q.text = fmtText("Grind for %g seconds in one go", q.need);
        }
    }
}
inline void Goals::begin(const Sim& s) {
    gapPhase = 0;
    gapWait = gapDist = gapBest = trickDeg = 0;
    tricks0 = s.tricks;
    crash0 = s.crashes;
    foundNow = -1;
}

// The jump is measured from take-off to landing, and only counts if he lands without a fall for 0.3 s.
inline void Goals::gapStep(const Sim& s) {
    if (gapGoal < 0 || ((done >> gapGoal) & 1u))
        return;
    const float dz = s.p.z - gapZ, dx = std::fabs(s.p.x - gapX);
    const bool onSnow = !s.air && s.grind < 0;
    if (gapPhase == 0) {
        if (onSnow && s.phase == RIDE && dz > -16 && dz < 6 && dx < gapW)
            gapPhase = 1;
    } else if (gapPhase == 1) {
        if (s.air && s.grind < 0) { // first tick in the air: this is the take-off
            gapPhase = 2;
            gapSX = s.p.x;
            gapSZ = s.p.z;
            crash0 = s.crashes;
        } else if (s.grind >= 0 || (onSnow && (dz > 8 || dx > gapW + 2))) // on a rail, or well past the lip on the snow
            gapPhase = 0;
    } else if (gapPhase == 2) {
        if (!s.air) {
            gapPhase = 3;
            gapWait = 0;
            gapDist = std::hypot(s.p.x - gapSX, s.p.z - gapSZ);
        }
    } else {
        gapWait += Sim::DT;
        if (s.tumbleT > 0 || s.crashes != crash0) // a fall: not a clean gap. A small bounce after landing is fine
            gapPhase = 0;
        else if (gapWait >= .3f) {
            gapBest = std::max(gapBest, gapDist);
            gapPhase = 0;
        }
    }
}

inline bool Goals::achieved(size_t g, const Sim& s) const {
    const Goal& q = list[g];
    switch (q.kind) {
    case GOAL_SNOWMEN: return countBits(found, men.size()) >= (int)q.need;
    case GOAL_GAP: return gapBest >= q.need;
    case GOAL_GRIND: return std::max(s.longestGrind, s.grind >= 0 ? s.grindT : 0.f) >= q.need;
    case GOAL_TRICK: return trickDeg >= q.need;
    case GOAL_SPEED: return s.maxSpeed >= q.need;
    case GOAL_CLEAN: return s.phase == DONE && s.crashes == 0 && s.respawns == 0;
    case GOAL_GATES: return s.gatesHit >= (int)q.need;
    case GOAL_AIR: return std::max(s.longestAir, s.air ? s.airT : 0.f) >= q.need;
    }
    return false;
}

inline int Goals::step(const Sim& s) {
    foundNow = -1;
    for (size_t i = 0; i < men.size(); i++) { // reached: within 2.2 m across, and at his height
        const Snowman& m = men[i];
        if (!((found >> i) & 1u) && std::hypot(s.p.x - m.p.x, s.p.z - m.p.z) < 2.2f && std::fabs(s.p.y - m.p.y) < 2.5f) {
            found |= 1u << i;
            foundNow = (int)i;
        }
    }
    gapStep(s);
    if (s.tricks != tricks0) { // a trick landed: its name says how far it turned
        tricks0 = s.tricks;
        for (const auto& kv : s.done)
            for (int j = kv.first.find("360") != std::string::npos ? (trickDeg = std::max(trickDeg, 360.f), 0) : 0; j < 4; j++)
                if (kv.first.find(TRICK_TXT[j]) != std::string::npos)
                    trickDeg = std::max(trickDeg, (float)TRICK_DEG[j]);
    }
    int first = -1;
    for (size_t g = 0; g < list.size(); g++) {
        const uint bit = 1u << g;
        if ((done & bit) || !achieved(g, s))
            continue;
        done |= bit;
        if (first < 0)
            first = (int)g;
    }
    return first;
}

inline float Goals::progress(int i, const Sim& s) const {
    const Goal& q = list[(size_t)i];
    float v = 0;
    switch (q.kind) {
    case GOAL_SNOWMEN: v = (float)countBits(found, men.size()); break;
    case GOAL_GAP: v = std::max(gapBest, gapPhase == 2 ? std::hypot(s.p.x - gapSX, s.p.z - gapSZ) : gapPhase == 3 ? gapDist : 0.f); break;
    case GOAL_GRIND: v = std::max(s.longestGrind, s.grind >= 0 ? s.grindT : 0.f); break;
    case GOAL_TRICK: v = trickDeg; break;
    case GOAL_SPEED: v = s.maxSpeed; break;
    case GOAL_CLEAN: return (s.crashes + s.respawns) ? 0.f : s.phase == DONE ? 1.f : std::min(.99f, s.p.z / Z_FINISH);
    case GOAL_GATES: v = (float)s.gatesHit; break;
    case GOAL_AIR: v = std::max(s.longestAir, s.air ? s.airT : 0.f); break;
    }
    return std::min(1.f, v / std::max(q.need, 1e-3f));
}

inline bool Goals::all() const { return !list.empty() && done == ((1u << list.size()) - 1u); }

// ---------------------------------------------------------------- the snowmen themselves: three balls, coal, a carrot, sticks and a scarf
static void buildSnowmen(Mesh& m, const World& W) {
    for (const F4& q : W.men) {
        const V3 at = v3(q.x, q.y, q.z), f = headOf(q.w), r = rightOf(q.w);
        const uint h = hashu((uint)(int)(q.x * 97) ^ hashu((uint)(int)(q.z * 31)));
        const float big = .88f + .30f * u01(h);
        auto ball = [&](V3 c, float R, int mat, float var, V3 squash = v3(1, 1, 1)) {
            const int nu = mat == M_SNOW ? 14 : 9, nv = mat == M_SNOW ? 24 : 14;
            std::vector<V3> p((size_t)nu * nv), sp((size_t)nu, c);
            for (int i = 0; i < nu; i++)
                for (int j = 0; j < nv; j++) {
                    const float a = PI * lrp(.02f, .98f, (float)i / (nu - 1)), b = 2 * PI * j / nv;
                    const V3 d = v3(std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b));
                    const float k = R * (mat == M_SNOW ? 1 + .06f * vnc(d * 2.2f + c, h) + .02f * vnc(d * 7.f, h + 1) : 1.f);
                    p[(size_t)i * nv + j] = c + v3(d.x * k * squash.x, d.y * k * squash.y, d.z * k * squash.z);
                }
            sheet(m, p, sp, nu, nv, mat, var, 1, .7f);
        };
        auto stick = [&](V3 a, V3 b, float ra, float rb, int mat, float var) { tube(m, {a, (a + b) * .5f, b}, {ra, (ra + rb) * .5f, rb}, 6, mat, var, 0, 1); };
        const float P = 255.f;
        const V3 low = at + UP * (.34f * big), mid = at + UP * (.90f * big), head = at + UP * (1.33f * big);
        ball(low, .48f * big, M_SNOW, 0, v3(1, .86f, 1));
        ball(mid, .34f * big, M_SNOW, 0, v3(1, .92f, 1));
        ball(head, .235f * big, M_SNOW, 0);
        for (int s = -1; s <= 1; s += 2) {
            ball(head + f * (.205f * big) + r * (s * .075f * big) + UP * (.055f * big), .026f * big, M_PAINT, 12 / P);
            const V3 sh = mid + r * (s * .30f * big) + UP * (.08f * big), hand = sh + r * (s * .46f) + UP * (.26f + .16f * u01(h + (uint)(s + 3))) + f * .08f;
            stick(sh, hand, .017f, .010f, M_PAINT, 15 / P);
            stick(hand - (hand - sh) * .25f, hand + UP * .10f - r * (s * .05f), .009f, .005f, M_PAINT, 15 / P);
        }
        stick(head + f * (.21f * big), head + f * (.42f * big) - UP * .015f, .032f * big, .006f, M_PAINT, 4 / P);
        for (int i = 0; i < 3; i++)
            ball(mid + f * (.325f * big) + UP * ((.13f - .13f * i) * big), .022f * big, M_PAINT, 12 / P);
        int wool = (int)(u01(h + 9u) * 7.99f);
        wool += wool == 4; // not the colour of his nose
        std::vector<V3> loop, tail; // scarf, and its end hanging down his front
        std::vector<float> loopR, tailR;
        for (int i = 0; i <= 14; i++) {
            const float b = 2 * PI * i / 14;
            loop.push_back(head - UP * (.185f * big) + (f * std::cos(b) + r * std::sin(b)) * (.185f * big));
            loopR.push_back(.055f * big);
        }
        for (int i = 0; i < 6; i++) {
            const float u = 1.0f - .24f * i;
            tail.push_back(mid + norm(f + r * (.42f + .03f * i) + UP * u) * (.352f * big));
            tailR.push_back((.040f + .003f * i) * big);
        }
        tube(m, loop, loopR, 7, M_PAINT, wool / P, 0, 1);
        tube(m, tail, tailR, 6, M_PAINT, wool / P, 0, 1);
        if (h & 1u) { // half of them have a hat
            ball(head + UP * (.185f * big), .225f * big, M_PAINT, 13 / P, v3(1, .10f, 1));
            stick(head + UP * (.18f * big), head + UP * (.42f * big), .150f * big, .150f * big, M_PAINT, 13 / P);
            ball(head + UP * (.42f * big), .150f * big, M_PAINT, 13 / P, v3(1, .12f, 1));
        } else
            ball(head + UP * (.13f * big), .215f * big, M_PAINT, ((wool + 3) & 7) / P, v3(1, .72f, 1));
    }
}
static const bool snowmenReady = [] {
    hideThings = [](World& W) {
        Goals g;
        g.plan(W);
        W.men.clear();
        for (auto& q : g.men)
            W.men.push_back(f4(q.p, q.yaw));
    };
    buildThings = buildSnowmen;
    return true;
}();

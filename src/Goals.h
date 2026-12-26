// DOWNHILL - goals for a mountain: ten things to do on it, kept from run to run, and what stands on the snow for them:
// snowmen to smash, letters to collect, a hidden thing and markers over the rails still to grind.
// Planned from the course alone, so the same mountain always asks the same things. Header only. Reads the ride, never changes it.
#pragma once
#include "Sim.h"
#include <array>
#include <cstdarg>
#include <cstdio>
#include <functional>

struct Snowman {
    V3 p;
    float yaw;
    uint seed;
};
// What a goal asks. Collected over many runs: snowmen, rails, drops, kickers, flags, rivals. The rest are done in one run.
// New kinds go at the end (specials: add GOAL_SPECIAL there and call Goals::credit when one is landed).
// GOAL_GATES is no longer asked for; it is kept to read old records.
enum GoalKind {
    GOAL_SNOWMEN, GOAL_GAP, GOAL_GRIND, GOAL_TRICK, GOAL_SPEED, GOAL_CLEAN, GOAL_GATES, GOAL_AIR, // the first eight as they were
    GOAL_RAILS, GOAL_DROPS, GOAL_KICKERS, GOAL_FLAGS, GOAL_RIVALS, GOAL_SCORE, GOAL_SPOT, GOAL_COMBO, GOAL_LETTERS, GOAL_SECRET,
    GOAL_TOP3, GOAL_WIN, GOAL_PLACES, GOAL_CAIRNS, GOAL_LEAP, GOAL_TRAP, GOAL_RUNS
};
struct Goal {
    GoalKind kind;
    std::string text;
    float need; // in the unit the text names: m/s for speed (the text says km/h), metres, seconds, degrees, points, a count
    int at;     // spot trick: drop index, 100 + kicker index, or -1 for anywhere. Score mark: 0 tidy, 1 loud, 2 unreal. -1 otherwise
};

static const int TRICK_DEG[4] = {540, 720, 900, 1080}; // what each level asks for
static const char* const COUNT_WORD[6] = {"no", "one", "two", "three", "four", "five"};
static const char LETTER_WORD[] = "FROST";
static const int NLETTER = 5;
static const int NRAILASK = 25; // nobody is asked for more rails than this, of however many there are
static const char* const SECRET_NAME[4] = {"red sledge", "lost flask", "brass bell", "golden goggles"};

static std::string fmtText(const char* f, ...) {
    char b[128];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
static int levelIndex() { return CO.level == "Easy" ? 0 : CO.level == "Hard" ? 2 : CO.level == "Expert" ? 3 : 1; }
static int countBits(uint m, size_t n = 32) {
    int c = 0;
    for (size_t i = 0; i < n && i < 32; i++)
        c += (int)((m >> i) & 1u);
    return c;
}
using RailSet = std::array<uint, 4>; // one bit for each rail of a course, by its place in W.rails
static bool railIn(const RailSet& s, size_t i) { return i < 128 && ((s[i / 32] >> (i % 32)) & 1u); }
static void railAdd(RailSet& s, size_t i) {
    if (i < 128)
        s[i / 32] |= 1u << (i % 32);
}
static int railCount(const RailSet& a, const RailSet& of) {
    int n = 0;
    for (int k = 0; k < 4; k++)
        n += countBits(a[(size_t)k] & of[(size_t)k]);
    return n;
}
// degrees named in a trick ("Backside 540 mute"), or 0
static int spinNamed(const std::string& name) {
    for (int d = 1440; d >= 360; d -= 180)
        if (name.find(std::to_string(d)) != std::string::npos)
            return d;
    return 0;
}
// just being in the air, or something ridden along, is not "a trick off a kicker"
static bool airTrick(const std::string& n) {
    return !(n.size() > 3 && n.compare(n.size() - 4, 4, " air") == 0) && n.find("grind") == std::string::npos && n.find("slide") == std::string::npos &&
           n.find("press") == std::string::npos;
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

// tricks landed that somebody did something for: riding off a lip and waiting does not count
static int realTricks(const Sim& s) {
    int n = 0;
    for (const auto& kv : s.done)
        if (airTrick(kv.first))
            n += kv.second;
    return n;
}

// Whether a letter there stands clear: no tree or rock by it, and nothing between it and somebody that far up the course
static bool letterClear(const World& W, V3 l, float sight) {
    struct Thing {
        float x, z, r;
    };
    std::vector<Thing> near_;
    for (const Obst& o : W.obst)
        if (o.z > l.z - sight - 6 && o.z < l.z + 6)
            near_.push_back({o.x, o.z, o.r + .5f});
    for (const Tree& t : W.nearT)
        if (t.z > l.z - sight - 6 && t.z < l.z + 6)
            near_.push_back({t.x, t.z, TREE_W[t.var % 6] * t.s * .8f});
    for (const Thing& t : near_)
        if (std::hypot(t.x - l.x, t.z - l.z) < t.r + 2.2f)
            return false;
    for (float back : {sight, sight * .6f, sight * .3f}) {
        const float z = mx(2.f, l.z - back), x = W.lineX(z);
        const V3 eye = v3(x, W.H(x, z) + 3.2f, z), d = l - eye;
        const float len2 = mx(1.f, d.x * d.x + d.z * d.z);
        for (const Thing& t : near_) {
            const float u = ((t.x - eye.x) * d.x + (t.z - eye.z) * d.z) / len2;
            if (u > .03f && u < 1 && std::hypot(eye.x + d.x * u - t.x, eye.z + d.z * u - t.z) < t.r + .4f)
                return false;
        }
        for (int i = 1; i < 16; i++) { // and no roll of the ground
            const V3 p = eye + d * (i / 16.f);
            if (W.H(p.x, p.z) > p.y - .2f)
                return false;
        }
    }
    return true;
}

// An open mountain asks its own things. A descent that goes on over several courses keeps one list, on the page of its top
static const float TRAP_MARK[4] = {60, 75, 90, 100}; // km/h through a speed trap, by level
struct OpenTotals {                                  // over all the stages
    int places = 0, cairns = 0, runs = 0;
    bool gorge = false, trap = false, race = false;
};
static int runsOn(const Course& c) {
    int n = 0;
    for (const RouteK& q : c.routes)
        n += q.p.size() >= 2;
    return std::min(n, 32);
}
static OpenTotals openTotals(const std::vector<const Course*>& legs) {
    OpenTotals t;
    for (const Course* c : legs) {
        t.places += (int)std::min<size_t>(32, c->features.size());
        t.cairns += (int)std::min<size_t>(32, c->secrets.size());
        t.runs += runsOn(*c);
        t.gorge |= !c->gorges.empty();
        t.trap |= !c->traps.empty();
    }
    t.race = !legs.empty() && legs[0]->mode == MODE_RACE && !legs[0]->routes.empty();
    return t;
}
static int openOffered(const std::vector<const Course*>& legs) { // as many as plan() lists
    const OpenTotals t = openTotals(legs);
    return 2 + (t.places > 0) + (t.cairns > 0) + (t.runs > 0) + t.gorge + t.trap + 2 * t.race;
}

struct Goals {
    std::vector<Snowman> men;  // five to a mountain
    std::vector<V3> letters;   // where FROST floats, or none
    V3 secret{};               // and where the hidden thing lies
    int secretKind = -1;       // which of SECRET_NAME, -1 none
    // the stages of the descent this course is part of, from the top: set before plan(). Empty: the course alone
    std::vector<const Course*> legs;
    // open mountains: found here (bit per named place, cairn, run), and the same counted on the other stages
    uint places = 0, cairns = 0, ridden = 0;
    int menElse = 0, placesElse = 0, cairnsElse = 0, riddenElse = 0, lettersElse = 0; // the last: collected higher up this run
    int letterFirst = 0; // which letter of the word is the first one here
    uint lettersWere = 0; // and which were collected higher up, a bit for each of the word's
    float fastest = 0;   // through a speed trap, m/s
    V3 viewer{};         // whom the letters turn to face
    std::string here;    // this stage's page
    std::vector<Goal> list;    // goalsOffered(mode) of them
    // ---- kept from run to run (save and load), by the course's page of the record book
    uint done = 0, found = 0; // bit per goal; bit per snowman smashed
    RailSet rails{};          // rails ground
    uint drops = 0, kicks = 0; // named drops jumped, kickers tricked off
    int flags = 0, rivals = 0;
    bool dirty = false; // something above has changed: the caller saves and clears it
    // Told once, the moment a goal is done for the first time ever, with its "BOOK/NAME" key (also for what an older record
    // already had, when its mountain is loaded). doneGoalKeys (windows/Game.cpp) lists them all
    std::function<void(const std::string&)> onGoal;
    // goals read over from the old five, with the bit each had there: a point paid under that bit is not paid again
    std::vector<std::pair<std::string, int>> migrated;
    std::string page; // the course's page of the record book, as load() was given it
    // ---- this run
    uint spelled = 0;     // letters collected
    // The whole word in one run pays, once: WORD_BONUS on the score, flat, and a full meter (payWord). For the screen:
    // wordPaid from then to the end of the run, wordAge the seconds since (9 or more: not just now)
    static constexpr long WORD_BONUS = 10000;
    bool wordNow = false, wordPaid = false; // completed on this tick; and this run
    float wordAge = 99;
    void payWord(Sim& s) const { // after step(). Only the window's own rides come here: the machines that set the medals never do
        if (!wordNow)
            return;
        s.boost = 1;
        if (s.play == PLAY_SCORE || s.play == PLAY_FREE || s.play == PLAY_PRACTICE)
            s.score += WORD_BONUS;
    }
    int smashed = -1;     // snowman ridden into on this tick
    std::string news;     // "Rail 12 of 34", when something advanced on this tick
    int added[5] = {0, 0, 0, 0, 0}; // this run's new snowmen, rails, drops, kickers, flags
    int floored = 0;                // and rivals put down
    uint doneAtStart = 0;
    RailSet reachable{}; // rails that can be got on to
    int nReach = 0;

    void plan(const World& W); // deterministic from CO.id; same course, same goals. Clears everything kept: load() after
    void tune(World& W);       // after plan(): rides the mountain itself, and sets every number to one a good rider can reach here
    // a run starts. `full`: score run, practice and freeride. Without it only flags, rivals and speed count
    void begin(const Sim& s, bool full = true, int rivalsDown = 0);
    int step(const Sim& s, int rivalsDown = 0); // once per tick (120 Hz) after Sim::step. Index of a goal completed on this tick, or -1
    float progress(int i, const Sim& s) const;  // 0..1
    std::string count(int i) const;             // "3 of 5" for a goal that is counted, or empty
    bool all() const { return !list.empty() && done == ((1u << list.size()) - 1u); }
    int doneCount() const { return countBits(done, list.size()); } // for a career: goals done here
    int total() const { return (int)list.size(); }
    static const char* keyName(const Goal& q) { // its name in GOAL_KEYS
        switch (q.kind) {
        case GOAL_SNOWMEN: return "snowmen";
        case GOAL_RAILS: return "rails";
        case GOAL_DROPS: return "drops";
        case GOAL_KICKERS: return "kickers";
        case GOAL_FLAGS: return "flags";
        case GOAL_RIVALS: return "rivals";
        case GOAL_SCORE: return q.at == 0 ? "score1" : q.at == 1 ? "score2" : "score3";
        case GOAL_SPOT: return "spot";
        case GOAL_COMBO: return "combo";
        case GOAL_GRIND: return "grind";
        case GOAL_SPEED: return "speed";
        case GOAL_CLEAN: return "clean";
        case GOAL_AIR: return "air";
        case GOAL_LETTERS: return "letters";
        case GOAL_SECRET: return "secret";
        case GOAL_TOP3: return "top3";
        case GOAL_WIN: return "first";
        case GOAL_PLACES: return "places";
        case GOAL_CAIRNS: return "cairns";
        case GOAL_LEAP: return "gorge";
        case GOAL_TRAP: return "trap";
        case GOAL_RUNS: return "runs";
        default: return "";
        }
    }
    std::string key(size_t g) const { return (page.empty() ? CO.book() : page) + "/" + keyName(list[g]); }
    bool finish(size_t g) { // mark one done. True the first time only
        if ((done >> g) & 1u)
            return false;
        done |= 1u << g;
        dirty = true;
        if (onGoal)
            onGoal(key(g));
        return true;
    }
    // another part of the game marks a kind of goal as done. True if that finished one
    bool credit(GoalKind k) {
        for (size_t g = 0; g < list.size(); g++)
            if (list[g].kind == k && finish(g))
                return true;
        return false;
    }
    // a race is over, against rivals of this strength (0 cruising): the goal finished by it, or -1
    int raced(int place, int level) {
        int got = -1;
        for (size_t g = 0; g < list.size(); g++)
            if (level >= 1 && place >= 1 && ((list[g].kind == GOAL_WIN && place == 1) || (list[g].kind == GOAL_TOP3 && place <= 3)) && finish(g))
                got = (int)g;
        return got;
    }
    int find(GoalKind k) const {
        for (size_t g = 0; g < list.size(); g++)
            if (list[g].kind == k)
                return (int)g;
        return -1;
    }
    bool open(GoalKind k) const { // asked for here and not yet done
        const int g = find(k);
        return g >= 0 && !((done >> g) & 1u);
    }

    template <class W_> void save(const W_& write, const std::string& page) const {
        write("goals2_" + page, (int)done); // that this page has been read into the ten
        for (size_t g = 0; g < list.size(); g++)
            if ((done >> g) & 1u)
                write("goal_" + std::string(keyName(list[g])) + "_" + page, 1);
        const std::string& stage = here.empty() ? page : here;
        write("snowmen_" + stage, (int)found);
        if (CO.open) {
            write("places_" + stage, (int)places);
            write("cairns_" + stage, (int)cairns);
            write("runs_" + stage, (int)ridden);
        }
        for (int k = 0; k < 4; k++)
            if (rails[(size_t)k])
                write("rails" + std::to_string(k) + "_" + page, (int)rails[(size_t)k]);
        write("drops_" + page, (int)drops);
        write("kicks_" + page, (int)kicks);
        write("flags_" + page, flags);
        write("rivals_" + page, rivals);
    }
    template <class R_> void load(const R_& read, const std::string& from, const World& W) {
        page = from;
        const int now = read("goals2_" + page, -1);
        done = 0;
        for (size_t g = 0; g < list.size(); g++)
            if (read("goal_" + std::string(keyName(list[g])) + "_" + page, 0) != 0)
                done |= 1u << g;
        here = CO.book(); // a stage keeps what stands on it, the top of the descent keeps the list
        found = (uint)read("snowmen_" + here, 0) & 31u;
        places = cairns = ridden = 0;
        menElse = placesElse = cairnsElse = riddenElse = 0;
        fastest = 0;
        bool leapt = false;
        if (CO.open) {
            const std::vector<const Course*> all = legs.empty() ? std::vector<const Course*>{&CO} : legs;
            for (const Course* c : all) {
                const std::string at = c->book();
                const uint p = (uint)read("places_" + at, 0) | (uint)read("features_" + at, 0);
                const uint s = (uint)read("cairns_" + at, 0) | (uint)read("secrets_" + at, 0);
                const uint r = (uint)read("runs_" + at, 0);
                fastest = mx(fastest, (float)read("trap_" + at, 0) / 100.f);
                for (const Course::GorgeK& q : c->gorges) // a gorge is only ever found by clearing it
                    leapt |= q.feature >= 0 && ((p >> q.feature) & 1u);
                if (at == here)
                    places = p, cairns = s, ridden = r;
                else {
                    placesElse += countBits(p, 32), cairnsElse += countBits(s, 32), riddenElse += countBits(r, 32);
                    menElse += countBits((uint)read("snowmen_" + at, 0) & 31u, 5);
                }
            }
        }
        for (int k = 0; k < 4; k++)
            rails[(size_t)k] = (uint)read("rails" + std::to_string(k) + "_" + page, 0);
        drops = (uint)read("drops_" + page, 0);
        kicks = (uint)read("kicks_" + page, 0);
        flags = std::max(0, read("flags_" + page, 0));
        rivals = std::max(0, read("rivals_" + page, 0));
        dirty = false;
        migrated.clear();
        if (leapt)
            credit(GOAL_LEAP);
        if (now < 0 && !CO.open) // a book from when there were five goals: what maps over is kept
            if (const uint was = (uint)read("goals_" + page, 0) & 31u) {
                const std::vector<std::pair<GoalKind, int>> old = before(W);
                for (size_t i = 0; i < old.size(); i++) {
                    if (!((was >> i) & 1u))
                        continue;
                    if (const int g = find(old[i].first); g >= 0 && old[i].first != GOAL_GAP)
                        migrated.push_back({key((size_t)g), (int)i});
                    if (old[i].first == GOAL_GAP && old[i].second >= 0 && old[i].second < 32)
                        drops |= 1u << old[i].second;
                    else if (old[i].first == GOAL_SPEED || old[i].first == GOAL_CLEAN || old[i].first == GOAL_GRIND || old[i].first == GOAL_AIR)
                        credit(old[i].first);
                }
                dirty = true;
            }
        for (size_t g = 0; g < list.size(); g++) // collected already, in the old book: done, and no fuss made
            if (collected(g))
                finish(g);
        doneAtStart = done;
    }
    // ---- what stands on the snow for all this (buildThings, below). Call once a frame: it rewrites W.things when something has changed.
    // `spell`, `marks`: show the letters not yet collected, and the markers over rails still to grind
    void show(const World& W, float dt, bool spell, bool marks);
    void burst(int man, V3 velocity) { // a snowman has just been ridden into
        if (man >= 0 && man < 5)
            since[man] = 0, hit[man] = velocity;
    }
    // on to the next stage in the same run (after begin and load): the letters in hand and what the run has added come too
    void carry(const Goals& was) {
        lettersElse = was.lettersElse + countBits(was.spelled, NLETTER);
        lettersWere = was.lettersWere | was.spelled << was.letterFirst;
        wordPaid = was.wordPaid, wordAge = was.wordAge;
        for (int k = 0; k < 5; k++)
            added[k] = was.added[k];
        doneAtStart = was.doneAtStart;
    }
    std::vector<std::pair<GoalKind, int>> before(const World& W) const; // the five as they were asked before, in order

private:
    bool achieved(size_t g, const Sim& s) const;
    bool collected(size_t g) const;
    void flight(const Sim& s);
    void roam(const Sim& s);
    void planOpen(const World& W);
    float cover[32] = {}, lastZ = 0; // metres of each run ridden, this run
    bool full = true;
    int tricks0 = 0, crash0 = 0, flags0 = 0, floors0 = 0, respawn0 = 0, runTricks0 = 0;
    // one flight at a time: 0 on the snow, 1 in the air, 2 down and waiting to see it was ridden out
    int fly = 0, offDrop = -1, offKick = -1, falls0 = 0;
    bool wasAir = false, jumped = false;
    float wait = 0, flew = 0;
    std::map<std::string, int> done0;
    float spotDeg = 0;
    // for tune(): the longest flight off the spot
    float spotAir = 0;
    float since[5] = {-1, -1, -1, -1, -1}; // seconds since each burst; -1 still standing
    V3 hit[5];
    // what `things` was last written from
    uint shownFound = 0, shownLetters = 0, shownSecret = 0;
    RailSet shownRails{};
    bool wrote = false;
    float turn = 0, facing[NLETTER] = {}; // the letters': their bob, and how far each has swung round
    void broken(const World& W, size_t man) const;
};

// Where the old five goals stood, so that a record made then can be read
inline std::vector<std::pair<GoalKind, int>> Goals::before(const World& W) const {
    uint seed = 0x5b3u;
    for (char c : CO.id)
        seed = hashu(seed * 31u + (uint)(unsigned char)c);
    const auto rnd = [seed](uint k) { return u01(hashu(seed + k * 0x9E3779B1u)); };
    int gapAt = -1;
    float gapH = 0;
    for (size_t i = 0; i < DROPS.size(); i++)
        if (DROPS[i].d >= 2.f && DROPS[i].d > gapH)
            gapH = DROPS[i].d, gapAt = (int)i;
    bool bigJump = CO.mode == MODE_PIPE || CO.mode == MODE_AIR;
    for (size_t i = 0; i < KICKS.size(); i++) {
        if (KICKS[i].h >= 1.5f && KICKS[i].h > gapH)
            gapH = KICKS[i].h, gapAt = 100 + (int)i;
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
    if (bigJump)
        pool.push_back(GOAL_TRICK), pool.push_back(GOAL_AIR);
    if (NGATE >= 8 && gapAt < 0)
        pool.push_back(GOAL_GATES);
    for (size_t i = pool.size(); i > 1; i--)
        std::swap(pool[i - 1], pool[std::min(i - 1, (size_t)(rnd(500u + (uint)i) * (float)i))]);
    const size_t want = men.empty() ? 5 : 4;
    std::vector<GoalKind> pick(pool.begin(), pool.begin() + std::min(want, pool.size()));
    while (pick.size() < want)
        pick.push_back(GOAL_SPEED);
    auto rank = [](GoalKind k) { return k == GOAL_SPEED ? 1 : k == GOAL_GAP || k == GOAL_GRIND ? 2 : k == GOAL_CLEAN || k == GOAL_AIR ? 3 : 4; };
    std::stable_sort(pick.begin(), pick.end(), [&](GoalKind a, GoalKind b) { return rank(a) < rank(b); });
    std::vector<std::pair<GoalKind, int>> out;
    if (!men.empty())
        out.push_back({GOAL_SNOWMEN, -1});
    for (GoalKind k : pick)
        out.push_back({k, k == GOAL_GAP && gapAt < 100 ? gapAt : -1});
    return out;
}

inline void Goals::plan(const World& W) {
    men.clear();
    letters.clear();
    list.clear();
    done = found = drops = kicks = 0;
    rails = reachable = RailSet{};
    flags = rivals = nReach = 0;
    places = cairns = ridden = 0;
    menElse = placesElse = cairnsElse = riddenElse = lettersElse = letterFirst = 0;
    lettersWere = 0;
    fastest = 0;
    dirty = false;
    secretKind = -1;
    smashed = -1;
    for (float& t : since)
        t = -1;
    wrote = false;
    uint seed = 0x5b3u;
    for (char c : CO.id)
        seed = hashu(seed * 31u + (uint)(unsigned char)c);
    const auto rnd = [seed](uint k) { return u01(hashu(seed + k * 0x9E3779B1u)); };
    const int lv = levelIndex();
    const bool pipe = CO.mode == MODE_PIPE, air = CO.mode == MODE_AIR, park = pipe || air;

    // on a descent of several stages the five snowmen and the five letters are shared out down it
    const int stages = CO.open ? std::max(1, (int)legs.size()) : 1, stage = std::clamp(CO.stage - 1, 0, stages - 1);
    auto share = [&](int k) { return NLETTER / stages + (k < NLETTER % stages); };
    const int mine = stages > 1 ? share(stage) : NLETTER;
    for (int k = 0; k < stage; k++)
        letterFirst += share(k);
    // snowmen: one in each fifth of the run, off the line and clear of everything. None in the pipe or big air parks
    if (!park) {
        const float z0 = 60, span = (Z_FINISH - 120 - z0) / (float)mine;
        for (uint f = 0; f < (uint)mine; f++)
            for (uint t = 0; t < 60; t++) { // 60 tries, then this fifth has none
                const uint k = 1000u * f + 4u * t;
                const float z = z0 + span * (f + rnd(k));
                const int way = CO.open && !W.open.ways.empty() ? (int)(rnd(k + 9) * 97) % (int)W.open.ways.size() : -1; // off one line or another
                const float d = (way < 0 ? W.hw(z) : W.open.half(way, z)) + 2.5f + 11.5f * rnd(k + 1);
                const float x = (way < 0 ? W.xc(z) : W.open.x(way, z)) + (rnd(k + 2) < .5f ? -d : d);
                if (!snowSpotOK(W, x, z))
                    continue;
                men.push_back({v3(x, W.H(x, z), z), 6.2832f * rnd(k + 3), hashu(seed + k)});
                break;
            }
    }

    // the rails that can be got on to: low enough somewhere to jump to, or carrying on from one that is
    for (size_t i = 0; i < W.rails.size(); i++) {
        const World::Rail& r = W.rails[i];
        float low = 1e9f;
        for (int k = 0; k <= 16; k++) {
            const float s = r.L * k / 16;
            low = mn(low, r.top(s) - W.H(r.a.x + r.d.x * s, r.a.z + r.d.z * s));
        }
        if (low <= 1.6f)
            railAdd(reachable, i);
    }
    for (int pass = 0; pass < 8; pass++)
        for (size_t i = 0; i < W.rails.size(); i++)
            for (size_t j = 0; j < W.rails.size(); j++)
                if (railIn(reachable, j) && len(W.rails[j].b - W.rails[i].a) < .6f)
                    railAdd(reachable, i);
    nReach = railCount(reachable, reachable);
    float longest = 0;
    for (const World::Rail& r : W.rails)
        longest = mx(longest, r.L);

    // letters, along awkward lines, one in each fifth: off a lip, along a rail, or out at the edge of the piste. Each high
    // enough to be seen over the rider, with no tree by it and none in the way from up the hill
    if (!park) {
        const float z0 = 90, span = (Z_FINISH - 180 - z0) / (float)mine;
        for (int f = 0; f < mine; f++) {
            const float from = z0 + span * (float)f, to = from + span;
            const int first = (int)(rnd(700u + (uint)f) * 3);
            std::vector<V3> spots;
            for (int t = 0; t < 3; t++) {
                const int way = (first + t) % 3;
                if (way == 0) {
                    for (const Kick& k : KICKS)
                        if (k.z >= from && k.z < to)
                            spots.push_back(W.atLip(k, -.3f, 0) + UP * 3.f); // at the top of it: he passes whether or not he pops
                } else if (way == 1) {
                    for (size_t i = 0; i < W.rails.size(); i++) {
                        const World::Rail& r = W.rails[i];
                        if (railIn(reachable, i) && r.a.z >= from && r.a.z < to) {
                            const float s = r.L * .5f;
                            spots.push_back(v3(r.a.x + r.d.x * s, r.top(s) + 3.f, r.a.z + r.d.z * s));
                        }
                    }
                } else
                    for (uint n = 0; n < 24; n++) {
                        const float z = from + span * (.1f + .8f * rnd(800u + 40u * (uint)f + n)), side = f & 1 ? 1.f : -1.f;
                        const float x = W.xc(z) + side * mx(2.f, W.hw(z) - 1.8f);
                        if (snowSpotOK(W, x, z))
                            spots.push_back(v3(x, W.H(x, z) + 3.f, z));
                    }
            }
            // nowhere there that can be seen: nearer the middle
            for (uint n = 0; n < 60; n++) {
                const float z = from + span * (.05f + .9f * u01(hashu(seed + 1900u + 70u * (uint)f + n))), x = W.xc(z) + (float)((int)(n % 5) - 2) * 2.2f;
                spots.push_back(v3(x, W.H(x, z) + 3.f, z));
            }
            int got = -1;
            for (float sight : {60.f, 40.f, 25.f})
                for (size_t i = 0; got < 0 && i < spots.size(); i++)
                    if (letterClear(W, spots[i], sight))
                        got = (int)i;
            letters.push_back(spots[got < 0 ? spots.size() - 1 : (size_t)got]);
        }
        if (CO.open) // it has cairns of its own to find
            return planOpen(W);
        // the hidden thing: further out than the snowmen mostly stand, somewhere in the middle of the run
        for (uint t = 0; t < 200 && secretKind < 0; t++) {
            const float z = Z_FINISH * (.30f + .55f * rnd(1500u + 3u * t));
            const float d = W.hw(z) + 7.f + 6.f * rnd(1501u + 3u * t), x = W.xc(z) + (rnd(1502u + 3u * t) < .5f ? -d : d);
            bool near_ = false;
            for (const Snowman& m : men)
                near_ |= std::fabs(m.p.z - z) < 25;
            if (near_ || !snowSpotOK(W, x, z))
                continue;
            secret = v3(x, W.H(x, z), z);
            secretKind = (int)(hashu(seed + 77u) % 4u);
        }
    }

    // ---- the list
    auto add = [&](GoalKind k, const std::string& text, float need, int at = -1) { list.push_back({k, text, need, at}); };
    const size_t want = (size_t)goalsOffered(CO.mode);
    int spot = -1; // the named drop, or else the biggest kicker, for a trick over a named place
    std::string spotName;
    float high = 0;
    for (size_t i = 0; i < DROPS.size(); i++)
        if (DROPS[i].d > high)
            high = DROPS[i].d, spot = (int)i, spotName = dropName((int)i);
    if (spot < 0)
        for (size_t i = 0; i < KICKS.size(); i++)
            if (KICKS[i].h > high)
                high = KICKS[i].h, spot = 100 + (int)i, spotName = "the big kicker";

    // collected over many runs: the snowmen, then what this mountain is made of, then what can be done on any
    if (!men.empty())
        add(GOAL_SNOWMEN, men.size() == 5 ? std::string("Smash the five snowmen") : fmtText("Smash the %s snowmen", COUNT_WORD[std::min<size_t>(men.size(), 5)]),
            (float)men.size());
    if (!pipe) {
        const size_t collect = air ? 1 : 3; // the snowmen and two more
        if (nReach >= 3 && list.size() < collect)
            add(GOAL_RAILS, nReach > NRAILASK ? fmtText("Grind %d of the %d rails", NRAILASK, nReach) : std::string("Grind every rail"),
                (float)std::min(nReach, NRAILASK));
        if (DROPS.size() >= 2 && list.size() < collect)
            add(GOAL_DROPS, "Jump and land every named drop", (float)std::min<size_t>(DROPS.size(), 32));
        if (KICKS.size() >= 3 && list.size() < collect)
            add(GOAL_KICKERS, "Land a trick off every kicker", (float)std::min<size_t>(KICKS.size(), 32));
        const bool field = CO.mode == MODE_RACE || CO.mode == MODE_PARK, posts = NGATE >= 8;
        const bool riders = rnd(901) < .5f;
        for (int i = 0; i < 2; i++) {
            if (list.size() >= collect)
                break;
            if ((i == 0) == riders) {
                if (field)
                    add(GOAL_RIVALS, "Put 5 rivals down", 5);
            } else if (posts) {
                const int n = std::clamp(5 * (int)std::lround(NGATE * .5f / 5), 10, 40);
                add(GOAL_FLAGS, fmtText("Flatten %d flags", n), (float)n);
            }
        }
    }
    // score marks, set by tune(): three, or the top two where there are races to ask about
    const bool racesHere = CO.mode == MODE_RACE || CO.mode == MODE_PARK;
    if (!racesHere)
        add(GOAL_SCORE, "Tidy score", 5000, 0);
    add(GOAL_SCORE, "Loud score", 12000, 1);
    add(GOAL_SCORE, "Unreal score", 25000, 2);
    if (racesHere) {
        add(GOAL_TOP3, std::string("Top 3: ") + raceName(CO.id) + ", Quick or better", 3);
        add(GOAL_WIN, std::string("Win: ") + raceName(CO.id) + ", Quick or better", 1);
    }
    // and the odd ones
    const int combo = lv >= 2 ? 4 : 3;
    const int deg = std::min(TRICK_DEG[std::min(3, lv + (park ? 1 : 0))], 1080);
    auto addSpot = [&] {
        if (pipe || spot < 0)
            add(GOAL_SPOT, fmtText("Land a %d", deg), (float)deg);
        else
            add(GOAL_SPOT, fmtText("Land a %d off %s", deg, spotName.c_str()), (float)deg, spot);
    };
    auto addCombo = [&] { add(GOAL_COMBO, fmtText("Link %d tricks in a row", combo), (float)combo); };
    auto addSpeed = [&] {
        const float base[4] = {105, 130, 145, 160};
        add(GOAL_SPEED, "", base[lv] / 3.6f);
    };
    auto addClean = [&] { add(GOAL_CLEAN, "Finish with three tricks and no falls", 3); };
    auto addAir = [&] { add(GOAL_AIR, "", 2.5f + .5f * (float)lv); };
    auto addGrind = [&] {
        const float secs[4] = {4, 5, 6, 7};
        add(GOAL_GRIND, "", secs[lv]);
    };
    if (pipe) {
        addSpot(), addCombo(), addAir(), addClean();
    } else if (air) {
        addSpot(), addAir(), addClean(), addSpeed();
    } else {
        if (!letters.empty())
            add(GOAL_LETTERS, fmtText("Spell %s in one run", LETTER_WORD), (float)NLETTER);
        if (secretKind >= 0)
            add(GOAL_SECRET, fmtText("Find the %s", SECRET_NAME[secretKind]), 1);
        std::vector<std::function<void()>> odd = {addSpot, addCombo, addSpeed, addClean};
        if (longest >= 10 && nReach > 0)
            odd.push_back(addGrind);
        const size_t first = (size_t)(rnd(902) * (float)odd.size()) % odd.size();
        for (size_t i = 0; i < odd.size() && list.size() < want; i++)
            odd[(first + i) % odd.size()]();
        if (list.size() < want)
            addAir();
    }
    if (list.size() > want)
        list.resize(want);
}

// The list of an open mountain: what is out there to be found, rather than what can be scored
inline void Goals::planOpen(const World&) {
    const std::vector<const Course*> all = legs.empty() ? std::vector<const Course*>{&CO} : legs;
    const OpenTotals t = openTotals(all);
    auto add = [&](GoalKind k, const std::string& text, float need) { list.push_back({k, text, need, -1}); };
    add(GOAL_SNOWMEN, "Smash the five snowmen", all.size() > 1 ? 5.f : (float)men.size());
    add(GOAL_LETTERS, fmtText("Spell %s in one run", LETTER_WORD), (float)NLETTER);
    if (t.places)
        add(GOAL_PLACES, "Find every named place", (float)t.places);
    if (t.cairns)
        add(GOAL_CAIRNS, "Find every hidden cairn", (float)t.cairns);
    if (t.runs)
        add(GOAL_RUNS, "Ride every named run", (float)t.runs);
    if (t.gorge)
        add(GOAL_LEAP, "Jump the gorge", 1);
    if (t.trap) {
        const float kmh = TRAP_MARK[std::clamp(levelIndex(), 0, 3)];
        add(GOAL_TRAP, fmtText("%.0f km/h through a speed trap", kmh), kmh / 3.6f);
    }
    if (t.race) {
        add(GOAL_TOP3, std::string("Top 3: ") + raceName(CO.id) + ", Quick or better", 3);
        add(GOAL_WIN, std::string("Win: ") + raceName(CO.id) + ", Quick or better", 1);
    }
}

// Where he has got to on an open mountain
inline void Goals::roam(const Sim& s) {
    if (s.featureNow >= 0 && s.featureNow < 32 && !((places >> s.featureNow) & 1u))
        places |= 1u << s.featureNow, dirty = true;
    if (s.secretNow >= 0 && s.secretNow < 32 && !((cairns >> s.secretNow) & 1u))
        cairns |= 1u << s.secretNow, dirty = true;
    if (s.leapt > 0)
        credit(GOAL_LEAP);
    if (s.trapNow > fastest)
        fastest = s.trapNow, dirty = true;
    const float on = s.p.z - lastZ;
    lastZ = s.p.z;
    float d, half;
    const int r = s.phase == RIDE && on > 0 && on < 2 ? s.W->open.run(s.p.x, s.p.z, d, half) : -1;
    if (r < 0 || r >= 32 || std::fabs(d) > half + 2 || ((ridden >> r) & 1u))
        return;
    const auto& w = s.W->open.ways[(size_t)r];
    if ((cover[r] += on) >= .6f * (w.z1 - w.z0)) { // most of it in one go
        ridden |= 1u << r;
        dirty = true;
        if (open(GOAL_RUNS))
            news = fmtText("%s: run %d of %d", w.name.c_str(), riddenElse + countBits(ridden, 32), (int)list[(size_t)find(GOAL_RUNS)].need);
    }
}

inline void Goals::tune(World& W) {
    float fast = 0, up = 0, most = 0, idleFast = 0, idleUp = 0, at = 0;
    long tidy = 0, wild = 0, idle = 0;
    if (CO.open) // nothing on an open mountain's list is measured by riding it
        return;
    float did[5][3] = {};
    long made[5] = {};
    // as the machine rides; tucked all the way; tucked, with its tricks; with flips; and nobody touching anything
    par(5, [&](int way) {
        Goals g = *this;
        g.done = 0;
        g.onGoal = nullptr;
        Sim s;
        s.rival = s.deep = true;
        s.play = PLAY_SCORE;
        s.reset(&W);
        s.start();
        g.begin(s);
        for (Goal& q : g.list)
            q.need = 1e9f; // measured, not won
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            Input in;
            if (way < 4) {
                in = autopilot(s, way != 1, 0, way == 3);
                if (way == 1 || way == 2)
                    in.up = in.jump && s.air ? 0.f : 1.f;
            }
            s.step(in);
            s.stamps.clear();
            g.step(s);
        }
        did[way][0] = s.maxSpeed, did[way][1] = s.longestAir, did[way][2] = g.spotAir;
        made[way] = s.score;
    });
    for (int way = 0; way < 3; way++)
        fast = mx(fast, did[way][0]), up = mx(up, did[way][1]), most = mx(most, did[way][2]);
    tidy = std::max(made[0], made[2]), wild = made[3];
    idle = made[4], idleFast = did[4][0], idleUp = did[4][1];
    at = most;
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
    // marks nobody gets by sitting still
    const auto round500 = [](double v) { return (long)(std::lround(v / 500) * 500); };
    const long one = std::max(round500(mx((float)tidy * .5f, (float)idle * 1.4f)), round500(idle) + 1000);
    const long two = std::max(round500((float)tidy * .95f), one + 1000);
    const long three = std::max(round500(mx((float)wild, (float)tidy * 1.3f)), two + 1000);
    for (Goal& q : list) {
        if (q.kind == GOAL_SCORE) {
            static const char* const MARK_NAME[3] = {"Tidy", "Loud", "Unreal"};
            const long pts = q.at == 0 ? one : q.at == 1 ? two : three;
            q.need = (float)pts;
            q.text = fmtText("%s score: %s", MARK_NAME[std::clamp(q.at, 0, 2)], Sim::commas(pts).c_str());
        } else if (q.kind == GOAL_SPEED) {
            const float kmh = 5 * std::floor(mx(fast * 3.6f * .93f, idleFast * 3.6f + 8) / 5);
            q.need = kmh / 3.6f;
            q.text = fmtText("Reach %d km/h", (int)kmh);
        } else if (q.kind == GOAL_AIR) {
            q.need = mx(mn(q.need, mx(.8f, .1f * std::floor(up * 9.4f))), .1f * std::ceil(idleUp * 10 + 2));
            q.text = fmtText("Get %g seconds of air", std::round(q.need * 10) / 10);
        } else if (q.kind == GOAL_SPOT) {
            const float t = q.at >= 0 && at > .6f ? at : up;
            const int halves = std::max(2, (int)((t - .35f) * 6.6f / PI)); // half turns there is time for
            const int deg = std::min((int)q.need, std::max(360, halves * 180));
            const std::string where = q.text.find(" off ") == std::string::npos ? "" : q.text.substr(q.text.find(" off "));
            q.need = (float)deg;
            q.text = fmtText("Land a %d", deg) + where;
        } else if (q.kind == GOAL_GRIND) {
            q.need = mn(q.need, mx(1.5f, std::floor(line / 17 * 2) / 2));
            q.text = fmtText("Grind for %g seconds in one go", q.need);
        }
    }
}
inline void Goals::begin(const Sim& s, bool everything, int rivalsDown) {
    full = everything;
    fly = 0;
    wasAir = s.air;
    spelled = 0;
    wordNow = wordPaid = false;
    wordAge = 99;
    spotDeg = spotAir = 0;
    tricks0 = s.tricks;
    runTricks0 = realTricks(s);
    crash0 = s.crashes;
    respawn0 = s.respawns;
    lastZ = s.p.z;
    lettersElse = 0;
    lettersWere = 0;
    for (float& c : cover)
        c = 0;
    flags0 = s.flags;
    floors0 = rivalsDown;
    floored = 0;
    for (int& n : added)
        n = 0;
    smashed = -1;
    news.clear();
    doneAtStart = done;
}

// A flight, from take-off to 0.35 s after touching down: which drop or kicker it left by, and what was landed out of it
inline void Goals::flight(const Sim& s) {
    const bool off = s.air && !wasAir;
    wasAir = s.air;
    if (s.respawns != respawn0) // put back on the line: nothing was landed
        fly = 0, respawn0 = s.respawns;
    auto judge = [&] {
        fly = 0;
        if (s.tumbleT > 0 || s.crashes != falls0 || flew < .3f)
            return;
        bool trick = false;
        int deg = 0;
        for (const auto& kv : s.done) {
            const auto was = done0.find(kv.first);
            if (kv.second > (was == done0.end() ? 0 : was->second) && airTrick(kv.first))
                trick = true, deg = std::max(deg, spinNamed(kv.first));
        }
        const int q = find(GOAL_SPOT);
        const bool there = q >= 0 && (list[(size_t)q].at < 0 || (list[(size_t)q].at >= 100 ? offKick == list[(size_t)q].at - 100 : offDrop == list[(size_t)q].at));
        if (there) {
            spotDeg = mx(spotDeg, (float)deg);
            spotAir = mx(spotAir, flew);
        }
        if (!full)
            return;
        if (offDrop >= 0 && offDrop < 32 && jumped && !((drops >> offDrop) & 1u)) {
            drops |= 1u << offDrop;
            added[2]++;
            dirty = true;
            if (open(GOAL_DROPS))
                news = fmtText("Drop %d of %d", countBits(drops, DROPS.size()), (int)DROPS.size());
        }
        if (offKick >= 0 && offKick < 32 && trick && !((kicks >> offKick) & 1u)) {
            kicks |= 1u << offKick;
            added[3]++;
            dirty = true;
            if (open(GOAL_KICKERS))
                news = fmtText("Kicker %d of %d", countBits(kicks, KICKS.size()), (int)KICKS.size());
        }
    };
    if (off) {
        if (fly == 2) // off again before the last was judged: it was ridden out well enough to jump
            judge();
        fly = 1;
        offDrop = offKick = -1;
        for (size_t i = 0; i < DROPS.size(); i++)
            if (s.p.z > DROPS[i].z - 14 && s.p.z < DROPS[i].z + 12)
                offDrop = (int)i;
        for (size_t i = 0; i < KICKS.size(); i++)
            if (std::fabs(s.p.z - KICKS[i].z) < 5 && std::fabs(s.p.x - (s.W->xc(KICKS[i].z) + KICKS[i].dx)) < KICKS[i].hw + 1.2f)
                offKick = (int)i;
        done0 = s.done;
        falls0 = s.crashes;
        jumped = false;
        flew = 0;
    }
    if (fly == 1) {
        jumped |= s.popped;
        flew = mx(flew, s.airT);
        if (!s.air)
            fly = 2, wait = 0;
    } else if (fly == 2) {
        wait += Sim::DT;
        if (wait >= .35f || s.phase != RIDE)
            judge();
    }
}

inline bool Goals::collected(size_t g) const {
    const Goal& q = list[g];
    switch (q.kind) {
    case GOAL_SNOWMEN: return menElse + countBits(found, men.size()) >= (int)q.need;
    case GOAL_PLACES: return placesElse + countBits(places, 32) >= (int)q.need;
    case GOAL_CAIRNS: return cairnsElse + countBits(cairns, 32) >= (int)q.need;
    case GOAL_RUNS: return riddenElse + countBits(ridden, 32) >= (int)q.need;
    case GOAL_TRAP: return fastest >= q.need;
    case GOAL_RAILS: return q.need > 0 && railCount(rails, reachable) >= (int)q.need;
    case GOAL_DROPS: return countBits(drops, DROPS.size()) >= (int)q.need;
    case GOAL_KICKERS: return countBits(kicks, KICKS.size()) >= (int)q.need;
    case GOAL_FLAGS: return flags >= (int)q.need;
    case GOAL_RIVALS: return rivals >= (int)q.need;
    default: return false;
    }
}
inline bool Goals::achieved(size_t g, const Sim& s) const {
    const Goal& q = list[g];
    if (!full && q.kind != GOAL_FLAGS && q.kind != GOAL_RIVALS && q.kind != GOAL_SPEED)
        return false;
    switch (q.kind) {
    case GOAL_GRIND: return std::max(s.longestGrind, s.grind >= 0 ? s.grindT : 0.f) >= q.need;
    case GOAL_SPEED: return s.maxSpeed >= q.need;
    case GOAL_CLEAN: return s.phase == DONE && !s.out && s.crashes == 0 && s.respawns == 0 && realTricks(s) - runTricks0 >= (int)q.need;
    case GOAL_AIR: return std::max(s.longestAir, s.air ? s.airT : 0.f) >= q.need;
    case GOAL_SCORE: return s.play == PLAY_SCORE && (float)s.score >= q.need;
    case GOAL_SPOT: return spotDeg >= q.need;
    case GOAL_COMBO: return s.bestChain >= (int)q.need;
    case GOAL_LETTERS: return lettersElse + countBits(spelled, NLETTER) >= NLETTER;
    default: return collected(g);
    }
}

inline int Goals::step(const Sim& s, int rivalsDown) {
    smashed = -1;
    news.clear();
    wordNow = false;
    wordAge = mn(99.f, wordAge + Sim::DT);
    if (full && s.phase == RIDE) {
        for (size_t i = 0; i < men.size(); i++) { // ridden into: within 1.6 m across, and at his height
            const Snowman& m = men[i];
            if (!((found >> i) & 1u) && std::hypot(s.p.x - m.p.x, s.p.z - m.p.z) < 1.6f && std::fabs(s.p.y - m.p.y) < 2.5f) {
                found |= 1u << i;
                smashed = (int)i;
                added[0]++;
                dirty = true;
                news = fmtText("Snowman %d of %d", menElse + countBits(found, men.size()), (int)list[(size_t)std::max(0, find(GOAL_SNOWMEN))].need);
            }
        }
        { // there to be had every run, done or not
            for (int i = 0; i < (int)letters.size(); i++) {
                const V3 l = letters[(size_t)i];
                if (!((spelled >> i) & 1u) && std::hypot(s.p.x - l.x, s.p.z - l.z) < 1.9f && std::fabs(s.p.y + 1 - l.y) < 2.4f) {
                    spelled |= 1u << i;
                    news = fmtText("%c   %d of %d", LETTER_WORD[letterFirst + i], lettersElse + countBits(spelled, NLETTER), NLETTER);
                }
            }
        }
        if (!wordPaid && lettersElse + countBits(spelled, NLETTER) >= NLETTER)
            wordNow = wordPaid = true, wordAge = 0;
        if (open(GOAL_SECRET) && std::hypot(s.p.x - secret.x, s.p.z - secret.z) < 2.f && std::fabs(s.p.y - secret.y) < 2.5f)
            credit(GOAL_SECRET); // told below, as it is done
        if (s.grind >= 0 && s.grindT > .25f && !railIn(rails, (size_t)s.grind)) {
            railAdd(rails, (size_t)s.grind);
            added[1]++;
            dirty = true;
            if (open(GOAL_RAILS))
                news = fmtText("Rail %d of %d", std::min(railCount(rails, reachable), (int)list[(size_t)find(GOAL_RAILS)].need), (int)list[(size_t)find(GOAL_RAILS)].need);
        }
    }
    if (s.flags > flags0) {
        flags += s.flags - flags0;
        added[4] += s.flags - flags0;
        flags0 = s.flags;
        const int g = find(GOAL_FLAGS);
        if (g >= 0 && !((done >> g) & 1u)) {
            dirty = true;
            if (flags % 5 == 0)
                news = fmtText("Flag %d of %d", flags, (int)list[(size_t)g].need);
        }
    }
    if (rivalsDown > floors0) {
        const int n = rivalsDown - floors0;
        floors0 = rivalsDown;
        rivals += n;
        floored += n;
        const int g = find(GOAL_RIVALS);
        if (g >= 0 && !((done >> g) & 1u)) {
            dirty = true;
            news = fmtText("Rival down %d of %d", std::min(rivals, (int)list[(size_t)g].need), (int)list[(size_t)g].need);
        }
    }
    flight(s);
    if (CO.open)
        roam(s);
    int first = -1;
    const int sec = find(GOAL_SECRET);
    for (size_t g = 0; g < list.size(); g++) {
        const uint bit = 1u << g;
        if ((done & bit) || !achieved(g, s))
            continue;
        finish(g);
        if (first < 0)
            first = (int)g;
    }
    if (first < 0 && sec >= 0 && ((done >> sec) & 1u) && !((doneAtStart >> sec) & 1u)) {
        doneAtStart |= 1u << sec;
        first = sec;
    }
    return first;
}

inline std::string Goals::count(int i) const {
    const Goal& q = list[(size_t)i];
    int have = -1;
    switch (q.kind) {
    case GOAL_SNOWMEN: have = menElse + countBits(found, men.size()); break;
    case GOAL_PLACES: have = placesElse + countBits(places, 32); break;
    case GOAL_CAIRNS: have = cairnsElse + countBits(cairns, 32); break;
    case GOAL_RUNS: have = riddenElse + countBits(ridden, 32); break;
    case GOAL_RAILS: have = railCount(rails, reachable); break;
    case GOAL_DROPS: have = countBits(drops, DROPS.size()); break;
    case GOAL_KICKERS: have = countBits(kicks, KICKS.size()); break;
    case GOAL_FLAGS: have = flags; break;
    case GOAL_RIVALS: have = rivals; break;
    case GOAL_LETTERS: have = lettersElse + countBits(spelled, NLETTER); break;
    default: break;
    }
    if (have < 0)
        return "";
    const int need = (int)q.need;
    return fmtText("%d of %d", (done >> i) & 1u ? need : std::min(have, need), need);
}
inline float Goals::progress(int i, const Sim& s) const {
    const Goal& q = list[(size_t)i];
    if ((done >> i) & 1u)
        return 1;
    float v = 0;
    switch (q.kind) {
    case GOAL_SNOWMEN: v = (float)(menElse + countBits(found, men.size())); break;
    case GOAL_PLACES: v = (float)(placesElse + countBits(places, 32)); break;
    case GOAL_CAIRNS: v = (float)(cairnsElse + countBits(cairns, 32)); break;
    case GOAL_RUNS: v = (float)(riddenElse + countBits(ridden, 32)); break;
    case GOAL_TRAP: v = fastest; break;
    case GOAL_RAILS: v = (float)railCount(rails, reachable); break;
    case GOAL_DROPS: v = (float)countBits(drops, DROPS.size()); break;
    case GOAL_KICKERS: v = (float)countBits(kicks, KICKS.size()); break;
    case GOAL_FLAGS: v = (float)flags; break;
    case GOAL_RIVALS: v = (float)rivals; break;
    case GOAL_LETTERS: v = (float)(lettersElse + countBits(spelled, NLETTER)); break;
    case GOAL_GRIND: v = std::max(s.longestGrind, s.grind >= 0 ? s.grindT : 0.f); break;
    case GOAL_SPEED: v = s.maxSpeed; break;
    case GOAL_AIR: v = std::max(s.longestAir, s.air ? s.airT : 0.f); break;
    case GOAL_SCORE: v = (float)s.score; break;
    case GOAL_SPOT: v = spotDeg; break;
    case GOAL_COMBO: v = (float)s.bestChain; break;
    case GOAL_CLEAN: return (s.crashes + s.respawns) ? 0.f : std::min(.99f, s.p.z / Z_FINISH);
    default: break;
    }
    return std::min(1.f, v / std::max(q.need, 1e-3f));
}
// ---------------------------------------------------------------- the snowmen themselves: three balls, coal, a carrot, sticks and a scarf
// Each thing is a run of vertices, in parts, so that it can be hidden or thrown about later (Goals::show)
// The parts of each, in order: the foot, the two balls above it, the coal, then the things that come off whole (arm, arm,
// carrot, scarf, hat) and the lumps he breaks into, which wait inside him
static const int SM_BALLS = 1, SM_WHOLE = 4, SM_LUMPS = 9, NLUMP = 30;
static void buildSnowmen(Mesh& m, const World& W, std::vector<std::vector<uint32_t>>& things, uint32_t base) {
    for (const F4& q : W.men) {
        things.push_back({});
        auto part = [&] { things.back().push_back((uint32_t)m.v.size() - base); };
        const V3 at = v3(q.x, q.y, q.z), f = headOf(q.w), r = rightOf(q.w);
        const uint h = hashu((uint)(int)(q.x * 97) ^ hashu((uint)(int)(q.z * 31)));
        const float big = .88f + .30f * u01(h);
        auto round = [&](V3 c, float R, int mat, float var, V3 squash, int nu, int nv, float rough) {
            std::vector<V3> p((size_t)nu * nv), sp((size_t)nu, c);
            for (int i = 0; i < nu; i++)
                for (int j = 0; j < nv; j++) {
                    const float a = PI * lrp(.02f, .98f, (float)i / (nu - 1)), b = 2 * PI * j / nv;
                    const V3 d = v3(std::sin(a) * std::cos(b), std::cos(a), std::sin(a) * std::sin(b));
                    const float k = R * (1 + rough * vnc(d * 2.2f + c, h) + rough * .33f * vnc(d * 7.f, h + 1));
                    p[(size_t)i * nv + j] = c + v3(d.x * k * squash.x, d.y * k * squash.y, d.z * k * squash.z);
                }
            const size_t first = m.v.size();
            sheet(m, p, sp, nu, nv, mat, var, 1, .7f);
            if (mat == M_SNOW) // lit as the smooth ball it is packed from, whatever its lumps do
                for (size_t k = 0; k < p.size(); k++) {
                    const V3 d = p[k] - c;
                    m.v[first + k].n = oct(norm(v3(d.x / (squash.x * squash.x), d.y / (squash.y * squash.y), d.z / (squash.z * squash.z))));
                }
        };
        auto ball = [&](V3 c, float R, int mat, float var, V3 squash = v3(1, 1, 1)) {
            const bool snow = mat == M_SNOW;
            round(c, R, mat, var, squash, snow ? 22 : 9, snow ? 40 : 14, snow ? .045f : 0.f);
        };
        auto stick = [&](V3 a, V3 b, float ra, float rb, int mat, float var) { tube(m, {a, (a + b) * .5f, b}, {ra, (ra + rb) * .5f, rb}, 6, mat, var, 0, 1); };
        const float P = 255.f;
        const V3 low = at + UP * (.34f * big), mid = at + UP * (.90f * big), head = at + UP * (1.33f * big);
        part(); // the foot
        ball(low, .48f * big, M_SNOW, 0, v3(1, .86f, 1));
        part();
        ball(mid, .34f * big, M_SNOW, 0, v3(1, .92f, 1));
        part();
        ball(head, .235f * big, M_SNOW, 0);
        part(); // coal: eyes and buttons
        for (int s = -1; s <= 1; s += 2)
            ball(head + f * (.205f * big) + r * (s * .075f * big) + UP * (.055f * big), .026f * big, M_PAINT, 12 / P);
        for (int i = 0; i < 3; i++)
            ball(mid + f * (.325f * big) + UP * ((.13f - .13f * i) * big), .022f * big, M_PAINT, 12 / P);
        for (int s = -1; s <= 1; s += 2) {
            part(); // an arm
            const V3 sh = mid + r * (s * .30f * big) + UP * (.08f * big), hand = sh + r * (s * .46f) + UP * (.26f + .16f * u01(h + (uint)(s + 3))) + f * .08f;
            stick(sh, hand, .017f, .010f, M_PAINT, 15 / P);
            stick(hand - (hand - sh) * .25f, hand + UP * .10f - r * (s * .05f), .009f, .005f, M_PAINT, 15 / P);
        }
        part(); // the carrot
        stick(head + f * (.21f * big), head + f * (.42f * big) - UP * .015f, .032f * big, .006f, M_PAINT, 4 / P);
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
        part();
        tube(m, loop, loopR, 7, M_PAINT, wool / P, 0, 1);
        tube(m, tail, tailR, 6, M_PAINT, wool / P, 0, 1);
        part(); // the hat
        if (h & 1u) { // half of them have a hat
            ball(head + UP * (.185f * big), .225f * big, M_PAINT, 13 / P, v3(1, .10f, 1));
            stick(head + UP * (.18f * big), head + UP * (.42f * big), .150f * big, .150f * big, M_PAINT, 13 / P);
            ball(head + UP * (.42f * big), .150f * big, M_PAINT, 13 / P, v3(1, .12f, 1));
        } else
            ball(head + UP * (.13f * big), .215f * big, M_PAINT, ((wool + 3) & 7) / P, v3(1, .72f, 1));
        for (int i = 0; i < NLUMP; i++) { // ragged lumps, each well inside the ball it comes out of
            part();
            const V3 c = i % 5 < 2 ? low : i % 5 < 4 ? mid : head;
            const float R = (i % 5 < 2 ? .48f : i % 5 < 4 ? .34f : .235f) * big;
            const uint k = hashu(h + 101u * (uint)i);
            const V3 d = norm(v3(u01(k) - .5f, u01(hashu(k + 1)) - .5f, u01(hashu(k + 2)) - .5f));
            round(c + d * (R * .42f), mn(.16f, R * .36f) * (.6f + .6f * u01(hashu(k + 3))), M_SNOW, 0, v3(1, .8f, 1), 10, 16, .24f);
        }
        part(); // the end
    }
}

// FROST, the hidden thing and a marker over each rail, in that order after the snowmen
static void buildExtras(Mesh& m, const World& W, const Goals& g, std::vector<std::vector<uint32_t>>& things, uint32_t base) {
    const float P = 255.f;
    auto begin = [&] { things.push_back({(uint32_t)m.v.size() - base}); };
    auto end = [&] { things.back().push_back((uint32_t)m.v.size() - base); };
    auto line = [&](std::vector<V3> c, float r, int var) {
        for (size_t i = 0; i + 1 < c.size(); i++)
            tube(m, {c[i], (c[i] + c[i + 1]) * .5f, c[i + 1]}, {r, r, r}, 8, M_PAINT, var / P, 0, 1);
    };
    // a hot orange letter on a black plaque with a pink rim, and a thin broken column of light above
    for (size_t i = 0; i < g.letters.size(); i++) {
        const V3 at = g.letters[i];
        const float yaw = W.spineYaw(at.z); // the way he comes: across is his right, so that it reads
        const V3 r = rightOf(yaw), on = headOf(yaw);
        auto q = [&](float x, float y) { return at + r * ((x - .5f) * 1.7f) + UP * ((y - .5f) * 2.7f); };
        static const float STROKE[5][12][2] = {
            {{0, 0}, {0, 1}, {1, 1}, {-1, -1}, {0, .5f}, {.75f, .5f}},                                                   // F
            {{0, 0}, {0, 1}, {1, 1}, {1, .5f}, {0, .5f}, {-1, -1}, {.4f, .5f}, {1, 0}},                                   // R
            {{0, 0}, {0, 1}, {1, 1}, {1, 0}, {0, 0}},                                                                     // O
            {{1, 1}, {0, 1}, {0, .5f}, {1, .5f}, {1, 0}, {0, 0}},                                                         // S
            {{0, 1}, {1, 1}, {-1, -1}, {.5f, 1}, {.5f, 0}},                                                               // T
        };
        static const int LEN[5] = {6, 8, 5, 6, 5};
        const int letter = g.letterFirst + (int)i;
        begin();
        { // the plaque, closed on both sides
            const float depth[6] = {.24f, .24f, .24f, .40f, .40f, .40f}, wide[6] = {.02f, .6f, 1, 1, .6f, .02f};
            const int nv = 40;
            std::vector<V3> p(6 * nv), sp(6);
            for (int k = 0; k < 6; k++) {
                sp[(size_t)k] = at + on * .32f;
                for (int j = 0; j < nv; j++) {
                    const float b = 2 * PI * j / nv;
                    p[(size_t)(k * nv + j)] = at + on * depth[k] + r * (std::cos(b) * 1.35f * wide[k]) + UP * (std::sin(b) * 1.85f * wide[k]);
                }
            }
            sheet(m, p, sp, 6, nv, M_PAINT, 12 / P, 1, 1);
        }
        std::vector<V3> rim;
        for (int j = 0; j <= 40; j++) {
            const float b = 2 * PI * j / 40;
            rim.push_back(at + on * .24f + r * (std::cos(b) * 1.38f) + UP * (std::sin(b) * 1.88f));
        }
        line(rim, .085f, 32);
        std::vector<V3> run;
        for (int k = 0; k <= LEN[letter]; k++) {
            if (k == LEN[letter] || STROKE[letter][k][0] < 0) { // pen up
                line(run, .20f, 31);
                run.clear();
            } else
                run.push_back(q(STROKE[letter][k][0], STROKE[letter][k][1]));
        }
        for (int k = 0; k < 9; k++) { // thinner and shorter as it goes up
            const V3 foot = at + UP * (2.15f + .85f * k);
            const float thick = .085f - .008f * k;
            tube(m, {foot, foot + UP * (.30f - .018f * k), foot + UP * (.60f - .036f * k)}, {.01f, thick, .01f}, 6, M_PAINT, 32 / P, 0, 1);
        }
        end();
    }
    if (g.secretKind >= 0) {
        const V3 at = g.secret;
        begin();
        const V3 x = v3(1, 0, 0), z = v3(0, 0, 1);
        if (g.secretKind == 0) { // a sledge: two runners, and boards across them
            for (int s = -1; s <= 1; s += 2)
                line({at + x * (s * .28f) - z * .55f + UP * .06f, at + x * (s * .28f) + z * .45f + UP * .06f, at + x * (s * .28f) + z * .68f + UP * .30f}, .035f, 15);
            for (int k = 0; k < 4; k++)
                line({at - x * .34f + z * (-.45f + .24f * k) + UP * .24f, at + x * .34f + z * (-.45f + .24f * k) + UP * .24f}, .06f, 1);
        } else if (g.secretKind == 1) { // a flask, stood in the snow
            line({at + UP * .02f, at + UP * .42f}, .13f, 1);
            line({at + UP * .42f, at + UP * .56f}, .065f, 12);
        } else if (g.secretKind == 2) { // a bell on its post
            line({at, at + UP * .95f, at + UP * .95f + x * .34f}, .04f, 15);
            tube(m, {at + x * .34f + UP * .9f, at + x * .34f + UP * .74f, at + x * .34f + UP * .58f}, {.04f, .12f, .19f}, 9, M_PAINT, 6 / P, 0, 1);
        } else { // goggles hung on a ski pole
            line({at, at + UP * 1.05f}, .025f, 12);
            for (int s = -1; s <= 1; s += 2) {
                std::vector<V3> ring;
                for (int k = 0; k <= 10; k++)
                    ring.push_back(at + UP * (1.02f + .09f * std::sin(2 * PI * k / 10)) + x * (s * .14f + .12f * std::cos(2 * PI * k / 10)));
                line(ring, .03f, 6);
            }
        }
        end();
    }
    for (const World::Rail& q : W.rails) { // a small diamond over where each one starts
        const float s = mn(1.2f, q.L * .3f);
        const V3 at = v3(q.a.x + q.d.x * s, q.top(s) + 1.35f, q.a.z + q.d.z * s);
        begin();
        tube(m, {at - UP * .22f, at, at + UP * .22f}, {.005f, .13f, .005f}, 4, M_PAINT, 28 / P, 0, 1);
        end();
    }
}
static uint32_t gThingsSerial = 0;
static const bool snowmenReady = [] {
    hideThings = [](World& W) {
        Goals g;
        g.plan(W);
        W.men.clear();
        for (auto& q : g.men)
            W.men.push_back(f4(q.p, q.yaw));
    };
    buildThings = [](Mesh& m, const World& W) {
        Goals g;
        g.plan(W);
        const uint32_t base = (uint32_t)m.v.size();
        W.thingParts.clear();
        buildSnowmen(m, W, W.thingParts, base);
        buildExtras(m, W, g, W.thingParts, base);
        W.thingsAt = base;
        W.thingsBuilt.assign(m.v.begin() + base, m.v.end());
        W.things = W.thingsBuilt;
        W.thingsSerial = 0;
    };
    return true;
}();

// Rewrites only what has changed, and says which stretch of it that was (W.thingsFrom, W.thingsTo)
inline void Goals::show(const World& W, float dt, bool spell, bool marks) {
    const size_t nm = men.size(), nl = letters.size(), ns = secretKind >= 0 ? 1 : 0;
    if (W.thingParts.size() != nm + nl + ns + W.rails.size())
        return; // nothing built, or built for another mountain
    const bool whole = !wrote || !W.thingsSerial;
    bool touched = false;
    auto touch = [&](uint32_t from, uint32_t to) {
        W.thingsFrom = std::min(W.thingsFrom, from);
        W.thingsTo = std::max(W.thingsTo, to);
        touched = true;
    };
    auto put = [](MV& v, V3 p) { v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z; };
    auto was = [&](uint32_t v) { return v3(W.thingsBuilt[v].p[0], W.thingsBuilt[v].p[1], W.thingsBuilt[v].p[2]); };
    // a thing as built, or out of sight under the snow
    auto set = [&](size_t thing, bool hidden, V3 under) {
        const auto& t = W.thingParts[thing];
        for (uint32_t v = t.front(); v < t.back(); v++) {
            W.things[v] = W.thingsBuilt[v];
            if (hidden)
                put(W.things[v], under - UP * 3.f);
        }
        touch(t.front(), t.back());
    };
    for (size_t i = 0; i < nm; i++) {
        const bool smashedNow = (found >> i) & 1u, moving = since[i] >= 0 && since[i] < 3.2f;
        if (moving)
            since[i] += dt;
        if (!whole && !(moving && dt > 0) && smashedNow == (((shownFound >> i) & 1u) != 0))
            continue;
        set(i, false, men[i].p);
        if (smashedNow)
            broken(W, i);
    }
    turn += dt;
    const uint hideL = spell ? spelled : 31u;
    for (size_t i = 0; i < nl; i++) {
        const bool hidden = (hideL >> i) & 1u;
        if (!whole && hidden == (((shownLetters >> i) & 1u) != 0) && (hidden || dt <= 0))
            continue;
        set(nm + i, hidden, letters[i]);
        if (hidden)
            continue;
        // round to face him as he comes, never edge on; once he is by, it stays as it was
        const float yaw = W.spineYaw(letters[i].z);
        const V3 to = viewer - letters[i], on = headOf(yaw);
        if (dot(to, on) < -3.f)
            facing[i] = std::clamp(wrapA(std::atan2(to.x, to.z) - (yaw + PI)), -1.2f, 1.2f);
        const float c = std::cos(-facing[i]), n = std::sin(-facing[i]), up = .12f * std::sin(turn * 2.2f + (float)i);
        const auto& t = W.thingParts[nm + i];
        for (uint32_t v = t.front(); v < t.back(); v++) {
            const V3 d = was(v) - letters[i];
            put(W.things[v], letters[i] + v3(d.x * c - d.z * n, d.y + up, d.x * n + d.z * c));
        }
    }
    const uint hideS = open(GOAL_SECRET) ? 0u : 1u;
    if (ns && (whole || hideS != shownSecret))
        set(nm + nl, hideS != 0, secret);
    RailSet hide{};
    for (int k = 0; k < 4; k++)
        hide[(size_t)k] = marks && open(GOAL_RAILS) ? rails[(size_t)k] | ~reachable[(size_t)k] : 0xffffffffu;
    for (size_t i = 0; i < W.rails.size(); i++) {
        const bool hidden = i >= 128 || railIn(hide, i);
        if (whole || hidden != (i >= 128 || railIn(shownRails, i)))
            set(nm + nl + ns + i, hidden, W.rails[i].a);
    }
    shownFound = found, shownLetters = hideL, shownSecret = hideS, shownRails = hide, wrote = true;
    if (touched)
        W.thingsSerial = ++gThingsSerial;
}

// A smashed snowman at this moment: the foot broken off jagged, the balls gone to lumps, and everything thrown on ahead of the
// board, to lie where it lands
inline void Goals::broken(const World& W, size_t i) const {
    const auto& t = W.thingParts[i];
    const V3 at = men[i].p;
    auto put = [](MV& v, V3 p) { v.p[0] = p.x, v.p[1] = p.y, v.p[2] = p.z; };
    for (uint32_t v = t[0]; v < t[1]; v++) {
        MV& q = W.things[v];
        const float a = std::atan2(q.p[0] - at.x, q.p[2] - at.z), s = (float)(men[i].seed % 97u);
        q.p[1] = mn(q.p[1], at.y + .14f + .24f * std::fabs(std::sin(2.5f * a + s)) + .06f * std::sin(9 * a + s));
    }
    for (uint32_t v = t[SM_BALLS]; v < t[SM_WHOLE]; v++)
        put(W.things[v], at - UP * 3.f);
    const float age = since[i] < 0 ? 9.f : since[i]; // smashed on an earlier run: lying as it fell
    const V3 on = since[i] < 0 ? headOf(W.spineYaw(at.z)) * 9.f : hit[i];
    for (size_t k = SM_WHOLE; k + 1 < t.size(); k++) {
        V3 c{};
        for (uint32_t v = t[k]; v < t[k + 1]; v++)
            c = c + v3(W.thingsBuilt[v].p[0], W.thingsBuilt[v].p[1], W.thingsBuilt[v].p[2]);
        c = c * (1.f / (float)std::max<uint32_t>(1, t[k + 1] - t[k]));
        uint h = hashu(men[i].seed + 131u * (uint)k);
        auto r = [&] { return u01(h = hashu(h + 1)); };
        const bool lump = k >= (size_t)SM_LUMPS, hat = k == 8;
        V3 fly;
        float spin, rest = .05f;
        if (lump) {
            fly = on * (.55f + .65f * r()) + v3(8 * (r() - .5f), 1.5f + 5 * r(), 8 * (r() - .5f));
            spin = 4 + 9 * r();
        } else { // arm, arm, carrot, scarf, hat
            static const float SHARE[5] = {.6f, .7f, .85f, .45f, .5f}, ACROSS[5] = {-4.5f, 4.5f, 1.5f, -1.f, 2.f}, UPWARD[5] = {4, 4.5f, 3, 5, 7.5f},
                               SPIN[5] = {7, -8, 12, 3, 9};
            const size_t n = k - SM_WHOLE;
            const V3 across = rightOf(std::atan2(on.x, on.z));
            fly = on * SHARE[n] + across * ACROSS[n] + UP * UPWARD[n];
            spin = SPIN[n];
        }
        const float drag = lump ? 1.3f : hat ? 1.6f : 1.1f;
        auto along = [&](float time) {
            const float s = (1 - std::exp(-drag * time)) / drag;
            return c + v3(fly.x * s, fly.y * time - 4.9f * time * time, fly.z * s);
        };
        float land = 0;
        V3 p = c;
        while (land < mn(age, 3.f)) {
            land = mn(land + .04f, mn(age, 3.f));
            p = along(land);
            if (p.y <= W.H(p.x, p.z) + rest) {
                p.y = W.H(p.x, p.z) + rest;
                break;
            }
        }
        if (age > land) { // down: a short skid, and there it stays
            const float skid = std::exp(-drag * land) * (1 - std::exp(-5 * (age - land))) / 5;
            p.x += fly.x * skid, p.z += fly.z * skid;
            p.y = W.H(p.x, p.z) + rest;
        }
        const float turned = mn(age, land) * spin, cs = std::cos(turned), sn = std::sin(turned), floor_ = W.H(p.x, p.z) + .01f;
        for (uint32_t v = t[k]; v < t[k + 1]; v++) {
            const V3 d = v3(W.thingsBuilt[v].p[0], W.thingsBuilt[v].p[1], W.thingsBuilt[v].p[2]) - c;
            V3 to = p + v3(d.x, d.y * cs - d.z * sn, d.y * sn + d.z * cs);
            to.y = mx(to.y, floor_);
            put(W.things[v], to);
        }
    }
}

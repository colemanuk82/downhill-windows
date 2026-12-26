// DOWNHILL - the others on the mountain: five named riders who race, train and hold the records, the ghost of your best run, and the
// medals and the tour built out of them. No GPU and no window in here; every rival is a Sim of his own, ridden by the autopilot.
#pragma once
#include <array>
#include <cstdio>
#include <functional>
#include <string>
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
static const int NPEOPLE = 15; // the first five race and tour; all of them turn out for a knockout
// not const: riding as one of the five seats somebody else under their number (Kit.h, seatRider)
static Person PEOPLE[NPEOPLE] = {
    {"Mika", "Finland", {{.020f, .150f, .62f, 1}, {.52f, .54f, .56f, 1}, {.75f, .78f, .80f, 1}}, .34f, .985f, .95f, {.30f, .60f, 1.f}},
    {"Yuna", "Japan", {{.62f, .035f, .24f, 1}, {.055f, .050f, .075f, 1}, {.66f, .64f, .66f, 1}}, .22f, 1.010f, 1.45f, {1.f, .42f, .70f}},
    {"Bastien", "France", {{.055f, .40f, .075f, 1}, {.16f, .12f, .070f, 1}, {.045f, .20f, .060f, 1}}, .10f, .965f, .80f, {.40f, .90f, .42f}},
    {"Dax", "United States", {{.74f, .47f, .010f, 1}, {.030f, .055f, .16f, 1}, {.030f, .031f, .034f, 1}}, -.02f, 1.050f, 1.20f, {1.f, .84f, .20f}},
    {"Ingrid", "Norway", {{.25f, .060f, .50f, 1}, {.36f, .37f, .40f, 1}, {.40f, .10f, .62f, 1}}, -.12f, 1.020f, .65f, {.74f, .50f, 1.f}},
    {"Rafa", "Spain", {{.70f, .12f, .010f, 1}, {.60f, .58f, .52f, 1}, {.050f, .052f, .060f, 1}}, .30f, 1, 1, {1.f, .55f, .15f}},
    {"Petra", "Austria", {{.010f, .30f, .30f, 1}, {.45f, .012f, .018f, 1}, {.75f, .78f, .80f, 1}}, .16f, 1, 1, {.20f, .80f, .78f}},
    {"Kofi", "Ghana", {{.55f, .60f, .012f, 1}, {.040f, .041f, .046f, 1}, {.55f, .60f, .012f, 1}}, .04f, 1, 1, {.82f, .92f, .25f}},
    {"Luca", "Italy", {{.75f, .76f, .78f, 1}, {.012f, .030f, .14f, 1}, {.45f, .012f, .018f, 1}}, .26f, 1, 1, {.93f, .93f, .95f}},
    {"Freya", "Scotland", {{.45f, .012f, .018f, 1}, {.050f, .10f, .045f, 1}, {.050f, .10f, .045f, 1}}, -.08f, 1, 1, {.90f, .25f, .25f}},
    {"Nico", "Argentina", {{.20f, .45f, .70f, 1}, {.75f, .76f, .78f, 1}, {.012f, .030f, .14f, 1}}, .19f, 1, 1, {.55f, .80f, 1.f}},
    {"Sanne", "Netherlands", {{.80f, .25f, .010f, 1}, {.040f, .060f, .14f, 1}, {.80f, .25f, .010f, 1}}, -.04f, 1, 1, {1.f, .68f, .38f}},
    {"Arjun", "India", {{.050f, .012f, .20f, 1}, {.55f, .34f, .030f, 1}, {.55f, .34f, .030f, 1}}, .08f, 1, 1, {.52f, .40f, .92f}},
    {"Olek", "Poland", {{.13f, .15f, .030f, 1}, {.36f, .27f, .13f, 1}, {.030f, .031f, .034f, 1}}, -.15f, 1, 1, {.62f, .70f, .30f}},
    {"Maren", "Germany", {{.012f, .012f, .014f, 1}, {.45f, .012f, .018f, 1}, {.80f, .52f, .015f, 1}}, .12f, 1, 1, {.75f, .68f, .55f}},
};
static const int KO_OUT = NPEOPLE - 1; // eliminations: sixteen start, and the last two race for the line
static const int NLEVELS = 3;
static const char* const LEVEL_NAMES[NLEVELS] = {"Cruising rivals", "Quick rivals", "Fierce rivals"};

static const char* const PLAY_NAMES[NPLAY] = {"Score run", "Race", "Time trial", "Slalom", "Practice", "Freeride", "Checkpoint", "Knockout", "Lessons"};
static const char* const PLAY_NOTES[NPLAY] = {
    "Gates, tricks and the clock, all for points",
    "Six riders, one line. Land tricks for speed, and miss no gates",
    "You against the clock and the ghost of your best run",
    "Between every pair of poles. A miss costs three seconds",
    "Others on the hill, no result. Mark a spot and ride it again",
    "The mountain to yourself, on or off the piste",
    "The clock runs down. Every gate you make buys more seconds",
    "Sixteen riders. Be last through a knockout gate and you are out",
    "Thirteen short lessons, one thing at a time. All thirteen earns a jacket",
};
static bool canPlay(int play, const World& W) {
    if (CO.open) // ridden anywhere: nothing that hangs on one line of gates, and no company where there are no runs to meet it on
        return play == PLAY_LESSONS || play == PLAY_SCORE || play == PLAY_TRIAL || play == PLAY_FREE || ((play == PLAY_RACE || play == PLAY_PRACTICE) && !CO.routes.empty());
    if (play == PLAY_TRIAL && CO.mode == MODE_PIPE)
        return false; // straight down the middle of a pipe is no race against anything
    if (play == PLAY_SLALOM)
        return !W.poles.empty();
    if (play == PLAY_RACE)
        return CO.mode == MODE_RACE || CO.mode == MODE_PARK;
    if (play == PLAY_CHECKPOINT)
        return CO.mode == MODE_RACE && NGATE >= 8;
    if (play == PLAY_KNOCKOUT)
        return CO.mode == MODE_RACE && NGATE >= KO_OUT + 5; // never two to go at one gate
    return true;
}

// ---------------------------------------------------------------- medals: what a tidy machine run does here today, and how far past it
struct Par {
    float race = 0, slalom = 0;
    float plain = 0; // the same run against the clock with nothing landed, so no speed from tricks
    long score = 0;
    long neat = 0; // what the machine makes of it riding tidily, with no flips
    bool flat = false;
    // checkpoint: the bank at the top and what each gate buys, from the tidy machine's times between gates; `full` its run
    static constexpr float BANK = 13, SPARE = 7, TIGHTEN = .22f; // seconds, seconds left to the tidy rider, and top-to-bottom squeeze
    std::vector<float> give;
    float full = 0;
    int bestWay = 0; // on an open mountain, the quickest
    void splits(World& W) {
        Sim s;
        s.deep = true; // under the player's own rules, falls and all
        s.play = PLAY_CHECKPOINT;
        s.reset(&W);
        s.start();
        std::vector<float> at((size_t)NGATE, -1);
        std::vector<char> made((size_t)NGATE, 0);
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            const int n = s.nextGate, hit = s.gatesHit;
            s.step(autopilot(s, true));
            for (int g = n; g < s.nextGate; g++)
                at[(size_t)g] = s.clock, made[(size_t)g] = s.gatesHit > hit;
            s.stamps.clear();
            s.pulse = Pulse();
        }
        full = s.clock;
        // give = (k + TIGHTEN * (half - how far down)) * the leg's time; k makes the tidy run end with SPARE in hand
        float prev = 0, legs = 0, lean_ = 0;
        std::vector<float> leg((size_t)NGATE), tilt((size_t)NGATE);
        for (int g = 0; g < NGATE; g++) {
            const float t = at[(size_t)g] < 0 ? prev : at[(size_t)g];
            leg[(size_t)g] = t - prev;
            prev = t;
            tilt[(size_t)g] = TIGHTEN * (.5f - sat(W.gates[g].z / Z_FINISH));
            if (made[(size_t)g])
                legs += leg[(size_t)g], lean_ += tilt[(size_t)g] * leg[(size_t)g];
        }
        const float k = mx(.6f, (full + SPARE - BANK - s.earned - lean_) / mx(1.f, legs));
        give.assign((size_t)NGATE, 0);
        for (int g = 0; g < NGATE; g++)
            give[(size_t)g] = std::round((k + tilt[(size_t)g]) * leg[(size_t)g] * 10) / 10;
        // and nowhere on the way may it run that rider under five seconds: the gates before the tightest spot give more, those after less
        const float extra = s.earned / (float)std::max(1, (int)std::count(made.begin(), made.end(), 1)); // what the middle of a gate and the tricks add
        for (int pass = 0; pass < 8; pass++) {
            float hand = BANK, low = 1e9f, before = 0, after = 0;
            int at_ = 0;
            for (int g = 0; g < NGATE; g++) {
                hand -= leg[(size_t)g];
                if (g && hand < low)
                    low = hand, at_ = g;
                if (made[(size_t)g])
                    hand += give[(size_t)g] + extra;
            }
            hand -= full - prev;
            for (int g = 0; g < NGATE; g++)
                if (made[(size_t)g])
                    (g < at_ ? before : after) += give[(size_t)g];
            if (low < 5 && before > 1)
                for (int g = 0; g < at_; g++)
                    give[(size_t)g] *= 1 + (5 - low) / before;
            const float over = hand + mx(0.f, 5 - low) - SPARE;
            if (after > 1)
                for (int g = at_; g < NGATE; g++)
                    give[(size_t)g] *= mx(.8f, 1 - over / after);
        }
        for (float& v : give)
            v = std::ceil(v * 10) / 10;
    }
    static Sim ride(World& W, int play, bool tricks, bool flips = false, int way = 0, float eager = .3f, bool saves = false) {
        Sim s;
        s.eager = eager;
        s.way = way;
        s.dropAtTop = std::clamp(way, 0, std::max(0, (int)CO.dropAts.size() - 1));
        s.rival = s.deep = true;
        s.play = play;
        s.reset(&W);
        s.start();
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            Input in = autopilot(s, tricks, 0, flips);
            // saves the turbo for when the board is straight and there is room to the next gate
            if (saves && !s.air && s.grind < 0 && s.boost > .2f && std::fabs(in.steer) < .3f && (s.nextGate >= NGATE || s.W->gates[s.nextGate].z - s.p.z > 35))
                in.boost = true;
            s.step(in);
            s.stamps.clear();
            s.pulse = Pulse();
        }
        return s;
    }
    void measure(World& W, bool stageOnly = false) {
        give.clear();
        full = 0;
        bestWay = 0;
        if (CO.open) { // the quickest and the best paid of all the ways down, each ridden by a machine
            const int n = (int)W.open.ways.size();
            std::vector<Sim> did((size_t)n * 4);
            par(n * 4, [&](int k) { did[(size_t)k] = ride(W, k % 4 < 2 ? PLAY_TRIAL : PLAY_SCORE, k % 4 > 0, k % 4 == 3, k / 4); });
            plain = race = 1e9f;
            neat = score = 0;
            slalom = 0;
            for (int k = 0; k < n * 4; k++) {
                const Sim& s = did[(size_t)k];
                if (k % 4 == 0)
                    plain = mn(plain, s.clock), W.open.ways[(size_t)(k / 4)].time = s.clock;
                if (k % 4 < 2 && s.clock < race)
                    race = s.clock, bestWay = k / 4;
                if (k % 4 == 2)
                    neat = std::max(neat, s.score);
                if (k % 4 == 3)
                    score = std::max(score, s.score);
            }
            flat = score < neat * 23 / 20;
            if (flat)
                score = neat * 23 / 20;
            if (CO.stage == 1 && CO.stages > 1 && !stageOnly) { // the marks are for the whole descent, of which only the top is up: how the rest compares was measured beforehand (OpenTest.h)
                float k[4];
                for (int i = 0; i < 4; i++)
                    k[i] = CO.whole[i] > 0 ? CO.whole[i] : (float)CO.stages;
                race *= k[0], plain *= k[1];
                score = std::lround((double)score * k[2]), neat = std::lround((double)neat * k[3]);
            }
            return;
        }
        if (canPlay(PLAY_CHECKPOINT, W))
            splits(W);
        plain = ride(W, PLAY_TRIAL, false).clock;
        race = plain; // speed comes from landing things, so the pace to beat lands them
        // and lights the turbo they fill. Lit at the wrong moment it only throws the machine off a lip, so it is ridden
        // both ways, as the rivals spend it and saved for the straights, and the better is the pace
        race = mn(race, ride(W, PLAY_TRIAL, true).clock);
        race = mn(race, ride(W, PLAY_TRIAL, true, false, 0, 2.f, true).clock);
        // a score to aim at has flips in it; a mountain where the machine cannot make them stick still asks for more than tidy riding
        const long tidy = ride(W, PLAY_SCORE, true).score; // in a pipe a flip buys nothing, so the walls set the bar
        const long over = CO.mode == MODE_PIPE ? 0 : ride(W, PLAY_SCORE, true, true).score;
        neat = tidy;
        flat = over < tidy * 23 / 20; // flips buy little here, so it is linking things up that has to make the difference
        score = flat ? tidy * 23 / 20 : over;
        slalom = 0;
        if (!W.poles.empty()) {
            const Sim q = ride(W, PLAY_SLALOM, false);
            slalom = q.clock + q.penalty;
        }
    }
    // what to call a score run here, set against what this mountain can give
    const char* verdict(long pts) const {
        const float k = score > 0 ? (float)pts / (float)score : 0;
        return k >= 1.15f ? "First descent" : k >= .85f ? "The line of the day" : k >= .55f ? "Clean lines" : k >= .3f ? "Finding the flow" : "Down in one piece";
    }
    // 1 gold, 2 silver, 3 bronze, 0 nothing yet
    int medal(int play, float time, long pts) const {
        if (play == PLAY_SCORE)
            return pts <= 0 ? 0 : pts >= target(1) ? 1 : pts >= target(2) ? 2 : pts >= target(3) ? 3 : 0;
        if (play == PLAY_CHECKPOINT) // here `time` is the seconds left over the line: more is better
            return time <= 0 ? 0 : time >= limit(play, 1) ? 1 : time >= limit(play, 2) ? 2 : 3;
        if (play != PLAY_TRIAL && play != PLAY_SLALOM)
            return 0;
        return time <= 0 ? 0 : time <= limit(play, 1) ? 1 : time <= limit(play, 2) ? 2 : time <= limit(play, 3) ? 3 : 0;
    }
    // score: gold wants a ride with flips in it or long linked runs, silver is tidy riding with its spins and grabs.
    // times: the machine here rides the line and spends its meter, so gold is about its pace, and silver the same ride without the meter
    long target(int m) const { // one jump is a different sum: most of a run is the finishing of it
        const bool one = CO.mode == MODE_AIR;
        // silver and bronze also never ask much less than tidy riding itself brings here: rails and long air pay on their own
        const double part = m == 1 ? .96 : m == 2 ? (one ? .70 : .45) : (one ? .65 : .36), floor = m == 1 ? 0 : m == 2 ? .82 : .62;
        // and never so much more that tidy riding, which lands no flips, cannot reach bronze where flips are worth a great deal
        const double cap = m == 1 || neat <= 0 ? 9e9 : m == 2 ? 1.15 : .9;
        return std::lround(mn(mx((float)(score * part), (float)(neat * floor)), neat > 0 ? (float)(neat * cap) : 9e9f) / 500) * 500;
    }
    float limit(int play, int m) const {
        if (play == PLAY_CHECKPOINT) // bronze for getting there at all
            return m == 3 ? .1f : std::round((SPARE + full * (m == 1 ? .05f : .018f)) * 2) / 2;
        // the slalom is ridden on the snow and has no tricks to be quicker by, so its marks are its own
        if (play == PLAY_SLALOM)
            return std::round(slalom * (m == 1 ? 1.01f : m == 2 ? 1.065f : 1.10f) * 10) / 10;
        // against the clock gold is the pace with tricks landed, silver is riding it well without them
        const float gold = mn(race * 1.004f, mx(race * 1.001f, plain * .996f)), silver = mx(plain * 1.012f, gold * 1.015f);
        return std::round((m == 1 ? gold : m == 2 ? silver : mx(plain * 1.07f, silver * 1.03f)) * 10) / 10;
    }
};
static const char* const MEDALS[4] = {"", "Gold", "Silver", "Bronze"};
static int betterMedal(int a, int b) { return !a ? b : !b ? a : std::min(a, b); }

// ---------------------------------------------------------------- the record book. Numbers and short words under names, wherever the caller keeps them
using ReadInt = std::function<int(const std::string&, int)>;
using WriteInt = std::function<void(const std::string&, int)>;
using ReadStr = std::function<std::string(const std::string&)>;
using WriteStr = std::function<void(const std::string&, const std::string&)>;
// The names bests have always had: Halden bare, the others with their id, and the snow after that
static std::string recordKey(const char* k, const std::string& id, int snow) {
    static const char* const DAY[NSNOW] = {"", "_powder", "_icy", "_slush"};
    return (id == "halden" ? std::string(k) : k + ("_" + id)) + DAY[snow];
}
// A medal stays with the mountain, whatever the snow: it is kept when won, as only then is that day's mark at hand
static std::string medalKey(int play, const std::string& id) { return "medal" + std::to_string(play) + "_" + id; }
static int knockoutMedal(int place) { return place <= 0 ? 0 : place == 1 ? 1 : place <= 3 ? 2 : place <= 6 ? 3 : 0; }
struct MountainRecord {
    int medal[NPLAY] = {};   // by mode; practice and freeride have none
    bool ridden[NPLAY] = {}; // a best is held, on some snow
    int madPlace = 0;        // the best place in Mad Racing (Items.h): its records are kept apart under "item"
    uint goals = 0, men = 0; // bit per goal done (Goals.h), bit per snowman smashed
    int goalsDone() const {
        int n = 0;
        for (int k = 0; k < 16; k++)
            n += (goals >> k) & 1u;
        return n;
    }
    // medals are kept by the mountain's name; times, scores and finds by the page for its present length (Course::book)
    void load(const ReadInt& read, const std::string& id, const std::string& page = "") {
        *this = {};
        const std::string& now = page.empty() ? id : page;
        static const char* const BEST[NPLAY] = {"bestScore", "racePlace", "trialMs", "slalomMs", nullptr, nullptr, "cpLeftMs", "koPlace", nullptr};
        for (int p = 0; p < NPLAY; p++) {
            if (!BEST[p])
                continue;
            medal[p] = std::clamp(read(medalKey(p, id), 0), 0, 3);
            for (int d = 0; d < NSNOW; d++) {
                const int v = read(recordKey(BEST[p], now, d), 0);
                ridden[p] |= v > 0;
                if (p == PLAY_RACE && v > 0 && v <= 3) // a place is its own medal, so old records give theirs
                    medal[p] = betterMedal(medal[p], v);
                if (p == PLAY_KNOCKOUT)
                    medal[p] = betterMedal(medal[p], knockoutMedal(v));
                if (p == PLAY_CHECKPOINT)
                    ridden[p] |= read(recordKey("cpDist", now, d), 0) > 0;
                if (p == PLAY_RACE)
                    if (const int w = read(recordKey("itemracePlace", now, d), 0); w > 0)
                        madPlace = madPlace ? std::min(madPlace, w) : w;
            }
        }
        // a page from when there were five goals counts what it had, until the mountain is next loaded and reads it properly
        if (read("goals2_" + now, -1) < 0)
            goals = (uint)read("goals_" + now, 0) & 31u;
        else { // one bit for each done: which bit means nothing here, only how many
            int n = 0;
            for (int k = 0; k < NGOALKEY; k++)
                n += read("goal_" + std::string(GOAL_KEYS[k]) + "_" + now, 0) != 0;
            goals = (1u << std::min(n, 16)) - 1u;
        }
        men = (uint)read("snowmen_" + now, 0) & 31u;
    }
};
struct Totals { // since the book was begun
    int runs = 0, falls = 0;
    double metres = 0;
    float air = 0; // seconds
    long trick = 0;
    std::string trickName;
    uint32_t specials = 0; // bit per special trick ever landed
    int specialCount() const {
        int n = 0;
        for (int i = 0; i < NSPECIAL; i++)
            n += (int)(specials >> i & 1u);
        return n;
    }
    void load(const ReadInt& read, const ReadStr& text) {
        runs = std::max(0, read("totRuns", 0));
        falls = std::max(0, read("totFalls", 0));
        metres = std::max(0, read("totMetres", 0));
        air = std::max(0, read("totAirMs", 0)) / 1000.f;
        trick = std::max(0, read("totTrick", 0));
        trickName = text("totTrickName");
        specials = (uint32_t)std::max(0, read("totSpecials", 0)) & ((1u << NSPECIAL) - 1);
    }
    void save(const WriteInt& write, const WriteStr& text) const {
        write("totRuns", runs);
        write("totFalls", falls);
        write("totMetres", (int)std::min(2e9, metres));
        write("totAirMs", (int)std::lround(air * 1000));
        write("totTrick", (int)trick);
        text("totTrickName", trickName);
        write("totSpecials", (int)specials);
    }
};

// ---------------------------------------------------------------- jackets: six from the start, nine for what has been done
// what opens a jacket, a board or a rider: medals, snowmen, goals done on any mountain, career seasons passed, or lessons
enum JacketNeed { J_FREE, J_GOLDS, J_MEDALS, J_SNOWMEN, J_GOALS, J_SEASON, J_LESSONS, J_STARS }; // a star: every goal on a mountain
struct Jacket {
    const char* name;
    Suit suit;     // all zero is the orange the rider was made in
    float hud[6];  // jacket, then trousers, as the interface draws them
    int need, count;
};
static const int NJACKET = 18;
static const Jacket JACKETS[NJACKET] = {
    {"Orange", {}, {.90f, .42f, .10f, .22f, .23f, .25f}, J_FREE, 0},
    {"Teal", {{.010f, .24f, .23f, 1}, {.040f, .045f, .055f, 1}, {.030f, .031f, .034f, 1}}, {.10f, .55f, .53f, .22f, .23f, .26f}, J_FREE, 0},
    {"Crimson", {{.45f, .012f, .018f, 1}, {.050f, .052f, .060f, 1}, {.030f, .031f, .034f, 1}}, {.72f, .10f, .13f, .24f, .25f, .28f}, J_FREE, 0},
    {"Navy", {{.012f, .030f, .14f, 1}, {.36f, .27f, .13f, 1}, {.040f, .060f, .14f, 1}}, {.11f, .19f, .42f, .63f, .55f, .39f}, J_FREE, 0},
    {"Olive", {{.13f, .15f, .030f, 1}, {.040f, .040f, .040f, 1}, {.060f, .065f, .030f, 1}}, {.40f, .43f, .19f, .22f, .22f, .22f}, J_FREE, 0},
    {"Charcoal", {{.045f, .048f, .056f, 1}, {.17f, .18f, .20f, 1}, {.030f, .031f, .034f, 1}}, {.24f, .25f, .27f, .45f, .46f, .49f}, J_FREE, 0},
    {"Sunflower", {{.80f, .52f, .015f, 1}, {.040f, .041f, .046f, 1}, {.80f, .52f, .015f, 1}}, {.95f, .76f, .13f, .22f, .23f, .25f}, J_GOLDS, 1},
    {"Mint", {{.20f, .62f, .40f, 1}, {.060f, .080f, .085f, 1}, {.55f, .75f, .66f, 1}}, {.49f, .81f, .67f, .27f, .31f, .32f}, J_SNOWMEN, 5},
    {"Plum", {{.19f, .022f, .24f, 1}, {.045f, .035f, .060f, 1}, {.10f, .030f, .14f, 1}}, {.47f, .17f, .53f, .24f, .21f, .28f}, J_MEDALS, 10},
    {"Glacier", {{.55f, .70f, .80f, 1}, {.070f, .16f, .30f, 1}, {.75f, .80f, .85f, 1}}, {.77f, .86f, .91f, .30f, .44f, .58f}, J_GOLDS, 3},
    {"Rose", {{.80f, .22f, .30f, 1}, {.62f, .60f, .58f, 1}, {.80f, .22f, .30f, 1}}, {.91f, .51f, .58f, .81f, .80f, .79f}, J_SNOWMEN, 20},
    {"Black and gold", {{.012f, .012f, .014f, 1}, {.55f, .34f, .030f, 1}, {.55f, .34f, .030f, 1}}, {.11f, .11f, .12f, .77f, .62f, .19f}, J_GOLDS, 8},
    {"Summit", {{.85f, .10f, .005f, 1}, {.75f, .76f, .78f, 1}, {.030f, .031f, .034f, 1}}, {.93f, .36f, .06f, .91f, .91f, .93f}, J_STARS, 5},
    {"Midnight", {{.016f, .012f, .075f, 1}, {.016f, .012f, .075f, 1}, {.60f, .66f, .72f, 1}}, {.13f, .11f, .30f, .13f, .11f, .30f}, J_STARS, 10},
    {"White out", {{.82f, .83f, .85f, 1}, {.78f, .80f, .82f, 1}, {.80f, .52f, .015f, 1}}, {.95f, .96f, .97f, .90f, .91f, .93f}, J_STARS, -1}, // every mountain
    {"Signal red", {{.80f, .030f, .012f, 1}, {.75f, .76f, .78f, 1}, {.75f, .78f, .80f, 1}}, {.93f, .18f, .11f, .88f, .89f, .90f}, J_GOALS, 10},
    {"Champion", {{.75f, .76f, .78f, 1}, {.55f, .34f, .030f, 1}, {.75f, .78f, .80f, 1}}, {.90f, .90f, .92f, .77f, .62f, .19f}, J_SEASON, 3},
    {"Instructor", {{.50f, .010f, .012f, 1}, {.75f, .76f, .78f, 1}, {.030f, .031f, .034f, 1}}, {.76f, .08f, .09f, .10f, .10f, .12f}, J_LESSONS, 13},
};
struct Tally {
    int golds = 0, silvers = 0, bronzes = 0, snowmen = 0, goals = 0;
    int stars = 0, mountains = 0; // mountains with every goal done, and how many were counted
    void mountain(const MountainRecord& r, int offered) {
        add(r);
        goals -= std::max(0, r.goalsDone() - offered); // a smaller list counts no more than it has
        mountains++;
        stars += r.goalsDone() >= offered;
    }
    int seasons = 0; // career seasons passed
    int lessons = 0;
    void add(const MountainRecord& r) {
        for (int m : r.medal)
            golds += m == 1, silvers += m == 2, bronzes += m == 3;
        for (uint32_t m = r.men; m; m &= m - 1) // every bit set, however many a mountain has
            snowmen++;
        for (uint32_t m = r.goals; m; m &= m - 1)
            goals++;
    }
    int medals() const { return golds + silvers + bronzes; }
    bool has(int need, int count) const {
        if (need == J_STARS)
            return count < 0 ? mountains > 0 && stars >= mountains : stars >= count;
        return need == J_FREE || (need == J_GOLDS ? golds : need == J_MEDALS ? medals() : need == J_SNOWMEN ? snowmen : need == J_GOALS ? goals : need == J_LESSONS ? lessons : seasons) >= count;
    }
    bool open(int j) const { return has(JACKETS[j].need, JACKETS[j].count); }
};
static std::string needText(int need, int count) { // "3 golds"
    static const char* const SEASON[3] = {"Pass Home Hills", "Pass the Border Cup", "Pass the World Circuit"};
    if (need == J_FREE)
        return "";
    if (need == J_STARS)
        return count < 0 ? std::string("all stars") : std::to_string(count) + " stars";
    if (need == J_SEASON)
        return SEASON[std::clamp(count - 1, 0, 2)];
    if (need == J_LESSONS)
        return "lessons";
    const char* what = need == J_GOLDS ? "gold" : need == J_MEDALS ? "medal" : need == J_GOALS ? "goal" : "snowman";
    if (count == 1)
        return std::string("1 ") + what;
    return std::to_string(count) + " " + (need == J_SNOWMEN ? "snowmen" : what + std::string("s"));
}
static std::string jacketNeeds(int j) { return needText(JACKETS[j].need, JACKETS[j].count); }
static std::string pathText(const Tally& t, int need, int count) { // "Win 6 golds: 2 so far"
    if (need == J_FREE || need == J_SEASON)
        return need == J_FREE ? "" : needText(need, count) + " in the career";
    const int have = need == J_GOLDS ? t.golds : need == J_MEDALS ? t.medals() : need == J_SNOWMEN ? t.snowmen : need == J_GOALS ? t.goals : t.lessons;
    const std::string what = need == J_LESSONS ? "Pass " + std::to_string(count) + " lessons"
                             : (need == J_SNOWMEN ? "Find " : need == J_GOALS ? "Do " : "Win ") + needText(need, count);
    return what + ": " + std::to_string(std::min(have, count)) + " so far";
}

// ---------------------------------------------------------------- the ghost
struct Ghost {
    static constexpr float HZ = 30;
    std::vector<Body> track, best;
    float bestTime = 0;
    void begin() { track.clear(); }
    void record(const Sim& s) {
        while (s.phase == RIDE && track.size() < 30 * 700 && s.clock * HZ >= (float)track.size()) // a fine jumps the clock: the ghost waits it out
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
        // a ghost saved before the later numbers were added to Body (the special's four, then the turbo's one) is read with them at nothing
        if (fread(h, sizeof h, 1, f) != 1 || h[0] != MAGIC || (h[1] != sizeof(Body) && h[1] != sizeof(Body) - 4 && h[1] != sizeof(Body) - 20) || h[2] > 30 * 700 || fread(&t, 4, 1, f) != 1)
            return false;
        std::vector<Body> b(h[2], Body{});
        for (Body& q : b)
            if (fread(&q, h[1], 1, f) != 1)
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
    float dye = 0, hot = 0; // a flare's coloured smoke (Night.h); 0 is snow
};
struct Rival {
    Sim s;
    Body body{};
    int who = 0;
    float lane = 0, wander = 0, skill = 0;
    float finish = -1; // his time over the line
    float puffAt = 0;
    float lunge = 0;      // above zero, leaning on the player; below, getting his breath before the next go
    bool grudge = false;  // the player put him down, and he has not forgotten
    float ridden = 0, fallDue = 0; // seconds of riding since the last fall, and when the next mistake is owed
    bool out = false;              // knocked out: pulling up at the side, then gone
    int outGate = 0;               // the gate that did it, counted from 1
    int paid = 0;                  // times the player has been paid for shoving or felling him
};
struct Standing {
    int who; // -1 the player
    float time;
    bool home; // over the line already, not a forecast
    int outGate = 0; // knockout: the gate he went out at, 0 if he stayed in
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
    int floored = 0; // riders the player has put down this run (Goals.h)
    int downed = 0;  // rivals the player has put down this event
    float grow = 0;  // the career: how much the rivals have come on by this season, m/s^2
    float sinceFall = 99; // since anyone fell: they do not all go at once
    // knockout: the gates that each take one rider, how many have, who went in order (-1 the player), and the player's gate
    std::vector<int> cuts, gone;
    int cut = 0, myCut = 0;
    bool pack() const { return play == PLAY_RACE || play == PLAY_KNOCKOUT; }
    int alive(const Sim& me) const {
        int n = me.out ? 0 : 1;
        for (auto& q : r)
            n += !q.out;
        return n;
    }
    int gatesToCut(const Sim& me) const { // 1 the next gate takes someone; 0 no more will
        return play == PLAY_KNOCKOUT && cut < (int)cuts.size() ? std::max(1, cuts[(size_t)cut] - me.nextGate + 1) : 0;
    }

    V3 park{};          // where the player came to rest, so that the others can stand clear
    bool parked = false;
    void clear() {
        if (W && W->life)
            W->life->countdown = -1, W->life->medal = 0, W->life->company = true;
        parked = false;
        r.clear();
        puffs.clear();
        count = 0;
        place = 1;
        bumped = -1;
        floored = 0;
        downed = 0;
        sinceFall = 99;
        cuts.clear();
        gone.clear();
        cut = myCut = 0;
    }
    static float push(int level) { return level == 0 ? -.75f : level == 2 ? .65f : 0.f; }
    // The elastic, m/s^2: rivals left behind find speed and those away ahead ease off, gently near and more with distance,
    // most for cruising riders. `gap` is how far the player is ahead; `left` is the share of the run still to come, and it lets
    // go over the last part so that the finish is ridden for
    static float band(int level, float gap, float left) {
        static const float FIND[3] = {1.15f, .95f, .60f}, EASE[3] = {1.70f, 1.05f, .75f};
        const float k = gap > 0 ? FIND[level] : -EASE[level];
        const float far = gap > 0 ? 1 + .9f * ss(40, 170, gap) : 1; // well behind, the elastic tightens
        return k * far * ss(3, 40, std::fabs(gap)) * sat(left / .15f);
    }
    void begin(World* w, Sim& me, int kind, int lv, const Par* par = nullptr) {
        clear();
        W = w;
        play = kind;
        level = lv;
        if (W->life) // Company.h: no other riders on the face in a race or a knockout, where these are the rivals
            W->life->company = play != PLAY_RACE && play != PLAY_KNOCKOUT;
        if (play == PLAY_CHECKPOINT && par && !par->give.empty()) {
            me.give = &par->give;
            me.left = Par::BANK;
        } else if (play == PLAY_KNOCKOUT) {
            count = 3.2f;
            if (W->life)
                W->life->countdown = count;
            // one gate for each rider to go, spread evenly, with the last two gates left for the two who remain
            const int first = std::max(3, NGATE / 7), last = NGATE - 3;
            for (int i = 0; i < KO_OUT; i++)
                cuts.push_back(first + (i * (last - first) + (KO_OUT - 1) / 2) / (KO_OUT - 1));
            // four rows of four on the start bench, the player in the second
            const float gap = mn(1.7f, (2 * W->hw(1.5f) - 1.4f) / 3), at0 = W->xc(1.5f) - 1.5f * gap;
            static const int MINE = 9; // row, then place across it
            r.resize(NPEOPLE);
            for (int i = 0; i < NPEOPLE; i++) {
                Rival& q = r[(size_t)i];
                make(q, i);
                const int slot = i + (i >= MINE);
                q.s.reset(W);
                q.s.standAt(at0 + gap * (slot % 4), 1.5f + 1.6f * (slot / 4));
                q.lane = (slot % 4 - 1.5f) * 1.5f + R.r(-.5f, .5f);
                q.body = q.s.cur;
            }
            me.standAt(at0 + gap * (MINE % 4), 1.5f + 1.6f * (MINE / 4));
            me.lined = true;
        } else if (play == PLAY_RACE) {
            count = 3.2f;
            if (W->life)
                W->life->countdown = count;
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
                if (CO.open)
                    q.s.dropIn(W->open.x(q.s.way, z), z, W->open.yaw(q.s.way, z), 7 + R.r(0, 5));
                else
                    q.s.dropIn(W->lineX(z) + q.lane * .5f, z, W->spineYaw(z), 7 + R.r(0, 5));
                q.body = q.s.cur;
            }
        }
    }
    // how long a rider of this strength goes, riding, between falls of his own
    static float fallGap(int level) { return level == 0 ? 39.f : level == 2 ? 55.f : 46.f; }
    void make(Rival& q, int i) {
        q = Rival();
        q.who = i;
        q.s.rival = q.s.deep = true;
        q.s.play = play;
        q.s.style = (uint32_t)i + 1;
        q.s.eager = play == PLAY_PRACTICE ? 2.f : level == 0 ? .85f : level == 1 ? .65f : .45f; // cruising ones wait for nearly a full tank; company never lights it
        q.s.goofy = i % 3 == 1;
        q.s.careless = level == 0 ? .06f : level == 2 ? .06f : .1f; // cruising riders blunder into the bumps most
        q.wander = R.r(0, 100);
        if (CO.open && W->open.runs) { // each has his own idea of the way; in a race, of the quick ways
            int way = (int)(hashu((uint)i * 91u + (uint)(R() * 1000)) % (uint)W->open.runs);
            for (int k = 0; k < W->open.runs && play == PLAY_RACE && !W->open.quick(way); k++)
                way = (way + 1) % W->open.runs;
            q.s.way = way;
        }
        // in a race they ride a little harder, having falls to make up
        q.skill = PEOPLE[i].speed + (i == star ? STAR_PACE : 0) + grow + push(level) + (play == PLAY_PRACTICE ? R.r(-1.5f, .1f) : (play == PLAY_KNOCKOUT ? KO_PACE : .28f) + R.r(-.10f, .10f));
        q.fallDue = R.r(14, fallGap(level)); // the first can come early, never off the line
    }
    static constexpr float KO_PACE = .30f;
    static constexpr float STAR_PACE = .14f;
    int star = -1; // the career's rival, who tries that bit harder; nobody outside a career
    bool holding() const { return count > 0; }
    // A rider who has gone long enough without a mistake makes one, at a moment where one could happen, and where the player
    // can see it if that does not mean waiting long
    void stumble(Rival& q, Sim& me, bool landed, int fellBefore, float dt) {
        Sim& s = q.s;
        const bool seen = len(s.p - me.p) < 80 || me.phase != RIDE;
        auto fell = [&] {
            q.ridden = 0;
            q.fallDue = fallGap(level) * R.r(.82f, 1.18f);
            sinceFall = 0;
            if (me.phase == RIDE && len(s.p - me.p) < 60)
                me.say(std::string(PEOPLE[q.who].name) + " is down", "", 0);
        };
        if (s.crashes > fellBefore)
            return fell();
        if (s.phase != RIDE || s.tumbleT > 0)
            return;
        q.ridden += dt;
        const float over = q.ridden - q.fallDue;
        if (over < 0 || sinceFall < 4 || s.air || s.grind >= 0 || s.invuln > 0 || s.p.z > Z_FINISH * .93f || (!seen && over < 14))
            return;
        const char* why = nullptr;
        if (landed)
            why = std::fabs(s.steerS) > .3f ? "Bad landing" : "Over-rotated";
        else if (!CO.open && std::fabs(s.p.x - W->xc(s.p.z)) > W->hw(s.p.z) - 1.5f)
            why = "Into the net";
        else if (std::fabs(s.steerS) > .55f && s.spd > 13)
            why = "Caught an edge";
        else if (over > 6) // nothing has offered: the snow does it
            why = "Caught an edge";
        if (!why)
            return;
        const int was = s.crashes;
        s.crash(why);
        if (s.crashes > was)
            fell();
    }
    // one tick of everyone, after the player's own
    void step(Sim& me, float dt) {
        bumped = -1;
        if (W->life)
            W->life->countdown = pack() ? mx(0, count - dt) : -1;
        if (me.phase == DONE) {
            park = me.p;
            parked = true;
        }
        if (count > 0) {
            count -= dt;
            for (auto& q : r)
                q.s.step(Input());
            if (count <= 0) {
                me.lined = false;
                me.start();
                for (auto& q : r)
                    q.s.start();
                if (play == PLAY_KNOCKOUT) { // a crowd leaves the bench together: no shoving until it has strung out
                    me.invuln = mx(me.invuln, 2.5f);
                    for (auto& q : r)
                        q.s.invuln = 2.5f;
                }
            }
            return;
        }
        sinceFall += dt;
        const Rival* nearest = nullptr; // one at a time comes to lean on him, or it is a scrum and not a fight
        for (auto& q : r)
            if (!q.out && (!nearest || len(q.s.p - me.p) < len(nearest->s.p - me.p)))
                nearest = &q;
        for (auto& q : r) {
            if (q.out) { // pulling up, and in time gone
                if (q.s.doneT < GONE) {
                    q.s.step(Input());
                    q.s.pulse = Pulse();
                    q.s.stamps.clear();
                    spray(q, dt);
                }
                continue;
            }
            const float gap = W->along(me.p.z) - W->along(q.s.p.z);
            q.s.urge = q.skill;
            if (CO.open && q.s.phase == RIDE)
                for (auto& f : W->open.forks) // where two runs part, he may think better of it
                    if (q.s.p.z < f.z && q.s.p.z + q.s.v.z * dt >= f.z && (q.s.way == f.a || q.s.way == f.b) && std::fabs(q.s.p.x - W->open.x(q.s.way, f.z)) < 12) {
                        if (const int to = R() < .5f ? f.a : f.b; play != PLAY_RACE || W->open.quick(to))
                            q.s.way = to;
                        break;
                    }
            const bool racingYou = pack() && me.phase == RIDE;
            if (racingYou) {
                const float left = 1 - W->along(me.p.z) / W->along(Z_FINISH);
                float b = band(level, gap, left);
                if (b > 0) // found speed is never a different kind of fast
                    b *= 1 - ss(28, 34, q.s.spd);
                // in a knockout a rider down at the back is waited for by those not far ahead, or one early fall is the end
                if (play == PLAY_KNOCKOUT && b < 0 && place >= alive(me) - 1)
                    b *= 2.2f;
                // near the player nobody holds station: each has his own slow good and bad patches, so places change
                const float patch = .55f * gn((float)me.time * .16f + q.wander * 3.1f, 1.3f, 877u) * (1 - ss(20, 45, std::fabs(gap))) * sat(left / .15f);
                q.s.urge += b + patch;
            }
            float lane = q.lane + 1.7f * gn(q.s.p.z * .013f + q.wander, 0, 611u);
            const bool coach = play == PLAY_LESSONS; // keeps alongside, to be shoved
            if (coach) {
                lane = me.p.x - W->lineX(me.p.z) + 1.3f * q.lane;
                if (q.s.phase == RIDE && !q.s.air && q.s.tumbleT <= 0)
                    q.s.spd += (mx(3.f, me.spd + mx(-4.f, mn(4.f, gap * .8f))) - q.s.spd) * mn(1.f, 3 * dt);
                if (std::fabs(gap) > 25 && q.s.tumbleT <= 0 && me.tumbleT <= 0) // left behind: back to their side
                    q.s.dropIn(me.p.x + 1.4f * q.lane, me.p.z, me.dir, mx(6.f, me.spd));
            }
            // fierce riders lean on you, quick ones when the mood takes them, cruising ones keep out of the way
            const bool hunting = racingYou && q.grudge && (!CO.open || std::fabs(W->open.x(q.s.way, me.p.z) - me.p.x) < 18);
            const bool mean = hunting || (racingYou && &q == nearest && (level == 2 || (level == 1 && gn((float)me.time * .11f + q.wander, 3, 733u) > .3f)));
            if (mean && std::fabs(gap) < 12) // get alongside first
                q.s.urge += mx(-1.2f, mn(1.2f, gap * .3f));
            if (hunting && std::fabs(gap) < 70) { // on to your line, waiting if he is ahead and chasing hard if not
                lane = me.p.x - (CO.open ? W->open.x(q.s.way, me.p.z) : W->lineX(me.p.z));
                q.s.urge += gap > 2 ? 1.0f : gap < -4 ? -1.2f : 0.f;
            }
            Input in = autopilot(q.s, true, lane);
            // the fierce ones show off now and then: one air in four of those with room for it
            if (level == 2 && q.s.air && q.s.big && q.s.airT > .22f && q.s.airT - dt <= .22f && q.s.estimate(q.s.p, q.s.v) > 1.25f) {
                const uint32_t h = hash2((int)q.s.p.z, q.who, 911u);
                if (h % 4 == 0 && q.s.startSpecial((int)(h >> 8) % NSPECIAL))
                    q.s.aurora = 6; // and it shows about them for a while
            }
            if (q.s.phase == RIDE && !q.s.air) { // room for whoever is just ahead or alongside
                auto give = [&](const Sim& o) {
                    const V3 d = o.p - q.s.p, h = headOf(q.s.dir), rt = rightOf(q.s.dir);
                    const float f = dot(d, h), l = dot(d, rt);
                    if (f > -1 && f < 9 && std::fabs(l) < 1.7f && std::fabs(d.y) < 4)
                        in.steer = mx(-1, mn(1, in.steer + (l > 0 ? -1 : 1) * .55f * (1 - std::fabs(l) / 1.7f)));
                };
                if (coach)
                    in.steer = mx(-1, mn(1, in.steer + (me.p.x + 1.3f * q.lane - q.s.p.x) * .25f));
                else if (!mean)
                    give(me);
                else { // alongside: a shove of the shoulder, then room for a while
                    const V3 d = me.p - q.s.p;
                    const float f = dot(d, headOf(q.s.dir)), l = dot(d, rightOf(q.s.dir));
                    if (q.lunge == 0 && (CO.open || std::fabs(me.p.x - W->xc(me.p.z)) < W->hw(me.p.z)) && std::fabs(f) < 2.5f && std::fabs(l) < 4.f && std::fabs(d.y) < 2 && !me.air)
                        q.lunge = 1.1f;
                    if (q.lunge > 0)
                        in.steer = mx(-1, mn(1, in.steer + (l > 0 ? .75f : -.75f)));
                }
                for (auto& o : r)
                    if (&o != &q && !o.out)
                        give(o.s);
            }
            if (q.s.air && in.jump) { // each has his favourites
                const uint h = hashu((uint)q.who * 71u + (uint)q.s.landings * 13u);
                in.up = h & 1u ? 1.f : 0.f;
                in.brake = h & 6u ? 0.f : 1.f;
            }
            if (q.lunge > 0)
                q.lunge = mx(0, q.lunge - dt) > 0 ? q.lunge - dt : (q.grudge ? -3.f : -6.f);
            else if (q.lunge < 0)
                q.lunge = mn(0, q.lunge + dt);
            const bool flying = q.s.air;
            const int fellBefore = q.s.crashes;
            q.s.topples = me.topples;
            q.s.step(in);
            if (!coach)
                stumble(q, me, flying && !q.s.air, fellBefore, dt);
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
                const float z = me.p.z + (behind ? 190.f + R.r(0, 60) : -45.f) * W->square(me.p.z);
                if ((behind && z < Z_FINISH - 90) || (away && z > 10 && q.s.doneT > 4)) {
                    const float w = q.who;
                    make(q, (int)w);
                    q.s.reset(W);
                    q.s.start();
                    q.lane = R.r(-3.2f, 3.2f);
                    if (!behind)
                        q.skill += 1.3f;
                    if (CO.open) { // on whichever run is nearest
                        q.s.way = W->open.nearest(me.p.x, z);
                        q.s.dropIn(W->open.x(q.s.way, z), z, W->open.yaw(q.s.way, z), behind ? 11.f : me.spd + 3);
                    } else
                        q.s.dropIn(W->lineX(z) + q.lane * .5f, z, W->spineYaw(z), behind ? 11.f : me.spd + 3);
                }
            }
            if (play != PLAY_KNOCKOUT || len(q.s.p - me.p) < 90) // a crowd's far spray is not worth its drawing
                spray(q, dt);
        }
        // tucked in close behind another rider there is less air to push through
        bool tow = false;
        if (pack() && me.phase == RIDE && me.spd > 12)
            for (auto& q : r) {
                if (q.out)
                    continue;
                const V3 d = q.s.p - me.p;
                const float f = dot(d, headOf(me.dir)), l = dot(d, rightOf(me.dir));
                tow = tow || (f > 1.5f && f < 14 && std::fabs(l) < 1.3f && std::fabs(d.y) < 4);
            }
        me.draft = mx(0, mn(1, me.draft + (tow ? 2.f : -3.f) * dt));
        me.bumpT += dt;
        elbow(me);
        for (size_t i = 0; i < r.size(); i++) {
            if (r[i].out)
                continue;
            Sim* down = nullptr;
            if (knock(me, r[i].s, &down))
                bumped = r[i].who;
            if (down == &r[i].s) {
                felled(me, (int)i, true);
                bumped = -1; // the better line is already up
            }
            for (size_t j = i + 1; j < r.size(); j++)
                if (!r[j].out)
                    knock(r[i].s, r[j].s);
        }
        if (play == PLAY_KNOCKOUT)
            knockOut(me);
        if (pack() && me.phase == DONE && !me.out && W->life && place <= 3)
            W->life->medal = place;
        // in a knockout the finishing tick counts too: the two left can cross it a hand apart
        if (me.phase == RIDE || (play == PLAY_KNOCKOUT && me.phase == DONE && me.doneT == 0 && !me.out)) {
            place = 1;
            for (auto& q : r)
                if (play == PLAY_KNOCKOUT) // on the road: who is last through a gate is what counts
                    place += !q.out && (q.finish >= 0 ? q.finish < me.clock : me.phase == RIDE && q.s.p.z > me.p.z);
                else
                    place += q.finish >= 0 || W->along(q.s.p.z) - (q.s.fined - me.fined) * mx(10.f, me.spd) > W->along(me.p.z);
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
    static constexpr float GONE = 4; // seconds an eliminated rider takes to leave the picture
    // At a knockout gate, the moment only one rider still in has yet to get through it, that one is out
    void knockOut(Sim& me) {
        if (cut >= (int)cuts.size() || me.out)
            return;
        const float z = W->gates[cuts[(size_t)cut]].z;
        int behind = 0, at = -1;
        float back = 1e9f;
        auto look = [&](const Sim& s, int who) {
            behind += s.p.z < z;
            if (s.p.z < back)
                back = s.p.z, at = who;
        };
        look(me, -1);
        for (size_t i = 0; i < r.size(); i++)
            if (!r[i].out)
                look(r[i].s, (int)i);
        if (behind > 1)
            return;
        gone.push_back(at < 0 ? -1 : r[(size_t)at].who);
        const int gate = cuts[(size_t)cut++] + 1;
        if (at < 0) {
            place = alive(me);
            myCut = gate;
            me.retire();
            me.say("Knocked out", "", 2);
        } else {
            Rival& q = r[(size_t)at];
            q.out = true;
            q.outGate = gate;
            q.s.retire();
            me.say(std::string(PEOPLE[q.who].name) + " is out", std::to_string(alive(me)) + " left", 1);
        }
    }
    // What is done to a rival, by arm, shoulder or anything thrown. Pays the player and says so: half as much each time on
    // the same one, and nothing from the fourth, so that nobody is worth following about. `down`: he fell
    static constexpr long SHOVE_PTS = 500, DOWN_PTS = 2500;
    void felled(Sim& me, int i, bool down) {
        Rival& q = r[(size_t)i];
        const float worth = q.paid < 3 ? 1.f / float(1 << q.paid) : 0;
        q.paid++;
        const long pts = std::lround((down ? DOWN_PTS : SHOVE_PTS) * worth);
        me.earn(pts, (down ? .2f : .07f) * worth, (down ? .3f : .12f) * worth);
        const std::string name = PEOPLE[q.who].name, got = me.scores() && pts ? "+" + Sim::commas(pts) : "";
        if (!down) {
            me.say("Shoved " + name, got, 1);
            return;
        }
        floored++;
        downed++;
        me.say(name + " down", !got.empty() ? got : q.grudge ? "" : "Coming for you", 2);
        q.grudge = true;
    }
    // knocks rival i over, if he is there to be knocked. `mine`: the player's doing. True if he went down
    bool floorRider(Sim& me, int i, const char* why = "Put down", bool mine = true) {
        Rival& q = r[(size_t)i];
        if (q.out || q.s.phase != RIDE || q.s.tumbleT > 0 || q.s.invuln > 1 || q.s.grind >= 0)
            return false;
        const int was = q.s.crashes;
        q.s.crash(why);
        if (q.s.crashes == was)
            return false;
        if (mine)
            felled(me, i, true);
        return true;
    }
    // takes some of the pace off rival i (keep: the share of speed left him) and sets him wobbling for so many seconds
    void hinder(int i, float keep, float shaken) {
        Rival& q = r[(size_t)i];
        if (q.out || q.s.phase != RIDE || q.s.tumbleT > 0)
            return;
        q.s.spd *= keep;
        q.s.wobble = mx(q.s.wobble, shaken);
    }
    // A shove with the arm, asked for by the player. It sends whoever is alongside off his line and off balance; catch him
    // on a hard edge, or before he has steadied himself, and he goes down. Thin air costs a little speed and the time to try again
    static constexpr float ARM = 1.95f;
    void elbow(Sim& me) {
        Rival* at = nullptr;
        float best = ARM;
        for (auto& q : r) {
            const V3 d = q.s.p - me.p;
            const float f = dot(d, headOf(me.dir)), l = dot(d, rightOf(me.dir));
            if (me.phase != RIDE || q.s.phase != RIDE || q.out || me.air || q.s.air || me.grind >= 0 || q.s.grind >= 0 || me.tumbleT > 0 || q.s.tumbleT > 0 || q.s.invuln > 1 ||
                std::fabs(f) > 1.6f || std::fabs(d.y) > 1.2f || std::fabs(l) > best || (me.barging && l * float(me.barge) < 0))
                continue;
            best = std::fabs(l);
            at = &q;
            me.beside = l > 0 ? 1 : -1;
            me.besideT = 0;
        }
        if (!me.barging)
            return;
        if (!at) {
            me.spd *= .975f;
            return;
        }
        Sim& him = at->s;
        const float side = float(me.barge);
        me.bumpT = him.bumpT = 0;
        me.pulse.hit = true;
        me.dir -= side * .02f;
        me.yaw -= side * .02f;
        him.dir += side * .15f;
        him.yaw += side * .15f;
        him.spd *= .92f;
        const int i = int(at - r.data());
        if (him.wobble > 0 || std::fabs(him.lean) > .62f)
            floorRider(me, i);
        else {
            him.wobble = 1.5f;
            felled(me, i, false);
        }
    }
    // shoulders: both are pushed apart, and the faster one pays. A hard one from the side can put a rider down: `down` says who fell
    static bool knock(Sim& a, Sim& b, Sim** down = nullptr) {
        if (a.phase == READY || b.phase == READY || a.grind >= 0 || b.grind >= 0 || a.invuln > 1 || b.invuln > 1)
            return false;
        const float dx = b.p.x - a.p.x, dz = b.p.z - a.p.z, d = std::hypot(dx, dz), room = .82f;
        if (d > room || std::fabs(a.p.y - b.p.y) > 1.3f)
            return false;
        const V3 rt = rightOf(a.dir);
        const float side = dx * rt.x + dz * rt.z >= 0 ? 1.f : -1.f, give = (room - d) * .5f + .01f;
        // how fast each was coming at the other, and whether it was across the board rather than nose to tail
        const V3 n = v3(dx / mx(.01f, d), 0, dz / mx(.01f, d));
        const float closing = dot(headOf(a.dir), n) * a.spd - dot(headOf(b.dir), n) * b.spd;
        const bool across = std::fabs(dot(headOf(a.dir), n)) < .8f;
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
        if (a.deep && b.deep && a.rival != b.rival && across && !a.air && !b.air) { // only the player's knocks: the others sort themselves out
            Sim& you = a.rival ? b : a;
            Sim& him = a.rival ? a : b;
            // whose doing it was is told by the stick: who was steering into whom
            const float youAt = dot(a.rival ? n * -1 : n, rightOf(you.dir)) >= 0 ? 1.f : -1.f, himAt = dot(a.rival ? n : n * -1, rightOf(him.dir)) >= 0 ? 1.f : -1.f;
            const bool yours = you.steerS * youAt > .6f, his = him.steerS * himAt > .4f;
            if (yours && closing > 1.8f) {
                const int was = him.crashes;
                him.crash("Put down");
                if (down && him.crashes > was)
                    *down = &him;
            } else if (!yours && his && closing > 2.0f * you.kit.tough) {
                him.barge = himAt > 0 ? 1 : -1, him.bargeT = 0;
                if (you.wobble > 0) {
                    you.crash("Knocked off your feet");
                    if (down)
                        *down = &you;
                } else {
                    you.wobble = 1.2f / you.kit.tough;
                    you.say("Off balance", "Ride it out", 2);
                }
            }
        }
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
        for (auto& q : r) {
            q.body = blend(q.s.prev, q.s.cur, alpha);
            if (q.s.phase == DONE && !q.out)
                spread(q);
        }
    }
    // over the line they all brake to the same spot: draw each in a place of their own, clear of the player. Only the picture moves
    void spread(Rival& q) const {
        static const float LANE[6] = {-5.6f, -3.4f, -1.2f, 1.2f, 3.4f, 5.6f};
        const float z0 = parked ? park.z : mn(Z_END - 30, Z_FINISH + 34);
        int mine = -1; // the lane the player is standing in
        const float off = (parked ? park.x : W->xc(z0)) - W->xc(z0);
        for (int i = 0; i < 6; i++)
            if (mine < 0 || std::fabs(LANE[i] - off) < std::fabs(LANE[mine] - off))
                mine = i;
        const int lane = q.who % 5 + (q.who % 5 >= mine);
        const float z = z0 + (lane & 1 ? 1.5f : -.4f), x = W->xc(z) + LANE[lane], k = ss(.3f, 2.4f, q.s.doneT);
        Body& b = q.body;
        const float above = b.p.y - W->H(b.p.x, b.p.z);
        b.p.x = lrp(b.p.x, x, k);
        b.p.z = lrp(b.p.z, z, k);
        b.p.y = W->H(b.p.x, b.p.z) + above;
    }
    // the order now; those still on the hill are forecast from where they are
    std::vector<Standing> order(const Sim& me) const {
        std::vector<Standing> o;
        auto guess = [](const Sim& s) { return s.phase == DONE ? s.clock : s.clock + mx(0, s.W->along(Z_FINISH) - s.W->along(s.p.z)) / mx(9.f, .6f * s.spd + .4f * s.W->along(s.p.z) / mx(1.f, s.clock)); };
        if (play == PLAY_KNOCKOUT) { // those still in, then the rest, the last to go first
            if (!me.out)
                o.push_back({-1, guess(me), me.phase == DONE});
            for (auto& q : r)
                if (!q.out)
                    o.push_back({q.who, q.finish >= 0 ? q.finish : mx(guess(q.s), me.phase == DONE ? me.clock + .1f : 0), q.finish >= 0});
            std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time < b.time; });
            for (size_t i = gone.size(); i-- > 0;) {
                Standing s{gone[i], 0, false, myCut};
                for (auto& q : r)
                    if (q.who == gone[i])
                        s.outGate = q.outGate;
                o.push_back(s);
            }
            return o;
        }
        o.push_back({-1, guess(me), me.phase == DONE});
        for (auto& q : r)
            o.push_back({q.who, q.finish >= 0 ? q.finish : mx(guess(q.s), me.phase == DONE ? me.clock - me.fined + q.s.fined + .1f : 0), q.finish >= 0});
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
    int place[NTOUR] = {};     // the player's, event by event; 0 not ridden, or ridden before places were kept
    int best = 0;              // the best finish of a whole tour; it outlasts the tour that set it
    bool over() const { return at >= NTOUR; }
    void restart() {
        const int b = best;
        *this = Tour();
        best = b;
    }
    int finish() const { // the player's place in the table
        const auto t = table();
        return (int)(std::find(t.begin(), t.end(), -1) - t.begin()) + 1;
    }
    void judge() {
        if (over() && (!best || finish() < best))
            best = finish();
    }
    void load(const ReadInt& read) {
        at = std::clamp(read("tourEvent", 0), 0, NTOUR);
        for (int i = 0; i <= NRIVAL; i++)
            pts[i] = read("tourPoints" + std::to_string(i), 0);
        for (int i = 0; i < NTOUR; i++)
            place[i] = i < at ? std::clamp(read("tourPlace" + std::to_string(i), 0), 0, 6) : 0;
        best = std::clamp(read("tourBest", 0), 0, 6);
        judge(); // a tour finished before bests were kept still counts
    }
    void save(const WriteInt& write) const {
        write("tourEvent", at);
        for (int i = 0; i <= NRIVAL; i++)
            write("tourPoints" + std::to_string(i), pts[i]);
        for (int i = 0; i < NTOUR; i++)
            write("tourPlace" + std::to_string(i), place[i]);
        write("tourBest", best);
    }
    void award(const std::vector<Standing>& o) {
        for (size_t i = 0; i < o.size() && i < 6; i++) {
            pts[o[i].who + 1] += TOUR_POINTS[i];
            if (o[i].who < 0 && !over())
                place[at] = (int)i + 1;
        }
        at++;
        judge();
    }
    std::vector<int> table() const { // who, best first
        std::vector<int> t;
        for (int i = -1; i < NRIVAL; i++)
            t.push_back(i);
        std::stable_sort(t.begin(), t.end(), [&](int a, int b) { return pts[a + 1] > pts[b + 1]; });
        return t;
    }
};

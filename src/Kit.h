// DOWNHILL - who rides and what they ride: eight riders and eight boards, what each does to the ride (Sim's Kit), and what
// opens them. No GPU and no window in here.
#pragma once
#include <cstring>
#include <set>
#include "Field.h"

// ---------------------------------------------------------------- riders
// Strengths and weaknesses in per cent, never more than 6 either way, and every rider's add up to nothing: no one is better
struct RiderCard {
    const char *name, *country, *line;
    int speed, turning, air, balance;
    Suit suit; // all zero: the player's own rider, who wears the jacket chosen
    float hud[3];
    float size; // drawn this much of the usual height
    int person; // their place among the five rivals, or -1
    int board;  // the board they bring to the hill
    int need, count;
};
static const int NRIDER = 8;
static const int STAND_IN = 6; // who turns out in place of a rival the player is riding as
static const RiderCard RIDERS[NRIDER] = {
    {"You", "Your own rider", "No sponsor, no manager, no excuses.", 0, 0, 0, 0, {}, {.90f, .42f, .10f}, 1.00f, -1, 0, J_FREE, 0},
    {"Mika", "Finland", "Says little. Mostly arrives first.", 6, -2, -2, -2,
     {{.020f, .150f, .62f, 1}, {.52f, .54f, .56f, 1}, {.75f, .78f, .80f, 1}}, {.30f, .60f, 1.f}, 1.02f, 0, 4, J_MEDALS, 8},
    {"Yuna", "Japan", "Has never met a lip she did not spin off.", -2, 0, 6, -4,
     {{.62f, .035f, .24f, 1}, {.055f, .050f, .075f, 1}, {.66f, .64f, .66f, 1}}, {1.f, .42f, .70f}, .95f, 1, 2, J_SEASON, 2},
    {"Bastien", "France", "Turns beautifully, and will tell you about it.", -2, 6, -4, 0,
     {{.055f, .40f, .075f, 1}, {.16f, .12f, .070f, 1}, {.045f, .20f, .060f, 1}}, {.40f, .90f, .42f}, 1.04f, 2, 6, J_SEASON, 1},
    {"Dax", "United States", "Calls every run a warm up, including the last.", 2, -4, 4, -2,
     {{.74f, .47f, .010f, 1}, {.030f, .055f, .16f, 1}, {.030f, .031f, .034f, 1}}, {1.f, .84f, .20f}, 1.00f, 3, 5, J_GOLDS, 5},
    {"Ingrid", "Norway", "Has not fallen since a winter she will not discuss.", -4, 0, -2, 6,
     {{.25f, .060f, .50f, 1}, {.36f, .37f, .40f, 1}, {.40f, .10f, .62f, 1}}, {.74f, .50f, 1.f}, 1.03f, 4, 1, J_SEASON, 3},
    {"Tama", "New Zealand", "Flew a long way and intends to use all of it.", -2, 4, 2, -4,
     {{.012f, .012f, .014f, 1}, {.020f, .30f, .22f, 1}, {.020f, .30f, .22f, 1}}, {.25f, .85f, .65f}, .98f, -1, 7, J_GOALS, 6},
    {"Noor", "Lebanon", "Learned among cedars, so trees hold no surprises.", 2, 2, -6, 2,
     {{.78f, .76f, .68f, 1}, {.30f, .020f, .050f, 1}, {.30f, .020f, .050f, 1}}, {.95f, .90f, .75f}, .96f, -1, 1, J_SNOWMEN, 8},
};

// ---------------------------------------------------------------- boards: every one gives something up for what it gives
struct BoardCard {
    const char *name, *kind, *line;
    Kit kit; // drag, turn, grip, scrub, pop, spin, float, landing, rail, shake
    int need, count;
    float hud[6]; // top sheet, then its mark
};
static const int NBOARD = 8;
static const BoardCard BOARDS[NBOARD] = {
    {"Daybreak", "All round", "The plain board. Does everything, argues with nothing.",
     {}, J_FREE, 0, {.90f, .62f, .16f, .16f, .17f, .20f}},
    {"Razorline", "Carver", "Holds an edge on ice. Sulks in powder.",
     {1.00f, 1.13f, 1.35f, .55f, .93f, .93f, 1, 1, -.55f, -.03f, 1.05f, 1.10f}, J_MEDALS, 3, {.05f, .10f, .34f, .90f, .14f, .16f}},
    {"Softserve", "Park", "Soft, springy and forgiving. Not in a hurry.",
     {1.09f, 1.06f, .88f, 1.15f, 1.10f, 1.15f, 1, 1, -.15f, .13f, .72f, 1.20f}, J_GOALS, 5, {.95f, .55f, .66f, .55f, .90f, .76f}},
    {"Porpoise", "Powder", "Floats where the others wade. Wide and slow to turn.",
     {1.04f, .91f, .86f, 1.10f, .97f, .90f, 1, 1, 1.00f, .06f, 1.10f, .85f}, J_SNOWMEN, 3, {.02f, .36f, .42f, .92f, .94f, .95f}},
    {"Longshot", "Racer", "Very fast in a straight line. Corners by appointment.",
     {.90f, .84f, 1.12f, .90f, .90f, .84f, 1, 1, 0, -.04f, 1.12f, .90f}, J_GOLDS, 2, {.04f, .04f, .05f, .95f, .70f, .10f}},
    {"Ridgeback", "Freeride", "Heavy and steady. Shrugs off bumps and bad landings.",
     {1.00f, .93f, 1.00f, 1.00f, .95f, .90f, 1, 1, .30f, .15f, .90f, .55f}, J_SEASON, 1, {.20f, .24f, .08f, .86f, .48f, .16f}},
    {"Grasshopper", "Pop", "Jumps at anything. Twitchy when it comes back down.",
     {1.03f, 1.02f, .96f, 1.04f, 1.22f, 1.08f, 1, 1, -.20f, -.08f, 1.15f, 1.15f}, J_SNOWMEN, 12, {.22f, .62f, .10f, .05f, .12f, .05f}},
    {"Hornet", "Extreme", "Fast, sharp and furious. It does not forgive.",
     {.93f, 1.17f, 1.20f, .80f, 1.10f, 1.16f, 1, 1, -.40f, -.24f, 1.50f, 1.50f}, J_GOLDS, 6, {.96f, .80f, .02f, .03f, .03f, .03f}},
};

// ---------------------------------------------------------------- stats: eight, ten steps each, bought with points
// Step 0 is the ride as it always was. Steps only ever add.
static const int NSTAT = 8, STEPS = 10, GIFT = 3; // every rider starts with a few points to place
struct StatCard {
    const char *name, *note;
};
static const StatCard STATS[NSTAT] = {
    {"Speed", "Less drag from the air"}, {"Turning", "The board comes round sooner"},     {"Pop", "A bigger jump"},
    {"Spin", "Faster rotation"},         {"Flips", "Faster somersaults"},                {"Balance", "Calmer on rails and presses"},
    {"Landing", "A crooked landing forgiven"}, {"Toughness", "Bumps and shoves count for less, and up sooner after a fall"},
};

// rider, board and the steps bought, as the sim takes them. You on the Daybreak with nothing bought is the neutral kit exactly
static Kit makeKit(int rider, int board, const int* step = nullptr) {
    const RiderCard& r = RIDERS[std::clamp(rider, 0, NRIDER - 1)];
    Kit k = BOARDS[std::clamp(board, 0, NBOARD - 1)].kit;
    k.flip = k.spin;
    k.drag *= 1 - .01f * r.speed;
    k.turn *= 1 + .01f * r.turning;
    k.pop *= 1 + .005f * r.air;
    k.spin *= 1 + .01f * r.air;
    k.flip *= 1 + .01f * r.air;
    k.land += .012f * r.balance;
    k.rail *= 1 - .02f * r.balance;
    k.shake *= 1 - .02f * r.balance;
    if (step) {
        auto at = [step](int i) { return (float)std::clamp(step[i], 0, STEPS); };
        k.drag *= 1 - .013f * at(0);
        k.turn *= 1 + .015f * at(1);
        k.pop *= 1 + .012f * at(2);
        k.spin *= 1 + .018f * at(3);
        k.flip *= 1 + .018f * at(4);
        k.rail /= 1 + .02f * at(5);
        k.land += .016f * at(6);
        k.tough *= 1 + .02f * at(7);
        k.shake /= 1 + .02f * at(7);
    }
    // the three together go only so far; rider and board alone are well inside all of this
    k.drag = mx(k.drag, .80f), k.turn = mn(k.turn, 1.35f), k.pop = mn(k.pop, 1.40f), k.spin = mn(k.spin, 1.40f), k.flip = mn(k.flip, 1.40f);
    k.land = mn(k.land, .32f), k.rail = mx(k.rail, .65f), k.shake = mx(k.shake, .45f);
    return k;
}
// how far a kit is from the plain one in one stat, in per cent
static float statPct(const Kit& k, int s) {
    const float v[NSTAT] = {1 - k.drag, k.turn - 1, k.pop - 1, k.spin - 1, k.flip - 1, 1 / k.rail - 1, k.land / 1.12f, 1 / k.shake - 1};
    return 100 * v[std::clamp(s, 0, NSTAT - 1)];
}
static Kit boardKit(int board) {
    Kit k = BOARDS[std::clamp(board, 0, NBOARD - 1)].kit;
    k.flip = k.spin;
    return k;
}

// The points and where they went, rider by rider. A point is earned once for each thing done, named by a key, and belongs to
// whoever was riding
struct Stats {
    int step[NRIDER][NSTAT] = {};
    int earned[NRIDER] = {};
    std::set<std::string> paid; // keys paid since the game started; the file holds the rest
    ReadInt read;               // set by load: the settings file, or nothing in a test
    WriteInt write;
    int spent(int r) const {
        int n = 0;
        for (int s : step[r])
            n += s;
        return n;
    }
    int unspent(int r) const { return std::max(0, GIFT + earned[r] - spent(r)); }
    bool any(int r) const { return spent(r) > 0; }
    bool has(const std::string& key) const { return paid.count(key) || (read && read("paid_" + key, 0)); }
    // one point to this rider for this thing, the first time it is done and never again
    bool earn(int rider, const std::string& key) {
        if (rider < 0 || rider >= NRIDER || has(key))
            return false;
        paid.insert(key);
        earned[rider]++;
        if (write) {
            write("paid_" + key, 1);
            write("statEarned" + std::to_string(rider), earned[rider]);
        }
        return true;
    }
    bool add(int r, int s, int d) { // a step bought or handed back, free either way
        if (d > 0 ? !unspent(r) || step[r][s] >= STEPS : !step[r][s])
            return false;
        step[r][s] += d > 0 ? 1 : -1;
        put(r, s);
        return true;
    }
    void respec(int r) {
        for (int s = 0; s < NSTAT; s++)
            step[r][s] = 0, put(r, s);
    }
    void put(int r, int s) const {
        if (write)
            write("stat" + std::to_string(r) + "_" + std::to_string(s), step[r][s]);
    }
    void load(const ReadInt& from, const WriteInt& to) {
        read = from, write = to;
        paid.clear();
        for (int r = 0; r < NRIDER; r++) {
            earned[r] = std::clamp(from("statEarned" + std::to_string(r), 0), 0, 100000);
            for (int s = 0; s < NSTAT; s++)
                step[r][s] = std::clamp(from("stat" + std::to_string(r) + "_" + std::to_string(s), 0), 0, STEPS);
            if (spent(r) > GIFT + earned[r]) // a muddled file: hand it all back
                for (int s = 0; s < NSTAT; s++)
                    step[r][s] = 0;
        }
    }
};

// what is noted beside a record: 0 nothing noted (the plain board and own rider, or a time from before there was a choice)
static int kitCode(int rider, int board, bool stats = false) { return rider || board || stats ? 1 + rider * NBOARD + board + (stats ? 1000 : 0) : 0; }
static std::string kitNote(int code) { // "on the Hornet, as Yuna, with stats"
    const bool stats = code >= 1000;
    code -= stats ? 1000 : 0;
    if (code <= 0 || code > NRIDER * NBOARD)
        return "";
    const int r = (code - 1) / NBOARD, b = (code - 1) % NBOARD;
    std::string s;
    if (b)
        s = std::string("on the ") + BOARDS[b].name;
    if (r)
        s += (s.empty() ? "as " : ", as ") + std::string(RIDERS[r].name);
    if (stats)
        s += s.empty() ? "with stats" : ", with stats";
    return s;
}
static bool riderOpen(const Tally& t, int r) { return r >= 0 && r < NRIDER && t.has(RIDERS[r].need, RIDERS[r].count); }
static bool boardOpen(const Tally& t, int b) { return b >= 0 && b < NBOARD && t.has(BOARDS[b].need, BOARDS[b].count); }
static uint ridersOpen(const Tally& t) {
    uint m = 0;
    for (int i = 0; i < NRIDER; i++)
        m |= (uint)riderOpen(t, i) << i;
    return m;
}
static uint boardsOpen(const Tally& t) {
    uint m = 0;
    for (int i = 0; i < NBOARD; i++)
        m |= (uint)boardOpen(t, i) << i;
    return m;
}

// The five keep their numbers, and so their strength in every table: riding as one of them, the stand-in takes their name and
// colours. Call whenever the rider changes, never part way through an event
static void seatRider(int rider) {
    static const std::array<Person, NRIVAL> own = {PEOPLE[0], PEOPLE[1], PEOPLE[2], PEOPLE[3], PEOPLE[4]};
    for (int i = 0; i < NRIVAL; i++)
        PEOPLE[i] = own[(size_t)i];
    const int p = RIDERS[std::clamp(rider, 0, NRIDER - 1)].person;
    if (p < 0)
        return;
    const RiderCard& in = RIDERS[STAND_IN];
    PEOPLE[p].name = in.name;
    PEOPLE[p].country = in.country;
    PEOPLE[p].suit = in.suit;
    for (int i = 0; i < 3; i++)
        PEOPLE[p].hud[i] = in.hud[i];
}
// the card of whoever has that place now, for their board and height; -1 for a rider of the knockout's own
static int cardOf(int person) {
    for (int i = 0; i < NRIDER; i++)
        if (person >= 0 && person < NPEOPLE && !std::strcmp(RIDERS[i].name, PEOPLE[person].name))
            return i;
    return -1;
}

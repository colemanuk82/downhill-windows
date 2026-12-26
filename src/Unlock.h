// DOWNHILL - mountains as prizes: which are open from the start, what wins each of the others, and whether a mountain in the
// settings file has been played before there was anything to win. Header only, no GPU and no window.
#pragma once
#include "Career.h"
#include "Goals.h"
#include <set>

// open from the start: five easy ones of different kinds, Larkspur Face among them so that free roam is there early.
// A mountain in neither list is one the player put in the courses folder, and is open too
static const char* const MAP_STARTERS[] = {"halden", "ladole", "scrapyard", "powderbirch", "larkface"};

enum PrizeBy { BY_MEDALS, BY_GOALS, BY_LESSONS };
// Two ways to each: the one in `by` for anybody, and the career's: reach an event (season, event), or with season -1
// pass that many seasons
struct MapPrize {
    const char* id;
    PrizeBy by;
    int need;
    int season, event;
};
// from easy to hard, and no two of a kind together
static const MapPrize MAP_PRIZES[] = {
    {"grindelwald", BY_MEDALS, 2, 0, 3},  {"larchbends", BY_LESSONS, 3, 0, 5},   {"lantern", BY_MEDALS, 4, 1, 1},
    {"bruson", BY_GOALS, 6, 1, 0},        {"moonpipe", BY_MEDALS, 7, 1, 2},      {"cedarladder", BY_GOALS, 12, 1, 6},
    {"saasblue", BY_MEDALS, 10, 1, 4},    {"longnight", BY_LESSONS, 7, 1, 3},    {"amberwood", BY_MEDALS, 13, 1, 5},
    {"skyhook", BY_GOALS, 20, 2, 2},      {"chamoisstair", BY_MEDALS, 16, 2, 6}, {"saasblack", BY_GOALS, 28, 2, 1},
    {"cedarchute", BY_MEDALS, 19, 2, 4},  {"schistribs", BY_GOALS, 36, 2, 3},    {"zermatt", BY_MEDALS, 23, 2, 0},
    {"gulch", BY_GOALS, 45, 2, 7},        {"ravenspines", BY_MEDALS, 28, 2, 5},  {"longfall", BY_MEDALS, 34, -1, 2},
};
static const int NPRIZE = (int)std::size(MAP_PRIZES);

struct PrizeState { // what the player has to show
    int medals = 0, goals = 0, lessons = 0;
    int passed = 0, season = 0, at = 0, best[NSEASON] = {};
};
static PrizeState prizeState(const Tally& t, const Career& c) {
    PrizeState s;
    s.medals = t.medals(), s.goals = t.goals, s.lessons = t.lessons;
    s.passed = c.passed, s.season = c.season, s.at = c.at;
    for (int i = 0; i < NSEASON; i++)
        s.best[i] = c.best[i];
    return s;
}
static const MapPrize* mapPrize(const std::string& id) {
    for (const MapPrize& p : MAP_PRIZES)
        if (id == p.id)
            return &p;
    return nullptr;
}
static bool careerReached(const PrizeState& s, const MapPrize& p) {
    if (p.season < 0)
        return s.passed >= p.event;
    return s.best[p.season] > 0 || s.passed > p.season || (s.passed >= p.season && p.event == 0) || (s.season == p.season && s.at >= p.event && s.passed >= p.season);
}
static int prizeHave(const PrizeState& s, const MapPrize& p) { return p.by == BY_MEDALS ? s.medals : p.by == BY_GOALS ? s.goals : s.lessons; }
static bool prizeWon(const PrizeState& s, const MapPrize& p) { return prizeHave(s, p) >= p.need || careerReached(s, p); }
// "2 of 4 medals", for the card of a locked mountain
static std::string prizeText(const PrizeState& s, const MapPrize& p) {
    const char* what = p.by == BY_MEDALS ? "medals" : p.by == BY_GOALS ? "goals" : "lessons passed";
    return std::to_string(std::min(prizeHave(s, p), p.need)) + " of " + std::to_string(p.need) + " " + what;
}
// "or reach event 4 of Home Hills in the career"
static std::string prizeOr(const MapPrize& p) {
    if (p.season < 0)
        return std::string("or pass the ") + SEASONS[p.event - 1].name + " in the career";
    return "or reach event " + std::to_string(p.event + 1) + " of " + SEASONS[p.season].name + " in the career";
}

// Whether the settings file holds anything from that mountain: a record, a medal, a goal, something collected or a camp
// reached. `page` is its page of the record book (Course::book)
static bool mapPlayed(const ReadInt& read, const std::string& id, const std::string& page) {
    for (int p = 0; p < NPLAY; p++)
        if (read(medalKey(p, id), 0) > 0 || read("paid_medal_" + id + "_" + std::to_string(p), 0))
            return true;
    // every page it has had: an older, shorter version of a mountain counts too. A key written at all means it was
    // ridden, a nought included
    std::vector<std::string> pages = {page, id};
    for (int e = 1; e < 10; e++)
        pages.push_back(id + "~" + std::to_string(e));
    for (const std::string& b : pages) {
        for (const char* k : {"bestScore", "bestTimeMs", "racePlace", "raceTimeMs", "itemracePlace", "trialMs", "slalomMs", "cpLeftMs", "cpDist", "koPlace"})
            for (int d = 0; d < NSNOW; d++)
                if (read(recordKey(k, b, d), 0) > 0)
                    return true;
        for (const char* k : {"goals_", "goals2_", "snowmen_", "features_", "secrets_", "trap_", "places_", "cairns_", "runs_", "drops_", "kicks_", "flags_", "rivals_"})
            if (read(k + b, -1) >= 0)
                return true;
        for (int i = 0; i < NGOALKEY; i++)
            if (read("goal_" + std::string(GOAL_KEYS[i]) + "_" + b, 0))
                return true;
    }
    return read("camp_" + id, 1) > 1;
}

// Once a mountain is won it stays won, whatever happens to what won it: kept in the settings file as mapOpen_ID, and
// mapNew_ID until it has been ridden
struct Unlocks {
    bool all = false; // the option "All mountains open"
    std::set<std::string> opened, fresh;
    bool open(const std::string& id) const { return all || !mapPrize(id) || opened.count(id); }
    void load(const ReadInt& read) {
        opened.clear();
        fresh.clear();
        for (const MapPrize& p : MAP_PRIZES) {
            if (read("mapOpen_" + std::string(p.id), 0))
                opened.insert(p.id);
            if (read("mapNew_" + std::string(p.id), 0))
                fresh.insert(p.id);
        }
    }
    // Opens what has been earned or played. Returns the newly opened; `announce`: they are prizes, to be marked NEW
    std::vector<std::string> update(const PrizeState& s, const std::function<bool(const std::string&)>& played, const WriteInt& write, bool announce) {
        std::vector<std::string> out;
        for (const MapPrize& p : MAP_PRIZES) {
            if (opened.count(p.id))
                continue;
            const bool rode = played && played(p.id);
            if (!rode && !prizeWon(s, p))
                continue;
            opened.insert(p.id);
            if (write)
                write("mapOpen_" + std::string(p.id), 1);
            if (announce && !rode && !all) {
                fresh.insert(p.id);
                if (write)
                    write("mapNew_" + std::string(p.id), 1);
                out.push_back(p.id);
            }
        }
        return out;
    }
    void ridden(const std::string& id, const WriteInt& write) {
        if (fresh.erase(id) && write)
            write("mapNew_" + id, 0);
    }
};

// DOWNHILL - the career: three seasons across all twenty-one mountains, a rival to beat in each, and what they have to say
// about it. Points as on the tour; finish a season in the first three to open the next. No GPU and no window in here.
#pragma once
#include "Kit.h"

// every event pays a point for the first three and another for winning it; most have one or two goals of their own
enum CareerGoal { CG_NONE, CG_TOP3, CG_FIRST, CG_NOFALL, CG_GATES, CG_PUTDOWN, CG_TIME, CG_SCORE, CG_SPIN, CG_FLIP };
static const char* const CAREER_GOALS[] = {"", "Finish in the top 3", "Finish first", "Win without a fall", "Make every gate",
                                           "Put a rival down", "Beat the silver medal time", "Reach the silver medal score", "Land a 540 or more", "Land a flip"};
struct RunFacts { // what the player did in one event, for its goals
    int place = 0, falls = 0, gates = 0, of = 0, putDown = 0;
    bool finished = false;
    float time = 0, silverTime = 0;
    long score = 0, silverScore = 0;
    bool flip = false, spin = false;
};
static bool goalMet(int goal, const RunFacts& f) {
    switch (goal) {
    case CG_TOP3: return f.place >= 1 && f.place <= 3;
    case CG_FIRST: return f.place == 1;
    case CG_NOFALL: return f.place == 1 && f.finished && !f.falls;
    case CG_GATES: return f.finished && f.of > 0 && f.gates >= f.of;
    case CG_PUTDOWN: return f.putDown > 0;
    case CG_TIME: return f.finished && f.silverTime > 0 && f.time <= f.silverTime;
    case CG_SCORE: return f.finished && f.silverScore > 0 && f.score >= f.silverScore;
    case CG_SPIN: return f.spin;
    case CG_FLIP: return f.flip;
    }
    return false;
}
struct CareerStop {
    const char* course;
    int play, snow, sky;
    const char* before; // what the season's rival says on the way up
    int extra[2];       // goals of its own
};
struct Season {
    const char *name, *note;
    int rival; // their place among the five
    int level; // how strong everyone is (LEVEL_NAMES)
    const char *hello, *ahead, *behind, *passed, *failed; // at the start; after an event, ahead of them or behind; at the end
    std::vector<CareerStop> stops;
};
static const int NSEASON = 3;
static const Season SEASONS[NSEASON] = {
    {"Home Hills", "Six events close to home, to find out who you are", 2, 0,
     "Welcome. I am Bastien. I would shake your hand, but then you would expect it every time.",
     "Well ridden. I was admiring the view, you understand.",
     "Do not be sad. Somebody has to be second, and I hear it builds character.",
     "You pass. I have written to your mother to say you have prospects.",
     "Not this year. Come back. I will keep the good biscuits.",
     {{"halden", PLAY_RACE, SNOW_NATURAL, SKY_CLEAR, "Six of us, one line. The line is mine, but you may borrow it.", {CG_NOFALL}},
      {"ladole", PLAY_SLALOM, SNOW_NATURAL, SKY_CLEAR, "Slalom. Go round the poles, not through them. People forget.", {CG_GATES}},
      {"scrapyard", PLAY_SCORE, SNOW_NATURAL, SKY_CLOUD, "A park made of old farm machinery. In France we call this a car park.", {CG_FLIP}},
      {"grindelwald", PLAY_TRIAL, SNOW_NATURAL, SKY_CLEAR, "Just you and the clock. The clock does not care about style. I do.", {CG_TIME}},
      {"powderbirch", PLAY_CHECKPOINT, SNOW_POWDER, SKY_SNOWFALL, "Fresh snow, and gates that buy you time. Buy often.", {CG_GATES}},
      {"larchbends", PLAY_RACE, SNOW_NATURAL, SKY_CLOUD, "Last one. I have saved my best turn for it. Possibly two.", {CG_PUTDOWN}}}},
    {"Border Cup", "Seven events, longer drives and less sleep", 1, 1,
     "You are the one Bastien talks about. He talks about most things. I watched your runs instead.",
     "Okay. That was clean. I will be thinking about it on the lift.",
     "Close. You were slow in one place. I know which. I am not telling.",
     "You passed, so you are worth practising against. That is a high compliment here.",
     "Ride the cup again. I liked having someone to chase, or to wait for.",
     {{"bruson", PLAY_TRIAL, SNOW_NATURAL, SKY_CLEAR, "Bruson against the clock. Trust the steep parts. Mostly.", {CG_TIME}},
      {"lantern", PLAY_RACE, SNOW_NATURAL, SKY_CLEAR, "We race past people's windows. Wave if you have time. You will not.", {CG_PUTDOWN, CG_NOFALL}},
      {"moonpipe", PLAY_SCORE, SNOW_ICY, SKY_CLEAR, "The pipe at night. Higher is better until it is very much not.", {CG_SPIN, CG_SCORE}},
      {"longnight", PLAY_CHECKPOINT, SNOW_NATURAL, SKY_CLOUD, "A long one. Eat something first. I brought one rice ball and it is mine.", {CG_GATES}},
      {"saasblue", PLAY_SLALOM, SNOW_POWDER, SKY_CLOUD, "Glacier slalom in deep snow. Turn early and pretend you meant to.", {CG_GATES}},
      {"amberwood", PLAY_KNOCKOUT, SNOW_NATURAL, SKY_CLEAR, "Sixteen riders. The last one through each gate goes home. Do not be polite.", {CG_PUTDOWN}},
      {"cedarladder", PLAY_RACE, SNOW_SLUSH, SKY_SNOWFALL, "Switchbacks in slush. Whoever complains least usually wins.", {CG_NOFALL}}}},
    {"World Circuit", "Eight events on the mountains people warn you about", 3, 2,
     "Hey. Big leagues. I would be nervous if I were you, and I am a little nervous being me.",
     "Alright, alright. That one did not count. It counts, but I am not happy about it.",
     "Do not sweat it. I was only going about sixty per cent. Seventy. Fine, all of it.",
     "World class. I mean it. Tell anyone I said so and I will deny the whole thing.",
     "So close. Run it back. It is lonely up here with only Bastien for company.",
     {{"zermatt", PLAY_RACE, SNOW_ICY, SKY_CLEAR, "Zermatt on ice. Sharp edges, soft landings, no heroics. Well, some.", {CG_NOFALL, CG_TIME}},
      {"saasblack", PLAY_SLALOM, SNOW_NATURAL, SKY_CLEAR, "The black run. It is called that for a reason, and the reason is paperwork.", {CG_GATES, CG_TIME}},
      {"skyhook", PLAY_SCORE, SNOW_POWDER, SKY_CLEAR, "One huge jump. My advice is to land it. That is the whole advice.", {CG_FLIP, CG_SCORE}},
      {"schistribs", PLAY_CHECKPOINT, SNOW_NATURAL, SKY_CLOUD, "Rock ribs and a running clock. Pick a gap and believe in it.", {CG_GATES}},
      {"cedarchute", PLAY_TRIAL, SNOW_NATURAL, SKY_SNOWFALL, "A chute through old trees. They have been there longer. Let them have right of way.", {CG_TIME}},
      {"ravenspines", PLAY_RACE, SNOW_POWDER, SKY_CLEAR, "Spines. If you fall off one side, the other side is no help.", {CG_NOFALL, CG_PUTDOWN}},
      {"chamoisstair", PLAY_SCORE, SNOW_NATURAL, SKY_CLOUD, "A staircase for goats. We are not goats, which is the fun of it.", {CG_SCORE, CG_SPIN}},
      {"gulch", PLAY_KNOCKOUT, SNOW_NATURAL, SKY_STORM, "Last event, bad weather, sixteen riders. I would not be anywhere else. Indoors, maybe.", {CG_PUTDOWN, CG_NOFALL}}}},
};
// riding as the season's own rival, Tama stands in for them and has other things to say
static const char* const TAMA_HELLO = "Your name was taken, so to speak, and I was in the car park. I am the rival now.";
static const char* const TAMA_AHEAD = "Fair. I am only filling in. Still, fair.";
static const char* const TAMA_BEHIND = "Sorry. I did try to lose politely, and then I forgot.";
static const char* const TAMA_PASSED = "Season done. I will hand the job back, slightly used.";
static const char* const TAMA_FAILED = "Again? Good. I have nowhere to be until spring.";
static const char* const TAMA_BEFORE = "Same hill for both of us. I looked at it from the bus, so I am well prepared.";

static const int NSTOPMAX = 8;
struct Career {
    int season = 0, at = 0;
    int pts[NRIVAL + 1] = {}; // the player first, then PEOPLE in order
    int place[NSTOPMAX] = {};
    int passed = 0;           // seasons passed, 0..NSEASON
    int best[NSEASON] = {};   // the best final place in each; 0 not finished
    bool beat = false;        // whether the last event put the player ahead of the rival
    const Season& now() const { return SEASONS[season]; }
    int events() const { return (int)now().stops.size(); }
    bool over() const { return at >= events(); }
    const CareerStop& stop() const { return now().stops[(size_t)std::min(at, events() - 1)]; }
    int open() const { return std::min(passed, NSEASON - 1); } // the furthest season that can be ridden
    void begin(int s) { // a season from its first event
        season = std::clamp(s, 0, open());
        at = 0;
        beat = false;
        for (int& p : pts)
            p = 0;
        for (int& p : place)
            p = 0;
    }
    void next() { // after a season: on to the next if it has opened, else the same again
        if (over())
            begin(passed > season && season + 1 < NSEASON ? season + 1 : season);
    }
    std::vector<int> table() const { // who, best first
        std::vector<int> t;
        for (int i = -1; i < NRIVAL; i++)
            t.push_back(i);
        std::stable_sort(t.begin(), t.end(), [&](int a, int b) { return pts[a + 1] > pts[b + 1]; });
        return t;
    }
    int finish() const {
        const auto t = table();
        return (int)(std::find(t.begin(), t.end(), -1) - t.begin()) + 1;
    }
    // only the player and the five score: the other ten of a knockout are left out of it
    static std::vector<Standing> six(const std::vector<Standing>& o) {
        std::vector<Standing> t;
        for (const Standing& s : o)
            if (s.who < NRIVAL)
                t.push_back(s);
        return t;
    }
    void award(const std::vector<Standing>& all) {
        if (over())
            return;
        const std::vector<Standing> o = six(all);
        beat = false;
        for (size_t i = 0; i < o.size() && i < 6; i++) {
            pts[o[i].who + 1] += TOUR_POINTS[i];
            if (o[i].who < 0) {
                place[at] = (int)i + 1;
                beat = true;
                for (size_t k = 0; k < i; k++)
                    beat &= o[k].who != now().rival;
            }
        }
        at++;
        if (over()) {
            const int f = finish();
            if (!best[season] || f < best[season])
                best[season] = f;
            if (f <= 3)
                passed = std::max(passed, season + 1);
        }
    }
    static std::vector<int> goals(const CareerStop& s) {
        std::vector<int> g{CG_TOP3, CG_FIRST};
        for (int e : s.extra)
            if (e)
                g.push_back(e);
        return g;
    }
    static std::string goalKey(int season, int event, int goal) { return "career_" + std::to_string(season) + "_" + std::to_string(event) + "_" + std::to_string(goal); }
    // ---- what the rival says. `stood`: the rider is the season's rival, so Tama has their place
    static bool stands(int rider, int season) { return RIDERS[std::clamp(rider, 0, NRIDER - 1)].person == SEASONS[season].rival; }
    const char* rivalName() const { return PEOPLE[now().rival].name; }
    const char* before(int rider) const {
        if (stands(rider, season))
            return at == 0 ? TAMA_HELLO : TAMA_BEFORE;
        return at == 0 ? now().hello : stop().before;
    }
    const char* after(int rider) const { // straight after an event
        const bool t = stands(rider, season);
        if (over()) {
            const bool ok = finish() <= 3;
            return t ? (ok ? TAMA_PASSED : TAMA_FAILED) : ok ? now().passed : now().failed;
        }
        return t ? (beat ? TAMA_AHEAD : TAMA_BEHIND) : beat ? now().ahead : now().behind;
    }
    void load(const ReadInt& read) {
        passed = std::clamp(read("careerPassed", 0), 0, NSEASON);
        season = std::clamp(read("careerSeason", 0), 0, open());
        at = std::clamp(read("careerEvent", 0), 0, events());
        for (int i = 0; i <= NRIVAL; i++)
            pts[i] = std::max(0, read("careerPoints" + std::to_string(i), 0));
        for (int i = 0; i < NSTOPMAX; i++)
            place[i] = i < at ? std::clamp(read("careerPlace" + std::to_string(i), 0), 0, 6) : 0;
        for (int i = 0; i < NSEASON; i++)
            best[i] = std::clamp(read("careerBest" + std::to_string(i), 0), 0, 6);
        beat = read("careerBeat", 0) != 0;
    }
    void save(const WriteInt& write) const {
        write("careerPassed", passed);
        write("careerSeason", season);
        write("careerEvent", at);
        for (int i = 0; i <= NRIVAL; i++)
            write("careerPoints" + std::to_string(i), pts[i]);
        for (int i = 0; i < NSTOPMAX; i++)
            write("careerPlace" + std::to_string(i), place[i]);
        for (int i = 0; i < NSEASON; i++)
            write("careerBest" + std::to_string(i), best[i]);
        write("careerBeat", beat);
    }
};

// ---------------------------------------------------------------- how the others did in the events the tour has no table for
static std::vector<Standing> trialTable(const Par& par, float mine, int level, uint seed, int star) {
    std::vector<Standing> o{{-1, mine, true}};
    for (int i = 0; i < NRIVAL; i++) {
        const float luck = u01(hashu(seed * 41u + (uint)i * 389u)) - .5f;
        o.push_back({i, par.race * PEOPLE[i].slalom * (level == 0 ? 1.09f : level == 2 ? .985f : 1.03f) * (i == star ? .985f : 1.f) + luck * .04f * par.race, true});
    }
    std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time < b.time; });
    return o;
}
// checkpoint: `time` holds the seconds left over the line, so more is better and none is out of time
static std::vector<Standing> checkpointTable(const Par& par, float mine, int level, uint seed, int star) {
    std::vector<Standing> o{{-1, mine, true}};
    for (int i = 0; i < NRIVAL; i++) {
        const float luck = u01(hashu(seed * 43u + (uint)i * 271u)) - .5f;
        const float silver = par.limit(PLAY_CHECKPOINT, 2) * (level == 0 ? .45f : level == 2 ? 1.1f : .8f);
        o.push_back({i, mx(0.f, silver - (PEOPLE[i].slalom - 1) * par.full + luck * 5 + (i == star ? 1.2f : 0.f)), true});
    }
    std::stable_sort(o.begin(), o.end(), [](const Standing& a, const Standing& b) { return a.time > b.time; });
    return o;
}

// DOWNHILL for Windows - a downhill score attack. C++20, Win32, Vulkan. The ride, the course, the rider, the replays and the sound are the
// Mac game's own files in ../src. This file holds what src/Game.mm holds: the game's states, the offline modes, and the window.
//   Downhill                 play
//   Downhill --test          deterministic physics self-test, no GPU, no audio; non-zero exit on failure
//   Downhill --highlight FILE.mp4 [--vertical]   render the winning trick from a deterministic descent
//   Downhill --proof DIR     offscreen frames of the real game as PNGs, then GPU timings for the whole run on stderr
//   Downhill --test-modes    the same for rivals, slalom, practice and snow, on the mountain asked for
//   Downhill --test-bots     riders who try to win by doing next to nothing, pressing for ever or never letting go of a grab
//   Downhill --proof-modes DIR  pictures of every mode and its screens
//   Downhill --proof-voice FILE.wav  every line of the announcer in turn over the game's sound, with its length and level
//   Downhill --proof-options DIR  pictures of every page of the options, at three shapes of screen
//   Downhill --proof-life DIR  pictures of the chairlift, animals, people, machines and weather (Life.h)
//   Downhill --bench         360 live-paced ticks down the course, no window. --bench-hd for 1920x1080, --bench-4k for 3840x2160.
//   Downhill --ride-bench N  ride for N seconds in a window and report presentation times. Add --fullscreen for full screen.
//   Downhill --stats         play, with frame rate, GPU time and internal resolution on stderr every two seconds
//   ... --tour                with --ride-bench: first change mountains, twice round the list
//   ... --behind              with --ride-bench: stay under other windows and never take the keyboard
//   ... --course NAME         which mountain, for any of these: halden, or a file in the courses folder
//   ... --mode NAME           score, race, trial, slalom, practice, freeride, checkpoint or knockout, with --ride-bench and --proof-modes
//   ... --snow N              0 natural, 1 powder, 2 icy, 3 slush
//   ... --tier N              hold one quality tier, 0 (finest) to 8 (lightest)
//   ... --dlss N              0 off, 1 DLAA, 2 quality, 3 balanced, 4 performance, 5 ultra performance
//   ... --framegen 0|1        frame generation in the window
#include "Compat.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdarg>
#include <filesystem>
#include <functional>
#include "Movie.h"
#include "Gpu.h"
#include "../src/SnowAudio.h" // Include before the abbreviated macros in Shared.metal.
#include "Music.h"
#include "Voice.h"
#include "Renderer.h"
#include "../src/Field.h"
#include "Bots.h"
#include "../src/Goals.h"
#include "Photo.h"
#include "UI.h"
#include "Pads.h"
#include "FilmExport.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "third_party/stb_image_write.h"

// ================================================================ the game, independent of window and GPU
static std::vector<Course> gCourses; // Halden and the surveys, filled by listCourses
// The ini's "mode" number. The tour was 6 before there were more modes and stays 6, so the later ones are written one up
static int savedPlay(int play) { return play == NPLAY ? PLAY_CHECKPOINT : play >= PLAY_CHECKPOINT ? play + 1 : play; }
static int playSaved(int v) { return v == PLAY_CHECKPOINT ? (int)NPLAY : std::clamp(v > PLAY_CHECKPOINT ? v - 1 : v, 0, NPLAY - 1); }
// Every mountain's page of the record book, and what they add up to
static RecordsView gatherRecords(const ReadInt& read, const std::string& here) {
    RecordsView v;
    for (const Course& c : gCourses) {
        BookRow r;
        r.name = c.name;
        r.rec.load(read, c.id, c.book());
        r.can[PLAY_RACE] = c.mode == MODE_RACE || c.mode == MODE_PARK;
        r.can[PLAY_SLALOM] = c.mode == MODE_RACE && !c.zigzag;
        r.can[PLAY_CHECKPOINT] = r.can[PLAY_KNOCKOUT] = c.mode == MODE_RACE;
        r.snowmen = c.mode != MODE_PIPE && c.mode != MODE_AIR;
        r.here = c.id == here;
        v.tally.add(r.rec);
        v.rows.push_back(r);
    }
    return v;
}
static bool gPadShown = false; // the proofs show a controller's buttons
struct Game {
    World* W;
    Sim sim;
    replay::Recorder reel;
    replay::Player playback;
    Mode returnMode = M_RESULTS;
    bool autoReplay = true;
    void restore() {
        reel.restoreTracks(sim);
        mode = returnMode;
        modeT = 0;
        open = 0;
        spaceBlock = true;
        playback = replay::Player{};
    }
    void watch() {
        if (!reel.best || mode == M_TITLE || mode == M_REPLAY)
            return;
        if (mode == M_RIDE) {
            if (sim.phase != RIDE)
                return;
            pause();
        }
        returnMode = mode == M_PAUSE ? M_PAUSE : M_RESULTS;
        playback.begin(W, reel.best);
        mode = M_REPLAY;
        modeT = 0;
        hudA = pauseA = resA = titleA = 0;
    }
    CamRig cam;
    Mode mode = M_TITLE;
    Best best;
    // ---- modes
    int play = PLAY_SCORE; // chosen in the menu; NPLAY is the tour
    int event = PLAY_SCORE; // what is being ridden
    int level = 1;
    bool deep = false; // the full set of tricks; the window turns it on
    Field field;
    Ghost ghost;
    Par par;
    Tour tour;
    struct {
        float trial = 0, slalom = 0;
        int race = 0;
        float raceTime = 0;
        int raceLevel = 0; // the rival strength, from 1, that the best place was won against; 0 not known
        bool fresh = false;
        int medal = 0; // won by the run just ended, 0 if it was held already
        long wasScore = 0; // what there was to beat before that run
        float wasTime = 0;
        float left = 0; // checkpoint: the most seconds left over the line, or 0 and `dist` the furthest it has got, m
        float dist = 0;
        int knock = 0, knockLevel = 0; // knockout: best place, and against which rivals as for a race
    } rec;
    int tock = -1; // checkpoint: the last whole second a tick was sounded for
    bool ticked = false; // and on this step
    // ---- the record book, as much of it as a ride touches
    MountainRecord book; // this mountain's page
    Totals totals;
    Tally tally; // over every mountain
    uint goals0 = 0, men0 = 0, jackets0 = 0; // what was done, and which jackets open, as the run began
    int falls0 = 0, jacket = 0;
    bool cameHome = false; // the results came up on this tick
    bool showBook = false; // the records screen
    float bookA = 0;
    uint jacketsOpen() const {
        uint m = 0;
        for (int j = 0; j < NJACKET; j++)
            m |= (uint)tally.open(j) << j;
        return m;
    }
    std::vector<Standing> result; // as it stood when the results came up
    bool marked = false, home = false; // home: the tour event just ridden has been counted
    V3 mark{};
    float markYaw = 0, markSpd = 0;
    int beep = -1; // countdown heard this tick: 3 2 1, 0 the start
    bool touring() const { return play == NPLAY; }
    void menuHome() { // back to the title, whatever was going on
        reel.reset();
        playback = replay::Player{};
        field.clear();
        photo.on = false;
        showBook = false;
        event = PLAY_SCORE;
        sim.play = PLAY_SCORE;
        sim.reset(W);
        body = sim.cur;
        marked = scored = false;
        mode = M_TITLE;
        modeT = 0;
        open = 0;
        acc = 0;
        spaceBlock = true;
    }
    void setMark() {
        if (mode != M_RIDE || (event != PLAY_PRACTICE && event != PLAY_FREE) || sim.phase != RIDE)
            return;
        marked = true;
        mark = sim.p;
        markYaw = sim.dir;
        markSpd = mx(5.f, mn(sim.spd, 24.f));
        sim.say("Marked", "", 1);
    }
    void toMark() {
        if (mode != M_RIDE || !marked || sim.phase == READY)
            return;
        sim.phase = RIDE;
        sim.doneT = 0;
        sim.nextGate = 0;
        scored = false;
        sim.dropIn(mark.x, mark.z, markYaw, markSpd);
        sim.respawns = std::max(1, sim.respawns); // the camera cuts with him
        sim.say("Back at the mark", "", 0);
    }
    // the clock that counts, whatever is being ridden
    float ridden() const { return sim.clock + sim.penalty; }
    void settle() { // the results come up: close the table, and count it if this was a tour event
        const uint day = hashu((uint)(CO.id.size() * 131 + CO.id[0] * 17 + CO.id.back()) + (uint)SNOWDAY * 7u + (touring() ? 100u + (uint)tour.at : 0u));
        result.clear();
        if (event == PLAY_RACE || event == PLAY_KNOCKOUT)
            result = field.order(sim);
        else if (event == PLAY_SLALOM)
            result = slalomTable(par, ridden(), level, day);
        else if (touring())
            result = trickTable(par, sim.score, level, day);
        if (touring() && !home) {
            tour.award(result);
            home = true;
        }
    }
    // the run is over: put what it did in the book
    void keepRun() {
        totals.runs++;
        rec.fresh = best.fresh = false;
        rec.medal = 0;
        if (event == PLAY_PRACTICE || event == PLAY_FREE)
            return;
        int won = 0;
        if (event == PLAY_TRIAL || event == PLAY_SLALOM) {
            float& was = event == PLAY_TRIAL ? rec.trial : rec.slalom;
            const float t = ridden();
            rec.wasTime = was;
            won = par.medal(event, t, 0);
            if (was <= 0 || t < was) {
                was = t;
                rec.fresh = true;
                ghost.keep(t);
            }
        } else if (event == PLAY_CHECKPOINT) {
            const float got = sim.out ? 0 : sim.left;
            rec.wasTime = rec.left;
            rec.wasScore = (long)rec.dist;
            won = par.medal(event, got, 0);
            if (got > rec.left)
                rec.left = got, rec.fresh = true;
            if (sim.out && sim.p.z > rec.dist) {
                rec.dist = sim.p.z;
                rec.fresh |= rec.left <= 0;
            }
        } else if (event == PLAY_KNOCKOUT) {
            const int place = field.place;
            won = knockoutMedal(place);
            rec.wasScore = rec.knock;
            if (!rec.knock || place < rec.knock || (place == rec.knock && level + 1 > rec.knockLevel)) {
                rec.fresh = !rec.knock || place < rec.knock;
                rec.knock = place, rec.knockLevel = level + 1;
            }
        } else if (event == PLAY_RACE) {
            const int place = field.place;
            won = place <= 3 ? place : 0;
            rec.wasTime = rec.raceTime;
            // a better place, or the same one against stronger riders
            if (!rec.race || place < rec.race || (place == rec.race && level + 1 > rec.raceLevel))
                rec.race = place, rec.raceLevel = level + 1;
            if (rec.raceTime <= 0 || sim.clock < rec.raceTime)
                rec.raceTime = sim.clock, rec.fresh = true;
        } else {
            rec.wasScore = best.score;
            won = par.medal(event, 0, sim.score);
            if (sim.score > best.score) {
                best = {sim.score, sim.clock, true};
                rec.fresh = true;
            }
        }
        int& held = book.medal[event];
        if (won && (!held || won < held)) {
            tally.golds += (won == 1) - (held == 1);
            tally.silvers += (won == 2) - (held == 2);
            tally.bronzes += (won == 3) - (held == 3);
            held = rec.medal = won;
        }
        book.ridden[event] = true;
    }
    int placed() const {
        for (size_t i = 0; i < result.size(); i++)
            if (result[i].who < 0)
                return (int)i + 1;
        return 0;
    }
    static std::string ordinal(int n) { return std::to_string(n) + (n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"); }
    static std::string clockOf(float t) {
        char b[32];
        const int m = (int)(t / 60);
        snprintf(b, sizeof b, "%d:%05.2f", m, t - m * 60);
        return b;
    }
    static Row standing(int place, int who, const std::string& value, const std::string& extra) {
        Row r;
        r.place = std::to_string(place);
        r.name = who < 0 ? "You" : PEOPLE[who].name;
        r.value = value;
        r.extra = extra;
        r.dot = who < 0 ? WHITE : Col{PEOPLE[who].hud[0], PEOPLE[who].hud[1], PEOPLE[who].hud[2]};
        r.me = who < 0;
        return r;
    }
    static std::string secsLeft(float t) {
        char b[32];
        snprintf(b, sizeof b, "%.1f s left", t);
        return b;
    }
    static std::string metres(float z) { return Sim::commas(std::lround(z)) + " m"; }
    void describe(Menu& m) const { // what the title says about the choice made
        m.play = play;
        for (int i = 0; i < NPLAY; i++)
            m.can[i] = canPlay(i, *W);
        m.can[NPLAY] = true;
        m.snow = SNOW_NAMES[SNOWDAY];
        m.snowNote = SNOW_NOTES[SNOWDAY];
        m.rivals = play == PLAY_RACE || play == PLAY_SLALOM || play == PLAY_KNOCKOUT || play == NPLAY ? LEVEL_NAMES[level] : "";
        m.best = m.goal = m.event = m.goals = m.bestNote = m.tourBest = "";
        m.tourOver = false;
        m.tour.clear();
        m.jacket = jacket;
        static const char* const HOUR[4] = {"Daylight", "Golden hour", "Dusk", "Moonlight"};
        m.weather = WEATHER_TURN > 0 ? "Clearing" : WEATHER_TURN < 0 ? "Closing in" : WEATHER_NAMES[WEATHER];
        m.weatherNote = WEATHER_TURN > 0 ? "A storm that blows itself out" : WEATHER_TURN < 0 ? "Clear at the top, wild at the bottom" : WEATHER_NOTES[WEATHER];
        m.hour = HOUR[std::clamp(CO.light, 0, 3)];
        m.hourNote = CO.asMade < 0 || CO.light == CO.asMade ? "As this mountain was made" : "";
        if (play == PLAY_SCORE || play == PLAY_PRACTICE || play == PLAY_FREE) {
            int n = 0;
            for (size_t i = 0; i < goals.list.size(); i++)
                n += (goals.done >> i) & 1u;
            m.goals = "Goals " + std::to_string(n) + " of " + std::to_string(goals.list.size());
        }
        m.medal = 0;
        if (touring()) {
            auto where = [&](const TourStop& t) {
                for (auto& n : *courseNames)
                    if (n.first == t.course)
                        return n.second;
                return std::string(t.course);
            };
            m.tourOver = tour.over();
            if (tour.over()) {
                m.event = "Tour finished. You came " + ordinal(tour.finish());
            } else {
                const TourStop& t = TOUR[tour.at];
                m.event = "Event " + std::to_string(tour.at + 1) + " of " + std::to_string(NTOUR) + ":  " + PLAY_NAMES[t.play] + ", " + where(t) + ", " + SNOW_NAMES[t.snow];
            }
            for (int i = 0; i < NTOUR; i++) {
                Row r;
                r.place = std::to_string(i + 1);
                r.name = std::string(PLAY_NAMES[TOUR[i].play]) + ", " + where(TOUR[i]);
                r.value = i < tour.at ? (tour.place[i] ? ordinal(tour.place[i]) : "Ridden") : i == tour.at ? "Next" : "";
                r.me = i == tour.at;
                m.tour.push_back(r);
            }
            if (tour.at > 0 && !tour.over())
                m.tourBest = "On points you are " + ordinal(tour.finish());
            if (tour.best)
                m.tourBest += (m.tourBest.empty() ? "" : "   ·   ") + std::string("Best tour finish ") + ordinal(tour.best);
            return;
        }
        if (play == PLAY_SCORE) {
            if (best.score > 0)
                m.best = Sim::commas(best.score);
            m.medal = par.medal(play, 0, best.score);
            if (m.medal != 1 && par.score > 0)
                m.goal = std::string(MEDALS[m.medal ? m.medal - 1 : 3]) + " " + Sim::commas(par.target(m.medal ? m.medal - 1 : 3));
        } else if (play == PLAY_TRIAL || play == PLAY_SLALOM) {
            const float t = play == PLAY_TRIAL ? rec.trial : rec.slalom;
            if (t > 0)
                m.best = clockOf(t);
            m.medal = par.medal(play, t, 0);
            if (m.medal != 1 && canPlay(play, *W))
                m.goal = std::string(MEDALS[m.medal ? m.medal - 1 : 3]) + " " + clockOf(par.limit(play, m.medal ? m.medal - 1 : 3));
        } else if (play == PLAY_CHECKPOINT) {
            if (rec.left > 0)
                m.best = secsLeft(rec.left);
            else if (rec.dist > 0)
                m.best = "Reached " + metres(rec.dist);
            m.medal = par.medal(play, rec.left, 0);
            const int next = m.medal ? m.medal - 1 : 3;
            if (m.medal != 1 && canPlay(play, *W))
                m.goal = std::string(MEDALS[next]) + (next == 3 ? ": reach the finish" : " " + secsLeft(par.limit(play, next)));
        } else if (play == PLAY_KNOCKOUT) {
            if (rec.knock > 0)
                m.best = ordinal(rec.knock);
            m.medal = knockoutMedal(rec.knock);
            if (rec.knockLevel >= 1 && rec.knockLevel <= NLEVELS) {
                std::string who = LEVEL_NAMES[rec.knockLevel - 1];
                who[0] = (char)(who[0] - 'A' + 'a');
                m.bestNote = "against " + who;
            }
        } else if (play == PLAY_RACE && rec.race > 0) {
            m.best = ordinal(rec.race);
            m.medal = rec.race <= 3 ? rec.race : 0;
            if (rec.raceLevel >= 1 && rec.raceLevel <= NLEVELS) {
                std::string who = LEVEL_NAMES[rec.raceLevel - 1];
                who[0] = (char)(who[0] - 'A' + 'a');
                m.bestNote = "against " + who;
            }
            if (rec.raceTime > 0)
                m.bestNote += (m.bestNote.empty() ? "" : ", ") + clockOf(rec.raceTime);
        }
    }
    const std::vector<std::pair<std::string, std::string>>* courseNames = nullptr;
    void fill(Board& b) const { // the results screen
        b = Board();
        b.more = true;
        b.next = touring() ? (tour.over() ? "Tour results" : "Next event") : "Ride again";
        b.kicker = std::string(PLAY_NAMES[event]) + ", " + CO.name;
        if (touring())
            b.kicker = "World Tour, event " + std::to_string(tour.at) + " of " + std::to_string(NTOUR) + "   ·   " + b.kicker;
        const std::string snow = SNOW_NAMES[SNOWDAY];
        auto fact = [&](const std::string& k, const std::string& v) { b.facts.push_back({k, v}); };
        auto line = [&](const std::string& t, Col c) { b.lines.push_back({t, c}); };
        auto secs = [](float t) {
            char q[32];
            snprintf(q, sizeof q, "%.2f s", t);
            return std::string(q);
        };
        auto margin = [&](float t, float was) { // against the best as it stood
            if (was <= 0)
                return std::string(rec.fresh ? "Personal best" : "");
            return t < was ? "Personal best by " + secs(was - t) : secs(t - was) + " off your best of " + clockOf(was);
        };
        const int me = placed();
        const char* const down = sim.crashes ? "Down the mountain" : "Down in one piece";
        if (event == PLAY_RACE) {
            b.head = me == 1 ? "First down the mountain" : me <= 3 ? "On the podium" : "In the pack";
            b.big = ordinal(me);
            b.note = clockOf(sim.clock);
            if (rec.wasTime > 0)
                b.note += sim.clock < rec.wasTime ? "   " + secs(rec.wasTime - sim.clock) + " inside your best" : "   " + secs(sim.clock - rec.wasTime) + " off your best";
            b.medal = me <= 3 ? me : 0;
            if (me > 1 && me <= (int)result.size()) {
                const int n = me > 3 ? 3 : me - 1;
                line(std::string(MEDALS[n]) + " was " + ordinal(n) + " place: " + secs(mx(.01f, result[(size_t)me - 1].time - result[(size_t)n - 1].time)) + " ahead of you", ICE);
            }
        } else if (event == PLAY_CHECKPOINT) {
            b.head = sim.out ? "Out of time" : "Made it";
            b.big = sim.out ? metres(sim.p.z) : secsLeft(sim.left);
            if (sim.out)
                b.note = rec.fresh ? "Furthest yet, of " + metres(Z_FINISH) : "of " + metres(Z_FINISH);
            else
                b.note = rec.wasTime <= 0 ? "First time down" : sim.left > rec.wasTime ? "Personal best by " + secs(sim.left - rec.wasTime) : secs(rec.wasTime - sim.left) + " short of your best";
            b.medal = sim.out ? 0 : par.medal(event, sim.left, 0);
            const int got = par.medal(event, rec.left, 0), n = got ? got - 1 : 3;
            if (got == 0)
                line("Bronze for reaching the finish", ICE);
            else if (got != 1)
                line(std::string(MEDALS[n]) + " at " + secsLeft(par.limit(event, n)), ICE);
        } else if (event == PLAY_KNOCKOUT) {
            b.head = sim.out ? "Knocked out " + ordinal(me) : me == 1 ? "Last rider standing" : me == 2 ? "Beaten to the line" : ordinal(me) + " to the line";
            b.big = ordinal(me);
            b.note = "of " + std::to_string(NPEOPLE + 1);
            b.medal = knockoutMedal(me);
            if (me > 1) {
                const int n = me > 6 ? 3 : me > 3 ? 2 : 1;
                line(n == 3 ? "Bronze for the last six" : n == 2 ? "Silver for the last three" : "Gold for winning it", ICE);
            }
        } else if (event == PLAY_SLALOM || event == PLAY_TRIAL) {
            const float t = ridden(), held = event == PLAY_TRIAL ? rec.trial : rec.slalom;
            b.head = event == PLAY_TRIAL ? (rec.fresh ? "Fastest yet" : "Against the clock")
                     : sim.missed == 0 ? "Every gate" : sim.missed == 1 ? "One gate missed" : std::to_string(sim.missed) + " gates missed";
            b.big = clockOf(t);
            b.note = margin(t, rec.wasTime);
            b.medal = par.medal(event, t, 0);
            const int got = par.medal(event, held, 0), n = got ? got - 1 : 3;
            if (got != 1 && par.limit(event, n) > 0)
                line(std::string(MEDALS[n]) + " at " + clockOf(par.limit(event, n)) + ": " + secs(mx(.01f, t - par.limit(event, n))) + " to find", ICE);
        } else if (event == PLAY_SCORE) {
            b.head = par.verdict(sim.score);
            if (b.head == "First descent")
                b.head = "A run to remember";
            else if (b.head == "Down in one piece")
                b.head = down;
            b.big = Sim::commas(sim.score);
            const long was = rec.wasScore;
            b.note = rec.fresh ? (was > 0 ? "Personal best by " + Sim::commas(sim.score - was) : "Personal best")
                     : was <= 0 ? "" : sim.score == was ? "Level with your best" : Sim::commas(was - sim.score) + " short of your best of " + Sim::commas(was);
            b.medal = par.medal(event, 0, sim.score);
            const int got = par.medal(event, 0, best.score), n = got ? got - 1 : 3;
            if (got != 1 && par.score > 0)
                line(std::string(MEDALS[n]) + " at " + Sim::commas(par.target(n)) + ": " + Sim::commas(mx(0L, par.target(n) - sim.score)) + " more needed", ICE);
        } else {
            b.head = down;
            b.big = clockOf(sim.clock);
        }
        b.medalNew = rec.medal && rec.medal == b.medal;
        if (goaling()) { // what this run got done
            std::string did;
            for (size_t i = 0; i < goals.list.size(); i++)
                if (((goals.done & ~goals0) >> i) & 1u)
                    did += (did.empty() ? "Goal done: " : ", ") + goals.list[i].text;
            const int men = countBits(goals.found & ~men0, goals.men.size());
            if (men)
                did += (did.empty() ? "" : "   ·   ") + std::to_string(men) + (men == 1 ? " snowman found" : " snowmen found");
            if (!did.empty())
                line(did, MINT);
            else if (!goals.list.empty())
                line("Goals " + std::to_string(countBits(goals.done, goals.list.size())) + " of " + std::to_string(goals.list.size()) +
                         (goals.men.empty() ? "" : "   ·   Snowmen " + std::to_string(countBits(goals.found, goals.men.size())) + " of " + std::to_string(goals.men.size())),
                     WHITE);
        }
        for (int j = 0; j < NJACKET; j++)
            if (((jacketsOpen() & ~jackets0) >> j) & 1u) {
                line(std::string("New jacket: ") + JACKETS[j].name, WARM);
                break;
            }
        if (!result.empty() && event == PLAY_KNOCKOUT) { // six of sixteen: the winner and those round the player
            b.rowsTitle = "Result";
            const int n = (int)result.size(), from = std::clamp(me - 4, 1, n - 5);
            for (int k = 0; k < 6; k++) {
                const int i = k == 0 ? 0 : from + k - 1;
                const Standing& s = result[(size_t)i];
                b.rows.push_back(standing(i + 1, s.who, s.outGate ? "Out at gate " + std::to_string(s.outGate) : clockOf(s.time), ""));
            }
        } else if (!result.empty()) {
            b.rowsTitle = "Result";
            for (size_t i = 0; i < result.size(); i++) {
                const Standing& s = result[i];
                const bool pts = event == PLAY_SCORE;
                char gap[24] = "";
                if (i && !pts)
                    snprintf(gap, sizeof gap, "+%.2f", s.time - result[0].time);
                if (touring())
                    snprintf(gap, sizeof gap, "%d pts", TOUR_POINTS[i]);
                b.rows.push_back(standing((int)i + 1, s.who, pts ? Sim::commas((long)s.time) : clockOf(s.time), gap));
            }
        }
        if (event == PLAY_SCORE)
            fact("Time", UI::clockS(sim.clock));
        if (event != PLAY_SLALOM && NGATE && event != PLAY_FREE)
            fact("Gates", std::to_string(sim.gatesHit) + " of " + std::to_string(NGATE));
        if (event == PLAY_SLALOM)
            fact("Gates", std::to_string(sim.gatesHit) + " of " + std::to_string(W->poles.size()));
        if (event != PLAY_SLALOM)
            fact("Best trick", sim.bestTrick ? sim.bestName + (event == PLAY_SCORE ? ", " + Sim::commas(sim.bestTrick) : "") : "None");
        fact("Top speed", std::to_string((int)std::lround(sim.maxSpeed * (mph ? 2.236936f : 3.6f))) + (mph ? " mph" : " km/h"));
        fact("Falls", std::to_string(sim.crashes));
        fact("Snow", snow);
        if (touring()) {
            b.tourTitle = tour.over() ? "Final standings" : "Tour standings";
            const auto t = tour.table();
            for (size_t i = 0; i < t.size(); i++)
                b.tour.push_back(standing((int)i + 1, t[i], std::to_string(tour.pts[t[i] + 1]), ""));
        }
    }
    bool showHUD = true, muted = false, spaceBlock = true, scored = false;
    Input in;
    double acc = 0, wall = 0;
    float alpha = 1, modeT = 0, hudA = 0, pauseA = 0, titleA = 1, resA = 0, open = 0, optA = 0;
    bool options = false, mph = false; // the options screen is up; speeds in miles an hour
    Body body{};
    Pulse heard; // what the last tick did, for the sound
    // ---- things to do on a mountain, and the lens let loose
    Goals goals;
    int goalWon = -1, manWon = -1;  // this tick
    Photo photo;
    bool goaling() const { return !touring() && (event == PLAY_SCORE || event == PLAY_PRACTICE || event == PLAY_FREE); }
    void boot(World* w) {
        W = w;
        goals.plan(*w);
        goals.tune(*w);
        photo.on = false;
        sim.reset(w);
        body = sim.cur;
        cam.update(*W, sim, body, .016f, 0, true);
    }
    void go(bool snap) {
        tock = -1;
        reel.reset();
        playback = replay::Player{};
        const int next = touring() ? event : canPlay(play, *W) ? play : PLAY_SCORE;
        if (sim.phase != READY || sim.play != next || next != PLAY_SCORE || sim.deep != deep) {
            const bool same = sim.phase == READY && next != PLAY_SLALOM;
            sim.play = event = next;
            sim.deep = deep;
            sim.reset(W);
            if (!same)
                open = 0;
            snap |= !same;
        }
        event = next;
        playback.play = next;
        field.begin(W, sim, next, level, &par);
        ghost.begin();
        goals.begin(sim);
        result.clear();
        rec.fresh = false;
        rec.medal = 0;
        marked = home = showBook = false;
        goals0 = goals.done, men0 = goals.found;
        jackets0 = jacketsOpen();
        falls0 = 0;
        beep = -1;
        if (!field.holding())
            sim.start();
        mode = M_RIDE;
        modeT = 0;
        spaceBlock = true;
        scored = false;
        acc = 0;
        if (snap) {
            body = sim.cur;
            cam.update(*W, sim, body, .016f, (float)wall, true);
        }
        W->standUp();
        sim.topples = deep;
    }
    void restart() {
        sim.reset(W);
        go(true);
        open = 0;
        pauseA = resA = 0;
    }
    void act(Act a) {
        if (a == A_WATCH)
            watch();
        else if (a == A_SKIP && mode == M_REPLAY)
            restore();
        else if (a == A_START) {
            if (mode == M_TITLE)
                go(false);
            else if (mode == M_RESULTS)
                restart();
        } else if (a == A_RESUME) {
            if (mode == M_PAUSE) {
                photo.on = false;
                mode = M_RIDE;
                spaceBlock = true;
            }
        } else if (a == A_RESTART) {
            if (mode != M_TITLE && !home) // a tour event counts once
                restart();
        } else if (a == A_MUTE)
            muted = !muted;
        else if (a == A_MENU) {
            if (mode == M_PAUSE || mode == M_RESULTS)
                menuHome();
        } else if (a == A_MARK)
            setMark();
        else if (a == A_RETURN) {
            if (mode != M_RIDE)
                return;
            if (marked && (event == PLAY_PRACTICE || event == PLAY_FREE))
                toMark();
            else if (sim.respawn())
                sim.respawns = std::max(1, sim.respawns);
        }
        else if (a >= A_PLAY0 && a <= A_PLAY0 + NPLAY && mode == M_TITLE) {
            if (a == A_PLAY0 + NPLAY || canPlay(a - A_PLAY0, *W))
                play = a - A_PLAY0;
        }
    }
    void pause() {
        if (mode == M_REPLAY) {
            restore();
            return;
        }
        if (mode == M_RIDE && (sim.phase == RIDE || field.holding())) {
            mode = M_PAUSE;
            // Losing the device or focus while crouched must not launch a jump on resume.
            sim.prevJump = false;
            sim.load = 0;
            sim.flipAsk = 0;
        }
    }
    // returns true once per run, on the tick the score becomes final: a quick restart after the line still keeps a best
    bool tick(float dt, const Input& raw) {
        dt = mn(dt, .1f);
        if (mode == M_REPLAY) {
            heard = Pulse();
            modeT += dt;
            if (modeT >= playback.clip->duration())
                restore();
            else
                playback.seek(modeT);
            return false;
        }
        in = raw;
        if (spaceBlock) {
            if (!raw.jump)
                spaceBlock = false;
            in.jump = false;
        }
        bool done = false;
        beep = goalWon = manWon = -1;
        ticked = false;
        cameHome = false;
        heard = Pulse();
        modeT += dt;
        open = mn(1, open + dt * 2.4f);
        if (mode != M_PAUSE) {
            wall += dt;
            acc += dt;
            while (acc >= Sim::DT) {
                const size_t stamps = sim.stamps.size();
                const int respawns = sim.respawns;
                sim.step(in);
                if (sim.respawns != respawns)
                    sim.stamps.clear();
                if (mode == M_RIDE)
                    reel.record(sim, stamps);
                if (event == PLAY_CHECKPOINT && mode == M_RIDE && sim.phase == RIDE && sim.left < 5 && (int)std::ceil(sim.left) != tock) {
                    tock = (int)std::ceil(sim.left);
                    ticked = true;
                }
                if (event == PLAY_RACE || event == PLAY_PRACTICE || event == PLAY_KNOCKOUT) {
                    const int was = (int)std::ceil(field.count);
                    field.step(sim, Sim::DT);
                    if (field.bumped >= 0 && sim.phase == RIDE)
                        sim.say(std::string("Bumped ") + PEOPLE[field.bumped].name, "", 0);
                    const int now = (int)std::ceil(mx(0, field.count));
                    if (now != was && now <= 3)
                        beep = now;
                }
                if (event == PLAY_TRIAL || event == PLAY_SLALOM)
                    ghost.record(sim);
                if (deep && mode == M_RIDE && goaling()) {
                    const uint had = goals.found;
                    if (const int won = goals.step(sim); won >= 0) {
                        goalWon = won;
                        sim.say(goals.list[(size_t)won].text, "Goal done", 1);
                    } else if (goals.found != had) {
                        manWon = goals.foundNow;
                        tally.snowmen++;
                        int n = 0;
                        for (size_t k = 0; k < goals.men.size(); k++)
                            n += (goals.found >> k) & 1u;
                        sim.say("Snowman found", std::to_string(n) + " of " + std::to_string(goals.men.size()), 1);
                    }
                }
                if (mode == M_RIDE) { // all told
                    if (sim.phase == RIDE)
                        totals.metres += sim.spd * Sim::DT;
                    totals.falls += std::max(0, sim.crashes - falls0);
                    falls0 = sim.crashes;
                    totals.air = mx(totals.air, sim.longestAir);
                    if (sim.bestTrick > totals.trick)
                        totals.trick = sim.bestTrick, totals.trickName = sim.bestName;
                }
                acc -= Sim::DT;
            }
            alpha = (float)(acc / Sim::DT);
            body = blend(sim.prev, sim.cur, alpha);
            field.show(alpha);
            cam.update(*W, sim, body, dt, (float)std::fmod(wall, 4096),
                       sim.trailReset && sim.phase == RIDE && sim.respawns > 0 && sim.fade > .8f);
            heard = sim.pulse;
            sim.pulse = Pulse();
            if (sim.phase == DONE && !scored) {
                scored = done = true;
                keepRun();
            }
            if (mode == M_RIDE && sim.phase == DONE && sim.doneT > 2.1f) {
                mode = M_RESULTS;
                cameHome = true;
                modeT = 0;
                settle();
                if (W->life && event != PLAY_RACE) { // confetti for a medal; a race has set its own
                    Board b;
                    fill(b);
                    W->life->medal = b.medal;
                }
                if (autoReplay && reel.best && event == PLAY_SCORE)
                    watch();
            }
        }
        auto to = [&](float& a, bool on, float k) { a += ((on ? 1.f : 0.f) - a) * (1 - std::exp(-k * dt)); };
        to(titleA, mode == M_TITLE, 5);
        to(hudA, mode == M_RIDE, 5);
        to(pauseA, mode == M_PAUSE, 14);
        to(resA, mode == M_RESULTS, 5);
        to(optA, options, 14);
        to(bookA, showBook, 14);
        return done;
    }
    double simT() const { return sim.time - (1 - alpha) * Sim::DT; }
    float fade() const { return ss(0, 1, open) * (1 - .92f * ss(0, 1, sim.fade)); }
    void draw(UI& ui, int w, int h, float mx_, float my_) {
        if (gPadShown)
            ui.pad = &xbox;
        ui.begin(w, h, mx_, my_);
        if (mode == M_REPLAY) {
            ui.playing(playback.clip->title, modeT, playback.clip->duration());
            return;
        }
        if (photo.on && mode == M_PAUSE) {
            if (photo.letters)
                ui.lens(1);
            return;
        }
        ui.goals.clear();
        for (size_t i = 0; goaling() && i < goals.list.size(); i++)
            ui.goals.push_back({goals.list[i].text, ((goals.done >> i) & 1u) != 0});
        ui.snowmen.clear();
        if (goaling() && !goals.men.empty())
            ui.snowmen = "Snowmen found: " + std::to_string(countBits(goals.found, goals.men.size())) + " of " + std::to_string(goals.men.size());
        // the next medal, for the HUD
        ui.target.clear();
        ui.targetPassed = false;
        if (event == PLAY_SCORE && par.score > 0) {
            const int got = par.medal(event, 0, std::max(best.score, sim.score)), n = got ? got - 1 : 3;
            if (got != 1)
                ui.target = std::string(MEDALS[n]) + " " + Sim::commas(par.target(n));
        } else if (event == PLAY_TRIAL || event == PLAY_SLALOM) {
            const int got = par.medal(event, event == PLAY_TRIAL ? rec.trial : rec.slalom, 0), n = got ? got - 1 : 3;
            if (got != 1 && par.limit(event, n) > 0) {
                ui.target = std::string(MEDALS[n]) + " " + clockOf(par.limit(event, n));
                ui.targetPassed = ridden() > par.limit(event, n);
            }
        }
        const float under = 1 - optA; // the menus make way for the options
        if (titleA * under * (1 - bookA) > .01f)
            describe(ui.menu), ui.title(titleA * under * (1 - bookA), mode == M_TITLE ? modeT : 9);
        if (bookA > .01f && titleA > .01f)
            ui.records(bookA * titleA);
        if (showHUD && hudA > .01f)
            ui.hud(sim, field, event == PLAY_TRIAL || event == PLAY_SLALOM ? &ghost : nullptr, hudA, cam.out, marked);
        if (resA * under > .01f)
            fill(ui.board), ui.results(resA * under, mode == M_RESULTS ? modeT : 9);
        if (pauseA * under > .01f)
            ui.pause(pauseA * under);
        if (reel.best && (mode == M_PAUSE || mode == M_RESULTS) && !options)
            ui.clipActions(mode == M_PAUSE ? pauseA : resA * ss(.8f, 1.2f, modeT));
        if (optA > .01f)
            ui.options(optA);
    }
    void render(Renderer& r, MTLCommandBuffer cb, MTLTexture target, const UIBatch& ui) {
        r.suit = JACKETS[std::clamp(jacket, 0, NJACKET - 1)].suit;
        if (mode == M_REPLAY)
            playback.draw(r, cb, target, ui);
        else {
            for (auto& q : field.r)
                if (!q.out || q.s.doneT < Field::GONE) // one knocked out turns faint as he leaves, then is gone
                    r.guests.push_back({q.body, PEOPLE[q.who].suit, q.out && q.s.doneT > Field::GONE * .5f, q.who});
            r.puffs = field.puffs;
            Body g;
            if ((event == PLAY_TRIAL || event == PLAY_SLALOM) && sim.phase == RIDE && ghost.at(sim.clock - (1 - alpha) * Sim::DT, g) && len(g.p - body.p) > 1.2f)
                r.guests.push_back({g, {}, true, NRIVAL});
            r.frame(cb, target, sim, body, photo.on && mode == M_PAUSE ? photo.cam() : cam.out, simT(), wall, fade(), ui);
        }
    }
};

// ================================================================ handing frames to the GPU
static int gTier = -1, gRideSeconds = 0, gDlss = -1, gGenerate = -1; // the tier adapts unless one is asked for
static std::string gCourse;
static int gPlay = -1, gSnow = -1; // a mode and a condition from the command line
static bool gStats = false, gFullScreen = false, gBehind = false, gTour = false, gSnap = false;

// The window benchmark measures display callbacks independently of simulation ticks and submissions.
// Only enabled by --ride-bench. The drawable owns its callback until presentation, including at shutdown.
struct Presentations {
    std::mutex guard;
    std::vector<double> times;
    double start = 0;
    bool interrupted = false; // main thread only
    void record(double t) {
        if (t <= 0)
            return;
        std::lock_guard<std::mutex> lock(guard);
        times.push_back(t);
    }
    void report() {
        std::lock_guard<std::mutex> lock(guard);
        if (interrupted) {
            fprintf(stderr, "Ride interrupted. Keep the game window in front for a display measurement.\n");
            return;
        }
        std::sort(times.begin(), times.end());
        if (times.size() < 2 || times.back() <= times.front()) {
            fprintf(stderr, "No usable presentation timestamps.\n");
            return;
        }
        std::vector<double> gaps;
        int late = 0;
        for (size_t i = 1; i < times.size(); ++i) {
            double ms = (times[i] - times[i - 1]) * 1000;
            gaps.push_back(ms);
            late += ms > 25;
        }
        std::sort(gaps.begin(), gaps.end());
        double span = times.back() - times.front();
        fprintf(stderr,
                "display: %zu frames over %.3f s, %.2f fps, median %.2f ms, p95 %.2f ms, max %.2f ms, %d intervals "
                "over 25 ms\n",
                times.size(), span, gaps.size() / span, gaps[gaps.size() / 2], gaps[gaps.size() * 95 / 100],
                gaps.back(), late);
    }
};
static Presentations displayTimes;

// Optional in-game meter. A completed command buffer may still miss a display refresh.
struct DisplayMeter {
    std::mutex guard;
    double first = 0, last = 0, fps = 0;
    int intervals = 0;
    void reset() {
        std::lock_guard<std::mutex> lock(guard);
        first = last = fps = 0;
        intervals = 0;
    }
    void record(double t) {
        std::lock_guard<std::mutex> lock(guard);
        if (t <= last)
            return;
        if (!last || t - last > 1) {
            first = t;
            intervals = 0;
            fps = 0;
        } else {
            ++intervals;
            if (t - first >= .99) {
                fps = intervals / (t - first);
                intervals = 0;
                first = t;
            }
        }
        last = t;
    }
    double rate() {
        std::lock_guard<std::mutex> lock(guard);
        return fps;
    }
};
static DisplayMeter meter;
struct Took {
    float gpu = -1, turn = -1;
};
// Never waits. Turnaround runs from commit (or the end of our previous frame) to completion, so it counts time lost to other work on the GPU.
static void submit(Renderer& R, MTLCommandBuffer cb, Took* rec) {
    Renderer* r = &R;
    const double t0 = nowS();
    r->busy.fetch_add(1);
    cb.addCompletedHandler([=](CmdImpl& c) {
        if (c.failed) {
            if (!r->lost.exchange(true))
                fprintf(stderr, "GPU: the device was lost\n");
        } else {
            const double p = r->lastEnd.exchange(c.endTime);
            const float g = (float)(c.gpuTime * 1000), t = (float)((c.endTime - std::max(t0, p)) * 1000);
            r->gpuMs.store(g);
            r->turnMs.store(t);
            if (rec) {
                rec->gpu = g;
                rec->turn = t;
            }
        }
        r->done.fetch_add(1);
        r->busy.fetch_sub(1);
    });
    cb.commit();
}
// Sets the drawing size for a window: DLSS decides when it is on, the quality tier otherwise.
static bool fit(Renderer& R, int dw, int dh, int upscaling) {
    int w, h;
    if (upscaling > 0 && dlss.canUpscale && dlss.size(upscaling, dw, dh, w, h))
        return R.resize(w, h, dw, dh);
    Renderer::budget(dw, dh, R.ql.scale, w, h);
    return R.resize(w, h);
}
// A slow frame must not force every subsequent frame to wait for the next display tick.
// Keep one frame queued at most. Input and simulation still advance if both slots are busy.
static bool roomFor(const Renderer& R) {
    return R.busy.load() < 2;
}

// ================================================================ the mountains
static void listCourses() { // Halden, then whatever surveys lie in the courses folder
    gCourses = {Course::halden()};
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((exeFolder() + L"courses\\*.course").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::vector<std::wstring> names;
    do
        names.push_back(d.cFileName);
    while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        Course c;
        const std::wstring p = exeFolder() + L"courses\\" + n;
        if (c.describe(std::filesystem::path(p)) && GetFileAttributesW((p.substr(0, p.size() - 6) + L"dhc").c_str()) != INVALID_FILE_ATTRIBUTES)
            gCourses.push_back(c);
        else
            fprintf(stderr, "Course file %ls was not understood\n", n.c_str());
    }
    static const auto rank = [](const Course& c) { return (c.mode == MODE_RACE ? 0 : 4) + (c.level == "Easy" ? 0 : c.level == "Medium" ? 1 : c.level == "Hard" ? 2 : 3); };
    std::stable_sort(gCourses.begin() + 1, gCourses.end(), [](const Course& a, const Course& b) { return rank(a) < rank(b); }); // mountains, gentlest first, then the parks
}
// Reads the whole survey into play. The world has to be built afterwards.
static bool pickCourse(int i) {
    Course c = gCourses[(size_t)i];
    if (i && !c.survey(std::filesystem::path(exeFolder() + L"courses\\" + wide(c.id) + L".dhc")))
        return false;
    CO = std::move(c);
    return true;
}
static int findCourse(const std::string& id) {
    for (size_t i = 0; i < gCourses.size(); i++)
        if (gCourses[i].id == id)
            return (int)i;
    return -1;
}

// ================================================================ --test
static int gFail = 0;
static void check(bool ok, const char* what, const char* fmt, ...) {
    char b[256];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    printf("%s  %-34s %s\n", ok ? "pass" : "FAIL", what, b);
    if (!ok)
        gFail++;
}
static void runFor(Sim& s, float sec, const Input& in) {
    for (int i = 0; i < (int)(sec * 120); i++)
        s.step(in);
}
static void place(Sim& s, World& W, float x, float z, float spd, float dir) {
    s.p = v3(x, W.H(x, z), z);
    s.dir = s.yaw = dir;
    s.spd = spd;
    s.air = false;
    s.vy = 0;
    s.steerS = 0;
    s.stampOn = false;
    s.nextGate = 0;
    while (s.nextGate < NGATE && W.gates[s.nextGate].z <= z)
        s.nextGate++;
    float gx, gz;
    W.grad(x, z, .45f, gx, gz);
    s.vy = (gx * std::sin(dir) + gz * std::cos(dir)) * spd;
}
static Input demoInput(const Sim& s);
// Any course: can it be ridden, are its gates and jumps where a rider can use them, and does everything come out the same twice?
static int courseTest() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    W.plantFar();
    const float drop = W.H(W.xc(0), 0) - W.H(W.xc(Z_FINISH), Z_FINISH);
    printf("%s, %s: drop %.0f m over %.0f m, %d gates, %d kickers, %d drops, %zu + %zu trees, %zu rocks\n", CO.name.c_str(), CO.place.c_str(), drop, Z_FINISH, NGATE,
           (int)KICKS.size(), NDROP, W.nearT.size(), W.farT.size(), W.rocks.size());
    float up = 0, steep = 0, cross = 0, worst = 0;
    int n = 0;
    for (float z = 6; z < Z_FINISH; z += 2) {
        bool built = false;
        for (auto& k : KICKS)
            built |= z > k.z - k.L - 8 && z < k.z + 8;
        for (auto& d : DROPS)
            built |= z > d.z - d.len - 8 && z < d.z + 8;
        const float c = W.xc(z), s = (W.H(W.xc(z + 5), z + 5) - W.H(W.xc(z - 5), z - 5)) / 10;
        float nx = 1, nz = 0; // across: along x, or on a winding mountain square to the line
        if (CO.bendy) {
            const float d = (W.xc(z + 5) - W.xc(z - 5)) / 10;
            nx = 1 / std::hypot(1.f, d), nz = -d * nx;
            built |= std::fabs(W.xc(z + 8) - 2 * c + W.xc(z - 8)) / 64 * nx * nx * nx > 1.f / 150; // banked on purpose
        }
        const float x = std::fabs(W.H(c + 7 * nx, z + 7 * nz) - W.H(c - 7 * nx, z - 7 * nz)) / 14;
        built |= !PIPES.empty() && z > PIPES[0].z0 - 5 && z < PIPES[0].z1 + 5;
        if (!built) {
            if (s > up)
                printf("      uphill %.2f at z %.0f\n", s, z);
            up = mx(up, s);
            steep = mn(steep, s);
            cross += x;
            if (x > worst)
                worst = x;
            n++;
        }
    }
    check(up < .02f, "all downhill", "steepest %.0f%%", -steep * 100);
    if (CO.zigzag) { // a real switchback: hairpins that turn the rider right round
        int pins = 0, leg = 0;
        for (float z = 0; z < Z_FINISH; z += 2) {
            const float a = W.spineYaw(z);
            const int now = a > .96f ? 1 : a < -.96f ? -1 : 0; // 55 degrees either side: 110 between
            if (now && now != leg) {
                pins += leg != 0;
                leg = now;
            }
        }
        check(pins >= 8, "a real switchback", "%d hairpins, %.1f km to ride", pins, W.along(Z_FINISH) / 1000);
    }
    check(worst < .30f, "level enough across", "mean %.1f%%, worst %.0f%%", cross / n * 100, worst * 100);
    Input none;
    auto run = [&](Sim& s, bool tricks, bool log) {
        s.reset(&W);
        s.start();
        int n = 0;
        while (s.phase == RIDE && n++ < 120 * 700) {
            const int c = s.crashes, g = s.nextGate, k = s.gatesHit, q = s.respawns, h = s.grinds;
            const bool air = s.air;
            const float t = s.airT;
            s.step(autopilot(s, tricks));
            if (log && air && !s.air && t > .5f)
                printf("      z %4.0f  air %.2f s  impact %.2f  %.1f m/s  %s\n", s.p.z, t, s.landA, s.spd, s.call.t < .05f ? s.call.a.c_str() : "");
            if (log && s.crashes > c)
                printf("      z %4.0f  fall: %s\n", s.p.z, s.call.a.c_str());
            if (log && s.grinds > h)
                printf("      z %4.0f  on rail %d (%s)\n", s.p.z, s.lastRail, Sim::railName(W.rails[(size_t)s.lastRail].type, s.slide));
            if (log && s.respawns > q)
                printf("      z %4.0f  brought back\n", s.p.z);
            if (log && s.nextGate > g && s.gatesHit == k)
                printf("      z %4.0f  gate %d missed\n", s.p.z, s.nextGate);
        }
        runFor(s, 6, none);
    };
    Sim a, b, c, d;
    run(a, true, true);
    run(b, true, false);
    run(c, false, true);
    d.reset(&W);
    d.start();
    for (int i = 0; d.phase == RIDE && i < 120 * 700; i++)
        d.step(none);
    const float far_ = W.along(Z_FINISH); // the metres ridden: the fall, except on a switchback
    check(a.phase == DONE && a.clock > far_ * .031f && a.clock < far_ * (CO.mode == MODE_RACE ? .076f : CO.mode == MODE_PIPE ? .17f : .11f), "full run, tricks", "%.1f s, top %.0f km/h", a.clock, a.maxSpeed * 3.6f);
    check(a.crashes + a.respawns <= (CO.mode == MODE_RACE ? 1 : 2) && a.gatesHit >= NGATE - 3, "line is rideable", "%d falls, %d rescues, %d of %d gates", a.crashes, a.respawns, a.gatesHit, NGATE);
    check(a.trickScore > 1500 && a.longestAir > 1.0f, "jumps give air", "%ld points, best %s, %.2f s", a.trickScore, a.bestName.c_str(), a.longestAir);
    check(a.score == b.score && a.clock == b.clock, "deterministic", "score %ld both times", a.score);
    check(c.phase == DONE && c.crashes + c.respawns <= (CO.mode == MODE_RACE ? 1 : 2) && c.gatesHit >= NGATE - 3, "full run, no tricks", "%.1f s, %d gates", c.clock, c.gatesHit);
    if (!W.rails.empty())
        check(a.grinds > 0, "rails can be reached", "%d of %zu pieces started, longest %.1f s; no tricks %d, %.1f s", a.grinds, W.rails.size(), a.longestGrind, c.grinds, c.longestGrind);
    if (!W.rails.empty()) { // put a rider on every one in turn: once balancing, once just standing there
        int heads = 0, held = 0, fell = 0, hard = 0;
        float longest = 0, stood = 0;
        for (size_t i = 0; i < W.rails.size(); i++) {
            const World::Rail& r = W.rails[i];
            bool head = true;
            for (auto& q : W.rails)
                head &= len(q.b - r.a) >= .6f;
            if (!head)
                continue;
            heads++;
            for (int pass = 0; pass < 2; pass++) {
                Sim s;
                s.reset(&W);
                s.start();
                s.p = r.a + r.d * .4f;
                s.p.y = r.top(.4f) + .1f;
                s.v = r.d * 19 + UP * ((r.b.y - r.a.y) / r.L * 19 - 1);
                s.spd = 19;
                s.dir = s.yaw = std::atan2(r.d.x, r.d.z);
                s.air = true;
                s.airT = .3f;
                while (s.nextGate < NGATE && W.gates[s.nextGate].z <= s.p.z)
                    s.nextGate++;
                bool on = false;
                float t = 0;
                for (int k = 0; k < 120 * 25; k++) {
                    s.step(pass ? none : autopilot(s, false));
                    if (s.grind >= 0)
                        on = true, t = s.grindT;
                    else if (on || k > 60)
                        break;
                }
                const bool ok = on && !s.crashes;
                if (pass == 0) {
                    held += ok;
                    longest = mx(longest, t);
                    if (!ok)
                        printf("      rail %zu (z %.0f) %s\n", i, r.a.z, on ? "could not be held" : "could not be reached");
                    for (int k = 0; k < 120 * 3; k++) // and the way off it
                        s.step(autopilot(s, false));
                    if (ok && s.crashes) {
                        hard++;
                        printf("      rail %zu (z %.0f) ends badly: %s\n", i, r.a.z, s.call.a.c_str());
                    }
                } else if (s.crashes)
                    fell++, stood += t;
            }
        }
        check(held == heads && hard == 0, "every rail can be ridden", "%d of %d held to the end, longest %.1f s; %d bad exits", held, heads, longest, hard);
        printf("      without balancing: %d of %d falls, after %.1f s on average\n", fell, heads, fell ? stood / fell : 0);
    }
    check(d.phase == DONE, "hands off still finishes", "%.1f s, %d falls, %d rescues", d.clock, d.crashes, d.respawns);
    check(a.spd < 1 && a.p.z < Z_END + 40, "stops after the finish", "%.1f m/s at z %.0f", a.spd, a.p.z);
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}
// The other ways down: a race run to the end, the slalom, the snow, and a day of practice.
static void tricksTest(World& W);
static void clockTest(World& W, const Par& par);
static void knockoutTest(World& W, const Par& par);
static int modesTest() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    const double t0 = nowS();
    Par par;
    par.measure(W);
    printf("%s: %zu slalom gates from z %.0f, %zu nets, %d watching, measured in %.2f s\n", CO.name.c_str(), W.poles.size(), W.poleZ, W.nets.size(), W.crowdN, nowS() - t0);
    printf("      race %.1f s, slalom %.1f s, score %ld (gold %ld)\n", par.race, par.slalom, par.score, par.target(1));
    if (canPlay(PLAY_SLALOM, W)) {
        const Sim s = Par::ride(W, PLAY_SLALOM, false);
        check(s.phase == DONE && s.missed <= 1 && s.crashes == 0, "slalom can be ridden", "%.1f s, %d of %zu gates, %d falls", s.clock, s.gatesHit, W.poles.size(), s.crashes);
        Sim n;
        n.play = PLAY_SLALOM;
        n.reset(&W);
        n.start();
        for (int i = 0; n.phase == RIDE && i < 120 * 700; i++)
            n.step(Input());
        check(n.phase == DONE && n.missed > (int)W.poles.size() / 4, "gates have to be turned for", "%d missed going straight", n.missed);
    }
    auto race = [&](int level, uint seed, Sim& me, Field& f, int& hits) {
        me = Sim();
        me.deep = true; // as the window rides it
        me.play = PLAY_RACE;
        me.reset(&W);
        f.R.s = seed;
        f.begin(&W, me, PLAY_RACE, level);
        float lead = 0;
        for (int i = 0; i < 120 * 700 && (me.phase != DONE || me.doneT < 12); i++) {
            me.step(me.phase == RIDE ? autopilot(me, false, .5f) : Input());
            f.step(me, Sim::DT);
            hits += f.bumped >= 0;
            for (auto& q : f.r)
                lead = mx(lead, std::fabs(q.s.p.z - me.p.z));
        }
        return lead;
    };
    if (canPlay(PLAY_RACE, W)) {
        for (int level = 0; level < NLEVELS; level++) {
            Sim me, again;
            Field f, f2;
            int hits = 0, h2 = 0;
            const float lead = race(level, 90210, me, f, hits);
            int home = 0, falls = 0, back = 0;
            for (auto& q : f.r)
                home += q.finish > 0, falls += q.s.crashes, back += q.s.respawns;
            const auto o = f.order(me);
            int place = 0;
            printf("      ");
            for (size_t i = 0; i < o.size(); i++) {
                printf("%s %.1f  ", o[i].who < 0 ? "PLAYER" : PEOPLE[o[i].who].name, o[i].time);
                if (o[i].who < 0)
                    place = (int)i + 1;
            }
            printf("\n");
            check(me.phase == DONE && home >= 4, LEVEL_NAMES[level], "place %d, %d of 5 home, %d falls, %d brought back, %d knocks, spread %.0f m", place, home, falls, back, hits, lead);
            race(level, 90210, again, f2, h2);
            check(again.clock == me.clock && f2.r[0].s.p.z == f.r[0].s.p.z, "same race twice", "%.3f s", me.clock);
        }
    }
    {
        Sim me;
        me.play = PLAY_PRACTICE;
        me.reset(&W);
        Field f;
        f.begin(&W, me, PLAY_PRACTICE, 1);
        me.start();
        double seen = 0, ticks = 0;
        for (int i = 0; i < 120 * 700 && me.phase == RIDE; i++) {
            me.step(autopilot(me, true));
            f.step(me, Sim::DT);
            ticks++;
            for (auto& q : f.r)
                if (std::fabs(q.s.p.z - me.p.z) < 90) {
                    seen++;
                    break;
                }
        }
        check(me.phase == DONE && seen / ticks > .3, "practice has company", "someone within 90 m for %.0f%% of the run", 100 * seen / ticks);
        me.dropIn(W.xc(100), 100, W.spineYaw(100), 12);
        me.phase = RIDE;
        runFor(me, 2, Input());
        check(me.p.z > 110 && me.phase == RIDE, "back to a mark", "riding on at z %.0f", me.p.z);
    }
    tricksTest(W);
    clockTest(W, par);
    knockoutTest(W, par);
    {
        const double t1 = nowS();
        Goals g;
        g.plan(W);
        g.tune(W);
        const double took = nowS() - t1;
        std::string all;
        for (auto& q : g.list)
            all += q.text + "; ";
        printf("      %s(%zu snowmen, %.2f s)\n", all.c_str(), g.men.size(), took);
        Sim s;
        s.rival = s.deep = true;
        s.play = PLAY_SCORE;
        s.reset(&W);
        s.start();
        g.begin(s);
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            s.step(autopilot(s, true));
            s.stamps.clear();
            g.step(s);
        }
        g.step(s);
        check(g.list.size() == 5 && g.done != 31u && countBits(g.done, 5) <= 4, "goals", "a tidy run meets %d of %zu", countBits(g.done, 5), g.list.size());
    }
    const int day = SNOWDAY;
    for (int d = 0; d < NSNOW; d++) {
        SNOWDAY = d;
        const Sim s = Par::ride(W, PLAY_SCORE, true);
        check(s.phase == DONE && s.crashes + s.respawns <= 3, SNOW_NAMES[d], "%.1f s, top %.0f km/h, %d falls, %ld points", s.clock, s.maxSpeed * 3.6f, s.crashes, s.score);
    }
    SNOWDAY = day;
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}
// Checkpoint and knockout, ridden as the window rides them: the clock that runs down, and the field that loses one at a gate
static void clockTest(World& W, const Par& par) {
    if (!canPlay(PLAY_CHECKPOINT, W))
        return;
    float total = Par::BANK;
    for (float g : par.give)
        total += g;
    printf("      checkpoint: %.0f s in the bank and %.1f s at %zu gates; gold %.1f s left, silver %.1f\n", Par::BANK, total - Par::BANK, par.give.size(), par.limit(PLAY_CHECKPOINT, 1),
           par.limit(PLAY_CHECKPOINT, 2));
    auto ride = [&](int how) { // 0 does nothing, 1 only tucks, 2 rides tidily, 3 tidily with flips
        Sim s;
        s.deep = true;
        s.play = PLAY_CHECKPOINT;
        s.reset(&W);
        Field f;
        f.begin(&W, s, PLAY_CHECKPOINT, 1, &par);
        s.start();
        float low = 99;
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            Input in;
            if (how == 1)
                in.up = 1;
            s.step(how < 2 ? in : autopilot(s, true, 0, how == 3));
            s.stamps.clear();
            low = mn(low, s.left);
        }
        printf("      %-12s %s at z %.0f of %.0f, %d of %d gates, %.1f s left, least %.1f, %.1f s ridden\n",
               how == 0 ? "nothing" : how == 1 ? "tuck" : how == 2 ? "tidy" : "flips", s.out ? "out of time" : "finished", s.p.z, Z_FINISH, s.gatesHit, NGATE, s.left, low, s.clock);
        return s;
    };
    const Sim none = ride(0), tuck = ride(1), tidy = ride(2);
    ride(3);
    check(none.out && none.phase == DONE && none.p.z < Z_FINISH * .5f, "doing nothing runs out of time", "at z %.0f", none.p.z);
    check(tuck.out && tuck.p.z < Z_FINISH * .75f, "so does only tucking", "at z %.0f", tuck.p.z);
    check(!tidy.out && tidy.p.z >= Z_FINISH && tidy.left > 1 && tidy.left < 16, "a tidy rider gets there", "%.1f s left", tidy.left);
}
static void knockoutTest(World& W, const Par& par) {
    if (!canPlay(PLAY_KNOCKOUT, W))
        return;
    struct Ran {
        int place = 0, at = 0, left = 0; // where he came, the gates passed when out, riders in at the end
        bool orderly = true;
        float clock = 0, mark = 0;
        std::vector<int> gone;
    };
    auto ride = [&](int how, int level, uint seed) { // 0 does nothing, 1 rides tidily, 2 the same but falls early
        Sim me;
        me.deep = true;
        me.play = PLAY_KNOCKOUT;
        me.reset(&W);
        Field f;
        f.R.s = seed;
        f.begin(&W, me, PLAY_KNOCKOUT, level, &par);
        Ran o;
        bool fell = false;
        for (int i = 0; i < 120 * 700 && !me.out && (me.phase != DONE || f.cut < (int)f.cuts.size()); i++) {
            me.step(how && me.phase == RIDE ? autopilot(me, true, .5f) : Input());
            if (how == 2 && !fell && me.clock > 5 && !me.air && me.tumbleT <= 0 && me.phase == RIDE)
                me.crash("Caught an edge"), fell = true;
            const size_t had = f.gone.size();
            f.step(me, Sim::DT);
            if (f.gone.size() != had) {
                // one at a time, at the gate chosen for it, and it was whoever was furthest back
                const int k = (int)had;
                o.orderly &= f.gone.size() == had + 1 && f.cut == (int)f.gone.size();
                float out = 0, back = 1e9f;
                if (f.gone.back() < 0)
                    out = me.p.z;
                for (auto& q : f.r)
                    if (q.who == f.gone.back())
                        out = q.s.p.z, o.orderly &= q.out && q.outGate == f.cuts[(size_t)k] + 1;
                    else if (!q.out)
                        back = mn(back, q.s.p.z);
                if (f.gone.back() >= 0)
                    back = mn(back, me.p.z);
                o.orderly &= out <= back + .5f && out < W.gates[f.cuts[(size_t)k]].z + 1;
            }
            me.stamps.clear();
            me.pulse = Pulse();
        }
        o.place = f.place;
        o.at = me.nextGate;
        o.left = f.alive(me) + (me.out ? 0 : 0);
        o.clock = me.clock;
        for (auto& q : f.r)
            o.mark += q.s.p.z;
        o.gone = f.gone;
        const auto t = f.order(me);
        int mine = 0;
        for (size_t i = 0; i < t.size(); i++)
            if (t[i].who < 0)
                mine = (int)i + 1;
        o.orderly &= t.size() == NPEOPLE + 1 && mine == o.place;
        return o;
    };
    Field plan;
    Sim s;
    s.play = PLAY_KNOCKOUT;
    s.reset(&W);
    plan.begin(&W, s, PLAY_KNOCKOUT, 1, &par);
    bool spaced = (int)plan.cuts.size() == KO_OUT && plan.cuts.back() == NGATE - 3;
    for (size_t i = 1; i < plan.cuts.size(); i++)
        spaced &= plan.cuts[i] > plan.cuts[i - 1];
    check(spaced, "one knockout gate for each rider to go", "%zu of %d gates, the first %d and the last %d", plan.cuts.size(), NGATE, plan.cuts.empty() ? 0 : plan.cuts[0] + 1,
          plan.cuts.empty() ? 0 : plan.cuts.back() + 1);
    float room = 99;
    for (size_t i = 0; i < plan.r.size(); i++) {
        room = mn(room, len(plan.r[i].s.p - s.p));
        for (size_t j = i + 1; j < plan.r.size(); j++)
            room = mn(room, len(plan.r[i].s.p - plan.r[j].s.p));
    }
    check(room > .9f, "sixteen stand on the bench without touching", "nearest two %.2f m apart", room);
    const Ran none = ride(0, 1, 90210);
    check(none.orderly && !none.gone.empty() && none.gone.size() <= 4 && none.gone.back() == -1 && none.place == NPEOPLE + 2 - (int)none.gone.size(), "the last through a knockout gate is out", "placed %d after %zu gates", none.place, none.gone.size());
    for (int level = 0; level < NLEVELS; level++) {
        for (uint seed : {90210u, 7u, 1234u}) {
            const Ran a = ride(1, level, seed), b = ride(2, level, seed);
            printf("      %-16s seed %-6u tidy %2d (gate %d, %d cut)   with an early fall %2d (%d cut)\n", LEVEL_NAMES[level], seed, a.place, a.at, (int)a.gone.size(), b.place, (int)b.gone.size());
            const bool stayed = a.gone.empty() || a.gone.back() != -1;
            check(a.orderly && b.orderly && (!stayed || ((int)a.gone.size() == KO_OUT && a.left == 2 && a.place <= 2)), "knockouts one at a time, two to the line", "%zu cut, %d in", a.gone.size(), a.left);
            if (level < 2)
                check(b.gone.size() > 2, "an early fall can be ridden out", "placed %d", b.place);
            if (level == 1)
                check(a.place <= 10, "a tidy rider lasts to the middle", "placed %d", a.place);
            const Ran again = ride(1, level, seed);
            check(again.gone == a.gone && again.clock == a.clock && again.mark == a.mark, "same seed, same knockout", "%.3f s", a.clock);
        }
    }
}
// Named grabs, presses and chains, by the same controls a player has.
static void tricksTest(World& W) {
    static const Input HOW[Sim::NHOLD] = {{0, 0, 0, true}, {1, 0, 0, true}, {0, 1, 1, true}, {1, 0, 1, true}, {0, 1, 0, true}, {0, 0, 1, true}, {1, 1, 0, true}};
    int named = 0;
    std::string all;
    for (int k = 0; k < Sim::NHOLD; k++) {
        Sim s;
        s.deep = true;
        s.reset(&W);
        s.start();
        const float z = 300;
        s.dropIn(W.lineX(z), z, W.spineYaw(z), 18);
        s.invuln = 9;
        s.p.y += 7;
        s.air = true;
        s.popped = true;
        s.v.y = 5;
        s.est = s.estimate(s.p, s.v);
        s.big = true;
        for (int i = 0; i < 120 * 4 && s.air; i++) {
            Input in;
            if (s.airT > .3f && s.airT < s.est - .75f)
                in = HOW[k];
            s.step(in);
        }
        named += s.hold == k && s.tricks == 1;
        all += s.bestName + ", ";
    }
    check(named == Sim::NHOLD, "every grab has a name", "%s", all.c_str());
    if (CO.mode == MODE_PIPE)
        return; // no flat ground to press on
    auto ride = [&](float hold, float steer) {
        Sim s;
        s.deep = true;
        s.reset(&W);
        s.start();
        s.dropIn(W.lineX(90), 90, W.spineYaw(90), 14);
        for (float t = 0; t < hold + .6f; t += Sim::DT) {
            Input in;
            if (t > .1f && t < hold)
                in.up = in.brake = 1, in.steer = steer;
            s.step(in);
        }
        return s;
    };
    const Sim a = ride(1.2f, 0), b = ride(1.15f, 1), c = ride(4, 0);
    check(a.tricks == 1 && a.crashes == 0 && a.bestName.find("press") != std::string::npos, "press", "%s, %ld points", a.bestName.c_str(), a.trickScore);
    check(b.tricks == 1 && b.crashes == 0 && b.bestName.find("butter") != std::string::npos, "butter", "%s, %ld points", b.bestName.c_str(), b.trickScore);
    check(c.crashes == 0 || c.call.a.find("rail") != std::string::npos, "a press held too long", "%s", c.call.a.c_str());
}
// The lazy and the greedy riders, on the course asked for: fails if one of them gets something for nothing.
static int botsTest() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    const int fail = bots::test(W);
    printf("%s\n", fail ? "FAILED" : "all passed");
    return fail ? 1 : 0;
}
static int selfTest() {
    CO = Course(); // the numbers below are pinned to Halden as first written, which is half the length of the one played
    static World W;
    double t0 = nowS();
    W.buildCourse();
    W.buildSurface();
    W.plantNear();
    printf("course: drop %.0f m over %.0f m, %d gates, %zu trees, %zu rocks (%.2fs)\n",
           W.H(0, 0) - W.H(W.xc(Z_FINISH), Z_FINISH), Z_FINISH, NGATE, W.nearT.size(), W.rocks.size(), nowS() - t0);
    auto fresh = [&](Sim& s) {
        s.reset(&W);
        s.start();
    };
    {
        // The tile broad phase may admit extra candidates but may never reject a sphere hit.
        Rig rig;
        const V3 eye = v3(1, 2, 1410), right = v3(1, 0, 0), forward = v3(0, 0, 1);
        for (int i = 0; i < 96; ++i) {
            float z = i == 95 ? .02f : (i % 5) * .27f + .6f;
            V3 o = eye + v3((i % 12 - 5.5f) * .14f, (i / 12 - 3.5f) * .16f, z);
            rig.box(o, UP, forward, .04f, .08f, .05f, .01f, 0, .01f, 0, 0);
        }
        for (bool shadow : {false, true}) {
            int w = shadow ? 256 : 322, h = shadow ? 256 : 182, misses = 0, hits = 0;
            std::vector<RiderTile> map(Renderer::riderTiles(w, h));
            Renderer::binRider(map.data(), w, h, rig, 96, eye, right, UP, forward, 1, shadow);
            for (int y = 0; y < h; y += 3)
                for (int x = 0; x < w; x += 3) {
                    V3 offset = v3((2 * x + 1 - w) / float(w), (2 * y + 1 - h) / float(w) * (shadow ? 1 : -1), 0);
                    V3 o = shadow ? eye + offset : eye, d = shadow ? forward : norm(forward + offset);
                    auto& tile = map[(y / RIDER_TILE) * ((w + RIDER_TILE - 1) / RIDER_TILE) + x / RIDER_TILE];
                    for (int i = 0; i < 96; i++) {
                        const auto& b = rig.P[i];
                        V3 v = v3(b.o.x, b.o.y, b.o.z) - o;
                        v = v - d * mx(0, dot(v, d));
                        if (len(v) < b.e.w + b.m.z + (shadow ? .02f : .03f)) {
                            hits++;
                            if (!(tile.bits[i / 32] & (1u << (i % 32))))
                                misses++;
                        }
                    }
                }
            check(hits > 0 && !misses, shadow ? "shadow tile coverage" : "rider tile coverage",
                  "%d sphere hits, %d missing", hits, misses);
        }
    }
    {
        DisplayMeter sample;
        for (int j = 0; j <= 60; j++)
            sample.record(1 + j / 60.);
        bool good = std::fabs(sample.rate() - 60) < .001;
        for (int j = 1; j <= 30; j++)
            sample.record(2 + j / 30.);
        sample.record(0);
        sample.record(3);
        good &= std::fabs(sample.rate() - 30) < .001;
        sample.reset();
        check(good && sample.rate() == 0, "display frame meter", "60 and 30 Hz, duplicate callbacks, reset");
    }
    Input none, l, r, br, tk, jp;
    l.steer = -1;
    r.steer = 1;
    br.brake = true;
    tk.up = true;
    jp.jump = true;
    {
        Sim a, b, c;
        fresh(a);
        fresh(b);
        fresh(c);
        runFor(a, 3, none);
        runFor(b, 3, none);
        runFor(c, 3, none);
        runFor(a, 1.2f, l);
        runFor(b, 1.2f, none);
        runFor(c, 1.2f, r);
        check(a.p.x < b.p.x - 2 && a.cur.lean < -.2f, "steer left", "dx %.1f m, lean %.2f", a.p.x - b.p.x, a.cur.lean);
        check(c.p.x > b.p.x + 2 && c.cur.lean > .2f, "steer right", "dx %+.1f m, lean %.2f", c.p.x - b.p.x, c.cur.lean);
    }
    {
        Sim a, b;
        fresh(a);
        fresh(b);
        runFor(a, 5, none);
        runFor(b, 5, tk);
        check(b.spd > a.spd + .3f, "tuck is faster", "%.1f vs %.1f m/s", b.spd, a.spd);
        float v = a.spd;
        runFor(a, 1.2f, br);
        check(a.spd < v - 3, "brake", "%.1f to %.1f m/s", v, a.spd);
    }
    {
        Sim a, b;
        fresh(a);
        runFor(a, 3.0f, none);
        b = a;
        runFor(a, .04f, jp);
        runFor(b, .4f, jp);
        float ha = 0, hb = 0, imp = 0;
        for (int i = 0; i < 240; i++) {
            a.step(none);
            b.step(none);
            ha = mx(ha, a.height);
            hb = mx(hb, b.height);
            imp = mx(imp, b.pulse.landing);
        }
        check(ha > .15f && hb > ha, "pop, tapped and loaded", "%.2f m, %.2f m", ha, hb);
        check(imp > 0 && !b.air, "landing", "impact %.2f", imp);
    }
    // Use geometry drawn by the renderer. The board has to pass above the
    // helmet in the air, then finish underneath it on contact.
    auto boardHeight = [](const Sim& s) {
        Rig rig;
        buildRider(s.cur, (float)s.time, rig);
        float board = NAN, helmet = NAN;
        for (const auto& part : rig.P) {
            if ((int)part.m.y == M_GOLD && !std::isfinite(board))
                board = part.o.y;
            if ((int)part.m.y == M_HELMET && !std::isfinite(helmet))
                helmet = part.o.y;
        }
        return board - helmet;
    };
    float rotation = 0, aboveHelmet = -100;
    bool rigOK = true;
    auto fly = [&](float hold, float dir, bool grab, Sim& s, float flipDir = 0.f, float start = .08f, float end = .2f) {
        rotation = 0;
        aboveHelmet = -100;
        rigOK = true;
        fresh(s);
        place(s, W, W.xc(300), 300, 20, W.spineYaw(300));
        int n = 0;
        while (!s.air && n++ < 600) {
            Input q;
            q.steer = mx(-1, mn(1, wrapA(W.spineYaw(s.p.z + 10) - s.yaw) * 2));
            q.jump = s.p.z > 318;
            s.step(q);
        }
        float t = 0;
        while (s.air && n++ < 1600) {
            Input q;
            t += Sim::DT;
            q.steer = t < hold ? dir : 0;
            q.jump = grab && t < s.est - .4f;
            q.flip = t > start && t < end ? flipDir : 0.f;
            s.step(q);
            if (flipDir) {
                float d = boardHeight(s);
                rigOK &= std::isfinite(d);
                aboveHelmet = mx(aboveHelmet, d);
            }
            if (std::fabs(s.flip) > std::fabs(rotation))
                rotation = s.flip;
        }
        return t;
    };
    {
        Sim s;
        float t = fly(0, 0, false, s);
        long base = s.trickScore;
        for (float sign : {-1.f, 1.f}) {
            Sim q;
            fly(0, 0, false, q, sign);
            check(rotation * sign > 1.85f * PI && !q.air && !q.crashes && q.trickScore > base,
                  sign < 0 ? "backflip" : "frontflip", "%.0f degrees, %s, %ld", rotation * 180 / PI, q.bestName.c_str(),
                  q.trickScore);
            check(rigOK && aboveHelmet > .2f && boardHeight(q) < -.35f, "inverted, then upright",
                  "board %.2f m above helmet at peak, %.2f m at landing", aboveHelmet, boardHeight(q));
            Sim combo;
            fly(.55f, 1, true, combo, sign);
            check(!combo.air && !combo.crashes && combo.trickScore > q.trickScore, "flip with a grab and spin",
                  "%s, %ld", combo.bestName.c_str(), combo.trickScore);
        }
        Sim twice, late;
        fly(0, 0, false, twice, -1.f, .08f, 4.f);
        check(!twice.crashes && twice.flips >= 2 && twice.trickScore > base, "held flip on big air", "%s, %ld",
              twice.bestName.c_str(), twice.trickScore);
        fly(0, 0, false, late, 1.f, t - .60f, t - .48f);
        check(late.crashes == 1 && late.trickScore == 0 && late.flips == 0, "under-rotated flip wipes out",
              "%.0f degrees, %d falls, %ld points", rotation * 180 / PI, late.crashes, late.trickScore);
        check(t > .9f && s.crashes == 0, "windlip gives real air", "%.2f s, %.1f m/s", t, s.spd);
    }
    {
        Sim s;
        fly(.55f, 1, false, s);
        check(s.trickScore > 0 && s.crashes == 0, "spin lands square", "%s, %d", s.bestName.c_str(), s.bestTrick);
        Sim q;
        fly(.55f, -1, true, q);
        check(q.bestTrick > s.bestTrick && q.crashes == 0, "grab pays more", "%s, %d", q.bestName.c_str(), q.bestTrick);
    }
    {
        Sim s;
        fresh(s);
        place(s, W, W.xc(300), 300, 18, 0);
        s.air = s.big = true;
        s.airT = 1.2f;
        s.v = v3(0, -6, 18);
        s.spin = PI * .5f;
        s.score = 0;
        s.land();
        check(s.crashes == 1 && s.tumbleT > 0 && s.score == 0, "sideways landing falls", "tumble %.2f s", s.tumbleT);
        runFor(s, 3, none);
        check(s.tumbleT <= 0 && s.spd > 4, "gets up again", "%.1f m/s", s.spd);
    }
    {
        int hits = 0, glances = 0, tried = 0, stuck = 0;
        for (size_t i = 0; i < W.obst.size() && tried < 24; i++) {
            const Obst& o = W.obst[i];
            if (o.kind || o.z < 60 || o.z > 1350 || std::fabs(o.x - W.xc(o.z)) > W.hw(o.z) + 7)
                continue;
            for (float off : {0.f, .9f}) {
                Sim s;
                fresh(s);
                s.nextGate = NGATE;
                float R = o.r + .3f;
                place(s, W, o.x + off * R, o.z - 5, 14, 0);
                s.nextGate = NGATE;
                bool hit = false;
                for (int k = 0; k < 70; k++) {
                    s.step(none);
                    hit |= s.pulse.hit;
                }
                if (off == 0) {
                    tried++;
                    hits += hit && s.crashes;
                } else
                    glances += hit && !s.crashes;
                runFor(s, 4, none);
                stuck += s.spd < 2 && s.respawns == 0;
            }
        }
        check(tried > 5 && hits >= tried * 8 / 10, "timber stops you", "%d of %d", hits, tried);
        check(glances > 0, "a glance only slows you", "%d", glances);
        check(stuck == 0, "never stranded", "%d", stuck);
    }
    {
        Sim s;
        fresh(s);
        s.streak = 6;
        float gz = W.gates[3].z;
        place(s, W, W.gates[3].x + 6.5f, gz - 6, 16, 0);
        int h = s.gatesHit;
        runFor(s, .6f, none);
        check(s.gatesHit == h && s.streak == 0 && s.nextGate == 4, "missed gate breaks the streak", "streak %d",
              s.streak);
        Sim q;
        fresh(q);
        q.streak = 6;
        place(q, W, W.gates[3].x, gz - 6, 16, 0);
        runFor(q, .6f, none);
        check(q.gatesHit == 1 && q.streak == 7 && q.score >= 150, "clean gate scores", "+%ld at x%.1f", q.score,
              q.mult());
    }
    {
        Sim s;
        fresh(s);
        place(s, W, W.xc(600) + W.hw(600) + 36, 600, 12, 0);
        runFor(s, .1f, none);
        check(s.respawns == 1 && std::fabs(s.p.x - W.xc(s.p.z)) < W.hw(s.p.z), "off course recovers", "back at z %.0f",
              s.p.z);
    }
    {
        Sim s;
        fresh(s);
        int n = 0;
        while (s.phase == RIDE && n++ < 120 * 700)
            s.step(none);
        check(s.phase == DONE, "hands off still finishes", "%.1f s, %d falls, score %ld", s.clock, s.crashes, s.score);
    }
    auto run = [&](Sim& s, bool tricks, bool log) {
        fresh(s);
        int n = 0;
        bool air = false;
        float top = 0;
        while (s.phase == RIDE && n++ < 120 * 700) {
            int c = s.crashes, g = s.nextGate, k = s.gatesHit;
            s.step(autopilot(s, tricks));
            if (s.air)
                top = mx(top, s.height);
            if (log && air && !s.air && s.airT > .5f)
                printf("      z %4.0f  air %.2f s  height %.1f m  impact %.2f  %.1f m/s  %s\n", s.p.z, s.airT, top,
                       s.landA, s.spd, s.call.t < .05f ? s.call.a.c_str() : "");
            if (!s.air)
                top = 0;
            air = s.air;
            if (log && s.crashes > c)
                printf("      z %4.0f  fall: %s\n", s.p.z, s.call.a.c_str());
            if (log && s.nextGate > g && s.gatesHit == k)
                printf("      z %4.0f  gate missed\n", s.p.z);
        }
        runFor(s, 6, none);
    };
    Sim a, b, c;
    run(a, true, true);
    run(b, true, false);
    run(c, false, false);
    check(a.phase == DONE && a.clock > 48 && a.clock < 95, "full run, tricks", "%.1f s, top %.0f km/h", a.clock,
          a.maxSpeed * 3.6f);
    check(a.crashes + a.respawns <= 1 && a.gatesHit >= NGATE - 5, "line is rideable", "%d falls, %d of %d gates",
          a.crashes, a.gatesHit, NGATE);
    check(a.trickScore > 1500 && a.longestAir > 1.4f, "tricks score", "%ld, best %s %d, air %.2f s", a.trickScore,
          a.bestName.c_str(), a.bestTrick, a.longestAir);
    check(a.score == b.score && a.clock == b.clock && a.p.x == b.p.x, "deterministic", "score %ld both times", a.score);
    check(c.phase == DONE && c.crashes + c.respawns <= 1, "full run, no tricks", "%.1f s, score %ld, %d gates", c.clock,
          c.score, c.gatesHit);
    check(a.spd < 1 && a.p.z < Z_END + 40, "stops after the finish", "%.1f m/s at z %.0f", a.spd, a.p.z);
    // Exercise the actual game transitions too. A key held through the title screen
    // or pause must never trigger an unintended jump when play starts.
    {
        Game g;
        g.boot(&W);
        g.act(A_START);
        for (int i = 0; i < 24; ++i)
            g.tick(1.f / 60, jp);
        g.tick(1.f / 60, none);
        check(g.mode == M_RIDE && !g.sim.air && g.sim.load == 0, "space on start", "starts on the snow");
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, tk);
        g.pause();
        const float z = g.sim.p.z, clock = g.sim.clock;
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, l);
        check(g.mode == M_PAUSE && g.sim.p.z == z && g.sim.clock == clock, "pause freezes run", "at %.2f s", clock);
        g.act(A_RESUME);
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, none);
        g.autoReplay = false;
        check(g.mode == M_RIDE && g.sim.p.z > z && g.sim.clock > clock, "resume restores run", "%.2f s", g.sim.clock);
        g.act(A_MUTE);
        g.best.score = 5150;
        for (int i = 0; i < 60 * 700 && g.mode == M_RIDE; ++i)
            g.tick(1.f / 60, none);
        check(g.mode == M_RESULTS, "run reaches results", "%.2f s", g.sim.clock);
        check(g.reel.best && g.reel.best->duration() > 2, "auto replay disabled",
              "clip remains available on scorecard");
        g.act(A_START);
        check(g.mode == M_RIDE && g.sim.score == 0 && g.sim.clock == 0 && g.sim.gatesHit == 0 && g.sim.crashes == 0 &&
                  g.best.score == 5150 && g.muted,
              "ride again", "reset state, kept record and sound setting");
        g.tick(1.f / 60, none);
        g.pause();
        g.act(A_RESTART);
        check(g.mode == M_RIDE && g.sim.clock == 0 && !g.sim.air, "restart from pause", "at the top");
    }

    {
        // Run synthetic control reports through a whole descent. The steering helper here
        // supplies stick deflection, so the pad deadzone and response curve are exercised.
        Pad pad;
        Game game;
        game.boot(&W);
        Input input;
        pad.sample({0, 0, 0, 0, PadReport::Jump});
        game.act(pad.frame(game.mode, game.modeT, input));
        pad.reset({0, 0, 0, 0, PadReport::Jump});
        for (int tick = 0; tick < 60 * 140 && (game.mode == M_RIDE || game.mode == M_REPLAY); tick++) {
            Input aim = autopilot(game.sim, true);
            float x = std::copysign(.15f + .83f * std::sqrt(std::fabs(aim.steer)), aim.steer);
            pad.sample({x, 0, aim.brake, aim.up, aim.jump ? PadReport::Jump : 0u});
            Input frame;
            game.act(pad.frame(game.mode, game.modeT, frame));
            game.tick(1.f / 60, frame);
        }
        check(game.mode == M_RESULTS && game.sim.gatesHit >= NGATE - 5 && game.sim.crashes <= 1 &&
                  game.sim.trickScore > 0,
              "gamepad descent", "%d gates, %d falls, %ld from tricks", game.sim.gatesHit, game.sim.crashes,
              game.sim.trickScore);
        game.restart();
        game.tick(1.f / 60, none);
        for (int i = 0; i < 30; ++i)
            game.tick(1.f / 60, jp);
        bool charged = game.sim.load > 0;
        game.pause();
        game.act(A_RESUME);
        game.tick(1.f / 60, none);
        check(charged && !game.sim.air && game.sim.load == 0, "pause cancels crouch", "no phantom jump on resume");
    }
    {
        uint8_t u[64] = {0x01, 255, 0, 128, 128, 0x20 | 2, 0x02, 0, 0, 255}, s[64] = {0x01, 0, 128, 128, 128, 255, 0, 0, 0x80 | 8, 0x21};
        PadReport a, b, c;
        bool ok = SonyPad::parse(u, 64, false, a) && SonyPad::parse(s, 64, true, b) && SonyPad::parse(u, 10, true, c) && !SonyPad::parse(u, 5, false, c);
        ok &= a.x == 1 && a.y == 1 && a.tuck == 1 && a.brake == 0 && a.keys == (PadReport::Jump | PadReport::Right | PadReport::Frontflip);
        ok &= b.x == -1 && b.brake == 1 && b.keys == (PadReport::Save | PadReport::Backflip | PadReport::Menu) && c.keys == a.keys;
        check(ok, "PlayStation reports", "DualShock 4 and DualSense, USB and Bluetooth");
    }
    {
        Game g;
        g.boot(&W);
        g.act(A_START);
        auto ride = [&] {
            bool scored = g.tick(1.f / 60, demoInput(g.sim));
            g.sim.stamps.clear();
            g.sim.trailReset = false;
            return scored;
        };
        for (int i = 0; i < 60 * 90 && g.sim.p.z < 645; ++i)
            ride();
        const auto live = g.sim.cur;
        const double time = g.sim.time;
        const long score = g.sim.score;
        g.act(A_WATCH);
        bool playing = g.mode == M_REPLAY;
        for (int i = 0; i < 70; ++i)
            g.tick(1.f / 60, {});
        g.act(A_SKIP);
        check(playing && g.mode == M_PAUSE && g.sim.time == time && g.sim.score == score && g.sim.p.x == live.p.x &&
                  g.sim.p.z == live.p.z && g.sim.trailReset && !g.sim.stamps.empty(),
              "watch during a ride", "back at %.1fm with original clock, score and tracks", g.sim.p.z);
        g.act(A_RESUME);
        int scored = 0;
        for (int i = 0; i < 60 * 100 && g.mode == M_RIDE; ++i)
            scored += ride();
        auto film = g.reel.best;
        check(g.mode == M_REPLAY && scored == 1 && film && film->jump() && film->points == g.sim.bestTrick &&
                  film->points > 0,
              "automatic best landing", "%s, %d points, %.2f seconds", film ? film->title.c_str() : "none",
              film ? film->points : 0, film ? film->duration() : 0);
        if (film && g.mode == M_REPLAY) {
            const long total = g.sim.score;
            bool planted = true, spray = false;
            for (int i = film->land; i < film->land + 18; i++) {
                const auto& f = film->frames[i];
                planted &= !f.air && std::fabs(f.body.p.y - W.H(f.body.p.x, f.body.p.z)) < .001f;
                spray |= f.emitter.v.w > .9f && f.emitter.p.w > .5f && f.count > film->frames[i - 1].count;
            }
            check(planted && spray, "landing absorbs impact", "first 150ms supported, snow displaced");
            bool consistent = true;
            int shots = 0;
            auto& edit = g.playback;
            for (float t = 0; t < film->duration(); t += 1.f / 60) {
                edit.seek(t);
                int j = int(edit.frame);
                consistent &= std::isfinite(edit.body.p.y) && edit.frame >= film->start &&
                              std::fabs(edit.body.p.z - film->at(j).p.z) < .6f;
                shots |= 1 << edit.director.shot(*film, edit.frame);
                edit.scene.stamps.clear();
            }
            edit.seek(film->screenTime[film->land]);
            const Body& actual = film->frames[film->land].body;
            check(consistent && shots == 15 && std::fabs(actual.p.z - edit.body.p.z) < .001f &&
                      std::fabs(actual.p.y - edit.body.p.y) < .001f && edit.scene.trailReset,
                  "slow-motion continuity", "four angles, exact board contact at %.1fm", actual.p.z);
            for (int i = 0; i < 60 * 35 && g.mode == M_REPLAY; ++i)
                scored += g.tick(1.f / 60, {});
            g.act(A_WATCH);
            g.act(A_SKIP);
            check(g.mode == M_RESULTS && scored == 1 && total == g.sim.score, "replay ends and skips",
                  "single score, %ld", total);
        }
        g.act(A_RESTART);
        check(!g.reel.best && !g.playback.clip && g.reel.ring.empty(), "fresh reel", "new run starts empty");
    }
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

// ================================================================ --proof
static bool savePNG(const MTLTexture& t, const std::string& path) {
    std::vector<uint8_t> px;
    if (!readTexture(t, px))
        return false;
    const size_t n = (size_t)t.width * t.height;
    for (size_t i = 0; i < n; i++) {
        const uint8_t b = px[i * 4], g = px[i * 4 + 1], r = px[i * 4 + 2];
        px[i * 3] = r;
        px[i * 3 + 1] = g;
        px[i * 3 + 2] = b;
    }
    std::vector<uint8_t> out;
    stbi_write_png_to_func([](void* c, void* d, int k) { auto* v = (std::vector<uint8_t>*)c; v->insert(v->end(), (uint8_t*)d, (uint8_t*)d + k); }, &out, t.width, t.height, 3, px.data(), t.width * 3);
    FILE* f = _wfopen(wide(path).c_str(), L"wb");
    bool ok = f && fwrite(out.data(), 1, out.size(), f) == out.size();
    if (f)
        ok &= !fclose(f);
    return ok;
}
// A real ride with the same inputs, recorder, selection and edit as interactive play.
static Input demoInput(const Sim& s) {
    Input in = autopilot(s, true);
    // Carry the line past the blue flags to its lip before turning for gate 9.
    if (!CO.real() && !s.air && s.p.z > 447 && s.p.z < 499) {
        const float look = 9 + s.spd * .55f, z = s.p.z + look;
        const auto& lip = KICKS[1];
        float aim = s.W->xc(lip.z) + lip.dx + 1;
        float target = lrp(s.W->lineX(z), aim, ss(466, 501, z));
        in.steer = std::clamp(wrapA(std::atan2(target - s.p.x, look) - s.yaw) * 3.2f, -1.f, 1.f);
        if (s.p.z > 498)
            in.steer *= .4f;
    }
    if (s.air && s.big && s.est > 1.42f && s.airT < .11f)
        in.flip = -1;
    return in;
}
static int highlight(const char* path, bool portrait) {
    static World w;
    static Renderer renderer;
    if (!openGpu(false) || !renderer.init(&w)) {
        fprintf(stderr, "Graphics initialization failed. %s\n", renderer.err.empty() ? gpu.err.c_str() : renderer.err.c_str());
        return 1;
    }
    static Game g;
    g.boot(&w);
    g.act(A_START);
    for (int i = 0; i < 60 * 160 && g.mode == M_RIDE; ++i) {
        g.tick(1.f / 60, demoInput(g.sim));
        g.sim.stamps.clear();
        g.sim.trailReset = false;
    }
    if (g.mode != M_REPLAY || !g.reel.best) {
        fprintf(stderr, "Run did not produce a highlight.\n");
        return 1;
    }
    auto clip = g.reel.best;
    fprintf(stderr, "Highlight %s at %.1fm, %.2fs air, %d pts, %d gates, %d falls\n", clip->title.c_str(),
            clip->at(clip->land).p.z, (clip->land - clip->take) / 120.f, clip->points, g.sim.gatesHit, g.sim.crashes);
    replay::Job job;
    if (!job.write(renderer, clip, path, portrait)) {
        fprintf(stderr, "Movie export failed. %s\n", job.error.c_str());
        return 1;
    }
    return 0;
}

static int proof(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1600, h = 900;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss)) {
        fprintf(stderr, "error: render targets\n");
        return 1;
    }
    MTLTexture tgt =
        R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    g.boot(&W);
    bool ok = true;
    // Use the menu's backing-pixel coordinates just as the window's mouse handler does.
    auto checkButtons = [&](std::initializer_list<Act> expected) {
        const auto buttons = ui.hot;
        for (Act a : expected) {
            bool found = false;
            for (const auto& item : buttons) {
                if (item.second != a)
                    continue;
                F4 rect = item.first;
                float px = (rect.x + rect.z / 2) * ui.k;
                float py = (rect.y + rect.w / 2) * ui.k;
                found = ui.hitAt(px, py) == a && px > 0 && px < w && py > 0 && py < h;
                break;
            }
            if (!found) {
                fprintf(stderr, "error: missing or occluded menu action %d\n", (int)a);
                ok = false;
            }
        }
    };

    auto shoot = [&](const char* name) {
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        if (cb.failed()) {
            fprintf(stderr, "error: the GPU failed\n");
            ok = false;
        }
        float ms = (float)(cb.seconds() * 1000);
        if (name) {
            const std::string p = std::string(dir) + "/" + name + ".png";
            if (!savePNG(tgt, p)) {
                fprintf(stderr, "error: cannot write %s\n", p.c_str());
                ok = false;
            }
            const Sim& s = g.sim;
            fprintf(stderr,
                    "%-16s gpu %5.2f ms  %7d tris  z %6.1f  %4.1f m/s  h %4.1f  lean %+.2f  spin %+.2f  grab %.2f  "
                    "score %ld\n",
                    name, ms, R.lastTris, s.p.z, s.spd, g.body.height, g.body.lean, g.body.spin, g.body.grab, s.score);
        }
        return ms;
    };
    const float dt = 1.f / 60;
    const int every = gDlss > 0 ? 1 : 4; // upscaling is built from consecutive frames
    Input none;
    for (int i = 0; i < 200; i++)
        {
            g.tick(dt, none);
            if (i % 8 == 0 || every == 1)
                shoot(nullptr);
        }
    shoot("01_title");
    checkButtons({A_START, A_OPTIONS});
    g.act(A_START);
    struct Shot {
        const char* name;
        std::function<bool(const Sim&, const Body&)> on;
    };
    std::vector<Shot> shots = {
        {"02_drop_in", [](const Sim& s, const Body&) { return s.clock > 2.2f; }},
        {"03_carve", [](const Sim& s, const Body& b) { return s.clock > 4.5f && !s.air && std::fabs(b.lean) > .17f; }},
        {"04_first_kicker",
         [](const Sim& s, const Body& b) { return s.p.z > 176 && s.air && b.height > 1.2f && s.airT > .5f; }},
        {"05_gate", [](const Sim& s, const Body&) { return s.p.z > W.gates[3].z - 11; }},
        {"06_windlip", [](const Sim& s, const Body&) { return s.p.z > 334 && s.air && s.airT > .6f; }},
        {"07_landing",
         [](const Sim& s, const Body&) {
             return s.p.z > 340 && !s.air && s.landA > .15f && s.groundT > .13f && s.groundT < .6f;
         }},
        {"08_gully", [](const Sim& s, const Body& b) { return s.p.z > 408 && !s.air && std::fabs(b.lean) > .20f; }},
        {"09_kicker_grab", [](const Sim& s, const Body& b) { return s.p.z > 510 && s.air && b.grab > .9f; }},
        {"10_timber", [](const Sim& s, const Body& b) { return s.p.z > 604 && !s.air && std::fabs(b.lean) > .3f; }},
        {"11_the_step",
         [](const Sim& s, const Body& b) { return s.p.z > 712 && s.air && b.trick > .8f && s.airT > .75f; }},
        {"12_carve_low", [](const Sim& s, const Body& b) { return s.p.z > 806 && !s.air && std::fabs(b.lean) > .17f; }},
        {"13_kicker_three", [](const Sim& s, const Body&) { return s.p.z > 910 && s.air && s.airT > .7f; }},
        {"14_tall_kicker", [](const Sim& s, const Body&) { return s.p.z > 1074 && s.air && s.airT > .8f; }},
        {"15_the_edge",
         [](const Sim& s, const Body& b) { return s.p.z > 1250 && s.air && b.grab > .85f && s.airT > .9f; }},
        {"16_stomp",
         [](const Sim& s, const Body&) { return s.p.z > 1290 && !s.air && s.groundT > .12f && s.groundT < .5f; }},
        {"17_finish", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH - 16; }}};
    if (CO.longRun()) // the shots above are placed for a run of the original's length
        shots.insert(shots.end() - 1, {{"40_beyond", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .60f; }},
                                       {"41_lower", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .70f && s.air && s.airT > .6f; }},
                                       {"42_low", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .84f && !s.air; }}});
    std::vector<float> ms;
    std::vector<std::pair<float, float>> byZ;
    size_t next = 0;
    int f = 0;
    double cpu = 0;
    int cn = 0;
    int movieShots = 0;
    while (g.mode != M_RESULTS && f < 60 * 700)
        {
            g.tick(dt, demoInput(g.sim));
            f++;
            if (g.mode == M_REPLAY) {
                const auto& p = g.playback;
                const float when[] = {.58f, p.clip->screenTime[p.clip->take] + .14f,
                                      p.clip->screenTime[(p.clip->land + p.clip->take) / 2],
                                      p.clip->screenTime[p.clip->land] + .52f, p.clip->duration() - .65f};
                const char* angles[] = {"30_approach", "31_launch", "32_air", "33_impact", "34_exit"};
                if (movieShots < 5 && g.modeT >= when[movieShots])
                    shoot(angles[movieShots++]);
                else if (f % (every + 1) == 0 || every == 1)
                    shoot(nullptr);
                continue;
            }
            const char* name = nullptr;
            while (next < shots.size()) {
                if (shots[next].on(g.sim, g.body)) {
                    name = shots[next].name;
                    next++;
                    break;
                }
                bool late = false;
                for (size_t k = next + 1; k < shots.size(); k++)
                    if (shots[k].on(g.sim, g.body) && g.sim.p.z > 170) {
                        late = true;
                        break;
                    }
                if (!late)
                    break;
                fprintf(stderr, "%-16s not seen\n", shots[next].name);
                next++;
            }
            static char extra[40]; // grinds, pipe airs and houses, as they come
            static int shotRail = -9, shotPipe = 0, shotHouse = -1;
            if (!name && g.sim.grind >= 0 && g.sim.grindT > .45f && g.sim.lastRail != shotRail && g.sim.lastRail / 3 != shotRail / 3) {
                snprintf(extra, sizeof extra, "50_grind_%02d", shotRail = g.sim.lastRail);
                name = extra;
            } else if (!name && g.sim.pipeAir && g.sim.airT > .55f && shotPipe < 60 && shotPipe++ % 20 == 0) {
                snprintf(extra, sizeof extra, "60_pipe_%02d", shotPipe);
                name = extra;
            } else if (!name && !g.sim.air)
                for (int i = 0; i < (int)CO.houses.size(); i += 3)
                    if (i > shotHouse && g.sim.p.z > CO.houses[(size_t)i].z - 26 && g.sim.p.z < CO.houses[(size_t)i].z) {
                        snprintf(extra, sizeof extra, "70_house_%02d", shotHouse = i);
                        name = extra;
                        break;
                    }
            if (name || f % every == 0) {
                double c0 = nowS();
                float m = shoot(name);
                cpu += (nowS() - c0) * 1000 - m;
                cn++;
                ms.push_back(m);
                byZ.push_back({g.sim.p.z, m});
            }
            if (name && !strcmp(name, "10_timber")) {
                g.pause();
                for (int i = 0; i < 40; i++)
                    g.tick(dt, none);
                shoot("18_pause");
                checkButtons({A_RESUME, A_RESTART, A_MENU, A_OPTIONS, A_QUIT});
                g.act(A_RESUME);
            }
        }
    if (g.mode != M_RESULTS) {
        fprintf(stderr, "error: no results after 160 seconds\n");
        ok = false;
    }
    for (int i = 0; i < 270; i++)
        {
            if (g.mode == M_RESULTS)
                g.best = {g.sim.score, g.sim.clock, true};
            g.tick(dt, none);
            if (i % 6 == 0)
                shoot(nullptr);
        }
    shoot("19_results");
    checkButtons({A_START, A_WATCH, A_SAVE, A_PORTRAIT});
    if (movieShots != 5) {
        fprintf(stderr, "error: missing replay coverage\n");
        ok = false;
    }
    {
        Game keep = g;
        g.restart();
        const float z = 449;
        place(g.sim, W, W.lineX(z), z, 23, W.spineYaw(z));
            g.sim.gatesHit = g.sim.nextGate = std::max(0, FORK_GATE);
        g.sim.clock = 24;
        g.open = g.hudA = 1;
        g.cam.ready = false;
        g.tick(dt, none);
        shoot("35_fork");
        g = keep;
    }
    { // two linked hard turns on open snow, for the edge, the fan and the trench
        Game keep = g;
        g.restart();
        const float z = 548;
        place(g.sim, W, W.xc(z), z, 21, W.spineYaw(z));
        g.sim.em.clear();
        g.sim.cum.clear();
        g.sim.trailReset = true;
        g.cam.ready = false;
        g.open = g.hudA = 1;
        for (int i = 0; i < 74; i++)
            {
                Input in;
                in.steer = i < 24 ? -1.f : i < 56 ? 1.f : -1.f;
                g.tick(dt, in);
                if (i == 21)
                    shoot("20_carve_left");
                else if (i == 52)
                    shoot("21_carve_right");
                else if ((i & 1) || every == 1)
                    shoot(nullptr);
            }
        g = keep;
    }
    // Ride the actual windlip with a short Z press. Record the board's changing
    // orientation as well as checking a paid, clean landing.
    {
        Game keep = g;
        g.restart();
        place(g.sim, W, W.xc(300), 300, 20, W.spineYaw(300));
        g.cam.ready = false;
        g.open = g.hudA = 1;
        float peak = 0;
        int step = 0;
        const char* names[] = {"22_takeoff", "23_rotate", "24_inverted", "25_spot", "26_recover"};
        for (int i = 0; i < 6 * 60; ++i)
            {
                Input q;
                Sim& s = g.sim;
                if (!s.air) {
                    q.steer = mx(-1, mn(1, wrapA(W.spineYaw(s.p.z + 10) - s.yaw) * 2));
                    q.jump = s.p.z > 318 && peak == 0;
                } else {
                    q.flip = s.airT > .08f && s.airT < .20f ? -1.f : 0.f;
                }
                g.tick(dt, q);
                peak = mx(peak, std::fabs(s.flip));
                if (step < 5 && s.air && peak >= (step == 4 ? 1.93f : step * .5f) * PI)
                    shoot(names[step++]);
                else if (peak > 0 && !s.air && s.groundT > .16f) {
                    shoot("27_touchdown");
                    break;
                } else if (i % every == 0)
                    shoot(nullptr);
            }
        if (step != 5 || g.sim.crashes || g.sim.trickScore <= 0 || g.sim.air) {
            fprintf(stderr, "error: flip proof reached %.2f radians, %d shots, %d falls, %ld points\n", peak, step,
                    g.sim.crashes, g.sim.trickScore);
            ok = false;
        }
        g = keep;
    }
    fprintf(stderr, "run: %.1f s, score %ld, %d of %d gates, %d falls, best %s\n", g.sim.clock, g.sim.score,
            g.sim.gatesHit, NGATE, g.sim.crashes, g.sim.bestName.c_str());
    g.best = {g.sim.score, g.sim.clock, false};
    g.boot(&W);
    g.mode = M_TITLE;
    g.titleA = 1;
    g.hudA = g.pauseA = g.resA = 0;
    g.modeT = 3;
    g.open = 1;
    ui.pad = &xbox;
    shoot("28_xbox");
    checkButtons({A_START});
    g.act(A_START);
    g.pause();
    g.titleA = 0;
    g.pauseA = 1;
    ui.focus = A_RESTART;
    shoot("29_xbox_pause");
    checkButtons({A_RESUME, A_RESTART, A_MENU, A_OPTIONS, A_QUIT});
    if (!ms.empty()) {
        std::vector<float> s = ms;
        std::sort(s.begin(), s.end());
        double sum = 0;
        for (float v : s)
            sum += v;
        fprintf(stderr,
                "GPU %dx%d, %zu frames over the course: mean %.2f  median %.2f  p95 %.2f  max %.2f ms   CPU encode and "
                "wait overhead %.2f ms\n",
                R.T.W, R.T.H, s.size(), sum / s.size(), s[s.size() / 2], s[s.size() * 95 / 100], s.back(),
                cpu / std::max(1, cn));
        for (int k = 0; k < 8; k++) {
            double q = 0;
            int n = 0;
            for (auto& p : byZ)
                if (p.first >= k * 180 && p.first < (k + 1) * 180) {
                    q += p.second;
                    n++;
                }
            if (n)
                fprintf(stderr, "  z %4d to %4d   %.2f ms\n", k * 180, (k + 1) * 180, q / n);
        }
    }
    return ok ? 0 : 1;
}

// ================================================================ --bench
// The live loop without a window: 60 Hz ticks against the real clock, frames pipelined through the ring, tiers adapting. Six
// one-second stretches spread down the course; the riding between them is simulated only and not timed.
static int bench(int dw, int dh) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int SEG = 6, PER = 60;
    MTLTexture tgt[Renderer::RINGN];
    for (auto& t : tgt)
        t = R.tex2(F_OUT, dw, dh, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    static Took rec[SEG * PER];
    Governor gov;
    gov.lock = gTier;
    g.boot(&W);
    g.act(A_START);
    const float at[SEG] = {24, 300, 520, 760, 1010, 1220}, step = 1.f / 60;
    int frames = 0, ticks = 0, hist[NTIER] = {};
    double wall = 0;
    for (int k = 0; k < SEG; k++) {
        for (int i = 0; i < 9000 && g.sim.p.z < at[k] && g.mode == M_RIDE; i++)
            g.tick(step, autopilot(g.sim, true));
        const double t0 = nowS();
        double last = t0 - step, next = t0;
        const int f0 = frames;
        for (int i = 0; i < PER; i++)
            {
                const double t = nowS();
                g.tick((float)(t - last), autopilot(g.sim, true));
                last = t;
                ticks++;
                gov.feed(t, R.done.load(), R.turnMs.load());
                if (roomFor(R)) {
                    R.setTier(gDlss > 0 ? 0 : gov.lvl);
                    if (!fit(R, dw, dh, gDlss)) {
                        fprintf(stderr, "error: render targets\n");
                        return 1;
                    }
                    g.draw(ui, dw, dh, -1, -1);
                    MTLCommandBuffer cb = R.queue.commandBuffer();
                    R.frame(cb, tgt[frames % Renderer::RINGN], g.sim, g.body, g.cam.out, g.simT(), g.wall, g.fade(),
                            ui.out);
                    submit(R, cb, &rec[frames]);
                    dlss.endOffline();
                    hist[gov.lvl]++;
                    frames++;
                }
                next = std::max(next + step, nowS() - step);
                const double left = next - nowS();
                if (left > 0)
                    std::this_thread::sleep_for(std::chrono::duration<double>(left));
            }
        while (R.busy.load() > 0)
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        const double el = nowS() - t0;
        wall += el;
        fprintf(stderr, "  z %6.1f  %3d frames in %.2f s  tier %d  %dx%d  %d tris\n", g.sim.p.z, frames - f0, el,
                gov.lvl, R.T.W, R.T.H, R.lastTris);
    }
    std::vector<float> a, b;
    for (int i = 0; i < frames; i++)
        if (rec[i].gpu >= 0) {
            a.push_back(rec[i].gpu);
            b.push_back(rec[i].turn);
        }
    if (a.empty()) {
        fprintf(stderr, "error: no frame completed\n");
        return 1;
    }
    auto line = [](const char* n, std::vector<float> v) {
        std::sort(v.begin(), v.end());
        double s = 0;
        for (float x : v)
            s += x;
        fprintf(stderr, "%-11s mean %.2f  median %.2f  p95 %.2f  max %.2f ms\n", n, s / v.size(), v[v.size() / 2],
                v[v.size() * 95 / 100], v.back());
    };
    fprintf(stderr, "bench: %d ticks, %d frames in %.2f s wall, %.1f frames/s, %.1f sim ticks/s\n", ticks, frames, wall,
            frames / wall, ticks / wall);
    line("GPU", a);
    line("turnaround", b);
    fprintf(stderr, "frames per tier:");
    for (int i = 0; i < NTIER; i++)
        fprintf(stderr, " %d", hist[i]);
    fprintf(stderr, "\n");
    return R.lost.load() ? 1 : 0;
}

// ================================================================ the window
enum { WM_READY = WM_APP + 1, WM_SAVED, WM_RAISED };
// Every mode and screen as the player sees it, on one mountain.
// pictures of everything that lives on the course in play (Life.h), each from a camera put beside it
static int proofLife(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1600, h = 900;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    g.boot(&W);
    Life& L = *W.life;
    bool ok = true;
    double wall = 10;
    Body body = g.sim.cur;
    Cam cam{};
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    auto mid = [&](float z) { return ground(W.xc(z), z); };
    auto look = [&](V3 eye, V3 at, float tanH) {
        eye.y = mx(eye.y, W.H(eye.x, eye.z) + .5f);
        cam.p = eye;
        cam.f = norm(at - eye);
        cam.r = norm(cross(UP, cam.f));
        cam.u = cross(cam.f, cam.r);
        cam.tanH = tanH;
    };
    auto frame = [&](const std::string& name, V3 rider, float speed) {
        wall += 1.0 / 60;
        body.p = rider;
        body.speed = speed;
        MTLCommandBuffer cb = R.queue.commandBuffer();
        R.frame(cb, tgt, g.sim, body, cam, g.sim.time, wall, 1, UIBatch{});
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= !cb.failed();
        if (!name.empty()) {
            ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
            fprintf(stderr, "%-22s gpu %5.2f ms\n", name.c_str(), cb.seconds() * 1000);
        }
    };
    auto shoot = [&](const std::string& name, V3 rider, float speed, int frames = 4) {
        for (int i = 1; i < frames; i++)
            frame("", rider, speed);
        frame(name, rider, speed);
    };
    auto rest = [&](float z) { return mid(mx(5.f, z - 90)); }; // the rider well up the hill: nothing disturbed
    { // the run as others have left it: from where a rider would first see it, and from beside it
        const Rough& Q = W.rough;
        auto behind = [&](float x, float z, float back, float up, float tan, const char* name, int n) {
            const V3 at = ground(x, z), eye = ground(W.xc(z - back) + (x - W.xc(z)) * .6f, z - back) + UP * up;
            look(eye, at + UP * .2f, tan);
            shoot(name, ground(eye.x, z - back + 3), 10, 20);
            (void)n;
        };
        int m = 0, w = 0, r = 0;
        for (auto& p : Q.patches) {
            int& c = p.wash ? w : m;
            if (c++ >= 2)
                continue;
            const float z = .5f * (p.z0 + p.z1), x = W.xc(p.z0 + 5) + .5f * (p.d0 + p.d1);
            char b[64];
            snprintf(b, sizeof b, "2%d_%s_ahead", c + (p.wash ? 4 : 0), p.wash ? "washboard" : "moguls");
            behind(x, p.z0 + 6, 26, 1.9f, .75f, b, 0);
            snprintf(b, sizeof b, "2%d_%s_close", c + (p.wash ? 4 : 0), p.wash ? "washboard" : "moguls");
            look(ground(W.xc(z) + p.clean, z - 7) + UP * 1.6f, ground(W.xc(z) + .5f * (p.d0 + p.d1), z + 1), .7f);
            shoot(b, ground(W.xc(z) + p.clean, z - 4), 10, 20);
        }
        for (auto& p : Q.ruts)
            if (r++ < 2)
                behind(Q.lineAt(p.z0 + 10) + p.off, p.z0 + 10, 15, 1.7f, .7f, r == 1 ? "31_rut" : "32_rut", 0);
        float best = 0, bz = 200;
        for (float z = 150; z < Z_FINISH - 100; z += 5)
            if (Q.wornAt(z) > best)
                best = Q.wornAt(z), bz = z;
        behind(Q.lineAt(bz), bz, 16, 1.9f, .75f, "35_worn_line", 0);
        behind(Q.lineAt(bz) , bz + 6, 40, 9, .6f, "36_worn_line_above", 0);
        fprintf(stderr, "rough: %zu patches, %zu ruts\n", Q.patches.size(), Q.ruts.size());
        if (gSnap)
            return ok ? 0 : 1;
    }

    if (!L.towers.empty()) {
        const V3 t = L.towers[L.towers.size() / 3];
        look(ground(t.x - L.liftSide * 5, t.z + 24) + UP * 1.7f, t + UP * 7.5f, .7f);
        shoot("01_lift_from_below", mid(t.z + 30), 25);
        look(mid(t.z - 45) + UP * 13, t + v3(0, 5, 45), .55f);
        shoot("02_lift_distant", mid(t.z - 62), 20);
        const V3 c = L.chairAt(L.loopS.back() * .2f);
        look(c + v3(-L.liftSide * 7, -3.8f, 9), c - UP * 2.4f, .6f);
        shoot("03_chairs_close", rest(c.z), 10);
        const V3 s = L.towers.back();
        look(s + v3(-L.liftSide * 17, 7, 15), s + UP * 3, .65f);
        shoot("04_lift_station", rest(s.z), 10);
    }
    const Life::Animal* herd = nullptr;
    const Life::Animal* small = nullptr;
    for (auto& a : L.animals)
        (a.kind >= Life::CHAMOIS ? herd : small) = (a.kind >= Life::CHAMOIS ? herd : small) ? (a.kind >= Life::CHAMOIS ? herd : small) : &a;
    if (herd) {
        const V3 p = herd->home;
        const float side = p.x > W.xc(p.z) ? 1.f : -1.f;
        look(p + v3(-side * 6, 2.0f, -5), p + UP * .7f, .45f);
        shoot("05_animals_calm", rest(p.z), 0, 20);
        for (int i = 0; i < 50; i++) // ride up to them
            frame("", mid(p.z - 34 + i * .35f), 20);
        const V3 q = herd->p;
        look(q + v3(-side * 8, 2.6f, -7), q + UP * .6f, .5f);
        frame("06_animals_bolting", mid(p.z - 16), 20);
    }
    if (small) {
        const V3 p = small->home;
        const float side = p.x > W.xc(p.z) ? 1.f : -1.f;
        look(p + v3(-side * 3.2f, 1.2f, -2.6f), p + UP * .35f, .42f);
        shoot("07_animal_small", rest(p.z), 0, 20);
    }
    if (!L.flocks.empty()) {
        const V3 c = L.flocks[0].c;
        look(mid(c.z - 45) + UP * 3, c, .24f);
        shoot("08_birds", mid(c.z - 45), 15);
    }
    for (auto& p : L.people)
        if (p.mesh == LM_SPECT) {
            const V3 rider = mid(p.p.z - 9);
            look(p.p + headOf(p.yaw + 1.9f) * 5.0f + UP * 2.1f, p.p + UP * 1.2f, .48f);
            shoot("09_spectators", rider, 18, 45);
            break;
        }
    for (auto& p : L.people)
        if (p.mesh == LM_PHOTO) {
            look(p.p + headOf(p.yaw + .7f) * 3.6f + UP * 1.5f, p.p + UP * .8f, .45f);
            shoot("10_photographer", mid(p.p.z - 14), 18, 20);
            break;
        }
    if (!L.skiers.empty()) {
        const Life::Skier& s = L.skiers[0];
        const float z = s.z;
        const V3 p = ground(W.xc(z) + s.side * (W.hw(z) + s.off), z);
        look(p + v3(-s.side * 5, 3.0f, 11), p + v3(0, .9f, 2), .4f);
        shoot("11_skier", rest(z), 10, 30);
    }
    if (!L.groomers.empty()) {
        const Life::Groomer& q = L.groomers[0];
        const float z = q.z + q.travel * std::sin((float)std::fmod(wall, 3600) * .16f + q.seed * 6);
        const V3 p = ground(q.x + W.xc(z) - W.xc(q.z), z);
        look(p + v3(-q.side * 8, 5.5f, 8), p + UP * 1.0f, .55f);
        shoot("12_groomer", mid(z - 30), 10, 20);
        if (CO.light >= 2) { // from behind it, down its own headlights
            look(p + v3(-q.side * 3, 7, -10), p + v3(0, 0, 9), .65f);
            shoot("12_groomer_lights", mid(z - 30), 10);
        }
    }
    { // the valley: balloon and paraglider, found by a first look
        const float z = mx(60.f, Z_FINISH * .3f);
        look(mid(z) + UP * 12, mid(z + 200) + v3(L.valley * 150, 60, 0), .8f);
        shoot("", mid(z), 15, 2);
        if (CO.light != 3) {
            const V3 b = L.seenAt.balloon, gl = L.seenAt.glider;
            look(mid(gl.z - 90) + UP * 14, gl, .35f);
            shoot("13_paraglider", mid(gl.z - 80), 15);
            look(mid(b.z - 200) + UP * 25, b + UP * 8, .28f);
            shoot("14_balloon", mid(b.z - 180), 15);
        }
        const double period = 95;
        wall = std::ceil((wall + 100) / period) * period - 70 + 11; // the middle of its crossing
        shoot("", mid(z), 15, 2);
        const V3 he = L.seenAt.heli;
        look(mid(he.z - 80) + UP * 8, he, .28f);
        shoot("15_helicopter", mid(z), 15, 2);
    }
    { // a bough lets its snow go
        const float z0 = Z_FINISH * .25f;
        bool done = false;
        for (int i = 0; i < 80 && !done; i++) {
            const float z = z0 + (i / 16) * 30.f;
            wall += .18; // on to the next fall without drawing every frame
            look(mid(z - 6) + UP * 4, mid(z + 30) + UP * 3, .9f);
            frame("", mid(z), 0);
            for (auto& f : L.falls)
                if (wall - f.t < .2 && f.t > 0) {
                    const V3 p = f.p;
                    look(p + norm(mid(p.z - 8) + UP * 2 - p) * 9.f, p - UP * 1.2f, .45f);
                    shoot("16_bough_snow", mid(z), 0, 40);
                    done = true;
                    break;
                }
        }
    }
    if (!L.guns.empty()) {
        const V3 p = L.guns[0];
        look(p + v3(p.x > W.xc(p.z) ? -12.f : 12.f, 4, -10), p + UP * 3, .6f);
        shoot("17_snow_gun", rest(p.z), 10, 20);
    }
    if (!L.chimneys.empty()) {
        const V3 p = L.chimneys[L.chimneys.size() / 2];
        look(mid(p.z - 30) + UP * 9, p, .5f);
        shoot("18_chimney_smoke", mid(p.z - 30), 10);
    }
    fprintf(stderr, "%s\n", ok ? "life pictures written" : "some pictures failed");
    return ok ? 0 : 1;
}

static int proofModes(const char* dir) {
    static World W;
    static Renderer R;
    if (gSnow >= 0)
        SNOWDAY = gSnow;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1600, h = 900;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    std::vector<std::pair<std::string, std::string>> names;
    for (auto& c : gCourses)
        names.push_back({c.id, c.name});
    g.courseNames = &names;
    ui.where = CO.level + "   ·   " + CO.place;
    ui.courses = (int)gCourses.size();
    g.boot(&W);
    g.par.measure(W);
    g.autoReplay = false;
    g.deep = true;
    bool ok = true;
    float worst = 0;
    int n = 0;
    double sum = 0;
    auto shoot = [&](const std::string& name) {
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= !cb.failed();
        const float ms = (float)(cb.seconds() * 1000);
        worst = mx(worst, ms);
        sum += ms;
        n++;
        if (!name.empty()) {
            ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
            fprintf(stderr, "%-22s gpu %5.2f ms  z %6.1f  %4.1f m/s  place %d\n", name.c_str(), ms, g.sim.p.z, g.sim.spd, g.field.place);
        }
    };
    const float dt = 1.f / 60;
    auto run = [&](float secs, const std::string& name) {
        for (int i = 0; i < (int)(secs * 60); i++) {
            g.tick(dt, autopilot(g.sim, true, .5f));
            shoot("");
        }
        shoot(name);
    };
    auto until = [&](std::function<bool()> f, const std::string& name) {
        for (int i = 0; i < 60 * 200 && !f(); i++) {
            g.tick(dt, autopilot(g.sim, true, .5f));
            if (i % 2 == 0 || gDlss > 0)
                shoot("");
        }
        shoot(name);
    };
    static const char* const WORDS[NPLAY] = {"score", "race", "trial", "slalom", "practice", "freeride", "checkpoint", "knockout"};
    { // the records, with a book part filled
        const ReadInt made = [](const std::string& k, int d) {
            const uint h = hashu((uint)std::hash<std::string>{}(k));
            if (!k.compare(0, 5, "medal"))
                return (int)(h % 6 < 4 ? h % 6 : 0);
            if (!k.compare(0, 6, "goals_") || !k.compare(0, 8, "snowmen_"))
                return (int)(h & 31u);
            return !k.compare(0, 9, "bestScore") && h % 2 ? 12000 : d;
        };
        ui.book = gatherRecords(made, CO.id);
        ui.book.tot.runs = 64, ui.book.tot.falls = 37, ui.book.tot.metres = 81234, ui.book.tot.air = 3.4f, ui.book.tot.trick = 12480, ui.book.tot.trickName = "Backside 1080 boned stalefish";
        run(.5f, "00_menu");
        g.showBook = true;
        run(.8f, "00_records");
        g.showBook = false;
    }
    g.play = NPLAY;
    g.tour.place[0] = 2, g.tour.place[1] = 1, g.tour.place[2] = 4, g.tour.at = 3, g.tour.best = 2;
    run(1.5f, "00_menu_tour");
    g.tour = Tour();
    for (int p : {PLAY_RACE, PLAY_SLALOM, PLAY_TRIAL, PLAY_PRACTICE, PLAY_FREE, PLAY_CHECKPOINT, PLAY_KNOCKOUT}) {
        if (!canPlay(p, W) || (gPlay >= 0 && gPlay != p))
            continue;
        const std::string a = std::to_string(p) + "_" + WORDS[p] + "_";
        g.menuHome();
        g.play = p;
        run(1.4f, a + "a_menu");
        if (p == PLAY_TRIAL) { // a ghost to chase: the machine, a little off his line
            Sim s;
            s.rival = true;
            s.play = p;
            s.reset(&W);
            s.start();
            g.ghost.begin();
            while (s.phase == RIDE) {
                s.step(autopilot(s, true));
                s.stamps.clear();
                g.ghost.record(s);
            }
            g.ghost.keep(s.clock);
        }
        g.act(A_START);
        run(1.2f, a + "b_start");
        until([&] { return g.sim.phase == RIDE && g.sim.clock > 3.5f; }, a + "c_early");
        until([&] { return g.sim.clock > 7 && !g.sim.air && std::fabs(g.sim.lean) > .35f; }, a + "d_carve");
        until([&] { return g.sim.play == PLAY_SLALOM || g.sim.phase == DONE || (g.sim.airT > .7f && !g.sim.air && g.sim.groundT > .28f && g.sim.groundT < 1.2f); }, a + "e_landed");
        { // back over his shoulder, at the hole and the furrow
            const Cam was = g.cam.out;
            Cam& c = g.cam.out;
            const V3 h = headOf(g.sim.dir), at = g.body.p - h * 5.f;
            c.p = g.body.p + h * 1.5f + rightOf(g.sim.dir) * 3.2f + UP * 2.4f;
            c.f = norm(at - c.p);
            c.r = norm(cross(UP, c.f)); 
            if (dot(c.r, was.r) * dot(c.f, was.f) < 0) // whichever hand the lens is
                c.r = c.r * -1.f;
            c.u = was.u;
            c.u = cross(c.f, c.r);
            if (c.u.y < 0)
                c.u = c.u * -1.f;
            for (int i = 0; i < 12; i++)
                shoot("");
            shoot(a + "e2_marks");
            g.cam.out = was;
        }
        for (size_t i = 0; p == PLAY_RACE && i < W.nets.size() && i < 3; i++)
            until([&] { return g.sim.p.z > W.nets[i].p[W.nets[i].p.size() / 3].z - 12; }, a + "f_net" + std::to_string(i));
        if (p == PLAY_PRACTICE) {
            g.pause();
            run(.8f, a + "p_paused");
            g.photo.begin(g.cam.out);
            g.photo.move(W, g.body.p, v3(2, .5f, 5), .9f, -.05f, 0, 0, 1);
            run(.5f, a + "q_photo");
            g.act(A_RESUME);
            g.cam.lookX = .5f;
            run(.7f, a + "r_look_right");
            g.cam.lookX = 1, g.cam.lookY = .1f;
            run(.7f, a + "r_look_back");
            g.cam.lookX = g.cam.lookY = 0;
            run(.6f, a + "r_look_ahead");
            run(1.5f, "");
            if (!g.field.r.empty()) { // an elbow for whoever is alongside
                g.sim.dropIn(W.xc(260), 260, W.spineYaw(260), 15);
                Sim& him = g.field.r[0].s;
                him.dropIn(W.xc(260), 260, W.spineYaw(260), 15);
                const V3 rt = rightOf(g.sim.dir);
                him.p = him.p + rt * 1.4f;
                g.sim.invuln = him.invuln = 0;
                for (int i = 0; i < 60; i++) {
                    Input in = autopilot(g.sim, false);
                    in.jump = false;
                    in.flip = i == 14 ? 1.f : 0.f;
                    g.tick(dt, in);
                    shoot(i == 12 ? a + "s_shove_before" : i == 20 ? a + "s_shove_hit" : i == 34 ? a + "s_shove_after" : "");
                }
            }
            { // straight at a flag
                int at = -1;
                for (size_t i = 0; i < W.posts.size() && at < 0; i++)
                    if (W.posts[i].kind == 0 && W.posts[i].p.z > g.sim.p.z + 40)
                        at = (int)i;
                if (at >= 0) {
                    const V3 q = W.posts[(size_t)at].p;
                    g.sim.dropIn(q.x, q.z - 9, 0, 17);
                    for (int i = 0; i < 90; i++) {
                        Input in = autopilot(g.sim, false);
                        in.steer = std::clamp((q.x - g.sim.p.x) * .5f - g.sim.dir, -1.f, 1.f) * (g.sim.p.z < q.z ? 1.f : 0.f);
                        g.cam.lookX = g.sim.p.z > q.z ? 1.f : 0.f;
                        g.tick(dt, in);
                        shoot(i == 20 ? a + "s_flag_before" : i == 36 ? a + "s_flag_hit" : i == 48 ? a + "s_flag_falling" : i == 89 ? a + "s_flag_down" : "");
                    }
                    fprintf(stderr, "flags down: %zu\n", W.down.size());
                    g.cam.lookX = 0;
                }
            }
            Input swap = autopilot(g.sim, false);
            swap.stance = true;
            g.tick(dt, swap);
            shoot("");
            run(.12f, a + "s_stance_turning");
            run(1.2f, a + "s_stance_switch");
            g.sim.chain = 2, g.sim.chainT = 2.4f, g.sim.trickScore += 4200;
            shoot("");
            g.sim.chain = 3, g.sim.chainT = 2.4f, g.sim.trickScore += 7350;
            run(.8f, a + "s_combo");
            g.cam.lookX = -.5f;
            run(.6f, a + "s_stance_side");
            g.cam.lookX = 0;
            for (float l : {1.f, -1.f}) { // weight on the nose, then the tail
                for (int i = 0; i < 40; i++) {
                    Input w = autopilot(g.sim, false);
                    w.lean = l * .8f;
                    g.cam.lookX = -.5f;
                    g.tick(dt, w);
                    shoot("");
                }
                shoot(a + (l > 0 ? "s_weight_nose" : "s_weight_tail"));
            }
            g.cam.lookX = 0;
        }
        until([&] { return g.sim.p.z > Z_FINISH - 70; }, a + "g_run_in");
        until([&] { return g.sim.phase == DONE && g.sim.doneT > .5f; }, a + "h_finish");
        until([&] { return g.mode == M_RESULTS && g.modeT > 2.4f; }, a + "i_results");
    }
    fprintf(stderr, "%d frames, mean %.2f ms, worst %.2f ms\n", n, sum / n, worst);
    return ok ? 0 : 1;
}

// The record book: old settings read into it, what is earned written out and read back.
static void bookTest() {
    std::map<std::string, int> ints = {{"bestScore", 83130}, {"racePlace_bruson_powder", 2}, {"trialMs_bruson", 70000}, {"goals_halden", 5}, {"snowmen_halden", 31}};
    std::map<std::string, std::string> words;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ints.find(k); return i == ints.end() ? d : i->second; };
    const WriteInt write = [&](const std::string& k, int v) { ints[k] = v; };
    check(recordKey("bestScore", "halden", 0) == "bestScore" && recordKey("trialMs", "bruson", 1) == "trialMs_bruson_powder", "old names for bests", "%s", recordKey("trialMs", "bruson", 1).c_str());
    MountainRecord h, q;
    h.load(read, "halden");
    q.load(read, "bruson");
    check(h.ridden[PLAY_SCORE] && !h.medal[PLAY_SCORE] && h.goals == 5 && h.men == 31 && q.medal[PLAY_RACE] == 2 && q.ridden[PLAY_TRIAL], "records made before the book", "race medal %d", q.medal[PLAY_RACE]);
    Totals t;
    t.runs = 3, t.falls = 2, t.metres = 4321, t.air = 2.75f, t.trick = 9000, t.trickName = "Backside 720 mute";
    t.save(write, [&](const std::string& k, const std::string& v) { words[k] = v; });
    Totals u;
    u.load(read, [&](const std::string& k) { return words[k]; });
    check(u.runs == 3 && u.falls == 2 && u.metres == 4321 && u.air == 2.75f && u.trick == 9000 && u.trickName == t.trickName, "totals survive the file", "%d runs", u.runs);
    // a run that wins a medal, kept and read again
    static Game g;
    g.book = h;
    g.tally.add(h);
    g.tally.add(q);
    g.jackets0 = g.jacketsOpen();
    g.event = g.sim.play = PLAY_SCORE;
    g.par.score = 40000;
    g.best = {20000, 80, false};
    g.sim.score = 31000;
    g.keepRun();
    check(g.rec.medal == 2 && g.book.medal[PLAY_SCORE] == 2 && g.best.score == 31000 && g.tally.silvers == 2, "a new medal", "%d", g.rec.medal);
    Board b;
    g.fill(b);
    check(b.medalNew && b.note == "Personal best by 11,000" && !b.lines.empty() && b.lines[0].first == "Gold at " + Sim::commas(g.par.target(1)) + ": " + Sim::commas(g.par.target(1) - 31000) + " more needed", "results point on", "%s",
          b.lines.empty() ? "" : b.lines[0].first.c_str());
    write(medalKey(PLAY_SCORE, "halden"), g.book.medal[PLAY_SCORE]);
    h.load(read, "halden");
    g.keepRun();
    check(h.medal[PLAY_SCORE] == 2 && !g.rec.medal && g.tally.silvers == 2, "a medal is won once", "%d", h.medal[PLAY_SCORE]);
    g.event = g.sim.play = PLAY_RACE;
    g.field.place = 2, g.level = 0, g.sim.clock = 70;
    g.keepRun();
    g.level = 2, g.sim.clock = 72;
    g.keepRun();
    check(g.rec.race == 2 && g.rec.raceLevel == 3 && g.rec.raceTime == 70, "a race keeps its time and its rivals", "level %d, %.1f s", g.rec.raceLevel, g.rec.raceTime);
    Tour a, c;
    std::vector<Standing> order{{0, 1, true}, {-1, 2, true}, {1, 3, true}};
    for (int i = 0; i < NTOUR; i++)
        a.award(order);
    a.save(write);
    c.load(read);
    check(c.over() && c.place[0] == 2 && c.place[NTOUR - 1] == 2 && c.best == 2, "a tour survives the file", "best %d", c.best);
    c.restart();
    check(c.at == 0 && !c.place[0] && c.best == 2, "the best finish outlasts the tour", "best %d", c.best);
    bool back = savedPlay(NPLAY) == 6 && playSaved(6) == NPLAY;
    for (int p = 0; p <= NPLAY; p++)
        back &= playSaved(savedPlay(p)) == p && (p >= 6 || savedPlay(p) == p);
    check(back, "the saved mode reads back, and old settings mean what they did", "tour saved as %d", savedPlay(NPLAY));
    Tally y;
    int open = 0;
    for (int j = 0; j < NJACKET; j++)
        open += y.open(j);
    y.golds = 3;
    check(open == 6 && y.open(6) && y.open(9) && !y.open(11) && jacketNeeds(9) == "3 golds" && !JACKETS[0].suit.jacket.w, "jackets are earned", "%d open at the start", open);
}

// ================================================================ --test-options
static int optionsTest() {
    gFail = 0;
    std::map<std::string, int> file = {{"bestScore", 83130}, {"vibration", 0}, {"skipHighlights", 1}, {"fov", 500}, {"exposure", -99}, {"volMusic", 30}};
    auto read = [&](const char* k, int d) { auto i = file.find(k); return i == file.end() ? d : i->second; };
    auto write = [&](const char* k, int v) { file[k] = v; };
    Options o;
    check(o.lens() == 1 && o.gain() == 1 && o.camBack() == 1 && o.camLift() == 0 && o.camShake() == 1 && o.landHelp() == 0 && o.steer(.37f) == .37f && o.limit() == 0,
          "defaults change nothing", "lens %g gain %g", o.lens(), o.gain());
    o.load(read);
    check(o.fov == 110 && o.exposure == -4 && o.music == 30, "values are clamped", "fov %d exposure %d", o.fov, o.exposure);
    check(o.vibration == 0 && o.autoReplay == 0, "old keys still read", "vibration %d replay %d", o.vibration, o.autoReplay);
    o.mph = 1;
    o.frameLimit = 4;
    o.save(write);
    Options p;
    p.load(read);
    check(p.mph == 1 && p.limit() == 144 && p.fov == 110 && file["bestScore"] == 83130 && !file.count("dlss"), "round trip", "limit %d", p.limit());
    check(o.rebind(B_JUMP, 0, 0x10) == B_MARK && o.bind[B_JUMP][0] == 0x10 && o.bind[B_MARK][0] == 0x39, "a taken key is swapped", "mark now %s", o.key(B_MARK).c_str());
    check(o.rebind(B_TUCK, 0, 0x01) < 0 && o.bind[B_TUCK][0] == 0x148, "Escape cannot be bound", "tuck %s", o.key(B_TUCK).c_str());
    o.rebind(B_BRAKE, 0, 0x4B);
    check(o.boundTo(0x14B) == B_BRAKE && o.bind[B_LEFT][0] == 0x150, "number pad arrows are arrows", "left %s", o.key(B_LEFT).c_str());
    o.save(write);
    p.load(read);
    check(!memcmp(o.bind, p.bind, sizeof o.bind), "keys survive the file", "jump %s", p.key(B_JUMP).c_str());
    file["key_left"] = file["key_right"] = 0x22;
    p.load(read);
    check(p.bind[B_LEFT][0] == 0x14B && p.bind[B_JUMP][0] == 0x39, "a muddled file falls back", "left %s", p.key(B_LEFT).c_str());
    OptScreen s;
    s.show();
    s.setTab(T_CONTROLS);
    s.row = B_HUD;
    check(s.choose(o) == DO_NONE && s.capture == B_HUD, "choosing a key waits for one", "%d", s.capture);
    s.press(o, 0x01);
    check(s.capture < 0 && o.bind[B_HUD][0] == 0x23, "Escape cancels", "%s", o.key(B_HUD).c_str());
    s.row = 0;
    s.move(-1);
    check(s.rows()[(size_t)s.row]->act == DO_RESET && s.scroll > 0, "up from the top reaches the reset row", "scroll %d", s.scroll);
    s.choose(o);
    check(o.bind[B_JUMP][0] == 0x39, "reset puts the keys back", "%s", o.key(B_JUMP).c_str());
    for (int t = 0; t < NTAB; t++) {
        s.setTab(t);
        s.row = (int)s.rows().size() - 1;
        s.choose(o);
    }
    Options def;
    int off = 0;
    for (auto& it : optItems())
        off += it.v && !(it.flags & OF_KEEP) && it.v != &Options::dlss && it.v != &Options::frameGen && o.*it.v != def.*it.v;
    check(!off, "reset covers every page", "%d rows differ", off);
    Pad pad;
    pad.dead = .3f;
    pad.swapped = true;
    pad.reset();
    PadReport q;
    q.x = .25f;
    q.brake = 1;
    pad.sample(q);
    check(pad.steer == 0 && pad.tuck == 1 && pad.brake == 0, "dead zone and swapped triggers", "tuck %g", pad.tuck);
    Sim a, b;
    check(a.landHelp == 0 && !b.railHelp, "no assists unless asked", "%g", a.landHelp);
    bookTest();
    printf(gFail ? "%d FAILED\n" : "options: all passed\n", gFail);
    return gFail ? 1 : 0;
}

// ================================================================ --proof-music
// Listens to the music folder without a loudspeaker: the menu, then a stretch of every song under a ride.
static int proofMusic(const char* wav) {
    Music music; // outlives the engine
    SnowAudio audio;
    music.setFolder(exeFolder() + L"music");
    audio.soundtrack(&music);
    audio.volumes(1, 1, .7f, 1);
    std::vector<float> all, buf(480 * 2);
    bool ok = true;
    double sum = 0;
    float peak = 0;
    auto run = [&](int mode, float secs) {
        sum = peak = 0;
        const int n = (int)(secs * 100);
        for (int i = 0; i < n; i++) {
            const bool up = mode == 1 && i % 900 > 700 && i % 900 < 860;
            audio.update(mode == 1 ? 21.f : 0, mode == 1 ? .4f * std::sin(i * .012f) : 0, 0, up, up ? 3.f : 0, i % 900 == 860 && mode == 1 ? .6f : 0, false, false, false, mode, false);
            music.scene(mode, up, i % 900 == 860 && mode == 1 ? .6f : 0, 21, .01f);
            audio.renderOffline(buf.data(), 480);
            for (float v : buf)
                sum += v * v, peak = mx(peak, std::fabs(v));
            all.insert(all.end(), buf.begin(), buf.end());
            Sleep(i % 4 == 0 ? 10 : 0);
        }
        sum = std::sqrt(sum / (n * 960.));
        std::string t = "(none)", a;
        float since = 0;
        ok &= music.nowPlaying(t, a, since) && peak < 1;
        printf("%-6s %-40s %-18s %5.1f s in   rms %.3f  peak %.2f\n", mode ? "ride" : "title", t.c_str(), a.c_str(), since, sum, peak);
    };
    Sleep(2500);
    printf("%d songs\n", music.count());
    run(0, 8);
    music.next();
    run(0, 8);
    for (int i = 0; i < 9; i++) {
        run(1, 13);
        music.next();
    }
    FILE* f = fopen(wav, "wb");
    if (!f)
        return 1;
    const uint32_t bytes = (uint32_t)all.size() * 2, rate = 48000, byteRate = rate * 4, riff = bytes + 36, sixteen = 16;
    const uint16_t pcm = 1, two = 2, four = 4, bits = 16;
    fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&sixteen, 4, 1, f), fwrite(&pcm, 2, 1, f), fwrite(&two, 2, 1, f);
    fwrite(&rate, 4, 1, f), fwrite(&byteRate, 4, 1, f), fwrite(&four, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&bytes, 4, 1, f);
    for (float v : all) {
        const int16_t s = (int16_t)(std::clamp(v, -1.f, 1.f) * 32767);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
    return ok && music.count() > 0 ? 0 : 1;
}
// ================================================================ --proof-voice
// Every line of the announcer in turn, through the game's own sound with a ride under it, and a few checks of who may speak when.
static int proofVoice(const char* wav) {
    gFail = 0;
    Voice voice; // outlives the engine
    SnowAudio audio;
    voice.load(exeFolder() + L"voice");
    while (!voice.ready())
        Sleep(10);
    audio.announcer(&voice);
    audio.volumes(1, 1, .7f, 1);
    // a stand-in for the soundtrack: three notes and a beat, as loud as Music.h makes a song (0.27 rms at unit volume)
    struct Band : SnowMusic {
        bool on = false;
        float duck = 1, g = 0;
        uint n = 0;
        void control(float d) noexcept override { duck = d; }
        void tick(float& l, float& r) noexcept override {
            const float t = n++ / 48000.f, beat = std::exp(-std::fmod(t, .34f) * 6);
            g += ((on ? duck : 0.f) - g) * .002f;
            const float x = std::sin(6.2831853f * 110 * t) + std::sin(6.2831853f * 277 * t) + std::sin(6.2831853f * 659 * t);
            l = r = .27f * g * x * (.55f + 1.1f * beat) / 1.34f;
        }
    } band;
    audio.soundtrack(&band);
    std::vector<float> all, buf(480 * 2);
    float peak = 0;
    auto run = [&](float secs, double* rms = nullptr) {
        double sum = 0;
        const int n = (int)(secs * 100 + .5f);
        for (int i = 0; i < n; i++) {
            audio.snow(.6f, .1f);
            audio.update(17, .3f * std::sin(all.size() * 2e-5f), 0, false, 0, 0, false, false, false, 1, false);
            audio.renderOffline(buf.data(), 480);
            voice.step(.01f);
            for (float v : buf)
                sum += v * v, peak = mx(peak, std::fabs(v));
            all.insert(all.end(), buf.begin(), buf.end());
        }
        if (rms)
            *rms = n ? 10 * std::log10(sum / (n * 960.) + 1e-12) : -120;
    };
    // the list of lines that should be there
    int listed = 0;
    std::string missing;
    if (FILE* f = _wfopen((exeFolder() + L"voice\\lines.txt").c_str(), L"rb")) {
        char line[200];
        while (fgets(line, sizeof line, f))
            if (char* bar = strchr(line, '|'); bar && line[0] != '#') {
                const std::string name = music_detail::trimmed(std::string(line, bar));
                bool there = false;
                for (const auto& c : voice.clips())
                    there |= c.name == name;
                listed++;
                if (!there)
                    missing += name + " ";
            }
        fclose(f);
    }
    check(listed > 100 && missing.empty(), "no line is missing", "%d listed %s", listed, missing.c_str());
    for (const Course& c : gCourses) {
        bool there = false;
        for (const auto& k : voice.clips())
            there |= k.group == "mountain_" + c.id;
        if (!there)
            printf("      no name is spoken for the mountain %s\n", c.id.c_str());
    }
    double bed = 0, song = 0, both = 0;
    run(2, &bed);
    band.on = true;
    run(.5f);
    run(2, &both);
    song = 10 * std::log10(std::max(1e-12, std::pow(10, both / 10) - std::pow(10, bed / 10)));
    // as he is heard in a ride: six calls over the bed and the song
    const size_t from = all.size();
    float loudest = 0;
    for (const char* name : {"go_1", "stomp_1", "huge_1", "fall_1", "combo_1", "gold_1"}) {
        peak = 0;
        voice.say(name, Voice::START);
        float secs = 1;
        for (const auto& c : voice.clips())
            if (c.name == name)
                secs = c.seconds();
        run(secs + .9f);
        loudest = mx(loudest, peak);
    }
    if (FILE* f = _wfopen((std::filesystem::path(wide(wav)).wstring() + L".ride.raw").c_str(), L"wb")) {
        fwrite(all.data() + from, sizeof(float), all.size() - from, f);
        fclose(f);
    }
    // the level of each line while it speaks, against what it has to be heard over
    std::vector<double> level;
    for (const auto& c : voice.clips()) {
        std::vector<double> blocks;
        double top = 0;
        for (size_t i = 0; i + 2400 <= c.pcm.size(); i += 2400) {
            double sum = 0;
            for (size_t k = i; k < i + 2400; k++)
                sum += c.pcm[k] * c.pcm[k];
            blocks.push_back(sum / 2400);
            top = std::max(top, blocks.back());
        }
        double sum = 0;
        int n = 0;
        for (double b : blocks)
            if (b > top * .1)
                sum += b, n++;
        level.push_back(10 * std::log10(sum / std::max(1, n) + 1e-12));
    }
    std::sort(level.begin(), level.end());
    const double low = level.empty() ? -120 : level[0], mid = level.empty() ? -120 : level[level.size() / 2];
    printf("      ride bed %.1f dB, song %.1f dB (rms %.3f), lines %.1f dB (quietest %.1f)\n", bed, song, std::pow(10, song / 20), mid, low);
    printf("      over the bed %+.1f dB, over the song %+.1f dB, before either is ducked; ducked, 5 and 7 dB more\n", mid - bed, mid - song);
    check(low - bed >= 6 && low - song >= 3, "every line stands over the ride and the music", "%+.1f and %+.1f dB at the least", low - bed, low - song);
    check(loudest < .95f, "the mix stays under 0.95", "peak %.2f", loudest);
    band.on = false;
    run(1);
    band.on = true;
    float worst = 0, total = 0;
    int unsaid = 0;
    for (const auto& c : voice.clips()) {
        float top = 0;
        double sum = 0;
        for (float v : c.pcm)
            top = mx(top, std::fabs(v)), sum += v * v;
        worst = mx(worst, top), total += c.seconds();
        peak = 0;
        unsaid += !voice.say(c.name, Voice::START);
        run(c.seconds() + .3f);
        printf("%-24s %4.2f s   level %6.1f dB   peak %.2f   in the mix %.2f\n", c.name.c_str(), c.seconds(),
               10 * std::log10(sum / std::max<size_t>(1, c.pcm.size()) + 1e-12), top, peak);
        if (peak >= .95f || top >= .9f)
            check(false, "nothing clips", "%s: %.2f, %.2f in the mix", c.name.c_str(), top, peak);
    }
    check(!unsaid && worst < .99f, "every line plays, and none clips", "%zu lines, %.0f s, loudest %.2f", voice.clips().size(), total, worst);
    band.on = false;
    run(30);
    check(voice.say("landed", Voice::CHAT), "a line in play", "%s", "");
    check(!voice.say("landed", Voice::CHAT) && !voice.say("grab", Voice::PLAY), "one voice at a time, and a gap after", "%s", "");
    check(voice.say("fall", Voice::BIG), "a fall cuts in", "%s", "");
    run(3);
    check(!voice.say("grab", Voice::PLAY) && voice.say("finish", Voice::BIG), "only the big things come within five seconds", "%s", "");
    run(3);
    run(25);
    const bool once = voice.say("fall_1", Voice::BIG);
    run(10);
    check(once && !voice.say("fall_1", Voice::BIG), "the same line not again within twenty seconds", "%s", "");
    run(15);
    voice.chattiness(Voice::SOMETIMES);
    check(!voice.say("landed", Voice::CHAT) && voice.say("grab", Voice::PLAY), "sometimes says less", "%s", "");
    voice.chattiness(Voice::OFF);
    run(.1f);
    double quiet = 0;
    check(!voice.say("fall", Voice::BIG), "off is off", "%s", "");
    run(2, &quiet);
    check(std::fabs(quiet - bed) < 3, "and the sound comes back", "bed %.1f dB before, %.1f after", bed, quiet);
    FILE* f = fopen(wav, "wb");
    if (!f)
        return 1;
    const uint32_t bytes = (uint32_t)all.size() * 2, rate = 48000, byteRate = rate * 4, riff = bytes + 36, sixteen = 16;
    const uint16_t pcm = 1, two = 2, four = 4, bits = 16;
    fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&sixteen, 4, 1, f), fwrite(&pcm, 2, 1, f), fwrite(&two, 2, 1, f);
    fwrite(&rate, 4, 1, f), fwrite(&byteRate, 4, 1, f), fwrite(&four, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&bytes, 4, 1, f);
    for (float v : all) {
        const int16_t s = (int16_t)(std::clamp(v, -1.f, 1.f) * 32767);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
    printf(gFail ? "%d FAILED\n" : "voice: all passed\n", gFail);
    return gFail ? 1 : 0;
}
// ================================================================ --proof-options
static int proofOptions(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    static Game g;
    static UI ui;
    static Options o;
    o.dlssWhy = "no NVIDIA graphics card";
    o.nowPlaying = "Alpine Morning (Pixabay)";
    ui.opt = &o;
    ui.where = CO.level + "   ·   " + CO.place;
    ui.courses = (int)gCourses.size();
    g.boot(&W);
    g.par.measure(W);
    bool ok = true;
    const float dt = 1.f / 60;
    const struct { int w, h; const char* tag; } SIZES[] = {{1600, 900, "16x9"}, {1200, 900, "4x3"}, {2560, 1080, "wide"}};
    for (int i = 0; i < 90; i++)
        g.tick(dt, Input());
    for (auto& z : SIZES) {
        if (!fit(R, z.w, z.h, 0))
            return 1;
        MTLTexture tgt = R.tex2(F_OUT, z.w, z.h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        auto shoot = [&](const std::string& name) {
            g.draw(ui, z.w, z.h, -1, -1);
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, ui.out);
            cb.commit();
            cb.waitUntilCompleted();
            ok &= !cb.failed() && savePNG(tgt, std::string(dir) + "/" + name + "_" + z.tag + ".png");
            fprintf(stderr, "%s_%s: %zu quads\n", name.c_str(), z.tag, ui.out.q.size());
            ok &= ui.out.q.size() <= (size_t)Renderer::UIMAX;
        };
        for (int paused = 0; paused < 2; paused++) {
            g.menuHome();
            g.titleA = 1;
            g.hudA = g.pauseA = g.resA = g.optA = 0;
            g.modeT = 3;
            g.open = 1;
            g.options = false;
            if (paused) {
                g.act(A_START);
                for (int i = 0; i < 240; i++)
                    g.tick(dt, autopilot(g.sim, true, 0));
                g.pause();
                g.titleA = g.hudA = 0;
                g.pauseA = 1;
                shoot("pause");
            } else {
                g.cam.update(W, g.sim, g.body, dt, 1, true);
                shoot("title");
            }
            g.options = true;
            g.optA = 1;
            ui.os.show();
            for (int t = 0; t < NTAB; t++) {
                ui.os.setTab(t);
                ui.os.row = t == T_CONTROLS ? B_JUMP : 1;
                shoot(std::string(paused ? "pause_" : "title_") + std::to_string(t) + "_" + TAB_NAMES[t]);
            }
        }
        // a key being waited for, the foot of a long page, the pad's words, and the HUD at its largest and its least
        ui.os.setTab(T_CONTROLS);
        ui.os.row = B_TUCK;
        ui.os.capture = B_TUCK;
        shoot("capture");
        ui.os.capture = -1;
        ui.os.move(-ui.os.row - 1);
        ui.pad = &playstation;
        shoot("controls_foot");
        ui.pad = nullptr;
        g.options = false;
        g.optA = 0;
        g.restart();
        for (int i = 0; i < 700; i++)
            g.tick(dt, autopilot(g.sim, true, 0));
        g.hudA = 1;
        o.hudSize = 140, o.gateArrow = 1, o.mph = 1, o.bigTips = 1, g.sim.boost = 2;
        ui.learned = 0;
        shoot("hud_large");
        o.hudSize = 80, o.hudParts = 1;
        shoot("hud_minimal");
        o.hudSize = 100, o.gateArrow = o.mph = o.bigTips = o.hudParts = 0;
    }
    // what the settings do to the picture itself
    fit(R, 1600, 900, 0);
    MTLTexture tgt = R.tex2(F_OUT, 1600, 900, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    for (int v = 0; v < 2; v++) {
        if (v) {
            o.fov = 100, o.exposure = 2, o.camDistance = 2, o.camHeight = 2, o.vignette = 100;
            R.contrast = true;
        }
        R.gain = o.gain();
        R.vignette = o.vignette / 50.f;
        g.cam.lens = o.lens(), g.cam.back = o.camBack(), g.cam.lift = o.camLift();
        g.restart();
        for (int i = 0; i < 330; i++)
            g.tick(dt, autopilot(g.sim, true, 0));
        g.hudA = 1;
        g.draw(ui, 1600, 900, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        ok &= !cb.failed() && savePNG(tgt, std::string(dir) + (v ? "/ride_changed.png" : "/ride_default.png"));
    }
    return ok ? 0 : 1;
}

// The rider's poses, one by one: every grab plain and boned, and the presses.
static int proofTricks(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 960, h = 720;
    R.setTier(TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    Sim s;
    s.deep = true;
    s.reset(&W);
    s.start();
    s.dropIn(W.lineX(120), 120, W.spineYaw(120), 15);
    UIBatch none;
    static UI ui;
    ui.begin(w, h, -1, -1);
    none.atlas = ui.out.atlas;
    double t = 1;
    bool ok = true;
    for (int k = 0; k < Sim::NHOLD * 2 + 6; k++) {
        Body b = s.cur;
        const bool air = k < Sim::NHOLD * 2;
        std::string name;
        if (air) {
            b.p.y += 1.7f;
            b.height = 1.7f;
            b.air = b.trick = b.grab = 1;
            b.stance = .62f;
            b.sink = 0;
            b.v.y = 0;
            b.hold = (float)(k / 2);
            b.bone = (float)(k & 1);
            name = std::to_string(k / 2) + "_" + Sim::holdName(k / 2) + (k & 1 ? "_boned" : "");
        } else {
            const int q = k - Sim::NHOLD * 2;
            b.press = q & 1 ? -1.f : 1.f;
            b.spin = q / 2 * .9f;
            b.sink = 0;
            name = "press_" + std::to_string(q);
        }
        const V3 fd = headOf(b.yaw), rt = rightOf(b.yaw), at = b.p + UP * .75f;
        for (int side = 0; side < 2; side++) {
            Cam c;
            c.p = at + (side ? rt * -1.f : rt) * 2.7f + fd * 1.5f + UP * .3f;
            c.f = norm(at - c.p);
            c.r = norm(cross(UP, c.f));
            c.u = cross(c.f, c.r);
            c.tanH = .52f;
            for (int i = 0; i < 24; i++) {
                t += 1. / 60;
                MTLCommandBuffer cb = R.queue.commandBuffer();
                R.frame(cb, tgt, s, b, c, s.time, t, 1, none);
                cb.commit();
                cb.waitUntilCompleted();
                dlss.endOffline();
                ok &= !cb.failed();
            }
            ok &= savePNG(tgt, std::string(dir) + "/" + name + (side ? "_heel" : "_toe") + ".png");
        }
    }
    for (size_t i = 0; i < W.men.size() && i < 3; i++) { // and the snowmen
        const F4 q = W.men[i];
        const V3 at = v3(q.x, q.y + .8f, q.z), f = headOf(q.w);
        Cam c;
        c.p = at + f * 2.6f + rightOf(q.w) * 1.1f + UP * .25f;
        c.p.y = mx(c.p.y, W.H(c.p.x, c.p.z) + .5f);
        c.f = norm(at - c.p);
        c.r = norm(cross(UP, c.f));
        c.u = cross(c.f, c.r);
        c.tanH = .5f;
        Body b = s.cur;
        b.p = at + f * -30.f; // the snow is finest near him
        b.p.y = W.H(b.p.x, b.p.z);
        for (int k = 0; k < 24; k++) {
            t += 1. / 60;
            MTLCommandBuffer cb = R.queue.commandBuffer();
            R.frame(cb, tgt, s, b, c, s.time, t, 1, none);
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
        }
        ok &= savePNG(tgt, std::string(dir) + "/snowman_" + std::to_string(i) + ".png");
    }
    return ok ? 0 : 1;
}

struct App {
    HWND win = nullptr, note = nullptr;
    HFONT noteFont = nullptr, waitFont = nullptr;
    std::wstring noteText, ini;
    Swapchain swap;
    std::unique_ptr<World> world = std::make_unique<World>();
    int course = 0, wantCourse = 0;
    double switchAt = 0;
    Renderer r;
    UI ui;
    Game g;
    Music music; // before the engine that plays it
    Voice voice; // likewise
    SnowAudio audio;
    // what the sound and the pad remember from one frame to the next
    Soundscape scape;
    bool aheadWas[8] = {}, feltAir = false;
    float bumpWas = 0;
    int hour = -1; // light asked for on every mountain; -1 as each was made
    bool shoot = false, lookDrag = false;
    float songT = 99, wheelZoom = 0, lookX = 0, lookY = 0;
    Pads pads;
    Pad pad;
    Governor gov;
    Options opt;
    int dragging = -1;      // the options row whose slider the mouse has hold of
    unsigned dirs = 0;      // pad directions held in the options, for repeating
    double repeatAt = 0;
    bool squeezed = false; // the right trigger, as a button on the title
    bool latched = false, tuckWas = false; // tuck as a switch
    std::shared_ptr<replay::Job> job;
    std::thread worker;
    bool ready = false, okay = false, audioOn = false, battery = false, full = false, quitAfterSave = false, savingTall = false, showMeter = false,
         sizing = false, tracking = false, closing = false, hidden = false;
    int upscaling = 0, wantGen = 0;
    bool swapDirty = true;
    float mx_ = -1, my_ = -1;
    double last = 0, noteUntil = 0, power = 0, statT = 0, rideFrom = 0, nextTick = 0;
    int ticks = 0, drawn = 0, gpuN = 0, shownPer = 1, dw = 0, dh = 0;
    uint seen = 0;
    float gpuSum = 0, turnSum = 0;
    WINDOWPLACEMENT before{sizeof(WINDOWPLACEMENT)};
    // Riding keys, by action and by which of its two keys. They are positions, so that WASD and ZX sit where they do on any layout.
    bool keys[NBIND][2] = {}, tap[NBIND] = {};
    double downAt[NBIND] = {};

    // ---- settings
    int read(const wchar_t* k, int d) const { return (int)GetPrivateProfileIntW(L"Downhill", k, d, ini.c_str()); }
    void write(const wchar_t* k, int v) const { WritePrivateProfileStringW(L"Downhill", k, std::to_wstring(v).c_str(), ini.c_str()); }
    static std::wstring known(REFKNOWNFOLDERID id) {
        PWSTR p = nullptr;
        std::wstring s;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p)))
            s = p;
        CoTaskMemFree(p);
        return s;
    }
    void loadSettings() {
        std::wstring d = known(FOLDERID_RoamingAppData) + L"\\Downhill";
        CreateDirectoryW(d.c_str(), nullptr);
        ini = d + L"\\settings.ini";
        course = wantCourse = std::max(0, findCourse(gCourse.empty() ? readText(L"course") : gCourse));
        SNOWDAY = gSnow >= 0 ? gSnow : gRideSeconds ? 0 : std::clamp(read(L"snow", 0), 0, NSNOW - 1);
        g.level = gRideSeconds ? 1 : std::clamp(read(L"rivals", 1), 0, NLEVELS - 1);
        g.play = gPlay >= 0 ? gPlay : gRideSeconds ? PLAY_SCORE : playSaved(read(L"mode", PLAY_RACE));
        if (!gRideSeconds) {
            g.tour.load(readInt());
            g.totals.load(readInt(), readStr());
            ui.learned = tipsSaved = (uint)read(L"tipsSeen", 0);
        }
        for (auto& c : gCourses)
            names.push_back({c.id, c.name});
        g.courseNames = &names;
        if (!gRideSeconds) {
            g.tally = gatherRecords(readInt(), "").tally;
            const int j = std::clamp(read(L"jacket", 0), 0, NJACKET - 1);
            g.jacket = g.tally.open(j) ? j : 0;
        }
        g.deep = true;
        g.muted = read(L"muted", 0) || gRideSeconds;
        opt.keyName = keyName;
        if (!gRideSeconds) // a measurement is of the game as it comes
            opt.load([this](const char* k, int d) { return read(wide(k).c_str(), d); });
        ui.opt = &opt;
        gov.lock = gTier >= 0 ? gTier : opt.maxDetail ? 0 : -1;
        gov.lvl = gov.lock >= 0 ? gov.lock : 0;
        applyOptions();
    }
    static std::string keyName(int scan) { // letters as the player's own layout has them; the rest in English
        const UINT vk = MapVirtualKeyW((UINT)(scan & 0xff) | (scan & 0x100 ? 0xE000 : 0), MAPVK_VSC_TO_VK_EX);
        const std::string us = usKeyName(scan);
        if (us.compare(0, 4, "Key ") && us.size() > 1)
            return us;
        const UINT ch = vk ? MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0xffff : 0;
        if (ch > 32 && ch < 127)
            return std::string(1, (char)ch);
        wchar_t n[40];
        if (GetKeyNameTextW((LONG)(((scan & 0xff) << 16) | (scan & 0x100 ? 1 << 24 : 0)), n, 40)) {
            const std::string s = narrow(n);
            if (std::all_of(s.begin(), s.end(), [](char c) { return c >= 32 && c < 127; }))
                return s;
        }
        return us;
    }

    // ---- the record book in the settings file
    ReadInt readInt() const {
        return [this](const std::string& k, int d) { return read(wide(k).c_str(), d); };
    }
    ReadStr readStr() const {
        return [this](const std::string& k) { return readText(wide(k).c_str()); };
    }
    WriteInt writeInt() const {
        return [this](const std::string& k, int v) { write(wide(k).c_str(), v); };
    }
    void saveMedals() const {
        for (int p = 0; p < NPLAY; p++)
            if (g.book.medal[p])
                write(wide(medalKey(p, CO.id)).c_str(), g.book.medal[p]);
    }
    void saveTotals() {
        if (gRideSeconds)
            return;
        g.totals.save(writeInt(), [this](const std::string& k, const std::string& v) { WritePrivateProfileStringW(L"Downhill", wide(k).c_str(), wide(v).c_str(), ini.c_str()); });
    }
    uint tipsSaved = 0;
    void openBook() {
        saveTotals();
        ui.book = gatherRecords(readInt(), CO.id);
        ui.book.tot = g.totals;
        ui.book.jacket = g.jacket;
        g.tally = ui.book.tally;
        g.showBook = true;
    }
    void wear(int j) { // only what has been earned
        if (j < 0 || j >= NJACKET || !g.tally.open(j))
            return;
        g.jacket = ui.book.jacket = j;
        write(L"jacket", j);
    }
    void nextJacket(int d) {
        for (int i = 1; i <= NJACKET; i++) {
            const int j = (g.jacket + d * i + NJACKET * i) % NJACKET;
            if (g.tally.open(j))
                return wear(j);
        }
    }

    // ---- the options
    void applyOptions() { // everything that can simply be set again
        g.cam.lens = opt.lens();
        audio.volumes(opt.master / 100.f, opt.effects / 100.f, opt.music / 100.f, opt.crowd / 100.f);
        music.on(opt.musicOn != 0);
        voice.volume(opt.announcerVol / 100.f);
        voice.chattiness(opt.announcer);
        g.cam.back = opt.camBack();
        g.cam.lift = opt.camLift();
        g.cam.steady = opt.camShake(), g.cam.rush = opt.calm ? .4f : 1.f;
        r.gain = opt.gain();
        r.vignette = opt.vignette / 50.f;
        r.shutter = opt.blur / 50.f;
        r.contrast = opt.contrast;
        r.calm = opt.calm;
        pad.dead = opt.deadZone / 100.f;
        pad.sens = opt.stickSens / 100.f;
        pad.swapped = opt.swapTriggers;
        pads.strength = opt.vibration / 100.f;
        g.mph = opt.mph;
        g.showHUD = opt.hudParts != 2;
        g.autoReplay = opt.autoReplay && !gRideSeconds;
        if (showMeter != (opt.showFps != 0))
            showMeter = opt.showFps, meter.reset();
    }
    void syncOptions() { // what the window owns, as it now stands
        opt.fullScreen = full;
        opt.dlss = upscaling;
        opt.frameGen = wantGen;
        opt.sound = !g.muted;
        opt.rivals = g.level;
        opt.dlssOk = dlss.canUpscale;
        opt.genOk = dlss.canGenerate;
        opt.dlssWhy = dlss.why;
    }
    void saveOptions() const {
        if (!gRideSeconds)
            opt.save([this](const char* k, int v) { write(wide(k).c_str(), v); });
    }
    void optionsChanged(const Options& was) { // apply at once, so the mountain behind shows it
        if (opt.hudSize != was.hudSize)
            waitForGpu(); // the lettering is set again
        if (opt.fullScreen != (int)full)
            toggleFull();
        if (opt.frameGen != was.frameGen)
            setGeneration(opt.frameGen);
        if (opt.dlss != was.dlss)
            setUpscaling(opt.dlss);
        if (opt.sound == (int)g.muted) {
            g.muted = !opt.sound;
            write(L"muted", g.muted);
        }
        if (opt.rivals != g.level)
            write(L"rivals", g.level = opt.rivals);
        if (opt.maxDetail != was.maxDetail) {
            gov = Governor();
            gov.lock = opt.maxDetail ? 0 : -1;
            gov.lvl = 0;
        }
        if (opt.vsync != was.vsync || opt.frameLimit != was.frameLimit)
            swapDirty = true;
        applyOptions();
        if (g.mode != M_TITLE && (opt.fov != was.fov || opt.camDistance != was.camDistance || opt.camHeight != was.camHeight || opt.shake != was.shake || opt.calm != was.calm))
            g.cam.update(*world, g.sim, g.body, .016f, (float)std::fmod(g.wall, 4096), true); // a paused camera does not move by itself
        syncOptions();
    }
    void openOptions() {
        if (!ready || g.options || g.showBook || (g.mode != M_TITLE && g.mode != M_PAUSE && g.mode != M_RESULTS))
            return;
        syncOptions();
        ui.os.show();
        g.options = true;
        dragging = -1;
        dirs = 0;
        letGo();
    }
    void closeOptions() {
        ui.os.open = g.options = false;
        dragging = -1;
        ui.os.capture = -1;
        saveOptions();
        letGo();
    }
    void chooseOption() {
        const Options was = opt;
        const int what = ui.os.choose(opt);
        optionsChanged(was);
        if (what == DO_TIPS) {
            ui.learned = tipsSaved = 0;
            write(L"tipsSeen", 0);
            ui.os.note = "Every tip will be shown again";
        }
        if (what == DO_NEXT_TRACK)
            opt.nextTrack = true;
        else if (what == DO_MUSIC_FOLDER || what == DO_REPLAYS) {
            const std::wstring f = what == DO_REPLAYS ? replays() : exeFolder() + L"music";
            CreateDirectoryW(f.c_str(), nullptr);
            ShellExecuteW(win, L"open", f.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
    }
    void changeOption(int d) {
        const Options was = opt;
        ui.os.change(opt, d);
        optionsChanged(was);
    }
    void optionKey(WPARAM vk, int scan, bool again) {
        OptScreen& s = ui.os;
        ui.pad = nullptr;
        syncOptions(); // F11 and Alt+Enter work behind the menu's back
        if (s.capture >= 0) {
            if (!again)
                s.press(opt, scan);
            return;
        }
        switch (vk) {
        case VK_ESCAPE: if (!again) closeOptions(); break;
        case VK_UP: s.move(-1); break;
        case VK_DOWN: s.move(1); break;
        case VK_LEFT: changeOption(-1); break;
        case VK_RIGHT: changeOption(1); break;
        case VK_RETURN:
        case VK_SPACE: if (!again) chooseOption(); break;
        case 'Q': if (!again) s.setTab(s.tab - 1); break;
        case 'E': if (!again) s.setTab(s.tab + 1); break;
        case VK_DELETE: s.clear(opt); break;
        case VK_F11: if (!again) perform(A_FULL); break;
        case VK_F2: if (!again) perform(A_DLSS); break;
        case VK_F3: if (!again) perform(A_GENERATE); break;
        }
    }
    void optionPad(double t) {
        OptScreen& s = ui.os;
        const unsigned taps = pad.taps, down = pad.held | taps;
        pad.taps = 0;
        using K = PadReport;
        syncOptions();
        if (s.capture >= 0) { // keys are for the keyboard; the pad can only think better of it
            if (taps & (K::Back | K::Menu))
                s.capture = -1;
            return;
        }
        if (taps & (K::Back | K::Menu | K::View))
            return closeOptions();
        if (taps & K::Backflip)
            s.setTab(s.tab - 1);
        if (taps & K::Frontflip)
            s.setTab(s.tab + 1);
        if (taps & K::Jump)
            chooseOption();
        const bool across = std::fabs(pad.steer) > (dirs & (K::Left | K::Right) ? .3f : .55f);
        unsigned now = down & (K::Left | K::Right);
        if (across)
            now |= pad.steer < 0 ? K::Left : K::Right;
        now |= down & (K::Up | K::NavUp) ? K::Up : down & (K::Down | K::NavDown) ? K::Down : 0u;
        const bool fresh = now & ~dirs;
        dirs = now;
        if (!now || (!fresh && t < repeatAt))
            return;
        repeatAt = t + (fresh ? .4 : .09);
        if (now & (K::Up | K::Down))
            s.move(now & K::Up ? -1 : 1);
        else
            changeOption(now & K::Left ? -1 : 1);
    }
    void dragSlider(float px) {
        if (dragging < 0 || ui.k <= 0)
            return;
        for (auto& h : ui.optHot)
            if (h.what == UI::H_SLIDER && h.i == dragging) {
                const OptItem& it = *ui.os.rows()[(size_t)dragging];
                const float f = sat((px / ui.k - h.r.x) / h.r.z);
                const Options was = opt;
                if (OptScreen::set(opt, it, it.lo + (int)std::lround(f * (it.hi - it.lo) / it.step) * it.step))
                    optionsChanged(was);
                return;
            }
    }
    void optionClick(int x, int y) {
        OptScreen& s = ui.os;
        syncOptions();
        const UI::OptHit* p = ui.optAt((float)x, (float)y);
        const bool waiting = s.capture >= 0;
        s.capture = -1;
        if (!p)
            return;
        const UI::OptHit h = *p;
        if (h.what == UI::H_TAB)
            return s.setTab(h.i);
        if (h.what == UI::H_BACK)
            return closeOptions();
        s.row = h.i;
        s.note.clear();
        const OptItem& it = *s.rows()[(size_t)h.i];
        if (h.what == UI::H_KEY) {
            s.slot = h.d;
            s.capture = it.act;
        } else if (h.what == UI::H_SLIDER) {
            dragging = h.i;
            SetCapture(win);
            dragSlider((float)x);
        } else if (it.kind == K_CHOICE && h.d < 0)
            changeOption(opt.*it.v > it.lo ? -1 : it.hi - it.lo);
        else if (it.kind != K_SLIDER && !(waiting && it.kind == K_BIND))
            chooseOption();
    }

    // ---- messages over the picture. A small window of its own, because the renderer is busy while a replay is saved
    static LRESULT CALLBACK noteProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCHITTEST)
            return HTTRANSPARENT;
        if (m == WM_PAINT) {
            App* a = (App*)GetWindowLongPtrW(h, GWLP_USERDATA);
            PAINTSTRUCT p;
            HDC d = BeginPaint(h, &p);
            RECT r;
            GetClientRect(h, &r);
            HBRUSH b = CreateSolidBrush(RGB(6, 15, 28));
            FillRect(d, &r, b);
            DeleteObject(b);
            if (a) {
                SelectObject(d, a->noteFont);
                SetBkMode(d, TRANSPARENT);
                SetTextColor(d, RGB(255, 255, 255));
                DrawTextW(d, a->noteText.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            EndPaint(h, &p);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void notice(const std::wstring& t, double secs) {
        noteUntil = nowS() + secs;
        if (t != noteText || !IsWindowVisible(note)) {
            noteText = t;
            HDC d = GetDC(note);
            SelectObject(d, noteFont);
            SIZE z{};
            GetTextExtentPoint32W(d, t.c_str(), (int)t.size(), &z);
            ReleaseDC(note, d);
            RECT r;
            GetClientRect(win, &r);
            POINT o{0, 0};
            ClientToScreen(win, &o);
            const int w = z.cx + z.cy * 2, h = z.cy * 2;
            SetWindowPos(note, HWND_TOP, o.x + (r.right - w) / 2, o.y + h * 2 / 3, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            InvalidateRect(note, nullptr, TRUE);
            UpdateWindow(note);
        }
    }

    // ---- starting up
    float refresh() const {
        MONITORINFOEXW m;
        m.cbSize = sizeof m;
        DEVMODEW d{};
        d.dmSize = sizeof d;
        if (GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m) && EnumDisplaySettingsW(m.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmDisplayFrequency > 1)
            return (float)d.dmDisplayFrequency;
        return 60;
    }
    void fatal(const std::string& m) {
        fprintf(stderr, "error: %s\n", m.c_str());
        ready = false;
        ShowWindow(note, SW_HIDE);
        if (!gRideSeconds)
            MessageBoxW(win, wide(m).c_str(), L"Downhill cannot run", MB_OK | MB_ICONERROR);
        closing = true;
    }
    void start() {
        loadSettings();
        worker = std::thread([this] {
            okay = pickCourse(course) || pickCourse(course = wantCourse = 0);
            okay = openGpu(true) && r.init(world.get());
            if (okay)
                g.par.measure(*world);
            PostMessageW(win, WM_READY, 0, 0);
        });
    }
    void begin() {
        worker.join();
        if (!okay || !swap.attach(GetModuleHandleW(nullptr), win)) {
            fatal(r.err.empty() ? gpu.err : r.err);
            return;
        }
        upscaling = !dlss.canUpscale ? 0 : gDlss >= 0 ? std::min(gDlss, NDLSS - 1) : gRideSeconds ? DLSS_QUALITY : std::clamp(read(L"dlss", DLSS_QUALITY), 0, NDLSS - 1);
        wantGen = !dlss.canGenerate ? 0 : gGenerate >= 0 ? gGenerate : gRideSeconds ? refresh() >= 100 : read(L"frameGeneration", refresh() >= 100);
        syncOptions();
        music.setFolder(exeFolder() + L"music"); // silent in a measurement, but still at work
        audio.soundtrack(&music);
        voice.load(exeFolder() + L"voice");
        audio.announcer(&voice);
        voice.log = gRideSeconds > 0;
        hour = std::clamp(read(L"hour", -1), -1, 3);
        if (!gRideSeconds)
            setWeather(std::clamp(read(L"weather", 0), 0, 5));
        audio.start();
        audioOn = true;
        pads.open(win);
        g.boot(world.get());
        if (!g.touring() && !canPlay(g.play, *world))
            g.play = PLAY_SCORE;
        applyOptions();
        label();
        describe();
        last = nowS();
        ready = true;
        InvalidateRect(win, nullptr, FALSE);
        if (gFullScreen || (!gRideSeconds && read(L"fullScreen", 0)))
            toggleFull();
    }
    void label() {
        ui.upscaling = dlss.canUpscale ? std::string("DLSS: ") + DLSS_NAMES[upscaling] : "DLSS: " + dlss.why;
        if (ui.upscaling.size() > 26)
            ui.upscaling = "DLSS: not available";
        ui.generation = !dlss.canGenerate ? "Frame gen: not available" : wantGen ? "Frame gen: on" : "Frame gen: off";
    }
    void setUpscaling(int m) {
        if (!dlss.canUpscale) {
            notice(L"DLSS " + wide(dlss.why), 3);
            return;
        }
        upscaling = m % NDLSS;
        if (!upscaling && wantGen) // generation needs the motion vectors that come with it
            setGeneration(false);
        write(L"dlss", upscaling);
        label();
    }
    void setGeneration(bool on) {
        if (!dlss.canGenerate) {
            notice(L"Frame generation needs a GeForce RTX 40 card or later, and hardware GPU scheduling switched on", 4);
            return;
        }
        wantGen = on;
        if (on && !upscaling)
            upscaling = DLSS_DLAA;
        write(L"frameGeneration", on);
        write(L"dlss", upscaling);
        swapDirty = true;
        label();
    }
    // ---- mountains
    std::wstring key(const wchar_t* k) const {
        static const wchar_t* const DAY[NSNOW] = {L"", L"_powder", L"_icy", L"_slush"};
        return (CO.book() == "halden" ? k : k + std::wstring(L"_") + wide(CO.book())) + DAY[SNOWDAY];
    }
    std::vector<std::pair<std::string, std::string>> names; // of every mountain, by id
    std::wstring ghostFile() const {
        return known(FOLDERID_RoamingAppData) + L"\\Downhill\\" + key(L"ghost") + (g.event == PLAY_SLALOM ? L"_slalom.dhg" : L"_trial.dhg");
    }
    void loadGhost() {
        g.ghost.best.clear();
        g.ghost.bestTime = 0;
        if (g.event != PLAY_TRIAL && g.event != PLAY_SLALOM)
            return;
        if (FILE* f = _wfopen(ghostFile().c_str(), L"rb")) {
            g.ghost.read(f);
            fclose(f);
        }
    }
    void saveGhost() const {
        const std::wstring p = ghostFile(), t = p + L".new"; // written beside the old one, then put in its place
        if (FILE* f = _wfopen(t.c_str(), L"wb")) {
            g.ghost.write(f);
            const bool good = !ferror(f);
            fclose(f);
            if (good)
                MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
    }
    void saveTour() const {
        if (!gRideSeconds)
            g.tour.save(writeInt());
    }
    void light() { // the hour asked for, or the one the map was made with. On tour every map keeps its own
        if (CO.asMade < 0)
            CO.asMade = CO.light;
        CO.light = hour < 0 || g.touring() ? CO.asMade : hour;
    }
    // ---- photo mode
    void startPhoto() {
        if (g.photo.on || (gRideSeconds && !gSnap))
            return;
        if (g.mode == M_RIDE)
            pauseRide();
        if (g.mode != M_PAUSE)
            return;
        g.photo.begin(g.cam.out);
        lookDrag = false;
        lookX = lookY = wheelZoom = 0;
    }
    void runPhoto(float dt) {
        const bool f = front();
        auto held = [&](int vk) { return f && (GetAsyncKeyState(vk) & 0x8000) ? 1.f : 0.f; };
        const float fast = held(VK_SHIFT) > 0 ? 3.f : 1.f, k = 3.2f * fast;
        V3 go = v3(held('D') - held('A'), held('E') - held('Q'), held('W') - held('S'));
        float turn = (held(VK_RIGHT) - held(VK_LEFT)) * dt * .9f + lookX, tilt = (held(VK_UP) - held(VK_DOWN)) * dt * .9f + lookY, close = wheelZoom / mx(dt, .004f);
        lookX = lookY = wheelZoom = 0;
        if (pads.connected() && f) {
            const PadReport& q = pads.last;
            auto dead = [](float v) { return std::fabs(v) < .18f ? 0.f : v; };
            go = go + v3(dead(q.x), dead(q.tuck) - dead(q.brake), dead(q.y));
            auto key = [&](unsigned b) { return q.keys & b ? 1.f : 0.f; };
            turn += (key(PadReport::Right) - key(PadReport::Left)) * dt;
            tilt += (key(PadReport::Up) - key(PadReport::Down)) * dt;
            close += key(PadReport::Frontflip) - key(PadReport::Backflip);
            turn += dead(q.rx) * dt * 1.6f;
            tilt += dead(q.ry) * dt * 1.2f;
        }
        g.photo.move(*world, g.body.p, go * k, turn, tilt, held('X') - held('Z'), close, dt);
    }
    // a tick for every change in a menu, whichever of keys, mouse or pad made it
    int menuWas[5] = {-1, 0, 0, 0, 0};
    void menuSounds() {
        int value = 0;
        for (auto& it : optItems())
            if (it.v)
                value = value * 31 + opt.*it.v;
        for (auto& b : opt.bind)
            value = value * 31 + b[0] * 7 + b[1];
        const int up = g.options ? 1 : g.showBook ? 2 : g.photo.on ? 3 : 0, mode = (int)g.mode;
        const int spot = g.options ? ui.os.tab * 100 + ui.os.row : mode == M_TITLE ? g.play * 64 + wantCourse : ui.pad && (mode == M_PAUSE || mode == M_RESULTS) ? (int)ui.focus : 0;
        const int pick = g.options ? value : mode == M_TITLE ? SNOWDAY + 8 * CO.light + 64 * g.level + 512 * g.jacket : 0;
        const int now[5] = {mode, up, spot, pick, 0};
        if (menuWas[0] >= 0) {
            if (now[1] != menuWas[1])
                audio.ui(now[1] ? SnowAudio::UI_CHOOSE : SnowAudio::UI_BACK);
            else if (now[0] != menuWas[0]) {
                if (now[0] == M_PAUSE)
                    audio.ui(SnowAudio::UI_BACK);
                else if (menuWas[0] == M_PAUSE || menuWas[0] == M_TITLE || (menuWas[0] == M_RESULTS && now[0] == M_TITLE))
                    audio.ui(SnowAudio::UI_CHOOSE);
            } else if (now[2] != menuWas[2] || now[3] != menuWas[3])
                audio.ui(SnowAudio::UI_MOVE);
        }
        std::copy(now, now + 5, menuWas);
    }
    // ---- the announcer: what has changed since the last frame, said aloud
    struct {
        int mode = -1, play = -1, course = -1, jacket = 0, up = 0, named = -1, placed = -1, sound = -1;
        int place = 0, settled = 0, crashes = 0, missed = 0, falls[NPEOPLE] = {};
        long score = 0;
        float modeT = 0, still = 0, idle = 0, placeT = 0;
        bool grind = false, longGrind = false, sw = false, boosting = false, last = false, home = false;
    } told;
    std::deque<std::string> after; // lines waiting their turn on the results
    void announce(float dt) {
        voice.step(dt);
        if (!voice.ready())
            return;
        const int mode = (int)g.mode, up = g.options ? 1 : g.showBook ? 2 : 0;
        if (told.mode < 0) { // the first that is heard of him
            voice.say("title", Voice::MENU);
            told.play = told.named = g.play, told.course = told.placed = wantCourse, told.jacket = g.jacket;
            told.sound = opt.announcer * 1000 + opt.announcerVol;
            told.mode = mode;
        }
        if (up != told.up && up)
            voice.say(up == 1 ? "options" : "records", Voice::MENU);
        if (g.jacket != told.jacket)
            voice.say("jacket", Voice::MENU);
        const int sound = opt.announcer * 1000 + opt.announcerVol;
        if (up == 1 && sound != told.sound && !voice.speaking())
            voice.say("title", Voice::MENU); // so that the volume can be set by ear
        told.sound = sound;
        if (mode == M_TITLE)
            announceTitle(dt, up);
        else if (told.mode == M_TITLE)
            voice.hush();
        const bool began = mode == M_RIDE && ((told.mode != M_RIDE && told.mode != M_PAUSE) || g.modeT < told.modeT);
        if (mode == M_TITLE || began)
            after.clear();
        if (g.cameHome && !told.home) // it stays set all through a replay that follows at once
            announceResults();
        told.home = g.cameHome;
        if (!after.empty() && !voice.speaking()) {
            voice.say(after.front(), Voice::BIG);
            after.pop_front();
        }
        if (mode == M_RIDE)
            announceRide(dt, began);
        told.mode = mode, told.up = up, told.jacket = g.jacket, told.modeT = g.modeT;
    }
    // the mode, then the mountain if that changed, once the list has stopped moving
    void announceTitle(float dt, int up) {
        static const char* const MODES[NPLAY + 1] = {"mode_score", "mode_race", "mode_trial", "mode_slalom", "mode_practice", "mode_free", "mode_checkpoint", "mode_knockout", "mode_tour"};
        if (told.mode != M_TITLE && !g.touring()) {
            voice.say("choose", Voice::MENU);
            told.named = g.play, told.placed = wantCourse, told.still = told.idle = 0;
        }
        if (g.play != told.play || wantCourse != told.course)
            told.still = told.idle = 0;
        told.play = g.play, told.course = wantCourse;
        told.still += dt, told.idle += dt;
        if (!up && told.still >= .25f) {
            if (g.play != told.named) {
                voice.say(MODES[std::clamp(g.play, 0, (int)NPLAY)], Voice::MENU);
                told.named = g.play;
            } else if (wantCourse != told.placed && !voice.speaking()) {
                voice.say("mountain_" + gCourses[(size_t)wantCourse].id, Voice::MENU);
                told.placed = wantCourse;
            }
        }
        if (up)
            told.idle = 0;
        else if (told.idle > 30) {
            voice.say("idle", Voice::IDLE);
            told.idle = -15;
        }
    }
    void announceResults() {
        const int place = g.event == PLAY_RACE || g.touring() ? g.placed() : 0;
        static const char* const MEDALS[4] = {"", "gold", "silver", "bronze"};
        after.clear();
        if (g.event == PLAY_PRACTICE || g.event == PLAY_FREE)
            return;
        if (g.event == PLAY_CHECKPOINT || g.event == PLAY_KNOCKOUT) { // only the lines that are true of them
            const int m = g.event == PLAY_KNOCKOUT ? knockoutMedal(g.placed()) : g.sim.out ? 0 : g.par.medal(g.event, g.sim.left, 0);
            if (g.event == PLAY_KNOCKOUT && g.placed() == 1)
                after.push_back("winner");
            else if (m)
                after.push_back(MEDALS[m]);
            else
                after.push_back("unlucky");
            if (g.rec.fresh && !g.sim.out)
                after.push_front("record");
            return;
        }
        if (g.rec.fresh && g.event == PLAY_SCORE)
            after.push_back("amazing");
        if (g.rec.fresh && g.event != PLAY_RACE)
            after.push_back("record");
        if (place == 1)
            after.push_back("winner");
        else if (place == 2 || place == 3)
            after.push_back(MEDALS[place]);
        else if (g.rec.medal)
            after.push_back(MEDALS[std::clamp(g.rec.medal, 0, 3)]);
        if (after.empty())
            after.push_back(place || !g.par.medal(g.event, g.ridden(), g.sim.score) ? "unlucky" : "amazing");
        while (after.size() > 2) // the record and the place are enough
            after.pop_front();
    }
    void announceRide(float dt, bool began) {
        const Sim& s = g.sim;
        const Pulse& p = g.heard;
        const bool race = g.field.pack() && (g.event == PLAY_RACE || g.event == PLAY_KNOCKOUT), holding = g.field.holding();
        if (began) {
            told.crashes = s.crashes, told.missed = s.missed, told.score = s.score;
            told.place = told.settled = 0, told.placeT = 0;
            told.grind = told.longGrind = told.sw = told.boosting = told.last = false;
            for (size_t i = 0; i < NPEOPLE; i++)
                told.falls[i] = i < g.field.r.size() ? g.field.r[i].s.crashes : 0;
            if (!holding)
                voice.say("dropin", Voice::START);
        }
        if (g.beep >= 0 && g.beep <= 3) {
            static const char* const COUNT[4] = {"go", "three", "two", "one"};
            voice.say(COUNT[g.beep ? 4 - g.beep : 0], Voice::START);
        }
        const bool fell = s.crashes > told.crashes;
        const bool tree = p.hit && p.knock == KNOCK_TREE, net = p.hit && p.knock == KNOCK_NET;
        if (fell)
            voice.say(net ? "net" : tree && (g.wall - std::floor(g.wall)) < .5 ? "tree" : "fall", Voice::BIG);
        else if (tree || net)
            voice.say(net ? "net" : "tree", Voice::PLAY);
        if (p.miss || s.missed > told.missed)
            voice.say("gate", Voice::PLAY);
        if (p.trick && !fell)
            announceTrick(s, p.trick, s.score - told.score);
        else if (s.sw && !told.sw)
            voice.say("switch", Voice::CHAT);
        const bool grind = s.grind >= 0;
        if (grind && !told.grind)
            voice.say("grind", Voice::CHAT), told.longGrind = false;
        if (grind && s.grindT > 2.5f && !told.longGrind)
            voice.say("grind_long", Voice::PLAY), told.longGrind = true;
        if (s.boosting && !told.boosting)
            voice.say("boost", Voice::CHAT);
        if (g.goalWon >= 0 || g.manWon >= 0)
            voice.say(g.goalWon >= 0 ? "goal" : "snowman", Voice::BIG);
        for (size_t i = 0; i < g.field.r.size() && i < NPEOPLE; i++) {
            const auto& q = g.field.r[i];
            if (q.s.crashes > told.falls[i] && !holding && len(q.s.p - s.p) < 25)
                voice.say("rider_down", Voice::PLAY);
            told.falls[i] = q.s.crashes;
        }
        if (race && !holding && s.phase == RIDE) { // a place has to be held a moment before it is one
            const int place = g.field.place;
            told.placeT = place == told.place ? told.placeT + dt : 0;
            told.place = place;
            if (told.placeT > .6f && place != told.settled) {
                if (told.settled && place < told.settled)
                    voice.say(place == 1 ? "first" : "pass", Voice::PLAY);
                told.settled = place;
            }
            if (told.settled == g.field.alive(s) && s.clock > 12)
                voice.say("last", Voice::CHAT);
        }
        if ((race || g.event == PLAY_TRIAL) && s.phase == RIDE && !told.last && s.p.z > Z_FINISH - 220)
            told.last = voice.say("final", Voice::PLAY);
        if (p.finish) {
            bool close = false;
            for (const auto& q : g.field.r)
                close |= race && (q.finish >= 0 ? s.clock - q.finish < .4f : std::fabs(q.s.p.z - s.p.z) < 5);
            voice.say(close && !s.out ? "photo" : race && g.field.place == 1 ? "first" : "finish", Voice::BIG);
        }
        told.crashes = s.crashes, told.missed = s.missed, told.score = s.score;
        told.grind = grind, told.sw = s.sw, told.boosting = s.boosting;
    }
    // what was just paid for, from its name on the screen
    void announceTrick(const Sim& s, int link, long points) {
        if (link < 0) {
            voice.say("sketchy", Voice::PLAY);
            return;
        }
        const std::string name = music_detail::lower(s.call.a);
        auto has = [&](const char* w) { return name.find(w) != std::string::npos; };
        const size_t digit = name.find_first_of("0123456789");
        const int turn = digit == std::string::npos ? 0 : atoi(name.c_str() + digit);
        const std::string spin = "spin_" + std::to_string(turn);
        const bool odd = ((int)(g.wall * 10) & 1) != 0;
        const char* grab = nullptr;
        for (int h = 0; h < Sim::NHOLD; h++) {
            static const char* const LINE[Sim::NHOLD] = {"grab_melon", "grab_indy", "grab_method", "grab_stalefish", "grab_nose", "grab_tail", "grab_mute"};
            if (has(Sim::holdName(h)) && !has("press"))
                grab = LINE[h];
        }
        if (has("double") || has("triple"))
            voice.say(has("triple") ? "triple" : has("front") ? "double_frontflip" : "double_backflip", Voice::BIG);
        else if (turn >= 900)
            voice.say(spin, Voice::BIG);
        else if (points > 6000)
            voice.say("unbelievable", Voice::BIG);
        else if (link >= 6)
            voice.say("combo_max", Voice::BIG);
        else if (link >= 3 && odd)
            voice.say(link >= 4 ? (((int)(g.wall * 3) & 1) ? "combo_mega" : "combo_long") : "combo", Voice::PLAY);
        else if (has("switch") && odd)
            voice.say("switch", Voice::PLAY);
        else if (has("flip"))
            voice.say(has("front") ? "frontflip" : "backflip", Voice::PLAY);
        else if (turn >= 720)
            voice.say(spin, Voice::PLAY);
        else if (grab)
            voice.say(odd ? grab : points > 2000 ? "stomp" : "grab", Voice::PLAY);
        else if (turn >= 180 && !has("press"))
            voice.say(spin, Voice::CHAT);
        else if (has("huge"))
            voice.say("huge", Voice::PLAY);
        else if (!has("grind") && !has("slide") && !has("press"))
            voice.say(points > 2500 ? "stomp" : "landed", Voice::CHAT);
    }
    void savePhoto() { // drawn again off screen, without letters, until it has settled
        audio.ui(SnowAudio::UI_SHUTTER);
        waitForGpu();
        dlss.run(false);
        r.gen = false;
        MTLTexture t = r.tex2(F_OUT, dw, dh, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        UIBatch clean;
        clean.atlas = ui.out.atlas;
        bool ok = bool(t);
        for (int i = 0; ok && i < 20; i++) {
            MTLCommandBuffer cb = r.queue.commandBuffer();
            g.render(r, cb, t, clean);
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            ok = !cb.failed();
        }
        std::wstring d = known(FOLDERID_Pictures) + L"\\Downhill";
        CreateDirectoryW(d.c_str(), nullptr);
        SYSTEMTIME s;
        GetLocalTime(&s);
        wchar_t n[128];
        swprintf(n, 128, L"\\%ls %04d-%02d-%02d %02d.%02d.%02d.%03d.png", wide(CO.name).substr(0, 40).c_str(), s.wYear, s.wMonth, s.wDay, s.wHour, s.wMinute, s.wSecond, s.wMilliseconds);
        ok = ok && savePNG(t, narrow(d + n));
        notice(ok ? L"Saved in Pictures \\ Downhill" : L"The picture could not be saved", 2.5);
        last = nowS();
    }
    int weather = 0; // 0 to 3 steady, 4 clearing, 5 closing in
    void setWeather(int n) {
        weather = ((n % 6) + 6) % 6;
        WEATHER = weather < 4 ? weather : SKY_STORM;
        WEATHER_TURN = weather == 4 ? 1 : weather == 5 ? -1 : 0;
        r.weatherChanged();
    }
    void setSnow(int n) { // on the title, or between events
        if (n == SNOWDAY)
            return;
        waitForGpu();
        SNOWDAY = n;
        r.snowfall();
        g.par.measure(*world);
        if (g.mode == M_TITLE) {
            g.sim.reset(world.get());
            g.body = g.sim.cur;
        }
        describe();
        last = nowS();
    }
    bool startWhenRaised = false, counted = false;
    // the next event of the tour: its mountain, its snow, and away
    void tourEvent() {
        if (g.tour.over())
            g.tour.restart();
        while (!g.tour.over() && findCourse(TOUR[g.tour.at].course) < 0)
            g.tour.at++; // that mountain was taken out of the folder
        if (g.tour.over())
            return;
        static const int SKY[NTOUR] = {0, 1, 2, 0, 0, 1, 2, 4}; // the last race starts in a storm that blows itself out
        setWeather(SKY[g.tour.at]);
        const TourStop& t = TOUR[g.tour.at];
        const int c = findCourse(t.course);
        if (g.mode != M_TITLE)
            g.menuHome();
        g.event = t.play;
        if (c != course) {
            wantCourse = c;
            SNOWDAY = t.snow;
            startWhenRaised = true;
            return raise();
        }
        setSnow(t.snow);
        g.act(A_START);
    }
    std::string readText(const wchar_t* k) const {
        wchar_t b[128];
        GetPrivateProfileStringW(L"Downhill", k, L"", b, 128, ini.c_str());
        return narrow(b);
    }
    void describe() {
        g.best = {(long)read(key(L"bestScore").c_str(), 0), read(key(L"bestTimeMs").c_str(), 0) / 1000.f, false};
        char b[160];
        snprintf(b, sizeof b, "%s   ·   %s   ·   %.2f km   ·   %.0f m drop", CO.level.c_str(), CO.place.c_str(), Z_FINISH / 1000, world->H(world->xc(0), 0) - world->H(world->xc(Z_FINISH), Z_FINISH));
        ui.where = b;
        ui.credit = CO.credits.empty() ? "" : CO.credits[0];
        ui.courseAt = course;
        ui.courses = (int)gCourses.size();
        g.rec.trial = read(key(L"trialMs").c_str(), 0) / 1000.f;
        g.rec.slalom = read(key(L"slalomMs").c_str(), 0) / 1000.f;
        g.rec.race = read(key(L"racePlace").c_str(), 0);
        g.rec.raceTime = read(key(L"raceTimeMs").c_str(), 0) / 1000.f;
        g.rec.raceLevel = read(key(L"raceLevel").c_str(), 0);
        g.rec.left = read(key(L"cpLeftMs").c_str(), 0) / 1000.f;
        g.rec.dist = (float)read(key(L"cpDist").c_str(), 0);
        g.rec.knock = read(key(L"koPlace").c_str(), 0);
        g.rec.knockLevel = read(key(L"koLevel").c_str(), 0);
        g.book.load(readInt(), CO.id, CO.book());
        // bests from before medals were kept: this mountain's marks are measured now, so what they won is known
        for (int p : {PLAY_SCORE, PLAY_TRIAL, PLAY_SLALOM}) {
            const int m = betterMedal(g.book.medal[p], g.par.medal(p, p == PLAY_TRIAL ? g.rec.trial : g.rec.slalom, g.best.score));
            if (m != g.book.medal[p] && !gRideSeconds) {
                g.book.medal[p] = m;
                saveMedals();
                g.tally = gatherRecords(readInt(), "").tally;
            }
        }
        g.goals.done = (uint)read((L"goals_" + wide(CO.book())).c_str(), 0) & 31u;
        g.goals.found = (uint)read((L"snowmen_" + wide(CO.book())).c_str(), 0) & 31u;
        light();
    }
    void shift(int d) { // on the title screen
        const int n = (int)gCourses.size();
        if (n < 2 || job || !ready || g.mode != M_TITLE || g.touring())
            return;
        wantCourse = (wantCourse + d + n) % n;
        switchAt = nowS() + .45; // a few quick taps load one mountain, not each on the way
        notice(wide(gCourses[(size_t)wantCourse].name), 1.5);
    }
    void choose(int d) { // up and down the list of modes, past the ones this mountain has no room for
        int p = g.play;
        do
            p = (p + d + NPLAY + 1) % (NPLAY + 1);
        while (p < NPLAY && !canPlay(p, *world));
        perform(Act(A_PLAY0 + p));
        if (!g.touring()) // the tour may have left other snow lying
            setSnow(std::clamp(read(L"snow", 0), 0, NSNOW - 1)), setWeather(std::clamp(read(L"weather", 0), 0, 5));
    }
    void raise() {
        switchAt = 0;
        if (wantCourse == course)
            return;
        waitForGpu();
        dlss.run(false);
        ready = false;
        raising = true;
        notice(L"Raising " + wide(gCourses[(size_t)wantCourse].name) + L"…", 60);
        if (worker.joinable())
            worker.join();
        worker = std::thread([this] {
            const int was = course;
            course = wantCourse;
            okay = pickCourse(course);
            if (!okay) {
                course = wantCourse = was;
                pickCourse(was);
            }
            auto w = std::make_unique<World>();
            const bool good = r.init(w.get());
            if (good)
                g.par.measure(*w);
            world.swap(w);
            PostMessageW(win, WM_RAISED, good, 0);
        });
    }
    void raised(bool good) {
        worker.join();
        raising = false;
        if (!good)
            return fatal(r.err);
        g.reel.reset();
        g.playback = replay::Player{};
        g.scored = false;
        g.open = 0;
        const int event = g.event;
        g.W = world.get(); // the old mountain is gone already
        g.menuHome();
        g.boot(world.get());
        g.event = event;
        if (!g.touring() && !canPlay(g.play, *world))
            g.play = PLAY_SCORE;
        describe();
        if (!gRideSeconds && !g.touring())
            WritePrivateProfileStringW(L"Downhill", L"course", wide(CO.id).c_str(), ini.c_str());
        notice(okay ? wide(CO.name) : L"That mountain's survey could not be read", okay ? 1.2 : 4);
        letGo();
        last = nowS();
        ready = true;
        const bool go = startWhenRaised && okay;
        startWhenRaised = false;
        if (go && g.touring())
            g.act(A_START);
        else if (go)
            perform(A_START);
    }
    bool raising = false;
    int toured = 0; // --tour
    void waitForGpu() {
        while (r.busy.load() > 0 && !gpu.lost)
            std::this_thread::sleep_for(std::chrono::microseconds(200));
    }

    // ---- window and controls
    void toggleFull() {
        const DWORD s = (DWORD)GetWindowLongW(win, GWL_STYLE);
        if (!full) {
            MONITORINFO m{sizeof m};
            GetWindowPlacement(win, &before);
            GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m);
            SetWindowLongW(win, GWL_STYLE, (LONG)(s & ~WS_OVERLAPPEDWINDOW));
            SetWindowPos(win, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        } else {
            SetWindowLongW(win, GWL_STYLE, (LONG)(s | WS_OVERLAPPEDWINDOW));
            SetWindowPlacement(win, &before);
            SetWindowPos(win, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        full = !full;
        if (!gRideSeconds)
            write(L"fullScreen", full);
    }
    bool front() const { return GetForegroundWindow() == win && !IsIconic(win); }
    void letGo() {
        pad.reset(pads.last);
        memset(keys, 0, sizeof keys);
        memset(tap, 0, sizeof tap);
        memset(downAt, 0, sizeof downAt);
        latched = tuckWas = false;
    }
    void pauseRide() {
        if (gRideSeconds && displayTimes.start > 0)
            displayTimes.interrupted = true;
        pads.rumble(0, 0, 0);
        if (g.mode != M_REPLAY || front())
            g.pause();
    }
    void perform(Act a) {
        if (job)
            return;
        if (a == A_SAVE || a == A_PORTRAIT) {
            save(a == A_PORTRAIT);
            return;
        }
        if (a == A_WATCH && g.mode != M_TITLE && !g.reel.best) {
            notice(L"Ride a clean turn or land a jump to unlock replay", 2.6);
            return;
        }
        if (a == A_QUIT)
            return (void)PostMessageW(win, WM_CLOSE, 0, 0);
        if (a == A_OPTIONS)
            return openOptions();
        if (a == A_BOOK) {
            if (g.showBook)
                g.showBook = false;
            else if (g.mode == M_TITLE && !g.options)
                openBook();
            return;
        }
        if (a == A_JACKET || a >= A_SWATCH) {
            if (g.mode != M_TITLE)
                return;
            return a == A_JACKET ? nextJacket(1) : wear(a - A_SWATCH);
        }
        if (wantCourse == course)
            switchAt = 0;
        if (a == A_START && switchAt > 0) // the mountain just chosen, not the one still on screen
            return startWhenRaised = true, raise();
        if (a == A_PREV || a == A_NEXT)
            return shift(a == A_NEXT ? 1 : -1);
        if (a == A_SNOW) {
            if (g.mode == M_TITLE && !g.touring()) {
                setSnow((SNOWDAY + 1) % NSNOW);
                write(L"snow", SNOWDAY);
            }
            return;
        }
        if (a == A_HOUR) { // each in turn, and back to the mountain's own
            if (g.mode == M_TITLE && !g.touring()) {
                do
                    hour = hour >= 3 ? -1 : hour + 1;
                while (hour == CO.asMade); // that one is "as made" already
                write(L"hour", hour);
                light();
            }
            return;
        }
        if (a == A_WEATHER) {
            if (g.mode == M_TITLE && !g.touring()) {
                setWeather(weather + 1);
                write(L"weather", weather);
            }
            return;
        }
        if (a == A_PHOTO)
            return startPhoto();
        if (a == A_RIVALS) {
            if (g.mode == M_TITLE)
                write(L"rivals", g.level = (g.level + 1) % NLEVELS);
            return;
        }
        if (a == A_START && g.touring() && (g.mode == M_TITLE || g.mode == M_RESULTS)) {
            if (g.mode == M_RESULTS && g.tour.over()) { // the last table stays on the title until a new tour is begun
                g.menuHome();
                describe();
                return;
            }
            tourEvent();
            if (pads.connected())
                pad.reset(pads.last);
            return;
        }
        if (a == A_START && g.mode == M_TITLE) {
            g.event = canPlay(g.play, *world) ? g.play : PLAY_SCORE;
            loadGhost();
        }
        if (a == A_FULL)
            return toggleFull();
        if (a == A_DLSS)
            return setUpscaling(upscaling + 1);
        if (a == A_GENERATE)
            return setGeneration(!wantGen);
        const Mode old = g.mode;
        const bool m = g.muted;
        if (a == A_PAUSE)
            pauseRide();
        else
            g.act(a);
        if (a >= A_PLAY0 && a <= A_PLAY0 + NPLAY && !gRideSeconds)
            write(L"mode", savedPlay(g.play));
        if (a >= A_PLAY0 && a <= A_PLAY0 + NPLAY)
            light();
        if (a == A_MENU) {
            if (!g.touring())
                setSnow(std::clamp(read(L"snow", 0), 0, NSNOW - 1)), setWeather(std::clamp(read(L"weather", 0), 0, 5));
            describe();
        }
        if (pads.connected() && (old != g.mode || a == A_RESTART))
            pad.reset(pads.last);
        if (m != g.muted)
            write(L"muted", g.muted);
    }
    void cycleHud() { // full, minimal, off
        opt.hudParts = (opt.hudParts + 1) % 3;
        applyOptions();
        saveOptions();
    }
    void press(WPARAM vk, UINT scan, bool down, bool again) {
        if (job) {
            if (vk == VK_ESCAPE && down)
                job->cancel.store(true);
            return;
        }
        const bool ctrl = GetKeyState(VK_CONTROL) < 0;
        const int code = arrowCode((int)(scan & 0x1ff)), b = opt.boundTo(code);
        if (b >= 0 && b <= B_FRONTFLIP && !(ctrl && down)) {
            keys[b][opt.bind[b][1] == code] = down;
            if (down && !again) {
                tap[b] = true;
                downAt[b] = nowS();
            }
        }
        if (g.options) {
            if (down && ready)
                optionKey(vk, code, again);
            return;
        }
        if (g.photo.on) {
            if (down && !again && vk == VK_RETURN)
                shoot = true;
            else if (down && !again && vk == 'H')
                g.photo.letters = !g.photo.letters;
            else if (down && !again && (vk == VK_ESCAPE || b == B_PHOTO))
                g.photo.on = false;
            return;
        }
        if (!down || again || !ready || gRideSeconds)
            return;
        if (ctrl) {
            if (vk == '1' || vk == '2') {
                gov = Governor();
                gov.lock = vk == '2' ? 0 : -1;
                gov.lvl = 0;
                power = 0;
                write(L"maximumDetail", opt.maxDetail = vk == '2');
                notice(vk == '2' ? L"Maximum Detail" : L"Adaptive detail", 1.6);
            } else if (vk == 'I') {
                opt.showFps = !opt.showFps;
                applyOptions();
                saveOptions();
            } else if (vk == 'J')
                cycleHud();
            return;
        }
        if (vk == VK_F11)
            return perform(A_FULL);
        if (vk == VK_F2)
            return perform(A_DLSS), notice(wide(ui.upscaling), 1.6);
        if (vk == VK_F3)
            return perform(A_GENERATE), dlss.canGenerate ? notice(wide(ui.generation), 1.6) : void();
        if (g.showBook) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_TAB || vk == VK_RETURN || vk == VK_BACK)
                perform(A_BOOK);
            else if (vk == VK_LEFT || vk == VK_RIGHT)
                nextJacket(vk == VK_RIGHT ? 1 : -1);
            return;
        }
        if (g.mode == M_TITLE && (vk == VK_TAB || vk == 'J'))
            return perform(vk == VK_TAB ? A_BOOK : A_JACKET);
        if (g.mode == M_TITLE && (vk == VK_LEFT || vk == VK_RIGHT))
            return shift(vk == VK_RIGHT ? 1 : -1);
        if (g.mode == M_TITLE && (vk == VK_UP || vk == VK_DOWN))
            return choose(vk == VK_DOWN ? 1 : -1);
        if (g.mode == M_TITLE && (vk == 'C' || vk == 'V' || vk == 'B' || vk == 'G'))
            return perform(vk == 'G' ? A_WEATHER : vk == 'C' ? A_SNOW : vk == 'B' ? A_HOUR : A_RIVALS);
        if ((g.mode == M_TITLE || g.mode == M_PAUSE) && vk == 'O')
            return openOptions();
        if (vk == VK_HOME && (g.mode == M_PAUSE || g.mode == M_RESULTS))
            return perform(A_MENU);
        ui.pad = nullptr;
        pad.row = 0;
        if (g.mode == M_REPLAY && (vk == VK_RETURN || vk == VK_SPACE || vk == VK_ESCAPE || vk == 'V'))
            return perform(A_SKIP);
        switch (b) {
        case B_MARK: return perform(A_MARK);
        case B_RETURN: return perform(A_RETURN);
        case B_RESTART: return perform(A_RESTART);
        case B_HUD: return cycleHud();
        case B_PHOTO: return startPhoto();
        case B_TRACK: opt.nextTrack = true; return;
        }
        if (g.mode == M_RIDE && b >= 0) // a riding key is not also a shortcut
            return;
        switch (vk) {
        case 'V': return perform(A_WATCH);
        case 'E': return perform(A_SAVE);
        case 'P': return perform(A_PORTRAIT);
        case VK_RETURN:
            if (g.mode == M_PAUSE)
                perform(A_RESUME);
            else if (g.mode != M_RESULTS || g.modeT > .5f)
                perform(A_START);
            break;
        case VK_SPACE:
            if (g.mode == M_TITLE || (g.mode == M_RESULTS && g.modeT > .9f))
                perform(A_START);
            break;
        case VK_ESCAPE:
            if (g.mode == M_RIDE)
                perform(A_PAUSE);
            else if (g.mode == M_PAUSE)
                perform(A_RESUME);
            else if (full)
                perform(A_FULL);
            break;
        case 'M': return perform(A_MUTE);
        }
    }
    void padChanged(Pads::Change c) {
        if (c == Pads::LOST) {
            if (ui.pad || pad.held || pad.steer || pad.brake || pad.tuck)
                pauseRide();
            ui.pad = nullptr;
            pad.reset();
        } else if (c == Pads::FOUND) {
            ui.pad = pads.labels();
            ui.focus = A_RESUME;
            pad.reset(pads.last);
        }
    }
    void padSampled() {
        if (!front())
            pad.reset(pads.last);
        else if (pad.sample(pads.last) && !ui.pad)
            ui.pad = pads.labels();
    }
    // ---- replays
    std::wstring replays() const {
        std::wstring d = known(FOLDERID_Downloads) + L"\\Downhill Replays";
        CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }
    static std::string narrow(const std::wstring& s) {
        std::string o((size_t)WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr), 0);
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &o[0], (int)o.size(), nullptr, nullptr);
        return o;
    }
    void save(bool tall) {
        if (!g.reel.best || (g.mode != M_RESULTS && g.mode != M_PAUSE))
            return;
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t n[128];
        swprintf(n, 128, L"\\%ls - %04d-%02d-%02d %02d.%02d.%02d.%03d - %ls.mp4", wide(CO.name).substr(0, 40).c_str(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, tall ? L"Vertical" : L"Wide");
        const std::string path = narrow(replays() + n);
        auto film = g.reel.best;
        job = std::make_shared<replay::Job>();
        savingTall = tall;
        letGo();
        pads.rumble(0, 0, 0);
        dlss.run(false);
        notice(L"Preparing replay…", 1);
        // The main thread hands off the renderer until the worker returns it.
        auto j = job;
        if (worker.joinable())
            worker.join();
        worker = std::thread([=, this] {
            const bool ok = j->write(r, film, path, tall);
            PostMessageW(win, WM_SAVED, ok, 0);
        });
    }
    void saved(bool ok) {
        worker.join();
        auto j = job;
        job.reset();
        if (quitAfterSave) {
            closing = true;
            return;
        }
        g.reel.restoreTracks(g.sim);
        letGo();
        last = nowS();
        notice(ok ? L"Saved in Downloads \\ Downhill Replays" : j->cancel.load() ? L"Export canceled" : wide(j->error), ok ? 4 : 6);
    }

    // ---- one turn of the loop
    void pace(double t) {
        if (t > power) {
            power = t + 8;
            SYSTEM_POWER_STATUS s{};
            GetSystemPowerStatus(&s);
            battery = s.ACLineStatus == 0;
            gov.best = s.SystemStatusFlag ? 5 : battery ? 3 : 0;
        }
        // the display sets the pace while riding in front; a trickle when another app has the keyboard
        int f = !front() ? 10 : g.mode == M_RIDE || g.mode == M_REPLAY ? 0 : battery || (g.mode == M_PAUSE && !g.options) ? 30 : 0;
        if (opt.limit() && !dlss.generating && (!f || f > opt.limit())) // with generated frames, Reflex holds the limit
            f = opt.limit();
        if (f && !gRideSeconds) {
            const double left = nextTick - t;
            if (left > 0)
                rest(left);
            nextTick = std::max(t, nextTick) + 1. / f;
        } else
            nextTick = t;
    }
    static void rest(double s) { // to well under a millisecond, where Windows allows it, so that a frame limit is even
        static HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS);
        LARGE_INTEGER due;
        due.QuadPart = -(LONGLONG)(s * 1e7);
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
            WaitForSingleObject(timer, INFINITE);
        else
            std::this_thread::sleep_for(std::chrono::duration<double>(s));
    }
    void stats(double t) {
        const uint d = r.done.load();
        if (d != seen) {
            seen = d;
            gpuN++;
            gpuSum += r.gpuMs.load();
            turnSum += r.turnMs.load();
        }
        if (statT <= 0)
            statT = t;
        const double el = t - statT;
        if (el < 2)
            return;
        const float n = (float)std::max(1, gpuN);
        fprintf(stderr, "%.1f drawn/s x%d shown  %.1f ticks/s  GPU %.2f ms  turnaround %.2f ms  tier %d  %dx%d to %dx%d  DLSS %s  FG %d  %d tris\n", drawn / el, shownPer, ticks / el,
                gpuSum / n, turnSum / n, gov.lvl, r.T.W, r.T.H, dw, dh, DLSS_NAMES[upscaling], (int)dlss.live, r.lastTris);
        statT = t;
        drawn = ticks = gpuN = 0;
        gpuSum = turnSum = 0;
    }
    void frame() {
        if (!ready || IsIconic(win)) {
            Sleep(20);
            return;
        }
        double t = nowS();
        if (job) {
            pads.poll(t);
            padSampled();
            if (pad.taps & PadReport::Back)
                job->cancel.store(true);
            const wchar_t* e = ui.pad == &playstation ? L"Circle" : ui.pad ? L"B" : L"Esc";
            notice(job->cancel.load() ? L"Canceling export…" : std::wstring(L"Saving ") + (savingTall ? L"9:16" : L"16:9") + L"   " + std::to_wstring(job->progress.load()) + L"%    ·    " + e + L" to cancel", 1);
            Sleep(30);
            return;
        }
        if (IsWindowVisible(note) && (noteUntil < t || !front()))
            ShowWindow(note, SW_HIDE);
        if (gpu.lost || r.lost.load()) {
            fatal("The graphics card stopped responding. Start the game again.");
            return;
        }
        if (switchAt > 0 && t > switchAt && g.mode == M_TITLE) {
            raise();
            if (!ready)
                return;
        }
        if (shoot) {
            shoot = false;
            savePhoto();
        }
        pace(t);
        dlss.begin(); // Reflex waits here, so that the controls are read as late as they can be
        t = nowS();
        const float dt = (float)(t - last);
        last = t;
        ticks++;
        const Pads::Change pc = pads.poll(t);
        padChanged(pc);
        if (pads.slot >= 0)
            padSampled();
        // A tap that came and went between two ticks still counts, and steers for at least 75 ms. With both ways held, the later key wins.
        auto on = [&](int a) { return keys[a][0] || keys[a][1] || tap[a]; };
        auto turn = [&](int a) { return on(a) || t - downAt[a] < .075; };
        Input in;
        const bool lf = turn(B_LEFT), rt = turn(B_RIGHT);
        in.steer = lf && rt ? (downAt[B_RIGHT] > downAt[B_LEFT] ? 1.f : -1.f) : rt ? 1.f : lf ? -1.f : 0.f;
        in.up = on(B_TUCK);
        in.brake = on(B_BRAKE);
        in.jump = on(B_JUMP);
        in.flip = float(on(B_FRONTFLIP)) - float(on(B_BACKFLIP));
        in.boost = on(B_BOOST);
        in.stance = on(B_STANCE);
        if (g.photo.on) {
            runPhoto(dt);
            in = Input();
            if (pads.connected() && front()) {
                if (pad.taps & PadReport::Jump)
                    shoot = true;
                if (pad.taps & (PadReport::Back | PadReport::Menu))
                    g.photo.on = false;
                pad.taps = 0;
                pad.reset(pads.last);
            }
        } else if (g.options) {
            in = Input();
            if (!gRideSeconds && pads.connected() && front())
                optionPad(t);
        } else if (g.showBook) {
            in = Input();
            if (pads.connected() && front()) {
                if (pad.taps & (PadReport::Back | PadReport::Menu | PadReport::Frontflip))
                    perform(A_BOOK);
                else if (pad.taps & (PadReport::Left | PadReport::Right))
                    nextJacket(pad.taps & PadReport::Right ? 1 : -1);
                pad.taps = 0;
                pad.reset(pads.last);
            }
        } else if (!gRideSeconds && pads.connected() && front()) {
            if ((g.mode == M_TITLE || g.mode == M_PAUSE) && (pad.taps & PadReport::View))
                openOptions();
            else if (g.mode == M_TITLE && (pad.taps & (PadReport::Left | PadReport::Right)))
                shift(pad.taps & PadReport::Right ? 1 : -1);
            else if (g.mode == M_TITLE && (pad.taps & (PadReport::Up | PadReport::NavUp | PadReport::Down | PadReport::NavDown)))
                choose(pad.taps & (PadReport::Down | PadReport::NavDown) ? 1 : -1);
            else if (g.mode == M_TITLE && (pad.taps & (PadReport::Save | PadReport::Watch)))
                perform(pad.taps & PadReport::Save ? A_SNOW : A_RIVALS);
            else if (g.mode == M_TITLE && (pad.taps & PadReport::Backflip))
                perform(A_HOUR);
            else if (g.mode == M_TITLE && (pad.taps & (PadReport::Frontflip | PadReport::Back)))
                perform(pad.taps & PadReport::Frontflip ? A_BOOK : A_JACKET);
            else if (g.mode == M_TITLE && pad.tuck > .5f && !squeezed)
                perform(A_WEATHER);
            else if (g.mode == M_RIDE && (pad.taps & PadReport::View))
                perform(A_RETURN);
            else if (g.mode == M_RIDE && (g.event == PLAY_PRACTICE || g.event == PLAY_FREE) && (pad.taps & PadReport::Save))
                perform(A_MARK);
            else if (g.mode == M_RESULTS && (pad.taps & PadReport::Back))
                return perform(A_MENU);
            squeezed = pad.tuck > .3f;
            in.boost |= g.mode == M_RIDE && (pad.held & PadReport::Back) != 0;
            in.stance |= g.mode == M_RIDE && (pad.held & PadReport::Watch) != 0;
            const Act a = g.options ? A_NONE : pad.frame(g.mode, g.modeT, in);
            if (a != A_NONE)
                perform(a);
            if (job)
                return;
            ui.focus = Pad::rows[pad.row];
        }
        if (gRideSeconds)
            in = autopilot(g.sim, true, g.field.pack() ? .5f : 0);
        else {
            in.steer = opt.steer(in.steer);
            const bool tucking = in.up > .5f;
            if (g.mode != M_RIDE || in.brake > .5f)
                latched = false;
            else if (opt.tuckToggle && tucking && !tuckWas)
                latched = !latched;
            tuckWas = tucking;
            if (opt.tuckToggle)
                in.up = latched;
        }
        g.cam.lookX = g.mode == M_RIDE && pads.connected() && front() && !gRideSeconds ? pad.lookX : 0;
        g.cam.lookY = g.cam.lookX || g.mode == M_RIDE ? (pads.connected() && front() && !gRideSeconds ? pad.lookY : 0) : 0;
        g.sim.guide = opt.lineHelp;
        g.sim.goofy = opt.goofy;
        g.sim.landHelp = opt.landHelp();
        g.sim.railHelp = opt.balanceHelp;
        const Mode was = g.mode;
        const bool fin = g.tick(dt, in);
        if (was != g.mode)
            letGo();
        memset(tap, 0, sizeof tap);
        if (fin && !gRideSeconds) { // Game::keepRun has put it in the book; this writes the page
            if (g.event == PLAY_TRIAL || g.event == PLAY_SLALOM) {
                if (g.rec.fresh) {
                    saveGhost();
                    write(key(g.event == PLAY_TRIAL ? L"trialMs" : L"slalomMs").c_str(), (int)std::lround(g.ridden() * 1000));
                }
            } else if (g.event == PLAY_CHECKPOINT) {
                write(key(L"cpLeftMs").c_str(), (int)std::lround(g.rec.left * 1000));
                write(key(L"cpDist").c_str(), (int)std::lround(g.rec.dist));
            } else if (g.event == PLAY_KNOCKOUT) {
                write(key(L"koPlace").c_str(), g.rec.knock);
                write(key(L"koLevel").c_str(), g.rec.knockLevel);
            } else if (g.event == PLAY_RACE) {
                write(key(L"racePlace").c_str(), g.rec.race);
                write(key(L"raceLevel").c_str(), g.rec.raceLevel);
                write(key(L"raceTimeMs").c_str(), (int)std::lround(g.rec.raceTime * 1000));
            } else if (g.event == PLAY_SCORE && g.best.fresh) {
                write(key(L"bestScore").c_str(), (int)g.best.score);
                write(key(L"bestTimeMs").c_str(), (int)std::lround(g.best.time * 1000));
            }
            saveMedals();
        }
        if (fin || (was == M_RIDE && g.mode != M_RIDE))
            saveTotals();
        // the medal's chime, whether the results are up or the replay has already taken the screen
        if (g.cameHome && !g.muted && (g.rec.medal || (g.event == PLAY_RACE && g.placed() <= 3 && g.placed() > 0)))
            audio.chime(g.event == PLAY_RACE ? g.placed() : g.rec.medal);
        if (g.home && !counted)
            saveTour();
        counted = g.home;
        if ((g.goalWon >= 0 || g.manWon >= 0) && !gRideSeconds) {
            write((L"goals_" + wide(CO.book())).c_str(), (int)g.goals.done);
            write((L"snowmen_" + wide(CO.book())).c_str(), (int)g.goals.found);
        }
        if (g.ticked && !g.muted)
            audio.ui(SnowAudio::UI_MOVE);
        if (g.goalWon >= 0)
            audio.goal();
        else if (g.manWon >= 0)
            audio.snowman();
        const Sim& s = g.sim;
        const Pulse& p = g.heard;
        feel(s, p, t);
        const bool quiet = g.muted || (opt.muteAway && !front());
        if (g.mode == M_REPLAY) {
            audio.others(0, 0, 0);
            replay::sound(audio, g.playback, quiet);
        } else {
            const bool riding = g.mode == M_RIDE;
            audio.snow(s.snow.x, s.snow.y, SNOWDAY == SNOW_SLUSH);
            audio.rail(railSound(s));
            const float wz = g.mode == M_TITLE ? 0 : s.p.z;
            audio.weather(windAt(wz, g.wall), .8f * skyAt(wz).fall);
            scape.frame(audio, *world, g.cam.out.p, g.cam.out.r, g.body.p, riding ? s.spd : 0, p, riding && s.air ? std::fabs(s.spinRate) + std::fabs(s.flipRate) : 0,
                        riding && s.air ? g.body.grab : 0, riding || g.mode == M_RESULTS);
            if (p.finish)
                audio.cheer(g.field.pack() && g.field.place > 3 ? .6f : 1.f);
            else if (scape.crowd > .35f && p.landing > 0 && s.call.t < .1f && s.call.tone == 1)
                audio.cheer(.7f);
            float other = 0, side = 0, cut = 0;
            for (size_t i = 0; i < g.field.r.size(); i++) {
                const auto& q = g.field.r[i];
                if (q.out)
                    continue;
                const V3 d = q.body.p - g.body.p;
                const float l = sat(1 - len(d) / 16) * (q.s.air ? 0 : 1) * sat(q.s.spd / 14);
                if (l > other)
                    other = l, side = dot(d, g.cam.out.r) / mx(1.f, len(d)), cut = sat(std::fabs(q.s.lean) / .8f);
                // going by, one way or the other
                const bool ahead = q.s.p.z > s.p.z;
                if (i < 8) {
                    if (riding && s.phase == RIDE && ahead != aheadWas[i] && len(d) < 7 && std::fabs(q.s.p.z - s.p.z) < 2)
                        audio.passed(dot(d, g.cam.out.r) < 0 ? -1.f : 1.f);
                    aheadWas[i] = ahead;
                }
            }
            if (riding && s.phase == RIDE && s.bumpT < bumpWas)
                audio.bump(side);
            bumpWas = s.bumpT;
            audio.others(riding ? other : 0, side, cut);
            if (g.beep >= 0)
                audio.beep(g.beep);
            audio.update(s.phase == READY ? 0 : s.spd, s.air ? 0 : mx(-1, mn(1, g.body.lean / .92f)), g.body.brake, s.air, s.air ? mx(0, s.height) : 0, p.landing, p.hit, p.gate, p.finish, (int)g.mode, quiet);
        }
        {
            const Sim& q = g.mode == M_REPLAY ? g.playback.scene : g.sim;
            menuSounds();
            announce(dt);
            music.scene((int)g.mode, q.air && q.airT > .45f && (g.mode == M_REPLAY || q.est > 1.1f), p.landing, q.spd, dt);
            if (opt.nextTrack)
                music.next(), opt.nextTrack = false;
            std::string title, artist;
            float since = 99;
            if (opt.musicOn && music.nowPlaying(title, artist, since)) {
                opt.nowPlaying = artist.empty() ? title : title + ", " + artist;
                ui.song = title;
                ui.singer = artist;
            } else
                opt.nowPlaying = music.count() ? "Nothing yet" : "No songs in the music folder";
            songT = since;
        }
        dlss.mark(sl::PCLMarker::eSimulationEnd);
        draw(t);
        if (ui.learned != tipsSaved && !gRideSeconds) // a tip has been read
            write(L"tipsSeen", (int)(tipsSaved = ui.learned));
    }
    // Vibration: a buzz for what is under the board, and a tap for what happens to it.
    void feel(const Sim& s, const Pulse& p, double t) {
        const bool on = !gRideSeconds && g.mode == M_RIDE && ui.pad && opt.vibration && front() && s.phase != READY;
        const bool airWas = feltAir;
        feltAir = s.air;
        if (!on) {
            pads.quiet();
            return;
        }
        if ((p.hit || p.landing > 0) && s.phase == RIDE)
            pads.impact(p.landing, p.hit, t);
        if (p.gate)
            pads.pulse(0, .3f, t, .07);
        if (p.finish)
            pads.pulse(.4f, .5f, t, .35);
        if (s.air && !airWas && s.popped)
            pads.pulse(.12f, .34f, t, .06);
        float low = 0, high = 0;
        const float pace = sat(s.spd / 16);
        const int rail = railSound(s);
        if (rail == 1) // steel sings, wood knocks plank by plank, a pipe drums
            low = .05f, high = .24f * (.5f + .5f * pace);
        else if (rail == 2)
            low = std::fmod(s.grindS, .5f) < .18f ? .3f : .08f, high = .06f;
        else if (rail == 3)
            low = .28f * (.5f + .5f * pace), high = .05f;
        else if (!s.air && s.phase == RIDE) {
            low = .2f * sat(g.body.brake) * pace;
            high = .2f * sat((s.snow.y - .3f) / .4f) * sat(std::fabs(g.body.lean) / .7f + g.body.brake) * pace;
        }
        pads.buzz(low, high, t);
    }
    void draw(double t) {
        if (swapDirty) { // generation comes and goes with the swapchain
            waitForGpu();
            swap.drop();
            dlss.prepare(wantGen && upscaling);
            // Generated frames do their own pacing and cannot wait for the display on Vulkan, so hold the total just under its rate.
            // Reflex counts the generated frames in its limit.
            swap.vsync = !dlss.generating && opt.vsync;
            const float hz = refresh(), most = hz - hz * hz / 3600;
            dlss.reflex(!dlss.generating ? 0 : opt.limit() && opt.limit() < most ? (float)opt.limit() : most);
            swap.stale = true;
            swapDirty = false;
            r.windowChanged();
        }
        if (!upscaling && r.T.S == 4)
            gov.feed(t, r.done.load(), r.turnMs.load());
        if (gStats)
            stats(t);
        if (!roomFor(r)) { // the GPU is still busy: the ride has already moved on, only this picture is skipped
            for (int i = 0; i < 20 && !roomFor(r); i++) // up to a couple of milliseconds, then let the ride advance
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            if (!roomFor(r))
                return;
        }
        if (swap.stale) {
            waitForGpu();
            dlss.run(false);
            if (!swap.build()) {
                if (!gpu.err.empty())
                    fatal(gpu.err);
                Sleep(20);
                return;
            }
            r.windowChanged();
        }
        dw = swap.w;
        dh = swap.h;
        r.setTier(upscaling ? 0 : gov.lvl);
        if (!fit(r, dw, dh, upscaling)) {
            fatal("The graphics card is out of memory.");
            return;
        }
        const bool temporal = r.T.S == 1;
        dlss.run(temporal && (g.mode == M_RIDE || g.mode == M_REPLAY) && (front() || gRideSeconds));
        r.gen = temporal && dlss.live;
        MTLCommandBuffer cb = r.queue.commandBuffer();
        if (!cb)
            return;
        MTLTexture target = swap.next(cb);
        if (!target)
            return abandon(cb);
        g.draw(ui, dw, dh, mx_, my_);
        if (songT < 6 && opt.musicOn && !g.muted && !g.photo.on && !g.options && !ui.song.empty() && (g.mode == M_TITLE || (g.mode == M_RIDE && g.showHUD)))
            ui.track(ui.song, ui.singer, ss(.3f, 1.f, songT) * (1 - ss(5.f, 6.f, songT)), g.mode == M_RIDE);
        if (showMeter)
            ui.frameRate(meter.rate() * shownPer, r.T.W, r.T.H);
        dlss.mark(sl::PCLMarker::eRenderSubmitStart);
        g.render(r, cb, target, ui.out);
        submit(r, cb, nullptr);
        dlss.mark(sl::PCLMarker::eRenderSubmitEnd);
        dlss.mark(sl::PCLMarker::ePresentStart);
        swap.present();
        dlss.mark(sl::PCLMarker::ePresentEnd);
        const double shown = nowS();
        std::string trouble;
        shownPer = dlss.count(trouble);
        if (!trouble.empty()) {
            fprintf(stderr, "Frame generation: %s\n", trouble.c_str());
            if (++genTrouble > 120) {
                setGeneration(false);
                notice(L"Frame generation could not keep running and is off", 4);
                genTrouble = 0;
            }
        } else
            genTrouble = 0;
        if (dlss.failures > 8) {
            dlss.failures = 0;
            setUpscaling(0);
            notice(L"DLSS stopped working and is off", 4);
        }
        meter.record(shown);
        if (gRideSeconds && displayTimes.start > 0 && t - displayTimes.start >= 1)
            displayTimes.record(shown);
        drawn++;
    }
    int genTrouble = 0;
    void abandon(MTLCommandBuffer& cb) { // nothing to draw into: run the empty buffer so that it can be used again
        cb.commit();
    }
    void click(bool right, int x, int y) {
        if (gRideSeconds || !ready || job)
            return;
        if (g.photo.on) {
            lookDrag = !right;
            if (lookDrag)
                SetCapture(win);
            return;
        }
        if (g.mode == M_RIDE)
            return;
        ui.pad = nullptr;
        pad.row = 0;
        if (g.options) {
            if (!right)
                optionClick(x, y);
        } else if (g.showBook)
            perform(right ? A_BOOK : ui.hitAt((float)x, (float)y));
        else if (right)
            openOptions();
        else
            perform(ui.hitAt((float)x, (float)y));
    }
    void shut() {
        ready = false;
        if (g.options)
            saveOptions();
        if (!ini.empty())
            saveTotals();
        pads.rumble(0, 0, 0);
        ShowWindow(win, SW_HIDE);
        ShowWindow(note, SW_HIDE);
        if (job)
            job->cancel.store(true);
        if (worker.joinable())
            worker.join();
        if (audioOn)
            audio.stop();
        if (gpu.dev && !gpu.lost) {
            waitForGpu();
            swap.drop();
        }
        dlss.close();
        submitter.stop();
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
};
static App* app;

LRESULT CALLBACK App::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    App& a = *app;
    switch (m) {
    case WM_READY:
        a.begin();
        return 0;
    case WM_RAISED:
        a.raised(w);
        return 0;
    case WM_SAVED:
        a.saved(w);
        return 0;
    case WM_CLOSE:
        if (a.job) {
            a.quitAfterSave = true;
            a.job->cancel.store(true);
        } else
            a.closing = true;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC d = BeginPaint(h, &p);
        if (!a.ready && !a.raising) {
            RECT r;
            GetClientRect(h, &r);
            HBRUSH b = CreateSolidBrush(RGB(13, 22, 36));
            FillRect(d, &r, b);
            DeleteObject(b);
            SelectObject(d, a.waitFont);
            SetBkMode(d, TRANSPARENT);
            SetTextColor(d, RGB(208, 211, 215));
            DrawTextW(d, L"Raising the mountain", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(h, &p);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_KEYUP:
        a.press(w, (UINT)(l >> 16) & 0x1ff, m == WM_KEYDOWN, m == WM_KEYDOWN && (l & 0x40000000));
        return 0;
    case WM_SYSKEYDOWN:
        if (w == VK_RETURN && !(l & 0x40000000)) {
            a.perform(A_FULL);
            return 0;
        }
        if (w == VK_F10)
            return 0;
        break;
    case WM_SYSCHAR:
        if (w == VK_RETURN)
            return 0;
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_KEYMENU || ((w & 0xfff0) == SC_SCREENSAVE && a.g.mode == M_RIDE))
            return 0;
        break;
    case WM_MOUSEMOVE: {
        const float x = (float)GET_X_LPARAM(l), y = (float)GET_Y_LPARAM(l);
        if (x == a.mx_ && y == a.my_)
            return 0;
        if (a.g.photo.on && a.lookDrag) {
            a.lookX -= (x - a.mx_) * .0022f;
            a.lookY += (y - a.my_) * .0022f;
        }
        a.mx_ = x;
        a.my_ = y;
        a.hidden = false;
        if (a.g.mode != M_RIDE) {
            a.ui.pad = nullptr;
            a.pad.row = 0;
        }
        if (a.g.options) {
            if (a.dragging >= 0)
                a.dragSlider(x);
            else if (const UI::OptHit* o = a.ui.optAt(x, y); o && o->what != UI::H_TAB && o->what != UI::H_BACK && a.ui.os.capture < 0)
                a.ui.os.row = o->i;
        }
        if (!a.tracking) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            a.tracking = TrackMouseEvent(&t);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        a.tracking = false;
        a.mx_ = a.my_ = -1;
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            const bool riding = a.ready && a.g.mode == M_RIDE && a.full;
            const bool hand = a.ready && a.g.mode != M_RIDE && (a.g.options ? a.ui.optAt(a.mx_, a.my_) != nullptr : a.ui.hitAt(a.mx_, a.my_) != A_NONE);
            SetCursor(riding ? nullptr : LoadCursorW(nullptr, hand ? (LPCWSTR)IDC_HAND : (LPCWSTR)IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        a.click(false, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_LBUTTONUP:
        if (a.lookDrag)
            ReleaseCapture();
        a.lookDrag = false;
        if (a.dragging >= 0)
            ReleaseCapture();
        a.dragging = -1;
        return 0;
    case WM_CAPTURECHANGED:
        a.dragging = -1;
        return 0;
    case WM_MOUSEWHEEL:
        if (a.g.photo.on)
            a.wheelZoom += GET_WHEEL_DELTA_WPARAM(w) / 120.f * .10f;
        if (a.g.options) {
            OptScreen& s = a.ui.os;
            s.wheel(GET_WHEEL_DELTA_WPARAM(w) > 0 ? -2 : 2);
            s.row = std::clamp(s.row, s.scroll, std::min((int)s.rows().size(), s.scroll + OptScreen::VISIBLE) - 1);
        }
        return 0;
    case WM_RBUTTONUP:
        a.click(true, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_ACTIVATE:
        a.letGo();
        if (LOWORD(w) == WA_INACTIVE && a.ready && !gBehind)
            a.pauseRide();
        break;
    case WM_SIZE:
        a.swap.stale = true;
        if (w == SIZE_MINIMIZED && a.ready)
            a.pauseRide();
        return 0;
    case WM_DISPLAYCHANGE:
        a.swapDirty = true;
        break;
    case WM_ENTERSIZEMOVE: // Windows runs its own loop while the frame is dragged
        a.pauseRide();
        SetTimer(h, 1, 15, nullptr);
        break;
    case WM_EXITSIZEMOVE:
        KillTimer(h, 1);
        break;
    case WM_TIMER:
        a.frame();
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)l)->ptMinTrackSize = {880, 520};
        return 0;
    case WM_DPICHANGED: {
        const RECT* r = (RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_INPUT: {
        Pads::Change c;
        const bool got = a.pads.input((HRAWINPUT)l, c);
        a.padChanged(c);
        if (got)
            a.padSampled();
        break;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if (w == GIDC_REMOVAL)
            a.padChanged(a.pads.removed((HANDLE)l));
        a.pads.look = 0;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static int play() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HINSTANCE me = GetModuleHandleW(nullptr);
    app = new App;
    App& a = *app;
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = App::proc;
    c.hInstance = me;
    c.hIcon = LoadIconW(me, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.lpszClassName = L"Downhill";
    RegisterClassExW(&c);
    WNDCLASSEXW n = c;
    n.lpfnWndProc = App::noteProc;
    n.lpszClassName = L"DownhillNotice";
    RegisterClassExW(&n);
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const float dpi = GetDpiForSystem() / 96.f;
    int w = (int)std::min<float>(1440 * dpi, (area.right - area.left) * .92f), h = w * 9 / 16;
    if (h > (area.bottom - area.top) * .88f) {
        h = (int)((area.bottom - area.top) * .88f);
        w = h * 16 / 9;
    }
    RECT q{0, 0, w, h};
    AdjustWindowRectExForDpi(&q, WS_OVERLAPPEDWINDOW, FALSE, 0, (UINT)(dpi * 96));
    w = q.right - q.left;
    h = q.bottom - q.top;
    auto font = [&](int px) { return CreateFontW(-(int)(px * dpi), 0, 0, 0, FW_MEDIUM, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    a.waitFont = font(18);
    a.noteFont = font(15);
    a.win = CreateWindowExW(0, L"Downhill", L"Downhill", WS_OVERLAPPEDWINDOW, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, nullptr, nullptr, me, nullptr);
    a.note = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"DownhillNotice", L"", WS_POPUP, 0, 0, 10, 10, a.win, nullptr, me, nullptr);
    SetWindowLongPtrW(a.note, GWLP_USERDATA, (LONG_PTR)&a);
    if (gBehind && gRideSeconds) {
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        ShowWindow(a.win, SW_SHOWNOACTIVATE);
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else
        ShowWindow(a.win, SW_SHOW);
    UpdateWindow(a.win);
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    a.start();
    MSG m;
    while (!a.closing) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (a.closing)
            break;
        if (!a.ready) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
            continue;
        }
        if (gRideSeconds) { // two seconds to settle, then the ride
            const double t = nowS();
            if (gTour && a.toured < 2 * (int)gCourses.size()) { // every mountain, twice round, the way the arrow keys do it
                if (!a.rideFrom)
                    a.rideFrom = t + 1.5;
                else if (t > a.rideFrom && a.switchAt <= 0) {
                    fprintf(stderr, "tour: %s, %.0f m\n", CO.name.c_str(), Z_FINISH);
                    a.toured++;
                    a.rideFrom = 0;
                    a.shift(1);
                }
            } else if (!a.rideFrom)
                a.rideFrom = t + 2;
            else if (displayTimes.start <= 0 && t > a.rideFrom) {
                a.perform(A_START);
                displayTimes.start = t;
            } else if (gSnap && displayTimes.start > 0 && t > displayTimes.start + 6 && t < displayTimes.start + gRideSeconds) {
                static int stage = 0;
                static double since = 0;
                if (stage == 0)
                    a.startPhoto(), since = t, stage++;
                else if (stage == 1 && t > since + 1.5) {
                    a.lookX = .4f, a.wheelZoom = .2f;
                    a.shoot = true, stage++;
                } else if (stage == 2 && t > since + 4) {
                    fprintf(stderr, "snap: photo %d, mode %d\n", (int)a.g.photo.on, (int)a.g.mode);
                    a.g.photo.on = false, stage++;
                } else if (stage == 3 && t > since + 5)
                    a.perform(A_RESUME), stage++;
                else if (stage == 4 && t > since + 8) {
                    fprintf(stderr, "snap: riding again, mode %d, z %.0f, DLSS %d\n", (int)a.g.mode, a.g.sim.p.z, a.upscaling);
                    stage++;
                }
            } else if (displayTimes.start > 0 && t > displayTimes.start + gRideSeconds) {
                fprintf(stderr, "ride: z %.1f, tier %d, %dx%d in %dx%d, DLSS %s, %d shown per drawn frame\n", a.g.sim.p.z, a.gov.lvl, a.r.T.W, a.r.T.H, a.dw, a.dh, DLSS_NAMES[a.upscaling], a.shownPer);
                displayTimes.report();
                break;
            }
        }
        if (gRideSeconds && a.ready && a.g.touring() && a.g.mode == M_RESULTS && a.g.modeT > 1.5f) { // the whole tour, event after event
            fprintf(stderr, "event %d: %s, %s, %s: place %d in %.1f s\n", a.g.tour.at, CO.name.c_str(), PLAY_NAMES[a.g.event], SNOW_NAMES[SNOWDAY], a.g.placed(), a.g.ridden());
            if (a.g.tour.over())
                break;
            a.perform(A_START);
        }
        a.frame();
    }
    a.shut();
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), 0); // everything is saved; skip the statics
    return 0;
}

// A crash leaves its trail on stderr: addresses for addr2line against this build
static LONG WINAPI crashed(EXCEPTION_POINTERS* e) {
    const auto base = (uintptr_t)GetModuleHandleW(nullptr);
    fprintf(stderr, "crash %08lx at %p, image %p:", (unsigned long)e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress, (void*)base);
    CONTEXT c = *e->ContextRecord;
    for (int i = 0; i < 24 && c.Rip; i++) {
        fprintf(stderr, " %llx", (unsigned long long)(c.Rip - base + 0x140000000ull));
        DWORD64 image = 0;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &image, nullptr);
        if (!f) {
            c.Rip = *(DWORD64*)c.Rsp;
            c.Rsp += 8;
            continue;
        }
        void* data = nullptr;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, f, &c, &data, &frame, nullptr);
    }
    fprintf(stderr, "\n");
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Started from a terminal, print there. Redirected output already has somewhere to go.
    const DWORD kind = GetFileType(GetStdHandle(STD_ERROR_HANDLE));
    if (kind != FILE_TYPE_DISK && kind != FILE_TYPE_PIPE && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
    setvbuf(stderr, nullptr, _IONBF, 0);
    SetUnhandledExceptionFilter(crashed);
    int argc = 0;
    wchar_t** wv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> argv;
    for (int i = 0; i < argc; i++)
        argv.push_back(App::narrow(wv[i]));
    auto num = [&](int i, int lo, int hi) { return i < argc ? std::clamp(atoi(argv[i].c_str()), lo, hi) : lo; };
    for (int i = 1; i < argc; i++) {
        const std::string& s = argv[i];
        if (s == "--adaptive")
            gTier = -1;
        if (s == "--behind")
            gBehind = true;
        if (s == "--tour")
            gTour = true;
        if (s == "--fullscreen")
            gFullScreen = true;
        if (s == "--ride-bench") {
            gRideSeconds = num(i + 1, 3, 1500);
            gStats = true;
        }
        if (s == "--snap") // with --ride-bench: stop part way for photo mode, save a picture, change the options, ride on
            gSnap = true;
        if (s == "--pad") // the proofs show a controller's buttons
            gPadShown = true;
        if (s == "--stats")
            gStats = true;
        if (s == "--tier")
            gTier = num(i + 1, 0, NTIER - 1);
        if (s == "--course" && i + 1 < argc)
            gCourse = argv[i + 1];
        if (s == "--snow")
            gSnow = num(i + 1, 0, NSNOW - 1);
        if (s == "--weather")
            WEATHER = num(i + 1, 0, NWEATHER - 1);
        if (s == "--mode" && i + 1 < argc) {
            static const char* const WORDS[NPLAY] = {"score", "race", "trial", "slalom", "practice", "freeride", "checkpoint", "knockout"};
            for (int m = 0; m < NPLAY; m++)
                if (argv[i + 1] == WORDS[m])
                    gPlay = m;
            if (argv[i + 1] == "tour")
                gPlay = NPLAY;
        }
        if (s == "--dlss")
            gDlss = num(i + 1, 0, NDLSS - 1);
        if (s == "--framegen")
            gGenerate = num(i + 1, 0, 1);
    }
    listCourses();
    const bool offline = std::any_of(argv.begin(), argv.end(), [](const std::string& s) { return s == "--test" || s == "--proof" || s == "--proof-modes" || s == "--test-modes" || s == "--test-options" || s == "--test-bots" || s == "--proof-life" || s == "--proof-tricks" || s == "--proof-options" || s == "--proof-voice" || s == "--highlight" || !s.compare(0, 7, "--bench"); });
    if (offline && !gCourse.empty() && (findCourse(gCourse) < 0 || !pickCourse(findCourse(gCourse)))) {
        fprintf(stderr, "No course called %s\n", gCourse.c_str());
        return 2;
    }
    if (offline && gCourse.empty())
        pickCourse(0); // Halden at its played length; --test alone goes back to the first
    int code = -1;
    for (int i = 1; i < argc && code < 0; i++) {
        const std::string& s = argv[i];
        if (s == "--bench")
            code = bench(1600, 900);
        else if (s == "--bench-hd")
            code = bench(1920, 1080);
        else if (s == "--bench-4k")
            code = bench(3840, 2160);
        else if (s == "--test")
            code = CO.real() ? courseTest() : selfTest();
        else if (s == "--proof-tricks" && i + 1 < argc)
            code = proofTricks(argv[i + 1].c_str());
        else if (s == "--test-modes")
            code = modesTest();
        else if (s == "--test-options")
            code = optionsTest();
        else if (s == "--test-bots")
            code = botsTest();
        else if (s == "--proof-music" && i + 1 < argc)
            code = proofMusic(argv[i + 1].c_str());
        else if (s == "--proof-voice" && i + 1 < argc)
            code = proofVoice(argv[i + 1].c_str());
        else if (s == "--proof-options" && i + 1 < argc)
            code = proofOptions(argv[i + 1].c_str());
        else if (s == "--proof-modes" && i + 1 < argc)
            code = proofModes(argv[i + 1].c_str());
        else if (s == "--proof-life" && i + 1 < argc)
            code = proofLife(argv[i + 1].c_str());
        else if (s == "--highlight" && i + 1 < argc)
            code = highlight(argv[i + 1].c_str(), i + 2 < argc && argv[i + 2] == "--vertical");
        else if (s == "--proof" && i + 1 < argc)
            code = proof(argv[i + 1].c_str());
    }
    if (code < 0)
        return play();
    fflush(nullptr);
    dlss.close();
    TerminateProcess(GetCurrentProcess(), (UINT)code);
    return code;
}

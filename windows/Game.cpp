// DOWNHILL for Windows - a downhill score attack. C++20, Win32, Vulkan. The ride, the course, the rider, the replays and the sound are the
// Mac game's own files in ../src. This file holds what src/Game.mm holds: the game's states, the offline modes, and the window.
//   Downhill                 play
//   Downhill --version       says which version this is, and no more
//   Downhill --test-update [DIR]  the updater: versions, GitHub\'s answers, hosts and digests; with a folder, a release read from it
//   Downhill --test          deterministic physics self-test, no GPU, no audio; non-zero exit on failure
//   Downhill --highlight FILE.mp4 [--vertical]   render the winning trick from a deterministic descent
//   Downhill --proof DIR     offscreen frames of the real game as PNGs, then GPU timings for the whole run on stderr
//   Downhill --test-modes    the same for rivals, slalom, practice and snow, on the mountain asked for
//   Downhill --test-lessons  a scripted rider passes every lesson, doing nothing passes none, and progress is kept
//   Downhill --test-bots     riders who try to win by doing next to nothing, pressing for ever or never letting go of a grab
//   Downhill --proof-modes DIR  pictures of every mode and its screens
//   Downhill --test-letters      every letter on every mountain stands clear
//   Downhill --proof-goals DIR  pictures of the goals: lists, snowman, letter, rail, toasts, results, records
//   Downhill --proof-voice FILE.wav  every line of the announcer in turn over the game's sound, with its length and level
//   Downhill --proof-options DIR  pictures of every page of the options, at three shapes of screen
//   Downhill --test-night      the floodlights and flares, the choice of lights and the camera flashes (Night.h)
//   Downhill --proof-turbo DIR  the turbo from behind, day and night, with the frame time with and without it
//   Downhill --proof-night DIR pictures at dusk, by night and by day
//   Downhill --test-items      pick-ups and boost chevrons on the course in play (ItemsTest.h)
//   Downhill --proof-life DIR  pictures of the chairlift, animals, people, machines and weather (Life.h)
//   Downhill --proof-ads DIR   pictures of the sponsors' things on a course, and of the race named on the menu and results (ADS_ONLY picks some)
//   Downhill --bench         360 live-paced ticks down the course, no window. --bench-hd for 1920x1080, --bench-4k for 3840x2160.
//   Downhill --proof-reel DIR  frames of a ride with the HUD on, for the moving picture (DocsProof.h)
//   Downhill --proof-hud DIR   pictures of the ride's HUD on snow, in shade and by night (HUD_ONLY picks some), with the layout checked
//   Downhill --hidden-menu     the real window, never shown: the menus walked through by script, ok or FAIL for each screen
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
#include <functional>
#include <utility>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdarg>
#include <filesystem>
#include <set>
#include "Update.h" // before the short names of Shared.metal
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
#include "../src/ItemDraw.h"
#include "Photo.h"
#include "Menu.h"
#include "ItemsHud.h"
#include "Chooser.h"
#include "../src/Unlock.h"
#include "Pads.h"
#include "UpdateCard.h"
#include "LoudGdi.h"
#include "FilmExport.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "third_party/stb_image_write.h"

// ================================================================ the game, independent of window and GPU
static std::vector<Course> gCourses; // Halden and the surveys, filled by listCourses
static int shownCourses(); // below, with the rest of the courses folder
// The ini's "mode" number. The tour was 6 before there were more modes and stays 6, so the later ones are written one up
static int savedPlay(int play) { return play == NPLAY ? PLAY_CHECKPOINT : play >= PLAY_CHECKPOINT ? play + 1 : play; }
static int playSaved(int v) { return v == PLAY_CHECKPOINT ? (int)NPLAY : std::clamp(v > PLAY_CHECKPOINT ? v - 1 : v, 0, NPLAY - 1); }
// Every mountain's page of the record book, and what they add up to
// What there is to find on an open mountain, over all its stages, and how much of it has been. Kept by stage: features_ID and secrets_ID
struct Found {
    int got = 0, of = 0;
};
static std::vector<const Course*> chainOf(const Course& c);
// the stages of the descent a course is part of, from the top; itself alone for any other
static std::vector<const Course*> legsOf(const Course& c) {
    for (const Course& top : gCourses)
        if (!top.hidden && top.goesOn())
            for (const Course* q : chainOf(top))
                if (q->id == c.id)
                    return chainOf(top);
    for (const Course& q : gCourses)
        if (q.id == c.id)
            return {&q};
    return {&CO};
}
static std::vector<const Course*> chainOf(const Course& c) {
    std::vector<const Course*> v{&c};
    while (v.back()->goesOn() && v.size() < 8) {
        const Course* next = nullptr;
        for (const Course& q : gCourses)
            if (q.id == v.back()->nextId)
                next = &q;
        if (!next)
            break;
        v.push_back(next);
    }
    return v;
}
static Found foundOn(const ReadInt& read, const Course& c) {
    Found f;
    for (const Course* q : chainOf(c)) {
        const size_t a = std::min<size_t>(32, q->features.size()), b = std::min<size_t>(32, q->secrets.size());
        f.got += countBits((uint)read("features_" + q->book(), 0), a) + countBits((uint)read("secrets_" + q->book(), 0), b);
        f.of += (int)(a + b);
    }
    return f;
}
static RecordsView gatherRecords(const ReadInt& read, const std::string& here) {
    RecordsView v;
    for (const Course& c : gCourses) {
        if (c.hidden) // counted with the mountain it is part of
            continue;
        BookRow r;
        r.name = c.name;
        r.rec.load(read, c.id, c.book());
        r.can[PLAY_RACE] = c.mode == MODE_RACE || c.mode == MODE_PARK;
        r.can[PLAY_SLALOM] = c.mode == MODE_RACE && !c.zigzag;
        r.can[PLAY_CHECKPOINT] = r.can[PLAY_KNOCKOUT] = c.mode == MODE_RACE;
        r.snowmen = c.mode != MODE_PIPE && c.mode != MODE_AIR;
        if (c.open) {
            r.can[PLAY_RACE] = !c.routes.empty();
            r.can[PLAY_SLALOM] = r.can[PLAY_CHECKPOINT] = r.can[PLAY_KNOCKOUT] = false;
            const Found f = foundOn(read, c);
            r.found = f.got, r.toFind = f.of;
        }
        r.here = c.id == here;
        r.offered = c.open ? openOffered(chainOf(c)) : goalsOffered(c.mode);
        for (const Course* q : chainOf(c)) // snowmen stand all the way down a descent
            if (q->id != c.id)
                for (uint m = (uint)read("snowmen_" + q->book(), 0) & 31u, k = 0; m; m >>= 1, k++)
                    if (m & 1u)
                        for (uint bit = 0; bit < 5; bit++) // counted on in the free places
                            if (!((r.rec.men >> bit) & 1u)) {
                                r.rec.men |= 1u << bit;
                                break;
                            }
        v.tally.mountain(r.rec, r.offered);
        v.rows.push_back(r);
    }
    return v;
}
// Every goal ever done on any mountain, as "BOOK/NAME" (GOAL_KEYS): what a career pays out on, old progress included.
// Snowmen all found before there were ten goals count at once; the rest of an old page once its mountain has been loaded
static std::vector<std::string> doneGoalKeys(const ReadInt& read) {
    std::vector<std::string> out;
    for (const Course& c : gCourses) {
        const std::string page = c.book();
        for (int k = 0; k < NGOALKEY; k++)
            if (read("goal_" + std::string(GOAL_KEYS[k]) + "_" + page, 0) != 0 || (!k && ((uint)read("snowmen_" + page, 0) & 31u) == 31u))
                out.push_back(page + "/" + GOAL_KEYS[k]);
    }
    return out;
}
// What is open when the game starts: what was won before, and for a file from before there was anything to win, all it has
// played (the last mountain chosen included, the first time) or earned
static void openFromFile(Unlocks& u, const Tally& tally, const Career& career, const std::string& course, const ReadInt& read, const WriteInt& write) {
    u.load(read);
    const std::string last = read("unlockSeen", 0) ? "" : course;
    u.update(
        prizeState(tally, career),
        [&](const std::string& id) {
            for (const Course& c : gCourses)
                if (c.id == id)
                    for (const Course* q : chainOf(c)) // any stage of it
                        if (q->id == last || mapPlayed(read, q->id, q->book()))
                            return true;
            return false;
        },
        write, false);
    write("unlockSeen", 1);
}
static LockView lockOf(const Course& c, const PrizeState& s) { // what the card of a locked mountain says
    LockView v;
    v.name = c.name;
    if (const MapPrize* p = mapPrize(c.id)) {
        v.wins = prizeText(s, *p), v.orElse = prizeOr(*p);
        v.part = (float)prizeHave(s, *p) / (float)p->need;
    }
    return v;
}
// --list-unlocks FILE: what a settings file would open and shut, worked out in memory. The file is only read
static int listUnlocks(const char* path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return 2;
    std::map<std::string, std::string> ini;
    for (std::string line; std::getline(in, line);) {
        while (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (const size_t eq = line.find('='); eq != std::string::npos)
            ini[line.substr(0, eq)] = line.substr(eq + 1);
    }
    const ReadInt read = [&](const std::string& k, int d) { auto i = ini.find(k); return i == ini.end() ? d : atoi(i->second.c_str()); };
    const WriteInt write = [&](const std::string& k, int v) { ini[k] = std::to_string(v); };
    Career career;
    career.load(read);
    Tally t = gatherRecords(read, "").tally;
    t.seasons = career.passed;
    LessonBook lessons;
    lessons.load(read);
    t.lessons = lessons.done();
    Unlocks u;
    openFromFile(u, t, career, ini.count("course") ? ini["course"] : "", read, write);
    const PrizeState s = prizeState(t, career);
    printf("medals %d, goals %d, lessons %d\n", s.medals, s.goals, s.lessons);
    for (const Course& c : gCourses) {
        if (c.hidden)
            continue;
        if (u.open(c.id))
            printf("open    %s\n", c.name.c_str());
        else {
            const LockView v = lockOf(c, s);
            printf("LOCKED  %s: %s, %s\n", c.name.c_str(), v.wins.c_str(), v.orElse.c_str());
        }
    }
    return 0;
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
    items::Items loot;     // the pick-ups (src/Items.h)
    items::Picture lootAt; // and how this picture has them
    bool itemsOn = false;  // this run, or the title, is Mad Racing
    bool mad = false;      // Race on the Ride page stands at Mad Racing
    std::function<void()> bests; // the window's: read the bests again, as they are of the other kind now
    std::string modeName(int p) const { return p == PLAY_RACE && mad ? "Mad Racing" : PLAY_NAMES[p]; }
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
        int kit = 0;          // the rider and board behind this mode's best here (kitCode)
        bool better = false;  // the run just ended set one, so they are noted
    } rec;
    // ---- who rides what (Kit.h), and the career
    int rider = 0, board = 0;       // chosen, always one that is open
    int seeJacket = 0;
    int seeRider = 0, seeBoard = 0; // being looked at on the chooser, which may not be
    int seeRow = 0;
    bool choosing = false;
    bool statPage = false; // the chooser's second page
    bool piecePage = false; // and its third: the wardrobe, a piece at a time
    int pieceRow = 0;
    Pieces pieces, seenPieces; // chosen, and being looked at, which may not be earned
    int statRow = 0;       // 0..NSTAT-1 a stat, NSTAT when they apply
    Stats stats;
    bool statsCareerOnly = false; // ride with them outside the career too, unless asked not to
    bool statted = false;         // this event is being ridden with some
    int gained = 0;               // points earned since it began
    std::vector<std::pair<int, bool>> ticks; // the career event just ridden: its goals, and which were done
    bool earn(const std::string& key) { // a point for something done for the first time, to whoever is riding
        if (!stats.earn(rider, key))
            return false;
        gained++;
        return true;
    }
    // the point for a goal done for the first time ever ("BOOK/NAME"). One read over from the old five was earned before
    // anybody had a rider to choose: it is your own rider's, and may have been paid already
    void payGoal(const std::string& k) {
        for (const auto& [key, bit] : goals.migrated)
            if (key == k) {
                if (!stats.has("goal_" + goals.page + "_" + std::to_string(bit)) && stats.earn(0, "goal_" + k))
                    gained++;
                return;
            }
        earn("goal_" + k);
    }
    float chooseA = 0, careerA = 0, spun = 0; // and how far round the figure has turned
    float deckTurn = 0;                        // the board on show, counted from face on
    float sheetLens = 0, sheetUp = .85f;       // pictures only: the figure in the middle, through this lens
    bool deckShown() const { return choosing && mode == M_TITLE && !statPage && (piecePage ? pieceRow >= PC_STICKER : seeRow == 1); }
    bool front = false; // the front page (Menu.h) rather than the Ride page
    bool cover = false; // the window has a page of its own over the title
    const Unlocks* unlocks = nullptr; // which mountains are won (Unlock.h); none set: all of them
    int frontRow = FR_RIDE, openAt = 0;
    bool newPlayer = false;
    Career career;
    bool showCareer = false, careerRun = false; // the career screen; an event of it is being ridden
    uint boards0 = ~0u, riders0 = ~0u; // nothing is new before a run has begun
    void setRider(int r) {
        if (!riderOpen(tally, r))
            return;
        rider = r;
        seatRider(r);
    }
    void openChooser() {
        choosing = true;
        statPage = false, statRow = 0;
        piecePage = false, pieceRow = 0;
        seenPieces = pieces;
        seeRider = rider, seeBoard = board, seeRow = 0;
        seeJacket = jacket;
        spun = 0;
    }
    void look(int row, int d) { // the chooser: one along, taken if it has been earned
        deckTurn = 0;
        seeRow = row;
        if (row == 0) {
            seeRider = (seeRider + d + NRIDER) % NRIDER;
            setRider(seeRider);
        } else if (row == 1) {
            seeBoard = (seeBoard + d + NBOARD) % NBOARD;
            if (boardOpen(tally, seeBoard))
                board = seeBoard;
        } else if (row == 2 && seeRider == 0) { // the others wear their own colours
            seeJacket = (seeJacket + d + NJACKET) % NJACKET;
            if (tally.open(seeJacket))
                jacket = seeJacket;
        }
    }
    void lookPiece(int d) { // the wardrobe: one along on its row, taken if it has been earned
        deckTurn = 0;
        int& seen = pieceRow == PC_GRAPHIC ? seenPieces.graphic[board] : seenPieces.v[pieceRow];
        seen = (seen + d + pieceCount(pieceRow)) % pieceCount(pieceRow);
        if (pieceRow == PC_GRAPHIC)
            pieces.graphic[board] = seen;
        else if (pieceOpen(tally, pieceRow, seen))
            pieces.v[pieceRow] = seen;
    }
    // what rider r has on. On the chooser the one being looked at is tried on; the others have kit of their own
    Worn wornNow(int r) const {
        const int b = choosing ? seeBoard : board;
        const Pieces& p = choosing ? seenPieces : pieces;
        const int j = std::clamp(choosing ? seeJacket : jacket, 0, NJACKET - 1);
        const Outfit* own = r ? namedOutfit(RIDERS[r].name) : nullptr;
        Dress d = own ? dressed(*own, RIDERS[r].suit) : dressed(OUTFITS[j], JACKETS[j].suit, p);
        d.graphic = p.graphic[std::clamp(b, 0, NBOARD - 1)];
        return pack(d);
    }
    static Worn wornBy(const char* name, const Suit& suit) { // a rival, or the ghost
        const Outfit* o = namedOutfit(name);
        return pack(dressed(o ? *o : OUTFITS[0], suit));
    }
    int fieldLevel() const { return careerRun ? career.now().level : level; } // a season sets how strong its riders are
    int tock = -1; // checkpoint: the last whole second a tick was sounded for
    bool ticked = false; // and on this step
    // ---- the record book, as much of it as a ride touches
    MountainRecord book; // this mountain's page
    Totals totals;
    Tally tally; // over every mountain
    uint jackets0 = 0; // which jackets were open as the run began
    int falls0 = 0, jacket = 0;
    bool cameHome = false; // the results came up on this tick
    bool showBook = false; // the records screen
    bool showMap = false;  // choosing where to start on a wild mountain
    float mapA = 0;
    // ---- an open mountain (Open.h): what has been found here, ever, a bit each; the window keeps them for each stage
    uint features = 0, secrets = 0;
    bool foundNew = false; // on this tick
    float trapBest = 0;    // the fastest through the speed trap here, m/s
    bool trapNew = false;
    bool foundFeature(int i) const { return (features >> i) & 1u; }
    bool foundSecret(int i) const { return (secrets >> i) & 1u; }
    int featuresFound() const { return countBits(features, std::min<size_t>(32, CO.features.size())); }
    int secretsFound() const { return countBits(secrets, std::min<size_t>(32, CO.secrets.size())); }
    // ---- a descent in stages. The clock, the score and all the rest of the ride go on through the cloud from one to the next
    int from = 0;           // the stage this ride began at, counted from 0: only from the top does it count
    bool joining = false;   // at the foot of a stage, deep in the cloud: the window brings the next one in, then calls arrive()
    std::string place;      // the run, or the part of the mountain, he has come to
    float placeT = 9, placeHeld = 0;
    int placeRun = -1;
    Col placeCol = WHITE;
    float bank() const { // how thick the cloud is
        if (!CO.open || CO.stages < 2 || mode == M_TITLE)
            return 0;
        const float in = CO.goesOn() ? ss(Z_FINISH - 340, Z_FINISH - JOIN_FOOT - 30, sim.p.z) : 0.f,
                    out = CO.stage > 1 ? 1 - ss(JOIN_HEAD + 12, CAMP_Z - 10, sim.p.z) : 0.f;
        return mx(in, out);
    }
    void arrive() {
        const Goals was = goals;
        goalsFor(*W);
        goals.onGoal = was.onGoal;
        goals.begin(sim);
        goals.carry(was);
        field.W = W;
        planLoot(*W);
        loot.begin(event, fieldLevel(), itemsOn);
        reel.reset(); // a clip cannot span two mountains
        playback = replay::Player{};
        sim.cross(W, JOIN_HEAD);
        W->standUp();
        body = sim.cur;
        cam.update(*W, sim, body, .016f, (float)wall, true);
        joining = false;
        acc = 0;
        placeRun = -1;
        name(CO.stageName, WHITE);
    }
    void planLoot(World& w) { // clear of what the goals have put on the snow
        std::vector<V3> taken = goals.letters;
        for (const Snowman& m : goals.men)
            taken.push_back(m.p);
        if (goals.secretKind >= 0)
            taken.push_back(goals.secret);
        loot.plan(w, taken);
    }
    bool useItem(bool back) { return mode == M_RIDE && loot.useMine(sim, field, back); }
    void name(const std::string& n, Col c) {
        place = n;
        placeCol = c;
        placeT = 0;
    }
    Goals made;            // ready beforehand, by whoever built the mountain, and for which
    std::string madeFor;
    void goalsFor(World& w) {
        if (madeFor == CO.book()) {
            goals = made;
            return;
        }
        goals.legs = legsOf(CO); // a descent in stages keeps one list
        goals.plan(w);
        goals.tune(w);
    }
    void look(float dt) { // where he has got to, by name
        placeT += dt;
        if (!CO.open || mode != M_RIDE || sim.phase != RIDE)
            return;
        float d, half;
        int r = W->open.run(sim.p.x, sim.p.z, d, half);
        if (r >= 0 && std::fabs(d) > half + 2)
            r = -1;
        placeHeld = r == placeRun ? 0 : placeHeld + dt;
        if (placeHeld > .5f) { // on it, not just over it
            placeRun = r;
            if (r >= 0)
                name(W->open.ways[(size_t)r].name, UI::gradeCol(W->open.ways[(size_t)r].grade));
            placeHeld = 0;
        }
    }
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
    // ---- lessons
    LessonRun lesson;
    LessonBook lessons;
    int lessonAt = 0;                        // chosen on the title
    bool keysOnly = false;                   // no stick to put weight on
    int lessonAsk = 0;                       // the card was answered: 1 go on, 2 again
    bool lessonEnded = false, askWas = true; // on this tick; jump was held when last looked
    std::string reward;                      // the jacket just earned by them
    bool teaching() const { return event == PLAY_LESSONS && lesson.at >= 0; }
    void menuHome() { // back to the title, whatever was going on
        reel.reset();
        playback = replay::Player{};
        field.clear();
        loot.stop();
        photo.on = false;
        showBook = showMap = joining = false;
        from = 0;
        lesson.at = -1;
        lessonAsk = 0;
        event = PLAY_SCORE;
        sim.play = PLAY_SCORE;
        sim.reset(W);
        body = sim.cur;
        marked = scored = false;
        choosing = showCareer = careerRun = false;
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
        const uint day = hashu((uint)(CO.id.size() * 131 + CO.id[0] * 17 + CO.id.back()) + (uint)SNOWDAY * 7u + (touring() ? 100u + (uint)tour.at : careerRun ? 200u + (uint)(career.season * NSTOPMAX + career.at) : 0u));
        result.clear();
        if (event == PLAY_RACE || event == PLAY_KNOCKOUT)
            result = field.order(sim);
        else if (event == PLAY_SLALOM)
            result = slalomTable(par, ridden(), fieldLevel(), day);
        else if (touring() || (careerRun && event == PLAY_SCORE))
            result = trickTable(par, sim.score, fieldLevel(), day);
        else if (careerRun && event == PLAY_TRIAL)
            result = trialTable(par, ridden(), fieldLevel(), day, career.now().rival);
        else if (careerRun && event == PLAY_CHECKPOINT)
            result = checkpointTable(par, sim.out ? 0 : sim.left, fieldLevel(), day, career.now().rival);
        if (careerRun && (event == PLAY_SCORE || event == PLAY_SLALOM || event == PLAY_TRIAL || event == PLAY_CHECKPOINT)) {
            // everyone has come on by the season; and the season's rival has the better of it on score and slalom too
            const float on = .012f * (float)career.season;
            for (Standing& s : result)
                if (s.who >= 0) {
                    const bool star = s.who == career.now().rival;
                    if (event == PLAY_SCORE)
                        s.time *= (1 + 5 * on) * (star ? 1.1f : 1.f);
                    else if (event == PLAY_CHECKPOINT)
                        s.time += s.time > 0 ? 40 * on : 0;
                    else
                        s.time *= (1 - on) * (star && event == PLAY_SLALOM ? .985f : 1.f);
                }
            std::stable_sort(result.begin(), result.end(), [this](const Standing& a, const Standing& b) { return event == PLAY_SCORE ? a.time > b.time : a.time < b.time; });
        }
        if (touring() && !home) {
            tour.award(result);
            home = true;
        }
        if (careerRun && !home) {
            judgeGoals();
            career.award(result);
            tally.seasons = career.passed;
            home = true;
        }
    }
    void judgeGoals() { // the career event's own goals, before the table moves on
        RunFacts f;
        const auto six = Career::six(result);
        for (size_t i = 0; i < six.size(); i++)
            if (six[i].who < 0)
                f.place = (int)i + 1;
        f.finished = sim.phase == DONE && !sim.out;
        f.falls = sim.crashes;
        f.gates = sim.gatesHit;
        f.of = event == PLAY_SLALOM ? (int)W->poles.size() : NGATE;
        f.putDown = field.downed;
        f.time = ridden();
        f.silverTime = event == PLAY_SLALOM ? par.limit(PLAY_SLALOM, 2) : par.limit(PLAY_TRIAL, 2);
        f.score = sim.score;
        f.silverScore = par.score > 0 ? par.target(2) : 0;
        for (const auto& kv : sim.done) {
            std::string n = kv.first;
            for (char& c : n)
                c = (char)std::tolower((unsigned char)c);
            f.flip |= n.find("flip") != std::string::npos;
            for (const char* t : {"540", "720", "900", "1080", "1260", "1440"})
                f.spin |= n.find(t) != std::string::npos;
        }
        ticks.clear();
        for (int goal : Career::goals(career.stop())) {
            const bool met = goalMet(goal, f);
            ticks.push_back({goal, met});
            if (met)
                earn(Career::goalKey(career.season, career.at, goal));
        }
    }
    // the run is over: put what it did in the book
    void keepRun() {
        totals.runs++;
        rec.fresh = best.fresh = rec.better = false;
        rec.medal = 0;
        if (event == PLAY_PRACTICE || event == PLAY_FREE || from) // from a camp it is only part of the mountain
            return;
        if (event == PLAY_RACE && deep && !touring() && !itemsOn) { // Mad Racing does none of Race's goals
            const uint had = goals.done;
            if (const int g = goals.raced(field.place, level); g >= 0) {
                goalWon = g;
                tell(goals.list[(size_t)g].text, "Goal done");
                tally.goals += countBits(goals.done & ~had);
                tally.stars += goals.all();
            }
        }
        int won = 0;
        if (event == PLAY_TRIAL || event == PLAY_SLALOM) {
            float& was = event == PLAY_TRIAL ? rec.trial : rec.slalom;
            const float t = ridden();
            rec.wasTime = was;
            won = par.medal(event, t, 0);
            if (was <= 0 || t < was) {
                was = t;
                rec.fresh = true;
                if (CO.stages < 2)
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
            if (!rec.knock || place < rec.knock || (place == rec.knock && fieldLevel() + 1 > rec.knockLevel)) {
                rec.fresh = !rec.knock || place < rec.knock;
                rec.knock = place, rec.knockLevel = fieldLevel() + 1;
                rec.better = true;
            }
        } else if (event == PLAY_RACE) {
            const int place = field.place;
            won = place <= 3 && !itemsOn ? place : 0; // nor its medals
            rec.wasTime = rec.raceTime;
            // a better place, or the same one against stronger riders
            if (!rec.race || place < rec.race || (place == rec.race && fieldLevel() + 1 > rec.raceLevel))
                rec.race = place, rec.raceLevel = fieldLevel() + 1, rec.better = true;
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
        rec.better |= rec.fresh;
        if (rec.better)
            rec.kit = kitCode(rider, board, statted);
        int& held = book.medal[event];
        if (won && (!held || won < held)) {
            tally.golds += (won == 1) - (held == 1);
            tally.silvers += (won == 2) - (held == 2);
            tally.bronzes += (won == 3) - (held == 3);
            held = rec.medal = won;
            earn("medal_" + CO.id + "_" + std::to_string(event));
        }
        if (!(itemsOn && event == PLAY_RACE))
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
        m.mad = mad;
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
        m.rider = rider, m.board = board;
        m.points = stats.unspent(rider);
        m.lesson = lessonAt;
        std::copy(lessons.stars, lessons.stars + NLESSON, m.lessonStars);
        static const char* const HOUR[4] = {"Daylight", "Golden hour", "Dusk", "Moonlight"};
        m.weather = WEATHER_TURN > 0 ? "Clearing" : WEATHER_TURN < 0 ? "Closing in" : WEATHER_NAMES[WEATHER];
        m.weatherNote = WEATHER_TURN > 0 ? "A storm that blows itself out" : WEATHER_TURN < 0 ? "Clear at the top, wild at the bottom" : WEATHER_NOTES[WEATHER];
        m.hour = HOUR[std::clamp(CO.light, 0, 3)];
        m.hourNote = CO.asMade < 0 || CO.light == CO.asMade ? "As this mountain was made" : "";
        if (play == PLAY_SCORE || play == PLAY_PRACTICE || play == PLAY_FREE) {
            m.goals = "Goals " + std::to_string(goals.doneCount()) + " of " + std::to_string(goals.total());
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
                m.event = "Event " + std::to_string(tour.at + 1) + " of " + std::to_string(NTOUR) + ":  " + eventName(t.play, t.course) + ", " + where(t) + ", " + SNOW_NAMES[t.snow];
            }
            for (int i = 0; i < NTOUR; i++) {
                Row r;
                r.place = std::to_string(i + 1);
                r.name = eventName(TOUR[i].play, TOUR[i].course) + ", " + where(TOUR[i]);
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
        if (!m.best.empty()) // and on what it was done
            if (const std::string on = kitNote(rec.kit); !on.empty())
                m.bestNote += (m.bestNote.empty() ? "" : ", ") + on;
    }
    // what an event is called in a list: a race goes by its sponsor's name for it, the rest by their mode
    static std::string eventName(int play, const std::string& course) { return play == PLAY_RACE ? std::string(raceName(course)) : std::string(PLAY_NAMES[play]); }
    std::string courseName(const std::string& id) const { // as the results screen names it
        for (const Course& c : gCourses)
            if (c.id == id)
                return c.name;
        return id;
    }
    static std::vector<int> openCourses() { // ridden anywhere: the front page has a row for them
        std::vector<int> v;
        for (int i = 0; i < shownCourses(); i++)
            if (gCourses[(size_t)i].open)
                v.push_back(i);
        return v;
    }
    void describeFront(FrontView& v) const {
        v = FrontView();
        v.row = frontRow;
        Menu m;
        describe(m);
        const Career& c = career;
        v.line[FR_CAREER] = c.over() ? std::string(c.now().name) + " is finished"
                                     : "Season " + std::to_string(c.season + 1) + ", " + c.now().name + ".  Next: event " + std::to_string(c.at + 1) + ", " +
                                           eventName(c.stop().play, c.stop().course) + " at " + courseName(c.stop().course);
        v.line[FR_RIDE] = modeName(std::clamp(play, 0, NPLAY - 1)) + ", " + CO.name + ", " + m.snow + ", " + m.hour + ", " + m.weather;
        if (const auto open = openCourses(); !open.empty()) {
            const Course& c = gCourses[(size_t)open[(size_t)openAt % open.size()]];
            v.open = c.name;
            v.openMore = open.size() > 1;
            v.line[FR_OPEN] = v.open;
            if (unlocks && !unlocks->open(c.id)) {
                v.openLocked = true;
                v.line[FR_OPEN] = c.name + ", locked: " + prizeText(prizeState(tally, career), *mapPrize(c.id));
            } else if (unlocks && unlocks->fresh.count(c.id))
                v.line[FR_OPEN] = c.name + "   NEW";
        }
        v.line[FR_LESSONS] = newPlayer ? "New here? Start with this" : std::to_string(lessons.done()) + " of " + std::to_string((int)NLESSON) + " passed";
        v.line[FR_TOUR] = tour.over() ? "Finished. See how it came out, or ride it again"
                          : tour.at   ? "Event " + std::to_string(tour.at + 1) + " of " + std::to_string(NTOUR)
                                      : "Eight events, one table. Beat the same five rivals";
        v.line[FR_KIT] = std::string(RIDERS[rider].name) + " on the " + BOARDS[board].name;
        if (const int n = stats.unspent(rider))
            v.points = UI::statPoints(n) + " to spend";
        v.line[FR_RECORDS] = tally.medals() ? std::to_string(tally.golds) + " gold, " + std::to_string(tally.silvers) + " silver, " + std::to_string(tally.bronzes) + " bronze"
                                            : std::string("Bests and medals");
    }
    void describeKit(KitView& v) const {
        v.rider = seeRider, v.board = seeBoard, v.row = seeRow;
        v.ridden = rider, v.strapped = board;
        v.tally = tally;
        v.jacket = seeJacket;
        v.piecePage = piecePage, v.pieceRow = pieceRow;
        v.pieces = seenPieces;
        v.statPage = statPage;
        v.statRow = statRow;
        for (int i = 0; i < NSTAT; i++)
            v.step[i] = stats.step[rider][i];
        v.points = stats.unspent(rider);
        v.careerOnly = statsCareerOnly;
    }
    void describeCareer(CareerView& v) const {
        v = CareerView();
        const Career& c = career;
        const Season& s = c.now();
        v.title = s.name;
        v.note = s.note;
        v.kicker = "Career, season " + std::to_string(c.season + 1) + " of " + std::to_string(NSEASON);
        v.strength = LEVEL_NAMES[s.level];
        const bool stood = Career::stands(rider, c.season);
        v.rival = c.rivalName();
        const float* h = PEOPLE[s.rival].hud;
        v.rivalDot = Col{h[0], h[1], h[2]};
        const int card = cardOf(s.rival);
        v.rivalLine = card >= 0 ? std::string(RIDERS[card].country) + ". " + RIDERS[card].line : PEOPLE[s.rival].country;
        v.said = c.over() ? c.after(rider) : c.at == 0 ? c.before(rider) : c.after(rider);
        v.ahead = c.at > 0 && !c.over() ? std::string(c.before(rider)) : c.at == 0 && !stood ? std::string(s.stops[0].before) : "";
        for (int i = 0; i < c.events(); i++) {
            const CareerStop& e = s.stops[(size_t)i];
            Row r;
            r.place = std::to_string(i + 1);
            r.name = eventName(e.play, e.course) + ", " + courseName(e.course) + (e.snow ? std::string(", ") + SNOW_NAMES[e.snow] : "");
            r.value = i < c.at ? (c.place[i] ? ordinal(c.place[i]) : "Ridden") : i == c.at ? "Next" : "";
            r.me = i == c.at;
            v.events.push_back(r);
        }
        const auto t = c.table();
        for (size_t i = 0; i < t.size(); i++)
            v.table.push_back(standing((int)i + 1, t[i], std::to_string(c.pts[t[i] + 1]), ""));
        v.back = !c.over() && c.at > 0 ? false : c.season > 0;
        v.on = !c.over() && c.at > 0 ? false : c.season < c.open();
        if (c.over()) {
            const bool ok = c.finish() <= 3;
            v.result = "Season finished. You came " + ordinal(c.finish()) + (ok ? (c.season + 1 < NSEASON ? "" : ". The career is yours") : ". Third or better passes");
            v.go = !ok ? "Ride the season again" : c.season + 1 < NSEASON ? std::string("Start ") + SEASONS[c.season + 1].name : "Ride it again";
        } else {
            v.result = c.at == 0 ? "Finish third or better on points to pass" : "On points you are " + ordinal(c.finish());
            v.go = c.at == 0 ? "Start the season" : "Ride event " + std::to_string(c.at + 1);
        }
        if (c.best[c.season])
            v.result += "   ·   Best finish " + ordinal(c.best[c.season]);
        if (!c.over())
            for (int goal : Career::goals(c.stop()))
                v.goals.push_back({CAREER_GOALS[goal], stats.has(Career::goalKey(c.season, c.at, goal))});
        v.points = stats.unspent(rider);
    }
    const std::vector<std::pair<std::string, std::string>>* courseNames = nullptr;
    void fill(Board& b) const { // the results screen
        b = Board();
        b.more = true;
        b.next = touring() ? (tour.over() ? "Tour results" : "Next event") : careerRun ? "Career" : "Ride again";
        b.kicker = (itemsOn ? std::string("Mad Racing") : eventName(event, CO.id)) + ", " + CO.name;
        b.race = event == PLAY_RACE && !itemsOn ? titleSponsor(CO.id) : -1;
        if (careerRun)
            b.kicker = std::string(career.now().name) + ", event " + std::to_string(career.at) + " of " + std::to_string(career.events()) + "   ·   " + b.kicker;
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
        if (!touring()) { // what this run got done
            auto gain = [&](const std::string& t, Col c) { b.gained.push_back({t, c}); };
            for (size_t i = 0; i < goals.list.size(); i++)
                if (((goals.done & ~goals.doneAtStart) >> i) & 1u)
                    gain("Done: " + goals.list[i].text, MINT);
            static const char* const WHAT[5] = {"Snowmen", "Rails", "Drops", "Kickers", "Flags"};
            const GoalKind KIND[5] = {GOAL_SNOWMEN, GOAL_RAILS, GOAL_DROPS, GOAL_KICKERS, GOAL_FLAGS};
            for (int k = 0; k < 5; k++)
                if (const int g = goals.find(KIND[k]); goals.added[k] && g >= 0 && !((goals.done >> g) & 1u))
                    gain(std::string(WHAT[k]) + " +" + std::to_string(goals.added[k]) + ",  now " + goals.count(g), WHITE);
            if (const int g = goals.find(GOAL_RIVALS); goals.floored && g >= 0 && !((goals.done >> g) & 1u))
                gain("Rivals down +" + std::to_string(goals.floored) + ",  now " + goals.count(g), WHITE);
            if (goaling() && !goals.list.empty())
                gain(std::to_string(goals.doneCount()) + " of " + std::to_string(goals.total()) + " done on this mountain", ICE);
        }
        std::vector<std::pair<std::string, Col>> own; // what the run itself has to say stays under the medal
        if (careerRun)
            own.swap(b.lines);
        if (careerRun) { // the rival has a word, ahead of everything else there is to say
            b.lines.insert(b.lines.begin(), {std::string(career.rivalName()) + ": " + career.after(rider), WARM});
            if (career.over() && career.finish() <= 3)
                b.lines.insert(b.lines.begin() + 1, {career.season + 1 < NSEASON ? std::string("Season passed. ") + SEASONS[career.season + 1].name + " is open" : "All three seasons passed", MINT});
        }
        {
            std::string got;
            auto add = [&](const std::string& t) { got += (got.empty() ? "" : "   ·   ") + t; };
            for (int i = 0; i < NBOARD; i++)
                if (((boardsOpen(tally) & ~boards0) >> i) & 1u)
                    add(std::string("New board: ") + BOARDS[i].name);
            for (int i = 0; i < NRIDER; i++)
                if (((ridersOpen(tally) & ~riders0) >> i) & 1u)
                    add(std::string("New rider: ") + RIDERS[i].name);
            for (int j = 0; j < NJACKET; j++)
                if (((jacketsOpen() & ~jackets0) >> j) & 1u) {
                    add(std::string("New jacket: ") + JACKETS[j].name);
                    break;
                }
            if (gained)
                add("+" + std::to_string(gained) + (gained == 1 ? " stat point" : " stat points") + ": spend under Rider and board");
            if (!ticks.empty()) {
                std::string done, left;
                for (const auto& t : ticks) {
                    std::string& to = t.second ? done : left;
                    to += (to.empty() ? "" : ", ") + std::string(CAREER_GOALS[t.first]);
                }
                b.lines.insert(b.lines.begin() + (b.lines.empty() ? 0 : 1), {(done.empty() ? "" : "Done: " + done + (left.empty() ? "" : "   ·   ")) + (left.empty() ? "" : "Missed: " + left), ICE});
            }
            if (!got.empty()) // near the top: only four lines are drawn
                b.lines.insert(b.lines.begin() + (b.lines.empty() ? 0 : 1), {got, WARM});
        }
        if (careerRun) {
            b.aside = std::move(b.lines);
            b.lines = std::move(own);
        }
        if (careerRun) { // only the six who score, whatever the event
            if (!result.empty()) {
                b.rowsTitle = "Result";
                const auto six = Career::six(result);
                for (size_t i = 0; i < six.size(); i++) {
                    const Standing& s = six[i];
                    const std::string v = event == PLAY_SCORE ? Sim::commas((long)s.time)
                                          : event == PLAY_CHECKPOINT ? (s.time > 0 ? secsLeft(s.time) : "Out of time")
                                          : s.outGate ? "Out at gate " + std::to_string(s.outGate) : clockOf(s.time);
                    b.rows.push_back(standing((int)i + 1, s.who, v, std::to_string(TOUR_POINTS[i]) + " pts"));
                }
            }
        } else if (!result.empty() && event == PLAY_KNOCKOUT) { // six of sixteen: the winner and those round the player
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
        if (CO.open)
            fact(CO.wild() ? "Ridden" : "Off piste", metres(sim.offPiste));
        else if (event != PLAY_SLALOM && NGATE && event != PLAY_FREE)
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
        if (careerRun) {
            b.tourTitle = career.over() ? "Season's end" : "Season standings";
            const auto t = career.table();
            for (size_t i = 0; i < t.size(); i++)
                b.tour.push_back(standing((int)i + 1, t[i], std::to_string(career.pts[t[i] + 1]), ""));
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
    bool letterWon = false;
    bool wordWon = false; // the last letter, this frame: the bonus has just been paid
    bool marks = true;              // markers over the rails still to grind: off with the tips
    std::string news, newsUnder;    // the latest thing that got further, and its age
    float newsAge = 9;
    std::vector<Puff> burst;        // the powder off a smashed snowman
    bool jolt = false;              // and the knock it gives the lens
    void tell(const std::string& a, const std::string& b) {
        news = a, newsUnder = b, newsAge = 0;
    }
    // ridden into: he bursts, it costs a little speed, and it is worth something once
    void smash(int man) {
        const Snowman& m = goals.men[(size_t)man];
        goals.burst(man, headOf(sim.dir) * sim.spd);
        sim.spd *= .93f;
        sim.score += 500;
        sim.pulse.hit = true;
        sim.pulse.knock = KNOCK_SNOWMAN;
        sim.pulse.landing = mx(sim.pulse.landing, .5f);
        jolt = true;
        tally.snowmen++;
        uint h = m.seed;
        auto r = [&] { return u01(h = hashu(h + 1)); };
        const V3 on = headOf(sim.dir) * sim.spd;
        for (int i = 0; i < 170; i++) { // a thick cloud where he stood, and spray thrown on past the board
            const V3 off = v3(r() - .5f, r(), r() - .5f);
            const bool cloud = i < 60;
            const V3 v = on * (cloud ? .25f + .3f * r() : .6f + .7f * r()) + v3(off.x * (cloud ? 5.f : 9.f), 1 + (cloud ? 3.f : 6.f) * r(), off.z * (cloud ? 5.f : 9.f));
            burst.push_back({m.p + off * .8f + UP * .2f, v, cloud ? .30f + .45f * r() : .06f + .14f * r(), cloud ? .95f : 1.f, 6.28f * r(), 0,
                             (cloud ? .8f : .5f) + .8f * r()});
        }
    }
    // the powder settles, the pieces fly, and the letters and markers are shown or not
    void things(float dt) {
        goals.viewer = sim.p; // the letters turn to face him
        size_t k = 0;
        for (auto& p : burst) {
            p.age += dt;
            p.v = p.v * std::exp(-2.6f * dt) - UP * (2.5f * dt);
            p.p = p.p + p.v * dt;
            p.r += .35f * dt;
            if (p.age < p.life)
                burst[k++] = p;
        }
        burst.resize(k);
        const bool title = mode == M_TITLE;
        const bool spell = title ? play == PLAY_SCORE || play == PLAY_PRACTICE || play == PLAY_FREE : goaling();
        if (W)
            goals.show(*W, dt, spell, marks && !title && goaling());
    }
    Photo photo;
    bool goaling() const { return !touring() && (event == PLAY_SCORE || event == PLAY_PRACTICE || event == PLAY_FREE); }
    void boot(World* w) {
        W = w;
        goalsFor(*w);
        planLoot(*w);
        loot.stop();
        goals.onGoal = [this](const std::string& k) { payGoal(k); };
        burst.clear();
        newsAge = 9;
        photo.on = false;
        sim.reset(w);
        body = sim.cur;
        cam.update(*W, sim, body, .016f, 0, true);
    }
    void go(bool snap) {
        tock = -1;
        reel.reset();
        playback = replay::Player{};
        const int next = touring() || careerRun ? event : canPlay(play, *W) ? play : PLAY_SCORE;
        statted = stats.any(rider) && (careerRun || !statsCareerOnly);
        sim.kit = makeKit(rider, board, statted ? stats.step[rider] : nullptr); // before the reset, which reads the snow under it
        field.grow = careerRun ? .06f * (float)career.season : 0; // they come on as the player's own stats do
        gained = 0;
        ticks.clear();
        field.star = careerRun ? career.now().rival : -1;
        if (sim.phase != READY || sim.play != next || next != PLAY_SCORE || sim.deep != deep) {
            const bool same = sim.phase == READY && next != PLAY_SLALOM;
            sim.play = event = next;
            sim.deep = sim.meets = deep;
            sim.reset(W);
            if (!same)
                open = 0;
            snap |= !same;
        }
        event = next;
        playback.play = next;
        field.begin(W, sim, next, fieldLevel(), &par);
        if (const bool wild = mad && next == PLAY_RACE && !careerRun && !touring(); wild != itemsOn) {
            itemsOn = wild;
            if (bests)
                bests();
        }
        loot.begin(next, fieldLevel(), itemsOn);
        ghost.begin();
        goals.begin(sim, goaling(), field.floored);
        newsAge = 9;
        burst.clear();
        result.clear();
        rec.fresh = false;
        rec.medal = 0;
        marked = home = showBook = false;
        jackets0 = jacketsOpen();
        boards0 = boardsOpen(tally), riders0 = ridersOpen(tally);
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
        joining = false;
        placeRun = -1;
        placeHeld = 0;
        placeT = 9;
        if (CO.wild() && W->life) {
            W->life->setDownAt = from ? -1 : -2;
            W->life->setDown = sim.p;
            if (CO.stages > 1)
                name(CO.stageName, WHITE);
        }
        lesson.at = -1;
        lessonAsk = 0;
        lessonEnded = false;
        reward.clear();
        if (next == PLAY_LESSONS) {
            lesson.start(lessonAt, keysOnly, sim, field);
            body = sim.cur;
            cam.update(*W, sim, body, .016f, (float)wall, true);
        }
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
        } else if (a == A_RETURN && teaching()) {
            if (mode == M_RIDE)
                restart();
        } else if (a == A_RESTART) {
            if (mode != M_TITLE && !home) // a tour event counts once
                restart();
        } else if (a == A_MUTE)
            muted = !muted;
        else if (a == A_MENU) {
            if (mode == M_PAUSE || mode == M_RESULTS)
                menuHome();
        } else if (a == A_ITEM)
            useItem(in.lean < -.5f || in.brake > .5f);
        else if (a == A_MARK)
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
            if (a == A_PLAY0 + PLAY_RACE)
                mad = false;
        }
        else if (a == A_MAD && mode == M_TITLE && canPlay(PLAY_RACE, *W)) {
            play = PLAY_RACE;
            mad = true;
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
        foundNew = trapNew = false;
        if (joining) // held until the ground below is there
            acc = -dt;
        beep = goalWon = manWon = -1;
        letterWon = wordWon = false;
        lessonEnded = false;
        ticked = false;
        cameHome = false;
        heard = Pulse();
        modeT += dt;
        open = mn(1, open + dt * 2.4f);
        if (mode != M_PAUSE) {
            const float k = mode == M_RIDE ? sim.timeK() : 1.f; // Focus: the whole world slows, the steps stay as they are
            wall += dt * k;
            acc += dt * k;
            while (acc >= Sim::DT) {
                const size_t stamps = sim.stamps.size();
                const int respawns = sim.respawns;
                if (teaching() && lesson.state != LessonRun::GOING) { // the card is up: he pulls up, and jump answers it
                    if (raw.jump && !askWas && lesson.over > .5f)
                        lessonAsk = lesson.state == LessonRun::PASSED ? 1 : 2;
                    askWas = raw.jump;
                    in = Input();
                    in.brake = 1;
                } else
                    askWas = true;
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
                if (loot.on && mode != M_TITLE)
                    loot.step(sim, field, Sim::DT);
                if (teaching() && mode == M_RIDE) {
                    if (!field.r.empty())
                        field.step(sim, Sim::DT);
                    const LessonRun::State was = lesson.state;
                    lesson.step(sim, in, field);
                    if (lesson.relight && sim.tumbleT <= 0)
                        lesson.relight = false, sim.aurora = lesson.lesson().secs, sim.glowM = 1;
                    lessonEnded |= lesson.state != was;
                }
                if (event == PLAY_TRIAL || event == PLAY_SLALOM)
                    ghost.record(sim);
                if (deep && mode == M_RIDE && !touring()) {
                    const uint had = goals.done, spelled = goals.spelled;
                    const int won = goals.step(sim, field.floored);
                    letterWon |= goals.spelled != spelled;
                    goals.payWord(sim);
                    if (goals.wordNow) {
                        wordWon = true;
                    }
                    if (goals.smashed >= 0) {
                        manWon = goals.smashed;
                        smash(manWon);
                    }
                    if (won >= 0) {
                        goalWon = won;
                        tell(goals.list[(size_t)won].text, "Goal done");
                        tally.goals += countBits(goals.done & ~had);
                        tally.stars += goals.all();
                    } else if (!goals.news.empty() && (goals.spelled == spelled || goals.smashed >= 0)) // a letter says itself, in big
                        tell(goals.news, goals.smashed >= 0 ? "+500" : "");
                }
                if (CO.open && mode == M_RIDE && sim.phase == RIDE) {
                    if (sim.trapNow > 0) {
                        auto told = [&](float v) { return std::to_string((int)std::lround(v * (mph ? 2.236936f : 3.6f))) + (mph ? " mph" : " km/h"); };
                        const bool better = sim.trapNow > trapBest;
                        sim.say("Speed trap: " + told(sim.trapNow), trapBest <= 0 ? "" : better ? "Your fastest" : "Best " + told(trapBest), better ? 1 : 0);
                        if (better)
                            trapBest = sim.trapNow, trapNew = true;
                    }
                    if (sim.featureNow >= 0 && !foundFeature(sim.featureNow)) {
                        features |= 1u << sim.featureNow;
                        foundNew = true;
                        if (sim.leapt > 0)
                            sim.say(sim.call.a, "First time", 1);
                        else
                        sim.say("First tracks: " + CO.features[(size_t)sim.featureNow].name, sim.call.b, 1);
                    }
                    if (sim.secretNow >= 0 && !foundSecret(sim.secretNow)) {
                        secrets |= 1u << sim.secretNow;
                        foundNew = true;
                        sim.say("Hidden cairn found", std::to_string(secretsFound()) + " of " + std::to_string(CO.secrets.size()), 1);
                    }
                    if (CO.goesOn() && sim.p.z > Z_FINISH - JOIN_FOOT) {
                        joining = true;
                        acc = 0;
                    }
                }
                if (mode == M_RIDE) { // all told
                    if (sim.phase == RIDE)
                        totals.metres += sim.spd * Sim::DT;
                    totals.falls += std::max(0, sim.crashes - falls0);
                    falls0 = sim.crashes;
                    totals.air = mx(totals.air, sim.longestAir);
                    totals.specials |= sim.specials;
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
            if (jolt)
                cam.shake = 2.4f, jolt = false;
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
        if (mode != M_PAUSE)
            newsAge += dt;
        things(mode == M_PAUSE ? 0 : dt);
        auto to = [&](float& a, bool on, float k) { a += ((on ? 1.f : 0.f) - a) * (1 - std::exp(-k * dt)); };
        to(titleA, mode == M_TITLE, 11);
        to(hudA, mode == M_RIDE, 5);
        to(pauseA, mode == M_PAUSE, 14);
        to(resA, mode == M_RESULTS, 5);
        to(optA, options, 14);
        to(bookA, showBook, 14);
        to(mapA, showMap, 14);
        look(dt);
        to(chooseA, choosing, 14);
        to(careerA, showCareer, 14);
        if (choosing)
            spun += dt * .9f;
        deckTurn = deckShown() ? deckTurn + dt * .9f : 0;
        return done;
    }
    double simT() const { return sim.time - (1 - alpha) * Sim::DT; }
    float fade() const { return ss(0, 1, open) * (1 - .92f * ss(0, 1, sim.fade)); }
    void draw(UI& ui, int w, int h, float mx_, float my_) {
        if (gPadShown)
            ui.pad = &xbox;
        ui.begin(w, h, mx_, my_);
        if (const float k = ss(.72f, .98f, bank()); k > .01f) // the last of the way in, and the first of the way out, there is nothing but white
            ui.quad(0, 0, ui.W, 900, Col{.80f, .86f, .93f}, k, 0);
        ui.placeA = ss(0, .25f, placeT) * (1 - ss(2.6f, 3.4f, placeT));
        ui.place = place;
        ui.placeCol = placeCol;
        ui.map.herePanel = -1;
        for (size_t i = 0; CO.open && i < ui.map.panels.size(); i++)
            if (auto& p = ui.map.panels[i]; p.id == CO.id) {
                ui.map.herePanel = (int)i;
                ui.map.hereX = sim.p.x, ui.map.hereZ = sim.p.z;
                p.found = features, p.dug = secrets;
            }
        ui.finds.clear();
        if (CO.open) {
            int got = 0, of = 0;
            for (auto& p : ui.map.panels)
                got += countBits(p.found, std::min<size_t>(32, p.features.size())) + countBits(p.dug, std::min<size_t>(32, p.secrets.size())), of += (int)(p.features.size() + p.secrets.size());
            if (of)
                ui.finds = "Found " + std::to_string(got) + " of " + std::to_string(of) + " places and cairns";
        }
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
        const bool listed = mode == M_TITLE ? showMap || play == PLAY_SCORE || play == PLAY_PRACTICE || play == PLAY_FREE : goaling();
        for (size_t i = 0; listed && i < goals.list.size(); i++)
            ui.goals.push_back({goals.list[i].text, goals.count((int)i), ((goals.done >> i) & 1u) != 0});
        ui.mastered = goals.all();
        ui.frost = !touring() ? goals.lettersWere | goals.spelled << goals.letterFirst : 0; // the letters stand on every run but a tour's
        ui.frostBonus = goaling() ? Goals::WORD_BONUS : 0; // where the score does not count it is a full boost instead
        ui.news = news, ui.newsUnder = newsUnder, ui.newsAge = newsAge;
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
        const float screen = mx(mx(bookA, mapA), mx(chooseA, careerA)); // the title makes way for its own screens
        if (const float tape = mx(mx(titleA, pauseA), mx(resA, optA)); tape > .01f)
            ui.menuTape(tape);
        auto slid = [&](float a, auto screenOf) { // each screen snaps in from the side
            const size_t first = ui.out.q.size();
            screenOf();
            ui.slide(first, a);
        };
        if (!cover && titleA * under * (1 - screen) > .01f)
            slid(titleA * under * (1 - screen), [&] {
                if (front) {
                    FrontView v;
                    describeFront(v);
                    drawFront(ui, v, titleA * under * (1 - screen), mode == M_TITLE ? modeT : 9);
                } else
                    describe(ui.menu), ui.title(titleA * under * (1 - screen), mode == M_TITLE ? modeT : 9);
            });
        if (chooseA * titleA > .01f)
            slid(chooseA * titleA, [&] { describeKit(ui.kit), ui.chooser(chooseA * titleA); });
        if (careerA * titleA > .01f)
            slid(careerA * titleA, [&] { describeCareer(ui.career), ui.careerScreen(careerA * titleA); });
        if (!cover && mapA > .01f && titleA * under > .01f)
            slid(mapA * titleA * under, [&] { ui.mapChooser(mapA * titleA * under); });
        if (bookA > .01f && titleA > .01f)
            slid(bookA * titleA, [&] { ui.records(bookA * titleA); });
        ui.madRide = itemsOn;
        ui.madArt = [&ui](float x, float y, float a) { drawMadArt(ui, x, y, a); };
        ui.itemHeld = loot.on && loot.h[0].item ? items::NAMES[loot.h[0].item] : "";
        ui.itemHow = loot.on ? items::HOW[loot.h[0].item] : "";
        if (showHUD && hudA > .01f) {
            ui.hud(sim, field, event == PLAY_TRIAL || event == PLAY_SLALOM ? &ghost : nullptr, hudA, cam.out, marked);
            if (loot.on && mode == M_RIDE)
                drawItems(ui, loot, sim, hudA, (float)wall);
        }
        if (teaching() && hudA > .01f) // whatever the HUD setting: a lesson is its words
            ui.lessonHud(lesson, sim, lessons.stars[lesson.at], reward, hudA);
        if (resA * under > .01f)
            fill(ui.board), ui.results(resA * under, mode == M_RESULTS ? modeT : 9);
        if (pauseA * under > .01f)
            slid(pauseA * under, [&] { ui.pause(pauseA * under); });
        if (reel.best && (mode == M_PAUSE || mode == M_RESULTS) && !options)
            ui.clipActions(mode == M_PAUSE ? pauseA : resA * ss(.8f, 1.2f, modeT), mode == M_PAUSE);
        if (optA > .01f)
            ui.options(optA);
    }
    void render(Renderer& r, MTLCommandBuffer cb, MTLTexture target, const UIBatch& ui) {
        const int who = choosing ? seeRider : rider;
        r.worn = wornNow(who);
        r.suit = r.worn.suit;
        r.board = choosing ? seeBoard : board;
        r.deck = deckShown();
        if (W->life)
            W->life->bare = choosing && mode == M_TITLE;
        r.size = RIDERS[who].size;
        if (mode == M_REPLAY)
            playback.draw(r, cb, target, ui);
        else {
            for (auto& q : field.r)
                if (!q.out || q.s.doneT < Field::GONE) // one knocked out turns faint as he leaves, then is gone
                    {
                    const int card = cardOf(q.who); // the knockout's own ten ride the plain board
                    const Worn k = wornBy(PEOPLE[q.who].name, PEOPLE[q.who].suit);
                    r.guests.push_back({q.body, k.suit, q.out && q.s.doneT > Field::GONE * .5f, q.who, card < 0 ? 0 : RIDERS[card].board, card < 0 ? 1.f : RIDERS[card].size, k});
                }
            r.puffs = field.puffs;
            r.puffs.insert(r.puffs.end(), burst.begin(), burst.end());
            r.puffs.insert(r.puffs.begin(), loot.puffs.begin(), loot.puffs.end()); // first, so a crowd's snow cannot crowd them out
            r.bank = bank();
            Body g;
            if ((event == PLAY_TRIAL || event == PLAY_SLALOM) && sim.phase == RIDE && ghost.at(sim.clock - (1 - alpha) * Sim::DT, g) && len(g.p - body.p) > 1.2f)
            {
                    const Worn k = wornBy("Ghost", PEOPLE[0].suit);
                    r.guests.push_back({g, k.suit, true, NRIVAL, 0, 1.f, k});
                }
            Body shown = body;
            Cam view = photo.on && mode == M_PAUSE ? photo.cam() : cam.out;
            if (loot.on) { // pick-ups, and whoever has skidded on oil goes right round
                std::vector<items::Seen> riders{{0, body.p, body.yaw}};
                for (auto& q : field.r)
                    if (!q.out)
                        riders.push_back({1 + q.who, q.body.p, q.body.yaw});
                items::pose(loot, wall, view.p, riders, lootAt);
                r.extra = lootAt.inst, r.extraGlow = lootAt.glow;
                shown.yaw += loot.spin(0);
                for (auto& q : r.guests)
                    q.body.yaw += loot.spin(1 + q.who);
            }
            if (choosing && mode == M_TITLE) { // the figure turns in front of a lens brought down the hill to face him
                shown.yaw += deckShown() ? deckTurn - .42f * std::sin(2 * deckTurn) : spun;
                // the wardrobe brings the lens in on the piece in hand
                static const float UPTO[NPIECE] = {1.0f, .55f, 1.36f, 1.36f, .06f, .85f, 1.0f, 1.05f, .85f, .85f},
                                   WIDE[NPIECE] = {.34f, .36f, .19f, .15f, .23f, .42f, .36f, .34f, .52f, .52f};
                const bool close = piecePage && !deckShown();
                const float upTo = sheetLens > 0 ? sheetUp : close ? UPTO[pieceRow] : .85f, wide = sheetLens > 0 ? sheetLens : close ? WIDE[pieceRow] : .52f;
                const V3 ahead = headOf(sim.cur.yaw), at = shown.p + UP * upTo;
                view.p = at + ahead * 4.6f + UP * .55f;
                view.p.y = mx(view.p.y, W->H(view.p.x, view.p.z) + .5f);
                view.f = norm(at - view.p);
                view.r = norm(cross(UP, view.f));
                view.u = cross(view.f, view.r);
                view.tanH = wide;
                view.f = norm(view.f - view.r * (sheetLens > 0 ? 0.f : .22f * wide / .52f)); // he stands right of the middle, clear of the lettering
                view.r = norm(cross(UP, view.f));
                view.u = cross(view.f, view.r);
            }
            r.frame(cb, target, sim, shown, view, simT(), wall, fade(), ui);
        }
    }
};

// ================================================================ handing frames to the GPU
static int gTier = -1, gRideSeconds = 0, gDlss = -1, gGenerate = -1; // the tier adapts unless one is asked for
static std::string gCourse;
static int gPlay = -1, gSnow = -1; // a mode and a condition from the command line
static bool gHidden = false; // --hidden, with --ride-bench: the real window and swapchain, never shown, never in front, deaf to keys and mouse
static bool gFilmBench = false; // --film-bench: the intro film once in a hidden window, its frames timed. Nothing written
static std::vector<std::pair<double, int>> gFilmFrames; // when each was handed over, and in which shot
static bool gNoUpdate = false; // any test, proof, hidden or measured run: GitHub is never asked
static bool gWalk = false; // --hidden-menu: the menus walked through by script (App::walk). Nothing of the player's is written
static int gWindow = 0;      // --window N: the picture's width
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
    for (Course& c : gCourses) // a stage whose sequel is not here ends in a finish like any other
        if (c.goesOn() && !std::any_of(gCourses.begin(), gCourses.end(), [&](const Course& q) { return q.id == c.nextId; }))
            c.nextId.clear();
    static const auto rank = [](const Course& c) { return (c.hidden ? 100 : 0) + (c.mode == MODE_RACE ? 0 : 4) + (c.level == "Easy" ? 0 : c.level == "Medium" ? 1 : c.level == "Hard" ? 2 : 3); };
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
static int shownCourses() { // the lower stages of a long descent come last, and are not chosen by name
    return (int)std::count_if(gCourses.begin(), gCourses.end(), [](const Course& c) { return !c.hidden; });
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
// the sponsors: their names and artwork sound, each mountain's own always the same, and nothing of theirs in anybody's way
static void advertsTest(const World& W) {
    bool named = AD_POSTER + NSPONSOR <= NAD;
    std::set<std::string> races;
    for (const Sponsor& p : SPONSORS)
        named &= p.name && *p.name && p.line && *p.line && p.race && *p.race && races.insert(p.race).second;
    check(named, "sponsors", "%d firms, %zu races, artwork codes to %d of %d", (int)NSPONSOR, races.size(), AD_POSTER + NSPONSOR - 1, (int)NAD);
    static const char* const OURS[] = {"halden",     "bruson",    "amberwood",   "saasblue",     "moonpipe",   "grindelwald", "skyhook",     "zermatt",      "scrapyard",
                                       "lantern",    "ladole",    "saasblack",   "gulch",        "larkface",   "longfall",    "longfall2",   "longfall3",    "cedarchute",
                                       "cedarladder", "chamoisstair", "larchbends", "longnight", "powderbirch", "ravenspines", "schistribs"};
    int of[NSPONSOR] = {};
    bool same = true;
    for (const char* id : OURS)
        same &= titleSponsor(id) == titleSponsor(id), of[titleSponsor(id)]++;
    const int least = *std::min_element(of, of + NSPONSOR), most = *std::max_element(of, of + NSPONSOR);
    same &= titleSponsor("a mountain not yet made") >= 0 && titleSponsor("a mountain not yet made") < NSPONSOR;
    check(same && least >= 1 && most <= 2, "title sponsors", "%s is %s's; each firm has %d or %d mountains", CO.id.c_str(), SPONSORS[titleSponsor(CO.id)].name, least, most);
    if (!W.life)
        return;
    const Life& L = *W.life;
    int inWay = 0, twins = 0, count[NSPONSOR] = {};
    std::vector<const Life::Advert*> run;
    for (const Life::Advert& a : L.adverts) {
        count[a.firm]++;
        if (a.group == AG_RUN)
            run.push_back(&a);
        if (a.group == AG_BUILT) // on a ramp's blocks or the pipe's deck: beside what is ridden, never across it
            continue;
        for (float k = -1; k <= 1.01f; k += .25f) {
            const float x = a.p.x + a.half.x * k, z = a.p.z + a.half.z * k;
            const bool bad = pisteGap(W, x, z) < .25f || inLanding(W, x, z, .5f) || !sceneryClear(W, x, z, .05f) || (CO.open && !standClear(W, x, z, .1f));
            if (bad) {
                inWay++;
                printf("      advert kind %d in the way at x %.1f z %.1f\n", a.kind, x, z);
                break;
            }
        }
    }
    std::sort(run.begin(), run.end(), [](const Life::Advert* a, const Life::Advert* b) { return a->p.z < b->p.z; });
    for (size_t i = 1; i < run.size(); i++)
        twins += run[i]->firm == run[i - 1]->firm || (run[i]->kind == run[i - 1]->kind && !(run[i]->kind == AV_ROW && run[i]->p.z - run[i - 1]->p.z < 4));
    check(!inWay, "adverts clear of the run", "%d of %zu in the way", inWay, L.adverts.size());
    check(!twins, "neighbours differ", "%d of %zu along the run alike", twins, run.size());
    const int title = titleSponsor(CO.id);
    bool top = true;
    for (int i = 0; i < NSPONSOR; i++)
        top &= count[i] <= count[title];
    check(top, "the title sponsor is the most seen", "%d of %zu", count[title], L.adverts.size());
    check((int)L.adverts.size() <= AD_MOST && L.adTris <= AD_TRIS && (CO.wild() || !L.adverts.empty()), "adverts within budget", "%zu of %d, %zu of %zu triangles",
          L.adverts.size(), AD_MOST, L.adTris, AD_TRIS);
}
// The buildings (Buildings.h): each on the ground at every corner, off the piste and the run-out, clear of each other and of the
// timber, solid, and cheap enough
static void buildingsTest(const World& W) {
    printf("      finish at %.0f, ground looked after to %.0f\n", Z_FINISH, W.zRun());
    if (W.builds.empty() && CO.houses.empty()) {
        check(false, "buildings", "none found room");
        return;
    }
    int floating = 0, buried = 0, onPiste = 0, crowded = 0, inTrees = 0, soft = 0;
    std::string list;
    for (size_t i = 0; i < W.builds.size(); i++) {
        const World::Build& b = W.builds[i];
        const V3 r = rightOf(b.yaw), f = headOf(b.yaw);
        list += (i ? ", " : "") + std::string(BUILD_NAMES[b.kind]) + " " + std::to_string((int)(b.x - W.xc(b.z))) + "/" + std::to_string((int)(b.z - Z_FINISH));
        for (int a = -5; a <= 5; a++)
            for (int c = -5; c <= 5; c++) {
                const float u = b.hu * a / 5, v = b.hv * c / 5, x = b.x + r.x * u + f.x * v, z = b.z + r.z * u + f.z * v, g = W.H(x, z), dx = std::fabs(x - W.xc(z));
                floating += g < b.lo - .7f; // the plinth goes 0.8 m under the lowest it was stood on
                buried += g - b.floor > 1.3f;
                onPiste += z < Z_FINISH + 90 && (dx < W.hw(z) + 4 || dx < penOff(W, mn(z, Z_FINISH + 50)) + 6); // past that, anywhere
                float d, half;
                onPiste += CO.open && W.open.run(x, z, d, half) >= 0 && std::fabs(d) < half + 5;
            }
        for (size_t j = i + 1; j < W.builds.size(); j++)
            crowded += std::hypot(W.builds[j].x - b.x, W.builds[j].z - b.z) < b.rad + W.builds[j].rad;
        for (auto& h : CO.houses)
            crowded += std::hypot(W.xc(h.z) + h.dx - b.x, h.z - b.z) < b.rad + .5f * std::hypot(h.w, h.d);
        for (float z = b.z - b.rad; z <= b.z + b.rad; z += 2)
            crowded += std::fabs(liftX(*W.life, z) - b.x) < b.rad + 3;
        for (auto* v : {&W.nearT, &W.farT, &W.rocks})
            for (auto& t : *v)
                inTrees += std::hypot(t.x - b.x, t.z - b.z) < b.rad + .8f;
        bool solid = false;
        for (auto& o : W.obst)
            solid |= o.kind == 2 && std::hypot(o.x - b.x, o.z - b.z) < b.rad;
        soft += !solid;
    }
    printf("      %zu buildings (%s) and %zu houses of the course's own, %d k triangles, %zu lamps\n", W.builds.size(), list.c_str(), CO.houses.size(), W.buildTris / 1000, W.life->lamps.size());
    check(!floating && !buried, "buildings stand on the ground", "%d points with air under them, %d buried", floating, buried);
    check(!onPiste, "no building on the piste or run-out", "%d points too near", onPiste);
    check(!crowded && !inTrees, "buildings clear of all else", "%d overlaps, %d trees or rocks", crowded, inTrees);
    check(!soft, "every building is solid", "%d a rider could pass through", soft);
    check(W.buildTris < 150000, "buildings within budget", "%d triangles", W.buildTris);
}
#include "RideTest.h"
#include "FocusTest.h"
#include "OpenTest.h"
#include "Saves.h"
// Any course: can it be ridden, are its gates and jumps where a rider can use them, and does everything come out the same twice?
static int courseTest() {
    if (CO.open)
        return openTest();
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    W.plantFar();
    const float drop = W.H(W.xc(0), 0) - W.H(W.xc(Z_FINISH), Z_FINISH);
    printf("%s, %s: drop %.0f m over %.0f m, %d gates, %d kickers, %d drops, %zu + %zu trees, %zu rocks\n", CO.name.c_str(), CO.place.c_str(), drop, Z_FINISH, NGATE,
           (int)KICKS.size(), NDROP, W.nearT.size(), W.farT.size(), W.rocks.size());
    buildingsTest(W);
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
    advertsTest(W);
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
    gateTest(W);
    wordTest(W);
    turboTest(W);
    turboRunTest(W);
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}
// The other ways down: a race run to the end, the slalom, the snow, and a day of practice.
static void tricksTest(World& W);
static void clockTest(World& W, const Par& par);
// ---- the goals of the course in play: each can be done, stays done, and none is done by sitting still
// Ride at a place from a way up the hill, steering for it; the autopilot does the jumping, grinding and spinning
static bool rideAt(World& W, Goals& g, V3 to, float back, float speed, const std::function<bool()>& got) {
    Sim s;
    s.rival = s.deep = true;
    s.play = PLAY_SCORE;
    s.reset(&W);
    s.start();
    const float z = mx(3.f, to.z - back), reach = mx(0.f, W.hw(z) - 2);
    s.dropIn(W.xc(z) + std::clamp(to.x - W.xc(to.z), -reach, reach), z, W.spineYaw(z), speed);
    g.begin(s);
    for (int i = 0; i < 120 * 12 && !got(); i++) {
        Input in = autopilot(s, true);
        if (!s.air && s.grind < 0) {
            const float ahead = to.z - s.p.z;
            in.steer = std::clamp(wrapA(std::atan2(to.x - s.p.x, mx(3.f, ahead)) - s.yaw) * 3.2f, -1.f, 1.f);
        }
        s.step(in);
        s.stamps.clear();
        g.step(s);
        if (s.p.z > to.z + 14)
            break;
    }
    return got();
}
// Put him in the air just short of a lip and let him ride it out: which drop or kicker it was is judged as in play
static bool flyFrom(World& W, Goals& g, float x, float z, const std::function<bool()>& got) {
    for (float up : {6.f, 8.f, 10.f, 4.f})
        for (float speed : {16.f, 21.f, 12.f, 26.f})
            for (float early : {.6f, 3.f}) {
                Sim s;
                s.rival = s.deep = true;
                s.play = PLAY_SCORE;
                s.reset(&W);
                s.start();
                s.dropIn(x, z - early, W.spineYaw(z), speed);
                g.begin(s);
                g.step(s);
                s.takeoff(speed, up);
                s.popped = true;
                for (int i = 0; i < 120 * 6 && !got(); i++) {
                    s.step(autopilot(s, true));
                    s.stamps.clear();
                    g.step(s);
                }
                if (got())
                    return true;
            }
    return false;
}
static bool grindOne(World& W, Goals& g, size_t i) {
    const World::Rail& r = W.rails[i];
    for (float speed : {9.f, 13.f, 6.f})
        for (float along : {.4f, 1.5f, r.L * .5f}) {
            Sim s;
            s.rival = s.deep = true;
            s.play = PLAY_SCORE;
            s.reset(&W);
            s.start();
            const float at = mn(along, r.L * .6f), x = r.a.x + r.d.x * at, z = r.a.z + r.d.z * at;
            s.dropIn(x, z, std::atan2(r.d.x, r.d.z), speed);
            g.begin(s);
            s.takeoff(speed, 0);
            s.p.y = r.top(at) + .25f;
            s.airT = .1f;
            s.invuln = 0;
            for (int t = 0; t < 120 * 2 && !railIn(g.rails, i); t++) {
                Input in;
                if (s.grind >= 0)
                    in.steer = std::clamp(-(2.4f * s.bal + .9f * s.balV), -1.f, 1.f);
                s.step(in);
                s.stamps.clear();
                g.step(s);
            }
            if (railIn(g.rails, i))
                return true;
        }
    return false;
}
static void openGoalsTest();
static void goalsTest(World& W) {
    const double t1 = nowS();
    Goals g;
    g.plan(W);
    g.tune(W);
    const double took = nowS() - t1;
    std::string all;
    for (auto& q : g.list)
        all += q.text + "; ";
    printf("      %s(%zu snowmen, %d of %zu rails, %.2f s)\n", all.c_str(), g.men.size(), g.nReach, W.rails.size(), took);
    check((int)g.list.size() == goalsOffered(CO.mode), "goals", "%zu asked here", g.list.size());
    Goals again;
    again.plan(W);
    again.tune(W);
    bool same = again.list.size() == g.list.size();
    for (size_t i = 0; same && i < g.list.size(); i++)
        same = again.list[i].text == g.list[i].text && again.list[i].need == g.list[i].need;
    check(same, "goals", "the same mountain asks the same things");

    auto whole = [&](Goals& q, bool tidy) { // a run from the top, touching nothing or riding tidily
        Sim s;
        s.rival = s.deep = true;
        s.play = PLAY_SCORE;
        s.reset(&W);
        s.start();
        W.standUp();
        s.topples = true;
        q.begin(s);
        for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
            s.step(tidy ? autopilot(s, true) : Input());
            s.stamps.clear();
            q.step(s);
        }
        for (int i = 0; i < 60; i++)
            s.step(Input()), q.step(s);
    };
    auto named = [&](const Goals& q) {
        std::string d;
        for (size_t i = 0; i < q.list.size(); i++)
            if ((q.done >> i) & 1u)
                d += q.list[i].text + "; ";
        return d;
    };
    Goals idle = g;
    whole(idle, false);
    check(idle.done == 0, "goals", "sitting still does none of them (%s)", named(idle).c_str());
    Goals tidy = g;
    whole(tidy, true);
    check(tidy.doneCount() < tidy.total(), "goals", "a tidy run does %d of %d", tidy.doneCount(), tidy.total());

    // every one can be done: by riding where the thing is, or by giving him the number
    for (size_t i = 0; i < g.list.size(); i++) {
        const Goal q = g.list[i];
        Goals t = g;
        t.done = 0;
        auto is = [&] { return ((t.done >> i) & 1u) != 0; };
        Sim s;
        s.rival = s.deep = true;
        s.play = PLAY_SCORE;
        s.reset(&W);
        s.start();
        std::string how;
        auto stepWith = [&] {
            t.step(s);
            return is();
        };
        switch (q.kind) {
        case GOAL_SNOWMEN:
            for (size_t k = 0; k < t.men.size(); k++) {
                const V3 at = t.men[k].p;
                bool hit = false;
                // from higher up first: a shallower line across the slope to a man off the piste edge
                for (float back : {22.f, 40.f})
                    for (float speed : {14.f, 20.f})
                        hit = hit || rideAt(W, t, at, back, speed, [&] { return (t.found >> k) & 1u; });
                if (!hit)
                    how += " man " + std::to_string(k);
            }
            break;
        case GOAL_RAILS:
            for (size_t k = 0; k < W.rails.size(); k++)
                if (railIn(t.reachable, k) && !grindOne(W, t, k))
                    how += " rail " + std::to_string(k);
            break;
        case GOAL_DROPS:
            for (size_t k = 0; k < DROPS.size(); k++)
                if (!flyFrom(W, t, W.xc(DROPS[k].z), DROPS[k].z, [&] { return (t.drops >> k) & 1u; }))
                    how += " " + DROPS[k].name;
            break;
        case GOAL_KICKERS:
            for (size_t k = 0; k < KICKS.size(); k++)
                if (!flyFrom(W, t, W.xc(KICKS[k].z) + KICKS[k].dx, KICKS[k].z, [&] { return (t.kicks >> k) & 1u; }))
                    how += " kicker " + std::to_string(k);
            break;
        case GOAL_FLAGS:
            for (int pass = 0; pass < 6 && !is(); pass++) {
                W.standUp();
                for (size_t k = 0; k < W.posts.size() && !is(); k++) {
                    if (W.posts[k].kind == 1)
                        continue;
                    const V3 p = W.posts[k].p;
                    s.reset(&W);
                    s.start();
                    s.topples = true;
                    s.dropIn(p.x, p.z - 3, W.spineYaw(p.z), 14);
                    t.begin(s);
                    for (int n = 0; n < 60; n++)
                        s.step(Input()), s.stamps.clear(), t.step(s);
                }
            }
            W.standUp();
            break;
        case GOAL_TOP3:
        case GOAL_WIN:
            t.begin(s);
            t.raced(q.kind == GOAL_WIN ? 2 : 4, 1);
            t.raced(1, 0);
            check(!is(), "goals", "not from a lower place or against cruising rivals");
            t.raced(q.kind == GOAL_WIN ? 1 : 3, 1);
            break;
        case GOAL_RIVALS:
            t.begin(s);
            t.step(s, (int)q.need);
            break;
        case GOAL_SPOT: {
            // spun on purpose until the number is nearly round, then let be to land it: off the named place, or anywhere
            auto spin = [&](Sim& r, Input& in) {
                if (r.air && std::fabs(r.spin) < q.need * PI / 180 - .5f)
                    in = Input(), in.steer = r.spin < 0 ? -1.f : 1.f;
            };
            std::vector<std::pair<float, float>> from; // x, z
            if (q.at >= 100)
                from.push_back({W.xc(KICKS[(size_t)q.at - 100].z) + KICKS[(size_t)q.at - 100].dx, KICKS[(size_t)q.at - 100].z});
            else if (q.at >= 0)
                from.push_back({W.xc(DROPS[(size_t)q.at].z), DROPS[(size_t)q.at].z});
            else
                for (float z = 200; z < Z_FINISH - 100; z += 90)
                    from.push_back({W.xc(z), z});
            for (const auto& f : from)
                for (float up : {8.f, 10.f, 12.f, 14.f, 17.f})
                    for (float speed : {16.f, 22.f, 12.f}) {
                        if (is())
                            break;
                        Sim r;
                        r.rival = r.deep = true;
                        r.play = PLAY_SCORE;
                        r.reset(&W);
                        r.start();
                        r.dropIn(f.first, f.second - .6f, W.spineYaw(f.second), speed);
                        t.begin(r);
                        t.step(r);
                        r.takeoff(speed, up);
                        r.popped = true;
                        for (int i = 0; i < 120 * 6 && !is(); i++) {
                            Input in = autopilot(r, false);
                            spin(r, in);
                            r.step(in);
                            r.stamps.clear();
                            t.step(r);
                        }
                    }
            break;
        }
        case GOAL_LETTERS: {
            // each can be ridden to, and the five in one run spell it
            for (size_t k = 0; k < t.letters.size(); k++) {
                const V3 l = t.letters[k];
                bool hit = false;
                for (float back : {24.f, 45.f})
                    for (float speed : {12.f, 17.f, 23.f})
                        hit = hit || rideAt(W, t, l, back, speed, [&] { return (t.spelled >> k) & 1u; });
                if (!hit)
                    how += fmtText(" %c at z %.0f", LETTER_WORD[k], l.z);
            }
            t.begin(s);
            for (const V3& l : t.letters)
                s.p = l - UP, stepWith();
            break;
        }
        case GOAL_SECRET: {
            bool hit = false;
            for (float back : {22.f, 40.f})
                for (float speed : {11.f, 17.f})
                    hit = hit || rideAt(W, t, t.secret, back, speed, is);
            break;
        }
        default:
            t.begin(s);
            s.score = (long)q.need;
            s.longestGrind = q.need;
            s.maxSpeed = q.need;
            s.longestAir = q.need;
            s.bestChain = (int)q.need;
            if (q.kind == GOAL_CLEAN)
                s.done["Frontside 360"] += 3, s.phase = DONE;
            stepWith();
            break;
        }
        check(is() && how.empty(), "goals", "can be done: %s%s%s", q.text.c_str(), how.empty() ? "" : ", not", how.c_str());
    }

    // kept: written out as it happens, read back by another game; a restart keeps it; and an older record maps over
    std::map<std::string, int> ints;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ints.find(k); return i == ints.end() ? d : i->second; };
    const WriteInt write = [&](const std::string& k, int v) { ints[k] = v; };
    Goals a = g;
    std::vector<std::string> told;
    a.onGoal = [&](const std::string& k) { told.push_back(k); };
    a.page = CO.book();
    a.finish(0), a.finish(2), a.finish(0);
    check(told.size() == 2 && told[0] == CO.book() + "/" + Goals::keyName(g.list[0]), "goals", "told once each, by name");
    a.found = 3, a.drops = 6, a.kicks = 9, a.flags = 17, a.rivals = 2;
    a.rails = {5u, 0u, 1u, 0u};
    a.save(write, CO.book());
    Goals b = g;
    b.load(read, CO.book(), W);
    check((b.done & 5u) == 5u && b.found == 3 && b.drops == 6 && b.kicks == 9 && b.flags == 17 && b.rivals == 2 && b.rails == a.rails, "goals",
          "what was done comes back after quitting");
    Sim s;
    s.reset(&W);
    b.begin(s);
    check((b.done & 5u) == 5u && b.found == 3 && b.flags == 17, "goals", "and stays through a restart");
    told.clear();
    b.onGoal = [&](const std::string& k) { told.push_back(k); };
    b.load(read, CO.book(), W);
    MountainRecord page;
    page.load(read, CO.id, CO.book());
    int listed = 0;
    for (const std::string& k : doneGoalKeys(read))
        listed += !k.compare(0, CO.book().size() + 1, CO.book() + "/");
    check(told.empty() && page.goalsDone() == 2 && listed == 2, "goals", "read back, not told again: %d in the records, %d keys", page.goalsDone(), listed);
    ints.clear();
    ints["goals_" + CO.book()] = 31;
    ints["snowmen_" + CO.book()] = 31;
    Goals c = g;
    c.load(read, CO.book(), W);
    check(c.dirty && (g.men.empty() || (c.found == 31 && (c.done & 1u))), "goals", "an older record maps over: %d of %d (%s)", c.doneCount(), c.total(), named(c).c_str());
    ints.clear();
    Goals d = g;
    d.load(read, CO.book(), W);
    check(!d.done && !d.found && !d.dirty, "goals", "a new book is empty");

    // what stands on the snow goes when it should
    if (!g.men.empty()) {
        makeProps(W, PROP_FIXED); // builds them, as the renderer does
        g.show(W, .016f, true, true);
        const uint32_t first = W.thingsSerial;
        g.found = 1;
        g.burst(0, v3(0, 0, 15));
        for (int i = 0; i < 150; i++)
            g.show(W, .016f, true, true);
        const auto& parts = W.thingParts[0];
        const V3 at = g.men[0].p;
        float top = -1e9f, sunk = -1e9f;
        for (uint32_t v = parts[0]; v < parts[1]; v++)
            top = mx(top, W.things[v].p[1] - at.y);
        for (uint32_t v = parts[1]; v < parts[4]; v++)
            sunk = mx(sunk, W.things[v].p[1] - at.y);
        int lying = 0, lumps = 0;
        for (size_t k = 9; k + 1 < parts.size(); k++, lumps++) {
            const MV& q = W.things[parts[k]];
            lying += q.p[1] - W.H(q.p[0], q.p[2]) < .5f;
        }
        check(W.thingsSerial != first && top > .05f && top < .45f && sunk < -1 && lumps >= 20 && lumps <= 40 && lying == lumps, "goals",
              "a smashed snowman leaves a broken foot and %d lumps on the snow (%d down, foot %.2f m high)", lumps, lying, top);
        g.found = 0;
    }
}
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
        for (int i = 0; i < 120 * 700 && (me.phase != DONE || me.doneT < mx(12.f, par.race * .07f)); i++) { // a longer race spreads them further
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
    if (CO.open) { // its own kind of list, and with stages one that no single one can finish
        const std::string here = CO.id;
        openGoalsTest();
        pickCourse(findCourse(here));
    } else
        goalsTest(W);
    gateTest(W);
    wordTest(W);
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
            Input in;
            if (how && me.phase == RIDE) {
                me.rival = true; // spends the turbo, as anybody would against riders who do
                in = autopilot(me, true, .5f);
                me.rival = false;
            }
            me.step(in);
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
    check(none.orderly && !none.gone.empty() && none.gone.size() <= 6 && none.gone.back() == -1 && none.place == NPEOPLE + 2 - (int)none.gone.size(), "the last through a knockout gate is out", "placed %d after %zu gates", none.place, none.gone.size());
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
    { // the meter: it fills from tricks, variety more than the same again, runs back on plain riding and drops on a fall
        Sim s, t;
        for (Sim* q : {&s, &t}) {
            q->deep = true;
            q->reset(&W);
            q->start();
            q->dropIn(W.lineX(120), 120, W.spineYaw(120), 12);
        }
        static const char* const SIX[6] = {"Backflip", "Method", "Backside 360", "Indy", "Box slide", "Frontflip"};
        for (int i = 0; i < 6; i++) {
            s.pay(SIX[i], 2000, false);
            t.pay(SIX[0], 2000, false);
        }
        check(s.glowM > t.glowM * 1.6f && s.glowM > .5f, "variety fills the meter", "%.2f with six tricks, %.2f with one six times", s.glowM, t.glowM);
        const float had = s.glowM = .8f;
        s.chainT = 0, s.chain = 0;
        for (int i = 0; i < 120 * 6; i++) // held on one spot, so that nothing is threaded on the way
            s.step(Input()), s.p = v3(W.lineX(120), W.H(W.lineX(120), 120), 120);
        check(s.glowM < had - .02f && s.glowM > had - .1f, "plain riding lets it run back", "%.2f to %.2f in six seconds", had, s.glowM);
        const float before = s.glowM;
        s.crash("Test");
        check(s.glowM < before - .3f, "a fall drops it", "%.2f to %.2f", before, s.glowM);
        Sim m = s;
        m.rival = true, m.tumbleT = 0, m.glowM = 0;
        m.pay("Backflip", 5000, false);
        check(m.glowM == 0, "the machine has no meter", "%.2f", m.glowM);
        s.tumbleT = 0, s.glowM = .99f, s.chain = 0, s.chainT = 0;
        s.pay("Tail grab", 3000, false);
        s.step(Input());
        check(s.lit() && s.aurora > AURORA_SECONDS - 1, "a full meter brings the Aurora", "%.1f s", s.aurora);
        for (int i = 0; i < 120 * 22; i++)
            s.step(Input()), s.p = v3(W.lineX(120), W.H(W.lineX(120), 120), 120);
        check(!s.lit() && s.glowM < .05f, "and it goes out again", "%.2f", s.glowM);
    }
    // in the air from a fair height: grab, then `how` on a tap of a flip button; the grab let go with `keep` seconds of air to spare
    auto air = [&](bool lit, const Input& how, int tap, float keep, float high = 9) {
        Sim s;
        s.deep = true;
        s.reset(&W);
        s.start();
        s.dropIn(W.lineX(300), 300, W.spineYaw(300), 18);
        s.invuln = 9;
        s.p.y += high;
        s.air = true;
        s.popped = true;
        s.v.y = 5;
        s.est = s.estimate(s.p, s.v);
        s.big = true;
        s.aurora = lit ? AURORA_SECONDS : 0;
        for (int i = 0; i < 120 * 8 && s.air; i++) {
            Input in;
            if (s.airT > .2f && s.estimate(s.p, s.v) > keep) {
                in.jump = true;
                if (s.airT > .4f && s.airT < .5f) {
                    in = how;
                    in.jump = true;
                    in.flip = (float)tap;
                }
            }
            s.step(in);
        }
        return s;
    };
    {
        static const Input DIR[5] = {{}, {-1}, {1}, {0, 1, 0}, {0, 0, 1}};
        int named = 0, landed = 0;
        std::string fell;
        long least = 1 << 30, most = 0;
        const Sim grab = air(true, Input(), 0, .5f);
        for (int k = 0; k < NSPECIAL; k++) {
            const Sim s = air(true, DIR[k / 2], k & 1 ? 1 : -1, .6f);
            named += s.bestName.compare(0, std::strlen(SPECIALS[k].name), SPECIALS[k].name) == 0;
            landed += s.crashes == 0 && s.specials == (1u << k) && s.specialsLanded == 1;
            if (s.crashes)
                fell += std::string(SPECIALS[k].name) + " ";
            least = std::min(least, s.trickScore), most = std::max(most, s.trickScore);
        }
        check(named == NSPECIAL && landed == NSPECIAL, "ten specials, by name, all landed", "%d named, %d landed %s", named, landed, fell.c_str());
        check(least >= grab.trickScore * 3 && most <= grab.trickScore * 8, "they pay far more than a grab", "%ld to %ld, a grab %ld", least, most, grab.trickScore);
        const Sim full = air(true, Input(), -1, .6f);
        check(full.boost > .95f, "and fill the boost bar", "%.2f", full.boost);
        const Sim dull = air(false, Input(), -1, .6f);
        check(dull.specials == 0 && dull.flips + dull.crashes > 0, "without the Aurora the button flips", "%s, %d turns, %d falls", dull.bestName.c_str(), dull.flips, dull.crashes);
        const Sim held = air(true, Input(), -1, 0);
        check(held.crashes == 1 && held.specials == 0, "held into the snow it is a fall", "%s", held.call.a.c_str());
        Sim low = air(true, Input(), 0, .5f);
        low.air = true, low.big = true, low.p.y = W.H(low.p.x, low.p.z) + .5f, low.v = v3(0, -3, 0), low.tumbleT = 0;
        check(!low.startSpecial(0), "it needs air", "%.2f s left", low.estimate(low.p, low.v));
        Sim ai = air(true, Input(), 0, .5f);
        ai.deep = false, ai.air = ai.big = true, ai.tumbleT = 0, ai.p.y += 9, ai.spDone = -1;
        check(!ai.startSpecial(0), "none of it in the pinned run", "%s", "");
    }
    if (CO.mode == MODE_PIPE) { // the lip stand, ridden for: wall to wall, and a tap of the stance button off a lip
        Sim s;
        s.deep = true;
        s.reset(&W);
        s.start();
        int tapped = 0, stood = 0, fell = 0;
        for (int i = 0; i < 120 * 200 && s.phase == RIDE; i++) {
            Input in = autopilot(s, true);
            const bool off = s.air && s.pipeAir && s.big && s.airT > .1f && s.airT < .3f && s.plantT < 0 && s.estimate(s.p, s.v) > Sim::PLANT_TIME + .15f;
            if (s.plantT >= 0 || off) { // no spin and no grab while the hand is down
                in.steer = 0;
                in.jump = false;
                in.stance = off;
                tapped += off && !s.prevPlant;
            }
            const int had = s.crashes;
            const bool planting = s.plantT >= 0;
            s.step(in);
            fell += planting && s.crashes > had;
            stood = s.done.count(specialName(SP_LIPSTAND)) ? s.done[specialName(SP_LIPSTAND)] : stood;
            s.stamps.clear();
            s.pulse = Pulse();
        }
        int any = stood;
        for (auto& d : s.done)
            if (d.first.compare(0, std::strlen("Lip stand"), "Lip stand") == 0 && d.first != specialName(SP_LIPSTAND))
                any += d.second;
        check(any > 0, "a lip stand off a pipe's lip", "%d tapped, %d stood, %d fell", tapped, any, fell);
        return; // no flat ground to press on
    }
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
    { // the special butter: in a press, with the Aurora up
        Sim s;
        s.deep = true;
        s.reset(&W);
        s.start();
        s.dropIn(W.lineX(90), 90, W.spineYaw(90), 14);
        s.aurora = AURORA_SECONDS;
        for (float t = 0; t < 2.4f; t += Sim::DT) {
            Input in;
            if (t > .1f && t < 1.6f)
                in.up = in.brake = 1, in.flip = t > .4f && t < .5f ? 1.f : 0.f;
            s.step(in);
        }
        check(s.specialsLanded == 1 && s.crashes == 0 && s.bestName == specialName(SP_WHIRLPOOL), "the special butter", "%s, %ld points", s.bestName.c_str(), s.trickScore);
    }
    if (!W.rails.empty()) { // the two special grinds, put straight on to the longest rail
        size_t at = 0;
        for (size_t i = 1; i < W.rails.size(); i++)
            if (W.rails[i].L > W.rails[at].L)
                at = i;
        const World::Rail& q = W.rails[at];
        for (int which = 0; which < 2; which++) {
            Sim s;
            s.deep = true;
            s.reset(&W);
            s.start();
            s.dropIn(q.a.x, q.a.z - 2, std::atan2(q.d.x, q.d.z), 9);
            s.aurora = AURORA_SECONDS;
            s.railHelp = true;
            s.invuln = 0;
            s.air = s.popped = true;
            s.p = v3(q.a.x + q.d.x * .2f, q.top(.2f) + .1f, q.a.z + q.d.z * .2f);
            s.v = v3(q.d.x * 9, (q.b.y - q.a.y) / q.L * 9 - .2f, q.d.z * 9); // coming down along it
            int ticks = 0;
            for (int i = 0; i < 600 && (i < 30 || s.grind >= 0); i++) {
                Input in;
                if (s.grind >= 0) {
                    in.steer = mx(-1, mn(1, -(2.4f * s.bal + .9f * s.balV)));
                    ticks++;
                    in.flip = ticks == 10 ? (which ? 1.f : -1.f) : 0.f;
                    in.jump = ticks > 110 && ticks < 130; // hop off after about a second
                }
                s.step(in);
            }
            if (q.L > 10)
                check(s.specialsLanded == 1 && s.done.count(specialName(SP_TIGHTROPE + which)), "a special grind", "%s, %ld points, %.1f s", specialName(SP_TIGHTROPE + which), s.trickScore, s.longestGrind);
        }
    }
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
    advertsTest(W);
    buildingsTest(W);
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
    { // and the buildings round the Halden that is played, twice the length of the one pinned above
        CO = Course::halden();
        static World L;
        L.buildCourse(), L.buildRange(), L.buildSurface(), L.plantNear(), L.plantFar();
        buildingsTest(L);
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

// ================================================================ --proof-ads DIR [--course ID]: the sponsors' things, seen on the course
static int proofAds(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = gTier >= 5 ? 960 : 1600, h = w * 9 / 16;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    ui.where = CO.level + "   ·   " + CO.place;
    g.boot(&W);
    g.autoReplay = false;
    bool ok = true;
    const std::string only = getenv("ADS_ONLY") ? getenv("ADS_ONLY") : "";
    auto wanted = [&](const std::string& n) { return only.empty() || only.find(n) != std::string::npos; };
    auto save = [&](const std::string& name) { ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png"), fprintf(stderr, "%s\n", name.c_str()); };
    auto shoot = [&](const std::string& name) {
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= !cb.failed();
        if (!name.empty())
            save(name);
    };
    auto see = [&](const std::string& name, V3 eye, V3 at, float tanH) {
        if (!wanted(name))
            return;
        Cam c = g.cam.out;
        eye.y = mx(eye.y, W.H(eye.x, eye.z) + 1.2f);
        c.p = eye;
        c.f = norm(at - eye);
        c.r = norm(cross(UP, c.f));
        c.u = cross(c.f, c.r);
        c.tanH = tanH;
        for (int i = 0; i < (CO.open ? 24 : 6); i++) {
            MTLCommandBuffer cb = R.queue.commandBuffer();
            R.frame(cb, tgt, g.sim, g.body, c, g.sim.time, g.wall, 1, UIBatch{});
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            ok &= !cb.failed();
        }
        save(name);
    };
    const float dt = 1.f / 60, zf = Z_FINISH;
    Life& L = *W.life;
    fprintf(stderr, "%d adverts, %d triangles\n", (int)L.adverts.size(), (int)L.adTris);
    g.play = PLAY_RACE;
    for (int i = 0; i < 90; i++)
        g.tick(dt, Input{}), shoot("");
    if (wanted("menu"))
        shoot("menu");
    auto on = [&](float x, float z, float up) { return v3(x, W.H(x, z) + up, z); };
    g.act(A_START);
    for (int i = 0; i < 60; i++)
        g.tick(dt, Input{});
    shoot(""), shoot("");
    if (wanted("count"))
        shoot("count");
    see("start", on(W.xc(1), 1, 4.2f), on(W.xc(24), 24, 1.2f), .75f);
    see("startwall", on(W.xc(17), 17, 3), on(W.xc(8), 8, 1.3f), .8f);
    see("finish", on(W.xc(zf - 26), zf - 26, 4.5f), on(W.xc(zf + 8), zf + 8, 3.5f), .8f);
    for (auto& a : L.adverts) {
        fprintf(stderr, "   kind %d group %d firm %d  x %.1f (middle %.1f) z %.1f\n", a.kind, a.group, a.firm, a.p.x, W.xc(a.p.z), a.p.z);
        if (a.kind == AV_WALL)
            see("wall", on(a.p.x + (W.xc(a.p.z) - a.p.x) * .7f, a.p.z - 5, 1.9f), a.p + UP * 1.4f, .5f);
        if (a.kind == AV_ROW && a.group == AG_START)
            see("startrow", on(W.xc(a.p.z - 6), a.p.z - 6, 2), a.p + UP * .3f, .45f);
    }
    const float hutSide = sceneryClear(W, W.xc(1) - (W.hw(1) + 3.6f), 1, 1.6f) ? -1.f : 1.f;
    see("hut", on(W.xc(1) + hutSide * (W.hw(1) - 1), -4, 2.2f), on(W.xc(1) + hutSide * (W.hw(1) + 3.6f), 1, 1), .4f);
    see("pen", on(W.xc(zf + 6), zf + 6, 3.2f), on(W.xc(zf + 30) - penOff(W, zf + 30), zf + 30, .4f), .55f);
    int got[NAV] = {};
    static const char* const KIND[NAV] = {"wide", "shape", "poster", "aframe", "feather", "cloth", "row", "arch", "wall", "decal"};
    for (auto& a : L.adverts) {
        if (a.group != AG_RUN || got[a.kind]++)
            continue;
        const float yaw = std::atan((W.xc(a.p.z + 6) - W.xc(a.p.z - 6)) / 12.f), side = a.p.x > W.xc(a.p.z) ? 1.f : -1.f;
        const V3 back = v3(std::sin(yaw), 0, std::cos(yaw)) * -1.f, in = v3(-std::cos(yaw), 0, std::sin(yaw)) * side;
        const V3 e = a.p + back * 7.f + in * 3.f;
        see(std::string("k_") + KIND[a.kind], v3(e.x, W.H(e.x, e.z) + 2.6f, e.z), a.p + UP * 1.2f, .42f);
    }
    int shots = 0;
    for (size_t i = 1; i < KICKS.size() && shots < 2 && !CO.open; i += 3, shots++) {
        const auto& k = KICKS[i];
        const V3 lip = W.atLip(k, 0, 0), from = W.atLip(k, -k.L - 5, k.hw * .5f);
        see("kicker" + std::to_string(shots), from + UP * 3.4f, lip + UP * .2f, .55f);
        const V3 by = W.atLip(k, -k.L * .6f, k.hw + 6);
        see("kickerside" + std::to_string(shots), by + UP * 2.2f, W.atLip(k, -1.2f, k.hw + 1.2f) + UP * .4f, .45f);
    }
    for (size_t i = 0; i < CO.rails.size(); i++)
        if (W.rails[i].type == RAIL_BOX) {
            const auto& r = W.rails[i];
            const V3 mid = (r.a + r.b) * .5f, side = v3(r.d.z, 0, -r.d.x);
            see("box", mid + side * 4.f - r.d * 3.f + UP * 1.3f, mid - UP * .25f, .45f);
            break;
        }
    if (!PIPES.empty()) {
        const float z = PIPES[0].z0 + 30;
        see("pipe", on(W.xc(z - 14), z - 14, 6), on(W.xc(z + 18) + PIPES[0].lip() + 2, z + 18, 0), .7f);
    }
    float hz = -1;
    for (auto& a : L.adverts)
        if (CO.open && a.group == AG_RUN && (hz < 0 || a.p.z > hz))
            hz = a.p.z;
    if (hz > 0)
        see("village", on(W.xc(hz - 40), hz - 40, 14), on(W.xc(hz + 10), hz + 10, 1), .7f);
    if (wanted("results")) {
        for (int i = 0; i < 60 * 600 && g.sim.phase != DONE; i++)
            g.tick(dt, autopilot(g.sim, true));
        for (int i = 0; i < 60 * 8; i++)
            g.tick(dt, Input{});
        shoot(""), shoot("results");
    }
    if (wanted("career")) {
        g.act(A_MENU);
        g.showCareer = true;
        for (int i = 0; i < 90; i++)
            g.careerA = 1, g.tick(dt, Input{}), shoot("");
        shoot(""), shoot("career");
    }
    return ok ? 0 : 1;
}

// ================================================================ the window
enum { WM_READY = WM_APP + 1, WM_SAVED, WM_RAISED };
// Every mode and screen as the player sees it, on one mountain.
// pictures of the buildings (Buildings.h): the way down to them, the whole of them, and each kind close to. VILLAGE_LIGHT: 0 to 3
// for the hour, VILLAGE_CLOSE: the close ones too
static int proofVillage(const char* dir) {
    static World W;
    static Renderer R;
    if (const char* l = getenv("VILLAGE_LIGHT"))
        CO.light = std::clamp(atoi(l), 0, 3);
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
    bool ok = true;
    double wall = 10;
    Body body = g.sim.cur;
    Cam cam{};
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    const std::string name = CO.id + "_" + std::to_string(CO.light);
    auto shoot = [&](const std::string& shot, V3 eye, V3 at, float tanH, V3 rider) {
        eye.y = mx(eye.y, W.H(eye.x, eye.z) + 1.2f);
        cam.p = eye;
        cam.f = norm(at - eye);
        cam.r = norm(cross(UP, cam.f));
        cam.u = cross(cam.f, cam.r);
        cam.tanH = tanH;
        body.p = rider;
        body.speed = 8;
        double ms = 0;
        for (int i = 0; i < (CO.open ? 40 : 8); i++) { // an open mountain's sun map is drawn a little each frame
            wall += 1.0 / 60;
            MTLCommandBuffer cb = R.queue.commandBuffer();
            R.frame(cb, tgt, g.sim, body, cam, g.sim.time, wall, 1, UIBatch{});
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            ms = cb.seconds() * 1000;
            ok &= !cb.failed();
        }
        ok &= savePNG(tgt, std::string(dir) + "/" + name + "_" + shot + ".png");
        fprintf(stderr, "%-30s gpu %5.2f ms  %d k triangles\n", (name + "_" + shot).c_str(), ms, R.lastTris / 1000);
    };
    V3 mid = ground(W.xc(Z_FINISH + 50), Z_FINISH + 50);
    for (float back : {230.f, 110.f, 35.f}) { // coming down to it, from where the camera rides
        const float z = Z_FINISH - back;
        const V3 me = ground(W.xc(z), z), eye = ground(W.xc(z - 6), z - 6) + UP * 3.4f;
        shoot("run" + std::to_string((int)back), eye, ground(W.xc(z + 60), z + 60) + UP * 1.f, .62f, me);
    }
    shoot("over", ground(W.xc(Z_FINISH - 70), Z_FINISH - 70) + UP * 45, mid + UP * 0.f, .62f, ground(W.xc(20), 20));
    if (getenv("VILLAGE_CLOSE")) {
        bool seen[BK_N] = {};
        for (auto& b : W.builds) {
            if (seen[b.kind])
                continue;
            seen[b.kind] = true;
            const V3 f = headOf(b.yaw), r = rightOf(b.yaw), c = v3(b.x, b.floor, b.z);
            const float back = b.rad * 1.35f + (b.kind == BK_KIOSK ? 6.5f : 3.5f);
            shoot(std::string("k") + std::to_string(b.kind), c + f * back + r * (back * .42f) + UP * (1.8f + buildEaves(b) * .35f), c + UP * (buildEaves(b) * .55f), .56f, ground(W.xc(b.z), b.z - 6)); // the rider beside it: the snow is drawn finest round them
        }
        for (size_t i = 0; i < CO.houses.size(); i += std::max<size_t>(1, CO.houses.size() / 3)) {
            const HouseK& q = CO.houses[i];
            const float yaw = q.yaw * PI / 180, x = W.xc(q.z) + q.dx;
            const V3 c = ground(x, q.z), off = rightOf(yaw) * (x > W.xc(q.z) ? -11.f : 11.f) - headOf(yaw) * 11.f;
            shoot("h" + std::to_string((int)i), c + off + UP * 4.5f, c + UP * 2.f, .6f, ground(W.xc(q.z), q.z - 6));
        }
    }
    return ok && !R.lost.load() ? 0 : 1;
}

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

// An open mountain: the drop-point chooser, a few places on each line down, the pause screen's map, and the way into the cloud
#include "NightTest.h"
#include "RideProof.h"
static int proofOpen(const char* dir) {
    static World W;
    static Renderer R;
    if (!CO.open || !openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", !CO.open ? "not an open mountain" : R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = gTier >= 5 ? 960 : 1600, h = w * 9 / 16; // a high tier asks for small, quick ones
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    ui.where = CO.level + "   ·   " + CO.place;
    double t0 = nowS();
    g.boot(&W);
    fprintf(stderr, "goals planned in %.2f s\n", nowS() - t0);
    g.autoReplay = false;
    g.deep = true;
    t0 = nowS();
    ui.map.build(chainOf(CO), [](Course& c) { return c.survey(std::filesystem::path(exeFolder() + L"courses\\" + wide(c.id) + L".dhc")); });
    fprintf(stderr, "map drawn in %.2f s, %d x %d\n", nowS() - t0, ui.map.w, ui.map.h);
    for (size_t k = 0; k < CO.dropAts.size(); k++)
        ui.map.spots.push_back({CO.dropAts[k].name, 0, (int)k, CO.dropAts[k].x, CO.dropAts[k].z});
    if (!ui.map.panels.empty())
        ui.map.panels[0].found = 3, ui.map.panels[0].dug = 1;
    bool ok = true;
    float worst = 0, last = 0;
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
        last = ms;
        if (!name.empty()) {
            ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
            fprintf(stderr, "%-22s gpu %5.2f ms  %d k triangles  x %6.1f z %6.1f  %4.1f m/s\n", name.c_str(), ms, R.lastTris / 1000, g.sim.p.x, g.sim.p.z, g.sim.spd);
        }
    };
    const float dt = 1.f / 60;
    auto ride = [&](int frames, int drawn) { // all of it ridden, only the end of it drawn
        for (int i = 0; i < frames; i++) {
            g.tick(dt, autopilot(g.sim, true));
            if (i >= frames - drawn)
                shoot("");
        }
    };
    const std::string only = getenv("OPEN_ONLY") ? getenv("OPEN_ONLY") : ""; // "ice" or "places": just those pictures
    int seeFrames = 3; // the sun map of an open mountain is drawn a little each frame: more of them, where shadows are looked for
    auto see = [&](const std::string& name, V3 eye, V3 at, float tanH) {
        Cam c = g.cam.out;
        c.p = eye;
        c.f = norm(at - eye);
        c.r = norm(cross(UP, c.f));
        c.u = cross(c.f, c.r);
        c.tanH = tanH;
        for (int i = 0; i < seeFrames; i++) {
            MTLCommandBuffer cb = R.queue.commandBuffer();
            R.frame(cb, tgt, g.sim, g.body, c, g.sim.time, g.wall, 1, UIBatch{});
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            last = (float)(cb.seconds() * 1000);
            ok &= !cb.failed();
        }
        ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
        fprintf(stderr, "%-22s gpu %5.2f ms  %d k triangles\n", name.c_str(), last, R.lastTris / 1000);
    };
    auto places = [&] { // every named place: riding in from sixty metres above it, and the whole of it from high up behind
        for (auto& f : CO.features) {
            std::string n;
            for (char c : f.name)
                n += std::isalnum((unsigned char)c) ? (char)std::tolower((unsigned char)c) : '_';
            if (only.size() > 7 && n.find(only.substr(7)) == std::string::npos) // "places:ship": that one alone
                continue;
            const float back = 95;
            float gx, gz;
            W.grad(f.x, f.z, 25, gx, gz);
            const float way = mx(-.7f, mn(.7f, std::atan2(-gx, mx(.05f, -gz)))), z = mx(4.f, f.z - back * std::cos(way)); // up the fall line from it
            const V3 q = W.safeSpot(f.x - back * std::sin(way), z);
            g.sim.dropIn(q.x, q.z, std::atan2(f.x - q.x, mx(1.f, f.z - q.z)), 14);
            g.sim.way = W.open.nearest(q.x, q.z);
            for (int i = 0; i < 600 && g.sim.p.z < f.z - 60 * std::cos(way) && g.sim.phase == RIDE; i++) {
                Input in;
                in.steer = mx(-1.f, mn(1.f, 3 * wrapA(std::atan2(f.x - g.sim.p.x, mx(1.f, f.z - g.sim.p.z)) - g.sim.yaw)));
                g.tick(dt, in);
                if (i % 12 == 0)
                    shoot("");
            }
            shoot(""), shoot("b_" + n);
            const V3 at = v3(f.x, W.H(f.x, f.z), f.z);
            V3 eye = at - v3(std::sin(way), 0, std::cos(way)) * 80.f;
            eye.y = mx(at.y + 30, W.H(eye.x, eye.z) + 28);
            see("b_" + n + "_high", eye, at, .75f);
            bool fall = false; // a frozen fall: also from forty-five metres below it, back up at the ice, to see it hang in front of the rock
            for (auto& k : CO.marks)
                fall |= k.kind == MK_FALL && k.x == f.x && k.z == f.z;
            if (fall) {
                const V3 mid = v3(f.x, W.H(f.x, f.z) + 10.f, f.z);
                V3 below = mid + v3(std::sin(way), 0, std::cos(way)) * 45.f;
                below.y = W.H(below.x, below.z) + 3.f;
                see("b_" + n + "_below", below, mid, .75f);
            }
        }
    };
    // the drones and machines (src/Air.h), each pictured from where it is at that moment. "air:heli": only the pictures so named
    if (only.compare(0, 3, "air") == 0) {
        g.play = PLAY_SCORE;
        g.act(A_START);
        ride(60, 1);
        AirPlan& A = *W.life->air;
        seeFrames = 24;
        const std::string want = only.size() > 4 ? only.substr(4) : "";
        auto wanted = [&](const std::string& n) { return n.find(want) != std::string::npos; };
        auto clear = [&](V3 eye) { // never under 1.8 m above the highest ground within 5 m of the camera
            float top = -1e9f;
            for (float dx = -5; dx <= 5; dx += 1.f)
                for (float dz = -5; dz <= 5; dz += 1.f)
                    if (dx * dx + dz * dz <= 25.5f)
                        top = mx(top, W.H(eye.x + dx, eye.z + dz));
            eye.y = mx(eye.y, top + 1.8f);
            return eye;
        };
        auto park = [&](V3 eye, V3 at) { // the rider put far up behind the camera, out of the picture and out of the drones' way
            V3 back = eye - at;
            back.y = 0;
            back = norm(back);
            const V3 q = W.safeSpot(eye.x + back.x * 45, mx(8.f, eye.z + back.z * 45));
            g.sim.dropIn(q.x, q.z, 0, 0);
        };
        auto frame = [&](const std::string& name, V3 eye, V3 at, float tanH) {
            eye = clear(eye);
            park(eye, at);
            see(name, eye, at, tanH);
            fprintf(stderr, "   eye %.1f %.1f %.1f  at %.1f %.1f %.1f  %.1f m\n", eye.x, eye.y, eye.z, at.x, at.y, at.z, len(eye - at));
        };
        auto side = [](float yaw) { return v3(std::cos(yaw), 0, -std::sin(yaw)); };
        // the patrol, a few seconds into a leg, from 7 m to the side of the run
        for (const AirSnow& m : A.snow)
            if (m.patrol && wanted("patrol")) {
                const double C = 2.0 * ((m.zb - m.za) / m.v + 8.0);
                g.wall = 1000 + std::fmod(14.0 - m.seed * C - 1000, C) + C; // 14 s into the cycle: on its way up
                const AirPose a = airPatrolAt(W, m, g.wall);
                V3 sd = side(a.yaw);
                if (W.H(a.p.x - sd.x * 7, a.p.z - sd.z * 7) > W.H(a.p.x + sd.x * 7, a.p.z + sd.z * 7))
                    sd = sd * -1.f; // from the higher side, so that the snow is behind it
                const V3 at = a.p + UP * .8f;
                frame("b_air_patrol", a.p + sd * 7.f + UP * 2.f, at, .42f);
                frame("b_air_patrol_wide", a.p + sd * 9.f + UP * 5.f, at, .65f);
            }
        // every pair of parked snowmobiles (the camps, the finish, the harbour, the mine)
        g.wall = 1000;
        std::vector<const AirSnow*> parked;
        for (const AirSnow& m : A.snow)
            if (!m.patrol)
                parked.push_back(&m);
        for (size_t i = 0; i + 1 < parked.size(); i += 2) {
            const std::string n = "b_air_parked" + std::to_string(i / 2);
            if (!wanted(n))
                continue;
            const V3 a = parked[i]->p, b = parked[i + 1]->p, mid = (a + b) * .5f;
            V3 across = norm(v3(-(b.z - a.z), 0, b.x - a.x));
            if (W.H(mid.x + across.x * 6, mid.z + across.z * 6) > W.H(mid.x - across.x * 6, mid.z - across.z * 6))
                across = across * -1.f; // from the lower side, so that the snow does not hide them
            fprintf(stderr, "%s: %.1f m apart\n", n.c_str(), len(b - a));
            frame(n, mid + across * 6.f + UP * 2.2f, mid + UP * .5f, mx(.62f, len(b - a) * .11f));
            if (i == 0)
                frame(n + "_one", a + side(parked[i]->yaw) * 4.2f + UP * 1.6f, a + UP * .6f, .45f);
        }
        for (const AirCopter& h : A.copt) {
            if (!h.fly) { // at rest, and wound up with the snow blowing
                for (int up = 0; up < 2; up++) {
                    const std::string n = up ? "b_air_heli_wound" : "b_air_heli_rest";
                    if (!wanted(n))
                        continue;
                    const double cyc = h.cycle * std::ceil((1000 + h.cycleOff) / h.cycle);
                    g.wall = cyc - h.cycleOff + (up ? 26.3 : 5.0);
                    const V3 sd = side(h.yaw), f = v3(std::sin(h.yaw), 0, std::cos(h.yaw));
                    frame(n, h.p + norm(sd + f * .35f) * 16.f + UP * 2.f, h.p, .5f);
                }
            } else if (wanted("b_air_heli_fly")) { // from below and to one side, 40 m off
                const double t0 = airFlyStart(20);
                g.wall = t0 + 9;
                const AirPose a = airFlyAt(W, h, 9);
                const V3 sd = side(a.yaw), f = v3(std::sin(a.yaw), 0, std::cos(a.yaw));
                const V3 off = norm(sd + f * .4f - UP * .45f);
                frame("b_air_heli_fly", a.p + off * 40.f, a.p, .2f);
                frame("b_air_heli_fly_close", a.p + off * 14.f, a.p - UP * .3f, .42f);
            }
        }
        // the hovering drones, from 5 m
        for (size_t h = 0; h < A.d.size() && A.d[h].hover; h++) {
            const bool gorge = h == 0 && !CO.gorges.empty();
            const std::string n = gorge ? "b_air_drone_gorge" : "b_air_drone_village";
            if (!wanted(n))
                continue;
            g.wall = 1000;
            V3 eye = A.d[h].base + v3(-2.5f, 1.2f, -4.2f);
            for (int k = 0; k < 2; k++) { // one look to find it, then the picture from 5 m of where it then is
                park(eye, A.d[h].base);
                see(n, eye, A.d[h].p, .2f);
                eye = A.d[h].p + v3(-2.6f, 1.1f, -4.1f);
            }
            frame(n, eye, A.d[h].p, .2f);
        }
        return ok ? 0 : 1;
    }
    if (only.compare(0, 4, "folk") == 0) { // the people (Company.h). "folk:ship" or "folk:5_": only the pictures with that in the name
        const std::string pick = only.size() > 5 ? only.substr(5) : "";
        auto want = [&](const std::string& n) { return pick.empty() || n.find(pick) != std::string::npos; };
        g.play = PLAY_SCORE;
        g.act(A_START);
        if (W.open.runs > 0 && (pick.empty() || pick.find("4_") != std::string::npos)) { // the other riders, from the riding camera and from above
            const float z0 = Z_FINISH * .12f;
            const V3 q = W.safeSpot(W.open.x(0, z0), z0);
            g.sim.way = 0;
            g.sim.dropIn(q.x, q.z, W.open.yaw(0, z0), 16);
            for (int j = 0; j < 4; j++) {
                ride(240, 2);
                char n[40];
                snprintf(n, sizeof n, "4_folk_ride%d", j);
                shoot(n);
                const V3 p = g.sim.p;
                see("4_folk_high" + std::to_string(j), v3(p.x - 30, p.y + 45, p.z - 70), v3(p.x, p.y, p.z + 40), .75f);
            }
        } else
            ride(30, 1);
        // the people, gathered into their groups
        struct Bunch {
            V3 c;
            float yaw;
            int n, mesh;
        };
        std::vector<Bunch> groups;
        const auto& all = W.life->people;
        std::vector<char> done(all.size(), 0);
        for (size_t i = std::min(W.life->folkFrom, all.size()); i < all.size(); i++) {
            if (done[i])
                continue;
            std::vector<size_t> in{i};
            done[i] = 1;
            for (size_t k = 0; k < in.size(); k++)
                for (size_t j = i + 1; j < all.size(); j++)
                    if (!done[j] && std::hypot(all[j].p.x - all[in[k]].p.x, all[j].p.z - all[in[k]].p.z) < 5)
                        done[j] = 1, in.push_back(j);
            Bunch b{{}, 0, (int)in.size(), all[i].mesh};
            float sx = 0, sz = 0;
            for (size_t j : in)
                b.c = b.c + all[j].p * (1.f / (float)in.size()), sx += std::sin(all[j].yaw), sz += std::cos(all[j].yaw);
            for (size_t j : in)
                if (all[j].mesh == LM_PATROL)
                    b.mesh = LM_PATROL;
            b.yaw = std::atan2(sx, sz);
            groups.push_back(b);
        }
        auto ground = [&](float x, float z, float r) { // the highest within r of there
            float top = -1e9f;
            for (float ex = -r; ex <= r; ex += 1.f)
                for (float ez = -r; ez <= r; ez += 1.f)
                    if (ex * ex + ez * ez <= r * r)
                        top = mx(top, W.H(x + ex, z + ez));
            return top;
        };
        // an eye `back` metres out from a group, as near in front of it (a) as nothing stands in the way
        auto eyeAt = [&](const Bunch& b, float a, float back, float up, V3& aim) {
            aim = v3(b.c.x, W.H(b.c.x, b.c.z) + 1.1f, b.c.z);
            V3 eye = aim;
            for (float off : {0.f, .5f, -.5f, 1.f, -1.f, 1.6f, -1.6f, 2.4f, -2.4f}) {
                const V3 d = headOf(a + off);
                eye = v3(b.c.x + d.x * back, 0, b.c.z + d.z * back);
                eye.y = ground(eye.x, eye.z, 6) + up;
                bool clear = true;
                for (float u = .25f; u <= 1.01f && clear; u += .05f) {
                    const V3 p = aim + (eye - aim) * u;
                    clear = p.y > W.H(p.x, p.z) + .3f;
                    clear &= u < .7f || !W.onMark(p.x, p.z, 0); // not inside the ship
                    for (auto& t : W.nearT)
                        clear &= std::hypot(t.x - p.x, t.z - p.z) > 2.6f * t.s + .5f;
                    for (auto& h : CO.houses)
                        clear &= std::hypot(W.xc(h.z) + h.dx - p.x, h.z - p.z) > .5f * mn(h.w, h.d) + .5f;
                }
                if (clear)
                    break;
            }
            return eye;
        };
        int k = 0, kickers = 0;
        for (const Bunch& b : groups) {
            std::string what = b.mesh == LM_PATROL ? "patrol" : b.mesh == LM_SKIER ? "tour" : "crowd";
            for (auto& q : CO.marks)
                if (q.kind == MK_SHIP && std::hypot(q.x - b.c.x, q.z - b.c.z) < 45)
                    what = "ship";
            for (auto& q : CO.gorges)
                if (b.mesh != LM_PATROL && std::fabs(q.z + q.gap + 20 - b.c.z) < 45)
                    what = "stride";
            if (CO.houses.size() >= 8 && CO.id != "larkface" && std::fabs(b.c.x - W.xc(b.c.z)) < 30 && b.c.z > 4450 && b.c.z < 4800)
                what = "hamlet";
            if (CO.wild() && b.c.z > Z_FINISH - 60)
                what = "harbour";
            for (auto& q : CO.kicks)
                if (what == "crowd" && std::hypot(W.xc(q.z) + q.dx - b.c.x, q.z - b.c.z) < 45)
                    what = "kicker";
            if (b.n < 2 && (what == "crowd" || what == "kicker"))
                continue;
            // the first group by a kicker is 5_folk_kicker and 6_folk_pass, the rest are numbered
            const std::string id = what == "kicker" && !kickers++ ? "" : std::to_string(k++);
            const std::string near_ = "5_folk_" + what + id, far_ = what == "kicker" && id.empty() ? "6_folk_pass" : "6_folk_pass_" + what + id;
            V3 aim;
            if (want(near_)) { // from 11 m, in front of them
                const V3 eye = eyeAt(b, b.yaw, 11, 1.8f, aim);
                see(near_, eye, aim, .6f);
            }
            if (want(far_)) { // as it comes to the rider: from up the hill, 30 m short
                const V3 eye = eyeAt(b, PI, 30, 2.4f, aim);
                see(far_, eye, aim, .7f);
            }
        }
        return ok ? 0 : 1;
    }
    if (only.compare(0, 6, "places") == 0) {
        g.play = PLAY_SCORE;
        g.act(A_START);
        ride(60, 1);
        places();
        return ok ? 0 : 1;
    }
    if (only == "signs") { // what stands still (src/Safety.h): each as a rider comes to it, and from 10 m behind and 4 m up
        g.play = PLAY_SCORE;
        g.act(A_START);
        ride(60, 1);
        // `from`: the level way out from the thing toward whoever should see it
        auto look = [&](const std::string& n, V3 at, V3 from) {
            from = norm(v3(from.x, 0, from.z));
            const V3 aim = v3(at.x, W.H(at.x, at.z) + 1.2f, at.z);
            V3 q = at + from * 16.f;
            g.sim.dropIn(q.x, q.z, std::atan2(-from.x, -from.z), 5);
            g.sim.way = W.open.nearest(q.x, q.z);
            for (int k = 0; k < 20; k++)
                g.tick(dt, Input()), shoot("");
            shoot("b_" + n + "_ride");
            V3 eye = at + from * 10.f;
            eye.y = mx(W.H(eye.x, eye.z), W.H(at.x, at.z)) + 4.f;
            see("b_" + n + "_back", eye, aim, .55f);
        };
        const std::string want = getenv("SIGNS") ? getenv("SIGNS") : ""; // one kind alone: closure, net, diamond, gorge, finish, start
        auto wanted = [&](const char* k) { return want.empty() || want == k; };
        if (wanted("closure")) {
            const std::vector<SafetyLine> cl = planClosures(W);
            for (size_t i = 0; i < cl.size() && i < 3; i++)
                look("closure" + std::to_string(i), cl[i].p[cl[i].p.size() / 2], cl[i].easy);
        }
        if (wanted("net"))
            for (size_t i = 0, got = 0; i < W.nets.size() && got < 2; i += 3, got++) {
                const World::Net& n = W.nets[i];
                const size_t m = n.p.size() / 2;
                look("net" + std::to_string(got), n.p[m], v3(-n.side, 0, -1.2f));
            }
        const std::vector<WarnSpot> ws = planWarnings(W);
        for (auto& w : ws)
            if (w.kind == 0 && wanted("diamond")) {
                look("diamond", v3(w.x, W.H(w.x, w.z), w.z), v3(0, 0, -1));
                break;
            }
        for (auto& w : ws)
            if (w.kind == 1 && wanted("gorge")) {
                look("gorge", v3(w.x, W.H(w.x, w.z), w.z), v3(0, 0, -1));
                break;
            }
        if (wanted("finish") && !CO.goesOn()) {
            const float z = Z_FINISH - 70, x = W.xc(z);
            look("finish", v3(x, W.H(x, z), z), v3(0, 0, -1));
        }
        const std::vector<Stand> st = planStands(W);
        for (int kind : {ST_NAME, ST_AVALANCHE, ST_FEATHER, ST_NATION, ST_MARKER})
            for (auto& s : st)
                if (s.kind == kind && wanted(kind == ST_NAME ? "start" : kind == ST_AVALANCHE ? "avalanche" : kind == ST_FEATHER ? "feather" : kind == ST_NATION ? "nation" : "marker")) {
                    look(kind == ST_NAME ? "start" : kind == ST_AVALANCHE ? "avalanche" : kind == ST_FEATHER ? "feather" : kind == ST_NATION ? "nation" : "marker", s.p, v3(0, 0, -1));
                    break;
                }
        return ok ? 0 : 1;
    }
    if (only == "ice") { // the ice and nothing else: icicles over a gorge and at a tunnel's mouth, and the tunnel itself
        g.tick(dt, Input());
        shoot("");
        for (auto& q : CO.gorges)
            for (int far_ = 0; far_ < 2; far_++) {
                const float x = q.bx + q.bw * .5f + 14, in = far_ ? -1.f : 1.f, z = far_ ? q.z + q.gap : q.z, y = W.H(x, z - in * 2);
                g.sim.dropIn(x, q.z - 60, 0, 0);
                g.tick(dt, Input());
                see(far_ ? "ice_gorge_far" : "ice_gorge_near", v3(x + 4, y - 2.5f, z + in * 11), v3(x, y - 1.2f, z), .32f);
            }
        for (auto& c : W.caves) {
            const float x = c.at(c.x, c.z0), y = c.at(c.floor, c.z0), m = c.z0 + 30, mx_ = c.at(c.x, m), my = c.at(c.floor, m);
            g.sim.dropIn(x, c.z0 - 40, c.yaw(c.z0), 0);
            g.tick(dt, Input());
            see("ice_cave_mouth", v3(x - 1, W.H(x - 1, c.z0 - 15) + 2.5f, c.z0 - 15), v3(x, y + 4, c.z0), .6f);
            see("ice_cave_in", v3(mx_, my + 2, m), v3(c.at(c.x, m + 20), c.at(c.floor, m + 20) + 2.5f, m + 20), .8f);
        }
        return ok ? 0 : 1;
    }
    ride(30, 1);
    shoot("0_title");
    if (ui.map.spots.size() > 1) {
        g.showMap = true;
        ride(60, 1);
        shoot("1_where");
        g.showMap = false;
    }
    g.play = PLAY_SCORE;
    g.act(A_START);
    ride(90, 2);
    shoot("2_start");
    const int ways = std::min(gTier >= 5 ? 3 : 6, (int)W.open.ways.size());
    for (int k = 0; k < ways; k++)
        for (float at : {.12f, .38f, .66f}) {
            const float z = Z_FINISH * mn(.93f, at + .04f * (float)k);
            g.sim.way = k;
            const V3 q = W.safeSpot(W.open.x(k, z), z);
            g.sim.dropIn(q.x, q.z, W.open.yaw(k, z), 16);
            ride(110, 3);
            char n[40];
            snprintf(n, sizeof n, "3_way%d_%02.0f", k, at * 100);
            shoot(n);
        }
    places();
    { // the thickest wood there is, off any line
        V3 at = v3(0, 0, Z_FINISH * .5f);
        int most = -1;
        Rng q{31};
        for (int k = 0; k < 300; k++) {
            const float x = q.r(-CO.side + 80, CO.side - 80), z = q.r(200, Z_FINISH - 500);
            int n = 0;
            for (int b = (int)((z + 60) / 8); b < std::min((int)W.bins.size(), (int)((z + 60) / 8) + 8); b++)
                for (int i : W.bins[(size_t)b])
                    n += std::fabs(W.obst[(size_t)i].x - x) < 30;
            if (n > most)
                most = n, at = v3(x, 0, z);
        }
        const V3 p = W.safeSpot(at.x, at.z);
        g.sim.dropIn(p.x, p.z, W.drawTo(p.x, p.z), 9);
        g.sim.way = W.open.nearest(p.x, p.z);
        ride(100, 3);
        shoot("4_wood");
    }
    for (size_t k = 0; k < W.caves.size() && k < 2; k++) { // into a tunnel, through it, and out
        const World::Cave& c = W.caves[k];
        const float z = c.z0 - 26;
        g.sim.dropIn(c.at(c.x, c.z0) - 26 * std::tan(c.yaw(c.z0)), z, c.yaw(c.z0), 13);
        g.sim.way = W.open.nearest(c.at(c.x, c.z0 + 5), c.z0 + 5);
        const std::string n = "8_cave" + std::to_string(k);
        const float mid = .5f * (c.z0 + c.z1);
        for (const auto& [at, name] : {std::pair<float, const char*>{c.z0 - 8, "_mouth"}, {c.z0 + 22, "_in"}, {mid, "_middle"}, {c.z1 - 14, "_out"}}) {
            for (int i = 0; i < 1500 && g.sim.p.z < at; i++)
                ride(1, i % 12 == 0);
            ride(2, 2);
            shoot(n + name);
        }
    }
    for (size_t k = 0; k < CO.gorges.size(); k++) // over it, down in it, and across by the bridge
        for (int how = 0; how < 3; how++) {
            const auto& c = CO.gorges[k];
            const float x = how == 2 ? c.bx : .5f * (c.x0 + c.x1), z = c.z - (how == 1 ? 12 : 75);
            int way = W.open.nearest(x, c.z);
            g.sim.way = way;
            g.sim.dropIn(how == 2 ? x : W.open.x(way, z), z, how == 2 ? 0 : W.open.yaw(way, z), how == 0 ? W.leapSpeed[k] + 4 : 8);
            static const char* const HOW[3] = {"_jump", "_bed", "_bridge"};
            for (int i = 0; i < 900 && g.sim.p.z < c.z + (how == 1 ? 6 : .45f * c.gap); i++)
                ride(1, i % 12 == 0);
            ride(how == 1 ? 100 : 2, 2);
            shoot("a_gorge" + std::string(HOW[how]));
        }
    for (auto& q : CO.canyons)
        if (q.pipe.way >= 0) {
            const float z = q.pipe.z0 + 60;
            g.sim.dropIn(W.open.x(q.pipe.way, z), z, W.open.yaw(q.pipe.way, z), 17);
            g.sim.way = q.pipe.way;
            ride(150, 3);
            shoot("9_canyon");
        }
    { // the pace of it, ridden and drawn frame by frame: nothing may grow
        const float z = Z_FINISH * .3f;
        g.sim.way = 0;
        g.sim.dropIn(W.open.x(0, z), z, W.open.yaw(0, z), 18);
        fprintf(stderr, "60 frames, ms:");
        for (int i = 0; i < 60; i++) {
            g.tick(dt, autopilot(g.sim, true));
            last = 0;
            shoot("");
            fprintf(stderr, " %.1f", last);
        }
        fprintf(stderr, "\n");
    }
    g.pause();
    ride(40, 1);
    shoot("5_map");
    g.act(A_RESUME);
    if (CO.goesOn()) {
        const float z = Z_FINISH - JOIN_FOOT - 165;
        g.sim.dropIn(W.xc(z), z, 0, 20);
        ride(120, 2);
        shoot("6_cloud");
        for (int i = 0; i < 600 && !g.joining; i++)
            ride(1, 0);
        shoot("7_white");
    }
    fprintf(stderr, "open mountain %s, slowest %.2f ms, GPU memory %.2f GB\n", ok ? "drawn" : "FAILED", worst, gpu.allocated.load() / 1e9);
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
    bool offer = false; // the first launch's card, over the title
    auto shoot = [&](const std::string& name) {
        g.draw(ui, w, h, -1, -1);
        if (offer)
            ui.offerCard(1);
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
    static const char* const WORDS[NPLAY] = {"score", "race", "trial", "slalom", "practice", "freeride", "checkpoint", "knockout", "lessons"};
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
    if (gPlay < 0 || gPlay == PLAY_LESSONS) { // the offer, the list, then a lesson on this mountain ridden and passed
        g.menuHome();
        offer = true;
        run(1.f, "9_offer");
        offer = false;
        g.play = PLAY_LESSONS;
        g.lessons.stars[LS_CARVE] = 3, g.lessons.stars[LS_TUCK] = 2;
        run(1.4f, "9_lessons_a_menu");
        for (int at : {LS_FLIP, LS_LINK})
            if (CO.id == LESSONS[at].course) {
                g.lessonAt = at;
                g.act(A_START);
                LessonRider rider;
                const std::string a = std::string("9_lessons_") + LESSONS[at].id;
                for (int i = 0; i < 60 * 60 && g.lesson.state == LessonRun::GOING; i++) {
                    g.tick(dt, rider.ride(g.sim, g.lesson, g.field));
                    if (i % 2 == 0 || gDlss > 0)
                        shoot(i == 90 ? a + "_b_riding" : "");
                }
                for (int i = 0; i < 50; i++) {
                    g.tick(dt, Input());
                    shoot("");
                }
                shoot(a + "_c_done");
                g.menuHome();
                g.play = PLAY_LESSONS;
            }
    }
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
    t.runs = 3, t.falls = 2, t.metres = 4321, t.air = 2.75f, t.trick = 9000, t.trickName = "Backside 720 mute", t.specials = 0x205;
    t.save(write, [&](const std::string& k, const std::string& v) { words[k] = v; });
    Totals u;
    u.load(read, [&](const std::string& k) { return words[k]; });
    check(u.runs == 3 && u.falls == 2 && u.metres == 4321 && u.air == 2.75f && u.trick == 9000 && u.trickName == t.trickName && u.specials == 0x205 && u.specialCount() == 3, "totals survive the file", "%d runs", u.runs);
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
    Tally z;
    MountainRecord full;
    full.goals = 1023;
    for (int i = 0; i < 4; i++)
        z.mountain(full, 10);
    check(!z.open(12) && z.goals == 40 && jacketNeeds(12) == "5 stars", "four stars are not five", "%d goals", z.goals);
    z.mountain(full, 10);
    check(z.open(12) && !z.open(13) && z.open(14), "five stars, and every mountain counted has one", "%d stars", z.stars);
    z.mountain(MountainRecord(), 10);
    check(!z.open(14), "not while one is unfinished", "%d of %d", z.stars, z.mountains);
}

// mountains as prizes (Unlock.h): what each settings file opens, and that nobody can be stuck
static void unlockTest() {
    int shown = 0, strays = 0;
    for (const Course& c : gCourses)
        if (!c.hidden) {
            shown++;
            const bool starter = std::any_of(std::begin(MAP_STARTERS), std::end(MAP_STARTERS), [&](const char* s) { return c.id == s; });
            strays += starter == (mapPrize(c.id) != nullptr);
        }
    check(!strays && shown == NPRIZE + (int)std::size(MAP_STARTERS), "every mountain is open from the start or has a prize", "%d shown, %d wrong", shown, strays);
    int easier = 0;
    for (int i = 0; i < NPRIZE; i++)
        for (int j = 0; j < i; j++)
            easier += MAP_PRIZES[j].by == MAP_PRIZES[i].by && MAP_PRIZES[j].need >= MAP_PRIZES[i].need;
    check(!easier, "the prizes get harder", "%d out of order", easier);
    int lessonsShut = 0;
    for (const Lesson& l : LESSONS)
        lessonsShut += mapPrize(l.course) != nullptr;
    check(!lessonsShut, "the lessons are on open mountains", "%d", lessonsShut);
    // a settings file as text, and what is open when the game is started on it
    std::map<std::string, std::string> ini;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ini.find(k); return i == ini.end() ? d : atoi(i->second.c_str()); };
    const WriteInt write = [&](const std::string& k, int v) { ini[k] = std::to_string(v); };
    auto start = [&](const char* text) {
        ini.clear();
        for (std::string rest = text; !rest.empty();) {
            const size_t end = rest.find('\n'), eq = rest.find('=');
            ini[rest.substr(0, eq)] = rest.substr(eq + 1, end - eq - 1);
            rest = end == std::string::npos ? "" : rest.substr(end + 1);
        }
    };
    Unlocks u;
    auto open = [&] {
        Career c;
        c.load(read);
        Tally t = gatherRecords(read, "").tally;
        t.seasons = c.passed;
        openFromFile(u, t, c, ini.count("course") ? ini["course"] : "", read, write);
        int n = 0;
        for (const Course& q : gCourses)
            n += !q.hidden && u.open(q.id);
        return n;
    };
    start("lessonsOffered=1\nmenuRow=1\n");
    int n = open();
    check(n == (int)std::size(MAP_STARTERS) && u.open("larkface") && !u.open("longfall") && !u.open("grindelwald"), "a new player has the first five", "%d", n);
    start("goals_grindelwald~2=22\nkicks_ravenspines~1=0\n"); // only on versions of them that have since been changed
    open();
    check(u.open("grindelwald") && u.open("ravenspines") && !u.open("zermatt"), "a mountain played before it was changed is open", "%d", (int)u.open("grindelwald"));
    start("course=amberwood\nbestScore_bruson=1200\ntrialMs_zermatt_icy=81000\ncamp_longfall=2\nsnowmen_moonpipe=3\ngoal_speed_saasblue=1\n");
    n = open();
    check(u.open("amberwood") && u.open("bruson") && u.open("zermatt") && u.open("longfall") && u.open("moonpipe") && u.open("saasblue") && !u.open("gulch"),
          "what has been played is open", "%d", n);
    check(u.fresh.empty(), "and none of it is marked new", "%zu", u.fresh.size());
    ini.erase("bestScore_bruson");
    ini["course"] = "gulch"; // a mountain only looked at on a later day wins nothing
    open();
    check(u.open("bruson") && !u.open("gulch"), "what was opened stays open", "%d", (int)u.open("bruson"));
    start("careerPassed=3\ncareerSeason=2\ncareerEvent=8\ncareerBest0=1\ncareerBest1=2\ncareerBest2=3\n");
    n = open();
    check(n == shown, "a finished career has every mountain", "%d of %d", n, shown);
    start("careerPassed=1\ncareerSeason=0\ncareerEvent=2\ncareerBest0=2\n"); // passed once, and riding it again
    open();
    check(u.open("larchbends") && u.open("bruson") && !u.open("lantern") && !u.open("zermatt"), "a career's own places are open", "%d", (int)u.open("bruson"));
    // the career alone: every event's mountain is open by the time it is next, and at the end all of them
    {
        Unlocks mine;
        Career c;
        int shut = 0;
        auto look = [&] { mine.update(prizeState(Tally(), c), nullptr, nullptr, true); };
        look();
        for (int s = 0; s < NSEASON; s++) {
            c.begin(s);
            while (!c.over()) {
                look();
                shut += !mine.open(c.stop().course);
                std::vector<Standing> third{{0, 1, true}, {1, 2, true}, {-1, 3, true}, {2, 4, true}, {3, 5, true}, {4, 6, true}};
                c.award(third);
            }
            look();
        }
        int left = 0;
        for (const MapPrize& p : MAP_PRIZES)
            left += !mine.open(p.id);
        check(!shut && !left && c.passed == NSEASON, "the career alone opens everything, third every time", "%d shut in turn, %d left, %d passed", shut, left, c.passed);
    }
    { // free play alone: medals, goals and lessons on what is open win the next
        Unlocks mine;
        for (bool more = true; more;) {
            PrizeState have;
            have.lessons = NLESSON;
            for (const Course& c : gCourses)
                if (!c.hidden && mine.open(c.id)) { // counting short: only the medals that every such mountain has
                    have.medals += c.open ? 2 : c.mode == MODE_RACE ? 4 : 1;
                    have.goals += c.open ? openOffered(chainOf(c)) : goalsOffered(c.mode);
                }
            more = !mine.update(have, nullptr, nullptr, true).empty();
        }
        int left = 0;
        for (const MapPrize& p : MAP_PRIZES)
            left += !mine.open(p.id);
        check(!left, "free play alone opens everything", "%d left", left);
    }
    { // the word of a prize, the option, and the mark until it has been ridden
        ini.clear();
        Unlocks mine;
        PrizeState s;
        s.medals = 2;
        auto got = mine.update(s, nullptr, write, true);
        check(got.size() == 1 && got[0] == "grindelwald" && mine.fresh.count("grindelwald") && ini["mapNew_grindelwald"] == "1", "two medals win Grindelwald", "%zu", got.size());
        check(prizeText(s, *mapPrize("lantern")) == "2 of 4 medals", "progress to the next", "%s", prizeText(s, *mapPrize("lantern")).c_str());
        mine.ridden("grindelwald", write);
        Unlocks again;
        again.load(read);
        check(again.open("grindelwald") && again.fresh.empty() && !again.open("lantern"), "kept, and new no longer", "%zu", again.fresh.size());
        again.all = true;
        check(again.open("gulch") && again.open("a-mountain-of-your-own"), "All mountains open", "%d", 0);
    }
}

// ================================================================ --test-kit: riders, boards and the career
static void careerTest() {
    std::map<std::string, int> ints;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ints.find(k); return i == ints.end() ? d : i->second; };
    const WriteInt write = [&](const std::string& k, int v) { ints[k] = v; };
    Career c;
    c.load(read);
    check(!c.season && !c.at && !c.passed && c.open() == 0, "an old file starts the career", "season %d event %d", c.season, c.at);
    int all = 0;
    for (const Season& s : SEASONS)
        all += (int)s.stops.size();
    check(all == 21, "three seasons, twenty-one events", "%d", all);
    const std::vector<Standing> win{{-1, 1, true}, {0, 2, true}, {1, 3, true}, {2, 4, true}, {3, 5, true}, {4, 6, true}};
    const std::vector<Standing> lose{{2, 1, true}, {9, 1.5f, true}, {0, 2, true}, {1, 3, true}, {3, 5, true}, {4, 6, true}, {-1, 7, true}};
    c.award(win);
    check(c.beat && c.place[0] == 1 && c.pts[0] == 10, "beating the rival counts", "%d points", c.pts[0]);
    c.award(lose);
    check(!c.beat && c.place[1] == 6 && c.pts[0] == 11 && c.pts[3] == 3 + 10, "only the six score", "rival %d", c.pts[3]);
    c.save(write);
    Career d;
    d.load(read);
    check(d.at == 2 && d.pts[0] == 11 && d.place[1] == 6 && !d.beat && d.season == 0, "a career survives the file", "event %d", d.at);
    while (!c.over())
        c.award(win);
    check(c.passed == 1 && c.best[0] == 1 && c.open() == 1, "third or better passes", "place %d", c.finish());
    c.next();
    check(c.season == 1 && !c.at && !c.pts[0], "on to the next season", "season %d", c.season);
    while (!c.over())
        c.award(lose);
    check(c.passed == 1 && c.best[1] == 6, "last does not pass", "place %d", c.finish());
    c.next();
    check(c.season == 1 && !c.at, "so it is ridden again", "season %d", c.season);
    for (int s = 0; s < 2; s++) {
        while (!c.over())
            c.award(win);
        c.next();
    }
    check(c.passed == 3 && c.season == 2, "the career can be finished", "passed %d", c.passed);

    Tally none, rich;
    check(boardsOpen(none) == 1u && ridersOpen(none) == 1u, "the plain board and own rider", "%u %u", boardsOpen(none), ridersOpen(none));
    rich.golds = 8, rich.silvers = 4, rich.snowmen = 20, rich.goals = 12, rich.seasons = 3;
    check(boardsOpen(rich) == (1u << NBOARD) - 1 && ridersOpen(rich) == (1u << NRIDER) - 1, "results open the rest", "%u %u", boardsOpen(rich), ridersOpen(rich));
    Tally old; // medals won before there were boards
    MountainRecord r;
    r.medal[PLAY_SCORE] = 1, r.medal[PLAY_RACE] = 1, r.medal[PLAY_TRIAL] = 3, r.goals = 1023, r.men = 31;
    old.add(r);
    check(old.goals == 10 && old.snowmen == 5 && boardOpen(old, 1) && boardOpen(old, 4) && riderOpen(old, STAND_IN), "old results count at once", "%d goals", old.goals);
    int sum = 0;
    bool fair = true;
    for (const RiderCard& k : RIDERS) {
        sum = k.speed + k.turning + k.air + k.balance;
        fair &= !sum && std::abs(k.speed) <= 6 && std::abs(k.turning) <= 6 && std::abs(k.air) <= 6 && std::abs(k.balance) <= 6;
    }
    check(fair, "every rider adds up the same", "%d", sum);
    const std::string mika = PEOPLE[0].name;
    seatRider(1);
    bool once = true;
    for (int i = 1; i < NPEOPLE; i++)
        once &= mika != PEOPLE[i].name;
    check(!std::strcmp(PEOPLE[0].name, "Tama") && once && Career::stands(3, 0) && !Career::stands(1, 0), "someone else takes your place", "%s", PEOPLE[0].name);
    seatRider(0);
    check(mika == PEOPLE[0].name, "and gives it back", "%s", PEOPLE[0].name);
    check(kitCode(0, 0) == 0 && kitNote(kitCode(2, 7)) == "on the Hornet, as Yuna" && kitNote(kitCode(0, 0, true)) == "with stats" && kitNote(kitCode(0, 1)) == "on the Razorline", "records note the kit", "%s", kitNote(kitCode(2, 7)).c_str());
}
static void statsTest() {
    std::map<std::string, int> ints;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ints.find(k); return i == ints.end() ? d : i->second; };
    const WriteInt write = [&](const std::string& k, int v) { ints[k] = v; };
    const int none[NSTAT] = {};
    const Kit a = makeKit(0, 0, none), plain;
    check(!std::memcmp(&a, &plain, sizeof a), "no steps is the neutral kit", "bit for bit");
    Stats s;
    s.load(read, write);
    check(s.unspent(0) == GIFT && !s.spent(0), "a new rider has a small gift", "%d", s.unspent(0));
    check(s.earn(0, "goal_halden_1") && !s.earn(0, "goal_halden_1") && !s.earn(2, "goal_halden_1") && s.earn(2, "goal_halden_2"), "a point is paid once only", "%d and %d", s.earned[0], s.earned[2]);
    Stats t;
    t.load(read, write);
    check(!t.earn(0, "goal_halden_1") && t.earned[0] == 1 && t.earned[2] == 1, "once, even after a restart", "%d", t.earned[0]);
    int bought = 0;
    for (int i = 0; i < 9; i++)
        bought += t.add(0, 0, 1);
    check(bought == GIFT + 1 && !t.unspent(0) && t.unspent(2) == GIFT + 1, "points are each rider's own", "%d bought", bought);
    Stats u;
    u.load(read, write);
    check(u.step[0][0] == bought, "stats survive the file", "%d", u.step[0][0]);
    u.add(0, 0, -1);
    u.respec(0);
    check(u.unspent(0) == GIFT + 1 && !u.spent(0), "re-spec hands all back", "%d", u.unspent(0));
    for (int i = 0; i < 200; i++)
        u.earn(1, "x" + std::to_string(i));
    for (int i = 0; i < NSTAT; i++)
        for (int k = 0; k < 20; k++)
            u.add(1, i, 1);
    check(u.spent(1) == NSTAT * STEPS, "ten steps each and no more", "%d", u.spent(1));
    int goals = 0;
    for (const Season& se : SEASONS)
        for (const CareerStop& c : se.stops)
            goals += (int)Career::goals(c).size();
    check(goals >= 60 && goals <= NSTAT * STEPS, "career goals fill most of the steps", "%d", goals);
    RunFacts f;
    f.place = 3, f.finished = true, f.falls = 1, f.gates = 10, f.of = 10;
    check(goalMet(CG_TOP3, f) && !goalMet(CG_FIRST, f) && goalMet(CG_GATES, f) && !goalMet(CG_NOFALL, f) && !goalMet(CG_PUTDOWN, f), "goals are judged on what was done", "place %d", f.place);
    bool more = true;
    for (int i = 0; i < NSTAT; i++) {
        int one[NSTAT] = {};
        one[i] = STEPS;
        const float up = statPct(makeKit(0, 0, one), i);
        more &= up >= 12 && up <= 26;
        printf("      %-10s full bar %+.1f%%\n", STATS[i].name, up);
    }
    check(more, "a full bar is felt, not silly", "12 to 26 per cent");
}
// each stat moves the ride its own way
static void statsDo(World& W) {
    auto fresh = [&](int stat, float spd) {
        int st[NSTAT] = {};
        if (stat >= 0)
            st[stat] = STEPS;
        Sim s;
        s.deep = true;
        s.kit = makeKit(0, 0, st);
        s.reset(&W);
        s.start();
        place(s, W, W.xc(120), 120, spd, W.spineYaw(124));
        return s;
    };
    auto fast = [&](int stat) {
        Sim s = fresh(stat, 22);
        Input in;
        in.up = 1;
        runFor(s, 2.5f, in);
        return s.spd;
    };
    auto turned = [&](int stat) {
        Sim s = fresh(stat, 12);
        Input in;
        in.steer = 1;
        const float was = s.yaw;
        runFor(s, .45f, in);
        return std::fabs(wrapA(s.yaw - was));
    };
    auto pop = [&](int stat) {
        Sim s = fresh(stat, 12);
        Input in;
        in.jump = true;
        runFor(s, .5f, in);
        float top = 0;
        for (int i = 0; i < 240; i++) {
            s.step(Input());
            top = mx(top, s.air ? s.height : 0.f);
        }
        return top;
    };
    auto spun = [&](int stat) {
        Sim s = fresh(stat, 14);
        s.air = s.big = true;
        s.p.y += 30;
        s.v = v3(std::sin(s.dir) * 14, 8, std::cos(s.dir) * 14);
        Input in;
        in.steer = 1;
        runFor(s, .6f, in);
        return std::fabs(s.spin);
    };
    auto fallen = [&](int stat) {
        Sim s = fresh(stat, 14);
        s.crash("test");
        return s.tumbleT;
    };
    check(fast(0) > fast(-1), "speed", "%.2f then %.2f", fast(-1), fast(0));
    check(turned(1) > turned(-1), "turning", "%.3f then %.3f", turned(-1), turned(1));
    check(pop(2) > pop(-1), "pop", "%.2f then %.2f m", pop(-1), pop(2));
    check(spun(3) > spun(-1), "spin", "%.2f then %.2f", spun(-1), spun(3));
    check(fallen(7) < fallen(-1), "toughness: up sooner", "%.2f then %.2f s", fallen(-1), fallen(7));
    // flips, rails and landings act through one number each, read where the sim uses it
    check(fresh(4, 1).kit.flip > 1 && fresh(5, 1).kit.rail < 1 && fresh(6, 1).kit.land > 0, "flips, balance, landing", "in the kit");
}
static void wardrobeTest(World& W) {
    // the rail and the outfits: every id a real one
    bool fine = true;
    for (const TopItem& t : TOPS)
        fine &= t.style >= 0 && t.style < NTOP && t.pat >= 0 && t.pat < NPAT && t.need >= J_FREE && t.need <= J_STARS;
    for (const LegItem& t : LEGS)
        fine &= t.style >= 0 && t.style < NLEGS && t.pat >= 0 && t.pat < NPAT;
    for (const HeadItem& t : HEADS)
        fine &= t.style >= 0 && t.style < NHEAD;
    for (const BootItem& t : BOOTITEMS)
        fine &= t.style >= 0 && t.style < NBOOTCUT;
    for (const GloveItem& t : GLOVES)
        fine &= t.style >= 0 && t.style < NGLOVE;
    for (const BagItem& t : BAGS)
        fine &= t.style >= 0 && t.style < NBAGCUT;
    check(fine && NTOPS < 63 && NSPONSOR < 31, "every piece is a real one", "%d tops, %d trousers, %d for the head", NTOPS, NLEGITEMS, NHEADS);
    auto real = [](const Outfit& o) {
        return o.top >= 0 && o.top < NTOP && o.pat >= 0 && o.pat < NPAT && o.legs >= 0 && o.legs < NLEGS && o.legPat >= 0 && o.legPat < NPAT && o.head >= 0 && o.head < NHEAD &&
               o.goggle >= 0 && o.goggle < NGOGGLE && o.boots >= 0 && o.boots < NBOOTS && o.gloves >= 0 && o.gloves < NGLOVES && o.bag >= 0 && o.bag < NBAGS &&
               o.sponsor >= -1 && o.sponsor < NSPONSOR && o.sticker >= -1 && o.sticker < NSPONSOR;
    };
    int good = 0;
    for (const Outfit& o : OUTFITS)
        good += real(o);
    check(good == NJACKET && NJACKET >= 16, "every ready-made outfit uses real ids", "%d of %d", good, NJACKET);
    bool all = true, own = true;
    for (int i = 0; i < NPEOPLE; i++) {
        const Outfit* o = namedOutfit(PEOPLE[i].name);
        all &= o && real(*o) && o->sponsor >= 0;
    }
    for (int i = 1; i < NRIDER; i++)
        all &= namedOutfit(RIDERS[i].name) != nullptr;
    for (int i = 0; i < NNAMED; i++)
        for (int j = i + 1; j < NNAMED; j++)
            own &= std::memcmp(&NAMED[i].o, &NAMED[j].o, sizeof(Outfit)) != 0;
    check(all && own && namedOutfit("Ghost"), "everyone else has a kit of their own, and a sponsor", "%d of them", NNAMED);
    // the settings file
    std::map<std::string, int> ints;
    const ReadInt read = [&](const std::string& k, int d) { auto i = ints.find(k); return i == ints.end() ? d : i->second; };
    const WriteInt write = [&](const std::string& k, int v) { ints[k] = v; };
    Pieces old;
    old.load(read);
    bool none = true;
    for (int v : old.v)
        none &= v == 0;
    for (int v : old.graphic)
        none &= v == 0;
    const Dress plain = dressed(OUTFITS[0], JACKETS[0].suit, old);
    check(none && plain.goldBase && plain.suit.jacket.x == ORANGE_SUIT.jacket.x && plain.bag == BAG_PACK && plain.head == HEAD_HELMET, "an old file rides in the orange it always did", "%d pieces", (int)none);
    Pieces mine, back;
    for (int p = 0; p < PC_GRAPHIC; p++)
        mine.v[p] = pieceCount(p) - 1 - (p & 1);
    for (int b = 0; b < NBOARD; b++)
        mine.graphic[b] = b % NGRAPHIC;
    mine.save(write);
    back.load(read);
    check(!std::memcmp(&mine, &back, sizeof mine), "what is worn survives the file", "%zu entries", ints.size());
    ints["wearTop"] = 999, ints["wearBag"] = -3, ints["graphic2"] = 40;
    back.load(read);
    check(!back.v[PC_TOP] && !back.v[PC_BAG] && !back.graphic[2], "nonsense in the file is the outfit's own", "%d", back.v[PC_TOP]);
    Tally none_, rich;
    rich.golds = 20, rich.silvers = 20, rich.snowmen = 40, rich.goals = 60, rich.seasons = 3, rich.lessons = 13;
    int free_ = 0, earned = 0, shut = 0;
    for (int p = 0; p < NPIECE; p++)
        for (int v = 0; v < pieceCount(p); v++)
            free_ += pieceOpen(none_, p, v), earned += !pieceOpen(none_, p, v), shut += !pieceOpen(rich, p, v);
    check(free_ > 100 && earned >= 5 && !shut, "most pieces are free, a few are earned", "%d free, %d to earn", free_, earned);
    // packed for the GPU: whole numbers a float holds exactly
    const Dress d = dressed(OUTFITS[3], JACKETS[3].suit, mine);
    const Worn k = pack(d);
    const uint32_t a = (uint32_t)k.wear[0].w, b = (uint32_t)k.wear[1].w;
    check((int)(a & 7) == d.top && (int)((a >> 16) & 7) == d.bag && (int)((a >> 19) & 3) == d.boot && (int)(b & 31) - 1 == d.sponsor && (uint32_t)k.wear[0].x == d.topSecond && k.wear[3].w == 1,
          "the codes come out as they went in", "%u %u", a, b);
    // the figure stays inside what the GPU can list, whatever is put on, and the forehead's lamp has room
    Sim s;
    s.reset(&W);
    const size_t room = 32 * RIDER_WORDS;
    size_t most = 0, least = 1000;
    bool finite = true;
    for (int top = 0; top < NTOP; top++)
        for (int legs = 0; legs < NLEGS; legs++)
            for (int head = 0; head < NHEAD; head++)
                for (int bag = 0; bag < NBAGCUT; bag++) {
                    Rig rig;
                    rig.cut = {top, legs, head, bag};
                    buildRider(s.cur, 0, rig);
                    most = std::max(most, rig.P.size()), least = std::min(least, rig.P.size());
                    for (const Prim& p : rig.P)
                        finite &= std::isfinite(p.o.x + p.o.y + p.o.z + p.e.w) && std::isfinite(p.X.x + p.Y.y + p.Z.z);
                }
    check(finite && most + 2 <= room, "every mix of pieces fits", "%zu to %zu shapes of %zu", least, most, room);
}
// one rider alone on this mountain, on a given kit
static Sim kitRide(World& W, int play, const Kit& kit, bool flips = false) {
    Sim s;
    s.kit = kit;
    s.rival = s.deep = true;
    s.play = play;
    s.reset(&W);
    s.start();
    for (int i = 0; s.phase == RIDE && i < 120 * 700; i++) {
        s.step(autopilot(s, play == PLAY_SCORE || play == PLAY_TRIAL, 0, flips));
        s.stamps.clear();
        s.pulse = Pulse();
    }
    return s;
}
static std::unique_ptr<World> raiseWorld(const char* id) {
    const int c = findCourse(id);
    if (c < 0 || !pickCourse(c))
        return nullptr;
    auto W = std::make_unique<World>();
    W->buildCourse();
    W->buildRange();
    W->buildSurface();
    W->plantNear();
    return W;
}
static void boardsDo(World& W) {
    // on the start of the mountain, so every board gets the same snow
    auto fresh = [&](int b, float spd) {
        Sim s;
        s.deep = true;
        s.kit = makeKit(0, b);
        s.reset(&W);
        s.start();
        place(s, W, W.xc(120), 120, spd, W.spineYaw(124));
        return s;
    };
    float fast[NBOARD], deep[NBOARD], turned[NBOARD], high[NBOARD], stands[NBOARD];
    const int day = SNOWDAY;
    for (int b = 0; b < NBOARD; b++) {
        Input tuck;
        tuck.up = 1;
        SNOWDAY = SNOW_NATURAL;
        fast[b] = 0; // over several stretches, so that one bump does not decide it
        Sim s;
        for (float z : {120.f, 260.f, 400.f, 540.f, 680.f}) {
            s = fresh(b, 22);
            place(s, W, W.xc(z), z, 24, W.spineYaw(z + 4));
            runFor(s, 1.5f, tuck);
            fast[b] += s.spd / 5;
        }
        SNOWDAY = SNOW_POWDER;
        s = fresh(b, 16);
        runFor(s, 2.5f, tuck);
        deep[b] = s.spd;
        SNOWDAY = SNOW_NATURAL;
        s = fresh(b, 12);
        Input turn;
        turn.steer = 1;
        const float was = s.yaw;
        runFor(s, .45f, turn);
        turned[b] = std::fabs(wrapA(s.yaw - was));
        s = fresh(b, 12);
        Input load;
        load.jump = true;
        runFor(s, .5f, load);
        float top = 0;
        for (int i = 0; i < 240; i++) {
            s.step(Input());
            top = mx(top, s.air ? s.height : 0.f);
        }
        high[b] = top;
        // the worst a landing can be out and still be ridden away
        stands[b] = 0;
        for (float off = .3f; off < 1.6f; off += .02f) {
            s = fresh(b, 14);
            s.air = s.big = true;
            s.airT = 1;
            s.spin = off;
            s.p.y += .02f;
            s.v = v3(std::sin(s.dir) * 14, -3, std::cos(s.dir) * 14);
            s.land();
            if (s.crashes)
                break;
            stands[b] = off;
        }
        printf("      %-12s fast %.2f   powder %.2f   turned %.3f   pop %.2f m   landing %.2f\n", BOARDS[b].name, fast[b], deep[b], turned[b], high[b], stands[b]);
    }
    SNOWDAY = day;
    check(fast[4] > fast[0] && fast[7] > fast[0] && fast[2] < fast[0], "the racer runs, the soft one not", "%.2f %.2f %.2f", fast[4], fast[0], fast[2]);
    check(deep[3] > deep[0] && deep[0] > deep[1], "the powder board floats", "%.2f %.2f %.2f", deep[3], deep[0], deep[1]);
    check(turned[1] > turned[0] && turned[0] > turned[4] && turned[0] > turned[3], "the carver comes round", "%.3f %.3f %.3f", turned[1], turned[0], turned[4]);
    check(high[6] > high[0] && high[0] > high[4], "pop is pop", "%.2f %.2f %.2f m", high[6], high[0], high[4]);
    check(stands[5] > stands[0] && stands[0] > stands[7], "steady lands, extreme does not", "%.2f %.2f %.2f", stands[5], stands[0], stands[7]);
}
static int kitTest() {
    gFail = 0;
    const Kit n = makeKit(0, 0), plain;
    check(!std::memcmp(&n, &plain, sizeof n), "own rider and plain board", "the neutral kit");
    careerTest();
    unlockTest();
    statsTest();
    // every career event can be ridden where it is set
    int bad = 0;
    for (const Season& s : SEASONS)
        for (const CareerStop& t : s.stops) {
            auto W = raiseWorld(t.course);
            if (!W || !canPlay(t.play, *W))
                bad++, printf("      cannot ride %s at %s\n", PLAY_NAMES[t.play], t.course);
        }
    check(!bad, "every career event can be ridden", "%d cannot", bad);
    // and no board is the one to take everywhere: the machine rides each on four days
    struct Day {
        const char* id;
        int snow;
    };
    static const Day DAYS[4] = {{"halden", SNOW_NATURAL}, {"bruson", SNOW_NATURAL}, {"scrapyard", SNOW_NATURAL}, {"halden", SNOW_POWDER}};
    float time[4][NBOARD];
    long pts[4][NBOARD];
    int falls[4][NBOARD];
    for (int d = 0; d < 4; d++) {
        SNOWDAY = DAYS[d].snow;
        auto W = raiseWorld(DAYS[d].id);
        if (!W) {
            check(false, "mountain for the boards", "%s", DAYS[d].id);
            return 1;
        }
        if (!d) {
            boardsDo(*W);
            statsDo(*W);
            wardrobeTest(*W);
            SNOWDAY = DAYS[d].snow;
            const Sim a = kitRide(*W, PLAY_SCORE, Kit()), b = kitRide(*W, PLAY_SCORE, makeKit(0, 0));
            check(a.score == b.score && a.clock == b.clock && a.maxSpeed == b.maxSpeed, "the neutral kit rides the same", "%ld, %.3f s", b.score, b.clock);
        }
        printf("      %s, %s\n", CO.name.c_str(), SNOW_NAMES[SNOWDAY]);
        for (int b = 0; b < NBOARD; b++) {
            const Sim t = kitRide(*W, PLAY_TRIAL, makeKit(0, b)), q = kitRide(*W, PLAY_SCORE, makeKit(0, b), true);
            time[d][b] = t.phase == DONE ? t.clock : 999;
            pts[d][b] = q.score;
            falls[d][b] = t.crashes + q.crashes;
            printf("        %-12s trial %7.2f s   score %7ld   falls %d + %d\n", BOARDS[b].name, time[d][b], pts[d][b], t.crashes, q.crashes);
        }
    }
    SNOWDAY = SNOW_NATURAL;
    int wins[NBOARD] = {}, most = 0, kinds = 0;
    for (int d = 0; d < 4; d++) {
        wins[std::min_element(time[d], time[d] + NBOARD) - time[d]]++;
        wins[std::max_element(pts[d], pts[d] + NBOARD) - pts[d]]++;
    }
    for (int w : wins)
        most = std::max(most, w), kinds += w > 0;
    check(most <= 5 && kinds >= 3, "no board wins everywhere", "%d boards win something, the best %d of 8", kinds, most);
    printf(gFail ? "%d FAILED\n" : "kit: all passed\n", gFail);
    return gFail ? 1 : 0;
}

// ================================================================ --test-lessons
// A lesson ridden as the window rides it, by the scripted rider or by nobody at all
static LessonRun rideLesson(World& W, int at, bool keys, bool hands, float* took) {
    Sim s;
    s.deep = true;
    s.play = PLAY_LESSONS;
    s.reset(&W);
    s.topples = true;
    s.start();
    Field f;
    f.begin(&W, s, PLAY_LESSONS, 1);
    LessonRun run;
    run.start(at, keys, s, f);
    LessonRider rider;
    for (int i = 0; i < 120 * 90 && run.state == LessonRun::GOING; i++) {
        const Input in = hands ? rider.ride(s, run, f) : Input();
        s.step(in);
        s.stamps.clear();
        if (!f.r.empty())
            f.step(s, Sim::DT);
        run.step(s, in, f);
        if (run.relight && s.tumbleT <= 0)
            run.relight = false, s.aurora = run.lesson().secs, s.glowM = 1;
        s.pulse = Pulse();
    }
    if (took)
        *took = run.t;
    return run;
}
static int lessonsTest() {
    static World W;
    std::string built;
    int builtSnow = -1;
    for (int i = 0; i < NLESSON; i++) {
        const Lesson& l = LESSONS[i];
        const int c = findCourse(l.course);
        if (c < 0) {
            check(false, l.name, "no course called %s", l.course);
            continue;
        }
        if (built != l.course || builtSnow != l.snow) {
            SNOWDAY = l.snow;
            pickCourse(c);
            W.buildCourse();
            W.buildRange();
            W.buildSurface();
            W.plantNear();
            W.plantFar();
            built = l.course, builtSnow = l.snow;
        }
        for (int keys = 0; keys <= (i == LS_SNOW); keys++) {
            float took = 0;
            const LessonRun run = rideLesson(W, i, keys, true, &took);
            const std::string what = std::string(l.name) + (keys ? ", on keys" : "");
            check(run.state == LessonRun::PASSED && took <= l.secs, what.c_str(), "%.1f s of %.0f, %d stars, %.1f of %.0f", took, l.secs, run.stars(), run.got, run.need());
        }
        const LessonRun none = rideLesson(W, i, false, false, nullptr);
        check(none.state == LessonRun::FAILED && !none.remark.empty(), "doing nothing does not pass it", "%.1f of %.0f: %s", none.got, none.need(), none.remark.c_str());
    }
    // progress, kept in the settings file and read back
    std::map<std::string, int> ini;
    const ReadInt read = [&](const std::string& k, int d) { return ini.count(k) ? ini[k] : d; };
    const WriteInt write = [&](const std::string& k, int v) { ini[k] = v; };
    LessonBook a, b;
    a.load(read);
    check(!a.done() && !a.offered && a.first() == 0, "a new player has none, and no offer yet", "%d done", a.done());
    a.keep(LS_JUMP, 2, write);
    a.keep(LS_JUMP, 1, write); // the best is kept
    a.keep(LS_CARVE, 3, write);
    write("lessonsOffered", 1);
    b.load(read);
    check(b.done() == 2 && b.stars[LS_JUMP] == 2 && b.stars[LS_CARVE] == 3 && b.offered && b.first() == LS_TUCK, "stars are saved and read back", "%d done", b.done());
    Tally y;
    const int jacket = NJACKET - 1;
    y.lessons = NLESSON - 1;
    const bool shut = !y.open(jacket);
    y.lessons = NLESSON;
    check(shut && y.open(jacket) && JACKETS[jacket].need == J_LESSONS && JACKETS[jacket].count == NLESSON, "every lesson earns the jacket", "%s", JACKETS[jacket].name);
    check(savedPlay(PLAY_LESSONS) == 9 && playSaved(9) == PLAY_LESSONS && savedPlay(PLAY_KNOCKOUT) == 8 && savedPlay(NPLAY) == 6, "the saved mode number", "lessons %d", savedPlay(PLAY_LESSONS));
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

// The camera drone and the snowmobile, rendered offline under a ride. Each render is the same ride with and without the one sound, so
// the difference is that sound alone (the mix is linear here, bar the limiter, which only acts near full scale).
struct SoundRun {
    std::vector<float> out;
};
static SoundRun soundRun(const float drone[3], const float snow[3], float effects, int seconds = 2) {
    SoundRun r;
    SnowAudio a; // never started: rendered by hand
    a.volumes(1, effects, .7f, 1);
    std::vector<float> buf(480 * 2);
    const int blocks = seconds * 100;
    for (int b = 0; b < blocks; b++) {
        const int k = b < blocks / 3 ? 0 : b < 2 * blocks / 3 ? 1 : 2;
        a.update(12.f, 0.f, 0.f, false, 0.f, 0.f, false, false, false, 1, false);
        a.drone(drone[k], 0.f);
        a.snowmobile(snow[k], 0.f);
        a.renderOffline(buf.data(), 480);
        r.out.insert(r.out.end(), buf.begin(), buf.end());
    }
    return r;
}
static double rmsOf(const std::vector<float>& x) {
    double s = 0;
    for (float v : x)
        s += (double)v * v;
    return std::sqrt(s / std::max<size_t>(1, x.size()));
}
static float peakOf(const std::vector<float>& x) {
    float p = 0;
    for (float v : x)
        p = std::max(p, std::fabs(v));
    return p;
}
static std::vector<float> minus(const std::vector<float>& a, const std::vector<float>& b) {
    std::vector<float> d(a.size());
    for (size_t i = 0; i < a.size(); i++)
        d[i] = a[i] - b[i];
    return d;
}
// Amplitude of one tone in a left-channel signal (Goertzel), for a look at the spectrum.
static double toneAt(const std::vector<float>& x, double hz) {
    const double w = 2. * 3.14159265358979 * hz / 48000., c = 2. * std::cos(w);
    double s1 = 0, s2 = 0;
    for (size_t i = 0; i < x.size(); i += 2) {
        const double s0 = x[i] + c * s1 - s2;
        s2 = s1, s1 = s0;
    }
    return 2. * std::sqrt(std::max(0., s1 * s1 + s2 * s2 - c * s1 * s2)) / (x.size() / 2.);
}
static void soundTest() {
    const float none[3] = {0, 0, 0}, drone10[3] = {soundLevel(LifeSound{10.f, 0.f}, 90), soundLevel(LifeSound{10.f, 0.f}, 90), soundLevel(LifeSound{10.f, 0.f}, 90)};
    const float snow100[3] = {soundLevel(LifeSound{100.f, 0.f}, 220), soundLevel(LifeSound{100.f, 0.f}, 220), soundLevel(LifeSound{100.f, 0.f}, 220)};
    const float snow230[3] = {soundLevel(LifeSound{230.f, 0.f}, 220), soundLevel(LifeSound{230.f, 0.f}, 220), soundLevel(LifeSound{230.f, 0.f}, 220)};
    const float snowFull[3] = {1.f, 1.f, 1.f}, snowSome[3] = {.3f, .3f, .3f};
    const SoundRun wind = soundRun(none, none, 1.f);
    const SoundRun d10 = soundRun(drone10, none, 1.f);
    const auto dr = minus(d10.out, wind.out);
    const double rDrone = rmsOf(dr), rWind = rmsOf(wind.out);
    bool finite = true;
    for (float v : d10.out)
        finite &= std::isfinite(v);
    check(rDrone > .001 && rDrone < .03 && peakOf(dr) < .2f, "drone at 10 m, sane level", "rms %.4f, peak %.3f", rDrone, peakOf(dr));
    check(rDrone < .5 * rWind, "drone under the wind of riding", "drone rms %.4f, wind rms %.4f", rDrone, rWind);
    check(soundLevel(LifeSound{90.f, 0.f}, 90) == 0 && soundLevel(LifeSound{}, 90) == 0, "drone gone by 90 m, and unset is silent", "level at 90 m %.3f", soundLevel(LifeSound{90.f, 0.f}, 90));
    const SoundRun dOff = soundRun(none, none, 1.f);
    check(peakOf(minus(dOff.out, wind.out)) == 0.f, "nothing set, nothing heard", "peak %.6f", peakOf(minus(dOff.out, wind.out)));
    // Clicks: the drone comes on for the middle third and goes off again.
    const float onOff[3] = {0, drone10[0], 0};
    const SoundRun click = soundRun(onOff, none, 1.f);
    const auto cd = minus(click.out, wind.out);
    float jump = 0;
    for (size_t i = 2; i < cd.size(); i += 2) // the left ear
        jump = std::max(jump, std::fabs(cd[i] - cd[i - 2]));
    check(jump < .2f, "no click switching on or off", "largest step %.4f", jump);
    // The effects slider takes it, as it takes every effect.
    const SoundRun quiet = soundRun(drone10, none, 0.f), quietWind = soundRun(none, none, 0.f);
    check(peakOf(minus(quiet.out, quietWind.out)) < 1e-6f, "the effects slider takes the drone", "peak %.2g", peakOf(minus(quiet.out, quietWind.out)));
    // Snowmobile: heard at 100 m, silent from 220 m, louder under power.
    const SoundRun s100 = soundRun(none, snow100, 1.f), sFull = soundRun(none, snowFull, 1.f), sSome = soundRun(none, snowSome, 1.f), s230 = soundRun(none, snow230, 1.f);
    const double rs100 = rmsOf(minus(s100.out, wind.out)), rFull = rmsOf(minus(sFull.out, wind.out)), rSome = rmsOf(minus(sSome.out, wind.out));
    check(rs100 > .0005 && peakOf(minus(s100.out, wind.out)) < .3f, "snowmobile at 100 m, sane level", "rms %.4f", rs100);
    check(rFull > 1.5 * rSome, "snowmobile louder under power", "full %.4f, part %.4f", rFull, rSome);
    check(peakOf(minus(s230.out, wind.out)) == 0.f, "snowmobile silent from 220 m", "peak %.6f", peakOf(minus(s230.out, wind.out)));
    // A look at the spectrum of the drone at 10 m: the buzz sits near 200 Hz with its harmonics above.
    const double f200 = toneAt(dr, 200.6), f60 = toneAt(dr, 60), f2k = toneAt(dr, 2010), f3k = toneAt(dr, 3000);
    check(f200 > 3 * f60 && f200 > 3 * f3k && f2k > 0, "drone spectrum: 200 Hz buzz, harmonics to 2 kHz", "200 Hz %.5f, 60 Hz %.5f, 2 kHz %.5f, 3 kHz %.5f", f200, f60, f2k, f3k);
    check(finite, "no NaN in the drone render", "%zu samples", d10.out.size());
}

#include "LoudTest.h"
#include "ItemsTest.h"
#include "UpdateTest.h" // --test-update

// ================================================================ --test-options
// one list in one running order, gone on with where it stopped; and the D-pad's left that skips
static void musicTest() {
    namespace fs = std::filesystem;
    for (Mode m : {M_RIDE, M_PAUSE, M_RESULTS, M_TITLE}) {
        Pad p;
        PadReport r;
        r.keys = PadReport::Left;
        p.sample(r);
        Input in;
        const Act a = p.frame(m, 2, in);
        check((a == A_TRACK) == (m != M_TITLE) && !in.steer, "D-pad left skips off the title, and never steers", "mode %d, act %d", (int)m, (int)a);
    }
    const std::string odd = "Bj\xC3\xB6rk \"100%\" mix.mp3";
    check(music_detail::unpackName(music_detail::packName(odd)) == odd && music_detail::packName(odd).find(' ') == std::string::npos, "a song's name kept", "%s", music_detail::packName(odd).c_str());
    std::error_code e;
    const fs::path root = fs::temp_directory_path(e) / ("downhill-music-" + std::to_string(GetCurrentProcessId())), dir = root / "music";
    fs::create_directories(dir / "menu", e);
    auto song = [&](const fs::path& p) { // twenty seconds of a quiet tone
        const uint32_t rate = 8000, n = rate * 20, bytes = n * 2, riff = bytes + 36, sixteen = 16, byteRate = rate * 2;
        const uint16_t one = 1, two = 2, bits = 16;
        if (FILE* f = _wfopen((dir / p).c_str(), L"wb")) {
            fwrite("RIFF", 1, 4, f), fwrite(&riff, 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&sixteen, 4, 1, f), fwrite(&one, 2, 1, f), fwrite(&one, 2, 1, f);
            fwrite(&rate, 4, 1, f), fwrite(&byteRate, 4, 1, f), fwrite(&two, 2, 1, f), fwrite(&bits, 2, 1, f), fwrite("data", 1, 4, f), fwrite(&bytes, 4, 1, f);
            for (uint32_t i = 0; i < n; i++) {
                const int16_t v = (int16_t)(2000 * std::sin(i * .3f));
                fwrite(&v, 2, 1, f);
            }
            fclose(f);
        }
    };
    song("a.wav"), song("B.wav"), song(fs::path("menu") / "c.wav"), song("d.wav");
    if (FILE* f = _wfopen((dir / "bb.wav").c_str(), L"wb")) { // one that cannot be played
        fputs("not a song", f);
        fclose(f);
    }
    // plays on, as the sound card would, until another song than `was` is heard
    auto heard = [](Music& m, const std::string& was) {
        std::string title, artist, file;
        float since = 0, l, r;
        for (int i = 0; i < 3000; i++) {
            for (int k = 0; k < 2048; k++)
                m.tick(l, r);
            if (m.nowPlaying(title, artist, since, &file) && file != was)
                return file;
            Sleep(2);
        }
        return std::string("(nothing)");
    };
    auto opened = [&](Music& m, const std::string& last) {
        m.resumeAfter(last);
        m.setFolder(dir.wstring());
        return heard(m, "");
    };
    std::string got;
    {
        Music m;
        got = opened(m, "");
        for (int i = 0; i < 4; i++) {
            const std::string was = got.substr(got.rfind(' ') + 1);
            m.next();
            got += " " + heard(m, was);
        }
    }
    check(got == "a.wav B.wav c.wav d.wav a.wav", "one list in name order, round and round, past a broken file", "%s", got.c_str());
    {
        Music m;
        got = opened(m, "B.wav");
    }
    check(got == "c.wav", "opened again: the song after the last one heard", "%s", got.c_str());
    fs::remove(dir / "menu" / "c.wav", e);
    {
        Music m;
        got = opened(m, "c.wav");
    }
    check(got == "d.wav", "and if that one has gone", "%s", got.c_str());
    song("ca.wav");
    {
        Music m;
        got = opened(m, "c.wav");
    }
    check(got == "ca.wav", "or another has been added", "%s", got.c_str());
    // ---- the pack the game ships with: music.dat beside the folder
    auto slurp = [](const fs::path& p) {
        std::string s;
        if (FILE* f = _wfopen(p.c_str(), L"rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
                s.append(b, n);
            fclose(f);
        }
        return s;
    };
    song("p1.wav"), song("p2.wav");
    struct One {
        std::string name, title, artist, bytes;
    };
    const std::string ogg = slurp(std::wstring(exeFolder() + L"voice\\amazing_1.ogg"));
    std::vector<One> in{{"z-last.wav", "Zed", "Somebody", slurp(dir / "p2.wav")}, {"m.ogg", "Voice", "", ogg}, {"B.wav", "Packed B", "", slurp(dir / "p1.wav")}};
    fs::remove(dir / "p1.wav", e), fs::remove(dir / "p2.wav", e);
    auto pack = [&](uint64_t wrong) {
        std::string head = "DHM1", data;
        auto num = [&](uint64_t v, int n) {
            for (int i = 0; i < n; i++)
                head += char(v >> (8 * i));
        };
        num(in.size(), 4);
        uint64_t at = 8;
        for (const One& s : in)
            at += 6 + s.name.size() + s.title.size() + s.artist.size() + 16;
        for (const One& s : in) {
            for (const std::string* w : {&s.name, &s.title, &s.artist})
                num(w->size(), 2), head += *w;
            num(at + data.size() + wrong, 8), num(s.bytes.size(), 8);
            data += s.bytes;
        }
        if (FILE* f = _wfopen((root / "music.dat").c_str(), L"wb")) {
            fwrite(head.data(), 1, head.size(), f), fwrite(data.data(), 1, data.size(), f);
            fclose(f);
        }
    };
    pack(0);
    auto round = [&](const std::string& last, int songs) { // that many songs on from there, with the first one's title
        Music m;
        std::string out = opened(m, last), title, artist;
        float since;
        m.nowPlaying(title, artist, since);
        out += " (" + title + ")";
        std::string was = out.substr(0, out.find(' '));
        for (int i = 1; i < songs; i++) {
            m.next();
            was = heard(m, was);
            out += " " + was;
        }
        return out;
    };
    if (ogg.empty())
        check(false, "a voice line to pack as an ogg", "%s", "missing");
    got = round("", 8);
    check(got == "B.wav (Packed B) m.ogg z-last.wav a.wav ca.wav d.wav B.wav m.ogg", "the pack's songs first, then the folder's, each name once", "%s", got.c_str());
    got = round("m.ogg", 1);
    check(got == "z-last.wav (Zed)", "gone on with inside the pack", "%s", got.c_str());
    got = round("ca.wav", 1);
    check(got.compare(0, 6, "d.wav ") == 0, "and in the folder", "%s", got.c_str());
    got = round("n-taken-out.ogg", 1);
    check(got == "z-last.wav (Zed)", "a song taken out of the pack", "%s", got.c_str());
    check(music_detail::readPack(root / "music.dat").size() == 3, "three songs in the pack", "%d", (int)music_detail::readPack(root / "music.dat").size());
    pack(1); // the last one now runs off the end
    check(music_detail::readPack(root / "music.dat").empty(), "a pack that points past itself is left alone", "%d", 0);
    const std::string whole = slurp(root / "music.dat");
    for (size_t cut : {size_t(0), size_t(3), size_t(9), size_t(30), whole.size() / 2}) {
        if (FILE* f = _wfopen((root / "music.dat").c_str(), L"wb")) {
            fwrite(whole.data(), 1, cut, f);
            fclose(f);
        }
        check(music_detail::readPack(root / "music.dat").empty(), "a broken pack is left alone", "cut at %d", (int)cut);
    }
    got = round("", 1);
    check(got.compare(0, 6, "a.wav ") == 0, "and the folder still plays", "%s", got.c_str());
    fs::remove_all(root, e);
}

static int optionsTest() {
    gFail = 0;
    { // looking for a controller must not hold up a frame, and never happens twice at once
        static std::atomic<int> here{-1}, asking{0}, most{0}, asked{0};
        Pads p;
        p.get = [](DWORD i, XINPUT_STATE* s) -> DWORD {
            const int n = ++asking;
            if (n > most)
                most = n;
            asked++;
            const bool there = here == (int)i;
            if (!there)
                Sleep(12);
            *s = {};
            asking--;
            return there ? ERROR_SUCCESS : ERROR_DEVICE_NOT_CONNECTED;
        };
        double slow = 0, t = 1, foundAt = 0;
        int found = 0, lost = 0;
        for (int i = 0; i < 700; i++, t += .01) { // seven seconds, a hundred frames each; the pad comes at two and goes at five
            here = t < 3 || t > 6 ? -1 : 2;
            const double a = nowS();
            const Pads::Change c = p.poll(t);
            if (c != Pads::LOST) // the one that was there has to be asked to know that it has gone
                slow = std::max(slow, nowS() - a);
            if (c == Pads::FOUND && !found++)
                foundAt = t;
            lost += c == Pads::LOST;
            Sleep(1);
        }
        check(found == 1 && p.slot < 0 && lost == 1 && foundAt > 3 && foundAt < 5.3, "a pad plugged in mid-game", "found after %.1f s, lost again when pulled out", foundAt - 3);
        check(slow < .008 && most == 1 && asked > 6, "nothing waits for the search", "longest poll %.2f ms, %d questions, %d at once", slow * 1000, asked.load(), most.load());
        while (p.search->busy)
            Sleep(1);
    }
    { // the settings file, written behind: read back at once, in order, and all of it there at the end
        wchar_t dir[MAX_PATH], file[MAX_PATH];
        GetTempPathW(MAX_PATH, dir);
        GetTempFileNameW(dir, L"dhs", 0, file);
        bool seen = true;
        {
            Saves q;
            for (int i = 0; i < 200; i++) {
                const std::wstring k = L"k" + std::to_wstring(i % 40);
                q.put(file, k, std::to_wstring(i));
                std::wstring v;
                if (q.waiting(k, v))
                    seen &= v == std::to_wstring(i);
                else
                    seen &= (int)GetPrivateProfileIntW(L"Downhill", k.c_str(), -1, file) == i;
            }
        }
        bool all = true;
        for (int i = 160; i < 200; i++)
            all &= (int)GetPrivateProfileIntW(L"Downhill", (L"k" + std::to_wstring(i % 40)).c_str(), -1, file) == i;
        DeleteFileW(file);
        check(seen && all, "no save is lost", "200 writes to 40 names, read back as they went");
    }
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
    soundTest();
    musicTest();
    loudTest();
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
    // the second announcer: a take of every line, and who speaks where
    std::string hers;
    size_t manned = 0;
    for (const auto& c : voice.clips())
        if (c.her.empty())
            hers += c.name + " ";
        else
            manned++;
    check(hers.empty(), "she has every line he has", "%zu lines, without %s", manned, hers.c_str());
    int hersN = 0, all_n = 0;
    for (const Course& c : gCourses) {
        hersN += Voice::herMountain(c.id), all_n++;
    }
    check(hersN * 5 >= all_n * 2 && hersN * 5 <= all_n * 3, "about half the mountains are hers", "%d of %d", hersN, all_n);
    check(Voice::herTurn(Voice::BY_MOUNTAIN, "bruson", false) && !Voice::herTurn(Voice::BY_MOUNTAIN, "halden", false) &&
              !Voice::herTurn(Voice::BY_MOUNTAIN, "bruson", true) && !Voice::herTurn(Voice::BY_MOUNTAIN, "my own", false) &&
              Voice::herTurn(Voice::HER, "halden", true) && !Voice::herTurn(Voice::HIM, "bruson", false),
          "who speaks: by the mountain, or the one chosen", "%s", "");
    { // a folder with one line of hers missing
        namespace fs = std::filesystem;
        const fs::path dir = fs::temp_directory_path() / L"downhill-voice-test", from = fs::path(exeFolder()) / L"voice";
        std::error_code e;
        fs::remove_all(dir, e);
        fs::create_directories(dir / L"her", e);
        fs::copy_file(from / L"go_1.ogg", dir / L"go_1.ogg", e);
        fs::copy_file(from / L"her" / L"go_1.ogg", dir / L"her" / L"go_1.ogg", e);
        fs::copy_file(from / L"two_1.ogg", dir / L"two_1.ogg", e);
        {
            Voice small;
            small.load(dir.wstring() + L"\\");
            while (!small.ready())
                Sleep(10);
            small.woman(true);
            const bool first = small.say("go", Voice::START) && small.lastWasHers();
            const bool fell = small.say("two", Voice::START) && !small.lastWasHers();
            small.woman(false);
            const bool his = small.say("go", Voice::START) && !small.lastWasHers();
            check(first && fell && his, "hers where she has it, his where she does not", "%d %d %d", first, fell, his);
        }
        fs::remove_all(dir, e);
    }
    {
        std::string last;
        bool twice = false;
        for (int i = 0; i < 40; i++) {
            voice.say("dropin", Voice::START);
            twice |= voice.lastSaid() == last;
            last = voice.lastSaid();
        }
        check(!twice, "no take twice running", "%s", last.c_str());
        voice.hush();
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
    auto lineLevel = [](const std::vector<float>& pcm) {
        std::vector<double> blocks;
        double top = 0;
        for (size_t i = 0; i + 2400 <= pcm.size(); i += 2400) {
            double sum = 0;
            for (size_t k = i; k < i + 2400; k++)
                sum += pcm[k] * pcm[k];
            blocks.push_back(sum / 2400);
            top = std::max(top, blocks.back());
        }
        double sum = 0;
        int n = 0;
        for (double b : blocks)
            if (b > top * .1)
                sum += b, n++;
        return 10 * std::log10(sum / std::max(1, n) + 1e-12);
    };
    double of[2] = {}; // the two of them, taken together
    float herTop = 0;
    for (const auto& c : voice.clips()) {
        level.push_back(lineLevel(c.pcm));
        if (c.her.empty())
            continue;
        of[0] += level.back(), of[1] += lineLevel(c.her);
        level.push_back(lineLevel(c.her));
        for (float v : c.her)
            herTop = mx(herTop, std::fabs(v));
    }
    of[0] /= mx(1.f, (float)manned), of[1] /= mx(1.f, (float)manned);
    check(std::fabs(of[0] - of[1]) < 1.5 && herTop < .99f, "she is as loud as he is, and does not clip", "him %.1f dB, her %.1f dB, her peak %.2f", of[0], of[1], herTop);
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
    for (int who = 0; who < 2; who++)
    for (const auto& c : voice.clips()) {
        const std::vector<float>& pcm = c.take(who == 1);
        voice.woman(who == 1);
        float top = 0;
        double sum = 0;
        for (float v : pcm)
            top = mx(top, std::fabs(v)), sum += v * v;
        worst = mx(worst, top), total += c.seconds(who == 1);
        peak = 0;
        unsaid += !voice.say(c.name, Voice::START);
        run(c.seconds(who == 1) + .3f);
        printf("%s %-24s %4.2f s   level %6.1f dB   peak %.2f   in the mix %.2f\n", who ? "her" : "him", c.name.c_str(), c.seconds(who == 1),
               10 * std::log10(sum / std::max<size_t>(1, pcm.size()) + 1e-12), top, peak);
        if (peak >= .95f || top >= .9f)
            check(false, "nothing clips", "%s: %.2f, %.2f in the mix", c.name.c_str(), top, peak);
    }
    voice.woman(false);
    check(!unsaid && worst < .99f, "every line plays, and none clips", "%zu lines in two voices, %.0f s, loudest %.2f", voice.clips().size(), total, worst);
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
// ================================================================ --proof-goals
// Pictures of everything the goals put on screen, at 16:9 and 4:3: the lists, a snowman being smashed, a letter, a rail marker,
// the toasts, results and records. DIR "-" plays it all through with no card and only says whether each thing happened
static int proofGoals(const char* dir) {
    const bool dry = !strcmp(dir, "-");
    static World W, W2;
    static Renderer R;
    static Game g;
    static UI ui;
    std::vector<std::pair<std::string, std::string>> names;
    for (auto& c : gCourses)
        names.push_back({c.id, c.name});
    g.courseNames = &names;
    bool ok = true;
    const float dt = 1.f / 60;
    int w = 1600, h = 900;
    std::string tag;
    MTLTexture tgt;
    auto draw = [&](const std::string& name) {
        if (dry) {
            g.sim.stamps.clear();
            return;
        }
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= !cb.failed();
        if (!name.empty()) {
            ok &= savePNG(tgt, std::string(dir) + "/" + name + "_" + tag + ".png") && ui.out.q.size() <= (size_t)Renderer::UIMAX;
            fprintf(stderr, "%s_%s: %zu quads\n", name.c_str(), tag.c_str(), ui.out.q.size());
        }
    };
    auto shot = [&](const std::string& name) { // with the HUD fully up, when riding
        if (g.mode == M_RIDE)
            g.hudA = 1, g.titleA = g.pauseA = g.resA = 0;
        draw(name);
    };
    auto expect = [&](bool got, const char* what) {
        fprintf(stderr, "%s  %s (%s)\n", got ? "ok  " : "FAIL", what, tag.c_str());
        ok &= got;
    };
    // one step, steering for a place; the autopilot does the rest. Frames are drawn so that the picture has a past
    auto ride = [&](V3 to, bool drawn) {
        Input in = autopilot(g.sim, true);
        if (!g.sim.air && g.sim.grind < 0)
            in.steer = std::clamp(wrapA(std::atan2(to.x - g.sim.p.x, mx(3.f, to.z - g.sim.p.z)) - g.sim.yaw) * 3.2f, -1.f, 1.f);
        g.tick(dt, in);
        if (drawn)
            shot("");
    };
    auto snap = [&] {
        g.body = g.sim.cur;
        g.cam.update(*g.W, g.sim, g.body, dt, (float)g.wall, true);
    };
    auto put = [&](V3 to, float back, float speed) { // on the hill, that far above a place
        World& h_ = *g.W;
        const float z = mx(3.f, to.z - back), reach = mx(0.f, h_.hw(z) - 2);
        g.sim.dropIn(h_.xc(z) + std::clamp(to.x - h_.xc(to.z), -reach, reach), z, h_.spineYaw(z), speed);
        g.sim.invuln = 0;
        snap();
    };
    auto rideUntil = [&](V3 to, const std::function<bool()>& got, float drawWithin) {
        for (int i = 0; i < 60 * 15 && !got() && g.sim.p.z < to.z + 14; i++)
            ride(to, std::hypot(to.x - g.sim.p.x, to.z - g.sim.p.z) < drawWithin);
        return got();
    };
    auto start = [&](const Goals& fresh) {
        g.play = PLAY_SCORE;
        g.menuHome();
        g.goals = fresh;
        g.burst.clear();
        g.newsAge = 9;
        g.act(A_START);
        for (int i = 0; i < 30; i++)
            g.tick(dt, Input());
    };
    const ReadInt made = [](const std::string& k, int d) { // a book part filled, three mountains with everything done
        const uint n = hashu((uint)std::hash<std::string>{}(k));
        const bool full = k.find("_halden") != std::string::npos || k.find("_bruson") != std::string::npos || k.find("_lantern") != std::string::npos;
        if (!k.compare(0, 6, "goals2"))
            return 1;
        if (!k.compare(0, 5, "goal_"))
            return full || n % 3 == 0 ? 1 : 0;
        if (!k.compare(0, 8, "snowmen_"))
            return full ? 31 : (int)(n & 31u);
        if (!k.compare(0, 5, "medal"))
            return (int)(n % 6 < 4 ? n % 6 : 0);
        return d;
    };
    static const struct { int w, h; const char* tag; } SIZES[] = {{1600, 900, "16x9"}, {1200, 900, "4x3"}};
    for (int part = 0; part < 2; part++) { // Halden, which has no rails, and then the scrapyard for those
        World& world = part ? W2 : W;
        const int c = part ? findCourse("scrapyard") : 0;
        if (c < 0 || !pickCourse(c))
            return 1;
        if (dry) {
            world.buildCourse();
            world.buildRange();
            world.buildSurface();
            world.plantNear();
            makeProps(world, PROP_FIXED);
        } else {
            if (!part && !openGpu(false))
                return 1;
            if (!R.init(&world)) {
                fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
                return 1;
            }
            R.setTier(gTier >= 0 ? gTier : TIER_FULL);
        }
        ui.where = CO.level + "   ·   " + CO.place;
        ui.courses = (int)gCourses.size();
        g.boot(&world);
        g.par.measure(world);
        g.autoReplay = false;
        g.deep = true;
        const Goals fresh = g.goals;
        for (const auto& z : SIZES) {
            w = z.w, h = z.h, tag = z.tag;
            if (!dry) {
                if (!fit(R, w, h, gDlss))
                    return 1;
                tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
            }
            if (part) { // ---- a rail: its marker, and grinding it
                size_t i = 0;
                while (i + 1 < world.rails.size() && !(railIn(fresh.reachable, i) && world.rails[i].rideOn && world.rails[i].L > 12))
                    i++;
                const World::Rail& r = world.rails[i];
                start(fresh);
                for (size_t k = 0, n = 0; k < world.rails.size() && n < 2; k++) // two done before
                    if (k != i && railIn(fresh.reachable, k))
                        railAdd(g.goals.rails, k), n++;
                put(r.a, 22, 11);
                rideUntil(r.a, [&] { return r.a.z - g.sim.p.z < 9; }, 40);
                shot("rail_marker");
                const float at = mn(1.5f, r.L * .3f);
                g.sim.dropIn(r.a.x + r.d.x * at, r.a.z + r.d.z * at, std::atan2(r.d.x, r.d.z), 9);
                g.sim.takeoff(9, 0);
                g.sim.p.y = r.top(at) + .25f;
                g.sim.airT = .1f;
                g.sim.invuln = 0;
                snap();
                for (int k = 0; k < 90 && !railIn(g.goals.rails, i); k++) {
                    Input in;
                    if (g.sim.grind >= 0)
                        in.steer = std::clamp(-(2.4f * g.sim.bal + .9f * g.sim.balV), -1.f, 1.f);
                    g.tick(dt, in);
                    shot("");
                }
                expect(railIn(g.goals.rails, i), "rail ground, and told");
                for (int k = 0; k < 12; k++) {
                    Input in;
                    if (g.sim.grind >= 0)
                        in.steer = std::clamp(-(2.4f * g.sim.bal + .9f * g.sim.balV), -1.f, 1.f);
                    g.tick(dt, in);
                    shot("");
                }
                shot("rail_toast");
                continue;
            }
            // ---- the list before the start
            g.play = PLAY_SCORE;
            g.menuHome();
            g.goals = fresh;
            g.goals.drops = 3, g.goals.kicks = 7;
            g.titleA = 1;
            g.hudA = g.pauseA = g.resA = g.optA = g.bookA = 0;
            g.modeT = 3;
            g.open = 1;
            g.cam.update(world, g.sim, g.body, dt, 1, true);
            for (int i = 0; i < 20; i++)
                g.tick(dt, Input()), draw("");
            g.modeT = 3;
            draw("title_list");
            // ---- a snowman: ahead, bursting, and what is left of him
            start(fresh);
            const V3 man = fresh.men[0].p;
            auto from = [&] { return std::hypot(man.x - g.sim.p.x, man.z - g.sim.p.z); };
            // past him on one side until the picture is taken, then in
            const V3 aside = man + rightOf(world.spineYaw(man.z)) * 3.2f;
            put(aside, 30, 11);
            rideUntil(aside, [&] { return man.z - g.sim.p.z < 8.5f; }, 30);
            shot("snowman_before");
            expect(rideUntil(man, [&] { return (g.goals.found & 1u) != 0; }, 30), "snowman smashed");
            int ticks = 0;
            for (const auto& [at, name] : {std::pair<float, const char*>{.05f, "snowman_burst_005"}, {.2f, "snowman_burst_020"}, {.6f, "snowman_burst_060"}}) {
                for (; ticks < (int)std::lround(at * 60); ticks++)
                    ride(man + headOf(g.sim.dir) * 30, true);
                shot(name);
            }
            for (int i = 0; i < 120; i++) // the pieces settle and go
                g.tick(dt, Input());
            put(man, 20, 9);
            rideUntil(man, [&] { return man.z - g.sim.p.z < 6; }, 30);
            shot("snowman_after");
            // ---- a letter: ahead, then picked up
            start(fresh);
            bool got = false;
            for (size_t k = 0; k < fresh.letters.size() && !got; k++) {
                const V3 l = fresh.letters[k];
                g.goals.spelled = 0;
                const V3 aside = l + rightOf(world.spineYaw(l.z)) * 2.6f; // so that he does not stand in front of it
                put(aside, 45, 12);
                rideUntil(aside, [&] { return l.z - g.sim.p.z < 16; }, 45);
                shot("letter_ahead");
                got = rideUntil(l, [&] { return ((g.goals.spelled >> k) & 1u) != 0; }, 35);
            }
            expect(got, "letter picked up");
            for (int i = 0; i < 10; i++)
                ride(g.sim.p + headOf(g.sim.dir) * 30, true);
            shot("letter_got");
            // ---- a goal done: the last snowman
            V3 last{};
            bool told = false;
            for (size_t k = 0; k < fresh.men.size() && !told; k++)
                for (const auto& [back, speed] : {std::pair<float, float>{30.f, 11.f}, {22.f, 14.f}, {22.f, 20.f}}) {
                    start(fresh);
                    g.goals.found = ((1u << fresh.men.size()) - 1u) & ~(1u << k);
                    last = fresh.men[k].p;
                    put(last, back, speed);
                    if ((told = rideUntil(last, [&] { return (g.goals.done & 1u) != 0; }, 30)))
                        break;
                }
            expect(told, "goal done");
            for (int i = 0; i < 24; i++)
                ride(last + headOf(g.sim.dir) * 30, true);
            shot("goal_done_toast");
            // ---- the pause list
            g.goals.drops = 3, g.goals.kicks = 7;
            g.pause();
            g.pauseA = 1;
            g.hudA = g.titleA = 0;
            draw("pause_list");
            // ---- the results, with what the run added
            start(fresh);
            for (int i = 0; i < 60 * 300 && g.mode == M_RIDE; i++) {
                g.tick(dt, autopilot(g.sim, true));
                g.sim.stamps.clear();
            }
            for (int i = 0; i < 150; i++) {
                g.tick(dt, Input());
                if (i > 130)
                    draw("");
            }
            expect(g.mode == M_RESULTS && (g.goals.added[2] || g.goals.added[3]), "results with something added");
            g.resA = 1;
            g.hudA = g.titleA = g.pauseA = 0;
            draw("results");
            // ---- the records
            g.menuHome();
            ui.book = gatherRecords(made, CO.id);
            ui.book.tot.runs = 64, ui.book.tot.falls = 37, ui.book.tot.metres = 81234, ui.book.tot.air = 3.4f;
            ui.book.tot.trick = 12480, ui.book.tot.trickName = "Backside 1080 boned stalefish";
            g.showBook = true;
            for (int i = 0; i < 60; i++)
                g.tick(dt, Input());
            g.titleA = g.bookA = 1;
            draw("records_stars");
            g.showBook = false;
            g.bookA = 0;
        }
    }
    return ok ? 0 : 1;
}

// Every letter on every mountain, or on the one named: clear of trees, and in sight from up the hill (--test-letters)
static int lettersTest(const std::string& only) {
    int bad = 0;
    for (int c = 0; c < (int)gCourses.size(); c++) {
        if (!only.empty() && c != findCourse(only))
            continue;
        if (!pickCourse(c))
            return 1;
        auto W = std::make_unique<World>();
        W->buildCourse();
        W->buildRange();
        W->buildSurface();
        W->plantNear();
        makeProps(*W, PROP_FIXED);
        Goals g;
        g.plan(*W);
        std::string seen;
        for (const V3& l : g.letters) {
            float far = 0;
            for (float sight : {25.f, 40.f, 60.f})
                if (letterClear(*W, l, sight))
                    far = sight;
            bad += far == 0;
            seen += " " + std::to_string((int)far);
        }
        fprintf(stderr, "%-14s letters seen clear from (m):%s\n", gCourses[(size_t)c].id.c_str(), g.letters.empty() ? " none here" : seen.c_str());
    }
    fprintf(stderr, bad ? "FAIL %d letters hidden\n" : "all letters in the clear\n", bad);
    return bad ? 1 : 0;
}

// ================================================================ --proof-kit: pictures of the chooser, the stats and the career
// the wardrobe on its own (OUTFIT_ONLY=1 takes only these): every outfit front and back, everyone else's kit, the boards, and some riding
static bool proofOutfits(const char* dir, Renderer& R, World& W, Game& g, UI& ui) {
    bool ok = true;
    const float dt = 1.f / 60;
    const UIBatch bare{};
    auto shot = [&](MTLTexture tgt, const std::string& name, const UIBatch& over) {
        for (int i = 0; i < 2; i++) { // twice: the first only tells the second what moved
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, over);
            cb.commit();
            cb.waitUntilCompleted();
            ok &= !cb.failed();
        }
        ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
        fprintf(stderr, "%s\n", name.c_str());
    };
    auto still = [&] {
        g.menuHome();
        for (int i = 0; i < 90; i++)
            g.tick(dt, Input());
        g.titleA = 1;
        g.hudA = g.pauseA = g.resA = g.optA = g.chooseA = g.careerA = 0;
        g.modeT = 3, g.open = 1;
        g.front = false;
    };
    g.career = Career(), g.careerRun = false, g.event = PLAY_SCORE, g.play = PLAY_RACE;
    g.tally.golds = 30, g.tally.silvers = 20, g.tally.snowmen = 40, g.tally.goals = 60, g.tally.seasons = 3, g.tally.lessons = 13, g.tally.stars = g.tally.mountains = 12;
    if (!fit(R, 420, 600, 0))
        return false;
    MTLTexture tile = R.tex2(F_OUT, 420, 600, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    still();
    g.openChooser();
    g.sheetLens = .185f, g.sheetUp = .90f;
    const float FRONT = -.55f, BACK = FRONT + PI;
    for (int j = 0; j < NJACKET; j++)
        for (int back = 0; back < 2; back++) {
            g.seeJacket = j, g.seeRider = 0, g.spun = back ? BACK : FRONT;
            shot(tile, "outfit_" + std::to_string(10 + j) + (back ? "b" : "f"), bare);
        }
    for (int r = 1; r < NRIDER; r++) {
        g.seeRider = r, g.spun = FRONT;
        shot(tile, "rider_" + std::to_string(r) + "f", bare);
    }
    g.seeRider = 0, g.seeJacket = 3;
    static const char* const PART[4] = {"head", "chest", "legs", "boots"};
    static const float UP_[4] = {1.36f, 1.05f, .60f, .24f}, LENS[4] = {.075f, .12f, .14f, .09f};
    for (int k = 0; k < 4; k++)
        for (int j : {3, 8, 13}) {
            g.seeJacket = j, g.spun = FRONT + .35f;
            g.sheetUp = UP_[k], g.sheetLens = LENS[k];
            shot(tile, std::string("close_") + PART[k] + std::to_string(10 + j), bare);
        }
    g.sheetUp = .90f, g.sheetLens = .185f, g.seeJacket = 0;
    for (int i = 0; i < 12; i++) { // pieces over the orange
        g.seenPieces = Pieces();
        g.seenPieces.v[PC_TOP] = 1 + i * 17 % NTOPS;
        g.seenPieces.v[PC_LEGS] = 1 + i * 7 % NLEGITEMS;
        g.seenPieces.v[PC_HEAD] = 1 + i % NHEADS;
        g.seenPieces.v[PC_BAG] = 1 + i % NBAGS;
        g.seenPieces.v[PC_GOGGLES] = 1 + i % NGOGGLE;
        g.seenPieces.v[PC_GLOVES] = 1 + i % NGLOVES;
        g.seenPieces.v[PC_BOOTS] = 1 + i % NBOOTS;
        g.seenPieces.v[PC_SPONSOR] = 2 + i;
        g.spun = i % 3 == 2 ? BACK - .4f : FRONT + .3f;
        shot(tile, "mix_" + std::to_string(10 + i), bare);
    }
    g.seenPieces = Pieces();
    for (int b = 0; b < NBOARD; b++) // the boards: top and base, each graphic in turn
        for (int side = 0; side < 2; side++) {
            g.seeRow = 1, g.seeBoard = b, g.sheetLens = .24f, g.sheetUp = 1.02f;
            g.seenPieces.graphic[b] = b % NGRAPHIC;
            g.seenPieces.v[PC_STICKER] = 2 + b * 2;
            g.deckTurn = side ? PI : 0;
            shot(tile, "deck_" + std::to_string(b) + (side ? "b" : "a"), bare);
        }
    g.seeRow = 0, g.sheetLens = 0, g.sheetUp = .85f, g.deckTurn = 0;
    // the screens as they are
    if (!fit(R, 1600, 900, 0))
        return false;
    MTLTexture wide = R.tex2(F_OUT, 1600, 900, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    auto screen = [&](const std::string& name) {
        g.draw(ui, 1600, 900, -1, -1);
        shot(wide, name, ui.out);
    };
    still();
    g.openChooser();
    g.chooseA = 1, g.seeRow = 3, g.spun = FRONT + .3f;
    screen("screen_chooser");
    g.piecePage = true;
    for (int row : {(int)PC_TOP, (int)PC_HEAD, (int)PC_BOOTS, (int)PC_STICKER}) {
        g.pieceRow = row;
        g.seenPieces.v[row] = row == PC_HEAD ? NHEADS : 3;
        g.deckTurn = row == PC_STICKER ? PI : 0;
        screen("screen_piece" + std::to_string(row));
    }
    g.piecePage = false, g.seenPieces = g.pieces = Pieces();
    // riding, with the rivals about
    for (int j : {0, 2, 9}) {
        still();
        g.jacket = j;
        g.careerRun = true, g.event = PLAY_RACE;
        g.go(true);
        for (int i = 0; i < 60 * (j == 0 ? 5 : j == 2 ? 14 : 27); i++)
            g.tick(dt, autopilot(g.sim, true, .5f));
        g.hudA = 0, g.titleA = 0;
        screen("ride_" + std::to_string(j));
    }
    g.jacket = 0;
    return ok;
}
static int proofKit(const char* dir) {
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
    ui.opt = &o;
    ui.where = CO.level + "   ·   " + CO.place;
    ui.courses = (int)gCourses.size();
    g.deep = true;
    g.tally.golds = 4, g.tally.snowmen = 4, g.tally.silvers = 2;
    g.boot(&W);
    g.par.measure(W);
    bool ok = true;
    const float dt = 1.f / 60;
    for (int i = 0; i < 90; i++)
        g.tick(dt, Input());
    if (const char* only = std::getenv("OUTFIT_ONLY"); only && *only == '1') {
        const bool fine = proofOutfits(dir, R, W, g, ui);
        printf(fine ? "outfit pictures written\n" : "a picture failed\n");
        return fine ? 0 : 1;
    }
    const struct { int w, h; const char* tag; } SIZES[] = {{1600, 900, "16x9"}, {1200, 900, "4x3"}};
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
            fprintf(stderr, "%s_%s\n", name.c_str(), z.tag);
        };
        auto still = [&] {
            g.menuHome();
            for (int i = 0; i < 90; i++) // the lens has to come home from wherever the last picture left it
                g.tick(dt, Input());
            g.titleA = 1;
            g.hudA = g.pauseA = g.resA = g.optA = g.chooseA = g.careerA = 0;
            g.modeT = 3;
            g.open = 1;
        };
        // each size from the same start: the results at the first size leave an event ridden
        g.career = Career(), g.stats = Stats(), g.careerRun = false;
        g.event = PLAY_SCORE;
        g.play = PLAY_RACE;
        still();
        g.stats.earned[0] = 9;
        g.front = true;
        for (int r : {(int)FR_CAREER, (int)FR_LESSONS, (int)FR_KIT}) {
            g.frontRow = r;
            shoot(r == FR_CAREER ? "front" : r == FR_KIT ? "front_kit" : "front_lessons");
        }
        g.front = false;
        shoot("ride");
        g.openChooser();
        g.chooseA = 1;
        g.seeBoard = 7, g.seeRider = 2, g.spun = .8f, g.seeRow = 0;
        shoot("chooser");
        g.statPage = true;
        g.seeRider = g.rider, g.seeBoard = 1;
        g.board = 1;
        g.stats.step[0][0] = 4, g.stats.step[0][2] = 7;
        shoot("stats");
        g.board = 0, g.statPage = false;
        still();
        g.showCareer = true;
        g.careerA = 1;
        g.career.at = 0;
        shoot("career");
        if (z.w == 1600) {
            for (int b : {1, 3, 4}) { // the boards on show, deck and then base
                still();
                g.openChooser();
                g.chooseA = 1;
                g.seeBoard = b, g.seeRow = 1, g.deckTurn = b * 1.9f;
                shoot("board" + std::to_string(b));
            }
            still();
            g.careerRun = true;
            g.event = PLAY_RACE;
            g.go(true);
            for (int i = 0; i < 60 * 300 && g.mode != M_RESULTS; i++)
                g.tick(dt, autopilot(g.sim, true, .5f));
            g.resA = 1, g.hudA = 0, g.modeT = 3;
            shoot("results");
            still();
            ui.book = gatherRecords([](const std::string&, int d) { return d; }, CO.id);
            g.showBook = true, g.bookA = 1;
            shoot("records");
            g.showBook = false, g.bookA = 0;
            still();
            g.play = PLAY_LESSONS;
            shoot("lessons");
            still();
            g.play = PLAY_SCORE;
            ui.begin(z.w, z.h, -1, -1);
            g.draw(ui, z.w, z.h, -1, -1);
            ui.offerCard(1);
            {
                MTLCommandBuffer cb = R.queue.commandBuffer();
                g.render(R, cb, tgt, ui.out);
                cb.commit();
                cb.waitUntilCompleted();
                ok &= savePNG(tgt, std::string(dir) + "/offer_" + z.tag + ".png");
            }
            still();
            g.act(A_START);
            for (int i = 0; i < 300; i++)
                g.tick(dt, autopilot(g.sim, true, 0));
            g.pause();
            g.titleA = g.hudA = 0, g.pauseA = 1;
            shoot("pause");
        }
    }
    printf(ok ? "kit pictures written\n" : "a picture failed\n");
    return ok ? 0 : 1;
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

// ================================================================ --proof-flow: pictures of the Conditions page, the locked
// mountains, the word of a prize and the screens that name the next song
static int proofFlow(const char* dir) {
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
    static Unlocks shut; // a new player's
    ui.opt = &o;
    ui.where = CO.level + "   ·   " + CO.place;
    ui.courses = (int)gCourses.size();
    g.boot(&W);
    g.par.measure(W);
    g.unlocks = &shut;
    PrizeState have;
    have.medals = 3, have.goals = 5, have.lessons = 2;
    bool ok = true;
    const float dt = 1.f / 60;
    auto course = [&](const char* id) -> const Course& {
        for (const Course& c : gCourses)
            if (c.id == id)
                return c;
        return CO;
    };
    for (int i = 0; i < 90; i++)
        g.tick(dt, Input());
    const struct { int w, h; const char* tag; } SIZES[] = {{1600, 900, "16x9"}, {1200, 900, "4x3"}};
    for (auto& z : SIZES) {
        if (!fit(R, z.w, z.h, 0))
            return 1;
        MTLTexture tgt = R.tex2(F_OUT, z.w, z.h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        auto shoot = [&](const std::string& name, const std::function<void()>& over) {
            gPadShown = true;
            g.draw(ui, z.w, z.h, -1, -1);
            if (over)
                over();
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, ui.out);
            cb.commit();
            cb.waitUntilCompleted();
            ok &= !cb.failed() && savePNG(tgt, std::string(dir) + "/" + name + "_" + z.tag + ".png");
            fprintf(stderr, "%s_%s: %zu quads\n", name.c_str(), z.tag, ui.out.q.size());
            ok &= ui.out.q.size() <= (size_t)Renderer::UIMAX;
        };
        g.menuHome();
        g.titleA = 1, g.hudA = g.pauseA = g.resA = g.optA = g.bookA = 0;
        g.modeT = 3, g.open = 1, g.options = false;
        g.cam.update(W, g.sim, g.body, dt, 1, true);
        g.cover = true;
        for (int row = 0; row < NCOND; row++) {
            static const CondView SHOW[NCOND] = {{CR_TIME, 3, 0, 0, ""}, {CR_WEATHER, 0, 3, 1, ""}, {CR_SNOW, 1, 4, 2, ""}, {CR_SURPRISE, 2, 5, 3, ""}, {CR_RIDE, -1, 2, 1, ""}};
            CondView v = SHOW[row];
            v.mountain = CO.name;
            shoot("conditions_" + std::to_string(row), [&] { drawConditions(ui, v, 1); });
        }
        shoot("locked_lantern", [&] { drawLockPage(ui, lockOf(course("lantern"), have)); });
        shoot("locked_longfall", [&] { drawLockPage(ui, lockOf(course("longfall"), have)); });
        g.cover = false;
        ui.courseNew = true;
        shoot("title_new", nullptr);
        ui.courseNew = false;
        shoot("prize_title", [&] { drawPrize(ui, {"Cedar Ladder"}, 2, 520, 1); });
        g.front = true, g.frontRow = FR_OPEN;
        const auto open = Game::openCourses();
        for (size_t i = 0; i < open.size(); i++)
            if (gCourses[(size_t)open[i]].id == "longfall")
                g.openAt = (int)i;
        shoot("front_locked", nullptr);
        g.front = false;
        ui.book = gatherRecords([](const std::string&, int d) { return d; }, CO.id);
        for (size_t i = 0, row = 0; i < gCourses.size() && row < ui.book.rows.size(); i++) {
            if (gCourses[i].hidden)
                continue;
            BookRow& r = ui.book.rows[row++];
            r.fresh = gCourses[i].id == "larkface";
            if (!shut.open(gCourses[i].id)) {
                const LockView v = lockOf(gCourses[i], have);
                r.lock = "Win it: " + v.wins + ", " + v.orElse;
            }
        }
        g.showBook = true, g.bookA = 1;
        shoot("records", nullptr);
        g.showBook = false, g.bookA = 0;
        g.act(A_START);
        for (int i = 0; i < 240; i++)
            g.tick(dt, autopilot(g.sim, true, 0));
        g.pause();
        g.titleA = g.hudA = 0, g.pauseA = 1;
        shoot("pause", [&] { ui.track("Am Stram Gram Punk", "JoshuaHudesMusic", 1, false); });
        g.options = true, g.optA = 1;
        ui.os.show();
        ui.os.setTab(T_CONTROLS);
        ui.os.row = B_TRACK;
        shoot("controls", nullptr);
        ui.os.setTab(T_RIDE);
        for (int i = 0; i < (int)ui.os.rows().size(); i++)
            if (std::string(ui.os.rows()[(size_t)i]->id) == "allOpen")
                ui.os.row = i;
        ui.os.follow();
        shoot("option_allopen", nullptr);
        g.options = false, g.optA = 0;
        g.restart();
        for (int i = 0; i < 60 * 300 && g.mode != M_RESULTS; i++) {
            g.tick(dt, autopilot(g.sim, true, 0));
            if (g.mode == M_REPLAY)
                g.restore();
        }
        g.titleA = g.hudA = g.pauseA = 0, g.resA = 1, g.modeT = 3;
        shoot("results_prize", [&] { drawPrize(ui, {"Grindelwald", "Larch Bends"}, 2, 520, 1); });
    }
    return ok ? 0 : 1;
}

// The specials in play, from the riding camera with the interface on, at two shapes of screen. What each course can show: the meter
// and the Aurora anywhere, the grind where there is a rail, the lip stand in a pipe.
static bool proofPlay(const char* dir, Renderer& R, World& W) {
    static Game g;
    static UI ui;
    static std::vector<std::pair<std::string, std::string>> names;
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
    for (int wide = 0; wide < 2; wide++) {
        const int w = wide ? 1200 : 1600, h = 900;
        if (!fit(R, w, h, gDlss))
            return false;
        MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        const std::string tail = std::string("_") + CO.id + (wide ? "_4x3" : "_16x9");
        auto shoot = [&](const std::string& name) {
            g.draw(ui, w, h, -1, -1);
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, ui.out);
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            ok &= !cb.failed();
            if (!name.empty())
                ok &= savePNG(tgt, std::string(dir) + "/play_" + name + tail + ".png");
        };
        const float dt = 1.f / 60;
        auto tick = [&](const Input& in) {
            g.tick(dt, in);
            shoot("");
        };
        auto ride = [&](float secs) {
            for (int i = 0; i < (int)(secs * 60); i++)
                tick(autopilot(g.sim, true, 0));
        };
        auto until = [&](std::function<bool()> f) {
            for (int i = 0; i < 60 * 150 && !f() && g.sim.phase != DONE; i++)
                tick(autopilot(g.sim, true, 0));
            return f();
        };
        auto begin = [&](int play) {
            g.menuHome();
            g.play = play;
            g.act(A_START);
            ride(play == PLAY_RACE ? 8.f : 4.f);
        };

        begin(PLAY_SCORE);
        g.sim.glowM = .4f;
        ride(.3f);
        shoot("meter_2_of_5");
        g.sim.glowM = 1;
        ride(.3f);
        shoot("meter_full");
        ride(3);
        g.sim.aurora = 9;
        g.sim.invuln = 30;
        ride(1);
        shoot("aurora_riding");
        until([&] { return !g.sim.air && g.sim.spd > 22 && std::fabs(g.sim.lean) > .3f; });
        g.sim.aurora = mx(g.sim.aurora, 12.f);
        ride(.2f);
        shoot("aurora_carving");
        if (until([&] { g.sim.aurora = mx(g.sim.aurora, 10.f); return g.sim.air && g.sim.big && g.sim.airT > .25f && g.sim.estimate(g.sim.p, g.sim.v) > 1.3f; })) {
            g.sim.startSpecial(2);
            for (int i = 0; i < 36 && g.sim.air; i++) {
                Input in;
                in.jump = i < 32;
                tick(in);
            }
            shoot("special_named");
            for (int i = 0; i < 240 && g.sim.air; i++)
                tick(Input());
            ride(.3f);
            shoot("special_landed");
        }
        if (!W.rails.empty()) {
            size_t at = 0;
            for (size_t i = 1; i < W.rails.size(); i++)
                if (W.rails[i].L > W.rails[at].L)
                    at = i;
            const World::Rail& q = W.rails[at];
            for (int which = 0; which < 2; which++) {
                begin(PLAY_PRACTICE);
                Sim& s = g.sim;
                s.dropIn(q.a.x, q.a.z - 2, std::atan2(q.d.x, q.d.z), 9);
                s.aurora = 15, s.invuln = 0, s.railHelp = true, s.air = s.popped = true;
                s.p = v3(q.a.x + q.d.x * .2f, q.top(.2f) + .1f, q.a.z + q.d.z * .2f);
                s.v = v3(q.d.x * 9, (q.b.y - q.a.y) / q.L * 9 - .2f, q.d.z * 9);
                s.pose(Sim::DT);
                s.prev = s.cur;
                g.body = s.cur;
                g.cam.update(W, s, g.body, .016f, (float)g.wall, true);
                for (int i = 0; i < 48; i++) {
                    Input in;
                    if (s.grind >= 0) {
                        in.steer = mx(-1, mn(1, -(2.4f * s.bal + .9f * s.balV)));
                        in.flip = i == 12 ? (which ? 1.f : -1.f) : 0.f;
                    }
                    tick(in);
                }
                shoot(std::string("rail_") + specialName(SP_TIGHTROPE + which));
            }
        }
        if (CO.mode == MODE_PIPE) {
            begin(PLAY_SCORE);
            if (until([&] { return g.sim.air && g.sim.pipeAir && g.sim.airT > .08f && g.sim.airT < .5f && g.sim.big && g.sim.estimate(g.sim.p, g.sim.v) > Sim::PLANT_TIME + .1f; })) {
                for (int i = 0; i < 24; i++) {
                    Input in = autopilot(g.sim, false, 0);
                    in.jump = false;
                    in.stance = i < 4;
                    tick(in);
                }
                shoot("lip_stand");
            } else
                fprintf(stderr, "no lip found for the lip stand\n"), ok = false;
        }
        if (canPlay(PLAY_RACE, W)) { // rivals in it show it too
            begin(PLAY_RACE);
            for (auto& q : g.field.r)
                q.s.aurora = 15;
            g.sim.aurora = 15;
            ride(.8f);
            shoot("rivals_lit");
        }
        begin(PLAY_SCORE);
        g.sim.aurora = 15;
        ride(.3f);
        g.pause();
        ui.specialList = true;
        ui.book.tot.specials = 0x2b;
        for (int i = 0; i < 40; i++)
            tick(Input());
        shoot("pause_list");
        ui.specialList = false;
        g.menuHome();
        ui.book = gatherRecords([](const std::string&, int d) { return d; }, CO.id);
        ui.book.tot.runs = 12, ui.book.tot.specials = 0x2b;
        g.showBook = true;
        for (int i = 0; i < 40; i++)
            tick(Input());
        shoot("records");
        g.showBook = false;
    }
    return ok;
}

#include "LoudProof.h"
#include "DocsProof.h"
#include "ItemsProof.h"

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
    for (int k = 0; k < (CO.id == "halden" ? NPOSE + Sim::NHOLD * 2 + 6 : 0); k++) { // the special tricks first
        Body b = s.cur;
        const int g = k - NPOSE;
        const bool air = g >= 0 && g < Sim::NHOLD * 2;
        std::string name;
        if (g < 0) { // held, at the point of its turn that shows most
            const bool snow = k == SP_WHIRLPOOL || k == SP_TIGHTROPE;
            b.p.y += snow ? (k == SP_TIGHTROPE ? .5f : 0.f) : 1.7f;
            b.height = snow ? 0.f : 1.7f;
            b.air = b.trick = snow ? 0.f : 1.f;
            b.grab = 0;
            b.stance = .62f;
            b.sink = 0;
            b.v.y = 0;
            b.spk = (float)(k + 1);
            b.spa = b.glow = 1;
            b.spu = k == SP_LIPSTAND ? 1.f : k == 0 ? .12f : 1.f;
            name = std::string("special_") + (k < 10 ? "0" : "") + std::to_string(k) + "_" + specialName(k);
            std::replace(name.begin(), name.end(), ' ', '_');
        } else if (air) {
            b.p.y += 1.7f;
            b.height = 1.7f;
            b.air = b.trick = b.grab = 1;
            b.stance = .62f;
            b.sink = 0;
            b.v.y = 0;
            b.hold = (float)(g / 2);
            b.bone = (float)(g & 1);
            name = std::to_string(g / 2) + "_" + Sim::holdName(g / 2) + (g & 1 ? "_boned" : "");
        } else {
            const int q = g - Sim::NHOLD * 2;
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
    for (size_t i = 0; CO.id == "halden" && i < W.men.size() && i < 3; i++) { // and the snowmen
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
    ok &= proofPlay(dir, R, W);
    return ok ? 0 : 1;
}

static const wchar_t* const KITS[NPLAY] = {L"scoreKit", L"raceKit", L"trialKit", L"slalomKit", L"practiceKit", L"freeKit", L"cpKit", L"koKit", L"lessonKit"}; // what a best was done on
#include "Intro.h"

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
    // ---- mountains won (Unlock.h), the locked one being looked at on the Ride page, and the Conditions page (Chooser.h)
    Unlocks unlocks;
    bool walkLocks = false; // --hidden-menu walks with every mountain open, but for the screens that try the locked ones
    std::vector<std::string> won; // names of those just won, until they have been seen
    float wonT = 0;
    int wonOn = -1; // the mode the word of them came up in
    int peek = -1;
    bool conditions = false, condAsked = false;
    int condRow = CR_RIDE, condSnow = 0;
    uint condSeed = 0;
    float condStick = 0;
    std::string songSaved;
    intro::Film film;
    intro::Gate gate;
    WPARAM filmKey = 0; // the key that skipped it: nothing else is made of it until it is let go
    int skips = 0; // songs asked to be skipped, for --hidden-menu
    float songT = 99, wheelZoom = 0, lookX = 0, lookY = 0;
    Pads pads;
    Pad pad;
    Governor gov;
    Options opt;
    int dragging = -1;      // the options row whose slider the mouse has hold of
    unsigned dirs = 0;      // pad directions held in the options, for repeating
    double repeatAt = 0;
    bool squeezed = false; // the right trigger, as a button on the title
    bool braked = false;   // and the left one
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
    double chordAt = -1; // both sticks last seen pressed in: kept a moment, as a quick press can fall between two ticks
    double downAt[NBIND] = {};

    // ---- settings
    mutable Saves saves;
    int read(const wchar_t* k, int d) const {
        std::wstring v;
        return saves.waiting(k, v) ? _wtoi(v.c_str()) : (int)GetPrivateProfileIntW(L"Downhill", k, d, ini.c_str());
    }
    void write(const wchar_t* k, int v) const { saves.put(ini, k, std::to_wstring(v)); }
    static std::wstring known(REFKNOWNFOLDERID id) {
        PWSTR p = nullptr;
        std::wstring s;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p)))
            s = p;
        CoTaskMemFree(p);
        return s;
    }
    static int topOf(int i) { // a lower stage is reached from its top
        for (int up = 0; i >= 0 && up < 8 && gCourses[(size_t)i].hidden; up++) {
            int above = -1;
            for (size_t k = 0; k < gCourses.size(); k++)
                if (gCourses[k].nextId == gCourses[(size_t)i].id)
                    above = (int)k;
            i = above;
        }
        return i;
    }
    void loadSettings() {
        std::wstring d = known(FOLDERID_RoamingAppData) + L"\\Downhill";
        if (const wchar_t* e = gWalk ? _wgetenv(L"DOWNHILL_SAVES") : nullptr) // the walk can be given a copy to read
            d = e;
        CreateDirectoryW(d.c_str(), nullptr);
        ini = d + L"\\settings.ini";
        saves.off = gWalk || gFilmBench;
        course = wantCourse = std::max(0, topOf(findCourse(gCourse.empty() ? readText(L"course") : gCourse)));
        SNOWDAY = gSnow >= 0 ? gSnow : gRideSeconds ? 0 : std::clamp(read(L"snow", 0), 0, NSNOW - 1);
        g.level = gRideSeconds ? 1 : std::clamp(read(L"rivals", 1), 0, NLEVELS - 1);
        g.play = gPlay >= 0 ? gPlay : gRideSeconds ? PLAY_SCORE : playSaved(read(L"mode", PLAY_RACE));
        g.mad = !gRideSeconds && read(L"mad", 0) != 0; // (the old "items" option is left unread)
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
            g.career.load(readInt());
            g.tally.seasons = g.career.passed;
            g.stats.load(readInt(), writeInt());
            g.statsCareerOnly = read(L"statsCareerOnly", 0) != 0;
            if (!read(L"statsOldPaid", 0))
                payOld();
            g.lessons.load(readInt());
            g.tally.lessons = g.lessons.done();
            g.lessonAt = g.lessons.first();
            g.newPlayer = !g.lessons.offered && !g.totals.runs && !g.lessons.done(); // a new player is pointed at the lessons
            g.front = gPlay < 0 && !gTour && (!gHidden || gWalk);
            const int row = read(L"menuRow", FR_RIDE);
            g.frontRow = g.newPlayer ? FR_LESSONS : row < 0 || row >= NFRONT || (row == FR_OPEN && openMountains().empty()) ? FR_RIDE : row;
            if (g.newPlayer)
                write(L"lessonsOffered", 1);
            if (g.front && g.play >= PLAY_LESSONS) {
                const int p = playSaved(read(L"rideMode", savedPlay(PLAY_RACE)));
                g.play = p < PLAY_LESSONS ? p : PLAY_RACE;
            }
            const int j = std::clamp(read(L"jacket", 0), 0, NJACKET - 1);
            g.jacket = g.tally.open(j) ? j : 0;
            const int bd = std::clamp(read(L"board", 0), 0, NBOARD - 1);
            g.board = boardOpen(g.tally, bd) ? bd : 0;
            g.setRider(std::clamp(read(L"rider", 0), 0, NRIDER - 1));
            g.pieces.load(readInt());
            for (int p = 0; p < PC_GRAPHIC; p++)
                if (!pieceOpen(g.tally, p, g.pieces.v[p]))
                    g.pieces.v[p] = 0;
            openFromFile(unlocks, g.tally, g.career, readText(L"course"), readInt(), writeInt());
            unlocks.all = read(L"allOpen", 0) != 0;
            g.unlocks = &unlocks;
            if (gCourse.empty() && !mapOpen(course) && !gWalk)
                course = wantCourse = 0;
        }
        g.deep = true;
        g.muted = read(L"muted", 0) || gRideSeconds || gWalk;
        opt.keyName = keyName;
        if (!gRideSeconds && !gWalk) // a measurement is of the game as it comes
            opt.load([this](const char* k, int d) { return read(wide(k).c_str(), d); });
        ui.opt = &opt;
        gov.lock = gTier >= 0 ? gTier : opt.maxDetail ? 0 : -1;
        gov.lvl = gov.lock >= 0 ? gov.lock : 0;
        applyOptions();
    }
    // ---- new versions (Update.h, UpdateCard.h)
    Updates updates;
    bool atMenu() const {
        return ready && !job && g.mode == M_TITLE && g.front && !g.options && !g.showBook && !g.showMap && !g.choosing && !g.showCareer && !g.photo.on && !offering && !conditions && won.empty();
    }
    void setUpUpdates() {
        updates.allowed = !gNoUpdate && !gRideSeconds && !gHidden && !gWalk;
        updates.read = [this](const char* k) { return readText(wide(k).c_str()); };
        updates.write = [this](const char* k, const std::string& v) { saves.put(ini, wide(k), wide(v)); };
        updates.openPage = [this] { ShellExecuteW(win, L"open", upd::PAGE, nullptr, nullptr, SW_SHOWNORMAL); };
        updates.run = [](const std::wstring& setup, const std::wstring& dir) { return upd::runSetup(setup, dir, true); };
        updates.dir = exeFolder();
        const std::wstring d = known(FOLDERID_LocalAppData) + L"\\Downhill";
        CreateDirectoryW(d.c_str(), nullptr);
        CreateDirectoryW((d + L"\\update").c_str(), nullptr);
        updates.store = d + L"\\update";
    }
    void tickUpdates(double t) {
        if (atMenu())
            updates.start(opt.updates != 0, (long long)time(nullptr));
        updates.tick(atMenu(), t);
        opt.updateNote = updates.note;
        if (updates.quit)
            closing = true;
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
                write(wide(medalKey(p, home().id)).c_str(), g.book.medal[p]);
    }
    void saveTotals() {
        if (gRideSeconds)
            return;
        g.totals.save(writeInt(), [this](const std::string& k, const std::string& v) { saves.put(ini, wide(k), wide(v)); });
    }
    uint tipsSaved = 0;
    // once, on the first launch with stats: what an old file already holds is paid for, to the player's own rider
    void payOld() {
        for (const Course& c : gCourses) {
            MountainRecord r;
            r.load(readInt(), c.id, c.book());
            for (int p = 0; p < NPLAY; p++)
                if (r.medal[p])
                    g.stats.earn(0, "medal_" + c.id + "_" + std::to_string(p));
            // goals from when there were five go by their old bit, which Goals::load remembers when it reads them over
            if (const std::string page = c.book(); read((L"goals2_" + wide(page)).c_str(), -1) < 0)
                for (int i = 0; i < 5; i++)
                    if ((read((L"goals_" + wide(page)).c_str(), 0) >> i) & 1)
                        g.stats.earn(0, "goal_" + page + "_" + std::to_string(i));
        }
        for (const std::string& k : doneGoalKeys(readInt())) // and since, by name
            if (readInt()("goals2_" + k.substr(0, k.find('/')), -1) >= 0)
                g.stats.earn(0, "goal_" + k);
        write(L"statsOldPaid", 1);
    }
    void gatherTally() { // the records know nothing of the career
        g.tally = gatherRecords(readInt(), "").tally;
        g.tally.seasons = g.career.passed;
        g.tally.lessons = g.lessons.done();
    }
    void saveCareer() const {
        if (!gRideSeconds)
            g.career.save(writeInt());
    }
    void changeLook(int row, int d) {
        g.look(row, d);
        write(L"rider", g.rider);
        write(L"board", g.board);
        write(L"jacket", g.jacket);
    }
    void changePiece(int d) {
        g.lookPiece(d);
        g.pieces.save(writeInt());
    }
    void changeSeason(int d) { // only between seasons: nothing half ridden is thrown away
        const Career& c = g.career;
        const int to = c.season + d;
        if ((c.at > 0 && !c.over()) || to < 0 || to > c.open())
            return;
        g.career.begin(to);
        saveCareer();
    }
    // ---- the front page
    int rideMode() const { // the mode the Ride page was last left in
        const int p = playSaved(read(L"rideMode", savedPlay(PLAY_RACE)));
        return p < PLAY_LESSONS && canPlay(p, *world) ? p : PLAY_SCORE;
    }
    void setMode(int p) {
        if (g.play == p)
            return;
        perform(p == PLAY_RACE && g.mad ? A_MAD : Act(A_PLAY0 + p));
        if (!g.touring()) // the tour may have left other snow lying
            setSnow(std::clamp(read(L"snow", 0), 0, NSNOW - 1)), setWeather(std::clamp(read(L"weather", 0), 0, 5));
    }
    void toFront() { // back from the Ride page, the lessons or the tour
        if (g.mode != M_TITLE || g.options || g.showBook)
            return;
        g.choosing = g.showCareer = false;
        peek = -1;
        if (g.play >= PLAY_LESSONS)
            setMode(rideMode());
        g.front = true;
        g.modeT = 9;
    }
    void moveRow(int d) {
        g.frontRow = frontNext(g.frontRow, d, !openMountains().empty());
        write(L"menuRow", g.frontRow);
    }
    void moveOpen(int d) {
        const int n = (int)openMountains().size();
        if (g.frontRow == FR_OPEN && n)
            g.openAt = (g.openAt + d + n) % n;
    }
    // from the front page: the mountain is raised and its places to start come up over it. Back from there returns here
    bool chooseWhenRaised = false, fromFront = false;
    void openStart() { fromFront = whereToStart(); } // one with a single place to start is left on the Ride page
    void enterOpen() {
        const auto open = openMountains();
        if (open.empty() || !ready)
            return;
        const int c = open[(size_t)g.openAt % open.size()];
        g.front = false, g.modeT = 9;
        setMode(rideMode());
        if (!mapOpen(c)) { // its card, and nothing to start
            peek = c;
            return;
        }
        peek = -1;
        wantCourse = c;
        if (c == course)
            return openStart();
        chooseWhenRaised = true;
        raise();
    }
    void activate(int row) {
        g.frontRow = row;
        g.newPlayer = false;
        write(L"menuRow", row);
        switch (row) {
        case FR_CAREER: return openCareer();
        case FR_RIDE: g.front = false, g.modeT = 9; return setMode(rideMode());
        case FR_OPEN: return enterOpen();
        case FR_LESSONS: g.front = false, g.modeT = 9; return setMode(PLAY_LESSONS);
        case FR_TOUR: g.front = false, g.modeT = 9; return setMode(NPLAY);
        case FR_KIT: return openChooser();
        case FR_RECORDS: return perform(A_BOOK);
        case FR_OPTIONS: return openOptions();
        case FR_QUIT: return perform(A_QUIT);
        }
    }
    void openChooser() { g.openChooser(); }
    void openCareer() {
        g.showCareer = true;
        peek = -1;
    }
    // ---- mountains as prizes
    bool mapOpen(int i) const { return i < 0 || i >= (int)gCourses.size() || unlocks.open(gCourses[(size_t)topOf(i)].id); }
    void checkUnlocks() { // whatever has just been done, did it win a mountain?
        for (const std::string& id : unlocks.update(prizeState(g.tally, g.career), nullptr, writeInt(), true))
            if (findCourse(id) >= 0) {
                if (won.empty())
                    wonT = 0, wonOn = -1;
                won.push_back(gCourses[(size_t)findCourse(id)].name);
            }
    }
    // the locked mountain the Ride page is showing, or -1: the one being looked at, or the one the tour left standing
    int lockedShown() const {
        if (!ready || g.mode != M_TITLE || g.front || g.touring() || g.play == PLAY_LESSONS || g.choosing || g.showCareer || g.showBook || g.options)
            return -1;
        return peek >= 0 ? peek : mapOpen(course) ? -1 : course;
    }
    LockView lockView(int i) const { return lockOf(gCourses[(size_t)topOf(i)], prizeState(g.tally, g.career)); }
    // ---- the Conditions page: time of day, weather and snow, asked before a ride from the Ride page or an open mountain
    void openConditions() {
        conditions = true;
        condRow = CR_RIDE;
        condSnow = SNOWDAY;
        condStick = 1; // a stick already over does nothing until it has been back
    }
    void closeConditions() { // what was chosen stays chosen
        conditions = false;
        setSnow(condSnow);
        write(L"snow", SNOWDAY);
    }
    void condChange(int row, int d) {
        if (row == CR_TIME) {
            hour = (hour + 1 + d + NHOURS) % NHOURS - 1;
            write(L"hour", hour);
            light();
        } else if (row == CR_WEATHER) {
            setWeather(weather + d);
            write(L"weather", weather);
        } else if (row == CR_SNOW) // laid when the page is left: it is measured, which takes a moment
            condSnow = (condSnow + d + NSNOW) % NSNOW;
        condRow = row;
    }
    void condSurprise() {
        condSeed = hashu(condSeed + (uint)(nowS() * 1000));
        hour = (int)(condSeed % NHOURS) - 1;
        setWeather((int)((condSeed >> 8) % NSKIES));
        condSnow = (int)((condSeed >> 16) % NSNOW);
        write(L"hour", hour);
        write(L"weather", weather);
        light();
        condRow = CR_RIDE; // start again goes on
    }
    void condGo() {
        closeConditions();
        condAsked = true;
        perform(A_START);
        condAsked = false;
    }
    void condPress() { // A or Return on the row the arrows are on
        condRow == CR_SURPRISE ? condSurprise() : condGo();
    }
    void statStep(bool more) { // on the row the arrows are on
        perform(g.statRow == NSTAT ? A_STAT_WHEN : Act((more ? A_STAT_MORE : A_STAT_LESS) + g.statRow));
    }
    bool careerPending = false; // the event's mountain is being raised
    void careerEvent() {
        if (g.career.over())
            g.career.next();
        while (!g.career.over() && findCourse(g.career.stop().course) < 0)
            g.career.at++; // that mountain was taken out of the folder
        saveCareer();
        if (g.career.over())
            return;
        const CareerStop t = g.career.stop();
        const int c = findCourse(t.course);
        if (g.mode != M_TITLE)
            g.menuHome();
        g.showCareer = false;
        setWeather(t.sky);
        g.event = t.play;
        if (c != course) {
            wantCourse = c;
            SNOWDAY = t.snow;
            startWhenRaised = careerPending = true;
            return raise();
        }
        setSnow(t.snow);
        g.careerRun = true;
        g.event = t.play;
        light();
        loadGhost();
        g.act(A_START);
    }
    void openBook() {
        saveTotals();
        ui.book = gatherRecords(readInt(), CO.id);
        ui.book.tot = g.totals;
        for (size_t i = 0, row = 0; i < gCourses.size() && row < ui.book.rows.size(); i++) { // the rows are the courses shown, in order
            if (gCourses[i].hidden)
                continue;
            BookRow& r = ui.book.rows[row++];
            r.fresh = unlocks.fresh.count(gCourses[i].id) > 0;
            if (!unlocks.open(gCourses[i].id)) {
                const LockView v = lockView((int)i);
                r.lock = "Win it: " + v.wins + ", " + v.orElse;
            }
        }
        ui.book.jacket = g.jacket;
        for (size_t i = 0; i < ui.book.rows.size(); i++)
            if (ui.book.rows[i].here)
                ui.book.page = (int)i / BOOKPAGE;
        ui.book.tally.seasons = g.career.passed;
        ui.book.tally.lessons = g.lessons.done();
        g.tally = ui.book.tally;
        g.showBook = true;
    }
    void bookPage(int d) {
        const int pages = std::max(1, ((int)ui.book.rows.size() + BOOKPAGE - 1) / BOOKPAGE);
        ui.book.page = (ui.book.page + d + pages) % pages;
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
        r.torch = opt.torch;
        pad.dead = opt.deadZone / 100.f;
        pad.sens = opt.stickSens / 100.f;
        pad.swapped = opt.swapTriggers;
        pads.strength = opt.vibration / 100.f;
        unlocks.all = opt.allOpen || gRideSeconds || (gWalk && !walkLocks);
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
        if (opt.torch != was.torch)
            r.torchOwn = -1;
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
        if (!ready || g.options || g.showBook || g.showMap || (g.mode != M_TITLE && g.mode != M_PAUSE && g.mode != M_RESULTS))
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
        if (what == DO_CHECK_UPDATE)
            updates.checkNow((long long)time(nullptr));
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
            if (a)
                loudPaint(d, r, a->noteText.c_str(), a->noteFont);
            EndPaint(h, &p);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void notice(const std::wstring& t, double secs) {
        if (gHidden)
            return (void)fprintf(stderr, "notice: %ls\n", t.c_str());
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
        if (!gRideSeconds && !gHidden)
            MessageBoxW(win, wide(m).c_str(), L"Downhill cannot run", MB_OK | MB_ICONERROR);
        closing = true;
    }
    void start() {
        loadSettings();
        setUpUpdates();
        worker = std::thread([this] {
            okay = pickCourse(course) || pickCourse(course = wantCourse = 0);
            okay = openGpu(true) && r.init(world.get());
            if (okay) {
                measure(*world);
                drawMap();
            }
            PostMessageW(win, WM_READY, 0, 0);
        });
    }
    void measure(World& w) { // on the worker: it rides the whole mountain many times over
        const double t0 = nowS();
        g.par.measure(w);
        const double t1 = nowS();
        g.madeFor.clear();
        if (CO.open) {
            const Goals was = g.goals;
            g.goalsFor(w);
            g.made = g.goals;
            g.madeFor = CO.book();
            g.goals = was;
            fprintf(stderr, "medals measured in %.2f s, goals in %.2f s\n", t1 - t0, nowS() - t1);
        }
    }
    void begin() {
        worker.join();
        if (!okay || !swap.attach(GetModuleHandleW(nullptr), win)) {
            fatal(r.err.empty() ? gpu.err : r.err);
            return;
        }
        upscaling = !dlss.canUpscale ? 0 : gDlss >= 0 ? std::min(gDlss, NDLSS - 1) : gRideSeconds ? DLSS_QUALITY : std::clamp(read(L"dlss", DLSS_QUALITY), 0, NDLSS - 1);
        wantGen = !dlss.canGenerate || gWalk ? 0 : gGenerate >= 0 ? gGenerate : gRideSeconds ? refresh() >= 100 : read(L"frameGeneration", refresh() >= 100);
        syncOptions();
        music.resumeAfter(music_detail::unpackName(readText(L"song")));
        music.setFolder(exeFolder() + L"music"); // silent in a measurement, but still at work
        audio.soundtrack(&music);
        voice.load(exeFolder() + L"voice");
        audio.announcer(&voice);
        voice.log = gRideSeconds > 0 && !gHidden;
        hour = std::clamp(read(L"hour", -1), -1, 3);
        if (!gRideSeconds)
            setWeather(std::clamp(read(L"weather", 0), 0, 5));
        audio.start();
        audioOn = true;
        if (!gHidden)
            pads.open(win);
        g.boot(world.get());
        if (!g.touring() && !canPlay(g.play, *world))
            g.play = PLAY_SCORE;
        applyOptions();
        label();
        describe();
        last = nowS();
        ready = true;
        if (offering)
            write(L"lessonsOffered", 1); // shown: never again, however it is answered
        InvalidateRect(win, nullptr, FALSE);
        if (gFullScreen || (!gRideSeconds && !gHidden && read(L"fullScreen", 0)))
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
    const Course& home() const { return CO.stage > 1 && ready ? gCourses[(size_t)course] : CO; } // whose page in the book: a descent keeps one, under its top
    std::wstring key(const wchar_t* k) const {
        static const wchar_t* const DAY[NSNOW] = {L"", L"_powder", L"_icy", L"_slush"};
        return (home().book() == "halden" ? k : k + std::wstring(L"_") + wide(home().book())) + DAY[SNOWDAY];
    }
    std::wstring raceKey(const wchar_t* k) const { return g.itemsOn ? key((std::wstring(L"item") + k).c_str()) : key(k); }
    std::vector<std::pair<std::string, std::string>> names; // of every mountain, by id
    std::wstring ghostFile() const {
        return known(FOLDERID_RoamingAppData) + L"\\Downhill\\" + key(L"ghost") + (g.event == PLAY_SLALOM ? L"_slalom.dhg" : L"_trial.dhg");
    }
    void loadGhost() {
        g.ghost.best.clear();
        g.ghost.bestTime = 0;
        if ((g.event != PLAY_TRIAL && g.event != PLAY_SLALOM) || CO.stages > 1)
            return;
        if (FILE* f = _wfopen(ghostFile().c_str(), L"rb")) {
            g.ghost.read(f);
            fclose(f);
        }
    }
    void saveGhost() const {
        if (gWalk)
            return;
        const std::wstring p = ghostFile(), t = p + L".new"; // written beside the old one, then put in its place
        if (CO.stages > 1)
            return;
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
        CO.light = hour < 0 || g.touring() || g.careerRun || g.play == PLAY_LESSONS ? CO.asMade : hour;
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
        const int up = g.options ? 1 : g.showBook || g.showMap ? 2 : g.photo.on ? 3 : 0, mode = (int)g.mode;
        const int spot = conditions ? 900000 + condRow + 8 * (hour + 1 + 8 * (weather + 8 * condSnow)) : peek >= 0 ? 800000 + peek : g.options ? ui.os.tab * 100 + ui.os.row : mode == M_TITLE ? g.play * 64 + wantCourse : ui.pad && (mode == M_PAUSE || mode == M_RESULTS) ? (int)ui.focus : 0;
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
        bool grind = false, longGrind = false, sw = false, boosting = false, last = false, home = false, career = false;
        float spd = 0, air = 0, callT = 9; // as they were a frame ago
        std::string call;
        bool bigAir = false, frost = false;
        int gone = 0;
        int item = 0, itemN = 0, hitsMe = 0, hitsThem = 0;
        bool wolf = false;
    } told;
    std::deque<std::string> after; // lines waiting their turn on the results
    void announce(float dt) {
        voice.step(dt);
        if (!voice.ready())
            return;
        const int mode = (int)g.mode, up = g.options ? 1 : g.showBook || g.showMap ? 2 : 0;
        voice.woman(Voice::herTurn(opt.announcerWho, home().id, mode == M_TITLE));
        if (told.mode < 0) { // the first that is heard of him
            voice.say("title", Voice::MENU);
            told.play = told.named = ridePick(), told.course = told.placed = wantCourse, told.jacket = g.jacket;
            told.sound = opt.announcerWho * 100000 + opt.announcer * 1000 + opt.announcerVol;
            told.mode = mode;
        }
        if (up != told.up && up)
            voice.say(up == 1 ? "options" : "records", Voice::MENU);
        if (g.jacket != told.jacket)
            voice.say("jacket", Voice::MENU);
        const int sound = opt.announcerWho * 100000 + opt.announcer * 1000 + opt.announcerVol;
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
        if (g.cameHome && !told.home) { // it stays set all through a replay that follows at once
            announceResults();
            announceEarned();
        }
        if (g.showCareer && !told.career) // the season's opening, and after that who is to be beaten
            voice.say(!g.career.at ? "career" : "rival_" + std::to_string(Career::stands(g.rider, g.career.season) ? STAND_IN : g.career.now().rival), Voice::MENU);
        told.career = g.showCareer;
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
    int ridePick() const { return g.play == PLAY_RACE && g.mad ? NPLAY + 1 : g.play; } // what the announcer would name
    void announceTitle(float dt, int up) {
        static const char* const MODES[NPLAY + 2] = {"mode_score", "mode_race", "mode_trial", "mode_slalom", "mode_practice", "mode_free", "mode_checkpoint", "mode_knockout", "choose", "mode_tour", "mode_mad"};
        if (told.mode != M_TITLE && !g.touring()) {
            voice.say("choose", Voice::MENU);
            told.named = ridePick(), told.placed = wantCourse, told.still = told.idle = 0;
        }
        if (ridePick() != told.play || wantCourse != told.course)
            told.still = told.idle = 0;
        told.play = ridePick(), told.course = wantCourse;
        told.still += dt, told.idle += dt;
        if (!up && told.still >= .25f) {
            if (ridePick() != told.named) {
                voice.say(MODES[std::clamp(ridePick(), 0, NPLAY + 1)], Voice::MENU);
                told.named = ridePick();
            } else if (wantCourse != told.placed && !voice.speaking()) {
                const std::string& id = gCourses[(size_t)wantCourse].id; // by whoever calls it up there
                voice.woman(Voice::herTurn(opt.announcerWho, id, false));
                voice.say("mountain_" + id, Voice::MENU);
                voice.woman(Voice::herTurn(opt.announcerWho, id, true));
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
    void announceEarned() { // what the career and the run opened, after the result itself
        if (g.careerRun && g.career.over() && g.career.finish() <= 3)
            after.push_back(g.career.season + 1 < NSEASON ? "promoted" : "champion");
        if (!won.empty() || (boardsOpen(g.tally) & ~g.boards0) || (ridersOpen(g.tally) & ~g.riders0) || (g.jacketsOpen() & ~g.jackets0))
            after.push_back(!won.empty() ? "mountain_open" : "unlocked");
        else if (g.gained)
            after.push_back("points");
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
            told.spd = told.air = 0, told.callT = 9, told.call.clear();
            told.bigAir = false, told.gone = (int)g.field.gone.size();
            told.frost = ui.frost == 31;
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
        if (fell) // a hard one: at speed, or out of the sky
            voice.say(net ? "net" : tree && (g.wall - std::floor(g.wall)) < .5 ? "tree" : told.spd > 24 || told.air > 1.2f ? "fall_big" : "fall", Voice::BIG);
        else if (tree || net)
            voice.say(net ? "net" : "tree", Voice::PLAY);
        if (p.miss || s.missed > told.missed)
            voice.say("gate", Voice::PLAY);
        if (p.lit && !fell)
            voice.say("aurora", Voice::BIG);
        else if (p.special && !fell)
            voice.say("special", Voice::BIG);
        else if (p.trick && !fell)
            announceTrick(s, p.trick, s.score - told.score);
        else if (s.sw && !told.sw)
            voice.say("switch", Voice::CHAT);
        const bool grind = s.grind >= 0;
        if (grind && !told.grind)
            voice.say("grind", Voice::CHAT), told.longGrind = false;
        if (grind && s.grindT > 2.5f && !told.longGrind)
            voice.say("grind_long", Voice::PLAY), told.longGrind = true;
        if (p.focus > 0)
            voice.say("focus", Voice::PLAY);
        if (p.nitro)
            voice.say("nitro", Voice::PLAY);
        else if (s.boosting && !told.boosting)
            voice.say("boost", Voice::CHAT);
        if (ui.frost == 31 && !told.frost)
            voice.say("frost", Voice::BIG);
        told.frost = ui.frost == 31;
        if (!s.air)
            told.bigAir = false;
        else if (s.airT > 1.3f && !told.bigAir && !fell)
            told.bigAir = true, voice.say("big_air", Voice::PLAY);
        if (p.brush != 0 && !fell && s.spd > 20)
            voice.say("near", Voice::CHAT);
        { // pick-ups (src/Items.h)
            static const char* const WHAT[items::NKIND] = {"", "snowball", "gum", "slick", "wolf", "candy"};
            const auto& L = g.loot;
            const int item = L.h[0].item, n = L.h[0].count;
            if (began)
                told.item = item, told.itemN = n, told.hitsMe = L.hitsMe, told.hitsThem = L.hitsThem, told.wolf = false;
            bool wolf = false;
            for (const auto& w : L.wolves)
                wolf |= w.to == 0 && w.gone < 0;
            if (L.hitsMe > told.hitsMe)
                voice.say("hit_me", Voice::PLAY);
            else if (L.hitsThem > told.hitsThem && s.call.t < .5f && (s.call.a.rfind("Slicked ", 0) == 0 || s.call.a.find(" down") != std::string::npos))
                voice.say("hit_them", Voice::PLAY);
            else if (wolf && !told.wolf)
                voice.say("wolf_near", Voice::PLAY);
            else if (told.item && (item != told.item || n < told.itemN))
                voice.say(std::string("use_") + WHAT[told.item], Voice::PLAY);
            else if (item && !told.item)
                voice.say(((int)(g.wall * 10) & 3) == 0 ? std::string("item_box") : std::string("item_") + WHAT[item], Voice::PLAY);
            told.item = item, told.itemN = n, told.hitsMe = L.hitsMe, told.hitsThem = L.hitsThem, told.wolf = wolf;
        }
        announceCall(s);
        if (world->life && world->life->lifeSounds().bang > .5f)
            voice.say("fireworks", Voice::CHAT);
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
                else if (told.settled && place > told.settled)
                    voice.say("passed", Voice::CHAT);
                told.settled = place;
            }
            if (told.settled == g.field.alive(s) && s.clock > 12)
                voice.say("last", Voice::CHAT);
        }
        if ((race || g.event == PLAY_TRIAL) && s.phase == RIDE && !told.last && !CO.goesOn() && s.p.z > Z_FINISH - 220)
            told.last = voice.say("final", Voice::PLAY);
        if (p.finish) {
            bool close = false;
            for (const auto& q : g.field.r)
                close |= race && (q.finish >= 0 ? s.clock - q.finish < .4f : std::fabs(q.s.p.z - s.p.z) < 5);
            voice.say(close && !s.out ? "photo" : race && g.field.place == 1 ? "first" : "finish", Voice::BIG);
        }
        told.crashes = s.crashes, told.missed = s.missed, told.score = s.score;
        told.grind = grind, told.sw = s.sw, told.boosting = s.boosting;
        told.spd = s.spd, told.air = s.air ? s.airT : 0;
    }
    // what has just been put up on the screen about the others, said aloud: shoulders, shoves, and who is out
    void announceCall(const Sim& s) {
        const bool fresh = s.call.t < told.callT || s.call.a != told.call;
        told.callT = s.call.t, told.call = s.call.a;
        if ((int)g.field.gone.size() > told.gone) { // a knockout gate has taken one
            voice.say(g.field.gone.back() < 0 ? "ko_me" : "ko_out", Voice::BIG);
            told.gone = (int)g.field.gone.size();
        } else if (fresh && s.call.t < .5f) {
            const std::string& a = s.call.a;
            auto ends = [&](const char* e) { return a.size() >= strlen(e) && !a.compare(a.size() - strlen(e), std::string::npos, e); };
            if (!a.compare(0, 7, "Bumped "))
                voice.say("argy", Voice::PLAY);
            else if (!a.compare(0, 7, "Shoved "))
                voice.say("shove", Voice::PLAY);
            else if (ends(" is coming for you") || ends(" goes down again") || ends(" down"))
                voice.say("downed", Voice::PLAY);
        }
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
        else if (link >= 2 && !CO.goesOn() && s.p.z > Z_FINISH - 220 && odd) // in front of the people at the bottom
            voice.say("crowd", Voice::PLAY);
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
    bool offering = false; // the lessons, to a new player: once
    // a lesson: its mountain and its snow, then away. The player's own mountain and day come back with another mode
    void lessonStart(int i) {
        const Lesson& l = LESSONS[i];
        const int c = findCourse(l.course);
        if (c < 0)
            return notice(L"That lesson's mountain is not in the courses folder", 3);
        g.lessonAt = i;
        g.keysOnly = !ui.pad;
        g.event = PLAY_LESSONS;
        setWeather(0);
        if (c != course) {
            if (g.mode != M_TITLE)
                g.menuHome(), g.event = PLAY_LESSONS;
            wantCourse = c;
            SNOWDAY = l.snow;
            startWhenRaised = true;
            return raise();
        }
        setSnow(l.snow);
        if (g.mode == M_TITLE)
            g.act(A_START);
        else
            g.restart();
        if (pads.connected())
            pad.reset(pads.last);
    }
    void answerOffer(bool yes) {
        offering = false;
        if (!yes)
            return;
        g.play = PLAY_LESSONS;
        write(L"mode", savedPlay(g.play));
        lessonStart(g.lessons.first());
    }
    void leftLessons() { // back to the mountain the player had chosen
        const int c = findCourse(readText(L"course"));
        if (c >= 0 && c != course)
            wantCourse = c, switchAt = nowS() + .45;
    }
    // what a lesson just ended has earned
    void keepLesson() {
        if (g.lesson.state != LessonRun::PASSED)
            return;
        uint had = 0;
        for (int j = 0; j < NJACKET; j++)
            had |= (uint)g.tally.open(j) << j;
        g.lessons.keep(g.lesson.at, g.lesson.stars(), writeInt());
        g.tally.lessons = g.lessons.done();
        for (int j = 0; j < NJACKET; j++)
            if (g.tally.open(j) && !((had >> j) & 1u))
                g.reward = std::string("New jacket: ") + JACKETS[j].name;
        voice.say("goal", Voice::BIG);
        audio.goal();
    }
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
        if (std::wstring v; saves.waiting(k, v))
            return narrow(v);
        wchar_t b[1024];
        GetPrivateProfileStringW(L"Downhill", k, L"", b, 1024, ini.c_str());
        return narrow(b);
    }
    int kits[NPLAY] = {}; // what each best here was done on
    void raceBests() { // those of Race or of Mad Racing, by g.itemsOn
        g.rec.race = read(raceKey(L"racePlace").c_str(), 0);
        g.rec.raceTime = read(raceKey(L"raceTimeMs").c_str(), 0) / 1000.f;
        g.rec.raceLevel = read(raceKey(L"raceLevel").c_str(), 0);
        g.rec.left = read(key(L"cpLeftMs").c_str(), 0) / 1000.f;
        g.rec.dist = (float)read(key(L"cpDist").c_str(), 0);
        g.rec.knock = read(raceKey(L"koPlace").c_str(), 0);
        g.rec.knockLevel = read(raceKey(L"koLevel").c_str(), 0);
    }
    void readKits() {
        for (int p = 0; p < NPLAY; p++)
            kits[p] = read((p == PLAY_RACE || p == PLAY_KNOCKOUT ? raceKey(KITS[p]) : key(KITS[p])).c_str(), 0);
        g.rec.kit = g.play < NPLAY ? kits[g.play] : 0;
    }
    void describe() {
        g.bests = [this] { raceBests(), readKits(); };
        g.best = {(long)read(key(L"bestScore").c_str(), 0), read(key(L"bestTimeMs").c_str(), 0) / 1000.f, false};
        char b[160];
        snprintf(b, sizeof b, "%s   ·   %s   ·   %.2f km   ·   %.0f m drop", CO.level.c_str(), CO.place.c_str(), Z_FINISH / 1000, world->H(world->xc(0), 0) - world->H(world->xc(Z_FINISH), Z_FINISH));
        ui.where = b;
        ui.credit = CO.credits.empty() ? "" : CO.credits[0];
        ui.courseAt = course;
        ui.courses = shownCourses();
        g.rec.trial = read(key(L"trialMs").c_str(), 0) / 1000.f;
        g.rec.slalom = read(key(L"slalomMs").c_str(), 0) / 1000.f;
        g.itemsOn = g.mad && g.play == PLAY_RACE && !g.careerRun && !g.touring();
        raceBests();
        g.book.load(readInt(), CO.id, CO.book());
        // bests from before medals were kept: this mountain's marks are measured now, so what they won is known
        for (int p : {PLAY_SCORE, PLAY_TRIAL, PLAY_SLALOM}) {
            const int m = betterMedal(g.book.medal[p], g.par.medal(p, p == PLAY_TRIAL ? g.rec.trial : g.rec.slalom, g.best.score));
            if (m != g.book.medal[p] && !gRideSeconds) {
                g.book.medal[p] = m;
                saveMedals();
                g.stats.earn(g.rider, "medal_" + CO.id + "_" + std::to_string(p));
                gatherTally();
            }
        }
        readKits();
        loadFinds();
        light();
        showSheet();
    }
    void loadFinds() {
        g.goals.load(readInt(), home().book(), *world);
        if (g.goals.dirty && !gRideSeconds) { // an older record read into the new one
            g.goals.save(writeInt(), home().book());
            g.goals.dirty = false;
            g.tally = gatherRecords(readInt(), "").tally;
        }
        g.features = (uint)read((L"features_" + wide(CO.book())).c_str(), 0);
        g.secrets = (uint)read((L"secrets_" + wide(CO.book())).c_str(), 0);
        g.trapBest = (float)read((L"trap_" + wide(CO.book())).c_str(), 0) / 100.f;
    }
    // ---- an open mountain: its picture, where to start, and going from one stage of it to the next
    void drawMap() { // on the worker, once the mountain is up
        if (!CO.open) {
            sheet.clear();
            return;
        }
        for (auto& p : sheet.panels)
            if (p.id == CO.id)
                return; // this one, or another stage of it
        sheet.build(chainOf(CO), [](Course& c) { return c.survey(std::filesystem::path(exeFolder() + L"courses\\" + wide(c.id) + L".dhc")); });
    }
    MapView sheet;
    void showSheet() { // and on the window's own thread
        if (ui.map.made != sheet.made || sheet.panels.empty())
            ui.map = sheet;
        const ReadInt rd = readInt();
        const int camp = read((L"camp_" + wide(home().id)).c_str(), 1);
        ui.map.spots.clear();
        for (size_t i = 0; i < ui.map.panels.size(); i++) {
            auto& p = ui.map.panels[i];
            const int at = findCourse(p.id);
            if (at < 0)
                continue;
            const Course& c = gCourses[(size_t)at];
            p.found = (uint)rd("features_" + c.book(), 0);
            p.dug = (uint)rd("secrets_" + c.book(), 0);
            p.reached = i == 0 || camp > (int)i;
            if (i == 0)
                for (size_t k = 0; k < c.dropAts.size() && k < 32; k++)
                    ui.map.spots.push_back({c.dropAts[k].name, 0, (int)k, c.dropAts[k].x, c.dropAts[k].z});
            else if (p.reached)
                ui.map.spots.push_back({c.stageName, (int)i, -1, 0, CAMP_Z});
        }
        ui.map.at = std::clamp(ui.map.at, 0, std::max(0, (int)ui.map.spots.size() - 1));
    }
    void spot(int i) { // the view goes to it
        if (i < 0 || i >= (int)ui.map.spots.size())
            return;
        ui.map.at = i;
        if (const int d = ui.map.spots[(size_t)i].drop; d >= 0 && g.mode == M_TITLE && CO.stage < 2) {
            g.sim.dropAtTop = g.sim.way = d;
            g.sim.reset(world.get());
            g.body = g.sim.cur;
            g.cam.update(*world, g.sim, g.body, .016f, 0, true);
        }
    }
    // For a front page: the courses that are open mountains, and on the one that is up, the choice of where to start. The second is false
    // where there is only one place to start from
    static std::vector<int> openMountains() { return Game::openCourses(); }
    bool whereToStart() {
        showSheet();
        if (g.mode != M_TITLE || ui.map.spots.size() < 2)
            return false;
        g.showMap = true;
        spot(ui.map.at);
        return true;
    }
    void moveSpot(int d) {
        const int n = (int)ui.map.spots.size();
        if (n)
            spot((ui.map.at + d + n) % n);
    }
    enum Why { GO_NOWHERE = -1, GO_ON, GO_FRESH, GO_HOME };
    int staging = GO_NOWHERE;
    int stageAt(int k) const { // the course that is the kth stage of the descent chosen
        const auto v = chainOf(gCourses[(size_t)course]);
        return k < (int)v.size() ? findCourse(v[(size_t)k]->id) : -1;
    }
    std::future<std::pair<int, Course>> coming; // the survey of the stage below, read while the one above is ridden
    int comingIs = -1;
    void readAhead() {
        if (!CO.goesOn() || comingIs >= 0 || g.mode != M_RIDE || g.sim.p.z < Z_FINISH * .5f)
            return;
        comingIs = findCourse(CO.nextId);
        coming = std::async(std::launch::async, [i = comingIs] {
            Course c = gCourses[(size_t)i];
            const bool ok = c.survey(std::filesystem::path(exeFolder() + L"courses\\" + wide(c.id) + L".dhc"));
            return std::pair<int, Course>(ok ? i : -1, std::move(c));
        });
    }
    // ---- --hidden-menu: from the front page through every way in and back, by key messages and pad reports put through the same
    // handlers a person's are. Each screen reached is logged ok or FAIL, and the first FAIL ends it
    struct Step {
        const char* name;
        std::function<void()> act;
        std::function<bool()> done;
        double limit = 20;
        bool repeat = false; // pressed again until it gets there
    };
    std::vector<Step> steps;
    size_t stepAt = 0;
    int looks = 0; // at this step: a slow machine is given frames as well as seconds
    double stepFrom = 0, pressed = 0, okAt = 0;
    bool padDown = false;
    int walkCode = 1; // until the last screen has been reached
    std::string iniWas;
    std::string iniNow() const {
        std::string s;
        if (FILE* f = _wfopen(ini.c_str(), L"rb")) {
            char b[4096];
            for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;)
                s.append(b, n);
            fclose(f);
        }
        return s;
    }
    void tapKey(int vk) { // down and up, as the window would be told
        const bool ext = vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT || vk == VK_HOME;
        const UINT scan = MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC) | (ext ? 0x100u : 0u);
        press((WPARAM)vk, scan, true, false);
        press((WPARAM)vk, scan, false, false);
    }
    void tapPad(unsigned k) { // held until the next frame has seen it
        PadReport r{};
        r.keys = k;
        pads.last = r;
        ui.pad = &xbox;
        padSampled();
        padDown = true;
    }
    bool atFront() const {
        return ready && g.mode == M_TITLE && g.front && !g.choosing && !g.showCareer && !g.showBook && !g.showMap && !g.options && switchAt <= 0;
    }
    void plan() {
        auto key = [this](int vk) { return std::function<void()>([this, vk] { tapKey(vk); }); };
        auto button = [this](unsigned k) { return std::function<void()>([this, k] { tapPad(k); }); };
        auto row = [this](const char* name, int r, std::function<void()> act) {
            steps.push_back({name, act, [this, r] { return atFront() && g.frontRow == r; }, 10, true});
        };
        auto to = [this](const char* name, std::function<void()> act, std::function<bool()> done, double limit = 20) {
            steps.push_back({name, act, done, limit});
        };
        auto front = [this] { return atFront(); };
        auto mode = [this](Mode m) { return std::function<bool()>([this, m] { return ready && g.mode == m; }); };
        static int before = 0;
        static float clock0 = 0;
        to("front page", [] {}, front, 120);
        // an open mountain, by pad. One with several places to start brings up the chooser; one with a single place is left on the
        // Ride page. Both are walked where there are both
        const auto open = openMountains();
        int several = -1, single = -1;
        for (int i = (int)open.size() - 1; i >= 0; i--)
            (gCourses[(size_t)open[(size_t)i]].dropAts.size() > 1 ? several : single) = i;
        row("front page: Open mountains row", FR_OPEN, button(PadReport::Down));
        auto pick = [this, button, open](int i) { // left and right on the row turn the mountains
            steps.push_back({"front page: mountain picked", button(PadReport::Right),
                             [this, i, n = (int)open.size()] { return atFront() && n && g.openAt % n == i; }, 10, true});
        };
        auto rideLeavePause = [this, to, button, mode, front] {
            to("ridden 5 s", [this] { clock0 = g.sim.clock; }, [this] { return g.mode == M_RIDE && g.sim.clock >= clock0 + 5; }, 120);
            to("pause", button(PadReport::Menu), mode(M_PAUSE));
            steps.push_back({"pause: Main menu picked", button(PadReport::Down), [this] { return g.mode == M_PAUSE && Pad::rows[pad.row] == A_MENU; }, 10, true});
            to("Main menu: front page", button(PadReport::Jump), front, 120);
        };
        auto ridePage = [this](int i, const std::vector<int>& open) {
            return std::function<bool()>([this, c = open[(size_t)i]] { return ready && g.mode == M_TITLE && !g.front && !g.showMap && course == c; });
        };
        if (several >= 0) {
            pick(several);
            to("open mountain: chooser", button(PadReport::Jump), [this] { return ready && g.showMap; }, 120);
            to("chooser: second start", [this] { before = ui.map.at, tapPad(PadReport::Down); }, [this] { return ui.map.at != before; });
            to("conditions after the place", button(PadReport::Jump), [this] { return conditions && condRow == CR_RIDE; });
            to("riding from it", button(PadReport::Jump), [this] { return ready && g.mode == M_RIDE && !g.showMap && !conditions; }, 120);
            rideLeavePause();
        }
        if (single >= 0) {
            if (several >= 0)
                row("front page: Open mountains row again", FR_OPEN, button(PadReport::Down));
            pick(single);
            to("open mountain with one start: Ride page", button(PadReport::Jump), ridePage(single, open), 120);
            to("conditions", button(PadReport::Jump), [this] { return conditions; });
            to("riding it", button(PadReport::Jump), mode(M_RIDE), 120);
            rideLeavePause();
        }
        if (open.empty())
            to("an open mountain to ride", [] {}, [] { return false; }, 1);
        // the Ride page, by keys
        row("front page: Ride row", FR_RIDE, key(VK_DOWN));
        to("Ride page", key(VK_RETURN), [this] { return ready && g.mode == M_TITLE && !g.front && g.play < PLAY_LESSONS; });
        // the day, chosen before the ride: by keys, by pad, remembered, and not asked again from the pause menu
        static int chosen = 0;
        steps.push_back({"conditions page", key(VK_RETURN), [this] { return ready && conditions; }, 60, true});
        steps.push_back({"conditions: time of day row", key(VK_UP), [this] { return condRow == CR_TIME; }, 20, true});
        to("conditions: time changed", [this] { before = hour, tapKey(VK_RIGHT); }, [this] { return hour != before; });
        to("conditions: weather row", button(PadReport::Down), [this] { return condRow == CR_WEATHER; });
        to("conditions: weather changed", [this] { before = weather, tapPad(PadReport::Right); }, [this] { return weather != before; });
        to("conditions: left again", [this] { chosen = hour, tapPad(PadReport::Back); }, [this] { return !conditions; }, 60);
        steps.push_back({"conditions: remembered", key(VK_RETURN), [this] { return ready && conditions && hour == chosen && condRow == CR_RIDE; }, 60, true});
        to("conditions: surprise me", button(PadReport::Save), [this] { return conditions && condRow == CR_RIDE; });
        to("start again rides", key(VK_RETURN), [this] { return ready && g.mode == M_RIDE && !conditions; }, 120);
        to("the run has begun", [] {}, [this] { return g.sim.phase == RIDE; }, 30); // Focus is not for the start gate
        to("both sticks in: Focus", [this] { before = skips, tapPad(PadReport::Stick | PadReport::LStick); }, [this] { return g.sim.focusOn && skips == before && g.mode == M_RIDE; }, 60);
        to("next song by D-pad left", [this] { before = skips, tapPad(PadReport::Left); }, [this] { return skips == before + 1 && g.mode == M_RIDE; });
        to("next song by its key", [this] { before = skips, tapKey('N'); }, [this] { return skips == before + 1 && g.mode == M_RIDE; });
        to("paused", key(VK_ESCAPE), mode(M_PAUSE), 30);
        to("next song while paused", [this] { before = skips, tapPad(PadReport::Left); }, [this] { return skips == before + 1 && g.mode == M_PAUSE; });
        steps.push_back({"pause: Restart picked", button(PadReport::Down), [this] { return g.mode == M_PAUSE && Pad::rows[pad.row] == A_RESTART; }, 10, true});
        to("restarted without being asked again", button(PadReport::Jump), [this] { return ready && g.mode == M_RIDE && !conditions; }, 60);
        to("paused again", key(VK_ESCAPE), mode(M_PAUSE), 30);
        to("back to front", key(VK_HOME), front, 120);
        to("both sticks in a menu skip nothing", [this] { before = skips, tapPad(PadReport::Stick | PadReport::LStick); }, [this] { return skips == before && atFront(); });
        to("next song in a menu, the left stick in", [this] { before = skips, tapPad(PadReport::LStick); }, [this] { return skips == before + 1 && atFront(); });
        // mountains not yet won: their card, and no way of starting them
        to("mountains shut", [this] { walkLocks = true, unlocks.all = false, unlocks.opened.clear(), unlocks.fresh.clear(); }, front);
        row("front page: Ride row once more", FR_RIDE, key(VK_DOWN));
        to("Ride page once more", key(VK_RETURN), [this] { return ready && !g.front; });
        steps.push_back({"locked card", key(VK_RIGHT), [this] { return lockedShown() >= 0; }, 180, true});
        to("locked: Return starts nothing", key(VK_RETURN), [this] { return g.mode == M_TITLE && !conditions && lockedShown() >= 0; });
        to("locked: A starts nothing", button(PadReport::Jump), [this] { return g.mode == M_TITLE && !conditions && lockedShown() >= 0; });
        to("locked card: the next one", [this] { before = lockedShown(), tapPad(PadReport::Right); }, [this] { return ready && lockedShown() != before; }, 120);
        steps.push_back({"locked card again", key(VK_RIGHT), [this] { return lockedShown() >= 0; }, 180, true});
        to("locked card: back to front", button(PadReport::Back), front, 120);
        to("records with locked rows", [this] { perform(A_BOOK); }, [this] { return g.showBook && !ui.book.rows.empty(); });
        to("records: back", key(VK_ESCAPE), front);
        to("a new mountain", [this] { won = {"Larch Bends"}, wonT = 0, wonOn = -1; }, [this] { return wonOn == M_TITLE && wonT > .5f; });
        to("all mountains open again", [this] { walkLocks = false, unlocks.all = true, won.clear(); }, front);
        // the career and its next event
        row("front page: Career row", FR_CAREER, key(VK_UP));
        to("Career", key(VK_RETURN), [this] { return g.showCareer; });
        to("Career: back to front", key(VK_ESCAPE), front);
        to("Career again", key(VK_RETURN), [this] { return g.showCareer; });
        to("career event: riding", key(VK_RETURN), [this] { return ready && g.mode == M_RIDE && g.careerRun; }, 120);
        to("career event: pause", key(VK_ESCAPE), mode(M_PAUSE), 30);
        to("career event: back to front", key(VK_HOME), front, 120);
        // and one on another mountain by the pad's own button, which is read in the middle of a frame
        to("Career by the pad", button(PadReport::Jump), [this] { return g.showCareer; });
        to("career event by the pad: riding", [this] { g.career.at = findCourse(g.career.now().stops[1].course) == course ? 0 : 1, tapPad(PadReport::Jump); },
           [this] { return ready && g.mode == M_RIDE && g.careerRun; }, 120);
        to("career event by the pad: pause", key(VK_ESCAPE), mode(M_PAUSE), 30);
        to("career event by the pad: back to front", key(VK_HOME), front, 120);
        // rider and board
        row("front page: Rider and board row", FR_KIT, key(VK_DOWN));
        to("Rider and board", key(VK_RETURN), [this] { return g.choosing; });
        to("board row", key(VK_DOWN), [this] { return g.seeRow == 1; });
        to("jacket row", key(VK_DOWN), [this] { return g.seeRow == 2; });
        to("jacket turned", [this] { before = g.seeJacket, tapKey(VK_RIGHT); }, [this] { return g.seeRider != 0 || g.seeJacket != before; });
        // the wardrobe, by keys and by the pad
        to("wardrobe row", key(VK_DOWN), [this] { return g.seeRow == 3; });
        to("wardrobe", key(VK_RETURN), [this] { return g.piecePage; });
        to("wardrobe: a top chosen", [this] { before = g.seenPieces.v[PC_TOP], tapKey(VK_RIGHT); }, [this] { return g.seenPieces.v[PC_TOP] != before && g.pieces.v[PC_TOP] == g.seenPieces.v[PC_TOP]; });
        to("wardrobe: next row", key(VK_DOWN), [this] { return g.pieceRow == PC_LEGS; });
        to("wardrobe: back to the chooser", key(VK_ESCAPE), [this] { return g.choosing && !g.piecePage; });
        to("wardrobe by the pad", button(PadReport::Watch), [this] { return g.piecePage; });
        to("wardrobe: changed by the pad", [this] { before = g.seenPieces.v[PC_LEGS], tapPad(PadReport::Left); }, [this] { return g.seenPieces.v[PC_LEGS] != before; });
        to("wardrobe: all as the outfit", button(PadReport::Watch), [this] { return g.pieces.v[PC_TOP] == 0 && g.pieces.v[PC_LEGS] == 0; });
        to("wardrobe: back by the pad", button(PadReport::Back), [this] { return g.choosing && !g.piecePage; });
        to("jacket row again", key(VK_UP), [this] { return g.seeRow == 2; });
        to("board row again", key(VK_UP), [this] { return g.seeRow == 1; });
        to("board changed", [this] { before = g.seeBoard, tapKey(VK_RIGHT); }, [this] { return g.seeBoard != before; });
        to("rider row", button(PadReport::Up), [this] { return g.seeRow == 0; });
        to("rider changed", [this] { before = g.seeRider, tapPad(PadReport::Right); }, [this] { return g.seeRider != before; });
        to("Rider and board: back to front", key(VK_ESCAPE), front);
        // options, both ways in
        row("front page: Options row", FR_OPTIONS, key(VK_DOWN));
        to("Options", key(VK_RETURN), [this] { return g.options; });
        to("Options: back to front", key(VK_ESCAPE), front);
        to("Options by the pad's View", button(PadReport::View), [this] { return g.options; });
        to("Options: back by the pad", button(PadReport::Back), front);
        row("front page: Records row", FR_RECORDS, key(VK_UP));
        to("Records", key(VK_RETURN), [this] { return g.showBook; });
        to("Records: back to front", key(VK_ESCAPE), front);
        to("settings file untouched", [] {}, [this] { return iniNow() == iniWas; }, 3);
    }
    bool overdue(double t, const Step& s) { // and if so, how things stood
        if (t - stepFrom <= s.limit || ++looks <= 40)
            return false;
        fprintf(stderr,
                "menu: FAIL  %s: not after %.0f s (ready %d, raising %d, mode %d, front %d, showMap %d, spots %zu, course %s, row %d, open mountain %d of %zu, "
                "chooser %d, career %d, options %d, records %d)\n",
                s.name, s.limit, (int)ready, (int)raising, (int)g.mode, (int)g.front, (int)g.showMap, ui.map.spots.size(), ready ? CO.id.c_str() : "?",
                g.frontRow, g.openAt, openMountains().size(), (int)g.choosing, (int)g.showCareer, (int)g.options, (int)g.showBook);
        return true;
    }
    double born = 0;
    bool walk(double t) { // true when it is over, one way or the other
        if (!born)
            born = t;
        if (!ready) { // loading or raising: nothing is pressed, but time still runs
            if (steps.empty() && t - born > 600) {
                fprintf(stderr, "menu: FAIL  not loaded after 10 minutes\n");
                return true;
            }
            return stepAt < steps.size() && stepFrom && overdue(t, steps[stepAt]);
        }
        if (steps.empty()) {
            iniWas = iniNow();
            plan();
        }
        if (padDown) {
            pads.last = PadReport{};
            padSampled();
            padDown = false;
            return false;
        }
        if (stepAt >= steps.size()) {
            walkCode = 0;
            fprintf(stderr, "menu: all %zu screens ok\n", steps.size());
            return true;
        }
        Step& s = steps[stepAt];
        if (!stepFrom) {
            stepFrom = pressed = t, okAt = 0, looks = 0;
            if (!s.repeat || !s.done())
                s.act();
            return false;
        }
        if (s.done()) { // and it has to stay so for a moment
            if (!okAt)
                okAt = t;
            if (t - okAt > .7) {
                fprintf(stderr, "menu: ok    %s (%.1f s)\n", s.name, okAt - stepFrom);
                stepAt++;
                stepFrom = 0;
            }
            return false;
        }
        okAt = 0;
        if (overdue(t, s))
            return true;
        if (s.repeat && t - pressed > .6) {
            pressed = t;
            s.act();
        }
        return false;
    }
    // --hidden: once down, again from the top; a few seconds of that, then pause and back to the title
    int act_ = 0;
    double actAt = 0;
    bool script(double t) {
        if (act_ == 0 && g.mode == M_RESULTS && g.modeT > 2) {
            fprintf(stderr, "hidden: results at %.1f s, %ld points, from stage %d; riding again\n", g.sim.clock, g.sim.score, g.from + 1);
            perform(A_START);
            act_ = 1, actAt = nowS();
            return true;
        }
        if (act_ == 1 && ready && g.mode == M_RIDE && t > actAt + 6) {
            fprintf(stderr, "hidden: again on %s, z %.0f, %.1f s\n", CO.name.c_str(), g.sim.p.z, g.sim.clock);
            g.pause();
            act_ = 2, actAt = t;
            return true;
        }
        if (act_ == 2 && t > actAt + 1) {
            perform(A_MENU);
            act_ = 3, actAt = nowS();
            return true;
        }
        if (act_ == 3 && ready && t > actAt + 2) {
            fprintf(stderr, "hidden: title, on %s, mode %d\n", CO.id.c_str(), (int)g.mode);
            displayTimes.start = t - gRideSeconds - 1; // and done
            act_ = 4;
        }
        return false;
    }
    struct Pace_ { // every drawn frame of a hidden ride, and where its time went, ms
        struct F {
            float ms, z;
            int stage;
            float hold, sim, room, image, ui, make, sun, cull, send, show, gpu, rest;
            int strips, casts, skipped;
        };
        F now{};
        std::vector<F> all;
        double was = 0;
        void drawn(double t, float z) {
            now.ms = (float)((t - was) * 1000);
            now.z = z;
            now.stage = CO.stage;
            now.rest = now.ms - now.hold - now.sim - now.room - now.image - now.ui - now.make - now.send - now.show; // in none of the others
            if (was > 0 && t - was < 5)
                all.push_back(now);
            was = t;
            now = F();
        }
        void report() {
            if (all.empty())
                return;
            std::vector<F> s = all;
            std::sort(s.begin(), s.end(), [](const F& a, const F& b) { return a.ms > b.ms; });
            int over = 0, busy = 0;
            for (auto& f : s)
                over += f.ms > 20, busy += f.ms > 20 && f.strips + f.casts > 0;
            fprintf(stderr, "frames: %zu, median %.2f ms, 99th %.2f ms, %d over 20 ms, the sun map at work in %d of those\n", s.size(), s[s.size() / 2].ms, s[s.size() / 100].ms, over, busy);
            fprintf(stderr, "   ms  | stage     z | hold   sim  room image    ui  make (sun cull)  send  show | rest | gpu before | strips casts skipped\n");
            for (size_t i = 0; i < std::min<size_t>(40, s.size()); i++) {
                const F& f = s[i];
                fprintf(stderr, " %5.1f | %d %8.0f | %4.1f %5.1f %5.1f %5.1f %5.1f %5.1f (%.1f %.1f) %5.1f %5.1f | %5.1f | %6.1f | %d %d %d\n", f.ms, f.stage, f.z, f.hold, f.sim, f.room, f.image, f.ui, f.make, f.sun, f.cull, f.send, f.show, f.rest, f.gpu,
                        f.strips, f.casts, f.skipped);
            }
            fprintf(stderr, "sun map: %d tiles drawn, %d of them in one go; gpu says: %s\n", sunTiles, sunRushed, gpu.err.empty() ? "no errors" : gpu.err.c_str());
        }
    } pace_;
    double stageFrom = 0;
    void toStage(int i, int why) {
        if (i < 0)
            return;
        stageFrom = nowS();
        if (gHidden)
            fprintf(stderr, "stage: leaving %s at z %.0f, x %.1f, clock %.2f, %.1f m/s, score %ld\n", CO.id.c_str(), g.sim.p.z, g.sim.p.x, g.sim.clock, g.sim.spd, g.sim.score);
        waitForGpu();
        dlss.run(false);
        ready = false;
        raising = true;
        staging = why;
        if (why != GO_ON)
            notice(L"Raising " + wide(gCourses[(size_t)i].name) + L"…", 60);
        if (worker.joinable())
            worker.join();
        worker = std::thread([this, i] {
            bool got = false;
            if (comingIs >= 0) {
                auto c = coming.get();
                if (c.first == i && comingIs == i)
                    CO = std::move(c.second), got = true;
                comingIs = -1;
            }
            okay = got || pickCourse(i);
            auto w = std::make_unique<World>();
            const bool good = okay && r.init(w.get());
            world.swap(w);
            PostMessageW(win, WM_RAISED, good, 0);
        });
    }
    void staged(bool good) {
        worker.join();
        raising = false;
        const int why = staging;
        staging = GO_NOWHERE;
        if (!good)
            return fatal(r.err.empty() ? "The next part of the mountain could not be read." : r.err);
        g.W = g.field.W = world.get();
        ready = true;
        light();
        if (why == GO_ON) {
            g.arrive();
            const uint begun = g.goals.doneAtStart;
            loadFinds();
            g.goals.doneAtStart = begun;
            const std::wstring k = L"camp_" + wide(home().id);
            if (CO.stage > read(k.c_str(), 1) && !gRideSeconds)
                write(k.c_str(), CO.stage);
        } else {
            const int event = g.event, start = g.from;
            g.menuHome();
            g.boot(world.get());
            if (why == GO_HOME)
                describe();
            else {
                loadFinds();
                g.event = event;
                g.from = start;
                g.go(true);
                g.pauseA = g.resA = 0;
            }
            notice(wide(CO.stage > 1 ? CO.stageName : CO.name), 1.2);
        }
        letGo();
        last = nowS();
        pace_.was = 0;
        if (gHidden)
            fprintf(stderr, "stage: on %s at z %.0f, x %.1f, clock %.2f, %.1f m/s, score %ld, after %.2f s\n", CO.id.c_str(), g.sim.p.z, g.sim.p.x, g.sim.clock, g.sim.spd, g.sim.score, last - stageFrom);
        fflush(stderr);
    }
    void shift(int d) { // on the title screen
        const int n = shownCourses();
        if (g.play == PLAY_LESSONS && g.mode == M_TITLE && !job && ready) {
            g.lessonAt = (g.lessonAt + d + NLESSON) % NLESSON;
            return;
        }
        if (n < 2 || job || !ready || g.mode != M_TITLE || g.touring())
            return;
        const int to = ((peek >= 0 ? peek : wantCourse) + d + n) % n;
        if (!mapOpen(to)) { // its card: nothing is raised for it
            peek = to;
            wantCourse = course, switchAt = 0;
            return;
        }
        peek = -1;
        wantCourse = to;
        switchAt = nowS() + .45; // a few quick taps load one mountain, not each on the way
        notice(wide(gCourses[(size_t)wantCourse].name), 1.5);
    }
    void choose(int d) { // up and down the list of modes, past the ones this mountain has no room for
        int p = g.play;
        if (p >= PLAY_LESSONS) // the lessons and the tour stand alone
            return;
        auto mode = [](int at) { return at <= PLAY_RACE ? at : at - 1; };
        int at = p + (p > PLAY_RACE || (p == PLAY_RACE && g.mad));
        do
            at = (at + d + PLAY_LESSONS + 1) % (PLAY_LESSONS + 1);
        while (!canPlay(mode(at), *world));
        perform(at == PLAY_RACE + 1 ? A_MAD : Act(A_PLAY0 + mode(at)));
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
            if (good) {
                measure(*w);
                drawMap();
            }
            world.swap(w);
            PostMessageW(win, WM_RAISED, good, 0);
        });
    }
    void raised(bool good) {
        if (staging != GO_NOWHERE)
            return staged(good);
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
        g.field.W = g.W;
        g.menuHome();
        g.boot(world.get());
        g.event = event;
        if (!g.touring() && !canPlay(g.play, *world))
            g.play = PLAY_SCORE;
        ready = true;
        describe();
        peek = -1;
        if (!gRideSeconds && !g.touring() && !careerPending && g.play != PLAY_LESSONS && mapOpen(course))
            saves.put(ini, L"course", wide(CO.id));
        notice(okay ? wide(CO.name) : L"That mountain's survey could not be read", okay ? 1.2 : 4);
        letGo();
        last = nowS();
        ready = true;
        const bool go = startWhenRaised && okay;
        startWhenRaised = false;
        if (std::exchange(chooseWhenRaised, false) && okay)
            openStart();
        const bool season = careerPending;
        careerPending = false;
        if (go && season)
            careerEvent();
        else if (go && g.touring())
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
        if (gHidden) // it would show the window
            return;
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
    bool padLive() const { return gWalk || (pads.connected() && front()); } // a controller to be listened to, or the script's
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
        if (a == A_TRACK) {
            skips++;
            opt.nextTrack = true;
            return;
        }
        if (conditions) {
            if (a == A_COND_GO)
                condGo();
            else if (a == A_COND_BACK)
                closeConditions();
            else if (a == A_COND_SURPRISE)
                condSurprise();
            else if (a >= A_COND_LESS && a < A_FRONT)
                condChange((a - A_COND_LESS) % 3, a < A_COND_MORE ? -1 : 1);
            if (a != A_MUTE && a != A_FULL && a != A_QUIT && a != A_DLSS && a != A_GENERATE)
                return; // nothing behind the page can be worked
        }
        if (a >= A_COND_GO && a < A_FRONT)
            return;
        if (offering) // any press answers it
            return answerOffer(a == A_OFFER_YES);
        if (a == A_OFFER_YES || a == A_OFFER_NO)
            return;
        if (a == A_SAVE || a == A_PORTRAIT) {
            save(a == A_PORTRAIT);
            return;
        }
        if (a == A_WATCH && g.mode != M_TITLE && !g.reel.best) {
            notice(L"Ride a clean turn or land a jump to unlock replay", 2.6);
            return;
        }
        if (g.mode == M_TITLE && g.front && !g.choosing && !g.showCareer && !g.showBook && !g.options) {
            if (a >= A_ROW0 && a < A_PLAY0)
                return activate(a - A_ROW0);
            if (a == A_PREV || a == A_NEXT)
                return moveOpen(a == A_NEXT ? 1 : -1);
        }
        if (a >= A_ROW0 && a < A_PLAY0)
            return;
        if (a == A_FRONT)
            return toFront();
        if (a == A_QUIT)
            return (void)PostMessageW(win, WM_CLOSE, 0, 0);
        if (a == A_OPTIONS)
            return openOptions();
        if (a == A_MAP) {
            g.showMap = false;
            if (std::exchange(fromFront, false))
                toFront();
            return;
        }
        if (a >= A_SPOT0)
            return spot(a - A_SPOT0);
        if (a == A_BOOK) {
            if (g.showBook)
                g.showBook = false;
            else if (g.mode == M_TITLE && !g.options)
                openBook();
            return;
        }
        if (a == A_KIT || a == A_CAREER) {
            if (g.mode != M_TITLE || g.options || g.showBook)
                return;
            if (a == A_KIT && !g.showCareer)
                g.choosing ? void(g.choosing = false) : openChooser();
            else if (a == A_CAREER && !g.choosing)
                g.showCareer ? void(g.showCareer = false) : openCareer();
            return;
        }
        if (a == A_STATS || a == A_RESPEC || a == A_STAT_WHEN || (a >= A_STAT_MORE && a < A_STAT_LESS + 8)) {
            if (!g.choosing || g.mode != M_TITLE || g.piecePage)
                return;
            if (a == A_STATS) { // the points are the chosen rider's, not one only being looked at
                g.statPage = !g.statPage;
                g.seeRider = g.rider, g.seeBoard = g.board;
            } else if (a == A_RESPEC)
                g.stats.respec(g.rider);
            else if (a == A_STAT_WHEN)
                write(L"statsCareerOnly", g.statsCareerOnly = !g.statsCareerOnly);
            else
                g.stats.add(g.rider, (a - A_STAT_MORE) % NSTAT, a < A_STAT_LESS ? 1 : -1);
            return;
        }
        if (a == A_PIECES || a == A_PIECE_RESET || (a >= A_PIECE_MORE && a < A_PIECE_LESS + NPIECE)) {
            if (!g.choosing || g.mode != M_TITLE || g.statPage)
                return;
            if (a == A_PIECES) { // dressing the chosen rider, not one only being looked at
                g.piecePage = !g.piecePage;
                g.deckTurn = 0;
                g.seeRider = g.rider, g.seeBoard = g.board, g.seeJacket = g.jacket;
                g.seenPieces = g.pieces;
            } else if (a == A_PIECE_RESET) {
                g.pieces = g.seenPieces = Pieces();
                g.pieces.save(writeInt());
            } else {
                g.pieceRow = (a - A_PIECE_MORE) % 16;
                changePiece(a < A_PIECE_LESS ? 1 : -1);
            }
            return;
        }
        if (a >= A_RIDER_PREV && a <= A_WEAR_NEXT) {
            if (g.choosing && !g.statPage)
                changeLook((a - A_RIDER_PREV) / 2, (a - A_RIDER_PREV) % 2 ? 1 : -1);
            return;
        }
        if (a == A_CAREER_GO || a == A_SEASON_PREV || a == A_SEASON_NEXT) {
            if (!g.showCareer || g.mode != M_TITLE)
                return;
            if (a != A_CAREER_GO)
                return changeSeason(a == A_SEASON_NEXT ? 1 : -1);
            careerEvent();
            if (pads.connected())
                pad.reset(pads.last);
            return;
        }
        if (g.mode == M_TITLE && (g.choosing || g.showCareer) && a != A_MUTE && a != A_FULL && a != A_QUIT && a != A_DLSS && a != A_GENERATE)
            return; // nothing behind these screens can be worked
        if (a == A_START && g.careerRun && g.mode == M_RESULTS) { // back to the standings
            g.menuHome();
            setSnow(std::clamp(read(L"snow", 0), 0, NSNOW - 1)), setWeather(std::clamp(read(L"weather", 0), 0, 5));
            light();
            describe();
            openCareer();
            if (pads.connected())
                pad.reset(pads.last);
            return;
        }
        if (a == A_JACKET || a >= A_SWATCH) {
            if (g.mode != M_TITLE)
                return;
            return a == A_JACKET ? nextJacket(1) : wear(a - A_SWATCH);
        }
        if (a == A_START && lockedShown() >= 0) { // a mountain not yet won cannot be started, however it is asked
            audio.ui(SnowAudio::UI_BACK);
            notice(L"Locked. Win it: " + wide(lockView(lockedShown()).wins), 2);
            return;
        }
        if (wantCourse == course)
            switchAt = 0;
        if (a == A_START && switchAt > 0) // the mountain just chosen, not the one still on screen
            return startWhenRaised = true, raise();
        if (a == A_PREV || a == A_NEXT)
            return shift(a == A_NEXT ? 1 : -1);
        if (a == A_SNOW) {
            if (g.mode == M_TITLE && !g.touring() && g.play != PLAY_LESSONS) {
                setSnow((SNOWDAY + 1) % NSNOW);
                write(L"snow", SNOWDAY);
            }
            return;
        }
        if (a == A_HOUR) { // each in turn, and back to the mountain's own
            if (g.mode == M_TITLE && !g.touring() && g.play != PLAY_LESSONS) {
                do
                    hour = hour >= 3 ? -1 : hour + 1;
                while (hour == CO.asMade); // that one is "as made" already
                write(L"hour", hour);
                light();
            }
            return;
        }
        if (a == A_WEATHER) {
            if (g.mode == M_TITLE && !g.touring() && g.play != PLAY_LESSONS) {
                setWeather(weather + 1);
                write(L"weather", weather);
            }
            return;
        }
        if (a == A_TORCH)
            return flipTorch();
        if (a == A_PHOTO)
            return startPhoto();
        if (a == A_SPECIALS) {
            ui.specialList = !ui.specialList;
            ui.book.tot.specials = g.totals.specials; // the ones done are picked out
            return;
        }
        if (a == A_RIVALS) {
            if (g.mode == M_TITLE)
                write(L"rivals", g.level = (g.level + 1) % NLEVELS);
            return;
        }
        // the day is chosen last, after the mountain, the mode and on an open mountain the place
        if (a == A_START && g.mode == M_TITLE && !g.touring() && !g.careerRun && g.play != PLAY_LESSONS && !condAsked && !gRideSeconds) {
            if ((CO.stages > 1 || CO.dropAts.size() > 1) && !g.showMap && whereToStart())
                return;
            return openConditions();
        }
        if (CO.stages > 1 || CO.dropAts.size() > 1) { // a mountain with more than one place to begin
            if (a == A_START && g.mode == M_TITLE && !g.touring() && (!gRideSeconds || gHidden)) {
                if (!g.showMap && whereToStart())
                    return;
                g.showMap = fromFront = false;
                const MapView::Spot at = ui.map.spots.empty() ? MapView::Spot() : ui.map.spots[(size_t)ui.map.at];
                g.from = at.panel;
                if (at.panel > 0) {
                    g.event = canPlay(g.play, *world) ? g.play : PLAY_SCORE;
                    return toStage(stageAt(at.panel), GO_FRESH);
                }
            }
            const bool again = (a == A_RESTART && g.mode != M_TITLE) || (a == A_START && g.mode == M_RESULTS);
            if (again && CO.stage > 0 && CO.stage - 1 != g.from) // back to where he set off from
                return toStage(stageAt(g.from), GO_FRESH);
            if (a == A_MENU && CO.stage > 1 && (g.mode == M_PAUSE || g.mode == M_RESULTS))
                return toStage(course, GO_HOME);
        }
        if (a == A_START && g.touring() && !g.careerRun && (g.mode == M_TITLE || g.mode == M_RESULTS)) {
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
        if (a == A_START && g.mode == M_TITLE && g.play == PLAY_LESSONS)
            return lessonStart(g.lessonAt);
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
        const int picked = g.play;
        if (a == A_PAUSE)
            pauseRide();
        else
            g.act(a);
        if (((a >= A_PLAY0 && a <= A_PLAY0 + NPLAY) || a == A_MAD) && !gRideSeconds) {
            write(L"mode", savedPlay(g.play));
            write(L"mad", g.mad);
            if (g.play < PLAY_LESSONS)
                write(L"rideMode", savedPlay(g.play));
        }
        if ((a >= A_PLAY0 && a <= A_PLAY0 + NPLAY) || a == A_MAD) {
            g.itemsOn = g.mad && g.play == PLAY_RACE && !g.careerRun;
            raceBests(), readKits();
            light(), g.rec.kit = g.play < NPLAY ? kits[g.play] : 0;
        }
        if (picked == PLAY_LESSONS && g.play != PLAY_LESSONS)
            leftLessons();
        if (a == A_MENU && old != M_TITLE && g.mode == M_TITLE && !gRideSeconds)
            toFront();
        if (a == A_MENU) {
            if (!g.touring())
                setSnow(std::clamp(read(L"snow", 0), 0, NSNOW - 1)), setWeather(std::clamp(read(L"weather", 0), 0, 5));
            light();
            describe();
        }
        if (pads.connected() && (old != g.mode || a == A_RESTART))
            pad.reset(pads.last);
        if (m != g.muted)
            write(L"muted", g.muted);
    }
    // The player's head torch, on the run only. It stays as pressed for as long as he keeps riding, restarts and the next
    // ride from the results included. The menu, or a new choice in the options, hands it back to the option
    void flipTorch() {
        if (g.mode != M_RIDE || g.photo.on || g.options)
            return;
        r.torchOwn = torchFlip(r.torchOwn, opt.torch, nightHour());
        audio.ui(SnowAudio::UI_MOVE);
        g.tell(r.torchOwn ? "Head torch on" : "Head torch off", "");
    }
    void cycleHud() { // full, minimal, off
        opt.hudParts = (opt.hudParts + 1) % 3;
        applyOptions();
        saveOptions();
    }
    // ---- the intro film (Intro.h). mayStart: the opening, which an offer of lessons waits for
    bool mayFilm(bool mayStart) const {
        return ready && g.mode == M_TITLE && g.front && !g.options && !g.showBook && !g.showMap && !g.choosing && !g.showCareer && !g.photo.on &&
               !conditions && lockedShown() < 0 && won.empty() && !updates.open() && !job && switchAt <= 0 && dragging < 0 &&
               !(note && IsWindowVisible(note)) && (mayStart || !offering) && !gRideSeconds && !gWalk && !gHidden && front();
    }
    void startFilm(bool again, bool wait = false) {
        voice.hush();
        if (again && opt.musicOn)
            music.next(), skips++; // the next in the running order; at the start it is the next one already
        waitForGpu();
        film.begin(*world, g, opt.calm != 0, again, wait);
    }
    void endFilm(bool skipped) {
        film.stop();
        film.tail = skipped ? 9.f : 0.f;
        r.weatherChanged();
        g.sim.trailReset = true; // the film's tracks are not on the player's snow
        g.modeT = skipped ? 1.2f : 0.f;
        audio.turbo(0);
        gate.stir();
        told.still = told.idle = 0;
        if (film.again)
            voice.say("title", Voice::MENU); // at the start he says it himself
    }
    // a controller button skips the film, and is used up
    bool filmPad() {
        const bool pressed = intro::padPressed(pad);
        pad.taps = 0;
        if (!pressed)
            return false;
        squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
        pad.reset(pads.last);
        endFilm(true);
        return true;
    }
    // a frame of the film, in place of the game's. False once it is over
    bool filmFrame(double t, float dt) {
        const bool seen = front() || !win || gFilmBench;
        if (!film.update(seen ? dt : 0)) {
            endFilm(false);
            return false;
        }
        const Sim& s = film.live.me;
        const bool quiet = g.muted || (opt.muteAway && !seen);
        pads.quiet();
        audio.snow(s.snow.x, s.snow.y, SNOWDAY == SNOW_SLUSH);
        audio.rail(railSound(s));
        audio.weather(windAt(s.p.z, film.wall), 0);
        audio.others(0, 0, 0);
        audio.turbo(s.burning && !quiet ? 1.f : 0.f);
        audio.update(s.spd, 0, 0, s.air, s.air ? mx(0, s.height) : 0, s.pulse.landing, false, false, false, (int)M_RIDE, quiet);
        film.live.me.pulse = Pulse();
        for (const items::Event& e : film.live.loot.events)
            if (!quiet)
                audio.item(e.cue, sat(1 - len(e.p - film.cam.p) / 55), 0);
        film.live.loot.events.clear();
        voice.step(dt);
        music.scene((int)M_TITLE, false, 0, 0, dt);
        tendSong(); // no banner for it: the film has its own lettering
        return true;
    }
    void tendSong() {
        if (opt.nextTrack)
            music.next(), opt.nextTrack = false;
        std::string title, artist, file;
        float since = 99;
        if (opt.musicOn && music.nowPlaying(title, artist, since, &file)) {
            if (file != songSaved && !gRideSeconds) // so that the game goes on with the next one when it is opened again
                saves.put(ini, L"song", wide(music_detail::packName(songSaved = file)));
            opt.nowPlaying = artist.empty() ? title : title + ", " + artist;
            ui.song = title;
            ui.singer = artist;
        } else
            opt.nowPlaying = music.count() ? "Nothing yet" : "No songs in the music folder";
        songT = since;
    }
    void press(WPARAM vk, UINT scan, bool down, bool again) {
        if (film.on) { // any key at all, and it is used up in the skipping
            if (down && !again) {
                filmKey = vk;
                endFilm(true);
            }
            return;
        }
        if (vk == filmKey && filmKey) {
            if (down && again)
                return;
            filmKey = 0;
            if (!down)
                return;
        }
        if (down)
            gate.stir();
        if (job) {
            if (vk == VK_ESCAPE && down)
                job->cancel.store(true);
            return;
        }
        const bool ctrl = GetKeyState(VK_CONTROL) < 0;
        const int code = arrowCode((int)(scan & 0x1ff)), b = opt.boundTo(code);
        // the next song, from any screen (but not while that key is being chosen)
        if (b == B_TRACK && down && !ctrl && !(g.options && ui.os.capture >= 0)) {
            if (!again && ready && !gRideSeconds)
                perform(A_TRACK);
            return;
        }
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
        if (offering)
            return answerOffer(vk == VK_RETURN || vk == VK_SPACE);
        if (updates.open() && atMenu() && vk != VK_F11)
            return updates.key(vk, again);
        if (g.mode == M_RIDE && g.teaching() && g.lesson.state != LessonRun::GOING && vk == VK_RETURN) {
            g.lessonAsk = g.lesson.state == LessonRun::PASSED ? 1 : 2;
            return;
        }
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
        if (conditions) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_BACK)
                perform(A_COND_BACK);
            else if (vk == VK_UP || vk == VK_DOWN)
                condRow = (condRow + (vk == VK_DOWN ? 1 : NCOND - 1)) % NCOND;
            else if ((vk == VK_LEFT || vk == VK_RIGHT) && condRow <= CR_SNOW)
                condChange(condRow, vk == VK_RIGHT ? 1 : -1);
            else if (vk == VK_RETURN || vk == VK_SPACE)
                condPress();
            return;
        }
        if (g.showMap) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_BACK)
                perform(A_MAP);
            else if (vk == VK_RETURN || vk == VK_SPACE)
                perform(A_START);
            else if (vk == VK_UP || vk == VK_LEFT || vk == VK_DOWN || vk == VK_RIGHT)
                moveSpot(vk == VK_DOWN || vk == VK_RIGHT ? 1 : -1);
            return;
        }
        if (g.mode == M_TITLE && g.choosing && g.statPage) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_BACK || vk == 'S')
                perform(A_STATS);
            else if (vk == VK_UP || vk == VK_DOWN)
                g.statRow = (g.statRow + (vk == VK_DOWN ? 1 : NSTAT)) % (NSTAT + 1);
            else if (vk == VK_DELETE)
                perform(A_RESPEC);
            else if (vk == VK_RIGHT || vk == VK_RETURN || vk == VK_LEFT)
                statStep(vk != VK_LEFT);
            return;
        }
        if (g.mode == M_TITLE && g.choosing && g.piecePage) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_BACK || vk == VK_RETURN || vk == 'C')
                perform(A_PIECES);
            else if (vk == VK_UP || vk == VK_DOWN)
                g.pieceRow = (g.pieceRow + (vk == VK_DOWN ? 1 : NPIECE - 1)) % NPIECE, g.deckTurn = 0;
            else if (vk == VK_LEFT || vk == VK_RIGHT)
                changePiece(vk == VK_RIGHT ? 1 : -1);
            else if (vk == VK_DELETE)
                perform(A_PIECE_RESET);
            return;
        }
        if (g.mode == M_TITLE && (g.choosing || g.showCareer)) {
            ui.pad = nullptr;
            if (vk == 'C' && g.choosing || g.choosing && g.seeRow == 3 && (vk == VK_RETURN || vk == VK_SPACE || vk == VK_LEFT || vk == VK_RIGHT))
                return perform(A_PIECES);
            if (vk == 'S' && g.choosing)
                return perform(A_STATS);
            if (vk == VK_ESCAPE || vk == VK_BACK)
                perform(g.choosing ? A_KIT : A_CAREER);
            else if (vk == VK_RETURN || vk == VK_SPACE)
                perform(g.choosing ? A_KIT : A_CAREER_GO);
            else if (g.choosing && (vk == VK_UP || vk == VK_DOWN))
                g.seeRow = std::clamp(g.seeRow + (vk == VK_DOWN ? 1 : -1), 0, 3);
            else if (vk == VK_LEFT || vk == VK_RIGHT) {
                if (g.choosing)
                    changeLook(g.seeRow, vk == VK_RIGHT ? 1 : -1);
                else
                    changeSeason(vk == VK_RIGHT ? 1 : -1);
            } else if (vk == 'R' && g.choosing)
                perform(A_KIT);
            else if (vk == 'K' && g.showCareer)
                perform(A_CAREER);
            return;
        }
        if (g.showBook) {
            ui.pad = nullptr;
            if (vk == VK_ESCAPE || vk == VK_TAB || vk == VK_RETURN || vk == VK_BACK)
                perform(A_BOOK);
            else if (vk == VK_UP || vk == VK_DOWN || vk == VK_PRIOR || vk == VK_NEXT)
                bookPage(vk == VK_DOWN || vk == VK_NEXT ? 1 : -1);
            return;
        }
        if (g.mode == M_TITLE && g.front) {
            ui.pad = nullptr;
            if (vk == VK_UP || vk == VK_DOWN)
                return moveRow(vk == VK_DOWN ? 1 : -1);
            if (vk == VK_LEFT || vk == VK_RIGHT)
                return moveOpen(vk == VK_RIGHT ? 1 : -1);
            if (vk == VK_RETURN || vk == VK_SPACE)
                return activate(g.frontRow);
            if (vk == 'J' || vk == 'C' || vk == 'V' || vk == 'B' || vk == 'G') // those are the Ride page's
                return;
        }
        if (lockedShown() >= 0) { // the card of a locked mountain
            ui.pad = nullptr;
            if (vk == VK_LEFT || vk == VK_RIGHT)
                shift(vk == VK_RIGHT ? 1 : -1);
            else if (vk == VK_ESCAPE || vk == VK_BACK)
                toFront();
            else if (vk == VK_RETURN || vk == VK_SPACE)
                perform(A_START); // which says no, and why
            else if (vk == 'O')
                openOptions();
            else if (vk == VK_TAB)
                perform(A_BOOK);
            else if (vk == 'M')
                perform(A_MUTE);
            return;
        }
        if (g.mode == M_TITLE && !g.front && (vk == VK_ESCAPE || vk == VK_BACK))
            return toFront();
        if (g.mode == M_TITLE && (vk == 'R' || vk == 'K'))
            return perform(vk == 'R' ? A_KIT : A_CAREER);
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
        if (g.mode == M_PAUSE && vk == 'T')
            return perform(A_SPECIALS);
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
        case B_TORCH: return perform(A_TORCH);
        case B_ITEM:
            if (g.mode == M_RIDE) // at the results E still saves the film
                return perform(A_ITEM);
            break;
        case B_PHOTO: return startPhoto();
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
        if (!front() && !gWalk)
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
        if (f && !gRideSeconds && !gWalk) {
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
        // set as one piece and written as one: stderr has no buffer, and a letter at a time to a file held the ride up for 25 ms
        char line[256];
        const int len_ = snprintf(line, sizeof line, "%.1f drawn/s x%d shown  %.1f ticks/s  GPU %.2f ms  turnaround %.2f ms  tier %d  %dx%d to %dx%d  DLSS %s  FG %d  %d tris\n", drawn / el, shownPer, ticks / el,
                gpuSum / n, turnSum / n, gov.lvl, r.T.W, r.T.H, dw, dh, DLSS_NAMES[upscaling], (int)dlss.live, r.lastTris);
        fwrite(line, 1, (size_t)std::clamp(len_, 0, (int)sizeof line - 1), stderr);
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
        pace_.now.hold += (float)((nowS() - t) * 1000);
        t = nowS();
        const float dt = (float)(t - last);
        last = t;
        ticks++;
        const Pads::Change pc = gHidden ? Pads::Change() : pads.poll(t);
        padChanged(pc);
        if (g.mode == M_TITLE)
            r.torchOwn = -1; // off the hill: the option has the say again
        if (pads.slot >= 0)
            padSampled();
        if (film.on) {
            if (padLive() && filmPad())
                return;
            if (filmFrame(t, dt))
                return draw(t);
        } else if (!gRideSeconds) {
            if (padLive() && intro::padStirred(pad))
                gate.stir();
            if (const int due = gate.tick(opt.intro, mayFilm(false), mayFilm(true), dt)) {
                startFilm(due == 2);
                if (!ready || filmFrame(t, dt))
                    return draw(t);
            }
            film.tail += dt;
        }
        // both sticks pressed in together is Focus, on the run, and neither does what it does alone
        const unsigned both = PadReport::Stick | PadReport::LStick;
        const bool sticks = ((pad.held | pad.taps) & both) == both;
        if (sticks) {
            pad.taps &= ~both;
            chordAt = t;
        }
        // the left stick pressed in: the next song, wherever the D-pad's left is wanted for something else
        if ((pad.taps & PadReport::LStick) && g.mode != M_RIDE && !g.photo.on && !gRideSeconds && padLive()) {
            pad.taps &= ~(unsigned)PadReport::LStick;
            perform(A_TRACK);
        }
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
        in.focus = turn(B_FOCUS) || (t - chordAt < .075 && g.mode == M_RIDE && !g.photo.on && padLive());
        tickUpdates(t);
        if (updates.open() && atMenu()) {
            in = Input();
            if (padLive()) {
                const uint t_ = pad.taps;
                pad.taps = 0;
                squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
                pad.reset(pads.last);
                if (t_ & (PadReport::Up | PadReport::NavUp | PadReport::Left))
                    updates.card.move(-1);
                else if (t_ & (PadReport::Down | PadReport::NavDown | PadReport::Right))
                    updates.card.move(1);
                else if (t_ & PadReport::Jump)
                    updates.act(updates.card.chosen());
                else if (t_ & (PadReport::Back | PadReport::Menu))
                    updates.act(updates.card.back());
            }
        } else if (g.photo.on) {
            runPhoto(dt);
            in = Input();
            if (padLive()) {
                if (pad.taps & PadReport::Jump)
                    shoot = true;
                if (pad.taps & (PadReport::Back | PadReport::Menu))
                    g.photo.on = false;
                pad.taps = 0;
                pad.reset(pads.last);
            }
        } else if (g.options) {
            in = Input();
            if (!gRideSeconds && padLive())
                optionPad(t);
        } else if (conditions) {
            in = Input();
            if (padLive()) {
                const uint t_ = pad.taps;
                pad.taps = 0;
                const int across = pad.steer > .55f ? 1 : pad.steer < -.55f ? -1 : 0;
                const int stick = across && !condStick ? across : 0;
                condStick = std::fabs(pad.steer) < .3f ? 0.f : across ? 1.f : condStick;
                squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
                if (t_ & PadReport::Back)
                    perform(A_COND_BACK);
                else if (t_ & (PadReport::Up | PadReport::NavUp | PadReport::Down | PadReport::NavDown))
                    condRow = (condRow + (t_ & (PadReport::Down | PadReport::NavDown) ? 1 : NCOND - 1)) % NCOND;
                else if (((t_ & (PadReport::Left | PadReport::Right)) || stick) && condRow <= CR_SNOW)
                    condChange(condRow, (t_ & PadReport::Right) || stick > 0 ? 1 : -1);
                else if (t_ & PadReport::Save)
                    condSurprise();
                else if (t_ & (PadReport::Jump | PadReport::Menu)) {
                    pad.reset(pads.last);
                    condPress();
                    if (!ready)
                        return;
                }
            }
        } else if (g.showMap) {
            in = Input();
            if (padLive()) {
                const uint t_ = pad.taps;
                pad.taps = 0;
                pad.reset(pads.last);
                if (t_ & (PadReport::Back | PadReport::Menu))
                    perform(A_MAP);
                else if (t_ & PadReport::Jump)
                    return perform(A_START);
                else if (t_ & (PadReport::Up | PadReport::NavUp | PadReport::Left))
                    moveSpot(-1);
                else if (t_ & (PadReport::Down | PadReport::NavDown | PadReport::Right))
                    moveSpot(1);
            }
        } else if (offering && g.mode == M_TITLE) {
            in = Input();
            if (padLive() && pad.taps) {
                const bool yes = pad.taps & PadReport::Jump;
                pad.taps = 0;
                pad.reset(pads.last);
                answerOffer(yes);
                if (!ready)
                    return;
            }
        } else if (g.mode == M_TITLE && (g.choosing || g.showCareer)) {
            in = Input();
            if (padLive()) {
                const bool left = pad.taps & PadReport::Left, right = pad.taps & PadReport::Right;
                const bool up = pad.taps & (PadReport::Up | PadReport::NavUp), dn = pad.taps & (PadReport::Down | PadReport::NavDown);
                if (g.choosing && g.piecePage) {
                    if (pad.taps & (PadReport::Back | PadReport::Jump))
                        perform(A_PIECES);
                    else if (pad.taps & PadReport::Menu)
                        perform(A_KIT);
                    else if (pad.taps & PadReport::Watch)
                        perform(A_PIECE_RESET);
                    else if (up || dn)
                        g.pieceRow = (g.pieceRow + (dn ? 1 : NPIECE - 1)) % NPIECE, g.deckTurn = 0;
                    else if (left || right)
                        changePiece(right ? 1 : -1);
                } else if (g.choosing && ((pad.taps & PadReport::Watch) || (g.seeRow == 3 && (left || right || (pad.taps & PadReport::Jump))))) {
                    perform(A_PIECES);
                } else if (g.choosing && (g.statPage || (pad.taps & PadReport::Save))) {
                    if (pad.taps & (PadReport::Save | PadReport::Back))
                        perform(A_STATS);
                    else if (pad.taps & PadReport::Menu)
                        perform(A_KIT);
                    else if (pad.taps & PadReport::Watch)
                        perform(A_RESPEC);
                    else if (up || dn)
                        g.statRow = (g.statRow + (dn ? 1 : NSTAT)) % (NSTAT + 1);
                    else if (left || right || (pad.taps & PadReport::Jump))
                        statStep(!left);
                } else if (pad.taps & (PadReport::Back | PadReport::Menu))
                    perform(g.choosing ? A_KIT : A_CAREER);
                else if (pad.taps & PadReport::Jump)
                    perform(g.choosing ? A_KIT : A_CAREER_GO);
                else if (g.choosing && (pad.taps & (PadReport::Up | PadReport::NavUp | PadReport::Down | PadReport::NavDown)))
                    g.seeRow = std::clamp(g.seeRow + (dn ? 1 : -1), 0, 3);
                else if (left || right) {
                    if (g.choosing)
                        changeLook(g.seeRow, right ? 1 : -1);
                    else
                        changeSeason(right ? 1 : -1);
                }
                pad.taps = 0;
                squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
                pad.reset(pads.last);
            }
        } else if (g.showBook) {
            in = Input();
            if (padLive()) {
                if (pad.taps & (PadReport::Back | PadReport::Menu))
                    perform(A_BOOK);
                else if (pad.taps & (PadReport::Backflip | PadReport::Frontflip)) // the bumpers
                    bookPage(pad.taps & PadReport::Frontflip ? 1 : -1);
                pad.taps = 0;
                pad.reset(pads.last);
            }
        } else if (!gRideSeconds && lockedShown() >= 0 && padLive()) {
            in = Input();
            const uint t_ = pad.taps;
            pad.taps = 0;
            squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
            if (t_ & PadReport::View)
                openOptions();
            else if (t_ & (PadReport::Left | PadReport::Right))
                shift(t_ & PadReport::Right ? 1 : -1);
            else if (t_ & PadReport::Back)
                toFront();
            else if (t_ & PadReport::Frontflip)
                perform(A_BOOK);
            else if (t_ & (PadReport::Jump | PadReport::Menu))
                perform(A_START);
        } else if (!gRideSeconds && g.mode == M_TITLE && g.front && !g.options && padLive()) {
            in = Input();
            const uint t_ = pad.taps;
            pad.taps = 0;
            squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
            if (t_ & PadReport::View)
                openOptions();
            else if (t_ & (PadReport::Up | PadReport::NavUp | PadReport::Down | PadReport::NavDown))
                moveRow(t_ & (PadReport::Down | PadReport::NavDown) ? 1 : -1);
            else if (t_ & (PadReport::Left | PadReport::Right))
                moveOpen(t_ & PadReport::Right ? 1 : -1);
            else if (t_ & (PadReport::Jump | PadReport::Menu)) {
                pad.reset(pads.last);
                activate(g.frontRow);
                if (!ready) // an open mountain is being raised
                    return;
            }
        } else if (!gRideSeconds && padLive()) {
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
            else if (g.mode == M_TITLE && (pad.taps & (PadReport::Frontflip | PadReport::Back))) {
                perform(pad.taps & PadReport::Frontflip ? A_BOOK : A_FRONT);
                pad.taps = 0;
            }
            else if (g.mode == M_TITLE && pad.tuck > .5f && !squeezed)
                perform(A_WEATHER);
            else if (g.mode == M_TITLE && pad.brake > .5f && !braked)
                perform(A_KIT);
            else if (g.mode == M_TITLE && (pad.taps & PadReport::Stick))
                perform(A_CAREER);
            else if (g.mode == M_RIDE && (pad.taps & PadReport::View))
                perform(A_RETURN);
            else if (g.mode == M_RIDE && g.loot.on && g.loot.h[0].item && (pad.taps & PadReport::Save))
                perform(A_ITEM);
            else if (g.mode == M_RIDE && (g.event == PLAY_PRACTICE || g.event == PLAY_FREE) && (pad.taps & PadReport::Save))
                perform(A_MARK);
            else if (g.mode == M_RESULTS && (pad.taps & PadReport::Back))
                return perform(A_MENU);
            squeezed = pad.tuck > .3f, braked = pad.brake > .3f;
            in.boost |= g.mode == M_RIDE && (pad.held & PadReport::Back) != 0;
            in.stance |= g.mode == M_RIDE && (pad.held & PadReport::Watch) != 0;
            const Act a = g.options ? A_NONE : pad.frame(g.mode, g.modeT, in);
            if (a != A_NONE)
                perform(a);
            if (job)
                return;
            ui.focus = Pad::rows[pad.row];
        }
        if (!ready) // whatever was pressed is raising another mountain, and there is nothing to draw until it stands
            return;
        if (gRideSeconds || (gWalk && g.mode == M_RIDE)) {
            const bool focus = in.focus; // the walk presses this one itself
            in = autopilot(g.sim, true, g.field.pack() ? .5f : 0);
            in.focus |= focus;
        } else {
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
        g.marks = opt.tips != 0;
        g.sim.goofy = opt.goofy;
        g.sim.landHelp = opt.landHelp();
        g.sim.railHelp = opt.balanceHelp;
        const Mode was = g.mode;
        const bool fin = g.tick(dt, in);
        for (const items::Event& e : g.loot.events) {
            const V3 d = e.p - g.cam.out.p;
            const float loud = e.mine ? 1 : sat(1 - len(d) / 55);
            if (!g.muted && loud > .05f)
                audio.item(e.cue, loud, mx(-1, mn(1, dot(d, g.cam.out.r) / mx(2.f, len(d)))));
        }
        g.loot.events.clear();
        readAhead();
        if (g.trapNew && !gRideSeconds)
            write((L"trap_" + wide(CO.book())).c_str(), (int)std::lround(g.trapBest * 100));
        if (g.foundNew && !gRideSeconds) {
            write((L"features_" + wide(CO.book())).c_str(), (int)g.features);
            write((L"secrets_" + wide(CO.book())).c_str(), (int)g.secrets);
        }
        if (g.foundNew && !g.muted)
            audio.snowman();
        if (g.joining) // everything on the screen is white already
            return toStage(findCourse(CO.nextId), GO_ON);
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
                write(raceKey(L"koPlace").c_str(), g.rec.knock);
                write(raceKey(L"koLevel").c_str(), g.rec.knockLevel);
            } else if (g.event == PLAY_RACE) {
                write(raceKey(L"racePlace").c_str(), g.rec.race);
                write(raceKey(L"raceLevel").c_str(), g.rec.raceLevel);
                write(raceKey(L"raceTimeMs").c_str(), (int)std::lround(g.rec.raceTime * 1000));
            } else if (g.event == PLAY_SCORE && g.best.fresh) {
                write(key(L"bestScore").c_str(), (int)g.best.score);
                write(key(L"bestTimeMs").c_str(), (int)std::lround(g.best.time * 1000));
            }
            saveMedals();
            if (g.rec.better)
                write((g.event == PLAY_RACE || g.event == PLAY_KNOCKOUT ? raceKey(KITS[g.event]) : key(KITS[g.event])).c_str(), g.rec.kit);
        }
        if (fin || (was == M_RIDE && g.mode != M_RIDE))
            saveTotals();
        if (g.lessonEnded && !gRideSeconds)
            keepLesson();
        if (g.lessonAsk && g.mode == M_RIDE && g.teaching()) {
            const int ask = g.lessonAsk, at = g.lesson.at;
            g.lessonAsk = 0;
            if (ask == 2)
                g.restart();
            else if (at + 1 < NLESSON)
                lessonStart(at + 1);
            else if (g.lessons.done() < NLESSON)
                lessonStart(g.lessons.first());
            else
                g.menuHome(), describe();
            if (!ready) // another mountain is being raised
                return;
        }
        // a mountain won: looked for whenever nothing is being ridden, so never in the middle of a run
        const bool stopped = g.mode != M_RIDE || g.cameHome || (g.teaching() && g.lesson.state != LessonRun::GOING);
        if (!gRideSeconds && stopped)
            checkUnlocks();
        if (g.mode == M_RIDE && !unlocks.fresh.empty())
            unlocks.ridden(gCourses[(size_t)course].id, writeInt()); // no longer NEW
        if (!won.empty()) {
            if (stopped && !g.options && !g.photo.on && g.mode != M_REPLAY) {
                if (wonOn < 0 && (g.mode != M_RIDE || g.teaching())) { // the first that is seen of it. On the results the announcer comes to it in turn
                    wonOn = (int)g.mode;
                    wonT = 0;
                    if (!g.muted)
                        audio.goal();
                    if (g.mode != M_RESULTS)
                        voice.say("unlocked", Voice::BIG);
                }
                wonT += wonOn >= 0 ? dt : 0;
            }
            if (wonOn >= 0 && ((g.mode == M_RIDE && !stopped) || (wonOn == M_RESULTS && g.mode == M_TITLE) || (wonOn == M_TITLE && wonT > 7)))
                won.clear();
        }
        // the medal's chime, whether the results are up or the replay has already taken the screen
        if (g.cameHome && !g.muted && (g.rec.medal || (g.event == PLAY_RACE && g.placed() <= 3 && g.placed() > 0)))
            audio.chime(g.event == PLAY_RACE ? g.placed() : g.rec.medal);
        if (g.home && !counted)
            g.careerRun ? saveCareer() : saveTour();
        counted = g.home;
        if (g.goals.dirty && !gRideSeconds) { // at once, so that quitting half way down loses nothing
            g.goals.save(writeInt(), home().book());
            g.goals.dirty = false;
        }
        if (g.ticked && !g.muted)
            audio.ui(SnowAudio::UI_MOVE);
        if (g.goalWon >= 0)
            audio.goal();
        else if (g.manWon >= 0 || g.letterWon)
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
            audio.turbo(riding && s.burning && !quiet ? 1.f : 0.f);
            audio.focus(riding && !quiet ? s.focusS : 0.f);
            audio.update(s.phase == READY ? 0 : s.spd, s.air ? 0 : mx(-1, mn(1, g.body.lean / .92f)), g.body.brake, s.air, s.air ? mx(0, s.height) : 0, p.landing, p.hit, p.gate, p.finish, (int)g.mode, quiet);
        }
        {
            const Sim& q = g.mode == M_REPLAY ? g.playback.scene : g.sim;
            menuSounds();
            announce(dt);
            music.scene((int)g.mode, q.air && q.airT > .45f && (g.mode == M_REPLAY || q.est > 1.1f), p.landing, q.spd, dt);
            tendSong();
        }
        dlss.mark(sl::PCLMarker::eSimulationEnd);
        pace_.now.sim += (float)((nowS() - t) * 1000);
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
        if (p.nitro) // the turbo lights: a thump, then it purrs under him
            pads.pulse(.85f, .95f, t, .2);
        if (p.blow)
            pads.pulse(0, .45f, t, .09);
        if (p.focus) // a soft knock as time gives way, a lighter one as it comes back
            pads.pulse(p.focus > 0 ? .55f : .2f, .1f, t, .12);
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
        if (s.burning)
            low = mx(low, .13f), high = mx(high, .17f + .07f * (float)std::sin(t * 47));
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
        if (gStats && !gHidden) // a hidden ride keeps its own table, and says nothing until it is over
            stats(t);
        double lap_ = nowS();
        auto lap = [&](float& to) {
            const double q = nowS();
            to += (float)((q - lap_) * 1000);
            lap_ = q;
        };
        if (!roomFor(r)) { // the GPU is still busy: the ride has already moved on, only this picture is skipped
            for (int i = 0; i < 20 && !roomFor(r); i++) // up to a couple of milliseconds, then let the ride advance
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            if (!roomFor(r)) {
                lap(pace_.now.room);
                pace_.now.skipped++;
                return;
            }
        }
        lap(pace_.now.room);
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
        dlss.run(temporal && (film.on || g.mode == M_RIDE || g.mode == M_REPLAY) && (front() || gRideSeconds));
        r.gen = temporal && dlss.live;
        MTLCommandBuffer cb = r.queue.commandBuffer();
        if (!cb)
            return;
        MTLTexture target = swap.next(cb);
        if (!target)
            return abandon(cb);
        lap(pace_.now.image);
        if (film.on) {
            ui.begin(dw, dh, -1, -1);
            film.overlay(ui);
            if (showMeter)
                ui.frameRate(meter.rate() * shownPer, r.T.W, r.T.H);
        } else {
        ui.menu.offer = offering;
        g.cover = conditions || lockedShown() >= 0;
        ui.courseNew = unlocks.fresh.count(gCourses[(size_t)course].id) > 0;
        g.draw(ui, dw, dh, mx_, my_);
        if (conditions) {
            drawConditions(ui, {condRow, hour, weather, condSnow, CO.name}, 1);
        } else if (const int i = lockedShown(); i >= 0)
            drawLockPage(ui, lockView(i));
        if (!won.empty() && wonOn >= 0 && !g.options && !g.photo.on && (g.mode != M_RIDE || (g.teaching() && g.lesson.state != LessonRun::GOING)))
            drawPrize(ui, won, wonT, 520, 1);
        if (offering && g.mode == M_TITLE && !g.options && !g.showBook)
            ui.offerCard(1);
        updates.draw(ui, atMenu());
        if (songT < 6 && opt.musicOn && !g.muted && !g.photo.on && !g.options && !ui.song.empty() && won.empty() && !conditions &&
            (g.mode == M_TITLE || g.mode == M_PAUSE || g.mode == M_RESULTS || (g.mode == M_RIDE && g.showHUD)))
            ui.track(ui.song, ui.singer, ss(.3f, 1.f, songT) * (1 - ss(5.f, 6.f, songT)), g.mode == M_RIDE);
        if (g.mode == M_TITLE && g.front && !g.options && !conditions)
            film.after(ui);
        if (showMeter)
            ui.frameRate(meter.rate() * shownPer, r.T.W, r.T.H);
        }
        dlss.mark(sl::PCLMarker::eRenderSubmitStart);
        lap(pace_.now.ui);
        if (film.on)
            film.draw(r, cb, target, ui.out);
        else
            g.render(r, cb, target, ui.out);
        lap(pace_.now.make);
        pace_.now.sun = r.cost.sun, pace_.now.cull = r.cost.cull, pace_.now.strips = r.cost.strips, pace_.now.casts = r.cost.casts, pace_.now.gpu = r.gpuMs.load();
        submit(r, cb, nullptr);
        lap(pace_.now.send);
        dlss.mark(sl::PCLMarker::eRenderSubmitEnd);
        dlss.mark(sl::PCLMarker::ePresentStart);
        swap.present();
        dlss.mark(sl::PCLMarker::ePresentEnd);
        lap(pace_.now.show);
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
        if (gFilmBench && film.on)
            gFilmFrames.push_back({shown, film.shot});
        if (gHidden && g.mode == M_RIDE)
            pace_.drawn(shown, g.sim.p.z);
        if (gRideSeconds && displayTimes.start > 0 && t - displayTimes.start >= 1)
            displayTimes.record(shown);
        drawn++;
    }
    int genTrouble = 0;
    void abandon(MTLCommandBuffer& cb) { // nothing to draw into: run the empty buffer so that it can be used again
        cb.commit();
    }
    void click(bool right, int x, int y) {
        if (film.on)
            return endFilm(true);
        gate.stir();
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
        if (updates.open() && atMenu()) {
            if (!right)
                updates.click((float)x, (float)y, ui.k);
            return;
        }
        if (g.options) {
            if (!right)
                optionClick(x, y);
        } else if (g.showMap)
            perform(right ? A_MAP : ui.hitAt((float)x, (float)y));
        else if (g.showBook)
            perform(right ? A_BOOK : ui.hitAt((float)x, (float)y));
        else if (right)
            openOptions();
        else
            perform(ui.hitAt((float)x, (float)y));
    }
    void shut() {
        film.stop();
        ready = false;
        if (g.options)
            saveOptions();
        if (!ini.empty())
            saveTotals();
        saves.finish();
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
    if (gHidden) {
        if (m == WM_WINDOWPOSCHANGING)
            ((WINDOWPOS*)l)->flags = (((WINDOWPOS*)l)->flags & ~SWP_SHOWWINDOW) | SWP_NOACTIVATE;
        else if ((m >= WM_KEYFIRST && m <= WM_KEYLAST) || (m >= WM_MOUSEFIRST && m <= WM_MOUSELAST) || m == WM_INPUT)
            return 0;
    }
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
            loudPaint(d, r, L"Raising the mountain…", a.waitFont);
        }
        EndPaint(h, &p);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_KEYUP:
        a.press(w, (UINT)(l >> 16) & 0x1ff, m == WM_KEYDOWN, m == WM_KEYDOWN && (l & 0x40000000));
        return 0;
    case WM_SYSKEYDOWN:
        if (a.film.on && w != VK_F4) {
            a.press(w, (UINT)(l >> 16) & 0x1ff, true, (l & 0x40000000) != 0);
            return 0;
        }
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
        if (std::fabs(x - a.mx_) + std::fabs(y - a.my_) > 3) // not the twitch of a mouse left on a desk
            a.gate.stir();
        a.mx_ = x;
        a.my_ = y;
        a.hidden = false;
        if (a.g.mode != M_RIDE) {
            a.ui.pad = nullptr;
            a.pad.row = 0;
        }
        if (a.updates.open() && a.atMenu())
            a.updates.card.at(x, y, a.ui.k);
        else if (a.g.options) {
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
            const bool riding = a.ready && (a.film.on || a.g.mode == M_RIDE && a.full);
            const bool hand = a.ready && a.g.mode != M_RIDE && (a.updates.open() && a.atMenu() ? a.updates.card.at(a.mx_, a.my_, a.ui.k) != UpdateCard::NOTHING : a.g.options ? a.ui.optAt(a.mx_, a.my_) != nullptr : a.ui.hitAt(a.mx_, a.my_) != A_NONE);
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
        a.gate.stir();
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
    int w = gWindow ? gWindow : (int)std::min<float>(1440 * dpi, (area.right - area.left) * .92f), h = w * 9 / 16;
    if (!gWindow && h > (area.bottom - area.top) * .88f) {
        h = (int)((area.bottom - area.top) * .88f);
        w = h * 16 / 9;
    }
    RECT q{0, 0, w, h};
    AdjustWindowRectExForDpi(&q, WS_OVERLAPPEDWINDOW, FALSE, 0, (UINT)(dpi * 96));
    w = q.right - q.left;
    h = q.bottom - q.top;
    a.waitFont = loudFont((int)(44 * dpi));
    a.noteFont = loudFont((int)(21 * dpi));
    a.win = CreateWindowExW(gHidden ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, L"Downhill", L"Downhill", WS_OVERLAPPEDWINDOW, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, nullptr, nullptr, me, nullptr);
    a.note = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"DownhillNotice", L"", WS_POPUP, 0, 0, 10, 10, a.win, nullptr, me, nullptr);
    SetWindowLongPtrW(a.note, GWLP_USERDATA, (LONG_PTR)&a);
    if (gHidden)
        fprintf(stderr, "hidden: window made, not shown\n");
    else if (gBehind && gRideSeconds) {
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        ShowWindow(a.win, SW_SHOWNOACTIVATE);
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else
        ShowWindow(a.win, SW_SHOW);
    if (!gHidden) {
        UpdateWindow(a.win);
        SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    }
    a.start();
    MSG m;
    while (!a.closing) {
        if (gHidden && (IsWindowVisible(a.win) || IsWindowVisible(a.note) || GetForegroundWindow() == a.win)) {
            fprintf(stderr, "hidden: the window was about to be seen; stopping\n");
            fflush(nullptr);
            TerminateProcess(GetCurrentProcess(), 3);
        }
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (a.closing)
            break;
        if (!a.ready) {
            if (gWalk && a.walk(nowS())) // only a failure ends it here, and the worker may be stuck: no tidying up
                fflush(nullptr), TerminateProcess(GetCurrentProcess(), 1);
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
            continue;
        }
        if (gFilmBench) {
            static double at = 0;
            static bool begun = false;
            static std::string first;
            const double t = nowS();
            auto song = [&] {
                std::string title, artist, file;
                float since = 0;
                return a.music.nowPlaying(title, artist, since, &file) ? title : std::string("(none)");
            };
            if (!at)
                at = t + 3;
            else if (!begun && t > at)
                begun = true, a.startFilm(false);
            else if (begun && a.film.on) {
                if (first.empty() && song() != "(none)")
                    first = song();
                at = t + 3;
            } else if (begun && t > at) {
                std::vector<double> gaps;
                double most = 0, atCut = 0, since = 0;
                int late = 0;
                for (size_t i = 1; i < gFilmFrames.size(); i++) {
                    const double ms = (gFilmFrames[i].first - gFilmFrames[i - 1].first) * 1000;
                    since = gFilmFrames[i].second != gFilmFrames[i - 1].second ? 0 : since + ms;
                    gaps.push_back(ms);
                    most = std::max(most, ms);
                    if (since < 250)
                        atCut = std::max(atCut, ms);
                    if (ms > 20)
                        late++, fprintf(stderr, "late: %.1f ms in shot %d, %.0f ms after its cut\n", ms, gFilmFrames[i].second, since);
                }
                std::sort(gaps.begin(), gaps.end());
                if (!gaps.empty())
                    fprintf(stderr, "film: %zu frames, %dx%d in %dx%d, DLSS %s, %d shown per drawn; median %.2f, p99 %.2f, max %.2f, at cuts %.2f ms; %d over 20 ms\n", gFilmFrames.size(), a.r.T.W, a.r.T.H, a.dw, a.dh,
                            DLSS_NAMES[a.upscaling], a.shownPer, gaps[gaps.size() / 2], gaps[gaps.size() * 99 / 100], most, atCut, late);
                fprintf(stderr, "song in the film: %s; on the menu after it: %s\n", first.c_str(), song().c_str());
                break;
            }
            a.frame();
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
                if (a.g.showMap) { // where to start: the next place down, then Return again
                    a.moveSpot(1);
                    fprintf(stderr, "hidden: chooser up, %zu places, at %s\n", a.ui.map.spots.size(), a.ui.map.spots[(size_t)a.ui.map.at].name.c_str());
                    a.rideFrom = t + 1.2;
                } else
                    displayTimes.start = t;
            } else if (gHidden && a.script(t)) {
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
                a.pace_.report();
                break;
            }
        }
        if (gRideSeconds && a.ready && a.g.touring() && a.g.mode == M_RESULTS && a.g.modeT > 1.5f) { // the whole tour, event after event
            fprintf(stderr, "event %d: %s, %s, %s: place %d in %.1f s\n", a.g.tour.at, CO.name.c_str(), PLAY_NAMES[a.g.event], SNOW_NAMES[SNOWDAY], a.g.placed(), a.g.ridden());
            if (a.g.tour.over())
                break;
            a.perform(A_START);
        }
        if (gWalk && a.ready && a.walk(nowS()))
            break;
        a.frame();
    }
    a.shut();
    a.saves.finish();
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), gWalk ? a.walkCode : 0); // everything is saved; skip the statics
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

#include "IntroTest.h"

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
        if (argv[i] == "--version") {
            printf("Downhill %s\n", DH_VERSION);
            fflush(stdout);
            TerminateProcess(GetCurrentProcess(), 0);
        }
        for (const char* quiet : {"--test", "--proof", "--hidden", "--bench", "--ride-bench", "--film-bench", "--highlight"})
            gNoUpdate |= !argv[i].compare(0, strlen(quiet), quiet);
    }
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
        if (s == "--hidden")
            gHidden = true;
        if (s == "--hidden-menu")
            gHidden = gWalk = true;
        if (s == "--film-bench")
            gHidden = gFilmBench = true, gRideSeconds = 60;
        if (s == "--window")
            gWindow = num(i + 1, 320, 7680);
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
            static const char* const WORDS[NPLAY] = {"score", "race", "trial", "slalom", "practice", "freeride", "checkpoint", "knockout", "lessons"};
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
    if (gRideSeconds) // nothing may wait for the log while riding: it goes out at the joins and at the end
        setvbuf(stderr, nullptr, _IOFBF, 1 << 20);
    if (gWalk)
        gRideSeconds = 0, gPlay = -1, gTour = false;
    if (gHidden) {
        if (!gRideSeconds && !gWalk)
            gRideSeconds = 60;
        gFullScreen = gBehind = false;
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    }
    listCourses();
    const bool offline = std::any_of(argv.begin(), argv.end(), [](const std::string& s) { return s == "--test-intro" || s == "--proof-intro" || s == "--test-items" || s == "--proof-items" || s == "--test-update" || s == "--proof-update" || s == "--proof-turbo" || s == "--proof-hud" || s == "--proof-reel" || s == "--proof-village" || s == "--test-night" || s == "--proof-night" || s == "--test" || s == "--proof" || s == "--proof-modes" || s == "--proof-goals" || s == "--proof-open" || s == "--test-modes" || s == "--test-options" || s == "--test-kit" || s == "--test-lessons" || s == "--test-focus" || s == "--test-bots" || s == "--test-letters" || s == "--proof-life" || s == "--proof-ads" || s == "--proof-tricks" || s == "--proof-options" || s == "--proof-flow" || s == "--list-unlocks" || s == "--proof-kit" || s == "--proof-voice" || s == "--highlight" || !s.compare(0, 7, "--bench"); });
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
        else if (s == "--test-items")
            code = itemtest::run();
        else if (s == "--test-focus")
            code = focusTest();
        else if (s == "--test-lessons")
            code = lessonsTest();
        else if (s == "--test-options")
            code = optionsTest();
        else if (s == "--test-update")
            code = updateTest(i + 1 < argc ? argv[i + 1] : std::string());
        else if (s == "--proof-update" && i + 1 < argc)
            code = proofUpdate(argv[i + 1].c_str());
        else if (s == "--test-kit")
            code = kitTest();
        else if (s == "--test-intro")
            code = introTest();
        else if (s == "--proof-intro" && i + 1 < argc)
            code = proofIntro(argv[i + 1].c_str());
        else if (s == "--test-night")
            code = nightTest();
        else if (s == "--proof-turbo" && i + 1 < argc)
            code = proofTurbo(argv[i + 1].c_str());
        else if (s == "--proof-night" && i + 1 < argc)
            code = proofNight(argv[i + 1].c_str());
        else if (s == "--test-bots")
            code = botsTest();
        else if (s == "--test-letters")
            code = lettersTest(gCourse);
        else if (s == "--proof-music" && i + 1 < argc)
            code = proofMusic(argv[i + 1].c_str());
        else if (s == "--proof-voice" && i + 1 < argc)
            code = proofVoice(argv[i + 1].c_str());
        else if (s == "--list-unlocks" && i + 1 < argc)
            code = listUnlocks(argv[i + 1].c_str());
        else if (s == "--proof-flow" && i + 1 < argc)
            code = proofFlow(argv[i + 1].c_str());
        else if (s == "--proof-options" && i + 1 < argc)
            code = proofOptions(argv[i + 1].c_str());
        else if (s == "--proof-village" && i + 1 < argc)
            code = proofVillage(argv[i + 1].c_str());
        else if (s == "--proof-kit" && i + 1 < argc)
            code = proofKit(argv[i + 1].c_str());
        else if (s == "--proof-modes" && i + 1 < argc)
            code = proofModes(argv[i + 1].c_str());
        else if (s == "--proof-goals" && i + 1 < argc)
            code = proofGoals(argv[i + 1].c_str());
        else if (s == "--proof-open" && i + 1 < argc)
            code = proofOpen(argv[i + 1].c_str());
        else if (s == "--proof-ads" && i + 1 < argc)
            code = proofAds(argv[i + 1].c_str());
        else if (s == "--proof-items" && i + 1 < argc)
            code = proofItems(argv[i + 1].c_str());
        else if (s == "--proof-hud" && i + 1 < argc)
            code = proofHud(argv[i + 1].c_str());
        else if (s == "--proof-reel" && i + 1 < argc)
            code = proofReel(argv[i + 1].c_str());
        else if (s == "--proof-life" && i + 1 < argc)
            code = proofLife(argv[i + 1].c_str());
        else if (s == "--highlight" && i + 1 < argc)
            code = highlight(argv[i + 1].c_str(), i + 2 < argc && argv[i + 2] == "--vertical");
        else if (s == "--proof" && i + 1 < argc)
            code = proof(argv[i + 1].c_str());
    }
    if (code < 0)
        return play();
    // no slShutdown here: it has fallen over inside itself after all the work was done, and the process ends regardless (the
    // window still closes Streamline its own way)
    fflush(nullptr);
    if (gpu.dev && !gpu.lost)
        vkDeviceWaitIdle(gpu.dev);
    submitter.stop();
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), (UINT)code);
    return code;
}

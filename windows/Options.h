// DOWNHILL for Windows - the player's settings: one table of rows drives the menu, the settings file and the tests.
// Nothing here touches the window or the GPU. Offline modes never load it, so they always see the defaults.
#pragma once
#include "Version.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

// riding actions that can be given other keys. Keys are scan codes (with 0x100 for the extended ones), so they stay put on any layout
enum Bind { B_LEFT, B_RIGHT, B_TUCK, B_BRAKE, B_JUMP, B_BACKFLIP, B_FRONTFLIP, B_MARK, B_RETURN, B_RESTART, B_HUD, B_PHOTO, B_TRACK, B_BOOST, B_STANCE, B_TORCH, B_ITEM, B_FOCUS, NBIND };
inline constexpr const char* BIND_NAMES[NBIND] = {"Carve left", "Carve right", "Tuck", "Brake", "Jump and grab", "Backflip, shove left", "Frontflip, shove right",
                                                  "Mark this spot", "Back on the line", "Restart", "Show or hide HUD", "Photo mode", "Skip music track", "Boost", "Swap stance", "Head torch on or off", "Use pick-up", "Focus"};
inline constexpr const char* BIND_IDS[NBIND] = {"left", "right", "tuck", "brake", "jump", "backflip", "frontflip", "mark", "return", "restart", "hud", "photo", "track", "boost", "stance", "torch", "item", "focus"};
inline constexpr int BIND_DEF[NBIND][2] = {{0x14B, 0x1E}, {0x14D, 0x20}, {0x148, 0x11}, {0x150, 0x1F}, {0x39, 0}, {0x2C, 0}, {0x2D, 0},
                                           {0x10, 0}, {0x14, 0}, {0x13, 0}, {0x23, 0}, {0x21, 0}, {0x31, 0}, {0x2A, 0}, {0x2E, 0}, {0x26, 0}, {0x12, 0}, {0x2F, 0}};
inline constexpr int FRAME_LIMITS[] = {0, 60, 90, 120, 144, 165, 240};

inline int arrowCode(int scan) { // the number pad's arrows, with Num Lock off, count as the arrows
    return scan == 0x4B || scan == 0x4D || scan == 0x48 || scan == 0x50 ? scan | 0x100 : scan;
}
inline bool keyReserved(int scan) { // keys the menus and the window keep for themselves
    for (int r : {0x01, 0x0E, 0x0F, 0x1C, 0x11C, 0x153, 0x1D, 0x11D, 0x38, 0x138, 0x15B, 0x15C, 0x3C, 0x3D, 0x57, 0x147})
        if (scan == r)
            return true;
    return scan <= 0 || scan > 0x1FF;
}
inline std::string usKeyName(int scan) {
    static const char* const ROW1 = "1234567890", *const ROW2 = "QWERTYUIOP", *const ROW3 = "ASDFGHJKL", *const ROW4 = "ZXCVBNM";
    if (!scan)
        return "–";
    if (scan == 0x14B) return "←";
    if (scan == 0x14D) return "→";
    if (scan == 0x148) return "↑";
    if (scan == 0x150) return "↓";
    if (scan == 0x39) return "Space";
    if (scan >= 0x02 && scan <= 0x0B) return std::string(1, ROW1[scan - 0x02]);
    if (scan >= 0x10 && scan <= 0x19) return std::string(1, ROW2[scan - 0x10]);
    if (scan >= 0x1E && scan <= 0x26) return std::string(1, ROW3[scan - 0x1E]);
    if (scan >= 0x2C && scan <= 0x32) return std::string(1, ROW4[scan - 0x2C]);
    if (scan == 0x2A) return "Shift";
    if (scan == 0x36) return "Right Shift";
    return "Key " + std::to_string(scan);
}

struct Options {
    // ---- display. fullScreen, dlss and frameGen mirror the window; it writes their keys itself
    int fullScreen = 0, dlss = 2, frameGen = 0, maxDetail = 0, vsync = 1, frameLimit = 0, fov = 75, exposure = 0, blur = 50, vignette = 50, showFps = 0;
    // ---- sound, 0..100. sound mirrors the M key
    int sound = 1, master = 100, effects = 100, music = 70, crowd = 100, musicOn = 1, muteAway = 0, announcer = 2, announcerVol = 100, announcerWho = 0;
    // ---- riding. rivals mirrors the title's V
    int mph = 0, steerSens = 100, curve = 0, landingHelp = 0, lineHelp = 1, goofy = 0, balanceHelp = 0, autoReplay = 1, tips = 1, rivals = 1, camDistance = 1, shake = 100, camHeight = 1, torch = 0, allOpen = 0, updates = 1;
    // ---- pad
    int deadZone = 15, stickSens = 100, vibration = 100, swapTriggers = 0;
    // ---- accessibility
    int hudSize = 100, hudParts = 0, contrast = 0, calm = 0, tuckToggle = 0, gateArrow = 0, bigTips = 0;
    int intro = 0; // the intro film: on, at the start only, off
    int bind[NBIND][2];
    // ---- told by the game and the music, never saved
    bool dlssOk = false, genOk = false, nextTrack = false, photoAsk = false;
    std::string dlssWhy = "not available", nowPlaying = "Nothing yet", updateNote = "Version " DH_VERSION;
    std::function<std::string(int)> keyName; // names on the player's own layout; US names without it

    Options() { resetBinds(); }
    void resetBinds() {
        for (int i = 0; i < NBIND; i++)
            bind[i][0] = BIND_DEF[i][0], bind[i][1] = BIND_DEF[i][1];
    }
    std::string key(int action, int slot = 0) const {
        const int s = bind[action][slot];
        return s && keyName ? keyName(s) : usKeyName(s);
    }
    int boundTo(int scan) const { // the action a key drives, or -1
        for (int i = 0; scan && i < NBIND; i++)
            if (bind[i][0] == scan || bind[i][1] == scan)
                return i;
        return -1;
    }
    // Gives a key to an action. Whatever held it takes the old key in exchange; returns that action, or -1.
    int rebind(int action, int slot, int scan) {
        scan = arrowCode(scan);
        if (action < 0 || action >= NBIND || slot < 0 || slot > 1 || keyReserved(scan))
            return -1;
        const int was = bind[action][slot];
        int other = -1;
        for (int i = 0; i < NBIND; i++)
            for (int s = 0; s < 2; s++)
                if (bind[i][s] == scan && (i != action || s != slot))
                    bind[i][s] = was, other = i;
        bind[action][slot] = scan;
        for (auto& b : bind) // a first key is never left empty while there is a second
            if (!b[0])
                std::swap(b[0], b[1]);
        return other == action ? -1 : other;
    }

    // ---- derived values, all of them exactly 1 or 0 at the defaults
    float lens() const { return fov == 75 ? 1.f : std::tan(fov * .0087266463f) / std::tan(75 * .0087266463f); }
    float gain() const { return exposure ? std::pow(2.f, exposure * .25f) : 1.f; }
    float camBack() const { return camDistance == 0 ? .82f : camDistance == 2 ? 1.28f : 1.f; }
    float camLift() const { return camHeight == 0 ? -.28f : camHeight == 2 ? .55f : 0.f; }
    float camShake() const { return (calm ? std::min(shake, 25) : shake) / 100.f; }
    float landHelp() const { return landingHelp * .5f; }
    int limit() const { return FRAME_LIMITS[std::clamp(frameLimit, 0, 6)]; }
    float steer(float v) const { // response curve, then sensitivity
        if (v == 0 || (!curve && steerSens == 100))
            return v;
        const float m = curve ? std::pow(std::fabs(v), curve == 1 ? 1.6f : .65f) : std::fabs(v);
        return std::copysign(std::min(1.f, m * steerSens / 100.f), v);
    }

    void load(const std::function<int(const char*, int)>& read);
    void save(const std::function<void(const char*, int)>& write) const;
};

// ================================================================ the table
enum OptTab { T_DISPLAY, T_SOUND, T_RIDE, T_CONTROLS, T_ACCESS, NTAB };
inline constexpr const char* TAB_NAMES[NTAB] = {"Display", "Sound", "Ride", "Controls", "Accessibility"};
enum OptKind { K_TOGGLE, K_CHOICE, K_SLIDER, K_BIND, K_ACTION, K_INFO };
enum OptDo { DO_NONE, DO_RESET, DO_NEXT_TRACK, DO_MUSIC_FOLDER, DO_REPLAYS, DO_TIPS, DO_CHECK_UPDATE };
enum OptFmt { F_PLAIN, F_PERCENT, F_STOPS, F_DEGREES };
enum OptFlag { OF_EXTERNAL = 1, OF_KEEP = 2 }; // saved by the window itself; left alone by "Reset this page"

struct OptItem {
    int tab;
    OptKind kind;
    const char *id, *label, *help;
    int Options::*v = nullptr;
    int lo = 0, hi = 1, step = 1;
    const char* const* names = nullptr; // for choices
    int fmt = F_PLAIN, flags = 0, act = DO_NONE; // act: an OptDo, or the Bind of a key row
};

inline const std::vector<OptItem>& optItems() {
    static const char* const WINDOWED[] = {"Window", "Full screen"};
    static const char* const FILM[] = {"On", "At start only", "Off"};
    static const char* const CHATTY[] = {"Off", "Sometimes", "Often"};
    static const char* const CALLER[] = {"By mountain", "Him", "Her"}; // Voice::Who
    static const char* const DLSSN[] = {"Off", "DLAA", "Quality", "Balanced", "Performance", "Ultra performance"};
    static const char* const DETAIL[] = {"Adaptive", "Maximum"};
    static const char* const LIMIT[] = {"Off", "60", "90", "120", "144", "165", "240"};
    static const char* const UNITS[] = {"km/h", "mph"};
    static const char* const CURVE[] = {"Standard", "Gentle", "Quick"};
    static const char* const FOOT[] = {"Regular", "Goofy"};
    static const char* const LINE[] = {"Off", "A little", "Strong"};
    static const char* const HELP[] = {"Off", "A little", "More"};
    static const char* const LEVEL[] = {"Cruising", "Quick", "Fierce"};
    static const char* const DIST[] = {"Close", "Normal", "Far"};
    static const char* const HIGH[] = {"Low", "Normal", "High"};
    static const char* const TORCH[] = {"Auto", "On", "Off"};
    static const char* const PARTS[] = {"Full", "Minimal", "Off"};
    static const char* const TUCK[] = {"Hold", "Press to switch"};
    static const std::vector<OptItem> items = [] {
        std::vector<OptItem> v;
        auto toggle = [&](int tab, const char* id, const char* label, int Options::*f, const char* help, int flags = 0) {
            v.push_back({tab, K_TOGGLE, id, label, help, f, 0, 1, 1, nullptr, F_PLAIN, flags});
        };
        auto choice = [&](int tab, const char* id, const char* label, int Options::*f, const char* const* names, int n, const char* help, int flags = 0) {
            v.push_back({tab, K_CHOICE, id, label, help, f, 0, n - 1, 1, names, F_PLAIN, flags});
        };
        auto slider = [&](int tab, const char* id, const char* label, int Options::*f, int lo, int hi, int step, int fmt, const char* help) {
            v.push_back({tab, K_SLIDER, id, label, help, f, lo, hi, step, nullptr, fmt});
        };
        auto action = [&](int tab, OptKind kind, const char* id, const char* label, int act, const char* help) {
            v.push_back({tab, kind, id, label, help, nullptr, 0, 0, 0, nullptr, F_PLAIN, 0, act});
        };
        using O = Options;
        choice(T_DISPLAY, "fullScreen", "Screen", &O::fullScreen, WINDOWED, 2, "F11 switches too", OF_EXTERNAL | OF_KEEP);
        choice(T_DISPLAY, "dlss", "DLSS", &O::dlss, DLSSN, 6, "NVIDIA upscaling. F2 steps through it", OF_EXTERNAL);
        toggle(T_DISPLAY, "frameGeneration", "Frame generation", &O::frameGen, "Extra frames between the real ones. Needs DLSS", OF_EXTERNAL);
        choice(T_DISPLAY, "maximumDetail", "Detail without DLSS", &O::maxDetail, DETAIL, 2, "Adaptive gives up fine detail to hold the frame rate");
        toggle(T_DISPLAY, "vsync", "Vsync", &O::vsync, "Wait for the screen, so the picture never tears");
        choice(T_DISPLAY, "frameLimit", "Frame limit", &O::frameLimit, LIMIT, 7, "Most frames drawn each second");
        slider(T_DISPLAY, "fov", "Field of view", &O::fov, 70, 110, 1, F_DEGREES, "Wider shows more of the mountain");
        slider(T_DISPLAY, "exposure", "Brightness", &O::exposure, -4, 4, 1, F_STOPS, "Exposure, up to one stop either way");
        slider(T_DISPLAY, "blur", "Motion blur", &O::blur, 0, 100, 5, F_PERCENT, "How far the rushing snow and scenery are drawn out. 50 is as designed");
        slider(T_DISPLAY, "vignette", "Vignette", &O::vignette, 0, 100, 5, F_PERCENT, "Darkened corners. 50 is as designed");
        choice(T_DISPLAY, "introFilm", "Intro film", &O::intro, FILM, 3, "Before the menu, and again after half a minute's quiet on it");
        toggle(T_DISPLAY, "showFps", "Show frame rate", &O::showFps, "Ctrl+I switches too");
        toggle(T_DISPLAY, "checkUpdates", "Check for updates", &O::updates, "Asks GitHub for a newer version, at most twice a day. Nothing about you is sent");
        action(T_DISPLAY, K_INFO, "updateNow", "Check now", DO_CHECK_UPDATE, "Look for a newer version of the game");

        toggle(T_SOUND, "sound", "Sound", &O::sound, "Everything at once. M switches too", OF_EXTERNAL);
        slider(T_SOUND, "volMaster", "Master volume", &O::master, 0, 100, 5, F_PERCENT, "Over everything else");
        slider(T_SOUND, "volEffects", "Effects", &O::effects, 0, 100, 5, F_PERCENT, "Snow, wind, landings and gates");
        slider(T_SOUND, "volCrowd", "Crowd and ambience", &O::crowd, 0, 100, 5, F_PERCENT, "Cheering, and the mountain around you");
        slider(T_SOUND, "volMusic", "Music volume", &O::music, 0, 100, 5, F_PERCENT, "The soundtrack");
        toggle(T_SOUND, "musicOn", "Music", &O::musicOn, "Play the soundtrack");
        choice(T_SOUND, "announcer", "Announcer", &O::announcer, CHATTY, 3, "The voice that calls the menus and your riding");
        choice(T_SOUND, "announcerWho", "Announcer voice", &O::announcerWho, CALLER, 3, "Each mountain has its own, or keep to one");
        slider(T_SOUND, "volAnnouncer", "Announcer volume", &O::announcerVol, 0, 100, 5, F_PERCENT, "How loud the announcer calls");
        action(T_SOUND, K_INFO, "nowPlaying", "Now playing", DO_NEXT_TRACK, "Choose to skip to the next track");
        action(T_SOUND, K_ACTION, "musicFolder", "Open music folder", DO_MUSIC_FOLDER, "Add your own songs to the soundtrack");
        toggle(T_SOUND, "muteAway", "Mute in the background", &O::muteAway, "Fall silent while another window is in front");

        choice(T_RIDE, "mph", "Speed", &O::mph, UNITS, 2, "Units for every speed shown");
        slider(T_RIDE, "steerSens", "Steering sensitivity", &O::steerSens, 50, 150, 5, F_PERCENT, "How much turn each push asks for");
        choice(T_RIDE, "steerCurve", "Steering response", &O::curve, CURVE, 3, "Gentle is finer near the centre of a stick, quick is sharper");
        choice(T_RIDE, "landingHelp", "Landing help", &O::landingHelp, HELP, 3, "Forgives a board that comes down further off line");
        choice(T_RIDE, "stance", "Natural stance", &O::goofy, FOOT, 2, "Which foot leads. Swap while riding for a harder ride and higher scores");
        choice(T_RIDE, "lineHelp", "Steering help", &O::lineHelp, LINE, 3, "How much the run draws the board back to its line");
        toggle(T_RIDE, "balanceHelp", "Rail balance help", &O::balanceHelp, "A calmer balance on rails and boxes");
        choice(T_RIDE, "rivals", "Rival strength", &O::rivals, LEVEL, 3, "From the next race or slalom", OF_EXTERNAL);
        toggle(T_RIDE, "autoReplay", "Replay after the finish", &O::autoReplay, "Show the best trick of a score run");
        action(T_RIDE, K_ACTION, "replays", "Open saved replays", DO_REPLAYS, "Films saved from the results screen");
        toggle(T_RIDE, "tips", "Riding tips", &O::tips, "Short hints along the bottom of the screen");
        toggle(T_RIDE, "allOpen", "All mountains open", &O::allOpen, "Ride anything now. Off: mountains are won by riding, as prizes");
        action(T_RIDE, K_ACTION, "tipsAgain", "Show tips again", DO_TIPS, "Each tip is shown once. This brings them all back");
        choice(T_RIDE, "camDistance", "Camera distance", &O::camDistance, DIST, 3, "How far behind the rider the camera follows");
        choice(T_RIDE, "camHeight", "Camera height", &O::camHeight, HIGH, 3, "How far above the rider the camera sits");
        choice(T_RIDE, "headTorch", "Head torch", &O::torch, TORCH, 3, "Auto lights it at dusk and by night");
        slider(T_RIDE, "shake", "Camera shake", &O::shake, 0, 100, 5, F_PERCENT, "Judder from rough snow, landings and knocks");

        for (int i = 0; i < NBIND; i++)
            action(T_CONTROLS, K_BIND, BIND_IDS[i], BIND_NAMES[i], i, "Choose, then press a key. Left and right pick the first or second key");
        slider(T_CONTROLS, "deadZone", "Stick dead zone", &O::deadZone, 5, 40, 1, F_PERCENT, "How far the stick moves before it counts");
        slider(T_CONTROLS, "stickSens", "Stick sensitivity", &O::stickSens, 50, 150, 5, F_PERCENT, "How quickly the stick reaches full turn");
        slider(T_CONTROLS, "vibrationLevel", "Vibration", &O::vibration, 0, 100, 5, F_PERCENT, "Controller rumble on landings and knocks");
        toggle(T_CONTROLS, "swapTriggers", "Swap triggers", &O::swapTriggers, "Tuck on the left trigger, brake on the right");

        slider(T_ACCESS, "hudSize", "HUD size", &O::hudSize, 80, 140, 10, F_PERCENT, "Size of everything shown while riding");
        choice(T_ACCESS, "hudParts", "HUD", &O::hudParts, PARTS, 3, "Minimal keeps speed, time or score, and warnings");
        toggle(T_ACCESS, "contrast", "High contrast gates", &O::contrast, "Yellow and black gate panels");
        toggle(T_ACCESS, "calm", "Reduce flashes and shake", &O::calm, "Steadier camera, no gate or camera flashes, no fireworks");
        choice(T_ACCESS, "tuckToggle", "Tuck", &O::tuckToggle, TUCK, 2, "Press once to tuck, again or brake to stand up");
        toggle(T_ACCESS, "gateArrow", "Always show next gate", &O::gateArrow, "An arrow and distance even while the gate is in view");
        toggle(T_ACCESS, "bigTips", "Larger tips", &O::bigTips, "Bigger text for riding tips");
        for (int t = 0; t < NTAB; t++)
            action(t, K_ACTION, "reset", "Reset this page", DO_RESET, "Put everything on this page back as it came");
        return v;
    }();
    return items;
}

inline void Options::load(const std::function<int(const char*, int)>& read) {
    *this = [&] {
        Options o; // everything told by the game stays
        o.dlssOk = dlssOk, o.genOk = genOk, o.dlssWhy = dlssWhy, o.nowPlaying = nowPlaying, o.updateNote = updateNote, o.keyName = keyName;
        return o;
    }();
    vibration = read("vibration", 1) ? 100 : 0; // the old on/off switch, until a level has been chosen
    autoReplay = !read("skipHighlights", 0);
    for (auto& it : optItems())
        if (it.v && !(it.flags & OF_EXTERNAL) && it.v != &Options::autoReplay)
            this->*it.v = std::clamp(read(it.id, this->*it.v), it.lo, it.hi);
    bool bad = false;
    for (int i = 0; i < NBIND; i++)
        for (int s = 0; s < 2; s++) {
            const int k = read((std::string(s ? "key2_" : "key_") + BIND_IDS[i]).c_str(), BIND_DEF[i][s]);
            bind[i][s] = k && !keyReserved(k) ? k : 0;
        }
    // a file from before the torch or the pick-ups had keys may give L or E to something else: the newcomer moves over
    for (int act : {(int)B_TORCH, (int)B_ITEM, (int)B_FOCUS})
        for (int spare : {0x22, 0x24, 0x25, 0x16}) { // G, J, K, U
            bool taken = false;
            for (int i = 0; i < NBIND; i++)
                taken |= i != act && bind[act][0] && (bind[i][0] == bind[act][0] || bind[i][1] == bind[act][0]);
            if (!taken)
                break;
            bind[act][0] = spare;
        }
    for (int i = 0; i < NBIND * 2; i++) // a file edited by hand into two uses of one key, or none for an action
        for (int j = 0; j < i; j++)
            bad |= bind[i / 2][i % 2] && bind[i / 2][i % 2] == bind[j / 2][j % 2];
    for (auto& b : bind)
        bad |= !b[0] && !b[1];
    if (bad)
        resetBinds();
}
inline void Options::save(const std::function<void(const char*, int)>& write) const {
    for (auto& it : optItems())
        if (it.v && !(it.flags & OF_EXTERNAL) && it.v != &Options::autoReplay)
            write(it.id, this->*it.v);
    write("vibration", vibration > 0);
    write("skipHighlights", !autoReplay);
    for (int i = 0; i < NBIND; i++)
        for (int s = 0; s < 2; s++)
            write((std::string(s ? "key2_" : "key_") + BIND_IDS[i]).c_str(), bind[i][s]);
}

// ================================================================ the menu's own state
struct OptScreen {
    bool open = false;
    int tab = 0, row = 0, slot = 0, scroll = 0;
    int capture = -1; // the action waiting for a key
    std::string note; // what the last rebinding did
    static constexpr int VISIBLE = 14;

    std::vector<const OptItem*> rows() const {
        std::vector<const OptItem*> r;
        for (auto& it : optItems())
            if (it.tab == tab)
                r.push_back(&it);
        return r;
    }
    void show() {
        open = true;
        row = slot = scroll = 0;
        capture = -1;
        note.clear();
    }
    void setTab(int t) {
        tab = (t + NTAB) % NTAB;
        row = slot = scroll = 0;
        capture = -1;
        note.clear();
    }
    void wheel(int d) { scroll = std::clamp(scroll + d, 0, std::max(0, (int)rows().size() - VISIBLE)); }
    void follow() { // keep the chosen row in view
        scroll = std::clamp(scroll, std::max(0, row - VISIBLE + 1), row);
        wheel(0);
    }
    void move(int d) {
        const int n = (int)rows().size();
        row = (row + d + n) % n;
        note.clear();
        follow();
    }
    static bool enabled(const Options& o, const OptItem& it) {
        return it.v == &Options::dlss ? o.dlssOk : it.v == &Options::frameGen ? o.genOk : true;
    }
    static bool set(Options& o, const OptItem& it, int v) {
        if (!it.v || !enabled(o, it))
            return false;
        v = std::clamp(v, it.lo, it.hi);
        const bool changed = o.*it.v != v;
        o.*it.v = v;
        return changed;
    }
    void change(Options& o, int d) { // left and right
        const OptItem& it = *rows()[(size_t)row];
        if (it.kind == K_BIND)
            slot = d > 0;
        else if (it.kind == K_SLIDER)
            set(o, it, o.*it.v + d * it.step);
        else if (it.kind == K_TOGGLE)
            set(o, it, d > 0);
        else if (it.kind == K_CHOICE)
            set(o, it, o.*it.v + d);
    }
    // Enter, A or a click. Returns what the window has to do itself.
    int choose(Options& o) {
        const OptItem& it = *rows()[(size_t)row];
        note.clear();
        if (it.kind == K_TOGGLE || it.kind == K_CHOICE)
            set(o, it, o.*it.v >= it.hi ? it.lo : o.*it.v + 1);
        else if (it.kind == K_BIND)
            capture = it.act;
        else if (it.act == DO_RESET)
            reset(o);
        else
            return it.act;
        return DO_NONE;
    }
    void reset(Options& o) const {
        const Options def;
        for (auto& it : optItems())
            if (it.tab == tab && it.v && !(it.flags & OF_KEEP))
                set(o, it, def.*it.v);
        if (tab == T_CONTROLS)
            o.resetBinds();
    }
    // a key pressed while waiting for one. Escape leaves things as they were
    void press(Options& o, int scan) {
        if (capture < 0)
            return;
        scan = arrowCode(scan);
        if (scan == 0x01) {
            capture = -1;
            return;
        }
        if (keyReserved(scan)) {
            note = "That key is kept for the menus";
            return;
        }
        const int other = o.rebind(capture, slot, scan);
        note = other < 0 ? "" : std::string("Swapped with ") + BIND_NAMES[other];
        capture = -1;
    }
    void clear(Options& o) { // Delete: drop a second key
        const OptItem& it = *rows()[(size_t)row];
        if (it.kind == K_BIND && slot == 1)
            o.bind[it.act][1] = 0;
    }
};

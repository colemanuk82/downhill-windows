// DOWNHILL for Windows - titles, HUD, pause and results, following src/UI.h. Glyphs are set by Font.h into an atlas at exact pixel size; layout is in units of 1/900 of the height.
#pragma once
#include <map>
#include "../src/Controller.h"
#include "../src/Career.h"
#include "../src/Lessons.h"
#include "Options.h"
#include "Renderer.h"
#include "MapPic.h"
#include "Loud.h"
#include <chrono>

struct Best {
    long score = 0;
    float time = 0;
    bool fresh = false;
};
struct Col {
    float r, g, b;
};
static const Col INK = {.040f, .068f, .110f}, WHITE = {1, 1, 1}, ICE = {.70f, .86f, 1.0f}, WARM = {1.0f, .70f, .52f},
                 MINT = {.62f, .95f, .80f};
static const Col RIDER_BAR = {.80f, .74f, 1.0f}, BOARD_BAR = {.98f, .90f, .56f}; // whose part is whose; green and orange are gain and loss
namespace loud { // the loud look's colours: they stand off white snow, blue shade and the night alike
static const Col PINK = {1.f, .16f, .48f}, LIME = {.70f, 1.f, .12f}, ORANGE = {1.f, .50f, .05f}, CYAN = {.08f, .84f, 1.f}, YELLOW = {1.f, .85f, .06f},
                 VIOLET = {.64f, .36f, 1.f}, RED = {1.f, .17f, .12f}, NIGHT = {.075f, .045f, .14f}, UNLIT = {.20f, .17f, .30f};
}
static const Col MEDAL_COL[4] = {{0, 0, 0}, {1.0f, .80f, .28f}, {.80f, .84f, .90f}, {.86f, .55f, .34f}};

struct Row {
    std::string place, name, value, extra;
    Col dot{};
    bool me = false;
};
struct BookRow { // one mountain on the records screen
    std::string name, lock; // lock: what wins it, while it is not won
    bool fresh = false;     // won and not yet ridden
    MountainRecord rec;
    bool can[NPLAY] = {true, true, true, true}, snowmen = true, here = false;
    int offered = 10; // goals there are on it
    int found = 0, toFind = 0; // an open mountain's places and hidden cairns
};
struct RecordsView { // filled by the game
    std::vector<BookRow> rows;
    Totals tot;
    Tally tally;
    int jacket = 0;
    int page = 0; // of the mountains
};
static const int BOOKPAGE = 13; // mountains to a page of the records

struct Menu { // filled by the game
    int play = 0; // 0..NPLAY-1 a mode, NPLAY the tour
    bool mad = false; // and Race is Mad Racing
    bool can[NPLAY + 1] = {true, true, true, true, true, true, true, true, true, true};
    std::string snow, snowNote; // "Fresh powder", "Deep, soft and slow to turn"
    std::string rivals;         // "Quick rivals"; empty when the mode has none
    std::string hour, hourNote; // "Golden hour"
    std::string weather, weatherNote;
    std::string goals;          // "Goals 2 of 5", where the mode has them
    std::string best;           // "1:14.3" or "38,250", empty when none
    std::string goal;           // "Gold 1:12.0", the next medal to go for, or empty
    int medal = 0;              // 1 gold 2 silver 3 bronze
    std::string bestNote;       // race: "against Fierce rivals, 1:08.96"
    std::string event;          // tour: "Event 3 of 8:  Score run, Amberwood, Natural snow"; or "Tour finished. ..."
    bool tourOver = false;
    std::vector<Row> tour;      // the eight events: number, name, place in it
    std::string tourBest;       // "Best finish 2nd", empty until a tour is done
    int jacket = 0;
    int rider = 0, board = 0;
    int points = 0; // stat points not yet spent
    int lesson = 0;               // the one chosen, with Lessons picked
    int lessonStars[NLESSON] = {};
    bool offer = false;           // the lessons, offered at the first launch
};
struct KitView { // the chooser, filled by the game
    int rider = 0, board = 0, row = 0; // being looked at, and which of the two the arrows are on
    int ridden = 0, strapped = 0;      // chosen
    int jacket = 0;
    Tally tally;
    bool piecePage = false; // the wardrobe
    int pieceRow = 0;
    Pieces pieces;          // as being looked at
    bool statPage = false, careerOnly = false; // the second page, and when what is bought applies
    int statRow = 0, step[NSTAT] = {}, points = 0;
};
struct CareerView { // the career screen, likewise
    std::string kicker, title, note, strength, rival, rivalLine, said, ahead, result, go;
    Col rivalDot{};
    std::vector<Row> events, table;
    bool back = false, on = false; // there is a season to go back to, or on to
    std::vector<std::pair<std::string, bool>> goals; // of the next event, and which have been done before
    int points = 0;
};
struct Board { // the results screen
    std::string kicker, head, big, note, next; // small line, headline, the big number, note beside it, button text
    int medal = 0;
    std::vector<Row> rows;  // up to 6: standings, or label/value facts when `dot` is unused
    std::string rowsTitle;  // e.g. "Result", "Tour standings"
    std::vector<std::pair<std::string, std::string>> facts; // up to 6 label/value pairs
    std::vector<Row> tour;  // second table, may be empty
    std::string tourTitle;
    std::vector<std::pair<std::string, Col>> lines; // what the next medal needs, and anything earned
    std::vector<std::pair<std::string, Col>> gained; // goals done and got further on this run: a panel of their own
    std::vector<std::pair<std::string, Col>> aside; // the career's word on it, under the season standings
    bool medalNew = false;
    bool more = false; // also offer "Main menu"
    int race = -1;     // the sponsor whose race was just ridden: their banner goes over it
};

struct UI {
    enum Style { MARK, BIG, HUD, MED, SMALL, KEY, TIP, NSTYLE };
    struct Gl {
        float u0, v0, u1, v1, ox, oy, w, h, adv;
    };
    std::string where, credit; // the course: place, length and drop; and whose survey it is
    bool courseNew = false;    // won and not yet ridden
    int courseAt = 0, courses = 1;
    std::string upscaling = "DLSS: not available", generation = "Frame gen: not available"; // what the F2 and F3 notes say
    UIBatch out;
    Menu menu;
    std::string song, singer;
    Board board;
    RecordsView book;
    std::string target;  // on the HUD: the next medal's score or time
    bool targetPassed = false;
    std::string snowmen; // on the pause screen
    MapView map;         // of an open mountain
    int mapIn = 0;       // which of its sheets the atlas holds
    int mapY = 0;        // and where
    std::string place, finds; // the run or the part of the mountain he has come to; what has been found, for the pause screen
    float placeA = 0;
    Col placeCol = WHITE;
    // ---- tips. Each is shown once: `learned` is kept by the game between launches
    enum Tip { TIP_CARVE, TIP_JUMP, TIP_FLIP, TIP_AIR, TIP_GRIND, TIP_PIPE, TIP_BIGAIR, TIP_PARK, TIP_FORK, TIP_GRAB, TIP_LINK, TIP_BOOST, TIP_CHECKPOINT, TIP_KNOCKOUT, TIP_OPEN, TIP_LOOK, TIP_SPOT, TIP_TORCH, TIP_TRACK, TIP_ITEM, TIP_FOCUS };
    std::string itemHeld, itemHow; // the pick-up in hand, for its tip
    bool madRide = false;          // Mad Racing is being ridden or has been
    std::function<void(float x, float y, float a)> madArt; // its card's pictures (ItemsHud.h)
    uint learned = 0;
    int tipNow = -1;
    float tipFrom = 0, tipTo = 0; // on the run's clock
    float gapShown = 0, gapAt = -9; // a time gap is held long enough to be read
    int gapWho = -2;
    std::map<uint32_t, Gl> gl[2 * NSTYLE]; // the second set is the HUD's, when it is not at its designed size
    float dig[2 * NSTYLE] = {}, k = 0, W = 1600, H = 900, built = 1;
    int aw = 4096, ah = 0, so = 0; // so: which set of styles is in hand
    const Options* opt = &defaults();
    OptScreen os;
    float optA = 0; // the options screen, fading in
    struct OptHit {
        F4 r;
        int what, i, d; // H_*, a tab or row, and a direction or key slot
    };
    enum { H_TAB, H_ROW, H_SLIDER, H_KEY, H_BACK };
    std::vector<OptHit> optHot;
    static const Options& defaults() {
        static const Options o;
        return o;
    }
    const OptHit* optAt(float px, float py) {
        if (k <= 0)
            return nullptr;
        mx0 = px / k;
        my0 = py / k;
        for (auto& h : optHot)
            if (over(h.r))
                return &h;
        return nullptr;
    }
    float mx0 = -1, my0 = -1, halo = 0, ptr = 0;
    int side = 1;
    const PadLabels* pad = nullptr;
    Act focus = A_RESUME;
    std::vector<std::pair<F4, Act>> hot;

    static uint32_t next(const char*& s) {
        uint8_t c = (uint8_t)*s++;
        if (c < 0x80)
            return c;
        int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
        uint32_t v = c & (0x3F >> n);
        while (n-- && *s)
            v = v << 6 | ((uint8_t)*s++ & 0x3F);
        return v;
    }
    bool atlas(float scale) {
        const float hs = opt->hudSize / 100.f;
        if (out.atlas && std::fabs(scale - k) < k * .004f && built == hs && mapIn == map.made)
            return true;
        k = scale;
        built = hs;
        static const struct {
            const char* font;
            float size;
            const char* set;
        } ST[NSTYLE] = {{"Jost-Medium", 132, "DOWNHIL0123456789:.,+- Gostndrh"}, {"Nunito-DemiBold", 50, nullptr}, {"Nunito-DemiBold", 34, nullptr},
                        {"Nunito-DemiBold", 20, nullptr}, {"Nunito-Medium", 17, nullptr},  {"Nunito-DemiBold", 14, nullptr},
                      {"Nunito-DemiBold", 24, nullptr}};
        struct Job {
            int st;
            uint32_t ch;
            float x, y;
        };
        std::vector<Job> jobs;
        std::vector<Face> faces;
        int px = 2, py = 2, row = 0;
        for (int s = 0; s < (hs == 1 ? NSTYLE : 2 * NSTYLE); s++) {
            gl[s].clear();
            dig[s] = 0;
            faces.emplace_back(ST[s % NSTYLE].font, ST[s % NSTYLE].size * k * (s < NSTYLE ? 1.f : hs));
            const Face& f = faces.back();
            std::vector<uint32_t> cs;
            if (ST[s % NSTYLE].set)
                for (const char* c = ST[s % NSTYLE].set; *c;)
                    cs.push_back(next(c));
            else {
                for (uint32_t c = 32; c < 127; c++)
                    cs.push_back(c);
                for (const char* c = "←→↑↓·–’×°…ÀÂÄÇÈÉÊÔÖÜàâäçèéêëîïôöùûü"; *c;)
                    cs.push_back(next(c));
            }
            for (uint32_t ch : cs) {
                const float adv = f.advance(ch);
                const Face::Box b = f.box(ch);
                const int x0 = b.x0 - 1, y1 = b.y1 + 1, w = b.x1 - b.x0 + 2, h = b.y1 - b.y0 + 2;
                if (px + w + 2 > aw) {
                    px = 2;
                    py += row + 2;
                    row = 0;
                }
                // oy is the foot of the box above the baseline
                gl[s][ch] = {(float)px, (float)py, (float)(px + w), (float)(py + h), (float)x0, (float)-y1, (float)w, (float)h, adv};
                if (ch >= '0' && ch <= '9')
                    dig[s] = mx(dig[s], adv);
                jobs.push_back({s, ch, (float)(px - x0), (float)(py + h - y1)});
                px += w + 2;
                row = std::max(row, h);
            }
        }
        ah = std::min(8192, py + row + 4);
        mapIn = map.made;
        mapY = ah;
        const bool sheet = !map.px.empty() && ah + map.h <= 8192 && map.w <= aw;
        if (sheet)
            ah += map.h;
        else
            mapY = -1;
        const loud::Sheet& big = loud::sheet();
        loudY = ah + big.H <= 8192 ? ah : -1;
        if (loudY >= 0)
            ah += big.H;
        std::vector<uint8_t> bits((size_t)aw * ah, 0);
        if (loudY >= 0)
            memcpy(&bits[(size_t)loudY * aw], big.px.data(), big.px.size());
        for (int y = 0; sheet && y < map.h; y++)
            memcpy(&bits[(size_t)(mapY + y) * (size_t)aw], &map.px[(size_t)y * (size_t)map.w], (size_t)map.w);
        for (auto& j : jobs)
            faces[(size_t)j.st].draw(j.ch, bits.data(), aw, ah, j.x, j.y);
        MTLTexture t = makeTexture(MTLPixelFormatR8Unorm, aw, ah, 1, 1, 1, 1, MTLTextureUsageShaderRead);
        if (t)
            fillTexture(t, bits.data(), 0);
        for (auto& m : gl)
            for (auto& p : m) {
                Gl& q = p.second;
                q.u0 /= aw;
                q.u1 /= aw;
                q.v0 /= ah;
                q.v1 /= ah;
            }
        out.atlas = t;
        return bool(out.atlas);
    }

#include "LoudParts.h"
#include "LoudHud.h"

    // ------------------------------------------------ marks
    void quad(float x, float y, float w, float h, Col c, float a, int type, float rad = 0, float stroke = 0) {
        if (a > .003f)
            out.q.push_back({{x * k, y * k, w * k, h * k},
                             {0, 0, 1, 1},
                             {c.r, c.g, c.b, a},
                             {(float)type, rad * k, stroke * k, 0}});
    }
    void ad(float x, float y, float w, float h, int code, float a) { // a piece of a sponsor's artwork (Sponsors.h): AD_WIDE, AD_WORD 4 to 1, AD_MARK square, AD_RACE 8 to 1
        quad(x, y, w, h, {1, 1, 1}, a, 6, code / k);
    }
    float text(int s, float x, float y, const std::string& t, Col c, float a, int align = 0, float track = 0,
               bool draw = true) {
        const int f = s + so;
        if (halo > 0 && draw && c.r + c.g + c.b > .6f) { // dark words stand on light plates and want no edge
            float h = halo;
            halo = 0;
            for (int i = 0; i < 4; i++)
                text(s, x + (i & 1 ? 1.3f : -1.3f), y + (i & 2 ? 1.9f : -.9f), t, INK, a * h, align, track);
            halo = h;
        } // a dark edge, so small type holds over snow and cloud
        float w = 0;
        for (const char* p = t.c_str(); *p;) {
            uint32_t ch = next(p);
            auto i = gl[f].find(ch);
            if (i != gl[f].end())
                w += (ch >= '0' && ch <= '9' ? dig[f] : i->second.adv) + track * k;
        }
        w -= track * k;
        if (!draw)
            return w / k;
        float cx = std::round(x * k - (align == 1 ? w * .5f : align == 2 ? w : 0)), by = std::round(y * k);
        for (const char* p = t.c_str(); *p;) {
            uint32_t ch = next(p);
            auto i = gl[f].find(ch);
            if (i == gl[f].end())
                continue;
            const Gl& g = i->second;
            bool d = ch >= '0' && ch <= '9';
            float o = d ? std::round((dig[f] - g.adv) * .5f) : 0;
            if (g.w > 3 && a > .003f)
                out.q.push_back({{cx + o + g.ox, by - g.oy - g.h, g.w, g.h},
                                 {g.u0, g.v0, g.u1, g.v1},
                                 {c.r, c.g, c.b, a},
                                 {1, 0, 0, 0}});
            cx += std::round((d ? dig[f] : g.adv) + track * k);
        }
        return w / k;
    }
    float wid(int s, const std::string& t, float track = 0) { return text(s, 0, 0, t, WHITE, 0, 0, track, false); }
    // a controller's own buttons, in the colours they have on the pad. Returns the width, or 0 for a key that is not one
    float padCap(float x, float y, const std::string& t, float a) {
        static const Col DARK = {.030f, .034f, .042f}, SHELL = {.72f, .75f, .79f};
        struct Face { const char* name; Col c; };
        static const Face XBOX[] = {{"A", {.13f, .50f, .09f}}, {"B", {.72f, .045f, .035f}}, {"X", {.030f, .21f, .75f}}, {"Y", {.86f, .56f, .015f}}};
        static const Face SONY[] = {{"Cross", {.36f, .53f, .90f}}, {"Circle", {.90f, .16f, .17f}}, {"Square", {.80f, .34f, .66f}}, {"Triangle", {.16f, .68f, .52f}}};
        const float cy = y - 5.5f;
        for (auto& f : XBOX)
            if (t == f.name) {
                quad(x, cy - 14, 28, 28, f.c, a, 0, 14);
                quad(x, cy - 14, 28, 28, WHITE, a * .34f, 5, 14, 1.3f);
                text(KEY, x + 14, y, t, t == "Y" ? DARK : WHITE, a, 1);
                return 28;
            }
        for (auto& f : SONY)
            if (t == f.name) {
                const float w = wid(KEY, t) + 24;
                quad(x, cy - 14, w, 28, DARK, a * .92f, 0, 14);
                quad(x, cy - 14, w, 28, f.c, a, 5, 14, 2);
                text(KEY, x + w * .5f, y, t, f.c, a, 1);
                return w;
            }
        const float w = mx(28, wid(KEY, t) + 16);
        const bool trigger = t == "LT" || t == "RT" || t == "L2" || t == "R2", bumper = t == "LB" || t == "RB" || t == "L1" || t == "R1";
        if (trigger || bumper) {
            quad(x, cy - 13, w, 26, SHELL, a, 0, trigger ? 11.f : 6.f);
            text(KEY, x + w * .5f, y, t, DARK, a, 1);
            return w;
        }
        if (t == "Left stick" || t == "Right stick") { // the stick from above, with its letter
            quad(x, cy - 15, 30, 30, SHELL, a * .55f, 0, 15);
            quad(x + 4, cy - 11, 22, 22, DARK, a, 0, 11);
            text(KEY, x + 15, y, t == "Left stick" ? "L" : "R", WHITE, a, 1);
            return 30;
        }
        const bool up = t.find("↑") != std::string::npos, down = t.find("↓") != std::string::npos, left = t.find("←") != std::string::npos, right = t.find("→") != std::string::npos;
        if (up || down || left || right || t == "D-pad") { // the D-pad, with the ways to push it lit
            const float cx = x + 14;
            quad(cx - 5, cy - 14, 10, 28, SHELL, a * .50f, 0, 2.5f);
            quad(cx - 14, cy - 5, 28, 10, SHELL, a * .50f, 0, 2.5f);
            auto arm = [&](bool on, float dx, float dy) {
                if (on)
                    quad(cx + dx * 9.5f - 4.5f, cy + dy * 9.5f - 4.5f, 9, 9, WHITE, a, 0, 2.5f);
            };
            const bool all = t == "D-pad";
            arm(up || all, 0, -1), arm(down || all, 0, 1), arm(left || all, -1, 0), arm(right || all, 1, 0);
            return 28;
        }
        if (t == "Menu" || t == "View" || t == "Options" || t == "Share") {
            const float cx = x + 14;
            quad(x, cy - 14, 28, 28, SHELL, a * .9f, 0, 14);
            if (t == "Menu" || t == "Options")
                for (int i = -1; i <= 1; i++)
                    quad(cx - 6, cy + i * 4.5f - 1, 12, 2, DARK, a, 0, 1);
            else {
                quad(cx - 6, cy - 5.5f, 8, 7, DARK, a, 5, 1.5f, 1.6f);
                quad(cx - 2, cy - 1.5f, 8, 7, DARK, a, 0, 1.5f);
            }
            return 28;
        }
        return 0;
    }
    float capWidth(const std::string& t) { // what cap() will take, before its gap
        if (pad && (t == "D-pad" || t.find("↑") != std::string::npos || t.find("↓") != std::string::npos || t.find("←") != std::string::npos || t.find("→") != std::string::npos))
            return 28;
        if (pad && (t == "Left stick" || t == "Right stick"))
            return 30;
        if (pad && (t == "Menu" || t == "View" || t == "Options" || t == "Share"))
            return 28;
        if (pad && (t == "Cross" || t == "Circle" || t == "Square" || t == "Triangle"))
            return wid(KEY, t) + 24;
        return mx(28, wid(KEY, t) + 16);
    }
    // text with keys in it, each between \x01 and \x02
    float rich(int s, float x, float y, const std::string& t, Col c, float a, bool draw = true) {
        const float x0 = x;
        for (size_t i = 0; i < t.size();) {
            const bool key = t[i] == 1;
            size_t e = t.find(key ? '\x02' : '\x01', i);
            if (e == std::string::npos)
                e = t.size();
            const std::string part = t.substr(i + key, e - i - key);
            if (key) {
                if (draw)
                    cap(x + 2, y, part, a);
                x += capWidth(part) + 6;
            } else
                x += draw ? text(s, x, y, part, c, a) : wid(s, part);
            i = e + key;
        }
        return x - x0;
    }
    float cap(float x, float y, const std::string& t, float a, Col c = WHITE) {
        if (pad)
            if (const float pw = padCap(x, y, t, a))
                return x + pw + 6;
        float w = mx(28, wid(KEY, t) + 16);
        quad(x, y - 19, w, 27, c, a * .62f, 5, 6, 1.4f);
        text(KEY, x + w * .5f, y, t, c, a, 1);
        return x + w + 6;
    }
    bool over(F4 r) const { return mx0 >= r.x && my0 >= r.y && mx0 < r.x + r.z && my0 < r.y + r.w; }
    float button(float x, float y, const std::string& t, const std::string& key, Act act,
                 float a) { // the one filled control on a screen
        float tw = wordWide(t), kw = pad ? capWidth(key) : wid(KEY, key), w = tw + kw + 66;
        F4 r = {x, y, w, 56};
        bool h = pad ? act == focus : over(r);
        buttonPlate(r, t, h ? loud::YELLOW : loud::LIME, h, pad && act == A_RESUME && !h ? a * .7f : a);
        if (!pad || !padCap(x + 24 + tw + 18, y + 34, key, a))
            text(KEY, x + 24 + tw + 18, y + 34, key, INK, a * .62f);
        if (a > .5f)
            hot.push_back({r, act});
        return x + w;
    }
    void begin(int pw, int ph, float mouseX, float mouseY) {
        out.q.clear();
        hot.clear();
        optHot.clear();
        W = 900.f * pw / ph;
        H = 900;
        so = 0;
        clock = (float)std::fmod(std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(), 3600.0);
        atlas(ph / 900.f);
        mx0 = mouseX / k;
        my0 = mouseY / k;
    }
    Act hitAt(float px, float py) {
        if (k <= 0)
            return A_NONE;
        mx0 = px / k;
        my0 = py / k;
        for (auto& h : hot)
            if (over(h.first))
                return h.second;
        return A_NONE;
    } // tested where the click landed, not where the last frame saw the pointer
    void pill(float cx, float y, const std::string& p, const std::string& q, Col cp, Col cq, float a) {
        float w1 = wid(MED, p), w2 = q.empty() ? 0 : wid(MED, q) + 18, w = w1 + w2 + 44, x = cx - w * .5f;
        plate(x, y, w, 48, loud::NIGHT, a * .88f, .2f, 0, 0, .6f, 3);
        text(MED, x + 22, y + 31, p, cp, a);
        if (w2 > 0)
            text(MED, x + 22 + w1 + 18, y + 31, q, cq, a);
    }
    static std::string clockS(float t) {
        char b[32];
        const long d = std::lround(mx(0, t) * 10); // whole tenths first, or 59.96 reads 0:60.0
        snprintf(b, sizeof b, "%ld:%02ld.%ld", d / 600, d / 10 % 60, d % 10);
        return b;
    }

    // ------------------------------------------------ pieces
    float capButton(float x, float y, const std::string& t, Act act, float a) { // a key cap that can be clicked
        const float w = capWidth(t);
        const F4 r = {x - 3, y - 24, w + 6, 36};
        if (!pad && over(r))
            quad(x, y - 19, w, 27, ICE, a * .35f, 0, 6);
        if (a > .5f)
            hot.push_back({r, act});
        return cap(x, y, t, a);
    }
    void medalDisc(float cx, float cy, float r, int m, float a) {
        burst(cx, cy, r * 1.55f + 2, INK, a * .8f, 14, .1f);
        burst(cx, cy, r * 1.45f, MEDAL_COL[m], a, 14, .1f);
        quad(cx - r - 1.5f, cy - r - 1.5f, 2 * r + 3, 2 * r + 3, INK, a * .7f, 0, r + 1.5f);
        quad(cx - r, cy - r, 2 * r, 2 * r, MEDAL_COL[m], a, 0, r);
        quad(cx - r * .58f, cy - r * .58f, r * 1.16f, r * 1.16f, INK, a * .28f, 5, r * .58f, 1.4f);
    }
    static const char* medalName(int m) { return m > 0 && m < 4 ? MEDALS[m] : ""; }
    bool has(int s, const std::string& t) const { // whether a style's alphabet can set all of it
        for (const char* p = t.c_str(); *p;)
            if (!gl[s].count(next(p)))
                return false;
        return true;
    }

    // a five-pointed star, filled a line at a time: gold for a mountain with every goal done
    void star(float cx, float cy, float r, float a) {
        float px[10], py[10];
        for (int i = 0; i < 10; i++) {
            const float t = -PI / 2 + PI * i / 5, k = i & 1 ? r * .42f : r;
            px[i] = cx + k * std::cos(t), py[i] = cy + k * std::sin(t);
        }
        for (float y = cy - r; y < cy + r; y += 1) {
            float at[10];
            int n = 0;
            for (int i = 0; i < 10; i++) {
                const int j = (i + 1) % 10;
                if ((py[i] <= y + .5f) != (py[j] <= y + .5f))
                    at[n++] = px[i] + (px[j] - px[i]) * (y + .5f - py[i]) / (py[j] - py[i]);
            }
            std::sort(at, at + n);
            for (int i = 0; i + 1 < n; i += 2)
                quad(at[i], y, at[i + 1] - at[i], 1, MEDAL_COL[1], a, 0);
        }
    }
    // the goals of a mountain, ticked, with how far each counted one has got. Returns the height taken
    std::string goalTally() const {
        int n = 0;
        for (auto& g : goals)
            n += g.done;
        return "Goals " + std::to_string(n) + " of " + std::to_string(goals.size());
    }
    float goalList(float x, float y, float w, float step, float a) {
        for (auto& g : goals) {
            y += step;
            quad(x, y - 11, 12, 12, g.done ? ICE : WHITE, a * (g.done ? 1.f : .55f), g.done ? 0 : 5, 6, 1.4f);
            const float nw = g.count.empty() ? 0 : text(KEY, x + w, y, g.count, ICE, a * (g.done ? .6f : 1.f), 2) + 10;
            text(SMALL, x + 24, y, fitted(SMALL, g.text, w - 24 - nw), WHITE, a * (g.done ? .6f : .95f));
        }
        return step * (float)goals.size();
    }
    void swatch(float x, float y, float w, float h, const float* c, float a) { // jacket over trousers
        quad(x, y, w, h * .62f, Col{c[0], c[1], c[2]}, a, 0, 3);
        quad(x, y + h * .62f, w, h * .38f, Col{c[3], c[4], c[5]}, a, 0, 3);
    }

    // ------------------------------------------------ records
    void records(float a) {
        const RecordsView& v = book;
        const float x = 72;
        quad(0, 0, W, 900, INK, .86f * a, 0);
        heading(x, 96, "Records", a);
        // the mountains
        static const char* const HEAD[7] = {"Score run", "Race", "Mad Racing", "Time trial", "Slalom", "Checkpoint", "Knockout"};
        static const int PLAY[7] = {PLAY_SCORE, PLAY_RACE, -1, PLAY_TRIAL, PLAY_SLALOM, PLAY_CHECKPOINT, PLAY_KNOCKOUT};
        const float c0 = x + 276, step = 84, gx = x + 862, sx = x + 970;
        label(x, 147, "MOUNTAIN", a);
        for (int i = 0; i < 7; i++)
            text(KEY, c0 + step * i, 146, HEAD[i], ICE, a, 1);
        text(KEY, gx, 146, "Goals", ICE, a, 1);
        text(KEY, sx, 146, "Snowmen", ICE, a, 1);
        float y = 178;
        const float rh = 34;
        const int pages = std::max(1, ((int)v.rows.size() + BOOKPAGE - 1) / BOOKPAGE), page = std::clamp(v.page, 0, pages - 1);
        if (pages > 1) {
            float q = text(SMALL, W - 72, 92, "Page " + std::to_string(page + 1) + " of " + std::to_string(pages), WHITE, a * .85f, 2);
            q = W - 72 - q - 16;
            const std::string l = pad ? "LB" : "↑", rr = pad ? "RB" : "↓";
            cap(q - capWidth(rr), 92, rr, a);
            cap(q - capWidth(rr) - capWidth(l) - 8, 92, l, a);
        }
        for (size_t i_ = (size_t)page * BOOKPAGE; i_ < v.rows.size() && i_ < (size_t)(page + 1) * BOOKPAGE; i_++) {
            const BookRow& r = v.rows[i_];
            if (r.here)
                plate(x - 12, y - 22, 1024, rh - 3, loud::VIOLET, a * .75f, .1f, 0, .5f, .5f, 0, false);
            const std::string name = fitted(SMALL, r.name, c0 - x - 66);
            if (!r.lock.empty()) { // a dark row, a padlock and what wins it
                quad(x - 12, y - 22, 1024, rh - 3, INK, a * .8f, 0, 7);
                text(SMALL, x, y, name, WHITE, a * .5f);
                const float lx = c0 - 40;
                quad(lx - 4, y - 17, 8, 10, ICE, a * .8f, 5, 4, 1.8f);
                quad(lx - 6, y - 10, 12, 10, ICE, a * .8f, 0, 2);
                text(SMALL, c0 - 20, y, fitted(SMALL, r.lock, x + 1006 - (c0 - 20)), ICE, a * .8f);
                y += rh;
                continue;
            }
            text(SMALL, x, y, name, WHITE, a);
            if (r.fresh)
                chip(x + wid(SMALL, name) + (r.rec.goalsDone() >= r.offered ? 30 : 10), y - 1, "NEW", loud::YELLOW, a, 20);
            if (r.rec.goalsDone() >= r.offered)
                star(x + wid(SMALL, name) + 14, y - 6, 9, a);
            if (r.toFind) // an open mountain's places and cairns
                text(KEY, x + wid(SMALL, name) + (r.fresh ? 58 : 30), y, "Found " + std::to_string(r.found) + " / " + std::to_string(r.toFind), r.found == r.toFind ? MINT : ICE, a);
            for (int i = 0; i < 7; i++) {
                const int m_ = PLAY[i] < 0 ? PLAY_RACE : PLAY[i];
                const float cx = c0 + step * i, cy = y - 6;
                if (!r.can[m_])
                    continue;
                const int won = PLAY[i] < 0 ? (r.rec.madPlace <= 3 ? r.rec.madPlace : 0) : r.rec.medal[m_];
                const bool rode = PLAY[i] < 0 ? r.rec.madPlace > 0 : r.rec.ridden[m_];
                if (won)
                    medalDisc(cx, cy, 9, won, a);
                else if (rode)
                    quad(cx - 8, cy - 8, 16, 16, WHITE, a * .65f, 5, 8, 1.6f);
                else
                    quad(cx - 6, cy - 1, 12, 2, WHITE, a * .35f, 0);
            }
            const int g = std::min(r.rec.goalsDone(), r.offered), m = countBits5(r.rec.men);
            text(SMALL, gx, y, std::to_string(g) + " / " + std::to_string(r.offered), g == r.offered ? ICE : WHITE, a * (g ? 1.f : .5f), 1);
            if (r.snowmen)
                text(SMALL, sx, y, std::to_string(m) + " / 5", m == 5 ? ICE : WHITE, a * (m ? 1.f : .5f), 1);
            y += rh;
        }
        // since the book was opened
        const Totals& t = v.tot;
        label(x, 649, "ALL TOLD", a);
        auto fact = [&](float fx, float fy, const char* k_, const std::string& val) {
            text(SMALL, fx, fy, k_, WHITE, a * .7f);
            text(MED, fx + 120, fy, val, WHITE, a);
        };
        char b[64];
        fact(x, 680, "Runs", std::to_string(t.runs));
        snprintf(b, sizeof b, "%.1f %s", t.metres / (opt->mph ? 1609.344 : 1000.0), opt->mph ? "miles" : "km");
        fact(x, 712, "Distance", b);
        snprintf(b, sizeof b, "%.1f s", t.air);
        fact(x + 290, 680, "Biggest air", t.air > 0 ? b : "None yet");
        fact(x + 290, 712, "Falls", std::to_string(t.falls));
        fact(x + 290, 732, "Specials", std::to_string(t.specialCount()) + " of " + std::to_string(NSPECIAL));
        fact(x + 560, 680, "Best trick", t.trick ? fitted(MED, t.trickName, 330) + "" : "None yet");
        if (t.trick)
            text(SMALL, x + 680, 702, Sim::commas(t.trick) + " points", ICE, a);
        snprintf(b, sizeof b, "%d   (%d gold, %d silver, %d bronze)", v.tally.medals(), v.tally.golds, v.tally.silvers, v.tally.bronzes);
        fact(x + 560, 732, "Medals won", b);
        // the keys
        float q = x;
        const float ky = 878;
        const float from = q;
        q = cap(q, ky, pad ? pad->back : "Esc", a);
        q += text(SMALL, q + 2, ky, "Back", WHITE, a);
        if (a > .5f)
            hot.push_back({{from - 6, ky - 24, q - from + 16, 36}, A_BOOK});
        const float lx = x + 560; // what the marks mean
        medalDisc(lx, ky - 6, 8, 1, a);
        float w = lx + 14 + text(SMALL, lx + 14, ky, "Gold", WHITE, a * .8f) + 22;
        medalDisc(w, ky - 6, 8, 2, a);
        w += 14 + text(SMALL, w + 14, ky, "Silver", WHITE, a * .8f) + 22;
        medalDisc(w, ky - 6, 8, 3, a);
        w += 14 + text(SMALL, w + 14, ky, "Bronze", WHITE, a * .8f) + 22;
        quad(w - 7, ky - 13, 14, 14, WHITE, a * .65f, 5, 7, 1.6f);
        text(SMALL, w + 14, ky, "Ridden", WHITE, a * .8f);
    }
    static int countBits5(uint m) {
        int n = 0;
        for (int i = 0; i < 5; i++)
            n += (m >> i) & 1u;
        return n;
    }

    // ------------------------------------------------ the map of an open mountain
    static Col gradeCol(int g) { return g == 0 ? Col{.16f, .46f, 1.f} : g == 1 ? Col{.90f, .16f, .13f} : g == 2 ? Col{.05f, .05f, .07f} : Col{.98f, .60f, .08f}; }
    float mapWide(float h) const { // what it takes, `h` high
        float w = 0;
        for (auto& p : map.panels)
            w += h * (float)p.w / (float)p.h + 18;
        return mx(0, w - 18);
    }
    void mountain(float x, float y, float h, float a, bool choose) {
        if (mapY < 0 || map.panels.empty())
            return;
        std::vector<float> left; // of each panel
        for (auto& p : map.panels) {
            const float w = h * (float)p.w / (float)p.h;
            left.push_back(x);
            quad(x - 3, y - 3, w + 6, h + 6, INK, a * .92f, 0, 7);
            out.q.push_back({{x * k, y * k, w * k, h * k},
                             {(float)p.x / aw, (float)mapY / ah, (float)(p.x + p.w) / aw, (float)(mapY + p.h) / ah},
                             {.93f, .97f, 1.f, a * (p.reached ? 1.f : .45f)},
                             {1, 0, 0, 0}});
            auto X = [&](float wx) { return x + w * sat((wx + p.side) / (2 * p.side)); };
            auto Y = [&](float wz) { return y + h * sat(wz / p.finish); };
            for (auto& t : p.routes) {
                const Col c = gradeCol(t.grade);
                size_t i = 0;
                for (float z = t.p.empty() ? 1e9f : t.p.front().x; z < t.p.back().x; z += 3.2f * p.finish / h) {
                    while (i + 2 < t.p.size() && t.p[i + 1].x < z)
                        i++;
                    const float wx = lrp(t.p[i].y, t.p[i + 1].y, sat((z - t.p[i].x) / mx(1.f, t.p[i + 1].x - t.p[i].x)));
                    quad(X(wx) - 1.9f, Y(z) - 1.9f, 3.8f, 3.8f, c, a, 0, 1.9f);
                }
            }
            for (size_t i = 0; i < p.features.size() && i < 32; i++)
                if ((p.found >> i) & 1u) {
                    const float fx = X(p.features[i].x), fy = Y(p.features[i].z);
                    quad(fx - 4, fy - 4, 8, 8, INK, a * .9f, 0, 4);
                    quad(fx - 2.6f, fy - 2.6f, 5.2f, 5.2f, MINT, a, 0, 2.6f);
                }
            for (size_t i = 0; i < p.secrets.size() && i < 32; i++)
                if ((p.dug >> i) & 1u) {
                    const float fx = X(p.secrets[i].dx), fy = Y(p.secrets[i].z);
                    quad(fx - 4, fy - 4, 8, 8, INK, a * .9f, 0, 2);
                    quad(fx - 2.6f, fy - 2.6f, 5.2f, 5.2f, WARM, a, 0, 1);
                }
            if (map.panels.size() > 1)
                text(KEY, x + w * .5f, y + h + 20, p.name, p.reached ? WHITE : ICE, a * (p.reached ? 1.f : .5f), 1);
            x += w + 18;
        }
        auto put = [&](int panel, float wx, float wz, float& px_, float& py_) {
            const auto& p = map.panels[(size_t)panel];
            px_ = left[(size_t)panel] + h * (float)p.w / (float)p.h * sat((wx + p.side) / (2 * p.side));
            py_ = y + h * sat(wz / p.finish);
        };
        for (size_t i = 0; choose && i < map.spots.size(); i++) {
            const auto& q = map.spots[i];
            float sx, sy;
            put(q.panel, q.x, q.z, sx, sy);
            const bool on = (int)i == map.at;
            const float rad = on ? 9.f : 6.5f;
            quad(sx - rad - 2, sy - rad - 2, 2 * rad + 4, 2 * rad + 4, INK, a, 0, rad + 2);
            quad(sx - rad, sy - rad, 2 * rad, 2 * rad, on ? WARM : WHITE, a, 0, rad);
            if (a > .5f)
                hot.push_back({{sx - 14, sy - 14, 28, 28}, (Act)(A_SPOT0 + (int)i)});
        }
        if (!choose && map.herePanel >= 0 && map.herePanel < (int)map.panels.size()) {
            float sx, sy;
            put(map.herePanel, map.hereX, map.hereZ, sx, sy);
            quad(sx - 9, sy - 9, 18, 18, INK, a, 0, 9);
            quad(sx - 7, sy - 7, 14, 14, WARM, a, 0, 7);
            quad(sx - 2.5f, sy - 2.5f, 5, 5, WHITE, a, 0, 2.5f);
        }
    }
    void mapChooser(float a) { // where to be set down
        quad(0, 0, mn(W, 700), 900, INK, .80f * a, 4);
        quad(0, 0, W, 900, INK, .42f * a, 0);
        const float x = 72, high = 760, wide_ = mapWide(high);
        heading(x, 108, "Where to start", a, loud::YELLOW, 80);
        text(SMALL, x + 2, 142, map.panels.size() > 1 ? "From the summit, or from a camp you have ridden to. Records want the whole mountain." : "No marked way down from any of them", ICE, a);
        float y = 206;
        for (size_t i = 0; i < map.spots.size(); i++, y += 44) {
            const bool on = (int)i == map.at;
            const F4 r = {x - 14, y - 29, 420, 42};
            if (on)
                selRow(r, a);
            else if (!pad && over(r))
                quad(r.x, r.y, r.z, r.w, WHITE, a * .14f, 0, 8);
            const auto& q = map.spots[i];
            text(MED, x, y, q.name, on ? INK : WHITE, a);
            text(SMALL, x + 392, y, q.drop >= 0 ? "Helicopter" : "Camp", on ? INK : ICE, a * .85f, 2);
            if (a > .5f)
                hot.push_back({r, (Act)(A_SPOT0 + (int)i)});
        }
        if (!goals.empty()) { // and what there is to do out there, in what room the places leave
            const float n = (float)goals.size(), gy = y + 6, step = mn(25.f, (676 - gy) / n);
            label(x, gy, goalTally(), a);
            if (step >= 18)
                goalList(x, gy, 392, step, a);
        }
        const float bx = button(x, mx(y + 12, 700), "Drop in", pad ? pad->jump : "Return", A_START, a);
        (void)bx;
        if (!finds.empty())
            text(SMALL, x, 808, finds, WHITE, a);
        float q = x;
        q = cap(q, 858, pad ? "↑ ↓" : "↑", a);
        if (!pad)
            q = cap(q, 858, "↓", a);
        q += text(SMALL, q + 2, 858, "Choose", WHITE, a) + 26;
        const float from = q;
        q = cap(q, 858, pad ? pad->back : "Esc", a);
        q += text(SMALL, q + 2, 858, "Back", WHITE, a);
        if (a > .5f)
            hot.push_back({{from - 6, 834, q - from + 16, 36}, A_MAP});
        mountain(mx(x + 450, W - 60 - wide_), 54, high, a, true);
    }

    // ------------------------------------------------ rider and board
    KitView kit;
    CareerView career;
    // words over as many lines as they need; returns where the next would go
    float wrapped(int s, float x, float y, const std::string& t, float room, float step, Col c, float a) {
        for (const std::string& l : broken(s, t, room))
            text(s, x, y, l, c, a), y += step;
        return y;
    }
    std::vector<std::string> broken(int s, const std::string& t, float room) {
        std::vector<std::string> out_;
        size_t from = 0;
        while (from < t.size()) {
            size_t cut = t.size();
            while (cut > from && wid(s, t.substr(from, cut - from)) > room) {
                const size_t sp = t.rfind(' ', cut - 1);
                cut = sp == std::string::npos || sp <= from ? from : sp;
            }
            if (cut == from)
                cut = t.size();
            out_.push_back(t.substr(from, cut - from));
            from = cut + 1;
        }
        return out_;
    }
    void backKeys(float x, float y, const std::string& label, Act act, float a) { // "Esc  Back", and it can be clicked
        const char* key = pad ? pad->back : "Esc";
        const float end = cap(x, y, key, a);
        const float w = text(SMALL, end + 2, y, label, WHITE, a);
        if (a > .5f)
            hot.push_back({{x - 6, y - 24, end + w - x + 16, 36}, act});
    }
    static std::string statPoints(int n) { return std::to_string(n) + (n == 1 ? " stat point" : " stat points"); }
    // one rider's stats: the steps bought as pips, and under them what rider and board add or take away
    void statsPage(float a) {
        const KitView& v = kit;
        const float x = 72;
        quad(0, 0, mn(1180, W * .80f), 900, INK, .60f * a, 4);
        quad(0, 0, mn(960, W * .66f), 900, INK, .60f * a, 0);
        heading(x, 96, std::string("Stats: ") + RIDERS[v.ridden].name, a, loud::YELLOW, 80);
        text(MED, x, 138, statPoints(v.points) + " to spend", v.points ? MINT : WHITE, a);
        const Kit total = makeKit(v.ridden, v.strapped, v.step), own = makeKit(v.ridden, 0), deck = boardKit(v.strapped);
        // drawn closer on a narrow window, so that all three columns stay on the shade
        const bool tight = W < 1400;
        const float pip = tight ? 22.f : 28.f, span = pip * STEPS - 4, keys = x + 182 + pip * STEPS, c1 = keys + 126, cs = tight ? 72.f : 100.f;
        text(KEY, c1, 176, "IN ALL", ICE, a, 2, 1.4f);
        text(KEY, c1 + cs, 176, "RIDER", RIDER_BAR, a, 2, 1.4f);
        text(KEY, c1 + 2 * cs, 176, "BOARD", BOARD_BAR, a, 2, 1.4f);
        auto pct = [&](float rx, float y, float f) {
            char n[16];
            const int i = (int)std::lround(f);
            snprintf(n, sizeof n, "%+d%%", i);
            text(SMALL, rx, y, i ? n : "-", i > 0 ? MINT : i < 0 ? WARM : WHITE, a * (i ? 1.f : .5f), 2);
        };
        float y = 214;
        for (int i = 0; i < NSTAT; i++, y += 62) {
            const bool sel = v.statRow == i;
            if (sel)
                selRow({x - 14, y - 25, 160, 36}, a);
            text(MED, x, y, STATS[i].name, sel ? INK : WHITE, a);
            for (int k = 0; k < STEPS; k++)
                quad(x + 170 + pip * k, y - 18, pip - 4, 18, k < v.step[i] ? ICE : WHITE, a * (k < v.step[i] ? 1.f : .16f), 0, 3);
            auto part = [&](float yy, float f, Col c) { // 20 per cent spans the pips; a loss is drawn faint
                if (std::fabs(f) >= .5f)
                    quad(x + 170, yy, span * sat(std::fabs(f) / 20), 4, c, a * (f > 0 ? 1.f : .35f), 0, 2);
            };
            part(y + 4, statPct(own, i), RIDER_BAR);
            part(y + 10, statPct(deck, i), BOARD_BAR);
            float q = capButton(keys, y - 2, "←", Act(A_STAT_LESS + i), a);
            capButton(q, y - 2, "→", Act(A_STAT_MORE + i), a);
            pct(c1, y, statPct(total, i));
            pct(c1 + cs, y, statPct(own, i));
            pct(c1 + 2 * cs, y, statPct(deck, i));
            if (sel)
                text(SMALL, x + 170, y + 32, STATS[i].note, WHITE, a * .8f);
        }
        const bool sel = v.statRow == NSTAT;
        const std::string when = std::string("Ride with stats: ") + (v.careerOnly ? "career only" : "always");
        if (sel)
            selRow({x - 14, y - 25, wid(MED, when) + 28, 36}, a);
        const float ww = text(MED, x, y, when, sel ? INK : WHITE, a);
        if (a > .5f)
            hot.push_back({{x - 8, y - 24, ww + 16, 34}, A_STAT_WHEN});
        text(SMALL, x, y + 30, "Medal marks and rivals outside the career are measured without them", WHITE, a * .7f);
        float q = x;
        const float ky = 868;
        const char* more = pad ? pad->jump : "Return";
        q = cap(q, ky, more, a);
        q += text(SMALL, q + 2, ky, "+1", WHITE, a) + 26;
        q = cap(q, ky, "←", a), q = cap(q, ky, "→", a);
        q += text(SMALL, q + 2, ky, "Take off or add", WHITE, a) + 26;
        const float from = q;
        q = cap(q, ky, !pad ? "Del" : pad == &playstation ? "Square" : "X", a);
        q += text(SMALL, q + 2, ky, "Hand all back", WHITE, a) + 26;
        if (a > .5f)
            hot.push_back({{from - 6, ky - 24, q - from, 36}, A_RESPEC});
        backKeys(q, ky, "Back", A_STATS, a);
    }
    // the wardrobe: ten rows, each a piece; the figure beside it wears what the arrows are on
    void piecesPage(float a) {
        const KitView& v = kit;
        const float x = 72;
        quad(0, 0, mn(860, W * .60f), 900, INK, .68f * a, 4);
        quad(0, 0, mn(700, W * .50f), 900, INK, .50f * a, 0);
        heading(x, 96, "Change a piece", a, loud::YELLOW, 80);
        const Outfit& o = OUTFITS[std::clamp(v.jacket, 0, NJACKET - 1)];
        text(SMALL, x, 132, v.ridden ? std::string(RIDERS[v.ridden].name) + " wears their own clothes. These are for your own rider; the board graphic is for anyone" : std::string("Over the ") + JACKETS[std::clamp(v.jacket, 0, NJACKET - 1)].name + " outfit", v.ridden ? WARM : ICE, a * .9f);
        float y = 184;
        for (int i = 0; i < NPIECE; i++, y += 62) {
            const bool sel = v.pieceRow == i;
            const int now = i == PC_GRAPHIC ? v.pieces.graphic[std::clamp(v.strapped, 0, NBOARD - 1)] : v.pieces.v[i];
            const bool open = i == PC_GRAPHIC || pieceOpen(v.tally, i, now);
            if (sel)
                selRow({x - 14, y - 25, 176, 36}, a);
            text(MED, x, y, PIECE_NAMES[i], sel ? INK : WHITE, a);
            std::string name = pieceName(i, now);
            if (now == 0 && (i == PC_SPONSOR || i == PC_STICKER)) {
                const int sp = i == PC_SPONSOR ? o.sponsor : o.sticker;
                name += std::string(" (") + (sp < 0 ? "none" : SPONSORS[sp].name) + ")";
            }
            float q = capButton(x + 190, y - 2, "←", Act(A_PIECE_LESS + i), a);
            q = capButton(q, y - 2, "→", Act(A_PIECE_MORE + i), a);
            const float nw = text(MED, q + 8, y, name, WHITE, a * (open ? 1.f : .45f));
            if (sel) {
                char n[32];
                snprintf(n, sizeof n, "%d of %d", now + 1, pieceCount(i));
                int need, count;
                pieceNeed(i, now, need, count);
                text(SMALL, q + 8, y + 26, open ? std::string(n) : "Locked.  " + pathText(v.tally, need, count), open ? WHITE : WARM, a * (open ? .7f : 1.f));
            }
            const int sp = i == PC_SPONSOR ? (now ? now - 2 : o.sponsor) : i == PC_STICKER ? (now ? now - 2 : o.sticker) : -1;
            if (sp >= 0)
                ad(q + 8 + nw + 12, y - 22, 30, 30, AD_MARK + sp, a);
        }
        float q = x;
        const float ky = 868;
        q = cap(q, ky, "↑", a), q = cap(q, ky, "↓", a);
        q += text(SMALL, q + 2, ky, "Piece", WHITE, a) + 26;
        q = cap(q, ky, "←", a), q = cap(q, ky, "→", a);
        q += text(SMALL, q + 2, ky, "Change", WHITE, a) + 26;
        const float from = q;
        q = cap(q, ky, !pad ? "Del" : pad == &playstation ? "Square" : "X", a);
        q += text(SMALL, q + 2, ky, "All as the outfit", WHITE, a) + 26;
        if (a > .5f)
            hot.push_back({{from - 6, ky - 24, q - from, 36}, A_PIECE_RESET});
        backKeys(q, ky, "Back", A_PIECES, a);
    }
    void chooser(float a) {
        const KitView& v = kit;
        if (v.statPage)
            return statsPage(a);
        if (v.piecePage)
            return piecesPage(a);
        const float x = 72;
        quad(0, 0, mn(860, W * .60f), 900, INK, .72f * a, 4);
        quad(0, 0, mn(640, W * .45f), 900, INK, .50f * a, 0);
        heading(x, 96, "Rider and board", a, loud::YELLOW, 80);
        const RiderCard& r = RIDERS[std::clamp(v.rider, 0, NRIDER - 1)];
        const BoardCard& b = BOARDS[std::clamp(v.board, 0, NBOARD - 1)];
        const bool rOpen = v.tally.has(r.need, r.count), bOpen = v.tally.has(b.need, b.count);
        auto head = [&](int row, float y, const char* what, const std::string& name, int at, int of, bool open, const std::string& path, Act prev, Act next) {
            if (v.row == row)
                burst(x - 22, y + 30, 14, loud::PINK, a, 5, still() ? 0.f : clock * 1.5f);
            label(x, y, what, a, 0, v.row == row ? loud::YELLOW : loud::NIGHT);
            const float nw = shout(x, y + 50, 60, name, v.row == row ? loud::YELLOW : WHITE, a * (open ? 1.f : .5f));
            float q = capButton(x + nw + 22, y + 40, "←", prev, a);
            q = capButton(q, y + 40, "→", next, a);
            char n[64];
            snprintf(n, sizeof n, "%d of %d", at + 1, of);
            q += text(SMALL, q + 6, y + 40, n, WHITE, a * .7f) + 22;
            if (!open) // on the heading's line, where no name is long enough to meet it
                text(SMALL, x + 76, y, "Locked.  " + path, WARM, a);
        };
        auto bar = [&](float y, const char* name, float f) { // the plain board and own rider sit at the notch in the middle
            text(SMALL, x, y, name, WHITE, a * .8f);
            const float bx = x + 150, w = 260;
            quad(bx, y - 11, w, 9, WHITE, a * .16f, 0, 4.5f);
            quad(bx, y - 11, w * std::clamp(f, .04f, 1.f), 9, ICE, a, 0, 4.5f);
            quad(bx + w * .5f - 1, y - 14, 2, 15, WHITE, a * .8f, 0);
        };
        head(0, 150, "RIDER", r.name, v.rider, NRIDER, rOpen, pathText(v.tally, r.need, r.count), A_RIDER_PREV, A_RIDER_NEXT);
        text(SMALL, x, 228, std::string(r.country) + ".  " + r.line, WHITE, a * .92f);
        {
            static const char* const NAME[4] = {"Speed", "Turning", "Air", "Balance"};
            const int val[4] = {r.speed, r.turning, r.air, r.balance};
            for (int i = 0; i < 4; i++) {
                const float cx = x + 130.f * i;
                char n[16];
                snprintf(n, sizeof n, val[i] ? "%+d%%" : "even", val[i]);
                text(KEY, cx, 258, NAME[i], WHITE, a * .7f);
                text(MED, cx, 284, n, val[i] > 0 ? MINT : val[i] < 0 ? WARM : WHITE, a);
            }
        }
        head(1, 324, "BOARD", b.name, v.board, NBOARD, bOpen, pathText(v.tally, b.need, b.count), A_BOARD_PREV, A_BOARD_NEXT);
        swatch(x + 432, 312, 16, 46, b.hud, a);
        text(SMALL, x, 402, std::string(b.kind) + ".  " + b.line, WHITE, a * .92f);
        if (v.rider == 0) {
            const Jacket& j = JACKETS[std::clamp(v.jacket, 0, NJACKET - 1)];
            const bool open = v.tally.open(v.jacket);
            head(2, 444, "OUTFIT", j.name, v.jacket, NJACKET, open, pathText(v.tally, j.need, j.count), A_WEAR_PREV, A_WEAR_NEXT);
            swatch(x + 432, 448, 34, 40, j.hud, a * (open ? 1.f : .4f));
        } else {
            if (v.row == 2)
                burst(x - 22, 474, 14, loud::PINK, a, 5, still() ? 0.f : clock * 1.5f);
            label(x, 444, "OUTFIT", a, 0, v.row == 2 ? loud::YELLOW : loud::NIGHT);
            text(MED, x, 482, std::string(r.name) + " rides in their own kit", WHITE, a * .7f);
        }
        { // the fourth row: into the wardrobe
            const char* key = !pad ? "C" : pad == &playstation ? "Square" : "X";
            if (v.row == 3)
                selRow({x + capWidth(key) + 4, 498, wid(MED, "Change a piece: top, trousers, boots and more") + 18, 30}, a);
            const float q = cap(x, 519, key, a);
            const float w = text(MED, q + 8, 520, "Change a piece: top, trousers, boots and more", v.row == 3 ? INK : WHITE, a);
            if (a > .5f)
                hot.push_back({{x - 8, 498, q + 4 + w - x + 16, 32}, A_PIECES});
        }
        const Kit k = makeKit(v.rider, v.board);
        label(x, 551, "TOGETHER", a);
        bar(574, "Speed", .5f + (1 - k.drag) / .24f);
        bar(596, "Turning", .5f + (k.turn - 1) / .45f);
        bar(618, "Edge grip", .5f + (k.grip - 1) / .8f);
        bar(640, "Pop", .5f + (k.pop - 1) / .5f);
        bar(662, "Powder float", .5f + k.flt * .45f);
        bar(684, "Stability", .5f + k.land * 1.4f - (k.rail - 1) * .3f - (k.shake - 1) * .3f);
        const bool waiting = v.rider != v.ridden || v.board != v.strapped;
        text(SMALL, x, 718, waiting ? std::string("Riding as ") + RIDERS[v.ridden].name + " on the " + BOARDS[v.strapped].name + " until this one is earned"
                                    : "Times and scores count the same on any board. What was used is noted",
             waiting ? WARM : ICE, a * .85f);
        {
            const float end = button(x, 750, "Done", pad ? pad->jump : "Return", A_KIT, a) + 26;
            const char* key = !pad ? "S" : pad == &playstation ? "Triangle" : "Y";
            const float q = cap(end, 784, key, a);
            const std::string label = v.points ? "Stats: " + statPoints(v.points) + " to spend" : "Stats";
            const float w = text(MED, q + 4, 785, label, v.points ? MINT : ICE, a);
            if (a > .5f)
                hot.push_back({{end - 8, 760, q + 4 + w - end + 16, 36}, A_STATS});
        }
        float q = x;
        const float y = 868;
        q = cap(q, y, "↑", a), q = cap(q, y, "↓", a);
        q += text(SMALL, q + 2, y, "Rider, board or outfit", WHITE, a) + 26;
        q = cap(q, y, "←", a), q = cap(q, y, "→", a);
        q += text(SMALL, q + 2, y, "Change", WHITE, a) + 26;
        backKeys(q, y, "Back", A_KIT, a);
    }
    // ------------------------------------------------ career
    void careerScreen(float a) {
        const CareerView& v = career;
        const float x = 72, rw = mn(560, mx(360, W * .44f)), rx = W - 72 - rw, room = mn(700, rx - x - 40);
        quad(0, 0, W, 900, INK, .80f * a, 0);
        text(SMALL, x, 78, v.kicker, ICE, a);
        const float nw = heading(x, 142, v.title, a, loud::YELLOW, shoutFit(72, v.title, room - 100));
        {
            float q = x + nw + 22;
            if (v.back)
                q = capButton(q, 124, "←", A_SEASON_PREV, a);
            if (v.on)
                capButton(q, 124, "→", A_SEASON_NEXT, a);
        }
        wrapped(SMALL, x, 166, v.note + ".  " + v.strength, room, 24, WHITE, a * .85f);
        label(x, 233, "YOUR RIVAL", a);
        quad(x, 252, 16, 16, v.rivalDot, a, 0, 8);
        shout(x + 28, 278, 46, v.rival, WHITE, a);
        float y = wrapped(SMALL, x, 302, v.rivalLine, room, 27, WHITE, a * .75f);
        y = wrapped(MED, x, y + 34, "\"" + v.said + "\"", room, 36, WARM, a);
        if (!v.ahead.empty()) {
            label(x, y + 23, "BEFORE THE NEXT ONE", a);
            wrapped(MED, x, y + 58, "\"" + v.ahead + "\"", room, 36, WHITE, a);
        }
        panel(rx - 18, 76, rw + 36, 48 + 34 * (float)v.events.size(), a, loud::CYAN);
        label(rx, 101, "THE EVENTS", a);
        float ty = 134;
        for (const Row& r : v.events) {
            if (r.me)
                selRow({rx - 8, ty - 22, rw + 16, 31}, a);
            text(SMALL, rx, ty, r.place, r.me ? INK : ICE, a);
            text(SMALL, rx + 24, ty, fitted(SMALL, r.name, rw - 96), r.me ? INK : WHITE, a * (r.value.empty() && !r.me ? .65f : 1.f));
            text(SMALL, rx + rw, ty, r.value, r.me ? INK : WHITE, a, 2);
            ty += 34;
        }
        ty = 456;
        label(rx, ty + 1, "STANDINGS", a);
        for (const Row& r : v.table) {
            ty += 34;
            if (r.me)
                plate(rx - 8, ty - 22, rw + 16, 31, loud::VIOLET, a * .85f, .1f, 0, .5f, .5f, 0, false);
            text(SMALL, rx, ty, r.place, ICE, a);
            quad(rx + 28, ty - 12, 11, 11, r.dot, a, 0, 5.5f);
            text(SMALL, rx + 52, ty, r.name, WHITE, a);
            text(SMALL, rx + rw, ty, r.value, WHITE, a, 2);
        }
        text(SMALL, x, 722, v.result, ICE, a);
        if (!v.goals.empty()) {
            text(KEY, rx, 704, "NEXT EVENT: A STAT POINT FOR EACH GOAL", ICE, a, 0, 1.4f);
            float gy = 736;
            for (const auto& g : v.goals) {
                quad(rx + 1, gy - 12, 13, 13, g.second ? MINT : WHITE, a * (g.second ? 1.f : .6f), g.second ? 0 : 5, 3, 1.4f);
                text(SMALL, rx + 24, gy, g.first + (g.second ? " (done)" : ""), g.second ? MINT : WHITE, a);
                gy += 28;
            }
        }
        if (v.points)
            text(SMALL, x, 828, statPoints(v.points) + " to spend, under Rider and board", MINT, a);
        button(x, 748, v.go, pad ? pad->jump : "Return", A_CAREER_GO, a);
        backKeys(x, 858, "Back", A_CAREER, a);
    }
    // ------------------------------------------------ lessons
    void starRow(float x, float y, float r, int stars, float a) {
        for (int i = 0; i < 3; i++) {
            const float cx = x + i * r * 2.6f;
            if (i < stars)
                medalDisc(cx, y, r, 1, a);
            else
                quad(cx - r, y - r, 2 * r, 2 * r, WHITE, a * .5f, 5, r, 1.6f);
        }
    }
    std::string aimOf(int at, const char* plain) const { // the one aim with a speed in it, in the player's units
        return at == LS_TUCK && opt->mph ? "Tuck up to 40 mph, then brake to 19 mph" : plain;
    }
    std::string lessonPrompt(const LessonRun& r, const Sim& s) const {
        auto K = [](const std::string& t) { return "\x01" + t + "\x02"; };
        const std::string steer = pad ? K("Left stick") : K(opt->key(B_LEFT)) + K(opt->key(B_RIGHT)), jump = K(pad ? pad->jump : opt->key(B_JUMP)),
                          tuck = K(pad ? trig(false) : opt->key(B_TUCK)), brake = K(pad ? trig(true) : opt->key(B_BRAKE)),
                          back = K(pad ? pad->backflip : opt->key(B_BACKFLIP)), front = K(pad ? pad->frontflip : opt->key(B_FRONTFLIP)),
                          spend = K(pad ? pad->back : opt->key(B_BOOST)), stance = K(!pad ? opt->key(B_STANCE) : pad == &playstation ? "Square" : "X");
        switch (r.at) {
        case LS_CARVE: return "Steer with " + steer + " through every gate";
        case LS_TUCK: return r.got < 1 ? "Hold " + tuck + " to tuck" : "Now hold " + brake + " to brake";
        case LS_JUMP: return "Hold " + jump + " to crouch, let go at the blue line";
        case LS_GRAB: return "Jump with " + jump + ", then hold " + jump + " again in the air";
        case LS_SPIN: return "Jump with " + jump + ", turn in the air with " + steer;
        case LS_FLIP: return "Jump, then tap " + back + " or " + front + " once";
        case LS_LINK: return "Jump and turn, land, hold " + tuck + brake + " to press, then " + jump + " out of it";
        case LS_BOOST: return s.boost > 0 ? "Now hold " + spend + " to use the boost" : "Jump with " + jump + " and turn with " + steer + " to earn boost";
        case LS_RAILS: return "Balance with " + steer + ", hold " + jump + " and let go to hop off";
        case LS_SNOW: return r.keys ? "Hold " + tuck + ", steer gently with " + steer : "Pull " + steer + " back to sit on the tail";
        case LS_SWITCH: return s.sw ? "Now steer gently with " + steer : "Tap " + stance + " to turn the board round";
        case LS_SPECIAL: return "Jump, hold " + jump + " again in the air, then tap " + back + " or " + front;
        case LS_SHOVE: return "Alongside: " + back + " shoves left, " + front + " shoves right";
        }
        return "";
    }
    void lessonHud(const LessonRun& r, const Sim& s, int best, const std::string& reward, float a) {
        if (r.at < 0 || a < .01f)
            return;
        const float x = 52;
        const Lesson& l = r.lesson();
        char b[96];
        halo = .42f;
        snprintf(b, sizeof b, "LESSON %d OF %d", r.at + 1, (int)NLESSON);
        const float wide = mx(460, wid(MED, aimOf(r.at, r.aim())) + 40);
        quad(x - 16, 36, wide, r.remark.empty() ? 144 : 172, INK, a * .72f, 0, 10);
        text(KEY, x, 62, b, ICE, a, 0, 1.6f);
        text(HUD, x, 100, l.name, WHITE, a);
        text(MED, x, 130, aimOf(r.at, r.aim()), WHITE, a * .95f);
        quad(x, 146, 250, 8, WHITE, a * .25f, 0, 4);
        quad(x, 146, mx(8.f, 250 * r.fraction()), 8, MINT, a * (r.got > 0 ? 1.f : 0.f), 0, 4);
        if (r.at == LS_TUCK)
            snprintf(b, sizeof b, r.got < 1 ? "%s" : "Braking", (speed(s.spd) + (opt->mph ? " mph" : " km/h")).c_str());
        else if (r.at == LS_BOOST || r.at == LS_SNOW || r.at == LS_SWITCH)
            snprintf(b, sizeof b, "%.1f of %g s", r.got, r.need());
        else
            snprintf(b, sizeof b, "%d of %d", (int)r.got, (int)r.need());
        text(MED, x + 266, 156, b, WHITE, a);
        if (!r.remark.empty() && r.state == LessonRun::GOING)
            text(SMALL, x, 190, r.remark, WARM, a);
        if (r.state == LessonRun::GOING)
            snprintf(b, sizeof b, "%d s", (int)std::ceil(mx(0.f, l.secs - r.t)));
        else
            b[0] = 0;
        shout(W * .5f, 262, 56, b, WHITE, a, 1); // below the big letters
        halo = 0;
        const std::string again = pad ? pad->view : opt->key(B_RESTART), go = pad ? pad->jump : opt->key(B_JUMP);
        if (r.state == LessonRun::GOING) {
            tipBox(lessonPrompt(r, s), a, again);
            return;
        }
        const bool won = r.state == LessonRun::PASSED;
        const float q = a * ss(0, .25f, r.over), cw = mx(560, mx(wid(MED, r.remark) + 80, wid(MED, reward) + 80)), cx = W * .5f, top = 250;
        panel(cx - cw * .5f, top, cw, 270, q, won ? loud::LIME : loud::RED);
        stamp(cx, top + 48, won ? "Lesson passed!" : "Not this time", won ? loud::LIME : loud::ORANGE, q, r.over, 60, -.05f);
        float y = top + 116;
        if (won) {
            starRow(cx - 39, y - 6, 15, r.stars(), q);
            y += 40;
            if (best > r.stars()) {
                snprintf(b, sizeof b, "Your best is still %d stars", best);
                text(SMALL, cx, y, b, ICE, q, 1);
            } else if (r.stars() < 3 && !r.remark.empty())
                text(SMALL, cx, y, r.remark, ICE, q, 1);
            if (!reward.empty())
                text(MED, cx, y + 30, reward, WARM, q, 1);
        } else
            text(MED, cx, y, r.remark, WHITE, q, 1);
        const std::string next = won ? (r.at + 1 < NLESSON ? "Next lesson" : "Finish") : "Try again";
        const float ky = top + 244, w1 = capWidth(go) + 8 + wid(MED, next), w2 = capWidth(again) + 8 + wid(MED, "Start again"),
                    both = won ? w1 + 40 + w2 : w1;
        float kx = cap(cx - both * .5f, ky, go, q);
        kx += text(MED, kx + 2, ky, next, WHITE, q) + 40;
        if (won) {
            kx = cap(kx, ky, again, q);
            text(MED, kx + 2, ky, "Start again", WHITE, q);
        }
    }
    void offerCard(float a) { // the first launch, once
        hot.clear(); // the title under it takes no clicks
        const float cw = 620, x = (W - cw) * .5f, y = 300;
        quad(0, 0, W, 900, INK, .6f * a, 0);
        panel(x, y, cw, 250, a, loud::YELLOW);
        heading(x + 40, y + 70, "New to the mountain?", a, loud::YELLOW, shoutFit(68, "New to the mountain?", cw - 80));
        text(MED, x + 40, y + 116, "Thirteen short lessons, under a minute each.", ICE, a);
        text(MED, x + 40, y + 146, "They stay in the menu under Lessons.", ICE, a);
        const float end = button(x + 40, y + 172, "Try a lesson", pad ? pad->jump : "Return", A_OFFER_YES, a);
        const std::string key = pad ? pad->back : "Esc";
        const float q = cap(end + 30, y + 206, key, a);
        const float w = text(MED, q + 2, y + 206, "No thanks", WHITE, a);
        hot.push_back({{end + 20, y + 176, q + w - end - 4, 46}, A_OFFER_NO});
    }

    // ------------------------------------------------ screens
    void title(float a, float t) {
        const float x = 72;
        const float in = a * ss(.1f, 1.1f, t);
        const bool tour = menu.play >= NPLAY, ps = pad == &playstation;
        quad(0, 430, W, 470, INK, .72f * a, 3);
        quad(0, 0, W * .90f, 900, INK, .72f * a, 4); // dark enough for small words over sunlit snow
        quad(0, 0, mn(960, W * .74f), 900, INK, .60f * a, 4);
        if (!credit.empty())
            text(KEY, W - 40, 40, credit, WHITE, in * .55f, 2);
        halo = .45f;
        // the Ride page: the modes in even rows, the chosen one large with what it is for. Lessons and the tour are reached from the
        // front page, and their own name is the heading
        const bool sub = menu.play >= PLAY_LESSONS;
        heading(x, 90, !sub ? "Ride" : menu.play < NPLAY ? PLAY_NAMES[menu.play] : "World Tour", in, loud::YELLOW, 80);
        if (sub)
            text(MED, x, 132, menu.play < NPLAY ? PLAY_NOTES[menu.play] : "Eight events, one table. Beat the same five rivals", ICE, in);
        float y = 108;
        for (int k = 0; !sub && k <= PLAY_LESSONS; k++) { // Mad Racing has a row of its own under Race
            const bool wild = k == PLAY_RACE + 1;
            const int i = k <= PLAY_RACE ? k : k - 1;
            const bool sel = i == menu.play && (i != PLAY_RACE || wild == menu.mad), can = menu.can[i];
            const char* const name = wild ? "Mad Racing" : PLAY_NAMES[i];
            const char* const note = wild ? "Race with parcels, weapons and boost arrows. Anything goes" : PLAY_NOTES[i];
            const float h = sel ? 94.f : 40.f; // nine rows, clear of the mountain's name below
            const F4 r = {x - 14, y, sel ? 560.f : 340.f, h};
            const bool lit = can && !sel && !pad && over(r);
            if (sel) {
                selRow({x - 14, y + 6, mx(560.f, wid(MED, note) + 36), h - 10}, in);
                const float nw = shout(x, y + 51, 60, name, WHITE, in * (can ? 1.f : .5f));
                cap(cap(x + nw + 20, y + 44, "↑", in, INK), y + 44, "↓", in, INK);
                text(MED, x + 2, y + 77, note, INK, in);
                if (wild && can && madArt)
                    madArt(mx(x + 578, x + wid(MED, note) + 62), y + 24, in);
                else if (i == PLAY_RACE && can) // whose race it is on this mountain: their banner beside the card
                    ad(mx(x + 578, x + wid(MED, note) + 62), y + 24, 416, 52, AD_RACE + titleSponsor(CO.id), in);
            } else
                shout(x, y + 31, lit ? 40.f : 36.f, name, lit ? loud::CYAN : WHITE, in * (!can ? .3f : lit ? 1.f : .9f));
            if (can && a > .5f)
                hot.push_back({r, wild ? A_MAD : (Act)(A_PLAY0 + i)});
            y += h;
        }
        if (tour && !menu.tour.empty()) { // the whole tour, ridden and to come
            const float tw = 440, tx = W - 72 - tw;
            float ty = 214;
            panel(tx - 18, ty - 40, tw + 36, 40 + 34 * (float)menu.tour.size() + (menu.tourBest.empty() ? 4 : 40), in, loud::CYAN);
            label(tx, ty - 13, "THE EIGHT EVENTS", in);
            for (auto& r : menu.tour) {
                ty += 34;
                if (r.me)
                    plate(tx - 8, ty - 22, tw + 16, 31, loud::VIOLET, in * .9f, .1f, 0, .5f, .5f, 0, false);
                text(SMALL, tx, ty, r.place, ICE, in);
                text(SMALL, tx + 24, ty, fitted(SMALL, r.name, tw - 96), WHITE, in * (r.value.empty() && !r.me ? .6f : 1.f));
                text(SMALL, tx + tw, ty, r.value, r.me ? ICE : WHITE, in, 2);
            }
            if (!menu.tourBest.empty())
                text(SMALL, tx, ty + 34, menu.tourBest, ICE, in);
        }
        if (!tour && !goals.empty()) { // what there is to do on this one, before the start
            const float gw = 440, gx = W - 72 - gw, gy = 92;
            panel(gx - 18, gy - 28, gw + 36, 44 + 27 * (float)goals.size(), in * .9f, loud::LIME);
            label(gx, gy + 1, "ON THIS MOUNTAIN", in);
            text(KEY, gx + gw, gy, goalTally(), ICE, in, 2);
            goalList(gx, gy, gw, 27, in);
        }
        // the course, the day and the field
        y = 566;
        if (menu.play == PLAY_LESSONS) { // which lesson, in place of the mountain and the day
            const Lesson& l = LESSONS[std::clamp(menu.lesson, 0, NLESSON - 1)];
            int done = 0;
            for (int i = 0; i < NLESSON; i++)
                done += menu.lessonStars[i] > 0;
            char n[64];
            const float cw = shout(x, y + 16, 44, l.name, loud::YELLOW, in);
            float q = capButton(x + cw + 22, y + 11, "←", A_PREV, in);
            q = capButton(q, y + 11, "→", A_NEXT, in);
            snprintf(n, sizeof n, "%d of %d", menu.lesson + 1, (int)NLESSON);
            text(SMALL, q + 6, y + 11, n, WHITE, in * .85f);
            text(MED, x, y + 48, aimOf(menu.lesson, l.aim), WHITE, in * .95f);
            starRow(x + 10, y + 80, 10, menu.lessonStars[std::clamp(menu.lesson, 0, NLESSON - 1)], in);
            snprintf(n, sizeof n, done == NLESSON ? "All %d passed: the Instructor jacket is yours" : "%d of %d passed", done == NLESSON ? (int)NLESSON : done, (int)NLESSON);
            text(SMALL, x, y + 116, n, ICE, in);
        } else if (tour) {
            label(x, y, "WORLD TOUR", in);
            shout(x, y + 50, 46, menu.event, loud::YELLOW, in);
        } else {
            float cw = shout(x, y + 16, 52, COURSE, loud::YELLOW, in);
            if (mastered) {
                star(x + cw + 18, y + 6, 12, in);
                cw += 32;
            }
            if (courseNew) {
                cw += 16 + chip(x + cw + 16, y + 14, "NEW", loud::YELLOW, in, 26);
            }
            if (courses > 1) {
                char n[32];
                snprintf(n, sizeof n, "%d of %d", courseAt + 1, courses);
                float q = capButton(x + cw + 22, y + 11, "←", A_PREV, in);
                q = capButton(q, y + 11, "→", A_NEXT, in);
                text(SMALL, q + 6, y + 11, n, WHITE, in * .85f);
            }
            text(MED, x, y + 42, where, WHITE, in * .95f);
            float ry = y + 70;
            auto pick = [&](const std::string& v, const std::string& note, const char* key, Act act) {
                const float vw = wid(MED, v), nw = note.empty() ? 0 : wid(MED, note) + 14, kw = capWidth(key);
                const F4 r = {x - 14, ry - 24, 14 + kw + 14 + vw + nw + 14, 36};
                if (!pad && over(r))
                    quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
                cap(x, ry, key, in * .9f);
                const float q = x + mx(kw, ps ? 90.f : pad ? 34.f : 28.f) + 14;
                text(MED, q, ry + 1, v, WHITE, in);
                if (!note.empty())
                    text(MED, q + vw + 14, ry + 1, note, WHITE, in * .82f);
                if (a > .5f)
                    hot.push_back({{r.x, r.y, q + vw + nw + 14 - r.x, r.w}, act});
                ry += 32;
            };
            pick(menu.snow, menu.snowNote, !pad ? "C" : ps ? "Triangle" : "Y", A_SNOW);
            pick(menu.hour, menu.hourNote, !pad ? "B" : ps ? "L1" : "LB", A_HOUR);
            pick(menu.weather, menu.weatherNote, !pad ? "G" : ps ? "R2" : "RT", A_WEATHER);
            if (!menu.rivals.empty())
                pick(menu.rivals, "", !pad ? "V" : ps ? "Square" : "X", A_RIVALS);
            else if (!menu.goals.empty())
                text(MED, x, ry + 1, menu.goals, ICE, in);
        }
        // what there is to beat, over on the right
        const float rx = W - 72;
        if (!menu.best.empty() || !menu.goal.empty()) {
            float by = 776;
            if (!menu.goal.empty()) {
                shout(rx, by + 46, 34, menu.goal, loud::CYAN, in, 2);
                label(rx, by + 10, "NEXT MEDAL", in, 2, loud::NIGHT);
                by -= 92;
            }
            if (!menu.bestNote.empty()) {
                by -= 28;
                text(SMALL, rx, by + 82, menu.bestNote, ICE, in, 2);
            }
            if (!menu.best.empty()) {
                const float bw = shout(rx, by + 62, 68, menu.best, WHITE, in, 2);
                label(rx, by + 2, "PERSONAL BEST", in, 2);
                if (menu.medal > 0 && menu.medal < 4) {
                    medalDisc(rx - bw - 28, by + 40, 13, menu.medal, in);
                    text(SMALL, rx - bw - 50, by + 46, medalName(menu.medal), WHITE, in * .9f, 2);
                }
            }
        }
        halo = 0;
        const float bx = button(x, 748, tour ? "Ride event" : menu.play == PLAY_LESSONS ? "Start lesson" : "Start run", pad ? pad->jump : "Return", A_START, in);
        if (tour && menu.tourOver)
            text(SMALL, x, 650, "Start again from the first event", WHITE, in * .85f);
        { // the records, and what to wear
            float q = bx + 26;
            auto item = [&](const char* key, const std::string& label, Act act, const float* hud) {
                const float kw = capWidth(key), sw = hud ? 30.f : 0.f, w = kw + 8 + sw + wid(SMALL, label);
                const F4 r = {q - 8, 758, w + 16, 36};
                const bool h = !pad && over(r);
                if (h)
                    quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
                cap(q, 782, key, in * .9f);
                if (hud)
                    swatch(q + kw + 10, 766, 18, 20, hud, in);
                text(SMALL, q + kw + 8 + sw, 782, label, h ? WHITE : ICE, in);
                if (a > .5f)
                    hot.push_back({r, act});
                q += w + 30;
            };
            item(pad ? pad->frontflip : "Tab", "Records", A_BOOK, nullptr);
        }
        { // the way back, and into the settings
            float q = x;
            auto item = [&](const char* key, const char* label, Act act) {
                const float w = capWidth(key);
                const F4 r = {q - 6, 834, w + wid(MED, label) + 26, 36};
                const bool h = !pad && over(r);
                if (h)
                    quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
                cap(q, 858, key, in * .9f);
                text(MED, q + w + 8, 858, label, h ? WHITE : ICE, in);
                if (a > .5f)
                    hot.push_back({r, act});
                q += r.z + 18;
            };
            item(pad ? pad->back : "Esc", "Main menu", A_FRONT);
            item(pad ? pad->view : "O", "Options", A_OPTIONS);
        }
    }
    const char* trig(bool brake) const { return brake != (opt->swapTriggers != 0) ? pad->brake : pad->tuck; }
    void frameRate(double fps, int w, int h) {
        char label[64];
        if (fps > 0)
            snprintf(label, sizeof label, "%.1f fps   ·   %d × %d", fps, w, h);
        else
            snprintf(label, sizeof label, "Measuring fps");
        float width = wid(SMALL, label) + 32;
        const float y = 848; // bottom left, clear of all the riding read-outs
        quad(50, y, width, 36, INK, .8f, 0, 8);
        text(SMALL, 66, y + 24, label, WHITE, 1);
    }
    static const char* ordinal(int n) { return n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"; }
    // which foot leads, and what the other one pays: a board seen from above with the leading foot lit
    void stanceBadge(const Sim& s, float x1, float y, float a) {
        const bool sw = s.switched();
        const char* name = s.goofy != sw ? "GOOFY" : "REGULAR";
        char pay[16] = "";
        if (sw)
            snprintf(pay, sizeof pay, "×%.1f", Sim::SWITCH_PAYS);
        const float nw = wid(MED, name), pw = sw ? wid(MED, pay) + 12 : 0, w = 62 + 14 + nw + pw;
        const Col c = sw ? WARM : WHITE;
        quad(x1 - w - 16, y - 24, w + 32, 35, INK, a * .74f, 0, 17.5f);
        const float x = x1 - w, cy = y - 6.5f, turn = std::cos(s.stanceTurn); // the feet change places as the board comes round
        quad(x, cy - 7, 62, 14, c, a * .28f, 0, 7);
        quad(x, cy - 7, 62, 14, c, a * .9f, 5, 7, 1.6f);
        const float lead = 13 * turn * (s.goofy != sw ? -1.f : 1.f);
        quad(x + 31 + lead - 5, cy - 5, 10, 10, sw ? WARM : ICE, a, 0, 5);
        quad(x + 31 - lead - 3.5f, cy - 3.5f, 7, 7, WHITE, a * .5f, 0, 3.5f);
        text(MED, x + 76, y, name, c, a);
        if (sw)
            text(MED, x1, y, pay, WARM, a, 2);
    }
    bool specialList = false; // on the pause screen: the list in place of the controls
    void specials(float c, float a) {
        float r = 136;
        label(c, r, "SPECIAL TRICKS", a);
        r += 34;
        text(SMALL, c, r, "Fill the meter with landed tricks, close calls and shoves. Different tricks fill it fastest.", WHITE, a * .85f);
        r += 26;
        text(SMALL, c, r, "While the Aurora is up: hold the grab in the air, point, and tap a flip button.", WHITE, a * .85f);
        r += 44;
        const std::string back = pad ? std::string(pad->backflip) : opt->key(B_BACKFLIP), front = pad ? std::string(pad->frontflip) : opt->key(B_FRONTFLIP);
        static const char* const DIR[5] = {"No direction", "Left", "Right", "Forward", "Back"};
        for (int i = 0; i < NSPECIAL; i++) {
            text(SMALL, c, r, DIR[i / 2], WHITE, a * .8f);
            cap(c + 130, r, i & 1 ? front : back, a * .9f);
            const bool had = book.tot.specials >> i & 1u;
            text(MED, c + 250, r, SPECIALS[i].name, had ? ICE : WHITE, a);
            r += 36;
        }
        r += 14;
        auto more = [&](const std::string& how, const std::string& what) {
            text(SMALL, c, r, how, WHITE, a * .8f);
            text(SMALL, c + 250, r, what, WHITE, a * .95f);
            r += 28;
        };
        more("On a rail, tap " + back, specialName(SP_TIGHTROPE));
        more("On a rail, tap " + front, specialName(SP_LAMPLIGHTER));
        more("In a press, tap a flip button", specialName(SP_WHIRLPOOL));
        more("Off a pipe's lip, " + (pad ? std::string(pad == &playstation ? "Square" : "X") : opt->key(B_STANCE)), std::string(specialName(SP_LIPSTAND)) + ", at any time");
        text(SMALL, c, r + 8, "Let go of the grab in good time: land in the middle of one and you fall.", WHITE, a * .85f);
    }
    std::string speed(float ms) const { return std::to_string((int)std::lround(ms * (opt->mph ? 2.236936f : 3.6f))); }
    void gapPill(float x, float y, int s, const std::string& t, Col c, float a, const char* tail = nullptr) { // a time gap on its own dark ground
        const float w = wid(s, t), tw = tail ? wid(SMALL, tail) + 12 : 0, h = s == HUD ? 46.f : 32.f;
        plate(x - 14, y - h * .74f, w + tw + 28, h, loud::NIGHT, a * .82f, .2f, 0, 0, .5f, 2);
        text(s, x, y, t, c, a);
        if (tail)
            text(SMALL, x + w + 12, y - 2, tail, WHITE, a * .9f);
    }
    // the HUD at the player's size: the same drawing, in units that much larger
    void hud(const Sim& s, const Field& fd, const Ghost* gh, float a, const Cam& cam, bool marked) {
        const float hs = built, wk = k, wW = W, wx = mx0, wy = my0;
        const size_t first = hot.size();
        k *= hs;
        W /= hs;
        H = 900 / hs;
        mx0 /= hs;
        my0 /= hs;
        so = hs == 1 ? 0 : NSTYLE;
        hudMarks(s, fd, gh, a, cam, marked);
        k = wk, W = wW, H = 900, mx0 = wx, my0 = wy, so = 0;
        for (size_t i = first; i < hot.size(); i++)
            hot[i].first = {hot[i].first.x * hs, hot[i].first.y * hs, hot[i].first.z * hs, hot[i].first.w * hs};
    }
    static const char* fallLine(const std::string& why) { // one thing to do differently
        if (why == "Under-rotated")
            return "Start a flip right at the lip, and only when there is air to finish it";
        if (why == "Caught an edge")
            return "Let go of the turn before you land, so the board squares up";
        if (why == "Lost balance")
            return "Tap against the lean early, and hop off before the marker reaches the end";
        if (why == "Into the netting")
            return "Start the turn sooner, or brake before the bend";
        return nullptr;
    }
    void hudMarks(const Sim& s, const Field& fd, const Ghost* gh, float a, const Cam& cam, bool marked) {
        const bool minimal = opt->hudParts == 1;
        quad(0, 0, W, 170, INK, .34f * a, 2);
        const float m = 46;
        hudClock(s);
        boxes.clear();
        const bool race = s.play == PLAY_RACE, trial = s.play == PLAY_TRIAL, slalom = s.play == PLAY_SLALOM,
                   loose = s.play == PLAY_PRACTICE || s.play == PLAY_FREE, freeRide = s.play == PLAY_FREE,
                   checkpoint = s.play == PLAY_CHECKPOINT, knockout = s.play == PLAY_KNOCKOUT, pack = race || knockout;
        const int npole = (int)s.W->poles.size();
        halo = .42f;
        char b[128];
        if (s.clock < gapAt || s.phase == READY)
            gapAt = -9, gapWho = -2; // a restart
        const bool timed = s.play == PLAY_SCORE || pack;
        Shout big; // the figures: tall and leaning
        big.skew = .14f;
        Shout bigR = big;
        bigR.align = 2;
        { // the speed, top right, and under it the clock, the bottle and the stance
            const char* unit = opt->mph ? "mph" : "km/h";
            const float uw = chip(W - m, 84, unit, loud::PINK, a, 28, 2);
            const float fast = still() ? 0.f : ss(22, 36, s.spd);
            const float shk = s.boosting && !still() ? std::sin((float)s.time * 61) * 2.5f : 0.f;
            const float nw = shout(W - m - uw - 16 + shk, 92, 100 + 6 * fast, speed(s.spd), s.boosting ? loud::YELLOW : WHITE, a, bigR);
            box("speed", W - m - uw - 16 - nw - 6, 18, nw + uw + 22, 84);
            float ry = 108;
            focusSpot = {W - m - 318, (timed ? 156.f : 108.f) + 26, 27, 0};
            if (s.deep && s.play != PLAY_LESSONS)
                focusDial(focusSpot.x, focusSpot.y, focusSpot.z, s.focusOn ? s.focusShare() : 1 - s.focusCool / Sim::FOCUS_COOL,
                          s.focusOn ? DIAL_ON : s.focusCool > 0 ? DIAL_FILLING : DIAL_READY, a);
            if (timed) {
                const float cw = shout(W - m, ry + 34, 46, clockS(s.clock), WHITE, a, bigR);
                box("clock", W - m - cw - 4, ry, cw + 4, 38);
                ry += 48;
            }
            if (s.boost > 0 || (s.deep && s.contest())) {
                nitro(s, W - m, ry + 8, a);
                ry += 80;
            }
            if (s.deep && (!minimal || s.switched()))
                stanceBadge(s, W - m, ry + 34, a);
            itemSpot = {W - m - 80, ry + 58, 80, 80};
        }
        // the top middle, stacked: GLOW, FROST, the checkpoint clock, then whatever there is to say
        float top = 34; // clear of the run's progress line
        if (s.deep && (!minimal || s.lit()) && !s.out && s.phase != READY)
            top = glowLetters(s, W * .5f, top, a);
        if (!s.out && s.phase != READY)
            frostLetters(s, m, checkpoint && s.give ? 296.f : 196.f, a, minimal); // under the score, and under the checkpoint's clock
        if (race) {
            snprintf(b, sizeof b, "%d", fd.place);
            float x = m + shout(m, 92, 108, b, fd.place == 1 ? loud::YELLOW : WHITE, a, big);
            x += shout(x + 6, 56, 44, ordinal(fd.place), loud::CYAN, a, big) + 16;
            snprintf(b, sizeof b, "of %d", (int)fd.r.size() + 1);
            x += chip(x, 90, b, loud::PINK, a, 26);
            box("score", m - 6, 18, x - m + 8, 80);
            // the rider to catch, or when in front the one coming
            const Rival* who = nullptr;
            bool ahead = false;
            for (auto& q : fd.r)
                if ((q.finish >= 0 || q.s.p.z > s.p.z) && (!who || q.s.p.z < who->s.p.z))
                    who = &q, ahead = true;
            if (!who)
                for (auto& q : fd.r)
                    if (!who || q.s.p.z > who->s.p.z)
                        who = &q;
            if (who && !fd.holding() && s.phase == RIDE) {
                if (who->who != gapWho || s.clock - gapAt >= .4f) {
                    gapWho = who->who;
                    gapAt = s.clock;
                    gapShown = !ahead ? (s.W->along(s.p.z) - s.W->along(who->s.p.z)) / mx(8.f, who->s.spd)
                               : who->finish >= 0 ? mx(0, s.clock + mx(0, s.W->along(Z_FINISH) - s.W->along(s.p.z)) / mx(8.f, s.spd) - who->finish)
                                                  : (s.W->along(who->s.p.z) - s.W->along(s.p.z)) / mx(8.f, s.spd);
                }
                const float* h = PEOPLE[who->who].hud;
                quad(m, 124, 12, 12, Col{h[0], h[1], h[2]}, a, 0, 6); // clear below "of 6"
                float q = m + 20 + text(MED, m + 20, 136, PEOPLE[who->who].name, WHITE, a);
                snprintf(b, sizeof b, "%.1f s %s", gapShown, ahead ? "ahead" : "behind");
                gapPill(q + 22, 136, MED, b, WHITE, a);
            }
        } else if (knockout) { // place among those still in, and how long before the next one goes
            const int in = fd.alive(s), left = fd.gatesToCut(s);
            const bool last = left && fd.place >= in && !fd.holding() && s.phase == RIDE && s.clock > 3;
            const Col red = {1.f, .24f, .18f};
            snprintf(b, sizeof b, "%d / %d", fd.place, in);
            const float pw_ = shout(m, 88, shoutFit(92, b, W * .25f), b, last ? loud::RED : WHITE, a, big);
            box("score", m - 6, 20, pw_ + 10, 76);
            if (!left)
                snprintf(b, sizeof b, "First to the line wins");
            else if (left == 1)
                snprintf(b, sizeof b, "Knockout at the next gate");
            else
                snprintf(b, sizeof b, "Knockout in %d gates", left);
            chip(m - 4, 126, b, left == 1 ? loud::ORANGE : loud::NIGHT, a, 30);
            if (last) {
                const float beat = opt->calm ? 1.f : .65f + .35f * std::sin((float)s.time * 9);
                shout(W * .5f, 290, 50 + 5 * beat, "LAST PLACE!", loud::RED, a, 1);
            }
            if (left && !fd.holding() && s.phase == RIDE) { // the gate that will take someone, named where it stands
                const Gate& g = s.W->gates[fd.cuts[(size_t)fd.cut]];
                const V3 d = v3(g.x, g.y + 3.4f, g.z) - cam.p;
                const float f = dot(d, cam.f);
                if (f > 6 && f < 260) {
                    const float gx = W * .5f * (1 + dot(d, cam.r) / (f * cam.tanH)), gy = H * .5f - W * .5f * dot(d, cam.u) / (f * cam.tanH);
                    const float tw = wid(KEY, "KNOCKOUT") + 18;
                    if (gx > tw && gx < W - tw && gy > 190 && gy < H - 60) {
                        chip(gx, gy, "KNOCKOUT", loud::RED, a, 24, 1);
                    }
                }
            }
        } else if (trial) {
            const float cw_ = shout(m, 92, shoutFit(96, clockS(s.clock), W * .25f), clockS(s.clock), WHITE, a, big);
            box("score", m - 6, 20, cw_ + 10, 78);
            float g = 0;
            if (gh && s.phase == RIDE && gh->gap(s, g)) {
                if (s.clock - gapAt >= .5f) {
                    gapShown = g;
                    gapAt = s.clock;
                }
                snprintf(b, sizeof b, "%+.2f", gapShown);
                gapPill(m, 126, HUD, b, gapShown <= 0 ? MINT : WARM, a, "to your best");
            } else if (!gh || gh->best.empty())
                text(SMALL, m, 110, "Set a time to race your ghost", WHITE, a * .85f);
        } else if (slalom) {
            float x = m + shout(m, 92, shoutFit(96, clockS(s.clock), W * .25f), clockS(s.clock), WHITE, a, big);
            box("score", m - 6, 20, x - m + 10, 78);
            if (s.penalty > 0) {
                snprintf(b, sizeof b, "+%d s", (int)std::lround(s.penalty));
                gapPill(x + 26, 78, HUD, b, WARM, a);
            }
            snprintf(b, sizeof b, "Gate %d of %d", std::min(npole, s.nextPole + 1), npole);
            x = m + text(MED, m, 111, b, WHITE, a) + 18;
            if (s.missed) {
                snprintf(b, sizeof b, "%d missed", s.missed);
                gapPill(x + 8, 111, MED, b, WARM, a);
            }
        } else if (loose) { // no result to keep: only the spot to ride again
            const std::string mk = !pad ? opt->key(B_MARK) : pad == &playstation ? "Triangle" : "Y";
            const std::string rt = !pad ? opt->key(B_RETURN) : pad->view;
            auto spot = [&](float x, const std::string& key, const char* label, Act act, float q) {
                const float w = capWidth(key);
                const float end = x + w + 8 + text(SMALL, x + w + 8, 70, label, WHITE, q);
                cap(x, 70, key, q);
                                    hot.push_back({{x - 6, 46, end - x + 12, 36}, act});
                return end;
            };
            const float x = spot(m, mk, "Mark this spot", A_MARK, a) + 28;
            spot(x, rt, marked ? "Back to the mark" : "Back on the line", A_RETURN, a);
        } else if (s.play == PLAY_LESSONS) { // lessonHud has the left of the screen
        } else {
            if (s.score != hm.score)
                hm.score = s.score, hm.scoreAt = (float)s.time;
            const float since = (float)s.time - hm.scoreAt, pop = still() || since > .3f ? 0.f : 1 - since / .3f;
            const std::string pts = Sim::commas(s.score);
            const float sz = shoutFit(96, pts, W * .25f);
            const float sw_ = shout(m, 90, sz * (1 + .12f * pop), pts, pop > 0 ? mixCol(WHITE, loud::YELLOW, pop) : WHITE, a, big);
            box("score", m - 6, 20, sw_ + 10, 76);
            float x = m;
            if (s.mult() > 1) {
                snprintf(b, sizeof b, "×%.1f", s.mult());
                x += chip(x - 2, 134, b, loud::LIME, a, 34) + 10;
            }
            if (CO.wild())
                snprintf(b, sizeof b, s.tricks == 1 ? "%d trick   %.1f km ridden" : "%d tricks   %.1f km ridden", s.tricks, s.offPiste / 1000);
            else if (CO.open)
                snprintf(b, sizeof b, s.tricks == 1 ? "%d trick   %.1f km off piste" : "%d tricks   %.1f km off piste", s.tricks, s.offPiste / 1000);
            else if (s.racing())
                snprintf(b, sizeof b, "%d of %d gates", s.gatesHit, NGATE);
            else
                snprintf(b, sizeof b, s.tricks == 1 ? "%d trick" : "%d tricks", s.tricks);
            chip(x - 2, 134, b, loud::NIGHT, a, 34);
        }
        if (checkpoint && s.give) { // the clock that matters, in its own place under the score: big, red and beating when nearly gone
            const bool low = s.left < 5;
            snprintf(b, sizeof b, "%.1f", s.left);
            const float beat = low && !opt->calm && s.phase == RIDE ? 1 + .12f * std::fabs(std::sin(s.left * PI)) : 1.f;
            const float tw = shoutWide(92, b);
            chip(m - 2, 178, "Time left", low ? loud::RED : loud::CYAN, a, 28);
            shout(m, 268, 92 * beat, b, low ? loud::RED : WHITE, a, 0);
            box("countdown", m - 4, 194, tw + 8, 82);
            if (s.gainT < 1.2f && s.gain > 0) {
                snprintf(b, sizeof b, "+%.1f", s.gain);
                const float q = a * (1 - ss(.8f, 1.2f, s.gainT));
                chip(m + tw + 22, 254 - 14 * ss(0, .2f, s.gainT), b, loud::LIME, q, 40);
            }
        }
        // the special tricks' hint, while the Aurora is up
        if (s.deep && s.lit() && !s.out && s.phase == RIDE && opt->hudParts != 1 && (float)s.time - hm.litAt >= 2 && (s.air || s.grind >= 0 || s.pressDir || s.sp >= 0)) {
            const int on = s.sp >= 0 ? s.sp : s.grind >= 0 && s.railSp >= 0 ? SP_TIGHTROPE + s.railSp : !s.air && s.pressDir && s.butterT >= 0 ? SP_WHIRLPOOL : -1; // being done now
            const std::string hint = on >= 0 ? specialName(on) : s.grind >= 0 ? "Special grind" : s.pressDir ? "Special butter" : "Hold the grab, and tap";
            const bool keys = on < 0 && (s.air || s.grind >= 0 || s.pressDir);
            const std::string back = pad ? std::string(pad->backflip) : opt->key(B_BACKFLIP), front = pad ? std::string(pad->frontflip) : opt->key(B_FRONTFLIP);
            const float tw = wid(SMALL, hint), kw = keys ? mx(28.f, wid(KEY, back) + 16) + mx(28.f, wid(KEY, front) + 16) + 18 : 0, hw = tw + kw;
            plate(W * .5f - hw * .5f - 14, top + 2, hw + 28, 34, loud::NIGHT, a * .85f, .2f, 0, 0, .5f, 2);
            const float q = W * .5f - hw * .5f;
            text(SMALL, q, top + 24, hint, WHITE, a);
            if (keys)
                cap(cap(q + tw + 10, top + 25, back, a), top + 25, front, a);
            top += 44;
        }
        const float said = mx(150.f, top + 6); // where callouts go: under all of that
        if (!minimal && !target.empty() && (s.play == PLAY_SCORE || trial || slalom))
        {
            const float ty = trial ? 178.f : 176.f;
            const Col medal = !target.compare(0, 4, "Gold") ? MEDAL_COL[1] : !target.compare(0, 6, "Silver") ? MEDAL_COL[2] : MEDAL_COL[3];
            chip(m - 2, ty, target, medal, a * (targetPassed ? .55f : 1.f), 32);
        }
        // what there is to do here, for a few seconds as you drop in
        if (!minimal && !goals.empty() && s.phase == RIDE && s.clock < 1) { // gone as soon as he is away
            const float q = a * (1 - ss(.25f, 1.f, s.clock));
            float gy = 292;
            panel(m - 16, gy - 26, 432, 44 + 27 * (float)goals.size(), q * .9f, loud::LIME);
            text(KEY, m, gy, "ON THIS MOUNTAIN", loud::LIME, q, 0, 1.6f);
            goalList(m, gy, 400, 27, q);
        }
        if (newsAge < 3.2f && !news.empty()) {
            const float t = newsAge, c = a * ss(0, .12f, t) * (1 - ss(2.7f, 3.2f, t)), ny = said + 62;
            // on a narrow screen (4:3 is 1200 wide here) the centre would put the toast over "On this mountain", whose counts end at x 468:
            // so its centre moves right until its left edge clears that
            const float tw = wid(MED, news), bw = mx(tw, 180.f) + 60, cx = mx(W * .5f, 484.f + bw * .5f);
            if (newsUnder == "Goal done") { // the bigger one
                stamp(cx, ny + 8, "GOAL DONE!", loud::YELLOW, c, t, 36, -.08f);
                pill(cx, ny + 46, news, "", WHITE, ICE, c);
            } else
                pill(cx, ny, news, newsUnder, WHITE, ICE, c);
        }
        const float ph = H * .34f, px = W - 18, py = H * .40f, whole = sat(s.W->along(s.p.z) / s.W->along(Z_FINISH)),
                    f = CO.stages > 1 ? ((float)CO.stage - 1 + whole) / (float)CO.stages : whole;
        if (!minimal && s.play != PLAY_LESSONS) { // down the right hand edge, clear of everything: the start at the top
            plate(px - 9, py - 10, 18, ph + 20, loud::NIGHT, a * .75f, .02f, 0, 0, .3f, 0);
            quad(px - 2.5f, py, 5, ph, WHITE, a * .30f, 0, 2.5f);
            quad(px - 2.5f, py, 5, ph * f, loud::LIME, a * .95f, 0, 2.5f);
            box("progress", px - 9, py - 10, 18, ph + 20);
            auto tick = [&](float at, float wide, Col c, float al) { quad(px - wide * .5f, py + ph * at - 1.5f, wide, 3, c, al, 0); };
            if (slalom)
                for (int i = 0; i < npole; i++)
                    tick(sat(s.W->along(s.W->poles[(size_t)i].z) / s.W->along(Z_FINISH)), 12, i < s.nextPole ? ICE : WHITE, a * (i < s.nextPole ? .9f : .5f));
            else if (knockout)
                for (size_t i = (size_t)fd.cut; i < fd.cuts.size(); i++) // the gates still to take someone
                    tick(s.W->along(s.W->gates[fd.cuts[i]].z) / s.W->along(Z_FINISH), 14, (int)i == fd.cut ? WARM : WHITE, a * ((int)i == fd.cut ? 1.f : .45f));
            else if (CO.stages > 1)
                for (int i = 1; i < CO.stages; i++) // the joins
                    tick((float)i / (float)CO.stages, 14, i < CO.stage ? ICE : WHITE, a * (i < CO.stage ? .9f : .5f));
            else if (!race && !freeRide)
                for (int i = 0; i < NGATE; i++)
                    tick(s.W->along(GATES[i].z) / s.W->along(Z_FINISH), 10, i < s.nextGate ? ICE : WHITE, a * (i < s.nextGate ? .9f : .5f));
            if (pack)
                for (auto& q : fd.r) {
                    if (q.out)
                        continue;
                    const float* h = PEOPLE[q.who].hud;
                    const float cy = py + ph * sat(s.W->along(q.s.p.z) / s.W->along(Z_FINISH));
                    quad(px - 6, cy - 6, 12, 12, INK, a * .7f, 0, 6);
                    quad(px - 4.5f, cy - 4.5f, 9, 9, Col{h[0], h[1], h[2]}, a, 0, 4.5f);
                }
            quad(px - 7.5f, py + ph * f - 7.5f, 15, 15, INK, a * .7f, 0, 7.5f);
            quad(px - 6, py + ph * f - 6, 12, 12, WHITE, a, 0, 6);
        }
        for (int i = 0; i < NDROP; i++) {
            float dz = s.p.z - DROPS[i].z, q = minimal ? 0 : a * ss(-75, -50, dz) * (1 - ss(20, 42, dz));
            if (q > .01f)
                shout(W * .5f, said + 30, 40, dropName(i), loud::CYAN, q, 1);
        } // each named drop, as you come to it
        if (placeA > .01f && !place.empty()) {
            const float w = shoutWide(42, place), q = a * placeA;
            plate(W * .5f - w * .5f - 34, said + 2, 14, 30, placeCol, q, .3f, 0, 0, .4f, 2);
            shout(W * .5f, said + 30, 42, place, WHITE, q, 1);
        }
        // the start: a count, then away. It stands over the arch, whose banner names the race
        if (pack && fd.holding()) {
            const int n = std::max(1, std::min(3, (int)std::ceil(fd.count)));
            snprintf(b, sizeof b, "%d", n);
            const float fr = fd.count - std::floor(fd.count), drop = still() || fd.count > 3 ? 0.f : ss(.75f, 1.f, fr);
            static const Col C[3] = {loud::LIME, loud::ORANGE, loud::PINK};
            burst(W * .5f, 134, 92 + 80 * drop, C[n - 1], a * .7f, 16, fr);
            shout(W * .5f, 184 + 24 * drop, 144 * (1 + .5f * drop), b, WHITE, a, 1);
        } else if (pack && s.phase == RIDE && s.clock < .8f) {
            burst(W * .5f, said + 80, 100 + 160 * s.clock, loud::YELLOW, a * (1 - ss(.55f, .8f, s.clock)) * .8f, 20, .2f);
            shout(W * .5f, said + 122, 120, "GO!", loud::LIME, a * (1 - ss(.55f, .8f, s.clock)), 1);
        }
        halo = 0;
        const bool riding = s.phase == RIDE && s.tumbleT <= 0;
        std::string now; // the trick being done at this moment
        if (riding && s.air && s.big && s.airT > .28f &&
            (s.call.t > .7f || s.call.t > s.airT)) { // in flight: what the trick is worth calling so far
            int hv = (int)std::lround(std::fabs(s.spin) / PI),
                fv = s.flipN ? std::max(1, (int)std::lround(std::fabs(s.flip) / (2 * PI))) : 0;
            now = s.deep ? s.trickNow(hv, fv) : Sim::trickName(s.spin, hv, fv, s.flipDir > 0, s.grabT > .20f);
            if (now.empty())
                now = "Air";
        } else if (riding && s.grind >= 0)
            now = Sim::railName(s.W->rails[(size_t)s.grind].type, s.slide);
        const bool string = s.deep && !minimal && !s.out && s.phase == RIDE;
        float low = H - 80; // the head of what is at the foot of the screen
        if (s.deep && !s.out)
            comboFollow(s);
        if (string)
            low = comboBlock(s, now, a);
        if (riding && s.air && !now.empty() && s.airT > .28f) { // how long he has been up
            snprintf(b, sizeof b, "%.1f s", s.airT);
            const float q = a * ss(.28f, .40f, s.airT);
            if (string)
                chip(W * .5f, mx(said + 30, low - 18), std::string("Air ") + b, loud::CYAN, q, 22, 1);
            else
                pill(W * .5f, said, now, b, WHITE, ICE, q);
        } else if (s.call.t < 2.1f && s.call.a.size() > 5 && !s.call.a.compare(s.call.a.size() - 5, 5, " down")) { // small, by the trick line
            const float t = s.call.t, c = a * ss(0, .10f, t) * (1 - ss(1.7f, 2.1f, t));
            chip(W * .5f, low - (string && comboOn(s) ? 40.f : 30.f), s.call.b.empty() ? s.call.a : s.call.a + "  " + s.call.b, loud::ORANGE, c, 28, 1);
        } else if (s.call.t < 2.1f && !s.call.a.empty() && s.call.a.rfind("FROST", 0) != 0 && !(string && s.call.a == hm.lastName)) { // a trick is in the string already
            const float t = s.call.t, c = a * ss(0, .10f, t) * (1 - ss(1.7f, 2.1f, t));
            const float sz = shoutFit(37, s.call.a, mn(W * .5f, 600.f));
            const float in = still() ? 1.f : ss(0, .14f, t);
            const bool bad = s.call.tone == 2;
            const float lean = bad ? .05f : -.03f;
            Shout how;
            how.align = 1, how.angle = lean, how.skew = .08f;
            const float wide = shoutWide(sz, s.call.a);
            plate(W * .5f - wide * .5f - 24, said + 12, wide + 48, sz * .74f, bad ? loud::RED : loud::NIGHT, c * .72f, .2f, lean, 0, 1, 0, false);
            shout(W * .5f, said + 14 + sz * .68f, sz * (1 + .5f * (1 - in)), s.call.a, bad ? loud::YELLOW : s.call.tone == 1 ? loud::LIME : WHITE, c, how);
            box("call", W * .5f - wide * .5f - 24, said + 12, wide + 48, sz * .74f);
            if (!s.call.b.empty())
                chip(W * .5f, said + 36 + sz * .74f, s.call.b, bad ? loud::ORANGE : loud::PINK, c, 22, 1);
        }
        if (riding && !s.air && s.load > .04f) {
            const float lw = 150, x0 = (W - lw) * .5f, y0 = mn(H - 90, low - 18);
            plate(x0 - 5, y0, lw + 10, 16, loud::NIGHT, a * .85f, .4f, 0, 0, 0, 0, false);
            plate(x0, y0 + 4, mx(6, lw * s.load), 8, s.load > .98f ? loud::LIME : WHITE, a, .4f, 0, 0, 0, 0, false);
        } // the crouch filling up
        if (riding && s.grind >= 0) { // balance: keep the marker off the ends
            const float w = 360, x0 = (W - w) * .5f, y0 = mn(H - 120, low - 34), k_ = std::fabs(s.bal), hot = ss(.45f, .85f, k_);
            if (!string) {
                snprintf(b, sizeof b, "+%s", Sim::commas(std::lround((120 + s.grindPts) * s.mult() / 10) * 10).c_str());
                pill(W * .5f, said, now, b, WHITE, ICE, a);
            }
            plate(x0 - 18, y0 - 15, w + 36, 38, loud::NIGHT, a * .9f, .3f, 0, 0, .6f, 0);
            plate(x0, y0 - 3, w, 14, loud::UNLIT, a, .3f, 0, 0, 0, 0, false);
            plate(x0 + w * .28f, y0 - 3, w * .44f, 14, loud::LIME, a * .9f, .3f, 0, 0, 0, 0, false);
            plate(x0, y0 - 3, w * .12f, 14, loud::RED, a, .3f, 0, 0, 0, 0, false);
            plate(x0 + w * .88f, y0 - 3, w * .12f, 14, loud::RED, a, .3f, 0, 0, 0, 0, false);
            const float mx_ = W * .5f + mx(-1, mn(1, s.bal)) * w * .5f, r = 17 + 6 * hot;
            burst(mx_, y0 + 4, r + 5, INK, a, 8, s.bal);
            burst(mx_, y0 + 4, r, hot > .5f ? loud::ORANGE : loud::YELLOW, a, 8, s.bal);
            quad(mx_ - 5, y0 - 1, 10, 10, WHITE, a, 0, 5);
        }
        float lat = 0;
        bool off = false;
        const bool toPole = slalom && s.nextPole < npole, toGate = !slalom && !freeRide && !CO.open && s.racing() && s.nextGate < NGATE;
        if (riding && s.grind < 0 && (toPole || toGate)) { // the next gate, pointed to only when it has left the picture
            const Gate& rightGate = toPole ? s.W->poles[(size_t)s.nextPole] : s.W->gates[s.nextGate];
            const Gate& g = !toPole && s.nextGate == FORK_GATE &&
                                    std::fabs(s.p.x - s.W->alternate.x) < std::fabs(s.p.x - rightGate.x)
                                ? s.W->alternate
                                : rightGate;
            V3 d = v3(g.x, g.y + 1.2f, g.z) - cam.p, e = v3(g.x, s.p.y, g.z) - s.p;
            float f = dot(d, cam.f), l = dot(d, cam.r);
            lat = dot(e, rightOf(s.dir));
            off = f < .5f || std::fabs(l) > f * cam.tanH * .95f;
            if (off)
                side = l < 0 ? -1 : 1;
            ptr += ((off ? 1.f : 0.f) - ptr) * .2f;
            if (opt->gateArrow && !off && ptr <= .02f) { // asked for: the way and the distance, gate in view or not
                const float side_ = f > 1 ? l / (f * cam.tanH) : 0;
                const char* arrow = side_ < -.22f ? "←" : side_ > .22f ? "→" : "↑";
                snprintf(b, sizeof b, "%s  Gate  %d m", arrow, (int)std::lround(len(e)));
                pill(W * .5f, 190, b, "", ICE, ICE, a * .95f);
            }
            if (ptr > .02f) {
                snprintf(b, sizeof b, side < 0 ? "←  Gate  %d m" : "Gate  %d m  →", (int)std::lround(len(e)));
                float w = wid(MED, b) + 44;
                pill(side < 0 ? 40 + w * .5f : W - 48 - w * .5f, 430, b, "", ICE, ICE, a * ptr);
            }
        } else
            ptr = 0;
        if (riding && s.grind < 0 && (pack || s.play == PLAY_PRACTICE) && !fd.holding()) { // someone on your tail, out of sight
            const Rival* near = nullptr;
            float best = 25, side_ = 0;
            for (auto& q : fd.r) {
                const V3 e = q.s.p - s.p, v = q.s.p + UP * .9f - cam.p;
                const float d = len(e), depth = dot(v, cam.f), l = dot(v, cam.r);
                if (d < best && dot(e, headOf(s.dir)) < 4 && (depth < .5f || std::fabs(l) > depth * cam.tanH * .98f))
                    best = d, near = &q, side_ = dot(e, rightOf(s.dir));
            }
            if (near) {
                const float* c = PEOPLE[near->who].hud;
                const Col col = {c[0], c[1], c[2]};
                const float w = wid(MED, PEOPLE[near->who].name) + 58,
                            cx = W * .5f + mx(-1, mn(1, side_ / 8)) * mn(420, W * .3f);
                const float ny = mn(H - 148, low - 56);
                plate(cx - w * .5f, ny, w, 38, loud::NIGHT, a * .88f, .2f, 0, 0, .5f, 3);
                text(MED, cx - w * .5f + 18, ny + 26, "↓", col, a);
                text(MED, cx - w * .5f + 42, ny + 26, PEOPLE[near->who].name, col, a);
            }
        }
        const char* h = nullptr;
        auto K = [](const std::string& t) { return "\x01" + t + "\x02"; };
        const std::string steer = pad ? K("Left stick") : K(opt->key(B_LEFT)) + K(opt->key(B_RIGHT)), jump = K(pad ? pad->jump : opt->key(B_JUMP)),
                          tuck = K(pad ? trig(false) : opt->key(B_TUCK)), brake = K(pad ? trig(true) : opt->key(B_BRAKE)),
                          back = K(pad ? pad->backflip : opt->key(B_BACKFLIP)), front = K(pad ? pad->frontflip : opt->key(B_FRONTFLIP)),
                          spend = K(pad ? pad->back : opt->key(B_BOOST));
        const bool tips = opt->tips && !minimal && s.play != PLAY_LESSONS;
        // which tip has its moment. One is up at a time, long enough to be read, and counts as learned once it has been seen
        if (s.clock < tipFrom || s.phase == READY)
            tipNow = -1, tipFrom = 0;
        if (tipNow >= 0 && s.clock >= tipTo)
            tipNow = -1;
        // an open mountain has its own first ones, free ride too: there are no gates to carve through
        if (tips && s.phase == RIDE && (!freeRide || CO.open)) {
            const float k0 = KICKS.empty() ? 1e6f : KICKS[0].z, d0 = DROPS.empty() ? 1e6f : DROPS[0].z;
            auto offer = [&](Tip id, bool now, float secs) {
                if (now && !((learned >> id) & 1u) && (tipNow < 0 || s.clock - tipFrom > 3)) {
                    tipNow = id;
                    tipFrom = s.clock;
                    tipTo = s.clock + secs;
                }
            };
            offer(TIP_GRIND, riding && s.grind >= 0, 60);
            offer(TIP_PIPE, riding && s.clock < 1 && CO.mode == MODE_PIPE, 6);
            offer(TIP_BIGAIR, riding && s.clock < 1 && CO.mode == MODE_AIR, 6);
            offer(TIP_PARK, riding && s.clock < 1 && CO.mode == MODE_PARK && !s.W->rails.empty(), 6);
            offer(TIP_CHECKPOINT, checkpoint && s.clock < 1, 6);
            offer(TIP_KNOCKOUT, knockout && s.clock < 1, 6);
            offer(TIP_CARVE, s.clock < 1 && CO.mode == MODE_RACE && !CO.open, 5.5f);
            offer(TIP_OPEN, s.clock < 1 && CO.open, 6);
            offer(TIP_LOOK, CO.open && pad && riding && s.clock > 8 && s.clock < 40, 5);
            offer(TIP_SPOT, CO.open && loose && riding && s.clock > 15 && s.clock < 60, 5);
            offer(TIP_FORK, !slalom && FORK_GATE >= 0 && s.p.z > GATES[(size_t)FORK_GATE].z - 88 && s.p.z < GATES[(size_t)FORK_GATE].z - 10 && s.nextGate <= FORK_GATE, 3.5f);
            offer(TIP_JUMP, s.p.z > k0 - 60 && s.p.z < k0, 3.5f);
            offer(TIP_FLIP, s.p.z >= k0 && s.p.z < k0 + 96 && s.air && s.big && !s.flipN, 3.5f);
            offer(TIP_AIR, s.p.z > d0 - 62 && s.p.z < d0 + 42, 4);
            offer(TIP_GRAB, s.deep && riding && s.air && s.big && s.airT > .15f && s.grabT <= 0 && ((learned >> TIP_AIR) & 1u), 4.5f);
            offer(TIP_LINK, s.deep && riding && !s.air && s.landings > 0 && s.tricks > 0, 5);
            offer(TIP_TORCH, CO.light >= 2 && riding && s.clock > 9 && s.clock < 40, 5);
            offer(TIP_BOOST, pack && s.boost > 0 && s.clock > 5.6f, 4.5f);
            offer(TIP_ITEM, !itemHeld.empty() && riding, 5);
            offer(TIP_FOCUS, s.deep && riding && s.clock > 13 && s.focusCool <= 0 && !s.focusOn, 4.5f);
            offer(TIP_TRACK, !song.empty() && riding && s.clock > 24 && s.clock < 70, 4.5f);
        }
        if (tipNow == TIP_GRIND && s.grind < 0)
            tipNow = -1;
        const char* fall = opt->tips && s.phase == RIDE && s.tumbleT > 0 ? fallLine(s.call.a) : nullptr;
        if (fall)
            h = fall;
        else if (s.offLine && riding && !slalom && !freeRide)
            h = CO.open   ? "The edge of the mountain is close. Turn back in."
                : lat < 0 ? "Off the line. Steer left, back to the gates."
                          : "Off the line. Steer right, back to the gates.";
        else if (tips && tipNow >= 0 && s.phase == RIDE) {
            b[0] = 0;
            switch (tipNow) {
            case TIP_CARVE:
                snprintf(b, sizeof b, slalom ? "%s pass between each pair of poles    %s tuck for speed    %s brake"
                                             : "%s carve through the blue gates    %s tuck for speed    %s brake",
                         steer.c_str(), tuck.c_str(), brake.c_str());
                break;
            case TIP_OPEN: snprintf(b, sizeof b, "Pick your own way down    %s turn    %s tuck for speed    %s brake", steer.c_str(), tuck.c_str(), brake.c_str()); break;
            case TIP_LOOK: snprintf(b, sizeof b, "%s to look around", K("Right stick").c_str()); break;
            case TIP_SPOT:
                snprintf(b, sizeof b, "%s marks a spot    %s goes back to it", K(!pad ? opt->key(B_MARK) : pad == &playstation ? "Triangle" : "Y").c_str(),
                         K(!pad ? opt->key(B_RETURN) : pad->view).c_str());
                break;
            case TIP_CHECKPOINT: snprintf(b, sizeof b, "Make every gate: each one buys time. Through the middle and landed tricks add a little"); break;
            case TIP_KNOCKOUT: snprintf(b, sizeof b, "Last through a knockout gate is out. %s tuck to get away", tuck.c_str()); break;
            case TIP_JUMP: snprintf(b, sizeof b, "Hold %s to crouch, let go at the blue line to jump", jump.c_str()); break;
            case TIP_FLIP: snprintf(b, sizeof b, "Tap %s to backflip, %s to frontflip", back.c_str(), front.c_str()); break;
            case TIP_AIR:
                snprintf(b, sizeof b, "In the air: %s or %s to flip, %s to spin, hold %s to grab",
                         back.c_str(), front.c_str(), steer.c_str(), jump.c_str());
                break;
            case TIP_GRIND:
                snprintf(b, sizeof b, "%s to balance, away from the red ends    Hold %s, then let go to hop off", steer.c_str(), jump.c_str());
                break;
            case TIP_PIPE: snprintf(b, sizeof b, "Turn up the wall and let the lip throw you. Spin, flip and grab in the air"); break;
            case TIP_BIGAIR:
                snprintf(b, sizeof b, "Tuck with %s. Hold %s, and let go at the lip. Each jump is bigger than the last", tuck.c_str(), jump.c_str());
                break;
            case TIP_PARK: snprintf(b, sizeof b, "Jump on to rails. Land with %s held, or turned sideways, to slide", brake.c_str()); break;
            case TIP_FORK: snprintf(b, sizeof b, "Gate %d     Gold left for air     ·     Blue right for speed", FORK_GATE + 1); break;
            case TIP_GRAB:
                snprintf(b, sizeof b, "Hold %s in the air to grab. Push %s or %s, or turn, as you reach for a different one", jump.c_str(), tuck.c_str(), brake.c_str());
                break;
            case TIP_LINK:
                snprintf(b, sizeof b, "Link tricks: hop straight into the next. On the snow, %s and %s together is a press", tuck.c_str(), brake.c_str());
                break;
            case TIP_TRACK: snprintf(b, sizeof b, "%s skips to the next song", K(pad ? "←" : opt->key(B_TRACK)).c_str()); break;
            case TIP_TORCH: snprintf(b, sizeof b, "%s turns your head torch on or off", K(pad ? "→" : opt->key(B_TORCH)).c_str()); break;
            case TIP_FOCUS: snprintf(b, sizeof b, "%s slows time: balance and landings come easier", pad ? "Press both sticks in: Focus" : (K(opt->key(B_FOCUS)) + " is Focus, and").c_str()); break;
            case TIP_ITEM:
                if (!itemHeld.empty())
                    snprintf(b, sizeof b, "%s: %s uses it. %s", itemHeld.c_str(), K(pad ? (pad == &playstation ? "Triangle" : "Y") : opt->key(B_ITEM)).c_str(), itemHow.c_str());
                break;
            case TIP_BOOST: snprintf(b, sizeof b, "Landed tricks push you on and fill the boost bar. Hold %s to spend it", spend.c_str()); break;
            }
            if (*b)
                h = b;
            if (h && a > .5f && s.clock - tipFrom > 1.2f)
                learned |= 1u << tipNow;
        }
        if ((!h || tipNow == TIP_LINK) && opt->tips && riding && !s.air && s.besideT < .35f && s.bargeT > Sim::BARGE_WAIT) {
            snprintf(b, sizeof b, "%s Shove", (s.beside < 0 ? back : front).c_str());
            h = b;
        }
        if (h && s.play != PLAY_LESSONS) // a lesson has its own prompt there
            tipBox(h, a);
    }
    // Kept out of the recorded picture. The MP4 pass uses an empty UI batch.
    void clipActions(float a, bool top = false) { // top: along the head of the pause screen, clear of its goal list
        if (a < .01f)
            return;
        if (pad) // replays stay off the controller, where a stray thumb used to start one
            return;
        float x = top ? W - 500 : 72;
        const float left = x;
        float y = top ? 34.f : 748.f;
        auto action = [&](const char* label, const char* key, Act act) {
            float width = wid(SMALL, label) + wid(KEY, key) + 54;
            if (x + width > W - 35 && x > left) {
                x = left;
                y += 50;
            }
            F4 box = {x, y, width, 42};
            quad(x, y, width, 42, INK, over(box) ? .95f * a : .72f * a, 0, 7);
            float right = cap(x + 10, y + 26, key, a);
            text(SMALL, right + 2, y + 27, label, WHITE, a);
            if (a > .5f)
                hot.push_back({box, act});
            x += width + 10;
        };
        action("Replay", "V", A_WATCH);
        action("Save 16:9", "E", A_SAVE);
        action("Save 9:16", "P", A_PORTRAIT);
    }
    void playing(const std::string& name, float time, float duration) {
        float a = ss(0, .3f, time) * (1 - ss(1.6f, 2.3f, time));
        if (a > 0) {
            quad(0, 0, W, 150, INK, .6f * a, 2);
            halo = .4f;
            text(KEY, 48, 51, "REPLAY", ICE, a, 0, 1.8f);
            text(MED, 48, 81, name, WHITE, a);
            halo = 0;
        }
        const char* key = pad ? pad->back : "Esc";
        float w = wid(KEY, key) + wid(SMALL, "Skip") + 48;
        const float x = W - w - 36;
        F4 skip = {x, 38, w, 40};
        float shown = mx(a, over(skip) ? 1.f : 0.f);
        quad(x, 38, w, 40, INK, .72f * shown, 0, 7);
        float right = cap(x + 9, 63, key, shown);
        text(SMALL, right + 1, 64, "Skip", WHITE, shown);
        hot.push_back({skip, A_SKIP});
        quad(0, 896, W * sat(time / duration), 4, ICE, .65f, 0, 0);
    }
    struct GoalLine {
        std::string text, count; // "3 of 5", or empty
        bool done;
    };
    std::vector<GoalLine> goals; // what there is to do here
    bool mastered = false;       // all of it done
    // something got further or a goal is done: below the trick call, so that neither hides the other
    std::string news, newsUnder;
    float newsAge = 9;
    void track(const std::string& title, const std::string& artist, float a, bool low) { // the song that has just come on
        const float x = W - 44, y = low ? 846.f : 84.f;
        halo = .4f;
        const float w = text(MED, x, y, title, WHITE, a, 2);
        if (!artist.empty())
            text(SMALL, x, y + 24, artist, ICE, a, 2);
        for (int i = 0; i < 3; i++) { // three little bars, for music
            const float h = 6 + 8 * u01(hashu((uint)i * 7u + (uint)title.size()));
            quad(x - w - 26 + i * 6, y - h, 4, h, ICE, a, 0, 1.5f);
        }
        halo = 0;
    }
    void lens(float a) { // photo mode
        quad(0, 800, W, 100, INK, .66f * a, 3);
        float q = 48;
        const float y = 862;
        auto lab = [&](std::initializer_list<const char*> ks, const char* t) {
            for (auto k_ : ks)
                q = cap(q, y, k_, a * .9f);
            q += text(SMALL, q + 2, y, t, WHITE, a * .95f) + 24;
        };
        if (pad) {
            lab({"Left stick"}, "Move");
            lab({"Right stick"}, "Look");
            lab({pad->brake, pad->tuck}, "Down, up");
            lab({pad->backflip, pad->frontflip}, "Zoom");
            lab({pad->jump}, "Save picture");
            lab({pad->back}, "Leave");
        } else {
            lab({"W", "A", "S", "D"}, "Move");
            lab({"Drag"}, "Look");
            lab({"Q", "E"}, "Down, up");
            lab({"Wheel"}, "Zoom");
            lab({"Z", "X"}, "Tilt");
            lab({"H"}, "Hide this");
            lab({"Return"}, "Save picture");
            lab({"Esc"}, "Leave");
        }
    }
    void pause(float a) {
        quad(0, 0, W, 900, INK, .74f * a, 0);
        const float x = 72;
        heading(x, 150, "Paused!", a, loud::YELLOW, 104);
        if (madRide)
            chip(x, 190, "MAD RACING", loud::PINK, a, 26);
        button(x, 192, "Resume", pad ? (focus == A_RESUME ? pad->jump : pad->menu) : "Esc", A_RESUME, a);
        float y = 304;
        auto row = [&](const std::string& t, const char* key, Act act) {
            F4 r = {x - 14, y - 29, 352, 42};
            const bool on = pad ? focus == act : over(r);
            if (on)
                selRow(r, a);
            text(MED, x, y, t, on ? INK : WHITE, a);
            if (!pad || focus == act)
                cap(x + 262, y - 1, pad ? pad->jump : key, a * .9f, on ? INK : WHITE);
            if (a > .5f)
                hot.push_back({r, act});
            y += 44;
        };
        row("Restart", opt->key(B_RESTART).c_str(), A_RESTART);
        row("Main menu", "Home", A_MENU);
        row("Options", "O", A_OPTIONS);
        row("Photo mode", opt->key(B_PHOTO).c_str(), A_PHOTO);
        row(specialList ? "Controls" : "Special tricks", "T", A_SPECIALS);
        row("Quit", "Alt+F4", A_QUIT);
        if (pad) {
            float q = cap(x, y + 22, "↑ ↓", a);
            q += text(SMALL, q, y + 22, "Choose", WHITE, a) + 18;
            q = cap(q, y + 22, pad->back, a);
            text(SMALL, q, y + 22, "Resume", WHITE, a);
        }
        if (!goals.empty()) { // what there is to do here
            float gy = y + (pad ? 62.f : 26.f);
            const float lw = label(x, gy, "ON THIS MOUNTAIN", a);
            if (mastered)
                star(x + lw + 16, gy - 8, 11, a);
            goalList(x, gy, 420, mn(27.f, (886 - gy) / (float)goals.size()), a);
        }
        if (CO.open && mapY >= 0 && !map.panels.empty()) { // the mountain itself: the controls are in the options
            const bool list = map.panels.size() < 2 && !map.panels[0].routes.empty();
            const float high = 700, w = mapWide(high), c = mx(list ? 740.f : 480.f, W - 72 - w);
            text(MED, c, 88, CO.stage ? CO.name + "   ·   stage " + std::to_string(CO.stage) + " of " + std::to_string(CO.stages) : CO.name, WHITE, a);
            mountain(c, 108, high, a, false);
            float ly = 140; // the runs by name, down the side of it
            for (size_t i = 0; list && i < map.panels[0].routes.size(); i++, ly += 34) {
                const RouteK& t = map.panels[0].routes[i];
                const float nw = wid(SMALL, t.name);
                quad(c - 40, ly - 13, 14, 14, gradeCol(t.grade), a, 0, 7);
                quad(c - 40, ly - 13, 14, 14, WHITE, a * .7f, 5, 7, 1.3f);
                text(SMALL, c - 52 - nw, ly, t.name, WHITE, a);
            }
            if (!finds.empty())
                text(SMALL, x, 868, finds, ICE, a);
            return;
        }
        const float c = mx(520, W * .46f);
        if (specialList)
            return specials(c, a);
        float r = 136;
        auto ctl = [&](std::initializer_list<std::string> ks, const std::string& t) {
            float q = c;
            for (auto& s : ks)
                q = cap(q, r, s, a * .9f);
            text(SMALL, c + 152, r, t, WHITE, a * .95f);
            r += pad ? 38 : 41;
        };
        label(c, r, "ON THE SNOW", a);
        r += 44;
        const std::string jump = pad ? pad->jump : opt->key(B_JUMP);
        if (pad)
            ctl({"Left stick"}, "Carve. Forward and back shift your weight.");
        else
            ctl({opt->key(B_LEFT), opt->key(B_RIGHT)}, opt->bind[B_LEFT][1] && opt->bind[B_RIGHT][1] ? "Carve. " + opt->key(B_LEFT, 1) + " and " + opt->key(B_RIGHT, 1) + " work too." : "Carve");
        ctl({pad ? std::string(trig(false)) : opt->key(B_TUCK)}, "Tuck for speed, at the cost of turning");
        ctl({pad ? std::string(trig(true)) : opt->key(B_BRAKE)}, "Brake, and turn tighter");
        ctl({jump}, "Hold to crouch, let go to jump");
        ctl({pad ? std::string(trig(false)) : opt->key(B_TUCK), pad ? std::string(trig(true)) : opt->key(B_BRAKE)}, pad ? "Both, or the stick held back: press on the tail." : "Both at once: press on the tail. Steer to butter round.");
        ctl({pad ? std::string(pad->back) : opt->key(B_BOOST)}, "Hold to spend boost. Landed tricks earn it");
        ctl({pad ? std::string(pad == &playstation ? "Square" : "X") : opt->key(B_STANCE)}, "Swap stance. Harder to ride, and tricks pay half as much again");
        ctl({pad ? std::string(pad->view) : opt->key(B_RETURN)}, "Back on the line, if you are lost or stuck");
        ctl({pad ? std::string(pad == &playstation ? "Triangle" : "Y") : opt->key(B_ITEM)}, "Use a pick-up. Hold back to throw behind");
        ctl({pad ? std::string("→") : opt->key(B_TORCH)}, "Head torch on or off");
        ctl({pad ? std::string(pad == &playstation ? "L3 + R3" : "LS + RS") : opt->key(B_FOCUS)}, "Focus: slows time for a few seconds. More glow, longer");
        ctl({pad ? std::string("←") : opt->key(B_TRACK)}, pad ? "Next song. In menus, press the left stick in." : "Next song");
        if (pad)
            ctl({"Right stick"}, "Look around");
        r += 22;
        label(c, r, "IN THE AIR", a);
        r += 44;
        if (pad)
            ctl({"Left stick"}, "Spin. Let go and the board squares up.");
        else
            ctl({opt->key(B_LEFT), opt->key(B_RIGHT)}, "Spin. Let go and the board squares up.");
        ctl({jump}, "Hold to grab. The direction held picks which of seven.");
        ctl({pad ? std::string(pad->backflip) : opt->key(B_BACKFLIP), pad ? std::string(pad->frontflip) : opt->key(B_FRONTFLIP)},
            "Backflip, frontflip. Hold on for a double in big air.");
        r += 22;
        text(SMALL, c, r, "Press as you land, and hop into the next trick, to link them.", WHITE, a * .85f);
        r += 28;
        text(SMALL, c, r, "Gates in a row raise the multiplier on everything, tricks included.", WHITE, a * .85f);
        r += 28;
        if (FORK_GATE >= 0) {
            char f[96];
            snprintf(f, sizeof f, "Both lines count at gate %d. Gold leads to the taller kicker.", FORK_GATE + 1);
            text(SMALL, c, r, f, WHITE, a * .85f);
        }
    }
    // ------------------------------------------------ options
    std::string valueText(const OptItem& it) const {
        const int v = opt->*it.v;
        if (it.kind == K_TOGGLE)
            return v ? "On" : "Off";
        if (it.kind == K_CHOICE)
            return it.names[std::clamp(v, it.lo, it.hi)];
        if (it.fmt == F_STOPS) {
            if (!v)
                return "Normal";
            char b[32];
            snprintf(b, sizeof b, "%+.2f stop", v * .25);
            return b;
        }
        return std::to_string(v) + (it.fmt == F_PERCENT ? " %" : it.fmt == F_DEGREES ? "°" : "");
    }
    std::string fitted(int s, std::string t, float room) { // cut to fit, at a whole letter
        if (wid(s, t) <= room)
            return t;
        while (!t.empty() && wid(s, t + "…") > room) {
            while (t.size() > 1 && ((uint8_t)t.back() & 0xC0) == 0x80)
                t.pop_back();
            t.pop_back();
        }
        return t + "…";
    }
    void options(float a) {
        const float x = 72, pw = mn(660, W - 144), top = 188, rh = 40;
        // the mountain stays in view on the right, so that each change shows
        quad(0, 0, mn(W, pw + 420), 900, INK, .66f * a, 4);
        quad(0, 0, pw * 1.75f, 900, INK, .86f * a, 4);
        quad(0, 700, W, 200, INK, .80f * a, 3);
        quad(0, 0, W, 190, INK, .55f * a, 2);
        halo = .25f;
        heading(x, 94, "Options", a, loud::YELLOW, 86);
        // tabs
        float q = x;
        auto side = [&](const char* key, int d) {
            const float w = mx(28, wid(KEY, key) + 16);
            optHot.push_back({{q - 4, 122, w + 8, 40}, H_TAB, (os.tab + NTAB + d) % NTAB, 0});
            cap(q, 147, key, a * .8f);
            q += w + 18;
        };
        side(pad ? pad->backflip : "Q", -1);
        for (int i = 0; i < NTAB; i++) {
            const float w = wid(MED, TAB_NAMES[i]);
            const F4 r = {q - 10, 122, w + 20, 42};
            const bool sel = i == os.tab;
            if (!sel && !pad && over(r))
                quad(r.x, r.y, r.z, r.w, WHITE, a * .12f, 0, 8);
            if (sel)
                plate(r.x, r.y + 5, r.z, r.w - 8, loud::YELLOW, a, .22f, -.02f, .6f, .6f, 3);
            text(MED, q, 149, TAB_NAMES[i], sel ? INK : WHITE, a * (sel ? 1.f : .82f));
            optHot.push_back({r, H_TAB, i, 0});
            q += w + 26;
        }
        side(pad ? pad->frontflip : "E", 1);
        halo = 0;
        // rows
        const auto rows = os.rows();
        const int n = (int)rows.size(), last = std::min(n, os.scroll + OptScreen::VISIBLE);
        const float vx = x + pw - 270; // where values begin
        for (int i = os.scroll; i < last; i++) {
            const OptItem& it = *rows[(size_t)i];
            const float y = top + (i - os.scroll) * rh, base = y + 27;
            const bool sel = i == os.row, on = OptScreen::enabled(*opt, it);
            const float la = a * (on ? 1.f : .42f);
            const F4 whole = {x - 18, y, pw + 30, rh};
            if (sel) {
                plate(whole.x, y + 3, whole.z, rh - 6, loud::VIOLET, a * .7f, .1f, 0, .5f, .4f, 0, false);
                selRow({x - 8, y + 4, mn(wid(MED, it.label) + 22, vx - x - 2), rh - 8}, a);
            }
            text(MED, x + (sel ? 3 : 0), base, it.label, sel ? INK : it.act == DO_RESET && it.kind == K_ACTION ? ICE : WHITE, sel ? a : la);
            if (it.kind == K_BIND) {
                for (int s = 0; s < 2; s++) {
                    const F4 r = {vx + s * 140.f, y + 6, 128, rh - 12};
                    const bool here = sel && os.slot == s, waiting = os.capture == it.act && here;
                    quad(r.x, r.y, r.z, r.w, waiting ? ICE : WHITE, a * (waiting ? .95f : here ? .28f : .14f), 0, 6);
                    if (here && !waiting)
                        quad(r.x, r.y, r.z, r.w, ICE, a, 5, 6, 1.6f);
                    text(SMALL, r.x + r.z * .5f, y + 26, waiting ? "Press a key" : fitted(SMALL, opt->key(it.act, s), 118), waiting ? INK : WHITE, a * (opt->bind[it.act][s] || waiting ? 1.f : .45f), 1);
                    optHot.push_back({r, H_KEY, i, s});
                }
            } else if (it.kind == K_SLIDER) {
                const F4 bar = {vx, y + 8, 160, rh - 16};
                const float f = (float)(opt->*it.v - it.lo) / (it.hi - it.lo);
                quad(vx, y + 18, 160, 5, WHITE, a * .24f, 0, 2.5f);
                quad(vx, y + 18, 160 * f, 5, ICE, a, 0, 2.5f);
                quad(vx + 160 * f - 7, y + 13.5f, 14, 14, WHITE, a, 0, 7);
                text(SMALL, x + pw, base - 1, valueText(it), WHITE, a, 2);
                optHot.push_back({bar, H_SLIDER, i, 0});
            } else if (it.kind == K_TOGGLE || it.kind == K_CHOICE) {
                if (on) {
                    text(SMALL, vx + 8, base - 1, "←", ICE, a * (sel ? 1.f : .5f));
                    text(SMALL, x + pw, base - 1, "→", ICE, a * (sel ? 1.f : .5f), 2);
                    optHot.push_back({{vx - 8, y, 48, rh}, H_ROW, i, -1});
                    optHot.push_back({{x + pw - 32, y, 44, rh}, H_ROW, i, 1});
                }
                text(MED, vx + 135, base, on ? valueText(it) : "Not available", WHITE, la, 1);
            } else if (it.kind == K_INFO) {
                text(SMALL, x + pw, base - 1, fitted(SMALL, it.act == DO_CHECK_UPDATE ? opt->updateNote : opt->nowPlaying, pw - 230), ICE, a, 2);
                if (sel)
                    cap(x + 170, base - 1, pad ? pad->jump : "Return", a * .9f);
            } else if (sel)
                cap(x + pw - mx(28, wid(KEY, pad ? pad->jump : "Return") + 16), base - 1, pad ? pad->jump : "Return", a * .9f);
            optHot.push_back({whole, H_ROW, i, 0});
        }
        if (os.scroll > 0)
            text(MED, x + pw + 34, top + 24, "↑", ICE, a);
        if (last < n)
            text(MED, x + pw + 34, top + OptScreen::VISIBLE * rh - 14, "↓", ICE, a);
        // what the chosen row is for, and the keys that work here
        const OptItem& it = *rows[(size_t)std::min(os.row, n - 1)];
        std::string help = it.help;
        if (!OptScreen::enabled(*opt, it))
            help = it.v == &Options::dlss ? "DLSS is not available: " + opt->dlssWhy : "Frame generation needs a GeForce RTX 40 card or later and GPU scheduling";
        if (os.capture >= 0)
            help = std::string("Press the key on the keyboard for ") + BIND_NAMES[os.capture] + ". Esc cancels";
        halo = .3f;
        if (!os.note.empty())
            text(SMALL, x, 778, os.note, WARM, a);
        text(MED, x, 812, fitted(MED, help, W - 144), WHITE, a);
        float kx = x;
        const float ky = 858;
        auto hint = [&](std::initializer_list<const char*> keys, const char* what) {
            for (auto s : keys)
                kx = cap(kx, ky, s, a * .85f);
            kx += text(SMALL, kx + 2, ky, what, WHITE, a * .85f) + 22;
        };
        hint({"↑", "↓"}, "Choose");
        hint({"←", "→"}, "Change");
        if (pad)
            hint({pad->backflip, pad->frontflip}, "Pages");
        else
            hint({"Q", "E"}, "Pages");
        if (!pad && it.kind == K_BIND)
            hint({"Delete"}, "Clear second key");
        const float from = kx;
        hint({pad ? pad->back : "Esc"}, "Save and go back");
        optHot.push_back({{from - 6, ky - 24, kx - from - 10, 36}, H_BACK, 0, 0});
        halo = 0;
        if (os.tab == T_CONTROLS && W - (x + pw) >= 380)
            padMap(x + pw + 70 + mx(0, mn(160, (W - x - pw - 480) * .5f)), 210, mn(360, W - x - pw - 100), a);
    }
    // the controller, drawn, with what each part does
    void padMap(float x, float y, float w, float a) {
        const PadLabels& l = pad ? *pad : xbox;
        const float cx = x + w * .5f;
        panel(x - 24, y - 22, w + 48, 630, a * .85f, loud::CYAN);
        label(x, y + 8, "CONTROLLER", a);
        const float by = y + 66, u = w / 360;
        auto box = [&](float bx, float byy, float bw, float bh, float r, float al) { quad(cx + bx * u - bw * u * .5f, byy, bw * u, bh, WHITE, al * a, 0, r); };
        box(-105, by - 28, 76, 13, 6, .55f), box(105, by - 28, 76, 13, 6, .55f); // triggers
        box(-105, by - 10, 92, 9, 4, .80f), box(105, by - 10, 92, 9, 4, .80f);   // bumpers
        box(0, by + 4, 320, 112, 46, .17f);
        box(-116, by + 62, 92, 92, 44, .17f), box(116, by + 62, 92, 92, 44, .17f); // grips
        auto dot = [&](float dx, float dy, float r, Col c, float al) { quad(cx + dx * u - r, by + dy - r, 2 * r, 2 * r, c, al * a, 0, r); };
        dot(-100, 46, 22 * u, WHITE, .30f), dot(-100, 46, 12 * u, ICE, .95f); // left stick
        dot(52, 90, 20 * u, WHITE, .30f), dot(52, 90, 10 * u, WHITE, .55f);
        box(-52, by + 80, 34, 12, 2, .65f), box(-52, by + 69, 12, 34, 2, .65f); // d-pad
        dot(100, 24, 10 * u, {.86f, .56f, .015f}, .95f), dot(100, 68, 10 * u, {.13f, .50f, .09f}, 1), dot(78, 46, 10 * u, {.030f, .21f, .75f}, 1), dot(122, 46, 10 * u, {.72f, .045f, .035f}, 1);
        dot(-22, 34, 6 * u, WHITE, .7f), dot(22, 34, 6 * u, WHITE, .7f); // view and menu
        const std::pair<std::string, const char*> map[] = {{"Left stick", "Carve, spin, shift weight"}, {"↑ ↓", "Tuck, brake"}, {"→", "Head torch"}, {"←", "Next song"},
                                                           {trig(l, false), "Tuck"}, {trig(l, true), "Brake"},
                                                           {l.jump, "Jump and grab"}, {l.backflip, "Backflip, shove left"}, {l.frontflip, "Frontflip, shove right"},
                                                           {l.back, "Boost"}, {pad == &playstation ? "Square" : "X", "Swap stance"}, {"Right stick", "Look; both in: Focus"}, {l.view, "Back on the line"},
                                                           {pad == &playstation ? "Triangle" : "Y", "Use pick-up, or mark a spot"}, {l.menu, "Pause"}};
        float ry = y + 224;
        for (auto& m : map) {
            if (!pad) { // drawn as an Xbox pad until one is picked up
                pad = &xbox;
                cap(x, ry, m.first, a * .95f);
                pad = nullptr;
            } else
                cap(x, ry, m.first, a * .95f);
            text(SMALL, x + 116, ry, m.second, WHITE, a);
            ry += 26;
        }
    }
    const char* trig(const PadLabels& l, bool brake) const { return brake != (opt->swapTriggers != 0) ? l.brake : l.tuck; }
    // a table of standings, or of facts when its rows have no places or colours; returns the next free line
    float table(const std::vector<Row>& rows, float x, float y, float w, float a, float t, float delay) {
        bool places = false, dots = false, extras = false;
        for (auto& r : rows) {
            places |= !r.place.empty();
            dots |= r.dot.r + r.dot.g + r.dot.b > .01f;
            extras |= !r.extra.empty();
        }
        const float ex = extras ? 76.f : 0.f;
        for (size_t i = 0; i < rows.size() && i < 6; i++) {
            const Row& r = rows[i];
            const float q = a * ss(delay + .08f * i, delay + .3f + .08f * i, t);
            if (r.me)
                plate(x - 12, y - 23, w + 24, 33, loud::VIOLET, q * .9f, .1f, 0, .6f, .5f, 0, false);
            float c = x;
            if (places) {
                text(MED, c, y, r.place, r.me ? ICE : WHITE, q);
                c += 44;
            }
            if (dots) {
                quad(c, y - 13, 12, 12, r.dot, q, 0, 6);
                c += 24;
            }
            const bool fact = !places && !dots;
            text(fact ? SMALL : MED, c, y, r.name, WHITE, q * (fact ? .85f : 1.f));
            text(MED, x + w - ex, y, r.value, WHITE, q, 2);
            if (extras)
                text(SMALL, x + w, y, r.extra, ICE, q * .95f, 2);
            y += 34;
        }
        return y;
    }
    void results(float a, float t) {
        const Board& r = board;
        quad(0, 0, W, 900, INK, .34f * a, 0);
        quad(0, 0, W * .90f, 900, INK, .66f * a, 4);
        const float x = 72, in = a * ss(.1f, .6f, t);
        const bool tour = !r.tour.empty();
        const float tw = mn(380, mx(330, W * .24f)), tx = W - 72 - tw;
        chip(x, 114, r.kicker, loud::CYAN, in, 27);
        if (r.race >= 0)
            ad(x, 30, 400, 50, AD_RACE + r.race, in);
        heading(x, 186, r.head, in, loud::YELLOW, shoutFit(82, r.head, W * .55f));
        const float gw = mn(470, W * .37f), gx = W - 72 - gw;
        const bool boarded = !tour && !r.gained.empty();
        if (boarded) { // out of the way of the figures and the buttons
            const float q = a * ss(.9f, 1.3f, t);
            const size_t n = std::min<size_t>(r.gained.size(), 8);
            panel(gx - 18, 190, gw + 36, 46 + 27 * (float)n, q * .85f, loud::LIME);
            label(gx, 219, "GOALS THIS RUN", q);
            for (size_t i = 0; i < n; i++)
                text(SMALL, gx, 246 + 27 * (float)i, fitted(SMALL, r.gained[i].first, gw), r.gained[i].second, q);
        }
        const float up = a * ss(.25f, .8f, t);
        const float bsz = shoutFit(150, r.big, W * .42f), land = still() ? 1.f : ss(.25f, .5f, t);
        Shout how;
        how.skew = .12f, how.angle = -.025f;
        burst(x + shoutWide(bsz, r.big) * .5f, 262, 74 + 22 * land, loud::PINK, up * .55f, 16, still() ? 0.f : t * .15f);
        const float bw = shoutWide(bsz, r.big);
        shout(x - 40 * (1 - land), 304, bsz * (1 + .5f * (1 - land)), r.big, loud::YELLOW, up, how);
        float below = 346;
        if (!r.note.empty()) { // beside the number where there is room, under it where there is not
            const float room = (tour ? tx : boarded ? gx - 18 : W - 40) - 30 - (x + bw + 26);
            if (wid(MED, r.note) < room)
                text(MED, x + bw + 26, 296, r.note, ICE, a * ss(.9f, 1.3f, t));
            else {
                text(MED, x, below, r.note, ICE, a * ss(.9f, 1.3f, t));
                below += 36;
            }
        }
        const size_t said = std::min<size_t>(r.lines.size(), 4);
        const float wide = (tour ? tx - 20 : W - 40) - x;
        if (said || r.medal) { // a panel: a crowd or bright snow is often what lies behind
            float w = r.medal ? 300.f : 0.f;
            for (size_t i = 0; i < said; i++)
                w = mx(w, mn(wide, wid(SMALL, r.lines[i].first)));
            panel(x - 16, below - 30, w + 32, (r.medal ? 30.f : 0.f) + 27.f * said + 18, a * ss(.7f, 1.1f, t) * .85f, loud::YELLOW);
        }
        if (r.medal > 0 && r.medal < 4) {
            const float q = a * ss(.7f, 1.1f, t);
            medalDisc(x + 14, below - 7, 14, r.medal, q);
            std::string name = medalName(r.medal);
            if (r.medalNew)
                name[0] = (char)(name[0] - 'A' + 'a');
            const float nw = text(MED, x + 40, below, r.medalNew ? "New: " + name : name + " medal", MEDAL_COL[r.medal], q);
            if (r.medalNew && t > 1.f) // stamped beside it, where there is room
                stamp(x + 40 + nw + 100, below - 8, "NEW!", MEDAL_COL[r.medal], a, t - 1.f, 34, -.16f);
            below += 30;
        }
        for (size_t i = 0; i < r.lines.size() && i < 4; i++) { // where to go from here
            text(SMALL, x, below, fitted(SMALL, r.lines[i].first, wide), r.lines[i].second, a * ss(.9f, 1.3f, t));
            below += 27;
        }
        const float top = mx(430, below + 20), lw = 390;
        float fx = x;
        if (!r.rows.empty()) {
            label(x, top, r.rowsTitle, in);
            table(r.rows, x, top + 36, lw, a, t, .35f);
            fx = x + lw + mn(90, mx(50, W * .05f));
        }
        float y = top + 36;
        const float vx = fx + 110, room = mn(r.rows.empty() ? 330.f : 180.f, (tour ? tx - 24 : W - 40) - vx); // a long trick name takes a second line
        // closed up where a tall head would push the last of them under the button
        const size_t nf = std::min<size_t>(r.facts.size(), 6);
        float tall = 0;
        for (size_t i = 0; i < nf; i++)
            tall += 34 + (wid(MED, r.facts[i].second) > room ? 25.f : 0.f);
        const float tight = std::clamp((664 - y) / mx(1.f, tall - 34), .7f, 1.f);
        for (size_t i = 0; i < r.facts.size() && i < 6; i++) {
            const float q = a * ss(.45f + .08f * i, .8f + .08f * i, t);
            text(SMALL, fx, y, r.facts[i].first, WHITE, q * .8f);
            std::string v = r.facts[i].second;
            for (int line = 0; line < 3 && !v.empty(); line++) {
                size_t cut = v.size();
                while (cut > 0 && wid(MED, v.substr(0, cut)) > room)
                    cut = v.rfind(' ', cut - 1) == std::string::npos ? 0 : v.rfind(' ', cut - 1);
                if (!cut)
                    cut = v.size();
                if (line)
                    y += 25 * mx(.85f, tight);
                text(MED, vx, y, v.substr(0, cut), WHITE, q);
                v = cut < v.size() ? v.substr(cut + 1) : "";
            }
            y += 34 * tight;
        }
        if (tour) {
            const float foot = 150 + 34.f * std::min<size_t>(6, r.tour.size());
            panel(tx - 16, 86, tw + 32, foot - 92, in * .9f, loud::CYAN);
            label(tx, 113, r.tourTitle, in);
            table(r.tour, tx, 150, tw, a, t, .55f);
            if (!r.aside.empty()) {
                std::vector<std::pair<std::string, Col>> rows;
                float h = 4;
                for (const auto& l : r.aside) {
                    for (const std::string& part : broken(SMALL, l.first, tw))
                        rows.push_back({part, l.second}), h += 25;
                    rows.push_back({"", l.second}), h += 10;
                }
                const float q = a * ss(.9f, 1.3f, t);
                float ay = foot + 36;
                panel(tx - 16, ay - 30, tw + 32, h + 6, q * .85f);
                for (const auto& row : rows) {
                    if (!row.first.empty())
                        text(SMALL, tx, ay, row.first, row.second, q);
                    ay += row.first.empty() ? 10 : 25;
                }
            }
        }
        const float q = a * ss(.8f, 1.2f, t);
        const float low = mx(664, mx(y - 14, r.rows.empty() ? 0.f : top + 36 + 34 * (float)std::min<size_t>(6, r.rows.size()) - 6));
        const float by_ = mn(low, 684); // the replay buttons sit under these
        const float end = button(x, by_, r.next, pad ? pad->jump : "Return", A_START, q);
        if (r.more) { // quieter than the way on
            const char* key = pad ? pad->back : "Home";
            const float mw = wordWide("Main menu"), w = mw + (pad ? capWidth(key) : wid(KEY, key)) + 66, bx = end + 16;
            const F4 box = {bx, by_, w, 56};
            const bool h = pad ? focus == A_MENU : over(box);
            plate(bx, by_, w, 56, h ? loud::YELLOW : loud::NIGHT, q * .95f, .16f, -.008f, h ? .7f : 0, .7f, 3);
            Shout word;
            word.edge = 0, word.drop = 0, word.gloss = 0, word.skew = .06f;
            shout(bx + 24, by_ + 41, 38, "Main menu", h ? INK : WHITE, q, word);
            if (!pad || !padCap(bx + 24 + mw + 18, by_ + 34, key, q))
                text(KEY, bx + 24 + mw + 18, by_ + 34, key, h ? INK : WHITE, q * .7f);
            if (q > .5f)
                hot.push_back({box, A_MENU});
        }
    }
};

// DOWNHILL for Windows - titles, HUD, pause and results, following src/UI.h. Glyphs are set by Font.h into an atlas at exact pixel size; layout is in units of 1/900 of the height.
#pragma once
#include <map>
#include "../src/Controller.h"
#include "../src/Field.h"
#include "Options.h"
#include "Renderer.h"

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
static const Col MEDAL_COL[4] = {{0, 0, 0}, {1.0f, .80f, .28f}, {.80f, .84f, .90f}, {.86f, .55f, .34f}};

struct Menu { // filled by the game
    int play = 0; // 0..NPLAY-1 a mode, NPLAY the tour
    bool can[NPLAY + 1] = {true, true, true, true, true, true, true};
    std::string snow, snowNote; // "Fresh powder", "Deep, soft and slow to turn"
    std::string rivals;         // "Quick rivals"; empty when the mode has none
    std::string hour, hourNote; // "Golden hour"
    std::string goals;          // "Goals 2 of 5", where the mode has them
    std::string best;           // "1:14.3" or "38,250", empty when none
    std::string goal;           // "Gold 1:12.0", the next medal to go for, or empty
    int medal = 0;              // 1 gold 2 silver 3 bronze
    std::string event;          // tour: "Event 3 of 8:  Score run, Amberwood, Natural snow"; or "Tour finished"
};
struct Row {
    std::string place, name, value, extra;
    Col dot{};
    bool me = false;
};
struct Board { // the results screen
    std::string kicker, head, big, note, next; // small line, headline, the big number, note beside it, button text
    int medal = 0;
    std::vector<Row> rows;  // up to 6: standings, or label/value facts when `dot` is unused
    std::string rowsTitle;  // e.g. "Result", "Tour standings"
    std::vector<std::pair<std::string, std::string>> facts; // up to 6 label/value pairs
    std::vector<Row> tour;  // second table, may be empty
    std::string tourTitle;
    bool more = false; // also offer "Main menu"
};

struct UI {
    enum Style { MARK, BIG, HUD, MED, SMALL, KEY, NSTYLE };
    struct Gl {
        float u0, v0, u1, v1, ox, oy, w, h, adv;
    };
    std::string where, credit; // the course: place, length and drop; and whose survey it is
    int courseAt = 0, courses = 1;
    std::string upscaling = "DLSS: not available", generation = "Frame gen: not available"; // what the F2 and F3 notes say
    UIBatch out;
    Menu menu;
    std::string song, singer;
    Board board;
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
        if (out.atlas && std::fabs(scale - k) < k * .004f && built == hs)
            return true;
        k = scale;
        built = hs;
        static const struct {
            const char* font;
            float size;
            const char* set;
        } ST[NSTYLE] = {{"Jost-Medium", 132, "DOWNHIL0123456789:.,+- Gostndrh"}, {"Nunito-DemiBold", 50, nullptr}, {"Nunito-DemiBold", 34, nullptr},
                        {"Nunito-DemiBold", 20, nullptr}, {"Nunito-Medium", 17, nullptr},  {"Nunito-DemiBold", 14, nullptr}};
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
        std::vector<uint8_t> bits((size_t)aw * ah, 0);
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

    // ------------------------------------------------ marks
    void quad(float x, float y, float w, float h, Col c, float a, int type, float rad = 0, float stroke = 0) {
        if (a > .003f)
            out.q.push_back({{x * k, y * k, w * k, h * k},
                             {0, 0, 1, 1},
                             {c.r, c.g, c.b, a},
                             {(float)type, rad * k, stroke * k, 0}});
    }
    float text(int s, float x, float y, const std::string& t, Col c, float a, int align = 0, float track = 0,
               bool draw = true) {
        const int f = s + so;
        if (halo > 0 && draw) {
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
    float cap(float x, float y, const std::string& t, float a, Col c = WHITE) {
        float w = mx(28, wid(KEY, t) + 16);
        quad(x, y - 19, w, 27, c, a * .62f, 5, 6, 1.4f);
        text(KEY, x + w * .5f, y, t, c, a, 1);
        return x + w + 6;
    }
    bool over(F4 r) const { return mx0 >= r.x && my0 >= r.y && mx0 < r.x + r.z && my0 < r.y + r.w; }
    float button(float x, float y, const std::string& t, const std::string& key, Act act,
                 float a) { // the one filled control on a screen
        float tw = wid(MED, t), kw = wid(KEY, key), w = tw + kw + 66;
        F4 r = {x, y, w, 56};
        bool h = pad ? act == focus : over(r);
        quad(x, y, w, 56, h ? ICE : WHITE, pad && act == A_RESUME && !h ? a * .55f : a, 0, 8);
        text(MED, x + 24, y + 35, t, INK, a);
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
        quad(x, y, w, 48, INK, a * .84f, 0, 8);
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
        const float w = mx(28, wid(KEY, t) + 16);
        const F4 r = {x - 3, y - 24, w + 6, 36};
        if (!pad && over(r))
            quad(x, y - 19, w, 27, ICE, a * .35f, 0, 6);
        if (a > .5f)
            hot.push_back({r, act});
        return cap(x, y, t, a);
    }
    void medalDisc(float cx, float cy, float r, int m, float a) {
        quad(cx - r - 2, cy - r - 2, 2 * r + 4, 2 * r + 4, INK, a * .7f, 0, r + 2);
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

    // ------------------------------------------------ screens
    void title(float a, float t) {
        const float x = 72;
        const float in = a * ss(.1f, 1.1f, t);
        const bool tour = menu.play >= NPLAY, ps = pad == &playstation;
        quad(0, 430, W, 470, INK, .72f * a, 3);
        quad(0, 0, W * .80f, 900, INK, .56f * a, 4);
        quad(0, 0, mn(760, W * .60f), 900, INK, .40f * a, 4);
        text(MARK, x - 7, 134, "DOWNHILL", WHITE, in, 0, 9);
        if (!credit.empty())
            text(KEY, W - 40, 40, credit, WHITE, in * .55f, 2);
        halo = .3f;
        // the modes, the chosen one large with what it is for
        float y = 182;
        for (int i = 0; i <= NPLAY; i++) {
            const char* name = i < NPLAY ? PLAY_NAMES[i] : "World Tour";
            const bool sel = i == menu.play, can = menu.can[i];
            const float h = sel ? 88.f : 42.f;
            const F4 r = {x - 14, y, sel ? 560.f : 340.f, h};
            const bool lit = can && !sel && !pad && over(r);
            if (sel) {
                quad(x - 26, y + 17, 5, 62, ICE, in, 0, 2.5f);
                const float nw = text(BIG, x, y + 52, name, WHITE, in * (can ? 1.f : .4f));
                float q = cap(x + nw + 20, y + 44, "↑", in * .75f);
                cap(q, y + 44, "↓", in * .75f);
                text(SMALL, x + 2, y + 78, i < NPLAY ? PLAY_NOTES[i] : "Eight events, one table. Beat the same five rivals", ICE, in);
            } else
                text(HUD, x, y + 32, name, WHITE, in * (!can ? .22f : lit ? 1.f : .66f));
            if (can && a > .5f)
                hot.push_back({r, (Act)(A_PLAY0 + i)});
            y += h;
        }
        // the course, the day and the field
        y = 566;
        if (tour) {
            text(KEY, x, y, "WORLD TOUR", ICE, in, 0, 1.8f);
            text(HUD, x, y + 46, menu.event, WHITE, in);
        } else {
            const float cw = text(HUD, x, y + 14, COURSE, WHITE, in);
            if (courses > 1) {
                char n[32];
                snprintf(n, sizeof n, "%d of %d", courseAt + 1, courses);
                float q = capButton(x + cw + 22, y + 11, "←", A_PREV, in);
                q = capButton(q, y + 11, "→", A_NEXT, in);
                text(SMALL, q + 6, y + 11, n, WHITE, in * .85f);
            }
            text(SMALL, x, y + 42, where, WHITE, in * .9f);
            float ry = y + 72;
            auto pick = [&](const std::string& v, const std::string& note, const char* key, Act act) {
                const float vw = wid(MED, v), nw = note.empty() ? 0 : wid(SMALL, note) + 14, kw = mx(28, wid(KEY, key) + 16);
                const F4 r = {x - 14, ry - 24, 14 + kw + 14 + vw + nw + 14, 36};
                if (!pad && over(r))
                    quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
                cap(x, ry, key, in * .9f);
                const float q = x + mx(kw, ps ? 76.f : 28.f) + 14;
                text(MED, q, ry + 1, v, WHITE, in);
                if (!note.empty())
                    text(SMALL, q + vw + 14, ry + 1, note, WHITE, in * .8f);
                if (a > .5f)
                    hot.push_back({{r.x, r.y, q + vw + nw + 14 - r.x, r.w}, act});
                ry += 35;
            };
            pick(menu.snow, menu.snowNote, !pad ? "C" : ps ? "Triangle" : "Y", A_SNOW);
            pick(menu.hour, menu.hourNote, !pad ? "B" : ps ? "L1" : "LB", A_HOUR);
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
                text(MED, rx, by + 40, menu.goal, ICE, in, 2);
                text(KEY, rx, by + 16, "NEXT MEDAL", WHITE, in * .7f, 2, 1.6f);
                by -= 92;
            }
            if (!menu.best.empty()) {
                const float bw = text(BIG, rx, by + 58, menu.best, WHITE, in, 2);
                text(KEY, rx, by + 8, "PERSONAL BEST", WHITE, in * .7f, 2, 1.6f);
                if (menu.medal > 0 && menu.medal < 4) {
                    medalDisc(rx - bw - 28, by + 40, 13, menu.medal, in);
                    text(SMALL, rx - bw - 50, by + 46, medalName(menu.medal), WHITE, in * .9f, 2);
                }
            }
        }
        halo = 0;
        const float bx = button(x, 748, tour ? "Ride event" : "Start run", pad ? pad->jump : "Return", A_START, in);
        if (tour && menu.event == "Tour finished")
            text(SMALL, bx + 20, 774, "Start again from the first event", WHITE, in * .85f);
        // one line of controls
        y = 858;
        float q = x;
        const float c = in * .9f;
        auto lab = [&](const char* s_) { q += text(SMALL, q + 2, y, s_, WHITE, c * .9f) + 20; };
        if (pad)
            q = cap(q, y, "Left stick", c);
        else {
            q = cap(q, y, opt->key(B_LEFT), c);
            q = cap(q, y, opt->key(B_RIGHT), c);
        }
        lab("Carve");
        q = cap(q, y, pad ? trig(false) : opt->key(B_TUCK), c);
        lab("Tuck");
        q = cap(q, y, pad ? trig(true) : opt->key(B_BRAKE), c);
        lab("Brake");
        q = cap(q, y, pad ? pad->jump : opt->key(B_JUMP), c);
        lab("Jump");
        q = cap(q, y, pad ? pad->backflip : opt->key(B_BACKFLIP), c);
        q = cap(q, y, pad ? pad->frontflip : opt->key(B_FRONTFLIP), c);
        lab("Flip");
        q = cap(q, y, pad ? pad->menu : "Esc", c);
        lab("Pause");
        { // and the way into the settings
            const char* key = pad ? pad->view : "O";
            const float w = mx(28, wid(KEY, key) + 16);
            const F4 r = {q - 6, y - 24, w + wid(SMALL, "Options") + 26, 36};
            const bool h = !pad && over(r);
            if (h)
                quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
            cap(q, y, key, c);
            text(SMALL, q + w + 8, y, "Options", h ? WHITE : ICE, c);
            if (a > .5f)
                hot.push_back({r, A_OPTIONS});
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
        const float y = 214; // clear of the gap to the next rider
        quad(50, y, width, 36, INK, .8f, 0, 8);
        text(SMALL, 66, y + 24, label, WHITE, 1);
    }
    static const char* ordinal(int n) { return n == 1 ? "st" : n == 2 ? "nd" : n == 3 ? "rd" : "th"; }
    void boostBar(const Sim& s, float x1, float y, float a) { // right aligned, under the speed
        if (s.boost <= 0)
            return;
        const float w = 150, f = sat(s.boost / 2.6f), lw = wid(KEY, "BOOST", 1.4f);
        quad(x1 - w - lw - 22, y - 10, w + lw + 34, 27, INK, a * .66f, 0, 13.5f); // its own ground: the sky behind is often white
        quad(x1 - w, y, w, 7, WHITE, a * .26f, 0, 3.5f);
        quad(x1 - w * f, y, w * f, 7, ICE, a, 0, 3.5f);
        text(KEY, x1 - w - 10, y + 8, "BOOST", WHITE, a, 2, 1.4f);
    }
    std::string speed(float ms) const { return std::to_string((int)std::lround(ms * (opt->mph ? 2.236936f : 3.6f))); }
    void gapPill(float x, float y, int s, const std::string& t, Col c, float a, const char* tail = nullptr) { // a time gap on its own dark ground
        const float w = wid(s, t), tw = tail ? wid(SMALL, tail) + 12 : 0, h = s == HUD ? 46.f : 32.f;
        quad(x - 12, y - h * .74f, w + tw + 24, h, INK, a * .72f, 0, 8);
        text(s, x, y, t, c, a);
        if (tail)
            text(SMALL, x + w + 12, y - 2, tail, WHITE, a * .9f);
    }
    // the HUD at the player's size: the same drawing, in units that much larger
    void hud(const Sim& s, const Field& fd, const Ghost* gh, float a, bool hints, const Cam& cam, bool marked) {
        const float hs = built, wk = k, wW = W, wx = mx0, wy = my0;
        const size_t first = hot.size();
        k *= hs;
        W /= hs;
        H = 900 / hs;
        mx0 /= hs;
        my0 /= hs;
        so = hs == 1 ? 0 : NSTYLE;
        hudMarks(s, fd, gh, a, hints, cam, marked);
        k = wk, W = wW, H = 900, mx0 = wx, my0 = wy, so = 0;
        for (size_t i = first; i < hot.size(); i++)
            hot[i].first = {hot[i].first.x * hs, hot[i].first.y * hs, hot[i].first.z * hs, hot[i].first.w * hs};
    }
    void hudMarks(const Sim& s, const Field& fd, const Ghost* gh, float a, bool hints, const Cam& cam, bool marked) {
        const bool minimal = opt->hudParts == 1;
        quad(0, 0, W, 190, INK, .70f * a, 2);
        const float m = 52;
        const bool race = s.play == PLAY_RACE, trial = s.play == PLAY_TRIAL, slalom = s.play == PLAY_SLALOM,
                   loose = s.play == PLAY_PRACTICE || s.play == PLAY_FREE, freeRide = s.play == PLAY_FREE;
        const int npole = (int)s.W->poles.size();
        halo = .42f;
        char b[128];
        if (s.clock < gapAt || s.phase == READY)
            gapAt = -9, gapWho = -2; // a restart
        const float kw = text(MED, W - m, 78, opt->mph ? "mph" : "km/h", WHITE, a, 2);
        text(BIG, W - m - kw - 9, 78, speed(s.spd), WHITE, a, 2);
        if (s.play == PLAY_SCORE || race)
            text(MED, W - m, 110, clockS(s.clock), WHITE, a * .95f, 2);
        boostBar(s, W - m, s.play == PLAY_SCORE || race ? 130.f : 100.f, a);
        if (race) {
            snprintf(b, sizeof b, "%d", fd.place);
            float x = m + text(BIG, m, 78, b, WHITE, a);
            x += text(MED, x + 2, 78, ordinal(fd.place), WHITE, a) + 14;
            snprintf(b, sizeof b, "of %d", (int)fd.r.size() + 1);
            text(MED, x, 78, b, WHITE, a * .85f);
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
                    gapShown = !ahead ? (s.p.z - who->s.p.z) / mx(8.f, who->s.spd)
                               : who->finish >= 0 ? mx(0, s.clock + mx(0, Z_FINISH - s.p.z) / mx(8.f, s.spd) - who->finish)
                                                  : (who->s.p.z - s.p.z) / mx(8.f, s.spd);
                }
                const float* h = PEOPLE[who->who].hud;
                quad(m, 99, 12, 12, Col{h[0], h[1], h[2]}, a, 0, 6);
                float q = m + 20 + text(MED, m + 20, 111, PEOPLE[who->who].name, WHITE, a);
                snprintf(b, sizeof b, "%.1f s %s", gapShown, ahead ? "ahead" : "behind");
                gapPill(q + 22, 111, MED, b, WHITE, a);
            }
        } else if (trial) {
            text(BIG, m, 78, clockS(s.clock), WHITE, a);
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
            float x = m + text(BIG, m, 78, clockS(s.clock), WHITE, a);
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
            const std::string mk = !pad ? opt->key(B_MARK) : pad->back;
            const std::string rt = !pad ? opt->key(B_RETURN) : pad == &playstation ? "Triangle" : "Y";
            auto spot = [&](float x, const std::string& key, const char* label, Act act, float q) {
                const float w = mx(28, wid(KEY, key) + 16);
                const float end = x + w + 8 + text(SMALL, x + w + 8, 70, label, WHITE, q);
                cap(x, 70, key, q);
                if (act == A_MARK || marked)
                    hot.push_back({{x - 6, 46, end - x + 12, 36}, act});
                return end;
            };
            const float x = spot(m, mk, "Mark this spot", A_MARK, a) + 28;
            spot(x, rt, "Back to the mark", A_RETURN, a * (marked ? 1.f : .4f));
        } else {
            text(BIG, m, 78, Sim::commas(s.score), WHITE, a);
            float x = m;
            if (s.mult() > 1) {
                snprintf(b, sizeof b, "×%.1f", s.mult());
                x += text(MED, x, 110, b, ICE, a) + 14;
            }
            if (s.racing())
                snprintf(b, sizeof b, "%d of %d gates", s.gatesHit, NGATE);
            else
                snprintf(b, sizeof b, s.tricks == 1 ? "%d trick" : "%d tricks", s.tricks);
            text(MED, x, 110, b, WHITE, a);
        }
        const float pw = mn(420, W * .3f), px = (W - pw) * .5f, py = 58, f = sat(s.p.z / Z_FINISH);
        if (!minimal) {
        quad(px, py, pw, 3, WHITE, a * .30f, 0, 1.5f);
        quad(px, py, pw * f, 3, WHITE, a * .95f, 0, 1.5f);
        if (slalom)
            for (int i = 0; i < npole; i++)
                quad(px + pw * sat(s.W->poles[(size_t)i].z / Z_FINISH) - 1, py - 5, 2, 4, i < s.nextPole ? ICE : WHITE,
                     a * (i < s.nextPole ? .9f : .5f), 0);
        else if (!race && !freeRide)
            for (int i = 0; i < NGATE; i++)
                quad(px + pw * GATES[i].z / Z_FINISH - 1, py - 5, 2, 4, i < s.nextGate ? ICE : WHITE,
                     a * (i < s.nextGate ? .9f : .5f), 0);
        if (race)
            for (auto& q : fd.r) {
                const float* h = PEOPLE[q.who].hud;
                const float cx = px + pw * sat(q.s.p.z / Z_FINISH);
                quad(cx - 6, py - 4.5f, 12, 12, INK, a * .7f, 0, 6);
                quad(cx - 4.5f, py - 3, 9, 9, Col{h[0], h[1], h[2]}, a, 0, 4.5f);
            }
        quad(px + pw * f - 6.5f, py - 5, 13, 13, INK, a * .6f, 0, 6.5f);
        quad(px + pw * f - 5.5f, py - 4, 11, 11, WHITE, a, 0, 5.5f);
        }
        for (int i = 0; i < NDROP; i++) {
            float dz = s.p.z - DROPS[i].z, q = minimal ? 0 : a * ss(-75, -50, dz) * (1 - ss(20, 42, dz));
            if (q > .01f)
                text(MED, W * .5f, 98, dropName(i), WHITE, q, 1, 1.2f);
        } // each named drop, as you come to it
        // the start: a count, then away
        if (race && fd.holding()) {
            const int n = std::max(1, std::min(3, (int)std::ceil(fd.count)));
            snprintf(b, sizeof b, "%d", n);
            const float fr = fd.count - std::floor(fd.count);
            text(MARK, W * .5f, 340, b, WHITE, a * (fd.count > 3 || opt->calm ? 1.f : .55f + .45f * fr), 1);
        } else if (race && s.phase == RIDE && s.clock < .8f)
            text(MARK, W * .5f, 340, "Go", ICE, a * (1 - ss(.55f, .8f, s.clock)), 1);
        halo = 0;
        const bool riding = s.phase == RIDE && s.tumbleT <= 0;
        if (riding && s.air && s.big && s.airT > .28f &&
            (s.call.t > .7f || s.call.t > s.airT)) { // in flight: what the trick is worth calling so far
            int hv = (int)std::lround(std::fabs(s.spin) / PI),
                fv = s.flipN ? std::max(1, (int)std::lround(std::fabs(s.flip) / (2 * PI))) : 0;
            std::string n = s.deep ? s.trickNow(hv, fv) : Sim::trickName(s.spin, hv, fv, s.flipDir > 0, s.grabT > .20f);
            if (n.empty())
                n = "Air";
            snprintf(b, sizeof b, "%.1f s", s.airT);
            pill(W * .5f, 128, n, b, WHITE, ICE, a * ss(.28f, .40f, s.airT));
        } else if (s.call.t < 2.1f && !s.call.a.empty()) {
            float t = s.call.t, c = a * ss(0, .10f, t) * (1 - ss(1.7f, 2.1f, t));
            pill(W * .5f, 128 - 10 * (1 - ss(0, .16f, t)), s.call.a, s.call.b, s.call.tone == 2 ? WARM : WHITE,
                 s.call.tone == 2 ? WHITE : ICE, c);
        }
        if (riding && !s.air && s.load > .04f) {
            const float lw = 132, x0 = (W - lw) * .5f;
            quad(x0 - 4, H - 86, lw + 8, 13, INK, a * .80f, 0, 6.5f);
            quad(x0, H - 82, mx(5, lw * s.load), 5, s.load > .98f ? ICE : WHITE, a, 0, 2.5f);
        } // the crouch filling up
        if (riding && s.grind >= 0) { // balance: keep the marker off the ends
            const float w = 300, x0 = (W - w) * .5f, y0 = H - 114, k = std::fabs(s.bal), hot = ss(.45f, .85f, k);
            snprintf(b, sizeof b, "+%s", Sim::commas(std::lround((120 + s.grindPts) * s.mult() / 10) * 10).c_str());
            pill(W * .5f, 128, Sim::railName(s.W->rails[(size_t)s.grind].type, s.slide), b, WHITE, ICE, a);
            quad(x0 - 14, y0 - 15, w + 28, 36, INK, a * .80f, 0, 18);
            quad(x0, y0, w, 6, WHITE, a * .28f, 0, 3);
            quad(x0 + w * .28f, y0, w * .44f, 6, ICE, a * .75f, 0, 3);
            quad(x0, y0, w * .10f, 6, WARM, a * .9f, 0, 3);
            quad(x0 + w * .90f, y0, w * .10f, 6, WARM, a * .9f, 0, 3);
            quad(W * .5f - 1, y0 - 5, 2, 16, WHITE, a * .8f, 0);
            const float mx_ = W * .5f + mx(-1, mn(1, s.bal)) * w * .5f, r = 9 + 3 * hot;
            quad(mx_ - r, y0 + 3 - r, 2 * r, 2 * r, hot > .5f ? WARM : WHITE, a, 0, r);
        }
        float lat = 0;
        bool off = false;
        const bool toPole = slalom && s.nextPole < npole, toGate = !slalom && !freeRide && s.racing() && s.nextGate < NGATE;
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
                pill(side < 0 ? 40 + w * .5f : W - 40 - w * .5f, 430, b, "", ICE, ICE, a * ptr);
            }
        } else
            ptr = 0;
        if (riding && s.grind < 0 && (race || s.play == PLAY_PRACTICE) && !fd.holding()) { // someone on your tail, out of sight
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
                quad(cx - w * .5f, H - 148, w, 38, INK, a * .80f, 0, 19);
                text(MED, cx - w * .5f + 18, H - 122, "↓", col, a);
                text(MED, cx - w * .5f + 42, H - 122, PEOPLE[near->who].name, col, a);
            }
        }
        const char* h = nullptr;
        const std::string steer = pad ? "Left stick" : opt->key(B_LEFT) + " " + opt->key(B_RIGHT), jump = pad ? pad->jump : opt->key(B_JUMP),
                          tuck = pad ? trig(false) : opt->key(B_TUCK), brake = pad ? trig(true) : opt->key(B_BRAKE),
                          back = pad ? pad->backflip : opt->key(B_BACKFLIP), front = pad ? pad->frontflip : opt->key(B_FRONTFLIP);
        const bool tips = opt->tips && !minimal;
        if (freeRide) {
        } else if (tips && riding && s.grind >= 0 && s.grinds <= 2) {
            snprintf(b, sizeof b, "%s to balance    Hold %s, then let go to hop off", steer.c_str(), jump.c_str());
            h = b;
        } else if (tips && riding && s.clock < 6 && CO.mode == MODE_PIPE) {
            snprintf(b, sizeof b, "Turn up the wall and let the lip throw you. Spin, flip and grab in the air");
            h = b;
        } else if (tips && riding && s.clock < 6 && CO.mode == MODE_AIR) {
            snprintf(b, sizeof b, "Tuck with %s. Hold %s, and let go at the lip. One jump, make it count", tuck.c_str(), jump.c_str());
            h = b;
        } else if (tips && riding && s.clock < 6 && CO.mode == MODE_PARK && !s.W->rails.empty()) {
            snprintf(b, sizeof b, "Jump on to rails. Land with %s held, or turned sideways, to slide", brake.c_str());
            h = b;
        } else
        if (s.offLine && riding && !slalom)
            h = lat < 0 ? "Off the line. Steer left, back to the gates."
                        : "Off the line. Steer right, back to the gates.";
        else if (tips && riding && !slalom && FORK_GATE >= 0 && s.p.z > GATES[(size_t)FORK_GATE].z - 88 && s.p.z < GATES[(size_t)FORK_GATE].z - 10 &&
                 s.nextGate <= FORK_GATE) {
            snprintf(b, sizeof b, "Gate %d     Gold left for air     ·     Blue right for speed", FORK_GATE + 1);
            h = b;
        }
        else if (tips && hints && s.phase == RIDE) {
            b[0] = 0;
            const float k0 = KICKS.empty() ? 1e6f : KICKS[0].z, d0 = DROPS.empty() ? 1e6f : DROPS[0].z;
            if (s.clock < 5.5f)
                snprintf(b, sizeof b, slalom ? "%s pass between each pair of poles    %s tuck for speed    %s brake"
                                             : "%s carve through the blue gates    %s tuck for speed    %s brake",
                         steer.c_str(), tuck.c_str(), brake.c_str());
            else if (s.p.z > k0 - 60 && s.p.z < k0)
                snprintf(b, sizeof b, "Hold %s to crouch, let go at the blue line to jump", jump.c_str());
            else if (s.p.z >= k0 && s.p.z < k0 + 96 && s.air && s.big && !s.flipN)
                snprintf(b, sizeof b, "Tap %s to backflip, %s to frontflip", back.c_str(), front.c_str());
            else if (s.p.z > d0 - 62 && s.p.z < d0 + 42)
                snprintf(b, sizeof b, "In the air: %s or %s to flip, %s to spin, hold %s to grab",
                         back.c_str(), front.c_str(), pad ? "left stick" : steer.c_str(), jump.c_str());
            if (*b)
                h = b;
        }
        if (h) {
            const int st = opt->bigTips ? MED : SMALL;
            const float tall = opt->bigTips ? 52.f : 44.f;
            float w = wid(st, h) + 44, q = (W - w) * .5f;
            quad(q, H - 20 - tall, w, tall, INK, a * .84f, 0, 8);
            text(st, q + 22, H - 20 - tall * .5f + (opt->bigTips ? 7.f : 6.f), h, WHITE, a);
        }
    }
    // Kept out of the recorded picture. The MP4 pass uses an empty UI batch.
    void clipActions(float a) {
        if (a < .01f)
            return;
        const bool ps = pad == &playstation;
        float x = 72;
        float y = 748;
        auto action = [&](const char* label, const char* key, Act act) {
            float width = wid(SMALL, label) + wid(KEY, key) + 54;
            if (x + width > W - 35 && x > 72) {
                x = 72;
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
        action("Replay", !pad ? "V" : ps ? "Square" : "X", A_WATCH);
        action("Save 16:9", !pad ? "E" : ps ? "Triangle" : "Y", A_SAVE);
        action("Save 9:16", !pad ? "P" : ps ? "L1 + Triangle" : "LB + Y", A_PORTRAIT);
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
    std::vector<std::pair<std::string, bool>> goals; // and whether each is done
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
            lab({"D-pad"}, "Look");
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
        text(BIG, x, 150, "Paused", WHITE, a);
        button(x, 192, "Resume", pad ? (focus == A_RESUME ? pad->jump : pad->menu) : "Esc", A_RESUME, a);
        float y = 304;
        auto row = [&](const std::string& t, const char* key, Act act) {
            F4 r = {x - 14, y - 29, 352, 42};
            if (pad ? focus == act : over(r))
                quad(r.x, r.y, r.z, r.w, pad ? ICE : WHITE, a * (pad ? .32f : .14f), 0, 8);
            text(MED, x, y, t, WHITE, a);
            if (!pad || focus == act)
                cap(x + 262, y - 1, pad ? pad->jump : key, a * .9f);
            if (a > .5f)
                hot.push_back({r, act});
            y += 44;
        };
        row("Restart", opt->key(B_RESTART).c_str(), A_RESTART);
        row("Main menu", "Home", A_MENU);
        row("Options", "O", A_OPTIONS);
        row("Photo mode", opt->key(B_PHOTO).c_str(), A_PHOTO);
        row("Quit", "Alt+F4", A_QUIT);
        if (pad) {
            float q = cap(x, y + 22, "↑ ↓", a);
            q += text(SMALL, q, y + 22, "Choose", WHITE, a) + 18;
            q = cap(q, y + 22, pad->back, a);
            text(SMALL, q, y + 22, "Resume", WHITE, a);
        }
        if (!goals.empty()) { // what there is to do here
            float gy = y + (pad ? 62.f : 26.f);
            text(MED, x, gy, "On this mountain", ICE, a);
            for (auto& g : goals) {
                gy += 30;
                quad(x, gy - 12, 14, 14, g.second ? ICE : WHITE, a * (g.second ? 1.f : .5f), g.second ? 0 : 5, 7, 1.4f);
                text(SMALL, x + 26, gy, g.first, WHITE, a * (g.second ? .6f : .95f));
            }
        }
        const float c = mx(520, W * .46f);
        float r = 136;
        auto ctl = [&](std::initializer_list<std::string> ks, const std::string& t) {
            float q = c;
            for (auto& s : ks)
                q = cap(q, r, s, a * .9f);
            text(SMALL, c + 152, r, t, WHITE, a * .95f);
            r += 46;
        };
        text(MED, c, r, "On the snow", ICE, a);
        r += 44;
        const std::string jump = pad ? pad->jump : opt->key(B_JUMP);
        if (pad)
            ctl({"Left stick"}, "Carve. The D-pad works too.");
        else
            ctl({opt->key(B_LEFT), opt->key(B_RIGHT)}, opt->bind[B_LEFT][1] && opt->bind[B_RIGHT][1] ? "Carve. " + opt->key(B_LEFT, 1) + " and " + opt->key(B_RIGHT, 1) + " work too." : "Carve");
        ctl({pad ? std::string(trig(false)) : opt->key(B_TUCK)}, "Tuck for speed, at the cost of turning");
        ctl({pad ? std::string(trig(true)) : opt->key(B_BRAKE)}, "Brake, and turn tighter");
        ctl({jump}, "Hold to crouch, let go to jump");
        ctl({pad ? std::string(trig(false)) : opt->key(B_TUCK), pad ? std::string(trig(true)) : opt->key(B_BRAKE)}, "Both at once: press on the tail. Steer to butter round.");
        r += 22;
        text(MED, c, r, "In the air", ICE, a);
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
        text(BIG, x, 92, "Options", WHITE, a);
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
            text(MED, q, 149, TAB_NAMES[i], sel ? WHITE : ICE, a * (sel ? 1.f : .72f));
            if (sel)
                quad(q, 160, w, 4, ICE, a, 0, 2);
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
                quad(whole.x, y + 2, whole.z, rh - 4, WHITE, a * .13f, 0, 8);
                quad(whole.x, y + 6, 5, rh - 12, ICE, a, 0, 2.5f);
            }
            text(MED, x, base, it.label, it.act == DO_RESET && !sel && it.kind == K_ACTION ? ICE : WHITE, la);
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
                text(SMALL, x + pw, base - 1, fitted(SMALL, opt->nowPlaying, pw - 230), ICE, a, 2);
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
            help = std::string("Press the key for ") + BIND_NAMES[os.capture] + ". Esc cancels";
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
        quad(x - 24, y - 22, w + 48, 556, INK, .66f * a, 0, 14);
        text(KEY, x, y + 8, "CONTROLLER", ICE, a, 0, 1.6f);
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
        dot(100, 24, 10 * u, WHITE, .8f), dot(100, 68, 10 * u, ICE, .95f), dot(78, 46, 10 * u, WHITE, .8f), dot(122, 46, 10 * u, WHITE, .8f);
        dot(-22, 34, 6 * u, WHITE, .7f), dot(22, 34, 6 * u, WHITE, .7f); // view and menu
        const std::pair<std::string, const char*> map[] = {{"Left stick", "Carve and spin"}, {"D-pad", "Carve, tuck, brake"},
                                                           {trig(l, false), "Tuck"}, {trig(l, true), "Brake"},
                                                           {l.jump, "Jump and grab"}, {std::string(l.backflip) + "  " + l.frontflip, "Flip back, front"},
                                                           {l.back, "Mark this spot"}, {pad == &playstation ? "Triangle" : "Y", "Back to the mark"},
                                                           {pad == &playstation ? "Square" : "X", "Replay"}, {l.menu, "Pause"}};
        float ry = y + 232;
        for (auto& m : map) {
            cap(x, ry, m.first, a * .95f);
            text(SMALL, x + 116, ry, m.second, WHITE, a);
            ry += 31;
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
            if (r.me) {
                quad(x - 12, y - 23, w + 24, 33, ICE, q * .24f, 0, 7);
                quad(x - 12, y - 23, 4, 33, ICE, q, 0, 2);
            }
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
        text(MED, x, 112, r.kicker, ICE, in);
        text(BIG, x, 172, r.head, WHITE, in);
        const float up = a * ss(.25f, .8f, t);
        const int bs = has(MARK, r.big) ? MARK : BIG;
        const float bw = text(bs, x - (bs == MARK ? 5 : 0), 298, r.big, WHITE, up);
        float below = 346;
        if (!r.note.empty()) { // beside the number where there is room, under it where there is not
            const float room = (tour ? tx : W - 40) - 30 - (x + bw + 26);
            if (wid(MED, r.note) < room)
                text(MED, x + bw + 26, 296, r.note, ICE, a * ss(.9f, 1.3f, t));
            else {
                text(MED, x, below, r.note, ICE, a * ss(.9f, 1.3f, t));
                below += 36;
            }
        }
        if (r.medal > 0 && r.medal < 4) {
            const float q = a * ss(.7f, 1.1f, t);
            medalDisc(x + 14, below - 7, 14, r.medal, q);
            text(MED, x + 40, below, std::string(medalName(r.medal)) + " medal", MEDAL_COL[r.medal], q);
        }
        const float top = 430, lw = 390;
        float fx = x;
        if (!r.rows.empty()) {
            text(KEY, x, top, r.rowsTitle, ICE, in, 0, 1.6f);
            table(r.rows, x, top + 36, lw, a, t, .35f);
            fx = x + lw + mn(90, mx(50, W * .05f));
        }
        float y = top + 36;
        for (size_t i = 0; i < r.facts.size() && i < 6; i++) {
            const float q = a * ss(.45f + .08f * i, .8f + .08f * i, t);
            text(SMALL, fx, y, r.facts[i].first, WHITE, q * .8f);
            text(MED, fx + 130, y, r.facts[i].second, WHITE, q);
            y += 34;
        }
        if (tour) {
            text(KEY, tx, 112, r.tourTitle, ICE, in, 0, 1.6f);
            table(r.tour, tx, 150, tw, a, t, .55f);
        }
        const float q = a * ss(.8f, 1.2f, t);
        const float end = button(x, 664, r.next, pad ? pad->jump : "Return", A_START, q);
        if (r.more) { // quieter than the way on
            const char* key = pad ? pad->back : "Home";
            const float mw = wid(MED, "Main menu"), w = mw + wid(KEY, key) + 66, bx = end + 16;
            const F4 box = {bx, 664, w, 56};
            const bool h = pad ? focus == A_MENU : over(box);
            quad(bx, 664, w, 56, INK, q * .6f, 0, 8);
            quad(bx, 664, w, 56, h ? ICE : WHITE, q * (h ? 1.f : .7f), 5, 8, 1.6f);
            text(MED, bx + 24, 699, "Main menu", WHITE, q);
            text(KEY, bx + 24 + mw + 18, 698, key, WHITE, q * .7f);
            if (q > .5f)
                hot.push_back({box, A_MENU});
        }
    }
};

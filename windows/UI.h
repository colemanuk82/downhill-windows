// DOWNHILL for Windows - titles, HUD, pause and results, following src/UI.h. Glyphs are set by Font.h into an atlas at exact pixel size; layout is in units of 1/900 of the height.
#pragma once
#include <map>
#include "../src/Controller.h"
#include "../src/Field.h"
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
    std::string upscaling = "DLSS: not available", generation = "Frame gen: not available"; // what the pause menu says
    UIBatch out;
    Menu menu;
    Board board;
    float gapShown = 0, gapAt = -9; // a time gap is held long enough to be read
    int gapWho = -2;
    std::map<uint32_t, Gl> gl[NSTYLE];
    float dig[NSTYLE] = {}, k = 0, W = 1600;
    int aw = 4096, ah = 0;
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
        if (out.atlas && std::fabs(scale - k) < k * .004f)
            return true;
        k = scale;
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
        for (int s = 0; s < NSTYLE; s++) {
            gl[s].clear();
            dig[s] = 0;
            faces.emplace_back(ST[s].font, ST[s].size * k);
            const Face& f = faces.back();
            std::vector<uint32_t> cs;
            if (ST[s].set)
                for (const char* c = ST[s].set; *c;)
                    cs.push_back(next(c));
            else {
                for (uint32_t c = 32; c < 127; c++)
                    cs.push_back(c);
                for (const char* c = "←→↑↓·–’×ÀÂÄÇÈÉÊÔÖÜàâäçèéêëîïôöùûü"; *c;)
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
            auto i = gl[s].find(ch);
            if (i != gl[s].end())
                w += (ch >= '0' && ch <= '9' ? dig[s] : i->second.adv) + track * k;
        }
        w -= track * k;
        if (!draw)
            return w / k;
        float cx = std::round(x * k - (align == 1 ? w * .5f : align == 2 ? w : 0)), by = std::round(y * k);
        for (const char* p = t.c_str(); *p;) {
            uint32_t ch = next(p);
            auto i = gl[s].find(ch);
            if (i == gl[s].end())
                continue;
            const Gl& g = i->second;
            bool d = ch >= '0' && ch <= '9';
            float o = d ? std::round((dig[s] - g.adv) * .5f) : 0;
            if (g.w > 3 && a > .003f)
                out.q.push_back({{cx + o + g.ox, by - g.oy - g.h, g.w, g.h},
                                 {g.u0, g.v0, g.u1, g.v1},
                                 {c.r, c.g, c.b, a},
                                 {1, 0, 0, 0}});
            cx += std::round((d ? dig[s] : g.adv) + track * k);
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
        W = 900.f * pw / ph;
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
            float ry = y + 80;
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
                ry += 38;
            };
            pick(menu.snow, menu.snowNote, !pad ? "C" : ps ? "Triangle" : "Y", A_SNOW);
            if (!menu.rivals.empty())
                pick(menu.rivals, "", !pad ? "V" : ps ? "Square" : "X", A_RIVALS);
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
        const float bx = button(x, 740, tour ? "Ride event" : "Start run", pad ? pad->jump : "Return", A_START, in);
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
            q = cap(q, y, "←", c);
            q = cap(q, y, "→", c);
        }
        lab("Carve");
        q = cap(q, y, pad ? pad->tuck : "↑", c);
        lab("Tuck");
        q = cap(q, y, pad ? pad->brake : "↓", c);
        lab("Brake");
        q = cap(q, y, pad ? pad->jump : "Space", c);
        lab("Jump");
        q = cap(q, y, pad ? pad->backflip : "Z", c);
        q = cap(q, y, pad ? pad->frontflip : "X", c);
        lab("Flip");
        q = cap(q, y, pad ? pad->menu : "Esc", c);
        lab("Pause");
    }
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
        const float w = 150, f = sat(s.boost / 2.6f);
        quad(x1 - w, y, w, 7, INK, a * .65f, 0, 3.5f);
        quad(x1 - w * f, y, w * f, 7, ICE, a, 0, 3.5f);
        text(KEY, x1 - w - 10, y + 8, "BOOST", ICE, a, 2, 1.4f);
    }
    void hud(const Sim& s, const Field& fd, const Ghost* gh, float a, bool hints, const Cam& cam, bool marked) {
        quad(0, 0, W, 190, INK, .70f * a, 2);
        const float m = 52;
        const bool race = s.play == PLAY_RACE, trial = s.play == PLAY_TRIAL, slalom = s.play == PLAY_SLALOM,
                   loose = s.play == PLAY_PRACTICE || s.play == PLAY_FREE, freeRide = s.play == PLAY_FREE;
        const int npole = (int)s.W->poles.size();
        halo = .42f;
        char b[128];
        if (s.clock < gapAt || s.phase == READY)
            gapAt = -9, gapWho = -2; // a restart
        snprintf(b, sizeof b, "%d", (int)std::lround(s.spd * 3.6f));
        const float kw = text(MED, W - m, 78, "km/h", WHITE, a, 2);
        text(BIG, W - m - kw - 9, 78, b, WHITE, a, 2);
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
                text(MED, q + 12, 111, b, WHITE, a);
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
                const float q = m + text(HUD, m, 122, b, gapShown <= 0 ? MINT : WARM, a);
                text(SMALL, q + 12, 120, "to your best", WHITE, a * .85f);
            } else if (!gh || gh->best.empty())
                text(SMALL, m, 110, "Set a time to race your ghost", WHITE, a * .85f);
        } else if (slalom) {
            float x = m + text(BIG, m, 78, clockS(s.clock), WHITE, a);
            if (s.penalty > 0) {
                snprintf(b, sizeof b, "+%d s", (int)std::lround(s.penalty));
                text(HUD, x + 16, 78, b, WARM, a);
            }
            snprintf(b, sizeof b, "Gate %d of %d", std::min(npole, s.nextPole + 1), npole);
            x = m + text(MED, m, 111, b, WHITE, a) + 18;
            if (s.missed) {
                snprintf(b, sizeof b, "%d missed", s.missed);
                text(MED, x, 111, b, WARM, a);
            }
        } else if (loose) { // no result to keep: only the spot to ride again
            const char* mk = !pad ? "Q" : pad->back;
            const char* rt = !pad ? "T" : pad == &playstation ? "Triangle" : "Y";
            auto spot = [&](float x, const char* key, const char* label, Act act, float q) {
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
        for (int i = 0; i < NDROP; i++) {
            float dz = s.p.z - DROPS[i].z, q = a * ss(-75, -50, dz) * (1 - ss(20, 42, dz));
            if (q > .01f)
                text(MED, W * .5f, 98, dropName(i), WHITE, q, 1, 1.2f);
        } // each named drop, as you come to it
        // the start: a count, then away
        if (race && fd.holding()) {
            const int n = std::max(1, std::min(3, (int)std::ceil(fd.count)));
            snprintf(b, sizeof b, "%d", n);
            const float fr = fd.count - std::floor(fd.count);
            text(MARK, W * .5f, 340, b, WHITE, a * (fd.count > 3 ? 1.f : .55f + .45f * fr), 1);
        } else if (race && s.phase == RIDE && s.clock < .8f)
            text(MARK, W * .5f, 340, "Go", ICE, a * (1 - ss(.55f, .8f, s.clock)), 1);
        halo = 0;
        const bool riding = s.phase == RIDE && s.tumbleT <= 0;
        if (riding && s.air && s.big && s.airT > .28f &&
            (s.call.t > .7f || s.call.t > s.airT)) { // in flight: what the trick is worth calling so far
            int hv = (int)std::lround(std::fabs(s.spin) / PI),
                fv = s.flipN ? std::max(1, (int)std::lround(std::fabs(s.flip) / (2 * PI))) : 0;
            std::string n = Sim::trickName(s.spin, hv, fv, s.flipDir > 0, s.grabT > .20f);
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
            quad(x0 - 4, 814, lw + 8, 13, INK, a * .80f, 0, 6.5f);
            quad(x0, 818, mx(5, lw * s.load), 5, s.load > .98f ? ICE : WHITE, a, 0, 2.5f);
        } // the crouch filling up
        if (riding && s.grind >= 0) { // balance: keep the marker off the ends
            const float w = 300, x0 = (W - w) * .5f, y0 = 786, k = std::fabs(s.bal), hot = ss(.45f, .85f, k);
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
                quad(cx - w * .5f, 752, w, 38, INK, a * .80f, 0, 19);
                text(MED, cx - w * .5f + 18, 778, "↓", col, a);
                text(MED, cx - w * .5f + 42, 778, PEOPLE[near->who].name, col, a);
            }
        }
        const char* h = nullptr;
        if (freeRide) {
        } else if (riding && s.grind >= 0 && s.grinds <= 2) {
            snprintf(b, sizeof b, "%s to balance    Hold %s, then let go to hop off", pad ? "Left stick" : "← →", pad ? pad->jump : "Space");
            h = b;
        } else if (riding && s.clock < 6 && CO.mode == MODE_PIPE) {
            snprintf(b, sizeof b, "Turn up the wall and let the lip throw you. Spin, flip and grab in the air");
            h = b;
        } else if (riding && s.clock < 6 && CO.mode == MODE_AIR) {
            snprintf(b, sizeof b, "Tuck with %s. Hold %s, and let go at the lip. One jump, make it count", pad ? pad->tuck : "↑", pad ? pad->jump : "Space");
            h = b;
        } else if (riding && s.clock < 6 && CO.mode == MODE_PARK && !s.W->rails.empty()) {
            snprintf(b, sizeof b, "Jump on to rails. Land with %s held, or turned sideways, to slide", pad ? pad->brake : "↓");
            h = b;
        } else
        if (s.offLine && riding && !slalom)
            h = lat < 0 ? "Off the line. Steer left, back to the gates."
                        : "Off the line. Steer right, back to the gates.";
        else if (riding && !slalom && FORK_GATE >= 0 && s.p.z > GATES[(size_t)FORK_GATE].z - 88 && s.p.z < GATES[(size_t)FORK_GATE].z - 10 &&
                 s.nextGate <= FORK_GATE) {
            snprintf(b, sizeof b, "Gate %d     Gold left for air     ·     Blue right for speed", FORK_GATE + 1);
            h = b;
        }
        else if (hints && s.phase == RIDE) {
            b[0] = 0;
            const float k0 = KICKS.empty() ? 1e6f : KICKS[0].z, d0 = DROPS.empty() ? 1e6f : DROPS[0].z;
            if (s.clock < 5.5f)
                snprintf(b, sizeof b, slalom ? "%s pass between each pair of poles    %s tuck for speed    %s brake"
                                             : "%s carve through the blue gates    %s tuck for speed    %s brake",
                         pad ? "Left stick" : "← →", pad ? pad->tuck : "↑", pad ? pad->brake : "↓");
            else if (s.p.z > k0 - 60 && s.p.z < k0)
                snprintf(b, sizeof b, "Hold %s to crouch, let go at the blue line to jump", pad ? pad->jump : "Space");
            else if (s.p.z >= k0 && s.p.z < k0 + 96 && s.air && s.big && !s.flipN)
                snprintf(b, sizeof b, "Tap %s to backflip, %s to frontflip", pad ? pad->backflip : "Z",
                         pad ? pad->frontflip : "X");
            else if (s.p.z > d0 - 62 && s.p.z < d0 + 42)
                snprintf(b, sizeof b, "In the air: %s or %s to flip, %s to spin, hold %s to grab",
                         pad ? pad->backflip : "Z", pad ? pad->frontflip : "X", pad ? "left stick" : "← →",
                         pad ? pad->jump : "Space");
            if (*b)
                h = b;
        }
        if (h) {
            float w = wid(SMALL, h) + 44, q = (W - w) * .5f;
            quad(q, 836, w, 44, INK, a * .84f, 0, 8);
            text(SMALL, q + 22, 864, h, WHITE, a);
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
    void pause(float a, bool muted) {
        quad(0, 0, W, 900, INK, .74f * a, 0);
        const float x = 72;
        text(BIG, x, 250, "Paused", WHITE, a);
        button(x, 292, "Resume", pad ? (focus == A_RESUME ? pad->jump : pad->menu) : "Esc", A_RESUME, a);
        float y = 404;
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
        row("Restart", "R", A_RESTART);
        row("Main menu", "Home", A_MENU);
        row(muted ? "Sound off" : "Sound on", "M", A_MUTE);
        row("Full screen", "F11", A_FULL);
        row(upscaling, "F2", A_DLSS);
        row(generation, "F3", A_GENERATE);
        row("Quit", "Alt+F4", A_QUIT);
        if (pad) {
            float q = cap(x, y + 22, "↑ ↓", a);
            q += text(SMALL, q, y + 22, "Choose", WHITE, a) + 18;
            q = cap(q, y + 22, pad->back, a);
            text(SMALL, q, y + 22, "Resume", WHITE, a);
        }
        const float c = mx(520, W * .46f);
        float r = 236;
        auto ctl = [&](std::initializer_list<const char*> ks, const char* t) {
            float q = c;
            for (auto s : ks)
                q = cap(q, r, s, a * .9f);
            text(SMALL, c + 152, r, t, WHITE, a * .95f);
            r += 46;
        };
        text(MED, c, r, "On the snow", ICE, a);
        r += 44;
        if (pad)
            ctl({"Left stick"}, "Carve. The D-pad works too.");
        else
            ctl({"←", "→"}, "Carve. A and D work too.");
        ctl({pad ? pad->tuck : "↑"}, "Tuck for speed, at the cost of turning");
        ctl({pad ? pad->brake : "↓"}, "Brake, and turn tighter");
        ctl({pad ? pad->jump : "Space"}, "Hold to crouch, let go to jump");
        r += 22;
        text(MED, c, r, "In the air", ICE, a);
        r += 44;
        if (pad)
            ctl({"Left stick"}, "Spin. Let go and the board squares up.");
        else
            ctl({"←", "→"}, "Spin. Let go and the board squares up.");
        ctl({pad ? pad->jump : "Space"}, "Hold to grab, for as long as you dare");
        ctl({pad ? pad->backflip : "Z", pad ? pad->frontflip : "X"},
            "Backflip, frontflip. Hold on for a double in big air.");
        r += 22;
        text(SMALL, c, r, "Gates in a row raise the multiplier on everything, tricks included.", WHITE, a * .85f);
        r += 28;
        if (FORK_GATE >= 0) {
            char f[96];
            snprintf(f, sizeof f, "Both lines count at gate %d. Gold leads to the taller kicker.", FORK_GATE + 1);
            text(SMALL, c, r, f, WHITE, a * .85f);
        }
    }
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

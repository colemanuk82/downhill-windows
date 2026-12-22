// DOWNHILL - titles, HUD, pause and results. Glyphs are set by CoreText into an atlas at exact pixel size; layout is in units of 1/900 of the height.
#pragma once
#include <map>
#include "Controller.h"
#include "Renderer.h"

struct Best {
    long score = 0;
    float time = 0;
    bool fresh = false;
};
struct Col {
    float r, g, b;
};
static const Col INK = {.040f, .068f, .110f}, WHITE = {1, 1, 1}, ICE = {.70f, .86f, 1.0f}, WARM = {1.0f, .70f, .52f};

struct UI {
    enum Style { MARK, BIG, HUD, MED, SMALL, KEY, NSTYLE };
    struct Gl {
        float u0, v0, u1, v1, ox, oy, w, h, adv;
    };
    id<MTLDevice> dev = nil;
    UIBatch out;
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
        } ST[NSTYLE] = {{"Futura-Medium", 132, "DOWNHIL"},    {"AvenirNext-DemiBold", 50, nullptr},
                        {"AvenirNext-DemiBold", 34, nullptr}, {"AvenirNext-DemiBold", 20, nullptr},
                        {"AvenirNext-Medium", 17, nullptr},   {"AvenirNext-DemiBold", 14, nullptr}};
        struct Job {
            int st;
            uint32_t ch;
            id line;
            float x, y, ox, oy;
        };
        std::vector<Job> jobs;
        int px = 2, py = 2, row = 0;
        for (int s = 0; s < NSTYLE; s++) {
            gl[s].clear();
            dig[s] = 0;
            CTFontRef f = CTFontCreateWithName((__bridge CFStringRef)[NSString stringWithUTF8String:ST[s].font],
                                               ST[s].size * k, nullptr);
            std::vector<uint32_t> cs;
            if (ST[s].set)
                for (const char* c = ST[s].set; *c;)
                    cs.push_back(next(c));
            else {
                for (uint32_t c = 32; c < 127; c++)
                    cs.push_back(c);
                for (const char* c = "←→↑↓·–’×⌘⌃"; *c;)
                    cs.push_back(next(c));
            }
            for (uint32_t ch : cs) {
                unichar u = (unichar)ch;
                NSString* str = [NSString stringWithCharacters:&u length:1];
                NSDictionary* at =
                    @{(id)kCTFontAttributeName : (__bridge id)f,
                      (id)kCTForegroundColorFromContextAttributeName : @YES};
                CTLineRef l = CTLineCreateWithAttributedString(
                    (__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:str attributes:at]);
                double adv = CTLineGetTypographicBounds(l, nullptr, nullptr, nullptr);
                CGRect b = CTLineGetBoundsWithOptions(l, kCTLineBoundsUseGlyphPathBounds);
                if (CGRectIsNull(b) || CGRectIsInfinite(b))
                    b = CGRectZero;
                float x0 = std::floor((float)b.origin.x) - 1, y0 = std::floor((float)b.origin.y) - 1;
                int w = (int)std::ceil(b.origin.x + b.size.width - x0) + 2,
                    h = (int)std::ceil(b.origin.y + b.size.height - y0) + 2;
                if (px + w + 2 > aw) {
                    px = 2;
                    py += row + 2;
                    row = 0;
                }
                gl[s][ch] = {(float)px, (float)py, (float)(px + w), (float)(py + h), x0,
                             y0,        (float)w,  (float)h,        (float)adv};
                if (ch >= '0' && ch <= '9')
                    dig[s] = mx(dig[s], (float)adv);
                jobs.push_back({s, ch, (__bridge_transfer id)l, (float)px, (float)py, x0, y0});
                px += w + 2;
                row = std::max(row, h);
            }
            CFRelease(f);
        }
        ah = std::min(8192, py + row + 4);
        std::vector<uint8_t> bits((size_t)aw * ah, 0);
        CGColorSpaceRef g = CGColorSpaceCreateDeviceGray();
        CGContextRef c = CGBitmapContextCreate(bits.data(), (size_t)aw, (size_t)ah, 8, (size_t)aw, g,
                                               (CGBitmapInfo)kCGImageAlphaNone);
        CGColorSpaceRelease(g);
        if (!c)
            return false;
        CGContextSetGrayFillColor(c, 1, 1);
        CGContextSetShouldSmoothFonts(c, false);
        for (auto& j : jobs) {
            const Gl& q = gl[j.st][j.ch];
            CGContextSetTextPosition(c, j.x - j.ox, ah - (j.y + q.h) - j.oy);
            CTLineDraw((__bridge CTLineRef)j.line, c);
        }
        CGContextRelease(c);
        MTLTextureDescriptor* d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatR8Unorm
                                                                                     width:(NSUInteger)aw
                                                                                    height:(NSUInteger)ah
                                                                                 mipmapped:NO];
        d.usage = MTLTextureUsageShaderRead;
        d.storageMode = MTLStorageModeShared;
        id<MTLTexture> t = [dev newTextureWithDescriptor:d];
        [t replaceRegion:MTLRegionMake2D(0, 0, (NSUInteger)aw, (NSUInteger)ah)
             mipmapLevel:0
               withBytes:bits.data()
             bytesPerRow:(NSUInteger)aw];
        for (auto& m : gl)
            for (auto& p : m) {
                Gl& q = p.second;
                q.u0 /= aw;
                q.u1 /= aw;
                q.v0 /= ah;
                q.v1 /= ah;
            }
        out.atlas = t;
        return t != nil;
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
        int m = (int)(t / 60);
        snprintf(b, sizeof b, "%d:%04.1f", m, t - m * 60);
        return b;
    }

    // ------------------------------------------------ screens
    void title(float a, const Best& best, float t) {
        const float x = 72;
        float in = a * ss(.1f, 1.1f, t);
        quad(0, 380, W, 520, INK, .80f * a, 3);
        quad(0, 0, W * .62f, 900, INK, .26f * a, 4);
        text(MARK, x - 7, 650, "DOWNHILL", WHITE, in, 0, 9);
        float cw = text(MED, x, 694, COURSE, ICE, in);
        text(SMALL, x + cw + 20, 694, "Steer through the blue gates, hit the jumps, land facing downhill.", WHITE,
             in * .95f);
        button(x, 722, "Start run", pad ? pad->jump : "Return", A_START, in);
        float y = 848, q = x, b = in * .95f;
        auto lab = [&](const char* s) { q += text(SMALL, q + 2, y, s, WHITE, b * .9f) + 26; };
        if (pad)
            q = cap(q, y, "Left stick", b);
        else {
            q = cap(q, y, "←", b);
            q = cap(q, y, "→", b);
        }
        lab("Carve");
        q = cap(q, y, pad ? pad->tuck : "↑", b);
        lab("Tuck");
        q = cap(q, y, pad ? pad->brake : "↓", b);
        lab("Brake");
        q = cap(q, y, pad ? pad->jump : "Space", b);
        lab("Hold, then release to jump");
        q = cap(q, y, pad ? pad->backflip : "Z", b);
        q = cap(q, y, pad ? pad->frontflip : "X", b);
        lab("Flip in the air");
        if (pad) {
            q = cap(q, y, pad->menu, b);
            lab("Pause");
        }
        if (best.score > 0) {
            text(SMALL, W - 72, 822, "Personal best", WHITE, b * .85f, 2);
            text(MED, W - 72, 848, Sim::commas(best.score) + "  ·  " + clockS(best.time), WHITE, b, 2);
        }
    }
    void frameRate(double fps, int w, int h) {
        char label[64];
        if (fps > 0)
            snprintf(label, sizeof label, "%.1f fps   ·   %d × %d", fps, w, h);
        else
            snprintf(label, sizeof label, "Measuring fps");
        float width = wid(SMALL, label) + 32;
        const float y = 138;
        quad(50, y, width, 36, INK, .8f, 0, 8);
        text(SMALL, 66, y + 24, label, WHITE, 1);
    }
    void hud(const Sim& s, float a, bool hints, const Cam& cam) {
        quad(0, 0, W, 190, INK, .70f * a, 2);
        const float m = 52;
        halo = .42f;
        text(BIG, m, 78, Sim::commas(s.score), WHITE, a);
        char b[128];
        float x = m;
        if (s.mult() > 1) {
            snprintf(b, sizeof b, "×%.1f", s.mult());
            x += text(MED, x, 110, b, ICE, a) + 14;
        }
        snprintf(b, sizeof b, "%d of %d gates", s.gatesHit, NGATE);
        text(MED, x, 110, b, WHITE, a);
        snprintf(b, sizeof b, "%d", (int)std::lround(s.spd * 3.6f));
        float kw = text(MED, W - m, 78, "km/h", WHITE, a, 2);
        text(BIG, W - m - kw - 9, 78, b, WHITE, a, 2);
        text(MED, W - m, 110, clockS(s.clock), WHITE, a * .95f, 2);
        const float pw = mn(420, W * .3f), px = (W - pw) * .5f, py = 58, f = sat(s.p.z / Z_FINISH);
        quad(px, py, pw, 3, WHITE, a * .30f, 0, 1.5f);
        quad(px, py, pw * f, 3, WHITE, a * .95f, 0, 1.5f);
        for (int i = 0; i < NGATE; i++)
            quad(px + pw * GATES[i].z / Z_FINISH - 1, py - 5, 2, 4, i < s.nextGate ? ICE : WHITE,
                 a * (i < s.nextGate ? .9f : .5f), 0);
        quad(px + pw * f - 5.5f, py - 4, 11, 11, WHITE, a, 0, 5.5f);
        for (int i = 0; i < NDROP; i++) {
            float dz = s.p.z - DROPS[i].z, q = a * ss(-75, -50, dz) * (1 - ss(20, 42, dz));
            if (q > .01f)
                text(MED, W * .5f, 98, dropName(i), WHITE, q, 1, 1.2f);
        } // each named drop, as you come to it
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
        float lat = 0;
        bool off = false;
        if (riding && s.nextGate < NGATE) { // the next gate, pointed to only when it has left the picture
            const Gate& rightGate = s.W->gates[s.nextGate];
            const Gate& g =
                s.nextGate == FORK_GATE && std::fabs(s.p.x - s.W->alternate.x) < std::fabs(s.p.x - rightGate.x)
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
        const char* h = nullptr;
        if (s.offLine && riding)
            h = lat < 0 ? "Off the line. Steer left, back to the gates."
                        : "Off the line. Steer right, back to the gates.";
        else if (riding && s.p.z > 399 && s.p.z < 477 && s.nextGate <= FORK_GATE)
            h = "Gate 8     Gold left for air     ·     Blue right for speed";
        else if (hints && s.phase == RIDE) {
            b[0] = 0;
            if (s.clock < 5.5f)
                snprintf(b, sizeof b, "%s carve through the blue gates    %s tuck for speed    %s brake",
                         pad ? "Left stick" : "← →", pad ? pad->tuck : "↑", pad ? pad->brake : "↓");
            else if (s.p.z > 112 && s.p.z < 172)
                snprintf(b, sizeof b, "Hold %s to crouch, let go at the blue line to jump", pad ? pad->jump : "Space");
            else if (s.p.z >= 172 && s.p.z < 268 && s.air && s.big && !s.flipN)
                snprintf(b, sizeof b, "Tap %s to backflip, %s to frontflip", pad ? pad->backflip : "Z",
                         pad ? pad->frontflip : "X");
            else if (s.p.z > 268 && s.p.z < 372)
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
            F4 r = {x - 14, y - 30, 270, 46};
            if (pad ? focus == act : over(r))
                quad(r.x, r.y, r.z, r.w, pad ? ICE : WHITE, a * (pad ? .32f : .14f), 0, 8);
            text(MED, x, y, t, WHITE, a);
            if (!pad || focus == act)
                cap(x + 190, y - 1, pad ? pad->jump : key, a * .9f);
            if (a > .5f)
                hot.push_back({r, act});
            y += 50;
        };
        row("Restart", "R", A_RESTART);
        row(muted ? "Sound off" : "Sound on", "M", A_MUTE);
        row("Full screen", "⌃⌘F", A_FULL);
        row("Quit", "⌘Q", A_QUIT);
        if (pad) {
            float q = cap(x, y + 22, "↑ ↓", a);
            q += text(SMALL, q, y + 22, "Choose", WHITE, a) + 18;
            q = cap(q, y + 22, pad->back, a);
            text(SMALL, q, y + 22, "Resume", WHITE, a);
        }
        const float c = mx(480, W * .46f);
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
        text(SMALL, c, r, "Both lines count at gate 8. Gold leads to the taller kicker.", WHITE, a * .85f);
    }
    void results(const Sim& s, float a, float t, const Best& best) {
        quad(0, 0, W * .80f, 900, INK, .80f * a, 4);
        quad(0, 0, W * .52f, 900, INK, .22f * a, 4);
        const float x = 72;
        float up = ss(.15f, 1.35f, t);
        const char* line = s.score > 52000   ? "First descent"
                           : s.score > 34000 ? "The line of the day"
                           : s.score > 18000 ? "Clean lines"
                           : s.score > 8000  ? "Finding the flow"
                                             : "Down in one piece";
        text(HUD, x, 206, line, WHITE, a);
        float w = text(BIG, x, 276, Sim::commas((long)(s.score * (double)up)), WHITE, a);
        if (best.fresh)
            text(MED, x + w + 20, 273, "Personal best", ICE, a * ss(1.2f, 1.6f, t));
        else if (best.score > 0)
            text(SMALL, x + w + 20, 273, "Best " + Sim::commas(best.score), WHITE, a * .8f * ss(1.2f, 1.6f, t));
        float y = 344;
        int i = 0;
        auto row = [&](const std::string& l, const std::string& v, const std::string& n) {
            float q = a * ss(.35f + .11f * i, .70f + .11f * i, t);
            i++;
            text(SMALL, x, y, l, WHITE, q * .85f);
            text(MED, x + 150, y, v, WHITE, q);
            if (!n.empty())
                text(SMALL, x + 262, y, n, ICE, q * .95f);
            y += 42;
        };
        row("Run", COURSE, "");
        row("Time", clockS(s.clock), s.timeBonus ? "+" + Sim::commas(s.timeBonus) : "");
        row("Gates", std::to_string(s.gatesHit) + " / " + std::to_string(NGATE), "");
        row("Tricks", Sim::commas(s.trickScore),
            s.flips ? std::to_string(s.flips) + (s.flips > 1 ? " flips landed" : " flip landed") : "");
        row("Best trick", s.bestTrick ? Sim::commas(s.bestTrick) : "None",
            s.bestAt >= 0 ? s.bestName + ", " + dropName(s.bestAt) : s.bestName);
        row("Top speed", std::to_string((int)std::lround(s.maxSpeed * 3.6f)), "km/h");
        row("Falls", std::to_string(s.crashes), s.cleanBonus ? "Clean run +" + Sim::commas(s.cleanBonus) : "");
        button(x, y + 14, "Ride again", pad ? pad->jump : "Return", A_START, a * ss(.8f, 1.2f, t));
    }
};

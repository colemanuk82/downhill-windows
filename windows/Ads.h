// DOWNHILL for Windows - artwork for the made-up firms in src/Sponsors.h. Marks are drawn from simple shapes at start-up, names are set
// in the game's own lettering, and all of it goes into one picture that boards, ramps, banners and clothes share.
#pragma once
#include "../src/Sponsors.h"
#include "Font.h"
#include "AdFonts.inc"

struct AdArt {
    static const int W = 4096, H = 4096; // from the top: boards, marks, names, race banners, shaped boards, posters (Sponsors.h has the list)
    // How each firm likes to be seen: its lettering, how its name is written, what is behind it, the outline of its shaped board
    struct Look {
        const unsigned char* font;
        const char* name;
        int pattern, shape;
        float size, wobble, shadow; // of the lettering; how far its letters dance; a second colour behind it, to the lower right
    };
    static const Look& look(int s) {
        static const Look L[NSPONSOR] = {
            {AD_Righteous, "South Face", 0, 0, 1, 0, .05f},     {AD_Chango, "Pink Cow", 1, 1, .95f, .04f, 0},
            {AD_Bangers, "BLURTON!", 2, 2, 1.25f, .05f, .07f},  {AD_Lobster, "Lobster", 3, 3, 1.25f, 0, .04f},
            {AD_Audiowide, "SlowPro", 4, 4, 1, 0, 0},           {AD_RubikWetPaint, "SOAKLEY", 5, 5, 1.05f, 0, 0},
            {AD_Limelight, "Slowsilver", 6, 6, 1.05f, 0, 0},    {AD_Pacifico, "Caravans", 7, 7, 1.05f, 0, 0},
            {AD_RacingSansOne, "SALMONE", 8, 8, 1.15f, 0, .05f}, {AD_KronaOne, "flatagonia", 9, 9, 1, 0, 0},
            {AD_BlackOpsOne, "SKIDON'T", 10, 10, 1.1f, 0, 0},   {AD_Bungee, "WOBBLERONE", 11, 11, 1, .12f, .05f},
            {AD_Cinzel, "Rolax", 12, 12, 1.15f, 0, 0},          {AD_RubikBubbles, "Not A Yeti", 13, 13, 1.1f, .05f, 0},
            {AD_Fascinate, "Volcalm", 14, 14, 1.2f, 0, 0},      {AD_Rye, "HOWDI", 15, 15, 1.05f, 0, .05f}};
        return L[s];
    }
    std::vector<uint8_t> px = std::vector<uint8_t>((size_t)W * H * 4, 0);
    struct P { float x, y; };
    typedef const float* Col;
    static constexpr Col HOLE = nullptr;
    int bx = 0, by = 0, bw = 0, bh = 0; // the cell being drawn on
    float ox = 0, oy = 0, k = 1;        // where a mark's 0..1 square lies in it, and its size in pixels

    void cell(int x, int y, int w, int h) { bx = x, by = y, bw = w, bh = h; }
    void put(int x, int y, Col c, float a) {
        if (x < 0 || y < 0 || x >= bw || y >= bh || a <= 0)
            return;
        uint8_t* o = &px[((size_t)(by + y) * W + bx + x) * 4];
        a = std::min(a, 1.f);
        if (c == HOLE) { // cut away what is there
            uint8_t& o = px[((size_t)(by + y) * W + bx + x) * 4 + 3];
            o = (uint8_t)std::lround(o * (1 - a));
            return;
        }
        const float was = o[3] / 255.f, now = a + was * (1 - a);
        for (int i = 0; i < 3; i++)
            o[i] = (uint8_t)std::lround(255 * std::clamp((c[i] * a + o[i] / 255.f * was * (1 - a)) / now, 0.f, 1.f));
        o[3] = (uint8_t)std::lround(255 * now);
    }
    template <class D> void shape(float x0, float y0, float x1, float y1, Col c, D dist) { // dist in the mark's units, less than none inside
        const int X0 = (int)std::floor(ox + x0 * k) - 1, X1 = (int)std::ceil(ox + x1 * k) + 1, Y0 = (int)std::floor(oy + y0 * k) - 1, Y1 = (int)std::ceil(oy + y1 * k) + 1;
        for (int y = std::max(0, Y0); y < std::min(bh, Y1); y++)
            for (int x = std::max(0, X0); x < std::min(bw, X1); x++)
                put(x, y, c, .5f - dist((x + .5f - ox) / k, (y + .5f - oy) / k) * k);
    }
    void oval(float cx, float cy, float rx, float ry, Col c, float turn = 0) {
        const float s = std::sin(turn), q = std::cos(turn), r = std::max(rx, ry);
        shape(cx - r, cy - r, cx + r, cy + r, c, [=](float x, float y) {
            const float a = ((x - cx) * q + (y - cy) * s) / rx, b = (-(x - cx) * s + (y - cy) * q) / ry, l = std::sqrt(a * a + b * b);
            const float g = std::sqrt(a * a / (rx * rx) + b * b / (ry * ry));
            return g > 0 ? l * (l - 1) / g : -std::min(rx, ry);
        });
    }
    void line(P a, P b, float w, Col c) {
        w *= .5f;
        shape(std::min(a.x, b.x) - w, std::min(a.y, b.y) - w, std::max(a.x, b.x) + w, std::max(a.y, b.y) + w, c, [=](float x, float y) { return seg(x, y, a, b) - w; });
    }
    static float seg(float x, float y, P a, P b) {
        const float ux = b.x - a.x, uy = b.y - a.y, t = std::clamp(((x - a.x) * ux + (y - a.y) * uy) / (ux * ux + uy * uy + 1e-9f), 0.f, 1.f);
        return std::hypot(x - a.x - ux * t, y - a.y - uy * t);
    }
    void path(const std::vector<P>& p, float w, Col c) {
        for (size_t i = 1; i < p.size(); i++)
            line(p[i - 1], p[i], w, c);
    }
    void arc(float cx, float cy, float r, float a0, float a1, float w, Col c) { // radians, clockwise from the right
        std::vector<P> p;
        for (int i = 0; i <= 14; i++) {
            const float a = a0 + (a1 - a0) * i / 14;
            p.push_back({cx + r * std::cos(a), cy + r * std::sin(a)});
        }
        path(p, w, c);
    }
    void poly(const std::vector<P>& p, Col c, float round = 0) {
        float x0 = 9, y0 = 9, x1 = -9, y1 = -9;
        for (const P& q : p)
            x0 = std::min(x0, q.x), x1 = std::max(x1, q.x), y0 = std::min(y0, q.y), y1 = std::max(y1, q.y);
        shape(x0 - round, y0 - round, x1 + round, y1 + round, c, [&](float x, float y) {
            float d = 9;
            bool in = false;
            for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
                d = std::min(d, seg(x, y, p[i], p[j]));
                if ((p[i].y > y) != (p[j].y > y) && x < (p[j].x - p[i].x) * (y - p[i].y) / (p[j].y - p[i].y) + p[i].x)
                    in = !in;
            }
            return (in ? -d : d) - round;
        });
    }
    void rect(float x, float y, float w, float h, Col c, float round = 0) {
        poly({{x + round, y + round}, {x + w - round, y + round}, {x + w - round, y + h - round}, {x + round, y + h - round}}, c, round);
    }

    // The mark, in a square of size s at (x, y) of the cell. f, i, t: the firm's three colours, or others that suit what it is on.
    void mark(int id, float x, float y, float s, Col f, Col i, Col t, bool alone = false) {
        ox = x, oy = y, k = s;
        static const float white[3] = {.98f, .98f, .97f}, dark[3] = {.09f, .08f, .11f};
        switch (id) {
        case SP_SOUTHFACE: // a peak in sunglasses, with the sun on it
            oval(.72f, .27f, .17f, .17f, t);
            for (int n = 0; n < 7; n++) {
                const float a = -2.5f + n * .52f;
                line({.72f + .22f * std::cos(a), .27f + .22f * std::sin(a)}, {.72f + .28f * std::cos(a), .27f + .28f * std::sin(a)}, .035f, t);
            }
            poly({{.06f, .88f}, {.40f, .20f}, {.56f, .46f}, {.66f, .38f}, {.94f, .88f}}, i, .02f);
            rect(.24f, .50f, .20f, .13f, t, .04f), rect(.50f, .50f, .20f, .13f, t, .04f), line({.42f, .53f}, {.52f, .53f}, .03f, t);
            arc(.47f, .67f, .12f, .35f, 2.8f, .035f, t);
            break;
        case SP_PINKCOW: // her face, chewing
            oval(.16f, .36f, .14f, .075f, i, .35f), oval(.84f, .36f, .14f, .075f, i, -.35f);
            path({{.33f, .24f}, {.27f, .14f}, {.32f, .07f}}, .06f, white), path({{.67f, .24f}, {.73f, .14f}, {.68f, .07f}}, .06f, white);
            oval(.50f, .43f, .27f, .29f, t), oval(.63f, .33f, .10f, .13f, i, .3f);
            oval(.50f, .71f, .29f, .20f, i), oval(.40f, .68f, .035f, .05f, t), oval(.60f, .68f, .035f, .05f, t);
            arc(.54f, .74f, .10f, .5f, 2.2f, .028f, t);
            oval(.40f, .42f, .04f, .055f, dark), oval(.62f, .42f, .04f, .055f, dark);
            path({{.62f, .82f}, {.76f, .86f}, {.88f, .80f}}, .025f, dark), oval(.90f, .79f, .05f, .05f, white);
            break;
        case SP_BLURTON: // a shout with a board in it
            oval(.50f, .43f, .44f, .34f, i), poly({{.26f, .66f}, {.20f, .94f}, {.50f, .74f}}, i);
            line({.27f, .55f}, {.73f, .31f}, .15f, f), line({.38f, .56f}, {.36f, .43f}, .045f, t), line({.64f, .43f}, {.62f, .30f}, .045f, t);
            break;
        case SP_LOBSTER: // a claw held up
            line({.44f, .95f}, {.48f, .68f}, .17f, i), line({.36f, .80f}, {.56f, .83f}, .035f, f);
            oval(.44f, .47f, .25f, .27f, i, .3f), oval(.33f, .27f, .12f, .23f, i, -.25f), oval(.68f, .33f, .10f, .24f, i, .35f);
            poly({{.44f, .47f}, {.40f, .06f}, {.62f, .12f}}, alone ? HOLE : f), oval(.36f, .30f, .035f, .035f, t), oval(.41f, .39f, .028f, .028f, t);
            break;
        case SP_SLOWPRO: // a snail with a lens for a shell
            line({.12f, .80f}, {.80f, .80f}, .13f, t), line({.80f, .78f}, {.85f, .48f}, .11f, t);
            line({.84f, .46f}, {.77f, .28f}, .03f, t), line({.87f, .46f}, {.94f, .29f}, .03f, t), oval(.77f, .27f, .035f, .035f, i), oval(.94f, .28f, .035f, .035f, i);
            oval(.43f, .48f, .31f, .31f, i), oval(.43f, .48f, .24f, .24f, f), oval(.43f, .48f, .19f, .19f, i), oval(.43f, .48f, .09f, .09f, t), oval(.36f, .40f, .05f, .05f, white);
            break;
        case SP_SOAKLEY: // goggles full of water
            rect(.02f, .36f, .96f, .12f, t), rect(.10f, .22f, .80f, .46f, i, .18f), oval(.50f, .72f, .10f, .10f, alone ? HOLE : f);
            rect(.17f, .29f, .66f, .32f, f, .13f), poly({{.19f, .47f}, {.35f, .43f}, {.50f, .48f}, {.65f, .43f}, {.81f, .47f}, {.77f, .56f}, {.23f, .56f}}, t, .03f);
            oval(.24f, .86f, .045f, .06f, i), poly({{.20f, .85f}, {.24f, .74f}, {.28f, .85f}}, i), oval(.74f, .90f, .035f, .045f, i), poly({{.71f, .89f}, {.74f, .80f}, {.77f, .89f}}, i);
            break;
        case SP_SLOWSILVER: // an hour glass, in no hurry
            rect(.18f, .06f, .64f, .09f, i, .03f), rect(.18f, .85f, .64f, .09f, i, .03f);
            poly({{.25f, .16f}, {.75f, .16f}, {.72f, .34f}, {.54f, .50f}, {.72f, .66f}, {.75f, .84f}, {.25f, .84f}, {.28f, .66f}, {.46f, .50f}, {.28f, .34f}}, i);
            poly({{.31f, .20f}, {.69f, .20f}, {.67f, .32f}, {.50f, .46f}, {.33f, .32f}}, white);
            poly({{.33f, .68f}, {.50f, .54f}, {.67f, .68f}, {.69f, .80f}, {.31f, .80f}}, white);
            poly({{.35f, .30f}, {.65f, .30f}, {.50f, .45f}}, t), poly({{.31f, .80f}, {.50f, .72f}, {.69f, .80f}}, t);
            break;
        case SP_CARAVANS: // a little caravan
            rect(.06f, .24f, .76f, .48f, i, .16f), rect(.06f, .50f, .76f, .09f, t), rect(.16f, .32f, .22f, .15f, f, .03f), rect(.52f, .32f, .17f, .38f, f, .03f);
            line({.80f, .70f}, {.97f, .70f}, .04f, i), line({.95f, .70f}, {.95f, .82f}, .03f, i), oval(.40f, .76f, .13f, .13f, dark), oval(.40f, .76f, .06f, .06f, f);
            break;
        case SP_SALMONE: // jumping
            arc(.50f, .98f, .42f, 3.6f, 5.85f, .05f, t);
            oval(.52f, .42f, .33f, .15f, i, -.55f), poly({{.27f, .58f}, {.06f, .56f}, {.24f, .84f}}, i, .01f), poly({{.42f, .33f}, {.50f, .16f}, {.60f, .27f}}, i, .01f);
            arc(.60f, .37f, .13f, .1f, 1.6f, .025f, t), oval(.70f, .29f, .028f, .028f, t);
            for (int n = 0; n < 3; n++)
                oval(.20f + .27f * n, .90f - .05f * (n & 1), .035f, .05f, t);
            break;
        case SP_FLATAGONIA: // the range
            oval(.50f, .50f, .45f, .45f, t), oval(.70f, .34f, .09f, .09f, f);
            poly({{.42f, .60f}, {.48f, .55f}, {.54f, .60f}}, i, .01f), rect(.07f, .59f, .86f, .05f, i), rect(.13f, .70f, .74f, .04f, i), rect(.23f, .80f, .54f, .035f, i);
            break;
        case SP_SKIDONT: // a sled, and the way it came
            path({{.10f, .92f}, {.22f, .80f}, {.12f, .70f}, {.26f, .60f}}, .035f, i), path({{.20f, .95f}, {.32f, .83f}, {.22f, .72f}, {.34f, .63f}}, .035f, i);
            poly({{.30f, .52f}, {.56f, .46f}, {.66f, .30f}, {.80f, .42f}, {.90f, .56f}, {.72f, .64f}, {.34f, .64f}}, t, .02f), line({.62f, .32f}, {.56f, .22f}, .035f, i);
            line({.40f, .74f}, {.88f, .74f}, .05f, i), line({.88f, .74f}, {.97f, .66f}, .05f, i), line({.52f, .64f}, {.48f, .74f}, .04f, i), line({.76f, .62f}, {.80f, .74f}, .04f, i);
            break;
        case SP_WOBBLERONE: // three peaks, one going over
            poly({{.04f, .84f}, {.20f, .42f}, {.36f, .84f}}, i, .015f), poly({{.34f, .84f}, {.52f, .30f}, {.68f, .84f}}, i, .015f), poly({{.68f, .82f}, {.96f, .52f}, {.95f, .87f}}, t, .015f);
            arc(.80f, .52f, .20f, 3.7f, 5.4f, .028f, t), arc(.80f, .52f, .28f, 3.9f, 5.2f, .028f, t);
            break;
        case SP_ROLAX: // a watch asleep
            rect(.36f, .02f, .28f, .96f, t, .05f), oval(.50f, .50f, .36f, .36f, i), oval(.50f, .50f, .29f, .29f, f), rect(.85f, .46f, .07f, .08f, i, .02f);
            arc(.39f, .47f, .07f, .3f, 2.8f, .03f, i), arc(.61f, .47f, .07f, .3f, 2.8f, .03f, i), arc(.50f, .60f, .06f, .3f, 2.8f, .03f, i);
            break;
        case SP_NOTAYETI: // in disguise
            for (int n = 0; n < 12; n++) {
                const float a = n * .5236f;
                oval(.50f + .30f * std::cos(a), .53f + .32f * std::sin(a), .13f, .13f, t);
            }
            oval(.50f, .53f, .33f, .35f, t), oval(.50f, .53f, .23f, .23f, f);
            oval(.40f, .47f, .085f, .085f, i), oval(.60f, .47f, .085f, .085f, i), oval(.40f, .47f, .055f, .055f, t), oval(.60f, .47f, .055f, .055f, t), oval(.41f, .48f, .025f, .025f, i), oval(.61f, .48f, .025f, .025f, i);
            line({.47f, .46f}, {.53f, .46f}, .025f, i), oval(.41f, .64f, .11f, .045f, i, -.25f), oval(.59f, .64f, .11f, .045f, i, .25f);
            rect(.30f, .10f, .40f, .10f, i, .02f), rect(.22f, .19f, .56f, .05f, i, .02f);
            break;
        case SP_VOLCALM: // smoking gently, eyes shut
            poly({{.08f, .88f}, {.36f, .40f}, {.64f, .40f}, {.92f, .88f}}, i, .02f), oval(.50f, .40f, .15f, .045f, f);
            arc(.40f, .62f, .06f, .3f, 2.8f, .03f, f), arc(.60f, .62f, .06f, .3f, 2.8f, .03f, f), arc(.50f, .70f, .09f, .5f, 2.6f, .03f, f);
            oval(.50f, .27f, .06f, .045f, t), oval(.58f, .17f, .08f, .06f, t), oval(.48f, .08f, .06f, .045f, t);
            break;
        default: // a car in a hat
            rect(.08f, .54f, .84f, .22f, i, .08f), poly({{.26f, .56f}, {.34f, .38f}, {.68f, .38f}, {.78f, .56f}}, i, .02f), poly({{.33f, .53f}, {.38f, .42f}, {.49f, .42f}, {.49f, .53f}}, f), poly({{.54f, .53f}, {.54f, .42f}, {.65f, .42f}, {.71f, .53f}}, f);
            oval(.27f, .77f, .10f, .10f, t), oval(.74f, .77f, .10f, .10f, t), oval(.27f, .77f, .045f, .045f, i), oval(.74f, .77f, .045f, .045f, i);
            oval(.51f, .32f, .27f, .05f, t), poly({{.38f, .30f}, {.41f, .13f}, {.51f, .17f}, {.61f, .13f}, {.64f, .30f}}, t, .02f), rect(.38f, .24f, .26f, .04f, f);
        }
    }
    static float width(const Face& f, const char* s, float gap) {
        float w = -gap;
        for (; *s; s++)
            w += f.advance((uint32_t)(unsigned char)*s) + gap;
        return w;
    }
    // a line of lettering no wider than w, on the base line y; bold thickens every stroke by so much. Returns how wide it came out
    float word(const char* face, float size, const char* s, float x, float y, float w, float bold, Col c, bool centre, float track = .04f) {
        float wide = 0;
        {
            Face f(face, size);
            wide = width(f, s, size * track);
        }
        if (wide > w)
            size *= w / wide;
        Face f(face, size);
        wide = width(f, s, size * track);
        if (centre)
            x += (w - wide) * .5f;
        std::vector<uint8_t> g((size_t)bw * bh, 0);
        const int R = (int)std::ceil(bold * size);
        for (int dy = -R; dy <= R; dy++)
            for (int dx = -R; dx <= R; dx++) {
                if (dx * dx + dy * dy > R * R)
                    continue;
                float q = x + dx;
                for (const char* t = s; *t; t++) {
                    f.draw((uint32_t)(unsigned char)*t, g.data(), bw, bh, std::floor(q), y + dy);
                    q += f.advance((uint32_t)(unsigned char)*t) + size * track;
                }
            }
        for (int j = 0; j < bh; j++)
            for (int i = 0; i < bw; i++)
                if (g[(size_t)j * bw + i])
                    put(i, j, c, g[(size_t)j * bw + i] / 255.f);
        return wide;
    }
    // the name in the firm's own lettering, in the middle of a strip w wide whose base line is y
    void name(int id, const char* text, float size, float x, float y, float w, Col c, Col back) {
        const Look& l = look(id);
        stbtt_fontinfo f{};
        stbtt_InitFont(&f, l.font, 0);
        size *= l.size;
        float wide = 0, sc = 0;
        for (int go = 0; go < 2; go++) {
            sc = stbtt_ScaleForMappingEmToPixels(&f, size);
            wide = 0;
            for (const char* t = text; *t; t++) {
                int a, b;
                stbtt_GetCodepointHMetrics(&f, *t, &a, &b);
                wide += a * sc + size * .02f;
            }
            if (wide > w)
                size *= w / wide * .995f;
        }
        x += (w - wide) * .5f;
        for (int pass = l.shadow > 0 && back ? 0 : 1; pass < 2; pass++) {
            float q = x;
            for (int n = 0; text[n]; n++) {
                int a, b, gw = 0, gh = 0, gx = 0, gy = 0;
                stbtt_GetCodepointHMetrics(&f, text[n], &a, &b);
                const float dy = l.wobble * size * std::sin(n * 2.1f + 1) + (pass ? 0 : l.shadow * size), dx = pass ? 0 : l.shadow * size;
                if (unsigned char* g = stbtt_GetCodepointBitmap(&f, sc, sc, text[n], &gw, &gh, &gx, &gy)) {
                    for (int j = 0; j < gh; j++)
                        for (int i = 0; i < gw; i++)
                            if (g[j * gw + i])
                                put((int)(q + dx) + gx + i, (int)(y + dy) + gy + j, pass ? c : back, g[j * gw + i] / 255.f);
                    stbtt_FreeBitmap(g, nullptr);
                }
                q += a * sc + size * .02f;
            }
        }
    }
    static float noise(float x, float y) { // soft lumps, about 0..1
        auto at = [](int i, int j) {
            uint32_t h = (uint32_t)i * 0x9E3779B1u ^ (uint32_t)j * 0x85EBCA77u;
            h ^= h >> 15, h *= 0x2c1b3c6du, h ^= h >> 12, h *= 0x297a2d39u, h ^= h >> 15;
            return (h & 0xffff) / 65535.f;
        };
        const int i = (int)std::floor(x), j = (int)std::floor(y);
        float u = x - i, v = y - j;
        u = u * u * (3 - 2 * u), v = v * v * (3 - 2 * v);
        return (at(i, j) * (1 - u) + at(i + 1, j) * u) * (1 - v) + (at(i, j + 1) * (1 - u) + at(i + 1, j + 1) * u) * v;
    }
    // what is behind the lettering, 0..1: how much of the second colour there is at a point, in units of a board's height
    static float pattern(int p, float x, float y, float wide) {
        auto edge = [](float d) { return std::clamp(d * 60 + .5f, 0.f, 1.f); }; // d in heights, over none inside
        auto saw = [](float t) { return std::fabs(t - std::floor(t) - .5f) * 2; };
        switch (p) {
        case 0: { // rays from the corner
            const float a = std::atan2(y - .35f, x - .45f) * 14 / 6.2832f;
            return edge((saw(a) - .5f) * std::hypot(x - .45f, y - .35f) * .22f);
        }
        case 1: return edge((noise(x * 2.6f + 3, y * 2.6f) - .60f) * .3f); // patches of a cow
        case 2: { // comic dots, larger to the right
            const float g = 11, u = x * g + (int)std::floor(y * g) % 2 * .5f, d = std::hypot(u - std::floor(u) - .5f, y * g - std::floor(y * g) - .5f);
            return edge((.08f + .40f * x / wide - d) / g);
        }
        case 3: return edge((saw(y * 4 + .22f * std::sin(x * 7)) - .62f) * .12f);                    // waves
        case 4: return edge((saw(std::hypot(x - wide * .86f, y - .5f) * 4.5f) - .5f) * .11f);        // rings
        case 5: return edge(.10f + .28f * noise(x * 7, 1) * noise(x * 7, 5) * 2 - y);                // running down from the top
        case 6: return edge((saw(x * 9) - .55f) * .055f);                                             // pinstripes
        case 7: return y > .60f && y < .70f ? 1.f : y > .74f && y < .80f ? .7f : y > .84f && y < .87f ? .4f : 0.f; // the line round a caravan
        case 8: { // scales
            const float g = 6, r = std::floor(y * g), u = x * g + ((int)r & 1) * .5f, d = std::hypot(u - std::floor(u) - .5f, y * g - r);
            return edge((.08f - std::fabs(d - .5f)) / g);
        }
        case 9: return edge((saw(y * 3.4f + .5f * noise(x * 1.3f, y * .6f)) - .86f) * .15f); // contours, far apart
        case 10: return y < .11f || y > .89f ? edge((saw((x + y) * 3.2f) - .5f) * .15f) : 0.f; // hazard tape
        case 11: { // peaks, row over row
            const float g = 4, r = std::floor(y * g), v = y * g - r;
            return edge((v - saw(x * g * .5f + ((int)r & 1) * .5f)) / g * .7f);
        }
        case 12: return edge((.12f - std::min(saw((x + y) * 3 + .5f), saw((x - y) * 3 + .5f))) * .16f); // engine turned
        case 13: { // snow
            const float g = 6, i = std::floor(x * g), j = std::floor(y * g), a = noise(i * 7.3f, j * 3.1f), b = noise(i * 2.9f + 40, j * 8.7f);
            return edge((.10f + .10f * a - std::hypot(x * g - i - .3f - .4f * a, y * g - j - .3f - .4f * b)) / g);
        }
        case 14: return edge((noise(x * 3, y * 2.2f + 9) - .62f) * .3f) + .5f * edge((noise(x * 3, y * 2.2f + 9) - .5f) * .3f) * (1 - edge((noise(x * 3, y * 2.2f + 9) - .62f) * .3f)); // wax in a lamp
        default: { // a checked shirt
            return .5f * (saw(x * 4) > .5f) + .5f * (saw(y * 4) > .5f);
        }
        }
    }
    static float box(float x, float y, float hx, float hy, float r) { // under none inside
        const float a = std::fabs(x) - hx + r, b = std::fabs(y) - hy + r;
        return std::hypot(std::max(a, 0.f), std::max(b, 0.f)) + std::min(std::max(a, b), 0.f) - r;
    }
    // the outline of a shaped board: x, y in heights from its middle, a its half width. Under none inside
    static float outline(int s, float x, float y, float a) {
        const float hy = .48f;
        a -= .02f;
        switch (s) {
        case 0: return std::max(box(x, y, a, hy, .06f), -(y + hy + .02f - .16f * std::fabs(std::sin(x * 3.1f)) * (y < 0)) * .5f); // peaks along the top
        case 1: return box(x, y, a, hy, .47f);                                                                                // a pill
        case 2: { // a burst
            const float an = std::atan2(y * a / hy, x), z = std::fabs(an * 11 / 3.14159f - std::floor(an * 11 / 3.14159f) - .5f) * 2;
            return (std::sqrt(x * x / (a * a) + y * y / (hy * hy)) - .84f - .15f * z) * hy;
        }
        case 3: return (std::sqrt(x * x / (a * a) + y * y / (hy * hy)) - 1) * hy;                                              // an oval
        case 4: return std::min(box(x, y, a - .3f, hy * .8f, .1f), std::hypot(std::fabs(x) - (a - .45f), y) - hy);            // a lens at each end
        case 5: return box(x, y, a, hy * (.88f + .11f * std::sin(x * 6)), .2f);                                               // rippling
        case 6: return std::max(box(x, y, a, hy, .02f), hy * .55f - std::hypot(std::fabs(x) - a - .1f, std::fabs(y) - hy * 0) * 1.f + 0.f); // bitten at the ends
        case 7: return box(x, y, a, hy, .24f);
        case 8: return std::max(std::max(std::fabs(y) - hy, x - a + std::fabs(y) * 1.1f), -(x + a - std::fabs(hy - std::fabs(y)) * .7f)); // a fish of an arrow
        case 9: return box(x, y + 0, a, hy * .82f, .02f);                                                                     // long and low
        case 10: return std::max(std::fabs(y) - hy, std::fabs(x + y * .5f) - a + .26f);                                       // leaning
        case 11: return std::max(box(x, y, a, hy, 0), -(hy - .13f + .13f * std::fabs(std::fmod(std::fabs(x) * 2.4f, 2.f) - 1) * -1 + .13f + y * 1.f - 0.02f)); // a saw's edge
        case 12: return std::max(box(x, y, a, hy, .02f), .16f - std::hypot(std::fabs(x) - a, std::fabs(y) - hy));             // a ticket
        case 13: { // a cloud
            float d = box(x, y, a - .22f, .30f, .1f);
            for (int i = -6; i <= 6; i++)
                d = std::min(d, std::hypot(x - i * (a - .24f) / 6, std::fabs(y) - .24f) - .23f);
            return d;
        }
        case 14: return std::max(box(x, y, a, hy, .1f), std::fabs(x) - a + .34f * (.5f - y));                                 // wide at the foot
        default: return std::max(box(x, y, a, hy, 0), std::max(std::fabs(x) - a + .2f - 0.f, 0.f) * 0 + (std::fabs(x) - a + .22f - std::fabs(y) * .46f)); // a ribbon's tails
        }
    }
    // the ground of a piece: its colour, its pattern at strength m, and a line round the edge. shape -1 is a plain rectangle
    void ground(int id, Col f, Col p, Col edge, float m, int shape, float line) {
        const float a = .5f * bw / bh, hh = (float)bh;
        for (int y = 0; y < bh; y++)
            for (int x = 0; x < bw; x++) {
                const float u = (x + .5f) / hh, v = (y + .5f) / hh, d = shape < 0 ? -std::min(std::min(u, 2 * a - u), std::min(v, 1 - v)) : outline(shape, u - a, v - .5f, a);
                if (d * hh > 1)
                    continue;
                const float t = m * std::clamp(pattern(look(id).pattern, u, v, 2 * a), 0.f, 1.f), e = std::clamp((d + line) * hh + .5f, 0.f, 1.f);
                float c[3];
                for (int i = 0; i < 3; i++) {
                    c[i] = f[i] + (p[i] - f[i]) * t;
                    c[i] += (edge[i] - c[i]) * e;
                }
                put(x, y, c, .5f - d * hh);
            }
    }
    AdArt() {
        for (int s = 0; s < NSPONSOR; s++) {
            const Sponsor& p = SPONSORS[s];
            const Look& l = look(s);
            const float loud = l.pattern == 7 || l.pattern == 10 ? .95f : l.pattern == 15 ? .55f : .42f;
            cell((s % 4) * 1024, (s / 4) * 256, 1024, 256); // a board
            ground(s, p.face, l.pattern == 10 ? p.ink : p.third, p.ink, loud * (l.pattern == 7 ? .8f : 1.f), -1, .035f);
            mark(s, 34, 34, 188, p.face, p.ink, p.third);
            name(s, l.name, 136, 250, 156, 740, p.ink, p.third);
            word("Nunito-DemiBold", 44, p.line, 250, 214, 740, .012f, p.ink, true, 0);
            cell(s * 256, 1024, 256, 256); // the mark: clear pixels keep the ink's colour, so that small copies have no dark edge
            clear(p.ink);
            mark(s, 18, 18, 220, p.face, p.ink, p.third, true);
            cell((s % 8) * 512, 1280 + (s / 8) * 128, 512, 128); // the name
            clear(p.ink);
            name(s, l.name, 100, 14, 92, 480, p.ink, nullptr);
            cell((s % 4) * 1024, 1536 + (s / 4) * 128, 1024, 128); // the race banner
            ground(s, p.face, l.pattern == 10 ? p.ink : p.third, p.ink, loud * .7f, -1, .05f);
            mark(s, 20, 14, 100, p.face, p.ink, p.third), mark(s, 904, 14, 100, p.face, p.ink, p.third);
            name(s, p.race, 74, 140, 88, 744, p.ink, nullptr);
            cell((s % 4) * 1024, 2048 + (s / 4) * 256, 1024, 256); // a board cut to a shape, in the colours the other way about
            clear(p.ink);
            ground(s, p.ink, p.face, p.third, .16f, l.shape, .04f);
            name(s, l.name, 140, 150, l.pattern == 10 ? 176.f : 172.f, 724, p.face, nullptr);
            cell((s % 8) * 512, 3072 + (s / 8) * 512, 512, 512); // a poster
            const bool swap = s % 3 == 1; // some on the second colour, some on the first
            Col g = swap ? p.face : p.third, h = swap ? p.third : p.face;
            ground(s, g, h, p.ink, .8f, -1, .03f);
            ox = oy = 0, k = 1;
            oval(256, 200, 172, 172, p.face), oval(256, 200, 172, 172, p.face);
            mark(s, 116, 60, 280, p.face, p.ink, p.third);
            ox = oy = 0, k = 1;
            rect(0, 388, 512, 124, p.ink);
            name(s, l.name, 96, 20, 476, 472, p.face, nullptr);
        }
    }
    void clear(Col c) {
        for (int y = 0; y < bh; y++)
            for (int x = 0; x < bw; x++)
                for (int i = 0; i < 3; i++)
                    px[((size_t)(by + y) * W + bx + x) * 4 + i] = (uint8_t)std::lround(c[i] * 255);
    }
};

// DOWNHILL for Windows - stickers and shouting words, the pieces of the loud look. This is read inside struct UI (UI.h), so these are
// its members. Everything is in the UI's units, 900 to the screen's height.
    //   plate(x, y, w, h, colour, a)              a slanted sticker with torn edges, halftone and a hard shadow
    //   panel(x, y, w, h, a)                      a dark board to put a list on, taped along the top
    //   shout(x, baseline, size, text, colour, a) big outlined display lettering; returns its width (shoutWide asks without drawing)
    //   heading(x, baseline, text, a)             a page's name, on a stroke of spray paint
    //   selRow(rect, a)                           the picked row: a yellow sticker that jumps. Write on it in INK
    //   chip(x, baseline, text, colour, a)        a small label on its own sticker; returns its width
    //   stamp(cx, cy, text, colour, a, age)       a rubber stamp that slams down; age in seconds since it did
    //   slot(x, y, size, a)                       a square holder for something carried (items); draw it, then the thing and its count
    //   focusDial(cx, cy, r, left, state, a)      a round gauge: how much is left, and ready, in use or filling again
    loud::Start loudStart;
    int loudY = -1;       // where the lettering sheet lies in the atlas
    float clock = 0;      // seconds, for what moves in the menus
    float picked = -1e9f, pickedAt = -9; // where the picked row was, and when it moved there
    bool still() const { return opt->calm != 0; }
    void turn(float angle, float skew) { // of the quad just laid
        if (!out.q.empty())
            out.q.back().t.x = angle, out.q.back().t.y = skew;
    }
    // a torn sticker. tone: how strong the halftone at its right end; rough: how torn; edge: the ink round it
    void plate(float x, float y, float w, float h, Col c, float a, float skew = .14f, float angle = 0, float tone = 1, float rough = 1, float edge = 3, bool shadow = true) {
        if (a <= .003f || w <= 0)
            return;
        const float tear = mn(7.f, h * .12f) * rough, pitch = tone > 0 ? 9.f : 0.f;
        if (shadow) {
            quad(x + 6, y + 7, w, h, INK, a * .55f, 8, 3, 0);
            out.q.back().t = {angle, skew, 0, 0}, out.q.back().k.w = tear * k;
        }
        quad(x, y, w, h, c, a, 8, 3, pitch);
        if (!out.q.empty())
            out.q.back().t = {angle, skew, mn(1.f, tone), edge * k}, out.q.back().k.w = tear * k;
    }
    void panel(float x, float y, float w, float h, float a, Col tape = loud::PINK) {
        plate(x, y, w, h, loud::NIGHT, a * .90f, 0, 0, 0, .8f, 0);
        plate(x + 10, y - 5, mn(w * .45f, 220.f), 10, tape, a, .3f, 0, 0, .5f, 0, false);
    }
    void spray(float cx, float cy, float rx, float ry, Col c, float a, float seed = 0) {
        quad(cx - rx, cy - ry, 2 * rx, 2 * ry, c, a, 9, 0, 0);
        if (!out.q.empty())
            out.q.back().t = {0, 0, seed, 0};
    }
    void burst(float cx, float cy, float r, Col c, float a, int points = 14, float angle = 0) {
        quad(cx - r, cy - r, 2 * r, 2 * r, c, a, 11, 0, 0);
        if (!out.q.empty())
            out.q.back().k.y = (float)points, out.q.back().t = {angle, 0, 0, 0};
    }
    void flames(float x, float y, float w, float h, float a, float time) { // licking up from the foot of the box
        quad(x, y, w, h, loud::ORANGE, a, 10, 0, 0);
        if (!out.q.empty())
            out.q.back().t = {0, 0, still() ? 0.f : (float)std::fmod(time, 64.f), w / mx(1.f, h)};
    }

    // ---- lettering. size: of the em; a capital of the comic face stands .68 of it, a fat one .70
    struct Shout {
        int face = loud::BANGERS, align = 0; // 0 from x, 1 about it, 2 ending at it
        float edge = .075f, drop = .075f;    // the ink round the letters and their shadow, in ems
        float skew = 0, angle = 0, gloss = .8f, track = .01f;
        float fill = 1;      // how much of the letter is coloured, from the foot; the rest is left dark
        Col ring = {0, 0, 0}; // a second line outside the ink, when ringW is more than nought
        float ringW = 0;
    };
    static Shout inked() { // ink on a bright sticker: an edge or a shadow of ink would only thicken it into mud
        Shout s;
        s.edge = 0, s.drop = 0, s.gloss = 0, s.track = .03f;
        return s;
    }
    float shoutWide(float size, const std::string& t, int face = loud::BANGERS, float track = .01f) const {
        const loud::Sheet& sh = loud::sheet();
        const float u = size / loud::EM[face];
        float w = 0;
        for (const char* p = t.c_str(); *p;) {
            const uint32_t ch = next(p);
            auto i = sh.g[face].find(ch);
            if (i == sh.g[face].end())
                continue;
            w += (ch >= '0' && ch <= '9' ? sh.dig[face] * size : i->second.adv * u) + track * size;
        }
        return mx(0, w - (t.empty() ? 0 : track * size));
    }
    float shout(float x, float y, float size, const std::string& t, Col c, float a, const Shout& how) {
        const loud::Sheet& sh = loud::sheet();
        const int F = how.face;
        const float u = size / loud::EM[F], wide = shoutWide(size, t, F, how.track);
        if (a <= .003f || loudY < 0)
            return wide;
        const float x0 = x - (how.align == 1 ? wide * .5f : how.align == 2 ? wide : 0), most = loud::SPREAD[F] * u - 1.f;
        const float cs = std::cos(how.angle), sn = std::sin(how.angle), mid = y - sh.cap[F] * size * .5f;
        // one layer of the whole line at a time, so that no letter's ink lies on its neighbour's colour
        auto layer = [&](float grow, Col col, float al, float ox, float oy, float gloss, float fill) {
            float pen = x0;
            for (const char* p = t.c_str(); *p;) {
                const uint32_t ch = next(p);
                auto i = sh.g[F].find(ch);
                if (i == sh.g[F].end())
                    continue;
                const loud::Glyph& g = i->second;
                const bool d = ch >= '0' && ch <= '9';
                const float adv = d ? sh.dig[F] * size : g.adv * u, in = d ? (sh.dig[F] * size - g.adv * u) * .5f : 0;
                if (g.w) {
                    const float gw = g.w * u, gh = g.h * u;
                    float cx = pen + in + g.ox * u + gw * .5f, cy = y + g.oy * u + gh * .5f;
                    cx -= how.skew * (cy - mid);
                    const float rx = cx - (x0 + wide * .5f), ry = cy - mid; // about the middle of the line
                    cx = x0 + wide * .5f + rx * cs - ry * sn + ox, cy = mid + rx * sn + ry * cs + oy;
                    float cut = 0;
                    if (fill < 1) { // of the letter itself, not of the room round it
                        const float spread = loud::SPREAD[F] / g.h, top = 1 - spread;
                        cut = fill <= 0 ? 2.f : top - (top - spread) * fill;
                    }
                    out.q.push_back({{(cx - gw * .5f) * k, (cy - gh * .5f) * k, gw * k, gh * k},
                                     {(float)g.x / aw, (float)(loudY + g.y) / ah, (float)(g.x + g.w) / aw, (float)(loudY + g.y + g.h) / ah},
                                     {col.r, col.g, col.b, al},
                                     {7, 2 * loud::SPREAD[F] * u * k, mn(grow * size, most) * k, loud::SPREAD[F] * .55f / ah},
                                     {how.angle, how.skew, gloss, cut}});
                }
                pen += adv + how.track * size;
            }
        };
        if (how.drop > 0)
            layer(how.edge + how.ringW, INK, a * .6f, how.drop * size * .7f, how.drop * size, 0, 1);
        if (how.ringW > 0)
            layer(how.edge + how.ringW, how.ring, a, 0, 0, 0, 1);
        if (how.edge > 0)
            layer(how.edge, INK, a, 0, 0, 0, 1);
        if (how.fill < 1) {
            layer(0, loud::UNLIT, a, 0, 0, 0, 1);
            if (how.fill > 0)
                layer(0, c, a, 0, 0, how.gloss, how.fill);
        } else
            layer(0, c, a, 0, 0, how.gloss, 1);
        return wide;
    }
    float shout(float x, float y, float size, const std::string& t, Col c, float a, int align = 0) {
        Shout how;
        how.align = align;
        return shout(x, y, size, t, c, a, how);
    }
    // the size at which a line is no wider than room
    float shoutFit(float size, const std::string& t, float room, int face = loud::BANGERS) const {
        const float w = shoutWide(size, t, face);
        return w > room ? size * room / w : size;
    }
    float heading(float x, float y, const std::string& t, float a, Col c = loud::YELLOW, float size = 92) {
        const float w = shoutWide(size, t);
        spray(x + w * .5f, y - size * .28f, w * .66f + 40, size * .55f, loud::PINK, a * .85f, (float)t.size());
        plate(x - 14, y - size * .34f, w + 46, size * .40f, loud::NIGHT, a * .92f, .5f, -.012f, .6f, 1, 0, false);
        Shout how;
        how.skew = .06f, how.angle = -.018f;
        shout(x, y, size, t, c, a, how);
        return w;
    }
    void selRow(F4 r, float a, Col c = loud::YELLOW) {
        if (a <= .003f)
            return;
        const float key = r.y + r.x * 4096;
        if (std::fabs(key - picked) > .5f)
            picked = key, pickedAt = clock;
        const float age = clock - pickedAt, hop = still() ? 0.f : std::exp(-age * 11) * std::cos(age * 30);
        const float beat = still() ? 0.f : std::sin(clock * 5) * .5f + .5f;
        const float gx = hop * 16, gy = hop * 5;
        plate(r.x - 8 - gx, r.y - gy, r.z + 16 + 2 * gx, r.w + 2 * gy, loud::PINK, a, .22f, -.012f, 0, 1, 0, false);
        plate(r.x - gx * .5f, r.y - gy * .5f + 2, r.z + gx, r.w + gy - 4, c, a, .18f, -.006f, .5f, .7f, 3);
        const float ax = r.x - 30 - 5 * beat - gx;
        burst(ax, r.y + r.w * .5f, 13 + 2 * beat, loud::PINK, a, 5, still() ? 0.f : clock * 1.5f);
    }
    void slot(float x, float y, float size, float a) {
        plate(x, y, size, size, loud::NIGHT, a * .90f, .07f, -.03f, 0, .5f, 3);
        quad(x + 5, y + 5, size - 10, size - 10, loud::YELLOW, a * .9f, 5, 10, 3);
        turn(-.03f, .07f);
    }
    enum Dial { DIAL_READY, DIAL_ON, DIAL_FILLING };
    void focusDial(float cx, float cy, float r, float left, int state, float a) {
        const Col c = state == DIAL_ON ? loud::YELLOW : state == DIAL_READY ? loud::CYAN : loud::VIOLET;
        const float beat = state == DIAL_READY && !still() ? 1 + .06f * std::sin(clock * 5) : 1.f;
        quad(cx - r - 4, cy - r - 4, 2 * r + 8, 2 * r + 8, INK, a * .85f, 0, r + 4);
        for (int i = 0; i < 20; i++) { // round from the top
            const float at = i * 6.2831853f / 20, d = r * .76f * beat;
            const bool full = i < (int)std::ceil(sat(left) * 20 - .001f);
            quad(cx + std::sin(at) * d - 3, cy - std::cos(at) * d - 5, 6, 10, full ? c : loud::UNLIT, a, 0, 2);
            turn(at, 0);
        }
        quad(cx - r * .34f, cy - r * .34f, r * .68f, r * .68f, c, a * (state == DIAL_FILLING ? .35f : 1.f), 0, r * .34f);
    }
    // a heading over a list: a small pink sticker
    float label(float x, float y, const std::string& t, float a, int align = 0, Col c = loud::PINK) { return chip(x, y, t, c, a, 23, align); }
    // a button: a lime sticker that turns yellow and jumps when it is the one. Returns how wide its word is
    float wordWide(const std::string& t) const { return shoutWide(38, t); }
    void buttonPlate(F4 r, const std::string& t, Col c, bool lit, float a) {
        const float beat = lit && !still() ? std::sin(clock * 7) * 1.6f : 0.f;
        plate(r.x - beat, r.y - beat, r.z + 2 * beat, r.w + 2 * beat, c, a, .16f, -.008f, .7f, .7f, 3);
        Shout how;
        how.edge = 0, how.drop = 0, how.gloss = 0, how.skew = .06f;
        shout(r.x + 24, r.y + r.w * .5f + 13, 38, t, INK, a, how);
    }
    // the dressing of a menu: torn tape along the top and the foot
    void menuTape(float a) {
        plate(-20, -14, W * .62f, 22, loud::PINK, a, .5f, .004f, 1, 1, 0, false);
        plate(W * .55f, -16, W * .5f, 20, loud::YELLOW, a, .5f, -.006f, 1, 1, 0, false);
        plate(-20, 892, W * .4f, 22, loud::CYAN, a, .5f, -.004f, 1, 1, 0, false);
        plate(W * .36f, 894, W * .7f, 20, loud::PINK, a, .5f, .003f, 1, 1, 0, false);
    }
    // what a screen drew since `first`, slid in from the left as it comes: menus snap rather than fade
    void slide(size_t first, float a) {
        if (still() || a >= .999f)
            return;
        const float dx = -(1 - a) * (1 - a) * 220 * k;
        for (size_t i = first; i < out.q.size(); i++)
            if (out.q[i].r.z < W * k * .5f) // the shades over the whole picture stay put
                out.q[i].r.x += dx;
    }
    float chip(float x, float y, const std::string& t, Col c, float a, float size = 24, int align = 0) {
        const float w = shoutWide(size, t) + size * .9f, x0 = x - (align == 1 ? w * .5f : align == 2 ? w : 0);
        plate(x0, y - size * .84f, w, size * 1.08f, c, a, .22f, 0, 0, .5f, 2);
        Shout how;
        how.edge = 0, how.drop = 0, how.gloss = 0;
        const bool dark = c.r * .3f + c.g * .6f + c.b * .1f < .4f;
        shout(x0 + size * .45f, y - size * .03f, size, t, dark ? WHITE : INK, a, how);
        return w;
    }
    void stamp(float cx, float cy, const std::string& t, Col c, float a, float age, float size = 56, float angle = -.13f) {
        const float in = still() ? 1.f : sat(age / .16f), big = 1 + (1 - in) * 1.6f;
        const float q = a * (still() ? 1.f : sat(age / .08f)), s = size * big, w = shoutWide(s, t);
        if (q <= .003f)
            return;
        if (in >= 1 && !still() && age < .45f)
            burst(cx, cy, w * .62f * (1 + (age - .16f) * 1.6f), WHITE, a * (1 - (age - .16f) / .29f) * .7f, 18, .2f);
        plate(cx - w * .5f - s * .35f, cy - s * .62f, w + s * .7f, s * 1.2f, loud::NIGHT, q * .9f, .12f, angle, .4f, 1, 0);
        quad(cx - w * .5f - s * .25f, cy - s * .52f, w + s * .5f, s * 1.0f, c, q, 5, 8 * big, 4 * big);
        turn(angle, .12f);
        Shout how;
        how.align = 1, how.angle = angle, how.skew = .06f, how.edge = .06f;
        shout(cx, cy + s * .33f, s, t, c, q, how);
    }

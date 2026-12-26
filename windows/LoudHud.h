// DOWNHILL for Windows - the ride's own loud pieces: GLOW and FROST in big letters, the trick string, the nitro bottle and the call-outs.
// Read inside struct UI (UI.h), after LoudParts.h. Positions are in the HUD's units; what moves runs on the run's clock.

    // ---- what the game tells it
    uint frost = 0;           // the letters of the word in hand, bit 0 the F
    long frostBonus = 10000;  // what the whole word is worth, said as it is completed
    F4 itemSpot{};            // where a carried thing goes (ui.slot), top right under the stance; set by the HUD each frame
    F4 focusSpot{};           // and the middle and radius of Focus's dial, beside the nitro
    // ---- where the big pieces came to, for --test-options: none may lie on another or off the screen
    std::vector<std::pair<const char*, F4>> boxes;
    void box(const char* name, float x, float y, float w, float h) { boxes.push_back({name, {x, y, w, h}}); }

    static float glowFill(float meter, int i) { return sat(meter * 4 - (float)i); } // how much of letter i is coloured
    struct FrostLook {
        bool shown, cheer; // at all; and the whole word being made a fuss of
    };
    // how the row is shown `since` seconds after the last letter came
    static FrostLook frostLook(uint mask, float since, bool minimal) {
        if (!(mask & 31u))
            return {false, false};
        const bool whole = (mask & 31u) == 31u;
        return {whole ? since < 3.f : !minimal || since < 1.25f, whole && since < 3.f};
    }
    struct HudMemory {
        float time = 0;
        float full[4] = {-9, -9, -9, -9}; // when each of GLOW's letters last filled
        bool was[4] = {};
        uint frost = 0;
        float frostAt = -99;
        int frostNew = -1;
        long score = 0;
        float scoreAt = -9;
        // the combo
        int tricks = 0, chain = 0;
        long pts = 0, from = 0;
        std::vector<std::string> names;
        std::string tag, lastName;
        bool open = false, bailed = false, special = false;
        float landed = -9, gone = -9;
        int goneChain = 0;
        float boostAt = -9, boostFrom = 0, litAt = -9;
        bool boosting = false, lit = false;
        std::string call;
        float callAt = -9;
    } hm;
    void hudClock(const Sim& s) { // a new run forgets the last one
        if (s.time < hm.time - .05f || s.phase == READY) {
            const uint keep = frost;
            hm = HudMemory();
            hm.frost = keep, hm.score = s.score, hm.tricks = s.tricks, hm.from = s.trickScore;
        }
        hm.time = s.time;
    }
    static Col mixCol(Col a, Col b, float t) { return {lrp(a.r, b.r, t), lrp(a.g, b.g, t), lrp(a.b, b.b, t)}; }
    static Col wheel(float t) { // round the four bright ones
        static const Col C[4] = {loud::PINK, loud::YELLOW, loud::LIME, loud::CYAN};
        t = t - std::floor(t / 4) * 4;
        const int i = (int)t;
        return mixCol(C[i & 3], C[(i + 1) & 3], ss(.2f, .8f, t - (float)i));
    }

    // ---- GLOW, near the top in the middle. Returns the foot of what it drew
    float glowLetters(const Sim& s, float cx, float top, float a) {
        const float cap = std::clamp(W * .041f, 44.f, 62.f), em = cap / .70f, gap = em * .035f;
        const bool lit = s.lit();
        const float t = s.time;
        if (lit && !hm.lit)
            hm.litAt = t;
        hm.lit = lit;
        const float sinceLit = t - hm.litAt, surge = lit && !still() && sinceLit < .7f ? std::exp(-sinceLit * 4) * std::fabs(std::cos(sinceLit * 14)) : 0.f;
        static const char* const L[4] = {"G", "L", "O", "W"};
        static const float TILT[4] = {-.10f, .07f, -.06f, .11f}, RISE[4] = {4, -3, 3, -4};
        static const Col C[4] = {loud::PINK, loud::ORANGE, loud::LIME, loud::CYAN};
        float w[4], all = -gap;
        for (int i = 0; i < 4; i++)
            w[i] = shoutWide(em, L[i], loud::CHANGO), all += w[i] + gap;
        float x = cx - all * .5f;
        box("glow", x - 8, top, all + 16, cap + 14);
        if (surge > 0)
            burst(cx, top + cap * .5f, all * (.5f + sinceLit * .6f), WHITE, a * (1 - sinceLit / .7f) * .8f, 24, sinceLit);
        for (int i = 0; i < 4; i++) {
            const float f = glowFill(s.glowM, i);
            const bool full = f >= .999f;
            if (full && !hm.was[i])
                hm.full[i] = t;
            hm.was[i] = full;
            const float age = t - hm.full[i];
            float pop = 0, flash = 0;
            if (!still()) {
                pop = age < .5f ? std::exp(-age * 9) * std::cos(age * 24) : 0.f;
                flash = age < .3f ? 1 - age / .3f : 0.f;
            }
            const float beat = still() ? 0.f : std::sin(t * (lit ? 9.f : 2.4f) + i * 1.3f);
            const float big = 1 + .34f * pop + (lit ? .055f * beat : 0.f) + .4f * surge;
            const float mx_ = x + w[i] * .5f, base = top + cap + 4 + RISE[i] + (still() ? 0.f : (lit ? 4.f : 1.2f) * beat);
            const Col c = lit ? wheel(still() ? (float)i : t * 2.6f + i * .8f) : C[i];
            if (flash > 0)
                burst(mx_, base - cap * .5f, cap * (.75f + .5f * (1 - flash)), WHITE, a * flash, 12, i * .4f);
            if (lit && !still())
                burst(mx_, base - cap * .5f, cap * (.80f + .07f * beat), c, a * .42f, 11, t * (i & 1 ? 1.1f : -1.1f));
            Shout how;
            how.face = loud::CHANGO, how.align = 1, how.angle = TILT[i] * (1 - .6f * pop), how.edge = .085f, how.drop = .08f, how.gloss = 1;
            how.ring = f > 0 ? WHITE : Col{.62f, .60f, .80f}, how.ringW = .028f;
            how.fill = lit ? (f >= 1 ? 1.f : f) : f;
            shout(mx_, base + cap * .5f * (big - 1), em * big, L[i], c, a, how);
            if (flash > 0) { // white for a moment
                how.ringW = 0, how.drop = 0, how.edge = 0, how.fill = 1, how.gloss = 0;
                shout(mx_, base + cap * .5f * (big - 1), em * big, L[i], WHITE, a * flash * flash, how);
            }
            x += w[i] + gap;
        }
        if (lit && sinceLit < 2.f) { // said once, and then left to the letters
            const float q = a * (1 - ss(1.7f, 2.f, sinceLit));
            stamp(cx, top + cap + 46, "AURORA!", wheel(still() ? 2.f : t * 2.6f), q, sinceLit, 40, -.07f);
            chip(cx, top + cap + 92, "Special tricks are on", loud::NIGHT, q, 24, 1);
            box("aurora", cx - 110, top + cap + 18, 220, 80);
            return top + cap + 104;
        }
        return top + cap + 22;
    }
    // ---- FROST: a small row under the score. A letter pops in its place as it is collected
    void frostLetters(const Sim& s, float left, float top, float a, bool minimal) {
        const float t = s.time;
        if (frost != hm.frost) {
            const uint fresh = frost & ~hm.frost;
            hm.frost = frost;
            if (fresh) {
                hm.frostAt = t;
                for (int i = 4; i >= 0; i--)
                    if ((fresh >> i) & 1u)
                        hm.frostNew = i;
            }
        }
        const float since = t - hm.frostAt;
        const FrostLook look = frostLook(frost, since, minimal);
        if (!look.shown)
            return;
        const float em = 50, cap = em * .70f, gap = em * .03f, y = top + cap + 6, q = look.cheer ? a * (1 - ss(2.6f, 3.f, since)) : a;
        static const char* const L[5] = {"F", "R", "O", "S", "T"};
        static const float TILT[5] = {-.09f, .06f, -.04f, .08f, -.07f};
        float x = left, all = -gap;
        for (int i = 0; i < 5; i++)
            all += shoutWide(em, L[i], loud::CHANGO) + gap;
        box("frost", left - 4, top, all + 8, cap + 14);
        for (int i = 0; i < 5; i++) {
            const float w = shoutWide(em, L[i], loud::CHANGO), mid = x + w * .5f;
            const bool got = (frost >> i) & 1u, fresh = i == hm.frostNew && since < 1.f && !look.cheer;
            float grow = 1, flash = 0, hop = 0;
            if (fresh && !still()) { // punched in, and it bounces
                grow = 1 + .9f * (1 - sat(since / .14f));
                hop = since > .14f ? -std::fabs(std::sin((since - .14f) * 14)) * 9 * std::exp(-(since - .14f) * 5) : 0.f;
                flash = since > .1f && since < .45f ? 1 - (since - .1f) / .35f : 0.f;
            }
            if (look.cheer && !still())
                hop = -std::fabs(std::sin(since * 8 - i * .8f)) * 8;
            if (flash > 0)
                burst(mid, y - cap * .5f, cap * (.8f + .6f * (1 - flash)), WHITE, q * flash, 11, .3f);
            Shout how;
            how.face = loud::CHANGO, how.align = 1, how.angle = TILT[i], how.edge = .09f, how.gloss = 1;
            how.ring = got ? WHITE : Col{.62f, .60f, .80f}, how.ringW = .03f;
            how.fill = got ? 1.f : 0.f;
            const Col c = look.cheer ? wheel(since * 4 + i) : fresh ? loud::YELLOW : loud::CYAN;
            shout(mid, y + hop + cap * .5f * (grow - 1), em * grow, L[i], c, q * (got ? 1.f : .85f), how);
            if (flash > 0) {
                how.ringW = 0, how.drop = 0, how.edge = 0, how.gloss = 0;
                shout(mid, y + hop + cap * .5f * (grow - 1), em * grow, L[i], WHITE, q * flash, how);
            }
            x += w + gap;
        }
        if (look.cheer) {
            if (!still())
                for (int i = 0; i < 6; i++) {
                    const float ang = i * 1.05f + since * 1.3f, r = 1 + .25f * std::fmod(since * 1.7f + i * .37f, 1.f);
                    burst(left + all * .5f + std::cos(ang) * (all * .55f) * r, y - cap * .5f + std::sin(ang) * cap * r, 9 + 3 * std::sin(since * 11 + i), wheel(i + since * 3), q, 5, since * 3 + i);
                }
            const float pop = still() || since > .3f ? 0.f : 1 - since / .3f;
            chip(left, y + 40, frostBonus ? "FROST +" + Sim::commas(frostBonus) : std::string("FULL BOOST"), loud::YELLOW, q, 30 * (1 + .3f * pop));
        }
    }

    // ---- the combo, at the foot of the screen: the tricks by name, what they have made and the multiplier
    static bool isSpecial(const std::string& n) {
        for (int i = 0; i < NPOSE; i++)
            if (n.find(specialName(i)) != std::string::npos)
                return true;
        return false;
    }
    bool comboOn(const Sim& s) const {
        return hm.open || (s.time - hm.gone < 1.6f && hm.goneChain > 0);
    }
    void comboFollow(const Sim& s) {
        const float t = s.time;
        const bool open = s.chain > 0 && (s.chainT > 0 || s.air || s.grind >= 0 || s.pressDir) && s.tumbleT <= 0;
        const bool landed = s.tricks > hm.tricks;
        if (landed) {
            if (!hm.open || s.chain <= 1)
                hm.names.clear(), hm.pts = 0, hm.gone = -9;
            hm.pts += s.trickScore - hm.from;
            hm.names.push_back(s.call.a);
            hm.lastName = s.call.a;
            hm.tag = s.call.b.rfind("Sketchy", 0) == 0 ? "Sketchy" : s.call.b.rfind("Repeat", 0) == 0 ? "Repeat" : "";
            hm.landed = t;
            hm.special = isSpecial(s.call.a);
            hm.chain = std::max(1, s.chain);
        }
        hm.tricks = s.tricks;
        hm.from = s.trickScore;
        const bool fell = s.tumbleT > 0;
        if (hm.open && !open && !landed) // it has ended: stamped, or thrown away
            hm.gone = t, hm.bailed = fell, hm.goneChain = hm.chain;
        else if (fell && !hm.bailed && t - hm.gone < .3f)
            hm.bailed = true;
        hm.open = open && !hm.names.empty();
    }
    // lines of the string that fit, the newest kept
    std::vector<std::string> comboLines(float size, float room) const {
        std::vector<std::string> lines;
        std::string line;
        for (size_t i = hm.names.size() > 8 ? hm.names.size() - 8 : 0; i < hm.names.size(); i++) {
            const std::string more = line.empty() ? hm.names[i] : line + "  +  " + hm.names[i];
            if (!line.empty() && shoutWide(size, more) > room)
                lines.push_back(line + "  +"), line = hm.names[i];
            else
                line = more;
        }
        if (!line.empty())
            lines.push_back(line);
        if (lines.size() > 2)
            lines.erase(lines.begin(), lines.end() - 2);
        return lines;
    }
    // now: the trick being done at this moment, if any. Returns the head of the block
    float comboBlock(const Sim& s, const std::string& now, float a) {
        const float t = s.time, cx = W * .5f, base = H - 34;
        const bool open = hm.open || (!now.empty() && !hm.bailed);
        const float since = t - hm.gone;
        const bool fading = !hm.open && hm.goneChain > 0 && since >= 0 && since < 1.6f;
        if (!hm.open && !fading && now.empty())
            return H - 80;
        std::vector<std::string> keep = hm.names;
        const int n = hm.open ? hm.chain : fading ? hm.goneChain : 0;
        if (!now.empty() && !fading)
            keep.clear();
        const float room = mn(W * .74f, 1150.f);
        float size = mn(mn(35.f, H * .039f), 25 + 2.5f * (float)std::max(0, n - 1)); // no taller where the HUD is set large
        std::vector<std::string> lines = fading || hm.open ? comboLines(size, room) : std::vector<std::string>();
        if (!now.empty() && !fading) { // what is being done now joins the end
            if (lines.empty() || shoutWide(size, lines.back() + "  +  " + now) > room) {
                if (!lines.empty())
                    lines.back() += "  +";
                lines.push_back(now);
            } else
                lines.back() += "  +  " + now;
            if (lines.size() > 2)
                lines.erase(lines.begin());
        }
        if (lines.empty())
            return H - 80;
        const float shake = still() || !open ? 0.f : mn(1.f, (float)n / 5) * 2.2f, hit = t - hm.landed;
        float fade = a, drop = 0, lean = -.012f, red = 0;
        if (fading) {
            if (hm.bailed) { // tumbles away
                red = 1;
                drop = still() ? 0.f : since * since * 190;
                lean = still() ? 0.f : -since * .22f;
                fade = a * (1 - ss(.55f, 1.1f, since));
            } else
                fade = a * (1 - ss(1.15f, 1.6f, since));
        }
        const float sx = shake * std::sin(t * 47), sy = shake * std::cos(t * 61);
        const bool special = hm.special && t - hm.landed < 1.4f && !fading;
        const float numbers = 38, lh = size * .86f;
        float y = base - numbers - (float)(lines.size() - 1) * lh;
        const float head = y - size * .75f;
        float widest = 0;
        for (auto& l : lines)
            widest = mx(widest, mn(room, shoutWide(size, l)));
        plate(cx - widest * .5f - 22, head - 2, widest + 44, (float)lines.size() * lh + 6, red ? loud::RED : loud::NIGHT, fade * .62f, .16f, lean, 0, 1, 0, false);
        if (special)
            for (int i = 0; i < 2; i++) // stars at either end, clear of the rider
                burst(cx + (i ? 1 : -1) * (widest * .5f + 24), y - size * .3f + (float)(lines.size() - 1) * lh * .5f, size * .65f, wheel(still() ? i * 2.f : t * 6 + i * 2), fade * .6f, 9, still() ? 0.f : t * (i ? 2.f : -2.f));
        for (size_t i = 0; i < lines.size(); i++, y += lh) {
            const bool last = i + 1 == lines.size();
            const float punch = last && !still() && hit >= 0 && hit < .22f && !fading ? 1 + .25f * (1 - hit / .22f) : 1.f;
            const float sz = shoutFit(size, lines[i], room) * punch;
            Shout how;
            how.align = 1, how.angle = lean, how.skew = .08f;
            const Col c = red ? loud::RED : special && last ? wheel(still() ? 1.f : t * 6 + 1) : now.size() && last && !fading ? loud::YELLOW : last ? WHITE : loud::CYAN;
            if (special && last)
                how.ring = WHITE, how.ringW = .035f;
            shout(cx + sx, y + sy + drop + (float)i * drop * .12f, sz, lines[i], c, fade, how);
        }
        box("string", cx - widest * .5f - 22, head - 2, widest + 44, (float)lines.size() * lh + 6);
        if (special)
            chip(cx, head - 8, "Special", loud::YELLOW, fade, 22, 1);
        else if (!hm.tag.empty() && hit < 1.6f && !fading)
            chip(cx, head - 8, hm.tag, hm.tag == "Sketchy" ? loud::ORANGE : loud::VIOLET, fade, 20, 1);
        if (fading && hm.bailed) {
            stamp(cx, head - 22, "Bailed!", loud::RED, fade, since, 40, .08f);
            return head;
        }
        if (n < 1)
            return head;
        const std::string pts = Sim::commas(hm.pts);
        char m[24];
        snprintf(m, sizeof m, "×%d", n);
        if (fading) { // the total, stamped down
            if (hm.goneChain > 1)
                stamp(cx, base - 6, pts + "  " + m, loud::LIME, fade, since, 40, -.06f);
            else
                shout(cx, base, 38, pts, loud::YELLOW, fade, 1);
            return head;
        }
        const float ps = 38, pw = shoutWide(ps, pts), mw = shoutWide(30, m) + 24, all = pw + 12 + mw, x0 = cx - all * .5f;
        Shout how;
        how.skew = .12f;
        const float punch = !still() && hit >= 0 && hit < .2f ? 1 + .22f * (1 - hit / .2f) : 1.f;
        shout(x0 + pw * .5f * (1 - punch), base, ps * punch, pts, loud::YELLOW, a, how);
        const bool last = s.chainT > 0 && s.chainT < .8f && !s.air && s.grind < 0;
        plate(x0 + pw + 12, base - 28, mw, 30, last ? loud::ORANGE : loud::PINK, a, .2f, -.06f, .7f, .7f, 2);
        how.align = 1, how.angle = -.06f;
        shout(x0 + pw + 12 + mw * .5f, base - 4, 30 * punch, m, WHITE, a, how);
        // the time left to add to it
        const float bw = mx(all, 180.f), left = s.air || s.grind >= 0 ? 1.f : sat(s.chainT / 2.6f);
        plate(cx - bw * .5f, base + 8, bw, 9, loud::NIGHT, a * .9f, .6f, 0, 0, 0, 0, false);
        plate(cx - bw * .5f + 2, base + 10, mx(2.f, (bw - 4) * left), 5, last ? loud::ORANGE : loud::LIME, a, .6f, 0, 0, 0, 0, false);
        return head;
    }

    // ---- the nitro bottle and its slanted bar, right aligned under the speed
    void nitro(const Sim& s, float x1, float y, float a) {
        const bool meter = s.deep && s.contest();
        if (s.boost <= 0 && !meter)
            return;
        const float t = s.time, f = sat(s.boost / (s.deep ? 1.f : 2.6f));
        if (s.boosting && !hm.boosting)
            hm.boostAt = t;
        hm.boosting = s.boosting;
        const bool on = s.boosting, ready = f >= .999f && !on;
        const float jig = on && !still() ? std::sin(t * 57) * 2.2f : 0.f;
        const int N = 10;
        const float seg = 19, w = N * seg, x0 = x1 - w + jig, h = 30;
        box("nitro", x1 - w - 66, y - 8, w + 70, h + 36);
        if (on) // out of the back of the bar
            flames(x0 - 92, y - 26, w + 118, h + 40, a, t * 1.7f);
        plate(x0 - 8, y - 4, w + 18, h + 8, loud::NIGHT, a * .9f, .34f, 0, 0, .5f, 0);
        for (int i = 0; i < N; i++) {
            const float q = sat(f * N - (float)i), sx = x0 + i * seg;
            const Col c = on ? mixCol(loud::YELLOW, WHITE, still() ? 0.f : .5f + .5f * std::sin(t * 31 - i)) : mixCol(loud::CYAN, loud::VIOLET, (float)i / (N - 1));
            const float tall = h * (.62f + .38f * (float)i / (N - 1));
            plate(sx + 2, y + h - tall, seg - 4, tall, loud::UNLIT, a, .34f, 0, 0, 0, 0, false);
            if (q > .02f)
                plate(sx + 2, y + h - tall * q, seg - 4, tall * q, c, a, .34f, 0, 0, 0, 0, false);
        }
        // the bottle
        const float bx = x0 - 46, lean = on ? -.5f : -.14f, by = y + 2;
        const Col tin = on ? loud::ORANGE : f > 0 ? loud::CYAN : loud::UNLIT;
        auto part = [&](float dx, float dy, float pw, float ph, float r, Col c) { // turned about the middle of the bottle
            const float mx_ = dx + pw * .5f, my = dy + ph * .5f - 12, cs = std::cos(lean), sn = std::sin(lean);
            const float qx = bx + 13 + cs * mx_ - 13 * cs - sn * my, qy = by + 14 + sn * (mx_ - 13) + cs * my;
            quad(qx - pw * .5f - 2, qy - ph * .5f - 2, pw + 4, ph + 4, INK, a, 0, r + 2);
            turn(lean, 0);
            quad(qx - pw * .5f, qy - ph * .5f, pw, ph, c, a, 0, r);
            turn(lean, 0);
        };
        part(2, 0, 22, 32, 9, tin);
        part(8, -7, 10, 8, 2, Col{.80f, .82f, .88f});
        part(5, -12, 16, 6, 3, loud::PINK);
        part(6, 4, 4, 22, 2, mixCol(tin, WHITE, .65f));
        Shout how;
        how.align = 2, how.skew = .12f;
        const Col c = on ? loud::YELLOW : ready ? wheel(still() ? 1.f : t * 3) : WHITE;
        const float beat = (on || ready) && !still() ? 1 + .08f * std::sin(t * (on ? 30.f : 8.f)) : 1.f;
        shout(x1, y + h + 28, (on ? 40.f : 30.f) * beat, on ? "NITRO!" : "NITRO", c, a, how);
        const float nw = shoutWide(40, "NITRO!");
        if (pad && s.deep && s.boost > .15f && !on)
            padCap(x1 - nw - 46, y + h + 24, pad->back, a);
        const float since = t - hm.boostAt;
        if (on && !still() && since < .25f)
            burst(x1 - w * .5f, y + h * .5f, 60 + since * 500, WHITE, a * (1 - since / .25f), 16, .1f);
    }

    // ---- the coaching line: a sticker in the bottom right corner, a clause to a line. Keys are between \x01 and \x02, as rich() has them
    std::vector<std::string> tipLines(int st, const std::string& t, float room) {
        std::vector<std::string> lines;
        std::string line, word, gap;
        bool key = false;
        auto put = [&] {
            if (word.empty())
                return;
            const std::string more = line.empty() ? word : line + gap + word;
            if (!line.empty() && rich(st, 0, 0, more, WHITE, 1, false) > room)
                lines.push_back(line), line = word;
            else
                line = more;
            word.clear(), gap.clear();
        };
        for (const char c : t) {
            key = c == 1 || (key && c != 2);
            if (c == ' ' && !key) {
                put();
                gap += ' ';
                if (gap.size() == 3 && !line.empty()) // a new clause
                    lines.push_back(line), line.clear(), gap.clear();
            } else
                word += c;
        }
        put();
        if (!line.empty())
            lines.push_back(line);
        return lines;
    }
    // over: the foot of the box keeps above the trick string where the two would meet. again: a lesson's key to start over
    void tipBox(const std::string& t, float a, const std::string& again = std::string()) {
        const int st = opt->bigTips ? HUD : TIP;
        const float lh = opt->bigTips ? 46.f : 34.f, room = mn(opt->bigTips ? 560.f : 400.f, W * .36f);
        const std::vector<std::string> lines = tipLines(st, t, room);
        float w = again.empty() ? 0 : capWidth(again) + 8 + wid(st, "Start again");
        for (auto& l : lines)
            w = mx(w, rich(st, 0, 0, l, WHITE, a, false));
        w += 36;
        const float h = (float)(lines.size() + (again.empty() ? 0 : 1)) * lh + 22, x = W - 30 - w;
        float y = H - 18 - h;
        for (auto& b : boxes)
            if (!std::strcmp(b.first, "string") && b.second.x + b.second.z > x - 8 && b.second.y + b.second.w > y - 8)
                y = b.second.y - h - 40;
        box("tip", x, y, w, h);
        plate(x, y, w, h, loud::NIGHT, a * .92f, .06f, 0, 0, .5f, 0);
        plate(x + 14, y - 5, mn(150.f, w * .4f), 9, loud::PINK, a, .5f, -.02f, 0, 0, 0, false);
        float by = y + 11 + lh * .72f;
        for (auto& l : lines) {
            rich(st, x + 18.7f, by, l, WHITE, a * .8f); // twice, a shade apart, for weight
            rich(st, x + 18, by, l, WHITE, a);
            by += lh;
        }
        if (!again.empty()) {
            const float end = cap(x + 18, by, again, a);
            text(st, end + 2, by, "Start again", loud::LIME, a);
        }
    }

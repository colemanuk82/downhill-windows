// What earlier riders and the weather have done to the run: a worn line scraped to ice where they all went, ruts that hold a board,
// and patches of moguls and washboard to steer round. Nothing is stored in the course: it is all laid out at load from the course's
// id, added to the one height grid that the ride and the picture both read, and to the snow map. Included by World.h.
#pragma once

struct Rough {
    struct Patch {
        float z0, z1;
        float d0, d1;  // across the run, metres right of the centre line
        float clean;   // the middle of the way round, likewise
        float amp, len; // height from trough to top, and from one bump to the next
        bool wash;     // ripples across the run, not moguls
        uint seed;
    };
    struct Rut {
        float z0, z1, off, deep; // off: metres to the side of the racing line
        bool twin;               // two grooves side by side, 0.9 m apart
    };
    std::vector<Patch> patches;
    std::vector<Rut> ruts;
    std::vector<float> line, worn; // the racing line's x and how worn it is, a value a metre from z = 0
    uint seed = 0;
    // The lie of the ground, a value a metre: how it tips to one side, how far the sides stand above the middle (or fall away
    // from it), the slow rollers, and half the width of the run
    std::vector<float> tip, bowl, roll, half, pinch; // pinch: how high the shoulders of a chute stand

    bool on() const { return !line.empty(); }
    void clear() {
        patches.clear();
        ruts.clear();
        line.clear();
        worn.clear();
        tip.clear(), bowl.clear(), roll.clear(), half.clear(), pinch.clear();
    }
    static float at(const std::vector<float>& v, float z) {
        if (v.empty())
            return 0;
        const float u = mx(0.f, mn(z, (float)v.size() - 1.001f));
        const int i = (int)u;
        return lrp(v[(size_t)i], v[(size_t)i + 1], u - (float)i);
    }
    float lineAt(float z) const { return at(line, z); }
    float wornAt(float z) const { return z < 0 || z > (float)line.size() - 1 ? 0.f : at(worn, z); }

    // Metres to add to the hill itself, so that no run is level from side to side: cambers that pull you off the line, banked and
    // off-camber bends, gullies, crowns and rollers. It is all long and smooth. It fades back into the mountain outside the run
    float lie(float d, float z) const {
        if (tip.empty() || z < 0 || z > (float)tip.size() - 1)
            return 0;
        const float w = at(half, z), a = std::fabs(d), out = 1 - ss(0.f, 24.f, a - w - 1);
        if (out <= 0)
            return 0;
        const float e = mx(-w - 3, mn(w + 3, d)), u = e / w;
        float y = e * at(tip, z) + at(bowl, z) * (u * u - .33f);
        const float r = at(roll, z);
        if (r > .01f)
            y += r * (.62f * gn(d / 10.f, z / 17.f, seed + 61u) + .40f * gn(d / 23.f + 7, z / 31.f, seed + 62u));
        if (const float p = at(pinch, z); p > .02f) // a chute has walls
            y += p * ss(-.5f, 7.f, a - w) * (1 - ss(10.f, 30.f, a - w));
        return y * out;
    }
    template <class W> void layLie(const W& w, const std::vector<float>& bend) {
        const int lv = CO.level == "Easy" ? 0 : CO.level == "Hard" ? 2 : CO.level == "Expert" ? 3 : 1;
        static const float MUCH[4] = {.80f, 1.f, 1.f, .95f};
        const float much = MUCH[lv] * (CO.mode == MODE_PARK ? .75f : CO.mode == MODE_AIR ? .5f : 1.f);
        const size_t n = line.size();
        tip.resize(n), bowl.resize(n), roll.resize(n), half.resize(n), pinch.resize(n);
        // what was built has to stay as it was built: level at a take-off, a landing, a rail or a pipe
        auto clear = [](float z, float a, float b, float left) { return 1 - (1 - left) * ss(a - 34, a, z) * (1 - ss(b, b + 34, z)); };
        for (size_t i = 0; i < n; i++) {
            const float z = (float)i;
            float k = ss(28, 85, z) * (1 - ss(Z_FINISH - 75, Z_FINISH - 25, z));
            for (auto& q : KICKS)
                k = mn(k, clear(z, q.z - q.L - 14, q.z + 46, .12f));
            for (auto& q : DROPS)
                k = mn(k, clear(z, q.z - 16, q.z + q.w + 34, .15f));
            for (auto& q : CO.rails)
                k = mn(k, clear(z, q.z0 - 16, q.z1 + 10, .2f));
            for (auto& q : PIPES)
                k = mn(k, clear(z, q.z0 - 12, q.z1 + 12, 0.f));
            half[i] = mx(5.f, w.hw(z));
            pinch[i] = ss(60, 110, z) * (1 - ss(Z_FINISH - 160, Z_FINISH - 100, z)) * mn(3.4f, .75f * mx(0.f, w.cutWidth(z) - w.hw(z) - .8f));
            const float turn = mx(-1.f, mn(1.f, at(bend, z) / .007f)), own = gn(z / 88.f, 3.f, seed + 51u), help = gn(z / 240.f, 9.f, seed + 52u) > -.18f ? 1.f : -.8f;
            // a bend to the right (+) is banked by the left side standing higher, and now and then falls away instead
            tip[i] = k * much * mx(-.19f, mn(.19f, .24f * own - .085f * turn * help)) * (CO.bendy ? .25f : 1.f); // bends come banked
            bowl[i] = k * much * 1.5f * gn(z / 71.f, 5.f, seed + 53u);
            roll[i] = k * much * (.42f + .34f * gn(z / 130.f, 7.f, seed + 54u));
        }
        for (auto* v : {&tip, &bowl, &roll}) { // no corners from one metre to the next
            std::vector<float> s(n);
            for (size_t i = 0; i < n; i++) {
                float t = 0, c = 0;
                for (size_t j = i > 9 ? i - 9 : 0; j <= std::min(n - 1, i + 9); j++)
                    t += (*v)[j], c++;
                s[i] = t / c;
            }
            v->swap(s);
        }
    }
    // how much of the patch is at this spot, 0 .. 1; d is metres right of the centre line
    static float cover(const Patch& p, float d, float z) {
        if (z <= p.z0 || z >= p.z1 || d <= p.d0 || d >= p.d1)
            return 0;
        return ss(p.z0, p.z0 + 4, z) * (1 - ss(p.z1 - 4, p.z1, z)) * ss(p.d0, p.d0 + 1.3f, d) * (1 - ss(p.d1 - 1.3f, p.d1, d));
    }
    // the shape of the bumps themselves, before the patch fades them in: about -0.4 (trough) to 0.6 (top) of its amplitude
    static float shape(const Patch& p, float d, float z) {
        if (p.wash)
            return .5f * std::sin((z - p.z0) * 2 * PI / p.len + .8f * gn(d * .35f, z * .08f, p.seed));
        // rows down the hill, every other one half a bump across; each dome is long on the side facing up and short, so steep, on
        // the side facing down, with the snow cut out between
        const float rz = p.len * .72f, v = (z - p.z0) / rz;
        float best = 0;
        for (int r = (int)std::floor(v) - 1; r <= (int)std::floor(v) + 2; r++) {
            const float u = d / p.len - ((r & 1) ? .5f : 0.f);
            for (int c = (int)std::floor(u); c <= (int)std::floor(u) + 1; c++) {
                const uint h = hash2(c, r, p.seed);
                const float dx = (u - (float)c - .2f * (u01(h) - .5f)) * p.len, dz = (v - (float)r - .2f * (u01(hashu(h)) - .5f)) * rz,
                            a = dx / (p.len * .56f), b = dz / (p.len * (dz > 0 ? .42f : .66f)), q = std::sqrt(a * a + b * b);
                if (q < 1)
                    best = mx(best, (.82f + .18f * u01(hashu(h + 3u))) * (.5f + .5f * std::cos(PI * q)));
            }
        }
        return best - .45f;
    }
    float bumpHeight(float d, float z) const {
        float y = 0;
        for (auto& p : patches)
            if (const float e = cover(p, d, z); e > 0)
                y += e * p.amp * shape(p, d, z);
        return y;
    }
    // how rough it is underfoot, 0 .. about 1
    float bumps(float d, float z) const {
        float b = 0;
        for (auto& p : patches)
            b = mx(b, cover(p, d, z) * (p.wash ? .8f : mn(1.15f, .45f + 1.7f * p.amp)));
        return b;
    }
    // metres from the middle of the nearer groove
    float groove(const Rut& r, float x, float z) const {
        const float a = x - lineAt(z) - r.off;
        return r.twin ? (a > 0 ? a - .5f : a + .5f) : a;
    }
    static float along(const Rut& r, float z) { return ss(r.z0, r.z0 + 6, z) * (1 - ss(r.z1 - 6, r.z1, z)); }
    // the groove under this spot: metres right of its middle, which way it runs, and how much of it there is here
    bool rut(float x, float z, float& off, float& head, float& k) const {
        for (auto& r : ruts) {
            if (z <= r.z0 || z >= r.z1)
                continue;
            off = groove(r, x, z);
            if (std::fabs(off) > 1.2f)
                continue;
            head = std::atan2(lineAt(z + 2) - lineAt(z - 2), 4.f);
            k = along(r, z);
            return true;
        }
        return false;
    }
    // metres to add to the ground; d is from the centre line
    float height(float x, float z, float d) const {
        if (!on())
            return 0;
        float y = bumpHeight(d, z);
        const float w = wornAt(z), a = x - lineAt(z);
        if (w > .1f && std::fabs(a) < 3.2f) { // scraped a little low, with the snow they threw out ridged along both edges
            const float k = ss(.12f, .7f, w), b = (std::fabs(a) - 1.85f) / .42f;
            y += k * (.13f * std::exp(-b * b) * (.75f + .5f * gn(x * .4f, z * .23f, seed + 5u)) - .05f * (1 - ss(.9f, 1.6f, std::fabs(a))));
        }
        for (auto& r : ruts) {
            if (z <= r.z0 || z >= r.z1)
                continue;
            const float q = std::fabs(groove(r, x, z));
            if (q > 1.6f)
                continue;
            const float b = (q - .82f) / .26f;
            y += along(r, z) * (-r.deep * (1 - ss(.16f, .62f, q)) + .32f * r.deep * std::exp(-b * b));
        }
        return y;
    }
    // what it has done to the snow (loose, ice, groomed, depth)
    void wear(F4& s, float x, float z, float d) const {
        if (!on())
            return;
        const float w = wornAt(z), a = std::fabs(x - lineAt(z));
        if (w > .1f && a < 3.2f) {
            const float k = ss(.12f, .7f, w), scr = k * (1 - ss(1.15f, 1.6f, a)), q = (a - 1.95f) / .5f, bank = k * std::exp(-q * q);
            s.y = lrp(s.y, mx(s.y, .48f), scr);
            s.x *= 1 - .8f * scr;
            s.z *= 1 - scr;
            s.w *= 1 - .75f * scr;
            s.x = lrp(s.x, mx(s.x, .8f), .85f * bank);
            s.y *= 1 - .7f * bank;
            s.w = lrp(s.w, mx(s.w, .14f), bank);
        }
        for (auto& r : ruts) {
            if (z <= r.z0 || z >= r.z1)
                continue;
            const float k = along(r, z) * (1 - ss(.3f, .6f, std::fabs(groove(r, x, z))));
            s.y = lrp(s.y, mx(s.y, .6f), k);
            s.x *= 1 - .7f * k;
            s.z *= 1 - k;
        }
        for (auto& p : patches)
            if (const float e = cover(p, d, z); e > 0) { // tops scraped to ice, loose snow piled between
                const float h = shape(p, d, z), top = e * ss(.05f, .4f, h), low = e * ss(0.f, -.3f, h);
                s.y = lrp(s.y, .72f, top);
                s.x = lrp(s.x, .06f, top);
                s.x = lrp(s.x, mx(s.x, .65f), low);
                s.y *= 1 - .6f * low;
                s.z *= 1 - e;
            }
    }
    // what the eye is told, so that it reads at speed in any light: the worn ribbon, what is dark, what is polished, and how far
    // to the side of the line (for the old board tracks the snow shader draws along it)
    void paint(float x, float z, float d, float& ribbon, float& dark, float& polish, float& side) const {
        ribbon = dark = polish = 0;
        const float a = x - lineAt(z);
        side = a;
        if (!on())
            return;
        const float w = wornAt(z);
        if (w > .1f && std::fabs(a) < 3.f) {
            const float k = ss(.12f, .62f, w);
            ribbon = k * (1 - ss(1.2f, 1.6f, std::fabs(a)));
            const float b = (std::fabs(a) - 1.62f) / .2f; // the shaded inside of each ridge
            dark = .45f * k * std::exp(-b * b);
        }
        for (auto& p : patches)
            if (const float e = cover(p, d, z); e > 0) {
                const float h = shape(p, d, z), in = ss(0.f, .5f, e);
                ribbon *= 1 - in;
                dark = mx(dark, in * (p.wash ? ss(.1f, -.4f, h) : .15f + .85f * ss(.05f, -.3f, h)));
                polish = mx(polish, in * (p.wash ? ss(.15f, .45f, h) : ss(.1f, .45f, h)));
            }
        for (auto& r : ruts) {
            if (z <= r.z0 || z >= r.z1)
                continue;
            const float q = std::fabs(groove(r, x, z)), e = along(r, z), lip = (q - .78f) / .2f;
            dark = mx(dark, e * (1 - ss(.22f, .55f, q)));
            polish = mx(polish, .6f * e * std::exp(-lip * lip));
        }
    }
    // the first patch a rider at z has to think about within 'look' metres
    const Patch* ahead(float z, float look) const {
        for (auto& p : patches)
            if (p.z1 > z && p.z0 < z + look)
                return &p;
        return nullptr;
    }

    // ------------------------------------------------ laying it out
    template <class W> void build(const W& w) {
        clear();
        // the short Halden that the self-test is pinned to stays as it was; there is nothing to wear in a pipe
        if ((!CO.real() && CO.edition == 0) || CO.mode == MODE_PIPE || CO.zigzag || CO.open) // ruts and tips run down x: not on legs across the hill
            return;
        seed = 2166136261u;
        for (char c : CO.id)
            seed = (seed ^ (uint8_t)c) * 16777619u;
        const int n = (int)Z_FINISH + 2;
        line.resize((size_t)n);
        for (int i = 0; i < n; i++)
            line[(size_t)i] = w.lineX((float)i);
        std::vector<float> bend((size_t)n), raw((size_t)n);
        for (int i = 0; i < n; i++) { // how the line turns here: second difference over 24 m
            const float z = (float)i;
            bend[(size_t)i] = (at(line, z + 12) - 2 * at(line, z) + at(line, z - 12)) / 144;
        }
        for (int i = 0; i < n; i++) {
            const float z = (float)i, turn = sat((std::fabs(bend[(size_t)i]) - .001f) / .009f);
            float s = .22f + .7f * turn; // faint on the straights, hard where they turned and braked
            for (auto& k : KICKS)
                s = mx(s, z > k.z - 30 && z < k.z - k.L * .5f ? .75f : z > k.z + 8 && z < k.z + 38 ? .7f : 0.f);
            for (auto& d : DROPS)
                s = mx(s, z > d.z - 25 && z < d.z - 4 ? .7f : 0.f);
            for (auto& r : CO.rails)
                s = mx(s, z > r.z0 - 20 && z < r.z0 - 2 ? .6f : 0.f);
            raw[(size_t)i] = s * ss(25, 60, z) * (1 - ss(Z_FINISH - 40, Z_FINISH - 8, z));
        }
        worn.resize((size_t)n);
        std::vector<float> shifted((size_t)n);
        for (int i = 0; i < n; i++) {
            float s = 0, c = 0;
            for (int k = std::max(0, i - 8); k <= std::min(n - 1, i + 8); k++)
                s += raw[(size_t)k], c += 1;
            worn[(size_t)i] = s / c;
            shifted[(size_t)i] = line[(size_t)i] + mx(-1.1f, mn(1.1f, bend[(size_t)i] * 130)); // they cut to the inside
        }
        line.swap(shifted);
        layLie(w, bend);
        layPatches(w);
        layRuts(w, bend);
    }
    // is this stretch free of everything that bumps and ruts must keep away from?
    template <class W> bool open(const W& w, float a, float b) const {
        for (auto& k : KICKS)
            if (a < k.z + 46 && b > k.z - 26)
                return false;
        for (auto& d : DROPS)
            if (a < d.z + 45 && b > d.z - 26)
                return false;
        for (auto& p : PIPES)
            if (a < p.z1 + 10 && b > p.z0 - 10)
                return false;
        if (FORK_GATE >= 0 && a < w.gates[FORK_GATE].z + 30 && b > w.gates[FORK_GATE].z - 45)
            return false;
        return a >= 80 && b <= Z_FINISH - 90;
    }
    template <class W> void layPatches(const W& w) {
        const int lv = CO.level == "Easy" ? 0 : CO.level == "Hard" ? 2 : CO.level == "Expert" ? 3 : 1;
        static const int COUNT[4] = {3, 6, 8, 10};
        static const float TALL[4] = {.45f, .55f, .90f, .90f};
        const bool park = CO.mode == MODE_PARK;
        if (CO.mode == MODE_AIR)
            return;
        const int want = park ? 2 : std::max(2, (int)std::lround(COUNT[lv] * mn(1.f, mx(.55f, Z_FINISH / 2800))));
        // the slalom takes the last stretch of a race to itself
        const float from = 100, to = CO.mode == MODE_RACE ? mx(from + 200, Z_FINISH - 575) : Z_FINISH - 90, span = (to - from) / (float)want;
        Rng R{seed ^ 0xb0b5u};
        int side = R() < .5f ? -1 : 1;
        for (int i = 0; i < want; i++) {
            for (int t = 0; t < 400; t++) {
                const bool wash = (i % 3 == 2) && t < 200;
                const float len = wash ? R.r(22, 34) : t < 150 ? R.r(35, 60) : t < 280 ? R.r(30, 40) : R.r(20, 30),
                            z0 = t < 80 ? from + span * ((float)i + R()) : R.r(from, to), z1 = z0 + len;
                if (z1 > to || !open(w, z0, z1))
                    continue;
                bool ok = true;
                for (auto& p : patches)
                    ok &= z0 > p.z1 + 35 || z1 < p.z0 - 35;
                if (!ok)
                    continue;
                float lo = 1e9f, hi = -1e9f, hw = 1e9f;
                for (float z = z0; z <= z1; z += 2) {
                    const float d = w.lineX(z) - w.xc(z);
                    lo = mn(lo, d), hi = mx(hi, d), hw = mn(hw, w.hw(z));
                }
                // it lies over the racing line and runs out towards one side; the other side stays open
                Patch p{};
                bool fits = false;
                const float width = wash ? mx(9.f, hw) : R.r(9, 14);
                for (int k = 0; k < 2 && !fits; k++) {
                    const int s = k ? -side : side;
                    const float in = mx((s > 0 ? lo : -hi) - 1.2f, -hw + 4.4f), out = mn(in + width, hw - .3f);
                    if (out - in < 7.f)
                        continue;
                    fits = true;
                    p.d0 = s > 0 ? in : -out;
                    p.d1 = s > 0 ? out : -in;
                    p.clean = (float)s * mx(-hw + 1.9f, in - 1.9f);
                    side = -s;
                }
                if (!fits)
                    continue;
                for (int g = 0; g < NGATE; g++) // a gate beside it can still be made from the way round
                    if (w.gates[g].z > z0 - 8 && w.gates[g].z < z1 + 20)
                        fits &= std::fabs(w.gates[g].x - w.xc(w.gates[g].z) - p.clean) < 3.4f;
                for (auto& r : CO.rails) // never across the way on to a rail, or under one
                    if (z0 < r.z1 + 12 && z1 > r.z0 - 30) {
                        const float a = mn(r.dx0, r.dx1) - 2.5f, b = mx(r.dx0, r.dx1) + 2.5f;
                        fits &= !(a < p.d1 && b > p.d0) && std::fabs(p.clean - .5f * (r.dx0 + r.dx1)) > 1.5f;
                    }
                if (!fits)
                    continue;
                p.z0 = z0, p.z1 = z1;
                p.wash = wash;
                p.amp = wash ? R.r(.25f, .28f + .025f * (float)lv) : TALL[park ? 0 : lv] * R.r(.92f, 1.04f);
                p.len = wash ? R.r(2.6f, 3.0f) : R.r(4.f, 5.f);
                p.seed = hash2((int)patches.size(), 3, seed);
                patches.push_back(p);
                break;
            }
        }
        std::sort(patches.begin(), patches.end(), [](const Patch& a, const Patch& b) { return a.z0 < b.z0; });
    }
    // in the tightest bends, and on the way in to some kickers
    template <class W> void layRuts(const W& w, const std::vector<float>& bend) {
        const int lv = CO.level == "Easy" ? 0 : CO.level == "Hard" ? 2 : CO.level == "Expert" ? 3 : 1;
        static const int COUNT[4] = {3, 5, 7, 8};
        const int want = CO.mode == MODE_PARK ? 2 : CO.mode == MODE_AIR ? 1 : std::max(2, (int)std::lround(COUNT[lv] * mn(1.f, mx(.55f, Z_FINISH / 2800))));
        Rng R{seed ^ 0x2075u};
        std::vector<std::pair<float, Rut>> found;
        for (float z0 = 90; z0 < Z_FINISH - 130; z0 += 7) {
            const float len = R.r(40, 70), z1 = z0 + len;
            float score = 0;
            for (float z = z0; z < z1; z += 2)
                score += std::fabs(at(bend, z));
            score *= 2 / len;
            for (auto& k : KICKS) // a run-up may be rutted, but the last of it to the lip is left clean
                if (z1 > k.z - 30 && z1 < k.z - k.L - 1)
                    score += .006f * R();
            bool ok = a_clear(w, z0, z1);
            for (auto& p : patches)
                ok &= z0 > p.z1 + 12 || z1 < p.z0 - 12;
            for (auto& r : CO.rails)
                ok &= !(z0 < r.z1 + 8 && z1 > r.z0 - 20);
            if (ok)
                found.push_back({score + .0008f * R(), {z0, z1, R.r(.3f, 1.1f) * (R() < .5f ? -1.f : 1.f), R.r(.18f, .30f), R() < .6f}});
        }
        std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (auto& f : found) {
            bool ok = (int)ruts.size() < want;
            for (auto& r : ruts)
                ok &= f.second.z0 > r.z1 + 60 || f.second.z1 < r.z0 - 60;
            if (ok)
                ruts.push_back(f.second);
        }
    }
    // a rut may run up to a kicker's approach, but not on to the lip or the landing
    template <class W> bool a_clear(const W& w, float a, float b) const {
        for (auto& k : KICKS)
            if (a < k.z + 46 && b > k.z - k.L - 1)
                return false;
        for (auto& d : DROPS)
            if (a < d.z + 45 && b > d.z - 22)
                return false;
        for (auto& p : PIPES)
            if (a < p.z1 + 10 && b > p.z0 - 10)
                return false;
        if (FORK_GATE >= 0 && a < w.gates[FORK_GATE].z + 30 && b > w.gates[FORK_GATE].z - 45)
            return false;
        return true;
    }
};

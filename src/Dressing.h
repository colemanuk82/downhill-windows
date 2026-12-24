// DOWNHILL - what stands beside the piste: the start, the finish arch and timing board, and the dressing that tells one mountain from
// another. All of it goes into Life's static mesh, a chunk to each stretch of hill. None of it can be hit: the solid-looking things
// stand well back, the rest brushes past. Included by Life.h.
#pragma once

// ---------------------------------------------------------------- lettering, three dots by five
static void lettering(LifeB& b, V3 at, V3 right, float cell, const char* text, int col) { // centred on 'at', read from -z
    static const uint16_t AZ[26] = {025755, 065656, 034443, 065556, 074647, 074644, 034553, 055755, 072227, 011152, 055655, 044447, 057755,
                                    065555, 025552, 065644, 025563, 065655, 034216, 072222, 055557, 055552, 055775, 055255, 055222, 071247};
    static const uint16_t NUM[10] = {075557, 026227, 071747, 071717, 055711, 074717, 074757, 071111, 075757, 075717};
    const int n = (int)std::strlen(text);
    V3 p = at - right * (cell * (n * 4 - 1) * .5f) + UP * (cell * 2.5f);
    for (int i = 0; i < n; i++, p = p + right * (cell * 4)) {
        const char c = text[i];
        const uint16_t g = c >= 'A' && c <= 'Z' ? AZ[c - 'A'] : c >= '0' && c <= '9' ? NUM[c - '0'] : c == '&' ? (uint16_t)025253 : (uint16_t)0;
        for (int row = 0; row < 5; row++)
            for (int x = 0; x < 3;) {
                auto lit = [&](int k) { return k < 3 && (g >> ((4 - row) * 3 + 2 - k) & 1); };
                if (!lit(x)) {
                    x++;
                    continue;
                }
                int e = x;
                while (lit(e))
                    e++;
                const V3 a = p + right * (cell * x) - UP * (cell * row), z = right * (cell * (e - x)), d = UP * -cell;
                b.tri(a, a + z, a + d, col);
                b.tri(a + z, a + z + d, a + d, col);
                x = e;
            }
    }
}
// a low heap of snow that follows the ground
static void heap(LifeB& b, const World& W, float x, float z, float rx, float rz, float h, int col) {
    auto at = [&](float a, float k, float y) {
        const float px = x + std::cos(a) * rx * k, pz = z + std::sin(a) * rz * k;
        return v3(px, W.H(px, pz) + y, pz);
    };
    const V3 top = v3(x, W.H(x, z) + h, z);
    for (int i = 0; i < 8; i++) {
        const float a = i * PI / 4, c = a + PI / 4;
        b.tri(top, at(c, .62f, h * .7f), at(a, .62f, h * .7f), col);
        b.tri(at(a, .62f, h * .7f), at(c, .62f, h * .7f), at(c, 1, -.04f), col);
        b.tri(at(a, .62f, h * .7f), at(c, 1, -.04f), at(a, 1, -.04f), col);
    }
}
// a board on two legs, its face toward a rider coming down and turned a little in to the piste
static void signBoard(LifeB& b, const World& W, float x, float z, float side, float w, float h, float lift, int face, int ink, const char* text) {
    const V3 right = v3(std::cos(.4f * side), 0, -std::sin(.4f * side)), n = v3(-std::sin(.4f * side), 0, -std::cos(.4f * side));
    const V3 g = v3(x, W.H(x, z), z);
    float y = g.y;
    for (int s = -1; s <= 1; s += 2) {
        const V3 p = g + right * (s * w * .46f);
        const float foot = W.H(p.x, p.z);
        b.rod(v3(p.x, foot - .3f, p.z), v3(p.x, g.y + lift + h, p.z), .035f, .035f, 5, PT_SLATE);
        y = mx(y, foot);
    }
    const V3 c = v3(x, y + lift + h * .5f, z) + n * .05f;
    b.box(c, right * (w * .5f), UP * (h * .5f), n * .02f, face);
    const int len = (int)std::strlen(text);
    if (len)
        lettering(b, c + n * .03f, right, mn(h * .13f, w * .86f / (len * 4 - 1)), text, ink);
}

// ---------------------------------------------------------------- the start and the finish
static void stageBuild(const World& W, Life& L) {
    Mesh& m = L.mesh[LM_STATIC];
    LifeB b{m, M_PAINT};
    auto chunk = [&](size_t from, V3 c, float r) { L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, r}); };
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    { // a post of lights each side of the line, and the starter's hut behind
        const size_t from = m.i.size();
        L.lampAt.clear();
        for (int s = -1; s <= 1; s += 2) {
            const V3 g = ground(W.xc(7) + s * 5.7f, 7);
            b.rod(g - UP * .3f, g + UP * 2.75f, .09f, .075f, 8, PT_SLATE);
            b.rod(g - UP * .1f, g + UP * .9f, .2f, .19f, 9, PT_BLUE);
            b.box(g + v3(0, 2.34f, -.02f), v3(.16f, 0, 0), v3(0, .42f, 0), v3(0, 0, .06f), PT_NAVY);
            b.box(g + v3(0, 1.32f, -.1f), v3(.6f, 0, 0), v3(0, .2f, 0), v3(0, 0, .02f), PT_WHITE);
            lettering(b, g + v3(0, 1.32f, -.13f), v3(1, 0, 0), .05f, "START", PT_NAVY);
            L.lampAt.push_back(g + UP * 2.6f);
        }
        for (float side : {-1.f, 1.f}) {
            const float x = W.xc(1) + side * (W.hw(1) + 3.6f);
            if (!sceneryClear(W, x, 1, 1.6f))
                continue;
            const V3 g = ground(x, 1);
            b.box(g + UP * .9f, v3(1.05f, 0, 0), v3(0, 1.3f, 0), v3(0, 0, 1.05f), PT_TAN);
            for (float y = .1f; y < 2.1f; y += .36f)
                b.box(g + UP * y, v3(1.06f, 0, 0), v3(0, .014f, 0), v3(0, 0, 1.06f), PT_BROWN);
            for (int s = -1; s <= 1; s += 2) { // a pitched roof under snow
                b.box(g + v3(s * .66f, 2.52f, 0), v3(.74f, -.34f * s, 0), v3(0, .07f, 0), v3(0, 0, 1.3f), PT_PLOUGH);
                b.tri(g + v3(-1.05f, 2.2f, s * 1.05f), g + v3(1.05f, 2.2f, s * 1.05f), g + v3(0, 2.82f, s * 1.05f), PT_TAN);
            }
            const float face = -side; // the open side looks over the line
            b.box(g + v3(face * 1.06f, .9f, 0), v3(.02f, 0, 0), v3(0, .9f, 0), v3(0, 0, .5f), PT_BLACK);
            signBoard(b, W, x - side * .2f, -.3f, side, 1.5f, .4f, 1.75f, PT_NAVY, PT_WHITE, "START");
            break;
        }
        chunk(from, ground(W.xc(4), 4) + UP, 14);
    }
    const float zf = Z_FINISH;
    { // the finish arch, built round the poles of the banner: padded feet, lattice legs and a truss across the top
        const size_t from = m.i.size();
        const float c = W.xc(zf), hw = 9.5f, top = mx(W.H(c - hw, zf), W.H(c + hw, zf)) + 6.4f;
        auto strut = [&](V3 a, V3 q, float r) { b.rod(a, q, r, r, 4, PT_METAL); };
        for (int s = -1; s <= 1; s += 2) {
            const V3 g = ground(c + s * hw, zf);
            for (int k = 0; k < 4; k++) {
                const V3 o = v3((k & 1 ? .24f : -.24f), 0, (k & 2 ? .24f : -.24f));
                strut(g + o - UP * .4f, v3(g.x + o.x, top + .5f, g.z + o.z), .035f);
            }
            for (float y = g.y + .3f, i = 0; y < top; y += .7f, i++) {
                const float d = (int)i & 1 ? .24f : -.24f;
                strut(v3(g.x - d, y, g.z - .25f), v3(g.x + d, y + .7f, g.z - .25f), .016f);
                strut(v3(g.x - .25f, y, g.z - d), v3(g.x - .25f, y + .7f, g.z + d), .016f);
                strut(v3(g.x + .25f, y, g.z - d), v3(g.x + .25f, y + .7f, g.z + d), .016f);
            }
            b.rod(g - UP * .3f, g + UP * 1.7f, .5f, .46f, 12, PT_RED);
            b.rod(g + UP * .7f, g + UP * .95f, .52f, .51f, 12, PT_WHITE);
        }
        for (float y : {top, top + .5f})
            for (int s = -1; s <= 1; s += 2)
                strut(v3(c - hw, y, zf + s * .18f), v3(c + hw, y, zf + s * .18f), .045f);
        for (float x = -hw, i = 0; x < hw - .1f; x += .76f, i++)
            strut(v3(c + x, top + ((int)i & 1 ? .5f : 0), zf - .18f), v3(c + x + .76f, top + ((int)i & 1 ? 0 : .5f), zf - .18f), .018f);
        b.box(v3(c, top + .98f, zf - .12f), v3(1.9f, 0, 0), v3(0, .46f, 0), v3(0, 0, .05f), PT_RED);
        lettering(b, v3(c, top + .98f, zf - .2f), v3(1, 0, 0), .14f, "FINISH", PT_WHITE);
        chunk(from, v3(c, top - 3, zf), 13);
    }
    { // the timing board, outside the fence and facing up the hill
        const size_t from = m.i.size();
        const float z = zf + 13, x = W.xc(z) - mx(12.f, W.hw(z) + 2.8f) - 1.6f;
        const V3 g = ground(x, z);
        L.boardAt = v3(x, g.y + 3.3f, z - .14f);
        for (int s = -1; s <= 1; s += 2)
            b.rod(v3(x + s * 1.3f, g.y - 1, z + .1f), v3(x + s * 1.3f, g.y + 2.8f, z + .1f), .09f, .09f, 7, PT_SLATE);
        b.box(v3(x, g.y + 3.3f, z), v3(1.75f, 0, 0), v3(0, .72f, 0), v3(0, 0, .12f), PT_BLACK);
        b.box(v3(x, g.y + 4.08f, z), v3(1.84f, 0, 0), v3(0, .08f, 0), v3(0, 0, .15f), PT_WHITE);
        b.box(v3(x, g.y + 2.52f, z), v3(1.84f, 0, 0), v3(0, .06f, 0), v3(0, 0, .15f), PT_RED);
        lettering(b, v3(x, g.y + 4.36f, z - .16f), v3(1, 0, 0), .075f, "TIME", PT_NAVY);
        chunk(from, v3(x, g.y + 3, z), 4);
    }
}

// ---------------------------------------------------------------- the dressing
static void dressCourse(const World& W, Life& L) {
    const float zf = Z_FINISH, stretch = 60;
    const bool park = CO.mode == MODE_PARK || CO.mode == MODE_PIPE, village = CO.id == "lantern" || CO.id == "amberwood",
               high = CO.treeline < 0 && !village && !park;
    std::vector<Mesh> part((size_t)(zf / stretch) + 2);
    Rng R{lifeSeed() ^ 0xd1e5u};
    auto mesh = [&](float z) -> Mesh& { return part[std::min(part.size() - 1, (size_t)mx(0, z / stretch))]; };
    // is there room beside the run, out of everyone's way and hiding nothing the rider needs to see?
    auto room = [&](float x, float z, float pad) {
        const float off = std::fabs(x - W.xc(z)) - W.hw(z);
        if (z < 22 || z > zf - 52 || off < .3f || !sceneryClear(W, x, z, pad) || std::fabs(x - liftX(L, z)) < 4.5f + pad)
            return false;
        for (int i = 0; i < NGATE; i++)
            if (std::fabs(z - W.gates[i].z) < 9 && std::fabs(x - W.gates[i].x) < 8 + pad)
                return false;
        for (auto& g : W.poles)
            if (std::fabs(z - g.z) < 5 && std::fabs(x - g.x) < 4.5f + pad)
                return false;
        for (auto& k : KICKS)
            if (z > k.z - k.L - 6 && z < k.z + 42 && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + 4 + pad)
                return false;
        for (auto& d : DROPS)
            if (z > d.z - 6 && z < d.z + 14 && off < 3)
                return false;
        for (auto& net : W.nets)
            if (off < 4 && net.side * (x - W.xc(z)) > 0 && z > net.p.front().z - 4 && z < net.p.back().z + 4)
                return false;
        for (auto& p : L.people)
            if (std::hypot(p.p.x - x, p.p.z - z) < 1.6f + pad)
                return false;
        for (auto& a : L.animals)
            if (std::hypot(a.home.x - x, a.home.z - z) < 1.6f + pad)
                return false;
        for (auto& q : L.skiers)
            if (z > q.z0 - 4 && z < q.z1 + 4 && std::fabs(std::fabs(x - W.xc(z) - q.side * (W.hw(z) + q.off))) < 2.2f + pad)
                return false;
        for (auto& q : L.groomers)
            if (std::fabs(q.z - z) < q.travel + 6 && std::fabs(q.x - x) < 5 + pad)
                return false;
        return true;
    };
    // a place 'off' metres outside the edge, on the side asked for if it will do, else the other
    auto spot = [&](float z, float& side, float off, float pad, float& x) {
        for (int t = 0; t < 2; t++, side = -side) {
            x = W.xc(z) + side * (W.hw(z) + off);
            if (room(x, z, pad))
                return true;
        }
        return false;
    };
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    float x;
    // ---- ploughed snow left along both edges, on every mountain
    for (float z = 26; z < zf - 55; z += R.r(2.6f, 5.5f))
        for (int s = -1; s <= 1; s += 2) {
            const float px = W.xc(z) + s * (W.hw(z) + R.r(.9f, 1.5f)), rx = R.r(.45f, .85f), rz = R.r(1.0f, 2.2f), h = R.r(.05f, .13f);
            if (R() < .65f && room(px, z, rx)) {
                LifeB b{mesh(z), M_PAINT};
                heap(b, W, px, z, rx, rz, h, PT_PLOUGH);
            }
        }
    // ---- numbered markers, counting down to the finish
    for (float z = 60; z < zf - 60; z += 90) {
        float side = 1;
        if (spot(z, side, 1.35f, .4f, x)) {
            LifeB b{mesh(z), M_PAINT};
            const std::string n = std::to_string(std::max(1, (int)((zf - z) / 90)));
            const V3 g = ground(x, z);
            b.rod(g - UP * .3f, g + UP * 1.5f, .03f, .03f, 5, PT_SLATE);
            b.box(g + v3(0, 1.72f, 0), v3(.27f, 0, 0), v3(0, .23f, 0), v3(0, 0, .02f), PT_ORANGE);
            lettering(b, g + v3(0, 1.72f, -.035f), v3(1, 0, 0), .065f, n.c_str(), PT_BLACK);
        }
    }
    // ---- a warning before the fork and before the finish
    auto warn = [&](float z, const char* text, int face, int ink) {
        float side = -1;
        for (int k = 0; k < 5; k++, z -= 7)
            if (spot(z, side, 2.0f, 1.0f, x)) {
                LifeB b{mesh(z), M_PAINT};
                signBoard(b, W, x, z, side, 1.7f, .75f, .9f, face, ink, text);
                return;
            }
    };
    // ---- bumps (Rough.h): an orange pole at each upper corner of a patch, and a sign well before it
    for (auto& q : W.rough.patches) {
        for (float d : {q.d0, q.d1}) {
            const float z = q.z0 + 1;
            LifeB b{mesh(z), M_PAINT};
            const V3 g = ground(W.xc(z) + d, z);
            b.rod(g - UP * .3f, g + UP * 2.1f, .055f, .045f, 6, PT_ORANGE);
            b.box(g + v3(d == q.d0 ? .22f : -.22f, 1.85f, 0), v3(.22f, 0, 0), v3(0, .17f, 0), v3(0, 0, .012f), PT_ORANGE);
        }
        float side = q.d0 + q.d1 > 0 ? 1.f : -1.f, x;
        for (float z = q.z0 - 40; z < q.z0 - 8; z += 6)
            if (z > 20 && spot(z, side, 1.2f, .9f, x)) {
                LifeB b{mesh(z), M_PAINT};
                signBoard(b, W, x, z, side, 2.1f, .8f, 1.0f, PT_ORANGE, PT_BLACK, "BUMPS");
                break;
            }
    }
    if (FORK_GATE >= 0)
        warn(W.gates[FORK_GATE].z - 55, "FORK", PT_BLUE, PT_WHITE);
    warn(zf - 110, "SLOW", PT_YELLOW, PT_BLACK);
    // ---- banners for firms that do not exist
    static const char* const FIRM[7] = {"KESTREL", "NORDWIND", "PINEBREW", "VARGA", "TARN & CO", "HOLLOW PEAK", "OTTER WAX"};
    static const int CLOTH[7][2] = {{PT_NAVY, PT_WHITE}, {PT_RED, PT_WHITE}, {PT_GREEN, PT_CREAM}, {PT_BLACK, PT_YELLOW},
                                    {PT_WHITE, PT_MAROON}, {PT_TEAL, PT_WHITE}, {PT_YELLOW, PT_NAVY}};
    int firm = (int)(R() * 6.99f);
    for (float z = 90; z < zf - 80; z += R.r(110, 180)) {
        float side = R() < .5f ? -1.f : 1.f;
        if (spot(z, side, 2.6f, 1.8f, x)) {
            LifeB b{mesh(z), M_PAINT};
            const int k = firm++ % 7;
            signBoard(b, W, x, z, side, 3.4f, .8f, .45f, CLOTH[k][0], CLOTH[k][1], FIRM[k]);
        }
    }
    if (village) { // split rail fences, hay bales and woodpiles
        for (float z = 45; z < zf - 70; z += R.r(30, 55)) {
            float side = R() < .5f ? -1.f : 1.f;
            const float off = R.r(3.0f, 4.2f);
            LifeB b{mesh(z), M_PAINT};
            V3 last{};
            bool had = false;
            for (float q = z; q < z + 16; q += 2) {
                const float px = W.xc(q) + side * (W.hw(q) + off);
                if (!room(px, q, .3f)) {
                    had = false;
                    continue;
                }
                const V3 g = ground(px, q);
                b.rod(g - UP * .3f, g + UP * 1.0f, .07f, .055f, 6, PT_BROWN);
                heap(b, W, px, q, .2f, .2f, .06f, PT_PLOUGH);
                if (had)
                    for (float y : {.45f, .82f})
                        b.rod(last + UP * y, g + UP * y, .045f, .045f, 5, PT_TAN);
                last = g;
                had = true;
            }
        }
        for (float z = 70; z < zf - 70; z += R.r(55, 100)) {
            float side = R() < .5f ? -1.f : 1.f;
            if (!spot(z, side, 4.6f, 1.6f, x))
                continue;
            LifeB b{mesh(z), M_PAINT};
            const V3 g = ground(x, z);
            if (R() < .5f) { // three round bales, one on top
                for (int i = 0; i < 3; i++) {
                    const V3 c = i < 2 ? ground(x, z + (i ? .62f : -.62f)) + UP * .5f : g + UP * 1.42f;
                    b.drum(c - v3(.62f, 0, 0), c + v3(.62f, 0, 0), .55f, 12, PT_STRAW);
                    for (int s = -1; s <= 1; s += 2)
                        b.rod(c + v3(s * .3f, 0, 0), c + v3(s * .34f, 0, 0), .562f, .562f, 12, PT_TAN);
                }
                heap(b, W, x, z, .8f, 1.3f, .1f, PT_PLOUGH);
            } else { // a woodpile under a board and its snow
                for (int row = 0; row < 4; row++)
                    for (float q = -1.1f + (row & 1) * .14f; q < 1.1f; q += .29f) {
                        const V3 c = ground(x, z + q) + UP * (.14f + row * .25f);
                        b.drum(c - v3(.42f, 0, 0), c + v3(.42f, 0, 0), .14f, 6, row & 1 ? (int)PT_BROWN : (int)PT_TAN);
                    }
                b.box(g + UP * 1.12f, v3(.55f, 0, 0), v3(0, .04f, 0), v3(0, 0, 1.3f), PT_DARKFUR);
                b.box(g + UP * 1.22f, v3(.5f, 0, 0), v3(0, .07f, 0), v3(0, 0, 1.24f), PT_PLOUGH);
            }
        }
    }
    if (high) { // cairns close by, rows of avalanche fence up the slope
        for (float z = 80; z < zf - 80; z += R.r(70, 130)) {
            float side = R() < .5f ? -1.f : 1.f;
            if (!spot(z, side, R.r(3.5f, 6), 1.0f, x))
                continue;
            LifeB b{mesh(z), M_PAINT};
            V3 c = ground(x, z) + UP * .15f;
            for (float r = .46f; r > .12f; r *= .76f) {
                b.body({c - UP * (r * .55f), c, c + UP * (r * .5f)}, {r * .7f, r, r * .55f}, 7, R() < .5f ? (int)PT_SLATE : (int)PT_DARKFUR);
                c = c + v3(R.r(-.06f, .06f), r * .85f, R.r(-.06f, .06f));
            }
        }
        for (float z = 130; z < zf - 120; z += R.r(90, 170)) {
            const float side = W.H(W.xc(z) + 30, z) > W.H(W.xc(z) - 30, z) ? 1.f : -1.f, off = R.r(15, 24);
            for (int row = 0; row < 2; row++) {
                LifeB b{mesh(z), M_PAINT};
                V3 last{};
                bool had = false;
                for (float q = z + row * 6; q < z + row * 6 + 22; q += 2.4f) {
                    const float px = W.xc(q) + side * (W.hw(q) + off + row * 6);
                    if (!room(px, q, .5f)) {
                        had = false;
                        continue;
                    }
                    const V3 g = ground(px, q);
                    b.rod(g - UP * .4f, g + UP * 2.1f, .07f, .06f, 5, PT_SLATE);
                    if (had)
                        for (float y = .6f; y < 2.1f; y += .36f)
                            b.rod(last + UP * y, g + UP * y, .045f, .045f, 4, PT_BROWN);
                    last = g;
                    had = true;
                }
            }
        }
    }
    if (park) { // paint along every lip, and a line of rollers with painted crests beside the run
        for (auto& k : KICKS) {
            LifeB b{mesh(k.z), M_PAINT};
            const float c = W.xc(k.z) + k.dx;
            for (float q = -k.hw; q < k.hw - .05f; q += .6f) {
                const float a = c + q, e = c + mn(k.hw, q + .6f), za = k.z - .5f, zb = k.z - .12f;
                const V3 p0 = ground(a, za) + UP * .025f, p1 = ground(e, za) + UP * .025f, p2 = ground(a, zb) + UP * .025f,
                         p3 = ground(e, zb) + UP * .025f;
                b.tri(p0, p1, p2, PT_PINK);
                b.tri(p1, p3, p2, PT_PINK);
            }
        }
        for (float z = 75; z < zf - 90; z += R.r(100, 160)) {
            float side = R() < .5f ? -1.f : 1.f;
            for (int i = 0; i < 4; i++) {
                const float q = z + i * 4.6f;
                if (!spot(q, side, 3.2f, 1.8f, x))
                    continue;
                LifeB b{mesh(q), M_PAINT};
                heap(b, W, x, q, 1.7f, 1.5f, .48f, PT_PLOUGH);
                for (float a = -.95f; a < .9f; a += .38f) {
                    auto crest = [&](float u, float dz) { return ground(x + u, q + dz) + UP * (.48f * (1 - .42f * mn(1.f, std::fabs(u) / 1.05f)) + .02f); };
                    const V3 p0 = crest(a, -.09f), p1 = crest(a + .38f, -.09f), p2 = crest(a, .09f), p3 = crest(a + .38f, .09f);
                    b.tri(p0, p1, p2, i & 1 ? (int)PT_BLUE : (int)PT_ORANGE);
                    b.tri(p1, p3, p2, i & 1 ? (int)PT_BLUE : (int)PT_ORANGE);
                }
            }
        }
    }
    // a chunk to each stretch, so that only what is in view is drawn
    Mesh& m = L.mesh[LM_STATIC];
    for (size_t i = 0; i < part.size(); i++) {
        const Mesh& q = part[i];
        if (q.i.empty())
            continue;
        const uint32_t base = (uint32_t)m.v.size(), first = (uint32_t)m.i.size();
        V3 lo = v3(1e9f, 1e9f, 1e9f), hi = lo * -1.f;
        for (const MV& v : q.v) {
            lo = v3(mn(lo.x, v.p[0]), mn(lo.y, v.p[1]), mn(lo.z, v.p[2]));
            hi = v3(mx(hi.x, v.p[0]), mx(hi.y, v.p[1]), mx(hi.z, v.p[2]));
        }
        m.v.insert(m.v.end(), q.v.begin(), q.v.end());
        for (uint32_t k : q.i)
            m.i.push_back(base + k);
        L.chunks.push_back({first, (uint32_t)q.i.size(), (lo + hi) * .5f, len(hi - lo) * .5f});
    }
}

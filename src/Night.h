// The night: floodlights on their masts and lanterns by the houses, head torches, spectators' camera flashes, coloured road
// flares and fireworks. Included by Life.h. planNight() puts up what stands still, nightFrame() runs what moves, and pickLamps()
// chooses the few lights the shaders can afford. Nothing here is read by the ride (Sim).
#pragma once

static const int MAXSPOT = 16;    // lights on the snow at once
static const int SPOT_KEPT = 3;   // of which these many are held for what comes and goes: your own torch, a flash, a firework
static const float FLASH_LEAST = .55f; // seconds between any two camera flashes, so that there are never two a second

static const V3 FLARE_DYE[6] = {{.80f, .030f, .020f}, {.95f, .28f, .006f}, {.025f, .20f, .85f}, {.030f, .55f, .10f}, {.34f, .040f, .72f}, {.90f, .070f, .34f}};
static float packDye(V3 c) { // whole numbers this size are exact in a float
    return (float)(((int)(sat(c.x) * 255 + .5f) << 16) | ((int)(sat(c.y) * 255 + .5f) << 8) | (int)(sat(c.z) * 255 + .5f));
}

static const float TORCH_CONE = .70f; // narrower than this is a head torch, and its edge is let die away slowly
static bool nightHour() { return CO.light >= 2; } // dusk and moonlight
// the rider's own torch is pressed on the run: whatever it is doing now, it does the other. `own` is -1 while the option
// still has the say, else off or on; `option` is the menu's Auto, On, Off
static int torchFlip(int own, int option, bool night) {
    const bool on = own >= 0 ? own == 1 : option == 1 || (option == 0 && night);
    return on ? 0 : 1;
}

// ---------------------------------------------------------------- which lights
// Out of everything burning, the nearest to where the eye is. The one that would be next sets the line: a light fades as it comes
// near being dropped, so none pops. kept always have a place. Returns how many; weight is 0..1 of each one's strength.
static int pickLamps(const std::vector<Life::Lamp>& fixed, const std::vector<Life::Lamp>& moving, const std::vector<Life::Lamp>& kept,
                     V3 focus, Life::Lamp* out, float* weight) {
    int n = 0;
    for (size_t i = 0; i < kept.size() && n < SPOT_KEPT; i++)
        out[n] = kept[i], weight[n++] = 1;
    static std::vector<std::pair<float, const Life::Lamp*>> near;
    near.clear();
    for (const std::vector<Life::Lamp>* v : {&fixed, &moving})
        for (const Life::Lamp& l : *v) {
            const float key = mx(0, len(l.p - focus) - .5f * l.range);
            if (key < 190)
                near.push_back({key, &l});
        }
    const size_t room = MAXSPOT - SPOT_KEPT, take = std::min(near.size(), room + 1);
    std::partial_sort(near.begin(), near.begin() + (long)take, near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    const float cut = near.size() > room ? near[room].first : 1e9f;
    for (size_t i = 0; i < std::min(near.size(), room); i++) {
        const float w = mn(sat((cut - near[i].first) / 12), sat((190 - near[i].first) / 45));
        if (w > 0)
            out[n] = *near[i].second, weight[n++] = w;
    }
    return n;
}

// when the next camera may go off, after one at 'now'. r is a number 0..1; keen when there is something to take a picture of
static double nextFlashAt(double now, float r, bool keen) { return now + FLASH_LEAST - std::log(1 - .97f * r) * (keen ? .55f : 3.0f); }

// how far outside the finish pen's barrier a spot past the line is (negative: inside it, where the rider can be)
static float penGap(const std::vector<V3>& pen, V3 p) {
    float d = 1e9f;
    bool inside = false;
    for (size_t i = 0, j = pen.size() - 1; i < pen.size(); j = i++) { // the path, closed across its open end up the hill
        const V3 a = pen[j], b = pen[i];
        const float ex = b.x - a.x, ez = b.z - a.z, t = sat(((p.x - a.x) * ex + (p.z - a.z) * ez) / mx(1e-6f, ex * ex + ez * ez));
        d = mn(d, std::hypot(a.x + ex * t - p.x, a.z + ez * t - p.z));
        if ((a.z > p.z) != (b.z > p.z) && p.x < a.x + ex * (p.z - a.z) / ez)
            inside = !inside;
    }
    return inside ? -d : d;
}

// ---------------------------------------------------------------- planning
// may something thin stand here: off every run, clear of trees, rails, houses, landings, people and whatever else was put up
static bool nightRoom(const World& W, const Life& L, float x, float z, float pad) {
    if (!sceneryClear(W, x, z, pad) || (!CO.open && std::fabs(x - W.xc(z)) < W.hw(z) + 1.2f + pad))
        return false;
    if (CO.open) { // and well back from the edge of any run, not only the main line
        float d, half;
        if (W.open.run(x, z, d, half) >= 0 && std::fabs(d) < half + 1.2f + pad)
            return false;
    }
    if (std::fabs(x - liftX(L, z)) < 3.5f + pad || signNear(L, x, z, pad + .9f))
        return false;
    if (!CO.open && W.crowdN && z > Z_FINISH && z < Z_FINISH + PEN_ARC_Z + PEN_ARC_R + 2 && penGap(penPath(W), v3(x, 0, z)) < .4f + pad)
        return false; // past the line the rider may be anywhere inside the pen
    if (std::fabs(W.H(x + 1, z) - W.H(x - 1, z)) > 2.2f || std::fabs(W.H(x, z + 1) - W.H(x, z - 1)) > 2.2f)
        return false;
    for (auto& p : L.people)
        if (std::hypot(p.p.x - x, p.p.z - z) < pad + 1.1f)
            return false;
    for (auto& a : L.animals)
        if (std::hypot(a.home.x - x, a.home.z - z) < pad + 1.5f)
            return false;
    for (auto& q : L.skiers)
        if (z > q.z0 - 4 && z < q.z1 + 4 && std::fabs(std::fabs(x - W.xc(z) - q.side * (W.hw(z) + q.off))) < 2.2f + pad)
            return false;
    for (auto& q : L.groomers)
        if (std::fabs(q.z - z) < q.travel + 6 && std::fabs(q.x - x) < 4 + pad)
            return false;
    for (auto& net : W.nets)
        for (auto& p : net.p)
            if (std::fabs(p.x - x) < pad + .7f && std::fabs(p.z - z) < pad + 2)
                return false;
    for (V3 p : L.lampAt)
        if (std::hypot(p.x - x, p.z - z) < pad + 2)
            return false;
    if (L.lampAt.size() && std::hypot(L.boardAt.x - x, L.boardAt.z - z) < pad + 3)
        return false;
    return true;
}

static void nightChunk(Life& L, size_t from, V3 at, float r, float far) {
    Mesh& m = L.mesh[LM_STATIC];
    L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), at, r, far});
}

// a mast with two lamps on an arm, looking down at 'aim'
static void floodMast(const World& W, Life& L, float x, float z, V3 aim, float tall, V3 colour) {
    Mesh& m = L.mesh[LM_STATIC];
    const size_t from = m.i.size();
    LifeB b{m, M_PAINT};
    const V3 foot = v3(x, W.H(x, z), z), top = foot + UP * tall;
    V3 f = v3(aim.x - x, 0, aim.z - z);
    f = len(f) > .1f ? norm(f) : v3(1, 0, 0);
    const V3 side = v3(f.z, 0, -f.x), head = top + f * .32f, look = norm(aim - head), up = norm(cross(look, side));
    b.rod(foot - UP * .4f, top, .11f, .065f, 7, PT_STEEL);
    b.rod(foot + UP * .05f, foot + UP * .9f, .15f, .14f, 7, PT_ORANGE); // padded, as by any run
    b.rod(top - side * .48f, top + side * .48f, .035f, .035f, 5, PT_STEEL);
    b.rod(top, head, .03f, .03f, 5, PT_STEEL);
    for (int s = -1; s <= 1; s += 2) {
        const V3 c = head + side * (s * .34f);
        b.box(c, side * .24f, up * .16f, look * .09f, PT_SLATE);
        b.box(c + look * .10f, side * .205f, up * .128f, look * .012f, PT_FLOOD);
    }
    nightChunk(L, from, foot + UP * (tall * .5f), tall * .6f, 900);
    L.night.posts.push_back(foot);
    const V3 at = head + look * .3f;
    L.lamps.push_back({at, look, len(aim - at) * 2.3f + 6, .98f, colour});
    L.night.heads.push_back({at, look, len(aim - at), .98f, colour});
}

// a short post with a lantern, for a street
static void lanternPost(const World& W, Life& L, float x, float z, V3 colour) {
    Mesh& m = L.mesh[LM_STATIC];
    const size_t from = m.i.size();
    LifeB b{m, M_PAINT};
    const V3 foot = v3(x, W.H(x, z), z), top = foot + UP * 3.3f;
    b.rod(foot - UP * .3f, top, .07f, .05f, 7, PT_SLATE);
    b.box(top + UP * .18f, v3(.14f, 0, 0), v3(0, .18f, 0), v3(0, 0, .14f), PT_FLOOD);
    b.rod(top + UP * .36f, top + UP * .52f, .24f, .02f, 8, PT_SLATE);
    nightChunk(L, from, foot + UP * 2, 2.4f, 650);
    L.night.posts.push_back(foot);
    L.lamps.push_back({top + UP * .05f, v3(0, -1, 0), 13, PI, colour});
    L.night.heads.push_back({top + UP * .18f, v3(0, -1, 0), 0, PI, colour});
}

static void planFlares(const World& W, Life& L, Rng& R) {
    auto add = [&](V3 p) {
        const int c = (int)(R() * 5.99f);
        L.flares.push_back({p, c, R() * 500, R.r(65, 150), R.r(20, 40)});
    };
    // ---- held by a few of the people watching
    int held = 0;
    const std::vector<V3> pen = !CO.open && W.crowdN ? penPath(W) : std::vector<V3>();
    for (size_t i = 0; i < L.people.size() && held < 9; i++) {
        Life::Person& p = L.people[i];
        if (p.mesh > LM_FLAGFAN || R() > (p.fin ? .09f : .12f))
            continue;
        // where lifeV's raised arm puts the burning end (lifeLimb, the same turn)
        const V3 o = v3(.21f, 1.36f, .01f), d = v3(.09f, -.54f - FLARE_STICK - .04f, .06f);
        const float c = std::cos(FLARE_ARM), s = std::sin(FLARE_ARM);
        const V3 q = (o + v3(d.x * c - d.y * s, d.x * s + d.y * c, d.z)) * p.size;
        const float cy = std::cos(p.yaw), sy = std::sin(p.yaw);
        const V3 end = p.p + v3(q.x * cy + q.z * sy, q.y, q.z * cy - q.x * sy);
        if (p.fin && end.z > Z_FINISH && !pen.empty() && penGap(pen, end) < .4f)
            continue; // the arm would hold it out over the barrier: someone further back can have it
        p.mesh = LM_FLAREFAN;
        add(end);
        held++;
    }
    // ---- stood in the snow by the jumps and the finish
    auto stand = [&](float z, float side) {
        for (int t = 0; t < 8; t++, side = -side) {
            const float off = 1.7f + .45f * (t / 2), x = W.xc(z) + side * (W.hw(z) + off);
            if (!nightRoom(W, L, x, z, .25f))
                continue;
            Mesh& m = L.mesh[LM_STATIC];
            const size_t from = m.i.size();
            LifeB b{m, M_PAINT};
            const V3 g = v3(x, W.H(x, z), z);
            b.rod(g - UP * .08f, g + UP * .24f, .028f, .024f, 6, PT_RED);
            nightChunk(L, from, g, .4f, 120);
            add(g + UP * .28f);
            L.night.posts.push_back(g);
            return;
        }
    };
    if (CO.wild())
        return;
    int jumps = 0;
    for (auto& k : KICKS)
        if (std::fabs(k.dx) < 30 && jumps < 7 && R() < .6f)
            stand(k.z + R.r(-2, 6), R() < .5f ? -1.f : 1.f), jumps++;
    for (int i = 0; i < 4; i++)
        stand(Z_FINISH - R.r(4, 45), i & 1 ? 1.f : -1.f);
}

static void planNight(const World& W, Life& L) {
    Rng R{lifeSeed() ^ 0x119b7u};
    const float zf = Z_FINISH;
    const V3 warm = v3(1.0f, .73f, .42f), white = v3(.98f, .84f, .62f), lantern = v3(.95f, .56f, .22f);
    L.night.heads.clear();
    // a mast by the run at z, on whichever side there is room, aimed at the snow a little further down
    auto mast = [&](float z, float side, V3 colour) {
        for (int t = 0; t < 10; t++, side = -side) {
            const float off = 2.4f + 1.6f * (t / 2), x = W.xc(z) + side * (W.hw(z) + off);
            if (!nightRoom(W, L, x, z, .5f))
                continue;
            const float az = z + 3.5f, ax = W.xc(az) + side * W.hw(az) * .25f;
            floodMast(W, L, x, z, v3(ax, W.H(ax, az), az), 7.5f, colour * .92f);
            return true;
        }
        return false;
    };
    // ---- the stretches that are lit: the start, the finish, whatever is jumped or ridden, and a few between with dark about them
    struct Part {
        float z0, z1;
        V3 colour;
    };
    std::vector<Part> lit = {{4, 46, white}, {zf - 55, zf + 14, white}};
    if (!CO.open) {
        for (auto& k : KICKS)
            lit.push_back({k.z - k.L - 6, k.z + 20, warm});
        for (auto& r : CO.rails)
            lit.push_back({mn(r.z0, r.z1) - 7, mx(r.z0, r.z1) + 4, warm});
        for (auto& p : PIPES)
            lit.push_back({p.z0, p.z1, white});
        for (float z = R.r(130, 220); z < zf - 180; z += R.r(230, 340))
            lit.push_back({z, z + R.r(40, 65), warm});
    }
    std::sort(lit.begin(), lit.end(), [](const Part& a, const Part& b) { return a.z0 < b.z0; });
    // Contrast is the point: after about ninety metres of light the next seventy stay dark, whatever is there
    float done = -1e9f, from = -1e9f, side = R() < .5f ? -1.f : 1.f;
    int masts = 0;
    for (const Part& s : lit)
        for (float z = mx(s.z0 + 5, done + 19); z <= mx(s.z1, s.z0 + 5) && masts < 90; z += 21) {
            const bool fresh = z - done > 40, ends = z < 40 || z > zf - 65;
            if (!ends && ((!fresh && z - from > 90) || (fresh && z - done < 70 && done - from > 60)))
                continue;
            float at = z;
            if (!mast(at, side, s.colour) && !mast(at = z + 4, -side, s.colour))
                continue;
            if (fresh && at - done > 0)
                from = at;
            masts++, side = -side, done = at;
        }
    // ---- street lanterns by the houses, and a pair of masts where people gather
    std::vector<V3> posts;
    for (auto& h : CO.houses) {
        if (posts.size() >= 40)
            break;
        const float hx = W.xc(h.z) + h.dx, reach = .5f * std::hypot(h.w, h.d) + 1.6f;
        for (int t = 0; t < 8; t++) {
            const float a = t * PI / 4 + (h.dx > 0 ? PI : 0), x = hx + reach * std::cos(a), z = h.z + reach * std::sin(a);
            bool near = false;
            for (V3 p : posts)
                near |= std::hypot(p.x - x, p.z - z) < 14;
            if (near)
                break;
            if (nightRoom(W, L, x, z, .35f)) {
                lanternPost(W, L, x, z, lantern);
                posts.push_back(v3(x, 0, z));
                break;
            }
        }
    }
    for (auto& g : CO.groups) {
        int up = 0;
        for (int t = 0; t < 40 && up < 2; t++) {
            const float a = t * 2.4f, q = 7 + .35f * t, x = g.x + q * std::cos(a), z = g.z + q * std::sin(a);
            if (nightRoom(W, L, x, z, .5f)) {
                floodMast(W, L, x, z, v3(g.x, W.H(g.x, g.z), g.z), 6.5f, warm);
                up++;
            }
        }
    }
    if (CO.open) // where the helicopter sets down: the top of the mountain
        for (auto& d : CO.dropAts) {
            for (int t = 0; t < 30; t++) {
                const float a = t * 2.4f, q = 8 + .4f * t, x = d.x + q * std::cos(a), z = d.z + q * std::sin(a);
                if (nightRoom(W, L, x, z, .5f)) {
                    floodMast(W, L, x, z, v3(d.x, W.H(d.x, d.z + 4), d.z + 4), 6.5f, white);
                    break;
                }
            }
        }
    planFlares(W, L, R);
}

// ---------------------------------------------------------------- every frame
static const size_t MAXSPARK = 5000; // and no more, however big the show
static void glowAt(std::vector<LifeGlow>& g, V3 p, float r, V3 c, float shape, V3 to = {0, 0, 0}, float r1 = 0) {
    if (g.size() < MAXSPARK)
        g.push_back({p.x, p.y, p.z, r, c.x, c.y, c.z, shape, to.x, to.y, to.z, r1});
}

// one shell of a firework display: from launch at t0 it climbs, bursts at T_RISE, and its sparks fly out, slow and fall
enum { SHELL_BALL, SHELL_RING, SHELL_WILLOW, SHELL_CRACKLE, SHELL_TWO, SHELL_PALM, SHELLS };
static const float T_RISE = 1.7f;
static void shellPath(const World& W, uint seed, float big, V3& from, V3& top) {
    auto h = [&](uint k) { return u01(hashu(seed * 977u + k)); };
    const float zf = Z_FINISH;
    from = v3(W.xc(zf) + (h(1) - .5f) * 70, W.H(W.xc(zf), zf) - 4, zf + 90 + h(2) * 70);
    top = from + v3((h(3) - .5f) * 30, 55 + 40 * h(4) + 8 * big, (h(5) - .5f) * 20);
}
template <class Seen> static void shell(const World& W, Life& L, V3 eye, double t0, uint seed, float big, double now, double was, Seen seen, int forced = -1) {
    auto h = [&](uint k) { return u01(hashu(seed * 977u + k)); };
    const float u = (float)(now - t0);
    V3 from, top;
    shellPath(W, seed, big, from, top);
    const float dist = len(top - eye), sound = dist / 340, loud = sat(1.15f - dist / 1500);
    const float side = sat(.5f + .5f * (from.x - eye.x) / mx(20.f, dist)) * 2 - 1;
    auto due = [&](double t) { return t > was && t <= now; };
    if (due(t0 + sound) && loud > L.sounds.whistle)
        L.sounds.whistle = loud * (.6f + .4f * h(6)), L.sounds.whistleSide = side;
    if (due(t0 + T_RISE + sound) && loud > L.sounds.bang)
        L.sounds.bang = loud * big, L.sounds.bangSide = side;
    if (u < 0 || u > T_RISE + 4.8f)
        return;
    static const V3 HUE[8] = {{1, .10f, .06f}, {1, .56f, 0}, {1, .80f, .06f}, {.10f, 1, .20f}, {.08f, .42f, 1}, {.48f, .12f, 1}, {1, .12f, .55f}, {.20f, .85f, .90f}};
    const int kind = forced >= 0 ? forced : (int)(h(7) * ((float)SHELLS - .001f));
    const int first = (int)(h(8) * 7.999f);
    // the night grade takes some of every colour toward its blue, and an orange comes out of it pink: these lean to yellow
    const V3 gold = v3(1, .66f, 0), ember = v3(1.1f, .60f, 0);
    const V3 hue = kind == SHELL_WILLOW || kind == SHELL_PALM ? gold : HUE[first], two = HUE[(first + 2 + (int)(h(9) * 4.999f)) % 8];
    // a streak from where a spark is to where it was. Shape 4 has the hot head and 5 is a piece of tail behind it; two more
    // if another piece follows, so that the far end is cut square and the joins do not show
    auto streak = [&](V3 head, V3 tail, float r, float r1, V3 c, float secs, bool lead, bool more = false) {
        glowAt(L.sparks, head, r, c, (lead ? 4.f : 5.f) + (more ? 2.f : 0.f) + mn(.99f, mx(.02f, secs)), tail - head, r1);
    };
    if (u < T_RISE) { // the rising spark, slowing as it climbs
        const float k = u / T_RISE, back = mx(0, u - .22f) / T_RISE;
        auto at = [&](float q) { return mixv(from, top, q * (2 - q)); };
        streak(at(k), at(back), .42f, .08f, v3(1.5f, 1.0f, .45f) * (.85f + .15f * std::sin(u * 40)), .22f, true);
        return;
    }
    const float t = u - T_RISE, flash = std::exp(-t * 9.f);
    if (seen(top, 70) && flash > .02f) // a quick bloom as it goes off, wide and faint: never a white ball
        glowAt(L.sparks, top, (10 + 9 * big) * (1 + 3 * t), mixv(hue, v3(1, .9f, .75f), .35f) * (.34f * flash), 1);
    const float lasts = kind == SHELL_WILLOW ? 4.0f : kind == SHELL_PALM ? 3.2f : kind == SHELL_RING ? 2.0f : 2.4f, fade = sat(1 - t / lasts);
    L.passing.push_back({top, v3(0, -1, 0), 330, PI, hue * (.22f * big * (std::exp(-t * 2.4f) * sat(t * 14 + .25f)) + .015f * fade)});

    const float drag = kind == SHELL_WILLOW ? 1.15f : kind == SHELL_PALM ? 1.35f : 1.9f, grav = kind == SHELL_WILLOW ? 10.f : kind == SHELL_PALM ? 11.f : 6.f;
    const float speed = (kind == SHELL_WILLOW ? 30.f : kind == SHELL_PALM ? 36.f : 50.f) * (.85f + .3f * h(10)) * (.8f + .2f * big);
    const V3 nrm = norm(v3(h(11) - .5f, .5f * (h(12) - .5f), .7f)); // a ring is seen more or less face on from up the hill
    const V3 ax = norm(cross(nrm, UP)), ay = cross(ax, nrm);
    const float open = .12f + .88f * sat(t * 2.2f); // while they are still on top of one another, each gives less
    // one spark along its flight, or an arm of the palm, in `pieces`
    auto spark = [&](int i, V3 d, float v, V3 colour, float r, float trail, int pieces, float life, float power) {
        const uint s = seed + (uint)i * 131u;
        const float a = t / life;
        if (a >= 1)
            return;
        auto at = [&](float q) {
            const float e = (1 - std::exp(-drag * q)) / drag;
            return top + d * (v * e) - UP * (grav * (q - e) / drag);
        };
        const float flick = .84f + .16f * std::sin(t * (21 + 17 * u01(hashu(s + 1))) + 40 * u01(hashu(s + 2)));
        const float bright = power * open * std::pow(1 - a, .85f) * flick;
        if (bright < .025f)
            return;
        // white hot, then its own colour, then an ember
        V3 c = mixv(colour, v3(1, .94f, .82f), .80f * (1 - ss(.01f, .14f, a)));
        c = mixv(c, ember, ss(.48f, .78f, a));
        const float tail = mn(trail, t); // the tail cannot be older than the burst
        for (int k = 0; k < pieces; k++) {
            const float q0 = (float)k / (float)pieces, q1 = (float)(k + 1) / (float)pieces;
            const float w0 = 1 - .82f * q0, w1 = trail < .05f ? w0 : 1 - .82f * q1; // a glint is round
            streak(at(t - tail * q0), at(t - tail * q1), r * w0, r * w1, mixv(c, ember, q0 * .7f) * (bright * w0), tail / (float)pieces, k == 0, k + 1 < pieces);
        }
    };
    auto ball = [&](int i, int n, float turn) { // spread over a ball by the golden angle, and then shaken
        const float y = 1 - 2 * (i + .5f) / n, q = std::sqrt(mx(0, 1 - y * y)), a = i * 2.39996f + turn;
        const V3 jog = v3(h(400 + i) - .5f, h(700 + i) - .5f, h(1000 + i) - .5f);
        return norm(v3(q * std::cos(a), y, q * std::sin(a)) + jog * .22f);
    };
    auto own = [&](int i) { return lasts * (.72f + .34f * h(1300 + i)); };
    const float turn = h(13) * 6;
    if (kind == SHELL_BALL) {
        const int n = (int)(180 * big);
        for (int i = 0; i < n; i++)
            spark(i, ball(i, n, turn), speed * (.80f + .30f * h(100 + i)), hue, .62f, .48f, 2, own(i), 2.4f);
    } else if (kind == SHELL_RING) {
        const int n = (int)(130 * big), core = (int)(50 * big);
        for (int i = 0; i < n; i++) {
            const float a = 2 * PI * (i + .9f * (h(300 + i) - .5f)) / n;
            const V3 d = norm(ax * std::cos(a) + ay * std::sin(a) + nrm * (.16f * (h(1600 + i) - .5f)));
            spark(i, d, speed * (.82f + .16f * h(100 + i)), hue, .62f, .34f, 2, own(i), 2.4f);
        }
        for (int i = 0; i < core; i++)
            spark(n + i, ball(i, core, turn), speed * (.22f + .16f * h(100 + i)), two, .50f, .24f, 1, own(i), 1.9f);
    } else if (kind == SHELL_WILLOW) { // long gold tails that droop to the trees
        const int n = (int)(130 * big);
        for (int i = 0; i < n; i++)
            spark(i, ball(i, n, turn), speed * (.60f + .50f * h(100 + i)), hue, .48f, 1.25f, 4, own(i), 1.25f);
    } else if (kind == SHELL_CRACKLE) {
        const int n = (int)(200 * big);
        for (int i = 0; i < n; i++) { // after half a second each winks for itself
            const float wink = u01(hashu(seed + i * 31u + (uint)(t * 12 + h(200 + i) * 3)));
            const bool glint = t > .55f;
            spark(i, ball(i, n, turn), speed * (.50f + .60f * h(100 + i)), glint && wink > .7f ? v3(1, .72f, .30f) : hue,
                  glint ? .62f : .55f, glint ? .03f : .36f, 1, own(i), glint ? (wink > .7f ? 2.3f : .12f) : 2.3f);
        }
    } else if (kind == SHELL_TWO) { // a shell inside a shell
        const int out = (int)(150 * big), in = (int)(90 * big);
        for (int i = 0; i < out; i++)
            spark(i, ball(i, out, turn), speed * (.90f + .18f * h(100 + i)), hue, .62f, .40f, 2, own(i), 2.4f);
        for (int i = 0; i < in; i++)
            spark(out + i, ball(i, in, turn + 2), speed * (.44f + .14f * h(100 + i)), two, .55f, .28f, 1, own(i), 2.3f);
    } else { // a palm: a few heavy arms thrown up and out, shedding glitter as they bend
        const int arms = 13, bits = (int)(150 * big);
        auto arm = [&](int i) {
            const float a = 2 * PI * (i + .5f * h(300 + i)) / arms + turn, up = .15f + .75f * h(1600 + i);
            return norm(v3(std::cos(a) * (1 - .4f * up), up, std::sin(a) * (1 - .4f * up)));
        };
        for (int i = 0; i < arms; i++)
            spark(i, arm(i), speed * (.82f + .28f * h(100 + i)), hue, 1.05f * big, 1.0f, 5, own(i), 1.35f);
        for (int i = 0; i < bits; i++) {
            const int a = i % arms;
            const V3 jog = v3(h(400 + i) - .5f, h(700 + i) - .5f, h(1000 + i) - .5f);
            const float wink = u01(hashu(seed + i * 31u + (uint)(t * 10 + h(200 + i) * 3)));
            spark(arms + i, norm(arm(a) + jog * .2f), speed * (.82f + .28f * h(100 + a)) * (.30f + .60f * h(2000 + i)), gold, .45f, .10f, 1, own(i), wink > .6f ? 1.5f : .35f);
        }
    }
}

template <class Seen> static void nightFrame(const World& W, Life& L, V3 eye, V3 player, float speed, double now, float dt, Seen seen) {
    L.moving.clear();
    L.passing.clear();
    L.glows.clear();
    L.sparks.clear();
    Life::Night& N = L.night;
    const bool lit = nightHour();
    const float t = (float)std::fmod(now, 3600.0);
    const float hour = CO.light == 2 ? .72f : 1.f; // at dusk there is still day about, and less is wanted
    const bool past = player.z >= Z_FINISH;
    if (!past)
        N.finishAt = -1e9;
    else if (N.finishAt < 0 && dt > 0)
        N.finishAt = now;

    // ---- the lamps that stand: the glass of each burns, with a little haze about it, and a shaft in falling snow
    if (lit)
        for (const Life::Night::Head& h : N.heads) {
            const float d = len(h.p - eye);
            if (d > 700 || !seen(h.p - UP * 3, 7))
                continue;
            const bool mast = h.reach > 0;
            const V3 to = norm(eye - h.p);
            const float facing = mast ? sat(dot(to, h.dir) + .35f) : .7f;
            glowAt(L.glows, h.p, mast ? .55f : .28f, h.colour * (.35f + 2.4f * facing) * hour, 0);
            glowAt(L.glows, h.p, (mast ? 2.3f : 1.1f) * (1 + 1.3f * L.haze), h.colour * (.10f + .16f * facing + .10f * L.haze) * hour, 1);
            if (mast && d < 180)
                glowAt(L.glows, h.p, .25f, h.colour * ((.030f + .15f * L.haze) * sat((180 - d) / 60) * hour), 3, h.dir * (h.reach * .92f), 2.4f);
        }

    // ---- head torches
    const bool torches = L.torchMode == 1 || (L.torchMode == 0 && lit);
    const bool mine = L.torchOwn < 0 ? torches : L.torchOwn == 1;
    if (torches || mine) {
        const float strength = lit ? 1.f : .45f;
        std::vector<std::pair<float, int>> near;
        for (size_t i = 0; i < L.torches.size(); i++)
            if (!L.torches[i].own)
                near.push_back({len(L.torches[i].head - eye), (int)i});
        for (size_t i = 0; torches && i < L.riders.size(); i++) // and the others out on an open mountain
            if (const LifePose& p = L.riders[i].was; p.p.x != 0 && len(p.p - eye) < 260) {
                L.torches.push_back({p.p + UP * 1.55f, v3(std::sin(p.yaw), 0, std::cos(p.yaw)), -1, false});
                near.push_back({len(p.p - eye), (int)L.torches.size() - 1});
            }
        std::sort(near.begin(), near.end());
        const float cut = near.size() > 4 ? near[4].first : 1e9f;
        std::vector<float> share(L.torches.size(), 0.f);
        for (size_t i = 0; i < std::min<size_t>(4, near.size()); i++)
            share[(size_t)near[i].second] = sat((cut - near[i].first) / 6) * sat((150 - near[i].first) / 40);
        for (size_t i = 0; i < L.torches.size(); i++) {
            const Life::Torch& q = L.torches[i];
            if (!(q.own ? mine : torches) || len(q.head - eye) > 300)
                continue;
            V3 f = v3(q.way.x, 0, q.way.z);
            f = len(f) > .1f ? norm(f) : v3(0, 0, 1);
            if (q.who >= 0 && q.who < 24) { // eased, so that the beam does not twitch with the board
                V3& e = N.way[q.who];
                e = len(e) < .5f || dt <= 0 ? f : norm(mixv(e, f, 1 - std::exp(-7 * dt)));
                f = e;
            }
            const float ax = q.head.x + f.x * 12, az = q.head.z + f.z * 12;
            const V3 dir = norm(v3(ax, W.H(ax, az) + .2f, az) - q.head), lens = q.head + f * .15f + UP * .07f, from = q.head + f * .35f + UP * .45f;
            const float facing = sat(dot(norm(eye - lens), dir));
            if (q.own)
                L.passing.insert(L.passing.begin(), {from, dir, 40, .64f, v3(2.0f, 1.86f, 1.62f) * strength});
            else if (share[i] > 0)
                L.moving.push_back({from, dir, 20, .58f, v3(1.0f, .95f, .85f) * (strength * share[i])});
            if (seen(lens, .5f)) {
                glowAt(L.glows, lens, .055f, v3(1.0f, .96f, .86f) * (.45f + 4.5f * facing) * strength, 0);
                glowAt(L.glows, lens, .16f + .30f * facing, v3(.55f, .55f, .50f) * (.12f + .75f * facing * facing) * strength, 1);
                if (L.haze > .02f)
                    glowAt(L.glows, lens + dir * .3f, .08f, v3(.9f, .92f, .95f) * (.20f * L.haze * strength), 3, dir * 5.5f, 1.3f);
            }
        }
    }

    // ---- flares, and their smoke
    const V3 wind = v3(L.gale.x, 0, L.gale.z) * .8f;
    for (size_t i = 0; i < L.flares.size(); i++) {
        const Life::Flare& f = L.flares[i];
        const float away = len(f.p - eye);
        if (away > 320)
            continue;
        float u = (float)std::fmod(now + f.offset, (double)f.period), burn = f.burn;
        if (N.finishAt > 0 && f.p.z > Z_FINISH - 90) // they all go up for whoever comes down
            u = (float)(now - N.finishAt) + .5f * u01(hashu((uint)i * 7u)), burn = 26;
        if (u < 0 || u > burn)
            continue;
        const float env = sat(u) * sat((burn - u) / 3), flick = 1 + .09f * std::sin(t * 23 + i) * std::sin(t * 7.3f + i * 2);
        const V3 dye = FLARE_DYE[f.colour];
        if (seen(f.p, 1.5f)) {
            glowAt(L.glows, f.p, .085f * flick, (dye * 3.5f + v3(1.6f, 1.4f, 1.2f)) * env, 0);
            glowAt(L.glows, f.p, (lit ? .95f : .40f) * flick, dye * ((lit ? .75f : .45f) * env), 1);
        }
        if (lit && away < 170)
            L.moving.push_back({f.p + UP * .15f, v3(0, -1, 0), 10, PI, (dye * 1.15f + v3(.12f, .08f, .06f)) * (env * flick * hour)});
        if (away > 220 || !seen(f.p + UP * 2, 7))
            continue;
        const int n = away < 70 ? 30 : 16;
        const float last = 4.5f, dyed = packDye(dye);
        for (int k = 0; k < n && L.puffs.size() < 460; k++) {
            const float age = std::fmod(t * .9f + k * last / n + i * .31f, last);
            if (age > u) // none that would have left before it was lit
                continue;
            const uint h = hashu((uint)(i * 131 + k));
            const float a = u01(h) * 6.283f + age * 2, q = .06f + .16f * age;
            const V3 p = f.p + UP * (.12f + age * .80f - age * age * .035f) + wind * (age * age * .17f) + v3(std::cos(a) * q, (u01(hashu(h)) - .5f) * q, std::sin(a) * q);
            const float al = .60f * env * ss(0, .15f, age) * (1 - age / last) * (burn - u < 3 ? sat((burn - u) / 3) : 1.f);
            if (al > .01f)
                L.puffs.push_back({p, .11f + age * .30f, al, k * 1.7f + i, dyed, lit ? std::exp(-age * 1.1f) * env : 0.f});
        }
    }

    // ---- cameras in the crowd
    const float high = player.y - W.H(player.x, player.z);
    if (high > 1.3f)
        N.airAt = now;
    else if (high < .4f && now - N.airAt < .5 && N.airAt > N.trickAt)
        N.trickAt = now;
    if (!L.calm && dt > 0) {
        if (now >= N.nextFlash) {
            // one of those in front of the lens, and whether the rider is by them
            static std::vector<const Life::Person*> who;
            who.clear();
            bool by = false;
            for (const Life::Person& p : L.people) {
                if (p.mesh < LM_SPECT || (p.mesh > LM_FLAGFAN && p.mesh != LM_PHOTO && p.mesh != LM_FLAREFAN) || std::fabs(p.p.z - eye.z) > 80)
                    continue;
                if (len(p.p - eye) < 75 && len(p.p - eye) > 3 && seen(p.p + UP, 1)) {
                    who.push_back(&p);
                    by |= std::hypot(p.p.x - player.x, p.p.z - player.z) < 26 && speed > 2;
                }
            }
            const uint h = hashu((uint)(now * 1000.0));
            if (who.empty())
                N.nextFlash = now + .3;
            else {
                const Life::Person& p = *who[h % who.size()];
                const bool keen = by || now - N.trickAt < 2.5 || (N.finishAt > 0 && now - N.finishAt < 8);
                N.flashP = p.p + UP * (1.55f * p.size) + v3(std::sin(p.yaw), 0, std::cos(p.yaw)) * .42f;
                N.flashAt = now;
                N.nextFlash = nextFlashAt(now, u01(hashu(h + 1)), keen);
            }
        }
        const float u = (float)(now - N.flashAt);
        if (u >= 0 && u < .09f) {
            const float env = u < .045f ? 1.f : 1 - (u - .045f) / .045f;
            glowAt(L.glows, N.flashP, .13f, v3(9, 9, 10) * env, 0);
            glowAt(L.glows, N.flashP, 1.25f, v3(.9f, .92f, 1.05f) * env, 1);
            if (lit)
                L.passing.push_back({N.flashP, v3(0, -1, 0), 9, PI, v3(1.3f, 1.35f, 1.5f) * env});
        }
    }

    // ---- fireworks, sometimes, from beyond the finish; a show of their own for whoever finishes
    const double was = N.heardFrom > 0 && now - N.heardFrom < .5 ? N.heardFrom : now;
    N.heardFrom = now;
    if (lit && !L.calm && N.trialKind >= 0) // one of a kind on its own, for the pictures
        shell(W, L, eye, N.trialAt, 77u + (uint)N.trialKind, 1.f, now, was, seen, N.trialKind);
    else if (lit && !L.calm) {
        const bool party = N.finishAt > 0 && now - N.finishAt < 30;
        if (party) {
            const int n = L.medal == 1 ? 30 : L.medal ? 20 : 12;
            const float big = L.medal == 1 ? 1.25f : L.medal ? 1.1f : .9f;
            for (int i = 0; i < n; i++) {
                const double at = N.finishAt + .2 + i * .66;
                if (now > at - .1 && now < at + 9)
                    shell(W, L, eye, at, lifeSeed() + 40009u + (uint)i, big * (i == n - 1 ? 1.2f : 1.f), now, was, seen);
            }
        } else { // every so often a short volley from the village
            const double PERIOD = 75;
            const long k = (long)std::floor(now / PERIOD);
            const uint s = hashu(lifeSeed() + (uint)k * 7919u);
            if (s % 5 < 3) {
                const int n = 4 + (int)(s % 7);
                for (int i = 0; i < n; i++) {
                    const double at = k * PERIOD + 4 + (s >> 8) % 40 + i * .95 + .3 * u01(hashu(s + i));
                    if (now > at - .1 && now < at + 9)
                        shell(W, L, eye, at, s + 11u * i, .85f, now, was, seen);
                }
            }
        }
    }
    // no more than one at a time on the snow: the brightest
    if (!L.passing.empty()) {
        const size_t first = mine && L.passing[0].cone < TORCH_CONE ? 1 : 0;
        auto bright = [](const Life::Lamp& a, const Life::Lamp& b) { return a.col.x + a.col.y + a.col.z > b.col.x + b.col.y + b.col.z; };
        std::stable_sort(L.passing.begin() + (long)first, L.passing.end(), bright);
    }
}

// DOWNHILL - other riders on an open mountain: boarders and skiers going down the groomed runs of Larkspur Face in linked turns, with
// short stops. They are kept round the player, so that there is company in view: most of them on his run just ahead (slower than he is,
// so that he catches and passes them), two behind who pass him when he dawdles, some beside on the other runs (a pair stands at the edge
// of his run), and the rest far ahead as dots. A rider is set down again only when he is out of view or over 60 m behind, and never where
// he would pop in within view nearer than 150 m. A soft knock when the player rides into one (companyKnock). Off in races and knockouts,
// where the rivals are (Field.h sets Life::company). planCompany() runs at the end of planLife(); companyFrame() each frame from
// Life::update(), through the same put and puff as the rest of Life; companyReset() when a ride starts (Sim::reset). Included at the end
// of Life.h.
#pragma once

// only on a face with runs: The Long Fall has none and stays wild, and a pipe has its own riders
static bool companyOn(const World& W) { return CO.open && !CO.wild() && W.open.runs > 0 && CO.mode != MODE_PIPE; }

// the part a rider plays: 8 ahead on the player's run, 2 behind, 5 beside on the other runs (two of those stand as a pair), the rest far
enum { CR_AHEAD, CR_BEHIND, CR_SIDE, CR_FAR };

// ---- people who stand about: spectators, patrollers and ski tourers. They are Life's own people, so they wave, cheer and turn to the
// player as the rest of the crowd does

// the far crowd of an open mountain, 30 to 120 m off: the figure of fanMesh's far one, with arms, and in colours that read against the snow.
// (The near crowd's PT_COAT and PT_TROUSER are swapped for a colour of the person's own, which the far ones had none of)
static void farFolkMesh(Mesh& m, int coat, int legs, int hat) {
    LifeB b{m};
    const float hip = .84f, sh = 1.36f, hy = 1.62f;
    for (int s = -1; s <= 1; s += 2) {
        b.rod(v3(s * .13f, .05f, 0), v3(s * .095f, hip, 0), .09f, .098f, 3, legs);
        b.rod(v3(s * .22f, sh - .02f, 0), v3(s * .28f, hip + .14f, .02f), .055f, .045f, 3, coat); // the arms, down by the sides
    }
    b.body({v3(0, hip - .06f, 0), v3(0, 1.14f, 0), v3(0, sh + .08f, 0)}, {.19f, .23f, .11f}, 5, coat);
    b.body({v3(0, hy - .12f, 0), v3(0, hy, 0), v3(0, hy + .03f, 0)}, {.07f, .12f, .12f}, 4, PT_SKIN);
    b.body({v3(0, hy + .03f, 0), v3(0, hy + .17f, 0)}, {.13f, .03f}, 4, hat);
}
// a rescue sled, 1.4 m long and 0.6 m wide, its bottom on the snow, nose to +z: a red shell, two handles at the back and a white cross on top
static void sledMesh(Mesh& m) {
    LifeB b{m};
    b.box(v3(0, .13f, 0), v3(.30f, 0, 0), v3(0, .11f, 0), v3(0, 0, .70f), PT_RED);
    b.box(v3(0, .17f, .76f), v3(.22f, 0, 0), v3(0, .06f, -.05f), v3(0, .06f, .10f), PT_RED); // the nose, turned up to ride over the snow
    b.cube(0, .244f, .28f, .16f, .006f, .05f, PT_WHITE);
    b.cube(0, .244f, .28f, .05f, .006f, .16f, PT_WHITE);
    for (int s = -1; s <= 1; s += 2) // the handles, one each side, joined across the back
        b.rod(v3(s * .24f, .2f, -.62f), v3(s * .24f, .68f, -.98f), .022f, .022f, 4, PT_BLACK);
    b.rod(v3(-.24f, .68f, -.98f), v3(.24f, .68f, -.98f), .022f, .022f, 4, PT_BLACK);
}
// someone sitting in the snow, facing +z: knees up, leaning back on their hands
static void sitMesh(Mesh& m, int coat, int legs, int hat) {
    LifeB b{m};
    for (int s = -1; s <= 1; s += 2) {
        b.rod(v3(s * .11f, .14f, 0), v3(s * .15f, .45f, .40f), .10f, .085f, 6, legs);
        b.rod(v3(s * .15f, .45f, .40f), v3(s * .15f, .09f, .72f), .085f, .07f, 6, legs);
        b.cube(s * .15f, .07f, .78f, .068f, .068f, .12f, PT_BLACK); // boots
        b.rod(v3(s * .23f, .66f, -.17f), v3(s * .34f, .04f, -.40f), .075f, .048f, 6, coat); // arms back to the snow
    }
    b.body({v3(0, .06f, 0), v3(0, .18f, -.01f), v3(0, .46f, -.09f), v3(0, .70f, -.17f), v3(0, .80f, -.19f)}, {.15f, .19f, .22f, .21f, .06f}, 8, coat);
    b.ball(v3(0, .95f, -.19f), .115f, PT_SKIN);
    b.ball(v3(0, 1.01f, -.20f), .122f, hat);
    b.cube(0, .96f, -.085f, .085f, .025f, .015f, PT_BLACK);
}

// a place someone may stand: off the runs, on ground that will take them, clear of anything built or grown, of every jump's run-in and
// landing, of the bridges' lines, of the gorges, of the machines, and of anyone else
static bool folkClear(const World& W, const Life& L, float x, float z, float apart) {
    const Open& O = W.open;
    float d = 0, hw = 0;
    if (O.runs > 0 && O.run(x, z, d, hw) >= 0 && std::fabs(d) < hw + 2.5f)
        return false;
    const float h = W.H(x, z);
    for (int s = -1; s <= 1; s += 2)
        if (std::fabs(W.H(x + 4.f * s, z) - h) > 4.f || std::fabs(W.H(x, z + 4.f * s) - h) > 4.f)
            return false;
    const int bin = (int)((z + 60) / 8);
    for (int k = std::max(0, bin - 1); k <= std::min((int)W.bins.size() - 1, bin + 1); k++)
        for (int i : W.bins[(size_t)k])
            if (const Obst& o = W.obst[(size_t)i]; std::hypot(o.x - x, o.z - z) < o.r + (o.kind == 0 ? 2.2f : 1.f))
                return false;
    for (auto& t : W.nearT)
        if (std::fabs(t.x - x) < 2.5f && std::fabs(t.z - z) < 2.5f)
            return false;
    for (auto& q : CO.houses) // its own walls, with .8 m to spare
        if (const float yw = q.yaw * PI / 180, ex = x - (W.xc(q.z) + q.dx), ez = z - q.z;
            std::fabs(ex * std::cos(yw) - ez * std::sin(yw)) < .5f * q.w + .8f && std::fabs(ex * std::sin(yw) + ez * std::cos(yw)) < .5f * q.d + .8f)
            return false;
    for (auto& r : CO.rails) // nobody on a rail or a box
        if (World::segD(x, z, W.xc(r.z0) + r.dx0, r.z0, W.xc(r.z1) + r.dx1, r.z1) < r.w * .5f + 2.f)
            return false;
    for (auto& k : KICKS)
        if (std::fabs(x - (W.xc(k.z) + k.dx)) < k.hw + 1.5f && z > k.z - 25 && z < k.z + 62)
            return false;
    for (auto& q : W.decks)
        if (q.pts.empty() ? std::fabs(x - q.x) < q.half + 4 && z > q.z0 - 40 && z < q.z1 + 60 : q.on(x, z, 4))
            return false;
    for (auto& g : CO.gorges) // the gap itself, and where a jump over it comes down
        if (x > g.x0 - 2 && x < g.x1 + 2 && z > g.z - 3 && z < g.z + g.gap + 60)
            return false;
    if (W.onMark(x, z, 1.f) || W.gorgeAt(x, z, 3) >= 0 || std::fabs(x - liftX(L, z)) < 4)
        return false;
    // the finish pen: the barriers, the rows behind them and the flag poles (Scenery.h)
    if (!CO.goesOn() && z > Z_FINISH - PEN_BEFORE - 2 && z < Z_FINISH + PEN_ARC_Z + PEN_ARC_R + 5 && std::fabs(x - W.xc(z)) < penOff(W, z) + 5.2f)
        return false;
    if (L.air) {
        for (auto& s : L.air->snow)
            if (std::hypot(s.p.x - x, s.p.z - z) < 3.f)
                return false;
        for (auto& c : L.air->copt)
            if (!c.fly && std::hypot(c.p.x - x, c.p.z - z) < 9.f)
                return false;
    }
    if (signNear(L, x, z, 2.2f)) // signs were there first: 1.5 m, and half a sled
        return false;
    for (auto& p : L.people)
        if (std::fabs(p.p.x - x) < apart && std::hypot(p.p.x - x, p.p.z - z) < apart)
            return false;
    return true;
}

static void folkPut(const World& W, Life& L, float x, float z, float yaw, float seed, int mesh) {
    L.people.push_back({v3(x, W.H(x, z) - (mesh >= LM_SLED && mesh <= LM_SIT2 ? .03f : .05f), z), yaw, seed, mesh});
}

// up to n spectators standing loosely about (cx, cz), turned to (tx, tz): in a band across the line of sight, never closer than 1.1 m,
// now and then one of them sitting. Returns how many found room
static int folkGroup(const World& W, Life& L, Rng& S, float cx, float cz, float tx, float tz, int n) {
    const float yaw = std::atan2(tx - cx, tz - cz);
    const V3 f = headOf(yaw), r = rightOf(yaw);
    const float wide = 3.f + .55f * (float)n;
    int got = 0;
    for (int t = 0; t < n * 14 && got < n; t++) {
        const float a = S.r(-.5f, .5f) * wide, b = S.r(-2.6f, 2.6f), x = cx + r.x * a + f.x * b, z = cz + r.z * a + f.z * b;
        if (!folkClear(W, L, x, z, 1.1f))
            continue;
        const float u = S(), seed = S();
        const int mesh = u < .14f && b > .5f ? LM_SIT0 + (int)(seed * 2.99f) : fanPick(S()); // those in front sit
        folkPut(W, L, x, z, std::atan2(tx - x, tz - z), seed, mesh);
        got++;
    }
    return got;
}

// the first of these middles with room for a whole group of n: a try is taken back if it did not fit
static bool folkGroupAt(const World& W, Life& L, Rng& S, const std::vector<V3>& at, float tx, float tz, int n, int least) {
    for (const V3& c : at) {
        const size_t had = L.people.size();
        if (folkGroup(W, L, S, c.x, c.z, tx, tz, n) >= least)
            return true;
        L.people.resize(had);
    }
    return false;
}

// a patroller, and a sled beside them if asked, nose down the fall line
static void folkPatrol(const World& W, Life& L, Rng& S, float x, float z, bool sled) {
    folkPut(W, L, x, z, PI, S(), LM_PATROL);
    if (!sled)
        return;
    for (const float off : {1.3f, -1.3f, 2.2f, -2.2f}) {
        float gx, gz;
        W.grad(x + off, z, 2, gx, gz);
        if (folkClear(W, L, x + off, z, 1.f)) {
            folkPut(W, L, x + off, z, std::atan2(-gx, -gz), S(), LM_SLED);
            return;
        }
    }
}

// The Long Fall is wild: people only where there would be some
static void planWildFolk(World& W, Life& L, Rng& S) {
    for (auto& q : CO.marks) // beside the old ship, well clear of her hull and the drift up to her deck
        if (q.kind == MK_SHIP) {
            const V3 f = headOf(q.yaw), r = rightOf(q.yaw);
            std::vector<V3> at;
            for (float d : {14.f, -14.f, 18.f, -18.f})
                for (float s : {0.f, 12.f, -12.f})
                    at.push_back(v3(q.x + f.x * s + r.x * d, 0, q.z + f.z * s + r.z * d));
            folkGroupAt(W, L, S, at, q.x, q.z, 14, 10);
        }
    for (auto& g : CO.gorges) { // on the far side of the Giant's Stride, beside where the jumps come down; and two patrollers at the top
        std::vector<V3> at;
        for (float dx : {11.f, 17.f, 25.f})
            for (float dz : {12.f, 22.f, 34.f}) {
                at.push_back(v3(g.x1 + dx, 0, g.z + g.gap + dz));
                at.push_back(v3(g.x0 - dx, 0, g.z + g.gap + dz));
            }
        folkGroupAt(W, L, S, at, .5f * (g.x0 + g.x1), g.z + g.gap + 8, 14, 10);
        bool done = false;
        for (float dz = 12; dz <= 40 && !done; dz += 6)
            for (float dx = 6; dx <= 30 && !done; dx += 3)
                if (const float x = g.x1 + dx, z = g.z - dz; folkClear(W, L, x, z, 1.f) && folkClear(W, L, x + 3.2f, z, 1.f)) {
                    folkPatrol(W, L, S, x, z, true);
                    folkPatrol(W, L, S, x + 3.2f, z, false);
                    done = true;
                }
    }
    // the hamlet: along the walls that look on to the lane, turned up it; the middle is left for riding
    if (CO.houses.size() >= 8) {
        int n = 0;
        for (size_t i = 0; i < CO.houses.size() && n < 14; i++) {
            const HouseK& h = CO.houses[i];
            if (h.z > 6000) // the harbour's, below
                continue;
            const float side = h.dx < -2 ? 1.f : -1.f; // toward the lane
            for (int k = 0, got = 0; k < 12 && got < 2 && n < 14; k++) {
                const float x = W.xc(h.z) + h.dx + side * (.5f * h.w + 1.3f + S.r(0, 1.f)), z = h.z + S.r(-.5f, .5f) * h.d;
                if (std::fabs(x - W.xc(z)) < 3.5f || !folkClear(W, L, x, z, 1.1f))
                    continue;
                folkPut(W, L, x, z, std::atan2(side, -1.3f), S(), fanPick(S()));
                got++, n++;
            }
        }
    }
    for (auto& f : CO.features) // the harbour by the finish, either side of the line
        if (f.name == "Sea Woods Harbour")
            for (int s = -1; s <= 1; s += 2) {
                std::vector<V3> at;
                for (float dx : {17.f, 24.f, 31.f, 13.f})
                    for (float dz : {-14.f, -26.f, -40.f, 2.f})
                        at.push_back(v3(W.xc(Z_FINISH) + (float)s * dx, 0, Z_FINISH + dz));
                folkGroupAt(W, L, S, at, W.xc(Z_FINISH), Z_FINISH - 30, 9, 6);
            }
    // two ski tourers at each camp: the drop points, or the camp a stage starts from when it has none
    std::vector<V3> camps;
    for (auto& d : CO.dropAts)
        camps.push_back(v3(d.x, 0, d.z));
    if (camps.empty() && CO.stage > 1)
        camps.push_back(v3(W.xc(CAMP_Z), 0, CAMP_Z));
    for (const V3& c : camps) {
        int got = 0;
        for (float m = 7; m <= 21 && got < 2; m += 1.5f)
            for (float dz = 4; dz <= 16 && got < 2; dz += 4)
                for (int s = -1; s <= 1 && got < 2; s += 2) {
                    const float x = c.x + (float)s * m, z = c.z + dz;
                    if (!folkClear(W, L, x, z, 1.2f))
                        continue;
                    folkPut(W, L, x, z, std::atan2(c.x - x, -6.f), S(), LM_SKIER);
                    got++;
                    // the second beside the first
                    for (float e : {1.6f, -1.6f, 2.4f, -2.4f})
                        if (got < 2 && folkClear(W, L, x, z + e, 1.2f)) {
                            folkPut(W, L, x, z + e, std::atan2(c.x - x, -5.f), S(), LM_SKIER);
                            got++;
                        }
                }
    }
}

// Larkspur Face: groups beside the big kickers and at the speed traps, a few metres off the run
static void planSpectators(World& W, Life& L) {
    if (!CO.open || CO.mode == MODE_PIPE)
        return;
    if (L.folkFrom < L.people.size()) // planned again (the checks do): the same people, not twice as many
        L.people.resize(L.folkFrom);
    L.folkFrom = L.people.size();
    farFolkMesh(L.mesh[LM_FARFOLK0], PT_RED, PT_NAVY, PT_WHITE); // three jackets, picked by each person's seed
    farFolkMesh(L.mesh[LM_FARFOLK1], PT_YELLOW, PT_BLACK, PT_ORANGE);
    farFolkMesh(L.mesh[LM_FARFOLK2], PT_BLUE, PT_SLATE, PT_LIME);
    sledMesh(L.mesh[LM_SLED]);
    sitMesh(L.mesh[LM_SIT0], PT_RED, PT_NAVY, PT_WHITE);
    sitMesh(L.mesh[LM_SIT1], PT_YELLOW, PT_BLACK, PT_ORANGE);
    sitMesh(L.mesh[LM_SIT2], PT_BLUE, PT_SLATE, PT_LIME);
    const Open& O = W.open;
    Rng S{lifeSeed() ^ 0x5bec7u};
    if (CO.wild()) {
        planWildFolk(W, L, S);
        return;
    }
    const size_t had = L.people.size();
    auto group = [&](float cx, float cz, float tx, float tz) {
        const int room = 260 - (int)(L.people.size() - had);
        if (room > 0)
            folkGroup(W, L, S, cx, cz, tx, tz, std::min(room, 8 + (int)(S() * 17.9f)));
    };
    for (auto& k : CO.kicks) { // beside the lip, watching the landing below it
        const float cx = W.xc(k.z) + k.dx, side = S() < .5f ? -1.f : 1.f;
        float d = 0, half = k.hw;
        if (O.run(cx, k.z, d, half) < 0)
            half = k.hw;
        group(cx + side * (half + 8.f), k.z + 6, cx, k.z + 14);
    }
    for (auto& q : CO.traps) { // either side of the trap, watching them go past
        float d = 0, half = 9;
        O.run(q.dx, q.z, d, half);
        for (int s = -1; s <= 1; s += 2)
            group(q.dx + (float)s * (half + 8.f), q.z, q.dx, q.z);
    }
    // two patrollers in red at the top of the first run, one each side, each with a rescue sled
    if (!O.ways.empty() && O.runs > 0) {
        const float z0 = O.ways[0].z0;
        for (int s = -1; s <= 1; s += 2) { // the first spot a few metres off every run, nearest the top of the first one
            bool done = false;
            for (float dz = 4; dz <= 24 && !done; dz += 5)
                for (float m = 6; m <= 16 && !done; m += 2) {
                    const float z = z0 + dz, slope = (O.x(0, z + 4) - O.x(0, z - 4)) / 8, across = std::sqrt(1 + slope * slope);
                    const float x = O.x(0, z) + (float)s * (O.half(0, z) + m) * across;
                    if (!folkClear(W, L, x, z, 1.f))
                        continue;
                    folkPatrol(W, L, S, x, z, true);
                    done = true;
                }
        }
    }
}

static void planCompany(World& W, Life& L) {
    L.riders.clear();
    L.riderLastZ = -1e9f;
    planSpectators(W, L);
    if (!companyOn(W))
        return;
    // three jackets for skiers, three for boarders: one mesh each, so that a rider is one draw
    static const int JACKET[3] = {PT_RED, PT_YELLOW, PT_GREEN};
    for (int k = 0; k < 6; k++)
        personMesh(L.mesh[LM_RIDER0 + k], k < 3 ? 4 : 5, JACKET[k % 3]);
    Rng C{lifeSeed() ^ 0xc0a1u};
    const int n = 14 + (int)C.r(0, 6.99f); // 14 to 20 on the face
    for (int i = 0; i < n; i++) {
        Life::Rider q;
        q.role = i < 8 ? CR_AHEAD : i < 10 ? CR_BEHIND : i < 15 ? CR_SIDE : CR_FAR;
        q.stand = i == 10 || i == 11; // the pair at the edge of his run: they stand, and do not ride
        q.pair = q.stand ? 10 : i;
        q.kind = C() < .55f ? 1 : 0;
        q.suit = (int)C.r(0, 2.99f);
        q.v = C.r(25, 55) / 3.6f; // 25 to 55 km/h
        q.base = q.stand ? .9f : C.r(-.5f, .5f); // where the turns lie across the run, as a share of the room either side
        q.amp = q.stand ? 0 : C.r(.4f, .8f);
        q.period = C.r(22, 36);                  // metres from one turn to the next
        q.phase = C.r(0, 6.28f);
        q.seed = C();
        L.riders.push_back(q); // where he is is decided when the ride starts (companyPrepare)
    }
}

// where a rider is at distance z down his run: the line swings from side to side in linked turns, kept inside the edges
static V3 riderAt(const World& W, const Life::Rider& q, float z) {
    const float hw = W.open.half(q.run, z), k = mx(.3f, hw - 1.1f), th = 6.2832f * z / q.period + q.phase;
    const float lat = mn(k, mx(-k, k * (q.base + q.amp * std::sin(th)) + q.shove));
    const float x = W.open.x(q.run, z) + lat;
    return v3(x, W.H(x, z) + .02f, z);
}

// the run the player is on, or else the nearest one across
static int playerRun(const World& W, V3 p) {
    float d = 0, hw = 0;
    if (const int r = W.open.run(p.x, p.z, d, hw); r >= 0)
        return r;
    int best = 0;
    float least = 1e9f;
    for (int k = 0; k < W.open.runs; k++)
        if (const float e = std::fabs(W.open.x(k, p.z) - p.x); e < least)
            least = e, best = k;
    return best;
}

// numbers that are the same on every load for this rider, and change each time he is set down
static float companyRnd(const Life::Rider& q, uint salt) {
    return u01(hashu((uint)(q.seed * 65536.f) + salt * 2654435u + (uint)q.pair * 40503u + (uint)q.n * 7919u));
}

// the speed he wants: ahead a little slower than the player (so that he is caught and passed), beside a little slower, the rest on their own
static float companyCruise(const Life::Rider& q, float speed) {
    if (q.stand)
        return 0.f;
    return q.role == CR_AHEAD ? mx(5.f, .6f * speed) : q.role == CR_SIDE ? mx(5.f, .85f * speed) : q.v;
}

// set him down along his run, at the distance from the player that his part asks for. The first time, on the start of a ride, anywhere
// it suits. Otherwise False if he would show up in view nearer than 150 m; he waits a moment and tries again
static bool companyPlace(const World& W, Life::Rider& q, V3 player, float speed, bool first) {
    const int runs = W.open.runs, pr = playerRun(W, player);
    const float r1 = companyRnd(q, 1), r2 = companyRnd(q, 2), r3 = companyRnd(q, 3);
    q.n++;
    int run = pr;
    float dz = 0;
    switch (q.role) {
    case CR_AHEAD:
        dz = first ? 25 + 155 * r1 : 182 + 25 * r1; // beyond 180 m ahead when he comes back
        break;
    case CR_BEHIND:
        dz = first ? -70 + 40 * r1 : -95 + 25 * r1;
        break;
    case CR_SIDE:
        run = runs > 1 ? (pr + 1 + (int)(r2 * (float)(runs - 1)) % (runs - 1)) % runs : pr;
        dz = first ? -40 + 240 * r1 : 185 + 70 * r1;
        break;
    default:
        run = (int)(r2 * (float)runs) % runs;
        dz = first ? 250 + 650 * r1 : 320 + 600 * r1;
        break;
    }
    if (q.stand) // the pair stands on his own run, at the edge, beyond the 150 m
        run = pr, dz = first ? 40 + 80 * r1 : 182 + 25 * r1;
    const Open::Way& w = W.open.ways[(size_t)run];
    const float z = mx(w.z0 + 2, mn(w.z1 - 4, player.z + dz));
    if (!first && z - player.z > 0 && z - player.z < 150)
        return false;
    q.run = run, q.z = z, q.sp = companyCruise(q, speed), q.stopT = 0, q.nextStop = z + 40 + 60 * companyRnd(q, 4);
    q.shove = 0, q.was = {}, q.placed = true;
    return true;
}

// set every rider down round the player, once, when a ride starts, and again after a fresh start (the player back up the face)
static void companyPrepare(const World& W, Life& L, V3 player, float speed) {
    if (L.riders.empty() || !L.company || !companyOn(W))
        return;
    if (player.z < L.riderLastZ - 30)
        for (auto& q : L.riders)
            q.placed = false;
    L.riderLastZ = player.z;
    for (auto& q : L.riders)
        if (!q.placed)
            companyPlace(W, q, player, speed, true);
}

// a new ride (Sim::reset): all of them back to the plan, so that the same ride gives the same riders every time
static void companyReset(World& W) {
    if (!W.life)
        return;
    W.life->riderLastZ = -1e9f;
    for (auto& q : W.life->riders)
        q.placed = false, q.n = 0, q.shove = 0, q.wob = 0, q.knockT = 0, q.stopT = 0, q.sp = 0, q.cool = 0, q.was = {};
}

// the soft knock, as Field.h's knock does it between rivals, for these riders: a rider the player comes up to within .9 m is pushed
// apart, both wobble, and the faster one loses a little speed. A hard one from the side puts the player down, and the rider too for a
// few seconds, and then he gets up and rides on. Deterministic; only on an open face, only with these riders. True if one happened.
template <class S> bool companyKnock(S& me, World& W, float dt) {
    if (!W.life || !W.life->company || !companyOn(W) || me.air || me.grind >= 0) // the caller has the rider in RIDE
        return false;
    companyPrepare(W, *W.life, me.p, me.spd);
    bool any = false;
    for (auto& q : W.life->riders) {
        q.knockT = mx(0.f, q.knockT - dt);
        if (q.knockT > 0)
            continue;
        const V3 r = riderAt(W, q, q.z);
        const float dx = r.x - me.p.x, dz = r.z - me.p.z, d = std::hypot(dx, dz), room = .9f;
        if (d > room || std::fabs(r.y - me.p.y) > 1.3f)
            continue;
        const V3 rt = rightOf(me.dir);
        const float side = dx * rt.x + dz * rt.z >= 0 ? 1.f : -1.f, give = (room - d) * .5f + .01f;
        // pushed apart: the player away from him, him away from the player, each by half the overlap
        me.p.x -= rt.x * side * give, me.p.z -= rt.z * side * give;
        me.lastStamp.x -= rt.x * side * give, me.lastStamp.z -= rt.z * side * give;
        me.p.y = W.H(me.p.x, me.p.z);
        q.shove += side * give;
        // the faster one pays a little speed
        const float close = me.spd - q.sp;
        if (close > 0)
            me.spd -= mn(1.5f, .3f * close);
        else
            q.sp -= mn(1.5f, .3f * -close);
        me.wobble = mx(me.wobble, .9f);
        q.wob = 1.f;
        q.knockT = 1.f;
        // a hard one from the side puts the player down, and him too for a few seconds
        if (me.spd > 10 && d < .65f) {
            me.crash("Knocked off your feet");
            q.stopT = mx(q.stopT, 3.f);
        }
        any = true;
    }
    return any;
}

// one frame: every rider down his run, the stops, the turns and the spray, and the ones out of view set down again round the player
template <class Away, class Seen, class Put, class Puff>
void companyFrame(const World& W, Life& L, V3 player, float speed, float dt, float t, Away away, Seen seen, Put put, Puff puff) {
    if (L.riders.empty() || !L.company || !companyOn(W))
        return;
    companyPrepare(W, L, player, speed);
    for (size_t i = 0; i < L.riders.size(); i++) {
        Life::Rider& q = L.riders[i];
        const Open::Way& w = W.open.ways[(size_t)q.run];
        auto at = [&](float z) { return riderAt(W, q, z); };
        q.cool -= dt;
        const bool foot = q.z > w.z1 - 3;
        if (foot)
            q.z = w.z1 - 3;
        // a short stop every minute or so: a few seconds with the board across the fall line, then on again
        if (!q.stand && q.z >= q.nextStop && q.stopT <= 0 && !foot) {
            q.stopT = 2.5f + 2.5f * companyRnd(q, 5);
            q.nextStop = q.z + 60 + 60 * companyRnd(q, 6);
        }
        q.stopT = mx(0.f, q.stopT - dt);
        const float goal = q.stopT > 0 || foot ? 0.f : companyCruise(q, speed);
        q.sp += (goal - q.sp) * mn(1.f, dt * 1.5f);
        q.z = mn(w.z1 - 3, q.z + q.sp * dt * .92f); // along the slope is a little more than down it
        // a rider the player is coming up behind moves over to the far side of the run
        const V3 p0 = at(q.z);
        const float ahead = q.z - player.z;
        const bool up = ahead > 0 && ahead < 26 && std::fabs(p0.x - player.x) < 4.f;
        const float want = !up ? 0.f : p0.x >= player.x ? 2.2f : -2.2f;
        q.shove += (want - q.shove) * mn(1.f, dt * 2.5f);
        // set down again when out of view, or when over 60 m behind (the two behind only the second: they stay in the picture until they pass)
        const V3 p1 = at(q.z);
        const float dz = q.z - player.z;
        const bool inView = dz > 0 && seen(p1 + UP, 2);
        const bool due = q.role == CR_BEHIND ? dz < -60 : (!inView || dz < -60);
        if (q.cool <= 0 && due)
            q.cool = companyPlace(W, q, player, speed, false) ? 3.f : .5f;
        const V3 here = at(q.z), f = at(q.z + 1) - here;
        const float turn = std::cos(6.2832f * q.z / q.period + q.phase); // which way the carve leans
        const bool moving = q.sp > .5f;
        q.wob = mx(0.f, q.wob - dt * 1.5f);
        const float roll = .34f * turn * (moving ? 1.f : 0.f) + .4f * q.wob * std::sin(t * 19 + q.seed * 9); // a knock: arms out, rocking
        LifePose c{here, std::atan2(f.x, f.z), std::atan2(f.y, std::hypot(f.x, f.z)), roll, 0, 0, .12f * turn};
        put(LM_RIDER0 + q.kind * 3 + q.suit, c, q.was, q.seed, 1, 1.6f, q.role == CR_FAR ? 700.f : 320.f);
        q.was = c;
        // a carve throws snow off the edge of the board, behind him
        if (moving && std::fabs(turn) > .5f && away(here) < 130)
            for (int k = 0; k < 2; k++) {
                const float age = std::fmod(t * 1.6f + k * .5f + q.seed, 1.f);
                puff(here - norm(v3(f.x, 0, f.z)) * (.4f + age * q.sp * .4f) + UP * (.12f + .25f * age), .16f + .45f * age, .35f * (1 - age), k * 2.1f);
            }
    }
}

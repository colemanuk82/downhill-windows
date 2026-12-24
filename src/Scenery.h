// DOWNHILL - race-day scenery: safety netting, national flags, piste markers, chevrons and the crowd at the finish.
// planScenery() runs once the timber is planted (the ride needs the nets); buildScenery() adds the geometry to the PROPS mesh.
// Included by World.h after the mesh helpers.
#pragma once

// ---------------------------------------------------------------- planning (no graphics)
// is this patch of snow free of timber, rock, walls, rails and pipes?
static bool sceneryClear(const World& W, float x, float z, float pad) {
    for (auto& o : W.obst)
        if (std::fabs(o.z - z) < o.r + pad && std::hypot(o.x - x, o.z - z) < o.r + pad)
            return false;
    for (auto& r : CO.rails)
        if (World::segD(x, z, W.xc(r.z0) + r.dx0, r.z0, W.xc(r.z1) + r.dx1, r.z1) < r.w * .5f + 1.2f + pad)
            return false;
    for (auto& h : CO.houses)
        if (std::hypot(W.xc(h.z) + h.dx - x, h.z - z) < .5f * std::hypot(h.w, h.d) + .8f + pad)
            return false;
    for (auto& p : PIPES)
        if (z > p.z0 - 4 && z < p.z1 + 4 && std::fabs(x - W.xc(z)) < p.lip() + 4)
            return false;
    for (auto& k : KICKS) // the ramp, and the snow it throws a rider on to
        if (z > k.z - k.L - 2 && z < k.z + 30 && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + 1.8f + pad)
            return false;
    return true;
}
// netting never runs past a fork or a landing, whichever side of the piste it is on
static bool netAllowed(const World& W, float x, float z) {
    for (auto& k : KICKS)
        if (z > k.z - k.L - 4 && z < k.z + 35)
            return false;
    if (FORK_GATE >= 0 && std::fabs(z - GATES[(size_t)FORK_GATE].z) < 35)
        return false;
    for (auto& p : PIPES)
        if (z > p.z0 - 12 && z < p.z1 + 12)
            return false;
    return sceneryClear(W, x, z, .7f);
}
static void planNets(World& W) {
    W.nets.clear();
    if (CO.mode == MODE_PIPE)
        return;
    const int z0 = 50, z1 = (int)Z_FINISH - 60; // the finish has its own barriers
    if (z1 - z0 < 40)
        return;
    const int n = z1 - z0 + 1;
    auto heading = [&](float z) { return std::atan((W.xc(z + 6) - W.xc(z - 6)) / 12.f); };
    std::vector<float> k((size_t)n); // turn per metre, smoothed
    for (int i = 0; i < n; i++)
        k[(size_t)i] = (heading(z0 + i + 12.f) - heading(z0 + i - 12.f)) / 24.f;
    const int want = std::max(2, std::min(6, (int)std::lround(Z_FINISH / 420)));
    std::vector<uint8_t> used((size_t)n, 0);
    for (int tries = 0; tries < 40 && (int)W.nets.size() < want; tries++) {
        int best = -1;
        for (int i = 0; i < n; i++)
            if (!used[(size_t)i] && (best < 0 || std::fabs(k[(size_t)i]) > std::fabs(k[(size_t)best])))
                best = i;
        if (best < 0 || std::fabs(k[(size_t)best]) < .0022f)
            break;
        const float peak = k[(size_t)best], side = peak > 0 ? -1.f : 1.f; // the outside of the bend
        auto same = [&](int i) { return i >= 0 && i < n && !used[(size_t)i] && k[(size_t)i] * peak > 0; };
        int a = best, b = best;
        while (b - a < 90) { // grow toward the tighter end: all of the bend, and at least 36 m of it
            const bool l = same(a - 1), r = same(b + 1);
            const float kl = l ? std::fabs(k[(size_t)a - 1]) : -1, kr = r ? std::fabs(k[(size_t)b + 1]) : -1;
            if ((!l && !r) || (b - a >= 36 && mx(kl, kr) < .5f * std::fabs(peak)))
                break;
            if (kl > kr)
                a--;
            else
                b++;
        }
        for (int i = std::max(0, a - 45); i <= std::min(n - 1, b + 45); i++)
            used[(size_t)i] = 1; // and a gap before the next
        // cut out whatever it may not cross, and keep the longest piece
        auto at = [&](float z) { return W.xc(z) + side * (W.hw(z) + 1.2f); };
        float s = -1, bestS = 0, bestE = 0;
        for (int i = a; i <= b + 1; i++) {
            const float z = (float)(z0 + i);
            if (i <= b && netAllowed(W, at(z), z)) {
                if (s < 0)
                    s = z;
            } else if (s >= 0) {
                if (z - 1 - s > bestE - bestS)
                    bestS = s, bestE = z - 1;
                s = -1;
            }
        }
        if (bestE - bestS < 28)
            continue;
        World::Net net;
        net.side = side;
        float z = bestS;
        while (true) { // a post every 2.5 m along the net itself
            const float x = at(z);
            net.p.push_back(v3(x, W.H(x, z), z));
            if (z >= bestE - .1f)
                break;
            const float slope = at(z + 1) - x;
            z = mn(bestE, z + 2.5f / std::sqrt(1 + slope * slope));
        }
        W.nets.push_back(net);
    }
    std::sort(W.nets.begin(), W.nets.end(), [](const World::Net& a, const World::Net& b) { return a.p[0].z < b.p[0].z; });
}
// the finish pen: two fences beside the last 45 m and the run-out, joined by a half round well past where a rider comes to rest
static const float PEN_BEFORE = 45, PEN_ARC_Z = 52, PEN_ARC_R = 15;
static float penOff(const World& W, float z) { return mx(12.f, W.hw(z) + 2.8f); }
static void planCrowd(World& W) {
    W.crowd.clear();
    W.crowdAt.clear();
    W.crowdN = 0;
    uint h = 2166136261u;
    for (char c : CO.id)
        h = (h ^ (uint)(uint8_t)c) * 16777619u;
    int count = CO.crowd;
    if (count < 0) {
        const float a = u01(hashu(h + 11u)), b = u01(hashu(h + 12u));
        count = CO.mode == MODE_PIPE ? 0 : a < .15f ? 0 : a < .42f ? 60 + (int)(b * 40) : a < .70f ? 100 + (int)(b * 60) : 170 + (int)(b * 50);
        if (CO.id == "halden") // the home race
            count = 210;
    }
    count = std::max(0, std::min(220, count));
    if (!count)
        return;
    Rng R{h};
    struct Slot {
        World::Spot s;
        float pri;
        int part;
    };
    std::vector<Slot> slots;
    const float zf = Z_FINISH, za = zf + PEN_ARC_Z;
    for (int row = 0; row < 3; row++) {
        const float out = .75f + row * .85f;
        for (int side = -1; side <= 1; side += 2)
            for (float z = zf - PEN_BEFORE + 1; z < za; z += .68f) {
                const float zz = z + R.r(-.16f, .16f), x = W.xc(zz) + side * (penOff(W, zz) + out + R.r(-.18f, .18f));
                const float yaw = std::atan2((float)-side, R.r(-.55f, .25f)); // turned to the piste, and up it a little
                slots.push_back({{x, zz, yaw, row}, std::fabs(zz - zf - 2) + row * 2.5f + R.r(0, 9), side < 0 ? 0 : 1});
            }
        const float rx = penOff(W, za) + out, rz = PEN_ARC_R + out;
        for (float a = .03f; a < PI - .02f; a += .68f / mx(rz, rx * .8f)) {
            const float aa = a + R.r(-.012f, .012f), x = W.xc(za) - std::cos(aa) * rx, z = za + std::sin(aa) * rz;
            slots.push_back({{x, z, std::atan2(W.xc(za) - x, za - 20 - z), row}, std::fabs(aa - PI * .5f) * 8 + row * 2.5f + R.r(0, 8), 2});
        }
    }
    std::sort(slots.begin(), slots.end(), [](const Slot& a, const Slot& b) { return a.pri < b.pri; });
    int left[3] = {count * 35 / 100, count * 35 / 100, 0};
    left[2] = count - left[0] - left[1];
    V3 sum[3] = {};
    int got[3] = {};
    for (auto& q : slots) {
        if (left[q.part] <= 0 || !sceneryClear(W, q.s.x, q.s.z, .35f))
            continue;
        left[q.part]--;
        got[q.part]++;
        sum[q.part] = sum[q.part] + v3(q.s.x, W.H(q.s.x, q.s.z) + 1.5f, q.s.z);
        W.crowd.push_back(q.s);
        W.crowdN++;
    }
    for (int i = 0; i < 3; i++)
        if (got[i])
            W.crowdAt.push_back(sum[i] * (1.f / got[i]));
}
static void planLife(World&); // Life.h
static void planScenery(World& W) {
    planNets(W);
    planCrowd(W);
    planLife(W);
}

// ---------------------------------------------------------------- geometry
// colours of M_PAINT and M_CROWD: the order of PAINT[] in Shaders.metal
enum {
    PT_RED, PT_BLUE, PT_YELLOW, PT_GREEN, PT_ORANGE, PT_PINK, PT_TEAL, PT_PURPLE, PT_WHITE, PT_NAVY, PT_LIME, PT_MAROON,
    PT_BLACK, PT_SLATE, PT_SKIN, PT_TAN, PT_METAL, PT_NETPOST
};
static float paint(int c) { return (c + .5f) / 255.f; }
static void buildScenery(Mesh& m, const World& W) {
    auto quad = [&](V3 a, V3 b, V3 c, V3 d, V3 n, int mat, float var, float ao = 1) { // a b over c d
        const uint32_t i = vtx(m, a, n, mat, var, ao, 0, 0), j = vtx(m, b, n, mat, var, ao, 1, 0), k = vtx(m, c, n, mat, var, ao, 0, 1),
                       l = vtx(m, d, n, mat, var, ao, 1, 1);
        quad4(m, i, j, k, l);
    };
    auto rod = [&](V3 a, V3 b, float r0, float r1, int sides, int mat, float var, float ao = 1) {
        tube(m, {a, b}, {r0, r1}, sides, mat, var, 0, 1, ao);
    };
    auto snowAt = [&](float x, float z) { return v3(x, W.H(x, z), z); };

    // ---- orange B-netting
    for (auto& net : W.nets) {
        const int n = (int)net.p.size();
        std::vector<V3> top((size_t)n), foot((size_t)n);
        for (int i = 0; i < n; i++) {
            const V3 b = net.p[(size_t)i], lean = v3(net.side * .22f, 0, 0);
            const float x = b.x + net.side * .06f;
            foot[(size_t)i] = v3(x, W.H(x, b.z) + .08f, b.z);
            top[(size_t)i] = foot[(size_t)i] + UP * 1.82f + lean * .8f;
            rod(b - UP * .4f, b + UP * 2.02f + lean, .032f, .026f, 6, M_PAINT, paint(PT_NETPOST));
        }
        for (int i = 0; i + 1 < n; i++) { // one panel, sagging between its posts
            const V3 d = norm(foot[(size_t)i + 1] - foot[(size_t)i]), nrm = norm(cross(UP, d)) * -net.side;
            const int nx = 5, ny = 3;
            const uint32_t s = (uint32_t)m.v.size();
            for (int j = 0; j <= ny; j++)
                for (int q = 0; q <= nx; q++) {
                    const float u = (float)q / nx, v = (float)j / ny, hang = 4 * u * (1 - u);
                    const float x = lrp(foot[(size_t)i].x, foot[(size_t)i + 1].x, u), z = lrp(foot[(size_t)i].z, foot[(size_t)i + 1].z, u);
                    V3 lo = v3(x, W.H(x, z) + .08f, z), hi = mixv(top[(size_t)i], top[(size_t)i + 1], u) - UP * (.11f * hang);
                    V3 p = mixv(hi, lo, v);
                    p.x += net.side * .07f * hang * std::sin(PI * v); // the belly
                    vtx(m, p, nrm, M_NET, 0, 1, u, v);
                }
            for (int j = 0; j < ny; j++)
                for (int q = 0; q < nx; q++) {
                    const uint32_t a0 = s + j * (nx + 1) + q;
                    quad4(m, a0, a0 + 1, a0 + nx + 1, a0 + nx + 2);
                }
        }
    }

    // ---- national flags: hoist at the pole, u along the fly and v down, the breeze carrying them all toward +x
    static const float ASPECT[12] = {1.f, 1.5f, 1.5f, 1.5f, 1.667f, 1.375f, 1.6f, 1.636f, 1.5f, 2.f, 1.5f, 1.5f};
    auto flag = [&](float x, float z, int nation, float tall, float fh) {
        const V3 b = snowAt(x, z), head = b + UP * tall;
        rod(b - UP * .5f, head, .055f, .032f, 7, M_POLE, 0);
        rod(head, head + UP * .09f, .055f, .02f, 6, M_PAINT, paint(PT_METAL));
        const float fw = fh * mn(ASPECT[nation], 1.75f); // a 2:1 flag is flown a touch shallower
        const float hh = fw / ASPECT[nation];
        const int nx = 14, ny = 6;
        const uint32_t s = (uint32_t)m.v.size();
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / nx, v = (float)j / ny;
                vtx(m, head + v3(.04f + fw * u, -.05f - hh * v - .16f * u * u, 0), v3(0, 0, -1), M_NATION, (nation + .5f) / 255.f, 1, u, v, u);
            }
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                const uint32_t a0 = s + j * (nx + 1) + i;
                quad4(m, a0, a0 + 1, a0 + nx + 1, a0 + nx + 2);
            }
    };
    auto flagSpot = [&](float x, float z, float side) { // shuffle outward until the pole has room
        for (int i = 0; i < 6 && !sceneryClear(W, x, z, .5f); i++)
            x += side * 1.1f;
        return x;
    };
    const int host = CO.place.find("Switzerland") != std::string::npos ? 0 : 5;
    Rng F{(uint)CO.id.size() * 77u + 3u};
    int deck = (int)(F() * 12);
    const int perSide = 6 + (int)(F() * 2.99f);
    for (int i = 0; i < perSide; i++)
        for (int s = -1; s <= 1; s += 2) {
            const float z = Z_FINISH - 27 + i * 8.4f + (s > 0 ? 1.2f : 0);
            const float x = flagSpot(W.xc(z) + s * (penOff(W, z) + 4.4f), z, (float)s);
            flag(x, z, deck++ % 12, F.r(6.2f, 7.0f), 1.15f);
        }
    for (int i = 0; i < 3; i++) // the start
        for (int s = -1; s <= 1; s += 2) {
            const float z = 12 + i * 9.f, x = flagSpot(W.xc(z) + s * (W.hw(z) + 2.0f), z, (float)s);
            flag(x, z, i == 0 ? host : deck++ % 12, 6.0f, .95f);
        }
    for (int i = 0; i < (Z_FINISH > 700 ? 2 : 1); i++) { // the host's colours at a view or two
        float z = Z_FINISH * (i ? .68f : .34f);
        const float side = i ? 1.f : -1.f;
        for (int k = 0; k < 14; k++, z += 6) {
            const float x = W.xc(z) + side * (W.hw(z) + 3.6f);
            if (sceneryClear(W, x, z, 1.2f) && sceneryClear(W, x + 2, z, .8f)) {
                flag(x, z, host, 7.0f, 1.5f);
                break;
            }
        }
    }

    // ---- piste markers: a pole and disc in the run's colour, orange-topped on the right as in the Alps
    const bool expert = CO.level == "Expert";
    const int tone = CO.level == "Easy" ? PT_BLUE : CO.level == "Medium" ? PT_RED : PT_BLACK;
    auto disc = [&](V3 c, float r, int col) {
        const int n = 12;
        const uint32_t mid = vtx(m, c, v3(0, 0, -1), M_PAINT, paint(col), 1);
        for (int i = 0; i <= n; i++) {
            const float a = 2 * PI * i / n;
            vtx(m, c + v3(std::cos(a) * r, std::sin(a) * r, 0), v3(0, 0, -1), M_PAINT, paint(col), 1);
        }
        for (int i = 0; i < n; i++)
            tri3(m, mid, mid + 1 + i, mid + 2 + i);
    };
    for (float z = 24; z < Z_FINISH - PEN_BEFORE - 4; z += 45)
        for (int s = -1; s <= 1; s += 2) {
            const float x = W.xc(z) + s * (W.hw(z) + .8f);
            bool board = false;
            for (auto& net : W.nets)
                board = board || (net.side == s && z > net.p[0].z - 19 && z < net.p[0].z - 3);
            if (board || !sceneryClear(W, x, z, .15f))
                continue;
            const V3 b = snowAt(x, z);
            rod(b - UP * .3f, b + UP * 1.18f, .024f, .024f, 6, M_PAINT, paint(PT_SLATE));
            rod(b + UP * 1.18f, b + UP * 1.48f, .030f, .030f, 6, M_PAINT, paint(tone));
            rod(b + UP * 1.48f, b + UP * 1.70f, .026f, .022f, 6, M_PAINT, paint(s > 0 ? PT_ORANGE : PT_SLATE));
            const V3 c = b + v3(0, 1.33f, -.04f);
            disc(c, .14f, tone);
            if (expert) {
                const V3 f = c + v3(0, 0, -.015f);
                quad(f + v3(0, .10f, 0), f + v3(.07f, 0, 0), f + v3(-.07f, 0, 0), f + v3(0, -.10f, 0), v3(0, 0, -1), M_PAINT, paint(PT_YELLOW));
            }
        }
    // ---- chevrons before each netted bend, pointing the way it goes
    for (auto& net : W.nets) {
        const float dir = -net.side; // +1: the piste swings to +x
        for (int i = 0; i < 2; i++) {
            const float z = net.p[0].z - 15 + i * 8.f, x = W.xc(z) + net.side * (W.hw(z) + .5f);
            if (z < 20 || !sceneryClear(W, x, z, .7f))
                continue;
            const V3 b = snowAt(x, z), c = b + UP * 1.35f;
            rod(b - UP * .3f, c - UP * .36f, .04f, .04f, 6, M_PAINT, paint(PT_SLATE));
            auto P = [&](float px, float py, float dz) { return c + v3(px * dir, py, dz); };
            quad(P(-.55f, .38f, 0), P(.55f, .38f, 0), P(-.55f, -.38f, 0), P(.55f, -.38f, 0), v3(0, 0, -1), M_PAINT, paint(PT_YELLOW));
            for (int a = 0; a < 2; a++) { // two arrow heads
                const float o = -.36f + a * .46f;
                quad(P(o, .28f, -.02f), P(o + .20f, .28f, -.02f), P(o + .22f, 0, -.02f), P(o + .42f, 0, -.02f), v3(0, 0, -1), M_PAINT, paint(PT_BLACK));
                quad(P(o + .22f, 0, -.02f), P(o + .42f, 0, -.02f), P(o, -.28f, -.02f), P(o + .20f, -.28f, -.02f), v3(0, 0, -1), M_PAINT, paint(PT_BLACK));
            }
        }
    }

    // ---- the finish pen: padded boards, sponsor-blue and white with a red rail
    if (W.crowdN) {
        std::vector<V3> path;
        const float za = Z_FINISH + PEN_ARC_Z;
        for (float z = Z_FINISH - PEN_BEFORE; z < za - .5f; z += 2.2f)
            path.push_back(v3(W.xc(z) - penOff(W, z), 0, z));
        for (int i = 0; i <= 20; i++) {
            const float a = PI * i / 20;
            path.push_back(v3(W.xc(za) - std::cos(a) * penOff(W, za), 0, za + std::sin(a) * PEN_ARC_R));
        }
        for (float z = za - 2.2f; z > Z_FINISH - PEN_BEFORE - 2.2f; z -= 2.2f)
            path.push_back(v3(W.xc(mx(z, Z_FINISH - PEN_BEFORE)) + penOff(W, z), 0, mx(z, Z_FINISH - PEN_BEFORE)));
        for (size_t i = 0; i + 1 < path.size(); i++) {
            V3 a = path[i], b = path[i + 1];
            if (std::hypot(b.x - a.x, b.z - a.z) < .2f || !sceneryClear(W, (a.x + b.x) * .5f, (a.z + b.z) * .5f, .1f))
                continue;
            a.y = W.H(a.x, a.z);
            b.y = W.H(b.x, b.z);
            const V3 d = b - a, n = norm(cross(UP, v3(d.x, 0, d.z)));
            const int col = i % 4 < 2 ? PT_NAVY : PT_WHITE;
            const V3 g = d * .012f; // a hairline between pads
            for (int s = -1; s <= 1; s += 2) { // both faces
                const V3 o = n * (s * .07f);
                quad(a + g + o + UP * .86f, b - g + o + UP * .86f, a + g + o - UP * .05f, b - g + o - UP * .05f, n * (float)s, M_PAINT, paint(col));
                quad(a + g + o * 1.05f + UP * .56f, b - g + o * 1.05f + UP * .56f, a + g + o * 1.05f + UP * .34f, b - g + o * 1.05f + UP * .34f,
                     n * (float)s, M_PAINT, paint(col == PT_NAVY ? PT_WHITE : PT_RED));
            }
            quad(a + g - n * .07f + UP * .86f, b - g - n * .07f + UP * .86f, a + g + n * .07f + UP * .86f, b - g + n * .07f + UP * .86f, UP, M_PAINT, paint(PT_RED));
        }
    }

    // ---- the crowd. u carries each person's phase, v the height above their feet (what sways), flex how excited they are
    Rng R{9001u + (uint)W.crowdN};
    for (auto& who : W.crowd) {
        const uint32_t first = (uint32_t)m.v.size();
        const V3 base = snowAt(who.x, who.z) - UP * .04f, f = headOf(who.yaw), r = rightOf(who.yaw);
        const float size = R.r(.90f, 1.10f) * (R() < .10f ? .72f : 1.f), stance = R.r(.09f, .16f), lean = R.r(-.04f, .07f);
        static const int COAT[14] = {PT_RED, PT_RED, PT_BLUE, PT_BLUE, PT_YELLOW, PT_GREEN, PT_ORANGE, PT_PINK, PT_TEAL, PT_PURPLE, PT_WHITE, PT_NAVY, PT_LIME, PT_MAROON};
        static const int LEGS[5] = {PT_BLACK, PT_SLATE, PT_NAVY, PT_BLACK, PT_TAN};
        const int coat = COAT[(int)(R() * 13.99f)], legs = LEGS[(int)(R() * 4.99f)], hat = R() < .4f ? coat : COAT[(int)(R() * 13.99f)];
        const float pose = R();
        auto P = [&](float x, float y, float z) { return base + (r * x + f * z + UP * y) * size; };
        for (int s = -1; s <= 1; s += 2)
            rod(P(s * stance, 0, R.r(-.05f, .05f)), P(s * .09f, .82f, 0), .075f * size, .095f * size, 5, M_CROWD, paint(legs), .72f);
        tube(m, {P(0, .76f, 0), P(0, 1.02f, lean * .4f), P(0, 1.34f, lean), P(0, 1.46f, lean)}, {.17f * size, .22f * size, .235f * size, .06f * size}, 7, M_CROWD, paint(coat), 0, 1, .95f);
        const float hy = 1.60f;
        tube(m, {P(0, hy - .14f, lean), P(0, hy - .08f, lean), P(0, hy + .02f, lean), P(0, hy + .09f, lean)}, {.05f * size, .11f * size, .12f * size, .09f * size}, 6, M_CROWD, paint(PT_SKIN), 0, 1);
        tube(m, {P(0, hy + .05f, lean), P(0, hy + .12f, lean), P(0, hy + .19f, lean)}, {.128f * size, .10f * size, .012f * size}, 6, M_CROWD, paint(hat), 0, 1);
        if (R() < .35f)
            rod(P(0, hy + .18f, lean), P(0, hy + .25f, lean), .042f * size, .012f * size, 5, M_CROWD, paint(PT_WHITE));
        for (int s = -1; s <= 1; s += 2) {
            const bool up = pose < .22f || (pose < .34f && s > 0), hold = (pose >= .34f && pose < .50f && s > 0), bell = (pose >= .50f && pose < .58f && s < 0);
            const V3 sh = P(s * .23f, 1.34f, lean);
            const V3 el = up ? P(s * .40f, 1.50f, .05f) : hold || bell ? P(s * .33f, 1.12f, .14f) : P(s * .31f, 1.06f, .02f);
            const V3 hand = up ? P(s * .46f, 1.86f, .10f) : hold ? P(s * .30f, 1.46f, .30f) : bell ? P(s * .22f, 1.16f, .34f) : P(s * .29f, .80f, .06f);
            tube(m, {sh, el, hand}, {.085f * size, .065f * size, .045f * size}, 5, M_CROWD, paint(coat), 0, 1);
            rod(hand, hand + norm(hand - el) * (.09f * size), .045f * size, .025f * size, 5, M_CROWD, paint(PT_BLACK));
            if (hold) { // a little flag on a stick
                const V3 tip = hand + UP * .55f;
                rod(hand - UP * .1f, tip, .012f, .012f, 4, M_CROWD, paint(PT_SLATE));
                const int a = R() < .6f ? PT_RED : PT_BLUE, b = PT_WHITE;
                quad(tip, tip + r * .36f, tip - UP * .12f, tip + r * .36f - UP * .12f, f, M_CROWD, paint(a));
                quad(tip - UP * .12f, tip + r * .36f - UP * .12f, tip - UP * .24f, tip + r * .36f - UP * .24f, f, M_CROWD, paint(b));
            }
            if (bell)
                rod(hand - UP * .02f, hand - UP * .20f, .035f, .085f, 6, M_CROWD, paint(PT_METAL));
        }
        const float phase = R(), keen = pose < .22f ? R.r(.6f, 1.f) : R.r(.05f, .65f);
        for (size_t i = first; i < m.v.size(); i++) {
            m.v[i].u = (uint16_t)(phase * 65535);
            m.v[i].v = (uint16_t)(sat((m.v[i].p[1] - base.y) / 2.5f) * 65535);
            m.v[i].m[3] = (uint8_t)(keen * 255);
        }
    }
}

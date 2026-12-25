// The landmarks of the open mountains, built here out of planks, plate and ice: an old ship held in the ice, a lost plane, a mine head,
// a field of ice towers, a frozen waterfall, a gate of two rock towers. World::layMarks() has their sizes, and what of them is solid
// or can be ridden; this draws them to match. Included by Dressing.h
#pragma once

static inline V3 lrp3(V3 a, V3 b, float t) { return a + (b - a) * t; }

struct MarkB {
    Mesh& m;
    // what things are made of: material and its shade
    struct Stuff {
        int mat;
        float var;
    };
    static constexpr float C(int paint_) { return ((float)paint_ + .5f) / 255.f; }
    void hexa(const V3 p[8], Stuff a, float ao = 1, float v = 0) { // corners: bit 0 x, bit 1 y, bit 2 z; flat faces
        static const int F[6][4] = {{0, 2, 4, 6}, {1, 3, 5, 7}, {0, 1, 4, 5}, {2, 3, 6, 7}, {0, 1, 2, 3}, {4, 5, 6, 7}};
        V3 mid{};
        for (int i = 0; i < 8; i++)
            mid = mid + p[i] * .125f;
        for (auto& f : F) {
            const V3 c = (p[f[0]] + p[f[1]] + p[f[2]] + p[f[3]]) * .25f;
            V3 n = cross(p[f[3]] - p[f[0]], p[f[2]] - p[f[1]]);
            if (len(n) < 1e-6f)
                continue;
            n = norm(n);
            if (dot(n, c - mid) < 0)
                n = n * -1.f;
            uint32_t q[4];
            for (int i = 0; i < 4; i++)
                q[i] = vtx(m, p[f[i]], n, a.mat, a.var, ao, 0, v);
            quad4(m, q[0], q[1], q[2], q[3]);
        }
    }
    void box(V3 c, V3 x, V3 y, V3 z, Stuff a, float ao = 1) {
        V3 p[8];
        for (int i = 0; i < 8; i++)
            p[i] = c + x * (i & 1 ? 1.f : -1.f) + y * (i & 2 ? 1.f : -1.f) + z * (i & 4 ? 1.f : -1.f);
        hexa(p, a, ao);
    }
    void beam(V3 a, V3 b, float w, float h, Stuff s) { // a squared timber from one point to another
        const V3 d = norm(b - a), x = norm(cross(std::fabs(d.y) > .95f ? v3(0, 0, 1) : UP, d)), y = cross(d, x);
        box((a + b) * .5f, x * w, y * h, (b - a) * .5f, s);
    }
    void rod(V3 a, V3 b, float r0, float r1, int n, Stuff s) { tube(m, {a, b}, {r0, r1}, n, s.mat, s.var, 0, 1); }
    void quad(V3 a, V3 b, V3 c, V3 d, Stuff s, float ao = 1) { // a, b along the top; c, d below them
        const V3 n = norm(cross(b - a, c - a));
        const uint32_t i = vtx(m, a, n, s.mat, s.var, ao), j = vtx(m, b, n, s.mat, s.var, ao), k = vtx(m, c, n, s.mat, s.var, ao), l = vtx(m, d, n, s.mat, s.var, ao);
        quad4(m, i, j, k, l);
    }
    void icicle(V3 at, float len_, float r) {
        const size_t v0 = m.v.size();
        tube(m, {at + UP * .15f, at - UP * (len_ * .45f), at - UP * len_}, {r, r * .6f, .01f}, 5, M_ICE, .6f, .18f, (uint)(at.x * 31 + at.z * 17), 1);
        clearIce(m, v0);
    }
    // a skin of points in rows, normals taken from the points themselves
    void skin(const std::vector<V3>& p, int nu, int nv, Stuff s, V3 inside, float ao = 1, bool out = true) {
        const uint32_t base = (uint32_t)m.v.size();
        for (int i = 0; i < nu; i++)
            for (int j = 0; j < nv; j++) {
                const V3 a = p[(size_t)(std::min(nu - 1, i + 1) * nv + j)] - p[(size_t)(std::max(0, i - 1) * nv + j)], b = p[(size_t)(i * nv + std::min(nv - 1, j + 1))] - p[(size_t)(i * nv + std::max(0, j - 1))];
                V3 n = cross(a, b);
                n = len(n) < 1e-8f ? UP : norm(n);
                if ((dot(n, p[(size_t)(i * nv + j)] - inside) < 0) == out)
                    n = n * -1.f;
                vtx(m, p[(size_t)(i * nv + j)], n, s.mat, s.var, ao);
            }
        for (int i = 0; i + 1 < nu; i++)
            for (int j = 0; j + 1 < nv; j++)
                quad4(m, base + (uint)(i * nv + j), base + (uint)(i * nv + j + 1), base + (uint)((i + 1) * nv + j), base + (uint)((i + 1) * nv + j + 1));
    }
};
static constexpr MarkB::Stuff WOOD = {M_POLE, .74f}, PLANK = {M_POLE, .70f}, STEEL = {M_POLE, .38f}, RUST = {M_POLE, .61f}, LIT = {M_POLE, .95f}, SNOWY = {M_SNOW, 0},
                              TAR = {M_PAINT, MarkB::C(19)}, OLD = {M_PAINT, MarkB::C(18)}, CANVAS = {M_PAINT, MarkB::C(20)}, DARK = {M_PAINT, MarkB::C(12)}, ROPE = {M_PAINT, MarkB::C(15)}, GREY = {M_PAINT, MarkB::C(26)};

static void drawShip(const World& W, const World::Mark& q, MarkB& B) {
    const World::Deck* deck = nullptr;
    for (auto& d : W.decks)
        if (d.mark >= 0 && &W.marks[(size_t)d.mark] == &q)
            deck = &d;
    if (!deck)
        return;
    Rng R{(uint)(int)(q.k.z * 7) + 3u};
    // her own axes: along the keel, across the deck and up the masts, all heeled over together
    const V3 f = norm(q.f + UP * q.slope), side = norm(q.r + UP * World::SHIP_LEAN), up = norm(cross(f, side)).y < 0 ? norm(cross(side, f)) : norm(cross(f, side));
    auto at = [&](float s, float d, float h) { // h above the deck there
        V3 p = q.plan(s, d);
        p.y = deck->spot(mx(-26.f, mn(24.f, s))).y + (s > 24 ? (s - 24) * (q.slope + .05f) : 0) + d * World::SHIP_LEAN;
        return p + up * h;
    };
    const int ns = 41, nh = 9;
    const float RAILH = 1.0f;
    auto broken = [&](float s) { return s > 18.5f ? 1.05f : 0.f; }; // the bulwark is gone at the bows, where one rides off
    for (int sd = -1; sd <= 1; sd += 2) {
        std::vector<V3> out, in;
        for (int i = 0; i < ns; i++) {
            const float s = lrp(-26.f, 26.f, (float)i / (ns - 1)), w = World::shipHalf(s) + .15f;
            for (int j = 0; j < nh; j++) {
                const float t = (float)j / (nh - 1), h = lrp(-6.2f, RAILH - broken(s) - .12f * (float)(i % 5 == 2 && s < 18 && s > -20) * R(), t);
                const float full = .60f + .43f * std::sin(mn(1.f, t * 1.25f) * PI * .5f), rake = s > 12 ? (s - 12) / 14 * 3.4f * (t - .85f) : 0; // fuller at the wale, and a stem that rakes
                const float bow = s > 12 ? lrp(1.f, .55f + .45f * t, (s - 12) / 14) : 1;
                out.push_back(at(s + rake, sd * w * full * bow, h));
            }
            for (int j = 0; j < 2; j++)
                in.push_back(at(s, sd * (w - .22f), j ? RAILH - broken(s) : -.1f));
        }
        const V3 mid = at(0, 0, -2);
        // normals from the points, so each side is a smooth run of planking
        B.skin(out, ns, nh, WOOD, mid);
        B.skin(in, ns, 2, OLD, mid, .8f, false);
        for (int i = 0; i + 1 < ns; i++) {
            const float s0 = lrp(-26.f, 26.f, (float)i / (ns - 1)), s1 = lrp(-26.f, 26.f, (float)(i + 1) / (ns - 1));
            auto w = [&](float s) { return (World::shipHalf(s) + .15f) * (s > 12 ? lrp(1.f, .95f, (s - 12) / 14) : 1.f); };
            for (float h : {-.55f, -1.5f}) // the wales: two heavy dark strakes
                B.beam(at(s0, sd * (w(s0) * (h < -1 ? 1.03f : 1.03f) + .02f), h), at(s1, sd * (w(s1) * 1.03f + .02f), h), .10f, .17f, TAR);
            if (s1 < 18.5f) {
                B.beam(at(s0, sd * (w(s0) - .08f), RAILH), at(s1, sd * (w(s1) - .08f), RAILH), .20f, .06f, TAR); // the cap rail, and what lies on it
                if (R() < .75f)
                    B.beam(at(s0, sd * (w(s0) - .08f), RAILH + .12f), at(s1, sd * (w(s1) - .08f), RAILH + .12f), .19f, R.r(.05f, .13f), SNOWY);
                if (R() < .8f)
                    B.icicle(at(lrp(s0, s1, R()), sd * (w(s0) + .13f), RAILH - .05f), R.r(.3f, 1.5f), R.r(.03f, .07f));
            } else
                B.rod(at(s0, sd * (w(s0) - .1f), -.2f), at(s0, sd * (w(s0) - .05f), R.r(.1f, .55f)), .09f, .05f, 4, OLD); // stumps of the frames
            if (i % 5 == 3 && s1 < 14) { // a closed port, and its lid
                const V3 c = at(.5f * (s0 + s1), sd * (w(s0) + .06f), -1.02f);
                B.box(c, f * .42f, up * .30f, side * .05f, TAR);
                B.box(c + side * (sd * .05f), f * .33f, up * .22f, side * .03f, i % 10 == 3 ? LIT : DARK);
            }
        }
    }
    { // the transom: planked across, with the cabin's windows still lit
        const float w = World::shipHalf(-26) + .1f;
        const V3 a = at(-26, -w, .1f), b = at(-26, w, .1f), c = at(-26, -w * .78f, -5.5f), d = at(-26, w * .78f, -5.5f);
        B.quad(a, b, c, d, WOOD);
        for (int i = -1; i <= 1; i += 2)
            B.box(at(-26.1f, (float)i * 3.1f, -1.3f), side * .5f, up * .42f, f * .06f, LIT);
    }
    // the deck: worn planks with the snow blown off in places, and what the wind has left
    for (float s = -26; s < 23.5f; s += 1) {
        const float w = mn(World::shipHalf(s), World::shipHalf(s + 1)) - .05f;
        B.box(at(s + .5f, 0, -.13f), side * w, up * .10f, f * .51f, OLD, .9f);
        for (float d = -w + .3f; d < w; d += .62f)
            B.box(at(s + .5f, d, -.025f), side * .012f, up * .012f, f * .51f, DARK);
    }
    {
        const int nu = 60, nv = 13;
        std::vector<V3> p;
        for (int i = 0; i < nu; i++) {
            const float s = lrp(-26.f, 23.6f, (float)i / (nu - 1)), w = World::shipHalf(s) - .1f;
            for (int j = 0; j < nv; j++) {
                const float t = 2.f * (float)j / (nv - 1) - 1, d = t * w;
                const float bank = .42f * std::pow(std::fabs(t), 5.f) * (t > 0 ? 1.4f : .7f); // drifted deeper on the low side
                p.push_back(at(s, d, -.09f + bank + .15f * vnc(v3(s * .28f, d * .5f, 3), 61) + .05f * vnc(v3(s, d * 1.7f, 9), 62)));
            }
        }
        B.skin(p, nu, nv, SNOWY, at(0, 0, -9));
    }
    // the drift at her stern, that one rides up
    {
        // wind has worked it like the snow it lies on: ripples across the drift, broken along their length, and sides that run out unevenly
        const int nu = 110, nv = 49;
        std::vector<V3> p;
        for (int i = 0; i < nu; i++) {
            const float s = lrp(-52.5f, -25.6f, (float)i / (nu - 1));
            const World::Deck::Pt a = deck->spot(s);
            for (int j = 0; j < nv; j++) {
                const float t = 2.f * (float)j / (nv - 1) - 1, out = 6.f + 3.2f * vnc(v3(s * .13f, t < 0 ? 5.f : 9.f, 2), 65), over = mx(0.f, std::fabs(t) - .50f) / .50f;
                const float d = t < 0 ? -(mn(-t, .50f) / .50f * a.half + over * out) : mn(t, .50f) / .50f * a.half + over * out;
                V3 g = q.plan(s, d);
                const float low = W.H(g.x, g.z) - .5f, y = a.y - .03f + mn(a.half, std::fabs(d)) * (d < 0 ? -1.f : 1.f) * a.lean;
                const float ridge = 1 - std::fabs(vnc(v3(s * .55f + d * .22f, d * .16f, 17), 64)), foot = ss(-52.5f, -48.f, s);
                const float bump = foot * (.13f * ridge * ridge * ridge + .07f * vnc(v3(s * .22f, d * .3f, 4), 66) + .025f * vnc(v3(s * 1.9f, d * .8f, 8), 67)) - .06f;
                g.y = lrp(y, low, ss(0, 1, over)) + bump;
                p.push_back(g);
            }
        }
        const V3 c = q.plan(-38, 0);
        B.skin(p, nu, nv, SNOWY, v3(c.x, deck->spot(-38).y - 200, c.z));
    }
    // pressure ice, broken up and shouldered against her all round
    for (float s = -25; s < 29; s += R.r(1.0f, 2.2f))
        for (int sd = -1; sd <= 1; sd += 2) {
            const float w = s < 26 ? World::shipHalf(s) * .92f : 0;
            const V3 p = q.plan(s, sd * (w + R.r(.5f, 2.6f)));
            const V3 g = v3(p.x, W.H(p.x, p.z), p.z), out = norm(q.r * (float)sd + q.f * R.r(-.6f, .6f)), al = norm(cross(UP, out));
            const float r = R.r(.5f, 1.5f), tilt = R.r(.3f, 1.0f);
            const V3 lie = norm(out * std::cos(tilt) - UP * std::sin(tilt)), n = norm(cross(al, lie));
            V3 k[8];
            for (int i = 0; i < 8; i++)
                k[i] = g + UP * (r * .35f) + al * ((i & 1 ? 1.f : -1.f) * r * R.r(.7f, 1.1f)) + lie * ((i & 4 ? 1.f : -1.f) * r * R.r(.7f, 1.2f)) + n * ((i & 2 ? 1.f : -1.f) * .2f);
            B.hexa(k, R() < .55f ? MarkB::Stuff{M_ICE, R.r(.3f, .6f)} : SNOWY, 1, 1);
        }
    // masts, yards and what is left of the sails
    struct MastK {
        float s, h, r;
        int yards;
        float d; // off the middle of the deck, to port, so that the line a rider takes stays clear of them
    };
    static const MastK MASTS[3] = {{-13, 13.5f, .30f, 2, -2.6f}, {3, 20, .40f, 3, -2.6f}, {16, 17.5f, .36f, 3, -2.6f}};
    for (int mi = 0; mi < 3; mi++) {
        const MastK& k = MASTS[mi];
        auto on = [&](float h) { return at(k.s, k.d, h) - f * (h * .03f); };
        B.rod(on(-.5f), on(k.h * .6f), k.r, k.r * .8f, 9, WOOD);
        B.rod(on(k.h * .56f) + f * (k.r * .9f), on(k.h) + f * (k.r * .9f), k.r * .62f, k.r * .3f, 7, WOOD);
        if (mi == 0) { // the mizzen went over the side: its head hangs in its own rigging
            const V3 j = on(k.h);
            B.rod(j, j + side * 3.2f - up * 4.6f - f * .8f, .15f, .08f, 6, OLD);
        }
        B.box(on(k.h * .58f), side * .95f, up * .06f, f * .7f, TAR); // the top
        B.box(on(k.h * .58f) + up * .13f, side * .8f, up * .08f, f * .55f, SNOWY);
        for (int y = 0; y < k.yards; y++) {
            const float h = k.h * (.40f + .235f * (float)y), half = (7.4f - 1.7f * (float)y) * (mi ? 1.f : .72f), cant = R.r(-.10f, .10f) + (mi == 2 && y == 1 ? .30f : 0.f);
            const V3 c = on(h) + f * (k.r + .22f), a = norm(side + up * cant + f * R.r(-.12f, .12f));
            tube(B.m, {c - a * half, c, c + a * half}, {.07f, .17f, .07f}, 6, WOOD.mat, WOOD.var, 0, 1);
            for (float u = -.9f; u < .9f; u += .23f) // snow along it
                if (R() < .6f)
                    B.beam(c + a * (half * u) + up * .19f, c + a * (half * (u + .2f)) + up * .18f, .10f, .05f, SNOWY);
            for (int sd = -1; sd <= 1; sd += 2) { // furled along the yard in lumps, and torn down in rags
                std::vector<V3> line;
                std::vector<float> fat;
                for (int i = 0; i <= 9; i++) {
                    const float u = lrp(.08f, .93f, (float)i / 9);
                    line.push_back(c + a * (sd * half * u) - up * (.24f + .07f * std::sin((float)i * 2.1f)) + f * .1f);
                    fat.push_back(lrp(.30f, .10f, u) * (.8f + .35f * R()));
                }
                tube(B.m, line, fat, 7, CANVAS.mat, CANVAS.var, .25f, R.s, .95f);
                for (float u = .15f; u < .9f; u += .17f) {
                    if (R() < .42f)
                        continue;
                    const float w = half * R.r(.07f, .14f), fall = R.r(.8f, 3.6f) * (1 - .4f * u), blow = R.r(-.5f, .9f);
                    V3 p0 = c + a * (sd * half * u - w) - up * .3f, p1 = c + a * (sd * half * u + w) - up * .3f;
                    for (int i = 1; i <= 4; i++) { // a rag, narrowing
                        const float t = (float)i / 4, nw = 1 - .75f * t * R.r(.6f, 1.f);
                        const V3 mid = c + a * (sd * half * u) - up * (.3f + fall * t) + f * (blow * t * t + .22f * std::sin(t * 7 + u * 20));
                        const V3 n0 = mid - a * (w * nw), n1 = mid + a * (w * nw);
                        B.quad(p0, p1, n0, n1, CANVAS);
                        p0 = n0, p1 = n1;
                    }
                }
            }
            for (int i = 0; i < 5; i++)
                B.icicle(c + a * (half * R.r(-.95f, .95f)) - up * .1f, R.r(.3f, 1.1f), R.r(.025f, .05f));
        }
        // shrouds down to the rail, with their ratlines; then a stay to the next mast
        const V3 head = on(k.h * .57f);
        for (int sd = -1; sd <= 1; sd += 2) {
            V3 foot[4];
            for (int i = 0; i < 4; i++) {
                const float s = k.s - 1.6f + 1.05f * (float)i;
                foot[i] = at(s, sd * (World::shipHalf(s) + .1f), RAILH);
                if (!(mi == 0 && i == 1 && sd > 0)) // one of them has parted
                    B.rod(foot[i], head, .035f, .03f, 3, ROPE);
            }
            for (float t = .08f; t < .88f; t += .075f)
                if (R() < .85f)
                    B.rod(lrp3(foot[0], head, t), lrp3(foot[3], head, t), .02f, .02f, 3, ROPE);
        }
        const V3 to = mi < 2 ? at(MASTS[mi + 1].s, MASTS[mi + 1].d, 1.4f) : at(28.5f, 0, .6f);
        B.rod(on(k.h * .93f), to, .035f, .035f, 3, ROPE);
        B.rod(on(k.h * .57f), to, .035f, .035f, 3, ROPE);
        if (mi < 2) { // the warm light someone has left burning
            const V3 l = on(3.2f) + f * -.7f;
            B.rod(on(3.75f), l + UP * .5f, .025f, .025f, 4, TAR);
            B.box(l, side * .15f, up * .21f, f * .15f, LIT);
            for (float h : {-.25f, .25f})
                B.box(l + up * h, side * .2f, up * .04f, f * .2f, TAR);
        }
    }
    { // the bowsprit: snapped, its outer end hanging by the stays
        const V3 a = at(21.5f, 0, -.55f), b = at(29.5f, 0, .55f);
        B.rod(a, b, .30f, .22f, 8, WOOD);
        B.rod(b + up * .1f, b + f * 3.6f - up * 2.1f - side * 1.1f, .17f, .10f, 7, OLD);
        for (float t : {.3f, .8f})
            B.rod(at(26, 0, -3.8f), lrp3(a, b, t), .03f, .03f, 3, ROPE);
        for (int i = 0; i < 9; i++)
            B.icicle(lrp3(a, b, .45f + .06f * (float)i) - up * .2f, R.r(.4f, 1.5f), R.r(.03f, .06f));
    }
}

static void drawPlane(const World& W, const World::Mark& q, MarkB& B) {
    Rng R{(uint)(int)(q.k.z * 5) + 11u};
    auto ground = [&](float s, float d, float h) {
        V3 p = q.plan(s, d);
        p.y = W.H(p.x, p.z) + h;
        return p;
    };
    // a piece of the hull: rings about an axis, torn at its ends, ribbed inside, snow on its back
    auto hull = [&](V3 a, V3 b, const std::vector<float>& r, bool tornA, bool tornB, float snow, bool windows) {
        const V3 d = norm(b - a), x = norm(cross(UP, d)), y = norm(cross(d, x));
        const int nu = (int)r.size(), nv = 28;
        std::vector<V3> p, sp, cap;
        for (int i = 0; i < nu; i++) {
            const float u = (float)i / (nu - 1);
            sp.push_back(lrp3(a, b, u));
            for (int j = 0; j < nv; j++) {
                const float an = 2 * PI * (float)j / nv;
                const float tear = (tornA && i == 0) || (tornB && i == nu - 1) ? R.r(-.55f, .55f) : 0;
                p.push_back(sp.back() + (x * std::cos(an) + y * std::sin(an)) * (r[(size_t)i] * (1 + .012f * vnc(v3(an * 3, u * 9, 1), 71))) + d * tear);
            }
        }
        sheet(B.m, p, sp, nu, nv, STEEL.mat, STEEL.var, .95f, .95f);
        for (int i = 1; i + 1 < nu; i++) { // the frames, showing as a line of rivets outside and a rib within
            std::vector<V3> ring;
            for (int j = 0; j < nv; j++) {
                const float an = 2 * PI * (float)j / nv, an2 = 2 * PI * (float)(j + 1) / nv;
                B.rod(sp[(size_t)i] + (x * std::cos(an) + y * std::sin(an)) * (r[(size_t)i] - .02f), sp[(size_t)i] + (x * std::cos(an2) + y * std::sin(an2)) * (r[(size_t)i] - .02f), .035f, .035f, 3, GREY);
            }
        }
        if (snow > 0) {
            const int nc = 15;
            for (int i = 0; i < nu; i++)
                for (int j = 0; j < nc; j++) {
                    const float t = 2.f * (float)j / (nc - 1) - 1, edge = 1 - std::fabs(t), wide = snow * (1 + .28f * vnc(v3((float)i * .9f, t * 2, 5), 72));
                    const float an = PI * .5f + t * wide;
                    cap.push_back(sp[(size_t)i] + (x * std::cos(an) + y * std::sin(an)) * (r[(size_t)i] + (edge < .01f ? -.03f : .05f + .22f * ss(0, .5f, edge))));
                }
            B.skin(cap, nu, nc, SNOWY, (a + b) * .5f);
        }
        if (windows)
            for (int i = 0; i + 1 < nu; i++)
                for (int sd = -1; sd <= 1; sd += 2) {
                    const V3 c = (sp[(size_t)i] + sp[(size_t)i + 1]) * .5f + (x * (.965f * sd) + y * .30f) * r[(size_t)i];
                    B.box(c, d * .23f, norm(y - x * (.3f * sd)) * .21f, x * .06f, DARK);
                }
    };
    const V3 a = ground(-9, 0, 1.35f), b = ground(7.5f, 0, 1.35f);
    hull(a, b, std::vector<float>(13, 2.5f), true, true, 1.1f, true); // a bit fuller than the first cut, so she reads at a distance
    { // the drift banked up against her low side, where the wind put it
        const int nu = 14, nv = 9;
        for (int sd = -1; sd <= 1; sd += 2) { // one drift on each side, each a smooth sheet of its own
            std::vector<V3> p;
            for (int i = 0; i < nu; i++) {
                const float s = lrp(-11.f, 10.f, (float)i / (nu - 1));
                for (int j = 0; j < nv; j++) {
                    const float u = (float)j / (nv - 1), side = mx(0.f, mn(1.f, .6f + .4f * vnc(v3(s * .3f, u * 2, 9 + sd), 76)));
                    const V3 g = q.plan(s, (float)sd * (2.4f + 2.6f * u));
                    p.push_back(v3(g.x, W.H(g.x, g.z) + .25f + .9f * (1 - u) * (1 - u) * side + .05f * vnc(v3(s * 1.1f, u * 4, 3), 77), g.z));
                }
            }
            B.skin(p, nu, nv, SNOWY, q.o - UP * 4.f);
        }
    }
    { // cables and lining hanging in the breaks
        for (int i = 0; i < 7; i++) {
            const V3 p = (i & 1 ? a : b) + v3(0, 1.9f, 0) + q.r * R.r(-1.f, 1.f);
            B.rod(p, p - UP * R.r(.3f, .9f) + q.r * R.r(-.3f, .3f), .02f, .015f, 3, DARK);
        }
    }
    { // her nose, rolled a little way ahead
        const V3 c = ground(15, -7.5f, 1.1f), d = norm(q.f * .75f - q.r * .65f - UP * .12f), x = norm(cross(UP, d)), y = cross(d, x);
        hull(c - d * 2.6f, c + d * 2.7f, {2.1f, 2.05f, 1.95f, 1.72f, 1.36f, .85f, .25f}, true, false, .7f, false);
        for (int sd = -1; sd <= 1; sd += 2) // the windscreen
            for (int k = 0; k < 2; k++)
                B.box(c + d * (.62f - .45f * (float)k) + y * (1.52f + .13f * (float)k) + x * (sd * (.42f + .55f * (float)k)), norm(x - d * (.35f * sd * (float)k)) * .36f, norm(y - d * .8f) * .26f, norm(d + y * .8f) * .16f, DARK);
    }
    { // and her tail, on its side a little: cone, fin, rudder and the two small wings
        const V3 c = ground(-16.5f, -7, 1.2f), d = norm(q.f * -.9f - q.r * .3f + UP * .10f), roll = norm(UP + q.r * -.28f), x = norm(cross(roll, d)), y = cross(d, x);
        hull(c - d * 3.2f, c + d * 4, {2.05f, 1.9f, 1.66f, 1.36f, 1.0f, .62f, .25f}, true, false, .7f, true);
        auto fin = [&](V3 root, V3 out, V3 back, float span, float c0, float c1, float th) {
            const V3 n = norm(cross(out, back));
            V3 p[8];
            for (int i = 0; i < 8; i++) {
                const bool tip = i & 2;
                const float ch = tip ? c1 : c0;
                p[i] = root + out * (tip ? span : 0.f) + back * ((i & 4 ? ch : 0.f) + (tip ? .9f : 0.f)) + n * ((i & 1 ? 1.f : -1.f) * th * (tip ? .5f : 1.f) * (i & 4 ? .3f : 1.f));
            }
            B.hexa(p, STEEL);
            B.beam(root + out * (span + .02f) + back * .95f, root + out * (span + .02f) + back * (.9f + c1), .1f, .07f, SNOWY);
        };
        fin(c + d * .7f + y * 1.0f, y, d, 4.4f, 3.0f, 1.5f, .16f);
        fin(c + d * 1.5f + x * .8f, x, d, 3.6f, 2.0f, 1.1f, .12f);
        fin(c + d * 1.5f - x * .8f, x * -1.f, d, 2.2f, 2.0f, 1.4f, .12f); // broken short
    }
    // a wing: sections along it, thick in front and fine behind
    auto wing = [&](auto place, int n, float c0, float c1, float snow) { // place(u, chord -.35.. .65, up)
        std::vector<V3> top, low, cap;
        const int nv = 11;
        for (int i = 0; i <= n; i++) {
            const float u = (float)i / (float)n, ch = lrp(c0, c1, u);
            for (int j = 0; j < nv; j++) {
                const float t = (float)j / (nv - 1), th = .115f * ch * 2.6f * (std::sqrt(t) - t) * 1.05f + .01f;
                top.push_back(place(u, (t - .35f) * ch, th * 1.3f)), low.push_back(place(u, (t - .35f) * ch, -th * .7f));
                cap.push_back(place(u, (t - .35f) * ch, th * 1.3f + (j == 0 || j == nv - 1 ? -.02f : .03f + .15f * mx(0.f, snow + .8f * vnc(v3(u * 7, t * 3, 2), 75)))));
            }
        }
        const V3 mid = place(.5f, .1f * c0, 0);
        B.skin(top, n + 1, nv, STEEL, mid - UP * 60.f), B.skin(low, n + 1, nv, STEEL, mid + UP * 60.f);
        if (snow > -1)
            B.skin(cap, n + 1, nv, SNOWY, mid - UP * 60.f);
        for (int i = 1; i < n; i += 2) { // where the plates meet
            const float u = (float)i / (float)n, ch = lrp(c0, c1, u);
            B.beam(place(u, -.3f * ch, .19f * ch * .7f), place(u, .55f * ch, .06f), .03f, .012f, DARK);
        }
    };
    auto engine = [&](V3 c, V3 d, float dead) { // nacelle, cowl and a propeller that was turning when it hit
        const V3 x = norm(cross(UP, d)), y = cross(d, x);
        tube(B.m, {c - d * 2.2f, c - d * 1.0f, c, c + d * .9f, c + d * 1.25f}, {.25f, .70f, .88f, .90f, .70f}, 16, STEEL.mat, STEEL.var, .02f, 91, 1);
        tube(B.m, {c + d * 1.24f, c + d * 1.1f}, {.70f, .1f}, 16, DARK.mat, DARK.var, 0, 1);
        for (int i = 0; i < 9; i++) // cylinders
            B.rod(c + d * 1.18f + (x * std::cos(i * .698f) + y * std::sin(i * .698f)) * .2f, c + d * 1.18f + (x * std::cos(i * .698f) + y * std::sin(i * .698f)) * .62f, .10f, .10f, 5, GREY);
        B.rod(c + d * 1.1f, c + d * 1.75f, .17f, .06f, 8, GREY);
        for (int i = 0; i < 3; i++) {
            const float an = dead + 2.094f * (float)i;
            const V3 o = x * std::cos(an) + y * std::sin(an), w = norm(cross(d, o));
            V3 p0 = c + d * 1.5f + o * .15f;
            for (int k = 1; k <= 6; k++) { // each bent back harder toward its tip
                const float t = (float)k / 6, bend = 1.15f * t * t * (i == 1 ? .25f : 1.f);
                const V3 p1 = c + d * 1.5f + o * (.15f + 1.75f * t * (1 - .22f * bend)) - d * (bend * .85f);
                const V3 along = p1 - p0, wd = norm(w + d * .5f) * (.17f - .05f * t);
                B.box((p0 + p1) * .5f, wd, norm(cross(along, wd)) * .025f, along * .52f, k == 6 ? MarkB::Stuff{M_PAINT, MarkB::C(2)} : DARK);
                p0 = p1;
            }
        }
        B.box(c + UP * .93f - d * .2f, x * .45f, UP * .09f, d * .7f, SNOWY);
    };
    { // the left wing, still on her and dug in at its tip
        const V3 root = lrp3(a, b, .5f) - q.r * 1.7f, tip = ground(-2.2f, -15.5f, .15f), out = tip - root;
        wing([&](float u, float ch, float h) { return root + out * u - UP * (.25f * std::sin(u * PI)) + q.f * -ch * 1.f + UP * h; }, 14, 4.2f, 2.0f, .15f);
        engine(root + out * .33f + q.f * 1.9f - UP * .25f, norm(q.f - UP * .10f), .5f);
    }
    for (auto& d : W.decks) // and the right one, lying where it fell, its root in the air: the kicker
        if (d.mark >= 0 && &W.marks[(size_t)d.mark] == &q) {
            const float s0 = d.pts.front().s, s1 = d.pts.back().s;
            wing(
                [&](float u, float ch, float h) {
                    const float s = lrp(s0, s1, u);
                    const World::Deck::Pt p = d.spot(s);
                    const float w = lrp(3.0f, 4.7f, u), k = (ch / w + .35f - .5f) * 2; // square across the line one rides
                    const V3 e = q.plan(s, 8);
                    return v3(e.x, p.y - .10f, e.z) + q.r * (k * (p.half + .15f)) + UP * (h * .35f);
                },
                14, 3.0f, 4.7f, -.25f);
            const V3 e = q.plan(s1, 8);
            const float y = d.pts.back().y;
            for (float k : {-1.3f, -.4f, .5f, 1.4f}) // torn spars at its root, short of the edge
                B.rod(v3(e.x, y - .35f, e.z) + q.r * k, v3(e.x, y - .42f, e.z) + q.r * (k * 1.05f) + q.f * R.r(.3f, .8f), .07f, .03f, 5, GREY);
            for (float s = s0 + 7; s < s1; s += 2.2f) // what holds it up: snow, and its own undercarriage
                for (float k : {-1.2f, 1.2f}) {
                    const V3 g = q.plan(s, 8 + k);
                    B.rod(v3(g.x, W.H(g.x, g.z) - .3f, g.z), v3(g.x, d.spot(s).y - .2f, g.z), .7f, .5f, 7, SNOWY);
                }
        }
    engine(ground(9.5f, 13.5f, .55f), norm(q.f * .5f + q.r * .8f + UP * .25f), 1.2f);
    for (int i = 0; i < 16; i++) { // plates thrown down the hill
        const V3 g = ground(R.r(-6, 17), R.r(-13, 5) , .08f);
        if (std::fabs(dot(g - q.o, q.r)) < 2.6f)
            continue;
        const V3 x = norm(v3(R.r(-1, 1), R.r(-.3f, .3f), R.r(-1, 1))), z = norm(cross(x, norm(v3(R.r(-.4f, .4f), 1, R.r(-.4f, .4f))))), y = cross(z, x);
        B.box(g, x * R.r(.2f, .8f), y * .02f, z * R.r(.15f, .5f), STEEL);
    }
}

static void drawMine(const World& W, const World::Mark& q, MarkB& B) {
    Rng R{(uint)(int)(q.k.z * 9) + 5u};
    auto ground = [&](float s, float d, float h) {
        V3 p = q.plan(s, d);
        p.y = W.H(p.x, p.z) + h;
        return p;
    };
    const float base = mx(ground(-3, 0, 0).y, ground(3, 0, 0).y);
    auto at = [&](float s, float d, float h) {
        V3 p = q.plan(s, d);
        p.y = base + h;
        return p;
    };
    const V3 up = UP;
    // the headframe: four legs drawn in toward the top, two long rakers behind to take the pull of the rope
    const float TOP = 12;
    auto leg = [&](float s, float d, float h) { return at(s * lrp(2.8f, 1.3f, h / TOP), d * lrp(2.6f, 1.2f, h / TOP), h); };
    for (float s : {-1.f, 1.f})
        for (float d : {-1.f, 1.f}) {
            const V3 foot = ground(s * 2.8f, d * 2.6f, -.6f);
            B.beam(foot, leg(s, d, TOP), .20f, .20f, WOOD);
            B.box(ground(s * 2.8f, d * 2.6f, .05f), q.r * .5f, up * .35f, q.f * .5f, SNOWY);
        }
    for (float d : {-1.f, 1.f})
        B.beam(ground(-9.5f, d * 3.f, -.6f), leg(-1, d, TOP - .4f), .18f, .20f, WOOD);
    const float lev[5] = {1.6f, 4.4f, 7, 9.5f, TOP};
    for (int i = 0; i < 5; i++) {
        for (float s : {-1.f, 1.f})
            B.beam(leg(s, -1, lev[i]) - q.r * .3f, leg(s, 1, lev[i]) + q.r * .3f, .12f, .15f, WOOD), B.beam(leg(s, -1, lev[i]) + up * .2f, leg(s, 1, lev[i]) + up * .2f, .13f, .06f, SNOWY);
        for (float d : {-1.f, 1.f})
            B.beam(leg(-1, d, lev[i]) - q.f * .3f, leg(1, d, lev[i]) + q.f * .3f, .12f, .15f, WOOD);
        if (i < 4) {
            for (float s : {-1.f, 1.f})
                for (float k : {-1.f, 1.f})
                    if (!(i == 1 && s > 0 && k > 0)) // one brace has gone
                        B.beam(leg(s, -k, lev[i]), leg(s, k, lev[i + 1]), .07f, .11f, PLANK);
            for (float d : {-1.f, 1.f})
                for (float k : {-1.f, 1.f})
                    B.beam(leg(-k, d, lev[i]), leg(k, d, lev[i + 1]), .07f, .11f, PLANK);
        }
    }
    for (float d = -1.5f; d <= 1.6f; d += .5f)
        if (std::fabs(d) > .3f)
            B.beam(at(-1.7f, d, TOP + .2f), at(1.7f, d, TOP + .2f), .20f, .05f, PLANK);
    for (float d : {-1.45f, 1.45f}) // a handrail
        for (float h : {.7f, 1.2f})
            B.rod(at(-1.7f, d, TOP + h), at(1.7f, d, TOP + h), .04f, .04f, 4, GREY);
    { // the wheel, standing in its bearings with the rope over it
        const V3 c = at(0, 0, TOP + 2.0f);
        const float r = 1.75f;
        const int n = 28;
        for (int i = 0; i < n; i++) {
            const float a = 2 * PI * (float)i / n, b = 2 * PI * (float)(i + 1) / n;
            for (float d : {-.13f, .13f})
                B.rod(c + (q.f * std::cos(a) + up * std::sin(a)) * r + q.r * d, c + (q.f * std::cos(b) + up * std::sin(b)) * r + q.r * d, .07f, .07f, 5, RUST);
            if (i % 4 == 0)
                B.rod(c, c + (q.f * std::cos(a) + up * std::sin(a)) * r, .06f, .05f, 5, RUST);
            if (std::sin(a) > .35f)
                B.beam(c + (q.f * std::cos(a) + up * std::sin(a)) * (r + .11f), c + (q.f * std::cos(b) + up * std::sin(b)) * (r + .11f), .17f, .06f, SNOWY);
        }
        B.rod(c - q.r * .75f, c + q.r * .75f, .14f, .14f, 9, RUST);
        for (float d : {-.6f, .6f})
            for (float s : {-.9f, .9f})
                B.beam(at(s, d, TOP + .1f), c + q.r * d, .11f, .11f, WOOD);
        B.rod(c + q.f * r, at(1.5f, 0, .4f), .03f, .03f, 4, DARK);
        B.rod(c + (q.f * -.75f + up * .66f) * r, ground(-3.5f, -10, 3.0f), .03f, .03f, 4, DARK); // away to the winding house
    }
    // the collar of the shaft: heavy timbers round a black hole, boarded over
    for (float s : {-1.5f, 1.5f})
        for (float h : {.15f, .5f, .85f})
            B.beam(at(s, -1.8f, h), at(s, 1.8f, h), .17f, .17f, WOOD), B.beam(at(-1.8f, s, h + .17f), at(1.8f, s, h + .17f), .17f, .17f, WOOD);
    B.box(at(0, 0, .55f), q.r * 1.4f, up * .05f, q.f * 1.4f, DARK);
    for (float d = -1.2f; d < 1.4f; d += .55f)
        B.beam(at(-1.6f, d, 1.15f), at(1.6f, d + R.r(-.3f, .3f), 1.15f), .19f, .04f, PLANK);
    { // the winding house: long, low, leaning on its own snow
        const float d0 = -14.4f, d1 = -8.4f, s0 = -6.5f, s1 = 6.5f;
        float lo = 1e9f, hi = -1e9f;
        for (float s : {s0, 0.f, s1})
            for (float d : {d0, d1}) {
                const float g = ground(s, d, 0).y;
                lo = mn(lo, g), hi = mx(hi, g);
            }
        const float fl = lrp(lo, hi, .3f), wall = 3.2f, lean = .16f;
        auto in = [&](float s, float d, float h) {
            V3 p = q.plan(s, d + lean * mx(0.f, h) * .4f);
            p.y = fl + h;
            return p;
        };
        for (float d : {d0, d1})
            for (float s = s0; s < s1 - .01f; s += .5f) { // upright boards, some short and some gone
                if (R() < .05f)
                    continue;
                B.beam(in(s + .25f, d, lo - fl - .5f), in(s + .25f, d, wall - .05f * R()), .235f, .045f, R() < .3f ? OLD : PLANK);
            }
        for (float d : {d0 + .05f, d1 - .05f})
            for (float s = s0; s <= s1; s += 3.25f)
                B.beam(in(s, d, -.6f), in(s, d, wall), .11f, .11f, WOOD);
        const float md = .5f * (d0 + d1), rise = 2.1f;
        for (float s : {s0, s1})
            for (float d = d0; d < d1 - .01f; d += .5f) {
                const float h = wall + rise * (1 - std::fabs(d + .25f - md) / (md - d0));
                if (s > 0 && std::fabs(d + .25f - md) < 1.2f) { // the doors stand open on the dark, with a light inside
                    B.beam(in(s, d + .25f, 2.7f), in(s, d + .25f, h), .235f, .045f, PLANK);
                    continue;
                }
                B.beam(in(s, d + .25f, lo - fl - .5f), in(s, d + .25f, h), .235f, .045f, R() < .3f ? OLD : PLANK);
            }
        for (int sd = -1; sd <= 1; sd += 2) {
            const V3 r0 = in(s0 - .5f, md, wall + rise), r1 = in(s1 + .5f, md, wall + rise), e0 = in(s0 - .5f, md + sd * (md - d0 + .6f), wall - .4f), e1 = in(s1 + .5f, md + sd * (md - d0 + .6f), wall - .4f);
            V3 n = norm(cross(r1 - r0, e0 - r0));
            n = n.y < 0 ? n * -1.f : n;
            V3 p[8], c[8];
            for (int i = 0; i < 8; i++) {
                const V3 b = i & 4 ? (i & 1 ? r1 : e1) : (i & 1 ? r0 : e0);
                p[i] = b + n * (i & 2 ? .08f : 0.f);
                c[i] = b + n * (i & 2 ? .08f + (i & 1 ? .42f : .30f) : .08f) + (i & 1 ? v3(0, 0, 0) : norm(r0 - e0) * R.r(.0f, .25f));
            }
            B.hexa(p, RUST), B.hexa(c, SNOWY);
        }
        for (float s : {-3.6f, 1.2f})
            B.box(in(s, d1 + .07f, 1.7f), q.f * .5f, up * .45f, q.r * .05f, OLD), B.box(in(s, d1 + .1f, 1.7f), q.f * .40f, up * .35f, q.r * .05f, LIT);
        B.box(in(s1 - 1.2f, md, 1.4f), q.r * 1.1f, up * 1.3f, q.f * .05f, DARK);
        B.box(in(s1 + .1f, md - 1.5f, 2.4f), q.r * .13f, up * .18f, q.f * .13f, LIT);
        B.rod(in(-2, md - 1.2f, wall + .8f), in(-2, md - 1.2f, wall + rise + 1.9f), .22f, .22f, 9, RUST); // a stove pipe
        B.rod(in(-2, md - 1.2f, wall + rise + 1.9f), in(-2, md - 1.2f, wall + rise + 2.0f), .33f, .33f, 9, RUST);
    }
    // the ore track on its sleepers, and a siding beside it where the carts stand
    auto track = [&](float s0, float s1, float d, bool near) {
        for (float s = s0; s < s1; s += .85f)
            B.beam(ground(s, d - .85f, .10f), ground(s, d + .25f, .10f), .11f, .08f, OLD);
        for (float s = s0; s < s1 - .01f; s += 2)
            for (float o : {-.6f, 0.f})
                if (o < 0 || !near)
                    B.beam(ground(s, d + o, .26f), ground(mn(s1, s + 2), d + o, .26f), .035f, .07f, RUST);
    };
    track(-13, 13, 9, true);
    track(-9, 6, 12.7f, false);
    auto cart = [&](V3 c, V3 f, V3 u, bool full) {
        const V3 r = norm(cross(u, f));
        V3 p[8];
        for (int i = 0; i < 8; i++)
            p[i] = c + r * ((i & 1 ? 1.f : -1.f) * (i & 2 ? .62f : .40f)) + f * ((i & 4 ? 1.f : -1.f) * (i & 2 ? .95f : .72f)) + u * (i & 2 ? 1.22f : .42f);
        B.hexa(p, RUST);
        for (float s : {-.93f, .93f})
            B.beam(c + f * s + r * -.64f + u * 1.22f, c + f * s + r * .64f + u * 1.22f, .05f, .06f, GREY);
        for (float s : {-.62f, .62f})
            B.beam(c + f * -.95f + r * s + u * 1.22f, c + f * .95f + r * s + u * 1.22f, .05f, .06f, GREY);
        if (full) {
            for (int i = 0; i < 9; i++) {
                const V3 o = c + r * R.r(-.4f, .4f) + f * R.r(-.7f, .7f) + u * R.r(1.15f, 1.35f);
                const float z = R.r(.14f, .30f);
                B.box(o, norm(r + u * R.r(-.6f, .6f)) * z, norm(u + f * R.r(-.6f, .6f)) * z, norm(f + r * R.r(-.6f, .6f)) * z, {M_ROCK, 0});
            }
            B.box(c + u * 1.38f, r * .42f, u * .09f, f * .7f, SNOWY);
        } else
            B.box(c + u * 1.17f, r * .57f, u * .03f, f * .9f, SNOWY);
        for (float s : {-.45f, .45f})
            for (float d : {-.34f, .34f})
                B.rod(c + f * s + r * (d - .05f) + u * .22f, c + f * s + r * (d + .05f) + u * .22f, .24f, .24f, 10, GREY);
    };
    for (float s : {-7.f, -4.6f})
        cart(ground(s, 12.4f, .3f), norm(ground(s + 1, 12.4f, 0) - ground(s - 1, 12.4f, 0)), UP, s < -5);
    cart(ground(3, 12.9f, .5f), norm(q.f + q.r * .4f), norm(UP * .3f + q.r), false); // and one tipped over
    for (int i = 0; i < 22; i++) { // spoil
        const V3 g = ground(R.r(6, 13), R.r(11.5f, 16), 0);
        const float z = R.r(.2f, .7f);
        B.box(g + UP * (z * .3f), norm(v3(1, R.r(-.5f, .5f), R.r(-.5f, .5f))) * z, norm(v3(R.r(-.5f, .5f), 1, R.r(-.5f, .5f))) * (z * .8f), norm(v3(R.r(-.5f, .5f), R.r(-.5f, .5f), 1)) * z, R() < .4f ? SNOWY : MarkB::Stuff{M_ROCK, 0});
    }
}

static void drawSerac(const World& W, const World::Serac& q, MarkB& B) {
    Rng R{q.seed};
    const V3 f = headOf(q.yaw), r = rightOf(q.yaw);
    if (q.down) { // one that has come down: a long block on its side along its yaw, with a little snow on its back
        const float rr = q.r * R.r(.85f, 1.05f);
        B.box(q.p + UP * (rr * .6f), r * rr, UP * (rr * .6f), f * (q.h * .5f), {M_ICE, R.r(.3f, .6f)});
        B.box(q.p + UP * (rr * 1.25f) + f * (q.h * .45f), r * (rr * .7f), UP * (rr * .2f), f * (q.h * .3f), SNOWY);
        return;
    }
    // two or three great blocks, split along the beds and slipped a little on each other, the lot leaning up to about 12 degrees
    const int n = q.h > 6 ? 3 : 2;
    const V3 lean = (f * R.r(.02f, .19f) + r * R.r(-.12f, .12f));
    float y0 = -1.5f, turn = 0;
    V3 off{};
    for (int b = 0; b < n; b++) {
        const float y1 = b + 1 == n ? q.h : q.h * ((float)(b + 1) / (float)n + R.r(-.08f, .08f)), wide = q.r * lrp(.95f, .62f, (float)b / (float)n) * R.r(.9f, 1.05f), deep = q.r * lrp(.95f, .66f, (float)b / (float)n) * R.r(.8f, 1.0f);
        turn += R.r(-.16f, .16f);
        off = off + (f * R.r(-.25f, .25f) + r * R.r(-.25f, .25f)) * (b ? 1.f : 0.f);
        const V3 x = norm(r + f * turn), z = norm(f - r * turn);
        V3 p[8];
        for (int i = 0; i < 8; i++) {
            // the top is ragged: each corner sits a different height, and the taper is not even
            const float t = i & 2 ? 1.f : 0.f, h = lrp(y0, y1, t) + (i & 2 ? R.r(-.22f, .10f) * (b + 1 == n ? q.h : 1.f) : 0.f), k = lrp(1.f, R.r(.80f, .92f), t);
            p[i] = q.p + off + lean * h + x * ((i & 1 ? 1.f : -1.f) * wide * k * R.r(.82f, 1.f)) + z * ((i & 4 ? 1.f : -1.f) * deep * k * R.r(.82f, 1.f)) + UP * h;
        }
        B.hexa(p, {M_ICE, lrp(.24f, .52f, (float)b / (float)n) + R.r(-.05f, .08f)}, 1, 1);
        if (b + 1 == n || R() < .6f) { // what has settled on it, hanging a little over the edge
            V3 c[8];
            for (int i = 0; i < 8; i++) {
                const V3 a = p[(i & 5) | 2], mid = (p[2] + p[3] + p[6] + p[7]) * .25f;
                c[i] = mid + (a - mid) * (i & 2 ? .86f : 1.06f) + UP * (i & 2 ? R.r(.45f, .75f) : -.10f);
            }
            B.hexa(c, SNOWY);
        }
        if (b + 1 == n)
            for (int i = 0; i < 4; i++)
                B.icicle(lrp3(p[4 + 2], p[4 + 3], R()) + f * .03f, R.r(.4f, 1.6f), R.r(.04f, .09f));
        y0 = y1 - .15f;
    }
    // a skirt of drift round its foot
    std::vector<V3> p, sp;
    const int nv = 14;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < nv; j++) {
            const float a = 2 * PI * (float)j / nv, t = (float)i / 3, rad = q.r * lrp(.75f, 1.75f, t) * (1 + .15f * vnc(v3(std::cos(a) * 2, t, std::sin(a) * 2), q.seed));
            const float px = q.p.x + std::cos(a) * rad, pz = q.p.z + std::sin(a) * rad;
            p.push_back(v3(px, W.H(px, pz) + 1.1f * (1 - t) * (1 - t) - .12f, pz));
        }
    for (int i = 0; i < 4; i++)
        sp.push_back(q.p - UP * 3.f);
    sheet(B.m, p, sp, 4, nv, M_SNOW, 0, 1, 1);
}

static void drawTower(const World& W, V3 foot, float h, uint seed, MarkB& B) {
    const int nu = 46, nv = 44;
    std::vector<V3> p, sp;
    Rng R{seed};
    float lean_ = R.r(-.05f, .05f), face[9], turn[9];
    for (int i = 0; i < 9; i++)
        face[i] = R.r(.80f, 1.f), turn[i] = 2 * PI * ((float)i + R.r(-.3f, .3f)) / 9;
    for (int i = 0; i < nu; i++) {
        const float t = (float)i / (nu - 1), y = lrp(-5.f, h, t);
        // beds: it narrows in steps, a ledge at each, rather than running to a point
        const float bed = t * 7 + .6f * vnc(v3(t * 9, 0, 0), seed), step = std::floor(bed) + ss(.72f, 1.f, bed - std::floor(bed));
        const float rad = h * .27f * lrp(1.f, .30f, mn(1.f, step / 7)) * (t > .97f ? .72f : 1.f);
        const V3 c = foot + v3(lean_ * y, y, .6f * lean_ * y);
        sp.push_back(c);
        for (int j = 0; j < nv; j++) {
            const float a = 2 * PI * (float)j / nv;
            float r = 1.3f; // faceted, like the crags
            for (int k = 0; k < 9; k++)
                if (const float q = std::cos(a - turn[k]); q > .1f)
                    r = mn(r, face[k] / q);
            const V3 d = v3(std::cos(a), 0, std::sin(a));
            r *= 1 + .16f * vnc(v3(d.x * 2.1f, y * .13f, d.z * 2.1f), seed + 1) + .09f * vnc(v3(d.x * 5, y * .4f, d.z * 5), seed + 2) + .04f * vnc(v3(d.x * 11, y * 1.3f, d.z * 11), seed + 3);
            r -= .10f * ss(.1f, .0f, std::fabs(vnc(v3(d.x * 3.3f, y * .05f, d.z * 3.3f), seed + 4))); // chimneys
            p.push_back(c + d * (rad * r));
        }
    }
    sheet(B.m, p, sp, nu, nv, M_ROCK, 1, .8f, 1); // var 1: the rock at the scale of the cliffs, not the enlarged boulder scale that reads near black
    { // the snow on its head
        std::vector<V3> c, cs;
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < nv; j++) {
                const V3 a = p[(size_t)((nu - 1) * nv + j)], m0 = sp.back();
                const float t = (float)i / 3;
                c.push_back(m0 + (a - m0) * lrp(1.05f, .05f, t) + UP * (.9f * ss(0, .6f, t)));
            }
        for (int i = 0; i < 4; i++)
            cs.push_back(sp.back() - UP * 4.f);
        sheet(B.m, c, cs, 4, nv, M_SNOW, 0, 1, 1);
    }
    for (int i = 0; i < 16; i++) { // snow lying on the ledges, the flat of each step
        const float t = R.r(.25f, .95f), y = lrp(-5.f, h, t), a = R.r(0, 2 * PI);
        const float rad = h * .27f * lrp(1.f, .30f, t) * .92f;
        const V3 d = v3(std::cos(a), 0, std::sin(a)), tg = v3(-d.z, 0, d.x);
        const V3 c = foot + v3(lean_ * y, y, .6f * lean_ * y) + d * rad;
        B.box(c + UP * .12f, tg * R.r(.8f, 1.8f), UP * .10f, d * R.r(.4f, .9f), SNOWY);
    }
    for (int i = 0; i < 14; i++) { // blocks it has shed
        const float a = R.r(0, 2 * PI), d = h * R.r(.27f, .40f), z = R.r(.4f, 1.5f), px = foot.x + std::cos(a) * d, pz = foot.z + std::sin(a) * d;
        B.box(v3(px, W.H(px, pz) + z * .3f, pz), norm(v3(1, R.r(-.4f, .4f), R.r(-.6f, .6f))) * z, norm(v3(R.r(-.4f, .4f), 1, R.r(-.4f, .4f))) * (z * .8f), norm(v3(R.r(-.6f, .6f), R.r(-.4f, .4f), 1)) * z, i % 3 ? MarkB::Stuff{M_ROCK, 0} : SNOWY);
    }
}

static void drawFall(const World& W, size_t i0, size_t i1, MarkB& B) { // a river that froze as it went over: ropes of ice, thick where the water ran
    for (size_t i = i0; i < i1; i++) {
        const V3 a = W.fallTop[i], b = W.fallFoot[i];
        const float drop = a.y - b.y, out = b.z - a.z;
        Rng R{(uint)(int)(a.x * 13) + 401u};
        const float run = .5f + .5f * vnc(v3(a.x * .16f, 2, 0), 83); // how much water came this way
        for (int k = 0; k < 3; k++) {
            const float dx = R.r(-.55f, .55f), r = lrp(.22f, .75f, run) * R.r(.6f, 1.15f), ahead = R.r(.1f, 1.3f) * (.4f + run), reach = R() < .72f - .5f * (1 - run) ? 1.f : R.r(.25f, .85f);
            const bool down = reach > .99f;
            const float x = a.x + dx;
            std::vector<V3> c;
            std::vector<float> rr;
            for (int j = 0; j <= 9; j++) {
                const float t = (float)j / 9 * reach, u = (float)j / 9;
                const float lip = ss(0, .10f, t); // over the lip in a curve, then straight down in front of the rock
                c.push_back(v3(x + .25f * std::sin(t * 5 + x), a.y + .30f - (drop + (down ? .8f : 0.f)) * t, a.z - 1.2f * (1 - lip) + out * mx(t, .55f * lip) + ahead * lip));
                rr.push_back(r * (down ? lrp(.8f, 1.5f, u * u) : lrp(1.f, .03f, u * u)) * (1 + .22f * vnc(v3(x * 2, t * drop * .7f, (float)k), 84)));
            }
            tube(B.m, c, rr, 8, M_ICE, sat(.40f + .40f * run + R.r(-.12f, .12f)), .22f, R.s, 1);
        }
        if (i % 2 == 0) { // spray, frozen in heaps at the foot
            const float z = lrp(.7f, 1.9f, run);
            tube(B.m, {b + v3(0, -.8f, 1.2f), b + v3(0, z * .35f, 1.3f), b + v3(0, z * .8f, 1.1f), b + v3(0, z, 1.0f)}, {z * 1.7f, z * 1.25f, z * .6f, .05f}, 9, i % 4 ? M_SNOW : M_ICE, .5f, .25f, R.s, 1);
        }
        if (R() < .7f) // snow lying on the lip
            tube(B.m, {a + v3(-.7f, .25f, -.3f), a + v3(.7f, .25f, -.3f)}, {.42f, .42f}, 7, M_SNOW, 0, .3f, R.s, 1);
    }
}

static void drawMarks(const World& W, Life& L) {
    Mesh& m = L.mesh[LM_STATIC];
    MarkB B{m};
    auto part = [&](V3 c, float rad, auto f) {
        const size_t from = m.i.size();
        f();
        if (m.i.size() > from)
            L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, rad});
    };
    for (auto& q : W.marks) {
        const MarkK& k = q.k;
        if (k.kind == MK_SHIP)
            part(q.o + UP * 6.f, 54, [&] { drawShip(W, q, B); });
        else if (k.kind == MK_PLANE)
            part(q.o + UP * 2.f, 28, [&] { drawPlane(W, q, B); });
        else if (k.kind == MK_MINE)
            part(q.o + UP * 6.f, 26, [&] { drawMine(W, q, B); });
        else if (k.kind == MK_TOWERS)
            for (float s : {-1.f, 1.f}) {
                const V3 p = q.plan(0, s * .5f * k.a), foot = v3(p.x, W.H(p.x, p.z), p.z);
                part(foot + UP * (k.b * .5f), k.b * .75f, [&] { drawTower(W, foot, k.b * (s < 0 ? 1.f : .9f), (uint)(int)(k.z + s * 50), B); });
            }
    }
    for (size_t i = 0; i < W.seracs.size(); i += 6) { // half a row to a chunk
        V3 lo = v3(1e9f, 1e9f, 1e9f), hi = lo * -1.f;
        const size_t end = std::min(W.seracs.size(), i + 6);
        for (size_t j = i; j < end; j++) {
            const V3 p = W.seracs[j].p;
            lo = v3(mn(lo.x, p.x), mn(lo.y, p.y), mn(lo.z, p.z)), hi = v3(mx(hi.x, p.x), mx(hi.y, p.y + W.seracs[j].h), mx(hi.z, p.z));
        }
        part((lo + hi) * .5f, len(hi - lo) * .5f + 5, [&] {
            for (size_t j = i; j < end; j++)
                drawSerac(W, W.seracs[j], B);
        });
    }
    for (size_t i = 0; i < W.fallTop.size(); i += 12) {
        const size_t end = std::min(W.fallTop.size(), i + 12);
        const V3 c = (W.fallTop[i] + W.fallFoot[end - 1]) * .5f;
        part(c, 10 + .6f * len(W.fallTop[i] - W.fallFoot[end - 1]), [&] { drawFall(W, i, end, B); });
    }
}

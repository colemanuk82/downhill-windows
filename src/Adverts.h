// DOWNHILL - the firms' things about a course (Sponsors.h): boards of several shapes, posters, cloth banners, barrier rows, an arch and a
// wall of names at the start, the finish arch and pen, and their marks on kickers, boxes and the pipe's deck. Thick on parks and race
// courses, at the start and at the finish; thin on the wild ones. All of it goes into Life's static mesh, and none of it can be hit, so
// none of it stands on a piste or in a landing. Included by Dressing.h, which plans the rest of what stands there first.
#pragma once

enum { AV_WIDE, AV_SHAPE, AV_POSTER, AV_AFRAME, AV_FEATHER, AV_CLOTH, AV_ROW, AV_ARCH, AV_WALL, AV_DECAL, NAV };
enum { AG_RUN, AG_START, AG_FINISH, AG_BUILT }; // along the run, round the start, at the finish, on something built
static constexpr int AD_MOST = 190;            // boards and the rest, to a course
static constexpr size_t AD_TRIS = 9000;        // and triangles in all of it

// how far a spot is outside the nearest piste, square to the line of it (negative: on it)
static float pisteGap(const World& W, float x, float z) {
    float gap = 1e9f;
    if (CO.open) {
        const Open& O = W.open;
        for (int r = 0; r < O.runs; r++)
            if (z > O.ways[(size_t)r].z0 - 4 && z < O.ways[(size_t)r].z1 + 4)
                gap = mn(gap, std::fabs(x - O.x(r, z)) - O.half(r, z));
        return gap;
    }
    for (float q = z - 45; q <= z + 45; q += 1.5f) // switchbacks lie across the hill
        gap = mn(gap, std::hypot(x - W.xc(q), z - q) - W.hw(q));
    return gap;
}

struct AdKit {
    const World& W;
    Life& L;
    const int title = titleSponsor(CO.id);
    Rng R{lifeSeed() ^ 0xad5eu};
    int last = -1;              // whose the last one along the run was
    std::vector<uint64_t> full; // half-metre squares something standing already takes
    static uint64_t square(float x, float z) { return (uint64_t)(uint32_t)(int)std::floor(x * 2) << 32 | (uint32_t)(int)std::floor(z * 2); }

    AdKit(const World& w, Life& l) : W(w), L(l) {
        for (const MV& v : l.mesh[LM_STATIC].v) {
            const float up = v.p[1] - W.H(v.p[0], v.p[2]);
            if (up > .2f && up < 4)
                full.push_back(square(v.p[0], v.p[2]));
        }
        std::sort(full.begin(), full.end());
    }
    bool taken(float x, float z, float pad) const {
        for (float a = -pad; a <= pad + .01f; a += .5f)
            for (float b = -pad; b <= pad + .01f; b += .5f)
                if (std::binary_search(full.begin(), full.end(), square(x + a, z + b)))
                    return true;
        for (auto& q : L.adverts) {
            const float hl = std::hypot(q.half.x, q.half.z), t = hl > 0 ? std::clamp(((x - q.p.x) * q.half.x + (z - q.p.z) * q.half.z) / hl, -hl, hl) : 0;
            if (std::hypot(q.p.x + (hl > 0 ? q.half.x / hl * t : 0) - x, q.p.z + (hl > 0 ? q.half.z / hl * t : 0) - z) < pad + .5f)
                return true;
        }
        return false;
    }
    // may something `half` long, lying along `along`, stand with its middle here?
    bool clear(V3 g, V3 along, float half, float gap, float za, float zb) const {
        for (int k = -2; k <= 2; k++) {
            const float x = g.x + along.x * half * .5f * (float)k, z = g.z + along.z * half * .5f * (float)k;
            if (z < za || z > zb || pisteGap(W, x, z) < gap || inLanding(W, x, z, 1.5f) || taken(x, z, .5f))
                return false;
            if (CO.open ? !standClear(W, x, z, .5f) || signNear(L, x, z, 1.5f) : !dressRoom(W, L, x, z, .5f, za, zb))
                return false;
        }
        return true;
    }
    // the next along the run up the hill from z, and the next down it; null where there is none
    void neighbours(float z, const Life::Advert*& up, const Life::Advert*& down) const {
        up = down = nullptr;
        for (auto& q : L.adverts)
            if (q.group != AG_RUN)
                continue;
            else if (q.p.z <= z && (!up || q.p.z > up->p.z))
                up = &q;
            else if (q.p.z > z && (!down || q.p.z < down->p.z))
                down = &q;
    }
    // the title sponsor's, mostly, and never the same firm as either neighbour or as the last one made
    int firm(float z, int group) {
        const Life::Advert *up = nullptr, *down = nullptr;
        if (group == AG_RUN)
            neighbours(z, up, down);
        auto used = [&](int f) { return f == last || (up && f == up->firm) || (down && f == down->firm); };
        int f = title;
        if (used(title) || R() > .75f)
            do
                f = std::min(NSPONSOR - 1, (int)(R() * NSPONSOR));
            while (used(f) || f == title);
        return last = f;
    }
    void put(V3 g, V3 half, int kind, int f, int group) { L.adverts.push_back({g, half, kind, f, group}); }

    // a piece of artwork on a flat face looking along n; ao under a half: the dark back of a cut-out
    static void art(LifeB& b, V3 c, V3 right, V3 up, V3 n, int code, float ao = 1) {
        const float t = (code + .25f) / 255.f;
        const uint32_t i = vtx(b.m, c - right + up, n, M_AD, t, ao, 0, 0), j = vtx(b.m, c + right + up, n, M_AD, t, ao, 1, 0),
                       k = vtx(b.m, c - right - up, n, M_AD, t, ao, 0, 1), l = vtx(b.m, c + right - up, n, M_AD, t, ao, 1, 1);
        quad4(b.m, i, j, k, l);
    }
    static V3 rightOfFace(V3 n) { return v3(-n.z, 0, n.x); } // a viewer's right, looking at a face that looks along n
    V3 ground(float x, float z) const { return v3(x, W.H(x, z), z); }
    void post(LifeB& b, V3 at, float top, float r = .04f, int col = PT_SLATE) const {
        const float foot = W.H(at.x, at.z);
        b.rod(v3(at.x, foot - .3f, at.z), v3(at.x, top, at.z), r, r * .85f, 6, col);
    }
    float highest(V3 g, V3 R_, float half) const {
        float y = W.H(g.x, g.z);
        for (int k = -2; k <= 2; k++)
            y = mx(y, W.H(g.x + R_.x * half * .5f * (float)k, g.z + R_.z * half * .5f * (float)k));
        return y;
    }

    // ---- the kinds that stand along the run. g: the ground under the middle; n: the way the face looks, level
    void wide(LifeB& b, V3 g, V3 n, int f) const {
        const V3 r = rightOfFace(n);
        const float w = 3.6f, h = .9f, y = highest(g, r, w * .5f) + .55f;
        const V3 c = v3(g.x, y + h * .5f, g.z);
        for (float s : {-.42f, .42f})
            post(b, g + r * (s * w) - n * .07f, y + h);
        b.box(c, r * (w * .5f + .03f), UP * (h * .5f + .03f), n * .02f, PT_SLATE);
        b.box(c + UP * (h * .5f + .065f), r * (w * .5f + .05f), UP * .035f, n * .05f, PT_PLOUGH);
        art(b, c + n * .032f, r * (w * .5f), UP * (h * .5f), n, AD_WIDE + f);
    }
    void shape(LifeB& b, V3 g, V3 n, int f) const { // cut to the firm's own outline: nothing square behind it
        const V3 r = rightOfFace(n);
        const float w = 3.4f, h = .85f, y = highest(g, r, w * .5f) + .7f;
        const V3 c = v3(g.x, y + h * .5f, g.z);
        for (float s : {-.2f, .2f})
            post(b, g + r * (s * w) - n * .09f, c.y, .045f);
        art(b, c, r * (w * .5f), UP * (h * .5f), n, AD_SHAPE + f);
        art(b, c - n * .04f, r * (w * .5f), UP * (h * .5f), n * -1.f, AD_SHAPE + f, .2f);
    }
    void poster(LifeB& b, V3 g, V3 n, int f) const { // square, on one post
        const V3 r = rightOfFace(n), c = g + UP * 1.65f;
        post(b, g - n * .08f, c.y, .05f);
        b.box(c, r * .63f, UP * .63f, n * .02f, PT_NAVY);
        b.box(c + UP * .665f, r * .65f, UP * .035f, n * .05f, PT_PLOUGH);
        art(b, c + n * .032f, r * .6f, UP * .6f, n, AD_POSTER + f);
    }
    void aframe(LifeB& b, V3 g, V3 n, int f, int behind) const { // two posters leaning on each other
        for (int s = 0; s < 2; s++) {
            const V3 o = s ? n * -1.f : n, r = rightOfFace(o), up = norm(UP - o * .34f);
            const V3 c = g + o * .2f + UP * .55f;
            art(b, c, r * .5f, up * .53f, norm(o + UP * .34f), AD_POSTER + (s ? behind : f));
            for (float e : {-.52f, .52f})
                b.rod(c + r * e - up * .62f, c + r * e + up * .55f, .022f, .022f, 4, PT_METAL);
        }
    }
    // a tall banner on a mast, the lettering running up it: a plain cloth one, or a feather cut to the firm's outline
    void banner(LifeB& b, V3 g, V3 n, int f, bool feather) const {
        const V3 r = rightOfFace(n);
        const float w = .78f, len_ = 3.0f;
        const V3 c = g + UP * (.55f + len_ * .5f);
        V3 mast = g - r * (w * .5f + .04f);
        mast.y = W.H(mast.x, mast.z); // its foot is on the snow where the mast stands, not under the middle of the cloth
        const V3 head = c + UP * (len_ * .5f + .06f);
        post(b, mast, head.y + .05f, .032f, PT_METAL);
        b.rod(v3(mast.x, head.y, mast.z), head + r * (w * .3f), .018f, .014f, 5, PT_METAL);
        b.rod(mast - UP * .1f, mast + UP * .12f, .17f, .12f, 8, PT_SLATE);
        const int code = (feather ? AD_SHAPE : AD_WIDE) + f;
        art(b, c + n * .008f, UP * (len_ * .5f), r * -(w * .5f), n, code);
        if (feather)
            art(b, c - n * .008f, UP * (len_ * .5f), r * -(w * .5f), n * -1.f, code, .2f);
        else
            art(b, c - n * .008f, UP * (len_ * .5f), r * (w * .5f), n * -1.f, code);
    }
    // low padded boards end to end along `along` from g, each another firm's
    void row(LifeB& b, V3 g, V3 along, V3 n, int boards, int group) {
        const V3 r = rightOfFace(n);
        for (int i = 0; i < boards; i++) {
            V3 p = g + along * (2.08f * ((float)i - .5f * (float)(boards - 1)) - 1.f), q = p + along * 2.f;
            p.y = W.H(p.x, p.z), q.y = W.H(q.x, q.z);
            if (dot(q - p, r) < 0)
                std::swap(p, q);
            float bulge = 0; // the snow between its ends
            for (float u = .25f; u < .8f; u += .25f) {
                const V3 m = p + (q - p) * u;
                bulge = mx(bulge, W.H(m.x, m.z) - m.y);
            }
            const V3 half = (q - p) * .5f, c = (p + q) * .5f + UP * (.44f + bulge); // (the snow drawn lies a little deeper than the ground)
            const int f = firm(c.z, group);
            b.box(c, half, UP * .28f, n * .02f, PT_NAVY);
            art(b, c + n * .032f, half, UP * .25f, n, AD_WIDE + f);
            for (V3 foot : {p, q})
                b.box(foot + UP * .05f + (c - foot) * .12f - UP * ((c.y - foot.y) * .12f), norm(half) * .05f, UP * .07f, n * .16f, PT_SLATE);
            put(v3(c.x, W.H(c.x, c.z), c.z), v3(half.x, 0, half.z), AV_ROW, f, group);
        }
    }
    static float halfOf(int kind) { return kind == AV_WIDE ? 1.85f : kind == AV_SHAPE ? 1.7f : kind == AV_POSTER ? .65f : kind == AV_AFRAME ? .55f : kind == AV_ROW ? 3.1f : .45f; }
    void stand(LifeB& b, int kind, V3 g, V3 n, V3 along, int group) {
        if (kind == AV_ROW) {
            row(b, g, along, n, 3, group);
            return;
        }
        const int f = firm(g.z, group);
        if (kind == AV_WIDE)
            wide(b, g, n, f);
        else if (kind == AV_SHAPE)
            shape(b, g, n, f);
        else if (kind == AV_POSTER)
            poster(b, g, n, f);
        else if (kind == AV_AFRAME)
            aframe(b, g, n, f, f);
        else
            banner(b, g, n, f, kind == AV_FEATHER);
        put(g, rightOfFace(n) * halfOf(kind), kind, f, group);
    }
    // try for a place for one of `kind` about z, on `side` of the line or the other; false if there is none
    bool place(int kind, float z, float side, float za, float zb, int group, float far_ = 450) {
        const float half = halfOf(kind);
        for (int t = 0; t < 10; t++) {
            const float s = t & 1 ? -side : side, zz = z + 5.f * (float)(t / 2);
            float x, yaw;
            if (CO.open && W.open.runs > 0) {
                const int run = W.open.nearest(W.xc(zz), zz);
                if (run < 0)
                    return false;
                yaw = W.open.yaw(run, zz);
                x = W.open.x(run, zz) + s * (W.open.half(run, zz) + 3.f) / std::cos(yaw);
            } else {
                yaw = std::atan((W.xc(zz + 6) - W.xc(zz - 6)) / 12.f);
                // (a mountain as it is has no runs: there they stand beside the way down the middle of a hamlet)
                const float off = CO.open ? 9.f - W.hw(zz) + (float)(t / 2) : kind == AV_ROW ? 1.6f : kind == AV_WIDE || kind == AV_SHAPE ? 3.f : 2.1f;
                x = W.xc(zz) + s * (W.hw(zz) + off) / std::cos(yaw);
            }
            const V3 along = v3(std::sin(yaw), 0, std::cos(yaw)), in = v3(-std::cos(yaw), 0, std::sin(yaw)) * s;
            // most face up the hill, turned in a little; a row of barriers faces the piste
            const V3 n = kind == AV_ROW ? norm(in - along * .25f) : v3(-std::sin(yaw + .45f * s), 0, -std::cos(yaw + .45f * s));
            const V3 g = ground(x, zz), lie = kind == AV_ROW ? along : rightOfFace(n);
            // out from under the boughs, and no bank of snow standing in front of its face
            bool hid = false;
            for (int k = -1; k <= 1; k++) {
                const V3 at = g + lie * (half * (float)k);
                hid |= !sceneryClear(W, at.x, at.z, 1.5f);
                for (float d = 1; d < 4; d += 1) // beyond what the hill itself climbs
                    hid |= W.H(at.x + n.x * d, at.z + n.z * d) - W.H(at.x, at.z) - mx(0.f, W.H(W.xc(zz - d), zz - d) - W.H(W.xc(zz), zz)) > (kind == AV_ROW ? .25f : .5f);
            }
            if (hid)
                continue;
            if (group == AG_RUN) { // room between one and the next, and never two of a sort together
                const Life::Advert *up, *down;
                neighbours(zz, up, down);
                if ((up && zz - up->p.z < 20) || (down && down->p.z - zz < 20) || (up && up->kind == kind) || (down && down->kind == kind))
                    continue;
            }
            if (!clear(g, lie, half, kind == AV_ROW ? .7f : 1.f, za, zb))
                continue;
            dressPart(L, g + UP * 1.5f, half + 2.5f, far_, [&](LifeB& b) { stand(b, kind, g, n, along, group); });
            return true;
        }
        return false;
    }
    int kind(int was) { // another sort than the last
        int k = was;
        while (k == was)
            k = std::min((int)AV_ROW, (int)(R() * (AV_ROW + 1)));
        return k;
    }
    // one along the run: of that kind if its neighbours allow, else of another
    bool along(int &was, float z, float side, float za, float zb) {
        for (int i = 0; i <= AV_ROW; i++) {
            const int k = i ? (was + i) % (AV_ROW + 1) : kind(was);
            if (place(k, z, side, za, zb, AG_RUN)) {
                was = k;
                return true;
            }
        }
        return false;
    }
};

// ---------------------------------------------------------------- the start: the arch and the wall of names, the hut and the barriers
static void adStartLine(AdKit& A) {
    const World& W = A.W;
    Life& L = A.L;
    if (CO.wild() || CO.open)
        return;
    const size_t from = L.mesh[LM_STATIC].i.size();
    LifeB b{L.mesh[LM_STATIC], M_PAINT};
    const int t = A.title;
    static const int TUBE[NSPONSOR] = {PT_ORANGE, PT_PINK, PT_PURPLE, PT_NAVY, PT_GREEN, PT_TEAL, PT_PURPLE, PT_TEAL,
                                       PT_NAVY,   PT_LIME, PT_YELLOW, PT_MAROON, PT_SLATE, PT_BLUE, PT_SLATE, PT_RED};
    { // the inflatable arch over the first few metres, the race's banner hung under its top
        const float z = 16.5f, xl = W.xc(z) - W.hw(z) - 1.3f, xr = W.xc(z) + W.hw(z) + 1.3f;
        if (sceneryClear(W, xl, z, .5f) && sceneryClear(W, xr, z, .5f)) {
            const float top = mx(W.H(xl, z), mx(W.H(xr, z), W.H(W.xc(z), z))) + 6.2f, rad = .42f;
            const V3 p[6] = {A.ground(xl, z) - UP * .2f, v3(xl, top - 1, z), v3(xl + 1, top, z), v3(xr - 1, top, z), v3(xr, top - 1, z), A.ground(xr, z) - UP * .2f};
            for (int i = 0; i < 5; i++)
                b.rod(p[i], p[i + 1], rad, rad, 10, TUBE[t]);
            for (int i = 1; i < 5; i++)
                b.ball(p[i], rad, TUBE[t]);
            for (V3 foot : {p[0], p[5]})
                for (float y : {1.1f, 2.2f})
                    b.rod(foot + UP * y, foot + UP * (y + .25f), rad + .012f, rad + .012f, 10, PT_WHITE);
            const float w = mn(11.f, xr - xl - 2.2f), h = w / 8;
            const V3 c = v3((xl + xr) * .5f, top - rad - h * .5f - .06f, z);
            for (float s : {-.46f, .46f})
                b.rod(c + v3(s * w, h * .5f, 0), v3(c.x + s * w, top, z), .012f, .012f, 4, PT_BLACK);
            AdKit::art(b, c + v3(0, 0, -.015f), v3(w * .5f, 0, 0), v3(0, h * .5f, 0), v3(0, 0, -1), AD_RACE + t);
            AdKit::art(b, c + v3(0, 0, .015f), v3(-w * .5f, 0, 0), v3(0, h * .5f, 0), v3(0, 0, 1), AD_RACE + t);
            for (int s = -1; s <= 1; s += 2)
                A.put(A.ground(s < 0 ? xl : xr, z), v3(.45f, 0, 0), AV_ARCH, t, AG_START);
        }
    }
    float hut = 0; // which side the starter's hut took (stageBuild)
    for (float side : {-1.f, 1.f}) {
        const float x = W.xc(1) + side * (W.hw(1) + 3.6f);
        if (!sceneryClear(W, x, 1, 1.6f))
            continue;
        hut = side;
        const V3 g = A.ground(x, 1);
        const float face = -side;
        AdKit::art(b, g + v3(0, .82f, -1.085f), v3(.96f, 0, 0), v3(0, .24f, 0), v3(0, 0, -1), AD_WIDE + t); // its uphill wall
        for (float dz : {-.77f, .77f}) // and either side of its door
            AdKit::art(b, g + v3(face * 1.085f, 1.2f, dz), v3(0, 0, face * .23f), v3(0, .23f, 0), v3(face, 0, 0), AD_POSTER + (dz < 0 ? t : (t + 5) % NSPONSOR));
        break;
    }
    { // the wall of names, to be photographed against: most of the squares are the title sponsor's
        const float ws = hut > 0 ? -1.f : 1.f, z = 8.5f, x = W.xc(z) + ws * (W.hw(z) + 3.4f);
        const V3 n = norm(v3(-ws * .55f, 0, -.83f)), r = AdKit::rightOfFace(n), g = A.ground(x, z);
        if (A.clear(g, r, 2.1f, .8f, 3, 20) || (sceneryClear(W, x, z, 2.f) && pisteGap(W, x - ws * 2, z) > .8f)) {
            const float y = A.highest(g, r, 2.1f);
            const V3 c = v3(x, y + 1.45f, z);
            for (float s : {-2.16f, 2.16f})
                A.post(b, g + r * s, y + 2.75f, .055f, PT_METAL);
            b.box(c, r * 2.12f, UP * 1.2f, n * .02f, PT_WHITE);
            const int others[3] = {(t + 3) % NSPONSOR, (t + 7) % NSPONSOR, (t + 12) % NSPONSOR};
            for (int j = 0, k = 0; j < 5; j++)
                for (int i = 0; i < 4; i++) {
                    const V3 at = c + n * .032f + r * (-1.56f + 1.04f * (float)i) + UP * (.94f - .47f * (float)j);
                    const int f = (i + j) & 1 ? others[k++ % 3] : t;
                    if ((i + j / 2) & 1)
                        AdKit::art(b, at, r * .19f, UP * .19f, n, AD_MARK + f);
                    else
                        AdKit::art(b, at, r * .48f, UP * .12f, n, AD_WORD + f);
                }
            A.put(g, r * 2.2f, AV_WALL, t, AG_START);
        }
    }
    const size_t n = L.mesh[LM_STATIC].i.size() - from;
    if (n) {
        L.adStart = L.chunks.size();
        L.chunks.push_back({(uint32_t)from, (uint32_t)n, A.ground(W.xc(8), 8) + UP * 2, 20});
    }
    for (float side : {-1.f, 1.f}) // low barriers beside the first few metres
        for (float z = 21.f, k = 0; k < 1; k++) {
            const float x = W.xc(z) + side * (W.hw(z) + 1.f);
            const V3 along = v3(0, 0, 1), face = v3(-side, 0, 0), g = A.ground(x, z);
            if (A.clear(g, along, 3.1f, .5f, 14, 40))
                dressPart(L, g + UP, 5, 350, [&](LifeB& q) { A.row(q, g, along, face, 3, AG_START); });
        }
}

// ---------------------------------------------------------------- the finish: banners on the arch, its feet, the pen's pads
static void adFinishLine(AdKit& A) {
    const World& W = A.W;
    Life& L = A.L;
    if (CO.goesOn())
        return;
    const float zf = Z_FINISH, c = W.xc(zf), hw = 9.5f;
    const int t = A.title;
    const float top = mx(W.H(c - hw, zf), W.H(c + hw, zf)) + 6.4f;
    dressPart(L, v3(c, top - 3, zf), 13, 700, [&](LifeB& b) {
        for (int s = -1; s <= 1; s += 2) {
            const V3 at = v3(c + (float)s * 5.1f, top + .98f, zf - .12f);
            b.box(at, v3(2.84f, 0, 0), v3(0, .39f, 0), v3(0, 0, .02f), PT_NAVY);
            AdKit::art(b, at + v3(0, 0, -.032f), v3(2.8f, 0, 0), v3(0, .35f, 0), v3(0, 0, -1), AD_RACE + t);
            AdKit::art(b, at + v3(0, 0, .032f), v3(-2.8f, 0, 0), v3(0, .35f, 0), v3(0, 0, 1), AD_RACE + t);
            const V3 g = A.ground(c + (float)s * hw, zf);
            AdKit::art(b, g + v3(0, 1.3f, -.545f), v3(.34f, 0, 0), v3(0, .34f, 0), v3(0, 0, -1), AD_POSTER + t);
        }
    });
    if (W.crowdN) { // a board on the inner face of every other pad
        const std::vector<V3> path = penPath(W);
        for (size_t i = 0; i + 1 < path.size(); i += 2) {
            V3 p = path[i], q = path[i + 1];
            if (std::hypot(q.x - p.x, q.z - p.z) < 2 || !sceneryClear(W, (p.x + q.x) * .5f, (p.z + q.z) * .5f, .1f))
                continue;
            p.y = W.H(p.x, p.z), q.y = W.H(q.x, q.z);
            const V3 d = q - p, n = norm(cross(UP, v3(d.x, 0, d.z))), mid = (p + q) * .5f + UP * .43f + n * .095f;
            V3 half = d * (mn(1.f, len(d) * .46f) / len(d));
            if (dot(half, AdKit::rightOfFace(n)) < 0)
                half = half * -1.f;
            const int f = A.firm(mid.z, AG_FINISH);
            dressPart(L, mid, 2, 300, [&](LifeB& b) { AdKit::art(b, mid, half, UP * .25f, n, AD_WIDE + f); });
        }
    } else
        for (float side : {-1.f, 1.f})
            for (float z = zf - 38; z < zf; z += 14) {
                const float x = W.xc(z) + side * penOff(W, z);
                const V3 g = A.ground(x, z), along = v3(0, 0, 1);
                if (sceneryClear(W, x, z, 3.f) && !A.taken(x, z, .5f))
                    dressPart(L, g + UP, 5, 400, [&](LifeB& b) { A.row(b, g, along, v3(-side, 0, 0), 3, AG_FINISH); });
            }
}

// ---------------------------------------------------------------- on what is built: kickers' flanks, boxes' sides, the pipe's deck
static void adBuilt(AdKit& A) {
    const World& W = A.W;
    Life& L = A.L;
    if (CO.open)
        return;
    int n = 0;
    const int t = A.title;
    for (auto& k : KICKS) {
        const float yaw = W.gateYaw(k.z);
        const V3 f = v3(std::sin(yaw), 0, std::cos(yaw)), side = v3(std::cos(yaw), 0, -std::sin(yaw));
        for (int sd = -1; sd <= 1; sd += 2, n++) {
            const int who = n % 3 == 0 ? t : (t + 1 + n * 5) % NSPONSOR;
            // a plate facing up the hill on the blocks beside the ramp: outside its width, and lower than its lip
            const V3 at = W.atLip(k, -k.L * .30f, (float)sd * (k.hw + 1.1f));
            const V3 face = norm(f * -1.f - side * (.25f * (float)sd)), r = AdKit::rightOfFace(face);
            const V3 c = at + UP * .68f;
            // and along the outer side of the blocks, for those who go by and for the camera
            const float run = mn(k.L * .45f, 2.6f);
            const V3 p = W.atLip(k, -run - .25f, (float)sd * (k.hw + 1.96f)), q = W.atLip(k, -.25f, (float)sd * (k.hw + 1.96f));
            const V3 out = side * (float)sd, half = (sd > 0 ? q - p : p - q) * .5f, mid = (p + q) * .5f + UP * (run * .125f + .04f);
            dressPart(L, at + UP, k.L + 3, 320, [&](LifeB& b) {
                for (float e : {-.3f, .3f})
                    b.rod(at + r * e - UP * .1f - face * .04f, c + r * e - face * .04f, .022f, .022f, 4, PT_SLATE);
                b.box(c, r * .47f, UP * .25f, face * .018f, PT_NAVY);
                AdKit::art(b, c + face * .03f, r * .45f, UP * .23f, face, n & 1 ? AD_WIDE + who : AD_POSTER + who);
                AdKit::art(b, mid, half, UP * (run * .125f), out, AD_WIDE + who);
                AdKit::art(b, mid - out * .03f, half, UP * (run * .125f), out * -1.f, AD_WIDE + who, .2f);
            });
            A.put(at, r * .47f, AV_DECAL, who, AG_BUILT);
        }
    }
    for (size_t i = 0; i < CO.rails.size() && i < W.rails.size(); i++) { // the sides of the boxes, and skirts under them
        const auto& r = W.rails[i];
        if (r.type != RAIL_BOX)
            continue;
        const V3 e = r.b - r.a, side = rightOf(std::atan2(r.d.x, r.d.z));
        const int parts = std::max(1, (int)(r.L / 1.7f));
        const int who = (int)i % 2 ? t : (t + 3 + (int)i * 7) % NSPONSOR;
        dressPart(L, r.a + e * .5f, r.L * .5f + 2, 250, [&](LifeB& b) {
            for (int sd = -1; sd <= 1; sd += 2)
                for (int j = 0; j < parts; j++) {
                    const V3 mid = r.a + e * (((float)j + .5f) / (float)parts) + side * ((float)sd * (r.w * .5f + .013f));
                    const float top = mid.y - .07f, foot = mx(W.H(mid.x, mid.z) + .03f, mid.y - .46f), hh = (top - foot) * .5f;
                    if (hh < .05f)
                        continue;
                    const V3 along = e * (mn(hh * 4, r.L / (float)parts * .48f) / r.L);
                    const V3 nn = side * (float)sd;
                    const V3 right = dot(along, AdKit::rightOfFace(nn)) < 0 ? along * -1.f : along;
                    AdKit::art(b, v3(mid.x, foot + hh, mid.z), right, UP * hh, nn, AD_WIDE + (j & 1 ? (who + 4) % NSPONSOR : who));
                }
        });
    }
    for (auto& p : PIPES) { // banners along the deck, between the lip's flags, looking into the pipe
        if (p.way >= 0)
            continue;
        for (int s = -1; s <= 1; s += 2)
            for (float z = p.z0 + 20; z < p.z1 - 17; z += 24, n++) {
                const float x = W.xc(z) + (float)s * (p.lip() + 2.3f);
                const V3 g = A.ground(x, z), face = v3((float)-s, 0, 0), r = AdKit::rightOfFace(face);
                const int who = n % 2 ? t : (t + 1 + n * 3) % NSPONSOR;
                const float y = A.highest(g, r, 1.5f);
                dressPart(L, g + UP, 3, 350, [&](LifeB& b) {
                    for (float e : {-1.45f, 1.45f})
                        A.post(b, g + r * e - face * .06f, y + .9f, .028f);
                    AdKit::art(b, v3(x, y + .5f, z), r * 1.5f, UP * .375f, face, AD_WIDE + who);
                    AdKit::art(b, v3(x, y + .5f, z) - face * .025f, r * 1.5f, UP * .375f, face * -1.f, AD_WIDE + who, .2f);
                });
                A.put(g, r * 1.5f, AV_DECAL, who, AG_BUILT);
            }
    }
}

// ---------------------------------------------------------------- all of it
static void dressAdverts(const World& W, Life& L) {
    L.adverts.clear();
    const size_t before = L.mesh[LM_STATIC].i.size();
    AdKit A(W, L);
    const float zf = Z_FINISH;
    const bool natural = !CO.open && CO.mode == MODE_RACE && KICKS.size() < 8 && CO.id != "halden"; // (the home race is a race course whatever is on it) // a chute or a face with little built on it
    adStartLine(A);
    adFinishLine(A);
    int was = -1;
    if (!CO.open && !natural) // a park, a pipe or a made race course: all the way down
        for (float z = 40; z < zf - 76 && (int)L.adverts.size() < AD_MOST - 60; z += A.R.r(38, 62))
            A.along(was, z, A.R() < .5f ? -1.f : 1.f, 26, zf - 52);
    { // the sparse places, which every mountain has: by the lift, the huts, the start and the finish
        if (!L.towers.empty()) // by the lift, top and bottom
            for (int e = 0; e < 2; e++) {
                const V3 tw = e ? L.towers.back() : L.towers.front();
                A.along(was, tw.z + (e ? -14.f : 8.f), L.liftSide, 26, zf - 52);
            }
        std::vector<float> hz;
        for (auto& h : CO.houses)
            hz.push_back(h.z);
        std::sort(hz.begin(), hz.end());
        float lastZ = -1e9f;
        for (float z : hz)
            if (z - lastZ > 150) { // by the huts
                lastZ = z;
                for (int i = 0; i < 2; i++)
                    A.along(was, z - 34 + 26.f * (float)i, i ? -1.f : 1.f, 26, zf - 52);
            }
        if (CO.open) // round the top
            for (int i = 0; i < (CO.wild() ? 2 : 4); i++)
                A.place(was = A.kind(was), 22 + 12.f * (float)i, i & 1 ? -1.f : 1.f, 10, 90, AG_START);
        if (!CO.goesOn()) // and the last of the run in, outside the pen
            for (int i = 0; i < 4; i++)
                A.place(i & 1 ? AV_FEATHER : AV_CLOTH, zf - (CO.open ? 130.f : 68.f) - 9.f * (float)(i / 2), i & 1 ? -1.f : 1.f, 26, zf - 50, AG_FINISH);
    }
    adBuilt(A);
    L.adTris = (L.mesh[LM_STATIC].i.size() - before) / 3;
}

// DOWNHILL - the buildings: cabins, taverns, huts, hotels and the small fry round the foot of every run, and the houses a course
// file asks for. planBuildings() picks the plots before the colliders are made (the timber is felled there and they are as solid as
// any house); raiseBuildings() puts them up in Life's static mesh, a chunk to each and another for its small things, which are not
// drawn from far off. Their lamps go into Life::lamps. Included by Dressing.h.
#pragma once

enum BuildKind { BK_CABIN, BK_TAVERN, BK_HUT, BK_HOTEL, BK_HIRE, BK_KIOSK, BK_STAND, BK_SHED, BK_SAUNA, BK_SHELTER, BK_BOATS, BK_N };
static const char* const BUILD_NAMES[BK_N] = {"cabin", "tavern", "hut", "hotel", "hire shop", "kiosk", "food stand", "lift shed", "sauna", "bus shelter", "boat shed"};

// paint codes of their own (Shaders.metal): windows that light up, lanterns, then timber, render, stone and roofs
enum { PB_LIT = 60, PB_GLASS, PB_LAMP, PB_REDLAMP, PB_LOG, PB_DARKWOOD, PB_HONEY, PB_SILVER, PB_BARNRED, PB_SAGE, PB_OCHRE, PB_CREAM, PB_BLUEGREY, PB_TERRA, PB_STONE, PB_SLATE, PB_DARKSTONE };

// ---------------------------------------------------------------- where they go
// how far a plot reaches: half across and half from back to front, porch, benches and all
static void buildSize(World::Build& b, Rng& R) {
    switch (b.kind) {
    case BK_CABIN: b.w = R.r(4.6f, 6.8f), b.d = R.r(4.4f, 6.0f), b.floors = R() < .45f ? 2 : 1; break;
    case BK_TAVERN: b.w = R.r(8.0f, 10.5f), b.d = R.r(6.0f, 7.0f), b.floors = 2; break;
    case BK_HUT: b.w = R.r(4.0f, 5.2f), b.d = R.r(3.6f, 4.6f), b.floors = 1; break;
    case BK_HOTEL: b.w = R.r(16.f, 20.f), b.d = R.r(7.0f, 8.5f), b.floors = R() < .2f ? 5 : R() < .5f ? 4 : 3; break;
    case BK_HIRE: b.w = R.r(6.0f, 7.5f), b.d = R.r(4.2f, 5.0f), b.floors = 1; break;
    case BK_KIOSK: b.w = 2.6f, b.d = 2.2f, b.floors = 1; break;
    case BK_STAND: b.w = R.r(3.4f, 4.0f), b.d = 2.2f, b.floors = 1; break;
    case BK_SHED: b.w = R.r(5.0f, 6.0f), b.d = R.r(4.0f, 5.0f), b.floors = 1; break;
    case BK_SAUNA: b.w = R.r(3.4f, 4.2f), b.d = R.r(3.0f, 3.6f), b.floors = 1; break;
    case BK_SHELTER: b.w = 3.6f, b.d = 1.7f, b.floors = 1; break;
    default: b.w = R.r(5.0f, 6.4f), b.d = R.r(6.5f, 8.0f), b.floors = 1; break; // boat shed
    }
    static const float SIDE[BK_N] = {1.1f, 1.6f, .7f, .8f, 1.3f, .5f, .9f, .6f, .8f, .2f, .8f}, FRONT[BK_N] = {2.0f, 3.2f, 1.4f, 2.6f, 2.0f, 1.0f, 2.0f, .8f, 1.6f, .5f, 1.4f};
    b.side = SIDE[b.kind], b.front = FRONT[b.kind];
    b.hu = b.w * .5f + b.side, b.hv = (b.d + b.front) * .5f;
    b.rad = std::hypot(b.hu, b.hv);
}
static float buildEaves(const World::Build& b) { return b.kind == BK_HOTEL ? 2.8f * b.floors + .3f : b.floors > 1 ? 5.1f : b.kind == BK_HIRE ? 3.35f : b.kind == BK_KIOSK || b.kind == BK_SHELTER ? 2.4f : 2.8f; }

// is there room for it here? Sets its floor and how far the ground falls under it
static bool buildPlot(const World& W, World::Build& b) {
    for (auto& q : W.builds) // the cheap refusal first
        if (std::hypot(q.x - b.x, q.z - b.z) < q.rad + b.rad + 1.2f)
            return false;
    const V3 r = rightOf(b.yaw), f = headOf(b.yaw);
    float lo = 1e9f, hi = -1e9f, porch = -1e9f;
    for (int i = -2; i <= 2; i++)
        for (int j = -2; j <= 2; j++) {
            const float u = i * .5f * (b.hu + .8f), v = j * .5f * (b.hv + .8f);
            const float x = b.x + r.x * u + f.x * v, z = b.z + r.z * u + f.z * v, g = W.H(x, z);
            lo = mn(lo, g), hi = mx(hi, g);
            const float dx = std::fabs(x - W.xc(z));
            // never on the piste, the pen or the run-out; straight ahead of them only well past where anyone comes to rest
            if (z < Z_FINISH + 92 && dx < mx(penOff(W, mn(z, Z_FINISH + 50)) + 8, W.hw(z) + 6))
                return false;
            if (z > mn(W.zRun() - 3, Z_FINISH + 146) || z < 30)
                return false;
            if (CO.open) {
                float d, half;
                if (W.open.run(x, z, d, half) >= 0 && std::fabs(d) < half + 7)
                    return false;
                if (std::fabs(x) > CO.side - 10 || inCanyon(W, x, z, 6) || inRunZone(W, x, z, 5) || inLanding(W, x, z, 6) || onBuilt(W, x, z, 4))
                    return false;
                for (auto& q : CO.gorges)
                    if (z > q.z - 20 && z < q.z + q.gap + 20 && x > q.x0 - 10 && x < q.x1 + 10)
                        return false;
            } else if (dx > 78)
                return false;
            if (!sceneryClear(W, x, z, 1.f) || inCave(x, z, 6))
                return false;
        }
    const float most = b.kind == BK_HOTEL ? 4.0f : 3.0f;
    if (hi - lo > most)
        return false;
    porch = W.H(b.x + f.x * b.hv, b.z + f.z * b.hv); // the floor comes level with the ground at the door, never far under it behind
    b.lo = lo, b.hi = hi;
    b.floor = mx(hi - .95f, mn(porch, hi)) + .1f;
    for (float z = b.z - b.rad; z <= b.z + b.rad; z += 3)
        if (std::fabs(liftX(*W.life, z) - b.x) < b.rad + 6)
            return false;
    if (W.onMark(b.x, b.z, b.rad + 4))
        return false;
    for (auto& q : CO.dropAts)
        if (std::hypot(q.x - b.x, q.z - b.z) < 20 + b.rad)
            return false;
    for (auto& q : CO.secrets)
        if (std::hypot(q.dx - b.x, q.z - b.z) < 5 + b.rad)
            return false;
    for (auto& q : CO.traps)
        if (std::hypot(q.dx - b.x, q.z - b.z) < 8 + b.rad)
            return false;
    for (auto& q : CO.groups)
        if (std::hypot(q.x - b.x, q.z - b.z) < 7 + b.rad)
            return false;
    return true;
}

static void planBuildings(World& W) {
    W.builds.clear();
    uint seed = 2166136261u;
    for (char c : CO.id)
        seed = (seed ^ (uint8_t)c) * 16777619u;
    Rng R{seed ^ 0xb111u};
    struct Want {
        int kind;
        float at, out; // metres past the line it would like to be, and how far out from the pen
    };
    std::vector<Want> want;
    const bool park = CO.mode == MODE_PARK, small = CO.mode == MODE_PIPE || CO.mode == MODE_AIR,
               village = CO.id == "lantern" || CO.id == "amberwood", high = CO.treeline < -900 && !CO.open;
    if (CO.goesOn())
        want = {{BK_HUT, -60, 6}};
    else if (CO.id == "larkface") // a small resort at the foot of the big face
        want = {{BK_HOTEL, 105, 0}, {BK_TAVERN, 30, 0}, {BK_HOTEL, 60, 18}, {BK_HIRE, -10, 4}, {BK_KIOSK, -45, 0}, {BK_CABIN, 95, 14}, {BK_CABIN, 75, 26},
                {BK_STAND, 15, 2}, {BK_SHELTER, 120, 8}, {BK_SHED, -75, 8}};
    else if (CO.id == "longfall3") // the harbour has its houses already
        want = {{BK_TAVERN, 40, 6}, {BK_BOATS, 90, 2}, {BK_BOATS, 110, 12}, {BK_STAND, -20, 4}, {BK_SAUNA, 70, 20}};
    else if (CO.wild())
        want = {{BK_HUT, 30, 8}};
    else if (park)
        want = {{BK_CABIN, 70, 4}, {BK_KIOSK, -35, 0}, {BK_STAND, 0, 2}, {BK_HIRE, 30, 6}, {BK_SHELTER, 100, 6}};
    else if (small)
        want = {{BK_HUT, 40, 4}, {BK_STAND, -10, 2}, {BK_KIOSK, -45, 0}};
    else if (high)
        want = {{BK_HUT, 30, 2}, {BK_HUT, 90, 12}, {BK_SHED, -50, 8}, {BK_STAND, 5, 2}};
    else if (village)
        want = {{BK_TAVERN, 35, 0}, {BK_HOTEL, 108, 0}, {BK_CABIN, 70, 6}, {BK_CABIN, 90, 16}, {BK_HIRE, 0, 2}, {BK_CABIN, 120, 8}, {BK_SAUNA, 115, 22}, {BK_KIOSK, -40, 0},
                {BK_CABIN, 40, 18}, {BK_SHELTER, -15, 14}};
    else // a race finish with a resort behind it
        want = {{BK_HOTEL, 108, 0}, {BK_TAVERN, 35, 0}, {BK_HIRE, 0, 2}, {BK_CABIN, 80, 10}, {BK_KIOSK, -40, 0}, {BK_STAND, 10, 8}, {BK_CABIN, 115, 16}, {BK_CABIN, 60, 22},
                {BK_SAUNA, 125, 8}, {BK_SHELTER, 95, 22}};
    float side = R() < .5f ? -1.f : 1.f;
    for (size_t wi = 0; wi < want.size(); wi++, side = -side) {
        const Want& q = want[wi];
        World::Build b{};
        b.kind = q.kind;
        b.seed = hashu(seed + (uint)wi * 7919u);
        Rng S{b.seed};
        buildSize(b, S);
        World::Build best{};
        float score = 1e9f;
        const float z0 = CO.goesOn() ? Z_FINISH - 220 : Z_FINISH - 150, z1 = Z_FINISH + 145;
        for (float z = z0; z < z1; z += 5.f) {
            auto attempt = [&](float x, float cost) {
                cost += .45f * std::fabs(z - Z_FINISH - q.at) + 9 * S();
                if (cost >= score)
                    return;
                World::Build c = b;
                c.x = x, c.z = z;
                // the front to whoever is coming down to it
                const float ax = W.xc(Z_FINISH - 25) - x, az = Z_FINISH - 25 - z;
                c.yaw = z < Z_FINISH - 60 ? std::atan2(W.xc(z) - x, -14.f) : std::atan2(ax, az);
                c.yaw += S.r(-.12f, .12f);
                if (buildPlot(W, c) && cost + 6 * (c.hi - c.lo) < score)
                    best = c, score = cost + 6 * (c.hi - c.lo);
            };
            for (float out = 0; out <= (CO.open ? 64.f : 48.f); out += 4)
                for (float s : {-1.f, 1.f})
                    attempt(W.xc(z) + s * (penOff(W, mn(z, Z_FINISH + 50)) + 8 + b.rad * .8f + out), .7f * std::fabs(out - q.out) + (s == side ? 0.f : 8.f));
            if (z > Z_FINISH + 90 + b.hv) // straight ahead: the backdrop
                for (float dx = -28; dx <= 28; dx += 7)
                    attempt(W.xc(z) + dx, .5f * std::fabs(dx) + (q.out == 0 ? -6.f : 10.f));
        }
        if (score < 1e9f)
            W.builds.push_back(best);
    }
}

// no timber or rock in a wall, and a gap in the trees up toward the run, so that they are seen coming down
static void clearForBuildings(const World& W, std::vector<Tree>& v) {
    if (W.builds.empty())
        return;
    v.erase(std::remove_if(v.begin(), v.end(),
                           [&](const Tree& t) {
                               for (auto& b : W.builds) {
                                   if (std::hypot(t.x - b.x, t.z - b.z) < b.rad + 2.2f * t.s + 1)
                                       return true;
                                   const float az = b.z - 55, ax = W.xc(az) + (b.x > W.xc(b.z) ? 4.f : -4.f);
                                   if (std::fabs(t.x - W.xc(t.z)) > W.hw(t.z) + 4 && World::segD(t.x, t.z, b.x, b.z, ax, az) < b.rad * .55f + 1)
                                       return true;
                               }
                               return false;
                           }),
            v.end());
}
static void buildingColliders(World& W) { // rounds in rows over the whole plot
    for (auto& b : W.builds) {
        const float a = mx(b.hu, b.hv), s = mn(b.hu, b.hv), r = s * 1.04f;
        const V3 along = b.hu > b.hv ? rightOf(b.yaw) : headOf(b.yaw);
        const int n = a - s < .05f ? 1 : std::max(2, (int)std::ceil((a - s) * 2 / (r * .8f)) + 1);
        for (int i = 0; i < n; i++) {
            const float t = n > 1 ? lrp(-(a - s), a - s, (float)i / (n - 1)) : 0;
            const float px = b.x + along.x * t, pz = b.z + along.z * t, g = W.H(px, pz);
            W.obst.push_back({px, g, pz, r, b.floor - g + buildEaves(b), 2});
        }
    }
}

// ---------------------------------------------------------------- the kit
struct Kit3 { // one building's own frame: u across the front, y up from its floor, v out of the front
    const World& W;
    Life& L;
    MarkB B;          // walls and roofs, seen from far
    Mesh fine;        // and the small things
    MarkB F;
    LifeB T, S;       // lettering and artwork: on the small things, and on the big
    V3 o, r, f;
    Rng R;
    Kit3(const World& w, Life& l, Mesh& big, V3 at, float yaw, uint seed)
        : W(w), L(l), B{big}, F{fine}, T{fine, M_PAINT}, S{big, M_PAINT}, o(at), r(rightOf(yaw)), f(headOf(yaw)), R{seed} {}
    static MarkB::Stuff P(int c) { return {M_PAINT, MarkB::C(c)}; }
    V3 at(float u, float y, float v) const { return o + r * u + UP * y + f * v; }
    float ground(float u, float v) const { const V3 p = at(u, 0, v); return W.H(p.x, p.z) - o.y; } // the snow there, against the floor
    void box(MarkB& M, float u, float y, float v, float hu, float hy, float hv, MarkB::Stuff s) { M.box(at(u, y, v), r * hu, UP * hy, f * hv, s); }
    void rod(MarkB& M, V3 a, V3 b, float rad, int n, MarkB::Stuff s) { M.rod(a, b, rad, rad, n, s); }
    void disc(V3 c, V3 n, float rad, int sides, int col) { // the end of a log or a barrel
        const V3 x = norm(cross(n, std::fabs(n.y) > .9f ? v3(1, 0, 0) : UP)), y = cross(n, x);
        for (int i = 0; i < sides; i++) {
            const float a = 2 * PI * i / sides, b = 2 * PI * (i + 1) / sides;
            T.tri(c, c + (x * std::cos(a) + y * std::sin(a)) * rad, c + (x * std::cos(b) + y * std::sin(b)) * rad, col);
        }
    }
    // the way a wall faces: 0 front, 1 back, 2 to +u, 3 to -u
    V3 out(int face) const { return face == 0 ? f : face == 1 ? f * -1.f : face == 2 ? r : r * -1.f; }
    V3 along(int face) const { return norm(cross(out(face), UP)); } // to the right of someone looking at it
    void text(V3 c, int face, float cell, const char* s, int col, float fat = .08f) { lettering(T, c, along(face), cell, s, col, fat); }
    void art(V3 c, int face, float hw, float hh, int code) { T.ad(c, along(face) * hw, UP * hh, code); }

    // a window with its frame, glazing bars, sill under snow and, if asked, shutters. w, h: of the glass
    void window(V3 c, int face, float w, float h, int frame, int shutter, bool lit, bool sill = true) {
        const V3 n = out(face), a = along(face);
        B.box(c + n * .03f, a * (w * .5f + .07f), UP * (h * .5f + .07f), n * .03f, P(frame));
        B.box(c + n * .065f, a * (w * .5f), UP * (h * .5f), n * .012f, P(lit ? PB_LIT : PB_GLASS));
        F.box(c + n * .082f, a * .022f, UP * (h * .5f), n * .008f, P(frame));
        F.box(c + n * .082f + UP * (h * .12f), a * (w * .5f), UP * .02f, n * .008f, P(frame));
        if (sill) {
            F.box(c - UP * (h * .5f + .1f) + n * .11f, a * (w * .5f + .12f), UP * .035f, n * .09f, P(frame));
            F.box(c - UP * (h * .5f + .03f) + n * .11f, a * (w * .5f + .08f), UP * .045f, n * .085f, SNOWY);
        }
        if (shutter >= 0)
            for (int s = -1; s <= 1; s += 2) {
                const V3 q = c + a * (s * (w * .75f + .13f)) + n * .05f;
                F.box(q, a * (w * .23f), UP * (h * .5f + .04f), n * .022f, P(shutter));
                F.box(q + n * .026f, a * (w * .2f), UP * .03f, n * .008f, P(frame));
            }
    }
    void door(V3 foot, int face, float w, float h, int col, int frame) {
        const V3 n = out(face), a = along(face);
        B.box(foot + UP * (h * .5f + .04f) + n * .04f, a * (w * .5f + .1f), UP * (h * .5f + .08f), n * .04f, P(frame));
        B.box(foot + UP * (h * .5f) + n * .085f, a * (w * .5f), UP * (h * .5f), n * .015f, P(col));
        for (float x : {-.25f, .25f})
            F.box(foot + UP * (h * .5f) + a * (w * x) + n * .104f, a * .012f, UP * (h * .46f), n * .006f, P(PB_DARKWOOD));
        F.box(foot + UP * (h * .72f) + n * .11f, a * (w * .18f), UP * (h * .12f), n * .008f, P(PB_LIT));
        F.box(foot + UP * (h * .46f) + a * (w * .34f) + n * .13f, a * .035f, UP * .035f, n * .03f, P(PT_METAL));
    }
    // a lantern on an arm from a wall, and its light
    void lantern(V3 c, int face, bool light) {
        const V3 n = out(face);
        F.rod(c + UP * .28f, c + n * .34f + UP * .25f, .02f, .02f, 5, P(PT_BLACK));
        const V3 l = c + n * .34f;
        F.box(l, r * .09f, UP * .13f, f * .09f, P(PB_LAMP));
        F.box(l + UP * .16f, r * .13f, UP * .03f, f * .13f, P(PT_BLACK));
        F.box(l - UP * .145f, r * .11f, UP * .018f, f * .11f, P(PT_BLACK));
        F.box(l + UP * .21f, r * .11f, UP * .03f, f * .11f, SNOWY);
        if (light)
            L.lamps.push_back({l + n * .2f, norm(n * .5f - UP), 8.f, 4.f, v3(1.f, .72f, .42f)});
    }
    void lampPost(float u, float v) {
        const float g = ground(u, v);
        rod(F, at(u, g - .5f, v), at(u, g + 2.9f, v), .055f, 6, P(PT_BLACK));
        rod(F, at(u, g - .1f, v), at(u, g + .35f, v), .12f, 8, P(PT_BLACK));
        const V3 l = at(u, g + 3.06f, v);
        F.box(l, r * .13f, UP * .17f, f * .13f, P(PB_LAMP));
        F.box(l + UP * .2f, r * .2f, UP * .035f, f * .2f, P(PT_BLACK));
        F.box(l + UP * .28f, r * .17f, UP * .05f, f * .17f, SNOWY);
        L.lamps.push_back({l - UP * .25f, v3(0, -1, 0), 11.f, 4.f, v3(1.f, .76f, .46f)});
    }
    // snow banked against the foot of a wall, lying on the ground whatever it does
    void drift(float u, float v, float ru, float rv, float h) {
        const V3 c = at(u, 0, v);
        auto p = [&](float a, float k, float y) {
            const float du = std::cos(a) * ru * k, dv = std::sin(a) * rv * k, x = c.x + r.x * du + f.x * dv, z = c.z + r.z * du + f.z * dv;
            return v3(x, W.H(x, z) + y, z);
        };
        const float hh = h * R.r(.7f, 1.25f);
        const V3 top = v3(c.x, W.H(c.x, c.z) + hh, c.z);
        for (int i = 0; i < 9; i++) {
            const float a = i * PI * 2 / 9, b = a + PI * 2 / 9;
            B.quad(top, top + r * .001f, p(a, .62f, hh * .72f), p(b, .62f, hh * .72f), SNOWY);
            B.quad(p(a, .62f, hh * .72f), p(b, .62f, hh * .72f), p(a, 1, -.06f), p(b, 1, -.06f), SNOWY);
            B.quad(p(a, 1, -.06f), p(b, 1, -.06f), p(a, 1.12f, -.8f), p(b, 1.12f, -.8f), SNOWY); // and on down, where the snow is drawn a little lower than it lies
        }
    }
    void drifts(float hw, float hd, float vc) {
        for (float u = -hw; u <= hw + .1f; u += mx(1.6f, hw * .66f))
            drift(u + R.r(-.3f, .3f), vc - hd - .1f, R.r(.8f, 1.4f), R.r(.5f, .8f), .34f);
        for (int s = -1; s <= 1; s += 2)
            for (float v = -hd * .7f; v <= hd * .8f; v += mx(1.7f, hd * .75f))
                drift(s * (hw + .1f), vc + v + R.r(-.3f, .3f), R.r(.45f, .75f), R.r(.8f, 1.3f), .32f);
    }
    // the stone it stands on: down into the ground at the lowest corner, up to the floor
    void plinth(float hw, float hd, float vc, float lo, int col) {
        box(B, 0, (lo - .8f) * .5f, vc, hw + .12f, (.8f - lo) * .5f, hd + .12f, P(col));
        box(B, 0, .04f, vc, hw + .2f, .06f, hd + .2f, P(PB_DARKSTONE));
    }
    void icicles(V3 a, V3 b, float every, float most) {
        const float n = len(b - a);
        for (float s = R.r(0, every); s < n; s += R.r(.4f, 1.6f) * every) {
            const float l = R.r(.08f, most) * (R() < .12f ? 1.7f : 1.f);
            F.icicle(a + (b - a) * (s / n), l, .02f + l * .07f);
        }
    }
    // a pitched roof under deep snow. across: the ridge runs across the front instead of back to front
    // hs: half the span under it, hl: half its length, ye: the eaves, rise to the ridge
    void roof(bool across, float vc, float hs, float hl, float ye, float rise, float ov, int boards, int gable, float deep) {
        auto p = [&](float a, float y, float b) { return across ? at(b, y, vc + a) : at(a, y, vc + b); };
        const float slope = rise / hs, edge = hs + ov;
        for (int s = -1; s <= 1; s += 2) { // the boards, and a fascia at each gable
            const V3 e0 = p(s * edge, ye - ov * slope, -hl - ov * .7f), e1 = p(s * edge, ye - ov * slope, hl + ov * .7f), r0 = p(0, ye + rise, -hl - ov * .7f),
                     r1 = p(0, ye + rise, hl + ov * .7f);
            B.quad(e0, e1, r0, r1, P(boards));
            B.quad(e0 + UP * .1f, e1 + UP * .1f, r0 + UP * .1f, r1 + UP * .1f, P(boards));
            B.quad(e0 + UP * .1f, e1 + UP * .1f, e0 - UP * .06f, e1 - UP * .06f, P(PB_DARKWOOD));
            for (int end = 0; end < 2; end++)
                B.beam(end ? e1 : e0, end ? r1 : r0, .06f, .11f, P(PB_DARKWOOD));
        }
        for (int s = -1; s <= 1; s += 2) // the gable ends
            B.quad(p(-.02f, ye + rise, s * hl), p(.02f, ye + rise, s * hl), p(-hs, ye, s * hl), p(hs, ye, s * hl), P(gable));
        // the snow: a cross-section rounded over at each eave, swept along the ridge with a little give in it
        const int NA = 11, NB = 9;
        std::vector<V3> skin((size_t)(NA * NB));
        const float ph = R.r(0, 6.3f);
        for (int i = 0; i < NB; i++) {
            const bool end = i == 0 || i == NB - 1;
            const float b = i == 0 ? -hl - ov * .72f : i == NB - 1 ? hl + ov * .72f : lrp(-hl - ov * .5f, hl + ov * .5f, (float)(i - 1) / (NB - 3));
            const float th = deep * (end ? .2f : 1 + .16f * std::sin(b * 1.7f + ph) + .09f * std::sin(b * 4.3f + ph * 2));
            const float A[NA] = {-edge + .05f, -edge - .13f, -edge + .02f, -edge * .66f, -edge * .3f, 0, edge * .3f, edge * .66f, edge - .02f, edge + .13f, edge - .05f};
            const float K[NA] = {.02f, .35f, .82f, 1.f, .97f, 1.05f, .97f, 1.f, .82f, .35f, .02f};
            for (int j = 0; j < NA; j++) {
                const float aa = mx(-edge, mn(edge, A[j]));
                skin[(size_t)(i * NA + j)] = p(A[j], ye + rise - std::fabs(aa) * slope + .1f + th * K[j], b);
            }
        }
        B.skin(skin, NB, NA, SNOWY, p(0, ye - 3, 0));
        for (int s = -1; s <= 1; s += 2)
            icicles(p(s * (edge + .04f), ye - ov * slope, -hl), p(s * (edge + .04f), ye - ov * slope, hl), .42f, .42f);
    }
    // a chimney of stone from inside the roof up to y1; it smokes if anyone is at home
    void chimney(float u, float v, float y0, float y1, bool smoke, int col = PB_STONE) {
        box(B, u, (y0 + y1) * .5f, v, .28f, (y1 - y0) * .5f, .28f, P(col));
        box(B, u, y1 + .04f, v, .36f, .06f, .36f, P(PB_DARKSTONE));
        box(F, u, y1 + .2f, v, .12f, .12f, .12f, P(PT_BLACK));
        box(B, u, y1 + .14f, v, .34f, .07f, .34f, SNOWY);
        if (smoke)
            L.chimneys.push_back(at(u, y1 + .35f, v));
    }
    void balcony(float u, float y, float v, float hw, float deep, int wood, int rail) {
        box(B, u, y, v + deep * .5f, hw, .07f, deep * .5f, P(wood));
        for (float x = -hw + .1f; x <= hw; x += mx(.9f, hw * .5f))
            box(F, u + x, y - .2f, v + .14f, .06f, .14f, .14f, P(PB_DARKWOOD));
        const float front = v + deep - .05f;
        box(B, u, y + .98f, front, hw, .045f, .055f, P(rail));
        box(F, u, y + 1.055f, front, hw - .04f, .035f, .06f, SNOWY);
        for (float x = -hw + .08f; x <= hw; x += .34f) // the slats, flat boards with their two faces
            F.quad(at(u + x - .06f, y + .97f, front), at(u + x + .06f, y + .97f, front), at(u + x - .06f, y + .07f, front), at(u + x + .06f, y + .07f, front), P(rail));
        for (int s = -1; s <= 1; s += 2)
            box(F, u + s * (hw - .04f), y + .5f, v + deep * .5f, .03f, .48f, deep * .5f, P(rail));
        icicles(at(u - hw, y - .08f, v + deep), at(u + hw, y - .08f, v + deep), .75f, .2f);
    }
    void woodpile(float u, float v, float hw, int rows, int face, bool floor = true) { // floor: never lower than that; or on the snow, leaning with it
        const V3 n = out(face), a0 = along(face), c = at(u, 0, v);
        const float du = dot(a0, r) * hw, dv = dot(a0, f) * hw, lean = floor ? 0.f : (ground(u + du, v + dv) - ground(u - du, v - dv)) / (2 * hw);
        const float g = floor ? mx(ground(u, v), -.05f) : ground(u, v);
        const V3 a = a0 + UP * lean;
        for (int row = 0; row < rows; row++)
            for (float q = -hw + (row & 1) * .1f; q < hw; q += .25f) {
                const V3 p = c + a * q + UP * (g + .11f + row * .19f);
                const float rad = R.r(.085f, .115f);
                F.rod(p - n * .24f, p + n * .24f, rad, rad, 5, P(PB_LOG));
                disc(p + n * .241f, n, rad * .95f, 5, R() < .5f ? (int)PB_HONEY : (int)PT_TAN);
            }
        F.box(c + UP * (g + .14f + rows * .19f), a * (hw + .12f), UP * .03f, n * .32f, P(PB_DARKWOOD));
        F.box(c + UP * (g + .23f + rows * .19f), a * (hw + .05f), UP * .07f, n * .28f, SNOWY);
    }
    // a pair of skis or a board, stood against a wall; a firm's mark on it
    void leaning(V3 foot, int face, bool board) {
        const V3 n = out(face), a = along(face), up = norm(UP * 1.55f - n * .3f), tip = cross(a, up);
        const int col = (int)(R() * 7.99f), firm = (int)(R() * (NSPONSOR - .01f));
        if (board) {
            F.box(foot + up * .72f, a * .14f, up * .66f, tip * .018f, P(col));
            for (float e : {.04f, 1.4f})
                F.box(foot + up * e, a * .1f, up * .07f, tip * .018f, P(col));
            const V3 c = foot + up * .9f + n * .03f;
            T.ad(c, a * .12f, up * .12f, AD_MARK + firm);
        } else
            for (int s = -1; s <= 1; s += 2) {
                const V3 q = foot + a * (s * .08f);
                F.box(q + up * .82f, a * .045f, up * .82f, tip * .012f, P(col));
                F.box(q + up * 1.69f + n * .045f, a * .04f, norm(up + n * .6f) * .08f, tip * .012f, P(col));
                F.box(q + up * .78f + n * .03f, a * .05f, up * .07f, n * .025f, P(PT_BLACK));
                F.rod(foot + a * (s * .27f) + n * .05f, foot + a * (s * .27f) + up * 1.15f, .012f, .012f, 4, P(PT_METAL));
            }
    }
    void barrel(float u, float v) {
        const float g = ground(u, v);
        const V3 c = at(u, g, v);
        tube(fine, {c - UP * .05f, c + UP * .4f, c + UP * .82f}, {.26f, .32f, .26f}, 9, M_PAINT, MarkB::C(PB_DARKWOOD), 0, 1);
        disc(c + UP * .82f, UP, .26f, 9, PB_LOG);
        for (float y : {.14f, .66f})
            F.rod(c + UP * y, c + UP * (y + .05f), .30f, .30f, 9, P(PT_SLATE));
        F.box(c + UP * .87f, r * .2f, UP * .05f, f * .2f, SNOWY);
    }
    void table(float u, float v) { // a table and its two benches, on the snow
        const float g = ground(u, v);
        box(F, u, g + .74f, v, .75f, .035f, .36f, P(PB_HONEY));
        for (int s = -1; s <= 1; s += 2) {
            box(F, u, g + .44f, v + s * .66f, .75f, .03f, .13f, P(PB_HONEY));
            box(F, u + s * .55f, g + .3f, v, .04f, .46f, .05f, P(PB_DARKWOOD));
            box(F, u + s * .55f, g + .2f, v, .04f, .04f, .7f, P(PB_DARKWOOD));
        }
        for (int i = 0; i < 2; i++) { // mugs left out
            const V3 m = at(u + R.r(-.55f, .55f), g + .775f, v + R.r(-.2f, .2f));
            F.rod(m, m + UP * .11f, .045f, .045f, 7, P(R() < .5f ? PT_RED : PT_WHITE));
        }
    }
    void strings(V3 a, V3 b, float sag, int n) { // little lamps on a wire
        V3 last = a;
        for (int i = 1; i <= n; i++) {
            const float t = (float)i / n;
            const V3 p = mixv(a, b, t) - UP * (4 * sag * t * (1 - t));
            F.rod(last, p, .008f, .008f, 3, P(PT_BLACK));
            if (i < n) {
                const int c = i % 4 == 1 ? (int)PB_REDLAMP : (int)PB_LAMP;
                F.box(p - UP * .06f, r * .03f, UP * .043f, f * .03f, P(c));
            }
            last = p;
        }
    }
    // a name board facing out of 'face': style picks its shape and colours. hh: half the height of the letters' board
    void sign(V3 c, int face, const char* name, int style, float cell) {
        static const int BOARD[6] = {PB_DARKWOOD, PT_MAROON, PT_NAVY, PB_CREAM, PT_GREEN, PT_BLACK}, INK[6] = {PB_CREAM, PT_YELLOW, PT_WHITE, PT_MAROON, PB_CREAM, PT_ORANGE};
        const int st = ((style % 6) + 6) % 6;
        const V3 n = out(face), a = along(face);
        const float hw = cell * (std::strlen(name) * 4 - 1) * .5f + cell * 3, hh = cell * 4.3f;
        F.box(c, a * hw, UP * hh, n * .04f, P(BOARD[st]));
        if (st % 3 == 0) // round ends
            for (int s = -1; s <= 1; s += 2)
                disc(c + a * (s * hw) + n * .041f, n, hh, 14, BOARD[st]);
        else if (st % 3 == 1) { // an arched top, and a rule under the name
            for (int i = 0; i < 12; i++) {
                const float x0 = -1 + i / 6.f, x1 = x0 + 1 / 6.f;
                F.quad(c + a * (hw * x0) + UP * (hh + hh * .7f * (1 - x0 * x0)) + n * .041f, c + a * (hw * x1) + UP * (hh + hh * .7f * (1 - x1 * x1)) + n * .041f,
                       c + a * (hw * x0) + UP * (hh - .01f) + n * .041f, c + a * (hw * x1) + UP * (hh - .01f) + n * .041f, P(BOARD[st]));
            }
            F.box(c - UP * (cell * 3.4f) + n * .045f, a * (hw * .8f), UP * (cell * .25f), n * .006f, P(INK[st]));
        } else // a frame all round
            for (int s = -1; s <= 1; s += 2) {
                F.box(c + UP * (s * hh) + n * .02f, a * (hw + cell), UP * (cell * .6f), n * .045f, P(INK[st]));
                F.box(c + a * (s * hw) + n * .02f, a * (cell * .6f), UP * hh, n * .045f, P(INK[st]));
            }
        text(c + n * .055f, face, cell, name, INK[st], st & 1 ? .02f : .12f);
        F.box(c + UP * ((st % 3 == 1 ? hh * 1.7f : hh) + cell) + n * .01f, a * (hw * (st % 3 == 1 ? .25f : .9f)), UP * (cell * .7f), n * .07f, SNOWY);
    }
    // the hanging sign on its bracket, edge on to the wall, lettered both sides
    void hanging(V3 wall, int face, const char* a1, const char* a2) {
        const V3 n = out(face), a = along(face), c = wall + n * .85f;
        F.rod(wall + UP * .55f, c + n * .7f + UP * .55f, .035f, .035f, 6, P(PT_BLACK));
        F.rod(wall + UP * .05f, c + UP * .55f, .022f, .022f, 5, P(PT_BLACK));
        for (int s = -1; s <= 1; s += 2)
            F.rod(c + n * (s * .45f) + UP * .55f, c + n * (s * .45f) + UP * .3f, .01f, .01f, 4, P(PT_BLACK));
        F.box(c, n * .62f, UP * .34f, a * .035f, P(PB_HONEY));
        F.box(c + UP * .42f, n * .64f, UP * .06f, a * .07f, SNOWY);
        const int to = face == 0 ? 2 : face == 2 ? 0 : face == 3 ? 0 : 3;
        for (int s = -1; s <= 1; s += 2) {
            const int side = s > 0 ? to : (to ^ 1);
            const V3 q = c + out(side) * .04f;
            const float cell = mn(.032f, 1.1f / (4.f * mx((int)std::strlen(a1), (int)std::strlen(a2))));
            text(q + UP * .12f, side, cell, a1, PB_DARKWOOD);
            text(q - UP * .14f, side, cell, a2, PB_DARKWOOD);
        }
    }
    void flag(float u, float v, float tall) {
        const float g = ground(u, v);
        rod(F, at(u, g - .4f, v), at(u, g + tall, v), .045f, 6, P(PT_METAL));
        const V3 top = at(u, g + tall, v);
        const int c = R() < .5f ? PT_RED : R() < .5f ? PT_BLUE : PT_GREEN;
        const float wave = R.r(0, 6);
        for (int i = 0; i < 8; i++) {
            auto p = [&](int k, float y) { return top - UP * (y + .012f * k * k) + r * (k * .17f) + f * (.06f * std::sin(k * 1.1f + wave)); };
            B.quad(p(i, .05f), p(i + 1, .05f), p(i, .33f), p(i + 1, .33f), P(c));
            B.quad(p(i, .33f), p(i + 1, .33f), p(i, .5f), p(i + 1, .5f), P(PT_WHITE));
            B.quad(p(i, .5f), p(i + 1, .5f), p(i, .75f), p(i + 1, .75f), P(c));
        }
    }
    void panel(float u, float v) { // a solar panel on a post, tipped to the sun
        const float g = ground(u, v);
        rod(F, at(u, g - .3f, v), at(u, g + 1.2f, v), .045f, 6, P(PT_METAL));
        const V3 c = at(u, g + 1.3f, v), tip = norm(UP + f * .9f);
        F.box(c, r * .62f, cross(r, tip) * .4f, tip * .025f, P(PT_SLATE));
        for (int i = -1; i <= 1; i++)
            for (int j = -1; j <= 0; j++)
                F.box(c + r * (i * .4f) + cross(r, tip) * (j * .38f + .19f) + tip * .03f, r * .18f, cross(r, tip) * .17f, tip * .006f, P(PT_NAVY));
    }
    // a firm's board rack: stood skis and boards between two rails
    void rack(float u, float v, float hw) {
        const float g = ground(u, v);
        for (float y : {.45f, 1.05f})
            box(F, u, g + y, v - .12f, hw, .035f, .03f, P(PB_DARKWOOD));
        for (int s = -1; s <= 1; s += 2)
            box(F, u + s * hw, g + .5f, v - .12f, .045f, .75f, .045f, P(PB_DARKWOOD));
        for (float x = -hw + .25f; x < hw - .1f; x += .42f)
            leaning(at(u + x, g, v + .12f), 0, R() < .55f);
    }
};

// ---------------------------------------------------------------- the buildings
static void logWalls(Kit3& k, float hw, float hd, float vc, float top) { // logs, crossed at the corners, over a dark core
    k.box(k.B, 0, top * .5f, vc, hw - .12f, top * .5f, hd - .12f, k.P(PB_DARKWOOD));
    const float d = .27f;
    int i = 0;
    for (float y = .14f; y < top; y += d, i++) {
        const float a = i & 1 ? .26f : .02f, b = i & 1 ? .02f : .26f;
        for (int s = -1; s <= 1; s += 2) {
            const float v = vc + s * (hd - .1f), u = s * (hw - .1f);
            k.B.rod(k.at(-hw - a, y, v), k.at(hw + a, y, v), .15f, .15f, 6, k.P(PB_LOG));
            k.B.rod(k.at(u, y + d * .5f, vc - hd - b), k.at(u, y + d * .5f, vc + hd + b), .15f, .15f, 6, k.P(PB_LOG));
            for (int e = -1; e <= 1; e += 2) {
                k.disc(k.at(e * (hw + a), y, v), k.r * (float)e, .13f, 6, PB_HONEY);
                k.disc(k.at(u, y + d * .5f, vc + e * (hd + b)), k.f * (float)e, .13f, 6, PB_HONEY);
            }
        }
    }
}
// windows along the walls of a storey; y: their middle
static void windowRow(Kit3& k, float hw, float hd, float vc, float y, float w, float h, int frame, int shutter, float dark, bool front, bool back, float gap = 2.1f) {
    for (int face = 0; face < 4; face++) {
        if ((face == 0 && !front) || (face == 1 && !back))
            continue;
        const float half = face < 2 ? hw : hd;
        const int n = std::max(1, (int)(half * 2 / gap));
        for (int i = 0; i < n; i++) {
            const float t = (i + .5f) / n * half * 2 - half;
            const V3 c = face == 0 ? k.at(t, y, vc + hd) : face == 1 ? k.at(t, y, vc - hd) : face == 2 ? k.at(hw, y, vc + t) : k.at(-hw, y, vc + t);
            k.window(c, face, w, h, frame, shutter, k.R() > dark);
        }
    }
}

static const char* const TAVERNS[][2] = {{"THE SLIPPERY", "TANKARD"}, {"THE SOGGY", "MITTEN"}, {"THE WOBBLY", "GOAT"}, {"THE BENT", "POLE"}, {"THE LAST", "LIFT"}, {"THE FROZEN", "WHISKER"}, {"THE TWO", "LEFT SKIS"}};
static const char* const HOTELS[] = {"HOTEL MOSTLY HEATED", "HOTEL NEARLY THERE", "THE GRAND CHILBLAIN", "HOTEL SECOND BEST", "PENSION CREAKY STAIR", "HOTEL THIN DUVET"};
static const char* const HUTS[] = {"OLD MARMOT HUT", "WINDY NOOK", "THE SOCK DRYER", "NAPTIME REFUGE", "BRAVE FACE HUT", "THE DAMP GLOVE"};
static const char* const HIRES[] = {"BORROWED PLANKS", "HIRE AND HOPE", "SECOND HAND SKIS", "THE WAX WORKS"};
static const char* const STANDS[] = {"SOUP & SPOON", "MELTY CHEESE", "HOT BEANS", "WAFFLE ON"};
#define PICK(a) a[(b.seed >> 7) % (sizeof a / sizeof *a)]

static void raiseOne(Kit3& k, const World::Build& b, int nth, int lot) {
    const float hw = b.w * .5f, hd = b.d * .5f, vc = -b.front * .5f, fv = vc + hd, lo = b.lo - b.floor, eaves = buildEaves(b);
    const int firm = (lot + nth * 5) % NSPONSOR, style = (int)(b.seed % 97);
    static const int WOODS[4] = {PB_HONEY, PB_DARKWOOD, PB_LOG, PB_SILVER}, SHUT[6] = {PT_RED, PT_GREEN, PT_NAVY, PB_SAGE, PT_MAROON, PB_OCHRE},
                     PAINTS[5] = {PB_CREAM, PB_OCHRE, PB_TERRA, PB_SAGE, PB_BLUEGREY};
    const int wood = WOODS[(b.seed >> 3) & 3], shut = SHUT[(b.seed >> 9) % 6];
    Rng& R = k.R;
    switch (b.kind) {
    case BK_CABIN: {
        const bool across = (b.seed >> 5) & 1, upper = b.floors > 1;
        k.plinth(hw, hd, vc, lo, PB_STONE);
        logWalls(k, hw, hd, vc, eaves);
        const float span = across ? hd : hw, rise = span * R.r(.55f, .85f);
        k.roof(across, vc, span + .15f, (across ? hw : hd) + .15f, eaves, rise, R.r(.55f, .9f), PB_DARKWOOD, PB_LOG, R.r(.28f, .45f));
        const float du = (b.seed >> 11) & 1 ? -hw * .45f : hw * .45f;
        k.door(k.at(du, .06f, fv + .08f), 0, .95f, 2.05f, shut, PB_HONEY);
        k.window(k.at(-du * .9f, 1.45f, fv + .1f), 0, 1.05f, 1.0f, PB_HONEY, shut, R() > .2f);
        for (int s = -1; s <= 1; s += 2)
            k.window(k.at(s * (hw + .08f), 1.45f, vc), s > 0 ? 2 : 3, .9f, .95f, PB_HONEY, shut, R() > .4f);
        if (upper) {
            k.balcony(0, 2.55f, fv + .1f, hw * .98f, 1.2f, wood, PB_HONEY);
            for (int s = -1; s <= 1; s += 2)
                k.window(k.at(s * hw * .45f, 3.85f, fv + .1f), 0, .85f, 1.0f, PB_HONEY, shut, R() > .35f);
        } else if (!across)
            k.window(k.at(0, eaves + rise * .34f, fv + .16f), 0, .6f, .55f, PB_HONEY, -1, R() > .4f);
        // the porch: a deck, posts and a lean-to under its own snow
        const float deck = 1.25f, py = upper ? 2.55f : 2.4f;
        k.box(k.B, 0, -.05f, fv + deck * .5f, hw, .07f, deck * .5f, k.P(wood));
        for (float u : {-hw + .1f, du - .75f, du + .75f, hw - .1f}) {
            k.box(k.F, u, (k.ground(u, fv + deck - .1f) + py) * .5f - .2f, fv + deck - .1f, .07f, (py - k.ground(u, fv + deck - .1f)) * .5f + .2f, .07f, k.P(PB_LOG));
        }
        if (!upper) {
            k.B.quad(k.at(-hw - .2f, eaves - .05f, fv), k.at(hw + .2f, eaves - .05f, fv), k.at(-hw - .2f, py - .1f, fv + deck + .1f), k.at(hw + .2f, py - .1f, fv + deck + .1f), k.P(PB_DARKWOOD));
            k.B.quad(k.at(-hw - .15f, eaves + .2f, fv), k.at(hw + .15f, eaves + .2f, fv), k.at(-hw - .15f, py + .14f, fv + deck), k.at(hw + .15f, py + .14f, fv + deck), SNOWY);
            k.B.quad(k.at(-hw - .15f, py + .14f, fv + deck), k.at(hw + .15f, py + .14f, fv + deck), k.at(-hw - .2f, py - .1f, fv + deck + .1f), k.at(hw + .2f, py - .1f, fv + deck + .1f), SNOWY);
        }
        if (!upper)
            k.icicles(k.at(-hw, py - .12f, fv + deck), k.at(hw, py - .12f, fv + deck), .5f, .3f);
        k.lantern(k.at(du + (du > 0 ? -.75f : .75f), 1.75f, fv + .06f), 0, true);
        const float ws = (b.seed >> 13) & 1 ? 1.f : -1.f;
        k.woodpile(ws * (hw + .55f), vc - hd * .25f, hd * .6f, 5, ws > 0 ? 2 : 3);
        for (int i = 0; i < 2; i++)
            k.leaning(k.at(-du + (i - .5f) * .6f, std::max(.02f, k.ground(-du, fv + .45f)), fv + .5f), 0, R() < .5f);
        k.chimney(-ws * hw * .45f, vc - hd * .35f, eaves, eaves + rise + .55f, R() < .8f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_TAVERN: {
        const bool across = (b.seed >> 5) & 1;
        const float g = 2.6f;
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, g * .5f, vc, hw, g * .5f, hd, k.P(PB_STONE)); // stone below
        for (int s = -1; s <= 1; s += 2)
            for (float y = .2f; y < g - .2f; y += .5f) // quoins
                k.box(k.F, s * hw, y, fv, fmodf(y, 1.f) < .5f ? .26f : .18f, .2f, .05f, k.P(PT_SLATE));
        const int upper = (b.seed >> 4) & 1 ? (int)PB_CREAM : wood; // timber, or render with its frame showing
        k.box(k.B, 0, (g + eaves) * .5f, vc, hw + .14f, (eaves - g) * .5f, hd + .14f, k.P(upper));
        k.box(k.B, 0, g + .06f, vc, hw + .2f, .11f, hd + .2f, k.P(PB_DARKWOOD));
        for (float u = -hw - .1f; u <= hw + .15f; u += (hw * 2 + .2f) / 5)
            k.box(k.F, u, (g + eaves) * .5f, fv + .15f, .07f, (eaves - g) * .5f, .04f, k.P(PB_DARKWOOD));
        const float span = across ? hd : hw, rise = span * R.r(.5f, .72f);
        k.roof(across, vc, span + .16f, (across ? hw : hd) + .16f, eaves, rise, .85f, PB_DARKWOOD, upper, .42f);
        k.door(k.at(0, .04f, fv), 0, 1.3f, 2.1f, PB_DARKWOOD, PB_HONEY);
        for (int s = -1; s <= 1; s += 2) {
            k.window(k.at(s * hw * .55f, 1.4f, fv), 0, 1.5f, 1.05f, PB_DARKWOOD, -1, true);
            k.lantern(k.at(s * 1.15f, 1.85f, fv), 0, s > 0);
            k.window(k.at(s * (hw + .14f), 3.8f, vc), s > 0 ? 2 : 3, 1.0f, 1.0f, PB_DARKWOOD, shut, R() > .4f);
            k.window(k.at(s * hw, 1.4f, vc), s > 0 ? 2 : 3, 1.0f, .95f, PB_DARKWOOD, -1, R() > .3f);
        }
        k.balcony(0, g + .35f, fv + .14f, hw * .9f, .75f, PB_DARKWOOD, wood == PB_DARKWOOD ? (int)PB_HONEY : wood);
        for (int i = -1; i <= 1; i++)
            k.window(k.at(i * hw * .58f, 3.9f, fv + .14f), 0, .95f, 1.05f, PB_DARKWOOD, shut, R() > .25f);
        const auto& nm = PICK(TAVERNS);
        const std::string whole = std::string(nm[0]) + " " + nm[1];
        const float cell = mn(.075f, (b.w - .6f) / (4.f * whole.size() + 8));
        k.sign(k.at(0, eaves + .05f, fv + 1.0f), 0, whole.c_str(), style, cell);
        k.hanging(k.at((b.seed >> 11) & 1 ? -hw + .3f : hw - .3f, 2.0f, fv), 0, nm[0] + 4, nm[1]); // without its "THE"
        k.chimney((b.seed >> 12) & 1 ? -hw * .6f : hw * .6f, vc - hd * .4f, eaves, eaves + rise + .6f, true, PB_DARKSTONE);
        // outside: benches and tables, barrels, the menu and strings of lamps
        const float out = fv + 2.0f;
        k.table(-hw * .55f, out);
        k.table(hw * .55f, out);
        k.barrel(-hw - .45f, fv - .3f);
        k.barrel(-hw - .5f, fv + .45f);
        k.barrel(hw + .45f, fv + .2f);
        {
            const float u = 1.35f, v = out + .5f, gy = k.ground(u, v);
            k.box(k.F, u, gy + .62f, v, .34f, .46f, .03f, k.P(PB_HONEY));
            k.box(k.F, u, gy + .62f, v + .035f, .29f, .41f, .006f, k.P(PT_BLACK));
            static const char* const MENU[4] = {"SOUP", "PIE", "CHEESE", "COCOA"};
            for (int i = 0; i < 4; i++)
                k.text(k.at(u, gy + .9f - i * .17f, v + .048f), 0, .022f, MENU[i], i ? PT_WHITE : PT_YELLOW);
        }
        const float pu = hw + b.side - .2f, pv = fv + b.front - .25f;
        for (int s = -1; s <= 1; s += 2) {
            const float gy = k.ground(s * pu, pv);
            k.rod(k.F, k.at(s * pu, gy - .4f, pv), k.at(s * pu, gy + 2.7f, pv), .05f, 6, k.P(PB_LOG));
            k.strings(k.at(s * pu, gy + 2.65f, pv), k.at(s * hw, eaves - .1f, fv + .3f), .35f, 12);
        }
        k.strings(k.at(-pu, k.ground(-pu, pv) + 2.65f, pv), k.at(pu, k.ground(pu, pv) + 2.65f, pv), .45f, 18);
        k.lampPost(-pu, fv + 1.2f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_HUT: {
        const bool stone = (b.seed >> 4) & 1;
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, eaves * .5f, vc, hw, eaves * .5f, hd, k.P(stone ? PB_STONE : PB_SILVER));
        if (!stone) // shingles, course on course
            for (float y = .25f; y < eaves; y += .28f)
                k.box(k.F, 0, y, vc, hw + .025f, .02f, hd + .025f, k.P(PB_DARKWOOD));
        const float rise = hw * R.r(.6f, .95f);
        k.roof(false, vc, hw + .1f, hd + .1f, eaves, rise, .65f, stone ? PB_SLATE : PB_DARKWOOD, stone ? (int)PB_STONE : (int)PB_SILVER, .4f);
        const float du = (b.seed >> 11) & 1 ? -hw * .4f : hw * .4f;
        k.door(k.at(du, .03f, fv), 0, .85f, 1.95f, shut, PB_HONEY);
        k.window(k.at(-du, 1.45f, fv), 0, .7f, .75f, PB_CREAM, shut, R() > .2f);
        for (int s = -1; s <= 1; s += 2)
            k.window(k.at(s * hw, 1.45f, vc), s > 0 ? 2 : 3, .65f, .7f, PB_CREAM, shut, R() > .5f);
        k.lantern(k.at(0, 1.85f, fv), 0, true);
        k.sign(k.at(0, eaves + rise * .28f, fv + .2f), 0, PICK(HUTS), style, mn(.05f, b.w / (4.f * std::strlen(PICK(HUTS)) + 10)));
        k.chimney(-du, vc - hd * .4f, eaves, eaves + rise + .5f, R() < .85f);
        k.flag(hw + .5f, fv + .5f, 4.6f);
        k.panel(-hw - .35f, fv + .3f);
        k.woodpile(0, vc - hd - .3f, hw * .6f, 4, 1);
        k.leaning(k.at(-du * .3f - .2f, std::max(.02f, k.ground(-du * .3f, fv + .4f)), fv + .45f), 0, R() < .5f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_HOTEL: {
        const float g = 3.0f;
        const int paintOf = PAINTS[(b.seed >> 3) % 5];
        const bool timberTop = (b.seed >> 8) & 1;
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, g * .5f, vc, hw, g * .5f, hd, k.P(PB_STONE));
        k.box(k.B, 0, (g + eaves) * .5f, vc, hw - .05f, (eaves - g) * .5f, hd - .05f, k.P(paintOf));
        for (int fl = 1; fl <= b.floors; fl++)
            k.box(k.B, 0, .2f + 2.8f * fl, vc, hw + .06f, .07f, hd + .06f, k.P(PB_DARKWOOD));
        if (timberTop)
            k.box(k.B, 0, eaves - 1.4f, vc, hw, 1.35f, hd, k.P(PB_DARKWOOD));
        const float rise = hd * R.r(.55f, .75f);
        k.roof(true, vc, hd + .1f, hw + .1f, eaves, rise, 1.0f, PB_DARKWOOD, timberTop ? (int)PB_DARKWOOD : paintOf, .48f);
        for (int i = -1; i <= 1; i += 2) { // dormers in the front of the roof
            const float u = i * hw * .6f, dv = vc + hd * .5f, y = eaves + rise * .3f;
            k.box(k.B, u, y + .35f, dv, .85f, .75f, .75f, k.P(timberTop ? (int)PB_DARKWOOD : paintOf));
            k.window(k.at(u, y + .55f, dv + .76f), 0, .9f, .85f, PT_WHITE, -1, R() > .4f, false);
            k.roof(false, dv, .9f, .78f, y + 1.1f, .6f, .28f, PB_DARKWOOD, timberTop ? (int)PB_DARKWOOD : paintOf, .24f);
        }
        const float bay = hw * .24f;
        { // and a bay in the middle, its own gable to the front: not one flat block
            const float out = .55f, high = eaves + .4f;
            k.box(k.B, 0, (g + high) * .5f, fv + out * .5f, bay, (high - g) * .5f, out * .5f, k.P(PB_HONEY));
            for (int fl = 1; fl < b.floors; fl++)
                for (int s = -1; s <= 1; s += 2)
                    k.window(k.at(s * bay * .45f, .2f + 2.8f * fl + 1.25f, fv + out), 0, bay * .6f, 1.55f, PT_WHITE, -1, R() > .25f, false);
            k.roof(false, fv + out * .5f - .5f, bay + .05f, out * .5f + .55f, high, bay * .75f, .4f, PB_DARKWOOD, PB_HONEY, .3f);
        }
        for (int fl = 1; fl < b.floors; fl++) {
            const float y = .2f + 2.8f * fl;
            const int n = std::max(3, (int)(b.w / 2.7f));
            for (int i = 0; i < n; i++) {
                const float u = (i + .5f) / n * b.w - hw;
                if (std::fabs(u) < bay + .6f)
                    continue;
                k.window(k.at(u, y + 1.25f, fv), 0, 1.05f, 1.6f, PT_WHITE, timberTop ? -1 : shut, R() > .38f, false);
                if (fl < 3 && (b.seed >> 6 & 1)) // a balcony each
                    k.balcony(u, y + .1f, fv, b.w / n * .42f, .6f, PB_DARKWOOD, PB_HONEY);
            }
            if (!(b.seed >> 6 & 1) || fl >= 3) // or one the length of the floor
                for (int s = -1; s <= 1; s += 2)
                    k.balcony(s * (hw + bay - .3f) * .5f, y + .1f, fv, (hw - bay - .3f) * .5f, .65f, PB_DARKWOOD, PB_HONEY);
            windowRow(k, hw, hd, vc, y + 1.45f, .9f, 1.2f, PT_WHITE, -1, .45f, false, true, 2.6f);
        }
        // the ground floor: a glazed front, the door and its canopy
        for (int s = -1; s <= 1; s += 2)
            for (float u = 2.1f; u < hw - .7f; u += 2.0f)
                k.window(k.at(s * u, 1.5f, fv), 0, 1.4f, 1.6f, PB_DARKWOOD, -1, R() > .15f, false);
        windowRow(k, hw, hd, vc, 1.5f, .9f, 1.1f, PB_DARKWOOD, -1, .4f, false, false, 2.6f);
        for (int s = -1; s <= 1; s += 2)
            k.door(k.at(s * .62f, .05f, fv), 0, 1.1f, 2.3f, PB_DARKWOOD, PB_HONEY);
        const float cv = fv + 2.1f;
        k.box(k.B, 0, 2.85f, fv + 1.1f, 2.1f, .08f, 1.15f, k.P(shut));
        k.box(k.B, 0, 3.04f, fv + 1.05f, 1.98f, .12f, 1.05f, SNOWY);
        k.icicles(k.at(-2.1f, 2.78f, cv + .1f), k.at(2.1f, 2.78f, cv + .1f), .3f, .3f);
        for (int s = -1; s <= 1; s += 2) {
            const float gy = k.ground(s * 1.95f, cv);
            k.rod(k.B, k.at(s * 1.95f, gy - .5f, cv), k.at(s * 1.95f, 2.8f, cv), .07f, 8, k.P(PT_METAL));
            k.lampPost(s * (hw - .3f), fv + b.front - .4f);
        }
        k.L.lamps.push_back({k.at(0, 2.7f, fv + 1.1f), v3(0, -1, 0), 9.f, 4.f, v3(1.f, .8f, .55f)});
        k.box(k.F, 0, .03f, fv + 1.2f, .9f, .025f, 1.1f, k.P(PT_MAROON)); // a mat
        const char* name = PICK(HOTELS);
        const float cell = mn(.095f, (b.w - 5.f) / (4.f * std::strlen(name) + 8));
        k.sign(k.at(0, 3.55f, fv + 2.2f), 0, name, style, cell);
        k.L.lamps.push_back({k.at(0, 4.4f, fv + 2.9f), norm(k.f * -.8f - UP * .6f), 6.f, 4.f, v3(1.f, .8f, .55f)});
        for (int s = -1; s <= 1; s += 2)
            k.chimney(s * hw * .62f, vc - hd * .3f, eaves, eaves + rise + .6f, true);
        k.flag(-hw - .45f, fv + .9f, 6.0f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_HIRE: {
        k.plinth(hw, hd, vc, lo, PB_STONE);
        const int paintOf = PAINTS[(b.seed >> 3) % 5];
        k.box(k.B, 0, eaves * .5f, vc, hw, eaves * .5f, hd, k.P((b.seed >> 4) & 1 ? paintOf : wood));
        const float rise = hd * .5f;
        k.roof(true, vc, hd + .1f, hw + .1f, eaves, rise, .6f, PB_DARKWOOD, wood, .36f);
        k.door(k.at(-hw * .55f, .03f, fv), 0, 1.0f, 2.05f, shut, PT_WHITE);
        k.window(k.at(hw * .3f, 1.45f, fv), 0, b.w * .42f, 1.2f, PT_WHITE, -1, true);
        for (int s = -1; s <= 1; s += 2)
            k.window(k.at(s * hw, 1.5f, vc), s > 0 ? 2 : 3, .9f, .9f, PT_WHITE, -1, R() > .4f);
        // a firm's board over the front, and another's mark on the side
        const float bw = mn(hw * .9f, 2.6f);
        const float by = eaves + .52f + bw * .25f; // its foot clear of the snow on the roof
        for (int s = -1; s <= 1; s += 2)
            k.box(k.F, s * bw * .7f, by - .3f, fv + .66f, .04f, bw * .25f + .3f, .04f, k.P(PT_SLATE));
        k.box(k.F, 0, by, fv + .72f, bw + .06f, bw * .25f + .06f, .04f, k.P(PT_SLATE));
        k.T.ad(k.at(0, by, fv + .77f), k.along(0) * bw, UP * (bw * .25f), AD_WIDE + firm);
        k.T.ad(k.at(hw + .02f, 2.15f, vc + hd * .55f), k.along(2) * .4f, UP * .4f, AD_MARK + (firm + 3) % NSPONSOR);
        k.sign(k.at(0, 2.42f, fv + .14f), 0, PICK(HIRES), style, mn(.045f, b.w / (4.f * std::strlen(PICK(HIRES)) + 10)));
        k.rack(hw * .35f, fv + .85f, mn(hw * .6f, 1.9f));
        k.lantern(k.at(-hw * .55f + .85f, 1.9f, fv), 0, true);
        k.chimney(hw * .55f, vc - hd * .4f, eaves, eaves + rise + .45f, R() < .6f);
        k.lampPost(-hw - .6f, fv + 1.4f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_KIOSK: {
        k.plinth(hw, hd, vc, lo, PB_STONE);
        k.box(k.B, 0, eaves * .5f, vc, hw, eaves * .5f, hd, k.P((b.seed >> 3) & 1 ? (int)PT_RED : (int)PT_TEAL));
        for (float u = -hw + .25f; u < hw; u += .5f)
            k.box(k.F, u, .55f, fv + .012f, .12f, .55f, .012f, k.P(PB_CREAM));
        k.window(k.at(0, 1.55f, fv), 0, 1.5f, .8f, PT_WHITE, -1, true);
        k.box(k.F, 0, 1.06f, fv + .2f, 1.0f, .04f, .18f, k.P(PB_HONEY));
        k.roof(true, vc, hd + .05f, hw + .05f, eaves, .5f, .45f, PT_WHITE, PT_WHITE, .22f);
        for (int s = -1; s <= 1; s += 2) // the firm's board stands up on the roof, clear of the lettering
            k.box(k.F, s * .9f, eaves + .5f, fv + .3f, .035f, .45f, .035f, k.P(PT_SLATE));
        k.box(k.F, 0, eaves + 1.12f, fv + .3f, 1.3f, .34f, .03f, k.P(PT_WHITE));
        k.T.ad(k.at(0, eaves + 1.12f, fv + .34f), k.along(0) * 1.22f, UP * .305f, AD_WORD + firm);
        k.box(k.F, 0, .72f, fv + .045f, .72f, .17f, .018f, k.P(PT_NAVY));
        k.text(k.at(0, .72f, fv + .07f), 0, .045f, "TICKETS", PT_WHITE);
        k.lantern(k.at(-hw + .15f, 1.9f, fv), 0, true);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_STAND: { // a van with its hatch up
        const int body = (b.seed >> 3) & 1 ? (int)PB_CREAM : (b.seed >> 4) & 1 ? (int)PT_ORANGE : (int)PB_SAGE;
        const float base = k.ground(0, vc) < -.2f ? -.1f : 0.f;
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE); // it is parked on a stand of its own, level
        k.box(k.B, 0, base + 1.45f, vc, hw, .95f, hd * .85f, k.P(body));
        k.box(k.B, 0, base + 2.47f, vc, hw - .12f, .09f, hd * .76f, k.P(body));
        k.box(k.B, 0, base + 2.65f, vc, hw - .25f, .11f, hd * .65f, SNOWY);
        k.box(k.B, 0, base + .72f, vc, hw + .02f, .1f, hd * .87f, k.P(shut));
        for (int s = -1; s <= 1; s += 2) {
            const V3 w = k.at(s * hw * .6f, .34f, vc + s * 0 + hd * .72f);
            k.F.rod(w, w + k.f * .2f, .34f, .34f, 12, k.P(PT_BLACK));
            k.disc(w + k.f * .201f, k.f, .34f, 12, PT_BLACK);
            k.disc(w + k.f * .215f, k.f, .15f, 10, PT_METAL);
        }
        const float wv = vc + hd * .85f;
        k.box(k.B, -.2f, base + 1.7f, wv + .012f, hw * .58f, .48f, .012f, k.P(PB_LIT));
        k.box(k.F, -.2f, base + 1.2f, wv + .2f, hw * .66f, .035f, .18f, k.P(PB_HONEY));
        k.B.quad(k.at(-.2f - hw * .62f, base + 2.2f, wv), k.at(-.2f + hw * .62f, base + 2.2f, wv), k.at(-.2f - hw * .62f, base + 2.55f, wv + .8f), k.at(-.2f + hw * .62f, base + 2.55f, wv + .8f), k.P(shut));
        for (int i = 0; i < 4; i++) { // sauce bottles
            const V3 m = k.at(-.8f + i * .2f, base + 1.24f, wv + .22f);
            k.F.rod(m, m + UP * .2f, .04f, .025f, 6, k.P(i & 1 ? PT_RED : PT_YELLOW));
        }
        k.T.ad(k.at(hw - .48f, base + 1.6f, wv + .03f), k.along(0) * .36f, UP * .36f, AD_POSTER + firm);
        k.sign(k.at(0, base + 3.05f, vc + hd * .3f), 0, PICK(STANDS), style, .05f);
        k.L.lamps.push_back({k.at(-.2f, base + 2.1f, wv + .5f), norm(k.f - UP), 6.f, 4.f, v3(1.f, .8f, .55f)});
        k.table(-hw * .5f, fv + 1.45f);
        k.drifts(hw, hd * .8f, vc);
        break;
    }
    case BK_SHED: { // where the lift's spare chairs and the piste crew's things are kept
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, eaves * .5f, vc, hw, eaves * .5f, hd, k.P(PB_SILVER));
        for (float u = -hw + .2f; u < hw; u += .42f)
            k.box(k.F, u, eaves * .5f, fv + .012f, .03f, eaves * .5f, .012f, k.P(PB_DARKWOOD));
        k.roof(false, vc, hw + .1f, hd + .1f, eaves, hw * .4f, .5f, PB_SLATE, PB_SILVER, .4f);
        k.box(k.B, -hw * .2f, 1.2f, fv + .02f, hw * .55f, 1.2f, .03f, k.P(PB_BARNRED));
        for (int s = -1; s <= 1; s += 2)
            k.F.beam(k.at(-hw * .2f - s * hw * .52f, .1f, fv + .07f), k.at(-hw * .2f + s * hw * .52f, 2.3f, fv + .07f), .06f, .02f, k.P(PT_WHITE));
        k.window(k.at(hw * .7f, 1.6f, fv), 0, .6f, .6f, PB_CREAM, -1, R() > .6f);
        k.sign(k.at(0, eaves + .3f, fv + .2f), 0, "LIFT STORE", 5, .05f);
        k.lantern(k.at(-hw * .85f, 2.1f, fv), 0, true);
        k.barrel(hw * .8f, fv + .35f);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_SAUNA: {
        k.plinth(hw, hd, vc, lo, PB_STONE);
        k.box(k.B, 0, eaves * .45f, vc, hw, eaves * .45f, hd, k.P(PB_DARKWOOD));
        for (float u = -hw + .15f; u < hw; u += .3f)
            k.box(k.F, u, eaves * .45f, fv + .012f, .1f, eaves * .45f, .012f, k.P(PB_HONEY));
        const float top = eaves * .9f, rise = hw * .65f;
        k.roof(false, vc, hw + .08f, hd + .08f, top, rise, .5f, PB_DARKWOOD, PB_HONEY, .42f);
        k.door(k.at(-hw * .35f, .03f, fv + .02f), 0, .85f, 1.95f, PB_HONEY, PB_DARKWOOD);
        k.window(k.at(hw * .45f, 1.55f, fv + .03f), 0, .5f, .5f, PB_DARKWOOD, -1, true);
        k.box(k.F, -hw * .35f, -.04f, fv + .5f, .8f, .05f, .45f, k.P(PB_HONEY));
        k.sign(k.at(0, top + rise * .25f, fv + .2f), 0, "SAUNA", 1, .06f);
        k.chimney(hw * .4f, vc - hd * .2f, top, top + rise + .65f, true, PB_DARKSTONE);
        k.woodpile(hw * .55f, fv + .35f, .5f, 3, 0);
        { // the tub of cold water, for the bold
            const float u = -hw - .2f, v = fv + .7f, gy = k.ground(u, v);
            k.rod(k.F, k.at(u, gy - .2f, v), k.at(u, gy + .7f, v), .52f, 12, k.P(PB_LOG));
            k.disc(k.at(u, gy + .705f, v), UP, .48f, 12, PT_SLATE);
        }
        k.lantern(k.at(hw * .02f, 1.75f, fv), 0, true);
        k.drifts(hw, hd, vc);
        break;
    }
    case BK_SHELTER: {
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, 1.15f, vc - hd + .08f, hw, 1.15f, .07f, k.P(wood));
        for (int s = -1; s <= 1; s += 2) {
            k.box(k.B, s * (hw - .06f), 1.15f, vc - hd * .35f, .06f, 1.15f, hd * .65f, k.P(wood));
            k.box(k.B, s * (hw - .06f), 1.15f, fv - .08f, .07f, 1.15f, .07f, k.P(PB_DARKWOOD));
        }
        k.box(k.B, 0, 2.38f, vc, hw + .25f, .08f, hd + .25f, k.P(PB_DARKWOOD));
        k.box(k.B, 0, 2.6f, vc, hw + .18f, .16f, hd + .18f, SNOWY);
        k.icicles(k.at(-hw, 2.3f, fv + .25f), k.at(hw, 2.3f, fv + .25f), .3f, .3f);
        k.box(k.F, 0, .48f, vc - hd + .4f, hw - .3f, .035f, .2f, k.P(PB_HONEY));
        k.T.ad(k.at(-hw * .4f, 1.45f, vc - hd + .165f), k.along(0) * .45f, UP * .45f, AD_POSTER + firm);
        k.text(k.at(hw * .4f, 1.65f, vc - hd + .165f), 0, .04f, "BUS DUE", PT_WHITE);
        k.text(k.at(hw * .4f, 1.35f, vc - hd + .165f), 0, .04f, "SOON", PT_YELLOW);
        k.lantern(k.at(0, 1.9f, vc - hd + .15f), 0, true);
        k.drifts(hw, hd, vc);
        break;
    }
    default: { // a boat shed: tarred or red boards, wide doors, a boat turned over for the winter
        const int col = (b.seed >> 3) & 1 ? (int)PB_BARNRED : (b.seed >> 4) & 1 ? (int)PB_DARKWOOD : (int)PB_BLUEGREY;
        k.plinth(hw, hd, vc, lo, PB_DARKSTONE);
        k.box(k.B, 0, eaves * .5f, vc, hw, eaves * .5f, hd, k.P(col));
        for (float u = -hw + .15f; u < hw; u += .36f)
            k.box(k.F, u, eaves * .5f, fv + .012f, .035f, eaves * .5f, .012f, k.P(col));
        const float rise = hw * R.r(.55f, .75f);
        k.roof(false, vc, hw + .1f, hd + .1f, eaves, rise, .45f, PB_DARKWOOD, col, .38f);
        for (int s = -1; s <= 1; s += 2) {
            k.box(k.B, s * hw * .37f, 1.15f, fv + .03f, hw * .34f, 1.15f, .03f, k.P(PB_SILVER));
            k.F.beam(k.at(s * hw * .68f, .12f, fv + .08f), k.at(s * hw * .06f, 2.2f, fv + .08f), .05f, .02f, k.P(PT_WHITE));
        }
        k.window(k.at(0, eaves + rise * .3f, fv + .12f), 0, .6f, .5f, PT_WHITE, -1, R() > .6f);
        k.lantern(k.at(hw * .85f, 2.0f, fv), 0, true);
        const float u = hw + .35f, gy = k.ground(u, vc);
        std::vector<V3> hull;
        const int NV = 7, NU = 9;
        for (int i = 0; i < NU; i++) {
            const float t = -1 + 2.f * i / (NU - 1), w = .55f * std::sqrt(mx(0.f, 1 - t * t * .92f));
            for (int j = 0; j < NV; j++) {
                const float a = PI * j / (NV - 1);
                hull.push_back(k.at(u + std::cos(a) * w, gy + .12f + std::sin(a) * w * .8f, vc + t * 2.0f));
            }
        }
        k.F.skin(hull, NU, NV, k.P((b.seed >> 9) & 1 ? (int)PT_BLUE : (int)PT_WHITE), k.at(u, gy - .5f, vc));
        k.box(k.F, u, gy + .6f, vc, .08f, .06f, 1.5f, SNOWY);
        k.barrel(-hw - .4f, fv - .2f);
        k.drifts(hw, hd, vc);
        break;
    }
    }
}

// ---------------------------------------------------------------- the houses a course file asks for
// The same walls, eaves and ridge as ever, to the centimetre: the roofs are ridden (RAIL_ROOF) and the colliders are theirs
static void raiseHouse(Kit3& k, const HouseK& h, float lo, float mid, bool rideRoof, bool empty, bool harbour) {
    const float top = mid + h.h, stone = CO.open ? mn(top - .5f, lo + .8f) : mn(top - .5f, k.o.y);
    const float rise = h.w * .24f, ov = .9f, hw = h.w * .5f, hd = h.d * .5f, base = k.o.y;
    Rng& R = k.R;
    const uint sd = hashu(R.s + 1u);
    static const int BODY[6] = {PB_HONEY, PB_DARKWOOD, PB_LOG, PB_SILVER, PB_CREAM, PB_OCHRE}, SHUT[5] = {PT_RED, PT_GREEN, PT_NAVY, PT_MAROON, PB_SAGE};
    const int body = harbour ? ((sd & 1) ? (int)PB_BARNRED : (sd & 2) ? (int)PB_BLUEGREY : (int)PB_OCHRE) : empty ? ((sd & 1) ? (int)PB_SILVER : (int)PB_DARKWOOD) : BODY[sd % 6];
    const int shut = SHUT[(sd >> 3) % 5], frame = body == PB_CREAM || body == PB_OCHRE ? (int)PB_DARKWOOD : (int)PB_CREAM;
    const float y0 = stone - base, y1 = top - base;
    k.box(k.B, 0, (lo - .6f - base + y0) * .5f, 0, hw, (y0 - lo + .6f + base) * .5f, hd, k.P(PB_STONE));
    k.box(k.B, 0, (y0 + y1) * .5f, 0, hw + .12f, (y1 - y0) * .5f, hd + .12f, k.P(body));
    k.box(k.B, 0, y0 + .05f, 0, hw + .17f, .07f, hd + .17f, k.P(PB_DARKWOOD));
    if (body == PB_LOG || body == PB_HONEY) { // log ends crossed at the corners
        int i = 0;
        for (float y = y0 + .2f; y < y1 - .1f; y += .4f, i++)
            for (int s = -1; s <= 1; s += 2) {
                for (int e = -1; e <= 1; e += 2) {
                    if (i & 1)
                        k.F.rod(k.at(s * (hw + .05f), y, e * (hd - .1f)), k.at(s * (hw + .05f), y, e * (hd + .4f)), .13f, .13f, 5, k.P(PB_LOG));
                    else
                        k.F.rod(k.at(s * (hw - .1f), y, e * (hd + .05f)), k.at(s * (hw + .4f), y, e * (hd + .05f)), .13f, .13f, 5, k.P(PB_LOG));
                }
                k.B.rod(k.at(-hw - .12f, y, s * (hd + .1f)), k.at(hw + .12f, y, s * (hd + .1f)), .1f, .1f, 3, k.P(PB_LOG));
                k.B.rod(k.at(s * (hw + .1f), y + .2f, -hd - .12f), k.at(s * (hw + .1f), y + .2f, hd + .12f), .1f, .1f, 3, k.P(PB_LOG));
            }
    }
    // the roof, its ridge back to front: two slabs as before, and the snow rounded over at the eaves
    for (int layer = 0; layer < 2; layer++)
        for (int s = -1; s <= 1; s += 2) {
            const V3 eave = k.at(s * (hw + ov), y1 - ov * .48f + layer * .20f, 0), ridge = k.at(0, y1 + rise + layer * .22f, 0);
            const V3 slope = ridge - eave, nrm = norm(cross(k.f, slope)), n = nrm.y < 0 ? nrm * -1.f : nrm;
            const float th = layer ? .24f : .09f;
            k.B.box((eave + ridge) * .5f + n * (layer ? .2f : 0.f), slope * (layer ? .505f : .5f), n * th, k.f * (hd + ov - layer * .06f), layer ? SNOWY : k.P(PB_DARKWOOD));
        }
    for (int s = -1; s <= 1; s += 2) { // the rounded lip of the snow, and what hangs under it
        const float u = s * (hw + ov - .02f), y = y1 - ov * .48f + .42f;
        tube(k.B.m, {k.at(u * .97f, y - .05f, -hd - ov + .08f), k.at(u, y, -hd - ov * .5f), k.at(u * 1.01f, y + .03f, 0), k.at(u, y, hd + ov * .5f), k.at(u * .97f, y - .05f, hd + ov - .08f)},
             {.1f, .25f, .27f, .25f, .1f}, 6, M_SNOW, 0, 0, 1);
        k.icicles(k.at(s * (hw + ov + .06f), y - .5f, -hd), k.at(s * (hw + ov + .06f), y - .5f, hd), 1.1f, .45f);
    }
    for (int s = -1; s <= 1; s += 2) { // the gables
        k.B.quad(k.at(-.02f, y1 + rise, s * hd), k.at(.02f, y1 + rise, s * hd), k.at(-hw, y1, s * hd), k.at(hw, y1, s * hd), k.P(body));
        for (int side = -1; side <= 1; side += 2)
            k.F.beam(k.at(side * (hw + ov), y1 - ov * .48f, s * (hd + ov)), k.at(0, y1 + rise, s * (hd + ov)), .05f, .12f, k.P(PB_DARKWOOD));
    }
    // windows on the two gables and the sides
    const float fv = hd + .12f, door = (sd >> 8) & 1 ? 2.f : 3.f;
    const int nw = std::max(1, (int)(h.w / 2.3f));
    for (int fl = 0; fl < (h.h > 4.6f ? 2 : 1); fl++) {
        const float y = y1 - .95f - fl * 2.4f;
        if (y < y0 + .3f)
            continue;
        for (int face = 0; face < 2; face++)
            for (int i = 0; i < nw; i++) {
                const float u = (i + .5f) / nw * h.w - hw;
                k.window(k.at(u, y, face ? -fv : fv), face, .8f, .9f, frame, shut, !empty && R() > .35f);
            }
        const int ns = std::max(1, (int)(h.d / 4.f));
        for (int side = 2; side <= 3; side++)
            for (int i = 0; i < ns; i++) {
                const float v = (i + .5f) / ns * h.d - hd;
                if (fl == 0 && side == (int)door && std::fabs(v) < 1.4f)
                    continue;
                k.window(k.at(side == 2 ? hw + .12f : -hw - .12f, y, v), side, .75f, .9f, frame, -1, !empty && R() > .4f, false);
            }
    }
    for (int face = 0; face < 4; face++) { // where the hill falls away the stone stands tall: small windows in it
        const float u = face == 2 ? hw : face == 3 ? -hw : 0, v = face == 0 ? hd : face == 1 ? -hd : 0;
        if (y0 - k.ground(u * 1.1f, v * 1.1f) < 1.9f)
            continue;
        for (int s = -1; s <= 1; s += 2)
            k.window(k.at(face < 2 ? s * hw * .45f : u, y0 - .8f, face < 2 ? v : s * hd * .45f), face, .65f, .7f, PB_CREAM, -1, !empty && R() > .5f);
    }
    { // a door in the side, down at the ground there, and a lantern by it
        const float u = (door == 2 ? 1.f : -1.f) * (hw + .12f), gy = k.ground(u, 0);
        if (y1 - gy > 2.2f && gy > y0 - .9f) {
            k.door(k.at(u, mx(gy, y0), 0), (int)door, .9f, 1.95f, empty ? (int)PB_DARKWOOD : shut, PB_HONEY);
            if (!empty)
                k.lantern(k.at(u, mx(gy, y0) + 1.75f, .85f), (int)door, true);
        }
    }
    if (h.h > 3.4f && h.d > 7 && !harbour)
        k.balcony(0, y1 - 2.45f, fv, hw * .85f, .7f, PB_DARKWOOD, PB_HONEY);
    if (!empty) { // under the smoke planLife() lets out of it
        const float u = h.w * .22f;
        k.box(k.B, u, y1 + rise * .5f + .35f, 0, .26f, rise * .5f + .35f, .26f, k.P(PB_STONE));
        k.box(k.B, u, y1 + rise + .74f, 0, .33f, .06f, .33f, k.P(PB_DARKSTONE));
        k.box(k.B, u, y1 + rise + .85f, 0, .3f, .06f, .3f, SNOWY);
    }
    if (!rideRoof && (sd >> 12) % 3 == 0)
        k.woodpile((door == 2 ? -1.f : 1.f) * (hw + .5f), R.r(-hd * .4f, hd * .4f), mn(1.4f, hd * .5f), 4, door == 2 ? 3 : 2, false);
    for (int s = -1; s <= 1; s += 2) {
        k.drift(R.r(-hw * .5f, hw * .5f), s * (hd + .2f), R.r(1.f, 1.8f), R.r(.5f, .9f), .35f);
        k.drift(s * (hw + .2f), R.r(-hd * .6f, hd * .6f), R.r(.45f, .7f), R.r(.9f, 1.8f), .3f);
    }
}

// ---------------------------------------------------------------- all of them
static void raiseBuildings(World& W, Life& L) {
    Mesh& m = L.mesh[LM_STATIC];
    const size_t tris0 = m.i.size();
    auto chunked = [&](size_t from, Mesh& fine, V3 c, float rad) {
        if (m.i.size() > from)
            L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, rad});
        const uint32_t base = (uint32_t)m.v.size(), first = (uint32_t)m.i.size();
        m.v.insert(m.v.end(), fine.v.begin(), fine.v.end());
        for (uint32_t i : fine.i)
            m.i.push_back(base + i);
        if (!fine.i.empty())
            L.chunks.push_back({first, (uint32_t)fine.i.size(), c, rad, 320.f});
    };
    for (auto& h : CO.houses) {
        const float yaw = h.yaw * PI / 180, cx = W.xc(h.z) + h.dx;
        const V3 r = rightOf(yaw), f = headOf(yaw);
        float lo = 1e9f, hi = -1e9f;
        for (int i = -1; i <= 1; i++)
            for (int j = -1; j <= 1; j++) {
                const V3 q = r * (i * h.w * .5f) + f * (j * h.d * .5f);
                const float g = W.H(cx + q.x, h.z + q.z);
                lo = mn(lo, g), hi = mx(hi, g);
            }
        const float mid = CO.open ? lrp(lo, hi, .3f) : W.H(cx, h.z);
        const float stone = CO.open ? mn(mid + h.h - .5f, lo + .8f) : mn(mid + h.h - .5f, hi + .5f);
        bool ride = false;
        for (auto& q : CO.rails)
            ride |= q.type == RAIL_ROOF && std::fabs(W.xc(q.z0) + q.dx0 - cx) < h.w && q.z1 > h.z - h.d * .5f - 2 && q.z0 < h.z + h.d * .5f + 2;
        const bool empty = CO.id == "longfall3" && h.z < 5500, harbour = CO.id == "longfall3" && h.z > 6000;
        const size_t from = m.i.size();
        Kit3 k(W, L, m, v3(cx, stone, h.z), yaw, hashu((uint)(h.z * 7) + (uint)(cx * 13)));
        raiseHouse(k, h, lo, mid, ride, empty, harbour);
        chunked(from, k.fine, v3(cx, mid + h.h * .5f, h.z), .75f * std::hypot(h.w, h.d) + 3);
    }
    int lot = (int)(hashu((uint)CO.id.size() * 131u + (uint)CO.finish) % NSPONSOR);
    Rng P{(uint)CO.finish * 31u + 7u};
    for (size_t n = 0; n < W.builds.size(); n++) {
        const World::Build& b = W.builds[n];
        const size_t from = m.i.size();
        Kit3 k(W, L, m, v3(b.x, b.floor, b.z), b.yaw, b.seed ^ 0x5a5au);
        raiseOne(k, b, (int)n, lot);
        { // stone steps down from the door, where the floor stands above the snow
            const float fv = b.hv - b.front, u = 0;
            float y = -.02f, v = fv + (b.kind == BK_CABIN ? 1.3f : .35f);
            for (int i = 0; i < 12 && b.kind != BK_STAND && y - k.ground(u, v) > .2f; i++, y -= .2f, v += .3f)
                k.box(k.F, u, (y + k.ground(u, v) - .3f) * .5f, v, .7f, (y - k.ground(u, v) + .3f) * .5f, .16f, k.P(PB_STONE));
        }
        // a trodden way from the front toward the run, never on to it
        const V3 f = headOf(b.yaw);
        float s = b.hv + .5f;
        for (int i = 0; i < 9; i++, s += 1.1f) {
            const float x = b.x + f.x * s, z = b.z + f.z * s;
            if (std::fabs(x - W.xc(z)) < mx(penOff(W, mn(z, Z_FINISH + 50)) + 3, W.hw(z) + 2))
                break;
            LifeB path{k.fine, M_PAINT};
            heap(path, W, x + P.r(-.15f, .15f), z, .7f, .7f, .025f, PT_PLOUGH);
        }
        // people about the doors
        const bool busy = b.kind == BK_TAVERN || b.kind == BK_STAND || b.kind == BK_HIRE || b.kind == BK_KIOSK || b.kind == BK_HOTEL;
        const V3 r = rightOf(b.yaw);
        for (int i = 0, got = 0; busy && i < 12 && got < (b.kind == BK_TAVERN ? 4 : 2); i++) {
            const float u = P.r(-b.hu, b.hu), v = b.hv + P.r(.5f, 2.2f), x = b.x + r.x * u + f.x * v, z = b.z + r.z * u + f.z * v;
            bool ok = std::fabs(x - W.xc(z)) > mx(penOff(W, mn(z, Z_FINISH + 50)) + 3, W.hw(z) + 3) && !signNear(L, x, z, 1.6f);
            for (auto& q : L.people)
                ok &= std::hypot(q.p.x - x, q.p.z - z) > 1.1f;
            for (auto& q : W.builds) // clear of every footprint, their own included
                ok &= std::hypot(q.x - x, q.z - z) > (&q == &b ? 0.f : q.rad + .5f);
            if (!ok)
                continue;
            L.people.push_back({v3(x, W.H(x, z) - .05f, z), std::atan2(b.x - x, b.z - z) + P.r(-1.2f, 1.2f), P(), fanPick(P())});
            got++;
        }
        chunked(from, k.fine, v3(b.x, b.floor + buildEaves(b) * .5f, b.z), b.rad + buildEaves(b) * .6f + 3);
    }
    W.buildTris = (int)((m.i.size() - tris0) / 3);
}
#undef PICK

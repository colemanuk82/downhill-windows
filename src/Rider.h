// DOWNHILL - the snowboarder: an articulated distance-field figure posed live from the simulation.
// Boots are welded to the bindings, limbs solved by two-bone IK, garments hung over them. Adapted from the film's leader rig.
#pragma once
#include "Sim.h"
#include "Wardrobe.h"

struct Fr {
    V3 o, f, r, u;
};
static Fr mkFr(V3 o, V3 f, V3 u) {
    Fr q;
    q.o = o;
    q.u = norm(u);
    q.f = norm(f - q.u * dot(f, q.u));
    q.r = cross(q.u, q.f);
    return q;
}
static Fr mkFrF(V3 o, V3 f, V3 u) {
    Fr q;
    q.o = o;
    q.f = norm(f);
    q.u = norm(u - q.f * dot(u, q.f));
    q.r = cross(q.u, q.f);
    return q;
}
static V3 spinV(V3 v, V3 k, float a) {
    float c = std::cos(a), s = std::sin(a);
    return v * c + cross(k, v) * s + k * (dot(k, v) * (1 - c));
}

struct Rig {
    std::vector<Prim> P;
    Cut cut; // the shapes of what is worn (Wardrobe.h); set before building, and left alone by it
    // which part of a garment the last one is, so the shader knows where pockets and badges go. Rides in the material's fraction
    void part(int k) { P.back().m.y += k / 64.f; }
    // type 0: elliptical round cone.  type 4: open garment tube with a real hem
    void cone(V3 a, V3 b, float r1, float r2, V3 front, float sx, float sz, int mat, float k, float fold, int grp,
              int type = 0) {
        Prim p;
        V3 Y = b - a;
        float L = len(Y);
        Y = L > 1e-5f ? Y * (1 / L) : UP;
        L = mx(L, std::fabs(r1 - r2) + .004f);
        V3 Z = front - Y * dot(front, Y);
        if (len(Z) < 1e-3f)
            Z = cross(v3(1, 0, 0), Y);
        Z = norm(Z);
        V3 X = cross(Y, Z);
        p.o = f4(a, L);
        p.X = f4(X, sx);
        p.Y = f4(Y, r1);
        p.Z = f4(Z, sz);
        p.m = {(float)type, (float)mat, k, fold};
        p.e = {(float)grp, r2, 300.f + 10.f * P.size(), .5f * L + mx(r1, r2) * mx(1, mx(sx, sz)) + 3 * fold + .016f};
        P.push_back(p);
    }
    void box(V3 c, V3 Y, V3 Zz, float hx, float hy, float hz, float rd, int mat, float k, float fold, int grp,
             int type = 1) {
        Prim p;
        Y = norm(Y);
        V3 Z = norm(Zz - Y * dot(Zz, Y)), X = cross(Y, Z);
        p.o = f4(c, hy);
        p.X = f4(X, hx);
        p.Y = f4(Y, rd);
        p.Z = f4(Z, hz);
        p.m = {(float)type, (float)mat, k, fold};
        p.e = {(float)grp, 0, 300.f + 10.f * P.size(),
               std::sqrt(hx * hx + hy * hy + hz * hz) + (type == 2 ? .13f : .03f)};
        P.push_back(p);
    }
    void turn(V3 c, V3 axis, float a) {
        auto R = [&](F4& q, bool pt) {
            V3 v = {q.x, q.y, q.z};
            v = pt ? c + spinV(v - c, axis, a) : spinV(v, axis, a);
            q.x = v.x;
            q.y = v.y;
            q.z = v.z;
        };
        for (auto& p : P) {
            R(p.o, true);
            R(p.X, false);
            R(p.Y, false);
            R(p.Z, false);
        }
    }
    void bounds(V3& lo, V3& hi) const {
        lo = v3(1e9f, 1e9f, 1e9f);
        hi = v3(-1e9f, -1e9f, -1e9f);
        auto add = [&](V3 c, V3 e) {
            lo = {mn(lo.x, c.x - e.x), mn(lo.y, c.y - e.y), mn(lo.z, c.z - e.z)};
            hi = {mx(hi.x, c.x + e.x), mx(hi.y, c.y + e.y), mx(hi.z, c.z + e.z)};
        };
        for (auto& p : P) {
            V3 o = {p.o.x, p.o.y, p.o.z}, Y = {p.Y.x, p.Y.y, p.Y.z};
            if (p.m.x < .5f || p.m.x > 3.5f) {
                float s = mx(1, mx(p.X.w, p.Z.w)), a = p.Y.w * s + .055f, b = p.e.y * s + .055f;
                add(o, {a, a, a});
                add(o + Y * p.o.w, {b, b, b});
            } else {
                float hz = p.Z.w + (p.m.x > 1.5f && p.m.x < 2.5f ? .15f : .03f), hx = p.X.w + .03f, hy = p.o.w + .03f;
                add(o, {std::fabs(p.X.x) * hx + std::fabs(p.Y.x) * hy + std::fabs(p.Z.x) * hz,
                        std::fabs(p.X.y) * hx + std::fabs(p.Y.y) * hy + std::fabs(p.Z.y) * hz,
                        std::fabs(p.X.z) * hx + std::fabs(p.Y.z) * hy + std::fabs(p.Z.z) * hz});
            }
        }
    }
};
static V3 ik(V3 a, V3& c, float l1, float l2, V3 pole) { // two-bone; pole gives the bend; c is pulled into reach
    V3 d = c - a;
    float L = len(d), M = (l1 + l2) * .995f;
    if (L > M) {
        c = a + d * (M / L);
        d = c - a;
        L = M;
    }
    L = mx(L, std::fabs(l1 - l2) + .03f);
    V3 n = norm(d);
    float x = (l1 * l1 - l2 * l2 + L * L) / (2 * L), h = std::sqrt(mx(0, l1 * l1 - x * x));
    V3 p = pole - n * dot(pole, n);
    return a + n * x + norm(p) * h;
}
static void mitt(Rig& R, V3 w, V3 d, V3 pn, V3 pe, V3 tip, V3 th, float cuff, int grp) {
    V3 f1 = norm(pe - w), f2 = norm(tip - pe), n2 = norm(pn - f2 * dot(pn, f2)), sd = cross(f2, n2),
       k = w + f1 * .030f + th * .052f;
    R.cone(w + d * .018f, w - d * .100f, cuff * .90f, cuff, pn, 1.0f, .93f, M_GLOVE, .012f, .006f, grp, 4);
    R.cone(w - d * .012f, pe, .041f, .047f, pn, 1.10f, .74f, M_GLOVE, .030f, .005f, grp);
    R.cone(pe - sd * .021f, pe + sd * .021f, .036f, .035f, n2, 1.0f, .95f, M_GLOVE, .024f, .004f, grp);
    R.cone(pe + sd * .020f, tip + sd * .017f - f2 * .010f, .035f, .027f, n2, 1.0f, .88f, M_GLOVE, .015f, .004f, grp);
    R.cone(pe - sd * .020f, tip - sd * .018f, .035f, .028f, n2, 1.0f, .88f, M_GLOVE, .015f, .004f, grp);
    R.cone(w + f1 * .012f + th * .018f, k, .024f, .022f, pn, 1, 1, M_GLOVE, .024f, .003f, grp);
    R.cone(k, k + f1 * .034f + th * .018f, .022f, .018f, pn, 1, 1, M_GLOVE, .014f, .002f, grp);
}

// How each grab holds the board: turned across the fall line, nose up, base shown, knees up. And the hand that takes it, where, and how the body folds to it
struct Grip {
    float yaw, nose, show, tuck;
    bool rear;           // the back hand
    float along, across; // on the board: + nose, + toe edge
    float side, up, over; // torso: along the shoulders, upright, over the toes
};
static Grip gripOf(float hold, float bone) {
    static const Grip G[7] = {
        {-.92f, .36f, .78f, .26f, false, .040f, -.205f, -.68f, .48f, .48f}, // melon: the one that was always here
        {-.30f, .10f, .34f, .30f, true, -.030f, .205f, .10f, .62f, .74f},   // indy
        {-1.12f, .20f, 1.02f, .36f, false, .060f, -.205f, -.62f, .70f, .06f}, // method: board up behind, chest open
        {-.50f, -.08f, .60f, .24f, true, -.060f, -.205f, .52f, .56f, .42f}, // stalefish
        {-.25f, .62f, .40f, .24f, false, .560f, .040f, -.52f, .56f, .52f},  // nose
        {-.25f, -.46f, .40f, .24f, true, -.560f, .040f, .50f, .56f, .52f},  // tail
        {-.10f, .26f, .30f, .30f, false, .060f, .205f, -.30f, .56f, .76f},  // mute
    };
    Grip g = G[(int)mx(0, mn(6, hold + .5f))];
    g.yaw *= 1 + .30f * bone; // boned out: further over, back leg straight
    g.nose *= 1 + .45f * bone;
    g.show *= 1 + .22f * bone;
    return g;
}
static Fr boardFr(const Body& b, float t) {
    float yaw = b.yaw + b.spin + b.drift, air = b.air, np = .09f + .05f * gn(t * 1.7f, 4.f, 203u) + .10f * b.pop;
    Fr q = mkFr(b.p, headOf(yaw), b.n);
    float th = b.lean * .95f * std::cos(b.spin) + .025f * gn(t * 5.0f, 7.f, 204u) * sat(b.speed / 8);
    q.u = norm(q.u * std::cos(th) + q.r * std::sin(th));
    q.r = cross(q.u, q.f);
    V3 ff = q.f * std::cos(np) + q.u * std::sin(np);
    q.u = cross(ff, q.r);
    q.f = ff;
    if (std::fabs(b.press) > .01f) { // up on one end: the board pivots about the foot that carries him
        const float a = -.36f * b.press, end = .44f * (b.press > 0 ? 1.f : -1.f);
        const V3 at = q.o + q.f * end, f2 = q.f * std::cos(a) + q.u * std::sin(a);
        q.u = cross(f2, q.r);
        q.f = f2;
        q.o = at - q.f * end;
    }
    float w = b.trick * air;
    q.o = q.o + UP * (.17f * b.ftuck * (1 - .6f * b.grab)); // heels pulled up under the hips in a flip
    const Grip gp = gripOf(b.hold, b.bone);
    if (w > .001f) { // knees come up, base shows to the lens; the grab tweaks it across the fall line
        float g = b.grab, sq = 1 - .7f * b.ftuck, yw = lrp(-.20f * sq, gp.yaw, g), nu = lrp(.20f * sq, gp.nose, g),
              tl = lrp(.44f * sq, gp.show, g), tuck = lrp(.12f, gp.tuck, g), y2 = b.yaw + b.spin;
        V3 h = headOf(y2), R = rightOf(y2);
        V3 f0 = h * std::cos(yw) + R * std::sin(yw);
        f0 = f0 * std::cos(nu) + UP * std::sin(nu);
        V3 u0 = UP * std::cos(tl) + h * std::sin(tl);
        Fr tr = mkFrF(q.o, f0, u0), o = mkFrF(q.o, mixv(q.f, tr.f, w), mixv(q.u, tr.u, w));
        o.o = q.o + UP * (tuck * w) + h * (.04f * w) - R * (.10f * w * g);
        return o;
    }
    return q;
}

// The special tricks (Specials.h). Each is one shape held: where the board is, where hips, chest, feet and hands are, and what
// turns while it is held. Places are metres from under the rider: toe side, up, towards the nose
struct SpecialPose {
    V3 board;                  // its middle
    float yaw, pitch, roll;    // turned across, nose up, deck tipped over
    float boardTurns;          // times it goes round the front foot, on its own
    V3 hip, up, face;          // hips; which way the trunk points and the chest looks
    int freeFeet;              // 1 front, 2 back: out of the binding, at lf and rf
    V3 lf, rf;
    int onBoard;               // 1 leading hand, 2 trailing: holding the board, at x metres towards the nose; else at lh and rh
    V3 lh, rh;
    int axis;                  // the whole figure turns: 1 end over end, 2 sideways, 3 flat like a top, 4 over on to one hand
    float turns;
    bool keepBoard;            // on the snow: the board stays where the ride has it
};
static const SpecialPose SPECIAL_POSES[NPOSE] = {
    // Weathervane: one foot in, the board whirling under it, the other leg trailed out behind
    {{0, .08f, .06f}, 0, 0, 0, 2, {0, .76f, .04f}, {0, 1, -.1f}, {1, 0, .2f}, 2, {}, {-.12f, .50f, -.60f}, 0, {.15f, 1.30f, .72f}, {.15f, 1.20f, -.70f}, 0, 0, false},
    // Long reach: flat out like a diver, board trailed under him by the front foot and the back hand
    {{-.05f, .46f, -.20f}, 0, .16f, 0, 0, {0, .98f, -.14f}, {.1f, .22f, 1}, {.6f, -.8f, 0}, 2, {}, {-.05f, 1.04f, -.92f}, 2, {.08f, 1.28f, 1.08f}, {.40f, 0, 0}, 0, 0, false},
    // Rafter: laid out over backwards, the board in both hands above the head
    {{0, 1.84f, 0}, 0, 0, 0, 0, {0, .82f, 0}, {0, 1, 0}, {1, .2f, 0}, 3, {.02f, .06f, .13f}, {.02f, .06f, -.13f}, 3, {.36f, 0, 0}, {-.36f, 0, 0}, 1, -1, false},
    // Maypole: round twice like a top, knees up, the board held out at arm's length
    {{.60f, 1.14f, 0}, 0, 0, -1.15f, 0, {-.08f, .80f, 0}, {-.14f, 1, 0}, {1, 0, 0}, 3, {.16f, .34f, .16f}, {.16f, .34f, -.16f}, 3, {.28f, 0, 0}, {-.28f, 0, 0}, 3, 2, false},
    // Drawbridge: the board stood on its tail in front of him, both legs kicked out to the sides
    {{.52f, 1.02f, 0}, 0, 1.50f, 0, 0, {-.08f, .84f, 0}, {-.18f, 1, 0}, {1, 0, 0}, 3, {.02f, .46f, .66f}, {.02f, .46f, -.66f}, 3, {.30f, 0, 0}, {-.22f, 0, 0}, 0, 0, false},
    // Kite string: hanging by one hand from the board, legs together, the other arm thrown back
    {{.04f, 1.92f, .12f}, 0, .34f, .2f, 0, {-.04f, .84f, 0}, {0, 1, .08f}, {1, 0, .3f}, 3, {.14f, .12f, -.04f}, {.02f, .06f, -.14f}, 1, {0, 0, 0}, {-.12f, 1.05f, -.74f}, 1, 1, false},
    // Sea dive: a long front somersault, the board flat against his back in the trailing hand
    {{-.40f, 1.02f, -.12f}, 0, 1.42f, 3.1416f, 0, {0, .84f, 0}, {.08f, 1, .06f}, {1, .2f, 0}, 3, {.04f, .06f, .09f}, {.02f, .06f, -.09f}, 2, {.14f, 1.95f, .14f}, {0, 0, 0}, 1, 1, false},
    // Bowsprit: the board run out ahead of him like a spar, the body stretched back behind it
    {{.10f, .92f, .82f}, 0, .14f, 0, 0, {-.04f, .92f, -.28f}, {.05f, .34f, 1}, {.5f, -.8f, 0}, 3, {.08f, .78f, -1.02f}, {-.10f, .72f, -1.00f}, 3, {-.34f, 0, 0}, {-.56f, 0, 0}, 0, 0, false},
    // Deckchair: sat back on nothing, feet up, hands behind the head
    {{.52f, .92f, 0}, 0, 0, -.95f, 0, {-.22f, .80f, 0}, {-.80f, .66f, 0}, {.6f, .8f, 0}, 0, {}, {}, 0, {-.74f, 1.30f, .12f}, {-.74f, 1.30f, -.12f}, 0, 0, false},
    // Cartwheel: a star, over sideways, the board on the front foot
    {{0, .08f, .34f}, 0, 0, 0, 0, {0, .80f, 0}, {0, 1, 0}, {1, 0, 0}, 2, {}, {0, .12f, -.62f}, 0, {0, 1.72f, .66f}, {0, 1.72f, -.66f}, 2, 1, false},
    // Tightrope (a rail): on one foot with the board across, the other leg held out in front, arms wide
    {{0, .06f, .26f}, 1.5708f, 0, 0, 0, {0, .72f, .04f}, {-.1f, 1, .06f}, {1, 0, .3f}, 2, {}, {.56f, .66f, -.14f}, 0, {.05f, 1.22f, .82f}, {.05f, 1.22f, -.80f}, 0, 0, false},
    // Lamplighter (a rail): a hand down on the metal, the board lifted up behind
    {{0, 1.42f, -.52f}, 0, -.42f, 0, 0, {0, .92f, -.10f}, {0, -.42f, .9f}, {1, 0, 0}, 0, {}, {}, 0, {.04f, .04f, .36f}, {.42f, 1.00f, -.14f}, 0, 0, false},
    // Whirlpool (a press): low on one foot, the other tucked up, a hand trailed on the snow while it goes round
    {{}, 0, 0, 0, 0, {-.14f, .46f, 0}, {-.1f, .72f, .62f}, {1, -.1f, .2f}, 2, {}, {-.10f, .40f, -.36f}, 0, {.56f, .04f, .40f}, {-.22f, .98f, -.74f}, 0, 0, true},
    // Lip stand (a pipe): the leading hand on the coping, everything else in the air above it
    {{0, .06f, 0}, 0, 0, 0, 0, {0, .76f, 0}, {0, 1, .1f}, {1, 0, 0}, 0, {}, {}, 0, {.10f, 1.78f, .20f}, {.30f, .80f, -.66f}, 4, 1, false},
};

// A taller or a shorter rider: the figure and the board together, grown about the snow under him. 1 leaves them alone
static void sizeRig(Rig& R, const Body& b, float k) {
    if (k == 1)
        return;
    const V3 at = b.p - v3(0, b.sink, 0);
    for (auto& p : R.P) {
        const V3 o = at + (v3(p.o.x, p.o.y, p.o.z) - at) * k;
        p.o = f4(o, p.o.w * k);
        if (p.m.x > .5f && p.m.x < 3.5f) // a box's half sizes; a cone keeps these two as proportions
            p.X.w *= k, p.Z.w *= k;
        p.Y.w *= k, p.e.y *= k, p.e.w *= k, p.m.z *= k, p.m.w *= k;
    }
}
// The board alone, stood on its tail in the air and facing along its yaw: the chooser's way of showing both its faces
static void buildDeck(const Body& b, Rig& R) {
    R.P.clear();
    const float k = 1.35f;
    R.box(b.p + UP * 1.02f, norm(UP + rightOf(b.yaw) * .14f), headOf(b.yaw), .150f * k, .785f * k, .006f * k, 0, M_GOLD, 0, 0, 1, 2);
}
static void buildRider(const Body& body, float t, Rig& R) {
    Body b = body;
    // goofy is the same rider in a mirror laid along the way he is going: build him back to front, then turn the picture over
    const bool mirror = body.mirror > .5f;
    const V3 side = rightOf(body.yaw);
    auto flipped = [&](V3 v) { return v - side * (2 * dot(v, side)); };
    if (mirror) {
        b.lean = -b.lean, b.spin = -b.spin, b.drift = -b.drift, b.ant = -b.ant, b.whip = -b.whip, b.cork = -b.cork;
        b.n = flipped(b.n), b.v = flipped(b.v);
    }
    b.p.y -= b.sink; // the board rides in the powder, not on it
    R.P.clear();
    Fr B = boardFr(b, t);
    const float by = b.yaw + b.spin + b.drift * .80f;
    V3 hd = headOf(by), rt = rightOf(by), go = headOf(b.yaw);
    // a special trick: the shape it asks for, and how far into it he is
    const int spk = (int)std::lround(b.spk) - 1;
    const float spa = spk >= 0 && spk < NPOSE ? sat(b.spa) : 0.f;
    const SpecialPose* sp = spa > .001f ? &SPECIAL_POSES[spk] : nullptr;
    const float spy = b.yaw + b.spin + b.drift;
    auto spAt = [&](V3 v) { return b.p + rightOf(spy) * v.x + UP * v.y + headOf(spy) * v.z; };
    auto spDir = [&](V3 v) { return norm(rightOf(spy) * v.x + UP * v.y + headOf(spy) * v.z); };
    if (sp && !sp->keepBoard) {
        const V3 flat = headOf(spy + sp->yaw);
        V3 f = flat * std::cos(sp->pitch) + UP * std::sin(sp->pitch), u = spinV(norm(UP * std::cos(sp->pitch) - flat * std::sin(sp->pitch)), f, sp->roll);
        V3 o = spAt(sp->board);
        if (sp->boardTurns != 0) { // round the front foot
            const V3 pin = o + f * .265f;
            const float a = 2 * PI * sp->boardTurns * b.spu;
            f = spinV(f, UP, a), u = spinV(u, UP, a);
            o = pin - f * .265f;
        }
        B = mkFrF(mixv(B.o, o, spa), norm(mixv(B.f, f, spa)), norm(mixv(B.u, u, spa)));
    }
    const Grip hg = gripOf(b.hold, b.bone);
    const float hand = hg.rear ? 1.f : -1.f;
    V3 axis = norm(norm(UP * .62f + b.n * .38f) + rightOf(b.yaw + b.drift * .9f) * std::tan(b.lean * .84f));
    float lean = mx(-1, mn(1, b.lean / .8f)), toe = mx(0, lean), heel = mx(0, -lean),
          low = sat((.66f - b.stance) / .22f), grab = b.grab, trick = mx(grab, b.trick * .30f),
          tweak = b.trick * (1 - grab) * .60f, land = b.land, idle = sat(1 - b.speed / 2), tk = b.tuck * (1 - b.trick);
    // past the line: arms up, unless it was a run to forget. All of this is the picture only
    const float home = ss(Z_FINISH + 1, Z_FINISH + 9, b.p.z) * (1 - b.air) * (1 - trick);
    const float slump = b.hold < -.5f ? home : 0, joy = b.hold < -.5f ? 0 : home;
    const float gate = idle * (1 - ss(3, 6, b.p.z)); // waiting on the start line
    // riding easy he stands up and shows the board; a tuck, a loaded jump, a landing or a hard edge takes him down
    const float easy = (1 - b.tuck) * (1 - b.air) * (1 - sat(b.load * 1.6f)) * (1 - sat(land * 3)) * (1 - .55f * sat(std::fabs(lean))) *
                       (1 - .4f * b.brake) * (1 - idle) * (1 - b.trick);
    float sway = .5f * gn(t * 1.3f, 1.f, 210u), sway2 = .5f * gn(t * 1.7f, 5.f, 211u),
          jit = .25f * gn(t * 6.0f, 2.f, 212u) * sat(b.speed / 8), ant = b.ant, lag = lean;
    float aH = mx(0, -ant), aT = mx(0, ant), lH = ss(.05f, .80f, -lag), lT = ss(.05f, .80f, lag), wind = b.load * .9f,
          pop = b.pop, fl = b.tumble > 0 ? std::sin(PI * sat(b.tumble * 1.15f)) : 0;

    float off = -.10f + (b.lean > 0 ? .13f : .085f) * mx(-1, mn(1, b.lean * 1.4f));
    off *= 1 - .4f * idle;
    const float up = .12f * easy + .022f * gate * std::fabs(std::sin(t * 2.6f)) * sat(2 * gn(t * .5f, 8.f, 216u) + .5f) - .06f * slump + .06f * joy;
    V3 hip = b.p + axis * mx(.36f, mn(.76f, b.stance + up)) + rightOf(b.yaw + b.spin + b.drift) * off - hd * .035f;
    hip = hip - B.f * (.045f * idle); // at rest the weight settles on the back foot
    if (b.trick * b.air > 0)
        hip = hip + (B.o - b.p) * .35f;
    // torso: sideways stance wound open towards the nose, folded at the waist over bent knees
    V3 cu = norm(axis + B.r * ((.34f + .16f * low + .20f * land - .16f * toe - .26f * heel) * (1 - .55f * idle)) +
                 hd * ((.40f + .18f * low + .25f * land + .12f * heel - .16f * easy) * (1 - .7f * idle)) + rt * (.14f * ant) +
                 B.f * (.05f + .08f * sway + .08f * heel + .15f * toe) + (hd * .55f + B.r * .15f) * tk +
                 axis * (.55f * b.brake));
    V3 cf = B.r * (.62f + .30f * aT - .36f * aH) + hd * (.78f + .12f * aH) + rt * (.14f * sway2 - .30f * aH) -
            UP * (.22f + .10f * toe);
    cf = mixv(cf, B.r * .9f + hd * .25f, .7f * idle);
    cu = norm(mixv(cu, norm(UP * .72f + hd * .44f - rt * .28f), tweak * .85f));
    cf = mixv(cf, hd * .8f + rt * .6f, tweak * .7f);
    cu = norm(mixv(cu, norm(rt * hg.side + UP * hg.up + hd * hg.over), trick));
    cf = mixv(cf, hd * .84f - UP * (b.hold > 1.5f && b.hold < 2.5f ? .10f : .52f) + rt * .05f, trick);
    // fore and aft: shoulders go out over the end he leans to, the way he is travelling even when riding switch
    const float fore = b.fore * (std::cos(b.spin) < 0 ? -1.f : 1.f) * (1 - b.air * .5f);
    cu = norm(cu + B.f * (.44f * fore));
    if (std::fabs(b.press) > .01f) // the weight goes over the end he stands on
        cu = norm(cu + B.f * (.42f * b.press) + UP * (.10f * std::fabs(b.press)));
    cu = norm(mixv(cu, norm(UP * .55f + cf * .75f), .6f * slump));
    cu = norm(mixv(cu, UP, .55f * joy));
    cf = norm(cf - cu * dot(cf, cu));
    hip = hip + (rt * (hg.rear ? -.11f : .11f) - hd * .02f + UP * .08f) * trick + B.f * (.20f * b.press + .21f * fore);
    // a flip, posed upright and turned as a whole at the end: shoulders lead it, the chest folds on to the knees, then everything opens for the snow
    const float fk = b.ftuck * (1 - grab), wh = b.whip, fa = mx(b.ftuck, std::fabs(wh)),
                fling = std::fabs(wh) * (1 - b.ftuck) * (1 - grab);
    if (fa > .001f) {
        cu = norm(mixv(cu, norm(UP * .70f + B.r * .44f + hd * .28f), fk * .85f));
        cf = mixv(cf, B.r * .8f + hd * .4f - UP * .45f, fk * .7f);
        cu = norm(cu + go * (.42f * wh * (1 - .5f * grab)));
        cf = norm(cf - cu * dot(cf, cu));
        hip = hip - go * (.07f * wh * (1 - grab));
    }

    if (sp) {
        hip = mixv(hip, spAt(sp->hip), spa);
        cu = norm(mixv(cu, spDir(sp->up), spa));
        cf = mixv(cf, spDir(sp->face), spa);
        cf = norm(cf - cu * dot(cf, cu));
    }

    V3 ank[2], toeD[2], sole[2] = {B.u, B.u};
    float sgn[2] = {1, -1}, ang[2] = {.26f, -.12f};
    for (int i = 0; i < 2; i++) {
        toeD[i] = norm(B.r * std::cos(ang[i]) + B.f * std::sin(ang[i]));
        ank[i] = B.o + B.f * (sgn[i] * .265f) + B.u * .150f - toeD[i] * .045f;
        if (sp && (sp->freeFeet & (1 << i))) { // out of the binding
            sole[i] = norm(mixv(B.u, UP, spa));
            toeD[i] = norm(mixv(toeD[i], rightOf(spy), spa));
            ank[i] = mixv(ank[i], spAt(i ? sp->rf : sp->lf) + UP * .10f, spa);
        }
    }
    V3 pf = norm(mixv(cf, B.r, .55f)), pu = norm(axis * .6f + cu * .4f);
    pf = norm(pf - pu * dot(pf, pu));
    V3 pr = cross(pu, pf);
    for (int it = 0; it < 4; it++)
        for (int i = 0; i < 2; i++) {
            V3 hj = hip + pr * (i ? .088f : -.088f) - pu * .035f, d = ank[i] - hj;
            float L = len(d);
            if (L > .790f)
                hip = hip + d * ((L - .790f) / L);
            if (L < .36f)
                hip = hip - d * ((.36f - L) / mx(L, .05f));
        }
    V3 mid = hip + norm(pu * .55f + cu * .45f) * .20f, chest = mid + cu * .235f, cr = cross(cu, cf);
    // the palm outside the edge, fingers wrapped under it
    const float edge = std::fabs(hg.across) > .1f ? (hg.across > 0 ? 1.f : -1.f) : 0.f, tipward = edge == 0 ? (hg.along > 0 ? 1.f : -1.f) : 0.f;
    const V3 outw = B.r * edge + B.f * tipward;
    V3 grabW = B.o + B.f * hg.along + B.r * hg.across + B.f * (tipward * .22f) + B.u * .030f,
       grabE = grabW + B.f * .005f - outw * .045f - B.u * .054f, grabT = grabE - outw * .078f - B.u * .016f;
    if (grab > 0)
        for (int it = 0; it < 4; it++) { // torso folds until the reach is honest
            V3 sh = chest + cr * (.165f * hand) + cu * .035f, d = grabW - sh;
            float L = len(d);
            if (L > .555f) {
                V3 m = d * ((L - .555f) / L * grab);
                chest = chest + m;
                mid = mid + m * .45f;
            }
            cu = norm(chest - mid);
            cf = norm(cf - cu * dot(cf, cu));
            cr = cross(cu, cf);
        }

    R.box(B.o + B.u * .004f, B.f, B.u, .150f, .785f, .006f, 0, M_GOLD, 0, 0, 1, 2);
    const float ld = 1 - .55f * mx(b.trick, fa); // most of the loose snow shakes off the deck in the air
    R.box(B.o + B.f * .02f + B.u * .018f, B.f, B.u, .090f * ld, .13f * ld, .016f * ld, 0, M_LUMP, .02f, .009f * ld, 2,
          3);
    R.box(B.o + B.f * .50f + B.u * .024f - B.r * .02f, B.f, B.u, .080f * ld, .12f * ld, .015f * ld, 0, M_LUMP, .02f,
          .009f * ld, 2, 3);
    R.box(B.o - B.f * .49f + B.u * .022f + B.r * .02f, B.f, B.u, .076f * ld, .13f * ld, .015f * ld, 0, M_LUMP, .02f,
          .009f * ld, 2, 3);
    V3 knee[2], hj[2];
    for (int i = 0; i < 2; i++) {
        V3 side = cross(B.u, toeD[i]), base = B.o + B.f * (sgn[i] * .265f);
        R.box(base + B.u * .020f - toeD[i] * .01f, toeD[i], B.u, .058f, .140f, .010f, .008f, M_STRAP, 0, 0, 3 + i * 3);
        R.box(base + B.u * .135f - toeD[i] * .132f, norm(B.u - toeD[i] * .16f), toeD[i], .050f, .105f, .010f, .009f,
              M_STRAP, 0, 0, 3 + i * 3);
        R.box(base + B.u * .096f + toeD[i] * .035f, side, B.u + toeD[i] * .45f, .019f, .062f, .008f, .007f, M_STRAP, 0,
              0, 3 + i * 3);
        R.box(base + B.u * .094f + toeD[i] * .112f, side, B.u * .8f + toeD[i] * .7f, .014f, .054f, .007f, .006f,
              M_STRAP, 0, 0, 3 + i * 3);
        const V3 su = sole[i], foot = sp && (sp->freeFeet & (1 << i)) ? ank[i] - su * .150f + toeD[i] * .045f : base;
        R.cone(foot + su * .064f - toeD[i] * .092f, foot + su * .056f + toeD[i] * .116f, .054f, .046f, su, 1.02f,
               .94f, M_BOOT, .035f, .002f, 4 + i * 3);
        R.box(foot + su * .040f + toeD[i] * .012f, toeD[i], su, .052f, .152f, .012f, .010f, M_BOOT, .010f, 0,
              4 + i * 3); // sole and toe cap
        hj[i] = hip + pr * (i ? .088f : -.088f) - pu * .035f;
        float spread = i ? -.45f + (.34f * heel + .44f * toe) * (1 - trick) - .32f * trick
                         : .45f + (.30f * heel - .12f * toe) * (1 - trick) + .42f * trick;
        knee[i] = ik(hj[i], ank[i], .435f, .425f,
                     B.r * .95f + B.f * spread + axis * .25f + pf * .3f + UP * (.95f * mx(trick, fk)));
        V3 up = norm(knee[i] - ank[i]);
        R.cone(ank[i] - up * .05f, ank[i] + up * .15f, .061f, .069f, toeD[i], 1.0f, 1.08f, M_BOOT, .035f, .002f,
               4 + i * 3);
    }
    const int gp = 10;
    R.cone(hip - pr * .045f - pu * .045f - pf * .012f, hip + pr * .045f - pu * .045f - pf * .012f, .136f, .136f, pf,
           .95f, 1.0f, M_PANTS, .06f, .011f, gp);
    R.part(PT_SEAT);
    const float cutL = R.cut.legs == LEGS_SLIM ? .91f : 1.f;
    for (int i = 0; i < 2; i++) {
        float bend = 1 - sat((len(ank[i] - hj[i]) - .45f) / .40f), fo = .012f + .005f * bend;
        V3 up = norm(knee[i] - ank[i]), K1 = knee[i] + norm(hj[i] - knee[i]) * .060f, K2 = knee[i] - up * .060f;
        R.cone(hj[i], K1, .109f * cutL, .096f * cutL, B.r, 1.0f, 1.05f, M_PANTS, .055f, fo, gp);
        R.part(PT_THIGH);
        R.cone(K1, K2, .093f * cutL, .090f * cutL, B.r, 1.0f, 1.04f, M_PANTS, .055f, fo, gp);
        R.part(PT_KNEE);
        R.cone(K2, ank[i] + up * .10f, .091f * cutL, .088f * cutL, B.r, 1.0f, 1.05f, M_PANTS, .055f, fo, gp);
        R.part(PT_SHIN);
        R.cone(mixv(hj[i], knee[i], .52f), mixv(knee[i], ank[i], .50f), lrp(.045f, .068f, bend),
               lrp(.045f, .064f, bend), B.r, 1, 1, M_PANTS, .075f, fo, gp);
        R.part(PT_BULGE);
        R.cone(ank[i] + up * .004f - toeD[i] * .006f, ank[i] + up * .20f, .100f, .092f, toeD[i], 1.0f, 1.08f, M_PANTS,
               .045f, .012f, gp, 4);
        R.part(PT_SHIN);
    }
    if (R.cut.legs == LEGS_CARGO) // a bellows pocket on the outside of each thigh
        for (int i = 0; i < 2; i++) {
            const V3 along = norm(knee[i] - hj[i]), out0 = pr * (i ? 1.f : -1.f), outw2 = norm(out0 - along * dot(out0, along));
            R.box(mixv(hj[i], knee[i], .63f) + outw2 * .092f, along, outw2, .058f, .074f, .022f, .018f, M_PANTS, .022f, .003f, gp);
            R.part(PT_POCKET);
        }
    const int gj = 11;
    float flap = .010f * gn(t * 7.0f, 3.f, 213u) * sat(b.speed / 8);
    V3 lsh = chest - cr * .165f + cu * .035f, rsh = chest + cr * .165f + cu * .035f;
    const float fat = R.cut.top == TOP_PUFFER ? 1.065f : 1.f, long_ = R.cut.top == TOP_HOODIE ? .075f : 0.f;
    R.cone(hip - pu * (.078f + long_ + flap) + pf * (.006f + flap) + pr * (.012f + flap), mid + cu * .03f, .180f * fat + .12f * long_, .150f * fat,
           norm(pf + cf), 1.10f, .98f, M_JACKET, .060f, .0175f, gj, 4);
    R.part(PT_TAIL);
    R.cone(mid, chest, .149f * fat, .150f * fat, cf, 1.16f, .90f, M_JACKET, .07f, .016f, gj);
    R.part(PT_CHEST);
    R.cone(lsh, rsh, .083f * fat, .083f * fat, cf, 1.0f, 1.0f, M_JACKET, .07f, .010f, gj);
    R.part(PT_SHOULDERS);
    V3 neck = chest + cu * .150f, hoodC = neck - cf * .105f + cu * .004f;
    R.cone(chest + cu * .07f, neck + cu * .02f, .096f, .080f, cf, 1.05f, 1.0f, M_JACKET, .05f, .008f, gj);
    if (R.cut.head != HEAD_HOOD) { // the hood lies down the back
        R.cone(neck - cr * .088f - cf * .012f - cu * .015f, hoodC - cr * .034f, .045f, .072f, cu, 1.0f, .92f, M_JACKET,
               .035f, .015f, gj);
        R.part(PT_HOOD);
        R.cone(hoodC + cr * .026f - cu * .012f, neck + cr * .088f - cf * .012f - cu * .015f, .068f, .045f, cu, 1.0f, .92f,
               M_JACKET, .035f, .015f, gj);
        R.part(PT_HOOD);
        R.cone(hoodC - cr * .046f - cu * .046f - cf * .006f, hoodC + cr * .046f - cu * .046f - cf * .006f, .050f, .050f, cu,
               1.0f, .90f, M_JACKET, .045f, .012f, gj);
        R.part(PT_HOOD);
    }
    // hands: heel edge reaches low over the snow with the leading arm; toe edge points it down the new line
    V3 lh = chest + B.f * (.47f + .06f * sway) - rt * .15f - UP * .27f + hd * .06f,
       rh = chest - B.f * (.36f + .06f * sway2) + rt * .36f - UP * .19f;
    lh = mixv(lh, chest - rt * .42f + hd * (.24f + .06f * sway) - UP * .41f, lH);
    rh = mixv(rh, chest + rt * .54f - hd * (.15f + .08f * sway2) + UP * .07f, lH);
    lh = mixv(lh, chest - rt * (.20f + .05f * sway) + hd * .49f - UP * .24f, lT);
    rh = mixv(rh, chest + rt * .38f - hd * (.41f + .06f * sway2) + UP * .05f, lT);
    lh = lh + UP * (.05f * jit + .10f * land + .15f * pop - .10f * wind) - rt * (.07f * land + .05f * pop) -
         hd * (.12f * wind);
    rh = rh + UP * (.05f * sway + .12f * land + .17f * pop - .14f * wind) + rt * (.08f * land + .06f * pop) -
         hd * (.10f * wind);
    lh = mixv(lh, chest + hd * .30f + cf * .16f - cr * .10f - UP * .20f, tk * .85f);
    rh = mixv(rh, chest - hd * .02f + cf * .34f + cr * .08f - UP * .26f, tk * .85f);
    // waiting: leading hand floats out low over the nose, trailing arm simply hangs
    lh = mixv(lh, chest - cr * .38f - UP * (.41f + .02f * sway) + cf * .10f + B.f * .05f, idle * .95f);
    rh = mixv(rh, chest + cr * .235f - UP * .52f - cf * (.02f + .02f * sway2), idle * .95f);
    lh = mixv(lh, chest + B.f * .48f - UP * .06f + B.r * .12f, b.brake * .8f);
    rh = mixv(rh, chest - B.f * .48f + UP * .02f + B.r * .14f, b.brake * .8f);
    lh = mixv(lh, chest - rt * .30f - UP * .36f + hd * .24f, tweak);
    rh = mixv(rh, chest + rt * .43f - UP * .10f - hd * .20f, tweak);
    rh = mixv(rh, chest + rt * .57f + UP * (.13f + .10f * sway2) - hd * .20f, trick);
    lh = lh - UP * (.9f * b.flex) - rt * (.4f * mx(0, -b.flex));
    rh = rh - UP * (1.1f * b.flex) + rt * (.5f * mx(0, -b.flex)); // arms float as the legs take a bump
    if (fa > .001f) { // thrown the way of the turn, wrapped round the shins, then wide again
        lh = lh + UP * (.30f * fling) + go * (.16f * wh * (1 - b.ftuck));
        rh = rh + UP * (.34f * fling) + go * (.16f * wh * (1 - b.ftuck));
        lh = mixv(lh, mixv(knee[0], ank[0], .32f) + B.f * .10f + B.r * .10f, fk * .92f);
        rh = mixv(rh, mixv(knee[1], ank[1], .28f) - B.f * .10f + B.r * .10f, fk * .92f);
    }
    // carving: the back arm goes out behind for balance on the toes, and reaches across toward the nose on the heels
    const float carveT = sat(toe * 1.4f) * (1 - b.brake) * (1 - b.trick) * (1 - tk) * (1 - idle),
                carveH = sat(heel * 1.4f) * (1 - b.brake) * (1 - b.trick) * (1 - tk) * (1 - idle);
    rh = mixv(rh, chest - B.f * .50f - B.r * .12f + UP * .06f, .6f * carveT);
    lh = mixv(lh, chest + B.f * .40f + B.r * .22f - UP * .30f, .4f * carveT);
    rh = mixv(rh, chest + B.r * .46f - B.f * .14f - UP * .06f, .65f * carveH);
    lh = mixv(lh, chest + B.f * .46f + B.r * .20f + UP * .04f, .4f * carveH);
    if (gate > 0) { // shaking the arms out, rolling the shoulders
        const float a = gn(t * .9f, 3.f, 217u), c = gn(t * 1.1f, 6.f, 218u);
        lh = lh + (UP * (.10f * mx(0, a)) + cf * (.09f * std::sin(t * 4.2f) * sat(2 * a))) * gate;
        rh = rh + (UP * (.12f * mx(0, c)) + cf * (.09f * std::sin(t * 3.7f) * sat(2 * c))) * gate;
    }
    if (joy > 0) {
        const float pump = .06f * std::sin(t * 8);
        lh = mixv(lh, chest - cr * .36f + UP * (.46f + pump) + cf * .06f, joy);
        rh = mixv(rh, chest + cr * .36f + UP * (.46f - pump) + cf * .06f, joy);
    }
    if (slump > 0) {
        lh = mixv(lh, chest - cr * .19f - UP * .52f + cf * .16f, slump);
        rh = mixv(rh, chest + cr * .19f - UP * .52f + cf * .16f, slump);
    }
    if (fl > 0) {
        lh = mixv(lh, chest - cr * .42f + cu * (.25f * std::sin(t * 17)) + cf * .15f, fl);
        rh = mixv(rh, chest + cr * .42f + cu * (.25f * std::cos(t * 15)) + cf * .15f, fl);
    }
    if (std::fabs(b.reach) > .01f) { // a shove: the arm on that side goes straight out, and the other back for balance
        const V3 out = rt * (b.reach > 0 ? 1.f : -1.f);
        const float k = std::fabs(b.reach);
        const bool left = dot(lsh - rsh, out) > 0;
        V3 &on = left ? lh : rh, &off = left ? rh : lh;
        on = mixv(on, (left ? lsh : rsh) + out * .56f + hd * .10f, k);
        off = mixv(off, chest - out * .40f - UP * .05f, k * .7f);
    }
    auto clearOf = [&](V3 H) {
        for (int it = 0; it < 2; it++)
            for (int i = 0; i < 5; i++) {
                V3 a = i == 4    ? hip
                       : (i & 1) ? knee[i / 2]
                                 : hj[i / 2],
                   e = i == 4    ? chest
                       : (i & 1) ? ank[i / 2]
                                 : knee[i / 2],
                   d = e - a, c = a + d * sat(dot(H - a, d) / mx(dot(d, d), 1e-5f)), o = H - c;
                float rad = i == 4 ? .26f : .19f, L = len(o);
                if (L < rad)
                    H = H + norm(o) * (rad - L);
            }
        return H;
    };
    const float gl = hg.rear ? 0 : grab, gr = hg.rear ? grab : 0;
    lh = mixv(clearOf(lh), grabW, gl);
    rh = mixv(clearOf(rh), grabW, gr);
    if (sp) { // on the board where it says, or out where it says
        auto hand = [&](int i, V3 at) { return sp->onBoard & (1 << i) ? B.o + B.f * at.x + B.u * .03f : spAt(at); };
        lh = mixv(lh, hand(0, sp->lh), spa);
        rh = mixv(rh, hand(1, sp->rh), spa);
    }
    float wing = lrp(.40f, .10f, idle),
          back = lrp(.36f, .85f, idle); // elbows drop and trail; only the grab lifts one out
    V3 le = ik(lsh, lh, .300f, .280f, cu * -.62f - cf * lrp(back, .55f, gl) - cr * lrp(wing, .45f, gl)),
       re = ik(rsh, rh, .300f, .280f, mixv(cu * -.70f - cf * back + cr * wing, hg.rear ? cu * -.62f - cf * .55f + cr * .45f : UP * -.75f - hd * .45f, trick));
    for (int i = 0; i < 2; i++) {
        V3 S = i ? rsh : lsh, E = i ? re : le, H = i ? rh : lh, d = norm(H - E);
        float bend = 1 - sat((len(H - S) - .30f) / .27f);
        V3 E1 = E - norm(E - S) * .058f, E2 = E + d * .058f;
        R.cone(S + cu * .006f, S + (E - S) * .34f, .087f * fat, .077f * fat, cf, 1, 1, M_JACKET, .055f, .0110f,
               gj); // the shoulder of the jacket, cut full
        R.part(PT_ARM + i);
        R.cone(S, E1, .079f * fat, .067f * fat, cf, 1, 1, M_JACKET, .050f, .0115f + .003f * bend, gj);
        R.part(PT_ARM + i);
        R.cone(E1, E2, .066f * fat, .063f * fat, cf, 1, 1, M_JACKET, .042f, .0120f + .003f * bend, gj);
        R.part(PT_FORE + i);
        R.cone(E2, H - d * .085f, .063f * fat, .055f * fat, cf, 1, 1, M_JACKET, .038f, .0115f + .003f * bend, gj);
        R.part(PT_FORE + i);
        R.cone(H - d * .046f, H - d * .150f, .061f, .057f, cf, 1, 1, M_JACKET, .030f, .008f, gj, 4);
        R.part(PT_CUFF);
    }
    for (int i = 0; i < 2; i++) {
        V3 E = i ? re : le, H = i ? rh : lh, d = norm(H - E), pn = norm(cross(d, i ? cf : cf * -1.f)),
           fd = norm(d + cf * .45f), pe = H + d * .062f, tip = pe + fd * .078f,
           th = norm(d * .45f + cross(d, pn) * (i ? -.85f : .85f));
        const float gi = i ? gr : gl;
        if (gi > 0) {
            pe = mixv(pe, grabE, gi);
            tip = mixv(tip, grabT, gi);
            th = norm(mixv(th, B.u * .5f - outw * .8f, gi));
            pn = norm(mixv(pn, B.u * -.7f + outw * .7f, gi));
        }
        mitt(R, H, d, pn, pe, tip, th, .051f, 12 + i);
    }
    // head: gaze down the line, counter-rolled against the lean
    V3 hu = norm(UP * .55f + axis * .25f + cu * .30f + hd * .10f);
    hu = norm(mixv(hu, norm(UP * .58f + hd * .42f - rt * .44f), trick * .85f));
    V3 gz = norm(b.v * (1 / mx(1, len(b.v))) * .8f + hd * .5f + rt * (.30f * sway + .62f * ant) + B.r * .12f -
                 UP * (.10f + .25f * trick));
    gz = norm(mixv(gz, go * .9f - UP * .12f, mx(idle, .5f * b.brake)));
    gz = norm(mixv(gz, norm(hd * .55f - rt * .70f - UP * .58f), trick * .85f));
    if (fa > .001f) {
        const float k = fa * (1 - .5f * grab);
        hu = norm(mixv(hu, norm(UP * .85f + go * (.45f * wh)), .8f * k));
        gz = norm(mixv(gz, go * .85f - UP * (.65f * wh), .85f * k));
    } // back: chin up, looking for the snow over the top. front: chin to chest
    gz = norm(mixv(gz, norm(cf * .6f - UP * .8f), .8f * slump));
    gz = norm(gz + cf * mx(0, .15f - dot(gz, cf)));
    gz = norm(gz - hu * dot(gz, hu)); // a neck only turns so far
    V3 hc = neck + norm(cu + hu) * .105f + gz * .022f, hr = cross(hu, gz);
    R.cone(neck - cu * .03f, hc, .066f, .070f, cf, 1, 1, M_GLOVE, .02f, .006f, 14);
    R.part(PT_FACE);
    // the forehead is left clear whatever is on the head: a lamp goes there at night
    const int hat = R.cut.head;
    if (hat == HEAD_HOOD) { // up over the lot, open at the face
        R.cone(hc - gz * .034f - hu * .004f, hc - gz * .030f + hu * .052f, .130f, .116f, gz, .96f, 1.08f, M_JACKET, .02f, .004f, 15);
        R.part(PT_HOOD);
        R.cone(neck - cf * .060f, hc - gz * .060f, .076f, .098f, cf, 1.1f, .95f, M_JACKET, .045f, .012f, 15);
        R.part(PT_HOOD);
    } else if (hat == HEAD_BEANIE || hat == HEAD_BOBBLE) {
        R.cone(hc + hu * .012f - gz * .006f, hc + hu * .070f - gz * .022f, .111f, .083f, gz, .95f, 1.08f, M_HELMET, .02f, .002f, 15);
        if (hat == HEAD_BOBBLE)
            R.cone(hc + hu * .170f - gz * .040f, hc + hu * .182f - gz * .044f, .040f, .040f, gz, 1, 1, M_HELMET, .012f, .006f, 15);
    } else {
        R.cone(hc + hu * .004f, hc + hu * .040f, .122f, .112f, gz, .93f, 1.12f, M_HELMET, .02f, 0, 15);
        const float peak = hat == HEAD_PEAK ? 1.f : 0.f;
        R.box(hc + gz * (.118f + .022f * peak) + hu * .052f, gz, hu, .078f + .008f * peak, .030f + .022f * peak, .007f, .007f, M_HELMET, .03f, 0, 15);
    }
    for (int i = 0; i < 2; i++) {
        R.cone(hc + hr * (i ? .090f : -.090f) - hu * .015f - gz * .012f,
               hc + hr * (i ? .082f : -.082f) - hu * .078f + gz * .012f, .044f, .034f, hr, 1.0f, .62f, M_GLOVE, .02f, 0,
               16);
        R.part(PT_FACE);
    }
    R.box(hc + gz * .114f - hu * .016f, hu, gz, .086f, .043f, .032f, .029f, M_GOGGLE, 0, 0, 20);
    R.box(hc - gz * .137f + hu * .022f, hu, gz * -1.f, .024f, .013f, .006f, .004f, M_BUCKLE, 0, 0,
          23); // goggle strap clip
    const int gk = 17;
    const int bag = R.cut.bag;
    if (bag == BAG_PACK) {
        R.box(hip + pu * .012f - pf * .158f - pr * .070f, norm(pu + pr * .08f), pf * -1.f + pr * -.35f, .052f, .062f, .012f,
              .010f, M_PACK, 0, .004f, 22); // dark patch pocket on the jacket's tail
        // pack: half full and slumped, with webbing and haul loop
        V3 pk = chest - cu * .090f - cf * .197f, py = norm(cu + cf * .05f + cr * (.045f + .03f * sway)), bk = cf * -1.f;
        R.box(pk, py, bk, .134f, .195f, .070f, .066f, M_PACK, .03f, .012f, gk);
        R.part(PT_PACK);
        R.box(pk + py * .160f + cf * .006f - cr * .008f, norm(py + cr * .07f), bk, .120f, .052f, .076f, .048f, M_PACK, .03f,
              .011f, gk);
        R.part(PT_PACK_TOP);
        R.box(pk - py * .068f - cf * .064f + cr * .007f, py, bk, .096f, .102f, .034f, .032f, M_PACK, .022f, .010f, gk);
        R.part(PT_PACK_FRONT);
        R.cone(pk + py * .214f - cr * .022f, pk + py * .214f + cr * .022f, .010f, .010f, cf, .6f, 1.0f, M_STRAP, .006f, 0,
               18);
        R.box(pk - py * .052f - cf * .103f, py, bk, .108f, .0095f, .0035f, .003f, M_STRAP, .004f, .0012f,
              18); // compression strap
        for (int i = 0; i < 2; i++) {
            float q = i ? 1 : -1;
            R.box(pk + py * .012f + cr * (q * .076f) - cf * .098f, py, bk, .0095f, .172f, .0035f, .003f, M_STRAP, .004f,
                  .0012f, 18);
            R.box(pk + py * .070f + cr * (q * .076f) - cf * .103f, py, bk, .0150f, .017f, .0055f, .003f, M_BUCKLE, 0, 0,
                  21);
            R.cone(pk + cr * (q * .135f) - py * .15f, pk + cr * (q * .135f) - py * .01f, .032f, .030f, cf, .8f, 1.2f,
                   M_PACK, .012f, .004f, gk);
            V3 top = chest + cr * (q * .092f) + cu * .122f - cf * .055f;
            R.cone(pk + cr * (q * .085f) + py * .15f + cf * .03f, top, .017f, .019f, cu, 1.5f, .6f, M_STRAP, .012f, 0, 18);
            R.cone(top, chest + cr * (q * .118f) + cf * .125f + cu * .02f, .019f, .017f, cf, 1.5f, .6f, M_STRAP, .012f, 0,
                   18);
            V3 a = pk - py * .16f + cr * (q * .12f) - cf * .03f,
               w = UP * -.07f - hd * ((.05f + .03f * gn(t * 9, i * 3.f, 214u)) * sat(b.speed / 8)) +
                   rt * (.04f * gn(t * 8, 9.f + i, 215u));
            R.cone(a, a + w, .006f, .005f, cf, 1.6f, .5f, M_STRAP, 0, 0, 19);
        }
    } else if (bag == BAG_SMALL || bag == BAG_ROLL) { // a small flat one, or a tall one with its top rolled down
        const bool tall = bag == BAG_ROLL;
        V3 pk = chest - cu * (tall ? .070f : .100f) - cf * (tall ? .205f : .178f), py = norm(cu + cf * .05f + cr * (.03f * sway)), bk = cf * -1.f;
        R.box(pk, py, bk, tall ? .132f : .106f, tall ? .225f : .148f, tall ? .078f : .048f, tall ? .045f : .046f, M_PACK, .02f, .007f, gk);
        R.part(PT_PACK);
        if (tall)
            R.cone(pk + py * .250f - cr * .100f, pk + py * .250f + cr * .100f, .050f, .050f, cu, 1.0f, .8f, M_PACK, .016f, .005f, gk);
        else
            R.box(pk - py * .040f - cf * .048f, py, bk, .074f, .062f, .020f, .019f, M_PACK, .012f, .005f, gk);
        R.part(tall ? PT_PACK_TOP : PT_PACK_FRONT);
        for (int i = 0; i < 2; i++) {
            float q = i ? 1 : -1;
            V3 top = chest + cr * (q * .092f) + cu * .122f - cf * .055f;
            R.cone(pk + cr * (q * .075f) + py * (tall ? .17f : .11f) + cf * .03f, top, .017f, .019f, cu, 1.5f, .6f, M_STRAP, .012f, 0, 18);
            R.cone(top, chest + cr * (q * .118f) + cf * .125f + cu * .02f, .019f, .017f, cf, 1.5f, .6f, M_STRAP, .012f, 0, 18);
        }
    } else if (bag == BAG_BUM) { // round the hips, sat on the small of the back
        V3 at = hip + pu * .030f - pf * .175f;
        R.box(at, pr, pf * -1.f, .052f, .112f, .048f, .044f, M_PACK, .012f, .004f, gk);
        R.part(PT_PACK_FRONT);
        for (int i = 0; i < 2; i++)
            R.cone(at + pr * (i ? .09f : -.09f), hip + pu * .045f + pr * (i ? .175f : -.175f), .016f, .016f, pu, 1.4f, .5f, M_STRAP, .01f, 0, 18);
    }
    if (std::fabs(b.cork) > .01f) {
        V3 c = hip;
        R.turn(c, hd, b.cork * -.42f);
        R.turn(c, rt, -.16f * std::fabs(b.cork));
    }
    if (std::fabs(b.flip) > .0005f)
        R.turn(mixv(hip, chest, .30f), rightOf(b.yaw),
               b.flip); // the whole figure, board and all, about its own centre of mass
    if (sp && sp->axis) { // and round with it
        const V3 c = mixv(hip, chest, .30f), ax = sp->axis == 1 ? rightOf(b.yaw) : sp->axis == 3 ? UP : headOf(b.yaw);
        if (sp->axis == 4) // head towards the lip: spu is which side that is
            R.turn(c, ax, (-headOf(b.yaw).z * (mirror ? -b.spu : b.spu) > 0 ? 2.5f : -2.5f) * spa);
        else
            R.turn(c, ax, 2 * PI * sp->turns * b.spu);
    }
    if (b.tumble > 0) {
        V3 c = b.p + UP * (.42f + .30f * fl);
        R.turn(c, rightOf(b.yaw), 2 * PI * ss(0, .72f, b.tumble));
        R.turn(c, headOf(b.yaw), .7f * fl);
    }
    if (mirror)
        for (Prim& p : R.P) {
            const V3 o = v3(p.o.x, p.o.y, p.o.z), at = o - side * (2 * dot(o - body.p, side));
            p.o = f4(at, p.o.w);
            for (F4* a : {&p.X, &p.Y, &p.Z})
                *a = f4(flipped(v3(a->x, a->y, a->z)), a->w);
        }
}

// ================================================================ the camera: another rider, a few metres back
struct Cam {
    V3 p, r, u, f;
    float tanH;
};
struct CamRig {
    V3 off{0, 0, 0}, pos{};
    float yaw = 0, pitch = 0, roll = 0, fov = .76f, shake = 0, airS = 0, blendT = 0, turn = 0, flipA = 0, dodge = 0,
          ry = 0, rvy = 0;
    float lens = 1, back = 1, lift = 0, steady = 1; // the player's field of view, distance, height and shake; 1, 1, 0, 1 as designed
    float lookX = 0, lookY = 0, lookA = 0, lookB = 0; // the right stick, and how far the lens has gone round him for it
    float rush = 1; // how much of the sense of speed to give; less for a player who asked for calm
    float slowV = 0, surge = 0; // the lens is left behind when he pulls away, and he comes back to it when he brakes
    float turbo = 0;            // and flung back while the turbo burns
    float skyUp = 0;            // and the eyes lifted to the northern lights while the glow is complete
    float tight = 1;            // drawn in, where timber or the ground comes between the lens and him: an open mountain only
    bool ready = false;
    Cam out{};
    static Cam make(V3 p, float y, float pt, float r, float th) {
        Cam c;
        c.p = p;
        c.f = v3(std::sin(y) * std::cos(pt), std::sin(pt), std::cos(y) * std::cos(pt));
        V3 R = rightOf(y), U = cross(c.f, R);
        c.u = U * std::cos(r) + R * std::sin(r);
        c.r = R * std::cos(r) - U * std::sin(r);
        c.tanH = th;
        return c;
    }
    // the poised opening frame: rider on the right third, sun and range beyond
    static void title(const World& W, const Body& b, float t, V3& p, float& y, float& pt, float& r, float& th) {
        float d = .16f * std::sin(t * .11f), h = headOf(0).z;
        (void)h;
        y = b.yaw - .37f + .030f * std::sin(t * .083f);
        p = b.p + rightOf(b.yaw) * (.35f + d) - headOf(b.yaw) * 3.45f + UP * (1.30f + .05f * std::sin(t * .19f));
        pt = -.045f + .008f * std::sin(t * .13f);
        const float lift = mx(0, W.H(p.x, p.z) + 1.0f - p.y); // a start that is steep behind the board would bury the lens
        p.y += lift;
        pt -= .12f * lift;
        r = .006f * std::sin(t * .17f);
        th = .80f;
    }
    void update(const World& W, const Sim& s, const Body& b, float dt, float t, bool snap) {
        if (!ready)
            snap = true;
        ready = true;
        auto to = [&](float& a, float v, float k) { a = snap ? v : a + (v - a) * (1 - std::exp(-k * dt)); };
        auto toA = [&](float& a, float v, float k) { a = snap ? v : a + wrapA(v - a) * (1 - std::exp(-k * dt)); };
        float sp = sat(b.speed / 26), hi = ss(.15f, 2.2f, b.height) * b.air;
        to(airS, hi, b.air > 0 ? 3.2f : 3.6f);
        to(flipA, sat(std::fabs(b.whip) * 1.3f), 5);
        to(turn, b.ant, 2.6f);
        V3 vv = b.v;
        float vy = std::atan2(vv.x, vv.z);
        if (b.speed < 1.5f)
            vy = s.dir;
        const PipeK* in = W.pipeAt(b.p.x, b.p.z, 3);
        const float runs = in ? W.pipeYaw(in, b.p.z) : 0;
        const bool tube = in != nullptr; // in a pipe, look down it and let the rider swing across the picture
        toA(yaw, tube ? wrapA(vy - runs) * .34f + runs : vy * .92f + b.ant * .06f, tube ? 2.6f : 3.4f);
        const float fast = ss(9, 31, b.speed) * rush; // the faster, the wider and lower
        to(slowV, b.speed, 1.1f);
        to(surge, mx(-.45f, mn(1.1f, (b.speed - slowV) * .16f)) * rush, 3.5f);
        to(turbo, s.burning ? rush : 0.f, s.burning ? 14.f : 2.4f); // the turbo: the lens snaps back and wide, and comes home gently
        const float away = ss(5, 29, b.speed); // in close when he is slow, and drawing back as the pace comes up
        float dist = lrp(3.7f, 6.1f, away) + .35f * airS + .45f * flipA + surge + .85f * turbo;
        if (s.phase == DONE)
            dist = lrp(dist, 4.6f, sat(s.doneT / 2));
        dist *= back;
        // close over the shoulder and low to the snow. It sits on the inside of a turn, out of the spray, so the line ahead stays open beside the rider
        const V3 hd = headOf(yaw), rt = rightOf(yaw);
        float gx, gz;
        s.grd(b.p.x, b.p.z, 2.5f, gx, gz);
        const float sl = lrp(gx * hd.x + gz * hd.z, -.40f, .5f), side = lrp(-.46f + .74f * turn, -.50f, airS);
        V3 want = hd * -dist + rt * side + UP * (lrp(lrp(.98f, 1.16f, away) - sl * dist, 1.75f, airS) + lift);
        { // ease round any trunk or rock the lens is about to meet
            const V3 q = b.p + want;
            const float reach = 2 + b.speed * .4f;
            float push = 0;
            const int k0 = (int)((q.z + 60) / 8);
            for (int k = std::max(0, k0 - 1); k <= std::min((int)W.bins.size() - 1, k0 + 2); k++)
                for (int i : W.bins[(size_t)k]) {
                    const Obst& o = W.obst[(size_t)i];
                    if (o.kind && q.y > o.y + o.h + .5f)
                        continue;
                    const V3 e = v3(o.x - q.x, 0, o.z - q.z);
                    const float f = dot(e, hd), l = dot(e, rt), room = o.kind ? o.r + .6f : .7f + 2.4f * o.r;
                    if (f < -2 || f > reach || std::fabs(l) > room)
                        continue;
                    const float v = (l > 0 ? -1.f : 1.f) * (room - std::fabs(l)) * (1 - ss(1.5f, reach, f));
                    if (std::fabs(v) > std::fabs(push))
                        push = v;
                }
            to(dodge, mx(-1.3f, mn(1.3f, push)), 5);
            want = want + rt * dodge;
            if (CO.open) { // among the trees and in the gullies nothing was cut to leave room for a lens
                float clear = 1;
                const V3 way = v3(want.x, 0, want.z);
                const float L = mx(.5f, len(way));
                const int b0 = (int)((mn(b.p.z, q.z) + 60) / 8), b1 = (int)((mx(b.p.z, q.z) + 60) / 8);
                for (int k = std::max(0, b0 - 1); k <= std::min((int)W.bins.size() - 1, b1 + 1); k++)
                    for (int i : W.bins[(size_t)k]) {
                        const Obst& o = W.obst[(size_t)i];
                        const V3 e = v3(o.x - b.p.x, 0, o.z - b.p.z);
                        const float f = dot(e, way) / (L * L), l = std::fabs(e.x * way.z - e.z * way.x) / L;
                        if (f > .12f && f < 1.1f && l < o.r + .75f && o.y + o.h > b.p.y + .4f)
                            clear = mn(clear, mx(.42f, f - .8f / L));
                    }
                for (float f = .35f; f < 1; f += .2f) { // a rib or a lip behind him
                    const float over = s.Hh(b.p.x + want.x * f, b.p.z + want.z * f) + .25f - (b.p.y + .7f + (want.y - .7f) * f);
                    if (over > 2.6f) // a wall: in front of it, not up on top of it
                        clear = mn(clear, mx(.22f, f - .2f));
                    else if (over > 0)
                        want.y += over / f * .8f;
                }
                to(tight, clear, clear < tight ? 9.f : 2.2f);
                want = v3(want.x * tight, lrp(want.y * tight + .35f * (1 - tight), want.y, tight), want.z * tight);
            }
        }
        // the lens follows a steadied height, so bumps move the rider in the frame and not the mountain; a take-off lifts the figure out of it, a landing drops the figure into it
        if (snap) {
            ry = b.p.y;
            rvy = b.v.y;
        } else {
            rvy += (b.v.y - rvy) * (1 - std::exp(-8 * dt));
            ry += rvy * dt;
            ry += (b.p.y - ry) * (1 - std::exp(-14 * dt));
            ry = mx(b.p.y - .34f, mn(b.p.y + .34f, ry));
        }
        want.y = mx(want.y, s.Hh(b.p.x + want.x, b.p.z + want.z) + .78f - .08f * fast - ry);
        const float k = snap ? 1 : 1 - std::exp(-dt * 7.5f), ky = snap ? 1 : 1 - std::exp(-dt * lrp(6.f, 4.f, airS));
        off.x += (want.x - off.x) * k;
        off.z += (want.z - off.z) * k;
        off.y += (want.y - off.y) * ky;
        pos = v3(b.p.x + off.x, ry + off.y, b.p.z + off.z);
        float g = s.Hh(pos.x, pos.z) + .52f;
        for (int i = 0; CO.open && i < 6 && g > pos.y + 3; i++) { // still inside the rock behind him: nearer yet
            off.x *= .72f, off.z *= .72f;
            pos.x = b.p.x + off.x, pos.z = b.p.z + off.z;
            g = s.Hh(pos.x, pos.z) + .52f;
        }
        if (pos.y < g) {
            pos.y = g;
            off.y = pos.y - ry;
        }
        if (s.under) { // in a tunnel the lens stays off its walls and below its roof
            float d;
            if (const int i = W.caveAt(pos.x, pos.z, d); i >= 0) {
                const World::Cave& c = W.caves[(size_t)i];
                if (const float most = c.half - .9f; std::fabs(d) > most) {
                    const float by = d - (d > 0 ? most : -most);
                    pos.x -= by, off.x -= by;
                    d -= by;
                }
                const float roof = c.ceiling(pos.z, d) - .7f;
                if (pos.y > roof) {
                    pos.y = mx(roof, W.H(pos.x, pos.z) + .4f);
                    off.y = pos.y - ry;
                }
            }
        }
        V3 d = b.p + UP * lrp(.62f, .82f, airS) - pos;
        float ra = std::atan2(d.y, std::hypot(d.x, d.z)), aim = std::atan2(d.x, d.z);
        to(pitch, mx(CO.open ? -.46f - .34f * ss(.45f, 1.1f, -(gx * hd.x + gz * hd.z)) : -.46f, mn(.06f, ra + lrp(.145f, -.02f, airS))), 5.5f);
        to(roll, .48f * b.lean * (1 - b.brake) * sat(b.speed / 8), 5);
        to(fov, .75f + .22f * fast + .05f * b.tuck * fast + .02f * airS, 2.5f);
        if (s.pulse.landing > shake)
            shake = s.pulse.landing;
        if (s.pulse.nitro)
            shake = mx(shake, .45f * rush);
        if (s.pulse.hit)
            shake = 1;
        shake *= std::exp(-dt * 5);
        float rough = ((b.air > 0 ? .15f : .35f + .8f * std::fabs(b.lean) + .7f * sp + 1.5f * fast * fast + 1.6f * turbo) * sat(b.speed / 6) + 7 * shake) * steady,
              y = yaw + .05f * turn + wrapA(aim - yaw) * .30f + .0010f * rough * gn(t * 8, 5.f, 224u),
              pt = pitch + .0011f * rough * (gn(t * 11, 3.f, 222u) + .5f * gn(t * 23, 4.f, 223u)) - .05f * shake * steady,
              r = roll + .0020f * rough * gn(t * 9, 7.f, 226u);
        to(skyUp, s.lit() ? 1.f : 0.f, 1.3f);
        pt += .034f * skyUp; // under two degrees: the aim must not feel any different
        V3 p = pos;
        float th = fov + .17f * turbo - (rush < 1 ? 0.f : .09f) * s.focusS; // Focus draws in a little; not for calm
        to(blendT, s.phase == READY ? 0.f : 1.f, 1.7f);
        float q = ss(0, .97f, blendT);
        if (q < 1) {
            V3 p0;
            float y0, pt0, r0, th0;
            title(W, b, t, p0, y0, pt0, r0, th0);
            p = mixv(p0, p, q);
            y = y0 + wrapA(y - y0) * q;
            pt = lrp(pt0, pt, q);
            r = lrp(r0, r, q);
            th = lrp(th0, th, q);
        }
        if (s.phase == DONE && s.doneT > 1.2f) { // drift round for a last look back across the range
            float e = ss(1.2f, 5.5f, s.doneT), a = b.yaw + .55f * e;
            V3 c = b.p - headOf(a) * 3.9f + UP * 1.35f;
            c.y = mx(c.y, s.Hh(c.x, c.z) + .7f);
            V3 dd = b.p + UP * .8f - c;
            p = mixv(p, c, e);
            y += wrapA(std::atan2(dd.x, dd.z) - .30f - y) * e;
            pt = lrp(pt, -.06f, e);
            r *= 1 - e;
            th = lrp(th, .82f, e);
        }
        // On a steep roll-over the following camera is still above the lip.
        // Ease down toward the board before it slips past the bottom of the
        // frame. Limit just the pitch so a last-second carve keeps its bank.
        if (s.phase == RIDE) {
            V3 toBoard = b.p - p;
            const float distance = mx(.5f, std::hypot(toBoard.x, toBoard.z));
            const float bank = std::fabs(r);
            const float safe = std::atan2(toBoard.y - .08f, distance) + std::atan(th * lens * .5625f * (.82f - .20f * bank));
            const float knee = .075f;
            const float h = mx(0, knee - std::fabs(safe - pt));
            float limited = mn(safe, pt) - h * h / (4 * knee);
            pt = lrp(pt, limited, q);
        }
        // looking round: the lens swings about the rider while the stick is held, and snaps home when it is let go
        const bool held = std::fabs(lookX) + std::fabs(lookY) > .02f && s.phase == RIDE;
        to(lookA, held ? lookX * PI : 0, held ? 9.f : 13.f);
        to(lookB, held ? lookY : 0, held ? 9.f : 13.f);
        if (std::fabs(lookA) + std::fabs(lookB) > .002f) {
            const float ca = std::cos(lookA), sa = std::sin(lookA), e = sat(std::fabs(lookA) / 1.2f);
            const V3 c = b.p + UP * .7f, d0 = p - c;
            p = c + v3(d0.x * ca + d0.z * sa, d0.y + .35f * e - .9f * lookB, d0.z * ca - d0.x * sa);
            p.y = mx(p.y, s.Hh(p.x, p.z) + .55f);
            y += lookA;
            const V3 dd = c + UP * .15f - p;
            pt = lrp(pt, std::atan2(dd.y, std::hypot(dd.x, dd.z)) + .06f, e) + .42f * mx(0.f, lookB);
            r *= 1 - e;
        }
        out = make(p, y, pt, r, th * lens);
    }
};

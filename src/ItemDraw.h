// DOWNHILL - posing the pick-ups (Items.h) for one picture: instances of the shapes in ItemMesh.h, each with where it was a picture ago,
// and the spots of light about them. No GPU here: the renderer is handed two lists.
#pragma once
#include "Items.h"

namespace items {

struct Seen { // where a rider is in this picture
    int id;
    V3 p;
    float yaw;
};
struct Picture {
    std::vector<std::pair<int, LInst>> inst;
    std::vector<LifeGlow> glow;
};

static void putItem(Picture& out, int mesh, Pose& was, LifePose c, float scale, float seed) {
    if (!was.set || len(was.was.p - c.p) > 8)
        was.was = c;
    out.inst.push_back({mesh, lifeInst(c, was.was, scale, seed)});
    was.was = c;
    was.set = true;
}
static void glowItem(Picture& out, V3 p, float r, V3 c, float shape) {
    if (out.glow.size() < 80)
        out.glow.push_back({p.x, p.y, p.z, r, c.x, c.y, c.z, shape, 0, 0, 0, 0});
}
// lying on the snow, heading `yaw`
static LifePose lying(const World& W, V3 p, float yaw, float up) {
    const V3 h = headOf(yaw) * .7f, r = rightOf(yaw) * .7f;
    LifePose c{v3(p.x, W.H(p.x, p.z) + up, p.z), yaw, std::atan2(W.H(p.x + h.x, p.z + h.z) - W.H(p.x - h.x, p.z - h.z), 1.4f),
               std::atan2(W.H(p.x + r.x, p.z + r.z) - W.H(p.x - r.x, p.z - r.z), 1.4f), 0, 0, 0};
    return c;
}

static void pose(Items& it, double time, V3 eye, const std::vector<Seen>& riders, Picture& out) {
    out.inst.clear();
    out.glow.clear();
    if (!it.on || !it.W)
        return;
    const World& W = *it.W;
    const float t = (float)std::fmod(time, 3600.);
    const bool night = CO.light >= 2;
    auto close_ = [&](V3 p, float d) { return std::fabs(p.z - eye.z) < d && std::fabs(p.x - eye.x) < d; };
    if (it.crates_)
        for (size_t i = 0; i < it.crates.size(); i++) {
            Crate& c = it.crates[i];
            if (c.back > 0 || !close_(c.p, 240)) {
                c.pose.set = c.ring.set = false;
                continue;
            }
            const float ph = (float)i * 1.7f;
            const V3 at = c.p + UP * (.09f * std::sin(t * 2.3f + ph));
            putItem(out, LM_PARCEL0 + c.look, c.pose, {at, std::fmod(t * 1.3f + ph, 2 * PI), .12f * std::sin(t * 1.7f + ph), .14f, 0, 0, 0}, 1.12f, .5f);
            const float ground = W.H(c.p.x, c.p.z);
            if (c.p.y - ground < 1.4f) {
                LifePose r = lying(W, c.p, 0, .05f);
                r.yaw = 0;
                putItem(out, LM_RING, c.ring, r, 1 + .07f * std::sin(t * 4 + ph), .5f);
            }
            static const V3 COL[3] = {{1.f, .12f, .45f}, {1.f, .52f, .04f}, {.15f, .95f, .3f}};
            glowItem(out, at, .95f, COL[c.look] * (night ? .42f : .16f), 1);
            const float tw = sat(std::sin(t * 3.1f + ph * 2) * 4 - 3); // a wink of light off the ribbon
            if (tw > 0)
                glowItem(out, at + v3(.18f, .38f, -.2f), .09f * tw, v3(1.6f, 1.6f, 1.4f) * tw, 0);
        }
    size_t np = 0;
    for (const Pad& p : it.pads) {
        if (!close_(p.p, 170))
            continue;
        const int lit = (int)(t * 7) % 3;
        for (int k = 0; k < 3; k++) {
            const V3 at = p.p + headOf(p.yaw) * (1.7f * (k - 1));
            Pose& was = it.padPose[np++ % 192];
            putItem(out, k == lit ? LM_PADLIT : LM_PADDIM, was, lying(W, at, p.yaw, .15f), 1.45f, .5f);
            glowItem(out, at + UP * .2f, .9f, v3(1.f, .14f, .45f) * ((k == lit ? .34f : .12f) * (night ? .9f : .6f)), 1);
        }
        { // and one stood up over it, to be seen from far up the hill
            LifePose c = lying(W, p.p, p.yaw, 1.9f + .12f * std::sin(t * 4));
            c.pitch = PI * .5f, c.roll = 0;
            Pose still{};
            putItem(out, lit == 1 ? LM_PADDIM : LM_PADLIT, still, c, .55f, .5f);
            glowItem(out, c.p, .6f, v3(1.f, .14f, .45f) * (night ? .3f : .16f), 1);
        }
    }
    for (Ball& b : it.balls) {
        putItem(out, LM_SNOWBALL, b.pose, {b.p, std::fmod(b.age * 9, 2 * PI), std::fmod(b.age * 13, 2 * PI), 0, 0, 0, 0}, 1.25f, .5f);
        glowItem(out, b.p, .42f, v3(.30f, .50f, .95f) * (night ? .5f : .22f), 1);
    }
    for (const Patch& p : it.patches) {
        if (!close_(p.p, 200))
            continue;
        const float grown = ss(0, .25f, p.age) * (1 - ss(PATCH_LIFE - 1.5f, PATCH_LIFE, p.age));
        // a hex of small discs inside a wavy round edge, each on the snow as it is drawn there (rough ground and all)
        auto snow = [&](float x, float z) { return W.H(x, z) + W.fineH(x, z); };
        auto lay = [&](int mesh, float across, float along, float up, float size, float turn) {
            const V3 q = p.p + rightOf(p.yaw) * (across * grown) + headOf(p.yaw) * (along * grown);
            const V3 h = headOf(0) * .15f, r = rightOf(0) * .15f;
            const LifePose c{v3(q.x, snow(q.x, q.z) + up, q.z), turn, std::atan2(snow(q.x + h.x, q.z + h.z) - snow(q.x - h.x, q.z - h.z), .3f),
                             std::atan2(snow(q.x + r.x, q.z + r.z) - snow(q.x - r.x, q.z - r.z), .3f), 0, 0, 0};
            Pose still{}; // it does not move: where it was is where it is
            putItem(out, mesh, still, c, size * grown + .01f, .5f);
        };
        const float step = .17f;
        for (int row = -6; row <= 6; row++)
            for (int col = -6; col <= 6; col++) {
                const float x = (col + (row & 1) * .5f) * step, z = row * step * .87f, far_ = std::hypot(x, z / 1.15f), a = std::atan2(z, x);
                const float edge = .72f * (1 + .13f * std::sin(a * 3 + p.yaw * 7) + .07f * std::sin(a * 5 + 1));
                if (far_ < edge) // the outermost a little proud: a thin lip round it
                    lay(LM_SLICK, x, z, far_ > edge - step ? .050f : .040f, .17f, 0);
            }
        lay(LM_SHEENV, .05f, .02f, .11f, .40f, p.yaw);
        lay(LM_SHEENT, -.02f, .0f, .112f, .30f, p.yaw + .5f);
        lay(LM_SHEENV, -.1f, -.15f, .108f, .52f, p.yaw + 3.3f);
    }
    for (Wolf& w : it.wolves) {
        const float yaw = std::atan2(w.way.x, w.way.z), s = std::sin(w.phase);
        LifePose c = lying(W, w.p, yaw, 0);
        c.p.y += .16f * std::fabs(std::sin(w.phase * .5f));
        c.pitch += .17f * std::cos(w.phase);
        c.phase = w.phase, c.amp = .95f, c.pose = -.06f + .08f * s;
        putItem(out, LM_WOLF, w.pose, c, 1.75f * ss(0, .2f, w.age) * (1 - ss(2.6f, 3.2f, w.gone)) + .01f, .5f);
        for (int k = 0; k < 7; k++) { // snow thrown up off its hind feet
            const float u = std::fmod(t * 3.2f + k / 7.f, 1.f), side = ((k * 5) % 7 - 3) * .1f;
            const V3 at = w.p - w.way * (.7f + 1.6f * u) + rightOf(yaw) * (side * (1 + 2 * u)) + UP * (.15f + 1.1f * u * (1 - u) * 2);
            glowItem(out, at, .16f + .3f * u, v3(.55f, .62f, .75f) * (.5f * (1 - u)) * (night ? .35f : 1.f), 1);
        }
    }
    for (const Seen& r : riders) {
        if (r.id < 0 || r.id >= NSLOT)
            continue;
        Holder& h = it.h[r.id];
        if (h.gum > 0 && close_(r.p, 120)) {
            LifePose c = lying(W, r.p, r.yaw, 0);
            c.p.y = mx(c.p.y, r.p.y - .03f);
            putItem(out, LM_GUM, h.strings, c, ss(0, .6f, h.gum) * .75f + .35f, .5f);
        } else
            h.strings.set = false;
        if (h.stars > 0 && close_(r.p, 90)) {
            for (int k = 0; k < 3; k++) {
                const float a = t * 7 + k * 2 * PI / 3;
                const V3 at = r.p + v3(std::sin(a) * .42f, 1.85f + .09f * std::sin(a * 2), std::cos(a) * .42f);
                putItem(out, LM_STAR, h.star[k], {at, a, 0, a * 1.3f, 0, 0, 0}, ss(0, .3f, h.stars), .5f);
                glowItem(out, at, .2f, v3(.9f, .75f, .2f) * (.35f * ss(0, .3f, h.stars)), 1);
            }
        } else
            h.star[0].set = h.star[1].set = h.star[2].set = false;
    }
}
} // namespace items

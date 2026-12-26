// DOWNHILL for Windows - the pick-up in hand, and the warning of one on its way. The icons are our own, built up from the interface's
// own rounded boxes (a shape with corners is laid in thin strips). Agent hud owns the look of the panels: only draw() below knows it.
#pragma once
#include "../src/Items.h"
#include "UI.h"

namespace itemhud {
struct At { // an icon's own square, -1..1 across, on the screen
    UI& ui;
    float x, y, k, a;
    void disc(float cx, float cy, float r, Col c, float al = 1) const { ui.quad(x + (cx - r) * k, y + (cy - r) * k, 2 * r * k, 2 * r * k, c, a * al, 0, r * k); }
    void ring(float cx, float cy, float r, float w, Col c) const { ui.quad(x + (cx - r) * k, y + (cy - r) * k, 2 * r * k, 2 * r * k, c, a, 5, r * k, w * k); }
    void box(float x0, float y0, float x1, float y1, float round, Col c, float al = 1) const { ui.quad(x + x0 * k, y + y0 * k, (x1 - x0) * k, (y1 - y0) * k, c, a * al, 0, round * k); }
    void poly(std::initializer_list<std::pair<float, float>> p, Col c, float al = 1) const {
        float lo = 9, hi = -9;
        for (auto& q : p)
            lo = mn(lo, q.second), hi = mx(hi, q.second);
        const float step = 1.6f / k;
        const std::vector<std::pair<float, float>> v(p);
        for (float yy = lo; yy < hi; yy += step) {
            const float m = yy + step * .5f;
            std::vector<float> cut;
            for (size_t i = 0, j = v.size() - 1; i < v.size(); j = i++)
                if ((v[i].second > m) != (v[j].second > m))
                    cut.push_back(v[j].first + (v[i].first - v[j].first) * (m - v[j].second) / (v[i].second - v[j].second));
            std::sort(cut.begin(), cut.end());
            for (size_t i = 0; i + 1 < cut.size(); i += 2)
                ui.quad(x + cut[i] * k, y + yy * k, (cut[i + 1] - cut[i]) * k, step * k + .4f, c, a * al, 0, 0);
        }
    }
};
static void icon(const At& g, int kind) {
    static const Col SNOW = {.93f, .97f, 1.f}, SHADE = {.55f, .72f, .93f}, PINK = {1.f, .38f, .68f}, DEEP = {.66f, .10f, .40f},
                     OIL = {.07f, .07f, .10f}, VIOLET = {.56f, .34f, .92f}, TEAL = {.20f, .80f, .78f}, FUR = {.55f, .62f, .72f},
                     PALE = {.92f, .92f, .90f}, DARK = {.16f, .18f, .24f}, RED = {.93f, .12f, .14f}, YELLOW = {1.f, .82f, .16f};
    switch (kind) {
    case items::SNOWBALL: {
        const float c[3][3] = {{-.42f, .30f, .44f}, {.45f, .34f, .40f}, {.02f, -.34f, .50f}};
        for (auto& b : c) {
            g.disc(b[0], b[1], b[2] + .07f, DARK);
            g.disc(b[0], b[1], b[2], SHADE);
            g.disc(b[0] - .08f, b[1] - .09f, b[2] * .76f, SNOW);
        }
        break;
    }
    case items::GUM: // a pink blob with its strings pulling down to two feet of it
        g.box(-.62f, .5f, .62f, .86f, .18f, DEEP);
        for (float x : {-.42f, -.06f, .34f})
            g.poly({{x - .13f, -.1f}, {x + .15f, -.1f}, {x + .045f, .25f}, {x + .12f, .6f}, {x - .08f, .6f}, {x - .025f, .25f}}, PINK);
        g.box(-.55f, .56f, .55f, .76f, .1f, PINK);
        g.disc(0, -.25f, .55f, PINK), g.disc(-.42f, -.12f, .32f, PINK), g.disc(.42f, -.16f, .3f, PINK);
        g.disc(-.2f, -.45f, .14f, {1.f, .72f, .86f});
        break;
    case items::SLICK: // a drop, and the pool it has made
        g.box(-.92f, .46f, .92f, .86f, .2f, OIL);
        g.box(-.55f, .56f, .2f, .68f, .06f, VIOLET), g.box(.05f, .66f, .62f, .76f, .05f, TEAL);
        g.poly({{0, -.95f}, {.40f, -.25f}, {-.40f, -.25f}}, OIL);
        g.disc(0, -.07f, .46f, OIL);
        g.ring(0, -.07f, .47f, .05f, VIOLET);
        g.disc(-.18f, -.18f, .11f, PALE);
        break;
    case items::WOLF: // its face, grinning
        for (float s : {-1.f, 1.f}) {
            g.poly({{s * .80f, -.95f}, {s * .66f, -.14f}, {s * .16f, -.46f}}, FUR);
            g.poly({{s * .67f, -.73f}, {s * .58f, -.26f}, {s * .32f, -.45f}}, PINK);
        }
        g.disc(0, -.05f, .62f, FUR);
        g.poly({{-.88f, .10f}, {-.36f, -.14f}, {-.30f, .50f}}, FUR), g.poly({{.88f, .10f}, {.36f, -.14f}, {.30f, .50f}}, FUR);
        g.disc(-.21f, .32f, .27f, PALE), g.disc(.21f, .32f, .27f, PALE), g.box(-.2f, .3f, .2f, .76f, .18f, PALE);
        for (float s : {-1.f, 1.f}) {
            g.disc(s * .27f, -.11f, .16f, PALE), g.disc(s * .25f, -.09f, .085f, DARK);
            g.poly({{s * .46f, -.42f}, {s * .09f, -.26f}, {s * .12f, -.20f}, {s * .46f, -.33f}}, DARK);
        }
        g.disc(0, .20f, .13f, DARK);
        g.box(-.035f, .2f, .035f, .46f, 0, DARK);
        g.box(-.12f, .52f, .14f, .90f, .13f, PINK);
        g.box(-.24f, .46f, .24f, .54f, .04f, DARK);
        break;
    case items::CANDY: { // a red and white cane
        auto at = [](int i, float& x, float& y) { // up the stick, then round the crook
            if (i < 12)
                x = .22f, y = .86f - i * .105f;
            else {
                const float th = (i - 12) * PI / 11;
                x = -.14f + .36f * std::cos(th), y = -.40f - .36f * std::sin(th);
            }
        };
        float x, y;
        for (int i = 0; i < 25; i++)
            at(std::min(i, 23), x, y), g.disc(x + (i > 23 ? -.01f : 0), y + (i > 23 ? .12f : 0), .2f, DARK);
        for (int i = 0; i < 25; i++)
            at(std::min(i, 23), x, y), g.disc(x + (i > 23 ? -.01f : 0), y + (i > 23 ? .12f : 0), .14f, (i / 3) & 1 ? PALE : RED);
        for (int s : {-1, 1})
            g.disc(-.6f + .02f * s, .25f + .22f * s, .07f, YELLOW), g.disc(.66f, .1f * s - .2f, .055f, YELLOW);
        break;
    }
    }
}
static Col colour(int kind) {
    static const Col C[items::NKIND] = {WHITE, {.55f, .82f, 1.f}, {1.f, .45f, .72f}, {.66f, .50f, 1.f}, {.72f, .80f, .95f}, {1.f, .36f, .30f}};
    return C[kind];
}
} // namespace itemhud

static void drawItems(UI& ui, const items::Items& it, const Sim& s, float a, float t) {
    using namespace itemhud;
    const items::Holder& h = it.h[0];
    // ---- the slot: agent hud's place for it, top right under the stance, with its name and button beneath
    const F4 at = ui.itemSpot;
    if (!h.item && at.z > 0) // the mode's name, where the thing in hand goes
        ui.chip(at.x + at.z, at.y + 24, "MAD RACING", loud::PINK, a * .95f, 22, 2);
    if (h.item && at.z > 0) {
        const bool drawing = h.shuffle > 0;
        const int shown = drawing ? 1 + (int)(h.shuffle * 14) % (items::NKIND - 1) : h.item;
        const float pop = drawing ? 0 : sat(1 - h.held * 4), grow = 8 * pop, size = at.z, x = at.x, y = at.y, cx = x + size * .5f, cy = y + size * .5f;
        ui.slot(x - grow, y - grow, size + 2 * grow, a);
        const float jump = drawing ? std::fmod(h.shuffle * 14, 1.f) * 12 - 6 : 0;
        icon({ui, cx, cy + jump, size * .36f * (1 + .18f * pop), a * (drawing ? .8f : 1.f)}, shown);
        if (!drawing) {
            if (h.item == items::SNOWBALL) {
                ui.quad(x - 24, y - 8, 50, 36, {1.f, .82f, .16f}, a, 0, 12);
                ui.text(UI::MED, x + 1, y + 20, "x" + std::to_string(h.count), INK, a, 1);
            }
            ui.halo = .45f;
            const std::string key = ui.pad ? (ui.pad == &playstation ? "Triangle" : "Y") : ui.opt->key(B_ITEM);
            const float right = x + size, ly = y + size + 30;
            ui.text(UI::MED, right, ly, items::NAMES[h.item], WHITE, a, 2);
            ui.cap(right - ui.capWidth(key), ly + 34, key, a);
            ui.text(UI::SMALL, right - ui.capWidth(key) - 8, ly + 34, "Use", WHITE, a * .9f, 2);
            ui.halo = 0;
        }
    }
    // ---- something on its way: an arrow round the middle of the screen, on the side it is coming from
    const items::Threat th = it.threat(s);
    if (th.kind) {
        const float beat = .5f + .5f * std::sin(t * 14), sx = std::sin(th.bearing), sy = -std::cos(th.bearing);
        const float cx = ui.W * .5f + sx * 330, cy = 450 + sy * 262;
        auto p = [&](float along, float across) { return std::make_pair(sx * along - sy * across, sy * along + sx * across); };
        const At g{ui, cx, cy, 44 + 6 * beat, a};
        const float back = -1.f;
        At edge = g;
        edge.k *= 1.22f;
        edge.poly({p(1.05f, 0), p(.0f, .95f), p(.0f, .42f), p(back * .75f, .42f), p(back * .75f, -.42f), p(.0f, -.42f), p(.0f, -.95f)}, INK, .8f);
        g.poly({p(1, 0), p(.06f, .82f), p(.06f, .34f), p(-.66f, .34f), p(-.66f, -.34f), p(.06f, -.34f), p(.06f, -.82f)}, {1.f, .24f + .2f * beat, .10f});
        const float ix = cx - sx * 96, iy = cy - sy * 80;
        ui.quad(ix - 34, iy - 34, 68, 68, INK, .75f * a, 0, 34);
        ui.quad(ix - 34, iy - 34, 68, 68, {1.f, .30f, .12f}, a, 5, 34, 4);
        icon({ui, ix, iy, 25, a}, th.kind);
    }
}

// the pictures beside Mad Racing's card on the Ride page: a snowball, the wolf and the cane, each on its own sticker
static void drawMadArt(UI& ui, float x, float y, float a) {
    using namespace itemhud;
    const int WHICH[3] = {items::SNOWBALL, items::WOLF, items::CANDY};
    for (int k = 0; k < 3; k++) {
        const float size = 64, px = x + k * 76, py = y - 8 + (k == 1 ? -6.f : 4.f);
        ui.slot(px, py, size, a);
        icon({ui, px + size * .5f, py + size * .5f, size * .36f, a}, WHICH[k]);
    }
}

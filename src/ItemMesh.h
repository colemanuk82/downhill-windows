// DOWNHILL - the shapes of the pick-ups (Items.h), built with Life's own bits and drawn as its moving things are. All our own: a
// wrapped parcel with a ribbon, a painted chevron, a lumpy snowball, strings of gum, a puddle of oil, a friendly wolf and the stars that
// circle a head. Included by Life.h.
#pragma once

// paint beyond the jackets': the two that glow (paintCol in Shaders.metal) and the oil, which shines
enum { PT_HOTORANGE = 31, PT_HOTPINK = 32, PT_OIL = 33, PT_GLOWGREEN = 28, PT_PALELAMP = 24, PT_ICYWHITE = 29, PT_GALV = 26, PT_WOLFPALE = 20, PT_WOLFDARK = 22 };

// a flat shape of one colour, seen from above: a fan about its middle, a little proud of y = 0
static void flatShape(LifeB& b, const std::vector<V3>& rim, float y, int col) {
    V3 c{};
    for (const V3& p : rim)
        c = c + p * (1.f / rim.size());
    c.y = y;
    for (size_t i = 0; i < rim.size(); i++) {
        const V3 p = rim[i], q = rim[(i + 1) % rim.size()];
        b.tri(c, v3(q.x, y, q.z), v3(p.x, y, p.z), col);
        b.tri(c, v3(p.x, y, p.z), v3(q.x, y, q.z), col); // both ways round, whichever the slope shows
    }
}

// a parcel .62 m each way about its middle: chamfered, tied both ways with a ribbon and a big bow, a snowflake on each face
static void parcelMesh(Mesh& m, int wrap, int tie) {
    LifeB b{m};
    const float r = .31f, c = .045f;
    b.cube(0, 0, 0, r, r - c, r - c, wrap);
    b.cube(0, 0, 0, r - c, r, r - c, wrap);
    b.cube(0, 0, 0, r - c, r - c, r, wrap);
    const float w = .058f, o = r + .008f;
    b.cube(0, o, 0, w, .006f, r, tie), b.cube(0, -o, 0, w, .006f, r, tie);
    b.cube(0, o + .001f, 0, r, .006f, w, tie), b.cube(0, -o - .001f, 0, r, .006f, w, tie);
    for (int s = -1; s <= 1; s += 2) {
        b.cube(s * o, 0, 0, .006f, r, w, tie);
        b.cube(0, 0, s * o, w, r, .006f, tie);
        // the flake: three short bars crossing, in the quarter below the ribbon
        for (int k = 0; k < 3; k++) {
            const float a = k * PI / 3, ca = std::cos(a) * .075f, sa = std::sin(a) * .075f;
            b.box(v3(-.165f * s, -.165f, s * (r + .004f)), v3(ca, sa, 0), v3(-sa * .14f, ca * .14f, 0), v3(0, 0, .005f), PT_WHITE);
            b.box(v3(s * (r + .004f), -.165f, .165f * s), v3(0, sa, ca), v3(0, ca * .14f, -sa * .14f), v3(.005f, 0, 0), PT_WHITE);
        }
    }
    // the bow: two fat loops and two tails
    for (int s = -1; s <= 1; s += 2) {
        std::vector<V3> loop;
        std::vector<float> fat;
        for (int i = 0; i <= 8; i++) {
            const float a = PI * 2 * i / 8;
            loop.push_back(v3(s * (.13f - .12f * std::cos(a)), r + .11f + .075f * std::sin(a), s * .02f * std::sin(a)));
            fat.push_back(.036f);
        }
        b.body(loop, fat, 6, tie);
        b.body({v3(0, r + .03f, 0), v3(s * .11f, r + .03f, .14f * s), v3(s * .15f, r - .03f, .33f * s)}, {.035f, .03f, .012f}, 5, tie);
    }
    b.ball(v3(0, r + .055f, 0), .06f, tie);
}
// the ring of light on the snow under a parcel
static void ringMesh(Mesh& m, int col) {
    LifeB b{m};
    for (int i = 0; i < 28; i++) {
        const float a = 2 * PI * i / 28, a1 = 2 * PI * (i + .72f) / 28;
        if (i % 2)
            continue;
        std::vector<V3> q = {v3(std::cos(a) * .52f, 0, std::sin(a) * .52f), v3(std::cos(a1 + .1f) * .52f, 0, std::sin(a1 + .1f) * .52f),
                             v3(std::cos(a1 + .1f) * .68f, 0, std::sin(a1 + .1f) * .68f), v3(std::cos(a) * .68f, 0, std::sin(a) * .68f)};
        flatShape(b, q, 0, col);
    }
}
// one chevron of a boost pad, 2.6 m across, pointing to +z: a dark edge under it so that it reads on white snow
static void chevronMesh(Mesh& m, int col) {
    LifeB b{m};
    for (int edge = 0; edge < 2; edge++) {
        const float g = edge ? 0.f : .17f, y = edge ? .022f : .008f;
        const int c = edge ? col : (int)PT_NAVY;
        for (int s = -1; s <= 1; s += 2) // an arm each side, meeting at the point
            flatShape(b, {v3(0, 0, .80f + g * 1.6f), v3(s * (1.10f + g), 0, -.04f + g), v3(s * (1.10f + g), 0, -.80f - g), v3(0, 0, .04f - g * 1.6f)}, y, c);
    }
}
static void snowballMesh(Mesh& m) {
    LifeB b{m};
    b.ball(v3(0, 0, 0), .19f, PT_ICYWHITE);
    b.ball(v3(.09f, .06f, -.05f), .11f, PT_ICYWHITE);
    b.ball(v3(-.08f, -.03f, .08f), .10f, PT_METAL);
    b.ball(v3(-.02f, .08f, .09f), .09f, PT_WHITE);
}
// strings of pink gum from under a board (nose to +z) down and back to the snow, and the blobs they hang from
static void gumMesh(Mesh& m) {
    LifeB b{m};
    for (int i = 0; i < 7; i++) {
        const float x = -.13f + .26f * ((i * 3) % 7) / 6.f, z = -.6f + .2f * i, sag = .02f + .012f * (i % 3);
        b.body({v3(x * .7f, .07f, z), v3(x * 1.3f, sag, z - .28f), v3(x * 1.9f, .012f, z - .62f - .05f * (i % 4))}, {.036f, .016f, .03f}, 5, PT_PINK);
        b.ball(v3(x, .06f, z), .055f + .012f * (i % 2), i % 3 ? PT_PINK : PT_HOTPINK);
    }
    for (int i = 0; i < 4; i++)
        flatShape(b, [&] {
            std::vector<V3> q;
            for (int k = 0; k < 8; k++)
                q.push_back(v3((i % 2 ? .24f : -.24f) + std::cos(k * PI / 4) * (.11f + .02f * i), 0, -.5f - .3f * i + std::sin(k * PI / 4) * .09f));
            return q;
        }(), .014f, PT_PINK);
}
// a puddle of oil about 1.5 m in radius: a ragged black pool with a sheen of rainbow here and there
// spilt oil: ItemDraw lays dozens of these small discs side by side, each on the snow just under it, so that the pool follows
// every bump of it. A disc of radius one
static void slickMesh(Mesh& m) {
    LifeB b{m};
    for (int k = 0; k < 12; k++) {
        const float a = k * 2 * PI / 12, a1 = (k + 1) * 2 * PI / 12;
        const V3 c = v3(0, .06f, 0), p = v3(std::cos(a), 0, std::sin(a)), q = v3(std::cos(a1), 0, std::sin(a1));
        b.tri(c, q, p, PT_OIL), b.tri(c, p, q, PT_OIL);
    }
}
// a thin curve of the rainbow on it
static void sheenMesh(Mesh& m, int col) {
    LifeB b{m};
    for (int k = 0; k < 12; k++) {
        auto at = [&](int i, float side) {
            const float u = i / 12.f, a = 2.4f * u, r = 1 + side * .07f * std::sin(PI * u);
            return v3(std::cos(a) * r, 0, std::sin(a) * r);
        };
        const V3 p0 = at(k, -1), p1 = at(k, 1), p2 = at(k + 1, 1), p3 = at(k + 1, -1);
        b.tri(p0, p1, p2, col), b.tri(p0, p2, p1, col), b.tri(p0, p2, p3, col), b.tri(p0, p3, p2, col);
    }
}
// a wolf, nose to +z, about 1.5 m long: big head, pricked ears, a grin with the tongue out and a thick tail. Legs and head move
static void wolfMesh(Mesh& m) {
    LifeB b{m};
    const float hy = .62f, hl = .42f;
    b.body({v3(0, hy + .02f, -hl - .05f), v3(0, hy, -hl * .65f), v3(0, hy - .02f, 0), v3(0, hy + .05f, hl * .6f), v3(0, hy + .06f, hl)},
           {.09f, .18f, .17f, .235f, .12f}, 10, PT_GALV);
    b.body({v3(0, hy - .08f, -hl * .2f), v3(0, hy - .06f, hl * .5f), v3(0, hy, hl + .03f)}, {.12f, .17f, .09f}, 8, PT_WOLFPALE); // the chest
    b.begin(); // neck, head and ruff
    const V3 head = v3(0, hy + .17f, hl + .3f); // carried low, as a wolf runs
    b.body({v3(0, hy + .06f, hl * .8f), v3(0, hy + .14f, hl + .14f), head}, {.17f, .14f, .13f}, 9, PT_GALV);
    b.ball(head, .165f, PT_GALV);
    b.body({head + v3(0, -.04f, .08f), head + v3(0, -.05f, .26f), head + v3(0, -.045f, .36f)}, {.1f, .065f, .045f}, 8, PT_WOLFPALE); // muzzle
    b.ball(head + v3(0, -.02f, .39f), .042f, PT_BLACK);                                                                              // nose
    b.body({head + v3(0, -.10f, .06f), head + v3(0, -.15f, .22f), head + v3(0, -.16f, .29f)}, {.06f, .042f, .025f}, 6, PT_WOLFPALE); // jaw
    b.body({head + v3(0, -.11f, .2f), head + v3(0, -.15f, .31f), head + v3(0, -.21f, .35f)}, {.03f, .036f, .012f}, 6, PT_PINK);      // tongue
    for (int s = -1; s <= 1; s += 2) {
        b.ball(head + v3(s * .075f, .05f, .125f), .042f, PT_WHITE);
        b.ball(head + v3(s * .078f, .048f, .162f), .022f, PT_BLACK);
        b.body({head + v3(s * .03f, .10f, .13f), head + v3(s * .12f, .115f, .11f)}, {.018f, .014f}, 5, PT_WOLFDARK); // brows
        b.body({head + v3(s * .09f, .11f, -.02f), head + v3(s * .12f, .22f, -.04f), head + v3(s * .135f, .31f, -.07f)}, {.07f, .045f, .006f}, 6, PT_GALV);
        b.body({head + v3(s * .095f, .14f, .02f), head + v3(s * .122f, .24f, -.015f)}, {.03f, .006f}, 5, PT_PINK);
        b.body({head + v3(s * .11f, -.02f, 0), head + v3(s * .22f, -.09f, -.05f)}, {.07f, .006f}, 6, PT_WOLFPALE); // cheek tufts
    }
    b.end(LA_HEAD, hy + .08f, hl * .8f);
    for (int front = 0; front < 2; front++)
        for (int s = -1; s <= 1; s += 2) {
            const float z = front ? hl * .72f : -hl * .72f, x = s * .12f, top = hy - .02f;
            b.begin();
            const V3 knee = v3(x * 1.1f, .33f, z + (front ? .03f : -.11f)), foot = v3(x * 1.1f, .045f, z + (front ? .05f : -.03f));
            b.body({v3(x, top, z), knee}, {.105f, .055f}, 7, PT_GALV);
            b.body({knee, foot}, {.056f, .045f}, 6, PT_GALV);
            b.body({foot + v3(0, -.01f, -.02f), foot + v3(0, -.015f, .09f)}, {.055f, .04f}, 6, PT_WOLFPALE);
            b.end(front ? LA_LEG_A : LA_LEG_B, top, z);
        }
    b.body({v3(0, hy + .05f, -hl), v3(0, hy + .16f, -hl - .25f), v3(0, hy + .2f, -hl - .52f), v3(0, hy + .16f, -hl - .68f)}, {.09f, .23f, .19f, .03f}, 10, PT_GALV); // the brush
    b.body({v3(0, hy + .2f, -hl - .54f), v3(0, hy + .15f, -hl - .74f)}, {.17f, .01f}, 10, PT_WOLFPALE);
}
// a five pointed star .24 m across, facing every way it is turned
static void starMesh(Mesh& m) {
    LifeB b{m};
    for (int i = 0; i < 5; i++) {
        auto at = [](float a, float r) { return v3(std::sin(a) * r, std::cos(a) * r, 0); };
        const float a = 2 * PI * i / 5;
        const V3 tip = at(a, .14f), l = at(a - PI / 5, .06f), r = at(a + PI / 5, .06f);
        for (V3 n : {v3(0, 0, .012f), v3(0, 0, -.012f)}) {
            b.tri(n * 3, l, tip, PT_PALELAMP), b.tri(n * 3, tip, r, PT_PALELAMP);
            b.tri(n * 3, tip, l, PT_PALELAMP), b.tri(n * 3, r, tip, PT_PALELAMP);
        }
    }
}
static void itemMeshes(Life& L) {
    parcelMesh(L.mesh[LM_PARCEL0], PT_HOTPINK, PT_PALELAMP);
    parcelMesh(L.mesh[LM_PARCEL1], PT_HOTORANGE, PT_WHITE);
    parcelMesh(L.mesh[LM_PARCEL2], PT_GLOWGREEN, PT_HOTPINK);
    ringMesh(L.mesh[LM_RING], PT_HOTORANGE);
    chevronMesh(L.mesh[LM_PADLIT], PT_HOTPINK);
    chevronMesh(L.mesh[LM_PADDIM], PT_HOTORANGE);
    snowballMesh(L.mesh[LM_SNOWBALL]);
    gumMesh(L.mesh[LM_GUM]);
    slickMesh(L.mesh[LM_SLICK]);
    sheenMesh(L.mesh[LM_SHEENV], PT_PURPLE);
    sheenMesh(L.mesh[LM_SHEENT], PT_TEAL);
    wolfMesh(L.mesh[LM_WOLF]);
    starMesh(L.mesh[LM_STAR]);
}

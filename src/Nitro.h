// The turbo's jet: a flame off the tail of the board, sparks, coloured snow dragged out behind, and at night its light on the
// snow. All of it is worked out afresh each frame from the clock and the body, so play, rivals and replays show the same.
#pragma once
#include "Life.h"

static void nitroJet(Life& L, const Body& b, double wall, bool calm) {
    const float on = b.nitro;
    if (on < .03f)
        return;
    const float spd = mx(12.f, len(b.v)), t = (float)std::fmod(wall, 512.);
    const V3 fwd = len(b.v) > 3 ? norm(b.v) : headOf(b.yaw), side = rightOf(b.yaw), up = b.n;
    const V3 tail = b.p - fwd * .72f + up * .12f;
    const bool aurora = b.glow > .3f;
    const V3 core = aurora ? v3(1.6f, 3.6f, 2.4f) : v3(2.6f, 3.1f, 3.8f), mid = aurora ? v3(.35f, 2.4f, 1.1f) : v3(.25f, 1.05f, 3.4f),
             rim = aurora ? v3(1.3f, .35f, 2.2f) : v3(1.5f, .42f, 2.4f);
    const float flick = calm ? 1.f : .86f + .14f * std::sin(t * 61) * std::sin(t * 23 + 1);
    auto streak = [&](V3 at, V3 back, float r, float r1, V3 c) { // the age of its tail is its length at this speed, so it moves with him
        const float age = mn(.9f, len(back) / spd);
        L.sparks.push_back({at.x, at.y, at.z, r, c.x * on, c.y * on, c.z * on, 2 + age, back.x, back.y, back.z, r1});
    };
    for (int s = -1; s <= 1; s += 2) { // two jets, from the corners of the tail
        const V3 at = tail + side * (.075f * s);
        streak(at, fwd * (-.55f * flick), .055f, .03f, core);
        streak(at, fwd * (-1.25f * flick) + side * (.10f * s) + up * .05f, .095f, .02f, mid);
    }
    streak(tail, fwd * (-1.9f * flick) + up * .10f, .12f, .02f, rim * .45f);
    L.glows.push_back({tail.x, tail.y, tail.z, .55f * flick, mid.x * .28f * on, mid.y * .28f * on, mid.z * .28f * on, 1, 0, 0, 0, 0});
    for (uint i = 0; i < 14; i++) { // sparks spat out of it
        const float u = std::fmod(t * (2.6f + 1.4f * u01(hashu(i * 7u + 1u))) + u01(hashu(i * 7u + 2u)), 1.f);
        const float a = 6.28f * u01(hashu(i * 7u + 3u + (uint)(t * 3))), wide = (.08f + .55f * u) * u01(hashu(i * 7u + 4u));
        const V3 at = tail - fwd * (.2f + 2.6f * u) + side * (std::cos(a) * wide) + up * (mx(-.05f, std::sin(a)) * wide + .06f);
        streak(at, fwd * -.32f, .022f * (1 - u) + .006f, .004f, (i & 1 ? core : mid) * (1 - u));
    }
    const float blue = packDye(aurora ? v3(.20f, .85f, .55f) : v3(.30f, .62f, 1.f)), violet = packDye(aurora ? v3(.60f, .30f, .90f) : v3(.62f, .80f, 1.f));
    for (uint i = 0; i < 30; i++) { // and the snow it tears up: coloured by the flame at first, white as it falls behind
        const float u = std::fmod(t * 2.2f + (float)i / 30, 1.f), seed = u01(hashu(i * 13u + 5u));
        const V3 at = tail - fwd * (.35f + 3.4f * u) + side * ((u01(hashu(i * 13u + 6u)) - .5f) * (.25f + 1.3f * u)) +
                      up * (.04f + .55f * u * u01(hashu(i * 13u + 7u)));
        L.puffs.push_back({at, .07f + .30f * u, on * .62f * (1 - u) * (1 - u), seed * 6.28f, u < .28f ? blue : u < .55f ? violet : 0.f, u < .55f ? 1 - u : 0.f});
    }
    L.passing.push_back({tail + up * .55f - fwd * .4f, v3(0, -1, 0), 8, PI, (aurora ? v3(.3f, 1.3f, .7f) : v3(.35f, .75f, 1.6f)) * (on * flick)});
}

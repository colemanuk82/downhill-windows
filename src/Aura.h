// The Aurora's mark on the air while the glow meter is full: a ribbon of coloured light off the board, motes going up round
// him, and at night its light on the snow. The halo and the tint on him and the piste are the shader's (HALO). Worked out
// afresh each frame from the clock and the body, like the turbo's jet.
#pragma once
#include "Life.h"

static void auraTrail(Life& L, const Body& b, double wall, bool calm) {
    const float on = b.glow;
    if (on < .03f)
        return;
    const float spd = len(b.v), t = calm ? 0.f : (float)std::fmod(wall, 512.);
    const V3 fwd = spd > 2 ? norm(b.v) : headOf(b.yaw), side = rightOf(b.yaw), up = b.n;
    auto hue = [](float k) { return v3(.06f, 1.f, .45f) + (v3(.55f, .16f, 1.f) - v3(.06f, 1.f, .45f)) * sat(k); };
    const float reach = mn(6.5f, .4f + spd * .22f); // longer the faster he goes
    for (uint i = 0; i < 26; i++) { // the ribbon: coloured snow, which shows by day where added light would not
        const float u = ((float)i + .5f) / 26;
        const V3 at = b.p - fwd * (.55f + reach * u) + up * (.12f + .18f * u + .07f * std::sin(t * 6 - u * 9)) +
                      side * (.20f * u * std::sin(u * 7 - t * 4));
        L.puffs.push_back({at, .08f + .17f * u, on * .34f * (1 - u), 6.28f * u01(hashu(i * 17u + 3u)), packDye(hue(.5f + .5f * std::sin(u * 6 - t * 3))), 1 - u});
    }
    for (int s = -1; s <= 1; s += 2) { // two bright threads along its edges; a streak's age is its length at this speed, so it moves with him
        const V3 at = b.p - fwd * .6f + side * (.14f * s) + up * .10f, back = fwd * (-.8f * reach);
        const V3 c = hue(s < 0 ? 0.f : 1.f) * (2.2f * on);
        L.sparks.push_back({at.x, at.y, at.z, .045f, c.x, c.y, c.z, 2 + mn(.9f, len(back) / mx(12.f, spd)), back.x, back.y, back.z, .006f});
    }
    for (uint i = 0; i < 18; i++) { // motes rising round him
        const float seed = u01(hashu(i * 11u + 1u)), u = std::fmod(t * (.45f + .4f * seed) + u01(hashu(i * 11u + 2u)), 1.f);
        const float a = 6.28f * u01(hashu(i * 11u + 3u)) + t * 1.7f, wide = .45f + .35f * seed;
        const V3 at = b.p + side * (std::cos(a) * wide) + fwd * (std::sin(a) * wide) + up * (.05f + 1.7f * u);
        const V3 c = hue(seed) * (2.6f * on * std::sin(3.14159f * u));
        L.glows.push_back({at.x, at.y, at.z, .045f, c.x, c.y, c.z, 0, 0, 0, 0, 0});
    }
    L.passing.push_back({b.p + up * 1.3f, v3(0, -1, 0), 7, PI, hue(.5f + .5f * std::sin(t * 2)) * (.7f * on)});
}

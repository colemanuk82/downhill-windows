// DOWNHILL for Windows - photo mode: the ride held still, the lens let go. Move it, frame it, keep the picture.
#pragma once
#include "../src/Rider.h"

struct Photo {
    bool on = false, letters = true;
    V3 p{};
    float yaw = 0, pitch = 0, roll = 0, zoom = 1, wide = .7f;
    Cam before{};
    void begin(const Cam& c) {
        before = c;
        p = c.p;
        yaw = std::atan2(c.f.x, c.f.z);
        pitch = std::asin(mx(-1.f, mn(1.f, c.f.y)));
        roll = 0;
        zoom = 1;
        wide = c.tanH;
        on = letters = true;
    }
    // along: right, up, ahead; look: turn and tilt, radians. The lens stays near the rider, out of the ground and out of him
    void move(const World& W, V3 rider, V3 along, float turn, float tilt, float level, float closer, float dt) {
        yaw = wrapA(yaw + turn * zoom);
        pitch = mx(-1.45f, mn(1.45f, pitch + tilt * zoom));
        roll = mx(-.8f, mn(.8f, roll + level * dt * .6f));
        zoom = mx(.22f, mn(1.35f, zoom * std::exp(-closer * dt)));
        const V3 h = headOf(yaw), r = rightOf(yaw), f = h * std::cos(pitch) + UP * std::sin(pitch);
        p = p + (r * along.x + UP * along.y + f * along.z) * dt;
        V3 d = p - rider;
        const float far_ = 45;
        if (len(d) > far_)
            p = rider + d * (far_ / len(d));
        d = p - (rider + UP * .8f);
        if (len(d) < 1.1f)
            p = rider + UP * .8f + (len(d) > .01f ? d * (1.1f / len(d)) : v3(0, 1.1f, 0));
        p.y = mx(p.y, W.H(p.x, p.z) + .28f);
    }
    Cam cam() const {
        Cam c;
        c.p = p;
        const V3 h = headOf(yaw), r = rightOf(yaw);
        c.f = h * std::cos(pitch) + UP * std::sin(pitch);
        const V3 u = cross(c.f, r);
        c.r = r * std::cos(roll) + u * std::sin(roll);
        c.u = u * std::cos(roll) - r * std::sin(roll);
        if (dot(c.u, UP) < 0 && std::fabs(roll) < 1) // whichever way round cross() turns
            c.u = c.u * -1.f;
        c.tanH = wide * zoom;
        return c;
    }
};

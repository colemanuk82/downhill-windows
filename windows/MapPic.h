// DOWNHILL for Windows - the picture of an open mountain: its heights hill-shaded once into a grey sheet that joins the lettering
// atlas, one panel to each stage. The runs, the places to start from and the rider are drawn over it by UI.h. Host only.
#pragma once
#include <filesystem>
#include <vector>
#include "../src/World.h"

struct MapView {
    struct Panel {
        std::string id, name;          // the stage, if there is more than one
        int stage = 0;
        float side = 850, finish = 1;
        int x = 0, w = 0, h = 0;       // in the sheet
        std::vector<RouteK> routes;
        std::vector<FeatureK> features;
        std::vector<GateK> secrets;
        uint found = 0, dug = 0;       // features and secrets, a bit each: only what has been found is shown
        bool reached = true;
    };
    struct Spot { // somewhere a ride can begin
        std::string name;
        int panel = 0, drop = -1;      // a drop point, or -1 for the camp at the head of a stage
        float x = 0, z = 0;
    };
    std::vector<Panel> panels;
    std::vector<Spot> spots;
    int at = 0;                        // the one picked
    std::vector<uint8_t> px;
    int w = 0, h = 0, made = 0;        // `made` goes up with each new sheet
    int herePanel = -1;                // the rider, when he is out
    float hereX = 0, hereZ = 0, hereYaw = 0;

    static constexpr int HIGH = 1200;
    void clear() {
        panels.clear();
        spots.clear();
        at = 0;
        herePanel = -1;
    }
    // Each course has its survey read, if need be, by `survey`
    template <class F> void build(const std::vector<const Course*>& chain, F survey) {
        clear();
        std::vector<Course> own(chain.size());
        std::vector<const Course*> with(chain.size());
        w = 0;
        h = HIGH;
        for (size_t i = 0; i < chain.size(); i++) {
            with[i] = chain[i]->id == CO.id ? &CO : &own[i];
            if (with[i] != &CO && !(own[i] = *chain[i], survey(own[i])))
                continue;
            const Course& c = *with[i];
            Panel p;
            p.id = c.id;
            p.name = c.stageName;
            p.stage = c.stage;
            p.side = c.side;
            p.finish = c.finish;
            p.h = HIGH;
            p.w = std::min(1200, (int)std::lround(HIGH * 2 * c.side / c.finish));
            p.x = w;
            p.routes = c.routes;
            p.features = c.features;
            p.secrets = c.secrets;
            w += p.w + 4;
            panels.push_back(p);
        }
        px.assign((size_t)w * (size_t)h, 0);
        size_t at_ = 0;
        for (size_t i = 0; i < chain.size() && at_ < panels.size(); i++) {
            const Course& c = *with[i];
            if (!c.real())
                continue;
            const Panel& p = panels[at_++];
            const float m = c.finish / (float)p.h; // metres to a dot
            std::vector<float> wood((size_t)p.w * (size_t)p.h, 0);
            for (auto& t : c.trees) {
                const int u = (int)((t.x + c.side) / m), v = (int)(t.z / m);
                if (u >= 0 && v >= 0 && u < p.w && v < p.h)
                    wood[(size_t)v * (size_t)p.w + (size_t)u] += .05f * t.h;
            }
            par(p.h, [&](int v) {
                auto H = [&](float x, float z) { return bsp(c.near_.data(), c.nnx, c.nnz, (x - c.nx0) / c.ncell, (z - c.nz0) / c.ncell); };
                for (int u = 0; u < p.w; u++) {
                    const float x = ((float)u + .5f) * m - c.side, z = ((float)v + .5f) * m, e = mx(3.f, .7f * m);
                    // the hill's own fall is taken out, or everything would be in the same light
                    const float gx = (H(x + e, z) - H(x - e, z)) / (2 * e), gz = (H(x, z + e) - H(x, z - e)) / (2 * e) + .28f;
                    const float n = 1 / std::sqrt(1 + gx * gx + gz * gz), lit = n * (.62f * gx + .50f * gz + .60f); // from the upper left
                    float k = .50f + .62f * (lit - .55f);
                    k -= .22f * ss(.9f, 1.6f, std::sqrt(gx * gx + (gz - .28f) * (gz - .28f))); // bare rock
                    k *= 1 - .55f * mn(1.f, wood[(size_t)v * (size_t)p.w + (size_t)u]);
                    px[(size_t)v * (size_t)w + (size_t)(p.x + u)] = (uint8_t)(255 * mx(.06f, mn(1.f, k)));
                }
            });
        }
        made++;
    }
};

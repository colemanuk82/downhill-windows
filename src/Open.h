// An open mountain: a whole face, ridden anywhere from edge to edge. Its named runs, the lines a machine takes down it, how the snow
// lies on it, and where a rider can safely be put down. The course's own centre line stays as the main run, for the start, the finish
// and the title. Included by World.h; nothing here is touched unless CO.open.
#pragma once

struct Open {
    static constexpr float STEP = 2;   // metres of z between the entries of a line
    static constexpr float TOP = -40;  // where each line's table begins
    struct Way {                       // one way down, all of it: a named run, with whatever leads to its top and on from its foot
        std::string name;
        int grade = 1;                 // 0 easy .. 3 expert
        float z0 = 0, z1 = 0;          // the part that is the run itself
        std::vector<float> x, hw;
        float time = 0;                // what a machine takes by it, once measured
    };
    struct Fork { // two ways part here
        float z;
        int a, b;
    };
    std::vector<Way> ways;
    int runs = 0; // how many of them are groomed; the rest are only good lines down
    std::vector<Fork> forks;
    // how exposed the ground is to the wind, every 4 m
    std::vector<float> bare;
    int bw = 0, bh = 0;
    static constexpr float BCELL = 4;
    // the way to the finish from every square of 4 by 8 m: what it costs from there, and how many squares across the next row down is
    static constexpr float FX = 4, FZ = 8;
    std::vector<float> cost;
    std::vector<int8_t> next;
    int fw = 0, fh = 0;

    void clear() { *this = Open(); }
    static float at(const std::vector<float>& v, float z) {
        const float u = mx(0.f, mn((z - TOP) / STEP, (float)v.size() - 1.001f));
        const int i = (int)u;
        return lrp(v[(size_t)i], v[(size_t)i + 1], u - (float)i);
    }
    float x(int w, float z) const { return at(ways[(size_t)w].x, z); }
    float half(int w, float z) const { return at(ways[(size_t)w].hw, z); }
    float yaw(int w, float z) const { return std::atan2(x(w, z + 4) - x(w, z - 4), 8.f); }
    // The groomed run nearest to a spot: which, how far right of its middle (square to it), and half its width there. -1: none near
    int run(float px, float z, float& d, float& hw) const {
        int best = -1;
        float least = 60;
        d = 1e3f, hw = 1;
        for (int r = 0; r < runs; r++) {
            const Way& w = ways[(size_t)r];
            if (z < w.z0 || z > w.z1)
                continue;
            const float c = at(w.x, z), off = px - c;
            if (std::fabs(off) > 160)
                continue;
            const float s = (at(w.x, z + 3) - at(w.x, z - 3)) / 6, e = off / std::sqrt(1 + s * s), h = at(w.hw, z);
            if (std::fabs(e) - h < least)
                least = std::fabs(e) - h, best = r, d = e, hw = h;
        }
        return best;
    }
    float exposed(float px, float z) const {
        if (bare.empty())
            return 0;
        const float u = mx(0.f, mn((px + (float)bw * BCELL * .5f) / BCELL, (float)bw - 1.001f)), v = mx(0.f, mn((z + 60) / BCELL, (float)bh - 1.001f));
        const int i = (int)u, j = (int)v;
        const float* p = &bare[(size_t)j * (size_t)bw + (size_t)i];
        return lrp(lrp(p[0], p[1], u - (float)i), lrp(p[bw], p[bw + 1], u - (float)i), v - (float)j);
    }
    // loose, ice, groomed, depth: corduroy on the runs, powder between them, and crust where the wind has had it
    F4 snow(float px, float z) const {
        float d, hw;
        const int r = run(px, z, d, hw);
        const float drift = gn(.066f * px - .021f * z, .032f * z, 831u), gust = gn(.171f * px - .053f * z, .094f * z, 832u), wind = exposed(px, z);
        const float piste = r < 0 ? 0.f : 1 - ss(hw - 1.2f, hw + 1.f, std::fabs(d) + .5f * drift);
        const float ice = ss(.42f, .95f, wind + .30f * drift + .10f * gust) * (1 - .8f * piste);
        const float groom = piste * (1 - .75f * ss(.25f, .80f, drift + .22f * gust)) * (1 - ice);
        const float powder = sat(.80f + .34f * drift + .12f * gust - .7f * wind) * sat(1 - groom - ice);
        return {powder, ice, groom, (.034f + .40f * powder * powder + .035f * powder) * (1 - .88f * ice)};
    }

    // ------------------------------------------------ the runs, before the ground is made
    template <class W> void lay(const W& w) {
        clear();
        const size_t n = (size_t)((Z_FINISH + 240 - TOP) / STEP);
        auto z = [](size_t i) { return TOP + STEP * (float)i; };
        for (auto& q : CO.routes) {
            if (q.p.size() < 2)
                continue;
            Way v;
            v.name = q.name;
            v.grade = q.grade;
            v.z0 = q.p.front().x;
            v.z1 = q.p.back().x;
            v.x.resize(n), v.hw.resize(n);
            size_t k = 0;
            for (size_t i = 0; i < n; i++) { // a cubic through the points, by the slopes either side
                const float t = mx(v.z0, mn(z(i), v.z1));
                while (k + 2 < q.p.size() && q.p[k + 1].x < t)
                    k++;
                const auto &a = q.p[k ? k - 1 : 0], &b = q.p[k], &c = q.p[k + 1], &d = q.p[std::min(k + 2, q.p.size() - 1)];
                const float L = c.x - b.x, u = (t - b.x) / L, u2 = u * u, u3 = u2 * u;
                const float m0 = (c.y - a.y) / mx(1.f, c.x - a.x) * L, m1 = (d.y - b.y) / mx(1.f, d.x - b.x) * L;
                v.x[i] = (2 * u3 - 3 * u2 + 1) * b.y + (u3 - 2 * u2 + u) * m0 + (3 * u2 - 2 * u3) * c.y + (u3 - u2) * m1;
                v.hw[i] = lrp(b.z, c.z, u);
            }
            ways.push_back(v);
        }
        runs = (int)ways.size();
        // what leads into each from above, and out of it below: the nearest run that is there, and so on, or the main line
        const std::vector<Way> own = ways;
        auto near = [&](int me, float at_, bool up) {
            int best = -1;
            float least = 45;
            for (int r = 0; r < runs; r++)
                if (r != me && (up ? own[(size_t)r].z0 < at_ - 5 && own[(size_t)r].z1 > at_ - 30 : own[(size_t)r].z1 > at_ + 5 && own[(size_t)r].z0 < at_ + 30))
                    if (const float d = std::fabs(at(own[(size_t)r].x, at_) - at(own[(size_t)me].x, at_)); d < least)
                        least = d, best = r;
            return best;
        };
        for (int r = 0; r < runs; r++) {
            Way& v = ways[(size_t)r];
            for (int side = 0; side < 2; side++) {
                int me = r;
                for (int hops = 0; hops < 12 && me >= 0; hops++) {
                    const float edge = side ? own[(size_t)me].z1 : own[(size_t)me].z0;
                    const int to = near(me, edge, !side);
                    const float have = at(v.x, edge), jump = have - (to < 0 ? w.xc(edge) : at(own[(size_t)to].x, edge));
                    for (size_t i = 0; i < n; i++)
                        if (side ? z(i) > edge : z(i) < edge) {
                            const float ease = 1 - ss(0, mx(50.f, 3 * std::fabs(jump)), std::fabs(z(i) - edge));
                            v.x[i] = (to < 0 ? w.xc(z(i)) : own[(size_t)to].x[i]) + jump * ease;
                            v.hw[i] = to < 0 ? w.hw(z(i)) : own[(size_t)to].hw[i];
                        }
                    me = to;
                }
            }
        }
        findForks();
    }
    bool quick(int w) const { // worth racing down: within an eighth of the best
        float best = 1e9f;
        for (auto& v : ways)
            best = mn(best, v.time > 0 ? v.time : 1e9f);
        return best > 1e8f || ways[(size_t)w].time < best * 1.125f;
    }
    void findForks() {
        forks.clear();
        for (int a = 0; a < (int)ways.size(); a++)
            for (int b = a + 1; b < (int)ways.size(); b++) {
                bool together = true;
                for (float z = 10; z < Z_FINISH - 60; z += 4) {
                    const float d = std::fabs(x(a, z) - x(b, z));
                    if (together && d > 6)
                        forks.push_back({z - 8, a, b});
                    together = d < (together ? 6.f : 4.f);
                }
            }
        std::sort(forks.begin(), forks.end(), [](const Fork& p, const Fork& q) { return p.z < q.z; });
    }

    // ------------------------------------------------ once the ground is there
    void weather() { // which ground stands proud of what is round it, at two scales
        const float side = CO.side + 60;
        bw = (int)(2 * side / BCELL);
        bh = (int)((Z_FINISH + 260) / BCELL);
        bare.assign((size_t)bw * (size_t)bh, 0);
        auto h = [](float x, float z) {
            return bsp(CO.near_.data(), CO.nnx, CO.nnz, (x - CO.nx0) / CO.ncell, (z - CO.nz0) / CO.ncell);
        };
        par(bh, [&, this](int j) {
            for (int i = 0; i < bw; i++) {
                const float x = ((float)i - (float)bw * .5f) * BCELL, z = (float)j * BCELL - 60, y = h(x, z);
                float e = 0;
                for (float r : {9.f, 26.f})
                    e = mx(e, (y - .25f * (h(x - r, z) + h(x + r, z) + h(x, z - r) + h(x, z + r))) / (.085f * r));
                bare[(size_t)j * (size_t)bw + (size_t)i] = sat(e);
            }
        });
    }
    // Which way is best to the finish from everywhere, worked back up from it: short, down, not over a cliff and not through the trees
    std::vector<uint8_t> wood; // things to hit near each 4 m square
    template <class W> void survey(const W& w) {
        fw = (int)(2 * CO.side / FX) + 1;
        fh = (int)(Z_FINISH / FZ) + 2;
        const int th = fh * 2;
        wood.assign((size_t)fw * (size_t)th, 0);
        for (auto& o : w.obst) {
            const float reach = o.r + 2.4f;
            for (int j = std::max(0, (int)std::ceil((o.z - reach) / 4)); j <= std::min(th - 1, (int)((o.z + reach) / 4)); j++)
                for (int i = std::max(0, (int)std::ceil((o.x + CO.side - reach) / 4)); i <= std::min(fw - 1, (int)((o.x + CO.side + reach) / 4)); i++) {
                    const float dx = (float)i * 4 - CO.side - o.x, dz = (float)j * 4 - o.z;
                    if (dx * dx + dz * dz < reach * reach)
                        wood[(size_t)j * (size_t)fw + (size_t)i] = (uint8_t)std::min(250, wood[(size_t)j * (size_t)fw + (size_t)i] + 1);
                }
        }
        std::vector<float> h((size_t)fw * (size_t)fh);
        par(fh, [&, this](int j) {
            for (int i = 0; i < fw; i++)
                h[(size_t)j * (size_t)fw + (size_t)i] = w.H((float)i * FX - CO.side, (float)j * FZ);
        });
        height.swap(h);
        spread({});
        // where no runs are drawn, the lines the ground itself suggests: one from each place the helicopter goes, or a handful
        if (runs == 0) {
            std::vector<V3> from;
            for (auto& d : CO.dropAts)
                from.push_back(v3(d.x, 0, d.z));
            while (from.size() < 5)
                from.push_back(v3(w.xc(4), 0, 4));
            std::vector<float> used((size_t)fw * (size_t)fh, 0.f);
            for (size_t k = 0; k < from.size(); k++) {
                if (k)
                    spread(used);
                Way v = trace(from[k].x, from[k].z);
                v.name = k < CO.dropAts.size() ? CO.dropAts[k].name : "Line " + std::to_string(k + 1);
                for (int j = 0; j < fh; j++) { // the next keeps clear of it, but at the top and the foot
                    const float zz = (float)j * FZ, far = ss(from[k].z + 60, from[k].z + 320, zz) * (1 - ss(Z_FINISH - 500, Z_FINISH - 200, zz));
                    for (int i = 0; i < fw && far > 0; i++)
                        used[(size_t)j * (size_t)fw + (size_t)i] += 14 * far * (1 - ss(40, 170, std::fabs((float)i * FX - CO.side - at(v.x, zz))));
                }
                ways.push_back(v);
            }
            spread({});
            findForks();
        }
    }
    std::vector<float> height; // of each square
    void spread(const std::vector<float>& extra) {
        const size_t n = (size_t)fw * (size_t)fh;
        cost.assign(n, 1e9f);
        next.assign(n, 0);
        for (int i = 0; i < fw; i++) {
            const float d = std::fabs((float)i * FX - CO.side - CO.xc[(size_t)((Z_FINISH + 160) * 2)]);
            cost[(size_t)(fh - 1) * (size_t)fw + (size_t)i] = 4 * mx(0.f, d - 10);
        }
        for (int j = fh - 2; j >= 0; j--)
            for (int i = 0; i < fw; i++) {
                const size_t k = (size_t)j * (size_t)fw + (size_t)i;
                for (int m = -3; m <= 3; m++) {
                    const int to = i + m;
                    if (to < 2 || to >= fw - 2)
                        continue;
                    const size_t q = (size_t)((long long)k + fw + m);
                    const float L = std::sqrt(FZ * FZ + (float)(m * m) * FX * FX), g = (height[k] - height[q]) / L;
                    float c = L + 1.5f * std::fabs((float)m);
                    c += g < .16f ? 260 * (.16f - g) : 0.f;        // nobody wants to walk
                    c += g > .75f ? 160 * mn(1.6f, g - .75f) : 0.f; // or to fall
                    if (i > 0 && i + 1 < fw) // across a steep side
                        c += 8 * mn(2.f, std::fabs(height[k + 1] - height[k - 1]) / (2 * FX));
                    for (int s = 1; s <= 2; s++) {
                        const int wi = (int)std::lround((float)i + .5f * (float)(m * s)), wj = 2 * j + s;
                        if (wj < fh * 2)
                            c += 34.f * (float)std::min<int>(3, wood[(size_t)wj * (size_t)fw + (size_t)wi]);
                    }
                    if (const float edge = (float)std::min(to, fw - 1 - to) * FX; edge < 80) // room at the sides to be knocked about in
                        c += .25f * (80 - edge);
                    if (!extra.empty())
                        c += extra[q];
                    if (cost[q] + c < cost[k])
                        cost[k] = cost[q] + c, next[k] = (int8_t)m;
                }
            }
    }
    Way trace(float px, float pz) const { // from a spot to the finish
        Way v;
        const size_t n = (size_t)((Z_FINISH + 240 - TOP) / STEP);
        v.x.resize(n), v.hw.assign(n, 9.f);
        v.z0 = pz, v.z1 = Z_FINISH;
        std::vector<float> row((size_t)fh);
        int i = std::max(2, std::min(fw - 3, (int)std::lround((px + CO.side) / FX)));
        const int j0 = std::max(0, std::min(fh - 2, (int)(pz / FZ)));
        for (int j = 0; j < fh; j++) {
            row[(size_t)j] = j <= j0 ? px : (float)i * FX - CO.side;
            if (j >= j0 && j + 1 < fh)
                i += next[(size_t)j * (size_t)fw + (size_t)i];
        }
        for (int pass = 0; pass < 2; pass++) { // squares have corners; a rider's line has not
            std::vector<float> s = row;
            for (int j = j0 + 1; j + 1 < fh; j++)
                s[(size_t)j] = .25f * row[(size_t)j - 1] + .5f * row[(size_t)j] + .25f * row[(size_t)j + 1];
            row.swap(s);
        }
        for (size_t k = 0; k < n; k++) {
            const float u = mx(0.f, mn((TOP + STEP * (float)k) / FZ, (float)fh - 1.001f));
            v.x[k] = lrp(row[(size_t)u], row[(size_t)u + 1], u - std::floor(u));
        }
        return v;
    }
    // where the best way down from a spot has got to some metres on
    float ahead(float px, float z, float look) const {
        if (next.empty())
            return px;
        int i = std::max(2, std::min(fw - 3, (int)std::lround((px + CO.side) / FX)));
        const float start = (float)i * FX - CO.side;
        int j = std::max(0, std::min(fh - 1, (int)(z / FZ)));
        for (float t = 0; t < look && j + 1 < fh; t += FZ, j++)
            i += next[(size_t)j * (size_t)fw + (size_t)i];
        return px + (float)i * FX - CO.side - start;
    }
    // the way that passes nearest, for a machine that has lost its own
    int nearest(float px, float z) const {
        int best = 0;
        float least = 1e9f;
        for (int k = 0; k < (int)ways.size(); k++)
            if (const float d = std::fabs(x(k, z) - px); d < least)
                least = d, best = k;
        return best;
    }
};

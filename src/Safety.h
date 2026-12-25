// DOWNHILL - everything that stands still on the open mountains and warns or marks: closures above the drops (rope, crossed poles, a
// board), B-netting along the runs, warnings before the jumps and gorges, marker poles, name boards, feather and nation flags and
// avalanche boards. Nothing here is solid; easy runs' marker poles give way like gate flags. Included by Dressing.h, after Landmarks.h.
#pragma once

// one stretch of rope 3 m back from the top edge of a drop: its points on the ground, in order, and the way to the easy side
struct SafetyLine {
    std::vector<V3> p;
    std::string name; // the run or feature it is near
    V3 easy;          // level unit vector at the middle, from the drop toward the easy ground
    float drop = 0;   // how far the ground falls within 10 m of the edge, the most of any point
};

static constexpr float SAFE_SIDE = .6f, SAFE_DROP = 5;
static constexpr float SAFE_GRID = 6, SAFE_MIN = 18, SAFE_LONG = 60, SAFE_APART = 140, SAFE_BACK = 3;
static constexpr size_t SAFE_CAP_RACE = 12, SAFE_CAP_STAGE = 5, SAFE_CAP_NET = 12; // Larkspur Face; each stage of The Long Fall
// a cross of two 2.6 m poles, feet 0.79 m either side of the post, crossing at 1.03 m: the poles meet at 75 degrees
static constexpr float CROSS_A = .79f, CROSS_H = 1.03f;

// the steepness of the ground under a spot: the slope across a 4 m square
static float slopeAt(const World& W, float x, float z) {
    const float gx = (W.H(x + 2, z) - W.H(x - 2, z)) * .25f, gz = (W.H(x, z + 2) - W.H(x, z - 2)) * .25f;
    return std::sqrt(gx * gx + gz * gz);
}

// the middle of a canyon: its run, or the main line
static float canyonCentre(const World& W, const PipeK& pipe, const std::string& run, float z) {
    (void)pipe;
    for (int r = 0; r < W.open.runs; r++) {
        const std::string& n = W.open.ways[(size_t)r].name;
        if (n.size() == run.size() && std::equal(n.begin(), n.end(), run.begin(), [](char a, char b) { return std::tolower((unsigned char)a) == std::tolower((unsigned char)(b == '_' ? ' ' : b)); }))
            return W.open.x(r, z);
    }
    return W.xc(z);
}
static bool inCanyon(const World& W, float x, float z, float pad = 6) {
    for (auto& c : CO.canyons)
        if (z > c.pipe.z0 - pad && z < c.pipe.z1 + pad && std::fabs(x - canyonCentre(W, c.pipe, c.run, z)) < c.pipe.lip() + pad)
            return true;
    return false;
}
// the plan of an ice cave, its width plus `pad` either side: nothing stands in it, and nothing goes on its roof
static bool inCave(float x, float z, float pad = 6) {
    for (auto& cv : CO.caves)
        for (size_t i = 0; i + 1 < cv.p.size(); i++) {
            const float ax = cv.p[i].y, az = cv.p[i].x, bx = cv.p[i + 1].y, bz = cv.p[i + 1].x;
            const float vx = bx - ax, vz = bz - az, L2 = vx * vx + vz * vz;
            const float t = L2 > 0 ? mx(0.f, mn(1.f, ((x - ax) * vx + (z - az) * vz) / L2)) : 0.f;
            if (std::hypot(x - (ax + t * vx), z - (az + t * vz)) < .5f * cv.w + pad)
                return true;
        }
    return false;
}
// in a run: within its half width plus a margin
static bool inRunZone(const World& W, float x, float z, float margin) {
    const Open& O = W.open;
    for (int r = 0; r < O.runs; r++) {
        if (z < O.ways[(size_t)r].z0 - 4 || z > O.ways[(size_t)r].z1 + 4)
            continue;
        if (std::fabs(x - O.x(r, z)) < O.half(r, z) + margin)
            return true;
    }
    return false;
}
// the ground a jump is landed on: the 60 m after a lip
static bool inLanding(const World& W, float x, float z, float pad) {
    for (auto& k : CO.kicks)
        if (z > k.z - 4 && z < k.z + 60 && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + pad)
            return true;
    return false;
}
// planks and the hulls of the landmarks, and the landmarks' own ground
static bool onBuilt(const World& W, float x, float z, float pad) {
    for (auto& d : W.decks)
        if (z > d.z0 - pad && z < d.z1 + pad && std::fabs(x - d.x) < d.half + pad)
            return true;
    return W.onMark(x, z, pad);
}
// where any small standing thing may go: off the pistes, out of caves and canyons, clear of landings, decks, landmarks, houses, trees
static bool standClear(const World& W, float x, float z, float pad) {
    if (inCave(x, z, 2) || inCanyon(W, x, z, 2) || inRunZone(W, x, z, .4f) || inLanding(W, x, z, pad) || onBuilt(W, x, z, pad))
        return false;
    for (auto& g : CO.gorges) // not in the crack, nor across the bridge
        if (z > g.z - 2 && z < g.z + g.gap + 2 && x > g.x0 - 2 && x < g.x1 + 2)
            return false;
    return sceneryClear(W, x, z, pad);
}
// a closure keeps further off than that: the runs and 4 m beside them, a gorge's jump line and bridge by 30 m
static bool closureClear(const World& W, float x, float z, float pad) {
    if (inCave(x, z, 6) || inCanyon(W, x, z, 6) || inRunZone(W, x, z, 4) || inLanding(W, x, z, 8 + pad) || onBuilt(W, x, z, 4 + pad))
        return false;
    for (auto& g : CO.gorges)
        if (z > g.z - 60 && z < g.z + g.gap + 60 && (std::fabs(x - W.xc(g.z)) < 30 || std::fabs(x - g.bx) < 30))
            return false;
    for (auto& k : CO.kicks) // and the run-in
        if (z > k.z - 40 && z <= k.z && std::fabs(x - W.xc(k.z) - k.dx) < k.hw + pad)
            return false;
    for (auto& h : CO.houses)
        if (std::hypot(W.xc(h.z) + h.dx - x, h.z - z) < .5f * std::hypot(h.w, h.d) + 6)
            return false;
    for (auto& n : W.nets) // one fence is enough
        if (z > n.p.front().z - 10 && z < n.p.back().z + 10)
            for (auto& q : n.p)
                if (std::hypot(q.x - x, q.z - z) < 10)
                    return false;
    return sceneryClear(W, x, z, pad);
}

// ---------------------------------------------------------------- the closures
struct Rim {
    V3 rope, d; // the rope point, 3 m back from the edge, and the way down over it
    float drop;
};
// behind q, going against d, is ground to ride: under 0.55 at 4, 8 and 12 m
static bool easyBehind(const World& W, V3 q, V3 d, float far_) {
    const float h = W.H(q.x, q.z);
    for (float k = 4; k <= far_; k += 4)
        if (std::fabs(h - W.H(q.x - d.x * k, q.z - d.z * k)) / k >= .55f)
            return false;
    return true;
}
// the edge near q going along d: walk out from behind it while the slope stays under 0.6; then a real drop beyond, and the rope 3 m back
static bool findRim(const World& W, V3 q, V3 d, Rim& out) {
    auto h = [&](float s) { return W.H(q.x + d.x * s, q.z + d.z * s); };
    float s = -5;
    if (h(s) - h(s + 1) >= SAFE_SIDE) // already over it
        return false;
    for (; s < 14 && h(s) - h(s + 1) < SAFE_SIDE; s += .5f) {
    }
    if (s >= 14)
        return false;
    const float edge = s;
    bool steep = false;
    for (float k = 0; k <= 8; k += 1)
        steep |= h(edge + k) - h(edge + k + 2) > 2.f;
    const float drop = h(edge) - h(edge + 10);
    if (!steep || drop < 6.f)
        return false;
    V3 r = v3(q.x + d.x * (edge - SAFE_BACK), 0, q.z + d.z * (edge - SAFE_BACK));
    r.y = W.H(r.x, r.z);
    if (slopeAt(W, r.x, r.z) >= SAFE_SIDE)
        return false;
    if (!easyBehind(W, r, d, 8))
        return false;
    if (!closureClear(W, r.x, r.z, .8f))
        return false;
    out = {r, d, drop};
    return true;
}
// how far a spot is from where people ride: a run on Larkspur Face; a named place, a drop point or the middle on a wild mountain
static float ridden(const World& W, float x, float z) {
    float best = 1e9f;
    const Open& O = W.open;
    if (O.runs > 0) {
        for (int r = 0; r < O.runs; r++)
            if (z >= O.ways[(size_t)r].z0 && z <= O.ways[(size_t)r].z1)
                best = mn(best, std::fabs(x - O.x(r, z)) - O.half(r, z));
        return best;
    }
    best = std::fabs(x - W.xc(z));
    for (auto& f : CO.features)
        best = mn(best, std::hypot(f.x - x, f.z - z));
    for (auto& f : CO.dropAts)
        best = mn(best, std::hypot(f.x - x, f.z - z));
    return best;
}
static std::string nearName(const World& W, float x, float z) {
    if (W.open.runs > 0)
        return W.open.ways[(size_t)W.open.nearest(x, z)].name;
    std::string name = CO.name;
    float best = 1e9f;
    for (auto& f : CO.features)
        if (const float d = std::hypot(f.x - x, f.z - z); d < best)
            best = d, name = f.name;
    return name;
}

// ropes where somebody riding the easy ground could go over a real drop: found on a grid, then followed along the rim
static std::vector<SafetyLine> planClosures(const World& W) {
    std::vector<SafetyLine> out;
    if (!CO.open)
        return out;
    const bool wild = W.open.runs == 0;
    const float reach = wild ? 170.f : 260.f;
    V3 dirs[8];
    for (int k = 0; k < 8; k++)
        dirs[k] = v3(std::sin((float)k * PI / 4), 0, std::cos((float)k * PI / 4));
    struct Cand {
        Rim r;
        float score;
    };
    std::vector<Cand> cand;
    for (float z = 24; z < Z_FINISH - 240; z += SAFE_GRID) // the finish has its own barriers
        for (float x = -CO.side + 20; x < CO.side - 20; x += SAFE_GRID) {
            const float far_ = ridden(W, x, z);
            if (far_ > reach || (!wild && far_ < 4))
                continue;
            const float h = W.H(x, z);
            for (int k = 0; k < 8; k++) {
                if (h - W.H(x + dirs[k].x * 10, z + dirs[k].z * 10) <= 7)
                    continue;
                const V3 q = v3(x, h, z), d = dirs[k];
                Rim r;
                if (easyBehind(W, q, d, 12) && findRim(W, q, d, r))
                    cand.push_back({r, mn(r.drop, 30.f) - .12f * mx(0.f, far_)});
            }
        }
    std::stable_sort(cand.begin(), cand.end(), [](const Cand& a, const Cand& b) { return a.score > b.score; });
    std::vector<V3> mids;
    const size_t cap = wild ? SAFE_CAP_STAGE : SAFE_CAP_RACE;
    for (auto& c : cand) {
        if (out.size() >= cap)
            break;
        bool near_ = false;
        for (auto& m : mids) // a little more than needed: the middle of the rope may not be where it was found
            near_ |= std::hypot(m.x - c.r.rope.x, m.z - c.r.rope.z) < SAFE_APART;
        if (near_)
            continue;
        std::vector<Rim> side[2];
        for (int way = 0; way < 2; way++) {
            Rim at = c.r;
            float len_ = 0;
            while (len_ < SAFE_LONG * .5f) {
                const float a = std::atan2(at.d.x, at.d.z), sg = way ? -1.f : 1.f;
                bool got = false;
                for (float turn : {0.f, .22f, -.22f, .436f, -.436f}) {
                    const V3 d = v3(std::sin(a + turn), 0, std::cos(a + turn)), t = v3(d.z, 0, -d.x) * sg;
                    Rim r;
                    if (!findRim(W, at.rope + t * 6.f + d * SAFE_BACK, d, r))
                        continue;
                    const float step = std::hypot(r.rope.x - at.rope.x, r.rope.z - at.rope.z);
                    if (step < 3.5f || step > 9.f || dot(r.rope - at.rope, t) < 2.f)
                        continue;
                    at = r, got = true, len_ += step;
                    side[way].push_back(r);
                    break;
                }
                if (!got)
                    break;
            }
        }
        std::vector<Rim> line(side[1].rbegin(), side[1].rend());
        line.push_back(c.r);
        line.insert(line.end(), side[0].begin(), side[0].end());
        if (std::hypot(line.back().rope.x - line.front().rope.x, line.back().rope.z - line.front().rope.z) < SAFE_MIN)
            continue;
        const Rim& mid = line[line.size() / 2];
        bool close_ = false;
        for (auto& m : mids)
            close_ |= std::hypot(m.x - mid.rope.x, m.z - mid.rope.z) < SAFE_APART;
        if (close_)
            continue;
        SafetyLine s;
        for (auto& r : line)
            s.p.push_back(r.rope), s.drop = mx(s.drop, r.drop);
        s.easy = mid.d * -1.f;
        s.name = nearName(W, mid.rope.x, mid.rope.z);
        mids.push_back(mid.rope);
        out.push_back(s);
    }
    return out;
}

// ---------------------------------------------------------------- the nets
struct NetRun {
    std::vector<V3> p;
    float side, drop;
};
// is a post of netting wanted and allowed here: the ground falls over 5 m below the run's edge within 14 m beyond it
static float netDrop(const World& W, float x, float z, float side) {
    const float h = W.H(x - side, z); // the run's own edge, a metre inside the net
    float most = 0;
    for (float o = 2; o <= 14; o += 2)
        most = mx(most, h - W.H(x - side + side * o, z));
    return most;
}
static bool netPostClear(const World& W, float x, float z) {
    if (inCave(x, z, 6) || inCanyon(W, x, z, 6) || inRunZone(W, x, z, .5f) || onBuilt(W, x, z, 1))
        return false;
    for (auto& g : CO.gorges)
        if (z > g.z - 20 && z < g.z + g.gap + 20)
            return false;
    return sceneryClear(W, x, z, .3f);
}
static std::vector<NetRun> planNetRuns(const World& W) {
    std::vector<NetRun> all, out;
    const Open& O = W.open;
    for (int r = 0; r < O.runs; r++)
        for (float side : {-1.f, 1.f}) {
            NetRun cur{{}, side, 0};
            float len_ = 0;
            auto flush = [&] {
                if (len_ >= 24)
                    all.push_back(cur);
                cur.p.clear(), cur.drop = 0, len_ = 0;
            };
            const float z1 = mn(O.ways[(size_t)r].z1, Z_FINISH - 100);
            for (float z = mx(20.f, O.ways[(size_t)r].z0); z <= z1; z += 2.5f) {
                const float x = O.x(r, z) + side * (O.half(r, z) + 1.f) / std::cos(O.yaw(r, z));
                const float drop = netDrop(W, x, z, side);
                if (drop <= SAFE_DROP || !netPostClear(W, x, z)) {
                    flush();
                    continue;
                }
                const V3 p = v3(x, W.H(x, z), z);
                if (!cur.p.empty()) {
                    const float step = std::hypot(p.x - cur.p.back().x, p.z - cur.p.back().z);
                    if (step > 4.f || len_ + step > 60.f)
                        flush();
                    else
                        len_ += step;
                }
                cur.p.push_back(p);
                cur.drop = mx(cur.drop, drop);
            }
            flush();
        }
    std::stable_sort(all.begin(), all.end(), [](const NetRun& a, const NetRun& b) { return a.drop > b.drop; });
    for (auto& n : all) {
        bool near_ = false;
        for (auto& m : out) {
            const V3 a = n.p[n.p.size() / 2], b = m.p[m.p.size() / 2];
            near_ |= std::hypot(a.x - b.x, a.z - b.z) < 70;
        }
        if (!near_ && out.size() < SAFE_CAP_NET)
            out.push_back(n);
    }
    return out;
}

// a board on two legs facing any way: its middle of the foot at (x, z), looking along `n`, `lift` above the highest ground under it
static V3 standBoard(LifeB& b, const World& W, float x, float z, V3 n, float w, float h, float lift, int face, int post = PT_SLATE) {
    const V3 right = v3(-n.z, 0, n.x);
    float top = W.H(x, z);
    for (int k = -4; k <= 4; k++)
        top = mx(top, W.H(x + right.x * w * .125f * (float)k, z + right.z * w * .125f * (float)k));
    for (float sg : {-1.f, 1.f}) {
        const V3 p = v3(x, 0, z) + right * (sg * w * .42f) - n * .05f;
        b.rod(v3(p.x, W.H(p.x, p.z) - .3f, p.z), v3(p.x, top + lift + h + .02f, p.z), .04f, .035f, 6, post);
    }
    const V3 c = v3(x, top + lift + h * .5f, z);
    b.box(c, right * (w * .5f), UP * (h * .5f), n * .025f, face);
    b.box(c + UP * (h * .5f + .035f), right * (w * .51f), UP * .035f, n * .045f, PT_PLOUGH); // snow along the top
    return c + n * .055f; // 3 cm off the face: any closer and the far letters sink into it
}
static void boardWords(LifeB& b, V3 at, V3 n, float w, float h, const std::string& text, int ink) {
    lettering(b, at, v3(-n.z, 0, n.x), mn(h * .14f, w * .86f / (float)std::max<size_t>(1, text.size() * 4 - 1)), text.c_str(), ink, .17f);
}

// the warnings on the approach: a yellow board with a drawn jump, 60 m and 25 m before every kicker; the gorges with the gap and the speed
// wanted; SLOW before the bridges and the houses; BRIDGE with an arrow where the way round is. Placed off the line, and never on it.
static void jumpPicture(LifeB& b, V3 c) { // c: the middle of the face, which looks uphill: a wedge of a ramp, and a rider in the air off it
    const float z = c.z - .04f;
    auto q = [&](float x, float y) { return v3(c.x + x, c.y + y, z); };
    auto stroke = [&](float x0, float y0, float x1, float y1, float wide) {
        const float dx = x1 - x0, dy = y1 - y0, k = .5f * wide / std::sqrt(dx * dx + dy * dy), ox = -dy * k, oy = dx * k;
        b.tri(q(x0 + ox, y0 + oy), q(x1 + ox, y1 + oy), q(x1 - ox, y1 - oy), PT_BLACK);
        b.tri(q(x0 + ox, y0 + oy), q(x1 - ox, y1 - oy), q(x0 - ox, y0 - oy), PT_BLACK);
    };
    b.tri(q(-.37f, -.17f), q(.09f, -.17f), q(.09f, .05f), PT_BLACK); // rising left to right, to its lip
    stroke(.06f, .11f, .36f, .18f, .055f);                           // the board
    stroke(.20f, .14f, .17f, .26f, .07f);                            // the rider on it
    for (int k = 0; k < 8; k++) {                                    // and a head
        const float u = (float)k * PI / 4, v = u + PI / 4;
        b.tri(q(.15f, .34f), q(.15f + .058f * std::cos(u), .34f + .058f * std::sin(u)), q(.15f + .058f * std::cos(v), .34f + .058f * std::sin(v)), PT_BLACK);
    }
}
// where each warning stands: kind 0 a kicker's picture, 1 a gorge's gap and speed, 2 BRIDGE, 3 SLOW
struct WarnSpot {
    float x, z;
    int kind;
    std::string text;
    float toward = 1; // BRIDGE: which way its arrow points, +1 toward +x
};
static std::vector<WarnSpot> planWarnings(const World& W) {
    std::vector<WarnSpot> out;
    if (!CO.open)
        return out;
    // a spot beside the line at `cx`, at least `across` m off it, clear of trees, off every run, and not in a canyon
    auto clearSide = [&](float cx, float z, float across, float& x) {
        across = mx(across, W.hw(z) + 2.5f);
        for (float reach = across; reach <= across + 24; reach += 2) // further out if the near side is in the way
            for (float sg : {-1.f, 1.f}) {
                x = cx + sg * reach;
                if (standClear(W, x, z, .9f) && !inRunZone(W, x, z, 1.5f) && !inCanyon(W, x, z))
                    return true;
            }
        return false;
    };
    float x;
    for (auto& g : CO.gorges) { // the gap and the speed wanted, on the approach, and the bridge
        const int gap = (int)std::lround(g.gap);
        if (clearSide(W.xc(g.z - 60), g.z - 60, 4.f, x))
            out.push_back({x, g.z - 60, 1, "JUMP " + std::to_string(gap) + " M", 1});
        if (clearSide(W.xc(g.z - 25), g.z - 25, 4.f, x))
            out.push_back({x, g.z - 25, 1, "85 KM/H", 1});
        const float bz = g.z - 12;
        if (clearSide(W.xc(bz), bz, 4.f, x)) // the arrow on it points the way to the bridge
            out.push_back({x, bz, 2, "BRIDGE", g.bx < x ? -1.f : 1.f});
        if (clearSide(W.xc(g.z - 40), g.z - 40, 4.f, x))
            out.push_back({x, g.z - 40, 3, "SLOW", 1});
    }
    // a gorge's own boards speak for it: no diamond at its kicker, nor within 12 m of one of them
    auto byGorge = [&](float px, float pz) {
        for (auto& g : CO.gorges)
            if (std::fabs(pz - g.z) < 75 && std::fabs(px - W.xc(g.z)) < 60)
                return true;
        for (auto& w : out)
            if (w.kind != 0 && std::hypot(w.x - px, w.z - pz) < 12)
                return true;
        return false;
    };
    for (auto& k : CO.kicks) // Larkspur's built kickers only: a picture of a jump beside the run-in. A wild lip has no signs
        for (float ahead : {60.f, 25.f})
            if (W.open.runs > 0 && clearSide(W.xc(k.z) + k.dx, k.z - ahead, k.hw + 3.f, x) && !byGorge(x, k.z - ahead))
                out.push_back({x, k.z - ahead, 0, "", 1});
    // SLOW before each cluster of houses, where the piste comes by the village
    std::vector<float> zs;
    for (auto& h : CO.houses)
        zs.push_back(h.z);
    std::sort(zs.begin(), zs.end());
    for (size_t i = 0; i < zs.size(); i++)
        if ((i == 0 || zs[i] - zs[i - 1] >= 150) && clearSide(W.xc(zs[i] - 40), zs[i] - 40, 4.f, x))
            out.push_back({x, zs[i] - 40, 3, "SLOW", 1});
    return out;
}
static void dressWarnings(const World& W, Life& L) {
    Mesh& m = L.mesh[LM_STATIC];
    auto part = [&](V3 c, float rad, auto f) {
        const size_t from = m.i.size();
        LifeB b{m, M_PAINT};
        f(b);
        if (m.i.size() > from)
            L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, rad});
    };
    for (auto& w : planWarnings(W)) {
        const float y = W.H(w.x, w.z);
        switch (w.kind) {
        case 0: // a yellow diamond with a black border on one post, the ramp and arrow on it
            part(v3(w.x, y + 1.5f, w.z), 2, [&](LifeB& b) {
                const V3 c = v3(w.x, y + 1.75f, w.z);
                b.rod(v3(w.x, y - .3f, w.z + .04f), c + v3(0, 0, .04f), .045f, .04f, 6, PT_SLATE);
                const float e = .45f * .7071f; // half the diagonal axes of a 0.9 m square
                auto square = [&](float k, float out, int col) { b.box(c - v3(0, 0, out), v3(e * k, e * k, 0), v3(-e * k, e * k, 0), v3(0, 0, .008f), col); };
                square(1.f, 0.f, PT_BLACK);
                square(.86f, .01f, PT_YELLOW);
                jumpPicture(b, c + v3(0, 0, .012f));
                b.box(c + v3(0, .65f, .01f), v3(.05f, 0, 0), v3(0, .025f, 0), v3(0, 0, .03f), PT_PLOUGH);
            });
            break;
        case 1: // yellow, words, in letters as big as a closure's
            part(v3(w.x, y + 1.5f, w.z), 3, [&](LifeB& b) {
                const float wide = mx(2.2f, .34f * (float)w.text.size());
                const V3 n = v3(0, 0, -1), c = standBoard(b, W, w.x, w.z, n, wide, .9f, 1.1f, PT_YELLOW);
                boardWords(b, c, n, wide, .9f, w.text, PT_BLACK);
            });
            break;
        case 2: // navy, with the arrow to the bridge
            part(v3(w.x, y + 1.5f, w.z), 3, [&](LifeB& b) {
                signBoard(b, W, w.x, w.z, 0.f, 2.0f, .7f, 1.2f, (int)PT_NAVY, (int)PT_WHITE, w.text.c_str());
                // an arrow along the foot of the board, pointing the way to the bridge
                const V3 c = v3(w.x, y + 1.2f + .35f, w.z - .04f);
                const float t = w.toward, yb = c.y - .25f;
                b.tri(v3(c.x - .45f * t, yb - .04f, c.z), v3(c.x + .3f * t, yb - .04f, c.z), v3(c.x + .3f * t, yb + .04f, c.z), PT_WHITE);
                b.tri(v3(c.x - .45f * t, yb - .04f, c.z), v3(c.x + .3f * t, yb + .04f, c.z), v3(c.x - .45f * t, yb + .04f, c.z), PT_WHITE);
                b.tri(v3(c.x + .3f * t, yb - .12f, c.z), v3(c.x + .55f * t, yb, c.z), v3(c.x + .3f * t, yb + .12f, c.z), PT_WHITE);
            });
            break;
        default: // red, SLOW
            part(v3(w.x, y + 1.5f, w.z), 3, [&](LifeB& b) {
                signBoard(b, W, w.x, w.z, 0.f, 1.8f, .7f, 1.2f, (int)PT_RED, (int)PT_WHITE, w.text.c_str());
            });
        }
    }
}

// ---------------------------------------------------------------- what marks the way: poles, name boards, flags, avalanche boards
enum { ST_MARKER, ST_NAME, ST_FEATHER, ST_NATION, ST_AVALANCHE, ST_N };
struct Stand {
    V3 p;
    int kind = 0;
    int col = 0;      // a marker's colour; a feather's design
    float toward = 1; // a name board's arrow, +1 toward +x
    int grade = 0;    // of a marker's run: easy ones give way
    std::string text;
};
static std::string boardText(const std::string& n) { // the letters we have: capitals, digits and the spaces between
    std::string s;
    for (char c : n)
        if (std::isalnum((unsigned char)c) || c == ' ')
            s += (char)std::toupper((unsigned char)c);
    return s;
}
static std::vector<Stand> planStands(const World& W) {
    std::vector<Stand> out;
    if (!CO.open)
        return out;
    const Open& O = W.open;
    const std::vector<WarnSpot> warned = planWarnings(W);
    auto clearOf = [&](float x, float z, float d) {
        for (auto& w : warned)
            if (std::hypot(w.x - x, w.z - z) < 3)
                return false;
        for (auto& s : out)
            if (std::hypot(s.p.x - x, s.p.z - z) < d)
                return false;
        return true;
    };
    auto add = [&](float x, float z, int kind, int col, float toward = 1, const std::string& text = std::string(), int grade = 0) {
        out.push_back({v3(x, W.H(x, z), z), kind, col, toward, grade, text});
    };
    // a board where each run begins, and one for each way where two part
    auto nameBoard = [&](int r, float z, float side) {
        for (int k = 0; k < 6; k++, z += 6) {
            const float x = O.x(r, z) + side * (O.half(r, z) + 2.6f) / std::cos(O.yaw(r, z));
            const std::string name = boardText(O.ways[(size_t)r].name);
            for (auto& q : out)
                if (q.kind == ST_NAME && ((q.text == name && std::fabs(q.p.z - z) < 400) || std::hypot(q.p.x - x, q.p.z - z) < 25))
                    return true;
            if (standClear(W, x - 1.f, z, .4f) && standClear(W, x + 1.f, z, .4f) && clearOf(x, z, 9)) {
                add(x, z, ST_NAME, O.ways[(size_t)r].grade, -side, name);
                return true;
            }
        }
        return false;
    };
    for (int r = 0; r < O.runs; r++) {
        const float z = mx(16.f, O.ways[(size_t)r].z0 + 6);
        if (!nameBoard(r, z, -1))
            nameBoard(r, z, 1);
    }
    for (auto& f : O.forks) {
        if (std::max(f.a, f.b) >= O.runs)
            continue;
        const bool aLeft = O.x(f.a, f.z + 40) < O.x(f.b, f.z + 40);
        for (int k = 0; k < 2; k++) {
            const int way = k ? f.b : f.a;
            float d, half;
            const int r = O.run(O.x(way, f.z + 55), f.z + 55, d, half); // whose snow it is, a little way on
            if (r >= 0)
                nameBoard(r, f.z + 6, (k == 0) == aLeft ? -1.f : 1.f);
        }
    }
    // rows of feather flags: at the finish, the village, and where a rider is set down
    auto feathers = [&](float x, float z, float dz, int n, float along) { // a row of n from (x, z), `along` m out in x for each
        for (int i = 0; i < n; i++) {
            const float px = x + along * (float)i, pz = z + dz * (float)i;
            if (standClear(W, px, pz, .6f) && clearOf(px, pz, 2.5f))
                add(px, pz, ST_FEATHER, i % 4);
        }
    };
    if (!CO.goesOn())
        for (float side : {-1.f, 1.f}) {
            const float z = Z_FINISH - 88;
            feathers(W.xc(z) + side * (W.hw(z) + 2.5f), z, 6, 7, 0);
        }
    std::vector<float> zs;
    for (auto& h : CO.houses)
        zs.push_back(h.z);
    std::sort(zs.begin(), zs.end());
    for (size_t i = 0; i < zs.size(); i++) {
        if (i && zs[i] - zs[i - 1] < 150)
            continue;
        float hx = 0;
        for (auto& h : CO.houses)
            if (h.z == zs[i]) {
                hx = W.xc(h.z) + h.dx;
                break;
            }
        const float z = zs[i] + 20;
        if (O.runs > 0) { // along the edge of the nearest run, on the village's side
            const int r = O.nearest(hx, z);
            const float side = hx < O.x(r, z) ? -1.f : 1.f;
            for (int k = 0; k < 9; k++) {
                const float zk = z + 6.f * (float)k;
                feathers(O.x(r, zk) + side * (O.half(r, zk) + 2.6f) / std::cos(O.yaw(r, zk)), zk, 0, 1, 0);
            }
        } else // the hamlet's lane: a row across its head, either side
            for (float side : {-1.f, 1.f})
                feathers(W.xc(zs[i] - 24) + side * 8.f, zs[i] - 24, 0, 4, side * 3.5f);
    }
    if (O.runs > 0 || CO.dropAts.empty()) { // the top
        for (float side : {-1.f, 1.f})
            feathers(W.xc(14) + side * (W.hw(14) + 4.5f), 14, 0, 4, side * 2.8f);
    }
    for (auto& d : CO.dropAts)
        for (float side : {-1.f, 1.f})
            feathers(d.x + side * 7.f, d.z + 8, 1.5f, 4, side * 3.f);
    // nation flags at the harbour (the finish has its own, Scenery.h)
    for (auto& f : CO.features)
        if (f.name.find("Harbour") != std::string::npos)
            for (float side : {-1.f, 1.f})
                for (int i = 0; i < 6; i++) {
                    const float z = f.z - 50 + 8.f * (float)i, x = W.xc(z) + side * (penOff(W, z) + 4.4f);
                    if (standClear(W, x, z, .6f) && clearOf(x, z, 3))
                        add(x, z, ST_NATION, (i * 2 + (side > 0)) % 12);
                }
    // a long fall's avalanche board at each start and camp
    if (CO.wild() || (O.runs == 0 && !CO.features.empty())) {
        auto aval = [&](float x, float z) {
            for (float side : {-1.f, 1.f})
                for (float o = 5; o <= 17; o += 3)
                    if (standClear(W, x + side * o, z, 1.f) && clearOf(x + side * o, z, 3)) {
                        add(x + side * o, z, ST_AVALANCHE, 0);
                        return;
                    }
        };
        if (CO.dropAts.empty())
            aval(W.xc(22), 22);
        for (auto& d : CO.dropAts)
            aval(d.x, d.z + 14);
    }
    // marker poles down both sides of every run, in its colour
    for (int r = 0; r < O.runs; r++) {
        const Open::Way& w = O.ways[(size_t)r];
        for (float z = mx(24.f, std::ceil(w.z0 / 100) * 100); z <= mn(w.z1, Z_FINISH - 100); z += 100)
            for (float side : {-1.f, 1.f}) {
                const float x = O.x(r, z) + side * (O.half(r, z) + 1.2f) / std::cos(O.yaw(r, z));
                bool netted = false;
                for (auto& n : W.nets)
                    for (auto& q : n.p)
                        netted |= std::hypot(q.x - x, q.z - z) < 2.5f;
                if (!netted && standClear(W, x, z, .15f) && clearOf(x, z, 4))
                    add(x, z, ST_MARKER, w.grade, -side, std::string(), w.grade);
            }
    }
    return out;
}

// netting goes where the engine catches riders (W.nets), and the easy runs' poles join the flags that fall (W.posts)
static void planOpenNets(World& W) {
    W.nets.clear();
    for (auto& n : planNetRuns(W)) {
        World::Net net;
        net.side = n.side;
        net.p = n.p;
        W.nets.push_back(net);
    }
    std::sort(W.nets.begin(), W.nets.end(), [](const World::Net& a, const World::Net& b) { return a.p[0].z < b.p[0].z; });
    W.posts.erase(std::remove_if(W.posts.begin(), W.posts.end(), [](const World::Post& q) { return q.kind == 3; }), W.posts.end());
    for (auto& s : planStands(W))
        if (s.kind == ST_MARKER && s.grade == 0)
            W.posts.push_back({s.p, .08f, 3});
    std::stable_sort(W.posts.begin(), W.posts.end(), [](const World::Post& a, const World::Post& b) { return a.p.z < b.p.z; });
    W.standUp();
}

// what has to bend in the wind or fall when hit goes in with the fixed props (Scenery.h): the flags, and the easy runs' poles
static constexpr int FEATHER_DYE = 32; // nationFlag's plain designs
static void buildOpenFlags(Mesh& m, const World& W) {
    if (!CO.open)
        return;
    auto cloth = [&](int nx, int ny, int code, auto at) { // at(u, v): u along the fly from the hoist, v down
        const uint32_t s = (uint32_t)m.v.size();
        for (int j = 0; j <= ny; j++)
            for (int i = 0; i <= nx; i++) {
                const float u = (float)i / (float)nx, v = (float)j / (float)ny;
                vtx(m, at(u, v), v3(0, 0, -1), M_NATION, (code + .5f) / 255.f, 1, u, v, u);
            }
        for (int j = 0; j < ny; j++)
            for (int i = 0; i < nx; i++) {
                const uint32_t a = s + j * (nx + 1) + i;
                quad4(m, a, a + 1, a + nx + 1, a + nx + 2);
            }
    };
    for (auto& s : planStands(W)) {
        const V3 g = s.p;
        if (s.kind == ST_MARKER && s.grade == 0) { // blue, with an orange cap; it goes down when ridden into
            tube(m, {g - UP * .3f, g + UP * 1.5f}, {.032f, .03f}, 6, M_POLE, 36.5f / 255, 0, 1);
            tube(m, {g + UP * 1.5f, g + UP * 1.8f, g + UP * 1.81f}, {.052f, .048f, .005f}, 7, M_POLE, 40.5f / 255, 0, 1);
        } else if (s.kind == ST_FEATHER) { // a mast that bends over at the top, and the sail along it, rounded above and cut away below
            const float fw = .85f;
            tube(m, {g - UP * .4f, g + UP * 3.4f, g + v3(.2f, 3.86f, 0), g + v3(.55f, 4.0f, 0)}, {.03f, .022f, .016f, .012f}, 5, M_POLE, 0, 0, 1);
            cloth(8, 14, FEATHER_DYE + s.col, [&](float u, float v) {
                const float y = 3.93f - 2.93f * v, wide = fw * mn(1.f, .55f + 2.2f * v) * (1 - .55f * ss(.6f, 1.f, v));
                const float lean = .45f * (1 - ss(0.f, .2f, v)) * (1 - u); // the hoist follows the bend of the mast
                return g + v3(.03f + lean + wide * u, y - .25f * (1 - ss(0.f, .25f, v)) * u * u, 0);
            });
        } else if (s.kind == ST_NATION) {
            const V3 head = g + UP * 6.f;
            tube(m, {g - UP * .5f, head}, {.055f, .032f}, 7, M_POLE, 0, 0, 1);
            cloth(14, 6, s.col, [&](float u, float v) { return head + v3(.04f + 1.7f * u, -.05f - 1.13f * v - .16f * u * u, 0); });
        }
    }
}

// the static half of it, in chunks culled by distance
static void dressPart(Life& L, V3 c, float rad, float far_, const std::function<void(LifeB&)>& f) {
    Mesh& m = L.mesh[LM_STATIC];
    const size_t from = m.i.size();
    LifeB b{m, M_PAINT};
    f(b);
    if (m.i.size() > from)
        L.chunks.push_back({(uint32_t)from, (uint32_t)(m.i.size() - from), c, rad, far_});
}

// rope at 1.2 m on posts, a cross at every other post, and a board 1.5 m in front of the middle on the easy side
static void dressClosures(const World& W, Life& L) {
    for (auto& s : planClosures(W)) {
        const std::vector<V3>& p = s.p;
        const V3 mid = p[p.size() / 2];
        const float rad = std::hypot(p.back().x - p.front().x, p.back().z - p.front().z) * .5f + 10;
        dressPart(L, mid + UP, rad, 550, [&](LifeB& b) {
            for (size_t i = 0; i < p.size(); i++) {
                const V3 q = p[i];
                b.rod(q - UP * .3f, q + UP * 1.3f, .045f, .04f, 6, PT_BROWN);
                b.box(q + UP * 1.32f, v3(.055f, 0, 0), v3(0, .02f, 0), v3(0, 0, .055f), PT_PLOUGH);
                if (i % 2 && i + 1 != p.size())
                    continue;
                const V3 nb = i + 1 < p.size() ? p[i + 1] : q, pv = i > 0 ? p[i - 1] : q;
                const V3 d = norm(v3(nb.x - pv.x, 0, nb.z - pv.z) + v3(1e-4f, 0, 0));
                auto ground = [&](float k) {
                    const V3 g = q + d * k;
                    return v3(g.x, W.H(g.x, g.z), g.z);
                };
                for (int s2 = -1; s2 <= 1; s2 += 2) { // each pole: from its foot through the crossing to the far side
                    const V3 foot = ground(CROSS_A * (float)s2), top = ground(-CROSS_A * (float)s2) + UP * (2 * CROSS_H);
                    V3 prev = foot;
                    for (int k = 1; k <= 7; k++) { // striped orange and black
                        const V3 cur = foot + (top - foot) * ((float)k / 7.f);
                        b.rod(prev, cur, .045f, .045f, 5, (k & 1) ? (int)PT_ORANGE : (int)PT_BLACK);
                        prev = cur;
                    }
                }
            }
            for (size_t i = 0; i + 1 < p.size(); i++) { // the rope, sagging between posts, with scraps of orange hung along it
                const V3 a = p[i] + UP * 1.2f, e = p[i + 1] + UP * 1.2f, sag = (a + e) * .5f - UP * .1f;
                b.body({a, sag, e}, {.016f, .014f, .016f}, 4, PT_BLACK);
                const V3 way = norm(e - a);
                const float n = std::max(2.f, std::floor(len(e - a) / 1.3f));
                for (float k = 0; k < n; k++) {
                    const float u = (k + .5f) / n;
                    const V3 q = a + (e - a) * u - UP * (.2f * 4 * u * (1 - u) * .5f);
                    const V3 t0 = q - way * .14f, t1 = q + way * .14f, t2 = q - UP * .3f;
                    b.tri(t0, t1, t2, PT_ORANGE);
                }
            }
        });
        // the board says why, and looks at the easy ground; along the rope if the middle is taken
        const V3 n = norm(v3(s.easy.x, 0, s.easy.z));
        const V3 at = mid + n * 1.5f;
        dressPart(L, at + UP * 1.5f, 3, 450, [&](LifeB& b) {
            const V3 c = standBoard(b, W, at.x, at.z, n, 1.7f, .75f, 1.0f, PT_RED);
            boardWords(b, c + UP * .1f, n, 1.7f, .75f, "CLIFF", PT_WHITE);
            boardWords(b, c - UP * .24f, n, 1.1f, .4f, "DANGER", PT_YELLOW);
        });
    }
}

static int gradePaint(int grade) { return grade == 0 ? (int)PT_BLUE : grade == 1 ? (int)PT_RED : grade == 2 ? (int)PT_BLACK : (int)PT_ORANGE; } // as the map and the screen have them (UI::gradeCol)
static void dressFlags(const World& W, Life& L) {
    const V3 up = v3(0, 0, -1); // toward a rider coming down
    for (auto& s : planStands(W)) {
        const V3 g = s.p;
        if (s.kind == ST_MARKER && s.grade != 0) {
            dressPart(L, g + UP, 1.2f, 300, [&](LifeB& b) {
                b.rod(g - UP * .3f, g + UP * 1.5f, .032f, .03f, 6, gradePaint(s.col));
                b.rod(g + UP * 1.5f, g + UP * 1.8f, .052f, .048f, 7, PT_ORANGE);
                b.rod(g + UP * 1.8f, g + UP * 1.81f, .048f, .005f, 7, PT_ORANGE);
            });
        } else if (s.kind == ST_NAME) { // planks, the name, a bar in the run's colour and an arrow toward the run
            dressPart(L, g + UP * 1.5f, 3, 400, [&](LifeB& b) {
                const float w = mx(1.9f, .14f * (float)s.text.size() + .4f);
                const V3 c = standBoard(b, W, g.x, g.z, up, w, .85f, 1.05f, PT_BROWN, PT_DARKFUR);
                const V3 right = v3(1, 0, 0);
                for (float y : {-.14f, .14f}) // the joins between the planks
                    b.box(c + UP * y - up * .004f, right * (w * .5f), UP * .006f, up * .004f, PT_DARKFUR);
                lettering(b, c + UP * .17f + up * .006f, right, mn(.07f, w * .88f / (float)(s.text.size() * 4 - 1)), s.text.c_str(), PT_CREAM);
                const float t = s.toward, y = c.y - .22f;
                const V3 a = v3(c.x, y, c.z - .008f);
                b.box(a - right * (.1f * t), right * .38f, UP * .045f, up * .004f, gradePaint(s.col));
                b.tri(a + right * (.28f * t) + UP * .13f, a + right * (.55f * t), a + right * (.28f * t) - UP * .13f, gradePaint(s.col));
            });
        } else if (s.kind == ST_AVALANCHE) { // blue, with the yellow triangle
            dressPart(L, g + UP * 1.6f, 3, 400, [&](LifeB& b) {
                const V3 c = standBoard(b, W, g.x, g.z, up, 1.3f, 1.35f, .8f, PT_BLUE);
                auto q = [&](float x, float y, float out = .006f) { return c + v3(x, y, -out); };
                b.tri(q(-.45f, -.25f), q(0, .56f), q(.45f, -.25f), PT_YELLOW);
                b.box(q(0, .14f, .012f), v3(.045f, 0, 0), v3(0, .16f, 0), v3(0, 0, .004f), PT_BLACK);
                b.box(q(0, -.13f, .012f), v3(.045f, 0, 0), v3(0, .045f, 0), v3(0, 0, .004f), PT_BLACK);
                lettering(b, q(0, -.47f), v3(1, 0, 0), .032f, "AVALANCHE", PT_YELLOW);
            });
        }
    }
}

// the ground all of it takes, point by point every half metre or less, for people and machines to keep off
static std::vector<V3> signGround(const World& W) {
    std::vector<V3> out;
    auto span = [&](V3 a, V3 b) {
        const int n = 1 + (int)(std::hypot(b.x - a.x, b.z - a.z) / .5f);
        for (int i = 0; i <= n; i++) {
            const V3 p = a + (b - a) * ((float)i / (float)n);
            out.push_back(v3(p.x, W.H(p.x, p.z), p.z));
        }
    };
    auto across = [&](float x, float z, float half) { span(v3(x - half, 0, z), v3(x + half, 0, z)); };
    for (auto& s : planClosures(W)) {
        for (size_t i = 0; i + 1 < s.p.size(); i++)
            span(s.p[i], s.p[i + 1]);
        for (const V3& q : {s.p.front(), s.p.back()}) // the end crosses
            across(q.x, q.z, CROSS_A);
        const V3 n = norm(v3(s.easy.x, 0, s.easy.z)), at = s.p[s.p.size() / 2] + n * 1.5f, r = v3(-n.z, 0, n.x) * .85f;
        span(at - r, at + r);
    }
    for (auto& n : W.nets)
        for (size_t i = 0; i + 1 < n.p.size(); i++)
            span(n.p[i], n.p[i + 1]);
    for (auto& w : planWarnings(W))
        across(w.x, w.z, w.kind == 0 ? .65f : w.kind == 1 ? .5f * mx(2.2f, .34f * (float)w.text.size()) : 1.f);
    for (auto& s : planStands(W)) {
        if (s.kind == ST_NAME)
            across(s.p.x, s.p.z, .5f * mx(1.9f, .14f * (float)s.text.size() + .4f));
        else if (s.kind == ST_AVALANCHE)
            across(s.p.x, s.p.z, .65f);
        else if (s.kind == ST_FEATHER)
            span(s.p, s.p + v3(.85f, 0, 0));
        else
            out.push_back(s.p);
    }
    std::sort(out.begin(), out.end(), [](const V3& a, const V3& b) { return a.z < b.z; });
    return out;
}

// Downhill · A highlight is a short, immutable section of the actual 120 Hz ride.
// The live simulation, score and controller never run backwards.
#pragma once
#include <deque>
#include <memory>
#ifdef _WIN32
#include "../windows/Renderer.h"
#else
#include "Renderer.h"
#endif

#include "Soundscape.h"

namespace replay {
constexpr int hz = 120;
static_assert(Sim::DT == 1.f / hz);
struct Sample {
    Body body;
    F4 snow;
    EmState emitter;
    StampU stamp{};
    double time, emTime, count;
    int next;
    float glow, impact;
    bool air, cut, unsafe;
    Pulse pulse; // for the sound of the film
    int rail;    // what is under the board, as SnowAudio::rail takes it
    float turning, grab;
};
struct Clip {
    std::vector<Sample> frames;
    std::vector<float> screenTime;
    int start = 0, take = 0, land = 0, points = 0;
    float rank = 0;
    std::string title;
    bool jump() const { return land > take; }
    float duration() const { return screenTime.back(); }
    const Body& at(int i) const { return frames[std::clamp(i, 0, int(frames.size()) - 1)].body; }
    void retime() {
        // Integrate the inverse rate at simulation frequency. The edit slows through
        // the apex and again at first contact, without a discontinuity in velocity.
        screenTime.assign(frames.size(), 0);
        for (int i = start + 1; i < int(frames.size()); ++i) {
            float t = (i - land - .5f) / hz, pop = (i - take - .5f) / hz;
            float air = jump() ? ss(-.42f, .25f, pop) * (1 - ss(-.45f, .05f, t)) : 0;
            float hit = ss(-.56f, -.10f, t) * (1 - ss(.27f, .94f, t));
            float slow = mx(.50f * air, (jump() ? .64f : .52f) * hit);
            screenTime[i] = screenTime[i - 1] + Sim::DT / (1 - slow);
        }
    }
};

struct Recorder {
    // Retain a short rolling window plus one winning cut, even during very long runs.
    std::deque<Sample> ring;
    std::shared_ptr<const Clip> best;
    int respawns = 0;
    long lastPoints = 0;
    std::deque<int> gains;
    Pulse raw;
    void reset() { *this = Recorder(); }
    void record(const Sim& s, size_t previousStamps) {
        if (respawns != s.respawns) {
            respawns = s.respawns;
            ring.clear();
            gains.clear();
        }
        Sample a{};
        a.body = s.cur;
        a.snow = s.snow;
        a.time = s.time;
        a.emTime = s.emT;
        a.count = s.cumT;
        if (!s.em.empty())
            a.emitter = s.em.back();
        a.next = s.nextGate;
        a.glow = s.gateGlow;
        a.air = s.air;
        a.unsafe = s.tumbleT > 0 || s.fade > .1f;
        a.impact = s.pulse.landing;
        a.pulse = Soundscape::fresh(s.pulse, raw); // the live flags stand for a whole frame: keep each once
        raw = s.pulse;
        a.rail = railSound(s);
        a.turning = s.air ? std::fabs(s.spinRate) + std::fabs(s.flipRate) : 0;
        a.grab = s.air ? s.cur.grab : 0;
        a.cut = s.stamps.size() > previousStamps;
        if (a.cut)
            a.stamp = s.stamps.back();
        ring.push_back(a);
        gains.push_back(int(s.trickScore - lastPoints));
        lastPoints = s.trickScore;
        if (ring.size() > 12 * hz) {
            ring.pop_front();
            gains.pop_front();
        }
        constexpr int runout = 216;
        const int land = int(ring.size()) - 1 - runout;
        if (land < hz || ring[land].air || ring[land].unsafe || ring[land].body.speed < 4)
            return;
        int take = land;
        while (take > 0 && ring[take - 1].air)
            --take;
        bool jump = land - take > hz / 3;
        if (!jump) {
            // A grounded rider can still earn a carve film.
            if ((best && best->jump()) || (int)std::round(ring[land].time * hz) % 24 || land < 3 * hz)
                return;
            take = land;
        }
        if (take < hz)
            return;
        int points = gains[land];
        float rank = jump ? 100.f + points + (land - take) * .025f
                          : std::fabs(ring[land].body.lean) * 10 + ring[land].body.speed * .10f;
        if (best && best->rank >= rank)
            return;
        int first = std::max(0, take - (jump ? 264 : 324));
        for (int i = first; i <= land + runout; ++i) {
            if (!ring[i].unsafe)
                continue;
            if (i >= take - hz)
                return;
            first = i + 1;
        }
        int pre = std::max(0, first - 3 * hz);
        auto film = std::make_shared<Clip>();
        film->frames.assign(ring.begin() + pre, ring.end());
        film->start = first - pre;
        film->take = take - pre;
        film->land = land - pre;
        film->rank = rank;
        film->points = points;
        film->title = jump ? "Touchdown" : "Carve";
        if (jump && points > 0 && points == s.bestTrick && !s.bestName.empty())
            film->title = s.bestName;
        film->retime();
        best = std::move(film);
    }
    void restoreTracks(Sim& s) const {
        s.trailReset = true;
        s.stamps.clear();
        for (size_t i = ring.size() > 3 * hz ? ring.size() - 3 * hz : 0; i < ring.size(); i++)
            if (ring[i].cut)
                s.stamps.push_back(ring[i].stamp);
    }
};

// Compute the camera from the recorded line, including a little look-ahead.
// Positions are smoothed in source time so the path also holds up in slow motion.
struct Director {
    float side = 1;
    static V3 smooth(const Clip& film, float f) {
        V3 c = {};
        for (int i = -3; i <= 3; i++) {
            float k = f + i * 4;
            int j = int(std::floor(k));
            c = c + mixv(film.at(j).p, film.at(j + 1).p, k - j) * float(4 - std::abs(i));
        }
        return c * (1.f / 16);
    }
    static float clearSight(const World& w, V3 eye, V3 aim) {
        V3 d = aim - eye;
        float safe = 1;
        float d2 = mx(.01f, d.x * d.x + d.z * d.z);
        int lo = std::max(0, int((mn(eye.z, aim.z) + 60) / 8) - 1);
        int hi = std::min(int(w.bins.size()) - 1, int((mx(eye.z, aim.z) + 60) / 8) + 1);
        for (int k = lo; k <= hi; k++)
            for (int idx : w.bins[k]) {
                auto& o = w.obst[idx];
                float t = sat(((o.x - eye.x) * d.x + (o.z - eye.z) * d.z) / d2);
                V3 p = eye + d * t;
                if (p.y > o.y + o.h + .4f)
                    continue;
                float room = std::hypot(p.x - o.x, p.z - o.z) - (o.kind ? o.r + .28f : mx(1.2f, 2.15f * o.r));
                safe = mn(safe, ss(-.6f, .4f, room));
            }
        return safe;
    }
    int shot(const Clip& c, float f) const {
        if (f < c.take - (c.jump() ? 34 : 160))
            return 0;
        if (c.jump() && f < c.land - 27)
            return 1;
        if (f < c.land + 69)
            return 2;
        return 3;
    }
    Cam camera(const World& w, const Clip& c, float f, float aspect) const {
        const float t = (f - c.land) / hz;
        V3 p = smooth(c, f), v = smooth(c, f + 34) - smooth(c, f - 34);
        float y = std::atan2(v.x, mx(1.f, v.z));
        V3 R = rightOf(y) * side, H = headOf(y);
        float slope = std::clamp(v.y / mx(2.f, std::hypot(v.x, v.z)), -.76f, .20f);
        float aimH = .80f, th = .8f, bank = 0;
        V3 eye;
        int which = shot(c, f);
        if (which == 0) {
            float u = ss(0, 1, (f - c.start) / mx(1, c.take - c.start));
            float back = lrp(6.1f, 3.65f, u);
            eye = p - H * back + R * lrp(1.9f, 1.18f, u) + UP * (lrp(1.35f, .64f, u) - back * slope);
            th = .72f;
            bank = -.045f * side;
        } else if (which == 1) {
            float u = ss(0, 1, (f - c.take + 34) / mx(1, c.land - c.take + 7));
            // A parallel tracking pass. Hang back as the board comes around.
            float back = lrp(1.2f, 5.3f, u);
            eye =
                p + R * lrp(7.2f, 6.2f, u) - H * back + UP * (.95f + back * slope * (-.38f) - 1.64f * std::sin(u * PI));
            th = .42f;
            aimH = .83f;
        } else if (which == 2) {
            float u = ss(-.22f, .6f, t);
            // Lead the board into the landing so that the powder fans up behind
            // the rider. Let the board pass the camera as the plume settles.
            float back = lrp(-1.65f, 1.05f, u);
            eye = p + R * lrp(3.65f, 3.25f, u) - H * back + UP * (.90f - back * mn(slope, 0));
            th = .67f;
            aimH = .69f;
            bank = side * .025f;
        } else {
            float u = ss(.38f, 2.25f, t);
            eye = p - H * lrp(5.2f, 10.5f, u) + R * lrp(1.6f, .8f, u) + UP * lrp(3.95f, 10.f, u);
            th = .66f;
            aimH = 1.f + u;
        }
        V3 target = p + UP * aimH;
        // Clear a convex lip on the approach, not just the snow at the lens.
        for (float a : {0.f, .24f, .48f, .7f}) {
            V3 q = mixv(eye, target, a);
            eye.y += mx(0, (w.H(q.x, q.z) + .38f - q.y) / (1 - a));
        }
        V3 d = target - eye;
        float ratio = std::clamp(aspect, .48f, 2.8f);
        float field = th * mx(.59f, ratio / (16.f / 9));
        return CamRig::make(eye, std::atan2(d.x, d.z), std::atan2(d.y, std::hypot(d.x, d.z)), bank, field);
    }
    void choose(const World& w, const Clip& c) {
        // Choose the less obstructed side once. Never jump the axis mid-shot.
        float high = -1, chosen = 1;
        for (float sign : {1.f, -1.f}) {
            side = sign;
            float q = 0;
            for (int i = c.start; i < (int)c.frames.size(); i += 7) {
                Cam cam = camera(w, c, float(i), 16.f / 9);
                q += clearSight(w, cam.p, c.at(i).p + UP * .78f);
            }
            if (q > high) {
                chosen = side;
                high = q;
            }
        }
        side = chosen;
    }
};

struct Player {
    std::shared_ptr<const Clip> clip;
    Director director;
    Sim scene;
    int play = PLAY_SCORE; // which gates stand on the hill
    Body body{};
    Pulse pulse;
    Soundscape scape;
    int rail = 0;
    float turning = 0, grab = 0;
    float elapsed = 0, frame = 0;
    double simTime = 0;
    int tick = -1;
    void begin(World* w, std::shared_ptr<const Clip> film) {
        clip = std::move(film);
        director.choose(*w, *clip);
        scene = Sim();
        scene.W = w;
        scene.phase = RIDE;
        scene.play = play;
        scene.em.reserve(clip->frames.size());
        scene.cum.reserve(clip->frames.size());
        tick = -1;
        elapsed = 0;
        scape = Soundscape();
        seek(0);
    }
    void seek(float seconds) {
        elapsed = std::clamp(seconds, 0.f, clip->duration());
        const auto& time = clip->screenTime;
        int i = std::clamp(int(std::upper_bound(time.begin() + clip->start, time.end(), elapsed) - time.begin()),
                           clip->start + 1, int(time.size()) - 1);
        float mix = sat((elapsed - time[i - 1]) / (time[i] - time[i - 1]));
        frame = i - 1 + mix;
        if (i < tick) {
            tick = -1;
            scene.stamps.clear();
            scene.trailReset = true;
            scene.em.clear();
            scene.cum.clear();
        }
        pulse = Pulse();
        while (tick < i) {
            const Sample& sample = clip->frames[++tick];
            scene.em.push_back(sample.emitter);
            scene.cum.push_back(sample.count);
            if (sample.cut)
                scene.stamps.push_back(sample.stamp);
            if (tick > clip->start) {
                pulse.landing = mx(pulse.landing, sample.impact);
                Soundscape::merge(pulse, sample.pulse);
            }
        }
        const Sample& a = clip->frames[i - 1];
        const Sample& b = clip->frames[i];
        scene.time = b.time;
        scene.emT = b.emTime;
        scene.nextGate = b.next;
        scene.gateGlow = b.glow;
        scene.air = b.air;
        scene.snow = b.snow;
        rail = b.rail;
        turning = b.turning;
        grab = b.grab;
        body = blend(a.body, b.body, mix);
        // Sim wraps rotations on contact. Interpolate each interval on its shortest arc.
        body.spin = a.body.spin + mix * wrapA(b.body.spin - a.body.spin);
        body.flip = a.body.flip + mix * wrapA(b.body.flip - a.body.flip);
        body.yaw = a.body.yaw + mix * wrapA(b.body.yaw - a.body.yaw);
        simTime = b.time - (1 - mix) * Sim::DT;
    }
    Cam camera(float aspect) const { return director.camera(*scene.W, *clip, frame, aspect); }
    float fade() const { return ss(0, .20f, elapsed) * ss(0, .32f, clip->duration() - elapsed); }
#ifdef _WIN32
    void draw(Renderer& r, MTLCommandBuffer cb, MTLTexture target, const UIBatch& ui) {
#else
    void draw(Renderer& r, id<MTLCommandBuffer> cb, id<MTLTexture> target, const UIBatch& ui) {
#endif
        r.frame(cb, target, scene, body, camera(float(target.width) / target.height), simTime, simTime, fade(), ui);
    }
};
} // namespace replay

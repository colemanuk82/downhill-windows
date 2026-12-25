// What the mountain around the rider sends to the sound, shared by the live game and by replays and their films.
// Include after the world: it needs World, Sim, Life and SnowAudio.
#pragma once

static int railSound(const Sim& s) { // 0 none, 1 steel, 2 wood or a deck, 3 a big pipe
    if (s.grind < 0)
        return 0;
    const int type = s.W->rails[(size_t)s.grind].type;
    return type == RAIL_STEEL ? 1 : type == RAIL_PIPE ? 3 : 2;
}

// How loud something this far off is, 0..1: it dies away by far metres.
static float soundLevel(const LifeSound& q, float far) {
    const float k = sat(1 - q.dist / far);
    return k * k;
}

struct Soundscape {
    float lastZ = 1e9f;
    bool wasGrab = false;
    Pulse was; // one cue for one event, though a slow film shows the same tick twice

    static Pulse fresh(Pulse p, const Pulse& before) {
        p.hit &= !before.hit;
        p.gate &= !before.gate;
        p.finish &= !before.finish;
        p.miss &= !before.miss;
        p.back &= !before.back;
        if (before.trick)
            p.trick = 0;
        if (before.brush != 0)
            p.brush = 0;
        return p;
    }
    static void merge(Pulse& into, const Pulse& p) {
        into.hit |= p.hit;
        into.gate |= p.gate;
        into.finish |= p.finish;
        into.miss |= p.miss;
        into.back |= p.back;
        if (p.hit)
            into.knock = p.knock;
        if (p.trick)
            into.trick = p.trick;
        if (p.brush != 0)
            into.brush = p.brush;
    }
    // Once a frame, before SnowAudio::update. rider and speed are the body's; eye and right the camera's.
    void frame(SnowAudio& audio, const World& W, V3 eye, V3 right, V3 rider, float speed, const Pulse& p, float turning, float grab, bool crowdOn) {
        if (p.hit)
            audio.knock(p.knock);
        if (p.trick && !was.trick)
            audio.trick(p.trick);
        if (p.brush != 0 && was.brush == 0)
            audio.nearMiss(p.brush);
        if (p.miss && !was.miss)
            audio.miss();
        if (p.back && !was.back)
            audio.backOnLine();
        was = p;
        audio.spin(turning / 8);
        if (grab > .35f && !wasGrab)
            audio.grab();
        wasGrab = grab > (wasGrab ? .15f : .35f);
        trees(audio, W, rider, right, speed);
        audio.cavern(W.inCave(eye));

        // The crowd round the finish, and the people standing about an open mountain's village or trap: whichever is nearest.
        float near_ = 0, pan = 0, dist = 1e9f, people = 0;
        const auto spot = [&](V3 c, float n) {
            const V3 d = c - eye;
            const float L = len(d);
            if (L < dist)
                dist = L, pan = dot(d, right) / mx(1.f, L), people = n;
        };
        for (auto& c : W.crowdAt)
            spot(c, (float)W.crowdN);
        for (auto& g : CO.groups)
            spot(v3(g.x, W.H(g.x, g.z) + 1.5f, g.z), (float)g.n);
        near_ = sat(1 - (dist - 12) / 170) * mn(1.f, people / 60.f);
        crowd = crowdOn ? near_ : 0;
        audio.crowd(crowd, pan);
        if (W.life) {
            const LifeSounds& n = W.life->lifeSounds();
            audio.ambience(soundLevel(n.lift, 130), n.lift.pan, soundLevel(n.birds, 110), n.birds.pan, soundLevel(n.heli, 420), n.heli.pan);
            audio.groomer(soundLevel(n.groomer, 170), n.groomer.pan);
            audio.drone(soundLevel(n.drone, 90), n.drone.pan);
            audio.snowmobile(soundLevel(n.snowmobile, 220), n.snowmobile.pan);
            if (n.whistle > .02f && n.whistle != heard.whistle)
                audio.firework(n.whistle, n.whistleSide, true);
            if (n.bang > .02f && n.bang != heard.bang)
                audio.firework(n.bang, n.bangSide, false);
            heard = n; // a still picture holds its frame's sounds: each is played once
        } else {
            audio.ambience(0, 0, 0, 0, 0, 0);
            audio.groomer(0, 0);
            audio.drone(0, 0);
            audio.snowmobile(0, 0);
        }
    }
    LifeSounds heard;
    float crowd = 0; // how near the last frame found them
    // Each tree drawn level with the rider since the last frame.
    void trees(SnowAudio& audio, const World& W, V3 rider, V3 right, float speed) {
        const float from = lastZ;
        lastZ = rider.z;
        if (speed < 6 || rider.z <= from || rider.z - from > 6 || W.bins.empty())
            return;
        const int last = (int)W.bins.size() - 1;
        const int lo = std::clamp((int)((from + 60) / 8), 0, last), hi = std::clamp((int)((rider.z + 60) / 8), 0, last);
        float loud = 0, side = 0;
        for (int k = lo; k <= hi; k++)
            for (int i : W.bins[(size_t)k]) {
                const auto& o = W.obst[(size_t)i];
                if (o.kind || o.z <= from || o.z > rider.z)
                    continue;
                const float off = (o.x - rider.x) * right.x + (o.z - rider.z) * right.z;
                const float amount = sat(1 - (std::fabs(off) - o.r) / 7.f) * sat((speed - 4) / 22);
                if (amount > loud)
                    loud = amount, side = off < 0 ? -1.f : 1.f;
            }
        if (loud > .03f)
            audio.tree(loud, side);
    }
};

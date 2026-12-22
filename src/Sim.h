// DOWNHILL - the ride: fixed-step, deterministic, no graphics. 120 Hz.
#pragma once
#include "World.h"

struct Input {
    float steer = 0;
    float up = 0, brake = 0; // trigger pressure, digital inputs use 0 or 1
    bool jump = false;
    float flip = 0;
}; // flip: -1 back, +1 front; only a fresh press counts
struct Pulse {
    float landing = 0;
    bool hit = false, gate = false, finish = false;
};
struct Callout {
    std::string a, b;
    float t = 9;
    int tone = 0;
}; // tone 0 plain, 1 good, 2 bad
enum Phase { READY, RIDE, DONE };

// everything the picture needs, laid out as floats so two instants can be blended
struct Body {
    V3 p, v, n;
    float yaw, spin, drift, lean, ant, stance, grab, trick, land, pop, tuck, brake, tumble, cork, air, load, height,
        speed;
    float flip, whip, ftuck, sink,
        flex; // somersault angle, how hard it is turning (signed), knees to chest, depth in the powder, legs working over bumps
};
static Body blend(const Body& a, const Body& b, float t) {
    Body o;
    const float *x = (const float*)&a, *y = (const float*)&b;
    float* q = (float*)&o;
    for (size_t i = 0; i < sizeof(Body) / 4; i++)
        q[i] = lrp(x[i], y[i], t);
    o.n = norm(o.n);
    return o;
}

// Board contact is evaluated at the simulation rate. Keep the support height separate
// from the undisturbed surface so sinking into a soft drift never counts as a jump.
struct SnowContact {
    float sink, resistance, grip, braking, release, throwRate, lift;
};

static SnowContact boardSnow(F4 pack, float speed, float edge, float skid, float impact) {
    // A flat running board planes on loose snow. An edge concentrates load onto a
    // smaller patch, cutting through the supported surface. Landing briefly overloads it.
    const float loose = pack.x, ice = pack.y;
    const float support = 1.f / (1.f + speed * speed / 214.f);
    const float pressure = .15f + .27f * support + .17f * edge + .26f * impact;
    float sink = .006f + (.009f + .015f * edge + .012f * impact) * (1 - ice);
    sink += pack.w * pressure;
    sink = mn(.19f, sink);
    // Ploughing losses grow with the cross section of snow displaced by the tail.
    // On hard ice the board runs fast, but a sideways board sheds less speed.
    const float effort = sat(speed / 10) * loose;
    float resistance = effort * (1.8f + 3.8f * skid) * sink + .19f * loose - .12f * ice;
    float grip = 1.f - ice * (.55f - .18f * edge) + .08f * loose;
    float braking = 1.f - .35f * ice + .19f * loose;
    float release = 1.f - .13f * loose * sat(sink / .1f);
    float throwRate = (.57f + .90f * loose + .28f * sat(sink / .14f)) * (1 - .84f * ice);
    return {sink, resistance, grip, braking, release, throwRate, .84f + .32f * loose - .29f * ice};
}

struct Sim {
    static constexpr float DT = 1.f / 120.f;
    World* W = nullptr;
    Phase phase = READY;
    double time = 0;
    float clock = 0, doneT = 0;
    V3 p{}, v{};
    float yaw = 0, dir = 0, spd = 0, vy = 0;
    int forkSide = 0; // -1 freestyle, +1 speed, 0 missed or not reached
    F4 snow{};        // loose, ice, groomed, depth. While airborne this is the snow left on the board.
    SnowContact contact{};
    void readSnow(F4 surface) {
        snow = surface;
        float impact = landA * std::exp(-groundT * groundT * 42.f);
        float skid = std::fabs(std::sin(drift + wrapA(yaw - dir)));
        contact = boardSnow(snow, spd, sat(std::fabs(lean) / .8f), skid, impact);
    }
    float steerS = 0, lean = 0, ant = 0, tuckS = 0, brakeS = 0, load = 0, drift = 0;
    bool air = false, big = false, prevJump = false, popped = false;
    float airT = 0, est = 0, spin = 0, spinRate = 0, grabS = 0, grabT = 0, groundT = 9, landA = 0, popT = 9, ttg = 9,
          height = 0, trickS = 0;
    float tumbleT = 0, invuln = 0, stuckT = 0, fade = 0, offT = 0;
    bool offLine = false;
    int dropAt = -1, bestAt = -1; // which named drop this air, and the best trick, came off
    int sinceGate = 0;            // tricks landed since the last gate made
    int nextGate = 0, streak = 0, gatesHit = 0, crashes = 0, landings = 0, bestTrick = 0, close = 0, respawns = 0;
    long score = 0, trickScore = 0, timeBonus = 0, cleanBonus = 0;
    float maxSpeed = 0, longestAir = 0, gateGlow = 0;
    std::string bestName;
    Callout call;
    Pulse pulse;
    Body prev{}, cur{};
    std::vector<StampU> stamps;
    bool trailReset = true;
    std::vector<uint8_t> passed;
    V3 lastStamp{};
    bool stampOn = false;
    std::vector<EmState> em;
    std::vector<double> cum;
    double cumT = 0, emT = 0;
    // somersaults. flip is the live angle in radians, + forwards, - backwards; it returns to about 0 on touchdown
    static constexpr float FLIP_MAX = 10.5f, FLIP_SETTLE = .24f, FLIP_MIN_AIR = .50f, FLIP_ASK = .60f;
    float flip = 0, flipRate = 0, flipAskT = 9, prevFlip = 0;
    int flipN = 0, flipDir = 0, flipAsk = 0,
        flips = 0; // flipN: turns committed to in this air; flips: turns landed this run
    float flipS = 0, whipS = 0, sinkS = 0, flexX = 0, flexV = 0, vyLast = 0; // picture only

    float mult() const { return 1.f + .5f * (float)std::min(8, streak / 2); }
    void say(const std::string& a, const std::string& b, int tone) {
        call.a = a;
        call.b = b;
        call.t = 0;
        call.tone = tone;
    }
    static std::string commas(long n) {
        char b[32];
        snprintf(b, sizeof b, "%ld", n);
        std::string s = b;
        for (int i = (int)s.size() - 3; i > 0; i -= 3)
            s.insert((size_t)i, ",");
        return s;
    }

    void reset(World* w) {
        std::vector<EmState> e0;
        std::vector<double> c0;
        std::vector<uint8_t> pa;
        std::vector<StampU> st;
        double keep = time;
        *this = Sim();
        W = w;
        time = keep;
        em.swap(e0);
        cum.swap(c0);
        passed.assign(w->obst.size(), 0);
        stamps.swap(st);
        (void)pa;
        p = v3(W->xc(1.5f), 0, 1.5f);
        p.y = W->H(p.x, p.z);
        yaw = dir = W->spineYaw(6);
        trailReset = true;
        readSnow(W->snowAt(p.x, p.z));
        sinkS = contact.sink;
        pose(DT);
        prev = cur;
        emT = time;
    }
    void start() {
        if (phase != READY)
            return;
        phase = RIDE;
        spd = 3.0f;
        vy = 0;
        clock = 0;
    }

    // ------------------------------------------------ moves
    // run-out braking, on snow or in flight: firm enough to stop short of Z_END from any speed, easing off at the end
    float settle(float s) const {
        return sat(doneT / .4f) * mx(s * s / (2 * mx(12.f, Z_END - 28 - p.z)), lrp(1.f, 4.f, sat(s / 4)));
    }
    float estimate(V3 a, V3 q) const {
        for (float t = .05f; t < 6; t += .05f) {
            q.y -= GRAV * .05f;
            a = a + q * .05f;
            if (a.y < W->H(a.x, a.z))
                return t;
        }
        return 6;
    }
    static std::string trickName(float turned, int halves, int turns, bool front, bool grab) {
        std::string n;
        if (turns) {
            n = turns > 2 ? "Triple " : turns > 1 ? "Double " : "";
            n += front ? "frontflip" : "backflip";
            if (turns == 1)
                n[0] = front ? 'F' : 'B';
            if (halves)
                n += " " + std::to_string(halves * 180);
        } else if (halves)
            n = (turned < 0 ? "Frontside " : "Backside ") + std::to_string(halves * 180);
        if (grab)
            n += n.empty() ? "Melon grab" : " melon";
        return n;
    }
    float flipNeed(int n) const {
        return (2 * PI * n - flip * flipDir) / FLIP_MAX + FLIP_SETTLE;
    } // seconds to bring n turns round to the feet
    void dropFlip() {
        float w = wrapA(flip);
        prev.flip += w - flip;
        cur.flip += w - flip;
        flip = w;
        flipRate = 0;
        flipN = flipAsk = 0;
    } // whole turns are forgotten; what is left eases out
    // a fresh tap. The first needs air to turn in; another is taken once the last is well round, even when there is not quite time for it
    bool startFlip(int d) {
        if (phase != RIDE || !air || !big || tumbleT > 0)
            return false;
        float left = est - airT;
        if (!flipN) {
            if (left < FLIP_MIN_AIR)
                return false;
            flipDir = d;
            flipN = 1;
            return true;
        }
        if (d != flipDir || flipN >= 3 || flip * flipDir - 2 * PI * (flipN - 1) < 2.2f ||
            left < flipNeed(flipN + 1) * .62f)
            return false;
        flipN++;
        return true;
    }
    void flipStep(const Input& in, float dt) {
        if (flipAsk && flipAskT < FLIP_ASK && popped && !flipN && startFlip(flipAsk))
            flipAsk = 0; // asked for while loading the pop
        if (!flipN)
            return;
        const float left = est - airT;
        const bool held = in.flip * flipDir > .5f;
        if (held && flipN < 3 && flip * flipDir - 2 * PI * (flipN - 1) > 4.2f && left > flipNeed(flipN + 1))
            flipN++; // held on: round again, but only where it fits
        const float rem = 2 * PI * flipN - flip * flipDir;
        float w = mx(held ? 8.4f : 4.6f, rem / mx(.06f, left - FLIP_SETTLE));
        w = mn(mn(w, FLIP_MAX), rem * 7); // big air turns slow and long; opening up brakes it
        float r = flipRate * flipDir;
        r += mx(-120 * dt, mn(42 * dt, w - r));
        flipRate = r * flipDir;
        flip += flipRate * dt;
    }
    void takeoff(float hs, float up) {
        if (tumbleT <= 0) {
            prev.flip -= cur.flip;
            cur.flip = 0;
            flip = 0;
        }
        flipRate = 0;
        flipN = 0;
        air = true;
        airT = 0;
        v = v3(std::sin(dir) * hs, up, std::cos(dir) * hs);
        spin = 0;
        prev.spin -= cur.spin;
        cur.spin = 0;
        spinRate = 0;
        grabT = 0;
        popped = false;
        stampOn = false;
        est = estimate(p, v);
        big = est > .55f;
        if (est > .3f)
            popT = 0;
        dropAt = -1;
        for (int i = 0; i < NDROP; i++)
            if (p.z > DROPS[i].z - 14 && p.z < DROPS[i].z + 12)
                dropAt = i;
    }
    void crash(const char* why) {
        if (tumbleT > 0 || phase != RIDE)
            return;
        dropFlip();
        tumbleT = 1.35f;
        streak = 0;
        crashes++;
        pulse.hit = true;
        spd *= .38f;
        v.x *= .38f;
        v.z *= .38f;
        v.y = mn(v.y, 1);
        prev.spin -= cur.spin;
        cur.spin = 0;
        spin = 0;
        spinRate = 0;
        big = false;
        grabS = 0;
        load = 0;
        say(why, "Streak lost", 2);
    }
    void respawn() {
        float z = mn(p.z + 4, Z_FINISH - 20);
        p = v3(W->lineX(z), 0, z);
        p.y = W->H(p.x, p.z);
        dir = yaw = W->spineYaw(z);
        spd = 8;
        // A rescue starts on the local tangent. Reusing vertical velocity or a stale
        // edge from the previous line causes an immediate hop or a sideways plume.
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        V3 forward = headOf(dir);
        v = norm(forward + UP * (gx * forward.x + gz * forward.z)) * spd;
        vyLast = vy = v.y;
        air = big = popped = false;
        airT = height = load = grabS = grabT = 0;
        groundT = popT = ttg = 9;
        spin = spinRate = 0;
        flip = flipRate = flipS = whipS = 0;
        flipN = flipAsk = 0;
        lean = drift = ant = steerS = brakeS = flexX = flexV = 0;
        tumbleT = 0;
        invuln = 2;
        stuckT = offT = 0;
        streak = 0;
        fade = 1;
        stampOn = false;
        respawns++;
        trailReset = true;
        em.clear();
        cum.clear();
        stamps.clear();
        landA = 0;
        readSnow(W->snowAt(p.x, p.z));
        sinkS = contact.sink;
        while (nextGate < NGATE && W->gates[nextGate].z <= p.z)
            nextGate++; // carried past these: missed, never scored
        pose(DT);
        prev = cur;
        say("Back on line", "", 0);
    }
    void land() {
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        V3 n = norm(v3(-gx, 1, -gz));
        float vg = gx * v.x + gz * v.z, imp = mx(0, (vg - v.y) * n.y), str = sat((imp - 1.2f) / 9.5f),
              hs = std::hypot(v.x, v.z);
        V3 t = norm(v3(v.x, vg, v.z));
        float s = dot(v, t);
        air = false;
        F4 surface = W->snowAt(p.x, p.z);
        spd = mx(s, hs * .8f) * (1 - (.05f + .035f * surface.x) * str);
        vy = vg;
        groundT = 0;
        lastStamp = p; // the next cut starts at touchdown, with no line drawn through the air
        stampOn = true;
        landA = str;
        readSnow(surface);
        int halves = (int)std::lround(std::fabs(spin) / PI);
        float err = std::fabs(std::fabs(spin) - halves * PI), w = wrapA(spin);
        prev.spin += w - spin;
        cur.spin += w - spin;
        float turned = spin;
        spin = w;
        spinRate = 0;
        const int turns = (int)std::lround(std::fabs(flip) / (2 * PI));
        const bool front = flip > 0;
        const float ferr = std::fabs(wrapA(flip));
        dropFlip();
        if (airT > .25f || str > .15f) {
            pulse.landing = mx(pulse.landing, mx(.08f, str));
            if (phase == RIDE)
                landings++;
        }
        if (phase != RIDE)
            return;
        longestAir = mx(longestAir, airT);
        if (tumbleT > 0 || !big) {
            load = 0;
            return;
        }
        if (ferr > 1.05f) {
            crash("Under-rotated");
            return;
        }
        if (err > 1.12f) {
            crash("Caught an edge");
            return;
        }
        static const int SP[] = {0, 250, 650, 1150, 1800, 2600, 3500, 4500, 5600}, FL[] = {0, 900, 2600, 5200};
        int pts = SP[std::min(8, halves)] + FL[std::min(3, turns)] + (front ? 100 * turns : 0);
        std::string name = trickName(turned, halves, turns, front, grabT > .20f);
        if (turns && halves)
            pts = pts * 5 / 4; // turning on two axes at once
        if (grabT > .20f)
            pts += 180 + (int)(grabT * 340);
        flips += turns;
        if (airT > .75f) {
            pts += (int)(airT * 130);
            if (name.empty())
                name = airT > 1.7f ? "Huge air" : "Clean air";
        }
        if (!pts)
            return;
        bool sketchy = err > .50f || ferr > .42f;
        if (sketchy) {
            pts /= 2;
            spd *= .82f;
        } else if ((halves || turns) && err < .16f && ferr < .14f)
            pts = pts * 23 / 20;
        int worn = std::max(1, sinceGate++); // two tricks per gate pay in full, then 1/2, 1/3...
        pts = std::max(1, (int)std::lround(pts * mult() / (10 * worn))) * 10;
        score += pts;
        trickScore += pts;
        if (pts > bestTrick) {
            bestTrick = pts;
            bestName = name;
            bestAt = dropAt;
        }
        say(name,
            std::string(sketchy    ? "Sketchy  +"
                        : worn > 1 ? "Repeat  +"
                                   : "+") +
                commas(pts),
            sketchy || worn > 1 ? 0 : 1);
    }
    void groundStep(const Input& in, float dt) {
        float gx, gz;
        W->grad(p.x, p.z, .45f, gx, gz);
        float sd = std::sin(dir), cd = std::cos(dir), sl = gx * sd + gz * cd, c = 1 / std::sqrt(1 + sl * sl),
              side = std::fabs(p.x - W->xc(p.z)) - W->hw(p.z);
        readSnow(W->snowAt(p.x, p.z));
        float acc = -GRAV * sl * c - .40f - contact.resistance - lrp(.0072f, .0050f, tuckS) * spd * spd -
                    .7f * lean * lean - brakeS * contact.braking * (6.6f + .05f * spd) -
                    .011f * spd * spd * sat((side - 3) / 10);
        if (phase == RIDE && spd < 7 && !in.brake) {
            // Push harder to get moving after a fall in deep snow.
            float push = tumbleT > 0 ? 0.f : ss(.04f, .14f, contact.sink) * snow.x;
            acc += (lrp(3.0f, 4.2f, in.up) + push) * (1 - spd / 7);
        }
        float slip = wrapA(yaw - dir);
        acc -= std::fabs(std::sin(slip)) * spd * .50f;
        if (tumbleT > 0)
            acc -= 3.0f * mx(0, spd - (6.f - 1.5f * snow.x)); // a fall slides farther on a firm surface
        if (phase == DONE)
            acc = -settle(spd);
        spd = mx(0, spd + acc * dt);
        float rate = lrp(2.5f, 1.30f, sat((spd - 5) / 21)) * lrp(1, .74f, tuckS) * lrp(1, 1.3f, brakeS);
        if (steerS * yaw > 0)
            rate *= 1 - ss(.75f, 1.25f, std::fabs(yaw));
        if (tumbleT > 0)
            rate *= .15f;
        float away = wrapA(yaw - W->spineYaw(p.z + 6));
        if (steerS * away < 0)
            rate *= 1 + .15f * sat(std::fabs(away) * 3); // coming back to the line is a touch quicker than leaving it
        yaw += steerS * rate * dt;
        yaw += wrapA(W->spineYaw(p.z + 6) - yaw) * (1 - std::fabs(steerS)) * .75f * dt;
        const float response = lrp(lrp(9.5f, 6.8f, sat(spd / 26)), 3.0f, brakeS);
        dir += wrapA(yaw - dir) * (1 - std::exp(-response * contact.grip * dt));
        float hs = spd * c, nx = p.x + std::sin(dir) * hs * dt, nz = p.z + std::cos(dir) * hs * dt, ny = W->H(nx, nz),
              vg = (ny - p.y) / dt;
        bool rel = phase == RIDE && !in.jump && prevJump && load > 0;
        if (in.jump && tumbleT <= 0 && phase == RIDE)
            load = mn(1, load + dt / .36f);
        if (rel && spd > 1.5f) {
            float up = mx(vg, -2.f + .9f * vg) + (2.6f + 2.5f * load) * contact.release;
            load = 0;
            takeoff(hs, up);
            popped = true;
            p = p + v * dt;
            if (p.y < W->H(p.x, p.z))
                p.y = W->H(p.x, p.z) + .01f;
            return;
        }
        // Let the legs absorb a hard impact before testing for another natural lip.
        // The immediate change from free-flight to the slower ground tangent can
        // otherwise launch the board again one tick after an ordinary landing.
        // A deliberately loaded pop or a sharp drop still releases the board.
        bool supported = groundT < .20f * ss(.15f, .75f, landA) && load == 0 && vy - vg < 3.f;
        if (phase == RIDE && !supported && vg < vy - (GRAV + 7) * dt && spd > 5) {
            float up = vy;
            bool pop = load > 0;
            if (pop)
                up += (1.6f + 1.9f * load) * contact.release;
            load = 0;
            takeoff(hs, up);
            popped = pop;
            p = p + v * dt;
            return;
        }
        if (!in.jump)
            load = phase == DONE ? mx(0, load - dt * 4) : 0; // a crouch held over the line stands up smoothly
        p = v3(nx, ny, nz);
        vy = vg;
        v = v3(std::sin(dir) * hs, vg, std::cos(dir) * hs);
        height = 0;
        groundT += dt;
        spin *= std::exp(-dt * 7);
        flip *= std::exp(-dt * 7);
        if (tumbleT <= 0 || spd > 2) {
            if (stampOn) {
                float cut = sat(spd / 3) * contact.sink,
                      sk = tumbleT > 0 ? .5f : .70f * std::fabs(std::sin(drift + wrapA(yaw - dir)));
                if (cut > .001f && stamps.size() < 512)
                    stamps.push_back({{lastStamp.x, lastStamp.z, p.x, p.z},
                                      {sat(std::fabs(lean) / .8f) * (lean < 0 ? -1.f : 1.f), cut, sk, snow.x}});
            }
            lastStamp = p;
            stampOn = true;
        }
    }
    void airStep(const Input& in, float dt) {
        if (phase == DONE) {
            float hs = std::hypot(v.x, v.z), k = hs > .01f ? mx(0, hs - settle(hs) * dt) / hs : 1;
            v.x *= k;
            v.z *= k;
        }
        airT += dt;
        v.y -= GRAV * dt;
        v = v + rightOf(dir) * (steerS * (big ? 1.6f : 3.0f) * dt);
        dir = std::atan2(v.x, v.z);
        yaw += wrapA(dir - yaw) * 5 * dt;
        spd = len(v);
        p = p + v * dt;
        float g = W->H(p.x, p.z), gx, gz;
        W->grad(p.x, p.z, .6f, gx, gz);
        height = p.y - g;
        float cl = gx * v.x + gz * v.z - v.y;
        ttg = cl > .1f ? mx(0, height) / cl : 9;
        if (in.jump && !prevJump && !popped && airT < .15f) {
            v.y += 2.4f;
            popped = true;
            est = airT + estimate(p, v);
            big = est > .55f;
        }
        if (big && tumbleT <= 0) {
            float tgt = std::round((spin + spinRate * .20f) / PI) * PI;
            bool settle = std::fabs(in.steer) < .3f || (ttg < .24f && std::fabs(tgt - spin) < 1.0f);
            if (settle)
                spinRate += ((tgt - spin) * 62 - spinRate * 15) * dt;
            else if (airT > .08f)
                spinRate += mx(-26 * dt, mn(26 * dt, in.steer * 6.8f - spinRate));
            spin += spinRate * dt;
            bool g2 = in.jump && airT > .18f && ttg > .16f;
            grabS = mx(0, mn(1, grabS + (g2 ? dt / .16f : -dt / .16f)));
            if (grabS > .7f)
                grabT += dt;
            flipStep(in, dt);
        } else
            flip *= std::exp(-dt * 7);
        if (p.y <= g && airT > .02f) {
            p.y = g;
            height = 0;
            land();
        }
    }
    void obstacles() {
        if (invuln > 0 || phase == READY)
            return;
        int b = (int)((p.z + 60) / 8);
        for (int k = std::max(0, b - 1); k <= std::min((int)W->bins.size() - 1, b + 1); k++)
            for (int i : W->bins[k]) {
                const Obst& o = W->obst[i];
                float dx = p.x - o.x, dz = p.z - o.z, d = std::sqrt(dx * dx + dz * dz), R = o.r + .30f;
                if (p.y > o.y + o.h)
                    continue;
                if (phase == DONE) { // slide round it: no hit, and no push once stopped
                    if (d < R && d > .001f) {
                        float k = mn(R - d, spd * DT) / d;
                        p.x += dx * k;
                        p.z += dz * k;
                        if (!air)
                            p.y = W->H(p.x, p.z);
                    }
                    continue;
                }
                if (d < R) {
                    V3 r = rightOf(dir);
                    float lat = dx * r.x + dz * r.z, sg = lat < 0 ? -1.f : 1.f;
                    p.x = o.x + r.x * sg * (R + .12f);
                    p.z = o.z + r.z * sg * (R + .12f);
                    if (!air)
                        p.y = W->H(p.x, p.z);
                    invuln = .5f;
                    stampOn = false;
                    passed[i] = 1;
                    if (std::fabs(lat) > R * .72f) {
                        spd *= .70f;
                        v.x *= .7f;
                        v.z *= .7f;
                        dir += sg * .12f;
                        yaw = dir;
                        pulse.hit = true;
                        streak = std::max(0, streak - 4);
                        if (phase == RIDE)
                            say(o.kind ? "Clipped the rock" : "Brushed the trunk", "", 2);
                    } else {
                        dir = yaw = std::atan2(W->xc(p.z + 25) - p.x, 25.f);
                        crash(o.kind ? "Hit the rock" : "Hit the timber");
                        invuln = 2.2f;
                    }
                    return;
                }
                if (!passed[i] && p.z > o.z && dz < 1.5f && d < o.r + 1.35f && spd > 11 && phase == RIDE &&
                    tumbleT <= 0) {
                    passed[i] = 1;
                    close++;
                    int pts = (int)(100 * mult());
                    score += pts;
                    if (call.t > .8f)
                        say("Threaded it", "+" + commas(pts), 1);
                }
            }
    }
    void gatesStep(V3 a) {
        while (nextGate < NGATE && p.z >= W->gates[nextGate].z) {
            const Gate& g = W->gates[nextGate];
            float t = p.z > a.z ? sat((g.z - a.z) / (p.z - a.z)) : 0, x = lrp(a.x, p.x, t);
            const bool fork = nextGate == FORK_GATE;
            const bool left = fork && std::fabs(x - W->alternate.x) < GATE_HALF + .25f;
            const bool hit = left || std::fabs(x - g.x) < GATE_HALF + .25f;
            if (fork && hit)
                forkSide = left ? -1 : 1;
            nextGate++;
            if (hit) {
                streak++;
                gatesHit++;
                sinceGate = 0;
                gateGlow = 1;
                int pts = (int)(150 * mult());
                score += pts;
                pulse.gate = true;
                if (call.t > 1.2f || call.tone == 2) {
                    char m[32];
                    snprintf(m, sizeof m, "Gate  x%.1f", mult());
                    say(m, "+" + commas(pts), 1);
                }
            } else {
                if (streak >= 2)
                    say("Missed gate", "Streak lost", 2);
                streak = 0;
            }
        }
        if (phase == RIDE && p.z >= Z_FINISH) {
            phase = DONE;
            doneT = 0;
            invuln = 0;
            pulse.finish = true;
            timeBonus = (long)(mx(0, 92 - clock) * 90) / 10 * 10;
            cleanBonus = crashes + respawns == 0 ? 2000 : 0;
            score += timeBonus + cleanBonus;
        }
    }

    // ------------------------------------------------ what the picture reads
    void pose(float dt) {
        auto to = [&](float& a, float b, float k) { a += (b - a) * (1 - std::exp(-k * dt)); };
        bool idle = phase == READY;
        float dl = idle ? -.10f : air ? steerS * .12f : steerS * lrp(.30f, .92f, sat(spd / 17));
        dl = lrp(dl, -.48f, brakeS * (air ? 0 : 1) * sat(spd / 6));
        to(lean, dl, 11);
        to(ant, air ? steerS * .5f : steerS, 18);
        to(drift,
           idle || (phase == DONE && spd < 3)
               ? -1.12f
               : brakeS * -1.10f * (air ? 0 : 1) + .16f * lean + (air ? 0 : wrapA(yaw - dir) * .5f),
           8);
        to(trickS, air && big && tumbleT <= 0 && ttg > .22f && airT > .10f ? 1 : 0, 8);
        popT += dt;
        float land = 0;
        if (groundT < 1.4f && !air)
            land = landA * (groundT / .20f) * std::exp(1 - groundT / .20f);
        { // tucked while there is turning left to do, opening early to spot the snow
            const float a = flip * flipDir, rem = 2 * PI * flipN - a;
            to(flipS,
               air && flipN && a > .35f && rem > 1.5f ? lrp(.55f, 1, sat((std::fabs(flipRate) - 4.5f) / 4.5f)) : 0, 9);
            to(whipS, air ? mx(-1, mn(1, flipRate / 7)) : 0, 14);
            // the legs are a damped spring under the rider's weight: they fold into rises and reach for hollows
            const float q = !air && !idle && groundT > .06f ? mx(-28, mn(28, (vy - vyLast) / dt)) : 0;
            vyLast = vy;
            flexV += (-196 * flexX - 17 * flexV - 1.2f * q) * dt;
            flexX = mx(-.13f, mn(.06f, flexX + flexV * dt));
            to(sinkS, air ? 0.f : contact.sink, air || groundT < .12f ? 33.f : 20.f);
        }
        float h = .60f - .165f * ss(.12f, .72f, std::fabs(lean));
        h = lrp(h, .41f, load);
        if (!air)
            h += flexX;
        h -= .15f * tuckS;
        h -= .09f * brakeS;
        if (air)
            h = lrp(h, .62f, sat(airT * 5));
        h += .08f * std::exp(-popT * popT / .02f) - .28f * land;
        if (idle)
            h = .72f + .008f * std::sin((float)time * 1.7f);
        prev = cur;
        if (tumbleT <= 0)
            prev.tumble = 0; // a finished fall must not blend back through half a somersault
        Body& b = cur;
        float gx, gz;
        W->grad(p.x, p.z, .5f, gx, gz);
        V3 n = norm(v3(-gx, 1, -gz));
        if (air) {
            float s = v.y / mx(3, std::hypot(v.x, v.z));
            n = norm(headOf(dir) * -(s * .55f + gz * .25f) + UP);
        }
        V3 n0 = cur.n;
        if (len(n0) < .5f)
            n0 = n;
        b.n = norm(mixv(n0, n, 1 - std::exp(-dt * (air ? 6 : 18))));
        b.p = p;
        b.v = v3(v.x, air ? v.y : vy, v.z);
        b.yaw = air ? yaw : lrp(dir, yaw, .6f);
        if (!air)
            b.yaw = dir + wrapA(yaw - dir) * .6f;
        b.spin = spin;
        b.drift = drift;
        b.lean = lean;
        b.ant = ant;
        b.stance = mx(.30f, h);
        b.grab = grabS * grabS * (3 - 2 * grabS);
        b.trick = trickS;
        b.land = land;
        b.pop = std::exp(-popT * popT / .017f);
        b.tuck = tuckS;
        b.brake = brakeS;
        b.air = air ? sat(airT / .15f) : 0;
        b.load = load;
        b.height = height;
        b.speed = spd;
        b.tumble = tumbleT > 0 ? 1 - tumbleT / 1.35f : 0;
        b.cork = trickS * mx(-1, mn(1, spinRate / 6.8f)) * (1 - .6f * flipS);
        b.flip = flip;
        b.whip = whipS;
        b.ftuck = flipS;
        b.sink = sinkS;
        b.flex = flexX;
    }
    void emit(float dt) { // powder thrown by this instant
        emT += dt;
        float e = mn(1, std::fabs(lean) / .8f), sp = sat(spd / 14), rate = 0, str = 0, burst = 0, vf = .42f,
              nose = -.25f;
        V3 rt = rightOf(dir), hd = headOf(dir), side = rt * mx(-1, mn(1, -lean * 5)), up = cur.n;
        V3 src = p + up * .08f;
        float kUp = 1;
        if (phase == READY) {
            rate = .10f + .08f * std::sin((float)time * .9f);
            str = .55f;
            side = v3(.9f, 0, .3f);
            vf = 0;
            kUp = .35f;
        } else if (!air) {
            rate = (.24f + 2.1f * e * e) * sp;
            str = (.28f + 1.12f * e) * sp;
            vf = lrp(.42f, .30f, e);
            rate += 2.0f * brakeS * sp;
            str = mn(1.6f, str + .50f * brakeS * sp);
            if (brakeS > .1f)
                side = norm(side * (1 - brakeS) + hd * brakeS + rt * .1f);
            if (tumbleT > 0) {
                rate = 4.5f * sat(spd / 5);
                str = .9f;
                burst = .8f;
            }
            if (groundT < .16f && landA > .04f) {
                float q = 1 - groundT / .16f;
                rate += landA * 10.5f * (.35f + .65f * q);
                str = mx(str, .60f + 1.15f * landA);
                burst = 1;
                vf = .50f;
                nose = .05f;
            } else if (groundT < .5f)
                rate += landA * 1.8f * (1 - groundT / .5f);
        } else if (airT < .42f && est > .4f) {
            rate = 2.4f * (1 - airT / .42f) * sat(est) * sp;
            str = .60f;
            vf = .62f;
            nose = -.55f;
            kUp = .15f;
            src = src - UP * .02f;
        } // loose snow pouring off the tail
        if (phase != READY) {
            // Airborne snow is carried off the takeoff surface, even over an ice patch.
            rate *= contact.throwRate;
            str *= mn(1.22f, .68f + .39f * contact.throwRate);
            kUp *= contact.lift;
            // A hard impact chips the crust even when there is little loose
            // powder. Keep that initial low, fast fan separate from the wake.
            if (!air && groundT < .16f && landA > .04f && tumbleT <= 0) {
                float hit = landA * (1 - groundT / .16f);
                rate = mx(rate, hit * (4.2f + 3.8f * snow.x));
                str = mx(str, .60f + 1.2f * hit);
                kUp = mx(kUp, .85f + .23f * hit);
            }
            if (!air) {
                // Include skid dissipation, even when a hard change of edge leaves
                // the rider leaning one way but sliding in a different direction.
                float slip = std::sin(wrapA(yaw - dir));
                float skid = std::fabs(slip) * sp;
                rate += 1.3f * skid * contact.throwRate * contact.grip;
                str = mn(2.2f, str + .4f * skid);
                side = mixv(side, rt * (slip < 0 ? 1.f : -1.f), sat(2.5f * skid) * (1 - brakeS));
                src = src - up * (sinkS * .48f);
            }
        }
        side = side - up * dot(side, up);
        em.push_back({f4(src, str), f4(v, burst), f4(side, nose), f4(up * kUp, vf)});
        cumT += rate * 40000.0 * dt;
        cum.push_back(cumT);
        if (em.size() > 900) {
            em.erase(em.begin(), em.begin() + 500);
            cum.erase(cum.begin(), cum.begin() + 500);
        }
    }
    void step(const Input& raw) {
        const float dt = DT;
        time += dt;
        Input in = raw;
        auto to = [&](float& a, float b, float k) { a += (b - a) * (1 - std::exp(-k * dt)); };
        if (phase == READY) {
            pose(dt);
            emit(dt);
            prevJump = true;
            prevFlip = raw.flip;
            return;
        }
        if (phase == RIDE)
            clock += dt;
        else {
            doneT += dt;
            in = Input();
            in.brake = doneT > .35f && spd > .2f;
            in.steer = mx(-1, mn(1, (W->xc(p.z) - p.x) * .10f - yaw));
            if (spd < 6)
                in.steer = 0;
        }
        if (tumbleT > 0) {
            tumbleT -= dt;
            in = Input();
            if (tumbleT <= 0 && phase == RIDE) {
                spd = mx(spd, 4);
                invuln = mx(invuln, 1);
            }
        }
        invuln = mx(0, invuln - dt);
        fade = mx(0, fade - dt * 1.6f);
        gateGlow = mx(0, gateGlow - dt * 1.4f);
        call.t += dt;
        to(steerS, in.steer,
           std::fabs(in.steer) > std::fabs(steerS) || in.steer * steerS < 0
               ? 13
               : 18); // bites at once, lets go cleanly: a tap turns as far as before, only sooner
        to(tuckS, in.brake ? 0 : in.up, 6);
        to(brakeS, air ? 0 : in.brake, 7);
        // a flip starts from a new press only: in the air, or just before the lip with the jump loaded. A key held from earlier does nothing
        auto sgn = [](float f) { return f > .5f ? 1 : f < -.5f ? -1 : 0; };
        const int tap = sgn(in.flip);
        flipAskT += dt;
        if (tap && tap != sgn(prevFlip) && !(air && startFlip(tap)) && !flipN && (air || in.jump || prevJump)) {
            flipAsk = tap;
            flipAskT = 0;
        }
        prevFlip = raw.flip;
        V3 a = p;
        if (air)
            airStep(in, dt);
        else {
            groundStep(in, dt);
            grabS = mx(0, grabS - dt / .12f);
        }
        obstacles();
        if (phase == RIDE)
            maxSpeed = mx(maxSpeed, spd);
        gatesStep(a);
        float side = std::fabs(p.x - W->xc(p.z)) - W->hw(p.z);
        offLine = side > 11;
        if (phase == RIDE) {
            if (side > 34)
                respawn();
            stuckT = spd < 1.2f && !in.brake ? stuckT + dt : 0;
            if (stuckT > 2.5f)
                respawn();
        }
        prevJump = in.jump;
        pose(dt);
        emit(dt);
    }
};

// A sensible rider: reads the gates, keeps off the timber, pops the lips. Drives the self-test, the proofs and the benchmark.
static Input autopilot(const Sim& s, bool tricks) {
    Input in;
    const World& W = *s.W;
    if (s.phase != RIDE)
        return in;
    float look = 9 + s.spd * .55f, z = s.p.z + look, tx = W.lineX(z), push = 0;
    int b = (int)((s.p.z + 60) / 8);
    V3 h = headOf(s.dir), r = rightOf(s.dir);
    for (int k = std::max(0, b); k <= std::min((int)W.bins.size() - 1, b + 4); k++)
        for (int i : W.bins[k]) {
            const Obst& o = W.obst[i];
            float dx = o.x - s.p.x, dz = o.z - s.p.z, f = dx * h.x + dz * h.z, l = dx * r.x + dz * r.z, c = o.r + 1.5f;
            if (f > 0 && f < 24 && std::fabs(l) < c)
                push += (l > 0 ? -1 : 1) * (c - std::fabs(l)) * (1 - f / 26);
        }
    float want = std::atan2(tx - s.p.x, look);
    in.steer = mx(-1, mn(1, wrapA(want - s.yaw) * 3.2f + push * 1.1f));
    in.up = std::fabs(in.steer) < .35f && s.spd < 24;
    if (!s.air) {
        float lip = 1e9f;
        for (auto& d : DROPS)
            if (d.z > s.p.z)
                lip = mn(lip, d.z - s.p.z);
        for (auto& k : KICKS)
            if (k.z > s.p.z && std::fabs(s.p.x - W.xc(k.z) - k.dx) < k.hw + 1)
                lip = mn(lip, k.z - s.p.z);
        in.jump = lip < 13;
        if (lip < 7)
            in.steer *= .4f;
    } else {
        in.steer = 0;
        if (tricks && s.big) {
            float left = s.est - s.airT;
            in.jump = left > .45f && s.est > .9f;
            float goal = s.est > 1.95f ? 4 * PI : s.est > 1.15f ? 2 * PI : 0;
            if (std::fabs(s.spin) < goal - 1.35f && left > .35f)
                in.steer = s.nextGate & 1 ? 1.f : -1.f;
        }
    }
    return in;
}

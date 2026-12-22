// CPU-only snow, course, keyboard and camera regression tests for Downhill.
// clang++ -std=c++17 -fblocks -O2 -I src tests/RideChecks.cpp -o /tmp/rideqa && /tmp/rideqa
#include "Rider.h"

namespace ride_checks {
int failures = 0;

void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

// Start a short test on the local tangent, without injecting a takeoff impulse.
void place(Sim& s, World& w, float x, float z, float yaw, float speed) {
    s.reset(&w);
    s.start();
    s.p = v3(x, w.H(x, z), z);
    s.yaw = s.dir = yaw;
    s.spd = speed;
    float gx, gz;
    w.grad(x, z, .45f, gx, gz);
    float slope = gx * std::sin(yaw) + gz * std::cos(yaw);
    s.vy = speed * slope / std::sqrt(1 + slope * slope);
}

void snowpack(World& w) {
    int ice = 0, fresh = 0, packed = 0, count = 0;
    bool bounded = true;
    for (float z = 1; z < Z_FINISH; z += 2)
        for (float dx = -9; dx <= 9; ++dx) {
            F4 q = w.snowAt(w.xc(z) + dx, z);
            bounded &= q.x >= 0 && q.y >= 0 && q.z >= 0 && q.x + q.y + q.z < 1.001f && q.w >= .004f && q.w < .48f;
            ice += q.y > .7f;
            packed += q.z > .7f;
            fresh += q.x > .7f;
            ++count;
        }
    check(bounded && ice > count / 40 && fresh > count / 8 && packed > count / 5,
          "the piste must include loose, packed and wind-scoured snow with bounded depths");
    F4 deep = w.snowAt(w.xc(1) - 9, 1), glaze = w.snowAt(w.xc(1) + 9, 1);
    SnowContact slow = boardSnow(deep, 4, 0, 0, 0), fast = boardSnow(deep, 24, 0, 0, 0);
    SnowContact carve = boardSnow(deep, 24, .8f, .45f, 0), hit = boardSnow(deep, 24, 0, 0, .85f);
    SnowContact slick = boardSnow(glaze, 24, 0, 0, 0), firm = boardSnow(w.snowAt(w.xc(1), 1), 24, 0, 0, 0);
    check(slow.sink > fast.sink + .05f && hit.sink > fast.sink + .04f && carve.sink > fast.sink + .03f,
          "speed planes the board while concentrated edge or landing force cuts deeper");
    check(carve.resistance > fast.resistance && fast.resistance > firm.resistance &&
              firm.resistance > slick.resistance && slick.grip < .65f * firm.grip &&
              slick.braking < .8f * firm.braking && firm.release > fast.release,
          "slip, edge hold, stopping and pop must reflect the snow under the board");

    Sim powder, hard;
    for (Sim* s : {&powder, &hard}) {
        place(*s, w, w.xc(1) + (s == &powder ? -9.f : 9.f), 1, 0, 15);
        for (int i = 0; i < 20; ++i)
            s->step({.6f});
    }
    check(!powder.stamps.empty() && !hard.stamps.empty() && powder.stamps.back().b.y > .10f &&
              powder.stamps.back().b.w > .8f && hard.stamps.back().b.y < .025f && hard.stamps.back().b.w < .1f &&
              powder.cur.sink > hard.cur.sink + .06f && powder.cumT > hard.cumT * 4 && powder.dir > hard.dir,
          "the same carve must dig in, steer and throw more on the lee bank than on the glazed shoulder");
    std::printf("Snow     %d/%d fresh, %d groomed, %d glazed. Edge sink %.1f vs %.1f cm\n", fresh, count, packed, ice,
                100 * powder.cur.sink, 100 * hard.cur.sink);
}

void fork(World& w) {
    const Gate& before = w.gates[FORK_GATE - 1];
    const Gate& right = w.gates[FORK_GATE];
    const Gate& after = w.gates[FORK_GATE + 1];
    check(NGATE == 21 && w.alternate.z == right.z && right.x - w.alternate.x > 2 * (GATE_HALF + 1),
          "both flag panels must fit at the fork with one scoring plane");
    Sim gap;
    place(gap, w, (right.x + w.alternate.x) * .5f, right.z - .1f, 0, 21);
    gap.nextGate = FORK_GATE;
    gap.streak = 2;
    gap.step({});
    check(gap.nextGate == FORK_GATE + 1 && !gap.forkSide && !gap.streak && !gap.gatesHit && !gap.pulse.gate,
          "splitting the inner poles must count as a miss");

    float speed[2] = {}, airtime[2] = {};
    for (int left : {0, 1}) {
        Sim s;
        place(s, w, before.x, before.z, .15f, 21);
        s.nextGate = FORK_GATE;
        int gates = 0;
        bool launched = false, impact = false, airborneCut = false;
        for (int i = 0; i < 1800 && s.p.z < after.z + 2; ++i) {
            Input in{};
            // A single steering choice at the previous gate, then the same slight right into the bend.
            if (s.p.z < 458)
                in.steer = left ? -.5f : .04f;
            else if (s.p.z < 499)
                in.steer = .05f;
            else if (s.p.z > 510)
                in = autopilot(s, false);
            s.stamps.clear();
            s.pulse = {};
            const bool wasAir = s.air;
            const double grains = s.cumT;
            s.step(in);
            gates += s.pulse.gate;
            airborneCut |= s.air && !s.stamps.empty();
            if (!wasAir && s.air && std::fabs(s.p.z - 505) < 1) {
                launched = s.cumT > grains && s.em.back().p.w > 0;
                speed[left] = s.spd;
            }
            if (launched && wasAir && !s.air && s.pulse.landing > 0) {
                impact = s.em.back().v.w > .9f && s.cumT > grains;
                airtime[left] = s.airT;
            }
        }
        check(s.forkSide == (left ? -1 : 1) && s.gatesHit == 2 && gates == 2 && s.nextGate == FORK_GATE + 2 &&
                  !s.crashes && !s.respawns,
              "each opening must score once and allow a clean return through the next gate");
        check(launched && impact && !airborneCut && airtime[left] > .9f,
              "both lips must throw snow on launch and impact without drawing airborne tracks");
        s.reset(&w);
        check(!s.forkSide && s.stamps.empty() && s.em.empty(), "a new run must forget the previous line and wake");
    }
    check(speed[0] > speed[1] && airtime[1] > airtime[0] + .15f, "trade speed on the right for air on the left");
    std::printf("Fork     right %.1f m/s, %.2f s in air. Left %.1f m/s, %.2f s in air\n", speed[0], airtime[0],
                speed[1], airtime[1]);
}

void controls(World& w) {
    Sim left, right, tuck, brake;
    for (Sim* s : {&left, &right, &tuck, &brake}) {
        s->reset(&w);
        s->start();
    }
    for (int i = 0; i < 480; ++i) {
        left.step({i < 24 ? -1.f : 0.f});
        right.step({i < 24 ? 1.f : 0.f});
        tuck.step({0, true, false, false});
        brake.step({0, 0, i > 180 ? 1.f : 0.f, false});
    }
    check(right.p.x - left.p.x > 2, "opposite taps must choose different lines");
    check(tuck.spd > brake.spd + 1, "tuck must outrun braking");
    for (int i = 0; i < 48; ++i)
        tuck.step({0, true, false, true});
    tuck.step({});
    check(tuck.air, "releasing a loaded jump should pop the board");
    tuck.reset(&w);
    check(tuck.phase == READY && tuck.score == 0 && !tuck.air && tuck.nextGate == 0 && tuck.crashes == 0 &&
              tuck.p.z < 2,
          "restart clears the previous ride");

    // A rescue can carry a rider over the gate's z coordinate. They missed that gate.
    Sim lost;
    lost.reset(&w);
    lost.start();
    lost.p.x = w.gates[0].x + 56;
    lost.p.z = w.gates[0].z - 2;
    lost.p.y = w.H(lost.p.x, lost.p.z);
    lost.step({});
    check(lost.stamps.empty() && lost.trailReset && !lost.stampOn && std::fabs(len(lost.v) - lost.spd) < .01f &&
              std::fabs(lost.cur.sink - lost.contact.sink) < .001f,
          "a rescue must start a new track and leave the board on the local surface");
    lost.step({});
    check(lost.respawns == 1 && lost.gatesHit == 0 && !lost.pulse.gate && lost.score == 0,
          "a recovery teleport must not earn a gate");
}

// Discrete left/right taps at five or six decisions per second. No obstacle avoidance or stunts.
Input tap(const Sim& s) {
    if (s.air)
        return {};
    const float look = 11 + s.spd * .70f;
    const float dx = s.W->lineX(s.p.z + look) - s.p.x;
    const float error = std::atan2(dx, look) - s.yaw;
    return {error > .12f ? 1.f : error < -.12f ? -1.f : 0.f};
}

struct Stats {
    long score, tricks;
    int gates, falls;
};
enum Route { COAST, TAPS, PILOT, TRICKS, RANDOM, REPEAT_JUMP };
Stats run(World& w, Route route, unsigned seed, const char* label, int decisionTicks = 24) {
    Sim s;
    s.reset(&w);
    CamRig cam;
    cam.update(w, s, s.cur, 1.f / 60.f, 0, true);
    s.start();
    Rng rng{seed};
    Input in{};
    int finishes = 0, missing = 0;
    for (int i = 0; i < 240 * 120 && s.phase == RIDE; ++i) {
        if (route == PILOT || route == TRICKS)
            in = autopilot(s, route == TRICKS);
        if (route == REPEAT_JUMP)
            in = {0.f, false, false, (i % 120) < 96};
        if (route == TAPS && i % decisionTicks == 0)
            in = tap(s);
        if (route == RANDOM && i % 24 == 0)
            in = {rng() < .2f   ? 0.f
                  : rng() < .5f ? -1.f
                                : 1.f,
                  rng() < .55f ? 1.f : 0.f, rng() < .12f ? 1.f : 0.f, rng() < .2f};
        s.step(in);
        if (!std::isfinite(len(s.p)) || !std::isfinite(len(s.v)) || !std::isfinite(s.spd) || s.spd < 0 ||
            s.gatesHit > s.nextGate || s.nextGate > NGATE || (!s.air && std::fabs(s.p.y - w.H(s.p.x, s.p.z)) > .01f)) {
            std::fprintf(stderr, "Bad motion at tick %d for route %d seed %u\n", i, route, seed);
            ++failures;
            break;
        }
        if (i % 2 == 1 || s.phase == DONE) {
            // Sample the follow camera as in a 60 Hz game at 16:9.
            cam.update(w, s, s.cur, 2 * Sim::DT, (float)s.time, false);
            const Cam& c = cam.out;
            const V3 d = s.p + UP * .83f - c.p;
            const float halfWidth = dot(d, c.f) * c.tanH;
            if (!(std::fabs(dot(d, c.r)) < halfWidth && std::fabs(dot(d, c.u)) < halfWidth * 9 / 16))
                ++missing;
            if (s.pulse.finish)
                ++finishes;
            s.pulse = {};
            s.stamps.clear();
        }
    }
    if (label)
        std::printf("%-8s %5.1fs  %2d gates  %2d crashes  %ld pts  %ld from tricks\n", label, s.clock, s.gatesHit,
                    s.crashes, s.score, s.trickScore);
    check(s.phase == DONE && finishes == 1, "each route should emit one finish");
    check(missing == 0, "the camera lost the rider's center");
    const long finalScore = s.score;
    for (int i = 0; i < 1200; ++i)
        s.step({1, true, false, true});
    check(s.phase == DONE && s.score == finalScore && !s.pulse.finish, "final score must stay fixed");
    V3 stop = s.p;
    for (int i = 0; i < 600; ++i)
        s.step({});
    check(len(s.p - stop) < .01f && s.spd < .01f && s.p.z < Z_END,
          "rider must settle inside the course after finishing");
    return {finalScore, s.trickScore, s.gatesHit, s.crashes + s.respawns};
}
} // namespace ride_checks

int main() {
    using namespace ride_checks;
    World w{};
    w.buildCourse();
    w.buildSurface();
    w.plantNear();
    snowpack(w);
    fork(w);
    controls(w);
    auto coast = run(w, COAST, 0, "coast");
    auto taps = run(w, TAPS, 0, "taps");
    auto slalom = run(w, TAPS, 0, "slalom", 20);
    check(slalom.gates == NGATE && slalom.falls == 0, "keyboard-only route must clear all gates without a fall");
    auto pilot = run(w, PILOT, 0, "pilot");
    auto tricks = run(w, TRICKS, 0, "tricks");
    auto hops = run(w, REPEAT_JUMP, 0, "hops");
    check(hops.score < taps.score, "unsteered repeated jumps should not beat a clean line");
    check(taps.gates > coast.gates, "steering should improve gate count over coasting");
    check(pilot.score > coast.score, "following gates should beat coasting");
    check(tricks.tricks > pilot.tricks, "grabs and rotations should earn more trick points");
    for (unsigned seed = 11; seed < 36; ++seed)
        run(w, RANDOM, seed, nullptr);
    std::printf("Six scripted runs and 25 seeded input sequences, %d failures\n", failures);
    return failures ? 1 : 0;
}

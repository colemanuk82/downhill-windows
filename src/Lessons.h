// DOWNHILL - lessons: short stretches of the mountains, each teaching one thing. Header only, no graphics.
// Reads the ride to judge it. The one thing it changes is putting the rider (and for shoving, a coach) at the start.
#pragma once
#include "Field.h"

// A new lesson goes just before NLESSON, with its row in LESSONS. Records are kept by the row's `id`, so the order may change.
enum LessonId { LS_CARVE, LS_TUCK, LS_JUMP, LS_GRAB, LS_SPIN, LS_FLIP, LS_LINK, LS_BOOST, LS_RAILS, LS_SNOW, LS_SWITCH, LS_SHOVE, LS_SPECIAL, NLESSON };

struct Lesson {
    const char *id, *name, *course;
    int snow;
    float from, to, speed, secs; // the stretch, metres down the course; the speed at the start, m/s; time allowed
    float need;                  // what `got` must reach
    const char *aim, *again;     // the one line, and what to say when time or the stretch runs out with nothing better to say
};
static const Lesson LESSONS[NLESSON] = {
    {"carve", "Carving and gates", "halden", SNOW_NATURAL, 225, 1010, 9, 60, 5,
     "Carve through 5 gates in a row", "Turn early, a little before each gate, and go between the flags"},
    {"tuck", "Tuck and brake", "halden", SNOW_NATURAL, 360, 690, 8, 40, 2,
     "Tuck up to 65 km/h, then brake to 30 km/h", "Stay low until the speed is there, then stand on the brake"},
    {"jump", "Jump timing", "halden", SNOW_NATURAL, 105, 1100, 11, 60, 3,
     "Make 3 well-timed jumps", "Hold to crouch before the lip and let go at the blue line"},
    {"grab", "Grabs", "halden", SNOW_NATURAL, 105, 1300, 13, 60, 2,
     "Land 2 grabs", "Jump, press and hold again in the air, and let go before you touch down"},
    {"spin", "Spin and land straight", "halden", SNOW_NATURAL, 105, 1300, 13, 60, 2,
     "Land 2 clean spins", "Turn in the air, then leave go early so the board comes down straight"},
    {"flip", "Flips", "halden", SNOW_NATURAL, 640, 1300, 16, 45, 1,
     "Land a backflip or a frontflip", "Tap once, right after a big take-off"},
    {"link", "Linking tricks", "halden", SNOW_NATURAL, 360, 1150, 11, 60, 1,
     "Link two tricks with a press between them", "Land a trick, press at once, and jump out of the press into another"},
    {"boost", "Boost", "halden", SNOW_NATURAL, 105, 1300, 13, 60, 1.5f,
     "Earn boost with tricks and use it for 1.5 seconds", "Land a trick first: it fills the boost bar. Then hold boost on the snow"},
    {"rails", "Rails and balance", "scrapyard", SNOW_NATURAL, 40, 700, 9, 60, 2,
     "Grind 2 rails and hop off each one", "Line up early, steer against the lean, and jump off before the end"},
    {"snow", "Weight and deep snow", "powderbirch", SNOW_POWDER, 80, 620, 11, 45, 6,
     "Sit back to float through the powder for 6 seconds", "Pull the stick back and keep it there while you ride"},
    {"switch", "Riding switch", "halden", SNOW_NATURAL, 225, 700, 10, 40, 6,
     "Turn the board round and ride switch for 6 seconds", "Swap your stance on the snow, then turn gently: the wrong edge catches"},
    {"shove", "Shoving a rival", "halden", SNOW_NATURAL, 225, 1100, 11, 60, 2,
     "Shove your coach twice", "Wait until you are shoulder to shoulder, then shove towards them"},
    {"special", "Special tricks", "halden", SNOW_NATURAL, 640, 1300, 16, 45, 1,
     "Land a special trick", "With the Aurora up: hold the grab in the air, then tap a flip button"},
};
// With keys there is no stick to put weight on, so deep snow is taught by holding speed through it
static const char* const SNOW_KEYS_AIM = "Stay tucked and keep your speed in the powder for 8 seconds";

// Stars by lesson, and whether the offer at the first launch has been made. Kept in the settings file.
struct LessonBook {
    int stars[NLESSON] = {};
    bool offered = false;
    static std::string key(int i) { return std::string("lesson_") + LESSONS[i].id; }
    void load(const ReadInt& read) {
        for (int i = 0; i < NLESSON; i++)
            stars[i] = std::clamp(read(key(i), 0), 0, 3);
        offered = read("lessonsOffered", 0) != 0;
    }
    int done() const {
        int n = 0;
        for (int s : stars)
            n += s > 0;
        return n;
    }
    int first() const { // the first not yet passed
        for (int i = 0; i < NLESSON; i++)
            if (!stars[i])
                return i;
        return 0;
    }
    bool keep(int i, int got, const WriteInt& write) { // the best is kept. True when it was bettered
        if (got <= stars[i])
            return false;
        stars[i] = got;
        if (write)
            write(key(i), got);
        return true;
    }
};

struct LessonRun {
    enum State { GOING, PASSED, FAILED };
    int at = -1; // -1: none
    bool keys = false; // no stick
    State state = GOING;
    float got = 0, t = 0, over = 0; // progress towards need; time taken; seconds since it ended
    int slips = 0;
    std::string remark; // the latest thing that went wrong

    const Lesson& lesson() const { return LESSONS[at]; }
    float need() const { return at == LS_SNOW && keys ? 8.f : lesson().need; }
    const char* aim() const { return at == LS_SNOW && keys ? SNOW_KEYS_AIM : lesson().aim; }
    int stars() const { return slips == 0 ? 3 : slips <= 2 ? 2 : 1; }
    float fraction() const { return sat(got / need()); }
    bool relight = false; // the caller gives the Aurora back after a fall

    // The sim has been reset and started on the lesson's course: put him at the top of the stretch
    void start(int i, bool noStick, Sim& s, Field& f) {
        *this = LessonRun();
        at = i;
        keys = noStick;
        const Lesson& l = lesson();
        World& W = *s.W;
        s.dropIn(W.lineX(l.from), l.from, W.spineYaw(l.from), l.speed);
        s.invuln = 0; // or the first rail would be passed through
        s.fade = .5f; // a blink, not a fade: he is back at once
        s.call = Callout();
        if (at == LS_SPECIAL) // lent to him for the whole of it
            s.aurora = l.secs + 5, s.glowM = 1;
        if (at == LS_SHOVE) {
            f.clear();
            f.W = &W;
            f.play = PLAY_LESSONS;
            f.level = 1;
            f.r.resize(1);
            Rival& q = f.r[0];
            f.make(q, 0);
            q.lane = 1; // on the right
            q.s.reset(&W);
            q.s.start();
            q.s.dropIn(W.lineX(l.from) + 1.4f, l.from, W.spineYaw(l.from), l.speed);
            q.body = q.s.cur;
        }
    }

    void slip(const std::string& why) {
        slips++;
        remark = why;
    }
    static const char* fallRemark(const std::string& why) {
        if (why == "Under-rotated")
            return "Not enough air to finish that flip: tap right at the take-off";
        if (why == "Caught an edge")
            return "You landed across the slope: finish the turn sooner";
        if (why == "Still holding the board")
            return "Let go of the grab before you touch down";
        if (why == "Lost balance")
            return "Steer against the lean early, and hop off sooner";
        if (why == "Landed mid-trick")
            return "Let go of the grab sooner: a special has to be put away before the snow";
        return "You fell: keep further from whatever is in the way";
    }

    // once per tick, after the sim and the field
    void step(const Sim& s, const Input& in, const Field& f) {
        if (at < 0)
            return;
        if (state != GOING) {
            over += Sim::DT;
            return;
        }
        t += Sim::DT;
        const Lesson& l = lesson();
        const bool snowy = !s.air && s.grind < 0 && s.tumbleT <= 0;
        const bool fell = s.crashes > falls;
        falls = s.crashes;
        if (fell) {
            slip(fallRemark(s.call.a));
            if (at == LS_CARVE || at == LS_SWITCH)
                got = 0;
            stage = 0;
            if (at == LS_SPECIAL) // a fall puts the Aurora out: lend it again
                relight = true;
        }
        const bool left = !wasAir && s.air, down = wasAir && !s.air;
        wasAir = s.air;
        const bool landedClean = down && !fell && s.tumbleT <= 0;
        const bool scored = s.tricks > tricks && s.landedAgo < .05f;
        tricks = s.tricks;
        const bool sketchy = scored && s.pulse.trick < 0;
        leftMem = s.steerS < -.35f ? 1.5f : mx(0, leftMem - Sim::DT);
        rightMem = s.steerS > .35f ? 1.5f : mx(0, rightMem - Sim::DT);

        switch (at) {
        case LS_SPECIAL:
            if (s.specialsLanded > 0)
                got = 1;
            break;
        case LS_CARVE:
            turned |= (s.steerS < -.35f ? 1 : 0) | (s.steerS > .35f ? 2 : 0);
            if (s.nextGate > gate && gate >= 0) {
                if (s.gatesHit > hits) {
                    if (got < need() - 1 || turned == 3) // the last of them only for one who has turned both ways
                        got += 1;
                    else
                        remark = "Carve both left and right between the gates";
                } else {
                    if (got > 0 || turned)
                        slip(missSide(s));
                    got = 0;
                }
            }
            gate = s.nextGate;
            hits = s.gatesHit;
            break;
        case LS_TUCK:
            if (stage == 0) {
                if (s.tuckS > .7f && s.spd > 18.0f)
                    stage = 1, got = 1;
                else
                    got = .99f * sat(s.spd / 18.0f) * (s.tuckS > .5f ? 1.f : 0.f);
                if (in.brake > .5f && !braked && s.spd > 11)
                    braked = true, slip("Tuck first: the brake comes after the speed");
            } else if (s.spd < 8.4f) {
                if (s.brakeS > .4f)
                    got = 2;
                else
                    stage = 0, got = 0, slip("Use the brake to slow down");
            } else
                got = 1 + .99f * sat((18 - s.spd) / 9.6f) * sat(s.brakeS);
            break;
        case LS_JUMP: {
            float to = 1e9f, past = 0; // to the next lip ahead
            for (auto& k : KICKS) {
                float p, side;
                s.W->fromLip(k, s.p.x, s.p.z, p, side);
                if (std::fabs(side) < k.hw + .5f && p < 4 && -p < to)
                    to = -p, past = p;
            }
            if (left && s.popped) {
                if (to < 1e8f && past > -5.5f && past < 1.5f) {
                    if (crouch > .9f)
                        got += 1;
                    else
                        slip("Crouch for longer before the lip: hold it until you are fully down");
                } else if (to < 30)
                    slip("You let go too early: wait for the blue line");
            } else if (left && lipNear && !s.popped)
                slip(in.jump ? "You held on past the lip: let go at the blue line" : "Hold jump before the lip, then let go at the blue line");
            lipNear = !s.air && to < 6;
            if (!s.air)
                crouch = s.load;
            break;
        }
        case LS_GRAB:
            if (s.air) {
                grabbed = mx(grabbed, s.grabT);
            } else if (down) {
                if (landedClean && grabbed > .2f) {
                    got += 1;
                    if (sketchy)
                        slip("Let go of the grab a moment earlier");
                } else if (grabbed > 0 && !fell)
                    slip("Hold the grab a little longer, then let go before the snow");
                grabbed = 0;
            }
            break;
        case LS_SPIN:
            if (s.air)
                spun = mx(spun, std::fabs(s.spin));
            else if (down) {
                if (landedClean && spun > 2.4f) {
                    if (s.landed.err < .5f)
                        got += 1;
                    else
                        slip("Nearly: stop turning sooner so the board lands straight");
                } else if (spun > .7f && !fell)
                    slip("Keep turning until you are half way round at least");
                spun = 0;
            }
            break;
        case LS_FLIP:
            if (s.flips > flips && landedClean)
                got += 1;
            flips = s.flips;
            break;
        case LS_LINK:
            if (s.pressLinked && s.chain >= 2)
                got = 1;
            if (s.call.a == "Washed out" && s.call.t == 0)
                slip("You held the press too long: jump out of it after a second or so");
            break;
        case LS_BOOST:
            if (snowy && in.boost && s.boost > 0 && s.boosting)
                got += Sim::DT;
            break;
        case LS_RAILS:
            if (s.grind >= 0)
                rail = s.grindT;
            else if (rail > 0) {
                if (s.air && s.popped && rail > .5f)
                    got += 1;
                else if (!fell)
                    slip(rail > .5f ? "You rode off the end: jump to hop off before it" : "Stay on a little longer before you hop off");
                rail = 0;
            }
            break;
        case LS_SNOW:
            if (snowy && s.spd > 7 && (s.fore < -.5f || (keys && s.tuckS > .7f && s.spd > 11)))
                got += Sim::DT;
            if (s.fore > .6f && !warned)
                warned = true, slip("Weight forward digs the nose into powder: sit back");
            break;
        case LS_SWITCH:
            if (s.sw && s.stanceSet && snowy && s.spd > 4)
                got += Sim::DT;
            break;
        case LS_SHOVE:
            if (!f.r.empty() && s.barging && f.r[0].s.bumpT == 0)
                got += 1;
            else if (s.barging)
                slip("Too far away: get shoulder to shoulder first");
            break;
        }
        if (got >= need() - 1e-3f)
            got = need(), state = PASSED;
        else if (t >= l.secs || s.p.z >= l.to || s.phase != RIDE) {
            state = FAILED;
            if (remark.empty())
                remark = at == LS_SNOW && keys ? "Tuck and hold it, turning only a little" : l.again;
        }
    }

private:
    int falls = 0, gate = -1, hits = 0, turned = 0, stage = 0, tricks = 0, flips = 0;
    float leftMem = 0, rightMem = 0, crouch = 0, grabbed = 0, spun = 0, rail = 0;
    bool wasAir = false, lipNear = false, braked = false, warned = false;
    static const char* missSide(const Sim& s) {
        const int g = s.nextGate - 1;
        return g >= 0 && s.p.x > s.W->gates[g].x ? "You passed to the right of that gate: start the turn earlier" : "You passed to the left of that gate: start the turn earlier";
    }
};

// ---------------------------------------------------------------- a scripted rider that passes each lesson, for the tests
struct LessonRider {
    int phase = 0;
    float wait = 0;
    Input ride(const Sim& s, const LessonRun& run, const Field& f) {
        const World& W = *s.W;
        const Input a = autopilot(s, false);
        Input in;
        in.steer = a.steer;
        if (s.phase != RIDE || run.state != LessonRun::GOING)
            return in;
        wait += Sim::DT;
        // the next kicker, how far to its lip, and a line to the middle of it
        float to = 1e9f;
        const Kick* next = nullptr;
        for (auto& k : KICKS) {
            float past, side;
            W.fromLip(k, s.p.x, s.p.z, past, side);
            const float d = k.z - s.p.z;
            if (d > -1 && d < to && !(next && next->z == k.z && std::fabs(W.xc(k.z) + k.dx - s.p.x) > std::fabs(W.xc(k.z) + next->dx - s.p.x)))
                to = d, next = &k;
        }
        auto aim = [&](float x, float look) { in.steer = mx(-1, mn(1, wrapA(std::atan2(x - s.p.x, look) - s.yaw) * 3.2f)); };
        auto kickJump = [&] {
            if (next && to < 45 && !s.air) {
                aim(W.xc(next->z) + next->dx, mx(6.f, to));
                in.jump = to < 13 && to > 1.6f;
                if (to < 9)
                    in.steer *= .5f;
            }
        };
        switch (run.at) {
        case LS_SPECIAL: // grab, one tap of a flip button, and let go with time to put it away
            kickJump();
            if (s.air) {
                in.steer = 0;
                in.jump = s.airT > .15f && s.est - s.airT > .7f;
                in.flip = s.airT > .40f && s.airT < .46f ? -1.f : 0.f;
            }
            break;
        case LS_CARVE:
            break;
        case LS_TUCK:
            if (s.spd < 18.3f && phase == 0)
                in.up = 1;
            else
                phase = 1, in.brake = 1;
            break;
        case LS_JUMP:
            kickJump();
            break;
        case LS_GRAB:
            kickJump();
            if (s.air) {
                in.steer = 0;
                in.jump = s.airT > .08f && s.ttg > .35f;
            }
            break;
        case LS_SPIN:
            kickJump();
            if (s.air)
                in.steer = s.big && s.est > .9f && std::fabs(s.spin) < PI - 1.0f ? 1.f : 0.f;
            break;
        case LS_FLIP:
            kickJump();
            if (s.air) {
                in.steer = 0;
                in.flip = s.big && s.est > 1.0f && s.airT > .05f && s.airT < .09f ? -1.f : 0.f;
            }
            break;
        case LS_LINK: // hop with a half turn, press, and hop out of the press
        case LS_BOOST: {
            if (s.air) {
                in.steer = s.big && std::fabs(s.spin) < PI - 1.0f && s.est - s.airT > .25f ? 1.f : 0.f;
                wait = 0;
                if (phase == 1)
                    phase = 2;
                return in;
            }
            in.steer *= .5f;
            in.boost = run.at == LS_BOOST && s.boost > .05f;
            if (run.at == LS_LINK && s.linkOpen && s.chainT > 0 && !s.bridged) {
                in.up = in.brake = 1;
                in.jump = s.pressT > .2f && s.pressT < 1.05f;
                in.steer = 0;
            } else if (phase == 0) {
                if (s.groundT > .5f && s.spd > 9)
                    phase = 1, wait = 0;
            } else if (phase == 1) {
                in.jump = wait < .5f;
                if (wait > 1.f)
                    phase = 0;
            } else if (s.groundT > (run.at == LS_BOOST ? 2.2f : 4.f))
                phase = 0;
            if (run.at == LS_BOOST && s.spd > 17)
                in.brake = .4f;
            break;
        }
        case LS_RAILS:
            if (s.grind >= 0) {
                in.steer = mx(-1, mn(1, -(2.4f * s.bal + .9f * s.balV)));
                in.jump = s.grindT > .65f && s.grindT < .95f;
            } else if (s.air)
                in.steer = 0;
            break;
        case LS_SNOW:
            if (run.keys)
                in.up = 1;
            else
                in.lean = -1;
            break;
        case LS_SWITCH:
            in.stance = !s.stanceSet && s.groundT > .5f && wait > .6f && !s.air;
            if (in.stance)
                wait = 0;
            in.steer *= .7f;
            if (s.spd > 13)
                in.brake = .5f;
            break;
        case LS_SHOVE:
            if (!f.r.empty()) {
                const V3 d = f.r[0].s.p - s.p;
                const float l = dot(d, rightOf(s.dir));
                in.steer = mx(-1, mn(1, a.steer * .6f + (std::fabs(l) > 1.4f ? (l - (l > 0 ? 1.2f : -1.2f)) * .25f : 0.f)));
                if (s.besideT < .05f && s.bargeT > 1.2f && wait > .3f)
                    in.flip = (float)s.beside, wait = 0;
            }
            break;
        }
        return in;
    }
};

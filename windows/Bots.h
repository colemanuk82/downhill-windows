// DOWNHILL - the lazy and the greedy riders: each tries to get something for nothing, and --test-bots fails if one does.
#pragma once
#include <cstdio>
#include <cstring>
#include "../src/Field.h"

namespace bots {
enum Kind { NOTHING, TUCK, TIDY, GOOD, SPAM, SPAM_ONLY, CARELESS, NOSE, BACK, ROCKS, FLAT, SWITCH, SWAPS, NBOT };
static const char* const NAMES[NBOT] = {"no input", "tuck only", "tidy", "very good", "tidy+presses", "presses only", "holds spin+grab",
                                        "stick forward", "stick back", "rocks the stick", "tidy, no lean", "tidy, switch", "swaps stance"};
struct Bot {
    int kind;
    float since = 9; // seconds since the last landing
    bool was = false;
    Input operator()(const Sim& s) {
        Input in;
        if (s.phase != RIDE || kind == NOTHING)
            return in;
        if (kind == TUCK) {
            in.up = 1;
            return in;
        }
        // against the clock tidy is riding the line and no more, and a flip is time in the air
        in = autopilot(s, kind != SPAM_ONLY && !((kind == TIDY || kind == SWITCH) && s.contest()), 0, kind == GOOD && !s.contest());
        if (kind == NOSE || kind == BACK)
            in.lean = kind == NOSE ? 1.f : -1.f;
        if (kind == ROCKS) // hard over one way then the other, for ever
            in.lean = std::fmod((float)s.time, 2.4f) < 1.2f ? 1.f : -1.f;
        if (kind == FLAT)
            in.lean = 0;
        if (kind == SWITCH) // careful, and switch from the top: pressed again whenever something has turned him back
            in.stance = !s.sw && !s.air && std::fmod((float)s.time, 1.f) < .5f;
        if (kind == SWAPS) // to and fro for ever
            in.stance = std::fmod((float)s.time, 2.f) < .3f;
        if (kind == GOOD && !s.air && s.grind < 0 && s.boost > .2f && std::fabs(in.steer) < .3f
            && (s.nextGate >= NGATE || s.W->gates[s.nextGate].z - s.p.z > 35)) // a good rider saves it for between the gates
            in.boost = true;
        if (was && !s.air)
            since = 0;
        was = s.air;
        since += Sim::DT;
        if (kind == SPAM_ONLY)
            in.jump = false; // no pops either: what the hill gives, and the two triggers
        if ((kind == SPAM || kind == SPAM_ONLY) && !s.air && s.grind < 0 && s.spd > 7 && !in.jump) {
            // presses only: on and off for ever. Added to a good run: one press after each landing, to link it
            const bool hold = kind == SPAM_ONLY ? std::fmod((float)s.time, 1.05f) < .95f : since > .1f && since < 1.05f;
            if (hold)
                in.up = in.brake = 1;
        }
        if (kind == CARELESS && s.air && s.big)
            in.steer = 1, in.jump = true;
        return in;
    }
};
struct Run {
    Sim s;
    int jumps = 0, falls = 0; // big airs, and those that ended on the floor
    float time() const { return s.clock + s.penalty; }
};
static Run ride(World& W, int kind, int play) {
    Run r;
    Sim& s = r.s;
    s.play = play;
    s.deep = true;
    s.reset(&W);
    s.start();
    Bot bot{kind};
    bool air = false;
    for (int i = 0; s.phase == RIDE && i < 120 * 800; i++) {
        const bool big = s.air && s.big;
        const int c = s.crashes;
        s.step(bot(s));
        if (air && !s.air && s.grind < 0) { // back on the snow: a rail forgives a late hand
            r.jumps++;
            r.falls += s.crashes > c;
        }
        air = big;
        s.stamps.clear();
        s.pulse = Pulse();
    }
    return r;
}
struct Raced {
    int place = 0, knocks = 0, home = 0, down = 0, grudges = 0;
    float time = 0, best = 0, worst = 0;
    int passes = 0;          // places changing hands around him
    float ridden = 0;        // rival seconds on the hill, for how often they fall
    int early = 0;           // rival falls in the first six seconds
    float near = 0, towed = 0; // the typical gap to the others at the line, s; seconds spent in a slipstream
};
static Raced race(World& W, int kind, int level) {
    Sim me;
    me.play = PLAY_RACE;
    me.deep = true;
    me.reset(&W);
    Field f;
    f.begin(&W, me, PLAY_RACE, level);
    Bot bot{kind};
    Raced r;
    int ahead[NRIVAL] = {}; // 1 he is ahead of the bot, -1 behind, 0 not yet told apart
    for (int i = 0; me.phase != DONE && i < 120 * 800; i++) {
        me.step(bot(me));
        f.step(me, Sim::DT);
        r.knocks += f.bumped >= 0;
        r.towed += me.draft > .5f ? Sim::DT : 0.f;
        for (auto& q : f.r) {
            r.ridden += q.s.phase == RIDE ? Sim::DT : 0.f;
            r.early += q.s.crashes && q.s.clock < 6 && q.ridden < 1 ? 1 : 0;
        }
        for (size_t k = 0; k < f.r.size() && me.clock > 6; k++) { // the scramble off the line is not a pass
            const float d = f.r[k].s.p.z - me.p.z;
            if (std::fabs(d) > 1) {
                const int now = d > 0 ? 1 : -1;
                r.passes += ahead[k] && ahead[k] != now && std::fabs(d) < 12;
                ahead[k] = now;
            }
        }
        me.stamps.clear();
        me.pulse = Pulse();
    }
    const auto o = f.order(me);
    {
        std::vector<float> g;
        float mine = 0;
        for (auto& s : o)
            if (s.who < 0)
                mine = s.time;
        for (auto& s : o)
            if (s.who >= 0)
                g.push_back(std::fabs(s.time - mine));
        std::sort(g.begin(), g.end());
        r.near = g.empty() ? 0 : g[g.size() / 2];
    }
    for (size_t i = 0; i < o.size(); i++)
        if (o[i].who < 0)
            r.place = (int)i + 1;
    r.time = me.clock;
    r.best = o.front().time, r.worst = o.back().time;
    for (auto& q : f.r)
        r.down += q.s.crashes, r.grudges += q.grudge;
    return r;
}
// how far the line turns, added up, in radians: under one and there is nothing to steer for
static float turning(const World& W) {
    float sum = 0, was = W.spineYaw(10);
    for (float z = 30; z < Z_FINISH; z += 20) {
        const float a = W.spineYaw(z);
        sum += std::fabs(wrapA(a - was));
        was = a;
    }
    return sum;
}
// Every bot on the course that is loaded. Returns the number of checks that failed.
static int test(World& W) {
    int fail = 0;
    auto check = [&](bool ok, const char* what, const std::string& detail) {
        printf("%s  %-34s %s\n", ok ? "pass" : "FAIL", what, detail.c_str());
        fail += !ok;
    };
    auto say = [](const char* f, auto... a) {
        char b[256];
        snprintf(b, sizeof b, f, a...);
        return std::string(b);
    };
    Par par;
    par.measure(W);
    const bool pipe = CO.mode == MODE_PIPE, bends = !pipe && CO.mode != MODE_AIR && turning(W) > 1.f;
    const bool trial = canPlay(PLAY_TRIAL, W), slalom = canPlay(PLAY_SLALOM, W), racing = canPlay(PLAY_RACE, W);
    printf("      against the clock: %.1f s landing tricks, %.1f s plain\n", par.race, par.plain);
    printf("      the line turns %.1f rad in all\n", turning(W));
    printf("%s: par %.1f s, %ld points; gold %ld, silver %ld, bronze %ld; trial %.1f / %.1f / %.1f\n", CO.id.c_str(), par.race, par.score, par.target(1),
           par.target(2), par.target(3), par.limit(PLAY_TRIAL, 1), par.limit(PLAY_TRIAL, 2), par.limit(PLAY_TRIAL, 3));
    Run score[NBOT], clock[NBOT];
    for (int k = 0; k < NBOT; k++) {
        score[k] = ride(W, k, PLAY_SCORE);
        const Sim& s = score[k].s;
        printf("      %-16s score %7ld (medal %d)  %2d/%d gates  %d falls, %d of %d jumps  %.1f s", NAMES[k], s.score, par.medal(PLAY_SCORE, 0, s.score), s.gatesHit, NGATE,
               s.crashes, score[k].falls, score[k].jumps, s.clock);
        if (trial) {
            clock[k] = ride(W, k, PLAY_TRIAL);
            printf("   trial %.1f s (medal %d, %.0f s fined)", clock[k].time(), clock[k].s.phase == DONE ? par.medal(PLAY_TRIAL, clock[k].time(), 0) : 0, clock[k].s.fined);
        }
        printf("\n");
    }
    auto medal = [&](int k) { return clock[k].s.phase == DONE ? par.medal(PLAY_TRIAL, clock[k].time(), 0) : 0; };
    auto points = [&](int k) { return par.medal(PLAY_SCORE, 0, score[k].s.score); };
    { // the special meter is a thing to be built up to: nothing held down or mashed gets there
        std::string lit;
        for (int k : {(int)NOTHING, (int)TUCK, (int)SPAM_ONLY, (int)CARELESS})
            if (score[k].s.auroras || score[k].s.specialsLanded)
                lit += std::string(NAMES[k]) + " ";
        std::string all;
        for (int k = 0; k < NBOT; k++)
            all += std::to_string(score[k].s.auroras) + "/" + std::to_string(score[k].s.specialsLanded) + " ";
        printf("      Auroras/specials by bot: %s\n", all.c_str());
        check(lit.empty(), "no special for the lazy or greedy", say("%s", lit.empty() ? "none" : lit.c_str()));
    }
    check(points(NOTHING) == 0 && (!trial || medal(NOTHING) == 0), "doing nothing wins nothing", say("score medal %d, trial medal %d", points(NOTHING), trial ? medal(NOTHING) : 0));
    if (!pipe) { // the stance button: a real choice, and nothing for fiddling with it
        const Sim &n = score[TIDY].s, &w = score[SWITCH].s, &f = score[SWAPS].s;
        // a run's score swings by a quarter on which gates it happens to make, so these bars are wide
        check(w.score >= n.score * 108 / 100 && w.score <= n.score * 170 / 100, "switch is worth more", say("%ld against %ld, %+.0f%%", w.score, n.score, 100.f * ((float)w.score / (float)std::max(1L, n.score) - 1)));
        { // the same hard carve at speed, held: fine the natural way round, and the wrong edge catches switch
            int fell[2] = {};
            for (int other = 0; other < 2; other++) {
                Sim s;
                s.deep = true;
                s.reset(&W);
                s.start();
                s.dropIn(W.lineX(250), 250, W.spineYaw(250), 20);
                for (int i = 0; i < 240 && !fell[other]; i++) {
                    Input in{};
                    in.stance = other && i == 0;
                    in.steer = i < 120 ? 1.f : -1.f;
                    in.up = 1; // keeps the speed on
                    s.catchT = i == 1 && other ? 1.f : s.catchT; // part of the way there already
                    s.step(in);
                    fell[other] = s.crashes;
                }
            }
            check(fell[1] && !fell[0], "and harder to ride", say("switch fell %d, natural %d", fell[1], fell[0]));
        }
        if (trial)
            check(clock[SWITCH].time() > clock[TIDY].time(), "and slower against the clock", say("%.1f s against %.1f s", clock[SWITCH].time(), clock[TIDY].time()));
        check(f.score <= std::max(w.score, n.score) * 130 / 100, "swapping to and fro earns nothing", say("%ld against %ld and %ld", f.score, n.score, w.score));
    }
    { // the stick does what it says, and leaving it pushed somewhere is no way to win
        long best = 0;
        float fast = 1e9f;
        for (int k : {NOSE, BACK, ROCKS}) {
            best = std::max(best, score[k].s.score);
            if (trial && clock[k].s.phase == DONE)
                fast = mn(fast, clock[k].time());
        }
        // what a run scores swings with the gates it happens to make, so the bar is the best honest run here
        check(best <= std::max(par.score, score[FLAT].s.score) * 112 / 100, "the stick held over scores no more", say("%ld against %ld", best, std::max(par.score, score[FLAT].s.score)));
        if (trial && bends)
            check(fast > par.limit(PLAY_TRIAL, 1), "nor wins against the clock", say("%.1f s, gold %.1f", fast, par.limit(PLAY_TRIAL, 1)));
        const int day = SNOWDAY;
        float gone[2][3];
        const Rough laid = W.rough; // this weighs ice against powder: not the worn line, which scrapes both
        W.rough.clear();
        for (int d = 0; d < 2; d++) {
            SNOWDAY = d ? SNOW_POWDER : SNOW_ICY;
            for (int k = 0; k < 3; k++) {
                Sim s;
                s.deep = true;
                s.reset(&W);
                s.start();
                s.dropIn(W.lineX(200), 200, W.spineYaw(200), 14);
                float way = 0; // ground covered: how far down the hill depends on the line too
                for (int i = 0; i < 120 * 3; i++) {
                    Input in{}; // nothing but the weight
                    in.lean = k == 1 ? .8f : k == 2 ? -.8f : 0;
                    s.step(in);
                    way += s.spd / 120;
                }
                gone[d][k] = way;
            }
        }
        SNOWDAY = day;
        W.rough = laid;
        check(gone[0][1] > gone[0][0] && gone[0][2] < gone[0][0] + .1f && gone[1][2] > gone[1][1], "weight forward on ice, back in powder",
              say("ice: flat %.1f, forward %.1f, back %.1f; powder: forward %.1f, back %.1f", gone[0][0], gone[0][1], gone[0][2], gone[1][1], gone[1][2]));
    }
    if (slalom) {
        const Run n = ride(W, NOTHING, PLAY_SLALOM);
        check(n.s.phase != DONE || par.medal(PLAY_SLALOM, n.time(), 0) == 0, "nor in the slalom", say("%.1f s", n.time()));
    }
    if (trial && bends)
        check(medal(TUCK) == 0 || medal(TUCK) == 3, "tucking alone is bronze at best", say("%.1f s, medal %d", clock[TUCK].time(), medal(TUCK)));
    check(points(TUCK) == 0, "tucking alone scores nothing", say("%ld points", score[TUCK].s.score));
    if (!pipe)
        check(points(SPAM_ONLY) == 0, "presses alone are not a run", say("%ld points, bronze %ld", score[SPAM_ONLY].s.score, par.target(3)));
    if (!pipe && CO.mode != MODE_AIR) {
        // what the presses themselves brought: the two rides take different lines, so their totals say little
        const Sim& s = score[SPAM].s;
        const float more = (float)s.pressScore / (float)std::max(1L, s.score - s.pressScore);
        check(more > .01f && more < .18f, "presses add a little, no more", say("%.1f%% of the run", 100 * more));
    }
    if (score[CARELESS].jumps >= 3)
        check(score[CARELESS].falls * 3 >= score[CARELESS].jumps, "a held grab ends on the floor", say("%d of %d jumps", score[CARELESS].falls, score[CARELESS].jumps));
    check(score[TIDY].s.phase == DONE && score[TIDY].s.crashes <= 1, "careful riding stays up", say("%d falls", score[TIDY].s.crashes));
    check(points(TIDY) >= 1 && points(TIDY) != 1, "tidy riding: a medal, not gold", say("medal %d", points(TIDY)));
    if (!par.flat) // where flips buy little the machine has nothing better than tidy to show
        check(points(GOOD) == 1, "a very good run: gold", say("%ld against %ld", score[GOOD].s.score, par.target(1)));
    if (trial)
        check((medal(TIDY) == 2 || medal(TIDY) == 3) && medal(GOOD) == 1, "against the clock, the same", say("tidy %.1f s medal %d, very good %.1f s medal %d", clock[TIDY].time(), medal(TIDY), clock[GOOD].time(), medal(GOOD)));
    if (slalom || trial) { // the respawn button, leant on and used after a fall: it must never be a way to get there sooner or score again
        const int k = trial ? PLAY_TRIAL : PLAY_SCORE;
        auto with = [&](int when, int& taken) { // 0 never, 1 at set places down the hill, 2 the moment he falls
            Sim s;
            s.play = k;
            s.deep = true;
            s.reset(&W);
            s.start();
            Bot bot{TIDY};
            float next = 200;
            taken = 0;
            int falls = 0, owed = 0;
            for (int i = 0; s.phase == RIDE && i < 120 * 1200; i++) { // long hills, and time lost on purpose
                s.step(bot(s));
                owed += s.crashes > falls;
                falls = s.crashes;
                if (when == 1 && s.p.z > next && s.respawn())
                    taken++, next += 200;
                if (when == 2 && owed && s.respawn())
                    taken++, owed = 0;
                s.stamps.clear();
                s.pulse = Pulse();
            }
            return s;
        };
        int n = 0, m = 0, none = 0;
        const Sim plain = with(0, none), often = with(1, n);
        check(n > 0 && often.phase == DONE && often.clock > plain.clock + n * 1.f && often.score <= plain.score * 103 / 100, "respawn gains neither time nor score",
              say("%.1f s and %ld with %d of them, %.1f s and %ld without", often.clock, often.score, n, plain.clock, plain.score));
        // and straight after being put down, which is when it is most wanted
        float lost = 1e9f, where = 0;
        for (float at = 150; at < Z_FINISH * .8f; at += 170) {
            float t[2] = {};
            bool had = false;
            for (int use = 0; use < 2; use++) {
                Sim s;
                s.play = k;
                s.deep = true;
                s.reset(&W);
                s.start();
                Bot bot{TIDY};
                bool fell = false;
                for (int i = 0; s.phase == RIDE && i < 120 * 420; i++) {
                    s.step(bot(s));
                    if (!fell && s.p.z > at && !s.air && s.grind < 0) {
                        s.crash("Put down");
                        fell = s.tumbleT > 0;
                        if (fell && use)
                            had = s.respawn();
                    }
                    s.stamps.clear();
                    s.pulse = Pulse();
                }
                t[use] = s.clock;
            }
            if (had && t[1] - t[0] < lost)
                lost = t[1] - t[0], where = at;
        }
        // being set straight before a gate can give back a second against a rider left to scramble, and no more than that
        check(lost > -2.f, "nor after a fall", say("the best it did was %.1f s worse, at %.0f m", lost, where));
    }
    if (racing) {
        { // side by side on the snow: a barge with the stick over puts him down, riding alongside does not
            bool fell[2];
            for (int barge = 0; barge < 2; barge++) {
                Sim a, b;
                for (Sim* s : {&a, &b}) {
                    s->deep = true;
                    s->play = PLAY_RACE;
                    s->reset(&W);
                    s->start();
                    s->dropIn(W.xc(150), 150, W.spineYaw(150), 20);
                    s->invuln = 0;
                    s->bumpT = 9;
                }
                b.rival = true;
                const V3 rt = rightOf(a.dir);
                b.p.x += rt.x * .7f, b.p.z += rt.z * .7f;
                if (barge) {
                    a.steerS = 1;
                    a.dir += std::fabs(wrapA(std::atan2(rt.x, rt.z) - a.dir - .2f)) < std::fabs(wrapA(std::atan2(rt.x, rt.z) - a.dir + .2f)) ? .2f : -.2f;
                }
                Field::knock(a, b);
                fell[barge] = b.crashes > 0;
            }
            check(fell[1] && !fell[0], "a barge puts a rival down", say("barged %d, alongside %d", fell[1], fell[0]));
        }
        { // an arm out: off balance the first time, down if caught again before he has steadied himself, and nothing from too far off or the wrong side
            auto shoved = [&](float away, float way, int times) {
                Field f;
                f.W = &W;
                Sim a;
                f.r.resize(1);
                Sim& b = f.r[0].s;
                for (Sim* s : {&a, &b}) {
                    s->deep = true;
                    s->play = PLAY_RACE;
                    s->reset(&W);
                    s->start();
                    s->dropIn(W.xc(150), 150, W.spineYaw(150), 20);
                    s->invuln = 0;
                }
                b.rival = true;
                const V3 rt = rightOf(a.dir);
                b.p.x += rt.x * away, b.p.z += rt.z * away;
                a.topples = true;
                float dir = b.dir;
                for (int k = 0; k < times; k++) {
                    a.barging = true;
                    a.barge = way > 0 ? 1 : -1;
                    f.elbow(a);
                }
                return (b.crashes > 0) * 2 + (std::fabs(b.dir - dir) > .1f);
            };
            const int once = shoved(1.4f, 1, 1), twice = shoved(1.4f, 1, 2), far = shoved(3, 1, 2), wrong = shoved(1.4f, -1, 2);
            check(once == 1 && twice >= 2 && !far && !wrong, "a shove knocks him off his line, two put him down", say("%d %d %d %d", once, twice, far, wrong));
        }
        { // shoving and felling pay: points where the score counts, turbo where it does not, less each time on the same one
            auto rig = [&](int play, Field& f, Sim& a) {
                f.W = &W;
                f.r.resize(1);
                for (Sim* s : {&a, &f.r[0].s}) {
                    s->deep = true;
                    s->play = play;
                    s->reset(&W);
                    s->start();
                    s->dropIn(W.xc(150), 150, W.spineYaw(150), 20);
                    s->invuln = 0;
                }
                f.r[0].s.rival = true;
                a.boost = a.glowM = 0;
            };
            Field f, g;
            Sim a, b;
            rig(PLAY_SCORE, f, a);
            f.felled(a, 0, false);
            const long shove = a.score;
            f.r[0].paid = 0;
            const bool went = f.floorRider(a, 0);
            const long down = a.score - shove;
            const bool named = a.call.a.size() > 5 && a.call.a.substr(a.call.a.size() - 5) == " down";
            check(shove == Field::SHOVE_PTS && went && down == Field::DOWN_PTS && a.glowM > .2f && a.boost == 0 && named && f.floored == 1,
                  "a shove pays 500 and a knockdown 2,500", say("%ld %ld, glow %.2f, %s", shove, down, a.glowM, a.call.a.c_str()));
            check(!f.floorRider(a, 0) && f.floored == 1, "he cannot be felled while he is down", "");
            for (int i = 0; i < 6; i++)
                f.felled(a, 0, true);
            check(a.score <= Field::SHOVE_PTS + Field::DOWN_PTS * 2, "the same one over and over stops paying", say("%ld", a.score));
            rig(PLAY_RACE, g, b);
            g.felled(b, 0, true);
            check(b.score == 0 && b.boost > .25f && b.glowM > .15f, "in a race it is turbo and glow, not points", say("%ld, %.2f, %.2f", b.score, b.boost, b.glowM));
            const float was = g.r[0].s.spd;
            g.hinder(0, .5f, 1.f);
            check(g.r[0].s.spd < was * .6f && g.r[0].s.wobble >= 1, "a rival can be slowed and set wobbling", say("%.1f to %.1f", was, g.r[0].s.spd));
        }
        float ridden = 0;
        int falls = 0, early = 0;
        for (int lv = 1; lv < NLEVELS; lv++)
            for (int k : {NOTHING, TUCK, TIDY, GOOD}) {
                const Raced r = race(W, k, lv);
                if (k == TIDY || k == GOOD) // while the player is riding among them
                    ridden += r.ridden, falls += r.down, early += r.early;
                printf("      %-16s %-16s place %d  %.1f s (field %.1f to %.1f)  %d knocks, %d rival falls, %d grudges, %d passes, gap %.1f s, towed %.0f s\n", NAMES[k], LEVEL_NAMES[lv], r.place, r.time, r.best, r.worst,
                       r.knocks, r.down, r.grudges, r.passes, r.near, r.towed);
                if (lv == 1 && k == TIDY && bends)
                    check(r.place <= 4 && r.near < 4 && r.passes >= 3, "a middling rider is in a race", say("place %d, gap %.1f s, %d passes", r.place, r.near, r.passes)); // a win by a whisker happens
                if (k == GOOD)
                    check(r.best > par.race * .92f, "no rival outrides what can be done", say("quickest %.1f s, par %.1f", r.best, par.race));
                if (lv == 1 && (k == NOTHING || (k == TUCK && bends)))
                    check(r.place > 1, "no quick race without riding it", say("%s came %d", NAMES[k], r.place));
            }
        const float each = ridden / std::max(1, falls);
        check(each > 40 && each < 85 && !early, "rivals fall now and then", say("%d falls, one in %.0f s of riding, %d off the line", falls, each, early));
    }
    if (W.rough.on()) { // the bumps and ruts (Rough.h)
        int blocked = 0, rode = 0, tidyFell = 0, suffered = 0;
        float least = 1e9f;
        for (auto& q : W.rough.patches) {
            printf("      %s at %.0f to %.0f m, %.0f to %+.0f across, %.0f cm, round at %+.1f\n", q.wash ? "washboard" : "moguls", q.z0, q.z1, q.d0, q.d1, q.amp * 100, q.clean);
            for (float z = q.z0; z <= q.z1; z += 1) { // 3.5 m of smooth, empty snow inside the edges
                for (float d = q.clean - 1.75f; d <= q.clean + 1.75f; d += .25f)
                    blocked += std::fabs(d) > W.hw(z) + .1f || W.rough.bumps(d, z) > 0;
                for (auto& o : W.obst)
                    blocked += std::fabs(o.z - z) < .5f + o.r && std::fabs(o.x - W.xc(z) - q.clean) < 1.75f + o.r;
            }
            auto through = [&](bool tuck) { // from 40 m up the hill at a good speed: the machine, and a tuck aimed straight at it
                Sim s;
                s.deep = true;
                s.reset(&W);
                s.start();
                const float z = q.z0 - 40, x = tuck ? W.xc(q.z0) + .5f * (q.d0 + q.d1) : W.lineX(z);
                while (s.nextGate < NGATE && W.gates[s.nextGate].z <= z)
                    s.nextGate++;
                s.dropIn(x, z, tuck ? W.spineYaw(z) : std::atan2(W.lineX(z + 4) - x, 4.f), 21);
                float shook = 0;
                for (int i = 0; s.phase == RIDE && s.p.z < q.z1 + 5 && i < 120 * 30; i++) {
                    Input in = autopilot(s, false);
                    if (tuck) { // held at the middle of the patch, stick almost still
                        const float want = std::atan2(W.xc(s.p.z + 14) + .5f * (q.d0 + q.d1) - s.p.x, 14.f);
                        in = Input();
                        in.up = 1;
                        in.steer = mx(-.2f, mn(.2f, wrapA(want - s.yaw) * 2));
                    }
                    s.step(in);
                    shook = mx(shook, mx(s.wobble, s.crashes ? 2.f : 0.f));
                    s.stamps.clear();
                    s.pulse = Pulse();
                }
                if (!tuck) {
                    least = mn(least, s.spd);
                    tidyFell += s.crashes;
                } else {
                    suffered += shook > 0;
                    printf("      tuck: shook %.1f at %.0f, %.0f km/h, z %.0f\n", shook, q.z0, s.spd * 3.6f, s.p.z);
                }
            };
            through(false);
            through(true);
            rode++;
        }
        for (auto& r : W.rough.ruts)
            printf("      rut at %.0f to %.0f m, %+.1f off the line, %.0f cm deep\n", r.z0, r.z1, r.off, r.deep * 100);
        check(CO.mode == MODE_AIR || !W.rough.patches.empty(), "there are bumps", say("%d patches, %d ruts", (int)W.rough.patches.size(), (int)W.rough.ruts.size()));
        check(blocked == 0, "a way round every patch", say("%d spots blocked", blocked));
        if (rode) {
            check(tidyFell == 0, "careful riding gets by them", say("%d falls", tidyFell));
            check(suffered * 4 >= rode * 3, "a tuck straight in suffers", say("%d of %d", suffered, rode));
        }
    }
    return fail;
}
} // namespace bots

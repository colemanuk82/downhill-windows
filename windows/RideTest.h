// The turbo and the gates, checked on whatever mountain is up. Included by Game.cpp after check().

// drop him on the line z down at a pace, under the player's own rules, with a full meter
static Sim turboRider(World& W, float z, float pace, int play = PLAY_FREE) {
    Sim s;
    s.deep = true;
    s.play = play;
    s.reset(&W);
    s.start();
    if (CO.open) {
        const float x = W.open.ways.empty() ? W.xc(z) : W.open.x(0, z);
        s.dropIn(x, z, W.open.ways.empty() ? 0.f : W.open.yaw(0, z), pace);
    } else
        s.dropIn(W.lineX(z), z, W.spineYaw(z), pace);
    s.boost = 1;
    return s;
}
static Input turboInput(const Sim& s, bool held) {
    Input in = autopilot(s, false);
    in.boost = held;
    in.jump = false;
    in.brake = 0;
    return in;
}
static void turboTest(World& W) {
    auto step = [](Sim& s, const Input& in) {
        s.step(in);
        s.stamps.clear();
    };
    // the kick: two riders from the same spot, one of them presses
    float least = 99, most = 0;
    int tried = 0;
    for (float at = .1f; at < .8f && tried < 4; at += .03f) {
        Sim a = turboRider(W, Z_FINISH * at, 18), b = a;
        bool ground = true;
        for (int i = 0; i < 40; i++) {
            step(a, turboInput(a, false));
            step(b, turboInput(b, true));
            ground &= !a.air && !b.air && a.tumbleT <= 0 && b.tumbleT <= 0 && a.grind < 0 && b.grind < 0;
        }
        if (!ground)
            continue; // a lip or a rail just there: somewhere else
        tried++, at += .14f;
        least = mn(least, b.spd - a.spd), most = mx(most, b.spd - a.spd);
    }
    check(tried >= 2 && least > 4.8f && most < 7.8f, "the turbo kicks within a third of a second", "%.1f to %.1f m/s", least, most);
    // and pulls him away from a crawl, whatever is under him
    {
        Sim s = turboRider(W, Z_FINISH * .3f, 2);
        for (int i = 0; i < 240; i++)
            step(s, turboInput(s, true));
        check(s.spd > (CO.mode == MODE_PIPE ? 8 : 16), "and gets him away from a crawl", "%.0f km/h after 2 s", s.spd * 3.6f);
        Sim u = turboRider(W, Z_FINISH * .4f, 9);
        u.dir = u.yaw = wrapA(u.dir + PI); // straight back up the hill
        const float y = u.p.y;
        for (int i = 0; i < 180; i++) {
            Input in;
            in.boost = true;
            step(u, in);
        }
        check((u.spd > 8 && u.p.y > y + 1) || u.spd > 12 || u.tumbleT > 0 || u.air, "and up a slope", "%.0f km/h, %+.1f m", u.spd * 3.6f, u.p.y - y);
    }
    // a full meter's length, on the snow
    {
        float each = 0, spent = 0;
        for (float at = .2f; at < .8f && each == 0; at += .07f) {
            Sim s = turboRider(W, Z_FINISH * at, 15);
            int ground = 0;
            for (int i = 0; i < 120 * 12 && (i < 2 || s.burning); i++) {
                const bool on = !s.air && s.grind < 0;
                step(s, turboInput(s, true));
                ground += on;
            }
            if (s.burnSpent >= .99f) // the whole of it went: else a fall or the edge of the mountain cut it short, so somewhere else
                spent = s.burnSpent, each = ground * Sim::DT / spent;
        }
        check(each > 2.5f && each < 3.05f, "a full meter burns for 2.5 to 3 s", "%.2f s on the snow, %.2f spent", each, spent);
    }
    // tapping: every burn costs NITRO_MIN at least, so there are only so many, and none is free
    {
        Sim s = turboRider(W, Z_FINISH * .2f, 15);
        int kicks = 0;
        float won = 0;
        for (int i = 0; i < 120 * 10 && !s.crashes; i++) {
            const float had = s.boost;
            step(s, turboInput(s, i % 30 == 0));
            won += mx(0, s.boost - had);
            kicks += s.pulse.nitro;
            s.pulse = Pulse();
        }
        check(kicks >= 1 && kicks * Sim::NITRO_MIN <= 1 + won - s.boost + .02f, "tapping buys no free kicks", "%d kicks, %.2f of the meter gone", kicks, 1 + won - s.boost);
        Sim d = turboRider(W, Z_FINISH * .2f, 15);
        d.boost = Sim::NITRO_MIN * .6f;
        step(d, turboInput(d, true));
        check(!d.pulse.nitro && d.kickLeft == 0, "and the dregs push without a kick", "%.2f left", d.boost);
    }
}
// Ridden from top to bottom spending the meter every time it is full, and filled again a few seconds after it runs out
static void turboRunTest(World& W) {
    auto run = [&](bool turbo, int way) {
        Sim s;
        s.deep = true;
        s.play = CO.open ? PLAY_TRIAL : PLAY_SCORE;
        s.way = way;
        s.dropAtTop = std::clamp(way, 0, std::max(0, (int)CO.dropAts.size() - 1));
        s.reset(&W);
        s.start();
        float dry = 0, top = 0;
        for (int i = 0; s.phase == RIDE && i < 120 * 900; i++) {
            Input in = autopilot(s, true);
            dry = s.boost <= 0 ? dry + Sim::DT : 0;
            if (turbo && dry > 4)
                s.boost = 1;
            in.boost = turbo && (s.burning || s.boost >= .999f);
            if (in.boost && std::fabs(in.steer) < .25f)
                in.brake = 0; // the test rider scrubs at his old top speed, which would put it out
            const int c = s.crashes;
            const int q = s.respawns;
            s.step(in);
            if (turbo && s.respawns > q)
                printf("      z %4.0f  brought back\n", s.p.z);
            if (turbo && s.crashes > c)
                printf("      z %4.0f  down at %.0f km/h: %s\n", s.p.z, top * 3.6f, s.call.a.c_str());
            if (!s.air && s.grind < 0)
                top = mx(top, s.spd);
            s.stamps.clear();
            s.pulse = Pulse();
        }
        s.maxSpeed = top; // on the snow: falling off a drop is not the turbo's doing
        return s;
    };
    const Sim plain = run(false, 0), fast = run(true, 0);
    printf("      top speed %.0f km/h, with the turbo %.0f km/h; %.1f s and %.1f s\n", plain.maxSpeed * 3.6f, fast.maxSpeed * 3.6f, plain.clock, fast.clock);
    check(fast.phase == DONE && fast.crashes + fast.respawns <= plain.crashes + plain.respawns + 3, "finished, spending it whenever it is full", "%d falls, %d rescues (%d and %d without)",
          fast.crashes, fast.respawns, plain.crashes, plain.respawns);
    // an open face is ridden on the brake and in the air: the straight line below is the measure there
    check((CO.open || fast.maxSpeed > mn(plain.maxSpeed * 1.2f, 41.f)) && fast.maxSpeed < 56, "and much the faster for it", "%.0f%% up", 100 * (fast.maxSpeed / plain.maxSpeed - 1));
}
// The five letters pay once a run, a flat sum and a full meter
static void wordTest(World& W) {
    Goals g;
    g.plan(W);
    if (g.letters.empty())
        return;
    Sim s;
    s.deep = true;
    s.play = PLAY_SCORE;
    s.reset(&W);
    s.start();
    auto begin = [&](Goals& on) {
        on.begin(s);
        on.lettersElse = NLETTER - (int)on.letters.size(); // those on the stages above
        s.score = 0, s.boost = 0;
    };
    int paid = 0;
    auto take = [&](Goals& on, size_t k) {
        s.p = on.letters[k] - UP;
        on.step(s);
        on.payWord(s);
        paid += on.wordNow;
    };
    const size_t n = g.letters.size();
    begin(g);
    for (size_t k = 0; k + 1 < n; k++)
        take(g, k);
    check(!paid && s.score == 0 && s.boost == 0, "four letters pay nothing", "%ld", s.score);
    take(g, n - 1);
    check(paid == 1 && s.score == Goals::WORD_BONUS && s.boost == 1 && g.wordPaid && g.wordAge == 0, "the fifth pays the bonus and fills the meter", "%ld", s.score);
    for (size_t k = 0; k < n; k++)
        take(g, k);
    check(paid == 1 && s.score == Goals::WORD_BONUS, "and only once", "%d times", paid);
    Goals on = g;
    on.begin(s);
    on.carry(g);
    s.score = 0;
    take(on, 0);
    check(paid == 1 && s.score == 0, "once on a mountain of several stages", "%d times", paid);
    begin(g);
    take(g, 0);
    check(paid == (n == 1 ? 2 : 1) && (n == 1 || (!g.wordPaid && s.score == 0)), "a restart starts the word again", "%d times", paid);
    s.play = PLAY_RACE;
    begin(g);
    for (size_t k = 0; k < n; k++)
        take(g, k);
    check(s.score == 0 && s.boost == 1, "where the score does not count, only the meter", "%ld", s.score);
}
// How many flags stand and how far apart. The mountain's turns (Course::line) stay as they were; this is about the gates
static void gateTest(const World& W) {
    if (CO.open || !CO.thinned())
        return;
    float near_ = 1e9f, far_ = 0, last = 0;
    for (int i = 0; i < NGATE; i++) {
        if (i)
            near_ = mn(near_, GATES[(size_t)i].z - last), far_ = mx(far_, GATES[(size_t)i].z - last);
        last = GATES[(size_t)i].z;
    }
    const int all = (int)CO.turns().size();
    const bool race = CO.mode == MODE_RACE;
    check(NGATE < all && NGATE * 100 <= all * (race ? 52 : 50) + 50 && (!race || NGATE >= std::min(all, (int)Course::GATES_LEAST)), "half the gates there were, or fewer", "%d of %d", NGATE, all);
    check(near_ > 45 && far_ < 420, "well apart", "from %.0f to %.0f m, %.0f on average", near_, far_, (GATES[(size_t)NGATE - 1].z - GATES[0].z) / (NGATE - 1));
    check(GATES[0].z < 320, "the first is not far down", "at %.0f m", GATES[0].z);
    float close_ = 1e9f;
    for (size_t i = 1; i < W.poles.size(); i++)
        close_ = mn(close_, W.poles[i].z - W.poles[i - 1].z);
    if (!W.poles.empty())
        check(close_ > 30, "slalom poles a quarter further apart", "%zu of them, never under %.0f m", W.poles.size(), close_);
}

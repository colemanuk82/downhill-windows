// --test-focus: what Focus does to the ride. Included by Game.cpp after RideTest.h.
static void focusChecks(World& W) {
    auto step = [](Sim& s, Input in) {
        s.step(in);
        s.stamps.clear();
        s.pulse = Pulse();
    };
    auto rider = [&](float glow) {
        Sim s = turboRider(W, Z_FINISH * .2f, 15);
        s.boost = 0;
        s.glowM = glow;
        s.invuln = 1e9f; // whatever he meets, he stays up: this is about the clock
        return s;
    };
    auto quiet = [](bool press) {
        Input in;
        in.focus = press;
        return in;
    };
    // pressed, how long does it last in real seconds, and how long until it can be had again (early: pressed off after so long)
    struct Spell {
        float lasted, cooled, slowest, glow, ease;
    };
    auto spell = [&](float glow, float early) {
        Sim s = rider(glow);
        Spell o{0, 0, 1, 0, 0};
        step(s, quiet(true));
        float real = Sim::DT / s.timeK();
        for (int i = 0; i < 4000 && s.focusOn; i++) {
            const bool off = early > 0 && real >= early;
            step(s, quiet(off));
            real += Sim::DT / s.timeK();
            o.slowest = mn(o.slowest, s.timeK());
            if (!o.ease && s.focusS >= 1)
                o.ease = real;
        }
        o.lasted = real;
        o.glow = s.glowM;
        for (int i = 0; i < 4000 && (s.focusCool > 0 || s.focusS > 0); i++) {
            step(s, quiet(false));
            o.cooled += Sim::DT / s.timeK();
        }
        return o;
    };
    const Spell none = spell(0, 0), half = spell(.5f, 0), full = spell(1, 0), cut = spell(1, 1);
    check(std::fabs(none.lasted - 2) < .1f && std::fabs(half.lasted - 3.5f) < .1f && std::fabs(full.lasted - 5) < .1f, "Focus lasts 2 to 5 s by the glow",
          "%.2f, %.2f, %.2f s", none.lasted, half.lasted, full.lasted);
    check(half.glow > .4f, "and reads the glow without spending it", "%.2f left of 0.50", half.glow);
    check(std::fabs(full.slowest - .4f) < .01f && full.ease > .2f && full.ease < .6f, "time eases down to two fifths", "%.2f, %.2f s in", full.slowest, full.ease);
    check(std::fabs(full.cooled - 12) < .3f, "then 12 s before the next", "%.1f s", full.cooled);
    check(cut.lasted < 1.2f && cut.cooled < 4, "pressed off early, ready sooner", "%.2f s used, %.1f s to wait", cut.lasted, cut.cooled);
    {
        Sim s = rider(0);
        step(s, quiet(true));
        for (int i = 0; i < 700; i++)
            step(s, quiet(false));
        step(s, quiet(true));
        const bool refused = !s.focusOn && s.focusCool > 0;
        for (int i = 0; i < 1600; i++)
            step(s, quiet(i % 2 == 0)); // hammered
        check(refused, "not while it is filling again", "%.1f s to go", s.focusCool);
        s.reset(&W);
        check(!s.focusOn && s.focusCool == 0 && s.timeK() == 1, "a new run starts clear", "%s", "");
        step(s, quiet(true));
        check(!s.focusOn, "not before the off", "%s", "");
    }
    {
        Sim s = rider(1);
        step(s, quiet(true));
        s.invuln = 0;
        s.crash("Caught an edge");
        step(s, quiet(false));
        check(!s.focusOn && s.focusCool > 0, "a fall ends it", "%.1f s to wait", s.focusCool);
        Sim r = rider(1);
        r.rival = true;
        step(r, quiet(true));
        check(!r.focusOn && r.timeK() == 1, "rivals have none of their own", "%s", "");
    }
    { // the same presses give the same ride
        auto ride = [&] {
            Sim s = rider(.6f);
            for (int i = 0; i < 1500; i++) {
                Input in = autopilot(s, true);
                in.focus = i > 100 && i < 110;
                step(s, in);
            }
            return s;
        };
        const Sim a = ride(), b = ride();
        check(a.p.x == b.p.x && a.p.z == b.p.z && a.clock == b.clock && a.score == b.score, "and the same ride every time", "z %.2f and %.2f", a.p.z, b.p.z);
    }
    { // a crooked landing that puts him down is ridden away from in Focus: the flight's end judged, so far off square
        auto land = [&](float in, float off, float flipped) {
            Sim s = turboRider(W, Z_FINISH * .2f, 18);
            s.focusS = in;
            s.landed = {0, 0, 0, false, off, flipped};
            const bool clean = s.award(false);
            return clean && !s.crashes;
        };
        check(!land(0, 1.3f, 0) && land(1, 1.3f, 0) && !land(1, 1.55f, 0), "a crooked landing is let off in it", "%s", "");
        check(!land(0, 0, 1.25f) && land(1, 0, 1.25f), "and a flip a little short", "%s", "");
    }
    { // the old self-test's rider never has it
        Sim s;
        s.reset(&W);
        s.start();
        step(s, quiet(true));
        check(!s.focusOn && s.timeK() == 1, "the pinned run cannot reach it", "%s", "");
    }
}
static int focusTest() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    W.plantFar();
    focusChecks(W);
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

// DOWNHILL for Windows - --test-intro and --proof-intro: the intro film's rules, and its pictures. Read by Game.cpp after App.
#pragma once

static void buildForFilm(World& w) {
    w.buildCourse();
    w.buildRange();
    w.buildSurface();
    w.plantNear();
}
static int introTest() {
    gFail = 0;
    { // when it is due
        intro::Gate g;
        check(g.tick(0, true, false, .1f) == 0 && g.pending, "the opening waits", "until the front page is in front");
        check(g.tick(0, true, true, .1f) == 1 && !g.pending, "the opening, once", "%s", "");
        int at = 0, n = 0;
        while (!at && n < 400)
            at = g.tick(0, true, true, .1f), n++;
        check(at == 2 && n >= 300 && n <= 301, "again after the quiet", "%.1f s", n * .1f);
        for (n = 0; n < 250; n++)
            g.tick(0, true, true, .1f);
        g.stir();
        for (at = 0, n = 0; n < 250; n++)
            at |= g.tick(0, true, true, .1f);
        check(!at, "a touch puts the clock back", "%s", "");
        for (n = 0; n < 400; n++)
            at |= g.tick(0, false, false, .1f);
        check(!at && g.idle == 0, "not elsewhere or out of focus", "%s", "");
        intro::Gate once, off;
        const bool first = once.tick(1, true, true, .1f) == 1, never = off.tick(2, true, true, .1f) == 0;
        int later = 0;
        for (n = 0; n < 400; n++)
            later |= once.tick(1, true, true, .1f) | off.tick(2, true, true, .1f);
        check(first && never && !later, "At start only, and Off", "%s", "");
        intro::Gate early;
        early.stir();
        check(early.tick(0, true, true, .1f) == 0, "a touch before it starts", "no opening");
    }
    { // what a controller means
        Pad p;
        p.steer = .25f, p.lookX = -.2f, p.brake = .1f;
        const bool drift = !intro::padStirred(p);
        p.steer = .8f;
        const bool pushed = intro::padStirred(p) && !intro::padPressed(p);
        p.taps = PadReport::NavDown;
        const bool nav = !intro::padPressed(p);
        check(drift && pushed && nav, "stick drift does nothing", "a push stirs, only a button skips");
    }
    static App a;
    World& W = *a.world;
    buildForFilm(W);
    a.g.boot(&W);
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    a.ini = std::wstring(tmp) + L"dh_intro_test.ini";
    DeleteFileW(a.ini.c_str());
    WEATHER = SKY_STORM, WEATHER_TURN = 1, CO.light = 2;
    const V3 was = a.g.sim.p;
    const double simWas = a.g.sim.time;
    const int row = a.g.frontRow, phase = (int)a.g.sim.phase;
    const auto restored = [&] {
        return WEATHER == SKY_STORM && WEATHER_TURN == 1 && CO.light == 2 && a.g.mode == M_TITLE && a.g.frontRow == row && !a.g.options &&
               len(a.g.sim.p - was) == 0 && a.g.sim.time == simWas && (int)a.g.sim.phase == phase;
    };
    auto begin = [&](bool again) {
        a.filmKey = 0;
        a.opt.musicOn = 1;
        a.startFilm(again);
        for (int i = 0; i < 90; i++)
            a.film.update(1.f / 60);
    };
    a.skips = 0;
    begin(false);
    check(a.skips == 0, "the opening takes the next song", "as the game opens: no song passed over");
    a.press(VK_RETURN, 0x1c, true, false);
    a.press(VK_RETURN, 0x1c, true, true);
    check(!a.film.on && restored() && a.skips == 0, "a key skips and does no more", "%s", "");
    a.press(VK_RETURN, 0x1c, false, false);
    check(a.filmKey == 0 && !a.tap[B_JUMP], "and is let go", "%s", "");
    begin(true);
    check(a.skips == 1, "after the quiet, the next song", "one along, and no restart on a skip");
    a.click(false, 100, 300);
    check(!a.film.on && restored() && a.skips == 1, "a click skips", "%s", "");
    begin(false);
    a.pad.taps = PadReport::Jump;
    const bool byPad = a.filmPad();
    check(byPad && !a.film.on && restored() && !a.pad.taps, "a controller button skips", "%s", "");
    begin(false);
    a.pad = Pad();
    a.pad.steer = .9f;
    check(!a.filmPad() && a.film.on, "a stick does not", "%s", "");
    a.press(VK_F4, 0x3e, true, false);
    check(!a.film.on, "any key at all", "F4");
    // the whole film, twice over: the same ride, the rider in the picture, the lens above the snow
    std::vector<float> first;
    for (int pass = 0; pass < 3; pass++) {
        const bool calm = pass == 2;
        a.film.begin(W, a.g, calm, false, true);
        int shot = -1, n = 0, seen = 0, low = 0, k = 0;
        float total = 0, apart = 0;
        size_t at = 0;
        auto report = [&] {
            if (shot >= 0 && !pass) {
                const int kind = a.film.order[(size_t)shot];
                check(seen >= n * 85 / 100 && low == 0, intro::NAMES[kind], "rider in the picture %d%% of it, lens low %d, sight %.2f", seen * 100 / std::max(1, n), low, a.film.sight(a.film.cam.p, a.film.body.p + UP * .8f));
            }
            n = seen = low = 0;
        };
        while (a.film.on) {
            if (a.film.shot != shot) {
                report();
                shot = a.film.shot, k = a.film.order[(size_t)shot];
            }
            const Cam& c = a.film.cam;
            const V3 q = a.film.body.p + UP * .8f - c.p;
            const float z = dot(q, c.f);
            n++;
            seen += z > .5f && std::fabs(dot(q, c.r)) < z * c.tanH && std::fabs(dot(q, c.u)) < z * c.tanH * 9 / 16 * 1.15f;
            low += c.p.y < W.H(c.p.x, c.p.z) + .2f;
            if (!pass)
                first.push_back(a.film.body.p.z);
            else if (pass == 1 && at < first.size())
                apart = mx(apart, std::fabs(first[at] - a.film.body.p.z));
            at++;
            total += 1.f / 60;
            a.film.update(1.f / 60);
        }
        report();
        (void)k;
        if (!pass) {
            check(W.rails.empty() || a.film.takes[intro::RAIL].script.rail >= 0, "a rail for the grind, if any", "%zu on this mountain, rail %d", W.rails.size(), a.film.takes[intro::RAIL].script.rail);
            intro::Take c = a.film.takes[intro::SHOVE];
            const int had = c.loot.hitsThem;
            for (int i = 0; i < 360; i++)
                c.advance();
            check(c.loot.hitsThem > had, "a snowball lands in the pack", "%d down", c.loot.hitsThem - had);
        }
        if (pass == 1)
            check(at == first.size() && apart < .001f, "the same film every time", "%zu frames, %.4f m apart", at, apart);
        else
            check(total > (calm ? 30.f : 35.f) && total < 52, calm ? "slower cuts for reduced flashes" : "length", "%.1f s, %zu shots", total, a.film.order.size());
        a.endFilm(false);
        check(restored(), "all put back", "sky, hour, the player's ride and menu");
    }
    a.saves.finish();
    check(GetFileAttributesW(a.ini.c_str()) == INVALID_FILE_ATTRIBUTES && a.g.totals.metres == 0 && a.g.best.score == 0, "nothing written", "no settings, records or progress");
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

// a picture of each shot and card, 16:9 and 4:3. INTRO_ALL=1: every frame drawn, and the slowest reported
static int proofIntro(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    static Game g;
    static UI ui;
    g.boot(&W);
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    const bool all = getenv("INTRO_ALL") != nullptr;
    bool ok = true;
    for (int narrow = 0; narrow < (all ? 1 : 2); narrow++) {
        const int w = narrow ? 1200 : 1600, h = 900;
        if (!fit(R, w, h, gDlss))
            return 1;
        MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        static intro::Film film;
        const double t0 = nowS();
        film.begin(W, g, false, false, true);
        fprintf(stderr, "planned in %.0f ms; %zu rails here, the grind is %d\n", (nowS() - t0) * 1000, W.rails.size(), film.takes[intro::RAIL].script.rail);
        float worst = 0, atCut = 0, cpu = 0;
        double sum = 0;
        int frames = 0;
        auto shoot = [&](const std::string& name, bool cutFrame) {
            const double a = nowS();
            ui.begin(w, h, -1, -1);
            film.overlay(ui);
            MTLCommandBuffer cb = R.queue.commandBuffer();
            film.draw(R, cb, tgt, ui.out);
            const float made = (float)((nowS() - a) * 1000);
            cb.commit();
            cb.waitUntilCompleted();
            dlss.endOffline();
            ok &= !cb.failed();
            const float ms = (float)(cb.seconds() * 1000);
            if (frames) { // the first of all pays for starting up
                worst = mx(worst, ms), sum += ms, cpu = mx(cpu, made);
                if (cutFrame)
                    atCut = mx(atCut, ms);
            }
            frames++;
            if (!name.empty()) {
                ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
                fprintf(stderr, "%-22s gpu %5.2f ms  %4.1f m/s  air %d grind %d burning %d\n", name.c_str(), ms, film.live.me.spd, film.live.me.air, film.live.me.grind, film.live.me.burning);
            }
        };
        int shot = -1, i = 0;
        bool one = false, two = false;
        float moved = 0;
        while (film.on) {
            const bool cutFrame = film.shot != shot;
            if (cutFrame)
                shot = film.shot, one = two = false, i = 0;
            const int k = film.order[(size_t)shot];
            const float u = film.shotT / film.secs(shot);
            std::string name;
            const float early = k == intro::LOGO ? .45f : .4f, late = k == intro::LOGO ? .88f : .82f;
            char base[32];
            snprintf(base, sizeof base, "%s_%02d_%s", narrow ? "43" : "169", shot, intro::NAMES[k]);
            if (!one && u >= early)
                one = true, name = std::string(base) + "_a";
            else if (!two && u >= late)
                two = true, name = std::string(base) + "_b";
            if (all || !name.empty() || cutFrame || i % 6 == 0)
                shoot(all ? "" : name, cutFrame);
            i++;
            const double a = nowS();
            film.update(1.f / 60);
            moved = mx(moved, (float)((nowS() - a) * 1000));
        }
        fprintf(stderr, "%s: %d frames, gpu mean %.2f worst %.2f at cuts %.2f ms; cpu film %.2f, scene %.2f ms at most\n", narrow ? "4:3" : "16:9", frames, sum / std::max(1, frames - 1), worst, atCut, moved, cpu);
        // the handover to the menu
        g.modeT = .5f;
        g.titleA = 1;
        film.tail = .5f;
        g.draw(ui, w, h, -1, -1);
        film.after(ui);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        R.weatherChanged();
        g.sim.trailReset = true;
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= savePNG(tgt, std::string(dir) + (narrow ? "/43" : "/169") + "_12_menu.png");
    }
    printf("%s\n", ok ? "all passed" : "FAILED");
    return ok ? 0 : 1;
}

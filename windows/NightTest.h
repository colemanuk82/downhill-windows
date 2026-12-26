// --test-night: where the lamps and flares stand, which lights are chosen, and how often a camera may flash.
// --proof-night DIR [--course ID]: pictures of the same course at dusk, by night and by day. Included by Game.cpp.
#pragma once

static void buildForNight(World& W) {
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
}

static int nightTest() {
    gFail = 0;
    static World W;
    CO.light = 3;
    buildForNight(W);
    Life& L = *W.life;
    const auto off = [&](V3 p) { // metres outside the edge of the nearest run
        if (CO.open) {
            float d, half;
            return W.open.run(p.x, p.z, d, half) < 0 ? 99.f : std::fabs(d) - half;
        }
        return std::fabs(p.x - W.xc(p.z)) - W.hw(p.z);
    };
    float least = 99;
    for (auto& h : L.night.heads)
        least = mn(least, off(h.p));
    check(!L.night.heads.empty() && least > .3f, "lamps stand clear of the piste", "%zu heads, the nearest %.1f m outside", L.night.heads.size(), least);
    // Past the line the run is over and the rider is held inside the finish pen, so there it is the pen's barrier that counts:
    // the crowd and their flares stand round the far end of it, well within what the piste's width would call the run
    const std::vector<V3> pen = !CO.open && W.crowdN ? penPath(W) : std::vector<V3>();
    const auto clearOf = [&](V3 p) {
        if (pen.empty() || p.z <= Z_FINISH)
            return off(p);
        return penGap(pen, p);
    };
    float flare = 99;
    for (auto& f : L.flares)
        flare = mn(flare, clearOf(f.p));
    float post = 99, board = 99;
    for (const V3& p : L.night.posts) {
        post = mn(post, clearOf(p));
        for (auto& q : L.adverts)
            if (q.group < AG_BUILT) {
                const float hl = std::hypot(q.half.x, q.half.z), t = hl > 0 ? std::clamp(((p.x - q.p.x) * q.half.x + (p.z - q.p.z) * q.half.z) / hl, -hl, hl) : 0;
                board = mn(board, std::hypot(q.p.x + (hl > 0 ? q.half.x / hl * t : 0) - p.x, q.p.z + (hl > 0 ? q.half.z / hl * t : 0) - p.z));
            }
    }
    check(post > .3f && board > .6f, "masts, lanterns and flare sticks clear of the piste and the sponsors' boards", "%zu posts, %.1f m and %.1f m at the nearest", L.night.posts.size(), post, board);
    check(CO.wild() || (!L.flares.empty() && flare > .3f), "flares clear of the piste", "%zu flares, the nearest %.1f m outside", L.flares.size(), flare);

    { // D-pad right: the head torch on the run, and nothing else
        using K = PadReport;
        auto frame = [](Pad& pad, unsigned keys, Mode m, Input& in) {
            pad.sample({0, 0, 0, 0, keys});
            in = Input();
            return pad.frame(m, 1, in);
        };
        Pad pad;
        Input in;
        const Act first = frame(pad, K::Right, M_RIDE, in);
        const float steered = in.steer;
        const Act held = frame(pad, K::Right, M_RIDE, in);
        check(first == A_TORCH && held == A_NONE && steered == 0 && in.steer == 0, "D-pad right switches the torch once a press and does not steer", "%d, %d", (int)first, (int)held);
        frame(pad, 0, M_RIDE, in);
        const Act left = frame(pad, K::Left, M_RIDE, in);
        check(left == A_TRACK && in.steer == 0, "D-pad left skips the song and does not steer", "%d, %g", (int)left, in.steer);
        frame(pad, K::Up | K::Down, M_RIDE, in);
        check(in.up == 1 && in.brake == 1, "D-pad still tucks and brakes", "%g %g", in.up, in.brake);
        bool quiet = true;
        for (Mode m : {M_TITLE, M_PAUSE, M_RESULTS, M_REPLAY}) {
            Pad p;
            quiet &= frame(p, K::Right, m, in) != A_TORCH;
        }
        check(quiet, "D-pad right leaves the menus and the replay alone", "%d", 4);
        check(torchFlip(-1, 0, true) == 0 && torchFlip(-1, 0, false) == 1 && torchFlip(-1, 1, false) == 0 && torchFlip(-1, 2, true) == 1 &&
                  torchFlip(0, 1, true) == 1 && torchFlip(1, 2, false) == 0,
              "a press always changes what the torch is doing", "%d", 6);
        static Game g;
        g.boot(&W);
        g.act(A_START);
        const Sim was = g.sim;
        g.act(A_TORCH);
        check(g.mode == M_RIDE && g.sim.clock == was.clock && g.sim.p.x == was.p.x && g.sim.p.z == was.p.z && g.sim.spd == was.spd, "the torch does nothing to the ride", "clock %g", g.sim.clock);
        Options o;
        o.bind[B_TUCK][0] = 0x26; // L already spoken for, in a file from before the torch had a key
        std::map<std::string, int> file = {{"key_tuck", 0x26}};
        o.load([&](const char* k, int d) { return file.count(k) ? file[k] : d; });
        check(o.bind[B_TUCK][0] == 0x26 && o.bind[B_TORCH][0] == 0x22, "an old file keeps its keys, and the torch finds another", "torch 0x%x", o.bind[B_TORCH][0]);
    }

    { // the choice of lights
        std::vector<Life::Lamp> many;
        Rng R{77};
        for (int i = 0; i < 400; i++)
            many.push_back({v3(R.r(-60, 60), 0, R.r(0, 900)), v3(0, -1, 0), R.r(8, 30), PI, v3(1, 1, 1)});
        const std::vector<Life::Lamp> none;
        Life::Lamp got[MAXLAMP];
        float w[MAXLAMP], last[400] = {}, step = 0;
        int most = 0;
        bool sorted = true;
        for (float z = 0; z < 900; z += .25f) {
            const V3 at = v3(0, 0, z);
            const int n = pickLamps(many, none, none, at, got, w);
            most = std::max(most, n);
            float was = -1, now[400] = {};
            for (int i = 0; i < n; i++) {
                const float key = mx(0, len(got[i].p - at) - .5f * got[i].range);
                sorted &= key >= was - 1e-3f && w[i] >= 0 && w[i] <= 1;
                was = key;
                for (int k = 0; k < 400; k++)
                    if (many[(size_t)k].p.x == got[i].p.x && many[(size_t)k].p.z == got[i].p.z)
                        now[k] = w[i];
            }
            for (int k = 0; k < 400; k++) {
                if (z > 0)
                    step = mx(step, std::fabs(now[k] - last[k]));
                last[k] = now[k];
            }
        }
        check(most <= MAXLAMP && most >= MAXLAMP - SPOT_KEPT && sorted, "lights chosen are bounded, sorted", "at most %d", most);
        check(step < .12f, "no light pops in or out", "largest change %.3f in a quarter of a metre", step);
    }

    // a stand of spectators, and ten minutes beside them at 116 frames a second
    const std::vector<Life::Person> planned = L.people;
    const V3 spot = v3(W.xc(120), W.H(W.xc(120), 120), 120);
    for (int i = 0; i < 40; i++)
        L.people.push_back({spot + v3(12 + (i % 8), 0, (float)(i / 8)), 0, .5f, LM_PHONE});
    auto run = [&](int light, bool calm, float seconds, int& flashes, float& gap, int& lights, int& sparks) {
        CO.light = light;
        L.calm = calm;
        L.night.flashAt = -1e9, L.night.nextFlash = 0, L.night.finishAt = -1e9;
        L.last = -1;
        flashes = 0, gap = 1e9f, lights = 0, sparks = 0;
        double was = -1e9;
        const V3 rider = spot + v3(0, 0, -4), eye = rider + v3(0, 3, -6);
        for (int i = 0; i < (int)(seconds * 116); i++) {
            const double now = 100 + i / 116.0;
            L.torches.assign(1, {rider + UP * 1.6f, v3(0, 0, 1), 0, true});
            L.update(W, eye, v3(1, 0, 0), rider, 12, now, [](V3, float) { return true; });
            if (L.night.flashAt > was) {
                if (was > 0)
                    gap = mn(gap, (float)(L.night.flashAt - was));
                was = L.night.flashAt;
                flashes++;
            }
            lights = std::max(lights, (int)(L.moving.size() + L.passing.size()));
            sparks = std::max(sparks, (int)L.sparks.size());
        }
    };
    int n, lights, sparks;
    float gap;
    run(3, false, 600, n, gap, lights, sparks);
    check(n > 60 && gap >= FLASH_LEAST - 1e-3f, "camera flashes never strobe", "%d in ten minutes, never closer than %.2f s", n, gap);
    check(lights > 0 && sparks > 50 && sparks < (int)MAXSPARK, "lights and fireworks by night", "%d lights, %d sparks at most", lights, sparks);
    run(3, true, 120, n, gap, lights, sparks);
    check(n == 0 && sparks == 0, "reduced flashes: none", "%d flashes, %d sparks", n, sparks);
    run(0, false, 120, n, gap, lights, sparks);
    check(lights == 0 && sparks == 0, "no lights by day", "%d lights, %d sparks", lights, sparks);
    L.people = planned;
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

static int proofNight(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1600, h = 900;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    g.boot(&W);
    Life& L = *W.life;
    bool ok = true;
    double wall = 1000;
    Body body = g.sim.cur;
    Cam cam{};
    const std::string only = getenv("NIGHT_ONLY") ? getenv("NIGHT_ONLY") : "";
    auto ground = [&](float x, float z) { return v3(x, W.H(x, z), z); };
    auto mid = [&](float z) { return ground(W.xc(z), z); };
    auto look = [&](V3 eye, V3 at, float tanH) {
        eye.y = mx(eye.y, W.H(eye.x, eye.z) + .6f);
        cam.p = eye;
        cam.f = norm(at - eye);
        cam.r = norm(cross(UP, cam.f));
        cam.u = cross(cam.f, cam.r);
        cam.tanH = tanH;
    };
    auto frame = [&](const std::string& name, double dt) {
        wall += dt;
        MTLCommandBuffer cb = R.queue.commandBuffer();
        R.frame(cb, tgt, g.sim, body, cam, g.sim.time, wall, 1, UIBatch{});
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        ok &= !cb.failed();
        if (!name.empty()) {
            ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
            fprintf(stderr, "%-24s gpu %5.2f ms  %2d lamps  %zu glows  %zu sparks\n", name.c_str(), cb.seconds() * 1000, R.lampsLit, L.glows.size(), L.sparks.size());
        }
    };
    auto stand = [&](float z, float x) {
        body = g.sim.cur;
        body.p = v3(x, W.H(x, z), z);
        body.v = norm(mid(z + 6) - mid(z)) * 12;
        body.yaw = std::atan2(body.v.x, body.v.z);
        body.speed = 12;
    };
    // behind the rider, as the game looks
    auto chase = [&](float z) {
        stand(z, W.xc(z));
        const V3 f = norm(mid(z + 8) - mid(z));
        look(body.p - v3(f.x, 0, f.z) * 6.5f + UP * 3.1f, body.p + v3(f.x, 0, f.z) * 9.f, .72f);
    };
    static const char* const HOUR[] = {"day", "golden", "dusk", "night"};
    auto take = [&](const std::string& name, int hours) { // hours: a bit to each
        if (!only.empty() && only.find(name) == std::string::npos)
            return;
        for (int light : {3, 2, 0})
            if (hours >> light & 1) {
                CO.light = light;
                L.night.nextFlash = 1e18; // none unless asked for
                for (int i = 0; i < 24; i++)
                    frame("", 1.0 / 60);
                frame(name + "_" + HOUR[light], 1.0 / 60);
            }
    };
    const float zf = Z_FINISH;
    W.life->company = true;
    chase(10);
    take("a_start", 13);
    float jump = zf * .5f;
    for (auto& k : KICKS)
        if (k.z > 80 && std::fabs(k.dx) < 20) {
            jump = k.z;
            break;
        }
    chase(jump - 30);
    take("b_jump", 13);
    float dark = zf * .5f, far = 0; // the longest stretch with no lamp near: the head torch alone
    for (float z = 120; z < zf - 120; z += 8) {
        float near = 1e9f;
        for (auto& head : L.night.heads)
            near = mn(near, std::fabs(head.p.z - (z + 20)));
        if (near > far)
            far = near, dark = z;
    }
    chase(dark);
    take("c_dark", 9);
    chase(zf - 55);
    take("d_finish", 13);
    if (!L.night.heads.empty()) { // from up and to one side, over a lit stretch
        const auto& head = L.night.heads[L.night.heads.size() / 3];
        stand(head.p.z - 6, W.xc(head.p.z - 6));
        look(mid(head.p.z - 34) + UP * 12.f, mid(head.p.z + 6), .62f);
        take("e_lit", 9);
    }
    if (!L.flares.empty()) { // one of them burning, close to
        size_t pick = 0;
        for (size_t i = 0; i < L.flares.size(); i++)
            if (L.flares[i].p.z < zf - 100)
                pick = i;
        const auto f = L.flares[pick];
        const double was = wall;
        wall = f.burn * .6 - f.offset + 40 * f.period;
        stand(f.p.z - 7, W.xc(f.p.z - 7));
        const float side = f.p.x > W.xc(f.p.z) ? -1.f : 1.f;
        look(v3(f.p.x + side * 6.5f, f.p.y + 2.2f, f.p.z - 7), f.p + UP * 1.2f, .55f);
        take("f_flare", 13);
        wall = was;
    }
    { // the finish crowd, with a flash going off among them
        stand(zf - 16, W.xc(zf - 16));
        look(mid(zf - 30) + UP * 3.2f, mid(zf + 6) + UP * 1.f, .75f);
        CO.light = 3;
        if (only.empty() || only.find("g_flash") != std::string::npos) {
            L.night.nextFlash = 1e18;
            for (int i = 0; i < 20; i++)
                frame("", 1.0 / 60);
            L.night.nextFlash = 0;
            frame("g_flash_night", 1.0 / 116);
        }
    }
    if (only.find("i_kind") != std::string::npos) { // each kind of shell alone, at three ages: as seen from the line, and close
        static const char* const KIND[SHELLS] = {"ball", "ring", "willow", "crackle", "two", "palm"};
        CO.light = 3;
        L.night.nextFlash = 1e18;
        stand(zf + 4, W.xc(zf + 4));
        for (int k = 0; k < SHELLS; k++)
            for (int close = 0; close < 2; close++) {
                V3 from, top;
                shellPath(W, 77u + (uint)k, 1.f, from, top);
                const V3 eye = mid(zf + 34) + UP * 9.f; // past the finish gantry, which would be in the way
                look(eye, top - UP * (close ? 4.f : 16.f), close ? .22f : .62f);
                L.night.trialKind = k;
                for (double age : {.25, .9, 1.9}) {
                    L.night.trialAt = wall + 30.0 / 60 - T_RISE - age;
                    for (int i = 0; i < 29; i++)
                        frame("", 1.0 / 60);
                    frame(std::string("i_") + KIND[k] + (close ? "_close" : "_far") + std::to_string((int)(age * 100)), 1.0 / 60);
                }
            }
        L.night.trialKind = -1;
    }
    if (only.empty() || only.find("h_fire") != std::string::npos) { // over the line: the show
        CO.light = 3;
        L.medal = 1;
        L.night.nextFlash = 1e18;
        stand(zf + 4, W.xc(zf + 4));
        look(mid(zf - 26) + UP * 4.f, mid(zf + 60) + UP * 30.f, .80f);
        for (int i = 0; i < 4; i++)
            frame("", 1.0 / 60);
        const double from = L.night.finishAt;
        for (double when : {3.0, 4.6, 6.9}) {
            wall = from + when - 20.0 / 60;
            frame("", 1.0 / 60);
            for (int i = 0; i < 18; i++)
                frame("", 1.0 / 60);
            frame("h_fire" + std::to_string((int)(when * 10)) + "_night", 1.0 / 60);
        }
        L.medal = 0;
    }
    if (!ok)
        fprintf(stderr, "proof-night failed\n");
    return ok ? 0 : 1;
}

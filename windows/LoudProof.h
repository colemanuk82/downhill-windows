// DOWNHILL for Windows - pictures of the loud HUD (--proof-hud DIR): on snow, in blue shade and by night, at three shapes. HUD_ONLY=name
// (part of it) picks some, HUD_LIGHT=0 one light. Every picture's big pieces are checked for lying on one another or off the screen.
#pragma once

static int proofHud(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    static Game g;
    static UI ui;
    static Options o;
    ui.opt = &o;
    ui.where = CO.level + "   ·   " + CO.place;
    g.deep = true; // as the window rides it
    g.boot(&W);
    g.par.measure(W);
    bool ok = true;
    const float dt = 1.f / 60;
    const char* only = getenv("HUD_ONLY");
    const char* lit = getenv("HUD_LIGHT");
    const char* shape = getenv("HUD_SHAPE"); // 16x9, 4x3, 21x9, big or small4x3 alone
    const struct { int w, h; const char* tag; int size; } SIZES[] = {{1600, 900, "16x9", 100}, {1200, 900, "4x3", 100}, {2100, 900, "21x9", 100}, {1600, 900, "big", 140}, {1200, 900, "small4x3", 80}};
    const struct { int light; const char* name; } LIGHTS[] = {{0, "snow"}, {2, "shade"}, {3, "night"}};
    for (auto& z : SIZES) {
        if (shape && strcmp(shape, z.tag))
            continue;
        if (!fit(R, z.w, z.h, 0))
            return 1;
        MTLTexture tgt = R.tex2(F_OUT, z.w, z.h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        o.hudSize = z.size;
        for (auto& l : LIGHTS) {
            if ((lit && atoi(lit) != l.light) || (z.tag[0] != '1' && l.light))
                continue;
            CO.light = l.light;
            auto draw = [&] {
                g.titleA = g.pauseA = g.resA = 0, g.hudA = 1, g.open = 1;
                g.draw(ui, z.w, z.h, -1, -1);
                MTLCommandBuffer cb = R.queue.commandBuffer();
                g.render(R, cb, tgt, ui.out);
                cb.commit();
                cb.waitUntilCompleted();
                ok &= !cb.failed() && ui.out.q.size() <= (size_t)Renderer::UIMAX;
            };
            auto wanted = [&](const std::string& n) { return !only || n.find(only) != std::string::npos; };
            auto shoot = [&](const std::string& name) {
                if (!wanted(name))
                    return;
                draw();
                int bad = 0;
                const float W_ = 900.f * z.w / z.h * 100 / z.size, H_ = 90000.f / z.size;
                for (size_t i = 0; i < ui.boxes.size(); i++) {
                    const F4 r = ui.boxes[i].second;
                    if (r.x < 0 || r.y < 0 || r.x + r.z > W_ || r.y + r.w > H_)
                        bad++, fprintf(stderr, "FAIL %s off the screen: %s %.0f %.0f %.0f %.0f\n", name.c_str(), ui.boxes[i].first, r.x, r.y, r.z, r.w);
                    for (size_t j = 0; j < i; j++) {
                        const F4 q = ui.boxes[j].second;
                        if (r.x < q.x + q.z && q.x < r.x + r.z && r.y < q.y + q.w && q.y < r.y + r.w)
                            bad++, fprintf(stderr, "FAIL %s: %s lies on %s\n", name.c_str(), ui.boxes[i].first, ui.boxes[j].first);
                    }
                }
                ok &= !bad;
                const std::string f = std::string(dir) + "/" + name + "_" + l.name + "_" + z.tag + ".png";
                ok &= savePNG(tgt, f);
                fprintf(stderr, "%s: %zu quads, %zu pieces\n", f.c_str(), ui.out.q.size(), ui.boxes.size());
            };
            Sim& s = g.sim;
            auto start = [&](int play, float secs) {
                g.menuHome();
                g.play = play;
                g.act(A_START);
                for (int i = 0; i < (int)(secs * 60); i++)
                    g.tick(dt, autopilot(s, true, 0));
                g.newsAge = 9, g.news.clear();
                s.call = Callout();
                ui.hm = {};
                ui.learned = ~0u;
                g.goals.spelled = 0;
            };
            auto age = [&](float secs) { // the HUD's own clock moved on, the ride standing still
                draw();
                s.time += secs;
            };
            start(PLAY_SCORE, 7);
            s.score = 12480, s.boost = .55f;
            s.glowM = 0;
            draw();
            shoot("glow0");
            s.glowM = .4f;
            age(1);
            shoot("glow4");
            s.glowM = .9f;
            age(1);
            shoot("glow9");
            s.glowM = 1, s.aurora = 9;
            age(.12f);
            shoot("glow_lighting");
            s.time += 1;
            shoot("aurora");
            s.glowM = .6f;
            shoot("aurora_draining");
            s.aurora = 0, s.glowM = .4f;
            g.goals.spelled = 1;
            age(.09f);
            shoot("frost1_punch");
            age(.35f);
            shoot("frost1_big");
            s.time += 2;
            shoot("frost1_row");
            g.goals.spelled = 7;
            age(.45f);
            shoot("frost3_big");
            s.time += 2;
            shoot("frost3_row");
            g.goals.spelled = 31;
            age(1.1f);
            shoot("frost5");
            s.time += 5;
            auto trick = [&](const char* name, int chain, long pts, const char* tag = "+") {
                s.say(name, tag + Sim::commas(pts), 1);
                s.tricks++, s.chain = chain, s.chainT = 2.3f, s.tumbleT = 0;
                s.trickScore += pts, s.score += pts, s.streak = 4;
                age(.6f);
            };
            trick("Melon", 1, 420);
            shoot("combo1");
            trick("Backside 540", 2, 1310);
            trick("Switch backflip tail grab", 3, 2870);
            shoot("combo3");
            trick("Frontside 720 stalefish", 4, 3240);
            trick("Lipslide", 5, 900);
            trick("Backside 1080 boned indy", 6, 6120);
            shoot("combo6");
            trick(specialName(2), 7, 9000);
            s.time -= .4f;
            shoot("special");
            s.time += 1.6f, s.chain = 0, s.chainT = 0;
            age(.5f);
            shoot("combo_landed");
            s.time += 3;
            trick("Backside 540", 1, 900);
            trick("Method", 2, 1200);
            s.chain = 0, s.chainT = 0, s.tumbleT = 1.2f;
            s.say("Under-rotated", "Streak lost", 2);
            age(.3f);
            shoot("bail");
            s.tumbleT = 0, s.time += 3;
            s.call = Callout();
            s.boost = 1;
            shoot("nitro_full");
            s.boosting = true;
            age(.5f);
            shoot("nitro_on");
            s.boosting = false;
            if (wanted("grind") && !W.rails.empty()) {
                s.grind = 0, s.bal = .72f, s.chain = 1, s.chainT = 2;
                trick("Melon", 1, 420);
                shoot("grind");
                s.grind = -1, s.chain = 0;
            }
            s.say("Missed gate", "+3 seconds", 2);
            s.call.t = .5f, s.time += 3;
            shoot("callout");
            start(PLAY_CHECKPOINT, 5);
            s.glowM = 1, s.aurora = 9, s.left = 3.6f, s.gain = 2, s.gainT = .2f, g.goals.spelled = 3;
            age(3);
            shoot("checkpoint");
            start(PLAY_RACE, .5f);
            shoot("count");
            start(PLAY_RACE, 9);
            s.boost = .8f, s.glowM = .7f;
            shoot("race");
            start(PLAY_SLALOM, 6);
            shoot("slalom");
        }
    }
    return ok ? 0 : 1;
}

// DOWNHILL for Windows - frames of a ride with the HUD on, for the README's moving picture and the guide (--proof-reel DIR):
// the machine rides with tricks and fires the turbo wherever it has the snow to. REEL_SECS how long, REEL_FROM how far down the
// run to drop in (0 to 1; 0 is the start), REEL_LIGHT the light.
#pragma once

static int proofReel(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1280, h = 720;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    static Options o;
    ui.opt = &o;
    ui.where = CO.level + "   ·   " + CO.place;
    g.deep = true;
    g.boot(&W);
    g.par.measure(W);
    const auto env = [](const char* n, float d) { return getenv(n) ? (float)atof(getenv(n)) : d; };
    const float secs = env("REEL_SECS", 20), from = env("REEL_FROM", 0), dt = 1.f / 60;
    CO.light = (int)env("REEL_LIGHT", (float)CO.light);
    g.menuHome();
    g.play = PLAY_SCORE;
    g.act(A_START);
    Sim& s = g.sim;
    for (int i = 0; i < 60 * 4; i++)
        g.tick(dt, autopilot(s, true, 0));
    if (from > 0) {
        const float z = Z_FINISH * from;
        s.dropIn(W.lineX(z), z, W.spineYaw(z), 17);
        g.body = s.cur, g.cam.ready = false;
    }
    g.newsAge = 9, g.news.clear();
    s.boost = 1, s.glowM = .55f, g.goals.spelled = 3; // a run already going well
    bool ok = true;
    for (int i = 0; i < (int)(secs * 60); i++) {
        Input in = autopilot(s, true, 0, true);
        in.boost = !s.air && s.grind < 0 && (s.burning || s.boost > .5f);
        g.tick(dt, in);
        if (i % 4)
            continue;
        g.titleA = g.pauseA = g.resA = 0, g.hudA = 1, g.open = 1;
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        char name[16];
        snprintf(name, sizeof name, "f%04d", i / 4);
        ok &= !cb.failed() && savePNG(tgt, std::string(dir) + "/" + name + ".png");
        fprintf(stderr, "%s z %.0f air %d h %.1f burn %d chain %d %s\n", name, s.p.z, (int)s.air, g.body.height, (int)s.burning, s.chain, s.call.t < 1 ? s.call.a.c_str() : "");
    }
    return ok ? 0 : 1;
}

// --proof-turbo DIR  the turbo from behind, by day and by night, on the course in play, with what the card takes for it
static int proofTurbo(const char* dir) {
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
    bool ok = true;
    double wall = 1000;
    const int day = CO.light;
    // a stretch with nothing to leave the snow from
    float from = Z_FINISH * .18f;
    for (int tries = 0; tries < 60; tries++, from += 23) {
        bool clear = true;
        for (auto& k : KICKS)
            clear &= k.z < from - 10 || k.z > from + 150;
        for (auto& d : DROPS)
            clear &= d.z < from - 10 || d.z > from + 150;
        if (clear)
            break;
    }
    struct Shot_ {
        int tick;
        const char* name;
    };
    static const Shot_ SHOTS[] = {{-6, "a_before"}, {20, "b_kick"}, {60, "c_surge"}, {150, "d_full"}, {348, "e_blown"}};
    for (int light : {day, 3}) {
        for (int turbo = 1; turbo >= 0; turbo--) {
            CO.light = light;
            Sim& s = g.sim;
            s.deep = true;
            s.play = PLAY_FREE;
            s.reset(&W);
            s.start();
            s.dropIn(W.lineX(from), from, W.spineYaw(from), 17);
            s.boost = 1;
            g.body = s.cur;
            g.cam.ready = false;
            double ms = 0, most = 0;
            int frames = 0;
            for (int i = -120; i <= 348; i++) {
                Input in = autopilot(s, false);
                in.boost = turbo && i >= 0 && i < 300;
                in.jump = false;
                in.brake = 0;
                s.step(in);
                g.body = s.cur;
                g.cam.update(W, s, g.body, Sim::DT, (float)wall, i == -120);
                s.pulse = Pulse();
                wall += Sim::DT;
                if (i & 1)
                    continue;
                MTLCommandBuffer cb = R.queue.commandBuffer();
                R.frame(cb, tgt, s, g.body, g.cam.out, s.time, wall, 1, UIBatch{});
                cb.commit();
                cb.waitUntilCompleted();
                dlss.endOffline();
                s.stamps.clear();
                ok &= !cb.failed();
                if (i >= 0 && i < 300)
                    ms += cb.seconds() * 1000, most = mx(most, cb.seconds() * 1000), frames++;
                for (const Shot_& q : SHOTS)
                    if (turbo && (i == q.tick || i == q.tick + 1)) {
                        const std::string name = std::string(q.name) + (light == 3 ? "_night" : "_day");
                        ok &= savePNG(tgt, std::string(dir) + "/" + name + ".png");
                        fprintf(stderr, "%-16s %.1f m/s  burning %d  meter %.2f\n", name.c_str(), s.spd, (int)s.burning, s.boost);
                    }
            }
            fprintf(stderr, "%s, turbo %s: gpu %.2f ms on average, %.2f at most\n", light == 3 ? "night" : "day", turbo ? "on" : "off", ms / std::max(1, frames), most);
        }
        if (day == 3)
            break;
    }
    CO.light = day;
    return ok && !R.lost.load() ? 0 : 1;
}

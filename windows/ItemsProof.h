// DOWNHILL for Windows - pictures of the pick-ups (--proof-items DIR): parcels and chevrons by day and night, each thing in use and
// the slot in the HUD. ITEMS_ONLY=name (part of it) picks some, ITEMS_LIGHT=0 one light. Included by Game.cpp.
#pragma once

static int proofItems(const char* dir) {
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
    g.deep = true;
    g.mad = true;
    g.boot(&W);
    g.par.measure(W);
    bool ok = true;
    const float dt = 1.f / 60;
    const char* only = getenv("ITEMS_ONLY");
    const char* lit = getenv("ITEMS_LIGHT");
    const int w = 1600, h = 900;
    if (!fit(R, w, h, 0))
        return 1;
    MTLTexture tgt = R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    const struct { int light; const char* name; } LIGHTS[] = {{0, "day"}, {3, "night"}};
    items::Items& it = g.loot;
    Sim& s = g.sim;
    for (auto& l : LIGHTS) {
        if (lit && atoi(lit) != l.light)
            continue;
        CO.light = l.light;
        const std::string tag = l.name;
        bool aim = false;
        V3 eye{}, at{};
        float tanH = .6f;
        auto draw = [&] {
            g.titleA = g.pauseA = g.resA = 0, g.hudA = 1, g.open = 1;
            if (aim) {
                Cam& c = g.cam.out;
                eye.y = mx(eye.y, W.H(eye.x, eye.z) + .5f);
                c.p = eye, c.f = norm(at - eye), c.r = norm(cross(UP, c.f)), c.u = cross(c.f, c.r), c.tanH = tanH;
            }
            g.draw(ui, w, h, -1, -1);
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, ui.out);
            cb.commit();
            cb.waitUntilCompleted();
            ok &= !cb.failed();
        };
        auto wanted = [&](const std::string& n) { return !only || n.find(only) != std::string::npos; };
        auto shoot = [&](const std::string& name) {
            if (!wanted(name))
                return;
            draw();
            draw();
            const std::string f = std::string(dir) + "/" + name + "_" + tag + ".png";
            ok &= savePNG(tgt, f);
            fprintf(stderr, "%s: hits %d/%d used %d\n", f.c_str(), it.hitsMe, it.hitsThem, it.used);
        };
        auto start = [&] {
            aim = false;
            g.menuHome();
            g.play = PLAY_RACE;
            g.act(A_START);
            for (int i = 0; i < 9 * 60; i++) {
                g.tick(dt, autopilot(s, false, 0));
                if (i > 6 * 60 && i % 6 == 0)
                    draw(); // long enough that the picture has come up out of the dark
            }
            g.newsAge = 9, g.news.clear();
            s.call = Callout();
            ui.hm = {};
            ui.learned = ~0u;
        };
        auto put = [&](Sim& q, float z, float across, float speed) {
            q.dropIn(W.lineX(z) + across, z, W.spineYaw(z), speed);
            q.phase = RIDE;
            q.invuln = 0;
        };
        auto run = [&](float secs, bool draws = true) {
            for (int i = 0; i < (int)(secs * 60 + .5f); i++) {
                g.tick(dt, autopilot(s, false, 0));
                if (draws && i % 2 == 0)
                    draw(); // so that what moves has been seen moving
            }
        };
        // the rider at z with the rivals strung out ahead of him
        auto scene = [&](float z, float first) {
            put(s, z, 0, 13);
            for (int i = 0; i < (int)g.field.r.size(); i++)
                put(g.field.r[(size_t)i].s, z + first + 5.f * i, (i % 3 - 1) * 2.2f, 12);
            it.since = 99, it.cool = 0;
            for (auto& q : it.h)
                q = items::Holder();
        };
        const float open = itemtest::openStretch(W);
        start();
        // ---- parcels and chevrons where they stand: a row far enough down not to be the first thing of all
        if (!it.crates.empty()) {
            const V3 c = it.crates[it.crates.size() > 8 ? 4 : 0].p;
            scene(c.z - 30, 90);
            run(1.f);
            shoot("crates_ride");
            aim = true;
            eye = v3(W.lineX(c.z - 7) + 1, 0, c.z - 7), eye.y = W.H(eye.x, eye.z) + 1.7f, at = c, tanH = .55f;
            shoot("crates_close");
            aim = false;
            scene(c.z - 13, 90);
            run(.95f);
            shoot("crates_burst");
        }
        if (!it.pads.empty()) {
            const items::Pad p = it.pads[it.pads.size() / 3];
            s.dropIn(p.p.x - std::sin(p.yaw) * 26, p.p.z - std::cos(p.yaw) * 26, p.yaw, 12);
            s.phase = RIDE;
            run(.95f);
            shoot("pads_ride");
            aim = true;
            eye = p.p - headOf(p.yaw) * 6 + UP * 2.4f, at = p.p + headOf(p.yaw) * 5, tanH = .55f;
            shoot("pads_close");
            aim = false;
        }
        // ---- the slot with each thing in it
        const char* const SHORT[items::NKIND] = {"", "snowball", "gum", "slick", "wolf", "candy"};
        for (int k = 1; k < items::NKIND; k++) {
            start();
            scene(open, 14);
            run(1.f);
            it.give(0, (items::Kind)k);
            it.h[0].shuffle = 0, it.h[0].held = 1;
            shoot(std::string("slot_") + SHORT[k]);
        }
        // ---- each in use
        start();
        scene(open, 11);
        run(.3f, false);
        it.give(0, items::SNOWBALL), it.h[0].shuffle = 0;
        g.useItem(false);
        run(.2f);
        shoot("use_snowball_flying");
        run(.45f);
        shoot("use_snowball_hit");
        start();
        scene(open, 6);
        run(.3f, false);
        it.give(0, items::GUM), it.h[0].shuffle = 0;
        g.useItem(false);
        run(.6f);
        shoot("use_gum");
        start();
        scene(open, 60);
        run(.3f, false);
        it.give(0, items::SLICK), it.h[0].shuffle = 0;
        g.useItem(false);
        run(.25f);
        shoot("use_slick");
        aim = true;
        if (!it.patches.empty()) {
            const V3 p = it.patches[0].p;
            eye = p + v3(2.2f, 2.4f, -4.5f), at = p, tanH = .5f;
            shoot("use_slick_close");
        }
        aim = false;
        start();
        scene(open, 26);
        run(.3f, false);
        it.give(0, items::WOLF), it.h[0].shuffle = 0;
        g.useItem(false);
        run(.45f);
        shoot("use_wolf_out");
        run(.7f);
        if (!it.wolves.empty()) {
            const items::Wolf q = it.wolves[0];
            shoot("use_wolf_chase");
            aim = true;
            eye = q.p + rightOf(std::atan2(q.way.x, q.way.z)) * 6.f + q.way * 2.5f + UP * 1.6f, at = q.p + UP * .55f, tanH = .45f;
            shoot("use_wolf_close");
            aim = false;
        }
        for (int i = 0; i < 400 && !it.hitsThem; i++)
            run(dt);
        run(.25f);
        shoot("use_wolf_got");
        start();
        scene(open, 30);
        run(.3f, false);
        it.give(0, items::CANDY), it.h[0].shuffle = 0;
        g.useItem(false);
        run(.3f);
        shoot("use_candy");
        // ---- on the receiving end: the warning, then the tumble
        start();
        scene(open, 60);
        put(g.field.r[0].s, open - 16, 1, 14);
        run(.3f, false);
        const int id = 1 + g.field.r[0].who;
        it.since = 99;
        it.give(id, items::SNOWBALL);
        it.roll(s, g.field);
        it.use(s, g.field, id, false);
        run(.15f);
        shoot("warn_snowball");
        run(1.2f);
        shoot("hit_on_us");
    }
    return ok ? 0 : 1;
}

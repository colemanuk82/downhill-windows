// DOWNHILL for Windows - the loud HUD's own checks, run by --test-options: the letters' fill, how the word is shown, and that the big
// pieces stay on the screen and off each other at the narrowest and widest shapes and HUD sizes. No card is needed: nothing is drawn.
#pragma once

static void loudTest() {
    check(UI::glowFill(0, 0) == 0 && UI::glowFill(.25f, 0) == 1 && UI::glowFill(.25f, 1) == 0 && UI::glowFill(1, 3) == 1, "GLOW's letters fill in turn", "%g", UI::glowFill(.4f, 1));
    check(std::fabs(UI::glowFill(.4f, 1) - .6f) < 1e-4f && std::fabs(UI::glowFill(.9f, 3) - .6f) < 1e-4f && UI::glowFill(.9f, 2) == 1, "the one in progress is partly filled", "%g %g", UI::glowFill(.4f, 1), UI::glowFill(.9f, 3));
    check(!UI::frostLook(0, 0, false).shown, "no FROST before the first letter", "%d", 0);
    check(UI::frostLook(1, .1f, false).shown && UI::frostLook(1, 90, false).shown && !UI::frostLook(1, 90, false).cheer, "an unfinished word stays up", "%d", 0);
    check(!UI::frostLook(5, 3, true).shown && UI::frostLook(5, .1f, true).shown, "the minimal HUD shows only its coming", "%d", 0);
    check(UI::frostLook(31, 2, false).cheer && !UI::frostLook(31, 9, false).shown, "the whole word is celebrated, then goes", "%d", 0);
    static UI ui;
    static Options o;
    ui.opt = &o;
    for (const float wide : {4.f / 3, 16.f / 9, 21.f / 9})
        for (const int size : {80, 100, 140}) {
            o.hudSize = size;
            ui.W = 900 * wide * 100 / size, ui.H = 900 * 100.f / size, ui.k = 0; // as hud() sets them
            Sim s;
            s.deep = true, s.phase = RIDE, s.time = 20, s.clock = 20, s.glowM = 1, s.aurora = 9, s.boost = 1, s.boosting = true;
            s.chain = 12, s.chainT = 2, s.tricks = 1;
            ui.boxes.clear();
            ui.hm = {}, ui.frost = 7;
            ui.hm.names = {"Backside 1080 boned stalefish", "Switch double backflip melon", "Frontside 720 tail grab", "Lipslide", "Backside 1080 boned stalefish"};
            ui.hm.open = true, ui.hm.chain = 12, ui.hm.pts = 123456, ui.hm.tricks = 1;
            const float glow = ui.glowLetters(s, ui.W * .5f, 26, 1);
            ui.hm.frost = 7, ui.hm.frostAt = 0;
            ui.frostLetters(s, 46, 196, 1, false);
            ui.nitro(s, ui.W - 46, 164, 1);
            const float head = ui.comboBlock(s, "Backside 1440 boned stalefish", 1);
            int off = 0, on = 0;
            for (size_t i = 0; i < ui.boxes.size(); i++) {
                const F4 r = ui.boxes[i].second;
                off += r.x < 0 || r.y < 0 || r.x + r.z > ui.W || r.y + r.w > ui.H;
                for (size_t j = 0; j < i; j++) {
                    const F4 q = ui.boxes[j].second;
                    on += r.x < q.x + q.z && q.x < r.x + r.z && r.y < q.y + q.w && q.y < r.y + r.w;
                }
            }
            check(!off && !on && ui.boxes.size() >= 4, "the big letters fit and stand apart", "%.2f at %d: %zu pieces, %d off the screen, %d overlaps", wide, size, ui.boxes.size(), off, on);
            check(glow < ui.H * .3f && head > ui.H * .76f, "the trick string keeps to the foot of the screen", "%.2f at %d: from %.0f of %.0f", wide, size, head, ui.H);
        }
}

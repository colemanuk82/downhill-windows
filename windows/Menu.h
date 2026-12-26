// DOWNHILL for Windows - the front page: a short list of the ways in. The mountain, the day and the field are on the Ride page,
// which is UI::title.
#pragma once
#include "UI.h"

enum FrontRow { FR_CAREER, FR_RIDE, FR_OPEN, FR_LESSONS, FR_TOUR, FR_KIT, FR_RECORDS, FR_OPTIONS, FR_QUIT, NFRONT };
static_assert(NFRONT <= A_PLAY0 - A_ROW0, "an act for every row");

struct FrontView {
    int row = FR_RIDE;
    std::string open;       // the open mountain the row is on; empty while there is none, and the row is not shown
    bool openMore = false;  // and whether there are others to turn to
    bool openLocked = false; // it is not won yet
    std::string line[NFRONT]; // shown under the row that is picked
    std::string points;       // stat points waiting, beside Rider and board
};

static int frontNext(int row, int d, bool open) { // up or down, past the row that is not there
    do
        row = (row + d + NFRONT) % NFRONT;
    while (row == FR_OPEN && !open);
    return row;
}

// the name, sprayed: here, and large at the end of the intro film (Intro.h). y is the baseline
static void drawName(UI& ui, float x, float y, float size, float a) {
    const float k = size / 138;
    UI::Shout how;
    how.skew = .14f, how.angle = -.025f, how.ringW = .035f, how.ring = loud::PINK, how.track = .03f;
    ui.spray(x + 230 * k, y - 46 * k, 330 * k, 80 * k, loud::VIOLET, a * .9f, 2);
    ui.shout(x, y, size, "DOWNHILL", loud::YELLOW, a, how);
}

static void drawFront(UI& ui, const FrontView& v, float a, float t) {
    static const char* const NAME[NFRONT] = {"Career", "Ride", "Open mountains", "Lessons", "World Tour", "Rider and board", "Records", "Options", "Quit"};
    const float x = 72, W = ui.W, in = a * ss(.1f, 1.1f, t);
    ui.quad(0, 430, W, 470, INK, .72f * a, 3);
    ui.quad(0, 0, W * .90f, 900, INK, .72f * a, 4);
    ui.quad(0, 0, mn(960, W * .74f), 900, INK, .60f * a, 4);
    drawName(ui, x, 146, 138, in);
    if (!ui.credit.empty())
        ui.text(UI::KEY, W - 40, 40, ui.credit, WHITE, in * .55f, 2);
    ui.halo = .45f;
    float y = 190;
    for (int i = FR_CAREER; i <= FR_RECORDS; i++) {
        if (i == FR_OPEN && v.open.empty())
            continue;
        const bool sel = i == v.row;
        const float h = sel ? 98.f : 60.f;
        const F4 r = {x - 14, y, 600, h};
        const bool lit = !sel && !ui.pad && ui.over(r);
        float end;
        if (sel) {
            ui.selRow({x - 14, y + 6, mx(600.f, ui.wid(UI::MED, v.line[i]) + 36), h - 10}, in);
            end = x + ui.shout(x, y + 54, 66, NAME[i], WHITE, in);
            if (i == FR_OPEN && v.openLocked) { // a padlock by it
                ui.quad(end + 18, y + 22, 18, 22, INK, in, 5, 9, 3.5f);
                ui.quad(end + 14, y + 35, 26, 20, INK, in, 0, 3);
                end += 34;
            }
            if (i == FR_OPEN && v.openMore) { // before the row, so that the arrows win the click
                ui.quad(end + 14, y + 22, 78, 32, INK, in * .8f, 0, 8);
                const float q = ui.capButton(end + 20, y + 44, "←", A_PREV, in);
                end = ui.capButton(q, y + 44, "→", A_NEXT, in);
            }
            ui.text(UI::MED, x + 2, y + 84, v.line[i], INK, in);
        } else
            end = x + ui.shout(x, y + 43, lit ? 52.f : 47.f, NAME[i], lit ? loud::CYAN : WHITE, in);
        if (i == FR_KIT && !v.points.empty())
            ui.chip(end + 18, y + (sel ? 46 : 40), v.points, loud::LIME, in, 26);
        if (a > .5f)
            ui.hot.push_back({r, (Act)(A_ROW0 + i)});
        y += h;
    }
    { // the two that are not for riding, small and side by side
        float q = x;
        for (int i = FR_OPTIONS; i < NFRONT; i++) {
            const bool sel = i == v.row;
            const float w = ui.wid(UI::MED, NAME[i]);
            const F4 r = {q - 12, 724, w + 24, 40};
            if (sel)
                ui.selRow(r, in);
            else if (!ui.pad && ui.over(r))
                ui.quad(r.x, r.y, r.z, r.w, WHITE, in * .14f, 0, 8);
            ui.text(UI::MED, q, 751, NAME[i], sel ? INK : WHITE, in);
            if (a > .5f)
                ui.hot.push_back({r, (Act)(A_ROW0 + i)});
            q += w + 48;
        }
    }
    ui.halo = 0;
    float q = x;
    const float ky = 858, c = in * .9f;
    auto lab = [&](const char* s) { q += ui.text(UI::MED, q + 2, ky, s, WHITE, c) + 26; };
    q = ui.cap(q, ky, "↑", c), q = ui.cap(q, ky, "↓", c);
    lab("Choose");
    q = ui.cap(q, ky, ui.pad ? ui.pad->jump : "Return", c);
    lab("Select");
    q = ui.cap(q, ky, ui.pad ? ui.pad->view : "O", c);
    lab("Options");
}

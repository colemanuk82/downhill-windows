// DOWNHILL for Windows - the Conditions page before a ride, the card of a mountain not yet won, and the word that one has been.
#pragma once
#include "UI.h"

enum CondRow { CR_TIME, CR_WEATHER, CR_SNOW, CR_SURPRISE, CR_RIDE, NCOND };
static const int NHOURS = 5, NSKIES = 6; // as the map was made and four more; four skies and the two that change
struct CondView {
    int row = CR_RIDE;
    int hour = -1, weather = 0, snow = 0; // hour -1 as made; weather 4 clearing, 5 closing in
    std::string mountain;
};
static const char* const COND_HOURS[NHOURS] = {"As the mountain was made", "Daylight", "Golden hour", "Dusk", "Night"};
static const char* const COND_HOUR_NOTES[NHOURS] = {"The light it was built for", "High sun, long views", "Low warm sun and long shadows",
                                                    "The light going, floodlights on", "Floodlights, moon and head torch"};
static const char* condSky(int w) { return w == 4 ? "Clearing" : w == 5 ? "Closing in" : WEATHER_NAMES[std::clamp(w, 0, 3)]; }
static const char* condSkyNote(int w) {
    return w == 4 ? "A storm that blows itself out" : w == 5 ? "Clear at the top, wild at the bottom" : WEATHER_NOTES[std::clamp(w, 0, 3)];
}

// ---------------------------------------------------------------- small icons, out of rounded boxes. (cx, cy) the middle, 40 across
static void icoDisc(UI& ui, float x, float y, float r, Col c, float a) { ui.quad(x - r, y - r, 2 * r, 2 * r, c, a, 0, r); }
static void icoSun(UI& ui, float x, float y, float r, Col c, float a) {
    icoDisc(ui, x, y, r, c, a);
    for (int i = 0; i < 8; i++) {
        const float t = PI * i / 4;
        icoDisc(ui, x + std::cos(t) * (r + 6), y + std::sin(t) * (r + 6), 2.2f, c, a);
    }
}
static void icoCloud(UI& ui, float x, float y, Col c, float a) {
    icoDisc(ui, x - 9, y + 3, 8, c, a);
    icoDisc(ui, x + 1, y - 3, 11, c, a);
    icoDisc(ui, x + 11, y + 4, 7, c, a);
    ui.quad(x - 17, y + 3, 35, 8, c, a, 0, 4);
}
static void icoHour(UI& ui, float x, float y, int h, float a) { // h: 0 as made, then day, golden, dusk, night
    const Col sun = {1.f, .84f, .30f}, gold = {1.f, .62f, .20f}, rose = {.96f, .46f, .40f}, moon = {.85f, .90f, 1.f};
    if (h == 0) { // a peak
        for (int i = 0; i < 13; i++)
            ui.quad(x - 2 - i * 1.5f, y - 12 + i * 2, 4 + i * 3.f, 2, i < 4 ? WHITE : ICE, a, 0);
    } else if (h == 1)
        icoSun(ui, x, y, 9, sun, a);
    else if (h == 2 || h == 3) { // low on the skyline, and half gone
        const float cy = y + (h == 2 ? 0.f : 6.f);
        icoSun(ui, x, cy, 8, h == 2 ? gold : rose, a);
        ui.quad(x - 20, y + 8, 40, 12, INK, a, 0, 2);
        ui.quad(x - 20, y + 8, 40, 3, h == 2 ? gold : rose, a, 0, 1.5f);
    } else {
        icoDisc(ui, x, y, 13, moon, a);
        icoDisc(ui, x + 7, y - 5, 11, INK, a);
        icoDisc(ui, x + 14, y + 8, 1.8f, moon, a);
    }
}
static void icoSky(UI& ui, float x, float y, int w, float a) {
    const Col sun = {1.f, .84f, .30f}, cloud = {.80f, .86f, .94f}, dark = {.50f, .56f, .68f}, flake = {.95f, .98f, 1.f};
    if (w == 0)
        return icoSun(ui, x, y, 9, sun, a);
    if (w == 4)
        icoSun(ui, x + 8, y - 7, 7, sun, a), icoCloud(ui, x - 5, y + 5, cloud, a);
    else if (w == 5)
        icoSun(ui, x - 9, y - 7, 7, sun, a), icoCloud(ui, x + 4, y + 5, dark, a);
    else
        icoCloud(ui, x, y - (w == 1 ? 0.f : 6.f), w == 3 ? dark : cloud, a);
    if (w == 2)
        for (int i = 0; i < 3; i++)
            icoDisc(ui, x - 11 + i * 11, y + 13 + (i == 1 ? 4 : 0), 2.4f, flake, a);
    if (w == 3)
        for (int i = 0; i < 4; i++) // the bolt
            ui.quad(x + 2 - i * 3, y + 6 + i * 4, 7, 5, sun, a, 0, 1);
}
static void icoSnow(UI& ui, float x, float y, int s, float a) { // natural, powder, icy, slush
    if (s == SNOW_ICY) {
        const Col ice = {.55f, .84f, 1.f};
        for (int i = 0; i < 9; i++)
            ui.quad(x - 9 + i * 2.2f - (i < 5 ? i : 8 - i), y - 14 + i * 3.2f, 3 + 2.f * (i < 5 ? i : 8 - i), 3.4f, ice, a, 0, 1);
    } else if (s == SNOW_SLUSH) {
        const Col wet = {.45f, .68f, .92f};
        icoDisc(ui, x, y + 5, 9, wet, a);
        for (int i = 0; i < 6; i++)
            ui.quad(x - 1 - i * 1.4f, y - 14 + i * 3, 2 + i * 2.8f, 3, wet, a, 0, 1);
    } else {
        const int n = s == SNOW_POWDER ? 9 : 5;
        for (int i = 0; i < n; i++)
            icoDisc(ui, x + (i % 3 - 1) * 12.f + (i / 3 % 2) * 5.f - 2, y + (i / 3 - 1) * 11.f + (n == 5 ? 5.f : 0.f), 3.4f, WHITE, a);
    }
}

// the page itself, over the mountain: what is chosen shows behind it (the snow is laid when the ride begins)
static void drawConditions(UI& ui, const CondView& v, float a) {
    ui.hot.clear(); // nothing behind it can be clicked
    const float x = 72, w = 700;
    ui.quad(0, 0, mn(960, ui.W * .74f), 900, INK, .62f * a, 4);
    ui.heading(x, 112, "CONDITIONS", a);
    ui.chip(x, 160, v.mountain, loud::CYAN, a, 30);
    ui.panel(x - 30, 182, w + 50, 540, a);
    float y = 196;
    for (int i = CR_TIME; i <= CR_SNOW; i++, y += 118) {
        const bool sel = v.row == i;
        const F4 r = {x - 8, y, w, 106};
        if (sel)
            ui.selRow(r, a);
        else
            ui.quad(r.x, r.y, r.z, r.w, WHITE, a * .08f, 0, 10);
        static const char* const NAME[3] = {"TIME OF DAY", "WEATHER", "SNOW"};
        const Col lead = sel ? INK : loud::CYAN, main = sel ? INK : WHITE;
        ui.shout(x + 94, y + 30, 30, NAME[i], lead, a, sel ? UI::inked() : UI::Shout{});
        ui.quad(x + 4, y + 20, 66, 66, INK, a, 0, 33);
        const float cx = x + 37, cy = y + 53;
        if (i == CR_TIME)
            icoHour(ui, cx, cy, v.hour + 1, a);
        else if (i == CR_WEATHER)
            icoSky(ui, cx, cy, v.weather, a);
        else
            icoSnow(ui, cx, cy, v.snow, a);
        const char* name = i == CR_TIME ? COND_HOURS[std::clamp(v.hour + 1, 0, NHOURS - 1)] : i == CR_WEATHER ? condSky(v.weather) : SNOW_NAMES[v.snow];
        const char* note = i == CR_TIME ? COND_HOUR_NOTES[std::clamp(v.hour + 1, 0, NHOURS - 1)] : i == CR_WEATHER ? condSkyNote(v.weather) : SNOW_NOTES[v.snow];
        ui.text(UI::HUD, x + 94, y + 65, name, main, a);
        ui.text(UI::MED, x + 94, y + 93, note, main, a);
        ui.quad(x + w - 128, y + 36, 100, 40, loud::NIGHT, a, 0, 9);
        ui.capButton(x + w - 114, y + 62, "←", (Act)(A_COND_LESS + i), a);
        ui.capButton(x + w - 74, y + 62, "→", (Act)(A_COND_MORE + i), a);
    }
    { // surprise me, and away
        const bool sel = v.row == CR_SURPRISE;
        const F4 r = {x - 8, y + 2, 320, 58};
        if (sel)
            ui.selRow(r, a);
        else
            ui.plate(r.x, r.y, r.z, r.w, loud::VIOLET, a * .9f);
        ui.shout(x + 22, y + 45, 42, "SURPRISE ME", sel ? INK : WHITE, a, sel ? UI::inked() : UI::Shout{});
        if (a > .5f)
            ui.hot.push_back({r, A_COND_SURPRISE});
        y += 74;
        const bool go = v.row == CR_RIDE;
        const F4 g = {x - 8, y, 320, 74};
        if (go)
            ui.selRow(g, a);
        else
            ui.plate(g.x, g.y, g.z, g.w, loud::LIME, a * .9f);
        ui.shout(x + 22, y + 56, 62, "RIDE!", go ? INK : WHITE, a, go ? UI::inked() : UI::Shout{}); // as Surprise me
        ui.cap(x + 220, y + 47, ui.pad ? ui.pad->jump : "Return", a, go ? INK : WHITE);
        if (a > .5f)
            ui.hot.push_back({g, A_COND_GO});
    }
    ui.halo = .45f;
    float q = x;
    const float ky = 872;
    q = ui.cap(q, ky, "↑", a), q = ui.cap(q, ky, "↓", a);
    q += ui.text(UI::MED, q + 2, ky, "Choose", WHITE, a) + 26;
    q = ui.cap(q, ky, "←", a), q = ui.cap(q, ky, "→", a);
    q += ui.text(UI::MED, q + 2, ky, "Change", WHITE, a) + 26;
    if (ui.pad) {
        q = ui.cap(q, ky, ui.pad == &playstation ? "Triangle" : "Y", a);
        q += ui.text(UI::MED, q + 2, ky, "Surprise me", WHITE, a) + 26;
    }
    ui.backKeys(q, ky, "Back", A_COND_BACK, a);
    ui.halo = 0;
}

// ---------------------------------------------------------------- a mountain not yet won
static void drawPadlock(UI& ui, float cx, float cy, float s, Col c, float a) { // s: the body's width
    ui.quad(cx - s * .30f, cy - s * .72f, s * .60f, s * .80f, c, a, 5, s * .30f, s * .12f);
    ui.quad(cx - s * .5f, cy - s * .2f, s, s * .72f, c, a, 0, s * .12f);
    ui.quad(cx - s * .09f, cy, s * .18f, s * .28f, INK, a, 0, s * .08f);
}
struct LockView {
    std::string name, wins, orElse;
    float part = 0; // how far to it, 0..1
};
static float lockWide(UI& ui, const LockView& v) {
    return mx(660.f, mx(ui.shoutWide(72, v.name), ui.wid(UI::MED, v.orElse)) + 200);
}
// a dark card over the middle of the screen: the mountain cannot be started
static void drawLockCard(UI& ui, const LockView& v, float x, float y, float a) {
    const float w = lockWide(ui, v), h = 224;
    ui.panel(x, y, w, h, a);
    drawPadlock(ui, x + 82, y + 114, 78, {.62f, .68f, .78f}, a);
    const float tx = x + 170;
    ui.chip(tx, y + 46, "LOCKED MOUNTAIN", loud::PINK, a, 24);
    ui.shout(tx, y + 110, 72, v.name, loud::YELLOW, a);
    ui.text(UI::MED, tx, y + 144, "Win it: " + v.wins, WHITE, a);
    ui.quad(tx, y + 158, 320, 12, WHITE, .18f * a, 0, 6);
    if (v.part > 0)
        ui.quad(tx, y + 158, mx(12.f, 320 * sat(v.part)), 12, loud::LIME, a, 0, 6);
    ui.text(UI::MED, tx, y + 202, v.orElse, ICE, a);
}
// the card as the Ride page shows it, with the ways off it
static void drawLockPage(UI& ui, const LockView& v) {
    ui.hot.clear();
    ui.quad(0, 0, ui.W, 900, INK, .62f, 0);
    const float x = (ui.W - lockWide(ui, v)) * .5f;
    drawLockCard(ui, v, x, 300, 1);
    ui.halo = .45f;
    float q = ui.capButton(x, 570, "←", A_PREV, 1);
    q = ui.capButton(q, 570, "→", A_NEXT, 1);
    ui.text(UI::MED, q + 6, 570, "Other mountains", WHITE, 1);
    ui.backKeys(x + 320, 570, "Main menu", A_FRONT, 1);
    ui.halo = 0;
}
// "New mountain: <name>", big, sliding in from the right. `t` seconds since it came up
static void drawPrize(UI& ui, const std::vector<std::string>& names, float t, float y, float a) {
    if (names.empty())
        return;
    const float in = ui.still() ? 1.f : ss(.2f, .6f, t);
    float w = ui.shoutWide(46, "NEW MOUNTAIN!");
    for (size_t i = 0; i < names.size() && i < 2; i++)
        w = mx(w, ui.shoutWide(68, names[i]));
    w += 76;
    const std::string more = names.size() > 2 ? "and " + std::to_string(names.size() - 2) + " more" : "";
    const float h = 82 + 66 * (float)std::min<size_t>(names.size(), 2) + (more.empty() ? 0 : 28);
    const float x = ui.W - 52 - w + (1 - in) * (w + 70), q = a * sat(in * 3);
    ui.burst(x + 30, y + 24, 66, loud::PINK, q, 16, ui.still() ? 0.f : t * .2f);
    ui.plate(x, y, w, h, loud::YELLOW, q, .08f, -.012f);
    ui.shout(x + 38, y + 56, 46, "NEW MOUNTAIN!", loud::PINK, q);
    float ly = y + 124;
    for (size_t i = 0; i < names.size() && i < 2; i++, ly += 66)
        ui.shout(x + 38, ly, 68, names[i], WHITE, q);
    if (!more.empty())
        ui.text(UI::MED, x + 38, ly - 20, more, INK, q);
}

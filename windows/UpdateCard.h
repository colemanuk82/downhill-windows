// DOWNHILL for Windows - the card on the front page that says a new version is out.
#pragma once
#include "UI.h"
#include "Update.h"
#include <algorithm>
#include <functional>

struct UpdateCard {
    enum View { SHUT, ASK, FETCHING, STUCK }; // STUCK: it cannot be done from here, and why
    enum Do { NOTHING, NOW, LATER, SKIP, CANCEL, RELEASE_PAGE };
    View view = SHUT;
    std::string title, why;
    std::vector<std::string> notes;
    float got = 0; // of the download, 0..1
    int sel = 0;
    std::vector<std::pair<F4, Do>> hot;

    std::vector<std::pair<Do, const char*>> choices() const {
        if (view == ASK)
            return {{NOW, "Update now"}, {LATER, "Later"}, {SKIP, "Skip this version"}};
        if (view == FETCHING)
            return {{CANCEL, "Cancel"}};
        if (view == STUCK)
            return {{RELEASE_PAGE, "Open the download page"}, {LATER, "Later"}};
        return {};
    }
    void show(View v) { view = v, sel = 0, hot.clear(); }
    void move(int d) {
        const int n = (int)choices().size();
        if (n)
            sel = (sel + d + n) % n;
    }
    Do chosen() const {
        const auto c = choices();
        return c.empty() ? NOTHING : c[(size_t)std::min<int>(sel, (int)c.size() - 1)].first;
    }
    Do back() const { return view == FETCHING ? CANCEL : LATER; }
    Do at(float x, float y, float k) { // x, y in pixels
        for (size_t i = 0; k > 0 && i < hot.size(); i++) {
            const F4 r = hot[i].first;
            if (x / k >= r.x && y / k >= r.y && x / k < r.x + r.z && y / k < r.y + r.w)
                return sel = (int)i, hot[i].second;
        }
        return NOTHING;
    }
    void draw(UI& ui) {
        hot.clear();
        if (view == SHUT)
            return;
        const float w = 760, x = (ui.W - w) * .5f, y = 180;
        const float lines = view == ASK ? 32.f * notes.size() : 70;
        const auto c = choices();
        const float h = 150 + lines + 58.f * c.size() + 36;
        ui.quad(0, 0, ui.W, 900, INK, .70f, 0);
        ui.panel(x, y, w, h, 1);
        UI::Shout how;
        how.align = 1;
        ui.shout(ui.W * .5f, y + 92, ui.shoutFit(66, title, w - 90), title, loud::YELLOW, 1, how);
        float q = y + 146;
        if (view == ASK)
            for (const std::string& s : notes)
                ui.text(UI::MED, x + 60, q, s, ICE, 1), q += 32;
        else {
            ui.text(UI::MED, ui.W * .5f, q, why, ICE, 1, 1);
            if (view == FETCHING) {
                ui.quad(x + 80, q + 22, w - 160, 14, WHITE, .2f, 0, 7);
                ui.quad(x + 80, q + 22, (w - 160) * std::clamp(got, 0.f, 1.f), 14, loud::LIME, 1, 0, 7);
            }
            q += 70;
        }
        q += 16;
        for (size_t i = 0; i < c.size(); i++, q += 58) {
            const F4 r = {x + 150, q, w - 300, 46};
            hot.push_back({r, c[i].first});
            const bool on = (int)i == sel;
            if (on)
                ui.selRow(r, 1);
            else
                ui.quad(r.x, r.y, r.z, r.w, WHITE, .12f, 0, 6);
            ui.text(UI::MED, ui.W * .5f, q + 31, c[i].second, on ? INK : WHITE, 1, 1);
        }
    }
};

// ---------------------------------------------------------------- when to look, what to show and what each button does.
// The window hands it keys, the pad and clicks; the settings file and the web come in as calls, so a test can stand in for both.
struct Updates {
    bool allowed = false; // never in a test, a proof or a measurement
    std::function<std::string(const char*)> read;
    std::function<void(const char*, const std::string&)> write;
    std::function<void()> openPage;
    std::function<bool(const std::wstring& setup, const std::wstring& dir)> run;
    upd::Transport transport = upd::winhttp;
    std::wstring dir, store; // the game's folder, and where a download is kept
    UpdateCard card;
    upd::JobPtr found, fetching; // the last check, and the download under way
    std::string note = "Version " DH_VERSION; // for Options
    bool started = false, seen = false, asked = false, pending = false, quit = false;
    double shownAt = 0, now = 0;

    bool open() const { return card.view != UpdateCard::SHUT; }
    void start(bool on, long long clock) { // once, when the menu is first up
        if (started || !allowed)
            return;
        started = true;
        upd::clean(store);
        if (on && upd::due(clock, std::atoll(read("updateChecked").c_str()))) {
            write("updateChecked", std::to_string(clock));
            found = upd::check(transport, upd::wholeGame(dir));
        }
    }
    void checkNow(long long clock) { // from Options: whatever the clock says, and a skipped version is offered again
        if (!allowed || fetching)
            return;
        started = asked = true;
        seen = pending = false;
        write("updateChecked", std::to_string(clock));
        found = upd::check(transport, upd::wholeGame(dir));
        note = "Looking...";
    }
    void tick(bool atMenu, double t) {
        now = t;
        if (found && found->phase != upd::CHECKING && !seen) {
            seen = true;
            const int p = found->phase;
            if (p == upd::FOUND) {
                note = "Version " + found->rel.ver.text() + " is out";
                pending = upd::offered(found->rel, read("updateSkip"), asked);
            } else
                note = p == upd::CURRENT ? "Version " DH_VERSION " is the newest" : found->why;
        } else if (found && found->phase == upd::CHECKING)
            note = "Looking...";
        if (pending && atMenu && !open()) {
            pending = false;
            card.title = "VERSION " + found->rel.ver.text() + " IS OUT";
            card.notes = upd::plainNotes(found->rel.notes);
            card.show(UpdateCard::ASK);
            shownAt = t;
        }
        if (!fetching)
            return;
        const int p = fetching->phase;
        if (p == upd::DOWNLOADING) {
            const uint64_t got = fetching->got, all = fetching->asset.size;
            card.got = all ? (float)((double)got / (double)all) : 0;
            char b[80];
            snprintf(b, sizeof b, "Downloading: %.0f of %.0f MB", got / 1e6, all / 1e6);
            card.why = got < all ? b : "Checking the download";
        } else if (p == upd::READY && !quit) {
            if (run(fetching->file, dir)) {
                quit = true;
                card.title = "STARTING THE UPDATE";
                card.why = "The game will close and start again.";
            } else
                stuck("The update could not be started."), fetching.reset();
        } else if (p == upd::FAILED) {
            stuck(fetching->why + ".");
            fetching.reset();
        }
    }
    void stuck(const std::string& why) {
        card.title = "NOT UPDATED";
        card.why = why;
        card.show(UpdateCard::STUCK);
        shownAt = now;
    }
    void act(UpdateCard::Do d) {
        if (quit || d == UpdateCard::NOTHING || now - shownAt < .5) // a press already on its way when the card came up is not a yes
            return;
        if (d == UpdateCard::NOW) {
            if (!upd::writable(dir))
                return stuck("The game's folder cannot be written to.");
            fetching = upd::download(*found, store, transport);
            card.title = "GETTING VERSION " + found->rel.ver.text();
            card.why = "Downloading";
            card.got = 0;
            return card.show(UpdateCard::FETCHING);
        }
        if (d == UpdateCard::SKIP)
            write("updateSkip", found->rel.ver.text());
        if (d == UpdateCard::CANCEL && fetching)
            fetching->cancel = true, fetching.reset();
        if (d == UpdateCard::RELEASE_PAGE)
            openPage();
        card.show(UpdateCard::SHUT);
    }
    // keys, as virtual key codes
    void key(WPARAM vk, bool again) {
        if (vk == VK_UP || vk == VK_LEFT)
            card.move(-1);
        else if (vk == VK_DOWN || vk == VK_RIGHT || vk == VK_TAB)
            card.move(1);
        else if ((vk == VK_RETURN || vk == VK_SPACE) && !again)
            act(card.chosen());
        else if ((vk == VK_ESCAPE || vk == VK_BACK) && !again)
            act(card.back());
    }
    void click(float x, float y, float k) { act(card.at(x, y, k)); }
    void draw(UI& ui, bool atMenu) {
        if (!atMenu) {
            card.hot.clear();
            return;
        }
        ui.text(UI::KEY, ui.W - 24, 884, "Version " DH_VERSION, WHITE, .6f, 2);
        card.draw(ui);
    }
};

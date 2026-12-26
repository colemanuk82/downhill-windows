// DOWNHILL - controller input and the screen actions shared by keyboard, mouse and gamepad.
#pragma once
#ifdef __OBJC__
#import <GameController/GameController.h>
#endif
#include "Sim.h"

enum Mode { M_TITLE = 0, M_RIDE = 1, M_PAUSE = 2, M_RESULTS = 3, M_REPLAY = 4 };
enum Act { A_NONE, A_START, A_RESUME, A_RESTART, A_MUTE, A_FULL, A_QUIT, A_PAUSE, A_WATCH, A_SKIP, A_SAVE, A_PORTRAIT,
           A_DLSS, A_GENERATE, // from here on, Windows only
           A_PREV, A_NEXT, A_SNOW, A_RIVALS, A_MENU, A_MARK, A_RETURN, A_HOUR, A_PHOTO, A_OPTIONS, A_TORCH, A_ITEM,
           A_BOOK, A_JACKET, A_WEATHER, // the records screen, and the next jacket
           A_SPECIALS,                  // the pause screen's list of special tricks, on and off
           A_KIT, A_RIDER_PREV, A_RIDER_NEXT, A_BOARD_PREV, A_BOARD_NEXT, A_WEAR_PREV, A_WEAR_NEXT, // rider, board and jacket: open or shut, and change
           A_CAREER, A_CAREER_GO, A_SEASON_PREV, A_SEASON_NEXT,
           A_STATS, A_RESPEC, A_STAT_WHEN, A_STAT_MORE, A_STAT_LESS = A_STAT_MORE + 8, // the stats page: a step on or off the nth
           A_PIECES = A_STAT_LESS + 8, A_PIECE_RESET, A_PIECE_MORE, A_PIECE_LESS = A_PIECE_MORE + 16, // the wardrobe page, and one along or back on its nth row
           A_OFFER_YES = A_PIECE_LESS + 16, A_OFFER_NO, // the lessons, offered at the first launch
           A_TRACK,                                      // the next song
           A_COND_GO, A_COND_BACK, A_COND_SURPRISE, A_COND_LESS, A_COND_MORE = A_COND_LESS + 3, // the Conditions page: one back or on, on its nth row
           A_FRONT = A_COND_MORE + 3, A_ROW0, // back to the front page, and A_ROW0 + n its nth row (windows/Menu.h)
           A_PLAY0 = A_ROW0 + 16, // A_PLAY0 + n picks the nth mode of the menu, the tour last
           A_MAD = A_PLAY0 + 15, // Mad Racing: a race, with parcels and what is in them
           A_SWATCH = A_PLAY0 + 16, // and A_SWATCH + n the nth jacket
           A_MAP = A_SWATCH + 64, A_SPOT0 }; // the map of an open mountain, and A_SPOT0 + n the nth place to start from

struct PadLabels {
    const char *jump, *back, *menu, *brake, *tuck, *backflip, *frontflip, *view;
};
inline constexpr PadLabels xbox = {"A", "B", "Menu", "LT", "RT", "LB", "RB", "View"};
inline constexpr PadLabels playstation = {"Cross", "Circle", "Options", "L2", "R2", "L1", "R1", "Share"};

struct PadReport {
    enum Key : unsigned {
        Jump = 1,
        Back = 2,
        Menu = 4,
        Backflip = 8,
        Frontflip = 16,
        Left = 32,
        Right = 64,
        Up = 128,
        Down = 256,
        NavUp = 512,
        NavDown = 1024,
        Watch = 2048,
        Save = 4096,
        View = 8192,
        Stick = 16384, // the right stick pressed in
        LStick = 32768 // and the left one
    };
    float x = 0, y = 0, brake = 0, tuck = 0;
    unsigned keys = 0;
    float rx = 0, ry = 0; // the right stick: looking round
};

#ifdef __OBJC__
inline const PadLabels* padLabels(GCController* device) {
    NSString* category = device.productCategory;
    return
        [category isEqualToString:GCProductCategoryDualShock4] || [category isEqualToString:GCProductCategoryDualSense]
            ? &playstation
            : &xbox;
}

inline PadReport readPad(GCExtendedGamepad* p) {
    using K = PadReport;
    return {p.leftThumbstick.xAxis.value, p.leftThumbstick.yAxis.value, p.leftTrigger.value, p.rightTrigger.value,
            (p.buttonX.pressed ? K::Watch : 0u) | (p.buttonY.pressed ? K::Save : 0u) |
                (p.buttonA.pressed ? K::Jump : 0u) | (p.buttonB.pressed ? K::Back : 0u) |
                (p.buttonMenu.pressed ? K::Menu : 0u) | (p.leftShoulder.pressed ? K::Backflip : 0u) |
                (p.rightShoulder.pressed ? K::Frontflip : 0u) | (p.dpad.left.pressed ? K::Left : 0u) |
                (p.dpad.right.pressed ? K::Right : 0u) | (p.dpad.up.pressed ? K::Up : 0u) |
                (p.dpad.down.pressed ? K::Down : 0u) | (p.rightThumbstickButton.pressed ? K::Stick : 0u),
            p.rightThumbstick.xAxis.value, p.rightThumbstick.yAxis.value};
}
#endif

struct Pad {
    using K = PadReport;
#ifdef _WIN32
    static constexpr Act rows[] = {A_RESUME, A_RESTART, A_MENU, A_OPTIONS, A_PHOTO, A_SPECIALS, A_QUIT};
#else
    static constexpr Act rows[] = {A_RESUME, A_RESTART, A_MUTE, A_FULL, A_QUIT};
#endif
    int row = 0;
    unsigned held = 0, taps = 0, blocked = 0;
    bool blockStick = false, blockBrake = false, blockTuck = false;
    float steer = 0, brake = 0, tuck = 0, lean = 0;
    float lookX = 0, lookY = 0; // the head turned: right and up, 0 when the stick is let go
    float dead = .15f, sens = 1; // the player's stick settings, and which trigger is which
    bool swapped = false;

    // Re-arm each held control separately after focus changes, pairing or entering a new screen.
    void reset(PadReport s = {}) {
        const float d = dead, k = sens;
        const bool w = swapped;
        *this = {};
        dead = d, sens = k, swapped = w;
        if (swapped)
            std::swap(s.brake, s.tuck);
        blocked = s.keys;
        blockStick = std::hypot(s.x, s.y) > dead;
        blockBrake = s.brake > .07f;
        blockTuck = s.tuck > .07f;
    }

    // Called for every device event, including quick button taps entirely between two draws.
    bool sample(PadReport s) {
        if (swapped)
            std::swap(s.brake, s.tuck);
        blocked &= s.keys;
        unsigned keys = s.keys & ~blocked;
        const float r = std::hypot(s.x, s.y);
        blockStick &= r > dead;
        const float t = blockStick ? 0 : sat((r - dead) / (.98f - dead));
        // Radial deadzone, fine control near centre and full lock at the rim. The sim already smooths steering.
        const float turn = t > 0 ? mx(-1, mn(1, (s.x / r) * t * (.65f + .35f * t) * sens)) : 0;
        if (!blockStick) {
            if (s.y > (held & K::NavUp ? .36f : .65f))
                keys |= K::NavUp;
            if (s.y < (held & K::NavDown ? -.36f : -.65f))
                keys |= K::NavDown;
        }
        // weight, fore and aft. Its own notch at the centre, so that a hard carve does not rock the board
        const float ly = r > 0 ? (s.y / r) * t : 0;
        lean = std::fabs(ly) < .28f ? 0 : (ly > 0 ? 1.f : -1.f) * (std::fabs(ly) - .28f) / .72f;
        const float rr = std::hypot(s.rx, s.ry), rt = sat((rr - .2f) / .78f);
        lookX = rt > 0 ? s.rx / rr * rt : 0;
        lookY = rt > 0 ? s.ry / rr * rt : 0;
        blockBrake &= s.brake > .07f;
        blockTuck &= s.tuck > .07f;
        const float left = blockBrake ? 0 : sat((s.brake - .07f) / .93f);
        const float right = blockTuck ? 0 : sat((s.tuck - .07f) / .93f);
        const bool used = (keys & ~held) || std::fabs(turn) > .08f || left > .06f || right > .06f;
        taps |= keys & ~held;
        held = keys;
        steer = turn;
        brake = left;
        tuck = right;
        return used;
    }

    Act frame(Mode mode, float modeTime, Input& in) {
        const unsigned pressed = taps, down = held | taps;
        taps = 0;
        if (mode == M_REPLAY)
            return (pressed & (K::Menu | K::Back | K::Jump)) ? A_SKIP : A_NONE;
#ifdef _WIN32
        if ((mode == M_PAUSE || mode == M_RESULTS) && (pressed & K::Left)) // the D-pad's left is the next song, off the run
            return A_TRACK;
#endif
        if (mode == M_PAUSE) {
            if (pressed & (K::Back | K::Menu))
                return A_RESUME;
            if (pressed & (K::Up | K::NavUp))
                row = std::max(0, row - 1);
            if (pressed & (K::Down | K::NavDown))
                row = std::min(int(std::size(rows)) - 1, row + 1);
            return pressed & K::Jump ? rows[row] : A_NONE;
        }
        row = 0;
        if (mode != M_RIDE)
            return (mode == M_TITLE || modeTime > .5f) && (pressed & (K::Jump | K::Menu)) ? A_START : A_NONE;
        if (pressed & K::Menu)
            return A_PAUSE;
#ifdef _WIN32
        // the D-pad's right is the head torch on the run, so neither side of it steers: that is the stick's work
        if (!in.steer)
            in.steer = steer;
#else
        if (!in.steer)
            in.steer = down & (K::Right | K::Left) ? float(bool(down & K::Right)) - float(bool(down & K::Left)) : steer;
#endif
        if (!in.lean)
            in.lean = lean;
        in.brake = std::max(in.brake, down & K::Down ? 1.f : brake);
        in.up = std::max(in.up, down & K::Up ? 1.f : tuck);
        in.jump |= bool(down & K::Jump);
        if (!in.flip)
            in.flip = float(bool(down & K::Frontflip)) - float(bool(down & K::Backflip));
#ifdef _WIN32
        if (pressed & K::Right)
            return A_TORCH;
        if (pressed & K::Left)
            return A_TRACK;
#endif
        return A_NONE;
    }
};

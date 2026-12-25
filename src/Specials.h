// DOWNHILL - the special tricks: what they are called, what they pay, and how they are asked for. Header only, no state.
#pragma once

// The meter fills from tricks landed (variety counts, the same one again counts for little), from things threaded close and
// from shoves. Full, the Aurora comes up for a while: more pop, more push, faster spins, and the specials.
static constexpr float AURORA_SECONDS = 20;
static constexpr int NPIPS = 5; // the steps the meter is drawn in

// In the air: hold the grab and tap a flip button. Which button, and which way the stick or keys point, picks the trick.
// The order is direction * 2 + button: none, left, right, forward, back; back flip button first
static constexpr int NSPECIAL = 10;
struct Special {
    const char* name;
    const char* how; // the direction and the button, for the lists
    int points;
};
static const Special SPECIALS[NSPECIAL] = {
    {"Weathervane", "no direction, back flip", 4000},
    {"Long reach", "no direction, front flip", 4100},
    {"Rafter", "left, back flip", 5000},
    {"Maypole", "left, front flip", 4600},
    {"Drawbridge", "right, back flip", 4300},
    {"Kite string", "right, front flip", 4700},
    {"Sea dive", "forward, back flip", 4800},
    {"Bowsprit", "forward, front flip", 4200},
    {"Deckchair", "back, back flip", 3900},
    {"Cartwheel", "back, front flip", 5100},
};
// Beyond the ten: on a rail, in a press, and the hand on the lip of a pipe (which needs no meter). The numbers carry on for the pose
enum { SP_TIGHTROPE = NSPECIAL, SP_LAMPLIGHTER, SP_WHIRLPOOL, SP_LIPSTAND, NPOSE };
static const char* const MORE_NAMES[NPOSE - NSPECIAL] = {"Tightrope", "Lamplighter", "Whirlpool", "Lip stand"};
static const char* specialName(int k) { return k < NSPECIAL ? SPECIALS[k].name : MORE_NAMES[k - NSPECIAL]; }

// the shape of one in the air: getting into it, the least it can be held, getting out of it. Holding the grab holds the pose
static constexpr float SP_OUT = .30f, SP_HOLD = .35f, SP_IN = .30f;
static constexpr float SP_NEEDS = .75f; // seconds of air left, at least, for one to be started. Less than the whole thing: it can be got wrong

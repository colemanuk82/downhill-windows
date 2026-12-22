// CPU-only state checks. Compile as Objective-C++ as in scripts/test.sh to include a writable Apple controller.
#include "Controller.h"
#include <cassert>

using K = PadReport;

static Input ride(Pad& pad, Input keyboard = {}) {
    assert(pad.frame(M_RIDE, 0, keyboard) == A_NONE);
    return keyboard;
}

static void axes() {
    Pad pad;
    assert(!pad.sample({.1f, .1f, .05f, .04f}));
    auto neutral = ride(pad);
    assert(!neutral.steer && !neutral.up && !neutral.brake);
    float prev = 0;
    for (int i = 16; i <= 100; ++i) {
        float x = i / 100.f;
        pad.sample({x});
        float v = ride(pad).steer;
        assert(v >= prev && v <= 1);
        pad.sample({-x});
        assert(std::fabs(v + ride(pad).steer) < .0001f);
        prev = v;
    }
    assert(prev == 1);
    pad.sample({.6f, .8f, .535f, 1});
    auto analog = ride(pad);
    assert(std::fabs(analog.steer - .6f) < .001f && std::fabs(analog.brake - .5f) < .001f && analog.up == 1);
    pad.sample({.5f, 0, 0, 0, K::Left | K::Down});
    auto digital = ride(pad);
    assert(digital.steer == -1 && digital.brake == 1);
    pad.sample({0, 0, 0, 0, K::Right | K::Up | K::Frontflip});
    digital = ride(pad);
    assert(digital.steer == 1 && digital.up == 1 && digital.flip == 1);
    auto mixed = ride(pad, {-1, 0, 1, true, -1});
    assert(mixed.steer == -1 && mixed.brake == 1 && mixed.jump && mixed.flip == -1);
}

static void actions() {
    Pad pad;
    Input in;
    auto key = [&](unsigned buttons) { pad.sample({0, 0, 0, 0, buttons}); };
    auto tap = [&](unsigned buttons) {
        key(buttons);
        key(0);
    };
    tap(K::Jump);
    assert(pad.frame(M_TITLE, 0, in) == A_START && !ride(pad).jump);
    tap(K::Jump | K::Backflip);
    auto trick = ride(pad);
    assert(trick.jump && trick.flip == -1);
    assert(!ride(pad).jump && !ride(pad).flip);
    key(K::Frontflip | K::Backflip);
    assert(!ride(pad).flip);
    key(K::Menu);
    assert(pad.frame(M_RIDE, 0, in) == A_PAUSE);
    assert(pad.frame(M_PAUSE, 0, in) == A_NONE);
    pad.sample({0, -.75f});
    assert(pad.frame(M_PAUSE, 0, in) == A_NONE && Pad::rows[pad.row] == A_RESTART);
    pad.sample({0, -.5f});
    pad.sample({0, -.79f});
    assert(pad.frame(M_PAUSE, 0, in) == A_NONE && Pad::rows[pad.row] == A_RESTART);
    tap(K::Jump);
    assert(pad.frame(M_PAUSE, 0, in) == A_RESTART);
    tap(K::Down);
    assert(pad.frame(M_PAUSE, 0, in) == A_NONE && Pad::rows[pad.row] == A_MUTE);
    tap(K::Back);
    assert(pad.frame(M_PAUSE, 0, in) == A_RESUME);
    key(K::Jump);
    assert(pad.frame(M_RESULTS, .1f, in) == A_NONE);
    assert(pad.frame(M_RESULTS, 2, in) == A_NONE);
    tap(0);
    tap(K::Jump);
    assert(pad.frame(M_RESULTS, 2, in) == A_START);
    tap(K::Watch);
    assert(pad.frame(M_RIDE, 2, in) == A_WATCH);
    tap(K::Back);
    assert(pad.frame(M_REPLAY, 2, in) == A_SKIP);
    tap(K::Save);
    assert(pad.frame(M_RESULTS, 2, in) == A_SAVE);
    tap(K::Save | K::Backflip);
    assert(pad.frame(M_PAUSE, 2, in) == A_PORTRAIT);
    PadReport held{.9f, 0, 0, .8f, K::Jump | K::Backflip | K::Down};
    pad.reset(held);
    pad.sample(held);
    auto blocked = ride(pad);
    assert(!blocked.jump && !blocked.steer && !blocked.up && !blocked.brake && !blocked.flip);
    key(0);
    key(K::Jump);
    assert(ride(pad).jump);
    pad.reset();
    assert(!ride(pad).jump);
}

#ifdef __OBJC__
static void appleProfile() {
    @autoreleasepool {
        GCController* device = [GCController controllerWithExtendedGamepad];
        assert(device.isSnapshot);
        GCExtendedGamepad* profile = device.extendedGamepad;
        assert(profile);
        [profile.leftThumbstick setValueForXAxis:-.75f yAxis:0];
        [profile.rightTrigger setValue:.6f];
        [profile.buttonA setValue:1];
        [profile.leftShoulder setValue:1];
        Pad pad;
        pad.sample(readPad(profile));
        Input in = ride(pad);
        assert(in.steer < -.4f && in.up > .5f && in.up < .7f && in.jump && in.flip == -1);
        [profile.leftShoulder setValue:0];
        [profile.buttonA setValue:0];
        [profile.rightShoulder setValue:1];
        [profile.dpad setValueForXAxis:1 yAxis:0];
        [profile.leftTrigger setValue:1];
        pad.sample(readPad(profile));
        in = ride(pad);
        assert(in.steer == 1 && in.brake == 1 && !in.jump && in.flip == 1);
        [profile.buttonMenu setValue:1];
        pad.sample(readPad(profile));
        assert(pad.frame(M_RIDE, 0, in) == A_PAUSE);
        [profile.buttonB setValue:1];
        pad.sample(readPad(profile));
        assert(pad.frame(M_PAUSE, 0, in) == A_RESUME);
    }
}
#endif

int main() {
    axes();
    actions();
#ifdef __OBJC__
    appleProfile();
#endif
    puts("Controller input checks passed");
}

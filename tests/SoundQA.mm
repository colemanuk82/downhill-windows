// DOWNHILL / standalone offline audition and interface checks.
// This executable never calls start(), stop(), or any audio device API.
// Run via scripts/test.sh. All times are measured on the output sample clock.
#import <Cocoa/Cocoa.h>
#import <MetalKit/MetalKit.h>
#import <AVFoundation/AVFoundation.h>
#import <AudioToolbox/AudioToolbox.h>
#import <AudioUnit/AudioUnit.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>
#include "../src/SnowAudio.h"

namespace snow_qa {
constexpr int rate = 48000, seconds = 16, samples = seconds * rate;
constexpr int controls = 100, step = rate / controls;
static_assert(rate % controls == 0 && sizeof(float) == 4, "unexpected audio format");
using Audio = std::vector<float>;
struct Input {
    float speed = 0, turn = 0, brake = 0;
    bool air = false;
    float height = 0, landing = 0;
    bool hit = false, gate = false, finish = false;
    int mode = 1;
    bool mute = false;
};

double smooth(double t, double start, double end) {
    double x = std::clamp((t - start) / (end - start), 0., 1.);
    return x * x * (3. - 2. * x);
}
Input route(int tick, int skipJump) {
    Input f;
    if (tick < 100) {
        f.mode = 0;
        return f;
    }
    const double t = tick / double(controls);
    f.speed = float(12 + 8 * smooth(t, 1., 3.15) - 3 * smooth(t, 4.47, 4.97) - 6 * smooth(t, 5.28, 5.92) +
                    13 * smooth(t, 5.94, 9.06) + 3 * smooth(t, 10.1, 11.) - 9 * smooth(t, 11., 11.4) -
                    9 * smooth(t, 11.91, 12.15) + 14 * smooth(t, 12.15, 15.03));
    f.turn = float(.83 * std::sin(4.41 * t - .82) + .13 * std::sin(8.7 * t));
    f.brake = float(.86 * smooth(t, 5.1, 5.49) * (1. - smooth(t, 5.64, 5.97)));
    f.gate = tick == 194 || tick == 624 || tick == 859 || tick == 1422;
    f.hit = tick == 1191;
    {
        auto air = [&](int start, int end, float strength) {
            if (tick >= start && tick < end) {
                double x = (tick - start) / double(controls);
                double duration = (end - start) / double(controls);
                f.air = true;
                f.height = float(4.905 * x * (duration - x));
            }
            if (tick == end)
                f.landing = strength;
        };
        if (skipJump != 1)
            air(324, 453, .57f);
        if (skipJump != 2)
            air(906, 1100, .98f);
    }
    if (tick >= 680 && tick < 765)
        f.mode = 2;
    f.mute = tick >= 1275 && tick < 1355;
    f.finish = tick == 1505;
    if (tick >= 1506)
        f.mode = 3;
    return f;
}

// One output block is 10 ms. Vary the subdivision, including an odd size,
// to exercise several callback lengths between successive updates.
Audio generate(int skipJump = 0) {
    auto synth = std::make_unique<SnowAudio>();
    Audio data(2 * samples);
    constexpr int guard = 32;
    constexpr float mark = 321.375f;
    std::array<float, 2 * step + 2 * guard> scratch{};
    for (int tick = 0; tick < seconds * controls; ++tick) {
        const auto f = route(tick, skipJump);
        synth->update(f.speed, f.turn, f.brake, f.air, f.height, f.landing, f.hit, f.gate, f.finish, f.mode, f.mute);
        for (int cursor = 0; cursor < step;) {
            constexpr int pattern[] = {480, 256, 127, 192, 64, 311};
            const int frames = std::min(step - cursor, pattern[tick % 6]);
            const int start = step * tick + cursor;
            scratch.fill(mark);
            float* const dst = scratch.data() + guard;
            std::fill_n(dst, 2 * frames, 0.f);
            synth->renderOffline(dst, frames);
            for (int j = 0; j < guard; ++j) {
                if (scratch[j] != mark || dst[2 * frames + j] != mark) {
                    std::fprintf(stderr, "Buffer guard changed at frame %d, call length %d\n", start, frames);
                    throw std::runtime_error("renderOffline buffer boundary violation");
                }
            }
            for (int j = 0; j < 2 * frames; ++j) {
                if (!std::isfinite(dst[j])) {
                    std::fprintf(stderr, "Nonfinite output at frame %d, channel %d\n", start + j / 2, j % 2);
                    throw std::runtime_error("nonfinite sample");
                }
            }
            std::copy_n(dst, 2 * frames, data.data() + 2 * start);
            cursor += frames;
        }
    }
    return data;
}

// Float WAV preserves values above unity, if any, for diagnosis. Target
// is little-endian Apple Silicon. The fact chunk reports stereo frames.
void wave(const Audio& a) {
    FILE* out = std::fopen("audition.wav", "wb");
    if (!out)
        throw std::runtime_error("cannot create audition.wav");
    auto tag = [&](const char* s) { std::fwrite(s, 1, 4, out); };
    auto put = [&](uint32_t n, int bytes) {
        for (int j = 0; j < bytes; ++j)
            std::fputc((n >> (8 * j)) & 255, out);
    };
    const uint32_t size = uint32_t(a.size() * sizeof(float));
    tag("RIFF");
    put(48 + size, 4);
    tag("WAVE");
    tag("fmt ");
    put(16, 4);
    put(3, 2);
    put(2, 2);
    put(rate, 4);
    put(rate * 8, 4);
    put(8, 2);
    put(32, 2);
    tag("fact");
    put(4, 4);
    put(samples, 4);
    tag("data");
    put(size, 4);
    const bool written = std::fwrite(a.data(), 1, size, out) == size && !std::ferror(out);
    if (std::fclose(out) || !written)
        throw std::runtime_error("incomplete audition.wav");
}
double db(double v) {
    return v > 0 ? 20 * std::log10(v) : -std::numeric_limits<double>::infinity();
}
struct Meter {
    double rms = 0, peak = 0, hf = 0, dcL = 0, dcR = 0, correlation = 0;
    int peakFrame = 0, over = 0;
};
Meter measure(const Audio& a, int start, int end, const Audio* subtract = nullptr) {
    const int first = start * step, last = end * step;
    Meter m;
    double lo[2] = {}, square[2] = {}, cross = 0;
    // Single-pole 2 kHz high-pass proxy for changes in edge texture.
    const double alpha = 1. - std::exp(-6.283185307179586 * 2000. / rate);
    for (int i = std::max(0, first - 256); i < last; ++i) {
        double pair[2];
        for (int c = 0; c < 2; ++c) {
            const int n = i * 2 + c;
            const double x = a[n] - (subtract ? (*subtract)[n] : 0.);
            pair[c] = x;
            lo[c] += alpha * (x - lo[c]);
            if (i < first)
                continue;
            if (std::abs(x) > m.peak) {
                m.peak = std::abs(x);
                m.peakFrame = i;
            }
            if (std::abs(x) >= 1.)
                ++m.over;
            square[c] += x * x;
            m.hf += (x - lo[c]) * (x - lo[c]);
        }
        if (i >= first) {
            m.dcL += pair[0];
            m.dcR += pair[1];
            cross += pair[0] * pair[1];
        }
    }
    const double n = last - first;
    m.rms = std::sqrt((square[0] + square[1]) / (2 * n));
    m.hf = std::sqrt(m.hf / (2 * n));
    m.dcL /= n;
    m.dcR /= n;
    if (square[0] * square[1] > 0.)
        m.correlation = cross / std::sqrt(square[0] * square[1]);
    return m;
}
int run() {
    auto a = generate();
    wave(a);
    auto again = generate();
    auto skipFirst = generate(1);
    auto skipSecond = generate(2);
    const bool repeat = !std::memcmp(a.data(), again.data(), a.size() * sizeof(float));
    const auto meter = measure(a, 0, 1600);
    std::printf("audition.wav   16.000 s   768000 stereo frames   48000 Hz   IEEE float\n");
    std::printf("Peak %.7f (%.2f dBFS) at %.6f s   samples at/over full scale %d\n", meter.peak, db(meter.peak),
                meter.peakFrame / double(rate), meter.over);
    std::printf("RMS %.2f dBFS   DC L/R %+.6g %+.6g   L/R correlation %.3f\n", db(meter.rms), meter.dcL, meter.dcR,
                meter.correlation);
    std::printf("Repeat render %s\n",
                repeat ? "byte-identical" : "varies, check whether synthesis intentionally randomizes its seed");
    std::puts("\n   window (s)    cue                 RMS     peak    >2kHz    corr");
    struct Cue {
        int a, b;
        const char* label;
    };
    for (auto cue : std::initializer_list<Cue>{{30, 95, "title"},           {112, 178, "riding"},
                                               {194, 218, "gate"},          {277, 321, "edge"},
                                               {342, 433, "first air"},     {453, 487, "light touchdown"},
                                               {538, 578, "braking"},       {639, 678, "before pause"},
                                               {680, 690, "pause attack"},  {717, 758, "paused"},
                                               {785, 836, "resumed"},       {875, 902, "lip"},
                                               {939, 1065, "big air"},      {1100, 1138, "heavy touchdown"},
                                               {1191, 1224, "tree strike"}, {1242, 1274, "before mute"},
                                               {1275, 1285, "mute attack"}, {1300, 1354, "muted"},
                                               {1370, 1418, "unmuted"},     {1422, 1459, "gate"},
                                               {1505, 1534, "finish"},      {1540, 1600, "results"}}) {
        auto w = measure(a, cue.a, cue.b);
        std::printf("%5.2f–%5.2f    %-18s %7.2f %8.2f %8.2f %7.2f\n", cue.a * .01, cue.b * .01, cue.label, db(w.rms),
                    db(w.peak), db(w.hf), w.correlation);
    }
    int failures = 0;
    auto expectQA = [&](bool ok, const char* msg) {
        std::printf("%-5s %s\n", ok ? "PASS" : "FAIL", msg);
        if (!ok)
            ++failures;
    };
    std::puts("\nChecks");
    expectQA(meter.over == 0, "samples remain below full scale");
    expectQA(measure(a, 112, 178).rms > 0, "riding produces audio");
    auto pre = measure(a, 639, 678), paused = measure(a, 717, 758), resumed = measure(a, 785, 836);
    std::printf("Pause RMS %.2f -> %.2f -> %.2f dBFS\n", db(pre.rms), db(paused.rms), db(resumed.rms));
    expectQA(paused.rms < pre.rms && resumed.rms > paused.rms, "pause dips and resume returns");
    expectQA(measure(a, 1300, 1354).peak == 0., "mute settles to digital silence");
    expectQA(measure(a, 1370, 1418).rms > 0, "unmute restores audio");
    std::puts("\nA/B using a separate control for each jump. The control omits only that air and landing.");
    bool identicalStart = measure(a, 0, 324, &skipFirst).peak == 0. && measure(a, 0, 906, &skipSecond).peak == 0.;
    for (auto cue : std::initializer_list<Cue>{{342, 433, "first air"},
                                               {453, 487, "light touchdown"},
                                               {939, 1065, "big air"},
                                               {1100, 1138, "heavy touchdown"}}) {
        const Audio& ground = cue.a < 906 ? skipFirst : skipSecond;
        auto airborne = measure(a, cue.a, cue.b), base = measure(ground, cue.a, cue.b);
        auto difference = measure(a, cue.a, cue.b, &ground);
        std::printf("%-18s route/ground RMS %6.2f / %6.2f   >2kHz %6.2f / %6.2f   null %6.2f dBFS\n", cue.label,
                    db(airborne.rms), db(base.rms), db(airborne.hf), db(base.hf), db(difference.rms));
    }
    // Comparing against the exact same run without each jump distinguishes
    // lost snow contact and touchdown from ordinary changes in riding speed.
    expectQA(measure(a, 342, 433).hf < .8 * measure(skipFirst, 342, 433).hf &&
                 measure(a, 939, 1065).hf < .8 * measure(skipSecond, 939, 1065).hf,
             "edge noise recedes in the air");
    expectQA(measure(a, 453, 487).rms > measure(skipFirst, 453, 487).rms &&
                 measure(a, 1100, 1138).rms > measure(skipSecond, 1100, 1138).rms,
             "both landings rise above ground contact");
    expectQA(measure(a, 1100, 1138).rms > measure(a, 453, 487).rms, "heavier landing carries more energy");
    if (repeat && identicalStart) {
        expectQA(measure(a, 342, 433, &skipFirst).peak > 0, "first jump changes the signal");
        expectQA(measure(a, 939, 1065, &skipSecond).peak > 0, "second jump changes the signal");
    } else
        std::puts("NOTE  Nonidentical seed state. Use window levels and audition, not a sample null.");
    std::puts("A changed noise sequence can persist. Judge contact and landing timbre by ear.");
    return failures ? 1 : 0;
}
} // namespace snow_qa
int main() {
    @autoreleasepool {
        try {
            return snow_qa::run();
        } catch (const std::exception& e) {
            std::fprintf(stderr, "SoundQA: %s\n", e.what());
            return 2;
        }
    }
}

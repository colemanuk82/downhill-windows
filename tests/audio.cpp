// Cheap checks on the synthesised sound, rendered offline: nothing clips, cues stand clear of the ride, menus are heard paused.
//   x86_64-w64-mingw32-g++-posix -std=c++20 -O2 -D__USE_MINGW_ANSI_STDIO=1 -D_WIN32_WINNT=0x0A00 tests/audio.cpp -o audio.exe -static -lole32 -luuid -lksuser
#include "../src/SnowAudio.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

struct State {
    int mode = 1;
    bool gate = false, finish = false, hit = false, muted = false;
    float speed = 15, landing = 0;
};
using Script = std::function<void(int, State&, SnowAudio&)>;
// one second of run-in, then three kept, in 10 ms steps
static std::vector<float> render(const Script& script) {
    SnowAudio audio;
    std::vector<float> all, buf(960);
    for (int i = -100; i < 300; i++) {
        State s;
        script(i, s, audio);
        audio.update(s.speed, 0, 0, false, 0, s.landing, s.hit, s.gate, s.finish, s.mode, s.muted);
        audio.renderOffline(buf.data(), 480);
        if (i >= 0)
            all.insert(all.end(), buf.begin(), buf.end());
    }
    return all;
}
static double loudest(const std::vector<float>& x, size_t i) { // 50 ms of rms, in dB
    double sum = 1e-20;
    for (size_t k = i; k < i + 4800; k++)
        sum += (double)x[k] * x[k];
    return 10 * std::log10(sum / 4800);
}
static int failed = 0;
static void check(const char* name, bool ok, double value) {
    printf("%s  %-28s %.2f\n", ok ? "pass" : "FAIL", name, value);
    failed += !ok;
}
static double rise(const Script& with, const Script& without) {
    const auto a = render(with), b = render(without);
    double most = -200;
    for (size_t i = 48000; i + 4800 <= a.size(); i += 960)
        most = std::fmax(most, loudest(a, i) - loudest(b, i));
    return most;
}

int main() {
    const Script ride = [](int, State&, SnowAudio&) {};
    const auto cue = [&](const char* name, const Script& s) {
        const double db = rise(s, ride);
        check(name, db >= 6, db);
    };
    cue("gate over the ride (dB)", [](int i, State& s, SnowAudio&) { s.gate = i == 50; });
    cue("finish", [](int i, State& s, SnowAudio&) { s.finish = i == 50; });
    cue("countdown", [](int i, State&, SnowAudio& a) { if (i == 50) a.beep(3); });
    cue("gold", [](int i, State&, SnowAudio& a) { if (i == 50) a.chime(1); });
    cue("bronze", [](int i, State&, SnowAudio& a) { if (i == 50) a.chime(3); });
    cue("trick", [](int i, State&, SnowAudio& a) { if (i == 50) a.trick(3); });
    cue("pole", [](int i, State& s, SnowAudio& a) { a.knock(6), s.hit = i == 50; });

    const Script paused = [](int, State& s, SnowAudio&) { s.mode = 2; };
    const double ui = rise([](int i, State& s, SnowAudio& a) { s.mode = 2; if (i == 50) a.ui(SnowAudio::UI_CHOOSE); }, paused);
    check("menu heard while paused (dB)", ui >= 6, ui);

    const auto all = render([](int i, State& s, SnowAudio& a) {
        a.volumes(1, 1, 1, 1), a.crowd(1, 0), a.weather(1, 0), a.groomer(1, 0), a.ambience(1, 0, 1, 0, 1, 0), a.snow((i / 90) & 1, (i / 70) & 1, (i / 110) & 1);
        s.speed = 30, s.hit = i % 23 == 0, s.gate = i % 31 == 0, s.landing = i % 41 == 0, s.finish = i % 97 == 0;
        a.knock((i / 23) % 7);
        if (i % 9 == 0)
            a.chime(1), a.beep(0), a.cheer(2), a.trick(9), a.goal(), a.snowman(), a.bump(0), a.nearMiss(1), a.ui(SnowAudio::UI_SHUTTER);
    });
    float peak = 0;
    bool finite = true;
    for (float v : all)
        peak = std::fmax(peak, std::fabs(v)), finite &= std::isfinite(v);
    check("everything at once: peak", finite && peak < .95f, peak);

    const auto off = render([](int i, State& s, SnowAudio& a) { s.muted = true; if (i == 50) a.ui(SnowAudio::UI_CHOOSE); });
    float left = 0;
    for (float v : off)
        left = std::fmax(left, std::fabs(v));
    check("muted is silent", left == 0, left);
    printf(failed ? "audio: %d failed\n" : "audio: all passed\n", failed);
    return failed != 0;
}

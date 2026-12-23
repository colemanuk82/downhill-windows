// DOWNHILL for Windows - a downhill score attack. C++20, Win32, Vulkan. The ride, the course, the rider, the replays and the sound are the
// Mac game's own files in ../src. This file holds what src/Game.mm holds: the game's states, the offline modes, and the window.
//   Downhill                 play
//   Downhill --test          deterministic physics self-test, no GPU, no audio; non-zero exit on failure
//   Downhill --highlight FILE.mp4 [--vertical]   render the winning trick from a deterministic descent
//   Downhill --proof DIR     offscreen frames of the real game as PNGs, then GPU timings for the whole run on stderr
//   Downhill --bench         360 live-paced ticks down the course, no window. --bench-hd for 1920x1080, --bench-4k for 3840x2160.
//   Downhill --ride-bench N  ride for N seconds in a window and report presentation times. Add --fullscreen for full screen.
//   Downhill --stats         play, with frame rate, GPU time and internal resolution on stderr every two seconds
//   ... --tour                with --ride-bench: first change mountains, twice round the list
//   ... --behind              with --ride-bench: stay under other windows and never take the keyboard
//   ... --course NAME         which mountain, for any of these: halden, or a file in the courses folder
//   ... --tier N              hold one quality tier, 0 (finest) to 8 (lightest)
//   ... --dlss N              0 off, 1 DLAA, 2 quality, 3 balanced, 4 performance, 5 ultra performance
//   ... --framegen 0|1        frame generation in the window
#include "Compat.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <cstdarg>
#include <filesystem>
#include <functional>
#include "Movie.h"
#include "Gpu.h"
#include "../src/SnowAudio.h" // Include before the abbreviated macros in Shared.metal.
#include "Renderer.h"
#include "UI.h"
#include "Pads.h"
#include "FilmExport.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "third_party/stb_image_write.h"

// ================================================================ the game, independent of window and GPU
struct Game {
    World* W;
    Sim sim;
    replay::Recorder reel;
    replay::Player playback;
    Mode returnMode = M_RESULTS;
    bool autoReplay = true;
    void restore() {
        reel.restoreTracks(sim);
        mode = returnMode;
        modeT = 0;
        open = 0;
        spaceBlock = true;
        playback = replay::Player{};
    }
    void watch() {
        if (!reel.best || mode == M_TITLE || mode == M_REPLAY)
            return;
        if (mode == M_RIDE) {
            if (sim.phase != RIDE)
                return;
            pause();
        }
        returnMode = mode == M_PAUSE ? M_PAUSE : M_RESULTS;
        playback.begin(W, reel.best);
        mode = M_REPLAY;
        modeT = 0;
        hudA = pauseA = resA = titleA = 0;
    }
    CamRig cam;
    Mode mode = M_TITLE;
    Best best;
    bool showHUD = true, muted = false, firstRun = true, spaceBlock = true, scored = false;
    Input in;
    double acc = 0, wall = 0;
    float alpha = 1, modeT = 0, hudA = 0, pauseA = 0, titleA = 1, resA = 0, open = 0;
    Body body{};
    Pulse heard; // what the last tick did, for the sound
    void boot(World* w) {
        W = w;
        sim.reset(w);
        body = sim.cur;
        cam.update(*W, sim, body, .016f, 0, true);
    }
    void go(bool snap) {
        reel.reset();
        playback = replay::Player{};
        if (sim.phase != READY) {
            sim.reset(W);
            open = 0;
        }
        sim.start();
        mode = M_RIDE;
        modeT = 0;
        spaceBlock = true;
        scored = false;
        acc = 0;
        if (snap) {
            body = sim.cur;
            cam.update(*W, sim, body, .016f, (float)wall, true);
        }
    }
    void restart() {
        sim.reset(W);
        go(true);
        open = 0;
        pauseA = resA = 0;
        firstRun = false;
    }
    void act(Act a) {
        if (a == A_WATCH)
            watch();
        else if (a == A_SKIP && mode == M_REPLAY)
            restore();
        else if (a == A_START) {
            if (mode == M_TITLE)
                go(false);
            else if (mode == M_RESULTS)
                restart();
        } else if (a == A_RESUME) {
            if (mode == M_PAUSE) {
                mode = M_RIDE;
                spaceBlock = true;
            }
        } else if (a == A_RESTART) {
            if (mode != M_TITLE)
                restart();
        } else if (a == A_MUTE)
            muted = !muted;
    }
    void pause() {
        if (mode == M_REPLAY) {
            restore();
            return;
        }
        if (mode == M_RIDE && sim.phase == RIDE) {
            mode = M_PAUSE;
            // Losing the device or focus while crouched must not launch a jump on resume.
            sim.prevJump = false;
            sim.load = 0;
            sim.flipAsk = 0;
        }
    }
    // returns true once per run, on the tick the score becomes final: a quick restart after the line still keeps a best
    bool tick(float dt, const Input& raw) {
        dt = mn(dt, .1f);
        if (mode == M_REPLAY) {
            heard = Pulse();
            modeT += dt;
            if (modeT >= playback.clip->duration())
                restore();
            else
                playback.seek(modeT);
            return false;
        }
        in = raw;
        if (spaceBlock) {
            if (!raw.jump)
                spaceBlock = false;
            in.jump = false;
        }
        bool done = false;
        heard = Pulse();
        modeT += dt;
        open = mn(1, open + dt * 2.4f);
        if (mode != M_PAUSE) {
            wall += dt;
            acc += dt;
            while (acc >= Sim::DT) {
                const size_t stamps = sim.stamps.size();
                const int respawns = sim.respawns;
                sim.step(in);
                if (sim.respawns != respawns)
                    sim.stamps.clear();
                if (mode == M_RIDE)
                    reel.record(sim, stamps);
                acc -= Sim::DT;
            }
            alpha = (float)(acc / Sim::DT);
            body = blend(sim.prev, sim.cur, alpha);
            cam.update(*W, sim, body, dt, (float)std::fmod(wall, 4096),
                       sim.trailReset && sim.phase == RIDE && sim.respawns > 0 && sim.fade > .8f);
            heard = sim.pulse;
            sim.pulse = Pulse();
            if (sim.phase == DONE && !scored)
                scored = done = true;
            if (mode == M_RIDE && sim.phase == DONE && sim.doneT > 2.1f) {
                mode = M_RESULTS;
                modeT = 0;
                if (autoReplay && reel.best)
                    watch();
            }
        }
        auto to = [&](float& a, bool on, float k) { a += ((on ? 1.f : 0.f) - a) * (1 - std::exp(-k * dt)); };
        to(titleA, mode == M_TITLE, 5);
        to(hudA, mode == M_RIDE, 5);
        to(pauseA, mode == M_PAUSE, 14);
        to(resA, mode == M_RESULTS, 5);
        return done;
    }
    double simT() const { return sim.time - (1 - alpha) * Sim::DT; }
    float fade() const { return ss(0, 1, open) * (1 - .92f * ss(0, 1, sim.fade)); }
    void draw(UI& ui, int w, int h, float mx_, float my_) {
        ui.begin(w, h, mx_, my_);
        if (mode == M_REPLAY) {
            ui.playing(playback.clip->title, modeT, playback.clip->duration());
            return;
        }
        if (titleA > .01f)
            ui.title(titleA, best, mode == M_TITLE ? modeT : 9);
        if (showHUD && hudA > .01f)
            ui.hud(sim, hudA, firstRun, cam.out);
        if (resA > .01f)
            ui.results(sim, resA, mode == M_RESULTS ? modeT : 9, best);
        if (pauseA > .01f)
            ui.pause(pauseA, muted);
        if (reel.best && (mode == M_PAUSE || mode == M_RESULTS))
            ui.clipActions(mode == M_PAUSE ? pauseA : resA * ss(.8f, 1.2f, modeT));
    }
    void render(Renderer& r, MTLCommandBuffer cb, MTLTexture target, const UIBatch& ui) {
        if (mode == M_REPLAY)
            playback.draw(r, cb, target, ui);
        else
            r.frame(cb, target, sim, body, cam.out, simT(), wall, fade(), ui);
    }
};

// ================================================================ handing frames to the GPU
static int gTier = -1, gRideSeconds = 0, gDlss = -1, gGenerate = -1; // the tier adapts unless one is asked for
static std::string gCourse;
static bool gStats = false, gFullScreen = false, gBehind = false, gTour = false;

// The window benchmark measures display callbacks independently of simulation ticks and submissions.
// Only enabled by --ride-bench. The drawable owns its callback until presentation, including at shutdown.
struct Presentations {
    std::mutex guard;
    std::vector<double> times;
    double start = 0;
    bool interrupted = false; // main thread only
    void record(double t) {
        if (t <= 0)
            return;
        std::lock_guard<std::mutex> lock(guard);
        times.push_back(t);
    }
    void report() {
        std::lock_guard<std::mutex> lock(guard);
        if (interrupted) {
            fprintf(stderr, "Ride interrupted. Keep the game window in front for a display measurement.\n");
            return;
        }
        std::sort(times.begin(), times.end());
        if (times.size() < 2 || times.back() <= times.front()) {
            fprintf(stderr, "No usable presentation timestamps.\n");
            return;
        }
        std::vector<double> gaps;
        int late = 0;
        for (size_t i = 1; i < times.size(); ++i) {
            double ms = (times[i] - times[i - 1]) * 1000;
            gaps.push_back(ms);
            late += ms > 25;
        }
        std::sort(gaps.begin(), gaps.end());
        double span = times.back() - times.front();
        fprintf(stderr,
                "display: %zu frames over %.3f s, %.2f fps, median %.2f ms, p95 %.2f ms, max %.2f ms, %d intervals "
                "over 25 ms\n",
                times.size(), span, gaps.size() / span, gaps[gaps.size() / 2], gaps[gaps.size() * 95 / 100],
                gaps.back(), late);
    }
};
static Presentations displayTimes;

// Optional in-game meter. A completed command buffer may still miss a display refresh.
struct DisplayMeter {
    std::mutex guard;
    double first = 0, last = 0, fps = 0;
    int intervals = 0;
    void reset() {
        std::lock_guard<std::mutex> lock(guard);
        first = last = fps = 0;
        intervals = 0;
    }
    void record(double t) {
        std::lock_guard<std::mutex> lock(guard);
        if (t <= last)
            return;
        if (!last || t - last > 1) {
            first = t;
            intervals = 0;
            fps = 0;
        } else {
            ++intervals;
            if (t - first >= .99) {
                fps = intervals / (t - first);
                intervals = 0;
                first = t;
            }
        }
        last = t;
    }
    double rate() {
        std::lock_guard<std::mutex> lock(guard);
        return fps;
    }
};
static DisplayMeter meter;
struct Took {
    float gpu = -1, turn = -1;
};
// Never waits. Turnaround runs from commit (or the end of our previous frame) to completion, so it counts time lost to other work on the GPU.
static void submit(Renderer& R, MTLCommandBuffer cb, Took* rec) {
    Renderer* r = &R;
    const double t0 = nowS();
    r->busy.fetch_add(1);
    cb.addCompletedHandler([=](CmdImpl& c) {
        if (c.failed) {
            if (!r->lost.exchange(true))
                fprintf(stderr, "GPU: the device was lost\n");
        } else {
            const double p = r->lastEnd.exchange(c.endTime);
            const float g = (float)(c.gpuTime * 1000), t = (float)((c.endTime - std::max(t0, p)) * 1000);
            r->gpuMs.store(g);
            r->turnMs.store(t);
            if (rec) {
                rec->gpu = g;
                rec->turn = t;
            }
        }
        r->done.fetch_add(1);
        r->busy.fetch_sub(1);
    });
    cb.commit();
}
// Sets the drawing size for a window: DLSS decides when it is on, the quality tier otherwise.
static bool fit(Renderer& R, int dw, int dh, int upscaling) {
    int w, h;
    if (upscaling > 0 && dlss.canUpscale && dlss.size(upscaling, dw, dh, w, h))
        return R.resize(w, h, dw, dh);
    Renderer::budget(dw, dh, R.ql.scale, w, h);
    return R.resize(w, h);
}
// A slow frame must not force every subsequent frame to wait for the next display tick.
// Keep one frame queued at most. Input and simulation still advance if both slots are busy.
static bool roomFor(const Renderer& R) {
    return R.busy.load() < 2;
}

// ================================================================ the mountains
static std::vector<Course> gCourses;
static void listCourses() { // Halden, then whatever surveys lie in the courses folder
    gCourses = {Course()};
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((exeFolder() + L"courses\\*.course").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return;
    std::vector<std::wstring> names;
    do
        names.push_back(d.cFileName);
    while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(names.begin(), names.end());
    for (auto& n : names) {
        Course c;
        const std::wstring p = exeFolder() + L"courses\\" + n;
        if (c.describe(std::filesystem::path(p)) && GetFileAttributesW((p.substr(0, p.size() - 6) + L"dhc").c_str()) != INVALID_FILE_ATTRIBUTES)
            gCourses.push_back(c);
        else
            fprintf(stderr, "Course file %ls was not understood\n", n.c_str());
    }
    static const auto rank = [](const Course& c) { return (c.mode == MODE_RACE ? 0 : 4) + (c.level == "Easy" ? 0 : c.level == "Medium" ? 1 : c.level == "Hard" ? 2 : 3); };
    std::stable_sort(gCourses.begin() + 1, gCourses.end(), [](const Course& a, const Course& b) { return rank(a) < rank(b); }); // mountains, gentlest first, then the parks
}
// Reads the whole survey into play. The world has to be built afterwards.
static bool pickCourse(int i) {
    Course c = gCourses[(size_t)i];
    if (i && !c.survey(std::filesystem::path(exeFolder() + L"courses\\" + wide(c.id) + L".dhc")))
        return false;
    CO = std::move(c);
    return true;
}
static int findCourse(const std::string& id) {
    for (size_t i = 0; i < gCourses.size(); i++)
        if (gCourses[i].id == id)
            return (int)i;
    return -1;
}

// ================================================================ --test
static int gFail = 0;
static void check(bool ok, const char* what, const char* fmt, ...) {
    char b[256];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    printf("%s  %-34s %s\n", ok ? "pass" : "FAIL", what, b);
    if (!ok)
        gFail++;
}
static void runFor(Sim& s, float sec, const Input& in) {
    for (int i = 0; i < (int)(sec * 120); i++)
        s.step(in);
}
static void place(Sim& s, World& W, float x, float z, float spd, float dir) {
    s.p = v3(x, W.H(x, z), z);
    s.dir = s.yaw = dir;
    s.spd = spd;
    s.air = false;
    s.vy = 0;
    s.steerS = 0;
    s.stampOn = false;
    s.nextGate = 0;
    while (s.nextGate < NGATE && W.gates[s.nextGate].z <= z)
        s.nextGate++;
    float gx, gz;
    W.grad(x, z, .45f, gx, gz);
    s.vy = (gx * std::sin(dir) + gz * std::cos(dir)) * spd;
}
static Input demoInput(const Sim& s);
// Any course: can it be ridden, are its gates and jumps where a rider can use them, and does everything come out the same twice?
static int courseTest() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    W.plantFar();
    const float drop = W.H(W.xc(0), 0) - W.H(W.xc(Z_FINISH), Z_FINISH);
    printf("%s, %s: drop %.0f m over %.0f m, %d gates, %d kickers, %d drops, %zu + %zu trees, %zu rocks\n", CO.name.c_str(), CO.place.c_str(), drop, Z_FINISH, NGATE,
           (int)KICKS.size(), NDROP, W.nearT.size(), W.farT.size(), W.rocks.size());
    float up = 0, steep = 0, cross = 0, worst = 0;
    int n = 0;
    for (float z = 6; z < Z_FINISH; z += 2) {
        bool built = false;
        for (auto& k : KICKS)
            built |= z > k.z - k.L - 8 && z < k.z + 8;
        for (auto& d : DROPS)
            built |= z > d.z - d.len - 8 && z < d.z + 8;
        const float c = W.xc(z), s = (W.H(W.xc(z + 5), z + 5) - W.H(W.xc(z - 5), z - 5)) / 10, x = std::fabs(W.H(c + 7, z) - W.H(c - 7, z)) / 14;
        built |= !PIPES.empty() && z > PIPES[0].z0 - 5 && z < PIPES[0].z1 + 5;
        if (!built) {
            if (s > up)
                printf("      uphill %.2f at z %.0f\n", s, z);
            up = mx(up, s);
            steep = mn(steep, s);
            cross += x;
            if (x > worst)
                worst = x;
            n++;
        }
    }
    check(up < .02f, "all downhill", "steepest %.0f%%", -steep * 100);
    check(worst < .30f, "level enough across", "mean %.1f%%, worst %.0f%%", cross / n * 100, worst * 100);
    Input none;
    auto run = [&](Sim& s, bool tricks, bool log) {
        s.reset(&W);
        s.start();
        int n = 0;
        while (s.phase == RIDE && n++ < 120 * 240) {
            const int c = s.crashes, g = s.nextGate, k = s.gatesHit, q = s.respawns, h = s.grinds;
            const bool air = s.air;
            const float t = s.airT;
            s.step(autopilot(s, tricks));
            if (log && air && !s.air && t > .5f)
                printf("      z %4.0f  air %.2f s  impact %.2f  %.1f m/s  %s\n", s.p.z, t, s.landA, s.spd, s.call.t < .05f ? s.call.a.c_str() : "");
            if (log && s.crashes > c)
                printf("      z %4.0f  fall: %s\n", s.p.z, s.call.a.c_str());
            if (log && s.grinds > h)
                printf("      z %4.0f  on rail %d (%s)\n", s.p.z, s.lastRail, Sim::railName(W.rails[(size_t)s.lastRail].type, s.slide));
            if (log && s.respawns > q)
                printf("      z %4.0f  brought back\n", s.p.z);
            if (log && s.nextGate > g && s.gatesHit == k)
                printf("      z %4.0f  gate %d missed\n", s.p.z, s.nextGate);
        }
        runFor(s, 6, none);
    };
    Sim a, b, c, d;
    run(a, true, true);
    run(b, true, false);
    run(c, false, true);
    d.reset(&W);
    d.start();
    for (int i = 0; d.phase == RIDE && i < 120 * 260; i++)
        d.step(none);
    check(a.phase == DONE && a.clock > Z_FINISH * .031f && a.clock < Z_FINISH * (CO.mode == MODE_RACE ? .076f : CO.mode == MODE_PIPE ? .17f : .11f), "full run, tricks", "%.1f s, top %.0f km/h", a.clock, a.maxSpeed * 3.6f);
    check(a.crashes + a.respawns <= (CO.mode == MODE_RACE ? 1 : 2) && a.gatesHit >= NGATE - 3, "line is rideable", "%d falls, %d rescues, %d of %d gates", a.crashes, a.respawns, a.gatesHit, NGATE);
    check(a.trickScore > 1500 && a.longestAir > 1.0f, "jumps give air", "%ld points, best %s, %.2f s", a.trickScore, a.bestName.c_str(), a.longestAir);
    check(a.score == b.score && a.clock == b.clock, "deterministic", "score %ld both times", a.score);
    check(c.phase == DONE && c.crashes + c.respawns <= (CO.mode == MODE_RACE ? 1 : 2) && c.gatesHit >= NGATE - 3, "full run, no tricks", "%.1f s, %d gates", c.clock, c.gatesHit);
    if (!W.rails.empty())
        check(a.grinds > 0, "rails can be reached", "%d of %zu pieces started, longest %.1f s; no tricks %d, %.1f s", a.grinds, W.rails.size(), a.longestGrind, c.grinds, c.longestGrind);
    if (!W.rails.empty()) { // put a rider on every one in turn: once balancing, once just standing there
        int heads = 0, held = 0, fell = 0, hard = 0;
        float longest = 0, stood = 0;
        for (size_t i = 0; i < W.rails.size(); i++) {
            const World::Rail& r = W.rails[i];
            bool head = true;
            for (auto& q : W.rails)
                head &= len(q.b - r.a) >= .6f;
            if (!head)
                continue;
            heads++;
            for (int pass = 0; pass < 2; pass++) {
                Sim s;
                s.reset(&W);
                s.start();
                s.p = r.a + r.d * .4f;
                s.p.y = r.top(.4f) + .1f;
                s.v = r.d * 19 + UP * ((r.b.y - r.a.y) / r.L * 19 - 1);
                s.spd = 19;
                s.dir = s.yaw = std::atan2(r.d.x, r.d.z);
                s.air = true;
                s.airT = .3f;
                while (s.nextGate < NGATE && W.gates[s.nextGate].z <= s.p.z)
                    s.nextGate++;
                bool on = false;
                float t = 0;
                for (int k = 0; k < 120 * 25; k++) {
                    s.step(pass ? none : autopilot(s, false));
                    if (s.grind >= 0)
                        on = true, t = s.grindT;
                    else if (on || k > 60)
                        break;
                }
                const bool ok = on && !s.crashes;
                if (pass == 0) {
                    held += ok;
                    longest = mx(longest, t);
                    if (!ok)
                        printf("      rail %zu (z %.0f) %s\n", i, r.a.z, on ? "could not be held" : "could not be reached");
                    for (int k = 0; k < 120 * 3; k++) // and the way off it
                        s.step(autopilot(s, false));
                    if (ok && s.crashes) {
                        hard++;
                        printf("      rail %zu (z %.0f) ends badly: %s\n", i, r.a.z, s.call.a.c_str());
                    }
                } else if (s.crashes)
                    fell++, stood += t;
            }
        }
        check(held == heads && hard == 0, "every rail can be ridden", "%d of %d held to the end, longest %.1f s; %d bad exits", held, heads, longest, hard);
        printf("      without balancing: %d of %d falls, after %.1f s on average\n", fell, heads, fell ? stood / fell : 0);
    }
    check(d.phase == DONE, "hands off still finishes", "%.1f s, %d falls, %d rescues", d.clock, d.crashes, d.respawns);
    check(a.spd < 1 && a.p.z < Z_END + 40, "stops after the finish", "%.1f m/s at z %.0f", a.spd, a.p.z);
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}
static int selfTest() {
    static World W;
    double t0 = nowS();
    W.buildCourse();
    W.buildSurface();
    W.plantNear();
    printf("course: drop %.0f m over %.0f m, %d gates, %zu trees, %zu rocks (%.2fs)\n",
           W.H(0, 0) - W.H(W.xc(Z_FINISH), Z_FINISH), Z_FINISH, NGATE, W.nearT.size(), W.rocks.size(), nowS() - t0);
    auto fresh = [&](Sim& s) {
        s.reset(&W);
        s.start();
    };
    {
        // The tile broad phase may admit extra candidates but may never reject a sphere hit.
        Rig rig;
        const V3 eye = v3(1, 2, 1410), right = v3(1, 0, 0), forward = v3(0, 0, 1);
        for (int i = 0; i < 96; ++i) {
            float z = i == 95 ? .02f : (i % 5) * .27f + .6f;
            V3 o = eye + v3((i % 12 - 5.5f) * .14f, (i / 12 - 3.5f) * .16f, z);
            rig.box(o, UP, forward, .04f, .08f, .05f, .01f, 0, .01f, 0, 0);
        }
        for (bool shadow : {false, true}) {
            int w = shadow ? 256 : 322, h = shadow ? 256 : 182, misses = 0, hits = 0;
            std::vector<RiderTile> map(Renderer::riderTiles(w, h));
            Renderer::binRider(map.data(), w, h, rig, 96, eye, right, UP, forward, 1, shadow);
            for (int y = 0; y < h; y += 3)
                for (int x = 0; x < w; x += 3) {
                    V3 offset = v3((2 * x + 1 - w) / float(w), (2 * y + 1 - h) / float(w) * (shadow ? 1 : -1), 0);
                    V3 o = shadow ? eye + offset : eye, d = shadow ? forward : norm(forward + offset);
                    auto& tile = map[(y / RIDER_TILE) * ((w + RIDER_TILE - 1) / RIDER_TILE) + x / RIDER_TILE];
                    for (int i = 0; i < 96; i++) {
                        const auto& b = rig.P[i];
                        V3 v = v3(b.o.x, b.o.y, b.o.z) - o;
                        v = v - d * mx(0, dot(v, d));
                        if (len(v) < b.e.w + b.m.z + (shadow ? .02f : .03f)) {
                            hits++;
                            if (!(tile.bits[i / 32] & (1u << (i % 32))))
                                misses++;
                        }
                    }
                }
            check(hits > 0 && !misses, shadow ? "shadow tile coverage" : "rider tile coverage",
                  "%d sphere hits, %d missing", hits, misses);
        }
    }
    {
        DisplayMeter sample;
        for (int j = 0; j <= 60; j++)
            sample.record(1 + j / 60.);
        bool good = std::fabs(sample.rate() - 60) < .001;
        for (int j = 1; j <= 30; j++)
            sample.record(2 + j / 30.);
        sample.record(0);
        sample.record(3);
        good &= std::fabs(sample.rate() - 30) < .001;
        sample.reset();
        check(good && sample.rate() == 0, "display frame meter", "60 and 30 Hz, duplicate callbacks, reset");
    }
    Input none, l, r, br, tk, jp;
    l.steer = -1;
    r.steer = 1;
    br.brake = true;
    tk.up = true;
    jp.jump = true;
    {
        Sim a, b, c;
        fresh(a);
        fresh(b);
        fresh(c);
        runFor(a, 3, none);
        runFor(b, 3, none);
        runFor(c, 3, none);
        runFor(a, 1.2f, l);
        runFor(b, 1.2f, none);
        runFor(c, 1.2f, r);
        check(a.p.x < b.p.x - 2 && a.cur.lean < -.2f, "steer left", "dx %.1f m, lean %.2f", a.p.x - b.p.x, a.cur.lean);
        check(c.p.x > b.p.x + 2 && c.cur.lean > .2f, "steer right", "dx %+.1f m, lean %.2f", c.p.x - b.p.x, c.cur.lean);
    }
    {
        Sim a, b;
        fresh(a);
        fresh(b);
        runFor(a, 5, none);
        runFor(b, 5, tk);
        check(b.spd > a.spd + .3f, "tuck is faster", "%.1f vs %.1f m/s", b.spd, a.spd);
        float v = a.spd;
        runFor(a, 1.2f, br);
        check(a.spd < v - 3, "brake", "%.1f to %.1f m/s", v, a.spd);
    }
    {
        Sim a, b;
        fresh(a);
        runFor(a, 3.0f, none);
        b = a;
        runFor(a, .04f, jp);
        runFor(b, .4f, jp);
        float ha = 0, hb = 0, imp = 0;
        for (int i = 0; i < 240; i++) {
            a.step(none);
            b.step(none);
            ha = mx(ha, a.height);
            hb = mx(hb, b.height);
            imp = mx(imp, b.pulse.landing);
        }
        check(ha > .15f && hb > ha, "pop, tapped and loaded", "%.2f m, %.2f m", ha, hb);
        check(imp > 0 && !b.air, "landing", "impact %.2f", imp);
    }
    // Use geometry drawn by the renderer. The board has to pass above the
    // helmet in the air, then finish underneath it on contact.
    auto boardHeight = [](const Sim& s) {
        Rig rig;
        buildRider(s.cur, (float)s.time, rig);
        float board = NAN, helmet = NAN;
        for (const auto& part : rig.P) {
            if ((int)part.m.y == M_GOLD && !std::isfinite(board))
                board = part.o.y;
            if ((int)part.m.y == M_HELMET && !std::isfinite(helmet))
                helmet = part.o.y;
        }
        return board - helmet;
    };
    float rotation = 0, aboveHelmet = -100;
    bool rigOK = true;
    auto fly = [&](float hold, float dir, bool grab, Sim& s, float flipDir = 0.f, float start = .08f, float end = .2f) {
        rotation = 0;
        aboveHelmet = -100;
        rigOK = true;
        fresh(s);
        place(s, W, W.xc(300), 300, 20, W.spineYaw(300));
        int n = 0;
        while (!s.air && n++ < 600) {
            Input q;
            q.steer = mx(-1, mn(1, wrapA(W.spineYaw(s.p.z + 10) - s.yaw) * 2));
            q.jump = s.p.z > 318;
            s.step(q);
        }
        float t = 0;
        while (s.air && n++ < 1600) {
            Input q;
            t += Sim::DT;
            q.steer = t < hold ? dir : 0;
            q.jump = grab && t < s.est - .4f;
            q.flip = t > start && t < end ? flipDir : 0.f;
            s.step(q);
            if (flipDir) {
                float d = boardHeight(s);
                rigOK &= std::isfinite(d);
                aboveHelmet = mx(aboveHelmet, d);
            }
            if (std::fabs(s.flip) > std::fabs(rotation))
                rotation = s.flip;
        }
        return t;
    };
    {
        Sim s;
        float t = fly(0, 0, false, s);
        long base = s.trickScore;
        for (float sign : {-1.f, 1.f}) {
            Sim q;
            fly(0, 0, false, q, sign);
            check(rotation * sign > 1.85f * PI && !q.air && !q.crashes && q.trickScore > base,
                  sign < 0 ? "backflip" : "frontflip", "%.0f degrees, %s, %ld", rotation * 180 / PI, q.bestName.c_str(),
                  q.trickScore);
            check(rigOK && aboveHelmet > .2f && boardHeight(q) < -.35f, "inverted, then upright",
                  "board %.2f m above helmet at peak, %.2f m at landing", aboveHelmet, boardHeight(q));
            Sim combo;
            fly(.55f, 1, true, combo, sign);
            check(!combo.air && !combo.crashes && combo.trickScore > q.trickScore, "flip with a grab and spin",
                  "%s, %ld", combo.bestName.c_str(), combo.trickScore);
        }
        Sim twice, late;
        fly(0, 0, false, twice, -1.f, .08f, 4.f);
        check(!twice.crashes && twice.flips >= 2 && twice.trickScore > base, "held flip on big air", "%s, %ld",
              twice.bestName.c_str(), twice.trickScore);
        fly(0, 0, false, late, 1.f, t - .60f, t - .48f);
        check(late.crashes == 1 && late.trickScore == 0 && late.flips == 0, "under-rotated flip wipes out",
              "%.0f degrees, %d falls, %ld points", rotation * 180 / PI, late.crashes, late.trickScore);
        check(t > .9f && s.crashes == 0, "windlip gives real air", "%.2f s, %.1f m/s", t, s.spd);
    }
    {
        Sim s;
        fly(.55f, 1, false, s);
        check(s.trickScore > 0 && s.crashes == 0, "spin lands square", "%s, %d", s.bestName.c_str(), s.bestTrick);
        Sim q;
        fly(.55f, -1, true, q);
        check(q.bestTrick > s.bestTrick && q.crashes == 0, "grab pays more", "%s, %d", q.bestName.c_str(), q.bestTrick);
    }
    {
        Sim s;
        fresh(s);
        place(s, W, W.xc(300), 300, 18, 0);
        s.air = s.big = true;
        s.airT = 1.2f;
        s.v = v3(0, -6, 18);
        s.spin = PI * .5f;
        s.score = 0;
        s.land();
        check(s.crashes == 1 && s.tumbleT > 0 && s.score == 0, "sideways landing falls", "tumble %.2f s", s.tumbleT);
        runFor(s, 3, none);
        check(s.tumbleT <= 0 && s.spd > 4, "gets up again", "%.1f m/s", s.spd);
    }
    {
        int hits = 0, glances = 0, tried = 0, stuck = 0;
        for (size_t i = 0; i < W.obst.size() && tried < 24; i++) {
            const Obst& o = W.obst[i];
            if (o.kind || o.z < 60 || o.z > 1350 || std::fabs(o.x - W.xc(o.z)) > W.hw(o.z) + 7)
                continue;
            for (float off : {0.f, .9f}) {
                Sim s;
                fresh(s);
                s.nextGate = NGATE;
                float R = o.r + .3f;
                place(s, W, o.x + off * R, o.z - 5, 14, 0);
                s.nextGate = NGATE;
                bool hit = false;
                for (int k = 0; k < 70; k++) {
                    s.step(none);
                    hit |= s.pulse.hit;
                }
                if (off == 0) {
                    tried++;
                    hits += hit && s.crashes;
                } else
                    glances += hit && !s.crashes;
                runFor(s, 4, none);
                stuck += s.spd < 2 && s.respawns == 0;
            }
        }
        check(tried > 5 && hits >= tried * 8 / 10, "timber stops you", "%d of %d", hits, tried);
        check(glances > 0, "a glance only slows you", "%d", glances);
        check(stuck == 0, "never stranded", "%d", stuck);
    }
    {
        Sim s;
        fresh(s);
        s.streak = 6;
        float gz = W.gates[3].z;
        place(s, W, W.gates[3].x + 6.5f, gz - 6, 16, 0);
        int h = s.gatesHit;
        runFor(s, .6f, none);
        check(s.gatesHit == h && s.streak == 0 && s.nextGate == 4, "missed gate breaks the streak", "streak %d",
              s.streak);
        Sim q;
        fresh(q);
        q.streak = 6;
        place(q, W, W.gates[3].x, gz - 6, 16, 0);
        runFor(q, .6f, none);
        check(q.gatesHit == 1 && q.streak == 7 && q.score >= 150, "clean gate scores", "+%ld at x%.1f", q.score,
              q.mult());
    }
    {
        Sim s;
        fresh(s);
        place(s, W, W.xc(600) + W.hw(600) + 36, 600, 12, 0);
        runFor(s, .1f, none);
        check(s.respawns == 1 && std::fabs(s.p.x - W.xc(s.p.z)) < W.hw(s.p.z), "off course recovers", "back at z %.0f",
              s.p.z);
    }
    {
        Sim s;
        fresh(s);
        int n = 0;
        while (s.phase == RIDE && n++ < 120 * 260)
            s.step(none);
        check(s.phase == DONE, "hands off still finishes", "%.1f s, %d falls, score %ld", s.clock, s.crashes, s.score);
    }
    auto run = [&](Sim& s, bool tricks, bool log) {
        fresh(s);
        int n = 0;
        bool air = false;
        float top = 0;
        while (s.phase == RIDE && n++ < 120 * 200) {
            int c = s.crashes, g = s.nextGate, k = s.gatesHit;
            s.step(autopilot(s, tricks));
            if (s.air)
                top = mx(top, s.height);
            if (log && air && !s.air && s.airT > .5f)
                printf("      z %4.0f  air %.2f s  height %.1f m  impact %.2f  %.1f m/s  %s\n", s.p.z, s.airT, top,
                       s.landA, s.spd, s.call.t < .05f ? s.call.a.c_str() : "");
            if (!s.air)
                top = 0;
            air = s.air;
            if (log && s.crashes > c)
                printf("      z %4.0f  fall: %s\n", s.p.z, s.call.a.c_str());
            if (log && s.nextGate > g && s.gatesHit == k)
                printf("      z %4.0f  gate missed\n", s.p.z);
        }
        runFor(s, 6, none);
    };
    Sim a, b, c;
    run(a, true, true);
    run(b, true, false);
    run(c, false, false);
    check(a.phase == DONE && a.clock > 48 && a.clock < 95, "full run, tricks", "%.1f s, top %.0f km/h", a.clock,
          a.maxSpeed * 3.6f);
    check(a.crashes + a.respawns <= 1 && a.gatesHit >= NGATE - 5, "line is rideable", "%d falls, %d of %d gates",
          a.crashes, a.gatesHit, NGATE);
    check(a.trickScore > 1500 && a.longestAir > 1.4f, "tricks score", "%ld, best %s %d, air %.2f s", a.trickScore,
          a.bestName.c_str(), a.bestTrick, a.longestAir);
    check(a.score == b.score && a.clock == b.clock && a.p.x == b.p.x, "deterministic", "score %ld both times", a.score);
    check(c.phase == DONE && c.crashes + c.respawns <= 1, "full run, no tricks", "%.1f s, score %ld, %d gates", c.clock,
          c.score, c.gatesHit);
    check(a.spd < 1 && a.p.z < Z_END + 40, "stops after the finish", "%.1f m/s at z %.0f", a.spd, a.p.z);
    // Exercise the actual game transitions too. A key held through the title screen
    // or pause must never trigger an unintended jump when play starts.
    {
        Game g;
        g.boot(&W);
        g.act(A_START);
        for (int i = 0; i < 24; ++i)
            g.tick(1.f / 60, jp);
        g.tick(1.f / 60, none);
        check(g.mode == M_RIDE && !g.sim.air && g.sim.load == 0, "space on start", "starts on the snow");
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, tk);
        g.pause();
        const float z = g.sim.p.z, clock = g.sim.clock;
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, l);
        check(g.mode == M_PAUSE && g.sim.p.z == z && g.sim.clock == clock, "pause freezes run", "at %.2f s", clock);
        g.act(A_RESUME);
        for (int i = 0; i < 90; ++i)
            g.tick(1.f / 60, none);
        g.autoReplay = false;
        check(g.mode == M_RIDE && g.sim.p.z > z && g.sim.clock > clock, "resume restores run", "%.2f s", g.sim.clock);
        g.act(A_MUTE);
        g.best.score = 5150;
        for (int i = 0; i < 60 * 260 && g.mode == M_RIDE; ++i)
            g.tick(1.f / 60, none);
        check(g.mode == M_RESULTS, "run reaches results", "%.2f s", g.sim.clock);
        check(g.reel.best && g.reel.best->duration() > 2, "auto replay disabled",
              "clip remains available on scorecard");
        g.act(A_START);
        check(g.mode == M_RIDE && g.sim.score == 0 && g.sim.clock == 0 && g.sim.gatesHit == 0 && g.sim.crashes == 0 &&
                  g.best.score == 5150 && g.muted,
              "ride again", "reset state, kept record and sound setting");
        g.tick(1.f / 60, none);
        g.pause();
        g.act(A_RESTART);
        check(g.mode == M_RIDE && g.sim.clock == 0 && !g.sim.air, "restart from pause", "at the top");
    }

    {
        // Run synthetic control reports through a whole descent. The steering helper here
        // supplies stick deflection, so the pad deadzone and response curve are exercised.
        Pad pad;
        Game game;
        game.boot(&W);
        Input input;
        pad.sample({0, 0, 0, 0, PadReport::Jump});
        game.act(pad.frame(game.mode, game.modeT, input));
        pad.reset({0, 0, 0, 0, PadReport::Jump});
        for (int tick = 0; tick < 60 * 140 && (game.mode == M_RIDE || game.mode == M_REPLAY); tick++) {
            Input aim = autopilot(game.sim, true);
            float x = std::copysign(.15f + .83f * std::sqrt(std::fabs(aim.steer)), aim.steer);
            pad.sample({x, 0, aim.brake, aim.up, aim.jump ? PadReport::Jump : 0u});
            Input frame;
            game.act(pad.frame(game.mode, game.modeT, frame));
            game.tick(1.f / 60, frame);
        }
        check(game.mode == M_RESULTS && game.sim.gatesHit >= NGATE - 5 && game.sim.crashes <= 1 &&
                  game.sim.trickScore > 0,
              "gamepad descent", "%d gates, %d falls, %ld from tricks", game.sim.gatesHit, game.sim.crashes,
              game.sim.trickScore);
        game.restart();
        game.tick(1.f / 60, none);
        for (int i = 0; i < 30; ++i)
            game.tick(1.f / 60, jp);
        bool charged = game.sim.load > 0;
        game.pause();
        game.act(A_RESUME);
        game.tick(1.f / 60, none);
        check(charged && !game.sim.air && game.sim.load == 0, "pause cancels crouch", "no phantom jump on resume");
    }
    {
        uint8_t u[64] = {0x01, 255, 0, 128, 128, 0x20 | 2, 0x02, 0, 0, 255}, s[64] = {0x01, 0, 128, 128, 128, 255, 0, 0, 0x80 | 8, 0x21};
        PadReport a, b, c;
        bool ok = SonyPad::parse(u, 64, false, a) && SonyPad::parse(s, 64, true, b) && SonyPad::parse(u, 10, true, c) && !SonyPad::parse(u, 5, false, c);
        ok &= a.x == 1 && a.y == 1 && a.tuck == 1 && a.brake == 0 && a.keys == (PadReport::Jump | PadReport::Right | PadReport::Frontflip);
        ok &= b.x == -1 && b.brake == 1 && b.keys == (PadReport::Save | PadReport::Backflip | PadReport::Menu) && c.keys == a.keys;
        check(ok, "PlayStation reports", "DualShock 4 and DualSense, USB and Bluetooth");
    }
    {
        Game g;
        g.boot(&W);
        g.act(A_START);
        auto ride = [&] {
            bool scored = g.tick(1.f / 60, demoInput(g.sim));
            g.sim.stamps.clear();
            g.sim.trailReset = false;
            return scored;
        };
        for (int i = 0; i < 60 * 90 && g.sim.p.z < 645; ++i)
            ride();
        const auto live = g.sim.cur;
        const double time = g.sim.time;
        const long score = g.sim.score;
        g.act(A_WATCH);
        bool playing = g.mode == M_REPLAY;
        for (int i = 0; i < 70; ++i)
            g.tick(1.f / 60, {});
        g.act(A_SKIP);
        check(playing && g.mode == M_PAUSE && g.sim.time == time && g.sim.score == score && g.sim.p.x == live.p.x &&
                  g.sim.p.z == live.p.z && g.sim.trailReset && !g.sim.stamps.empty(),
              "watch during a ride", "back at %.1fm with original clock, score and tracks", g.sim.p.z);
        g.act(A_RESUME);
        int scored = 0;
        for (int i = 0; i < 60 * 100 && g.mode == M_RIDE; ++i)
            scored += ride();
        auto film = g.reel.best;
        check(g.mode == M_REPLAY && scored == 1 && film && film->jump() && film->points == g.sim.bestTrick &&
                  film->points > 0,
              "automatic best landing", "%s, %d points, %.2f seconds", film ? film->title.c_str() : "none",
              film ? film->points : 0, film ? film->duration() : 0);
        if (film && g.mode == M_REPLAY) {
            const long total = g.sim.score;
            bool planted = true, spray = false;
            for (int i = film->land; i < film->land + 18; i++) {
                const auto& f = film->frames[i];
                planted &= !f.air && std::fabs(f.body.p.y - W.H(f.body.p.x, f.body.p.z)) < .001f;
                spray |= f.emitter.v.w > .9f && f.emitter.p.w > .5f && f.count > film->frames[i - 1].count;
            }
            check(planted && spray, "landing absorbs impact", "first 150ms supported, snow displaced");
            bool consistent = true;
            int shots = 0;
            auto& edit = g.playback;
            for (float t = 0; t < film->duration(); t += 1.f / 60) {
                edit.seek(t);
                int j = int(edit.frame);
                consistent &= std::isfinite(edit.body.p.y) && edit.frame >= film->start &&
                              std::fabs(edit.body.p.z - film->at(j).p.z) < .6f;
                shots |= 1 << edit.director.shot(*film, edit.frame);
                edit.scene.stamps.clear();
            }
            edit.seek(film->screenTime[film->land]);
            const Body& actual = film->frames[film->land].body;
            check(consistent && shots == 15 && std::fabs(actual.p.z - edit.body.p.z) < .001f &&
                      std::fabs(actual.p.y - edit.body.p.y) < .001f && edit.scene.trailReset,
                  "slow-motion continuity", "four angles, exact board contact at %.1fm", actual.p.z);
            for (int i = 0; i < 60 * 35 && g.mode == M_REPLAY; ++i)
                scored += g.tick(1.f / 60, {});
            g.act(A_WATCH);
            g.act(A_SKIP);
            check(g.mode == M_RESULTS && scored == 1 && total == g.sim.score, "replay ends and skips",
                  "single score, %ld", total);
        }
        g.act(A_RESTART);
        check(!g.reel.best && !g.playback.clip && g.reel.ring.empty(), "fresh reel", "new run starts empty");
    }
    printf("%s\n", gFail ? "FAILED" : "all passed");
    return gFail ? 1 : 0;
}

// ================================================================ --proof
static bool savePNG(const MTLTexture& t, const std::string& path) {
    std::vector<uint8_t> px;
    if (!readTexture(t, px))
        return false;
    const size_t n = (size_t)t.width * t.height;
    for (size_t i = 0; i < n; i++) {
        const uint8_t b = px[i * 4], g = px[i * 4 + 1], r = px[i * 4 + 2];
        px[i * 3] = r;
        px[i * 3 + 1] = g;
        px[i * 3 + 2] = b;
    }
    std::vector<uint8_t> out;
    stbi_write_png_to_func([](void* c, void* d, int k) { auto* v = (std::vector<uint8_t>*)c; v->insert(v->end(), (uint8_t*)d, (uint8_t*)d + k); }, &out, t.width, t.height, 3, px.data(), t.width * 3);
    FILE* f = _wfopen(wide(path).c_str(), L"wb");
    bool ok = f && fwrite(out.data(), 1, out.size(), f) == out.size();
    if (f)
        ok &= !fclose(f);
    return ok;
}
// A real ride with the same inputs, recorder, selection and edit as interactive play.
static Input demoInput(const Sim& s) {
    Input in = autopilot(s, true);
    // Carry the line past the blue flags to its lip before turning for gate 9.
    if (!CO.real() && !s.air && s.p.z > 447 && s.p.z < 499) {
        const float look = 9 + s.spd * .55f, z = s.p.z + look;
        const auto& lip = KICKS[1];
        float aim = s.W->xc(lip.z) + lip.dx + 1;
        float target = lrp(s.W->lineX(z), aim, ss(466, 501, z));
        in.steer = std::clamp(wrapA(std::atan2(target - s.p.x, look) - s.yaw) * 3.2f, -1.f, 1.f);
        if (s.p.z > 498)
            in.steer *= .4f;
    }
    if (s.air && s.big && s.est > 1.42f && s.airT < .11f)
        in.flip = -1;
    return in;
}
static int highlight(const char* path, bool portrait) {
    static World w;
    static Renderer renderer;
    if (!openGpu(false) || !renderer.init(&w)) {
        fprintf(stderr, "Graphics initialization failed. %s\n", renderer.err.empty() ? gpu.err.c_str() : renderer.err.c_str());
        return 1;
    }
    static Game g;
    g.boot(&w);
    g.act(A_START);
    for (int i = 0; i < 60 * 160 && g.mode == M_RIDE; ++i) {
        g.tick(1.f / 60, demoInput(g.sim));
        g.sim.stamps.clear();
        g.sim.trailReset = false;
    }
    if (g.mode != M_REPLAY || !g.reel.best) {
        fprintf(stderr, "Run did not produce a highlight.\n");
        return 1;
    }
    auto clip = g.reel.best;
    fprintf(stderr, "Highlight %s at %.1fm, %.2fs air, %d pts, %d gates, %d falls\n", clip->title.c_str(),
            clip->at(clip->land).p.z, (clip->land - clip->take) / 120.f, clip->points, g.sim.gatesHit, g.sim.crashes);
    replay::Job job;
    if (!job.write(renderer, clip, path, portrait)) {
        fprintf(stderr, "Movie export failed. %s\n", job.error.c_str());
        return 1;
    }
    return 0;
}

static int proof(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int w = 1600, h = 900;
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    if (!fit(R, w, h, gDlss)) {
        fprintf(stderr, "error: render targets\n");
        return 1;
    }
    MTLTexture tgt =
        R.tex2(F_OUT, w, h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    g.boot(&W);
    bool ok = true;
    // Use the menu's backing-pixel coordinates just as the window's mouse handler does.
    auto checkButtons = [&](std::initializer_list<Act> expected) {
        const auto buttons = ui.hot;
        for (Act a : expected) {
            bool found = false;
            for (const auto& item : buttons) {
                if (item.second != a)
                    continue;
                F4 rect = item.first;
                float px = (rect.x + rect.z / 2) * ui.k;
                float py = (rect.y + rect.w / 2) * ui.k;
                found = ui.hitAt(px, py) == a && px > 0 && px < w && py > 0 && py < h;
                break;
            }
            if (!found) {
                fprintf(stderr, "error: missing or occluded menu action %d\n", (int)a);
                ok = false;
            }
        }
    };

    auto shoot = [&](const char* name) {
        g.draw(ui, w, h, -1, -1);
        MTLCommandBuffer cb = R.queue.commandBuffer();
        g.render(R, cb, tgt, ui.out);
        cb.commit();
        cb.waitUntilCompleted();
        dlss.endOffline();
        if (cb.failed()) {
            fprintf(stderr, "error: the GPU failed\n");
            ok = false;
        }
        float ms = (float)(cb.seconds() * 1000);
        if (name) {
            const std::string p = std::string(dir) + "/" + name + ".png";
            if (!savePNG(tgt, p)) {
                fprintf(stderr, "error: cannot write %s\n", p.c_str());
                ok = false;
            }
            const Sim& s = g.sim;
            fprintf(stderr,
                    "%-16s gpu %5.2f ms  %7d tris  z %6.1f  %4.1f m/s  h %4.1f  lean %+.2f  spin %+.2f  grab %.2f  "
                    "score %ld\n",
                    name, ms, R.lastTris, s.p.z, s.spd, g.body.height, g.body.lean, g.body.spin, g.body.grab, s.score);
        }
        return ms;
    };
    const float dt = 1.f / 60;
    const int every = gDlss > 0 ? 1 : 4; // upscaling is built from consecutive frames
    Input none;
    for (int i = 0; i < 200; i++)
        {
            g.tick(dt, none);
            if (i % 8 == 0 || every == 1)
                shoot(nullptr);
        }
    shoot("01_title");
    checkButtons({A_START});
    g.act(A_START);
    struct Shot {
        const char* name;
        std::function<bool(const Sim&, const Body&)> on;
    };
    std::vector<Shot> shots = {
        {"02_drop_in", [](const Sim& s, const Body&) { return s.clock > 2.2f; }},
        {"03_carve", [](const Sim& s, const Body& b) { return s.clock > 4.5f && !s.air && std::fabs(b.lean) > .17f; }},
        {"04_first_kicker",
         [](const Sim& s, const Body& b) { return s.p.z > 176 && s.air && b.height > 1.2f && s.airT > .5f; }},
        {"05_gate", [](const Sim& s, const Body&) { return s.p.z > W.gates[3].z - 11; }},
        {"06_windlip", [](const Sim& s, const Body&) { return s.p.z > 334 && s.air && s.airT > .6f; }},
        {"07_landing",
         [](const Sim& s, const Body&) {
             return s.p.z > 340 && !s.air && s.landA > .15f && s.groundT > .13f && s.groundT < .6f;
         }},
        {"08_gully", [](const Sim& s, const Body& b) { return s.p.z > 408 && !s.air && std::fabs(b.lean) > .20f; }},
        {"09_kicker_grab", [](const Sim& s, const Body& b) { return s.p.z > 510 && s.air && b.grab > .9f; }},
        {"10_timber", [](const Sim& s, const Body& b) { return s.p.z > 604 && !s.air && std::fabs(b.lean) > .3f; }},
        {"11_the_step",
         [](const Sim& s, const Body& b) { return s.p.z > 712 && s.air && b.trick > .8f && s.airT > .75f; }},
        {"12_carve_low", [](const Sim& s, const Body& b) { return s.p.z > 806 && !s.air && std::fabs(b.lean) > .17f; }},
        {"13_kicker_three", [](const Sim& s, const Body&) { return s.p.z > 910 && s.air && s.airT > .7f; }},
        {"14_tall_kicker", [](const Sim& s, const Body&) { return s.p.z > 1074 && s.air && s.airT > .8f; }},
        {"15_the_edge",
         [](const Sim& s, const Body& b) { return s.p.z > 1250 && s.air && b.grab > .85f && s.airT > .9f; }},
        {"16_stomp",
         [](const Sim& s, const Body&) { return s.p.z > 1290 && !s.air && s.groundT > .12f && s.groundT < .5f; }},
        {"17_finish", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH - 16; }}};
    if (CO.longRun()) // the shots above are placed for a run of the original's length
        shots.insert(shots.end() - 1, {{"40_beyond", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .60f; }},
                                       {"41_lower", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .70f && s.air && s.airT > .6f; }},
                                       {"42_low", [](const Sim& s, const Body&) { return s.p.z > Z_FINISH * .84f && !s.air; }}});
    std::vector<float> ms;
    std::vector<std::pair<float, float>> byZ;
    size_t next = 0;
    int f = 0;
    double cpu = 0;
    int cn = 0;
    int movieShots = 0;
    while (g.mode != M_RESULTS && f < 60 * 260)
        {
            g.tick(dt, demoInput(g.sim));
            f++;
            if (g.mode == M_REPLAY) {
                const auto& p = g.playback;
                const float when[] = {.58f, p.clip->screenTime[p.clip->take] + .14f,
                                      p.clip->screenTime[(p.clip->land + p.clip->take) / 2],
                                      p.clip->screenTime[p.clip->land] + .52f, p.clip->duration() - .65f};
                const char* angles[] = {"30_approach", "31_launch", "32_air", "33_impact", "34_exit"};
                if (movieShots < 5 && g.modeT >= when[movieShots])
                    shoot(angles[movieShots++]);
                else if (f % (every + 1) == 0 || every == 1)
                    shoot(nullptr);
                continue;
            }
            const char* name = nullptr;
            while (next < shots.size()) {
                if (shots[next].on(g.sim, g.body)) {
                    name = shots[next].name;
                    next++;
                    break;
                }
                bool late = false;
                for (size_t k = next + 1; k < shots.size(); k++)
                    if (shots[k].on(g.sim, g.body) && g.sim.p.z > 170) {
                        late = true;
                        break;
                    }
                if (!late)
                    break;
                fprintf(stderr, "%-16s not seen\n", shots[next].name);
                next++;
            }
            static char extra[40]; // grinds, pipe airs and houses, as they come
            static int shotRail = -9, shotPipe = 0, shotHouse = -1;
            if (!name && g.sim.grind >= 0 && g.sim.grindT > .45f && g.sim.lastRail != shotRail && g.sim.lastRail / 3 != shotRail / 3) {
                snprintf(extra, sizeof extra, "50_grind_%02d", shotRail = g.sim.lastRail);
                name = extra;
            } else if (!name && g.sim.pipeAir && g.sim.airT > .55f && shotPipe < 60 && shotPipe++ % 20 == 0) {
                snprintf(extra, sizeof extra, "60_pipe_%02d", shotPipe);
                name = extra;
            } else if (!name && !g.sim.air)
                for (int i = 0; i < (int)CO.houses.size(); i += 3)
                    if (i > shotHouse && g.sim.p.z > CO.houses[(size_t)i].z - 26 && g.sim.p.z < CO.houses[(size_t)i].z) {
                        snprintf(extra, sizeof extra, "70_house_%02d", shotHouse = i);
                        name = extra;
                        break;
                    }
            if (name || f % every == 0) {
                double c0 = nowS();
                float m = shoot(name);
                cpu += (nowS() - c0) * 1000 - m;
                cn++;
                ms.push_back(m);
                byZ.push_back({g.sim.p.z, m});
            }
            if (name && !strcmp(name, "10_timber")) {
                g.pause();
                for (int i = 0; i < 40; i++)
                    g.tick(dt, none);
                shoot("18_pause");
                checkButtons({A_RESUME, A_RESTART, A_MUTE, A_FULL, A_DLSS, A_GENERATE, A_QUIT});
                g.act(A_RESUME);
            }
        }
    if (g.mode != M_RESULTS) {
        fprintf(stderr, "error: no results after 160 seconds\n");
        ok = false;
    }
    for (int i = 0; i < 270; i++)
        {
            if (g.mode == M_RESULTS)
                g.best = {g.sim.score, g.sim.clock, true};
            g.tick(dt, none);
            if (i % 6 == 0)
                shoot(nullptr);
        }
    shoot("19_results");
    checkButtons({A_START, A_WATCH, A_SAVE, A_PORTRAIT});
    if (movieShots != 5) {
        fprintf(stderr, "error: missing replay coverage\n");
        ok = false;
    }
    {
        Game keep = g;
        g.restart();
        const float z = 449;
        place(g.sim, W, W.lineX(z), z, 23, W.spineYaw(z));
            g.sim.gatesHit = g.sim.nextGate = std::max(0, FORK_GATE);
        g.sim.clock = 24;
        g.open = g.hudA = 1;
        g.cam.ready = false;
        g.tick(dt, none);
        shoot("35_fork");
        g = keep;
    }
    { // two linked hard turns on open snow, for the edge, the fan and the trench
        Game keep = g;
        g.restart();
        const float z = 548;
        place(g.sim, W, W.xc(z), z, 21, W.spineYaw(z));
        g.sim.em.clear();
        g.sim.cum.clear();
        g.sim.trailReset = true;
        g.cam.ready = false;
        g.open = g.hudA = 1;
        for (int i = 0; i < 74; i++)
            {
                Input in;
                in.steer = i < 24 ? -1.f : i < 56 ? 1.f : -1.f;
                g.tick(dt, in);
                if (i == 21)
                    shoot("20_carve_left");
                else if (i == 52)
                    shoot("21_carve_right");
                else if ((i & 1) || every == 1)
                    shoot(nullptr);
            }
        g = keep;
    }
    // Ride the actual windlip with a short Z press. Record the board's changing
    // orientation as well as checking a paid, clean landing.
    {
        Game keep = g;
        g.restart();
        place(g.sim, W, W.xc(300), 300, 20, W.spineYaw(300));
        g.cam.ready = false;
        g.open = g.hudA = 1;
        float peak = 0;
        int step = 0;
        const char* names[] = {"22_takeoff", "23_rotate", "24_inverted", "25_spot", "26_recover"};
        for (int i = 0; i < 6 * 60; ++i)
            {
                Input q;
                Sim& s = g.sim;
                if (!s.air) {
                    q.steer = mx(-1, mn(1, wrapA(W.spineYaw(s.p.z + 10) - s.yaw) * 2));
                    q.jump = s.p.z > 318 && peak == 0;
                } else {
                    q.flip = s.airT > .08f && s.airT < .20f ? -1.f : 0.f;
                }
                g.tick(dt, q);
                peak = mx(peak, std::fabs(s.flip));
                if (step < 5 && s.air && peak >= (step == 4 ? 1.93f : step * .5f) * PI)
                    shoot(names[step++]);
                else if (peak > 0 && !s.air && s.groundT > .16f) {
                    shoot("27_touchdown");
                    break;
                } else if (i % every == 0)
                    shoot(nullptr);
            }
        if (step != 5 || g.sim.crashes || g.sim.trickScore <= 0 || g.sim.air) {
            fprintf(stderr, "error: flip proof reached %.2f radians, %d shots, %d falls, %ld points\n", peak, step,
                    g.sim.crashes, g.sim.trickScore);
            ok = false;
        }
        g = keep;
    }
    fprintf(stderr, "run: %.1f s, score %ld, %d of %d gates, %d falls, best %s\n", g.sim.clock, g.sim.score,
            g.sim.gatesHit, NGATE, g.sim.crashes, g.sim.bestName.c_str());
    g.best = {g.sim.score, g.sim.clock, false};
    g.boot(&W);
    g.mode = M_TITLE;
    g.titleA = 1;
    g.hudA = g.pauseA = g.resA = 0;
    g.modeT = 3;
    g.open = 1;
    ui.pad = &xbox;
    shoot("28_xbox");
    checkButtons({A_START});
    g.act(A_START);
    g.pause();
    g.titleA = 0;
    g.pauseA = 1;
    ui.focus = A_RESTART;
    shoot("29_xbox_pause");
    checkButtons({A_RESUME, A_RESTART, A_MUTE, A_FULL, A_DLSS, A_GENERATE, A_QUIT});
    if (!ms.empty()) {
        std::vector<float> s = ms;
        std::sort(s.begin(), s.end());
        double sum = 0;
        for (float v : s)
            sum += v;
        fprintf(stderr,
                "GPU %dx%d, %zu frames over the course: mean %.2f  median %.2f  p95 %.2f  max %.2f ms   CPU encode and "
                "wait overhead %.2f ms\n",
                R.T.W, R.T.H, s.size(), sum / s.size(), s[s.size() / 2], s[s.size() * 95 / 100], s.back(),
                cpu / std::max(1, cn));
        for (int k = 0; k < 8; k++) {
            double q = 0;
            int n = 0;
            for (auto& p : byZ)
                if (p.first >= k * 180 && p.first < (k + 1) * 180) {
                    q += p.second;
                    n++;
                }
            if (n)
                fprintf(stderr, "  z %4d to %4d   %.2f ms\n", k * 180, (k + 1) * 180, q / n);
        }
    }
    return ok ? 0 : 1;
}

// ================================================================ --bench
// The live loop without a window: 60 Hz ticks against the real clock, frames pipelined through the ring, tiers adapting. Six
// one-second stretches spread down the course; the riding between them is simulated only and not timed.
static int bench(int dw, int dh) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    const int SEG = 6, PER = 60;
    MTLTexture tgt[Renderer::RINGN];
    for (auto& t : tgt)
        t = R.tex2(F_OUT, dw, dh, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
    static Game g;
    static UI ui;
    static Took rec[SEG * PER];
    Governor gov;
    gov.lock = gTier;
    g.boot(&W);
    g.act(A_START);
    const float at[SEG] = {24, 300, 520, 760, 1010, 1220}, step = 1.f / 60;
    int frames = 0, ticks = 0, hist[NTIER] = {};
    double wall = 0;
    for (int k = 0; k < SEG; k++) {
        for (int i = 0; i < 9000 && g.sim.p.z < at[k] && g.mode == M_RIDE; i++)
            g.tick(step, autopilot(g.sim, true));
        const double t0 = nowS();
        double last = t0 - step, next = t0;
        const int f0 = frames;
        for (int i = 0; i < PER; i++)
            {
                const double t = nowS();
                g.tick((float)(t - last), autopilot(g.sim, true));
                last = t;
                ticks++;
                gov.feed(t, R.done.load(), R.turnMs.load());
                if (roomFor(R)) {
                    R.setTier(gDlss > 0 ? 0 : gov.lvl);
                    if (!fit(R, dw, dh, gDlss)) {
                        fprintf(stderr, "error: render targets\n");
                        return 1;
                    }
                    g.draw(ui, dw, dh, -1, -1);
                    MTLCommandBuffer cb = R.queue.commandBuffer();
                    R.frame(cb, tgt[frames % Renderer::RINGN], g.sim, g.body, g.cam.out, g.simT(), g.wall, g.fade(),
                            ui.out);
                    submit(R, cb, &rec[frames]);
                    dlss.endOffline();
                    hist[gov.lvl]++;
                    frames++;
                }
                next = std::max(next + step, nowS() - step);
                const double left = next - nowS();
                if (left > 0)
                    std::this_thread::sleep_for(std::chrono::duration<double>(left));
            }
        while (R.busy.load() > 0)
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        const double el = nowS() - t0;
        wall += el;
        fprintf(stderr, "  z %6.1f  %3d frames in %.2f s  tier %d  %dx%d  %d tris\n", g.sim.p.z, frames - f0, el,
                gov.lvl, R.T.W, R.T.H, R.lastTris);
    }
    std::vector<float> a, b;
    for (int i = 0; i < frames; i++)
        if (rec[i].gpu >= 0) {
            a.push_back(rec[i].gpu);
            b.push_back(rec[i].turn);
        }
    if (a.empty()) {
        fprintf(stderr, "error: no frame completed\n");
        return 1;
    }
    auto line = [](const char* n, std::vector<float> v) {
        std::sort(v.begin(), v.end());
        double s = 0;
        for (float x : v)
            s += x;
        fprintf(stderr, "%-11s mean %.2f  median %.2f  p95 %.2f  max %.2f ms\n", n, s / v.size(), v[v.size() / 2],
                v[v.size() * 95 / 100], v.back());
    };
    fprintf(stderr, "bench: %d ticks, %d frames in %.2f s wall, %.1f frames/s, %.1f sim ticks/s\n", ticks, frames, wall,
            frames / wall, ticks / wall);
    line("GPU", a);
    line("turnaround", b);
    fprintf(stderr, "frames per tier:");
    for (int i = 0; i < NTIER; i++)
        fprintf(stderr, " %d", hist[i]);
    fprintf(stderr, "\n");
    return R.lost.load() ? 1 : 0;
}

// ================================================================ the window
enum { WM_READY = WM_APP + 1, WM_SAVED, WM_RAISED };
struct App {
    HWND win = nullptr, note = nullptr;
    HFONT noteFont = nullptr, waitFont = nullptr;
    std::wstring noteText, ini;
    Swapchain swap;
    std::unique_ptr<World> world = std::make_unique<World>();
    int course = 0, wantCourse = 0;
    double switchAt = 0;
    Renderer r;
    UI ui;
    Game g;
    SnowAudio audio;
    Pads pads;
    Pad pad;
    Governor gov;
    std::shared_ptr<replay::Job> job;
    std::thread worker;
    bool ready = false, okay = false, audioOn = false, battery = false, full = false, quitAfterSave = false, savingTall = false, vibrate = true, showMeter = false,
         sizing = false, tracking = false, closing = false, hidden = false;
    int upscaling = 0, wantGen = 0;
    bool swapDirty = true;
    float mx_ = -1, my_ = -1;
    double last = 0, noteUntil = 0, power = 0, statT = 0, rideFrom = 0, nextTick = 0;
    int ticks = 0, drawn = 0, gpuN = 0, shownPer = 1, dw = 0, dh = 0;
    uint seen = 0;
    float gpuSum = 0, turnSum = 0;
    WINDOWPLACEMENT before{sizeof(WINDOWPLACEMENT)};
    // Keys by position for riding, so that WASD and ZX sit where they do on any layout.
    enum Hold { LEFT, RIGHT, UP, DOWN, KA, KD, KW, KS, SPACE, KZ, KX, NHOLD };
    bool keys[NHOLD] = {}, tap[NHOLD] = {};
    double downAt[NHOLD] = {};

    // ---- settings
    int read(const wchar_t* k, int d) const { return (int)GetPrivateProfileIntW(L"Downhill", k, d, ini.c_str()); }
    void write(const wchar_t* k, int v) const { WritePrivateProfileStringW(L"Downhill", k, std::to_wstring(v).c_str(), ini.c_str()); }
    static std::wstring known(REFKNOWNFOLDERID id) {
        PWSTR p = nullptr;
        std::wstring s;
        if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &p)))
            s = p;
        CoTaskMemFree(p);
        return s;
    }
    void loadSettings() {
        std::wstring d = known(FOLDERID_RoamingAppData) + L"\\Downhill";
        CreateDirectoryW(d.c_str(), nullptr);
        ini = d + L"\\settings.ini";
        course = wantCourse = std::max(0, findCourse(gCourse.empty() ? readText(L"course") : gCourse));
        g.muted = read(L"muted", 0) || gRideSeconds;
        g.autoReplay = !gRideSeconds && !read(L"skipHighlights", 0);
        vibrate = read(L"vibration", 1);
        if (gTier < 0 && read(L"maximumDetail", 0))
            gTier = 0;
        gov.lock = gTier;
        gov.lvl = gTier >= 0 ? gTier : 0;
    }

    // ---- messages over the picture. A small window of its own, because the renderer is busy while a replay is saved
    static LRESULT CALLBACK noteProc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCHITTEST)
            return HTTRANSPARENT;
        if (m == WM_PAINT) {
            App* a = (App*)GetWindowLongPtrW(h, GWLP_USERDATA);
            PAINTSTRUCT p;
            HDC d = BeginPaint(h, &p);
            RECT r;
            GetClientRect(h, &r);
            HBRUSH b = CreateSolidBrush(RGB(6, 15, 28));
            FillRect(d, &r, b);
            DeleteObject(b);
            if (a) {
                SelectObject(d, a->noteFont);
                SetBkMode(d, TRANSPARENT);
                SetTextColor(d, RGB(255, 255, 255));
                DrawTextW(d, a->noteText.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            EndPaint(h, &p);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }
    void notice(const std::wstring& t, double secs) {
        noteUntil = nowS() + secs;
        if (t != noteText || !IsWindowVisible(note)) {
            noteText = t;
            HDC d = GetDC(note);
            SelectObject(d, noteFont);
            SIZE z{};
            GetTextExtentPoint32W(d, t.c_str(), (int)t.size(), &z);
            ReleaseDC(note, d);
            RECT r;
            GetClientRect(win, &r);
            POINT o{0, 0};
            ClientToScreen(win, &o);
            const int w = z.cx + z.cy * 2, h = z.cy * 2;
            SetWindowPos(note, HWND_TOP, o.x + (r.right - w) / 2, o.y + h * 2 / 3, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            InvalidateRect(note, nullptr, TRUE);
            UpdateWindow(note);
        }
    }

    // ---- starting up
    float refresh() const {
        MONITORINFOEXW m;
        m.cbSize = sizeof m;
        DEVMODEW d{};
        d.dmSize = sizeof d;
        if (GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m) && EnumDisplaySettingsW(m.szDevice, ENUM_CURRENT_SETTINGS, &d) && d.dmDisplayFrequency > 1)
            return (float)d.dmDisplayFrequency;
        return 60;
    }
    void fatal(const std::string& m) {
        fprintf(stderr, "error: %s\n", m.c_str());
        ready = false;
        ShowWindow(note, SW_HIDE);
        if (!gRideSeconds)
            MessageBoxW(win, wide(m).c_str(), L"Downhill cannot run", MB_OK | MB_ICONERROR);
        closing = true;
    }
    void start() {
        loadSettings();
        worker = std::thread([this] {
            okay = pickCourse(course) || pickCourse(course = wantCourse = 0);
            okay = openGpu(true) && r.init(world.get());
            PostMessageW(win, WM_READY, 0, 0);
        });
    }
    void begin() {
        worker.join();
        if (!okay || !swap.attach(GetModuleHandleW(nullptr), win)) {
            fatal(r.err.empty() ? gpu.err : r.err);
            return;
        }
        upscaling = !dlss.canUpscale ? 0 : gDlss >= 0 ? std::min(gDlss, NDLSS - 1) : read(L"dlss", DLSS_QUALITY);
        wantGen = !dlss.canGenerate ? 0 : gGenerate >= 0 ? gGenerate : read(L"frameGeneration", refresh() >= 100);
        audio.start();
        audioOn = true;
        pads.open(win);
        g.boot(world.get());
        label();
        describe();
        last = nowS();
        ready = true;
        InvalidateRect(win, nullptr, FALSE);
        if (gFullScreen || (!gRideSeconds && read(L"fullScreen", 0)))
            toggleFull();
    }
    void label() {
        ui.upscaling = dlss.canUpscale ? std::string("DLSS: ") + DLSS_NAMES[upscaling] : "DLSS: " + dlss.why;
        if (ui.upscaling.size() > 26)
            ui.upscaling = "DLSS: not available";
        ui.generation = !dlss.canGenerate ? "Frame gen: not available" : wantGen ? "Frame gen: on" : "Frame gen: off";
    }
    void setUpscaling(int m) {
        if (!dlss.canUpscale) {
            notice(L"DLSS " + wide(dlss.why), 3);
            return;
        }
        upscaling = m % NDLSS;
        if (!upscaling && wantGen) // generation needs the motion vectors that come with it
            setGeneration(false);
        write(L"dlss", upscaling);
        label();
    }
    void setGeneration(bool on) {
        if (!dlss.canGenerate) {
            notice(L"Frame generation needs a GeForce RTX 40 card or later, and hardware GPU scheduling switched on", 4);
            return;
        }
        wantGen = on;
        if (on && !upscaling)
            upscaling = DLSS_DLAA;
        write(L"frameGeneration", on);
        write(L"dlss", upscaling);
        swapDirty = true;
        label();
    }
    // ---- mountains
    std::wstring key(const wchar_t* k) const { return CO.id == "halden" ? k : k + std::wstring(L"_") + wide(CO.id); }
    std::string readText(const wchar_t* k) const {
        wchar_t b[128];
        GetPrivateProfileStringW(L"Downhill", k, L"", b, 128, ini.c_str());
        return narrow(b);
    }
    void describe() {
        g.best = {(long)read(key(L"bestScore").c_str(), 0), read(key(L"bestTimeMs").c_str(), 0) / 1000.f, false};
        char b[160];
        snprintf(b, sizeof b, "%s   ·   %s   ·   %.2f km   ·   %.0f m drop", CO.level.c_str(), CO.place.c_str(), Z_FINISH / 1000, world->H(world->xc(0), 0) - world->H(world->xc(Z_FINISH), Z_FINISH));
        ui.where = b;
        ui.credit = CO.credits.empty() ? "" : CO.credits[0];
        ui.courseAt = course;
        ui.courses = (int)gCourses.size();
    }
    void shift(int d) { // on the title screen
        const int n = (int)gCourses.size();
        if (n < 2 || job || !ready || g.mode != M_TITLE)
            return;
        wantCourse = (wantCourse + d + n) % n;
        switchAt = nowS() + .45; // a few quick taps load one mountain, not each on the way
        notice(wide(gCourses[(size_t)wantCourse].name), 1.5);
    }
    void raise() {
        switchAt = 0;
        if (wantCourse == course)
            return;
        waitForGpu();
        dlss.run(false);
        ready = false;
        raising = true;
        notice(L"Raising " + wide(gCourses[(size_t)wantCourse].name) + L"…", 60);
        if (worker.joinable())
            worker.join();
        worker = std::thread([this] {
            const int was = course;
            course = wantCourse;
            okay = pickCourse(course);
            if (!okay) {
                course = wantCourse = was;
                pickCourse(was);
            }
            auto w = std::make_unique<World>();
            const bool good = r.init(w.get());
            world.swap(w);
            PostMessageW(win, WM_RAISED, good, 0);
        });
    }
    void raised(bool good) {
        worker.join();
        raising = false;
        if (!good)
            return fatal(r.err);
        g.reel.reset();
        g.playback = replay::Player{};
        g.scored = false;
        g.open = 0;
        g.boot(world.get());
        describe();
        if (!gRideSeconds)
            WritePrivateProfileStringW(L"Downhill", L"course", wide(CO.id).c_str(), ini.c_str());
        notice(okay ? wide(CO.name) : L"That mountain's survey could not be read", okay ? 1.2 : 4);
        letGo();
        last = nowS();
        ready = true;
    }
    bool raising = false;
    int toured = 0; // --tour
    void waitForGpu() {
        while (r.busy.load() > 0 && !gpu.lost)
            std::this_thread::sleep_for(std::chrono::microseconds(200));
    }

    // ---- window and controls
    void toggleFull() {
        const DWORD s = (DWORD)GetWindowLongW(win, GWL_STYLE);
        if (!full) {
            MONITORINFO m{sizeof m};
            GetWindowPlacement(win, &before);
            GetMonitorInfoW(MonitorFromWindow(win, MONITOR_DEFAULTTONEAREST), &m);
            SetWindowLongW(win, GWL_STYLE, (LONG)(s & ~WS_OVERLAPPEDWINDOW));
            SetWindowPos(win, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        } else {
            SetWindowLongW(win, GWL_STYLE, (LONG)(s | WS_OVERLAPPEDWINDOW));
            SetWindowPlacement(win, &before);
            SetWindowPos(win, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        full = !full;
        if (!gRideSeconds)
            write(L"fullScreen", full);
    }
    bool front() const { return GetForegroundWindow() == win && !IsIconic(win); }
    void letGo() {
        pad.reset(pads.last);
        memset(keys, 0, sizeof keys);
        memset(tap, 0, sizeof tap);
        memset(downAt, 0, sizeof downAt);
    }
    void pauseRide() {
        if (gRideSeconds && displayTimes.start > 0)
            displayTimes.interrupted = true;
        pads.rumble(0, 0, 0);
        if (g.mode != M_REPLAY || front())
            g.pause();
    }
    void perform(Act a) {
        if (job)
            return;
        if (a == A_SAVE || a == A_PORTRAIT) {
            save(a == A_PORTRAIT);
            return;
        }
        if (a == A_WATCH && g.mode != M_TITLE && !g.reel.best) {
            notice(L"Ride a clean turn or land a jump to unlock replay", 2.6);
            return;
        }
        if (a == A_QUIT)
            return (void)PostMessageW(win, WM_CLOSE, 0, 0);
        if (a == A_START && switchAt > 0) // the mountain just chosen, not the one still on screen
            return raise();
        if (a == A_FULL)
            return toggleFull();
        if (a == A_DLSS)
            return setUpscaling(upscaling + 1);
        if (a == A_GENERATE)
            return setGeneration(!wantGen);
        const Mode old = g.mode;
        const bool m = g.muted;
        if (a == A_PAUSE)
            pauseRide();
        else
            g.act(a);
        if (pads.connected() && (old != g.mode || a == A_RESTART))
            pad.reset(pads.last);
        if (m != g.muted)
            write(L"muted", g.muted);
    }
    static int hold(UINT scan) {
        switch (scan & 0x1ff) {
        case 0x14B: case 0x4B: return LEFT;
        case 0x14D: case 0x4D: return RIGHT;
        case 0x148: case 0x48: return UP;
        case 0x150: case 0x50: return DOWN;
        case 0x1E: return KA;
        case 0x20: return KD;
        case 0x11: return KW;
        case 0x1F: return KS;
        case 0x39: return SPACE;
        case 0x2C: return KZ;
        case 0x2D: return KX;
        }
        return -1;
    }
    void press(WPARAM vk, UINT scan, bool down, bool again) {
        if (job) {
            if (vk == VK_ESCAPE && down)
                job->cancel.store(true);
            return;
        }
        const bool ctrl = GetKeyState(VK_CONTROL) < 0;
        if (int c = hold(scan); c >= 0 && !(ctrl && down)) {
            keys[c] = down;
            if (down && !again) {
                tap[c] = true;
                downAt[c] = nowS();
            }
        }
        if (!down || again || !ready || gRideSeconds)
            return;
        if (ctrl) {
            if (vk == '1' || vk == '2') {
                gov = Governor();
                gov.lock = vk == '2' ? 0 : -1;
                gov.lvl = 0;
                power = 0;
                write(L"maximumDetail", vk == '2');
                notice(vk == '2' ? L"Maximum Detail" : L"Adaptive detail", 1.6);
            } else if (vk == 'I') {
                showMeter = !showMeter;
                meter.reset();
            } else if (vk == 'J')
                g.showHUD = !g.showHUD;
            return;
        }
        if (vk == VK_F11)
            return perform(A_FULL);
        if (vk == VK_F2)
            return perform(A_DLSS), notice(wide(ui.upscaling), 1.6);
        if (vk == VK_F3)
            return perform(A_GENERATE), dlss.canGenerate ? notice(wide(ui.generation), 1.6) : void();
        if (g.mode == M_TITLE && (vk == VK_LEFT || vk == VK_RIGHT))
            return shift(vk == VK_RIGHT ? 1 : -1);
        ui.pad = nullptr;
        pad.row = 0;
        if (g.mode == M_REPLAY && (vk == VK_RETURN || vk == VK_SPACE || vk == VK_ESCAPE || vk == 'V'))
            return perform(A_SKIP);
        switch (vk) {
        case 'V': return perform(A_WATCH);
        case 'E': return perform(A_SAVE);
        case 'P': return perform(A_PORTRAIT);
        case VK_RETURN:
            if (g.mode == M_PAUSE)
                perform(A_RESUME);
            else if (g.mode != M_RESULTS || g.modeT > .5f)
                perform(A_START);
            break;
        case VK_SPACE:
            if (g.mode == M_TITLE || (g.mode == M_RESULTS && g.modeT > .9f))
                perform(A_START);
            break;
        case VK_ESCAPE:
            if (g.mode == M_RIDE)
                perform(A_PAUSE);
            else if (g.mode == M_PAUSE)
                perform(A_RESUME);
            else if (full)
                perform(A_FULL);
            break;
        case 'R': return perform(A_RESTART);
        case 'M': return perform(A_MUTE);
        }
    }
    void padChanged(Pads::Change c) {
        if (c == Pads::LOST) {
            if (ui.pad || pad.held || pad.steer || pad.brake || pad.tuck)
                pauseRide();
            ui.pad = nullptr;
            pad.reset();
        } else if (c == Pads::FOUND) {
            ui.pad = pads.labels();
            ui.focus = A_RESUME;
            pad.reset(pads.last);
        }
    }
    void padSampled() {
        if (!front())
            pad.reset(pads.last);
        else if (pad.sample(pads.last) && !ui.pad)
            ui.pad = pads.labels();
    }
    void menu(int x, int y) { // right click, when not riding
        HMENU m = CreatePopupMenu(), d = CreatePopupMenu();
        auto item = [](HMENU h, int id, const wchar_t* t, bool on, bool can = true) { AppendMenuW(h, MF_STRING | (on ? MF_CHECKED : 0) | (can ? 0 : MF_GRAYED), (UINT_PTR)id, t); };
        for (int i = 0; i < NDLSS; i++)
            item(d, 100 + i, wide(DLSS_NAMES[i]).c_str(), upscaling == i, dlss.canUpscale);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)d, L"DLSS\tF2");
        item(m, 1, L"DLSS Frame Generation\tF3", wantGen, dlss.canGenerate);
        item(m, 2, L"Adaptive detail without DLSS\tCtrl+1", gov.lock < 0);
        item(m, 3, L"Maximum detail without DLSS\tCtrl+2", gov.lock == 0);
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        item(m, 4, L"Full screen\tF11", full);
        item(m, 5, L"Show riding HUD\tCtrl+J", g.showHUD);
        item(m, 6, L"Show frame rate\tCtrl+I", showMeter);
        item(m, 7, L"Controller vibration", vibrate);
        AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        item(m, 8, L"Play highlight after finish", g.autoReplay);
        item(m, 9, L"Show saved replays", false);
        const int c = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_NONOTIFY, x, y, 0, win, nullptr);
        DestroyMenu(m);
        if (c >= 100)
            setUpscaling(c - 100);
        else if (c == 1)
            setGeneration(!wantGen);
        else if (c == 2 || c == 3) {
            gov = Governor();
            gov.lock = c == 3 ? 0 : -1;
            gov.lvl = 0;
            write(L"maximumDetail", c == 3);
        } else if (c == 4)
            toggleFull();
        else if (c == 5)
            g.showHUD = !g.showHUD;
        else if (c == 6) {
            showMeter = !showMeter;
            meter.reset();
        } else if (c == 7)
            write(L"vibration", vibrate = !vibrate);
        else if (c == 8) {
            g.autoReplay = !g.autoReplay;
            write(L"skipHighlights", !g.autoReplay);
        } else if (c == 9) {
            std::wstring f = replays();
            ShellExecuteW(win, L"open", f.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        last = nowS();
    }

    // ---- replays
    std::wstring replays() const {
        std::wstring d = known(FOLDERID_Downloads) + L"\\Downhill Replays";
        CreateDirectoryW(d.c_str(), nullptr);
        return d;
    }
    static std::string narrow(const std::wstring& s) {
        std::string o((size_t)WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr), 0);
        WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), &o[0], (int)o.size(), nullptr, nullptr);
        return o;
    }
    void save(bool tall) {
        if (!g.reel.best || (g.mode != M_RESULTS && g.mode != M_PAUSE))
            return;
        SYSTEMTIME t;
        GetLocalTime(&t);
        wchar_t n[128];
        swprintf(n, 128, L"\\%ls - %04d-%02d-%02d %02d.%02d.%02d.%03d - %ls.mp4", wide(CO.name).substr(0, 40).c_str(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, tall ? L"Vertical" : L"Wide");
        const std::string path = narrow(replays() + n);
        auto film = g.reel.best;
        job = std::make_shared<replay::Job>();
        savingTall = tall;
        letGo();
        pads.rumble(0, 0, 0);
        dlss.run(false);
        notice(L"Preparing replay…", 1);
        // The main thread hands off the renderer until the worker returns it.
        auto j = job;
        if (worker.joinable())
            worker.join();
        worker = std::thread([=, this] {
            const bool ok = j->write(r, film, path, tall);
            PostMessageW(win, WM_SAVED, ok, 0);
        });
    }
    void saved(bool ok) {
        worker.join();
        auto j = job;
        job.reset();
        if (quitAfterSave) {
            closing = true;
            return;
        }
        g.reel.restoreTracks(g.sim);
        letGo();
        last = nowS();
        notice(ok ? L"Saved in Downloads \\ Downhill Replays" : j->cancel.load() ? L"Export canceled" : wide(j->error), ok ? 4 : 6);
    }

    // ---- one turn of the loop
    void pace(double t) {
        if (t > power) {
            power = t + 8;
            SYSTEM_POWER_STATUS s{};
            GetSystemPowerStatus(&s);
            battery = s.ACLineStatus == 0;
            gov.best = s.SystemStatusFlag ? 5 : battery ? 3 : 0;
        }
        // the display sets the pace while riding in front; a trickle when another app has the keyboard
        const int f = !front() ? 10 : g.mode == M_RIDE || g.mode == M_REPLAY ? 0 : battery || g.mode == M_PAUSE ? 30 : 0;
        if (f && !gRideSeconds) {
            const double left = nextTick - t;
            if (left > 0)
                std::this_thread::sleep_for(std::chrono::duration<double>(left));
            nextTick = std::max(t, nextTick) + 1. / f;
        } else
            nextTick = t;
    }
    void stats(double t) {
        const uint d = r.done.load();
        if (d != seen) {
            seen = d;
            gpuN++;
            gpuSum += r.gpuMs.load();
            turnSum += r.turnMs.load();
        }
        if (statT <= 0)
            statT = t;
        const double el = t - statT;
        if (el < 2)
            return;
        const float n = (float)std::max(1, gpuN);
        fprintf(stderr, "%.1f drawn/s x%d shown  %.1f ticks/s  GPU %.2f ms  turnaround %.2f ms  tier %d  %dx%d to %dx%d  DLSS %s  FG %d  %d tris\n", drawn / el, shownPer, ticks / el,
                gpuSum / n, turnSum / n, gov.lvl, r.T.W, r.T.H, dw, dh, DLSS_NAMES[upscaling], (int)dlss.live, r.lastTris);
        statT = t;
        drawn = ticks = gpuN = 0;
        gpuSum = turnSum = 0;
    }
    void frame() {
        if (!ready || IsIconic(win)) {
            Sleep(20);
            return;
        }
        double t = nowS();
        if (job) {
            pads.poll(t);
            padSampled();
            if (pad.taps & PadReport::Back)
                job->cancel.store(true);
            const wchar_t* e = ui.pad == &playstation ? L"Circle" : ui.pad ? L"B" : L"Esc";
            notice(job->cancel.load() ? L"Canceling export…" : std::wstring(L"Saving ") + (savingTall ? L"9:16" : L"16:9") + L"   " + std::to_wstring(job->progress.load()) + L"%    ·    " + e + L" to cancel", 1);
            Sleep(30);
            return;
        }
        if (IsWindowVisible(note) && (noteUntil < t || !front()))
            ShowWindow(note, SW_HIDE);
        if (gpu.lost || r.lost.load()) {
            fatal("The graphics card stopped responding. Start the game again.");
            return;
        }
        if (switchAt > 0 && t > switchAt && g.mode == M_TITLE) {
            raise();
            if (!ready)
                return;
        }
        pace(t);
        dlss.begin(); // Reflex waits here, so that the controls are read as late as they can be
        t = nowS();
        const float dt = (float)(t - last);
        last = t;
        ticks++;
        const Pads::Change pc = pads.poll(t);
        padChanged(pc);
        if (pads.slot >= 0)
            padSampled();
        // A tap that came and went between two ticks still counts, and steers for at least 75 ms. With both ways held, the later key wins.
        auto on = [&](int c) { return keys[c] || tap[c]; };
        auto turn = [&](int c) { return keys[c] || tap[c] || t - downAt[c] < .075; };
        Input in;
        const bool lf = turn(LEFT) || turn(KA), rt = turn(RIGHT) || turn(KD);
        in.steer = lf && rt ? (std::max(downAt[RIGHT], downAt[KD]) > std::max(downAt[LEFT], downAt[KA]) ? 1.f : -1.f) : rt ? 1.f : lf ? -1.f : 0.f;
        in.up = on(UP) || on(KW);
        in.brake = on(DOWN) || on(KS);
        in.jump = on(SPACE);
        in.flip = float(on(KX)) - float(on(KZ));
        if (!gRideSeconds && pads.connected() && front()) {
            if (g.mode == M_TITLE && (pad.taps & (PadReport::Left | PadReport::Right)))
                shift(pad.taps & PadReport::Right ? 1 : -1);
            const Act a = pad.frame(g.mode, g.modeT, in);
            if (a != A_NONE)
                perform(a);
            if (job)
                return;
            ui.focus = Pad::rows[pad.row];
        }
        if (gRideSeconds)
            in = autopilot(g.sim, true);
        const Mode was = g.mode;
        const bool fin = g.tick(dt, in);
        if (was != g.mode)
            letGo();
        memset(tap, 0, sizeof tap);
        if (fin && !gRideSeconds) {
            const Sim& s = g.sim;
            if (s.score > g.best.score) {
                g.best = {s.score, s.clock, true};
                write(key(L"bestScore").c_str(), (int)s.score);
                write(key(L"bestTimeMs").c_str(), (int)std::lround(s.clock * 1000));
            } else
                g.best.fresh = false;
        }
        const Sim& s = g.sim;
        const Pulse& p = g.heard;
        if (!gRideSeconds && (p.hit || p.landing > 0) && g.mode == M_RIDE && s.phase == RIDE && ui.pad && vibrate && front())
            pads.impact(p.landing, p.hit, t);
        if (g.mode == M_REPLAY)
            replay::sound(audio, g.playback, g.muted);
        else {
            audio.snow(s.snow.x, s.snow.y);
            const int rt = s.grind >= 0 ? world->rails[(size_t)s.grind].type : -1;
            audio.rail(rt < 0 ? 0 : rt == RAIL_STEEL ? 1 : rt == RAIL_PIPE ? 3 : 2);
            audio.update(s.phase == READY ? 0 : s.spd, s.air ? 0 : mx(-1, mn(1, g.body.lean / .92f)), g.body.brake, s.air, s.air ? mx(0, s.height) : 0, p.landing, p.hit, p.gate, p.finish, (int)g.mode, g.muted);
        }
        dlss.mark(sl::PCLMarker::eSimulationEnd);
        draw(t);
    }
    void draw(double t) {
        if (swapDirty) { // generation comes and goes with the swapchain
            waitForGpu();
            swap.drop();
            dlss.prepare(wantGen && upscaling);
            // Generated frames do their own pacing and cannot wait for the display on Vulkan, so hold the total just under its rate.
            // Reflex counts the generated frames in its limit.
            swap.vsync = !dlss.generating;
            const float hz = refresh();
            dlss.reflex(dlss.generating ? hz - hz * hz / 3600 : 0);
            swap.stale = true;
            swapDirty = false;
            r.windowChanged();
        }
        if (!upscaling && r.T.S == 4)
            gov.feed(t, r.done.load(), r.turnMs.load());
        if (gStats)
            stats(t);
        if (!roomFor(r)) { // the GPU is still busy: the ride has already moved on, only this picture is skipped
            for (int i = 0; i < 20 && !roomFor(r); i++) // up to a couple of milliseconds, then let the ride advance
                std::this_thread::sleep_for(std::chrono::microseconds(200));
            if (!roomFor(r))
                return;
        }
        if (swap.stale) {
            waitForGpu();
            dlss.run(false);
            if (!swap.build()) {
                if (!gpu.err.empty())
                    fatal(gpu.err);
                Sleep(20);
                return;
            }
            r.windowChanged();
        }
        dw = swap.w;
        dh = swap.h;
        r.setTier(upscaling ? 0 : gov.lvl);
        if (!fit(r, dw, dh, upscaling)) {
            fatal("The graphics card is out of memory.");
            return;
        }
        const bool temporal = r.T.S == 1;
        dlss.run(temporal && (g.mode == M_RIDE || g.mode == M_REPLAY) && (front() || gRideSeconds));
        r.gen = temporal && dlss.live;
        MTLCommandBuffer cb = r.queue.commandBuffer();
        if (!cb)
            return;
        MTLTexture target = swap.next(cb);
        if (!target)
            return abandon(cb);
        g.draw(ui, dw, dh, mx_, my_);
        if (showMeter)
            ui.frameRate(meter.rate() * shownPer, r.T.W, r.T.H);
        dlss.mark(sl::PCLMarker::eRenderSubmitStart);
        g.render(r, cb, target, ui.out);
        submit(r, cb, nullptr);
        dlss.mark(sl::PCLMarker::eRenderSubmitEnd);
        dlss.mark(sl::PCLMarker::ePresentStart);
        swap.present();
        dlss.mark(sl::PCLMarker::ePresentEnd);
        const double shown = nowS();
        std::string trouble;
        shownPer = dlss.count(trouble);
        if (!trouble.empty()) {
            fprintf(stderr, "Frame generation: %s\n", trouble.c_str());
            if (++genTrouble > 120) {
                setGeneration(false);
                notice(L"Frame generation could not keep running and is off", 4);
                genTrouble = 0;
            }
        } else
            genTrouble = 0;
        if (dlss.failures > 8) {
            dlss.failures = 0;
            setUpscaling(0);
            notice(L"DLSS stopped working and is off", 4);
        }
        meter.record(shown);
        if (gRideSeconds && displayTimes.start > 0 && t - displayTimes.start >= 1)
            displayTimes.record(shown);
        drawn++;
    }
    int genTrouble = 0;
    void abandon(MTLCommandBuffer& cb) { // nothing to draw into: run the empty buffer so that it can be used again
        cb.commit();
    }
    void click(bool right, int x, int y) {
        if (gRideSeconds || !ready || job)
            return;
        if (g.mode == M_RIDE)
            return;
        ui.pad = nullptr;
        pad.row = 0;
        if (right) {
            POINT p{x, y};
            ClientToScreen(win, &p);
            menu(p.x, p.y);
        } else
            perform(ui.hitAt((float)x, (float)y));
    }
    void shut() {
        ready = false;
        pads.rumble(0, 0, 0);
        ShowWindow(win, SW_HIDE);
        ShowWindow(note, SW_HIDE);
        if (job)
            job->cancel.store(true);
        if (worker.joinable())
            worker.join();
        if (audioOn)
            audio.stop();
        if (gpu.dev && !gpu.lost) {
            waitForGpu();
            swap.drop();
        }
        dlss.close();
        submitter.stop();
    }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l);
};
static App* app;

LRESULT CALLBACK App::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    App& a = *app;
    switch (m) {
    case WM_READY:
        a.begin();
        return 0;
    case WM_RAISED:
        a.raised(w);
        return 0;
    case WM_SAVED:
        a.saved(w);
        return 0;
    case WM_CLOSE:
        if (a.job) {
            a.quitAfterSave = true;
            a.job->cancel.store(true);
        } else
            a.closing = true;
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC d = BeginPaint(h, &p);
        if (!a.ready && !a.raising) {
            RECT r;
            GetClientRect(h, &r);
            HBRUSH b = CreateSolidBrush(RGB(13, 22, 36));
            FillRect(d, &r, b);
            DeleteObject(b);
            SelectObject(d, a.waitFont);
            SetBkMode(d, TRANSPARENT);
            SetTextColor(d, RGB(208, 211, 215));
            DrawTextW(d, L"Raising the mountain", -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        EndPaint(h, &p);
        return 0;
    }
    case WM_KEYDOWN:
    case WM_KEYUP:
        a.press(w, (UINT)(l >> 16) & 0x1ff, m == WM_KEYDOWN, m == WM_KEYDOWN && (l & 0x40000000));
        return 0;
    case WM_SYSKEYDOWN:
        if (w == VK_RETURN && !(l & 0x40000000)) {
            a.perform(A_FULL);
            return 0;
        }
        if (w == VK_F10)
            return 0;
        break;
    case WM_SYSCHAR:
        if (w == VK_RETURN)
            return 0;
        break;
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_KEYMENU || ((w & 0xfff0) == SC_SCREENSAVE && a.g.mode == M_RIDE))
            return 0;
        break;
    case WM_MOUSEMOVE: {
        const float x = (float)GET_X_LPARAM(l), y = (float)GET_Y_LPARAM(l);
        if (x == a.mx_ && y == a.my_)
            return 0;
        a.mx_ = x;
        a.my_ = y;
        a.hidden = false;
        if (a.g.mode != M_RIDE) {
            a.ui.pad = nullptr;
            a.pad.row = 0;
        }
        if (!a.tracking) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
            a.tracking = TrackMouseEvent(&t);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        a.tracking = false;
        a.mx_ = a.my_ = -1;
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) {
            const bool riding = a.ready && a.g.mode == M_RIDE && a.full;
            SetCursor(riding ? nullptr : LoadCursorW(nullptr, a.ready && a.g.mode != M_RIDE && a.ui.hitAt(a.mx_, a.my_) != A_NONE ? (LPCWSTR)IDC_HAND : (LPCWSTR)IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN:
        a.click(false, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_RBUTTONUP:
        a.click(true, GET_X_LPARAM(l), GET_Y_LPARAM(l));
        return 0;
    case WM_ACTIVATE:
        a.letGo();
        if (LOWORD(w) == WA_INACTIVE && a.ready && !gBehind)
            a.pauseRide();
        break;
    case WM_SIZE:
        a.swap.stale = true;
        if (w == SIZE_MINIMIZED && a.ready)
            a.pauseRide();
        return 0;
    case WM_DISPLAYCHANGE:
        a.swapDirty = true;
        break;
    case WM_ENTERSIZEMOVE: // Windows runs its own loop while the frame is dragged
        a.pauseRide();
        SetTimer(h, 1, 15, nullptr);
        break;
    case WM_EXITSIZEMOVE:
        KillTimer(h, 1);
        break;
    case WM_TIMER:
        a.frame();
        return 0;
    case WM_GETMINMAXINFO:
        ((MINMAXINFO*)l)->ptMinTrackSize = {880, 520};
        return 0;
    case WM_DPICHANGED: {
        const RECT* r = (RECT*)l;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_INPUT: {
        Pads::Change c;
        const bool got = a.pads.input((HRAWINPUT)l, c);
        a.padChanged(c);
        if (got)
            a.padSampled();
        break;
    }
    case WM_INPUT_DEVICE_CHANGE:
        if (w == GIDC_REMOVAL)
            a.padChanged(a.pads.removed((HANDLE)l));
        a.pads.look = 0;
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static int play() {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HINSTANCE me = GetModuleHandleW(nullptr);
    app = new App;
    App& a = *app;
    WNDCLASSEXW c{sizeof c};
    c.lpfnWndProc = App::proc;
    c.hInstance = me;
    c.hIcon = LoadIconW(me, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.lpszClassName = L"Downhill";
    RegisterClassExW(&c);
    WNDCLASSEXW n = c;
    n.lpfnWndProc = App::noteProc;
    n.lpszClassName = L"DownhillNotice";
    RegisterClassExW(&n);
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const float dpi = GetDpiForSystem() / 96.f;
    int w = (int)std::min<float>(1440 * dpi, (area.right - area.left) * .92f), h = w * 9 / 16;
    if (h > (area.bottom - area.top) * .88f) {
        h = (int)((area.bottom - area.top) * .88f);
        w = h * 16 / 9;
    }
    RECT q{0, 0, w, h};
    AdjustWindowRectExForDpi(&q, WS_OVERLAPPEDWINDOW, FALSE, 0, (UINT)(dpi * 96));
    w = q.right - q.left;
    h = q.bottom - q.top;
    auto font = [&](int px) { return CreateFontW(-(int)(px * dpi), 0, 0, 0, FW_MEDIUM, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); };
    a.waitFont = font(18);
    a.noteFont = font(15);
    a.win = CreateWindowExW(0, L"Downhill", L"Downhill", WS_OVERLAPPEDWINDOW, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, nullptr, nullptr, me, nullptr);
    a.note = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"DownhillNotice", L"", WS_POPUP, 0, 0, 10, 10, a.win, nullptr, me, nullptr);
    SetWindowLongPtrW(a.note, GWLP_USERDATA, (LONG_PTR)&a);
    if (gBehind && gRideSeconds) {
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        ShowWindow(a.win, SW_SHOWNOACTIVATE);
        SetWindowPos(a.win, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    } else
        ShowWindow(a.win, SW_SHOW);
    UpdateWindow(a.win);
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED);
    a.start();
    MSG m;
    while (!a.closing) {
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        if (a.closing)
            break;
        if (!a.ready) {
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 100, QS_ALLINPUT);
            continue;
        }
        if (gRideSeconds) { // two seconds to settle, then the ride
            const double t = nowS();
            if (gTour && a.toured < 2 * (int)gCourses.size()) { // every mountain, twice round, the way the arrow keys do it
                if (!a.rideFrom)
                    a.rideFrom = t + 1.5;
                else if (t > a.rideFrom && a.switchAt <= 0) {
                    fprintf(stderr, "tour: %s, %.0f m\n", CO.name.c_str(), Z_FINISH);
                    a.toured++;
                    a.rideFrom = 0;
                    a.shift(1);
                }
            } else if (!a.rideFrom)
                a.rideFrom = t + 2;
            else if (displayTimes.start <= 0 && t > a.rideFrom) {
                a.g.act(A_START);
                displayTimes.start = t;
            } else if (displayTimes.start > 0 && t > displayTimes.start + gRideSeconds) {
                fprintf(stderr, "ride: z %.1f, tier %d, %dx%d in %dx%d, DLSS %s, %d shown per drawn frame\n", a.g.sim.p.z, a.gov.lvl, a.r.T.W, a.r.T.H, a.dw, a.dh, DLSS_NAMES[a.upscaling], a.shownPer);
                displayTimes.report();
                break;
            }
        }
        a.frame();
    }
    a.shut();
    fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), 0); // everything is saved; skip the statics
    return 0;
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    // Started from a terminal, print there. Redirected output already has somewhere to go.
    const DWORD kind = GetFileType(GetStdHandle(STD_ERROR_HANDLE));
    if (kind != FILE_TYPE_DISK && kind != FILE_TYPE_PIPE && AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* f;
        freopen_s(&f, "CONOUT$", "w", stdout);
        freopen_s(&f, "CONOUT$", "w", stderr);
    }
    setvbuf(stderr, nullptr, _IONBF, 0);
    int argc = 0;
    wchar_t** wv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::vector<std::string> argv;
    for (int i = 0; i < argc; i++)
        argv.push_back(App::narrow(wv[i]));
    auto num = [&](int i, int lo, int hi) { return i < argc ? std::clamp(atoi(argv[i].c_str()), lo, hi) : lo; };
    for (int i = 1; i < argc; i++) {
        const std::string& s = argv[i];
        if (s == "--adaptive")
            gTier = -1;
        if (s == "--behind")
            gBehind = true;
        if (s == "--tour")
            gTour = true;
        if (s == "--fullscreen")
            gFullScreen = true;
        if (s == "--ride-bench") {
            gRideSeconds = num(i + 1, 3, 70);
            gStats = true;
        }
        if (s == "--stats")
            gStats = true;
        if (s == "--tier")
            gTier = num(i + 1, 0, NTIER - 1);
        if (s == "--course" && i + 1 < argc)
            gCourse = argv[i + 1];
        if (s == "--dlss")
            gDlss = num(i + 1, 0, NDLSS - 1);
        if (s == "--framegen")
            gGenerate = num(i + 1, 0, 1);
    }
    listCourses();
    const bool offline = std::any_of(argv.begin(), argv.end(), [](const std::string& s) { return s == "--test" || s == "--proof" || s == "--highlight" || !s.compare(0, 7, "--bench"); });
    if (offline && !gCourse.empty() && (findCourse(gCourse) < 0 || !pickCourse(findCourse(gCourse)))) {
        fprintf(stderr, "No course called %s\n", gCourse.c_str());
        return 2;
    }
    int code = -1;
    for (int i = 1; i < argc && code < 0; i++) {
        const std::string& s = argv[i];
        if (s == "--bench")
            code = bench(1600, 900);
        else if (s == "--bench-hd")
            code = bench(1920, 1080);
        else if (s == "--bench-4k")
            code = bench(3840, 2160);
        else if (s == "--test")
            code = CO.real() ? courseTest() : selfTest();
        else if (s == "--highlight" && i + 1 < argc)
            code = highlight(argv[i + 1].c_str(), i + 2 < argc && argv[i + 2] == "--vertical");
        else if (s == "--proof" && i + 1 < argc)
            code = proof(argv[i + 1].c_str());
    }
    if (code < 0)
        return play();
    fflush(nullptr);
    dlss.close();
    TerminateProcess(GetCurrentProcess(), (UINT)code);
    return code;
}

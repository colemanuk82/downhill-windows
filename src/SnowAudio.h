// DOWNHILL, live.
//
// Real-time counterpart of the film score. Every sound is synthesized here:
// filtered turbulence, travelled-distance snow texture, stick-slip fractures
// and short damped grains. No samples, loops, files, network or input device.
//
// Threads: start / stop / update belong to the main thread. The render
// callback only reads atomics and a lock-free event ring, and works entirely
// in storage allocated by the constructor.
//
// Link: AudioToolbox.
#pragma once

#ifdef _WIN32
#include "../windows/Wasapi.h"
#else
#include <AudioToolbox/AudioToolbox.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <memory>
#include <thread>

// Recorded music mixed in after the effects (windows/Music.h). Both calls come from the audio thread.
struct SnowMusic {
    virtual ~SnowMusic() = default;
    virtual void control(float duck) noexcept = 0;    // every 32 frames; duck 0..1 gain for beeps, chimes and cheers
    virtual void tick(float& l, float& r) noexcept = 0; // one 48 kHz frame at unit volume
};
// The announcer (windows/Voice.h). Both calls come from the audio thread.
struct SnowVoice {
    virtual ~SnowVoice() = default;
    virtual bool control() noexcept = 0; // every 32 frames; true while a line is sounding, and all else stands aside
    virtual float tick() noexcept = 0;   // one 48 kHz mono frame, its own volume applied
};

namespace snowaudio_detail {

constexpr double kRate = 48000.;
constexpr double kDt = 1. / kRate;
constexpr double kPi = 3.14159265358979323846;
constexpr double kTau = 2. * kPi;
constexpr int kBlock = 32; // control interval, 0.67 ms
constexpr double kStep = kBlock * kDt;

inline double sq(double x) {
    return x * x;
}
inline double bound(double x, double lo, double hi) {
    return x < lo ? lo : (x > hi ? hi : x);
}
inline double ease(double x) {
    x = bound(x, 0., 1.);
    return x * x * (3. - 2. * x);
}
inline double fade(double t, double a, double b) {
    return ease((t - a) / (b - a));
}
inline double mix(double a, double b, double p) {
    return a + (b - a) * p;
}
inline double window(double t, double in, double out, double rise, double decay) {
    return fade(t, in - rise, in) * fade(t, out + decay, out);
}
inline double pole(double hz) {
    return 1. - std::exp(-kTau * kDt * hz);
}
// Smoothing coefficient for a time constant, at the control rate.
inline double lag(double secs) {
    return 1. - std::exp(-kStep / secs);
}

struct Rng {
    uint32_t state = 0x7c814c52u;
    Rng() = default;
    explicit Rng(uint32_t s) : state(s ? s : 1u) {}
    uint32_t bits() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return state;
    }
    double next() { return (bits() + .5) * (1. / 4294967296.); }
    double bipolar() { return 2. * next() - 1.; }
    double noise() { return bipolar() * 1.732050807568877; } // unit variance
    double range(double a, double b) { return mix(a, b, next()); }
    double logrange(double a, double b) { return a * std::pow(b / a, next()); }
};

struct Stereo {
    double l = 0., r = 0.;
    Stereo operator+(Stereo x) const { return {l + x.l, r + x.r}; }
    Stereo operator*(double k) const { return {l * k, r * k}; }
    Stereo& operator+=(Stereo x) {
        l += x.l;
        r += x.r;
        return *this;
    }
};
inline Stereo pan(double x, double side) {
    const double p = bound(side, -1., 1.);
    return {x * std::sqrt(1. - p), x * std::sqrt(1. + p)};
}

// Smooth random curve. Driven by velocity it becomes a texture in metres.
struct Drift {
    double a, b, x, step;
    Drift(Rng& r, double hz) : a(r.bipolar()), b(r.bipolar()), x(r.next()), step(hz * kDt) {}
    double tick(Rng& r, double velocity = 1.) {
        x += velocity * step;
        if (x >= 1.) {
            x -= std::floor(x);
            a = b;
            b = r.bipolar();
        }
        return mix(a, b, x * x * (3. - 2. * x));
    }
};

struct One {
    double y = 0.;
    double low(double x, double g) { return y += (x - y) * g; }
    double high(double x, double g) { return x - low(x, g); }
};

// Removes the staircase from values computed at the control rate.
struct Glide {
    double y = 0., target = 0.;
    Glide() = default;
    Glide(double at, double to) : y(at), target(to) {}
    double tick() { return y += (target - y) * .0118; }
};

struct Svf {
    double a1 = 0., a2 = 0., a3 = 0., k = 1., c1 = 0., c2 = 0.;
    void tune(double hz, double q) {
        const double g = std::tan(kPi * kDt * bound(hz, 16., 19000.));
        k = 1. / q;
        a1 = 1. / (1. + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    double band(double in) {
        double b, l;
        run(in, b, l);
        return k * b;
    }
    double high(double in) {
        double b, l;
        run(in, b, l);
        return in - l - k * b;
    }
    void run(double in, double& b, double& l) {
        const double x = in - c2;
        b = a1 * c1 + a2 * x;
        l = c2 + a2 * c1 + a3 * x;
        c1 = 2. * b - c1;
        c2 = 2. * l - c2;
    }
    void clear() { c1 = c2 = 0.; }
};

// Bandpass normalized to unit output power for unit-variance noise.
struct Band : Svf {
    double norm = 1.;
    Band() { retune(1000., 1.); }
    Band(double hz, double q) { retune(hz, q); }
    void retune(double hz, double q) {
        hz = bound(hz, 16., 19000.);
        tune(hz, q);
        norm = std::sqrt(1. + q / (kPi * kDt * hz));
    }
    double operator()(double x) { return norm * band(x); }
};

struct Resonator {
    double a = 0., b = 0., c = 0., y = 0., z = 0.;
    void set(double hz, double decay) {
        const double r = std::exp(-kDt / decay), w = kTau * kDt * bound(hz, 20., 18000.);
        a = 2. * r * std::cos(w);
        b = -r * r;
        c = std::sin(w);
        y = z = 0.;
    }
    double operator()(double impulse) {
        const double v = a * y + b * z + c * impulse;
        z = y;
        y = v;
        return v;
    }
};

// Head model: the far ear hears a slightly later and duller copy.
struct Ears {
    std::array<double, 64> line{};
    unsigned pos = 0;
    One cut;
    Stereo place(double x, double side) {
        line[pos & 63u] = x;
        side = bound(side, -.97, .97);
        const double p = std::fabs(side), delay = 22.5 * p;
        const unsigned whole = unsigned(delay);
        double far = mix(line[(pos - whole) & 63u], line[(pos - whole - 1u) & 63u], delay - whole);
        ++pos;
        far = mix(far, cut.low(far, .2715), .69 * p);
        const double n = std::sqrt(1. + p) * x, f = std::sqrt(1. - p) * far;
        return side > 0. ? Stereo{f, n} : Stereo{n, f};
    }
};

// Poisson train of tiny fractures, normalized to steady power.
struct Shot {
    double x = 0., decay, chance = .01, norm = 1.;
    explicit Shot(double duration) : decay(std::exp(-kDt / duration)) { rate(500.); }
    void rate(double perSecond) {
        chance = bound(perSecond * kDt, .0004, .92);
        norm = std::sqrt((1. - decay * decay) * 3. / chance);
    }
    double tick(Rng& r) {
        x *= decay;
        if (r.next() < chance)
            x += r.bipolar();
        return x * norm;
    }
};

// ---------------------------------------------------------------- grains

struct Grain {
    Resonator low, high;
    Band breakup;
    double env = 0., decay = 0., rough = 0., rise = 1., l = 0., r = 0.;
    int age = 0, life = 0, wait = 0;
};

struct Grains {
    static constexpr int capacity = 128;
    std::array<Grain, capacity> pool{};
    int count = 0;
    Rng r{0x7cc69731u};

    void add(double strength, double side, double hz, double life, double hard, int wait = 0) {
        if (count >= capacity || !(strength > 1e-6))
            return;
        Grain& g = pool[size_t(count++)];
        hz = bound(hz, 45., 12500.);
        g.low.set(hz * r.range(.89, 1.11), life);
        g.high.set(std::min(16500., hz * r.range(1.42, 2.36)), life * .69);
        g.breakup.retune(bound(hz * (1.39 + 2.3 * hard), 200., 11000.), .92);
        g.breakup.clear();
        g.env = 1.;
        g.decay = std::exp(-kDt / bound(life * .23, .00038, .028));
        g.rough = .42 + .5 * hard;
        g.rise = bound(15600. / hz, 2., 61.);
        const Stereo p = pan(strength, side);
        g.l = p.l;
        g.r = p.r;
        g.age = 0;
        g.life = std::max(24, int(life * 5.5 * kRate));
        g.wait = wait;
    }
    Stereo tick() {
        Stereo sum;
        for (int i = 0; i < count;) {
            Grain& g = pool[size_t(i)];
            if (g.wait > 0) {
                --g.wait;
                ++i;
                continue;
            }
            const double hit = g.age == 0 ? 1. : 0.;
            const double onset = std::min(1., (g.age + 1.) / g.rise);
            const double tone = (.77 * g.low(hit) + .49 * g.high(hit)) * onset;
            const double dust = g.breakup(r.noise()) * g.env * g.rough * std::min(1., (g.age + 1) * .25);
            g.env *= g.decay;
            const double y = .59 * tone + dust;
            sum.l += y * g.l;
            sum.r += y * g.r;
            if (++g.age >= g.life) {
                --count;
                if (i != count)
                    pool[size_t(i)] = pool[size_t(count)];
            } else
                ++i;
        }
        return sum;
    }
};

// A thinning cloud of grains, scheduled at the control rate.
struct Cloud {
    double wait = 0., age = 0., span = 0., density = 0., strength = 0.;
    double lo = 0., hi = 0., from = 0., to = 0., spread = 0., hard = 0.;
    bool active = false;
    void tick(Grains& out) {
        if (!active)
            return;
        if (wait > 0.) {
            wait -= kStep;
            return;
        }
        const double u = age / span;
        age += kStep;
        if (u >= 1.) {
            active = false;
            return;
        }
        Rng& r = out.r;
        const double rate = density * fade(u, -.02, .06) * std::pow(1. - u, 1.25);
        const int n = int(rate * kStep + r.next());
        for (int i = 0; i < n; ++i) {
            const double f = r.logrange(lo, hi);
            const double g = strength * (.08 + .92 * std::pow(r.next(), 3.2)) * (1. - .61 * u);
            const double life = bound(.0022 * std::pow(1600. / f, .57) * r.logrange(.44, 1.61), .00045, .014);
            out.add(g, mix(from, to, u) + spread * r.bipolar(), f, life, hard, int(r.next() * kBlock));
        }
    }
};

// ------------------------------------------------------------------- air

struct Wind {
    struct Zone {
        Rng r;
        double side;
        Drift breeze{r, 1.47}, bursts{r, 4.3}, flick{r, 14.5}, chop{r, 57.}, air{r, 7.1};
        Band low, buffet, wrap, slip, seam, vent, high{4850., .91};
        One pressure, flow;
        double b = 0., u = 0., h = 0.;
        Zone(uint32_t seed, double s) : r(seed), side(s) { tune(.5, 0.); }
        void tune(double v, double yaw) {
            const double d = bound(1. + .087 * b + .16 * u + .087 * h - .21 * side * yaw, .52, 1.5) * (.34 + .66 * v);
            low.retune(36. * d, .69);
            buffet.retune(79. * d, .91);
            wrap.retune(213. * d, 1.13);
            slip.retune(528. * d, 1.03);
            seam.retune(1440. * d, 1.5);
            vent.retune(2730. * d, 2.1);
        }
    };
    struct Far {
        Rng r;
        double side;
        Drift broad{r, .23}, gust{r, .83}, wander{r, .17};
        Band mouth{153., 1.14}, floor{372., .96}, needles{1850., 1.1}, top{3230., 1.}, ridge{430., 2.4};
        double w = 0.;
        Far(uint32_t seed, double s) : r(seed), side(s) {}
    };
    Zone zones[3] = {Zone{0x7c814c52u, 0.}, Zone{0x31fa5c27u, -1.}, Zone{0x5b90e1d3u, 1.}};
    Far far[2] = {Far{0x2ac60b91u, -.92}, Far{0x6e14d7a5u, .92}};
    Glide amount, body, treble, distant, hiss, yaw;
    double velocity = .4;
    const double soften = pole(455.), shade = pole(6650.);

    void control(double v, double open, double fall, double turn, double brake) {
        velocity = v;
        // Up high the near-surface buffeting thins and the valley opens.
        amount.target = 1.62 * (1. - std::exp(-.86 * std::pow(v, 1.75)));
        body.target = 1. - .4 * open;
        treble.target = (1. + .3 * open + .42 * fall) * (1. - .16 * brake);
        distant.target = .62 + 1.05 * open;
        hiss.target = .55 + .55 * open;
        yaw.target = .34 * turn;
        for (Zone& z : zones)
            z.tune(v, yaw.y);
        for (int k = 0; k < 2; ++k)
            far[k].ridge.retune(430. * std::pow(2., .62 * far[k].w) * (1. + .16 * open), 2.4);
    }
    Stereo tick() {
        const double g = amount.tick(), lowGain = body.tick(), highGain = treble.tick();
        const double away = distant.tick(), airy = hiss.tick(), y = yaw.tick();
        Stereo sum;
        for (Zone& z : zones) {
            const double b = z.breeze.tick(z.r, velocity), a = z.bursts.tick(z.r, velocity);
            const double h = z.flick.tick(z.r, velocity), c = z.chop.tick(z.r, velocity);
            z.u = z.air.tick(z.r, velocity);
            z.b = b;
            z.h = h;
            const double motion = std::max(.29, 1. + .24 * b + .27 * a + .19 * h + .09 * c);
            const double n = z.r.noise(), m = z.r.noise();
            const double wave = z.pressure.low(.78 * z.low(n) + .53 * z.buffet(n) + .3 * z.wrap(n), soften);
            const double rush =
                z.flow.low(.46 * z.slip(m) + .2 * z.seam(m) + .09 * z.vent(m) + .105 * z.high(m), shade);
            const bool mid = z.side == 0.;
            const double x =
                (mid ? .92 : .57) * wave * lowGain * (.73 + .51 * motion) + (mid ? .25 : .62) * rush * highGain;
            const double near = g * motion * x * (1. + z.side * y);
            sum += pan(2.2 * std::tanh(.465 * near), z.side * .79) * .046;
        }
        for (Far& f : far) {
            const double n = f.r.noise();
            const double e = std::max(.2, .78 + .34 * f.broad.tick(f.r) + .24 * f.gust.tick(f.r));
            f.w = f.wander.tick(f.r);
            const double x = .5 * f.mouth(n) + .55 * f.floor(n) + .3 * f.ridge(n) * (1. + .5 * f.w) +
                             airy * (.33 * f.needles(n) + .19 * f.top(n));
            sum += pan(x * e * away * .0205, f.side);
        }
        return sum;
    }
};

// ----------------------------------------------------------- board on snow

struct Surface { // values shared with the contact voices
    double velocity = 0., force = 0., slip = 0., powder = 0., packed = .4;
    double turn = 0., brake = 0., speed = 0.;
    // How far today's snow is from the everyday mix, 0..1 each. All zero leaves the board as it was.
    double deep = 0., hard = 0., wet = 0.;
};

struct Board {
    Rng r{0x965c9e49u};
    Drift duvet{r, 2.3}, groove{r, 7.6}, rib{r, 31.3}, texture{r, 98.7}, frost{r, 361.};
    Drift score{r, 14.3}, tooth{r, 67.1}, kerf{r, 133.8};
    Shot grain{.00021}, chips{.00067}, snow{.000041};
    Band under, heel, wood, edge1, edge2, edge3, tip, squeak;
    Band base{440., .78}, crumble{1670., 1.71}, tail{291., 1.1};
    Band ploughL{270., .9}, ploughR{310., .9}, shearL{900., 1.}, shearR{1040., 1.};
    Band gritL{2500., 1.}, gritR{2850., 1.};
    One water, block;
    Ears nose, foot, trailing;
    std::array<double, 8192> ridge{};
    unsigned pos = 0;
    Glide gBody, gScrape, gRasp, gSqueal, gSkid, side, lag;
    double velocity = 0., last[4] = {0., 0., 0., 0.};
    const double bright = pole(9200.), deep = pole(1340.);
    // Its own noise and curves, so the board above is unchanged on everyday snow.
    Rng kind{0x2b51c9a3u};
    Drift skate{kind, 37.}, gulp{kind, 19.}, lull{kind, 5.3};
    Band whumpL{82., 1.1}, whumpR{97., 1.1}, glassL{5600., 1.3}, glassR{6300., 1.3}, ringL{2900., 3.5}, ringR{3250., 3.5};
    Band slopL{430., 2.2}, slopR{510., 2.2}, lapL{980., 1.6}, lapR{1130., 1.6};
    Glide gDeep, gHard, gWet;

    void control(const Surface& s) {
        const double v = velocity = s.velocity, cr = s.packed;
        grain.rate(v * (2170. + 2350. * cr));
        chips.rate(v * (120. + 190. * cr + 130. * s.brake));
        snow.rate(v * (3560. + 3150. * s.slip));
        // Pressure lowers the board body; speed brightens the cut.
        const double k = std::max(.3, v) * (.99 + .13 * cr + .092 * last[0] + .041 * last[1]);
        under.retune(58. * k, .81);
        heel.retune(148. * k, 1.31);
        wood.retune((292. + 47. * s.force) * k, 1.93);
        edge1.retune(764. * k * (1. - .2 * s.brake), 1.42);
        edge2.retune(1780. * k, 1.52);
        edge3.retune(3940. * k, 1.27);
        tip.retune(std::min(12500., 8240. * k), .76);
        squeak.retune((1170. + 307. * last[2] + 132. * last[3]) * std::max(.4, v), 5.);
        gBody.target = s.force * std::pow(v, 1.39);
        gScrape.target = (.2 + .97 * s.slip) * (.6 + .69 * cr) * std::pow(v, 1.5);
        gRasp.target = s.force * (.48 + .53 * s.slip) * std::min(1., v * 1.6);
        gSqueal.target = .12 * cr * cr * s.slip * v;
        gSkid.target = s.brake * (.55 + .45 * s.brake) * std::pow(v, 1.2);
        side.target = .4 * s.turn;
        lag.target = bound(1.045 / std::max(6.5, s.speed) * kRate, 2., 8000.);
        const double run = std::min(1.3, v);
        gDeep.target = s.deep * run;
        gHard.target = s.hard * std::pow(run, 1.2) * (.75 + .5 * s.slip);
        gWet.target = s.wet * run * (.8 + .4 * s.slip);
    }
    Stereo tick() {
        const double v = velocity;
        const double a = duvet.tick(r, v), b = groove.tick(r, v), d = rib.tick(r, v), e = texture.tick(r, v);
        const double u = score.tick(r, v), t = tooth.tick(r, v), w = kerf.tick(r, v), h = frost.tick(r, v);
        last[0] = u;
        last[1] = e;
        last[2] = u;
        last[3] = t;
        const double rough = bound(.87 + .38 * a + .39 * b + .34 * d + .18 * e, .12, 1.94);
        const double chatter = bound(1. + .43 * u + .36 * t + .29 * h + .25 * w, .19, 2.37);
        const double x = r.noise(), z = r.noise();

        // Nose, then tail, cross the same patch of snow 1.05 m apart.
        const double push = rough * (.67 * under(x) + .52 * heel(x) + .34 * wood(x)) * .8;
        ridge[pos & 8191u] = push;
        const double delay = lag.tick();
        const unsigned whole = unsigned(delay);
        const double rear = mix(ridge[(pos - whole) & 8191u], ridge[(pos - whole - 1u) & 8191u], delay - whole);
        ++pos;
        const double body = (push + .44 * rear + .24 * tail(z) * rough) * gBody.tick();

        const double strike = .43 * x + .33 * z + .32 * grain.tick(r) + .187 * chips.tick(r) + .18 * snow.tick(r);
        const double cut = .58 * edge1(strike) + .43 * edge2(strike) + .34 * edge3(strike) + .18 * tip(strike);
        const double scrape = (cut * gScrape.tick() + squeak(z) * gSqueal.tick()) * chatter;
        const double rasp = (.48 * base(z) + .26 * crumble(z)) * gRasp.tick() * (.57 + .53 * rough);

        const double p = side.tick();
        const double soft = gDeep.tick(), glass = gHard.tick(), slop = gWet.tick();
        const double dry = 1. - .7 * std::min(1., soft); // nothing scrapes in deep snow
        Stereo sum = foot.place(block.low(body, deep), .3 * p) * .098;
        sum += nose.place(water.low(scrape, bright), p + .1 * b) * (.083 * dry);
        sum += trailing.place(rasp, -.55 * p + .09 * d) * (.083 * dry);
        if (soft > 1e-5) { // a low, slow push of snow
            const double k = soft * (.8 + .45 * lull.tick(kind, v)) * .105;
            sum.l += whumpL(kind.noise()) * k;
            sum.r += whumpR(kind.noise()) * k;
        }
        if (glass > 1e-5) { // the same edge, on something that does not give
            const double k = glass * bound(.8 + .7 * skate.tick(kind, v) + .3 * t, .1, 2.) * .030;
            const double m = kind.noise(), n = kind.noise();
            sum.l += (glassL(m) + .6 * ringL(m)) * k;
            sum.r += (glassR(n) + .6 * ringR(n)) * k;
        }
        if (slop > 1e-5) { // wet snow gulping under the base
            const double g = .5 + .5 * gulp.tick(kind, v), k = slop * (.25 + 1.9 * g * g) * .062;
            const double m = kind.noise(), n = kind.noise();
            sum.l += (slopL(m) + .45 * lapL(n) * g) * k;
            sum.r += (slopR(n) + .45 * lapR(m) * g) * k;
        }

        // Sideways braking: a broad plough that judders as the edge catches.
        const double skid = gSkid.tick();
        const double judder = bound(1. + .55 * u + .62 * d + .34 * t, .1, 2.3) * skid * .058;
        sum.l += judder * (.62 * ploughL(x) + .6 * shearL(x) + .36 * gritL(strike));
        sum.r += judder * (.62 * ploughR(z) + .6 * shearR(z) + .36 * gritR(strike));
        return sum;
    }
};

// A board on something hard: grit dragged over it, and what it is made of ringing back.
struct Rail {
    Rng r{0x51a7c3b1u};
    Drift rough{r, 9.}, fine{r, 71.};
    Band hiss{3100., .8}, low{240., 1.2}, a{640., 26.}, b{1510., 34.}, c{2680., 38.}, d{4230., 30.};
    Glide gain;
    int kind = 0;
    double level = 0.;
    void control(int k, double v) {
        if (k)
            kind = k;
        gain.target = k ? .30 + .55 * std::min(1.5, v) : 0.;
        level = v;
        const double s = .94 + .08 * v;
        const double m = kind == 1 ? 1. : kind == 3 ? .41 : .27;
        a.retune(640. * m * s, kind == 2 ? 4. : 26.);
        b.retune(1510. * m * s, kind == 2 ? 5. : 34.);
        c.retune(2680. * m * s, kind == 2 ? 3. : 38.);
        d.retune(4230. * m * s, kind == 2 ? 2. : 30.);
        hiss.retune(kind == 2 ? 1300. + 500. * v : 2500. + 1500. * v, .8);
        low.retune(kind == 3 ? 150. : 260., 1.3);
    }
    Stereo tick() {
        const double g = gain.tick();
        if (g < 1e-5)
            return {0., 0.};
        const double u = rough.tick(r, level), w = fine.tick(r, level), x = r.noise(), z = r.noise();
        const double drag = x * bound(.8 + .5 * u + .4 * w, .1, 2.);
        const double ring = 2.1 * a(drag) + 1.7 * b(drag) + 1.3 * c(drag) + .8 * d(drag);
        const double body = .55 * hiss(drag) + .8 * low(z) * (kind == 1 ? .5 : 1.1);
        const double y = (ring * (kind == 2 ? .5 : 1.) + body) * g * .075;
        return {y * (1. + .08 * u), y * (1. - .08 * u)};
    }
};

// The turbo: a whoosh as it lights and a whine spooling up, a roar held while it burns, and the "pssh" of the valve after.
struct Turbo {
    Rng r{0x7a11b0c5u};
    Band whoosh{900., 1.3}, roar{190., .9}, tear{2600., .7}, valve{4800., 1.1};
    double level = 0., spool = 0., age = 10., off = 10., phase = 0., hit = 0., vent = 0.;
    bool was = false;
    void control(bool held) {
        if (held && !was)
            age = 0.;
        if (!held && was && age > .25)
            off = 0.;
        was = held;
        age += kStep;
        off += kStep;
        level += ((held ? 1. : 0.) - level) * lag(held ? .025 : .1);
        spool += ((held ? 1. : 0.) - spool) * lag(held ? .5 : .16);
        hit = age < 1.2 ? fade(age, 0., .015) * std::exp(-age / .2) : 0.;
        vent = off < .8 ? fade(off, 0., .008) * std::exp(-off / .13) * (1. + .55 * std::sin(kTau * 23. * off)) : 0.;
        whoosh.retune(420. + 3400. * std::min(1., age / .32), 1.3);
        roar.retune(120. + 110. * spool, .9);
        valve.retune(5600. - 3000. * std::min(1., off / .3), 1.1);
    }
    Stereo tick() {
        if (level < 1e-4 && spool < 1e-3 && hit < 1e-4 && vent < 1e-4)
            return {0., 0.};
        const double x = r.noise(), z = r.noise();
        phase += (380. + 1900. * spool) * kDt;
        phase -= std::floor(phase);
        const double whine = (std::sin(kTau * phase) + .4 * std::sin(2. * kTau * phase)) * .022 * spool * level;
        const double deep_ = roar(x) * .17 * level + tear(z) * .050 * level;
        const double y = whoosh(x) * .34 * hit + valve(z) * .17 * vent + deep_ + whine;
        return {y * (1. + .1 * z * level * .3), y * (1. - .1 * z * level * .3)};
    }
};

// Focus: a deep rush going down as time gives way and coming up as it returns, a slow heartbeat while it lasts, and
// everything but the announcer heard as through a hat (muffle)
struct Slow {
    Rng r{0x5103f0c5u};
    Band rush{400., 1.1};
    double level = 0., sweep = 10., beat = 0., phase = 0.;
    bool was = false, down = false;
    Stereo effects{}, tunes{};
    void control(double to) {
        const bool on = to > .5;
        if (on != was)
            sweep = 0., down = on, beat = 0.;
        was = on;
        level += (to - level) * lag(.03);
        sweep += kStep;
        beat += kStep;
        if (beat > .92)
            beat -= .92;
        const double k = std::min(1., sweep / .45);
        rush.retune(down ? 900. - 800. * k : 120. + 1100. * k, 1.1);
    }
    Stereo muffle(Stereo x, Stereo& held) const { // a low pass that closes as Focus comes on
        if (level < 1e-3) {
            held = x;
            return x;
        }
        const double a = 1. - .91 * level;
        held.l += a * (x.l - held.l);
        held.r += a * (x.r - held.r);
        return held;
    }
    Stereo tick() {
        const double s = sweep < .6 ? fade(sweep, 0., .04) * std::exp(-sweep / .2) : 0.;
        if (s < 1e-4 && level < 1e-3)
            return {0., 0.};
        const double since = beat > .24 ? beat - .24 : beat; // lub, dub
        const double thump = std::exp(-since / .055) * fade(since, 0., .008) * (beat > .24 ? .7 : 1.);
        phase += 52. * kDt;
        phase -= std::floor(phase);
        const double y = rush(r.noise()) * .42 * s + std::sin(kTau * phase) * thump * .20 * level;
        return {y, y};
    }
};

// Snow thrown off either side. It outlives edge contact by a moment.
struct Spray {
    struct Fan {
        Rng r;
        double direction;
        Drift mass{r, 6.81}, fray{r, 24.36}, dusting{r, 81.};
        Band pillow{206., .86}, pile{524., 1.08}, breakage{1630., 1.36}, mist{3840., 1.27}, dust{7380., 1.17};
        One flow;
        Ears ears;
        Glide amount;
        Fan(uint32_t seed, double d) : r(seed), direction(d) {}
    };
    Fan fans[2] = {Fan{0x4d81b6e3u, -1.}, Fan{0x1f3c9a57u, 1.}};
    Glide turn, firm;
    double velocity = 0.;
    const double rise = pole(17.), fall = pole(4.6);
    void control(const Surface& s, double lip) {
        velocity = s.velocity;
        turn.target = s.turn;
        firm.target = s.packed;
        for (Fan& f : fans)
            f.amount.target = (s.powder + lip) * std::pow(s.velocity, 1.4) * (.99 - .42 * s.turn * f.direction);
    }
    Stereo tick(double contact) {
        const double angle = turn.tick(), crust = firm.tick();
        Stereo sum;
        for (Fan& f : fans) {
            const double a = f.mass.tick(f.r, velocity), b = f.fray.tick(f.r, velocity),
                         u = f.dusting.tick(f.r, velocity);
            const double target = f.amount.tick() * contact;
            const double amp =
                f.flow.low(target, target > f.flow.y ? rise : fall) * std::max(.19, .89 + .31 * a + .28 * b + .18 * u);
            const double x = f.r.noise();
            const double lo = .49 * f.pillow(x) + .56 * f.pile(x);
            const double hi = .42 * f.breakage(x) + .25 * f.mist(x) + .14 * f.dust(x);
            const double y = (lo + hi * (.94 + .32 * u)) * (.86 - .21 * crust) * amp;
            sum += f.ears.place(y, f.direction * .62 + .15 * angle + .15 * a) * .06;
        }
        return sum;
    }
};

// A denser patch failing under the edge: shear builds, slips, builds again.
struct Clump {
    Rng r{0x5f7721u};
    Drift height{r, 21.2}, granules{r, 69.4}, stress{r, 137.};
    Band buckle{184., 2.4}, rib{446., 2.1}, split{1067., 2.5}, scrape{2730., 1.74}, frost{5960., 1.84};
    Resonator deck, teeth, crackle;
    Ears ears;
    double age = 0., span = 0., gain = 0., side = 0., v = 1.;
    double tension = 0., limit = 1., shed = 0., shards = 0., delayed = 0., scale = 1.;
    int tickCount = 0;
    bool active = false;
    void start(uint32_t seed, double duration, double amount, double where, double velocity) {
        r = Rng{seed};
        deck.set(r.range(225., 312.), .0052);
        teeth.set(r.range(560., 860.), .0031);
        crackle.set(r.range(1810., 2390.), .0018);
        for (Band* b : {&buckle, &rib, &split, &scrape, &frost})
            b->clear();
        age = 0.;
        span = duration;
        gain = amount;
        side = where;
        v = velocity;
        tension = shed = shards = delayed = 0.;
        limit = r.range(.4, .9);
        scale = r.range(.68, 1.18);
        tickCount = 0;
        active = true;
    }
    Stereo tick() {
        const double u = age / span;
        age += kDt;
        if (u >= 1.) {
            active = false;
            return {};
        }
        const double a = height.tick(r), b = granules.tick(r), d = stress.tick(r);
        const double edge = fade(u, 0., .29) * fade(u, 1., .57);
        const double grip = .48 + .52 * edge + .23 * a + .14 * b;
        tension += kDt * v * scale * (147. + 83. * grip + 57. * b);
        double impulse = 0.;
        if (tension >= limit) {
            const double energy = limit * r.range(.48, 1.63);
            impulse = energy * (r.next() < .62 ? 1. : -1.);
            shed += .86 * energy;
            shards += energy;
            tension -= limit;
            limit = r.range(.5, 1.36);
        }
        shed *= .984;
        shards *= .948;
        delayed += (shed - delayed) * .0063;
        if (tickCount++ % 24 == 0) {
            const double f = (.74 + .29 * grip + .14 * d) * v;
            rib.retune(438. * f, 2.);
            split.retune(1190. * f, 2.3);
            scrape.retune(2600. * f, 1.6);
        }
        const double x = r.noise(), y = r.noise();
        const double low = (.5 * buckle(x) + .52 * rib(y)) * delayed;
        const double hiss = (.6 * split(y) + .45 * scrape(x)) * shed + .33 * frost(x) * shards;
        const double knock = .36 * deck(impulse) + .4 * teeth(impulse) + .24 * crackle(impulse);
        return ears.place((low + hiss + knock) * (.86 + .21 * a + .29 * b) * gain * edge,
                          side + .12 * a - .27 * side * u);
    }
};

// ---------------------------------------------------------------- landing

struct Landing {
    // Sections of the base load the snow at slightly different moments.
    struct Patch {
        Rng r{0x81a33u};
        Drift grain{r, 78.}, snap{r, 29.}, lump{r, 12.4};
        Band base, belly, sinter, dry, sugar{1490., 1.46}, air{3710., 1.23};
        Ears ears;
        double delay = 0., span = .4, onset = .07, gain = 0., side = 0.;
    };
    // Compacted front, then the finer cloud opening around the rider.
    struct Lane {
        Rng r{0x20853u};
        Drift clod{r, 9.67}, spray{r, 46.}, grit{r, 121.};
        Band compact{174., 1.36}, clumps, sheet, powder, dust{5260., 1.13}, steam{8990., .77};
        Ears ears;
        double delay = 0., from = 0., to = 0., gain = 0.;
    };
    std::array<Patch, 4> patches;
    std::array<Lane, 3> lanes;
    double age = 0., length = 1., amount = 0., depth = 0., phase = 0.;
    int count = 0;
    bool active = false;

    void start(Rng& seed, double strength, double side) {
        amount = .14 + .92 * std::pow(strength, .85);
        depth = strength;
        length = .5 + .62 * strength;
        age = phase = 0.;
        count = 0;
        active = true;
        for (int i = 0; i < 4; ++i) {
            Patch& p = patches[size_t(i)];
            p.r = Rng{seed.bits()};
            p.delay = i * .018 * p.r.range(.71, 1.32);
            p.span = mix(.27, .465, strength) * p.r.range(.85, 1.17);
            p.onset = mix(.03, .058, strength) * p.r.range(.75, 1.22);
            p.gain = (i == 0 ? .68 : i == 1 ? .85 : i == 2 ? .62 : .51) * p.r.range(.82, 1.12);
            p.side = side + (i - 1.5) * .19;
            for (Band* b : {&p.base, &p.belly, &p.sinter, &p.dry, &p.sugar, &p.air})
                b->clear();
        }
        for (int i = 0; i < 3; ++i) {
            Lane& l = lanes[size_t(i)];
            l.r = Rng{seed.bits()};
            l.delay = i == 0 ? .02 : i == 1 ? .06 : .13;
            l.gain = i == 0 ? 1. : i == 1 ? .82 : .62;
            l.from = i == 0 ? side : i == 1 ? -.18 : .18;
            l.to = i == 0 ? -.2 * side : i == 1 ? -.86 : .86;
            for (Band* b : {&l.compact, &l.clumps, &l.sheet, &l.powder, &l.dust, &l.steam})
                b->clear();
        }
    }
    Stereo tick() {
        const bool tune = (count++ & 31) == 0;
        Stereo sum;
        // Weight arriving through the legs. One falling pressure pulse.
        phase += kTau * kDt * (45. + 31. * std::exp(-age / .045));
        const double press =
            std::sin(phase) * fade(age, 0., .014) * std::exp(-age / .078) * (.05 + .13 * depth) * amount;
        sum.l += press;
        sum.r += press;
        for (Patch& p : patches) {
            const double t = age - p.delay, q = t / p.span;
            if (t < 0. || q >= 1.)
                continue;
            const double a = p.lump.tick(p.r), b = p.snap.tick(p.r), d = p.grain.tick(p.r);
            if (tune) {
                const double f = 1.21 - .38 * fade(q, .04, .51) + .12 * b;
                p.base.retune(mix(80., 57., depth) * f, .91);
                p.belly.retune(132. * f, 1.2);
                p.sinter.retune(262. * f, 1.25);
                p.dry.retune(721. * f, 1.3);
            }
            const double load = fade(t, 0., p.onset) * fade(q, .98, .22);
            const double peel = fade(t, 0., p.onset * .56) * fade(q, .95, .11);
            const double x = p.r.noise(), y = p.r.noise();
            const double body = .84 * p.base(x) + .58 * p.belly(x) + .34 * p.sinter(y);
            const double edge = .39 * p.dry(y) + .24 * p.sugar(x) + .13 * p.air(y);
            const double shape =
                load * body * (.94 + .17 * a + .11 * b) + peel * edge * (1. + .49 * a + .38 * b + .22 * d);
            sum += p.ears.place(shape * p.gain * amount * .15, p.side);
        }
        bool sounding = age < .6;
        for (Lane& l : lanes) {
            const double u = (age - l.delay) / length;
            if (u < 1.)
                sounding = true;
            if (u < 0. || u >= 1.)
                continue;
            const double a = l.clod.tick(l.r), b = l.spray.tick(l.r), c = l.grit.tick(l.r);
            if (tune) {
                l.clumps.retune(392. * (1. + .28 * a + .37 * u), 1.2);
                l.sheet.retune(1481. * (1. + .27 * b - .32 * u), 1.1);
                l.powder.retune(2630. * (1. + .21 * a + .21 * b), 1.1);
            }
            const double x = l.r.noise();
            const double body = .58 * l.compact(x) + .47 * l.clumps(x) + .29 * l.sheet(x);
            const double airy = .36 * l.powder(x) + .275 * l.dust(x) + .127 * l.steam(x);
            const double wash =
                body * window(u, .126, .182, .126, .481) * .9 + airy * window(u, .157, .248, .15, .712) * .85;
            const double where = mix(l.from, l.to, fade(u, 0., .66)) + .14 * a;
            sum += l.ears.place(wash * l.gain * amount * .112 * (1. + .39 * a + .26 * b + .23 * c), where);
        }
        age += kDt;
        if (!sounding)
            active = false;
        return sum;
    }
};

// ------------------------------------------------------------ tree strike

struct Strike {
    Rng r{0x3b1d07u};
    Drift rustle{r, 29.}, tufts{r, 81.};
    std::array<Resonator, 7> trunk;
    Band bark{920., 1.1}, crack{2150., 1.}, snap{4700., .9}, chest{64., .9}, thud{128., 1.1};
    Band branch{1450., 1.1}, needles{3700., 1.}, twigs{6900., .9};
    Ears ears, foliage;
    double age = 0.;
    int n = 0, second = 1300;
    bool active = false;
    void start(uint32_t seed) {
        r = Rng{seed};
        const double hz[7] = {83., 134., 211., 343., 566., 1130., 1840.};
        const double life[7] = {.07, .062, .048, .032, .019, .009, .006};
        for (size_t i = 0; i < 7; ++i)
            trunk[i].set(hz[i] * r.range(.93, 1.07), life[i]);
        for (Band* b : {&bark, &crack, &snap, &chest, &thud, &branch, &needles, &twigs})
            b->clear();
        age = 0.;
        n = 0;
        second = int(r.range(.021, .034) * kRate);
        active = true;
    }
    Stereo tick() {
        const double q = n == 0 ? 1. : n == second ? -.52 : 0.;
        const double weight[7] = {.36, .5, .46, .36, .27, .17, .1};
        double wood = 0.;
        for (size_t i = 0; i < 7; ++i)
            wood += weight[i] * trunk[i](q);
        const double x = r.noise(), y = r.noise(), on = std::min(1., (n + 1) / 14.);
        const double split = (.62 * bark(x) * std::exp(-age / .021) + .55 * crack(x) * std::exp(-age / .0085) +
                              .3 * snap(x) * std::exp(-age / .0042)) *
                             on;
        const double mass = (.62 * chest(y) + .5 * thud(y)) * fade(age, 0., .009) * std::exp(-age / .085);
        Stereo sum = ears.place(.33 * wood + .23 * split + .17 * mass, .06);
        // Branches recoil; the shaken snow is added as grain clouds.
        const double a = rustle.tick(r), b = tufts.tick(r);
        const double shake = fade(age, .015, .09) * std::exp(-age / .21) * std::max(.05, .75 + .6 * a + .5 * b);
        sum += foliage.place((.48 * branch(y) + .34 * needles(y) + .16 * twigs(y)) * shake * .1, -.28 + .4 * a);
        age += kDt;
        ++n;
        if (age > 1.4)
            active = false;
        return sum;
    }
};

// ----------------------------------------------------- gates and the finish

// Air passing on both sides, with a faint consonance inside the breath.
struct Bloom {
    static constexpr int partials = 5;
    Rng r{0x16cab39u};
    std::array<Band, partials> left, right;
    std::array<double, partials> phaseL{}, phaseR{}, stepL{}, stepR{}, level{};
    Band passL{620., 1.}, passR{620., 1.}, silkL{2400., 1.}, silkR{2700., 1.};
    double age = 0., attack = .05, decay = .3, stagger = 0., whoosh = 0., centre = .07;
    int used = 3, count = 0;
    bool active = false;
    void start(uint32_t seed, double root, bool finish) {
        r = Rng{seed};
        const double ratio[partials] = {1., 1.5, 2., 3., 4.5};
        used = finish ? 5 : 3;
        attack = finish ? .24 : .035;
        decay = finish ? .95 : .24;
        stagger = finish ? .085 : .022;
        whoosh = finish ? .19 : .22;
        centre = finish ? .2 : .075;
        for (int k = 0; k < partials; ++k) {
            const size_t i = size_t(k);
            const double f = root * ratio[i];
            left[i].retune(f * .998, 22.);
            right[i].retune(f * 1.002, 22.);
            left[i].clear();
            right[i].clear();
            phaseL[i] = 0.;
            phaseR[i] = .4 * k;
            stepL[i] = kTau * kDt * f * .9992;
            stepR[i] = kTau * kDt * f * 1.0008;
            level[i] = (finish ? .092 : .112) / (1. + .55 * k);
        }
        for (Band* b : {&passL, &passR, &silkL, &silkR})
            b->clear();
        age = 0.;
        count = 0;
        active = true;
    }
    Stereo tick() {
        Stereo sum;
        const double x = r.noise(), y = r.noise();
        for (int k = 0; k < used; ++k) {
            const size_t i = size_t(k);
            const double t = age - stagger * k;
            if (t <= 0.)
                continue;
            const double e = level[i] * fade(t, 0., attack) * std::exp(-t / decay);
            phaseL[i] += stepL[i];
            phaseR[i] += stepR[i];
            if (phaseL[i] > kTau)
                phaseL[i] -= kTau;
            if (phaseR[i] > kTau)
                phaseR[i] -= kTau;
            const double tilt = (k & 1) ? .22 : -.22;
            sum.l += e * (1. - tilt) * (.72 * std::sin(phaseL[i]) + .85 * left[i](x));
            sum.r += e * (1. + tilt) * (.72 * std::sin(phaseR[i]) + .85 * right[i](y));
        }
        const double q = (age - centre) / centre;
        if (q < 6.) {
            if ((count & 31) == 0) {
                const double f = 1. - .24 * q / std::sqrt(1. + q * q);
                passL.retune(590. * f, 1.);
                passR.retune(640. * f, 1.);
                silkL.retune(2350. * f, .9);
                silkR.retune(2620. * f, .9);
            }
            const double e = whoosh * std::pow(1. + 2. * q * q, -1.1) * fade(age, 0., centre * .8) * fade(q, 6., 3.);
            const double wl = e * (.6 * passL(x) + .36 * silkL(x)), wr = e * (.6 * passR(y) + .36 * silkR(y));
            sum.l += wl + .12 * wr;
            sum.r += wr + .12 * wl;
        }
        age += kDt;
        ++count;
        if (age > decay * 7.5 + stagger * used)
            active = false;
        return sum;
    }
};

// Jacket and trousers on the rider ahead. Most useful when the board is quiet.
struct Cloth {
    Rng r{0x1076d33u};
    Drift drag{r, 5.2}, flap{r, 23.}, grain{r, 67.};
    Band sleeve{310., 1.2}, weave{980., 1.1}, nap{2450., 1.1};
    Ears ears;
    Glide amount;
    double velocity = 0.;
    Stereo tick() {
        const double a = drag.tick(r, velocity), b = flap.tick(r, velocity), c = grain.tick(r, velocity), x = r.noise();
        const double e = std::max(0., .25 + .55 * a + .75 * b + .4 * c);
        return ears.place((.5 * sleeve(x) + .5 * weave(x) + .3 * nap(x)) * e * amount.tick(), .1 * a);
    }
};

// Sparse feed-forward returns from the slope and trees. No reverb tail.
struct Space {
    static constexpr unsigned mask = 32767u;
    std::array<float, 32768> left{}, right{};
    unsigned pos = 0;
    One bankL, bankR, treeL, treeR, farL, farR;
    Glide close, cave; // cave: in a tunnel of ice, where everything comes back
    const double gBank = pole(1570.), gTree = pole(2600.), gFar = pole(950.);
    static double tap(const std::array<float, 32768>& d, unsigned p, double secs) {
        return double(d[(p - unsigned(secs * kRate)) & mask]);
    }
    Stereo tick(Stereo x) {
        left[pos & mask] = float(x.l);
        right[pos & mask] = float(x.r);
        const unsigned p = pos++;
        const double near = close.tick(), in = cave.tick();
        Stereo y;
        y.l = bankL.low(tap(right, p, .00671) + .51 * tap(left, p, .01114), gBank) * .17 * near;
        y.r = bankR.low(tap(left, p, .00591) + .47 * tap(right, p, .01271), gBank) * .17 * near;
        y.l += treeL.low(tap(left, p, .032) + .76 * tap(right, p, .0491) + .49 * tap(left, p, .118), gTree) * .075;
        y.r += treeR.low(tap(right, p, .037) + .72 * tap(left, p, .0563) + .51 * tap(right, p, .1361), gTree) * .075;
        y.l += farL.low(tap(left, p, .221) + .8 * tap(right, p, .437), gFar) * .06;
        y.r += farR.low(tap(right, p, .247) + .8 * tap(left, p, .561), gFar) * .06;
        if (in > .001) {
            y.l += (tap(right, p, .0213) + .8 * tap(left, p, .0437) + .62 * tap(right, p, .0791) + .45 * tap(left, p, .1307) + .3 * tap(right, p, .1933)) * .20 * in;
            y.r += (tap(left, p, .0241) + .8 * tap(right, p, .0479) + .62 * tap(left, p, .0853) + .45 * tap(right, p, .1409) + .3 * tap(left, p, .2087)) * .20 * in;
        }
        return y;
    }
};

// ------------------------------------------------- crowd, rival and signals

// People at the finish: a bed of talking, shouting voices with whoops, claps and cowbells.
// Voices are a buzzy source through two moving formants, one syllable after another.
struct Crowd {
    struct Voice {
        Svf one, two;
        double phase = 0., hz = 180., step = 0., syl = 0., rate = 4., amp = 0., next = 0., bend = 0.;
        double l = .7, r = .7;
    };
    struct Whoop {
        Svf form;
        double age = 0., span = 0., phase = 0., from = 0., to = 0., l = 0., r = 0.;
        bool active = false;
    };
    struct Clap {
        Svf body;
        double age = 0., decay = .006, l = 0., r = 0.;
        bool active = false;
    };
    struct Bell {
        double age = 0., p = 0., q = 0., sp = 0., sq = 0., l = 0., r = 0.;
        int more = 0;
        bool active = false;
    };
    Rng r{0x2f6b91d3u};
    std::array<Voice, 14> voices;
    std::array<Whoop, 4> whoops;
    std::array<Clap, 10> claps;
    std::array<Bell, 3> bells;
    Drift swell{r, .37}, ripple{r, 1.1};
    Glide gain, side;
    double excite = 0.;

    Crowd() {
        for (size_t i = 0; i < voices.size(); ++i) {
            Voice& v = voices[i];
            const double where = -.8 + 1.6 * double((i * 5) % voices.size()) / double(voices.size() - 1);
            const Stereo p = pan(1., where);
            v.l = p.l;
            v.r = p.r;
            v.syl = r.next();
            v.phase = r.next();
            speak(v);
        }
    }
    void speak(Voice& v) {
        // Open vowels as the crowd gets louder.
        static constexpr double vowels[6][2] = {{730., 1090.}, {570., 840.},  {660., 1720.},
                                                {440., 1020.}, {640., 1190.}, {530., 1840.}};
        const double(&f)[2] = vowels[r.next() < .5 * excite ? 0 : r.bits() % 6u];
        const double size = r.range(.88, 1.2);
        v.rate = r.range(3.1, 5.9);
        v.hz = r.logrange(115., 310.) * (1. + .45 * excite);
        v.bend = r.range(-.14, .14);
        v.next = r.next() < .16 * (1. - excite) ? .12 : r.range(.45, 1.);
        v.one.tune(f[0] * size, 4.5);
        v.two.tune(f[1] * size, 6.);
    }
    void control(double level, double pan_, double loud) {
        gain.target = loud;
        side.target = .7 * pan_;
        excite = bound(level, 0., 1.);
        for (Voice& v : voices) {
            v.syl += v.rate * (1. + .25 * excite) * kStep;
            if (v.syl >= 1.) {
                v.syl -= 1.;
                v.amp = v.next;
                speak(v);
            }
            v.step = v.hz * (1. + v.bend * (v.syl - .5)) * kDt;
        }
        if (loud < 1e-5)
            return;
        if (r.next() < kStep * (.8 + 7. * excite))
            for (Whoop& w : whoops)
                if (!w.active) {
                    const Stereo p = pan(r.range(.35, 1.), r.range(-.85, .85));
                    w = Whoop{};
                    w.span = r.range(.35, .85);
                    w.from = r.range(320., 520.);
                    w.to = w.from * r.range(1.35, 2.);
                    w.form.tune(r.range(850., 1350.), 2.2);
                    w.l = p.l;
                    w.r = p.r;
                    w.active = true;
                    break;
                }
        if (r.next() < kStep * (9. + 45. * excite))
            for (Clap& c : claps)
                if (!c.active) {
                    const Stereo p = pan(r.range(.3, 1.), r.range(-.9, .9));
                    c.age = 0.;
                    c.decay = r.range(.004, .011);
                    c.body.clear();
                    c.body.tune(r.logrange(900., 2600.), 1.6);
                    c.l = p.l;
                    c.r = p.r;
                    c.active = true;
                    break;
                }
        if (r.next() < kStep * (.45 + 1.2 * excite))
            for (Bell& b : bells)
                if (!b.active) {
                    const Stereo p = pan(r.range(.4, 1.), r.range(-.8, .8));
                    const double f = r.range(520., 720.);
                    b.sp = f * kDt;
                    b.sq = f * 1.504 * kDt;
                    b.p = b.q = b.age = 0.;
                    b.more = 1 + int(5. * r.next());
                    b.l = p.l;
                    b.r = p.r;
                    b.active = true;
                    break;
                }
    }
    Stereo tick() {
        const double g = gain.tick(), p = side.tick();
        if (gain.target < 1e-5 && g < 1e-5)
            return {};
        const double wave = 1. + .22 * swell.tick(r) + .12 * ripple.tick(r);
        Stereo sum;
        for (Voice& v : voices) {
            v.phase += v.step;
            if (v.phase >= 1.)
                v.phase -= 1.;
            const double buzz = 2. * v.phase - 1. + .7 * r.bipolar();
            // Raised cosine without the call: each syllable swells and falls away.
            const double u = v.syl * (1. - v.syl) * 4.;
            const double x = (v.one.band(buzz) + .65 * v.two.band(buzz)) * (.12 + v.amp * u * u);
            sum.l += x * v.l * .2;
            sum.r += x * v.r * .2;
        }
        for (Whoop& w : whoops) {
            if (!w.active)
                continue;
            const double u = w.age / w.span;
            w.age += kDt;
            if (u >= 1.) {
                w.active = false;
                continue;
            }
            w.phase += mix(w.from, w.to, ease(u * 2.2) - .35 * ease(u * 2. - 1.)) * kDt;
            if (w.phase >= 1.)
                w.phase -= 1.;
            const double x = w.form.band(2. * w.phase - 1. + .25 * r.bipolar()) * fade(u, 0., .18) * fade(u, 1., .6);
            sum.l += x * w.l * .24;
            sum.r += x * w.r * .24;
        }
        for (Clap& c : claps) {
            if (!c.active)
                continue;
            const double x = c.body.band(r.bipolar()) * fade(c.age, 0., .0008) * std::exp(-c.age / c.decay);
            c.age += kDt;
            if (c.age > c.decay * 8.)
                c.active = false;
            sum.l += x * c.l * .22;
            sum.r += x * c.r * .22;
        }
        for (Bell& b : bells) {
            if (!b.active)
                continue;
            b.p += b.sp;
            b.q += b.sq;
            b.p -= std::floor(b.p);
            b.q -= std::floor(b.q);
            // The next clank starts from where this one has decayed to.
            const double x = std::tanh(1.8 * (std::sin(kTau * b.p) + .7 * std::sin(kTau * b.q))) *
                             fade(b.age, 0., .0025) * fade(b.age, .17, .12) * std::exp(-b.age / .055);
            b.age += kDt;
            if (b.age >= .17) {
                b.age = 0.;
                if (--b.more <= 0)
                    b.active = false;
            }
            sum.l += x * b.l * .045;
            sum.r += x * b.r * .045;
        }
        const double k = g * wave;
        return {sum.l * k * std::sqrt(1. - p), sum.r * k * std::sqrt(1. + p)};
    }
};

// Another board nearby: the hiss and scrape, heard through cold air.
struct Rival {
    Rng r{0x63a0c4e9u};
    Drift rough{r, 11.}, chatter{r, 43.};
    Band base{390., .8}, snow{1150., 1.}, edge{2250., 1.5};
    One dull;
    Ears ears;
    Glide hiss, scrape, side;
    const double gDull = pole(2400.);
    void control(double level, double pan_, double cut) {
        hiss.target = level;
        scrape.target = level * cut;
        side.target = .9 * pan_;
    }
    Stereo tick() {
        const double h = hiss.tick(), s = scrape.tick(), p = side.tick();
        if (hiss.target < 1e-5 && h < 1e-5)
            return {};
        const double a = rough.tick(r), b = chatter.tick(r), x = r.noise(), z = r.noise();
        const double y = (.6 * base(x) + .42 * snow(x)) * h * (1. + .3 * a) +
                         (.7 * edge(z) + .3 * snow(z)) * s * bound(1. + .5 * a + .5 * b, .1, 2.);
        return ears.place(dull.low(y, gDull), p) * .028;
    }
};

// Start beeps and medal bells.
struct Signals {
    struct Note {
        double wait = 0., age = 0., phase = 0., step = 0., hold = 0., decay = .1, gain = 0.;
        bool bell = false, active = false;
    };
    std::array<Note, 10> notes{};
    void add(double wait, double hz, double hold, double decay, double gain, bool bell) {
        Note* n = &notes[0];
        for (Note& v : notes) {
            if (!v.active) {
                n = &v;
                break;
            }
            if (v.age > n->age)
                n = &v;
        }
        *n = Note{wait, 0., 0., hz * kDt, hold, decay, gain, bell, true};
    }
    Stereo tick() {
        double sum = 0.;
        for (Note& n : notes) {
            if (!n.active)
                continue;
            if (n.wait > 0.) {
                n.wait -= kDt;
                continue;
            }
            const double t = n.age;
            n.age += kDt;
            n.phase += n.step;
            n.phase -= std::floor(n.phase);
            const double w = kTau * n.phase;
            double y, e;
            if (n.bell) {
                const double fall = std::exp(-t / n.decay);
                y = std::sin(w) + .3 * fall * std::sin(2. * w) + .14 * fall * fall * std::sin(3. * w);
                e = fade(t, 0., .006) * fall * fade(t, n.decay * 5., n.decay * 3.);
                if (t >= n.decay * 5.)
                    n.active = false;
            } else {
                y = std::sin(w) + .16 * std::sin(2. * w) + .06 * std::sin(3. * w);
                e = fade(t, 0., .008) * fade(t, n.hold + n.decay, n.hold);
                if (t >= n.hold + n.decay)
                    n.active = false;
            }
            sum += y * e * n.gain;
        }
        return {sum, sum};
    }
};

struct Master {
    Svf hpL, hpR;
    One warmL, warmR, sides, tiltL, tiltR;
    double power = 0., peak = 0.;
    const double gWarm = pole(13800.), gSide = pole(96.), gTilt = pole(1560.);
    const double attack = 1. - std::exp(-1. / (.0005 * kRate)), release = 1. - 1. / (.14 * kRate);
    Master() {
        hpL.tune(34., .72);
        hpR.tune(34., .72);
    }
    static double knee(double x) { // linear to 0.56, never beyond 0.84
        const double a = std::fabs(x);
        return a <= .56 ? x : std::copysign(.56 + .28 * std::tanh((a - .56) / .28), x);
    }
    Stereo tick(Stereo x) {
        const double mid = .5 * (x.l + x.r), side = sides.high(.5 * (x.l - x.r), gSide);
        double l = warmL.low(hpL.high(mid + side), gWarm), r = warmR.low(hpR.high(mid - side), gWarm);
        l += .11 * tiltL.high(l, gTilt);
        r += .11 * tiltR.high(r, gTilt);
        const double e = .5 * (l * l + r * r);
        power += (e - power) * (e > power ? .000537 : .000096);
        const double g = 1.12 * std::pow(1. + power / .02, -.25);
        l *= g;
        r *= g;
        const double top = std::max(std::fabs(l), std::fabs(r));
        if (top > peak)
            peak += (top - peak) * attack;
        else
            peak *= release;
        const double limit = peak > .56 ? .56 / peak : 1.;
        return {knee(l * limit), knee(r * limit)};
    }
};

// ------------------------------------------------------- life on the mountain

// A chairlift's hum and clatter, choughs and ravens, and something with an engine a long way off.
struct Ambience {
    struct Call {
        double wait = 0., age = 0., span = 0., phase = 0., from = 0., to = 0., gain = 0.;
        bool raven = false, active = false;
    };
    Rng r{0x44d1a8f7u};
    Drift sway{r, .21}, gust{r, .9};
    Band drone{180., 1.3}, rumble{85., 1.1}, wash{420., .8};
    Svf throat;
    std::array<Resonator, 3> wheel;
    std::array<Call, 5> calls;
    One air;
    Glide lift, liftSide, birds, birdSide, machine, machineSide;
    double hum = 0., hum2 = 0., engine = 0., blade = 0., clack = .4, amp = 0.;
    int left = 0;
    const double gAir = pole(1400.);
    Ambience() {
        wheel[0].set(612., .018);
        wheel[1].set(940., .012);
        wheel[2].set(1730., .007);
        throat.tune(1150., 2.2);
    }
    void control(double l, double lp, double b, double bp, double m, double mp) {
        lift.target = l;
        liftSide.target = .85 * lp;
        birds.target = b;
        birdSide.target = .85 * bp;
        machine.target = m;
        machineSide.target = .85 * mp;
        // Calls come in twos and threes.
        if (b > 1e-4 && r.next() < kStep * .22) {
            const bool raven = r.next() < .3;
            const int n = 1 + int(r.next() * (raven ? 2.5 : 3.5));
            double wait = 0.;
            const double f = raven ? r.range(430., 560.) : r.range(2100., 2900.);
            for (int i = 0; i < n; ++i)
                for (Call& c : calls)
                    if (!c.active) {
                        c = Call{};
                        c.raven = raven;
                        c.wait = wait;
                        c.span = raven ? r.range(.17, .27) : r.range(.09, .19);
                        c.from = f * r.range(.94, 1.06);
                        c.to = raven ? c.from * .82 : c.from * r.range(1.18, 1.5);
                        c.gain = r.range(.6, 1.);
                        c.active = true;
                        wait += c.span + r.range(.06, .3);
                        break;
                    }
        }
    }
    bool sounding() const {
        for (const Glide* g : {&lift, &birds, &machine})
            if (g->target > 1e-5 || g->y > 1e-5)
                return true;
        return false;
    }
    Stereo tick() {
        const double l = lift.tick(), lp = liftSide.tick(), b = birds.tick(), bp = birdSide.tick();
        const double m = machine.tick(), mp = machineSide.tick();
        const double u = sway.tick(r), w = gust.tick(r);
        Stereo sum;
        if (l > 1e-5) {
            hum += 98.6 * kDt;
            hum -= std::floor(hum);
            hum2 += 147.3 * kDt;
            hum2 -= std::floor(hum2);
            // Each tower: a run of sheave wheels knocking, then quiet.
            double hit = 0.;
            if ((clack -= kDt) <= 0.) {
                if (left <= 0)
                    left = 4 + int(r.next() * 5.), amp = r.range(.5, 1.);
                hit = amp * r.range(.6, 1.) * (r.next() < .5 ? 1. : -1.);
                clack = --left > 0 ? r.range(.075, .12) : r.range(.7, 2.1);
            }
            const double motor = .5 * std::sin(kTau * hum) + .28 * std::sin(kTau * hum2) +
                                 .16 * std::sin(2. * kTau * hum) + .22 * drone(r.noise());
            const double knock = wheel[0](hit) + .7 * wheel[1](hit) + .4 * wheel[2](hit);
            sum += pan((motor * .016 * (1. + .2 * u) + knock * .022) * l, lp);
        }
        {
            double chirp = 0.;
            for (Call& c : calls) {
                if (!c.active)
                    continue;
                if (c.wait > 0.) {
                    c.wait -= kDt;
                    continue;
                }
                const double q = c.age / c.span;
                c.age += kDt;
                if (q >= 1.) {
                    c.active = false;
                    continue;
                }
                const double e = fade(q, 0., .14) * fade(q, 1., .55) * c.gain;
                c.phase += mix(c.from, c.to, ease(q * 1.4)) * (1. + (c.raven ? .02 : .035) * std::sin(kTau * 31. * c.age)) * kDt;
                c.phase -= std::floor(c.phase);
                if (c.raven) // a rough croak
                    chirp += throat.band((2. * c.phase - 1. + .5 * r.bipolar()) *
                                         (.6 + .4 * std::sin(kTau * 68. * c.age))) * e * .06;
                else
                    chirp += (std::sin(kTau * c.phase) + .25 * std::sin(2. * kTau * c.phase)) * e * .03;
            }
            sum += pan(air.low(chirp, gAir * 3.) * b, bp);
        }
        if (m > 1e-5) {
            engine += (43. + 1.5 * u) * kDt;
            engine -= std::floor(engine);
            blade += (10.8 + .25 * w) * kDt;
            blade -= std::floor(blade);
            const double beat = .5 + .5 * std::cos(kTau * blade);
            const double x = .45 * std::sin(kTau * engine) + .2 * std::sin(2. * kTau * engine) +
                             .55 * rumble(r.noise()) + .18 * wash(r.noise());
            sum += pan(x * (.3 + .7 * beat * beat * beat) * (1. + .25 * u) * m * .04, mp);
        }
        return sum;
    }
};

// A camera drone close by: a soft buzz from three detuned narrow pulses, with harmonics up to about 2 kHz. Each pulse is
// one period of a band-limited wave read from a table, so a voice costs one lookup.
struct Drone {
    static constexpr int kTable = 1024;
    std::array<double, kTable> wave{};
    std::array<double, 3> phase{0., .37, .71}, detune{.994, 1., 1.006};
    double wobble = 0., f0 = 192.;
    Glide gain, side;
    Drone() {
        for (int n = 0; n < kTable; ++n) {
            double y = 0.;
            for (int k = 1; k <= 10; ++k) // a pulse a quarter of the period wide: harmonic k falls as sin(k pi/4) / k
                y += std::sin(k * kPi * .25) / k * std::cos(kTau * k * n / kTable);
            wave[(size_t)n] = y;
        }
        double peak = 0.;
        for (double y : wave)
            peak = std::max(peak, std::fabs(y));
        for (double& y : wave)
            y /= peak;
    }
    // level 0..1 is how near it is. speed is the rider's, m/s: the pitch rises a little with it.
    void control(double level, double pan_, double speed) {
        gain.target = level;
        side.target = .85 * pan_;
        f0 += (192. + 18. * std::min(1., speed / 25.) - f0) * lag(.5);
    }
    Stereo tick() {
        const double g = gain.tick(), p = side.tick();
        if (gain.target < 1e-5 && g < 1e-5)
            return {};
        wobble += 6.5 * kDt;
        wobble -= std::floor(wobble);
        double y = 0.;
        for (int i = 0; i < 3; ++i) {
            phase[(size_t)i] += f0 * detune[(size_t)i] * kDt;
            phase[(size_t)i] -= std::floor(phase[(size_t)i]);
            const double at = phase[(size_t)i] * kTable, fr = at - std::floor(at);
            const int j = int(at);
            y += mix(wave[(size_t)(j & (kTable - 1))], wave[(size_t)((j + 1) & (kTable - 1))], fr);
        }
        // a small fast wobble, as the rotors' speed comes and goes
        y *= (1. + .2 * std::sin(kTau * wobble)) * (1. / 3.);
        return pan(y * g * kDroneGain, p);
    }
    static constexpr double kDroneGain = .018;
};

// A two-stroke snowmobile a long way off: a rasp at every firing, the firing rate 60 to 110 Hz as it is run harder.
struct TwoStroke {
    Rng r{0x2b7e1516u};
    Band exhaust{1100., 1.6}, crank{420., 1.2};
    Glide gain, side;
    double phase = 0.;
    void control(double level, double pan_) {
        gain.target = level;
        side.target = .85 * pan_;
    }
    Stereo tick() {
        const double g = gain.tick(), p = side.tick();
        if (gain.target < 1e-5 && g < 1e-5)
            return {};
        // Louder is harder run, and the firing comes faster with it.
        phase += (60. + 50. * std::min(1., g)) * kDt;
        phase -= std::floor(phase);
        const double x = r.noise(), burst = std::exp(-14. * phase);
        const double y = (1.2 * exhaust(x) + .5 * crank(x)) * burst;
        return pan(y * g * .05, p);
    }
};

// ------------------------------------------------------------- the one-shot kit

// Every other cue is built from a handful of these: a swept tone or a swept band of noise with a soft start and a
// fading tail. Nothing starts or stops abruptly, so nothing clicks.
struct Kit {
    struct Voice {
        Rng r{1u};
        Band band;
        double wait = 0., age = 0., attack = .002, decay = .05, sweep = .1, f0 = 440., f1 = 440., phase = 0.;
        double step = 0., l = 0., ri = 0., q = 1.;
        int n = 0;
        bool noise = false, ui = false, active = false;
    };
    std::array<Voice, 64> voices{};
    Rng r{0x70a1f00du};

    void add(bool noise, double wait, double f0, double f1, double attack, double decay, double gain, double side,
             double q = 1.2, bool ui = false) {
        Voice* v = &voices[0];
        for (Voice& c : voices) {
            if (!c.active) {
                v = &c;
                break;
            }
            if (c.age > v->age)
                v = &c;
        }
        const Stereo p = pan(gain, side);
        v->r = Rng{r.bits()};
        v->band.clear();
        v->wait = wait;
        v->age = v->phase = 0.;
        v->n = 0;
        v->attack = std::max(.0012, attack);
        v->decay = decay;
        v->sweep = v->attack + decay * 3.;
        v->f0 = f0;
        v->f1 = f1;
        v->q = q;
        v->l = p.l;
        v->ri = p.r;
        v->noise = noise;
        v->ui = ui;
        v->active = true;
    }
    void tone(double wait, double hz, double decay, double gain, double side = 0., double attack = .003, bool ui = false) {
        add(false, wait, hz, hz, attack, decay, gain, side, 1., ui);
    }
    void hiss(double wait, double hz, double decay, double gain, double side = 0., double q = 1.2, double attack = .002) {
        add(true, wait, hz, hz, attack, decay, gain, side, q);
    }
    void tick(Stereo& world, Stereo& ui) {
        for (Voice& v : voices) {
            if (!v.active)
                continue;
            if (v.wait > 0.) {
                v.wait -= kDt;
                continue;
            }
            const double t = v.age, end = v.attack + v.decay * 6.;
            v.age += kDt;
            if (t >= end) {
                v.active = false;
                continue;
            }
            if ((v.n++ & 31) == 0) {
                const double hz = v.f0 * std::pow(v.f1 / v.f0, std::min(1., t / v.sweep));
                if (v.noise)
                    v.band.retune(hz, v.q);
                else
                    v.step = hz * kDt;
            }
            const double e = fade(t, 0., v.attack) * std::exp(-std::max(0., t - v.attack) / v.decay) *
                             fade(t, end, v.attack + v.decay * 4.);
            double y;
            if (v.noise)
                y = v.band(v.r.noise());
            else {
                v.phase += v.step;
                v.phase -= std::floor(v.phase);
                y = std::sin(kTau * v.phase) + .18 * std::sin(2. * kTau * v.phase);
            }
            Stereo& out = v.ui ? ui : world;
            out.l += y * e * v.l;
            out.r += y * e * v.ri;
        }
    }
};

// The piste basher: a slow diesel and the clank of its tracks. Nothing in it goes round like a rotor.
struct Diesel {
    Rng r{0x6d35e1u};
    Drift revs{r, .6}, lump{r, 7.};
    Band knock{210., 1.4}, grumble{95., 1.2}, plate{1250., 3.};
    Glide gain, side;
    double phase = 0., clank = 0., ring = 0.;
    void control(double level, double pan_) {
        gain.target = level;
        side.target = .85 * pan_;
    }
    Stereo tick() {
        const double g = gain.tick(), p = side.tick();
        if (gain.target < 1e-5 && g < 1e-5)
            return {};
        phase += (31. + 2.5 * revs.tick(r)) * kDt;
        phase -= std::floor(phase);
        const double fire = std::max(0., std::sin(kTau * phase));
        const double f2 = fire * fire;
        if ((clank -= kDt) <= 0.) {
            clank = r.range(.085, .15);
            ring = r.range(.4, 1.);
        }
        ring *= .9985;
        const double x = r.noise();
        const double y = .5 * std::sin(kTau * phase) + .35 * std::sin(2. * kTau * phase) +
                         .2 * std::sin(3. * kTau * phase) + (.75 * knock(x) + .5 * grumble(x)) * f2 * f2 +
                         .16 * plate(x) * ring;
        return pan(y * (1. + .2 * lump.tick(r)) * g * .05, p);
    }
};

// ---------------------------------------------------------- shared control

// A volume that glides, and is exactly 1 for as long as nobody turns it.
struct Fader {
    double y, target;
    explicit Fader(double v = 1.) : y(v), target(v) {}
    double tick() {
        if (y != target) {
            y += (target - y) * .0025;
            if (std::fabs(target - y) < 1e-5)
                y = target;
        }
        return y;
    }
};

enum class Cue : uint8_t {
    landing, hit, gate, finish, cheer, beep, chime,
    trick, near_, miss, bump, passed, tree, goal, snowman, back, grab, ui, bang, whistle, item
};
struct Message {
    Cue cue = Cue::gate;
    float amount = 0.f, side = 0.f;
};

struct Controls {
    std::atomic<float> loose{0.f}, ice{0.f}, speed{0.f}, turn{0.f}, brake{0.f}, height{0.f};
    std::atomic<float> cavern{0.f}; // in a tunnel
    std::atomic<float> crowd{0.f}, crowdPan{0.f}, rival{0.f}, rivalPan{0.f}, rivalCut{0.f};
    std::atomic<float> wet{0.f}, spin{0.f}, gust{0.f}, hush{0.f}, groomer{0.f}, groomerPan{0.f};
    std::atomic<float> turbo{0.f}; // alight or not
    std::atomic<float> focus{0.f}; // how far into Focus, 0 to 1
    std::atomic<int> knock{1}; // timber, for a caller that never says
    std::atomic<bool> airborne{false}, muted{false}, closing{false}, silent{false};
    std::atomic<int> mode{0}, rail{0}; // rail: 0 none, 1 steel, 2 wood or a deck, 3 a big pipe
    std::atomic<float> volMaster{1.f}, volEffects{1.f}, volMusic{.6f}, volCrowd{1.f};
    std::atomic<float> lift{0.f}, liftPan{0.f}, birds{0.f}, birdPan{0.f}, machine{0.f}, machinePan{0.f};
    std::atomic<float> drone{0.f}, dronePan{0.f}, snowmobile{0.f}, snowmobilePan{0.f};
    std::atomic<SnowMusic*> music{nullptr};
    std::atomic<SnowVoice*> voice{nullptr};
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free,
                  "lock-free atomics required");

    static constexpr uint32_t capacity = 128;
    std::array<Message, capacity> ring{};
    std::atomic<uint32_t> written{0}, consumed{0};
    void push(Cue cue, float amount, float side = 0.f) {
        const uint32_t w = written.load(std::memory_order_relaxed);
        if (w - consumed.load(std::memory_order_acquire) >= capacity)
            return;
        ring[w % capacity] = Message{cue, amount, side};
        written.store(w + 1, std::memory_order_release);
    }
    bool pop(Message& m) {
        const uint32_t c = consumed.load(std::memory_order_relaxed);
        if (c == written.load(std::memory_order_acquire))
            return false;
        m = ring[c % capacity];
        consumed.store(c + 1, std::memory_order_release);
        return true;
    }
    // Only while no renderer is running.
    void discard() { consumed.store(written.load(std::memory_order_relaxed), std::memory_order_relaxed); }
};

class Engine {
  public:
    Controls controls;

    void render(float* left, float* right, int stride, int frames) {
        for (int i = 0; i < frames; ++i) {
            if (clock == 0)
                control();
            if (++clock == kBlock)
                clock = 0;
            const Stereo y = sample();
            left[i * stride] = std::isfinite(y.l) ? float(y.l) : 0.f;
            right[i * stride] = std::isfinite(y.r) ? float(y.r) : 0.f;
        }
        controls.silent.store(output <= 0., std::memory_order_release);
    }

  private:
    Rng r{0xec5ab7f2u};
    Wind wind;
    Board board;
    Spray spray;
    Rail rail;
    Turbo turbo;
    Slow slow;
    double onRail = 0.;
    int railWas = 0;
    Cloth cloth;
    Grains grains;
    std::array<Cloud, 12> clouds{};
    std::array<Clump, 4> clumps{};
    std::array<Landing, 3> landings{};
    std::array<Strike, 2> strikes{};
    std::array<Bloom, 4> blooms{};
    Space space;
    Master master;
    Surface surface;
    Drift patch{r, .33};

    // Added voices keep their own noise, so the sounds above are untouched when these are idle.
    Crowd crowd;
    Rival rival;
    Signals signals;
    Ambience ambience;
    SnowMusic* music = nullptr;
    SnowVoice* speaker = nullptr;
    bool speaking = false;
    double under_ = 0.; // how far everything else has stood aside for him, 0..1
    Fader volMaster, volEffects, volCrowd, volMusic{.36};
    double finishAt = -10., duck = 1., limit = 0., voiceLimit = 1.;
    double liftL = 0., liftS = 0., birdL = 0., birdS = 0., machineL = 0., machineS = 0.;
    double crowdLevel = 0., crowdSide = 0., crowdSlow = 0., rivalLevel = 0., rivalSide = 0., rivalCut = 0.;
    double cheerAge = 10., cheerStrength = 0., cheerHeard = 0.;
    double live = 0., liveTo = 0., awake = 0., awakeTo = 0., now = 0.;
    double cheerAsked = -10., beepAsked = -10., chimeAsked = -10.;
    Kit kit;
    Diesel diesel;
    Drone droneSound;
    TwoStroke snowSound;
    double droneL = 0., droneS = 0., machL = 0., machS = 0.;
    // The bed stands aside for a cue: how far, and until when.
    Glide bedGain{1., 1.};
    double cueDepth = 1., cueUntil = -10.;
    double deepness = 0., hardness = 0., wetness = 0., gust = 0., hush = 0., spin = 0., airTime = 0.;
    double groomL = 0., groomS = 0.;
    Rng air{0x1d872b41u};
    Drift howlA{air, .43}, howlB{air, .71}, turnover{air, 2.3};
    Band howl1{390., 5.}, howl2{690., 7.}, whirl{600., 1.6};
    Glide gHowl, gWhirl, snowed;
    One snowL, snowR;
    const double gSnow = pole(1500.);
    int beepWas = -1, chimeWas = 0;

    int clock = 0, gateIndex = 0;
    double loose = 0., ice = 0., speedA = 0., speedB = 0., turn = 0., brake = 0., heightA = 0., heightB = 0.;
    double torqueSlow = 0., aloft = 0., impact = 0., stun = 0., lip = 0., groundTime = 0.;
    double airBus = 0., contactBus = 0., eventBus = 0.;
    bool wasAirborne = false, grounded = true, outputOn = true;
    double contact = 0., output = 0., wake = 0.;
    Glide airGain, contactGain, eventGain, muffle;
    One softL, softR;
    const double contactRise = 1. - std::exp(-kDt / .042), contactFall = 1. - std::exp(-kDt / .006);
    const double gSoft = pole(1250.);

    template <class T, size_t N> static T& voice(std::array<T, N>& pool) {
        T* oldest = &pool[0];
        for (T& v : pool) {
            if (!v.active)
                return v;
            if (v.age > oldest->age)
                oldest = &v;
        }
        return *oldest;
    }
    void cloud(double wait, double span, double number, double strength, double lo, double hi, double from, double to,
               double spread, double hard) {
        Cloud& c = voice(clouds);
        c.wait = wait;
        c.age = 0.;
        c.span = span;
        c.density = 2.1 * number / span;
        c.strength = strength;
        c.lo = lo;
        c.hi = hi;
        c.from = from;
        c.to = to;
        c.spread = spread;
        c.hard = hard;
        c.active = true;
    }
    static int after(double secs) { return int(secs * kRate); }

    void land(double s) {
        const double side = .22 * turn;
        voice(landings).start(r, s, side);
        impact = std::max(impact, s);
        const double g = .2 + .8 * s;
        // Dense settling, then a wider and finer fall of powder.
        cloud(0., .2 + .08 * s, 40. + 95. * s, .05 * g, 261., 1430., side - .2, side + .2, .34, .38);
        cloud(.05, .34 + .36 * s, 60. + 270. * s, .15 * g, 834., 10700., .2, -.2, .9, .75);
        if (s > .25)
            cloud(.17, .45 + .45 * s, 95. * s, .1 * g, 1700., 11800., -.3, .42, .68, .85);
        // Bindings and boots catch up as the knees fold.
        grains.add(.05 * g, .16, 122., .024, .2, after(.012));
        grains.add(.06 * g, .2, 183., .02, .42, after(.052));
        grains.add(.045 * g, -.13, 364., .011, .5, after(.071));
        grains.add(.045 * g, -.24, 228., .026, .6, after(.127));
    }
    void takeoff() {
        const double g = bound(surface.velocity, .2, 1.4);
        lip = .55;
        // The tail snaps off the snow.
        kit.hiss(0., 2100., .02, .22 * std::min(1., g), .05, 1.4);
        kit.add(false, 0., 190., 80., .002, .06, .24 * std::min(1., g), 0.);
        grains.add(.06 * g, .07, 223., .017, .45);
        grains.add(.04 * g, -.12, 417., .012, .6, after(.021));
        cloud(0., .24, 34., .055 * g, 420., 5200., -.1, .1, .45, .65);
        cloud(.05, .38, 40., .045 * g, 1500., 11000., .1, -.1, .75, .8);
    }
    void strike() {
        voice(strikes).start(r.bits());
        voice(landings).start(r, .42, .05);
        stun = 1.;
        cloud(.012, .16, 34., .11, 480., 3900., .05, .2, .4, .95);
        cloud(.2, 1.15, 210., .085, 700., 9200., -.25, .3, .85, .6);
        cloud(.28, .8, 16., .1, 130., 420., -.2, .25, .55, .15);
    }
    void clump(const Surface& s) {
        const double torque = std::fabs(s.turn);
        const double g = r.range(.5, 1.25) * (.4 + .6 * torque + .35 * s.brake) * std::min(1.2, s.velocity);
        const double side = .45 * s.turn + .2 * r.bipolar();
        voice(clumps).start(r.bits(), r.range(.11, .27), .085 * g, side, bound(s.velocity, .45, 1.5));
        const int pieces = 1 + int(3.4 * r.next());
        for (int i = 0; i < pieces; ++i)
            grains.add(.075 * g * r.range(.35, 1.), -.5 * s.turn + .4 * r.bipolar(), r.logrange(190., 760.),
                       r.range(.006, .013), .3, after(r.range(.05, .3)));
    }

    void under(double depth, double secs) {
        cueDepth = now < cueUntil ? std::min(cueDepth, depth) : depth;
        cueUntil = std::max(cueUntil, now + secs);
    }
    // What ran into what. The numbers match the KNOCK_ list in Sim.h.
    void knock(int what) {
        const double side = .5 * air.bipolar();
        switch (what) {
        case 1: // timber
            strike();
            return;
        case 2: // rock or a wall: a dry clack and the weight behind it
            kit.tone(0., 1870., .014, .34, side);
            kit.tone(0., 2960., .009, .22, side);
            kit.hiss(0., 4200., .006, .3, side);
            kit.add(false, .004, 120., 70., .003, .09, .5, 0.);
            kit.hiss(.02, 900., .05, .2, -side);
            stun = std::max(stun, .45);
            break;
        case 3: // netting: it rattles along its poles and gives
            for (int i = 0; i < 14; ++i)
                kit.hiss(.024 * i + air.range(0., .018), air.logrange(700., 3200.), .016,
                         .42 * (1. - i / 18.), air.range(-.7, .7), 3.);
            kit.add(false, 0., 190., 120., .012, .14, .34, side);
            break;
        case 4: // clipped a rail
            kit.hiss(0., 3600., .008, .3, side);
            kit.tone(0., 830., .13, .2, side);
            kit.tone(0., 1915., .1, .15, side);
            kit.tone(0., 3070., .06, .09, side);
            kit.add(false, 0., 140., 90., .003, .07, .3, 0.);
            break;
        case 7: // a snowman: a soft heavy thump, and the lot coming apart
            kit.add(false, 0., 120., 48., .003, .16, .7, 0.);
            kit.add(true, 0., 1500., 240., .006, .26, .5, side, 1.0);
            kit.hiss(.04, 900., .12, .3, -side);
            kit.hiss(.12, 1700., .09, .16, side);
            break;
        case 5: // washed out: the edge lets go and the rider sits down
            kit.add(true, 0., 2600., 320., .03, .17, .42, side, 1.1);
            kit.add(false, .2, 110., 60., .006, .1, .42, 0.);
            kit.hiss(.2, 520., .09, .25, -side);
            break;
        case 6: // slalom pole: a plastic slap and the pole springing back
            kit.hiss(0., 2500., .016, .5, side, 1.);
            kit.add(false, 0., 470., 320., .002, .08, .3, side);
            kit.hiss(.11, 1700., .012, .22, side);
            kit.hiss(.19, 1500., .01, .12, side);
            break;
        default: // a body going into the snow
            voice(landings).start(r, .85, .0);
            kit.add(false, 0., 105., 55., .004, .12, .45, 0.);
            kit.hiss(.01, 420., .09, .34, side);
            kit.add(true, .08, 1500., 500., .03, .18, .18, -side, .9);
            stun = std::max(stun, .6);
            break;
        }
        under(.6, .25);
    }
    void steel() { // board onto a rail: a clank, not snow
        kit.hiss(0., 3300., .007, .28, .05);
        kit.tone(0., 640., .09, .2, .1);
        kit.tone(0., 1490., .07, .14, -.1);
        kit.tone(0., 2660., .045, .09);
        kit.add(false, 0., 160., 95., .002, .06, .3, 0.);
    }
    // The pick-ups' own noises. The numbers are Items.h's Cue list.
    void pickUp(int what, double g, double side) {
        auto note = [&](double wait, double f0, double f1, double decay, double gain) { kit.add(false, wait, f0, f1, .004, decay, gain * g, side); };
        auto rush = [&](double wait, double f0, double f1, double attack, double decay, double gain, double q) {
            kit.add(true, wait, f0, f1, attack, decay, gain * g, side, q);
        };
        switch (what) {
        case 0: // a parcel bursting: a pop, paper and a scatter of snow
            note(0., 340., 90., .06, .5);
            rush(0., 5200., 1400., .002, .09, .5, 1.);
            for (int i = 0; i < 6; ++i)
                rush(.03 * i + .02, air.logrange(2500., 6500.), 1800., .002, .018, .28, 2.5);
            rush(.02, 900., 300., .01, .14, .3, .8);
            break;
        case 1: // yours: the draw ticks round and lands on it
            for (int i = 0; i < 8; ++i)
                note(.07 * i, 620. + 90. * (i % 3), 620. + 90. * (i % 3), .02, .16);
            note(.6, 988., 988., .18, .24);
            note(.66, 1319., 1319., .25, .2);
            break;
        case 2: // a throw: an arm through the air
            rush(0., 500., 2600., .05, .06, .42, 1.6);
            break;
        case 3: // a snowball home: a wet thump
            note(0., 190., 70., .07, .55);
            rush(0., 1800., 260., .003, .13, .55, .9);
            break;
        case 4: // gum: a long squelch going down
            note(0., 420., 130., .16, .28);
            note(.02, 437., 122., .18, .2);
            rush(.05, 1500., 350., .04, .2, .28, 4.);
            note(.28, 150., 320., .05, .25);
            break;
        case 5: // oil poured out: three glugs
            for (int i = 0; i < 3; ++i)
                note(.11 * i, 150. + 25. * i, 330. + 40. * i, .045, .34);
            break;
        case 6: // and ridden over: the edge skating off, and a falling whistle
            rush(0., 3000., 800., .02, .22, .4, 2.);
            note(0., 1500., 420., .3, .2);
            break;
        case 7: // a howl, friendly: up, held and down, two voices a little apart
            note(0., 290., 620., .5, .3);
            note(0., 297., 606., .5, .18);
            note(.62, 610., 340., .34, .24);
            note(.62, 1215., 690., .25, .07);
            break;
        case 8: // a growl and a yap
            for (int i = 0; i < 7; ++i)
                note(.035 * i, 118. + 9. * (i % 2), 96., .03, .4);
            rush(0., 420., 260., .03, .16, .35, 1.4);
            note(.3, 380., 780., .045, .32);
            break;
        case 9: // candy: a jingle up the chord
            for (int i = 0; i < 6; ++i) {
                static constexpr double up[6] = {784., 988., 1175., 1568., 1976., 2349.};
                note(.055 * i, up[i], up[i], .12, .2);
            }
            rush(0., 1200., 5200., .12, .2, .22, 1.2);
            break;
        default: // over a chevron: a quick swoosh upwards
            rush(0., 600., 3400., .08, .14, .34, 1.3);
            note(0., 220., 660., .12, .18);
            break;
        }
    }
    // Menu sounds. They are heard paused and on the title, where the mountain is not.
    void menu(int what) {
        switch (what) {
        case 0: // move
            kit.add(false, 0., 1180., 1180., .002, .022, .09, 0., 1., true);
            break;
        case 1: // choose
            kit.add(false, 0., 784., 784., .003, .05, .11, 0., 1., true);
            kit.add(false, .06, 1175., 1175., .003, .09, .11, 0., 1., true);
            break;
        case 2: // back
            kit.add(false, 0., 880., 880., .003, .045, .1, 0., 1., true);
            kit.add(false, .055, 587., 587., .003, .07, .1, 0., 1., true);
            break;
        case 3: // denied
            kit.add(false, 0., 233., 220., .004, .045, .16, 0., 1., true);
            kit.add(false, .11, 233., 208., .004, .06, .16, 0., 1., true);
            break;
        default: // shutter: the blades open and close
            kit.add(true, 0., 3800., 3800., .0012, .007, .15, -.05, 1.3, true);
            kit.add(true, .075, 2300., 2300., .0012, .012, .12, .05, 1.3, true);
            break;
        }
    }

    void receive(const Message& m) {
        static constexpr double roots[5] = {293.665, 329.628, 369.994, 329.628, 440.};
        switch (m.cue) {
        case Cue::landing:
            if (controls.rail.load(std::memory_order_relaxed))
                steel();
            else
                land(bound(double(m.amount), 0., 1.));
            break;
        case Cue::hit:
            knock(int(m.amount));
            break;
        case Cue::trick: { // a tick that climbs with the chain; a sketchy one falls instead
            static constexpr int step[9] = {0, 2, 4, 7, 9, 12, 14, 16, 19};
            const int link = int(m.amount);
            if (link < 0) {
                kit.tone(0., 523.25, .06, .14);
                kit.tone(.07, 440., .09, .12);
                break;
            }
            const double f = 659.255 * std::pow(2., step[std::min(8, std::max(0, link - 1))] / 12.);
            kit.tone(0., f, .05, .3, -.15);
            kit.tone(.055, f * 1.5, .11, .27, .15);
            kit.hiss(0., 5200., .012, .09);
            under(.65, .2);
            break;
        }
        case Cue::near_: // something went past very close
            kit.add(true, 0., 480., 2400., .07, .07, .34, m.side * .9, 1.5);
            kit.add(true, .06, 1700., 380., .03, .1, .22, -m.side * .3, 1.2);
            break;
        case Cue::miss:
            kit.tone(0., 493.9, .11, .21, 0., .012);
            kit.tone(.13, 392., .2, .21, 0., .012);
            under(.7, .35);
            break;
        case Cue::bump:
            kit.add(false, 0., 130., 68., .003, .085, .46, m.side);
            kit.hiss(0., 640., .045, .3, m.side);
            kit.hiss(.03, 1500., .03, .14, m.side);
            break;
        case Cue::passed: // another board sliding by
            kit.add(true, 0., 1500., 700., .14, .12, .11, m.side * .9, 1.);
            kit.add(true, .04, 3000., 1900., .1, .1, .055, m.side * .9, 1.4);
            break;
        case Cue::tree: { // the air catching in the boughs; amount is closeness times pace
            const double k = bound(double(m.amount), 0., 1.), t = .085 - .055 * k;
            kit.add(true, 0., 900., 330., t, t * .9, .045 + .15 * k, m.side * .95, 1.1);
            kit.add(true, t * .3, 3800., 2200., t, t * .7, .022 + .05 * k, m.side * .95, 1.3);
            break;
        }
        case Cue::goal: {
            static constexpr double tune[4] = {587.33, 739.99, 880., 1174.66};
            for (int k = 0; k < 4; ++k)
                signals.add(.085 * k, tune[k], 0., k == 3 ? .4 : .16, .17, true);
            under(.5, .8);
            break;
        }
        case Cue::item: // the pick-ups: which, and in the fraction how loud
            pickUp(int(m.amount), double(m.amount) - int(m.amount), m.side);
            break;
        case Cue::snowman: // two small bells and a puff of snow
            signals.add(0., 1318.5, 0., .3, .17, true);
            signals.add(.17, 1046.5, 0., .45, .17, true);
            kit.add(true, 0., 700., 250., .02, .12, .2, 0., .9);
            under(.55, .6);
            break;
        case Cue::back:
            kit.add(true, 0., 350., 1900., .16, .08, .17, 0., 1.2);
            kit.tone(.17, 659.255, .12, .13, 0., .008);
            under(.7, .3);
            break;
        case Cue::grab: // glove on the edge of the board
            kit.hiss(0., 1250., .022, .25, .15);
            kit.hiss(.045, 620., .03, .2, .15);
            break;
        case Cue::ui:
            menu(int(m.amount));
            break;
        case Cue::gate:
            voice(blooms).start(r.bits(), roots[gateIndex], false);
            under(.36, .3);
            gateIndex = (gateIndex + 1) % 5;
            break;
        case Cue::finish:
            finishAt = now;
            voice(blooms).start(r.bits(), 146.832, true);
            under(.35, 1.4);
            cloud(.12, 1.3, 90., .035, 2600., 11500., -.2, .2, .95, .7);
            gateIndex = 0;
            break;
        case Cue::bang: { // a firework heard from far off: a soft thump, its echo off the face, and a little crackle
            const double k = bound(double(m.amount), 0., 1.3);
            kit.add(false, 0., 92., 40., .006, .16, .17 * k, m.side * .7);
            kit.add(true, 0., 420., 110., .008, .20, .15 * k, m.side * .7, .8);
            kit.add(true, .28, 260., 120., .04, .30, .045 * k, -m.side * .4, .8);
            for (int i = 0; i < 5; ++i)
                kit.hiss(.10 + .07 * i + .03 * r.next(), 2600. + 2200. * r.next(), .012, .022 * k, m.side, 1.6);
            break;
        }
        case Cue::whistle: // one going up
            kit.add(false, 0., 950., 2300., .08, .26, .016 * bound(double(m.amount), 0., 1.), m.side * .7);
            break;
        // Repeats within a moment are one request, so these may be called every frame.
        case Cue::cheer: {
            const double s = bound(double(m.amount), 0., 2.);
            if (now - cheerAsked > .5) {
                cheerAge = std::min(cheerAge, fade(cheerAge, 3.2, 1.4) > 0. ? .25 : 0.);
                cheerStrength = s;
                under(.6, 1.2);
            } else
                cheerStrength = std::max(cheerStrength, s);
            cheerAsked = now;
            break;
        }
        case Cue::beep: {
            const int n = m.amount > 0.f ? 1 + int(m.amount) : 0;
            if (n != beepWas || now - beepAsked > .5) {
                if (n)
                    signals.add(0., 659.255, .09, .07, .24, false);
                else
                    signals.add(0., 987.767, .42, .22, .27, false);
                under(.45, n ? .2 : .55);
            }
            beepWas = n;
            beepAsked = now;
            break;
        }
        case Cue::chime: {
            const int medal = int(m.amount);
            if (medal != chimeWas || now - chimeAsked > .5) {
                // Gold climbs furthest.
                static constexpr double tune[3][4] = {{523.251, 659.255, 783.991, 1046.502},
                                                      {493.883, 622.254, 739.989, 0.},
                                                      {440., 554.365, 0., 0.}};
                for (int k = 0; k < 5 - medal; ++k)
                    signals.add(.13 * k, tune[medal - 1][k], 0., k == 4 - medal ? .42 : .24, .23, true);
                under(.45, .9);
            }
            chimeWas = medal;
            chimeAsked = now;
            break;
        }
        }
    }

    void control() {
        const auto relaxed = std::memory_order_relaxed;
        // Drain first: the acquire makes the matching frame state visible.
        Message m;
        std::array<Message, 16> inbox;
        size_t received = 0;
        while (received < inbox.size() && controls.pop(m))
            inbox[received++] = m;

        const int mode = controls.mode.load(relaxed);
        const bool riding = mode == 1, paused = mode == 2, results = mode == 3;
        const bool airborne = controls.airborne.load(relaxed) && (riding || paused || results);
        outputOn = !controls.muted.load(relaxed) && !controls.closing.load(relaxed);

        const double wanted = riding || paused ? double(controls.speed.load(relaxed)) : results ? 7. : 6.;
        const double follow = lag(riding || paused ? .055 : .6);
        speedA += (wanted - speedA) * follow;
        speedB += (speedA - speedB) * follow;
        turn += (double(controls.turn.load(relaxed)) - turn) * lag(.038);
        brake += (double(controls.brake.load(relaxed)) - brake) * lag(.055);
        const double h = airborne ? double(controls.height.load(relaxed)) : 0.;
        heightA += (h - heightA) * lag(.05);
        heightB += (heightA - heightB) * lag(.08);
        aloft += ((airborne ? 1. : 0.) - aloft) * lag(airborne ? .07 : .11);

        airTime = airborne ? airTime + kStep : 0.;
        const double raw = std::max(0., speedB) / 15.;
        const double v = raw * 1.22 / (1. + .22 * raw); // gentle top-end compression
        const double open = aloft * (.28 + .72 * (1. - std::exp(-std::max(0., heightB) / 3.6)));
        const double falling = aloft * bound((heightB - heightA) / (.08 * 9.), 0., 1.);
        impact *= std::exp(-kStep / .24);
        stun *= std::exp(-kStep / .48);
        lip *= std::exp(-kStep / .1);

        const double torque = std::fabs(turn);
        torqueSlow += (torque - torqueSlow) * lag(.17);
        const double bite = bound(1.5 * (torque - torqueSlow), 0., 1.);
        Surface& s = surface;
        const double wander = patch.tick(r, v * kBlock); // crust and powder patches
        s.velocity = v;
        s.speed = speedB;
        s.turn = turn;
        s.brake = brake;
        // Cross the same drifts as the board. Keep granular variation within each material.
        loose += (controls.loose.load(relaxed) - loose) * lag(.065);
        ice += (controls.ice.load(relaxed) - ice) * lag(.055);
        s.packed = bound(.4 + .4 * wander * (1. - .65 * loose) + .54 * ice - .34 * loose, .03, .97);
        s.force = .37 + .71 * torque + .36 * brake + .57 * impact + .32 * bite;
        s.slip = .07 + .92 * std::pow(torque, 1.46) + .41 * impact + .42 * brake + .34 * bite;
        s.powder = .15 + .88 * torque + .85 * impact + .85 * brake + .65 * bite;

        deepness += (fade(loose, .62, .86) - deepness) * lag(.25);
        hardness += (fade(ice, .3, .72) - hardness) * lag(.2);
        wetness += (double(controls.wet.load(relaxed)) - wetness) * lag(.3);
        s.deep = deepness;
        s.hard = hardness;
        s.wet = wetness;
        s.powder *= (1. + .32 * loose - .58 * ice);
        s.slip *= (1. + .30 * ice - .22 * loose);
        grounded = !airborne;
        if (airborne && !wasAirborne && groundTime > .12 && riding)
            takeoff();
        groundTime = airborne ? 0. : groundTime + kStep;
        wasAirborne = airborne;
        for (size_t i = 0; i < received; ++i)
            receive(inbox[i]);

        // Irregular contact details, only while the board is on the snow.
        if (riding && grounded && v > .12) {
            const double busy = std::min(1.4, v);
            if (r.next() < kStep * busy * (.22 + 1.75 * torque + 1.1 * brake + .8 * s.packed * torque))
                clump(s);
            if (air.next() < kStep * busy * 26. * wetness) // drops and clots thrown up by wet snow
                grains.add(air.range(.03, .075) * busy, air.bipolar() * .7, air.logrange(240., 680.),
                           air.range(.005, .014), .2, int(air.next() * kBlock));
            if (r.next() < kStep * busy * (9. + 34. * torque * torque + 9. * s.packed + 30. * brake))
                grains.add(r.range(.014, .07) * busy, .42 * turn + .5 * r.bipolar(), r.logrange(834., 8310.),
                           r.logrange(.00042, .0035), .72, int(r.next() * kBlock));
        }
        for (Cloud& c : clouds)
            c.tick(grains);

        const double racing = bound((speedB - 11.) / 18., 0., 1.); // flat out, the wind takes over
        wind.control(v * (1. + .30 * racing), open, falling, turn, brake);
        board.control(s);
        const int hard = riding ? controls.rail.load(relaxed) : 0;
        rail.control(hard, v);
        if (hard && !railWas) { // the knock as it lands
            const double f = hard == 1 ? 830. : hard == 3 ? 210. : 150.;
            grains.add(.16, .05, f, hard == 2 ? .03 : .11, .15);
            grains.add(.10, -.1, f * 2.31, hard == 2 ? .016 : .08, .3);
            grains.add(.09, 0., f * .52, .05, .1, after(.004));
        }
        railWas = hard;
        spray.control(s, lip);
        cloth.velocity = v;
        turbo.control(riding && controls.turbo.load(relaxed) > .5f);
        slow.control(riding ? controls.focus.load(relaxed) : 0.);
        cloth.amount.target = .02 * std::min(1.6, v * v) * (.55 + .75 * aloft);
        space.close.target = 1. - .85 * open;
        space.cave.target = controls.cavern.load(relaxed);

        gust += (double(controls.gust.load(relaxed)) - gust) * lag(.35);
        hush += (double(controls.hush.load(relaxed)) - hush) * lag(.5);
        const double weatherOn = riding || results ? 1. : paused ? 0. : .7;
        const double blow = gust * std::max(.15, .8 + .7 * howlA.tick(air, kStep / kDt) + .3 * turnover.tick(air, kStep / kDt));
        const double lilt = howlB.tick(air, kStep / kDt);
        howl1.retune(390. * (1. + .28 * lilt + .2 * gust), 5.);
        howl2.retune(690. * (1. - .2 * lilt + .25 * gust), 7.);
        gHowl.target = blow * weatherOn * .06;
        snowed.target = std::min(1., .85 * hush + .5 * deepness * (riding ? 1. : 0.));
        spin += ((riding && airborne ? double(controls.spin.load(relaxed)) : 0.) - spin) * lag(.06);
        whirl.retune(320. + 1100. * spin, 1.6);
        gWhirl.target = .17 * spin * spin;
        const double airTo = riding ? 1. : paused ? .1 : results ? 1.2 : 1.35;
        airBus += (airTo - airBus) * lag(paused ? .04 : riding ? .16 : .5);
        contactBus += ((riding ? 1. : 0.) - contactBus) * lag(paused ? .03 : riding ? .09 : results ? .42 : .15);
        eventBus += ((riding || results ? 1. : 0.) - eventBus) * lag(paused ? .03 : riding ? .05 : .2);
        // Just off the lip it goes quiet for a moment, then the wind comes up with the fall.
        const double lull = airborne && riding ? .48 * std::exp(-airTime / .5) * fade(airTime, 0., .08) : 0.;
        airGain.target = airBus * (1. - .2 * impact) * (1. - .55 * stun) * (1. - lull) * (1. + .7 * blow) * (1. + .55 * (riding ? racing : 0.));
        contactGain.target = contactBus * (1. - .8 * stun);
        eventGain.target = eventBus;
        muffle.target = .6 * stun;

        now += kStep;
        liveTo = riding || results ? 1. : 0.;
        awakeTo = paused ? 0. : 1.;
        crowdLevel += (double(controls.crowd.load(relaxed)) - crowdLevel) * lag(.06);
        crowdSide += (double(controls.crowdPan.load(relaxed)) - crowdSide) * lag(.08);
        crowdSlow += (crowdLevel - crowdSlow) * lag(1.1);
        const double surge = std::max(0., crowdLevel - crowdSlow);
        const double near = crowdLevel > 1e-4 ? sq(crowdLevel) : 0.;
        cheerAge += kStep;
        const double roar = fade(cheerAge, 0., .3) * fade(cheerAge, 3.2, 1.4);
        const double reach = cheerStrength > 1. ? 1. : cheerStrength * near;
        cheerHeard += (roar * reach - cheerHeard) * lag(.03);
        const double shout = cheerHeard > 1e-5 ? cheerHeard : 0.;
        // Paused is silent; the bed also stays off the title screen.
        crowd.control(std::min(1., roar * std::min(1., cheerStrength) + 1.5 * surge), crowdSide,
                      (.28 * near * (1. + .9 * surge) * (1. + 3.2 * std::min(1., v)) * live + 1.4 * shout * awake) *
                          (1. - .3 * hush));
        speaker = controls.voice.load(std::memory_order_acquire);
        speaking = speaker && speaker->control();
        under_ += ((speaking ? 1. : 0.) - under_) * lag(speaking ? .01 : .085); // in within 30 ms, back over a quarter second
        const double aside = 1. - .44 * under_;                                 // -5 dB under a line
        bedGain.target = (now < cueUntil ? cueDepth : 1.) * (1. - .22 * near * live) * aside;
        rivalLevel += (double(controls.rival.load(relaxed)) - rivalLevel) * lag(.08);
        rivalSide += (double(controls.rivalPan.load(relaxed)) - rivalSide) * lag(.08);
        rivalCut += (double(controls.rivalCut.load(relaxed)) - rivalCut) * lag(.05);
        rival.control((rivalLevel > 1e-4 ? rivalLevel : 0.) * live, rivalSide, rivalCut);

        const auto follow1 = [relaxed](double& x, const std::atomic<float>& a, double k) {
            x += (double(a.load(relaxed)) - x) * k;
        };
        follow1(liftL, controls.lift, lag(.2));
        follow1(liftS, controls.liftPan, lag(.1));
        follow1(birdL, controls.birds, lag(.2));
        follow1(birdS, controls.birdPan, lag(.1));
        follow1(machineL, controls.machine, lag(.3));
        follow1(machineS, controls.machinePan, lag(.15));
        follow1(groomL, controls.groomer, lag(.3));
        follow1(groomS, controls.groomerPan, lag(.15));
        follow1(droneL, controls.drone, lag(.3));
        follow1(droneS, controls.dronePan, lag(.15));
        follow1(machL, controls.snowmobile, lag(.3));
        follow1(machS, controls.snowmobilePan, lag(.15));
        // The wind of riding covers the mountain, so what is near is pushed up with the pace.
        const double over = 1. + 1.6 * std::min(1., v);
        diesel.control((groomL > 1e-4 ? groomL : 0.) * live * over * (1. - .4 * hush), groomS);
        // Heard only while riding; the drone stays quiet beside the wind, the snowmobile is pushed up with the pace like the others.
        droneSound.control((droneL > 1e-4 ? droneL : 0.) * live * (1. - .4 * hush), droneS, double(controls.speed.load(relaxed)));
        snowSound.control((machL > 1e-4 ? machL : 0.) * live * over * (1. - .4 * hush), machS);
        const auto heard = [this](double x) { return (x > 1e-4 ? x : 0.) * live; };
        const double near_ = over * 1.3 * (1. - .4 * hush);
        ambience.control(heard(liftL) * near_, liftS, heard(birdL) * over * (1. - .6 * hush), birdS,
                         heard(machineL) * near_, machineS);

        // Perceptual curve: the square of the slider.
        volMaster.target = sq(controls.volMaster.load(relaxed));
        volEffects.target = sq(controls.volEffects.load(relaxed));
        volCrowd.target = sq(controls.volCrowd.load(relaxed));
        volMusic.target = sq(controls.volMusic.load(relaxed));

        // Music stands aside for the countdown, the finish, medals and the crowd.
        double under = 1. - .45 * std::min(1., shout);
        if (now - beepAsked < 1.1)
            under = std::min(under, .55);
        if (now - chimeAsked < 1.7)
            under = std::min(under, .5);
        if (now - finishAt < 2.5)
            under = std::min(under, .55);
        duck += (under - duck) * lag(under < duck ? .05 : .5);
        music = controls.music.load(std::memory_order_acquire);
        if (music)
            music->control(float(std::min(duck, 1. - .553 * under_))); // -7 dB under a line
    }

    Stereo sample() {
        contact += ((grounded ? 1. : 0.) - contact) * (grounded ? contactRise : contactFall);
        const double cg = contactGain.tick();

        Stereo touch = board.tick();
        for (Clump& c : clumps)
            if (c.active)
                touch += c.tick();
        onRail += ((railWas ? 1. : 0.) - onRail) * contactRise;
        Stereo ride = (touch * (contact * (1. - .93 * onRail)) + rail.tick() + spray.tick(contact * (1. - onRail)) + cloth.tick()) * cg;

        Stereo events = grains.tick();
        for (Landing& l : landings)
            if (l.active)
                events += l.tick();
        for (Strike& k : strikes)
            if (k.active)
                events += k.tick();
        const double eg = eventGain.tick();
        events = events * eg;

        const double clear = bedGain.tick();
        Stereo bed = (wind.tick() * airGain.tick() + ride) * clear;
        // The strike briefly closes down the surrounding sound.
        const double dull = muffle.tick();
        bed.l = mix(bed.l, softL.low(bed.l, gSoft), dull);
        bed.r = mix(bed.r, softR.low(bed.r, gSoft), dull);

        const double howling = gHowl.tick();
        if (howling > 1e-6 || gHowl.target > 1e-6) {
            const double a = howl1(air.noise()) * howling, b = howl2(air.noise()) * howling;
            bed.l += a + .5 * b;
            bed.r += .5 * a + b;
        }
        // Falling and lying snow takes the edge off everything round about.
        const double thick = snowed.tick();
        bed.l = mix(bed.l, snowL.low(bed.l, gSnow), thick);
        bed.r = mix(bed.r, snowR.low(bed.r, gSnow), thick);
        const double wheeling = gWhirl.tick();
        if (wheeling > 1e-6 || gWhirl.target > 1e-6) {
            const double x = whirl(air.noise()) * wheeling;
            bed.l += x;
            bed.r += x;
        }

        Stereo mixdown = bed + events + space.tick(ride * clear + events) * (1. - .6 * thick);
        Stereo tone;
        for (Bloom& b : blooms)
            if (b.active)
                tone += b.tick();
        mixdown += tone * eg;

        live = bound(live + (liveTo > live ? 1. : -1.) * (liveTo == live ? 0. : 1. / (.03 * kRate)), 0., 1.);
        awake = bound(awake + (awakeTo > awake ? 1. : -1.) * (awakeTo == awake ? 0. : 1. / (.03 * kRate)), 0., 1.);
        if (ambience.sounding())
            mixdown += ambience.tick() * clear;
        mixdown += diesel.tick() * clear;
        mixdown += droneSound.tick() * clear + snowSound.tick() * clear;
        Stereo cued, menus;
        kit.tick(cued, menus);
        mixdown += cued * eg;
        mixdown += turbo.tick() * eg;
        const double fx = volEffects.tick(), people = volCrowd.tick();
        mixdown = slow.muffle(mixdown, slow.effects) * fx;
        mixdown += slow.tick() * fx;
        mixdown += crowd.tick() * (people * (1. - .44 * under_)) + rival.tick() * (fx * clear) + signals.tick() * (awake * fx) + menus * fx;

        // Linear ramps reach exact digital silence in 20 ms.
        output = bound(output + (outputOn ? 1. : -1.) / (.02 * kRate), 0., 1.);
        wake = std::min(1., wake + 1. / (.45 * kRate));
        const double shown = ease(output) * ease(wake), all = volMaster.tick(), tunes = volMusic.tick();
        Stereo y = master.tick(mixdown) * shown * all;
        if (music || speaker) {
            if (music) {
                float l = 0.f, r_ = 0.f;
                music->tick(l, r_);
                const double k = tunes * all * shown;
                const Stereo song = slow.muffle({l, r_}, slow.tunes);
                if (song.l != 0. || song.r != 0.) { // silence leaves the sound as it was, bit for bit
                    y.l += song.l * k;
                    y.r += song.r * k;
                }
            }
            if (speaker) {
                double x = speaker->tick() * all * shown;
                if (x != 0.) {
                    // a limiter of his own: where the sum would pass 0.9 he gives way, not the whole mix
                    const double room = .9 - std::max(std::fabs(y.l), std::fabs(y.r));
                    voiceLimit = std::min(std::max(.35, room / std::fabs(x)), voiceLimit + 1. / (.15 * kRate));
                    x *= std::min(1., voiceLimit);
                    y.l += x, y.r += x;
                }
            }
            // A safety net over the sum: nothing at all below 0.9 of full scale.
            const double top = std::max(std::fabs(y.l), std::fabs(y.r));
            limit = std::max(top, limit * (1. - 1. / (.2 * kRate)));
            if (limit > .9)
                y = y * (.9 / limit);
        }
        return y;
    }
};

} // namespace snowaudio_detail

class SnowAudio {
  public:
    SnowAudio() : engine_(std::make_unique<snowaudio_detail::Engine>()) {}
    ~SnowAudio() { stop(); }
    SnowAudio(const SnowAudio&) = delete;
    SnowAudio& operator=(const SnowAudio&) = delete;

    void start() {
        wanted_ = true;
        if (!unit_)
            open();
    }

    void stop() {
        wanted_ = false;
        if (!unit_)
            return;
        auto& c = engine_->controls;
        c.silent.store(false, std::memory_order_release);
        c.closing.store(true, std::memory_order_release);
        // Allow the short fade to finish, but never wait on a dead device.
#ifdef _WIN32
        if (unit_->playing())
#endif
        for (int i = 0; i < 40 && !c.silent.load(std::memory_order_acquire); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
#ifndef _WIN32
        AudioOutputUnitStop(unit_);
        AudioUnitUninitialize(unit_);
        AudioComponentInstanceDispose(unit_);
#endif
        unit_ = nullptr;
        c.closing.store(false, std::memory_order_release);
    }

    // Menu sounds, heard paused and on the title too. They follow the effects volume.
    enum Ui { UI_MOVE, UI_CHOOSE, UI_BACK, UI_DENIED, UI_SHUTTER };
    void ui(Ui kind) { cue(snowaudio_detail::Cue::ui, float(kind)); }
    // wet is 1 on a slushy day; loose and ice come from the snow under the board.
    void snow(float loose, float ice, float wet = 0.f) {
        engine_->controls.loose.store(clean(loose, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.ice.store(clean(ice, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.wet.store(clean(wet, 0.f, 1.f), std::memory_order_relaxed);
    }
    // wind 0..1 is how hard it is gusting now; muffle 0..1 is how much falling snow deadens the world.
    void weather(float wind, float muffle) {
        engine_->controls.gust.store(clean(wind, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.hush.store(clean(muffle, 0.f, 1.f), std::memory_order_relaxed);
    }
    // What the next hit was (KNOCK_ in Sim.h). Say it before the update() that carries the hit.
    void knock(int what) { engine_->controls.knock.store(what, std::memory_order_relaxed); }
    // How fast the rider is turning in the air, 0..1.
    void spin(float rate) { engine_->controls.spin.store(clean(rate, 0.f, 1.f), std::memory_order_relaxed); }
    void grab() { cue(snowaudio_detail::Cue::grab, 0.f); }
    // A trick paid: link is its place in the chain from 1, or -1 for a sketchy one.
    void trick(int link) { cue(snowaudio_detail::Cue::trick, float(link)); }
    void nearMiss(float side) { cue(snowaudio_detail::Cue::near_, 0.f, side); }
    void miss() { cue(snowaudio_detail::Cue::miss, 0.f); }
    void bump(float side) { cue(snowaudio_detail::Cue::bump, 0.f, side); }
    void passed(float side) { cue(snowaudio_detail::Cue::passed, 0.f, side); }
    // A tree going by: amount 0..1 from how close and how fast.
    void tree(float amount, float side) { cue(snowaudio_detail::Cue::tree, amount, side); }
    void goal() { cue(snowaudio_detail::Cue::goal, 0.f); }
    // A firework, already delayed by its distance: loudness 0..1 and side.
    void firework(float loud, float side, bool up) { cue(up ? snowaudio_detail::Cue::whistle : snowaudio_detail::Cue::bang, loud, side); }
    void snowman() { cue(snowaudio_detail::Cue::snowman, 0.f); }
    // A pick-up's noise (Items.h's cues), how loud 0..1 and on which side.
    void item(int what, float loud, float side) { cue(snowaudio_detail::Cue::item, float(what) + clean(loud, 0.f, 1.f) * .99f, side); }
    void backOnLine() { cue(snowaudio_detail::Cue::back, 0.f); }
    // The piste basher, apart from the helicopter in ambience().
    void groomer(float level, float pan) {
        engine_->controls.groomer.store(clean(level, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.groomerPan.store(clean(pan, -1.f, 1.f), std::memory_order_relaxed);
    }
    void rail(int kind) { engine_->controls.rail.store(kind, std::memory_order_relaxed); }
    void turbo(float on) { engine_->controls.turbo.store(on, std::memory_order_relaxed); }
    void focus(float in) { engine_->controls.focus.store(in, std::memory_order_relaxed); }
    // Finish-line crowd: nearness 0..1 and side -1..1.
    void cavern(float k) { engine_->controls.cavern.store(clean(k, 0.f, 1.f), std::memory_order_relaxed); }
    void crowd(float level, float pan) {
        engine_->controls.crowd.store(clean(level, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.crowdPan.store(clean(pan, -1.f, 1.f), std::memory_order_relaxed);
    }
    // Nearest rival: board level, side and edge scrape.
    void others(float level, float pan, float cut) {
        engine_->controls.rival.store(clean(level, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.rivalPan.store(clean(pan, -1.f, 1.f), std::memory_order_relaxed);
        engine_->controls.rivalCut.store(clean(cut, 0.f, 1.f), std::memory_order_relaxed);
    }
    // Volume controls, each 0..1.
    void volumes(float master, float effects, float music, float crowd) {
        auto& c = engine_->controls;
        c.volMaster.store(clean(master, 0.f, 1.f), std::memory_order_relaxed);
        c.volEffects.store(clean(effects, 0.f, 1.f), std::memory_order_relaxed);
        c.volMusic.store(clean(music, 0.f, 1.f), std::memory_order_relaxed);
        c.volCrowd.store(clean(crowd, 0.f, 1.f), std::memory_order_relaxed);
    }
    // The music to mix in, or nullptr. It must outlive this device (or stop() first).
    void soundtrack(SnowMusic* music) { engine_->controls.music.store(music, std::memory_order_release); }
    // The announcer, or nullptr. It must outlive this device too.
    void announcer(SnowVoice* voice) { engine_->controls.voice.store(voice, std::memory_order_release); }
    // Chairlift, birds and a distant engine: nearness 0..1 and side -1..1 for each.
    void ambience(float lift, float liftPan, float birds, float birdPan, float machine, float machinePan) {
        auto& c = engine_->controls;
        c.lift.store(clean(lift, 0.f, 1.f), std::memory_order_relaxed);
        c.liftPan.store(clean(liftPan, -1.f, 1.f), std::memory_order_relaxed);
        c.birds.store(clean(birds, 0.f, 1.f), std::memory_order_relaxed);
        c.birdPan.store(clean(birdPan, -1.f, 1.f), std::memory_order_relaxed);
        c.machine.store(clean(machine, 0.f, 1.f), std::memory_order_relaxed);
        c.machinePan.store(clean(machinePan, -1.f, 1.f), std::memory_order_relaxed);
    }
    // A camera drone close by: nearness 0..1 and side -1..1. Its pitch follows the rider's speed.
    void drone(float level, float pan) {
        engine_->controls.drone.store(clean(level, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.dronePan.store(clean(pan, -1.f, 1.f), std::memory_order_relaxed);
    }
    // A snowmobile off on the mountain: nearness 0..1 and side -1..1. Zero is silent.
    void snowmobile(float level, float pan) {
        engine_->controls.snowmobile.store(clean(level, 0.f, 1.f), std::memory_order_relaxed);
        engine_->controls.snowmobilePan.store(clean(pan, -1.f, 1.f), std::memory_order_relaxed);
    }
    // The crowd erupts. Above 1 it is heard however far away they are.
    void cheer(float strength) {
        const float s = clean(strength, 0.f, 2.f);
        if (s > 0.f)
            engine_->controls.push(snowaudio_detail::Cue::cheer, s);
    }
    // Countdown: n > 0 a short beep, 0 the go tone.
    void beep(int n) {
        if (n >= 0)
            engine_->controls.push(snowaudio_detail::Cue::beep, float(std::min(n, 100)));
    }
    // 1 gold, 2 silver, 3 bronze.
    void chime(int medal) {
        if (medal >= 1 && medal <= 3)
            engine_->controls.push(snowaudio_detail::Cue::chime, float(medal));
    }
    void update(float speedMps, float turn, float braking, bool airborne, float heightAboveGroundM, float landing,
                bool hit, bool gate, bool finish, int mode, bool muted) {
        using snowaudio_detail::Cue;
        auto& c = engine_->controls;
        const auto relaxed = std::memory_order_relaxed;
        c.speed.store(clean(speedMps, 0.f, 60.f), relaxed);
        c.turn.store(clean(turn, -1.f, 1.f), relaxed);
        c.brake.store(clean(braking, 0.f, 1.f), relaxed);
        c.height.store(clean(heightAboveGroundM, 0.f, 200.f), relaxed);
        c.airborne.store(airborne, relaxed);
        c.mode.store(mode, relaxed);
        c.muted.store(muted, relaxed);

        // Queued, so that no pulse can fall between two audio callbacks.
        const float impact = clean(landing, 0.f, 1.f);
        if (mode == 1 || mode == 3) {
            if (impact > 0.f && !lastLanding_)
                c.push(Cue::landing, impact);
            if (hit && !lastHit_)
                c.push(Cue::hit, float(c.knock.load(relaxed)));
            if (finish && !lastFinish_)
                c.push(Cue::finish, 1.f);
            else if (gate && !lastGate_)
                c.push(Cue::gate, 1.f);
        }
        lastLanding_ = impact > 0.f;
        lastHit_ = hit;
        lastGate_ = gate;
        lastFinish_ = finish;

        // Launched without an output device: look again occasionally.
        if (wanted_ && !unit_ && std::chrono::steady_clock::now() >= retry_)
            open();
    }

    // For a separate instance that has not been started. 48 kHz stereo.
    void renderOffline(float* interleavedStereo, int frames) {
        if (!interleavedStereo || frames <= 0)
            return;
        if (unit_) {
            std::fill_n(interleavedStereo, size_t(frames) * 2, 0.f);
            return;
        }
        engine_->render(interleavedStereo, interleavedStereo + 1, 2, frames);
    }

  private:
    std::unique_ptr<snowaudio_detail::Engine> engine_;
#ifdef _WIN32
    std::unique_ptr<WasapiOut> unit_;
#else
    AudioUnit unit_ = nullptr;
#endif
    bool wanted_ = false;
    bool lastLanding_ = false, lastHit_ = false, lastGate_ = false, lastFinish_ = false;
    std::chrono::steady_clock::time_point retry_{};

    void cue(snowaudio_detail::Cue what, float amount, float side = 0.f) {
        engine_->controls.push(what, std::isfinite(amount) ? amount : 0.f, clean(side, -1.f, 1.f));
    }
    static float clean(float x, float lo, float hi) {
        return std::isfinite(x) ? std::min(hi, std::max(lo, x)) : (lo > 0.f ? lo : 0.f);
    }

#ifdef _WIN32
    void open() {
        engine_->controls.discard();
        engine_->controls.closing.store(false, std::memory_order_release);
        auto* engine = engine_.get();
        unit_ = std::make_unique<WasapiOut>([engine](float* out, int frames) { engine->render(out, out + 1, 2, frames); });
    }
#else
    static OSStatus callback(void* context, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 frames,
                             AudioBufferList* data) {
        if (!data)
            return noErr;
        auto* engine = static_cast<snowaudio_detail::Engine*>(context);
        if (data->mNumberBuffers >= 2 && data->mBuffers[0].mData && data->mBuffers[1].mData) {
            engine->render(static_cast<float*>(data->mBuffers[0].mData), static_cast<float*>(data->mBuffers[1].mData),
                           1, int(frames));
        } else {
            for (UInt32 b = 0; b < data->mNumberBuffers; ++b)
                if (data->mBuffers[b].mData)
                    std::fill_n(static_cast<char*>(data->mBuffers[b].mData), data->mBuffers[b].mDataByteSize, char(0));
        }
        return noErr;
    }

    // The default-output unit has no input side, follows changes of the
    // system output device and converts from 48 kHz where necessary.
    void open() {
        retry_ = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        AudioComponentDescription wanted{};
        wanted.componentType = kAudioUnitType_Output;
        wanted.componentSubType = kAudioUnitSubType_DefaultOutput;
        wanted.componentManufacturer = kAudioUnitManufacturer_Apple;
        AudioComponent component = AudioComponentFindNext(nullptr, &wanted);
        AudioUnit unit = nullptr;
        if (!component || AudioComponentInstanceNew(component, &unit) != noErr || !unit)
            return;

        AudioDeviceID device = 0;
        UInt32 size = sizeof(device);
        const OSStatus query = AudioUnitGetProperty(unit, kAudioOutputUnitProperty_CurrentDevice,
                                                    kAudioUnitScope_Global, 0, &device, &size);
        if (query == noErr && device == 0) {
            AudioComponentInstanceDispose(unit);
            return;
        }

        AudioStreamBasicDescription format{};
        format.mSampleRate = snowaudio_detail::kRate;
        format.mFormatID = kAudioFormatLinearPCM;
        format.mFormatFlags =
            AudioFormatFlags(kAudioFormatFlagsNativeFloatPacked) | AudioFormatFlags(kAudioFormatFlagIsNonInterleaved);
        format.mBytesPerPacket = sizeof(float);
        format.mFramesPerPacket = 1;
        format.mBytesPerFrame = sizeof(float);
        format.mChannelsPerFrame = 2;
        format.mBitsPerChannel = 32;
        AURenderCallbackStruct render{};
        render.inputProc = &SnowAudio::callback;
        render.inputProcRefCon = engine_.get();

        // Nothing is rendering yet, so old pulses can be dropped safely.
        engine_->controls.discard();
        engine_->controls.closing.store(false, std::memory_order_release);

        OSStatus status = AudioUnitSetProperty(unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format,
                                               sizeof(format));
        if (status == noErr)
            status = AudioUnitSetProperty(unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &render,
                                          sizeof(render));
        if (status == noErr)
            status = AudioUnitInitialize(unit);
        if (status == noErr) {
            status = AudioOutputUnitStart(unit);
            if (status != noErr)
                AudioUnitUninitialize(unit);
        }
        if (status != noErr) {
            AudioComponentInstanceDispose(unit);
            return;
        }
        unit_ = unit;
    }
#endif
};

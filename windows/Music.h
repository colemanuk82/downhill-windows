// DOWNHILL for Windows - music. Plays a folder of .mp3, .ogg, .wav and .flac files under the synthesised sound.
//
// Threads: the public calls belong to the main thread. One decoder thread scans the folder, decodes, resamples to
// 48 kHz, crossfades and measures loudness into a lock-free ring. The audio callback (control / tick) only reads that
// ring and atomics: it never locks, allocates or touches the disk.
//
// Give it to the engine with SnowAudio::soundtrack(&music). It must outlive the audio device, so declare it before the
// SnowAudio that plays it, or stop() that first. All the songs, with those in a folder called "menu" inside, are one list, played in
// one running order through menus and rides alike. The songs the game ships with come first, out of music.dat beside the
// folder.
// Names come from tags or the file name; an optional tracks.txt ("file.mp3 | Title | Artist") overrides them.
#pragma once

#include "../src/SnowAudio.h"

#include <algorithm>
#include <assert.h> // the headers stb_vorbis wants, before it goes into a namespace
#include <limits.h>
#include <malloc.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#define DR_MP3_IMPLEMENTATION
#define DR_WAV_IMPLEMENTATION
#define DR_FLAC_IMPLEMENTATION
#include "third_party/dr_flac.h"
#include "third_party/dr_mp3.h"
#include "third_party/dr_wav.h"
namespace stbv { // its Mode, Floor and friends must not meet the game's names
#include "third_party/stb_vorbis.c"
}
#undef L
#undef C
#undef R
#pragma GCC diagnostic pop

namespace music_detail {

namespace fs = std::filesystem;

constexpr int kRate = 48000;
constexpr uint64_t kRing = 32768, kFill = 24576; // frames; about half a second queued
constexpr int kChunk = 1024;
constexpr size_t kFade = size_t(2.5 * kRate);
constexpr double kTarget = -11.; // LUFS before the volume control: about -20 at the default 0.6
constexpr double kPi = 3.14159265358979323846;

inline FILE* openFile(const fs::path& p) {
#ifdef _WIN32
    return _wfopen(p.c_str(), L"rb");
#else
    return std::fopen(p.c_str(), "rb");
#endif
}
inline std::string extension(const fs::path& p) {
    std::string e;
    const fs::path tail = p.extension();
    for (auto ch : tail.native())
        e += ch < 128 ? char(std::tolower(int(ch))) : '?';
    return e;
}

// ------------------------------------------------------------------ where a song lies

// A loose file, or a stretch of the pack the game ships with (music.dat). `path` names it either way: for a packed one it
// is the pack's path with the song's file name after it
struct Where {
    fs::path path, pack; // pack: empty for a loose file
    uint64_t offset = 0, size = 0;
};
using Bytes = std::shared_ptr<const std::vector<unsigned char>>;
inline uint64_t fileSize(FILE* f) {
#ifdef _WIN32
    _fseeki64(f, 0, SEEK_END);
    const long long n = _ftelli64(f);
#else
    fseeko(f, 0, SEEK_END);
    const long long n = ftello(f);
#endif
    return n < 0 ? 0 : uint64_t(n);
}
inline bool seekTo(FILE* f, uint64_t at) {
#ifdef _WIN32
    return !_fseeki64(f, (long long)at, SEEK_SET);
#else
    return !fseeko(f, (off_t)at, SEEK_SET);
#endif
}
// one packed song, read whole: a few megabytes, on the music's own thread. Null when it cannot be
inline Bytes packed(const Where& w) {
    FILE* f = openFile(w.pack);
    if (!f)
        return nullptr;
    auto b = std::make_shared<std::vector<unsigned char>>(size_t(w.size));
    const bool ok = seekTo(f, w.offset) && std::fread(b->data(), 1, b->size(), f) == b->size();
    std::fclose(f);
    return ok ? b : nullptr;
}

// ------------------------------------------------------------------ decoding

struct Source {
    Bytes held; // a packed song's bytes, while it is being decoded from them
    unsigned rate = 0, channels = 0;
    virtual ~Source() = default;
    virtual size_t raw(float* out, size_t frames) = 0; // interleaved, in the file's channel count
    std::vector<float> wide;
    // stereo, finite and bounded whatever the file holds
    size_t read(float* out, size_t frames) {
        wide.resize(frames * channels);
        const size_t n = raw(wide.data(), frames);
        for (size_t i = 0; i < n; ++i)
            for (unsigned c = 0; c < 2; ++c) {
                const float x = wide[i * channels + (channels > 1 ? c : 0)];
                out[i * 2 + c] = std::isfinite(x) ? std::clamp(x, -4.f, 4.f) : 0.f;
            }
        return n;
    }
};

struct Mp3 : Source {
    drmp3 d{};
    bool ok = false;
    explicit Mp3(const fs::path& p, const Bytes& mem) {
        if (mem)
            ok = drmp3_init_memory(&d, mem->data(), mem->size(), nullptr);
        else
#ifdef _WIN32
            ok = drmp3_init_file_w(&d, p.c_str(), nullptr);
#else
            ok = drmp3_init_file(&d, p.c_str(), nullptr);
#endif
        if (ok)
            rate = d.sampleRate, channels = d.channels;
    }
    ~Mp3() override {
        if (ok)
            drmp3_uninit(&d);
    }
    size_t raw(float* out, size_t n) override { return size_t(drmp3_read_pcm_frames_f32(&d, n, out)); }
};
struct Wav : Source {
    drwav d{};
    bool ok = false;
    explicit Wav(const fs::path& p, const Bytes& mem) {
        if (mem)
            ok = drwav_init_memory(&d, mem->data(), mem->size(), nullptr);
        else
#ifdef _WIN32
            ok = drwav_init_file_w(&d, p.c_str(), nullptr);
#else
            ok = drwav_init_file(&d, p.c_str(), nullptr);
#endif
        if (ok)
            rate = d.sampleRate, channels = d.channels;
    }
    ~Wav() override {
        if (ok)
            drwav_uninit(&d);
    }
    size_t raw(float* out, size_t n) override { return size_t(drwav_read_pcm_frames_f32(&d, n, out)); }
};
struct Flac : Source {
    drflac* d = nullptr;
    explicit Flac(const fs::path& p, const Bytes& mem) {
        if (mem)
            d = drflac_open_memory(mem->data(), mem->size(), nullptr);
        else
#ifdef _WIN32
            d = drflac_open_file_w(p.c_str(), nullptr);
#else
            d = drflac_open_file(p.c_str(), nullptr);
#endif
        if (d)
            rate = d->sampleRate, channels = d->channels;
    }
    ~Flac() override {
        if (d)
            drflac_close(d);
    }
    size_t raw(float* out, size_t n) override { return size_t(drflac_read_pcm_frames_f32(d, n, out)); }
};
struct Ogg : Source {
    stbv::stb_vorbis* d = nullptr;
    explicit Ogg(const fs::path& p, const Bytes& mem) {
        if (mem) {
            int error = 0;
            d = stbv::stb_vorbis_open_memory(mem->data(), int(mem->size()), &error, nullptr);
        } else if (FILE* f = openFile(p)) {
            int error = 0;
            d = stbv::stb_vorbis_open_file(f, 1, &error, nullptr); // closes f itself if it fails
        }
        if (d) {
            const stbv::stb_vorbis_info i = stbv::stb_vorbis_get_info(d);
            rate = i.sample_rate, channels = unsigned(i.channels);
        }
    }
    ~Ogg() override {
        if (d)
            stbv::stb_vorbis_close(d);
    }
    size_t raw(float* out, size_t n) override {
        size_t got = 0;
        while (got < n) {
            const int k = stbv::stb_vorbis_get_samples_float_interleaved(d, int(channels), out + got * channels,
                                                                  int((n - got) * channels));
            if (k <= 0)
                break;
            got += size_t(k);
        }
        return got;
    }
};

inline bool playable(const fs::path& p) {
    const std::string e = extension(p);
    return e == ".mp3" || e == ".ogg" || e == ".wav" || e == ".flac";
}
inline std::unique_ptr<Source> open(const Where& w) {
    const std::string e = extension(w.path);
    Bytes mem;
    if (!w.pack.empty() && !(mem = packed(w)))
        return nullptr;
    std::unique_ptr<Source> s;
    if (e == ".mp3")
        s = std::make_unique<Mp3>(w.path, mem);
    else if (e == ".wav")
        s = std::make_unique<Wav>(w.path, mem);
    else if (e == ".flac")
        s = std::make_unique<Flac>(w.path, mem);
    else if (e == ".ogg")
        s = std::make_unique<Ogg>(w.path, mem);
    if (!s)
        return nullptr;
    s->held = mem;
    if (s->rate < 4000 || s->rate > 384000 || s->channels < 1 || s->channels > 8)
        return nullptr;
    return s;
}

inline std::unique_ptr<Source> open(const fs::path& p) { return open(Where{p, {}, 0, 0}); } // a file of its own

// ---------------------------------------------------------------- resampling

// Polyphase windowed sinc: 32 taps (more when coming down), 512 phases, linear between phases.
struct Resampler {
    static constexpr int phases = 512;
    int taps = 32;
    double step = 1., at = 0.;
    bool bypass = true;
    std::vector<float> table, in; // in: stereo history waiting to be used
    size_t used = 0;

    static double bessel(double x) {
        double sum = 1., term = 1.;
        for (int k = 1; k < 32; ++k) {
            term *= x * x / (4. * k * k);
            sum += term;
        }
        return sum;
    }
    void set(unsigned rate) {
        bypass = rate == kRate;
        step = double(rate) / kRate;
        if (bypass)
            return;
        const double cut = std::min(1., 1. / step) * .94;
        taps = std::min(256, 2 * int(std::ceil(16. * std::max(1., step))));
        table.assign(size_t(phases + 1) * size_t(taps), 0.f);
        const double beta = 8.6, norm = bessel(beta);
        for (int p = 0; p <= phases; ++p) {
            float* row = &table[size_t(p) * size_t(taps)];
            double total = 0.;
            for (int k = 0; k < taps; ++k) {
                const double x = k - (taps / 2 - 1) - double(p) / phases;
                const double u = x / (taps / 2);
                const double window = std::fabs(u) < 1. ? bessel(beta * std::sqrt(1. - u * u)) / norm : 0.;
                const double a = kPi * cut * x;
                const double v = cut * (std::fabs(a) < 1e-9 ? 1. : std::sin(a) / a) * window;
                row[k] = float(v);
                total += v;
            }
            for (int k = 0; k < taps; ++k)
                row[k] = float(row[k] / total);
        }
        in.assign(size_t(taps / 2 - 1) * 2, 0.f); // so that the first output lines up with the first input
        used = 0;
        at = 0.;
    }
    // appends up to about `frames` of 48 kHz stereo to out; false once the source is spent
    bool pull(Source& src, std::vector<float>& out, size_t frames) {
        if (bypass) {
            const size_t old = out.size();
            out.resize(old + frames * 2);
            const size_t n = src.read(out.data() + old, frames);
            out.resize(old + n * 2);
            return n > 0;
        }
        const size_t need = size_t(double(frames) * step) + size_t(taps) + 2;
        in.erase(in.begin(), in.begin() + ptrdiff_t(used * 2));
        used = 0;
        bool more = true;
        if (in.size() / 2 < need) {
            const size_t old = in.size(), want = need - old / 2;
            in.resize(old + want * 2);
            const size_t n = src.read(in.data() + old, want);
            in.resize(old + n * 2);
            if (!n) {
                in.resize(old + size_t(taps / 2) * 2, 0.f); // flush the filter
                more = false;
            }
        }
        const size_t have = in.size() / 2;
        for (size_t made = 0; made < frames; ++made) {
            const size_t i = size_t(at);
            if (i + size_t(taps) > have)
                break;
            const double phase = (at - double(i)) * phases;
            const int p = int(phase);
            const float f = float(phase - p);
            const float* a = &table[size_t(p) * size_t(taps)];
            const float* b = a + taps;
            float l = 0.f, r = 0.f;
            for (int k = 0; k < taps; ++k) {
                const float c = a[k] + (b[k] - a[k]) * f;
                l += c * in[(i + size_t(k)) * 2];
                r += c * in[(i + size_t(k)) * 2 + 1];
            }
            out.push_back(l);
            out.push_back(r);
            at += step;
        }
        used = std::min(have, size_t(at));
        at -= double(used);
        return more;
    }
};

// ------------------------------------------------------------------ loudness

// Gated K-weighted loudness after ITU-R BS.1770, in blocks of 400 ms, a little at a time.
struct Scan {
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x[2] = {0, 0}, y[2] = {0, 0};
        double run(double in) {
            const double out = b0 * in + b1 * x[0] + b2 * x[1] - a1 * y[0] - a2 * y[1];
            x[1] = x[0], x[0] = in;
            y[1] = y[0], y[0] = out;
            return out;
        }
    };
    fs::path path;
    std::unique_ptr<Source> src;
    Biquad shelf[2], high[2];
    std::vector<float> buffer;
    std::vector<double> blocks;
    double sum = 0., all = 0.;
    size_t in = 0, total = 0, block = 0;
    float peak = 0.f;

    bool start(const Where& w) {
        *this = Scan{};
        path = w.path;
        src = open(w);
        if (!src)
            return false;
        const double fsr = src->rate;
        double k = std::tan(kPi * 1681.974450955533 / fsr), q = .7071752369554196;
        const double vh = std::pow(10., 3.999843853973347 / 20.), vb = std::pow(vh, .4996667741545416);
        double a0 = 1. + k / q + k * k;
        Biquad s;
        s.b0 = (vh + vb * k / q + k * k) / a0, s.b1 = 2. * (k * k - vh) / a0, s.b2 = (vh - vb * k / q + k * k) / a0;
        s.a1 = 2. * (k * k - 1.) / a0, s.a2 = (1. - k / q + k * k) / a0;
        k = std::tan(kPi * 38.13547087602444 / fsr), q = .5003270373238773;
        a0 = 1. + k / q + k * k;
        Biquad h;
        h.b0 = 1., h.b1 = -2., h.b2 = 1., h.a1 = 2. * (k * k - 1.) / a0, h.a2 = (1. - k / q + k * k) / a0;
        shelf[0] = shelf[1] = s;
        high[0] = high[1] = h;
        block = size_t(.4 * fsr);
        return true;
    }
    // true when the file is finished
    bool step() {
        constexpr size_t n = 4096;
        buffer.resize(n * 2);
        const size_t got = src->read(buffer.data(), n);
        for (size_t i = 0; i < got; ++i) {
            for (int c = 0; c < 2; ++c) {
                const float x = buffer[i * 2 + size_t(c)];
                peak = std::max(peak, std::fabs(x));
                const double y = high[c].run(shelf[c].run(x));
                sum += y * y;
                all += y * y;
            }
            ++total;
            if (++in == block) {
                blocks.push_back(sum / double(block));
                sum = 0.;
                in = 0;
            }
        }
        return got < n || total > size_t(src->rate) * 900;
    }
    double lufs() const {
        const auto loud = [](double p) { return -.691 + 10. * std::log10(p + 1e-20); };
        if (blocks.empty())
            return total ? loud(all / double(total)) : -70.;
        double gate = -70.;
        double mean = 0.;
        for (int pass = 0; pass < 2; ++pass) {
            double s = 0.;
            size_t n = 0;
            for (double p : blocks)
                if (loud(p) > gate)
                    s += p, ++n;
            if (!n)
                return -70.;
            mean = s / double(n);
            gate = loud(mean) - 10.;
        }
        return loud(mean);
    }
};

struct Level {
    double lufs = -70., peak = 0.;
    // never boosts into clipping; near silence is left alone
    float gain() const {
        if (lufs <= -60.)
            return 1.f;
        double g = std::pow(10., std::clamp(kTarget - lufs, -16., 10.) / 20.);
        if (g > 1.)
            g = std::min(g, std::max(1., .98 / std::max(1e-3, peak)));
        return float(g);
    }
};

// ---------------------------------------------------------------------- tags

inline void utf8(std::string& s, uint32_t c) {
    if (c < 0x80)
        s += char(c);
    else if (c < 0x800)
        s += char(0xc0 | c >> 6), s += char(0x80 | (c & 63));
    else if (c < 0x10000)
        s += char(0xe0 | c >> 12), s += char(0x80 | (c >> 6 & 63)), s += char(0x80 | (c & 63));
    else
        s += char(0xf0 | c >> 18), s += char(0x80 | (c >> 12 & 63)), s += char(0x80 | (c >> 6 & 63)),
            s += char(0x80 | (c & 63));
}
inline bool validUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        const int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n < 0 || i + size_t(n) >= s.size())
            return false;
        for (int k = 1; k <= n; ++k)
            if ((static_cast<unsigned char>(s[i + size_t(k)]) & 0xc0) != 0x80)
                return false;
        i += size_t(n) + 1;
    }
    return true;
}
inline std::string text(const unsigned char* p, size_t n) {
    std::string s;
    if (!n)
        return s;
    const int enc = *p++;
    --n;
    if (enc == 1 || enc == 2) {
        bool big = enc == 2;
        if (n >= 2 && ((p[0] == 0xff && p[1] == 0xfe) || (p[0] == 0xfe && p[1] == 0xff)))
            big = p[0] == 0xfe, p += 2, n -= 2;
        for (size_t i = 0; i + 1 < n; i += 2) {
            uint32_t c = big ? p[i] << 8 | p[i + 1] : p[i + 1] << 8 | p[i];
            if (!c)
                break;
            if (c >= 0xd800 && c < 0xdc00 && i + 3 < n) {
                const uint32_t d = big ? p[i + 2] << 8 | p[i + 3] : p[i + 3] << 8 | p[i + 2];
                c = 0x10000 + ((c - 0xd800) << 10) + (d - 0xdc00);
                i += 2;
            }
            utf8(s, c);
        }
    } else {
        size_t len = 0;
        while (len < n && p[len])
            ++len;
        const std::string raw(reinterpret_cast<const char*>(p), len);
        if (enc == 3 && validUtf8(raw))
            s = raw;
        else
            for (unsigned char c : raw)
                utf8(s, c);
    }
    while (!s.empty() && static_cast<unsigned char>(s.back()) <= ' ')
        s.pop_back();
    return s;
}
inline void id3(const fs::path& path, std::string& title, std::string& artist) {
    FILE* f = openFile(path);
    if (!f)
        return;
    unsigned char h[10];
    if (std::fread(h, 1, 10, f) == 10 && !std::memcmp(h, "ID3", 3) && h[3] >= 2 && h[3] <= 4) {
        const int version = h[3];
        size_t size = size_t(h[6] & 127) << 21 | size_t(h[7] & 127) << 14 | size_t(h[8] & 127) << 7 | (h[9] & 127);
        std::vector<unsigned char> tag(std::min<size_t>(size, 1 << 20)); // text comes before any large picture, usually
        tag.resize(std::fread(tag.data(), 1, tag.size(), f));
        if (h[5] & 0x80) { // unsynchronisation
            size_t w = 0;
            for (size_t i = 0; i < tag.size(); ++i) {
                tag[w++] = tag[i];
                if (tag[i] == 0xff && i + 1 < tag.size() && tag[i + 1] == 0)
                    ++i;
            }
            tag.resize(w);
        }
        size_t at = 0;
        const auto big = [&](size_t i, int n, int bits) {
            size_t v = 0;
            for (int k = 0; k < n; ++k)
                v = v << bits | (tag[i + size_t(k)] & ((1 << bits) - 1));
            return v;
        };
        if (version > 2 && (h[5] & 0x40) && tag.size() >= 4) // extended header
            at = version == 4 ? big(0, 4, 7) : big(0, 4, 8) + 4;
        const size_t head = version == 2 ? 6 : 10;
        const int idLen = version == 2 ? 3 : 4;
        while (at + head <= tag.size() && tag[at]) {
            const size_t len = version == 2 ? big(at + 3, 3, 8) : big(at + 4, 4, version == 4 ? 7 : 8);
            if (len > tag.size() - at - head)
                break;
            const std::string id(reinterpret_cast<const char*>(&tag[at]), size_t(idLen));
            if (id == "TIT2" || id == "TT2")
                title = text(&tag[at + head], len);
            else if (id == "TPE1" || id == "TP1")
                artist = text(&tag[at + head], len);
            at += head + len;
        }
    }
    std::fclose(f);
}
inline void comments(const fs::path& path, std::string& title, std::string& artist) {
    FILE* f = openFile(path);
    if (!f)
        return;
    int error = 0;
    stbv::stb_vorbis* v = stbv::stb_vorbis_open_file(f, 1, &error, nullptr);
    if (!v)
        return;
    const stbv::stb_vorbis_comment c = stbv::stb_vorbis_get_comment(v);
    for (int i = 0; i < c.comment_list_length; ++i) {
        std::string s = c.comment_list[i];
        const size_t eq = s.find('=');
        if (eq == std::string::npos || !validUtf8(s))
            continue;
        std::string key = s.substr(0, eq);
        for (char& ch : key)
            ch = char(std::toupper(static_cast<unsigned char>(ch)));
        if (key == "TITLE")
            title = s.substr(eq + 1);
        else if (key == "ARTIST")
            artist = s.substr(eq + 1);
    }
    stbv::stb_vorbis_close(v);
}
// underscores (and dashes) to spaces, each word capitalised
inline std::string words(std::string s) {
    bool start = true;
    for (char& c : s) {
        if (c == '-' || c == '_')
            c = ' ';
        if (start && static_cast<unsigned char>(c) < 128)
            c = char(std::toupper(static_cast<unsigned char>(c)));
        start = c == ' ';
    }
    return s;
}
// "artist - title", or a Pixabay download name: artist-title-words-123456
inline void fromName(const fs::path& path, std::string& title, std::string& artist) {
    const auto u = path.stem().u8string();
    std::string s(u.begin(), u.end()), by;
    const size_t spaced = s.find(" - ");
    if (spaced != std::string::npos && spaced > 0 && spaced + 3 < s.size()) {
        by = s.substr(0, spaced);
        s = s.substr(spaced + 3);
    } else {
        size_t end = s.size();
        while (end && std::isdigit(static_cast<unsigned char>(s[end - 1])))
            --end;
        const bool download = s.size() - end >= 4 && end > 1 && (s[end - 1] == '-' || s[end - 1] == '_');
        const bool slug = s.find(' ') == std::string::npos;
        if (download)
            s.resize(end - 1);
        const size_t dash = s.find('-');
        if (download && slug && dash != std::string::npos && dash > 0 && dash + 1 < s.size()) {
            by = words(s.substr(0, dash)); // a name beginning with a digit (331music) stays as written
            s = s.substr(dash + 1);
        }
        if (slug)
            s = words(s);
    }
    if (title.empty())
        title = s;
    if (artist.empty())
        artist = by;
}

// tracks.txt beside the music, one per line: file.mp3 | Title | Artist
struct Label {
    std::string title, artist;
    bool hasTitle = false, hasArtist = false;
};
inline std::string lower(std::string s) {
    for (char& c : s)
        if (static_cast<unsigned char>(c) < 128)
            c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
inline std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
inline std::map<std::string, Label> labels(const fs::path& file) {
    std::map<std::string, Label> found;
    FILE* f = openFile(file);
    if (!f)
        return found;
    std::string all(1 << 16, '\0');
    all.resize(std::fread(&all[0], 1, all.size(), f));
    std::fclose(f);
    if (all.compare(0, 3, "\xef\xbb\xbf") == 0)
        all.erase(0, 3);
    for (size_t at = 0; at < all.size();) {
        size_t end = all.find('\n', at);
        if (end == std::string::npos)
            end = all.size();
        const std::string line = all.substr(at, end - at);
        at = end + 1;
        const size_t one = line.find('|');
        if (one == std::string::npos || line[0] == '#' || !validUtf8(line))
            continue;
        const size_t two = line.find('|', one + 1);
        Label l;
        l.title = trimmed(line.substr(one + 1, two == std::string::npos ? two : two - one - 1));
        l.hasTitle = !l.title.empty();
        if (two != std::string::npos)
            l.artist = trimmed(line.substr(two + 1)), l.hasArtist = true;
        found[lower(trimmed(line.substr(0, one)))] = l;
    }
    return found;
}

struct Track {
    fs::path path;
    Label label;
    std::string name; // the file's own, bare, UTF-8: what the settings keep
    fs::path pack;    // as in Where
    uint64_t offset = 0, size = 0;
    Where where() const { return {path, pack, offset, size}; }
};

// The running order is by file name, whatever the capitals. It is the same every time the game is opened, so it can go on
// after the last song heard, even if that file has gone since
inline bool before(const std::string& a, const std::string& b) {
    const std::string x = lower(a), y = lower(b);
    return x != y ? x < y : a < b;
}
// The place just before the one to play first. `t` is the pack's songs and then the folder's, each in name order, `packs`
// of the first. After the song called `last`; if that has gone, after the last name not past it, among the pack's when
// there is a pack. -1: from the top
inline int resumeAt(const std::vector<Track>& t, int packs, const std::string& last) {
    if (last.empty())
        return -1;
    for (size_t i = 0; i < t.size(); ++i)
        if (lower(t[i].name) == lower(last))
            return int(i);
    const int n = packs ? packs : int(t.size());
    int at = -1;
    while (at + 1 < n && before(t[size_t(at + 1)].name, last))
        ++at;
    return at;
}

// music.dat: "DHM1", u32 count; for each song u16 length + file name, u16 length + title, u16 length + artist (all UTF-8),
// u64 offset from the start of the file, u64 size; then the songs' bytes. Little endian (windows/tools/musicpack.py).
// Anything wrong with it and there is no pack: empty
inline std::vector<Track> readPack(const fs::path& file) {
    std::vector<Track> out;
    FILE* f = openFile(file);
    if (!f)
        return out;
    const uint64_t length = fileSize(f);
    bool ok = seekTo(f, 0);
    auto number = [&](int bytes) {
        unsigned char b[8] = {};
        ok = ok && std::fread(b, 1, size_t(bytes), f) == size_t(bytes);
        uint64_t v = 0;
        for (int i = bytes - 1; i >= 0; --i)
            v = v << 8 | b[i];
        return v;
    };
    auto word = [&] {
        std::string s(size_t(number(2)), '\0');
        ok = ok && (s.empty() || std::fread(&s[0], 1, s.size(), f) == s.size()) && validUtf8(s);
        return ok ? s : std::string();
    };
    const uint32_t magic = uint32_t(number(4)), count = uint32_t(number(4));
    ok = ok && magic == 0x314d4844u && count <= 4096; // "DHM1"
    for (uint32_t i = 0; ok && i < count; ++i) {
        Track t;
        t.name = word();
        t.label.title = word();
        t.label.artist = word();
        t.offset = number(8);
        t.size = number(8);
        ok = ok && t.offset <= length && t.size <= length - t.offset && t.size > 0 && t.size < (1u << 28);
        if (!ok)
            break;
        t.name = t.name.substr(t.name.find_last_of("/\\") + 1); // bare names only
        t.label.hasTitle = !t.label.title.empty();
        t.label.hasArtist = !t.label.artist.empty();
        t.pack = file;
        t.path = file / fs::u8path(t.name);
        if (!t.name.empty() && t.name.find('\0') == std::string::npos && playable(t.path))
            out.push_back(std::move(t));
    }
    std::fclose(f);
    if (!ok)
        out.clear();
    return out;
}
// a file name as the settings file can hold it: plain letters, anything else written as %XX
inline std::string packName(const std::string& s) {
    static const char* const HEX = "0123456789ABCDEF";
    std::string o;
    for (unsigned char c : s)
        if (c > 32 && c < 127 && c != '%' && c != '"' && c != '\'')
            o += char(c);
        else
            o += '%', o += HEX[c >> 4], o += HEX[c & 15];
    return o;
}
inline std::string unpackName(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] == '%' && i + 2 < s.size())
            o += char(std::strtol(s.substr(i + 1, 2).c_str(), nullptr, 16)), i += 2;
        else
            o += s[i];
    return o;
}

struct Deck {
    Track track;
    std::unique_ptr<Source> src;
    Resampler rs;
    std::vector<float> fifo; // 48 kHz stereo, from `at`
    size_t at = 0, overlap = kFade; // overlap: how long before the end the next one starts
    bool done = false, leaving = false;
    double fade = 0., rate = 1. / kRate; // fade: 0..1, equal power
    float gain = .8f;
    size_t queued() const { return (fifo.size() - at) / 2; }
    void top(size_t frames) {
        if (at > 65536) {
            fifo.erase(fifo.begin(), fifo.begin() + ptrdiff_t(at));
            at = 0;
        }
        int dry = 0;
        while (!done && queued() < frames && dry < 4) {
            const size_t before = queued();
            done = !rs.pull(*src, fifo, 4096);
            dry = queued() == before ? dry + 1 : 0;
        }
        if (dry >= 4)
            done = true;
    }
};

} // namespace music_detail

class Music : public SnowMusic {
  public:
    Music() : ring_(new float[music_detail::kRing * 2]()) {
        worker_ = std::thread([this] { run(); });
    }
    ~Music() override {
        quit_ = true;
        worker_.join();
    }
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;

    // ------------------------------------------------------------ main thread
    // the song last heard when the game was closed: the first one played is the next after it. Before setFolder
    void resumeAfter(std::string name) {
        std::lock_guard<std::mutex> lock(mutex_);
        resume_ = std::move(name);
    }
    void setFolder(std::wstring folder) {
        std::lock_guard<std::mutex> lock(mutex_);
        folder_ = std::move(folder);
        ++generation_;
    }
    void on(bool yes) { on_.store(yes, std::memory_order_relaxed); }
    void next() { forward_.fetch_add(1, std::memory_order_relaxed); }
    void previous() { back_.fetch_add(1, std::memory_order_relaxed); }
    int count() const { return count_.load(std::memory_order_relaxed); }

    // What is being heard now. False when there is nothing to name. `file`: its file's name
    bool nowPlaying(std::string& title, std::string& artist, float& sinceStart, std::string* file = nullptr) {
        std::lock_guard<std::mutex> lock(mutex_);
        const uint64_t played = tail_.load(std::memory_order_acquire);
        while (marks_.size() > 1 && marks_[1].start <= played)
            marks_.pop_front();
        if (!on_.load(std::memory_order_relaxed) || marks_.empty() || marks_[0].start > played)
            return false;
        title = marks_[0].title;
        artist = marks_[0].artist;
        if (file)
            *file = marks_[0].file;
        sinceStart = float(double(played - marks_[0].start) / music_detail::kRate);
        return true;
    }

    // Once a frame. mode: 0 title, 1 riding, 2 paused, 3 results. landing: 0..1 on the frame of touching down.
    void scene(int mode, bool bigAir, float landing, float speed, float dt) {
        (void)dt; // all smoothing is done in the audio thread, at its own rate
        mode_.store(mode, std::memory_order_relaxed);
        air_.store(bigAir && mode == 1, std::memory_order_relaxed);
        speed_.store(std::isfinite(speed) ? speed : 0.f, std::memory_order_relaxed);
        if (landing > 0.f && mode != 2)
            landed_.store(std::min(1.f, landing), std::memory_order_relaxed);
    }

    // ----------------------------------------------------------- audio thread
    void control(float duck) noexcept override {
        using namespace snowaudio_detail;
        const int mode = mode_.load(std::memory_order_relaxed);
        const bool air = air_.load(std::memory_order_relaxed), paused = mode == 2;
        airS_ += ((air ? 1. : 0.) - airS_) * lag(air ? .25 : .09);
        pauseS_ += ((paused ? 1. : 0.) - pauseS_) * lag(.09);
        recent_ = std::max(airS_, recent_ * (1. - lag(.5)));
        const double hit = landed_.exchange(0.f, std::memory_order_relaxed);
        lift_ = std::max(lift_ * (1. - lag(.6)), hit * std::min(1., 2. * recent_));
        liftS_ += (lift_ - liftS_) * lag(.04);
        const double fast = bound(speed_.load(std::memory_order_relaxed) / 18., 0., 1.);
        pace_ += ((mode == 1 ? .94 + .06 * fast : mode == 3 ? .9 : 1.) - pace_) * lag(.4);

        double hz = std::log(19000.);
        hz = mix(hz, std::log(1100.), airS_);
        hz = mix(hz, std::log(550.), pauseS_);
        const double thin = 20. * std::pow(13., airS_ * (1. - pauseS_));
        for (int c = 0; c < 2; ++c) {
            low_[c].tune(std::exp(hz), .707);
            high_[c].tune(thin, .707);
        }
        wet_ = bound(4. * std::max(airS_, pauseS_), 0., 1.);
        gain_.target = pace_ * mix(1., .8, airS_) * mix(1., .42, pauseS_) * std::pow(10., .125 * liftS_) *
                       bound(double(duck), 0., 1.);
    }

    void tick(float& l, float& r) noexcept override {
        using namespace music_detail;
        const uint64_t tail = tail_.load(std::memory_order_relaxed);
        const uint64_t avail = head_.load(std::memory_order_acquire) - tail;
        if (avail < 1536)
            starved_ = true;
        else if (avail >= 4096)
            starved_ = false;
        const bool wanted = on_.load(std::memory_order_relaxed) && !starved_;
        // 20 ms out when the decoder falls behind, a quarter of a second when switched off or back on
        if (wanted)
            gate_ = std::min(1., gate_ + 1. / (.25 * kRate));
        else
            gate_ = std::max(0., gate_ - 1. / (starved_ ? 1024. : .25 * kRate));
        const double g = gain_.tick();
        double out[2] = {0., 0.};
        if ((wanted || gate_ > 0.) && avail > 0) {
            const float* p = &ring_[(tail % kRing) * 2];
            const double e = snowaudio_detail::ease(gate_) * g;
            for (int c = 0; c < 2; ++c) {
                const double x = p[c];
                double y = x;
                double band, lowpass;
                low_[c].run(x, band, lowpass);
                y = high_[c].high(lowpass);
                out[c] = (x + (y - x) * wet_) * e;
            }
            tail_.store(tail + 1, std::memory_order_release);
        }
        l = float(out[0]);
        r = float(out[1]);
    }

  private:
    struct Mark {
        uint64_t start;
        std::string title, artist, file;
    };

    // shared
    std::unique_ptr<float[]> ring_;
    std::atomic<uint64_t> head_{0}, tail_{0};
    std::atomic<bool> quit_{false}, on_{true}, air_{false};
    std::atomic<int> mode_{0}, forward_{0}, back_{0}, count_{0};
    std::atomic<float> landed_{0.f}, speed_{0.f};
    std::mutex mutex_; // folder_ and marks_: main and decoder threads only
    std::wstring folder_;
    std::string resume_;
    int generation_ = 0;
    std::deque<Mark> marks_;

    // audio thread
    snowaudio_detail::Svf low_[2], high_[2];
    snowaudio_detail::Glide gain_;
    double airS_ = 0., pauseS_ = 0., recent_ = 0., lift_ = 0., liftS_ = 0., pace_ = 1., wet_ = 0., gate_ = 0.;
    bool starved_ = true;

    // decoder thread
    std::thread worker_;
    std::vector<music_detail::Track> tracks_;
    int at_ = -1; // the song now on, in tracks_, which are in running order
    std::set<music_detail::fs::path> bad_;
    std::map<music_detail::fs::path, music_detail::Level> levels_;
    std::vector<std::unique_ptr<music_detail::Deck>> decks_;
    music_detail::Scan scan_;
    bool scanning_ = false;

    // The pack beside the folder first (music.dat), then what is in the folder and in its folder `menu`: one list, played
    // in menus and on the hill alike. A file name is taken once. Returns how many came from the pack
    int gather(const music_detail::fs::path& folder) {
        using namespace music_detail;
        const auto byName = [](const Track& a, const Track& b) { return before(a.name, b.name); };
        std::vector<Track> pack = readPack(folder.parent_path() / "music.dat");
        std::sort(pack.begin(), pack.end(), byName);
        list(folder, false);
        std::sort(tracks_.begin(), tracks_.end(), byName);
        std::set<std::string> taken;
        std::vector<Track> all;
        int packs = 0;
        for (auto* from : {&pack, &tracks_})
            for (Track& t : *from)
                if (taken.insert(lower(t.name)).second) {
                    packs += from == &pack;
                    all.push_back(std::move(t));
                }
        tracks_ = std::move(all);
        return packs;
    }
    void list(const music_detail::fs::path& dir, bool menu) {
        namespace fs = music_detail::fs;
        std::error_code e;
        std::vector<fs::path> found;
        for (fs::directory_iterator it(dir, e), end; !e && it != end; it.increment(e)) {
            std::error_code e2;
            if (it->is_regular_file(e2) && music_detail::playable(it->path()))
                found.push_back(it->path());
            else if (!menu && it->is_directory(e2)) {
                std::string name;
                const fs::path leaf = it->path().filename();
                for (auto ch : leaf.native())
                    name += ch < 128 ? char(std::tolower(int(ch))) : '?';
                if (name == "menu")
                    list(it->path(), true);
            }
        }
        auto names = music_detail::labels(dir / "tracks.txt");
        if (menu) // the list beside the other songs may name these too
            names.merge(music_detail::labels(dir.parent_path() / "tracks.txt"));
        for (auto& p : found) {
            const auto u = p.filename().u8string();
            const std::string file(u.begin(), u.end());
            const auto l = names.find(music_detail::lower(file));
            tracks_.push_back({p, l == names.end() ? music_detail::Label{} : l->second, file});
        }
    }

    int usable() const {
        int n = 0;
        for (const auto& t : tracks_)
            n += !bad_.count(t.path);
        return n;
    }
    // `step` songs on from where we are, past those that will not play; -1 when none will
    int along(int step) const {
        const int n = int(tracks_.size());
        for (int k = 0, i = at_; k < n; ++k) {
            i = i < 0 ? (step < 0 ? n - 1 : 0) : (i + step + n) % n;
            if (!bad_.count(tracks_[size_t(i)].path))
                return i;
        }
        return -1;
    }

    std::unique_ptr<music_detail::Deck> load(size_t index) {
        using namespace music_detail;
        auto d = std::make_unique<Deck>();
        d->track = tracks_[index];
        // Nothing is playing, so there is time to measure first and open at the right level.
        if (decks_.empty() && !levels_.count(d->track.path)) {
            Scan first;
            if (first.start(d->track.where())) {
                bool whole = false;
                while (!quit_ && !(whole = first.step())) {
                }
                if (whole)
                    levels_[first.path] = {first.lufs(), first.peak};
            }
        }
        d->src = music_detail::open(d->track.where());
        if (d->src) {
            d->rs.set(d->src->rate);
            d->top(kFade + kChunk);
        }
        if (!d->src || (d->done && d->queued() < size_t(kRate))) { // broken, empty or a blip
            bad_.insert(d->track.path);
            count_ = usable();
            return nullptr;
        }
        if (d->done) // shorter than the crossfade itself
            d->overlap = d->queued() / 3;
        const auto level = levels_.find(d->track.path);
        if (level != levels_.end())
            d->gain = level->second.gain();
        return d;
    }

    // Brings in another track over `fade` frames. step: 1 onwards, -1 back.
    bool change(int step, size_t fade) {
        using namespace music_detail;
        std::unique_ptr<Deck> d;
        for (int tries = 0; tries < 8 && !d; ++tries) { // one that will not open is marked bad, and passed over
            const int i = along(step);
            if (i < 0)
                return false;
            d = load(size_t(i));
            if (d)
                at_ = i;
        }
        if (!d)
            return false;
        const bool first = decks_.empty();
        for (auto& old : decks_) {
            old->leaving = true;
            old->rate = 1. / double(std::max<size_t>(fade, 480));
        }
        d->rate = 1. / double(std::max<size_t>(first ? kRate / 2 : fade, 480));
        Mark mark{head_.load(std::memory_order_relaxed), {}, {}, d->track.name};
        const std::string e = extension(d->track.path);
        if (e == ".mp3")
            id3(d->track.path, mark.title, mark.artist);
        else if (e == ".ogg")
            comments(d->track.path, mark.title, mark.artist);
        fromName(d->track.path, mark.title, mark.artist);
        if (d->track.label.hasTitle)
            mark.title = d->track.label.title;
        if (d->track.label.hasArtist)
            mark.artist = d->track.label.artist;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            marks_.push_back(std::move(mark));
            while (marks_.size() > 32)
                marks_.pop_front();
        }
        decks_.push_back(std::move(d));
        if (decks_.size() > 4) // skipping very fast: the oldest is all but gone
            decks_.erase(decks_.begin());
        return true;
    }

    // one stretch of the mix into the ring
    void produce() {
        using namespace music_detail;
        float mixed[kChunk * 2] = {};
        for (auto& d : decks_) {
            d->top((d->leaving ? 0 : kFade) + kChunk);
            const auto level = levels_.find(d->track.path);
            const float target = level != levels_.end() ? level->second.gain() : .8f;
            const size_t n = std::min<size_t>(kChunk, d->queued());
            for (size_t i = 0; i < n; ++i) {
                d->fade = std::clamp(d->fade + (d->leaving ? -d->rate : d->rate), 0., 1.);
                if ((i & 31) == 0) // at most about 4 dB a second
                    d->gain *= std::clamp(target / d->gain, .9997f, 1.0003f);
                const float g = float(std::sin(.5 * kPi * d->fade)) * d->gain;
                mixed[i * 2] += d->fifo[d->at] * g;
                mixed[i * 2 + 1] += d->fifo[d->at + 1] * g;
                d->at += 2;
            }
        }
        const uint64_t head = head_.load(std::memory_order_relaxed);
        for (int i = 0; i < kChunk; ++i) {
            float* p = &ring_[((head + uint64_t(i)) % kRing) * 2];
            p[0] = mixed[i * 2];
            p[1] = mixed[i * 2 + 1];
        }
        head_.store(head + kChunk, std::memory_order_release);
        for (size_t i = 0; i < decks_.size();) {
            Deck& d = *decks_[i];
            if ((d.leaving && d.fade <= 0.) || (d.done && !d.queued()))
                decks_.erase(decks_.begin() + ptrdiff_t(i));
            else
                ++i;
        }
    }

    // loudness of the current track, then the next, then the rest, in spare moments
    bool measure() {
        using namespace music_detail;
        if (scanning_ && !decks_.empty() && scan_.path != decks_.back()->track.path &&
            !levels_.count(decks_.back()->track.path))
            scanning_ = false; // what is playing comes first
        if (!scanning_) {
            const Track* want = nullptr;
            const auto fresh = [&](size_t i) { return !levels_.count(tracks_[i].path) && !bad_.count(tracks_[i].path); };
            if (!decks_.empty() && !levels_.count(decks_.back()->track.path))
                want = &decks_.back()->track;
            if (!want) {
                const int i = tracks_.empty() ? -1 : along(1);
                if (i >= 0 && fresh(size_t(i)))
                    want = &tracks_[size_t(i)];
            }
            for (size_t i = 0; !want && i < tracks_.size(); ++i)
                if (fresh(i))
                    want = &tracks_[i];
            if (!want)
                return false;
            if (!scan_.start(want->where())) {
                bad_.insert(want->path);
                count_ = usable();
                return true;
            }
            scanning_ = true;
        }
        if (scan_.step()) {
            levels_[scan_.path] = {scan_.lufs(), scan_.peak};
            scan_.src.reset();
            scanning_ = false;
        }
        return true;
    }

    void run() {
        using namespace music_detail;
        int seen = 0, forward = 0, back = 0;
        int failed = 0; // passes without anything to play
        while (!quit_) {
            std::wstring folder;
            std::string resume;
            int generation;
            {
                std::lock_guard<std::mutex> lock(mutex_);
                generation = generation_;
                if (generation != seen)
                    folder = folder_, resume = resume_;
            }
            bool fresh = false;
            try { // a folder of odd files must never take the game down
                if (generation != seen) {
                    seen = generation;
                    tracks_.clear();
                    bad_.clear();
                    scanning_ = false;
                    scan_.src.reset();
                    for (auto& d : decks_) {
                        d->leaving = true;
                        d->rate = 1. / (.5 * kRate);
                    }
                    at_ = -1;
                    if (!folder.empty()) {
                        const int packs = gather(fs::path(folder));
                        at_ = resumeAt(tracks_, packs, resume);
                    }
                    count_ = int(tracks_.size());
                    failed = 0;
                    fresh = true;
                    std::lock_guard<std::mutex> lock(mutex_);
                    marks_.clear();
                }
                const int f = forward_.load(std::memory_order_relaxed), b = back_.load(std::memory_order_relaxed);
                const Deck* current = decks_.empty() || decks_.back()->leaving ? nullptr : decks_.back().get();
                if (!tracks_.empty() && failed < 3) {
                    bool ok = true;
                    if (!current)
                        ok = change(1, fresh ? kRate / 2 : 480);
                    else if (b != back)
                        ok = change(-1, kRate);
                    else if (f != forward)
                        ok = change(1, kRate);
                    else if (current->done && current->queued() <= current->overlap)
                        ok = change(1, current->queued());
                    failed = ok ? 0 : failed + 1;
                }
                forward = f;
                back = b;

                const uint64_t used = head_.load(std::memory_order_relaxed) - tail_.load(std::memory_order_acquire);
                if (!decks_.empty() && used + kChunk <= kFill) {
                    produce();
                    continue;
                }
                if (measure()) {
                    // what is playing is measured as fast as possible, the rest gently
                    const bool urgent = !decks_.empty() && !levels_.count(decks_.back()->track.path);
                    std::this_thread::sleep_for(std::chrono::milliseconds(urgent ? 0 : 2));
                    continue;
                }
            } catch (...) {
                decks_.clear();
                scanning_ = false;
                ++failed;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }
};

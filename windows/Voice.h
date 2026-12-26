// DOWNHILL for Windows - the announcer: short recorded lines from the voice folder, one at a time, over everything else.
//
// Threads: the public calls belong to the main thread, which decides what may be said (priority, how lately, how often).
// A worker decodes the folder once at the start. The audio callback (control / tick) reads the finished clips and one
// atomic: it never locks, allocates or touches the disk.
//
// Give it to the engine with SnowAudio::announcer(&voice). It must outlive the audio device, so declare it before the
// SnowAudio that plays it. Files are GROUP_N.ogg (or .mp3, .wav, .flac); tools/announcer.py lists and makes them, and a
// player's own file of the same name takes the place of the one that came with the game.
//
// There are two of them. Her takes are the files of the same names in voice/her; a line she has no file for is said by
// him. Every mountain has its caller (herMountain), unless the player has settled on one.
#pragma once

#include "Music.h" // the decoders and the resampler

#include <cctype>

class Voice : public SnowVoice {
  public:
    // CHAT and PLAY wait their turn; BIG (falls, the finish, huge tricks) does not; START and MENU lines also repeat freely
    enum Priority { IDLE, CHAT, PLAY, BIG, START, MENU };
    enum Chattiness { OFF, SOMETIMES, OFTEN };
    struct Clip {
        std::string name, group;
        std::vector<float> pcm; // 48 kHz mono, his
        std::vector<float> her; // and hers, empty if she has none
        double last = -1e9;     // main thread's
        const std::vector<float>& take(bool woman) const { return woman && !her.empty() ? her : pcm; }
        float seconds(bool woman = false) const { return float(take(woman).size()) / music_detail::kRate; }
    };
    enum Who { BY_MOUNTAIN, HIM, HER }; // the option, in this order

    // Who calls which mountain: hers are spread over the regions and from the easiest to the hardest. One not named here
    // (the player's own) is his
    static bool herMountain(const std::string& id) {
        static const char* const HERS[] = {"bruson",     "saasblue",    "ladole",      "lantern",     "gulch",       "skyhook",
                                           "moonpipe",   "cedarchute",  "larchbends",  "powderbirch", "ravenspines", "schistribs"};
        for (const char* h : HERS)
            if (id == h)
                return true;
        return false;
    }
    // the menus are his when it goes by the mountain
    static bool herTurn(int who, const std::string& mountain, bool menu) { return who == HER || (who == BY_MOUNTAIN && !menu && herMountain(mountain)); }

    Voice() = default;
    ~Voice() override {
        if (worker_.joinable())
            worker_.join();
    }
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;

    // ------------------------------------------------------------ main thread
    void load(std::wstring folder) {
        if (!worker_.joinable())
            worker_ = std::thread([this, folder = std::move(folder)] { read(folder); });
    }
    bool ready() const { return ready_.load(std::memory_order_acquire); }
    const std::vector<Clip>& clips() const { return clips_; } // only once ready()
    void volume(float v) { volume_.store(std::isfinite(v) ? std::clamp(v, 0.f, 1.f) : 0.f, std::memory_order_relaxed); }
    void chattiness(int c) {
        chat_ = c;
        if (c == OFF)
            hush();
    }
    void step(float dt) { now_ += std::clamp(double(dt), 0., 1.); } // once a frame: the clock the gaps are kept by
    void woman(bool w) { woman_ = w; } // who says the next line
    bool woman() const { return woman_; }
    bool speaking() const { return now_ < until_; }
    void hush() {
        if (speaking())
            send(0);
        until_ = now_;
    }

    // A line by name ("fall_3") or any take of a group ("fall"). False if it is not the moment for it, or there is none.
    bool log = false; // for a measurement: what he says, and when
    bool say(const std::string& id, int priority) {
        if (!ready() || chat_ == OFF)
            return false;
        if (chat_ == SOMETIMES && priority <= CHAT)
            return false;
        if (speaking() && !(priority > playing_ || (priority == playing_ && priority >= START)))
            return false;
        if (priority < BIG && now_ - line_ < (chat_ == OFTEN ? 5. : 12.))
            return false;
        std::vector<size_t> free;
        std::string group;
        for (size_t i = 0; i < clips_.size(); ++i) {
            const Clip& c = clips_[i];
            if (c.name != id && c.group != id)
                continue;
            group = c.group;
            if (priority >= START || now_ - c.last >= 20.)
                free.push_back(i);
        }
        if (free.empty())
            return false;
        if (const auto was = said_.find(group); was != said_.end() && free.size() > 1) // not the same one twice running
            free.erase(std::remove(free.begin(), free.end(), was->second), free.end());
        if (priority < START && groups_.count(group) && now_ - groups_[group] < gap(group))
            return false;
        // of those, one not heard for longest has the better chance
        std::sort(free.begin(), free.end(), [&](size_t a, size_t b) { return clips_[a].last < clips_[b].last; });
        const size_t pick = free[random_() % ((free.size() + 1) / 2)];
        if (log)
            fprintf(stderr, "voice: %.1f s  %s\n", now_, clips_[pick].name.c_str());
        Clip& c = clips_[pick];
        c.last = groups_[group] = now_;
        said_[group] = pick;
        saidName_ = c.name;
        if (priority <= BIG)
            line_ = now_;
        playing_ = priority;
        until_ = now_ + c.seconds(woman_);
        saidHer_ = woman_ && !c.her.empty();
        send((uint32_t(pick) + 1) | (saidHer_ ? kHers : 0u));
        return true;
    }

    const std::string& lastSaid() const { return saidName_; } // for the tests
    bool lastWasHers() const { return saidHer_; }

    // ----------------------------------------------------------- audio thread
    bool control() noexcept override {
        const uint32_t ask = ask_.load(std::memory_order_acquire);
        if (ask != seen_) {
            seen_ = ask;
            next_ = int(ask & (kHers - 1)) - 1;
            nextHer_ = (ask & kHers) != 0;
            if (at_ < 0)
                start();
            else if (!fading_)
                fading_ = kCut;
        }
        const float v = volume_.load(std::memory_order_relaxed);
        gain_ += (v * v - gain_) * .08f;
        return clip_ >= 0 && v > 0.f;
    }
    float tick() noexcept override {
        if (clip_ < 0)
            return 0.f;
        const std::vector<float>& pcm = clips_[size_t(clip_)].take(her_);
        float x = pcm[size_t(at_++)] * gain_;
        if (fading_) {
            x *= float(fading_) / kCut;
            if (!--fading_) {
                start();
                return x;
            }
        }
        if (at_ >= int(pcm.size())) {
            if (fading_)
                fading_ = 0, start();
            else
                clip_ = -1, at_ = -1;
        }
        return x;
    }

  private:
    static constexpr int kCut = music_detail::kRate * 30 / 1000; // a line cut off fades in this long

    static constexpr uint32_t kHers = 0x8000; // in ask_: her take of the clip

    void send(uint32_t what) { ask_.store(++serial_ << 16 | what, std::memory_order_release); }
    void start() noexcept {
        clip_ = next_;
        her_ = nextHer_;
        next_ = -1;
        at_ = clip_ < 0 ? -1 : 0;
    }
    static double gap(const std::string& group) {
        if (group == "fireworks")
            return 90.;
        if (group == "near" || group == "crowd")
            return 45.;
        if (group == "grind" || group == "switch" || group == "boost" || group == "landed" || group == "nitro" || group == "big_air")
            return 30.;
        if (group == "combo" || group == "combo_long" || group == "grind_long" || group == "last" || group == "idle")
            return 25.;
        if (group == "combo_mega" || group == "combo_max" || group == "pass" || group == "sketchy" || group == "gate" || group == "grab" || group == "rider_down" || group == "argy" || group == "shove" || group == "passed" || group == "item_box")
            return 14.;
        return 4.;
    }

    // every sound file of a folder by its name, the player's own taking ours' place
    static std::map<std::string, music_detail::fs::path> listed(const music_detail::fs::path& folder) {
        namespace fs = music_detail::fs;
        std::map<std::string, fs::path> files;
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end && files.size() < 1000; it.increment(error)) {
            const fs::path& p = it->path();
            if (!it->is_regular_file(error) || !music_detail::playable(p))
                continue;
            const auto u = p.stem().u8string();
            const std::string name = music_detail::lower(std::string(u.begin(), u.end()));
            if (!files.count(name) || music_detail::extension(p) != ".ogg") // the player's own, beside ours
                files[name] = p;
        }
        return files;
    }
    static std::vector<float> decode(const music_detail::fs::path& path) {
        std::vector<float> mono;
        auto src = music_detail::open(path);
        if (!src)
            return mono;
        music_detail::Resampler rs;
        rs.set(src->rate);
        std::vector<float> wide;
        while (wide.size() < size_t(music_detail::kRate) * 2 * 8 && rs.pull(*src, wide, 4096)) {
        }
        mono.resize(std::min(wide.size() / 2, size_t(music_detail::kRate) * 8));
        for (size_t i = 0; i < mono.size(); ++i)
            mono[i] = .5f * (wide[i * 2] + wide[i * 2 + 1]);
        return mono;
    }
    void read(const std::wstring& folder) {
        const music_detail::fs::path top(folder);
        const auto hers = listed(top / "her");
        for (const auto& [name, path] : listed(top)) {
            Clip c;
            c.pcm = decode(path);
            if (c.pcm.empty())
                continue;
            c.name = c.group = name;
            size_t end = c.group.size();
            while (end && std::isdigit(static_cast<unsigned char>(c.group[end - 1])))
                --end;
            if (end > 1 && end < c.group.size() && c.group[end - 1] == '_')
                c.group.resize(end - 1);
            if (const auto h = hers.find(name); h != hers.end())
                c.her = decode(h->second);
            clips_.push_back(std::move(c));
        }
        ready_.store(true, std::memory_order_release);
    }

    std::thread worker_;
    std::vector<Clip> clips_; // the worker's until ready_
    std::atomic<bool> ready_{false};
    std::atomic<uint32_t> ask_{0}; // a serial number above, the clip from 1 below (0: hush)
    std::atomic<float> volume_{1.f};

    // main thread
    int chat_ = OFTEN, playing_ = IDLE;
    uint32_t serial_ = 0;
    double now_ = 0., until_ = 0., line_ = -1e9;
    std::map<std::string, double> groups_;
    std::map<std::string, size_t> said_; // the take last heard of each group
    std::string saidName_;
    bool woman_ = false, saidHer_ = false;
    std::mt19937 random_{std::random_device{}()};

    // audio thread
    uint32_t seen_ = 0;
    int clip_ = -1, next_ = -1, at_ = -1, fading_ = 0;
    bool her_ = false, nextHer_ = false;
    float gain_ = 1.f;
};

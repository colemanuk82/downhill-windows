// DOWNHILL for Windows - the settings file, written behind the ride's back. Each write opens, rewrites and closes the whole file, some
// milliseconds at a time, so they queue up for a thread of their own. What is still waiting is read back from the queue, so nobody sees
// an old value, and finish() returns only when all of it is on the disc.
#pragma once
#include "Compat.h"
#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>

struct Saves {
    bool off = false; // nothing goes to the file: a scripted walk through the menus (--hidden-menu) leaves it as it found it
    ~Saves() { finish(); }
    void put(const std::wstring& file, const std::wstring& key, const std::wstring& value) {
        if (off)
            return;
        std::lock_guard<std::mutex> g(m);
        line.push_back({file, key, value});
        newest[key] = {value, ++count};
        if (!t.joinable()) {
            stop = false;
            t = std::thread([this] { work(); });
        }
        cv.notify_one();
    }
    bool waiting(const std::wstring& key, std::wstring& value) const {
        std::lock_guard<std::mutex> g(m);
        const auto i = newest.find(key);
        if (i == newest.end())
            return false;
        value = i->second.first;
        return true;
    }
    void finish() { // everything written; more may follow
        {
            std::lock_guard<std::mutex> g(m);
            stop = true;
        }
        cv.notify_one();
        if (t.joinable())
            t.join();
    }

private:
    struct One {
        std::wstring file, key, value;
    };
    void work() {
        std::unique_lock<std::mutex> g(m);
        while (true) {
            cv.wait(g, [this] { return stop || !line.empty(); });
            if (line.empty())
                return;
            const One q = line.front();
            line.pop_front();
            const uint64_t last = newest[q.key].second;
            g.unlock();
            for (int tries = 0; tries < 20 && !WritePrivateProfileStringW(L"Downhill", q.key.c_str(), q.value.c_str(), q.file.c_str()); tries++)
                Sleep(25); // somebody else has the file open
            g.lock();
            bool more = false;
            for (auto& w : line)
                more |= w.key == q.key;
            if (!more && newest[q.key].second == last)
                newest.erase(q.key);
        }
    }
    mutable std::mutex m;
    std::condition_variable cv;
    std::deque<One> line;
    std::map<std::wstring, std::pair<std::wstring, uint64_t>> newest;
    uint64_t count = 0;
    std::thread t;
    bool stop = false;
};

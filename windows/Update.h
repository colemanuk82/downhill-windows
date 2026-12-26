// DOWNHILL for Windows - new versions. GitHub is asked for the latest release, at most twice a day; nothing about the player is sent.
// Nothing is fetched or run without a yes: the setup file must come from GitHub over HTTPS, have the name expected and match the
// SHA-256 GitHub gives for it. Everything that comes back is treated as somebody else's text. The card is drawn in UpdateCard.h.
#pragma once
#include "Compat.h"
#include "Version.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace upd {

inline constexpr const char* LATEST = "https://api.github.com/repos/colemanuk82/downhill-windows/releases/latest";
inline constexpr const char* DOWNLOADS = "https://github.com/colemanuk82/downhill-windows/releases/download/";
inline constexpr const wchar_t* PAGE = L"https://github.com/colemanuk82/downhill-windows/releases/latest";
inline constexpr long long EVERY = 12 * 60 * 60; // seconds between checks
inline constexpr uint64_t BIGGEST = 2000000000ull;

// ---------------------------------------------------------------- versions, compared as numbers
struct Ver {
    int v[4] = {};
    bool operator<(const Ver& o) const {
        for (int i = 0; i < 4; i++)
            if (v[i] != o.v[i])
                return v[i] < o.v[i];
        return false;
    }
    bool operator==(const Ver& o) const { return !(*this < o) && !(o < *this); }
    std::string text() const {
        std::string s = std::to_string(v[0]) + "." + std::to_string(v[1]);
        if (v[2] || v[3])
            s += "." + std::to_string(v[2]);
        if (v[3])
            s += "." + std::to_string(v[3]);
        return s;
    }
};
// "1.2", "v1.2.3". Anything else, a "-beta" included, is no version
inline bool parseVer(const std::string& s, Ver& out) {
    Ver r;
    size_t i = !s.empty() && (s[0] == 'v' || s[0] == 'V');
    for (int part = 0; part < 4; part++) {
        const size_t from = i;
        for (; i < s.size() && s[i] >= '0' && s[i] <= '9' && i - from < 7; i++)
            r.v[part] = r.v[part] * 10 + (s[i] - '0');
        if (i == from || i - from > 6)
            return false;
        if (i == s.size()) {
            out = r;
            return true;
        }
        if (s[i++] != '.')
            return false;
    }
    return false;
}
inline Ver ours() {
    Ver v;
    parseVer(DH_VERSION, v);
    return v;
}

// ---------------------------------------------------------------- just enough JSON, and no trust in it
struct Json {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool yes = false;
    double num = 0;
    std::string str;
    std::vector<Json> items;
    std::vector<std::string> keys; // of an object's items
    const Json& at(const char* key) const {
        static const Json none;
        for (size_t i = 0; type == OBJ && i < keys.size() && i < items.size(); i++)
            if (keys[i] == key)
                return items[i];
        return none;
    }
};
struct JsonReader {
    const char *p, *end;
    int nodes = 0;
    void space() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
            p++;
    }
    bool word(const char* w) {
        for (; *w; w++, p++)
            if (p >= end || *p != *w)
                return false;
        return true;
    }
    bool hex4(uint32_t& c) {
        c = 0;
        for (int i = 0; i < 4; i++, p++) {
            if (p >= end)
                return false;
            const char h = *p;
            const int d = h >= '0' && h <= '9' ? h - '0' : h >= 'a' && h <= 'f' ? h - 'a' + 10 : h >= 'A' && h <= 'F' ? h - 'A' + 10 : -1;
            if (d < 0)
                return false;
            c = c * 16 + (uint32_t)d;
        }
        return true;
    }
    static void utf8(std::string& s, uint32_t u) {
        if (u < 0x80)
            s += (char)u;
        else if (u < 0x800)
            s += (char)(0xc0 | u >> 6), s += (char)(0x80 | (u & 63));
        else if (u < 0x10000)
            s += (char)(0xe0 | u >> 12), s += (char)(0x80 | ((u >> 6) & 63)), s += (char)(0x80 | (u & 63));
        else
            s += (char)(0xf0 | u >> 18), s += (char)(0x80 | ((u >> 12) & 63)), s += (char)(0x80 | ((u >> 6) & 63)), s += (char)(0x80 | (u & 63));
    }
    bool string(std::string& s) {
        if (p >= end || *p != '"')
            return false;
        for (p++; p < end;) {
            const char c = *p++;
            if (c == '"')
                return true;
            if ((unsigned char)c < 32)
                return false;
            if (c != '\\') {
                s += c;
                continue;
            }
            if (p >= end)
                return false;
            const char e = *p++;
            if (e == '"' || e == '\\' || e == '/')
                s += e;
            else if (e == 'n')
                s += '\n';
            else if (e == 't' || e == 'r' || e == 'b' || e == 'f')
                s += ' ';
            else if (e == 'u') {
                uint32_t u, low;
                if (!hex4(u))
                    return false;
                if (u >= 0xd800 && u < 0xdc00 && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
                    p += 2;
                    if (!hex4(low))
                        return false;
                    u = low >= 0xdc00 && low < 0xe000 ? 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00) : 0xfffd;
                } else if (u >= 0xd800 && u < 0xe000)
                    u = 0xfffd;
                utf8(s, u);
            } else
                return false;
        }
        return false;
    }
    bool value(Json& v, int depth) {
        space();
        if (p >= end || depth > 32 || ++nodes > 100000)
            return false;
        if (*p == '{' || *p == '[') {
            const bool object = *p++ == '{';
            const char close = object ? '}' : ']';
            v.type = object ? Json::OBJ : Json::ARR;
            space();
            if (p < end && *p == close)
                return p++, true;
            while (true) {
                if (object) {
                    std::string key;
                    space();
                    if (!string(key))
                        return false;
                    space();
                    if (p >= end || *p++ != ':')
                        return false;
                    v.keys.push_back(std::move(key));
                }
                Json item;
                if (!value(item, depth + 1))
                    return false;
                v.items.push_back(std::move(item));
                space();
                if (p >= end)
                    return false;
                if (*p == close)
                    return p++, true;
                if (*p++ != ',')
                    return false;
            }
        }
        if (*p == '"')
            return v.type = Json::STR, string(v.str);
        if (*p == 't' || *p == 'f')
            return v.type = Json::BOOL, v.yes = *p == 't', word(v.yes ? "true" : "false");
        if (*p == 'n')
            return word("null");
        const char* from = p;
        while (p < end && ((*p >= '0' && *p <= '9') || *p == '-' || *p == '+' || *p == '.' || *p == 'e' || *p == 'E'))
            p++;
        if (p == from || p - from > 40)
            return false;
        v.type = Json::NUM;
        v.num = std::atof(std::string(from, p).c_str());
        return true;
    }
};
inline bool parseJson(const std::string& text, Json& out) {
    if (text.size() > 1000000)
        return false;
    JsonReader r{text.data(), text.data() + text.size()};
    out = Json();
    if (!r.value(out, 0))
        return false;
    r.space();
    return r.p == r.end;
}

// ---------------------------------------------------------------- where anything may come from
// https, one of GitHub's own hosts exactly, no user name, port or anything odd
inline bool urlOk(const std::string& url, bool api = false) {
    if (url.size() > 4000 || url.compare(0, 8, "https://"))
        return false;
    for (unsigned char c : url)
        if (c <= 32 || c >= 127 || c == '\\' || c == '"')
            return false;
    const size_t slash = url.find_first_of("/?#", 8);
    const std::string host = url.substr(8, slash == std::string::npos ? std::string::npos : slash - 8);
    if (api)
        return host == "api.github.com";
    return host == "github.com" || host == "objects.githubusercontent.com" || host == "release-assets.githubusercontent.com";
}

// ---------------------------------------------------------------- what a release holds
struct Asset {
    std::string name, url, digest;
    uint64_t size = 0;
};
struct Release {
    Ver ver;
    std::string notes;
    std::vector<Asset> assets;
    bool draft = false, pre = false;
};
inline bool parseRelease(const std::string& text, Release& r) {
    Json j;
    r = Release();
    if (!parseJson(text, j) || j.type != Json::OBJ || !parseVer(j.at("tag_name").str, r.ver))
        return false;
    r.draft = j.at("draft").yes, r.pre = j.at("prerelease").yes;
    r.notes = j.at("body").str.substr(0, 20000);
    for (const Json& a : j.at("assets").items) {
        Asset x;
        x.name = a.at("name").str, x.url = a.at("browser_download_url").str, x.digest = a.at("digest").str;
        const double n = a.at("size").num;
        if (n >= 1 && n < (double)BIGGEST && x.name.size() < 200 && r.assets.size() < 64)
            x.size = (uint64_t)n, r.assets.push_back(std::move(x));
    }
    return true;
}
// Downhill-Setup-1.1.0.exe, or Downhill-Update-1.1.0-from-1.0.0.exe: what has changed since 1.0.0, for anyone who has that or later.
// 0: not for this player, 1: the whole setup, 2: the small one
inline int fits(const std::string& name, const Ver& offered, const Ver& have) {
    auto between = [&](const char* head, std::string& rest) {
        const size_t h = strlen(head);
        if (name.size() <= h + 4 || name.compare(0, h, head) || name.compare(name.size() - 4, 4, ".exe"))
            return false;
        rest = name.substr(h, name.size() - h - 4);
        return rest[0] >= '0' && rest[0] <= '9';
    };
    std::string s;
    Ver v, from;
    if (between("Downhill-Setup-", s))
        return parseVer(s, v) && v == offered ? 1 : 0;
    if (between("Downhill-Update-", s)) {
        const size_t f = s.find("-from-");
        if (f == std::string::npos || f + 6 >= s.size() || s[f + 6] < '0' || s[f + 6] > '9' || !parseVer(s.substr(0, f), v) || !parseVer(s.substr(f + 6), from))
            return 0;
        return v == offered && !(have < from) && from < offered ? 2 : 0;
    }
    return 0;
}
inline bool ourDownload(const Asset& a) { return urlOk(a.url) && !a.url.compare(0, strlen(DOWNLOADS), DOWNLOADS); }
// whole: the game has its mountains and soundtrack, which the small file counts on
inline const Asset* pickAsset(const Release& r, const Ver& have, bool whole = true) {
    const Asset* best = nullptr;
    int rank = 0;
    for (const Asset& a : r.assets)
        if (const int f = fits(a.name, r.ver, have); f > rank && (whole || f == 1) && ourDownload(a))
            best = &a, rank = f;
    return best;
}
// higher than this one, and finished
inline bool newer(const Release& r, const Ver& have) { return !r.draft && !r.pre && have < r.ver; }
inline bool due(long long now, long long last) { return last <= 0 || now - last >= EVERY || last > now + 300; } // a clock set back is no reason to wait for ever
inline bool offered(const Release& r, const std::string& skipped, bool asked) {
    Ver s;
    return asked || !parseVer(skipped, s) || !(s == r.ver);
}

// ---------------------------------------------------------------- the notes as plain words
inline std::vector<std::string> plainNotes(const std::string& md, int most = 6, int wide = 62) {
    std::vector<std::string> out;
    std::string line;
    bool comment = false;
    auto finish = [&] {
        size_t a = 0;
        while (a < line.size() && (line[a] == '#' || line[a] == '>' || line[a] == ' '))
            a++;
        std::string s = line.substr(a);
        line.clear();
        if (s.size() > 1 && (s[0] == '*' || s[0] == '+' || s[0] == '-') && s[1] == ' ')
            s = "- " + s.substr(2);
        if (s.find_first_not_of("-=*_| :") == std::string::npos) // rules and table lines
            return;
        while (!s.empty() && (int)out.size() < most) {
            size_t n = s.size();
            if ((int)n > wide) {
                n = s.rfind(' ', (size_t)wide);
                if (n == std::string::npos || n < 10) {
                    n = (size_t)wide;
                    while (n && ((unsigned char)s[n] & 0xc0) == 0x80) // not through the middle of a letter
                        n--;
                }
            }
            out.push_back(s.substr(0, n));
            s.erase(0, n);
            s.erase(0, s.find_first_not_of(' '));
        }
    };
    const size_t end = md.size() < 20000 ? md.size() : 20000;
    auto closes = [&](size_t q, size_t i) { return q != std::string::npos && q < md.find('\n', i); };
    for (size_t i = 0; i < end && (int)out.size() < most;) {
        const char c = md[i];
        if (comment) {
            comment = md.compare(i, 3, "-->") != 0;
            i += comment ? 1 : 3;
        } else if (!md.compare(i, 4, "<!--"))
            comment = true, i += 4;
        else if (c == '\n')
            finish(), i++;
        else if (c == '<') { // a tag goes; a lone < stays
            const size_t q = md.find('>', i);
            if (closes(q, i) && q - i < 200)
                i = q + 1;
            else
                line += c, i++;
        } else if (c == '!' && i + 1 < end && md[i + 1] == '[') { // a picture goes altogether
            const size_t q = md.find(')', i);
            i = closes(q, i) ? q + 1 : i + 1;
        } else if (c == '[')
            i++;
        else if (c == ']') { // a link keeps its words
            const size_t q = i + 1 < end && md[i + 1] == '(' ? md.find(')', i) : std::string::npos;
            i = closes(q, i) ? q + 1 : i + 1;
        } else if (c == '`' || c == '~' || c == '|' || (c == '*' && !(i + 1 < end && md[i + 1] == ' ' && (!i || md[i - 1] == '\n' || md[i - 1] == ' '))))
            i++;
        else if (c == '_' && i + 1 < end && md[i + 1] == '_')
            i += 2;
        else if (c == '\t')
            line += ' ', i++;
        else if ((unsigned char)c < 32 || c == 127)
            i++;
        else if ((unsigned char)c < 128)
            line += c, i++;
        else { // of the rest, only the few the game's lettering has
            static const char* const KEPT[] = {"’", "“", "”", "–", "…", "×", "·", "°", "é", "è", "ö", "ü", "ä"};
            bool kept = false;
            for (const char* k : KEPT)
                if (const size_t n = strlen(k); !md.compare(i, n, k)) {
                    line += k, i += n, kept = true;
                    break;
                }
            if (!kept)
                i++;
        }
        if (line.size() > 600)
            finish();
    }
    finish();
    return out;
}

// ---------------------------------------------------------------- SHA-256
struct Sha {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE h = nullptr;
    bool ok;
    Sha() {
        ok = BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0 && BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0) >= 0;
    }
    Sha(const Sha&) = delete;
    ~Sha() {
        if (h)
            BCryptDestroyHash(h);
        if (alg)
            BCryptCloseAlgorithmProvider(alg, 0);
    }
    void add(const void* p, size_t n) { ok = ok && BCryptHashData(h, (PUCHAR)p, (ULONG)n, 0) >= 0; }
    std::string hex() { // once; empty when it could not be done
        unsigned char d[32];
        if (!ok || BCryptFinishHash(h, d, 32, 0) < 0)
            return {};
        std::string s;
        for (unsigned char c : d)
            s += "0123456789abcdef"[c >> 4], s += "0123456789abcdef"[c & 15];
        return s;
    }
};
inline bool isHex64(std::string& s) {
    for (char& c : s)
        c = (char)(c >= 'A' && c <= 'F' ? c + 32 : c);
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
// GitHub's "sha256:..." for an asset; empty if it is none
inline std::string digestOf(const std::string& d) {
    std::string s = d.compare(0, 7, "sha256:") ? std::string() : d.substr(7);
    return isHex64(s) ? s : std::string();
}
// the line for a file in SHA256SUMS.txt: "hex  name" or "hex *name"
inline std::string sumFor(const std::string& sums, const std::string& name) {
    for (size_t at = 0; at < sums.size();) {
        size_t n = sums.find('\n', at);
        if (n == std::string::npos)
            n = sums.size();
        std::string line = sums.substr(at, n - at);
        at = n + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.size() > 66 && line[64] == ' ' && (line[65] == ' ' || line[65] == '*') && line.substr(66) == name) {
            std::string h = line.substr(0, 64);
            if (isHex64(h))
                return h;
        }
    }
    return {};
}

// ---------------------------------------------------------------- fetching. One request, no following: the status, and where it points
using Sink = std::function<bool(const char*, size_t)>; // false gives up
using Transport = std::function<int(const std::string& url, const Sink& sink, std::string& location)>;

inline int winhttp(const std::string& url, const Sink& sink, std::string& location) {
    const std::wstring w(url.begin(), url.end()); // urlOk let nothing but ASCII through
    URL_COMPONENTS u{};
    u.dwStructSize = sizeof u;
    u.dwHostNameLength = u.dwUrlPathLength = u.dwExtraInfoLength = (DWORD)-1;
    if (!WinHttpCrackUrl(w.c_str(), 0, 0, &u) || u.nScheme != INTERNET_SCHEME_HTTPS)
        return 0;
    const std::wstring host(u.lpszHostName, u.dwHostNameLength), path = std::wstring(u.lpszUrlPath, u.dwUrlPathLength) + std::wstring(u.lpszExtraInfo, u.dwExtraInfoLength);
    const wchar_t* agent = L"Downhill/" DH_VERSION;
    HINTERNET s = WinHttpOpen(agent, 4 /* the system's automatic proxy */, nullptr, nullptr, 0), c = nullptr, r = nullptr;
    if (!s)
        s = WinHttpOpen(agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0);
    int status = 0;
    if (s && WinHttpSetTimeouts(s, 5000, 5000, 5000, 10000) && (c = WinHttpConnect(s, host.c_str(), u.nPort, 0)) &&
        (r = WinHttpOpenRequest(c, L"GET", path.c_str(), nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE))) {
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, off = WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
        WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off);
        if (WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never) && WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD code = 0, n = sizeof code;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr);
            status = (int)code;
            if (status >= 300 && status < 400) {
                wchar_t to[4096];
                n = sizeof to;
                if (WinHttpQueryHeaders(r, WINHTTP_QUERY_LOCATION, nullptr, to, &n, nullptr))
                    for (const wchar_t* p = to; *p; p++)
                        location += *p < 128 ? (char)*p : ' ';
            } else if (status == 200) {
                std::vector<char> b(1 << 16);
                DWORD got = 0;
                do {
                    if (!WinHttpReadData(r, b.data(), (DWORD)b.size(), &got))
                        status = 0; // cut off
                    else if (got && !sink(b.data(), got))
                        status = 0;
                } while (status && got);
            }
        }
    }
    for (HINTERNET h : {r, c, s})
        if (h)
            WinHttpCloseHandle(h);
    return status;
}
// follows redirects itself, and only to hosts that are allowed
inline int fetch(const Transport& t, std::string url, bool api, const Sink& sink) {
    for (int hop = 0; hop < 6; hop++) {
        if (!urlOk(url, api))
            return 0;
        std::string to;
        const int status = t(url, sink, to);
        if (status < 300 || status >= 400)
            return status;
        url = to;
    }
    return 0;
}
inline bool fetchText(const Transport& t, const std::string& url, bool api, size_t most, std::string& out, int* status = nullptr) {
    out.clear();
    const int s = fetch(t, url, api, [&](const char* p, size_t n) {
        if (out.size() + n > most)
            return false;
        out.append(p, n);
        return true;
    });
    if (status)
        *status = s;
    return s == 200;
}

// ---------------------------------------------------------------- the work, on a thread that nothing ever waits for
enum Phase { CHECKING, CURRENT, FOUND, NOCHECK, DOWNLOADING, READY, FAILED };
struct Job {
    std::atomic<int> phase{CHECKING};
    std::atomic<uint64_t> got{0};
    std::atomic<bool> cancel{false};
    // written by the thread before it changes the phase, and read only after
    Release rel;
    Asset asset;
    std::string why;
    std::wstring file;
    HANDLE hold = INVALID_HANDLE_VALUE; // kept open from the last check, so that what is run is what was checked
    Job() = default;
    Job(const Job&) = delete;
    ~Job() {
        if (hold != INVALID_HANDLE_VALUE)
            CloseHandle(hold);
    }
};
using JobPtr = std::shared_ptr<Job>;

inline void checkNow(Job& j, const Transport& t, const Ver& have, bool whole) {
    std::string text;
    int status = 0;
    if (!fetchText(t, LATEST, true, 1000000, text, &status)) {
        j.why = "Could not reach GitHub";
        j.phase = status == 404 ? CURRENT : NOCHECK; // 404: no release yet
        return;
    }
    if (!parseRelease(text, j.rel)) {
        j.why = "GitHub's answer was not understood";
        j.phase = NOCHECK;
        return;
    }
    if (!newer(j.rel, have)) {
        j.phase = CURRENT;
        return;
    }
    const Asset* a = pickAsset(j.rel, have, whole);
    if (!a) {
        j.why = "Version " + j.rel.ver.text() + " has no setup file yet";
        j.phase = NOCHECK;
        return;
    }
    j.asset = *a;
    j.phase = FOUND;
}
inline std::string hashFile(HANDLE f, const std::atomic<bool>& stop) {
    Sha sha;
    std::vector<char> b(1 << 20);
    DWORD n = 0;
    while (!stop && ReadFile(f, b.data(), (DWORD)b.size(), &n, nullptr) && n)
        sha.add(b.data(), n);
    return stop ? std::string() : sha.hex();
}
// only our own downloads, in our own folder
inline void clean(const std::wstring& dir) {
    for (const wchar_t* what : {L"\\Downhill-*.exe", L"\\Downhill-*.part"}) {
        WIN32_FIND_DATAW d;
        HANDLE h = FindFirstFileW((dir + what).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE)
            continue;
        do
            DeleteFileW((dir + L"\\" + d.cFileName).c_str()); // one still running stays until next time
        while (FindNextFileW(h, &d));
        FindClose(h);
    }
}
// Fetches the asset of a job that found one
inline void downloadNow(Job& j, const Transport& t, const std::wstring& dir) {
    auto fail = [&](const char* why) {
        j.why = why;
        j.phase = FAILED;
    };
    std::string want = digestOf(j.asset.digest);
    if (j.asset.digest.empty()) // no digest from GitHub: the release's own list, or nothing
        for (const Asset& a : j.rel.assets)
            if (a.name == "SHA256SUMS.txt" && ourDownload(a)) {
                std::string sums;
                if (fetchText(t, a.url, false, 65536, sums))
                    want = sumFor(sums, j.asset.name);
            }
    if (want.empty())
        return fail("The download cannot be checked, so it was not installed");
    if (!ourDownload(j.asset) || !fits(j.asset.name, j.rel.ver, ours()))
        return fail("The download is not one of ours");
    clean(dir);
    const std::wstring name(j.asset.name.begin(), j.asset.name.end()), file = dir + L"\\" + name; // fits() allows nothing that leaves the folder
    const std::wstring part = dir + L"\\Downhill-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".part";
    HANDLE f = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return fail("The download could not be saved");
    bool wrote = true;
    j.got = 0;
    const int status = fetch(t, j.asset.url, false, [&](const char* p, size_t n) {
        DWORD done = 0;
        if (j.cancel || j.got + n > j.asset.size)
            return false;
        wrote = WriteFile(f, p, (DWORD)n, &done, nullptr) && done == n;
        j.got += n;
        return wrote;
    });
    CloseHandle(f);
    const char* why = nullptr;
    if (!wrote)
        why = "The download could not be saved. Is the disk full?";
    else if (j.cancel)
        why = "Cancelled";
    else if (status != 200 || j.got != j.asset.size)
        why = "The download stopped before the end";
    else if (!MoveFileExW(part.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING))
        why = "The download could not be saved";
    if (!why) {
        j.hold = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (j.hold == INVALID_HANDLE_VALUE || hashFile(j.hold, j.cancel) != want)
            why = j.cancel ? "Cancelled" : "The download did not match, so it was thrown away";
    }
    if (why) {
        if (j.hold != INVALID_HANDLE_VALUE)
            CloseHandle(j.hold), j.hold = INVALID_HANDLE_VALUE;
        DeleteFileW(part.c_str());
        DeleteFileW(file.c_str());
        return fail(why);
    }
    j.file = file;
    j.phase = READY;
}
// a thread of Windows' own, let go at once. (A detached std::thread was now and then never started)
inline void behind(std::function<void()> work) {
    auto* w = new std::function<void()>(std::move(work));
    HANDLE h = CreateThread(
        nullptr, 0,
        [](LPVOID p) -> DWORD {
            const std::unique_ptr<std::function<void()>> f((std::function<void()>*)p);
            SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
            try {
                (*f)();
            } catch (...) { // out of memory: no update today
            }
            return 0;
        },
        w, 0, nullptr);
    if (h)
        CloseHandle(h);
    else
        delete w;
}
inline JobPtr check(const Transport& t = winhttp, bool whole = true) {
    JobPtr j = std::make_shared<Job>();
    behind([j, t, whole] { checkNow(*j, t, ours(), whole); });
    return j;
}
// a new job, so that a download just given up can finish in its own time
inline JobPtr download(const Job& found, const std::wstring& dir, const Transport& t = winhttp) {
    JobPtr j = std::make_shared<Job>();
    j->rel = found.rel, j->asset = found.asset;
    j->phase = DOWNLOADING;
    behind([j, t, dir] { downloadNow(*j, t, dir); });
    return j;
}

// ---------------------------------------------------------------- the folder the game is in
inline bool wholeGame(const std::wstring& dir) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\courses\\*.course").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    FindClose(h);
    return GetFileAttributesW((dir + L"\\music.dat").c_str()) != INVALID_FILE_ATTRIBUTES;
}
inline bool writable(const std::wstring& dir) {
    const std::wstring probe = dir + L"\\update-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
    HANDLE f = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    CloseHandle(f);
    return true;
}
// The setup, silently, over the folder given. It waits for this game to close. /D must come last and takes no quotes
inline std::wstring setupLine(const std::wstring& setup, std::wstring dir, bool restart) {
    while (dir.size() > 3 && dir.back() == L'\\')
        dir.pop_back();
    return L"\"" + setup + L"\" /S /UPDATE" + (restart ? L" /RESTART" : L"") + L" /D=" + dir;
}
inline bool runSetup(const std::wstring& setup, const std::wstring& dir, bool restart, HANDLE* process = nullptr) {
    std::wstring line = setupLine(setup, dir, restart);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(setup.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
        return false;
    CloseHandle(pi.hThread);
    if (process)
        *process = pi.hProcess;
    else
        CloseHandle(pi.hProcess);
    return true;
}

} // namespace upd

// DOWNHILL for Windows - --test-update: the updater without the web. Included by Game.cpp, after check().
//   Downhill --test-update              versions, GitHub's answers, hosts, digests, notes, and the whole round with a release made up here
//   Downhill --test-update DIR          a release read from a folder: DIR\latest.json and the files it names. Fetched and checked only
//   ... --apply                         and its setup run silently over this game's folder (a test copy, never the real one)
//   ... --apply-restart                 the same, and the setup starts the new game afterwards
//   Downhill --test-update --net        asks GitHub itself, once, and says what came back. Nothing is downloaded
//   Downhill --proof-update DIR         pictures of the card and of its rows in the options
#pragma once

static std::map<std::string, std::string> gFeed; // url to bytes, or to "-> somewhere else"
static int gFeedAsked = 0;
static int fakeFeed(const std::string& url, const upd::Sink& sink, std::string& location) {
    gFeedAsked++;
    const auto i = gFeed.find(url);
    if (i == gFeed.end())
        return 404;
    if (!i->second.compare(0, 3, "-> "))
        return location = i->second.substr(3), 302;
    for (size_t at = 0; at < i->second.size(); at += 7) // in pieces, as they come
        if (!sink(i->second.data() + at, std::min<size_t>(7, i->second.size() - at)))
            return 0;
    return 200;
}
static std::string shaOf(const std::string& s) {
    upd::Sha h;
    h.add(s.data(), s.size());
    return h.hex();
}
static std::string fakeRelease(const std::string& tag, const std::string& name, size_t size, const std::string& digest, const std::string& more = "") {
    return "{\"tag_name\":\"" + tag + "\",\"draft\":false,\"prerelease\":false,\"body\":\"## New\\n\\n- **Faster** [lifts](http://x)\",\"assets\":[{\"name\":\"" + name +
           "\",\"size\":" + std::to_string(size) + (digest.empty() ? "" : ",\"digest\":\"" + digest + "\"") + ",\"browser_download_url\":\"" + upd::DOWNLOADS + tag + "/" + name + "\"}" + more + "]}";
}
static int settle(const upd::JobPtr& j) {
    for (int i = 0; i < 12000 && (j->phase == upd::CHECKING || j->phase == upd::DOWNLOADING); i++)
        Sleep(5);
    return j->phase;
}
static int filesIn(const std::wstring& dir) {
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d);
    int n = 0;
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do
        n += !(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY);
    while (FindNextFileW(h, &d));
    FindClose(h);
    return n;
}

static int updateFromFolder(const std::string& folder) {
    bool apply = false, restart = false;
    for (const wchar_t* p = GetCommandLineW(); (p = wcsstr(p, L"--apply")); p += 7)
        apply = true, restart = restart || !wcsncmp(p, L"--apply-restart", 15);
    const std::wstring root = wide(folder), store = root + L"\\store";
    CreateDirectoryW(store.c_str(), nullptr);
    const upd::Transport local = [root](const std::string& url, const upd::Sink& sink, std::string&) {
        const std::string name = url == upd::LATEST ? "latest.json" : url.substr(url.find_last_of('/') + 1);
        if (name.find_first_of("\\:") != std::string::npos || name == "..")
            return 404;
        FILE* f = _wfopen((root + L"\\" + wide(name)).c_str(), L"rb");
        if (!f)
            return 404;
        std::vector<char> b(1 << 16);
        size_t n;
        bool ok = true;
        while (ok && (n = fread(b.data(), 1, b.size(), f)))
            ok = sink(b.data(), n);
        fclose(f);
        return ok ? 200 : 0;
    };
    upd::JobPtr j = upd::check(local, upd::wholeGame(exeFolder()));
    while (j->phase == upd::CHECKING)
        Sleep(10);
    if (j->phase != upd::FOUND) {
        printf("nothing to install: %s\n", j->phase == upd::CURRENT ? "this is the newest" : j->why.c_str());
        return 3;
    }
    printf("found %s: %s, %llu bytes\n", j->rel.ver.text().c_str(), j->asset.name.c_str(), (unsigned long long)j->asset.size);
    upd::JobPtr d = upd::download(*j, store, local);
    while (d->phase == upd::DOWNLOADING)
        Sleep(20);
    if (d->phase != upd::READY) {
        printf("not installed: %s\n", d->why.c_str());
        return 1;
    }
    printf("fetched and checked\n");
    if (!apply)
        return 0;
    if (!upd::writable(exeFolder()) || !upd::runSetup(d->file, exeFolder(), restart)) {
        printf("the setup could not be run\n");
        return 1;
    }
    printf("setup started; closing\n");
    return 0;
}

static int updateFromNet() {
    upd::JobPtr j = upd::check();
    for (int i = 0; i < 6000 && j->phase == upd::CHECKING; i++)
        Sleep(10);
    const int p = j->phase;
    printf("%s\n", p == upd::CURRENT ? "GitHub answered: nothing newer" : p == upd::FOUND ? ("GitHub answered: " + j->rel.ver.text() + " is out").c_str() : j->why.c_str());
    return p == upd::CURRENT || p == upd::FOUND ? 0 : 1;
}

static int proofUpdate(const char* dir) {
    static World W;
    static Renderer R;
    if (!openGpu(false) || !R.init(&W)) {
        fprintf(stderr, "error: %s\n", R.err.empty() ? gpu.err.c_str() : R.err.c_str());
        return 1;
    }
    R.setTier(gTier >= 0 ? gTier : TIER_FULL);
    static Game g;
    static UI ui;
    static Options o;
    ui.opt = &o;
    ui.where = CO.level + "   \xc2\xb7   " + CO.place;
    ui.courses = (int)gCourses.size();
    g.deep = true;
    g.boot(&W);
    g.par.measure(W);
    for (int i = 0; i < 90; i++)
        g.tick(1.f / 60, Input());
    g.front = true, g.titleA = 1, g.modeT = 3, g.open = 1, g.frontRow = FR_RIDE;
    Updates u;
    u.card.title = "VERSION 1.1 IS OUT";
    u.card.notes = upd::plainNotes("## New in 1.1\n- **Two new mountains** in the [Alps](x)\n- A faster chairlift\n- Snow that sticks to your jacket\n- Fixes for pads that lost a button after sleeping, and more\n");
    bool ok = true;
    const struct { int w, h; const char* tag; } SIZES[] = {{1920, 1080, "16x9"}, {1200, 900, "4x3"}};
    for (auto& z : SIZES) {
        if (!fit(R, z.w, z.h, 0))
            return 1;
        MTLTexture tgt = R.tex2(F_OUT, z.w, z.h, false, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        auto shoot = [&](const std::string& name) {
            g.draw(ui, z.w, z.h, -1, -1);
            if (!g.options)
                u.draw(ui, true);
            MTLCommandBuffer cb = R.queue.commandBuffer();
            g.render(R, cb, tgt, ui.out);
            cb.commit();
            cb.waitUntilCompleted();
            ok &= !cb.failed() && savePNG(tgt, std::string(dir) + "/" + name + "_" + z.tag + ".png");
        };
        g.options = false, g.optA = 0, ui.os.open = false;
        u.card.show(UpdateCard::SHUT);
        shoot("corner");
        u.card.show(UpdateCard::ASK);
        shoot("ask");
        u.card.title = "GETTING VERSION 1.1", u.card.why = "Downloading: 142 of 420 MB", u.card.got = .34f;
        u.card.show(UpdateCard::FETCHING);
        shoot("fetching");
        u.card.title = "NOT UPDATED", u.card.why = "The game's folder cannot be written to.";
        u.card.show(UpdateCard::STUCK);
        shoot("stuck");
        u.card.title = "VERSION 1.1 IS OUT";
        g.options = true, g.optA = 1, ui.os.show();
        for (size_t i = 0; i < ui.os.rows().size(); i++)
            if (!strcmp(ui.os.rows()[i]->id, "updateNow"))
                ui.os.row = (int)i;
        ui.os.follow();
        o.updateNote = "Version " DH_VERSION " is the newest";
        shoot("options");
    }
    printf(ok ? "update pictures written\n" : "a picture failed\n");
    return ok ? 0 : 1;
}

static int updateTest(const std::string& folder) {
    if (folder == "--net")
        return updateFromNet();
    if (!folder.empty() && folder[0] != '-')
        return updateFromFolder(folder);
    using upd::Ver, upd::Json, upd::Release, upd::JobPtr, upd::DOWNLOADS, upd::LATEST;
    gFail = 0;
    // versions
    auto ver = [](const char* s) {
        Ver v;
        upd::parseVer(s, v);
        return v;
    };
    Ver v;
    check(ver("1.9.0") < ver("1.10.0") && ver("v1.0") == ver("1.0.0") && ver("2") < ver("10") && !(ver("1.0.0") < ver("1.0.0")) && ver("1.0.0") < ver("1.0.0.1"), "versions compare as numbers", "%s", "");
    int bad = 0;
    for (const char* s : {"", "v", "1.", ".1", "1.0-beta", "1.0.0.0.0", "a", "1,0", "-1", "99999999999"})
        bad += upd::parseVer(s, v);
    check(!bad && upd::ours() == ver(DH_VERSION) && ver("1.1.0").text() == "1.1" && ver("1.1.2").text() == "1.1.2", "nonsense is no version", "%d taken, ours %s", bad, DH_VERSION);
    // JSON and hostile answers
    Json j;
    check(upd::parseJson("{\"a\":[1,true,null,\"x\\u00e9\\ud83d\\ude00\\n\"],\"b\":{\"c\":-2.5e1}}", j) && j.at("a").items.size() == 4 && j.at("a").items[3].str == "x\xc3\xa9\xf0\x9f\x98\x80\n" &&
              j.at("b").at("c").num == -25 && j.at("zz").at("y").type == Json::NUL,
          "JSON is read", "%s", "");
    Release r;
    int taken = 0;
    for (const std::string& s : {std::string(), std::string("{"), std::string("[]"), std::string("{\"tag_name\":\"v1.1\"} x"), std::string("{\"tag_name\":\"v1.1\",}"), std::string("{\"tag_name\":\"v1.1\n\"}"),
                                 std::string("{\"tag_name\":\"v1.1\\u12\"}"), std::string("{\"tag_name\":7}"), std::string("<html>rate limited</html>"), std::string("{\"message\":\"Not Found\"}"),
                                 std::string(100000, '['), "{\"tag_name\":\"v1.1\",\"x\":" + std::string(60, '[') + std::string(60, ']') + "}", std::string(3000000, ' ')})
        taken += upd::parseRelease(s, r);
    check(!taken, "broken and hostile answers are refused", "%d taken", taken);
    check(upd::parseRelease("{\"tag_name\":\"v1.1\",\"assets\":[{\"name\":\"a\",\"size\":-4},{\"name\":\"b\",\"size\":1e30},{\"name\":\"c\",\"size\":\"9\"},7,null],\"body\":null}", r) && r.assets.empty(),
          "assets with silly sizes are dropped", "%zu", r.assets.size());
    // hosts
    int wrong = 0;
    for (const char* u : {"https://github.com/a", "https://objects.githubusercontent.com/x?y=1", "https://release-assets.githubusercontent.com/x"})
        wrong += !upd::urlOk(u);
    for (const char* u : {"http://github.com/a", "https://github.com.evil.com/a", "https://evil.com/github.com", "https://github.com@evil.com/a", "https://evil.com@github.com/a", "https://github.com:8080/a",
                          "https://GITHUB.COM.evil/a", "https://raw.githubusercontent.com/a", "https://githubusercontent.com/a", "file://github.com/a", "https://github.com\\@evil.com", "https://github.com /a", "https://",
                          "https://api.github.com/a"})
        wrong += upd::urlOk(u);
    check(!wrong && upd::urlOk(LATEST, true) && !upd::urlOk("https://github.com/a", true), "only GitHub's own hosts, over HTTPS", "%d wrong", wrong);
    // names
    const Ver one = ver("1.0.0"), two = ver("1.1.0");
    check(upd::fits("Downhill-Setup-1.1.0.exe", two, one) == 1 && upd::fits("Downhill-Setup-1.1.exe", two, one) == 1 && upd::fits("Downhill-Update-1.1.0-from-1.0.0.exe", two, one) == 2 &&
              upd::fits("Downhill-Update-1.2.0-from-1.0.0.exe", ver("1.2.0"), two) == 2,
          "the names expected", "%s", "");
    int odd = 0;
    for (const char* n : {"Downhill-Setup-1.2.0.exe", "Downhill-Setup-v1.1.0.exe", "downhill-setup-1.1.0.exe", "Downhill-Setup-1.1.0.exe.bat", "Downhill-Setup-1.1.0.msi", "..\\Downhill-Setup-1.1.0.exe",
                          "Downhill-Setup-..\\1.1.0.exe", "Downhill-Setup-.exe", "Downhill-Update-1.1.0.exe", "Downhill-Update-1.1.0-from-1.0.1.exe", "Downhill-Update-1.1.0-from-1.1.0.exe",
                          "Downhill-Update-1.1.0-from-.exe", "Setup.exe"})
        odd += upd::fits(n, two, one) != 0;
    check(!odd, "and no others", "%d taken", odd);
    r = Release();
    r.ver = two;
    r.assets = {{"Downhill-Setup-1.1.0.exe", std::string(DOWNLOADS) + "v1.1.0/Downhill-Setup-1.1.0.exe", "", 5}, {"Downhill-Update-1.1.0-from-1.0.0.exe", std::string(DOWNLOADS) + "v1.1.0/u.exe", "", 2}};
    check(upd::pickAsset(r, one) == &r.assets[1] && upd::pickAsset(r, ver("0.9")) == &r.assets[0] && upd::pickAsset(r, one, false) == &r.assets[0], "the small file for those it suits", "%s", "");
    r.assets[0].url = "https://github.com/somebody/else/releases/download/v1.1.0/Downhill-Setup-1.1.0.exe";
    r.assets[1].url = "https://evil.com/u.exe";
    check(!upd::pickAsset(r, one), "and only from this game's releases", "%s", "");
    check(upd::newer(r, one) && !upd::newer(r, two) && !upd::newer(r, ver("2.0")), "nothing older or the same is offered", "%s", "");
    r.pre = true;
    check(!upd::newer(r, one), "no pre-releases", "%s", "");
    r.pre = false, r.draft = true;
    check(!upd::newer(r, one), "no drafts", "%s", "");
    // times and skipping
    const long long t0 = 1800000000;
    check(upd::due(t0, 0) && !upd::due(t0, t0) && !upd::due(t0 + 11 * 3600, t0) && upd::due(t0 + 12 * 3600, t0) && upd::due(t0 - 86400, t0), "once in twelve hours, and a clock set back is forgiven", "%s", "");
    r.draft = false;
    check(!upd::offered(r, "1.1", false) && !upd::offered(r, "v1.1.0", false) && upd::offered(r, "1.0.5", false) && upd::offered(r, "", false) && upd::offered(r, "1.1", true), "a skipped version stays skipped, unless asked", "%s", "");
    // notes
    const auto notes = upd::plainNotes("# 1.1\r\n<!-- secret -->\n* **Bold** `code` and a [link](https://evil) ![pic](x.png)\n\n---\n<b>tag</b> 3 < 4\x07 \xf0\x9f\x8f\x82\n" + std::string(200, 'a') + "\nfour\nfive\nsix\nseven", 6, 62);
    std::string all;
    size_t longest = 0;
    for (auto& s : notes)
        all += s + "|", longest = std::max(longest, s.size());
    check(notes.size() == 6 && longest <= 62 && !all.compare(0, 4, "1.1|") && all.find("- Bold code and a link ") != std::string::npos && all.find("evil") == std::string::npos && all.find("secret") == std::string::npos &&
              all.find('*') == std::string::npos && all.find('\x07') == std::string::npos && all.find("tag 3 < 4") != std::string::npos,
          "the notes come out as plain words, and not too many", "%s", all.substr(0, 90).c_str());
    check(upd::plainNotes("").empty() && upd::plainNotes("\n\n<!-- open").empty(), "no notes, no lines", "%s", "");
    // digests
    const std::string hex = shaOf("abc");
    check(hex == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256", "%.20s", hex.c_str());
    check(upd::digestOf("sha256:" + hex) == hex && upd::digestOf("md5:" + hex).empty() && upd::digestOf("sha256:xyz").empty() && upd::sumFor("junk\r\n" + hex + "  a.exe\r\n", "a.exe") == hex &&
              upd::sumFor(hex + " *a.exe", "a.exe") == hex && upd::sumFor(hex + "  b.exe", "a.exe").empty(),
          "the digest and the list of sums", "%s", "");
    // the whole round, with a release made up here
    wchar_t tmp[MAX_PATH];
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring store = std::wstring(tmp) + L"downhill-test-update-" + std::to_wstring(GetCurrentProcessId());
    CreateDirectoryW(store.c_str(), nullptr);
    const std::string tag = "v99.0.0", name = "Downhill-Setup-99.0.0.exe", url = DOWNLOADS + tag + "/" + name, body = "MZ this stands for a setup program";
    auto round = [&](const std::string& json, const std::string& served) {
        gFeed = {{LATEST, json}, {url, served}};
        JobPtr c = upd::check(fakeFeed);
        if (settle(c) != upd::FOUND)
            return c;
        JobPtr d = upd::download(*c, store, fakeFeed);
        settle(d);
        return d;
    };
    JobPtr d = round(fakeRelease(tag, name, body.size(), "sha256:" + shaOf(body)), body);
    check(d->phase == upd::READY && GetFileAttributesW(d->file.c_str()) != INVALID_FILE_ATTRIBUTES, "a good download is kept", "%s", d->why.c_str());
    check(!DeleteFileW(d->file.c_str()), "and held until it is run", "%s", "");
    d.reset();
    Sleep(100);
    upd::clean(store);
    struct Case {
        const char* what;
        std::string json, served;
    };
    std::string other = body;
    other[0] = 'X';
    const std::string good = fakeRelease(tag, name, body.size(), "sha256:" + shaOf(body));
    for (const Case& c : {Case{"a digest that does not match", good, other}, Case{"a download cut short", good, body.substr(0, 9)}, Case{"a download longer than it said", good, body + "more"},
                          Case{"no digest and no list", fakeRelease(tag, name, body.size(), ""), body}, Case{"a digest of another kind", fakeRelease(tag, name, body.size(), "sha1:abc"), body},
                          Case{"a redirect to another host", good, "-> https://evil.com/x.exe"}, Case{"a redirect to plain http", good, "-> http://github.com/x.exe"}}) {
        d = round(c.json, c.served);
        check(d->phase == upd::FAILED && !filesIn(store), c.what, "phase %d, %d files, %s", (int)d->phase, filesIn(store), d->why.c_str());
    }
    const std::string sums = DOWNLOADS + tag + "/SHA256SUMS.txt", listed = ",{\"name\":\"SHA256SUMS.txt\",\"size\":99,\"browser_download_url\":\"" + sums + "\"}";
    const std::string elsewhere = "https://release-assets.githubusercontent.com/f";
    gFeed = {{LATEST, fakeRelease(tag, name, body.size(), "", listed)}, {url, "-> " + elsewhere}, {elsewhere, body}, {sums, shaOf(body) + "  " + name + "\n"}};
    JobPtr c = upd::check(fakeFeed);
    settle(c);
    d = upd::download(*c, store, fakeFeed);
    check(settle(d) == upd::READY, "the list of sums serves when there is no digest, over an allowed redirect", "%s", d->why.c_str());
    d.reset();
    Sleep(100);
    gFeed.clear();
    c = upd::check(fakeFeed);
    check(settle(c) == upd::CURRENT, "no release yet: nothing said", "phase %d", (int)c->phase);
    c = upd::check([](const std::string&, const upd::Sink&, std::string&) { return 403; });
    check(settle(c) == upd::NOCHECK, "a rate limit or no network: nothing installed", "phase %d", (int)c->phase);
    // what the game does with it: twelve hours, the card, later, skip
    std::map<std::string, std::string> ini;
    gFeed = {{LATEST, good}, {url, body}};
    auto game = [&](long long clock, bool on, bool allowed) {
        auto u = std::make_unique<Updates>();
        u->allowed = allowed;
        u->read = [&ini](const char* k) { return ini[k]; };
        u->write = [&ini](const char* k, const std::string& s) { ini[k] = s; };
        u->openPage = [] {};
        u->run = [](const std::wstring&, const std::wstring&) { return true; };
        u->transport = fakeFeed;
        u->store = u->dir = store;
        u->start(on, clock);
        if (u->found)
            settle(u->found);
        u->tick(true, 10);
        return u;
    };
    gFeedAsked = 0;
    auto u = game(t0, true, false);
    u->checkNow(t0);
    check(!gFeedAsked && !u->open(), "nothing is asked in a test or a proof", "%d", gFeedAsked);
    u = game(t0, false, true);
    check(!gFeedAsked && !u->open(), "nor with the option off", "%d", gFeedAsked);
    u = game(t0, true, true);
    check(gFeedAsked == 1 && u->card.view == UpdateCard::ASK && u->card.title == "VERSION 99.0 IS OUT" && !u->card.notes.empty(), "a newer version puts up the card", "%s", u->card.title.c_str());
    u->act(UpdateCard::NOW);
    check(u->card.view == UpdateCard::ASK && !u->fetching, "a press already on its way is not a yes", "%s", "");
    u->tick(true, 11);
    u->key(VK_DOWN, false);
    u->key(VK_RETURN, false);
    check(!u->open() && !u->fetching, "Later puts it away", "%s", "");
    u = game(t0 + 3600, true, true);
    check(gFeedAsked == 1 && !u->open(), "not asked again within twelve hours", "%d", gFeedAsked);
    u = game(t0 + 13 * 3600, true, true);
    u->tick(true, 11);
    u->key(VK_UP, false);
    u->key(VK_RETURN, false);
    check(gFeedAsked == 2 && !u->open() && ini["updateSkip"] == "99.0", "Skip this version is remembered", "%s", ini["updateSkip"].c_str());
    u = game(t0 + 26 * 3600, true, true);
    check(gFeedAsked == 3 && !u->open(), "and not offered again", "%d", gFeedAsked);
    u->checkNow(t0 + 26 * 3600);
    settle(u->found);
    u->tick(true, 20);
    check(u->open() && u->note == "Version 99.0 is out", "Check now offers it again", "%s", u->note.c_str());
    u->tick(true, 21);
    u->act(UpdateCard::NOW);
    if (u->fetching)
        settle(u->fetching);
    u->tick(true, 22);
    check(u->quit, "Update now fetches, checks, runs the setup and closes the game", "%s", u->card.why.c_str());
    u.reset();
    Sleep(100);
    check(upd::setupLine(L"C:\\t\\s.exe", L"E:\\Down hill\\", true) == L"\"C:\\t\\s.exe\" /S /UPDATE /RESTART /D=E:\\Down hill", "the setup's command line", "%s", "");
    check(upd::writable(store) && !upd::writable(store + L"\\nowhere"), "a folder that cannot be written is noticed", "%s", "");
    upd::clean(store);
    check(RemoveDirectoryW(store.c_str()), "nothing left behind", "%d files", filesIn(store));
    printf(gFail ? "%d FAILED\n" : "update: all passed\n", gFail);
    return gFail != 0;
}

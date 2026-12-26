// DOWNHILL for Windows - --test-items: where the parcels and chevrons go on the course in play, what each thing in them does, that the
// player is left in peace between hits, that a run with them on plays the same twice, and what they cost him. Included by Game.cpp.
#pragma once
#include "../src/Items.h"

namespace itemtest {
struct Bench { // a race under way, everybody but the player and one rival stood aside
    World& W;
    Sim me;
    Field f;
    items::Items it;
    Sim* him = nullptr;
    int id = 0;
    float z0 = 0;
    Bench(World& w, float z) : W(w), z0(z) {
        me.deep = true;
        me.play = PLAY_RACE;
        me.reset(&W);
        f.R.s = 4;
        f.begin(&W, me, PLAY_RACE, 1);
        f.count = 0;
        me.lined = false;
        me.start();
        it.plan(W);
        it.begin(PLAY_RACE, 1, true);
        it.crates.clear(), it.pads.clear();
        for (auto& q : f.r)
            q.out = true;
        f.r[0].out = false;
        him = &f.r[0].s;
        id = 1 + f.r[0].who;
        place(me, 0, 0, 14);
        place(*him, 12, 0, 12);
    }
    void place(Sim& s, float ahead, float across, float speed) { // by the player's starting spot, along the line
        const float leg = std::atan2(W.lineX(z0 + 3) - W.lineX(z0 - 3), 6.f); // metres along the line, however it crosses the hill
        const float z = z0 + ahead * std::cos(leg), yaw = std::atan2(W.lineX(z + 3) - W.lineX(z - 3), 6.f); // as the line goes: legs cross the hill
        const V3 rt = rightOf(yaw);
        s.dropIn(W.lineX(z) + rt.x * across, z + rt.z * across, yaw, speed);
        s.phase = RIDE;
        s.invuln = 0;
        s.lined = false;
    }
    void run(float secs, bool sims = true) {
        for (int i = 0; i < (int)(secs / Sim::DT); i++) {
            if (sims) {
                me.step(autopilot(me, false));
                him->step(autopilot(*him, false));
            }
            it.step(me, f, Sim::DT);
        }
    }
    void give(int to, items::Kind k) {
        it.give(to, k);
        it.h[to].shuffle = 0;
    }
    bool mine(items::Kind k, bool back = false) {
        give(0, k);
        return it.useMine(me, f, back);
    }
    bool theirs(items::Kind k) {
        give(id, k);
        it.roll(me, f);
        return it.use(me, f, id, false);
    }
};

// a stretch of the piste with nothing on it for sixty metres or so, to try things out on
static float openStretch(World& W) {
    items::Items probe;
    float best = 150, most = -1e9f;
    for (float z = 120; z < Z_FINISH - 220; z += 20) {
        float n = 0;
        for (float a = -14; a <= 60; a += 4)
            n += probe.clear(W, W.lineX(z + a), z + a, 3.5f, {});
        // and straight: a throw is down a line of sight, not round a bend
        const float x0 = W.lineX(z - 20), x1 = W.lineX(z + 40);
        float bend = 0;
        for (float a = -20; a <= 40; a += 4)
            bend = mx(bend, std::fabs(W.lineX(z + a) - lrp(x0, x1, (a + 20) / 60)));
        n -= 3 * bend;
        for (const Drop& d : DROPS) // and no step in it, nor a kicker
            n -= d.z + d.len > z - 24 && d.z < z + 60 ? 100.f : 0.f;
        for (const Kick& k : KICKS)
            n -= k.z > z - 24 && k.z < z + 60 ? 30.f : 0.f;
        for (const World::Rail& q : W.rails) // nor a rail to be up on, out of anything's reach
            n -= q.a.z > z - 60 && q.a.z < z + 180 ? 20.f : 0.f;
        if (n > most)
            most = n, best = z;
    }
    return best;
}

static void placing(World& W) {
    items::Items a, b;
    a.plan(W);
    b.plan(W);
    bool same = a.crates.size() == b.crates.size() && a.pads.size() == b.pads.size();
    for (size_t i = 0; same && i < a.crates.size(); i++)
        same = a.crates[i].p.x == b.crates[i].p.x && a.crates[i].p.z == b.crates[i].p.z;
    check(same, "placed the same twice", "%zu parcels, %zu chevrons", a.crates.size(), a.pads.size());
    int inside = 0, buried = 0, rows = 0, low = 0;
    float last = -1e9f, gap = 0;
    std::vector<float> zs;
    for (auto& c : a.crates) {
        const float up = c.p.y - W.H(c.p.x, c.p.z);
        low += up < .7f;
        for (const Obst& o : W.obst)
            if (std::fabs(o.z - c.p.z) < 6 && std::hypot(o.x - c.p.x, o.z - c.p.z) < o.r + .45f && c.p.y - .4f < o.y + o.h)
                inside++;
        zs.push_back(c.p.z);
    }
    for (auto& p : a.pads)
        buried += std::fabs(p.p.y - W.H(p.p.x, p.p.z)) > .05f || (!CO.open && std::fabs(p.p.x - W.xc(p.p.z)) > W.hw(p.p.z));
    std::sort(zs.begin(), zs.end());
    for (float z : zs) {
        if (z - last > 25)
            rows++, gap = mx(gap, last > 0 ? z - last : 0);
        last = z;
    }
    check((CO.mode == MODE_PIPE || (!a.crates.empty() && !a.pads.empty())) && !inside && !low && !buried, "parcels and chevrons in the clear",
          CO.mode == MODE_PIPE ? "a halfpipe has none: nothing may lie on its floor or walls" : "%zu parcels in %d places (longest gap %.0f m), %zu chevrons; %d in trunks, %d sunk, %d off", a.crates.size(), rows, gap, a.pads.size(), inside, low, buried);
}

static void effects(World& W) {
    using namespace items;
    const float z = openStretch(W);
    { // thrown at somebody ahead
        Bench b(W, z);
        const int was = b.him->crashes;
        const bool went = b.mine(SNOWBALL);
        b.run(2);
        check(went && b.him->crashes > was && b.it.h[0].count == 2 && b.it.hitsThem == 1, "a snowball finds him", "%d hit, %d left", b.it.hitsThem, b.it.h[0].count);
        check(b.f.downed >= 1, "and counts as a knockdown", "%d down", b.f.downed);
    }
    { // well off to one side: no homing
        Bench b(W, z);
        b.place(*b.him, 6, 11, 12);
        b.mine(SNOWBALL);
        const bool straight = !b.it.balls.empty() && b.it.balls[0].to < 0;
        b.run(2);
        check(straight && b.it.hitsThem == 0, "none for one out to the side", "%d hit", b.it.hitsThem);
    }
    { // he jumps out of the way after it has gone
        Bench b(W, z);
        b.place(*b.him, 24, 0, 12);
        b.mine(SNOWBALL);
        b.run(.1f);
        b.him->p = b.him->p + rightOf(b.him->dir) * 8; // across the line, whichever way the leg runs
        b.run(2);
        check(b.it.hitsThem == 0, "a snowball can be dodged", "%d hit", b.it.hitsThem);
    }
    { // behind, with the stick held back
        Bench b(W, z);
        b.place(*b.him, -9, 0, 14);
        b.mine(SNOWBALL, true);
        const bool after = !b.it.balls.empty() && b.it.balls[0].to == b.id;
        b.run(2);
        check(after && b.it.hitsThem == 1, "and thrown behind", "%d hit", b.it.hitsThem);
    }
    { // a trunk in the way
        Bench b(W, z);
        const Obst* tree = nullptr;
        for (const Obst& o : W.obst)
            if (o.h > 2 && o.r > .15f && o.z > 80) {
                tree = &o;
                break;
            }
        if (tree) {
            const V3 at = v3(tree->x, W.H(tree->x, tree->z) + 1, tree->z - tree->r - 1.5f);
            b.it.balls.push_back({at, v3(0, 0, 20), 0, -1});
            b.run(.4f, false);
            check(b.it.balls.empty(), "a tree stops a snowball", "r %.2f", tree->r);
        }
    }
    { // gum
        Bench b(W, z);
        b.run(.2f);
        const float was = b.him->spd;
        const bool went = b.mine(GUM);
        float least = 1e9f;
        for (int i = 0; i < 25; i++)
            b.run(.1f), least = mn(least, b.him->spd / was);
        check(went && least < .8f, "sticky boards slow him", "down to %.0f%% of %.0f m/s", 100 * least, was);
        b.run(2.5f);
        check(b.it.h[b.id].gum <= 0, "and wear off", "%.1f s left", mx(0.f, b.it.h[b.id].gum));
    }
    { // oil, and whoever rides over it
        Bench b(W, z);
        const bool went = b.mine(SLICK);
        const bool laid = b.it.patches.size() == 1;
        if (laid) {
            const V3 p = b.it.patches[0].p;
            b.him->dropIn(p.x - std::sin(b.it.patches[0].yaw) * 3, p.z - std::cos(b.it.patches[0].yaw) * 3, b.it.patches[0].yaw, 12);
            b.him->phase = RIDE;
        }
        float most = 0;
        for (int i = 0; i < 100; i++) {
            b.him->step(Input());
            b.it.step(b.me, b.f, Sim::DT);
            most = mx(most, b.it.h[b.id].slip);
        }
        check(went && laid && most > .8f && b.it.hitsThem == 1, "oil takes his edge", "%.1f s of it", most);
        b.run(PATCH_LIFE, false);
        check(b.it.patches.empty(), "and is gone in time", "%zu left", b.it.patches.size());
    }
    { // the wolf
        Bench b(W, z);
        b.place(*b.him, 35, 0, 13);
        const bool went = b.mine(WOLF);
        float at = -1;
        for (int i = 0; i < 120 * 8 && at < 0; i++) {
            b.run(Sim::DT);
            if (b.it.hitsThem)
                at = (i + 1) * Sim::DT;
        }
        check(went && at > 2 && at < 6.5f, "the wolf gets him", "after %.1f s", at);
        b.run(4);
        check(b.it.wolves.empty(), "and is off into the trees", "%zu left", b.it.wolves.size());
    }
    { // the candy cane: the meter full and the turbo alight
        Bench b(W, z), c(W, z);
        b.me.boost = c.me.boost = .1f;
        b.mine(CANDY);
        const bool lit = b.me.boost == 1 && b.me.burning;
        b.run(1);
        c.run(1);
        check(lit && b.me.spd > c.me.spd + 2 && b.me.boost > .6f, "a candy cane fills and kicks", "%.1f m/s up after a second, %.0f%% left", b.me.spd - c.me.spd, 100 * b.me.boost);
    }
    { // a chevron under him
        Bench b(W, z);
        b.it.pads.push_back({b.me.p, b.me.dir});
        b.it.step(b.me, b.f, Sim::DT);
        check(b.me.shove > 0, "a chevron pushes", "%.1f s of it", b.me.shove);
    }
    { // what each kind of hit costs him: how far short of where he would have been eight seconds on
        auto after = [&](int kind) {
            Bench b(W, z);
            b.place(*b.him, -12, 0, 15);
            if (kind == SNOWBALL || kind == NKIND)
                b.theirs(SNOWBALL);
            if (kind == NKIND)
                b.me.wobble = .6f; // already unsteady: this one has him over
            if (kind == GUM)
                b.it.since = 99, b.theirs(GUM);
            if (kind == SLICK)
                b.it.patches.push_back({v3(b.W.lineX(z + 6), b.W.H(b.W.lineX(z + 6), z + 6), z + 6), b.me.dir, 0, b.id});
            b.run(8);
            return b.me.p.z;
        };
        const float clear = after(NONE);
        const float ball = (clear - after(SNOWBALL)) / 15, down = (clear - after(NKIND)) / 15, gum = (clear - after(GUM)) / 15, oil = (clear - after(SLICK)) / 15;
        check(ball < 3 && down < 4 && gum < 3.5f && oil < 2, "a hit costs him little", "snowball %.1f s, a fall %.1f s, gum %.1f s, oil %.1f s", ball, down, gum, oil);
    }
    { // the player on the receiving end, and then left alone
        Bench b(W, z);
        b.place(*b.him, -12, 0, 15);
        const int was = b.me.crashes;
        b.theirs(SNOWBALL);
        const bool warned = b.it.threat(b.me).kind == SNOWBALL;
        b.run(2);
        const bool hit = b.it.hitsMe == 1;
        check(warned && hit && b.me.crashes <= was + 1, "a rival's snowball is warned of", "%s", b.me.crashes > was ? "down" : "a stumble");
        int after = 0;
        for (int i = 0; i < 6; i++) { // and then nothing for eight seconds, whatever they try
            b.place(b.me, 0, 0, 14);
            b.place(*b.him, -12, 0, 15);
            b.theirs(SNOWBALL);
            b.theirs(GUM);
            b.run(1);
            after = b.it.hitsMe - 1;
        }
        check(after == 0 && b.it.h[0].gum <= 0, "and left alone after", "%d more in 6 s", after);
    }
}

// what a parcel holds by place
static void dealing() {
    using namespace items;
    int lead[NKIND] = {}, last[NKIND] = {};
    for (uint i = 0; i < 4000; i++)
        lead[Items::deal(0, u01(hashu(i + 1)))]++, last[Items::deal(1, u01(hashu(i + 1)))]++;
    check(!lead[NONE] && !last[NONE] && lead[SNOWBALL] > last[SNOWBALL] && lead[SLICK] > last[SLICK] && last[WOLF] > 3 * lead[WOLF] && last[CANDY] > lead[CANDY] && last[GUM] > 3 * lead[GUM],
          "parcels suit the place", "leading %d/%d/%d/%d/%d, last %d/%d/%d/%d/%d", lead[1], lead[2], lead[3], lead[4], lead[5], last[1], last[2], last[3], last[4], last[5]);
}

struct Run {
    float clock = 0, z1 = 0, closest = 1e9f; // closest: between two hits on the player
    int phase = 0, home = 0, place = 0, hits = 0, theirs = 0, used = 0, picked = 0, falls = 0;
};
// one race. `taking`: the player picks things up and uses them as soon as they are his
static Run race(World& W, int level, uint seed, bool with, bool taking) {
    Sim me;
    me.deep = true;
    me.play = PLAY_RACE;
    me.reset(&W);
    Field f;
    f.R.s = seed;
    f.begin(&W, me, PLAY_RACE, level);
    me.start();
    items::Items it;
    it.plan(W);
    it.seed += seed;
    it.begin(PLAY_RACE, level, with);
    it.botPicks = taking;
    Run out;
    int hits = 0;
    float held = 0, last = -1e9f;
    Par par;
    for (int i = 0; i < 120 * 700 && (me.phase != DONE || me.doneT < 20); i++) {
        me.step(me.phase == RIDE ? autopilot(me, false, .5f) : Input());
        f.step(me, Sim::DT);
        it.step(me, f, Sim::DT);
        if (taking && it.h[0].item && (held += Sim::DT) > 1.5f) {
            it.useMine(me, f, false);
            held = 0;
        }
        if (it.hitsMe != hits) {
            hits = it.hitsMe;
            out.closest = mn(out.closest, i * Sim::DT - last);
            last = i * Sim::DT;
        }
        it.events.clear();
    }
    out.clock = me.clock;
    out.phase = me.phase;
    out.z1 = f.r[0].s.p.z;
    out.falls = me.crashes;
    out.hits = it.hitsMe;
    out.theirs = it.hitsThem;
    out.used = it.used;
    out.picked = it.picked;
    for (auto& q : f.r)
        out.home += q.finish > 0;
    const auto o = f.order(me);
    for (size_t i = 0; i < o.size(); i++)
        if (o[i].who < 0)
            out.place = (int)i + 1;
    return out;
}

// Mad Racing is its own row on the Ride page: it alone has any of this, and it wins nothing for Race
static void modeOnly(World& W) {
    if (!canPlay(PLAY_RACE, W)) {
        Game g;
        g.boot(&W);
        g.menuHome();
        g.act(A_MAD);
        check(!g.mad, "no Mad Racing where there is no race", "%s", CO.name.c_str());
        return;
    }
    static Game g;
    g.boot(&W);
    int asked = 0;
    g.bests = [&] { asked++; };
    auto start = [&](Act pick) {
        g.menuHome();
        g.act(pick);
        g.act(A_START);
        return g.loot.on;
    };
    const bool plain = start(Act(A_PLAY0 + PLAY_RACE)), wild = start(A_MAD), again = start(Act(A_PLAY0 + PLAY_RACE));
    check(!plain && wild && !again && !g.itemsOn && asked == 2, "only Mad Racing has pick-ups", "race %d, mad %d, race %d; bests read %d times", plain, wild, again, asked);
    std::string others;
    for (int p : {PLAY_SCORE, PLAY_TRIAL, PLAY_SLALOM, PLAY_PRACTICE, PLAY_FREE, PLAY_CHECKPOINT, PLAY_KNOCKOUT}) {
        g.menuHome();
        g.act(A_MAD); // left on Mad Racing, then off to another
        if (canPlay(p, W) && start(Act(A_PLAY0 + p)))
            others += PLAY_NAMES[p];
    }
    g.menuHome();
    g.act(Act(A_PLAY0 + NPLAY));
    g.act(A_START);
    check(others.empty() && !g.loot.on, "and no other way of riding", "%s", others.empty() ? "none" : others.c_str());
    start(A_MAD);
    g.field.place = 1;
    g.book.medal[PLAY_RACE] = 0, g.book.ridden[PLAY_RACE] = false, g.rec.race = 0;
    g.sim.phase = DONE;
    g.keepRun();
    check(!g.book.medal[PLAY_RACE] && !g.book.ridden[PLAY_RACE] && g.rec.race == 1, "a win there is its own", "place %d kept, race medal %d", g.rec.race, g.book.medal[PLAY_RACE]);
    g.menuHome();
}

static int run() {
    static World W;
    W.buildCourse();
    W.buildRange();
    W.buildSurface();
    W.plantNear();
    printf("%s: items\n", CO.name.c_str());
    dealing();
    if (canPlay(PLAY_RACE, W) || canPlay(PLAY_PRACTICE, W) || canPlay(PLAY_FREE, W))
        placing(W);
    if (canPlay(PLAY_RACE, W) && !CO.open) {
        effects(W);
        for (int level = 0; level < NLEVELS; level++) {
            const Run a = race(W, level, 90210, true, true), b = race(W, level, 90210, true, true);
            check(a.phase == DONE && a.home >= 4 && a.closest >= 7.9f, LEVEL_NAMES[level], "place %d, %d of 5 home, %d used, %d hits by them, %d on us (nearest %.0f s apart), %d falls",
                  a.place, a.home, a.used, a.theirs, a.hits, a.closest > 1e8f ? 0.f : a.closest, a.falls);
            check(a.clock == b.clock && a.z1 == b.z1 && a.used == b.used, "same race twice", "%.3f s", a.clock);
        }
        float lost = 0;
        int hits = 0;
        const int n = 8;
        for (uint s = 0; s < n; s++) { // the player leaves the parcels alone, so that only what is done to him counts
            const Run off = race(W, 1, 1000 + s * 7, false, false), on = race(W, 1, 1000 + s * 7, true, false);
            lost += on.clock - off.clock;
            hits += on.hits;
        }
        check(lost / n < 5, "what items cost a race", "%.1f s on average over %d races, %.1f hits each", lost / n, n, (float)hits / n);
    }
    modeOnly(W);
    printf(gFail ? "%d FAILED\n" : "all passed\n", gFail);
    return gFail ? 1 : 0;
}
} // namespace itemtest

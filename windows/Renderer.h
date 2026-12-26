// DOWNHILL for Windows - launch bakes, per-frame culling and encoding, adaptive resolution. Follows src/Renderer.h, written against
// windows/Gpu.h. What is new here is the temporal path: with DLSS on, the scene is drawn once per pixel with a moving sub-pixel offset
// and a motion vector for every pixel, the powder joins it before upscaling, and finishing runs at the window's own size.
#pragma once
#include "Compat.h"
#include "Gpu.h"
#include "Dlss.h"
#include "Font.h"
#include "Ads.h"
#include <future>
#include "../src/Rider.h"
#include "../src/Field.h"
#include "../src/Aura.h"
#include "../src/Nitro.h"

static double nowS() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static const MTLPixelFormat F_OUT = MTLPixelFormatBGRA8Unorm, F_HDR = MTLPixelFormatRGBA16Float,
                            F_DEP = MTLPixelFormatDepth32Float;

struct UIBatch {
    std::vector<UIQ> q;
    MTLTexture atlas = {};
};

// What a frame may spend. The picture is never drawn below 1280x720: geometry, powder and filter taps give way first, and every tier keeps
// 4x multisampling. Smaller windows are drawn at their own full size.
struct Detail {
    float scale;              // internal resolution, against 1600x900
    int lite;                 // lighter shaders
    float lod;                // distances at which timber meshes give way to portraits
    int farLod, splat, grain; // distant sheet; every nth powder splat and grain
    int rs, first;            // rider sun map half size; first terrain level (1 drops the 7 cm cells)
    float cost;               // estimated relative GPU time, used only to predict a step
};
static const Detail TIERS[] = {{1.20f, 0, 1.15f, 0, 1, 1, 0, 0, 10.6f}, {1.10f, 0, 1.05f, 0, 1, 1, 0, 0, 9.2f},
                                {1.0f, 0, 1.0f, 0, 1, 1, 0, 0, 8.0f},    {1.0f, 0, .85f, 1, 2, 1, 0, 0, 7.2f},
                                {.94f, 0, .78f, 1, 2, 1, 0, 0, 6.4f},    {.90f, 1, .72f, 1, 2, 1, 1, 0, 5.0f},
                                {.87f, 1, .66f, 1, 3, 1, 1, 0, 4.6f},    {.83f, 1, .60f, 2, 3, 2, 1, 0, 4.1f},
                                {.80f, 1, .54f, 2, 4, 2, 1, 1, 3.7f}};
static const int NTIER = sizeof(TIERS) / sizeof(Detail), TIER_FULL = 2;

// Picks the tier from measured frame turnaround: straight down to what should fit, one careful step at a time back up.
struct Governor {
    int lvl = 3, best = 0, lock = -1, skip = 0, fails = 0;
    uint seen = 0;
    double hold = 0, upAt = -1e9;
    std::vector<float> w;
    void go(int l) {
        lvl = l;
        w.clear();
        skip = 3;
    } // the next few results still belong to the old tier
    float pct(float q, size_t last) const {
        std::vector<float> s(w.end() - (long)std::min(last, w.size()), w.end());
        size_t k = std::min(s.size() - 1, (size_t)(s.size() * q));
        std::nth_element(s.begin(), s.begin() + (long)k, s.end());
        return s[k];
    }
    void feed(double now, uint seq, float ms) {
        if (lock >= 0) {
            lvl = std::min(lock, NTIER - 1);
            return;
        }
        if (lvl < best) {
            go(best);
            return;
        }
        if (seq == seen)
            return;
        seen = seq;
        if (ms <= 0)
            return;
        if (skip > 0) {
            skip--;
            return;
        }
        w.push_back(ms);
        if (w.size() > 48)
            w.erase(w.begin());
        size_t n = w.size();
        if (n < 7)
            return;
        float med = pct(.5f, 9);
        if (lvl < NTIER - 1 && (med > 22 || (n >= 18 && pct(.5f, 18) > 14.6f))) {
            int l = lvl + 1;
            while (l < NTIER - 1 && med * TIERS[l].cost / TIERS[lvl].cost > 13)
                l++;
            if (now - upAt < 8)
                fails = std::min(fails + 1, 5);
            hold = now + 4 * (1 << fails);
            go(l);
            return;
        }
        if (lvl > best && n >= 40 &&
            now > hold) { // the longer wait covers a GPU that has clocked itself down and only looks busy
            float p = pct(.8f, 48);
            if (p * TIERS[lvl - 1].cost / TIERS[lvl].cost < 11.5f || (p < 13.2f && now > hold + 10)) {
                if (now - upAt > 20 && fails > 0)
                    fails--;
                upAt = now;
                hold = now + 1;
                go(lvl - 1);
            }
        }
    }
};

static int sunTiles = 0, sunRushed = 0; // of an open mountain's sun map: how many were drawn, and how many all in one frame
struct Renderer {
    MTLCommandQueue queue;
    std::string err;
    static const int UIMAX = 4096;
    float shut = 0; // 0..1: in a tunnel, where no snow falls and the eye opens to the dark
    float bank = 0; // 0..1: how deep in a bank of cloud he is
    float gain = 1, vignette = 1, shutter = 1; // the player's brightness, corners and motion blur, as designed at 1
    bool contrast = false, calm = false;       // yellow and black gates; no gate flash
    float turboBlur = 0;                       // the turbo burning, for a longer smear
    float skyLit = 0, skyHem = 0;              // the northern lights, coming and going with the glow, and how high they hang
    World* W = nullptr;
    FrameU base;
    V3 sun, sunF;
    struct Pipes {
        MTLRenderPipelineState ter, far, sky, tree, life, imp, rider, halo, grain, flake, fall, wind, puff, glow, spark, fin;
        MTLComputePipelineState pow, light, shaft;
    } pipe[3]; // full, lite, temporal
    MTLRenderPipelineState pUp, pUI, pTreeSh, pTerSh, pImpB, pShade;
    MTLComputePipelineState kSky, kGClr;
    MTLComputePipelineState kWide, kFarV, kFarB, kClear, kStamp, kMip, kSplat, kRes, kOcc, kGrains, kRidSh, kDown,
        kBlur, kCompose;
    MTLDepthStencilState dWrite, dRead, dShadow;
    MTLTexture tC, tCN, tPack, tWear, tW, tFC, tTL, tFb, tNT, tBG, tSM, tTrail, tTrailLv[TRAIL_MIPS + 1], tRS[2], tWM, tAds, tSky,
        tShade, tImA, tImB, vDens, vLight, vOcc;
    F4 impDim[6]; // portrait half width, foot, top
    MTLBuffer bPatchI, bFarV, bMV, bMI, bGrid, bGrain;
    struct FarLod {
        MTLBuffer b;
        int bands = 0, cs = 1, rs = 1;
    } farLod[3];
    struct MR {
        uint32_t v, i, n;
    };
    std::vector<MR> mr;
    std::mutex errLock;
    enum {
        L0 = 0,
        L1 = 6,
        R0 = 12,
        R1 = 15,
        PROPS = 18,
        GATES_ = 19, // the course gates, and the slalom: the mode shows one or the other
        POLES = 20,
        NMESH = 21,
        IMP = 21,
        NBUCKET = 22
    }; // the last bucket holds portraits, which have no mesh
    static const int COLS = 2048, ROWS = 720, SECT = 32, RINGN = 3, MAXSPLAT = 170000, MAXGRAIN = 28000, FLAKES = 1500;
    struct Slot {
        MTLBuffer patch, inst, prim, was, em, cum, ui, tiles, puff, life, cast, glow;
    } slot[RINGN];
    // Life.h keeps its meshes and instances apart from the timber's: one buffer of each, and a range per shape
    static const int MAXLIFE = 1024;
    MTLBuffer bLV, bLI, bLiftI;
    MR lifeMr[LM_N];
    int ring = 0;
    size_t instCap = 0;
    struct Targets {
        int W = 0, H = 0, S = 0, OW = 0, OH = 0; // drawn size, samples, finished size
        MTLTexture msC, msD, hdr, dep, pow, b0, b1, c0, c1, ldr;
        MTLTexture own, mix, mv, out, ui; // temporal only: the rider's motion, colour with powder, motion, upscaled, interface alone
    } T;
    std::vector<Targets> pool;
    Detail ql = TIERS[TIER_FULL];
    // frames handed to the GPU and not yet finished. Callers keep this below RINGN, so a slot is never written while it is being read
    std::atomic<int> busy{0};
    std::atomic<uint> done{0};
    std::atomic<float> gpuMs{0}, turnMs{0};
    std::atomic<double> lastEnd{0};
    std::atomic<bool> lost{false};
    bool trailInit = false;
    int tox = 0, toz = 0, frameNo = 0;
    float lit = 1, jx = 0, jy = 0;
    bool gen = false; // this frame feeds frame generation
    V3 lastCam{};
    V3 drifted{}; // how far the wind has carried the falling snow
    double lastT = 0;
    int lastTris = 0;
    std::vector<TInst> bucket[NBUCKET], forest;

    // ------------------------------------------------ helpers
    bool fail(const std::string& s) {
        std::lock_guard<std::mutex> g(errLock);
        if (!err.empty())
            return false;
        err = s;
        if (!gpu.err.empty())
            err += ": " + gpu.err;
        return false;
    }
    MTLTexture tex2(MTLPixelFormat f, int w, int h, bool mips, MTLTextureUsage u) {
        int n = 1;
        while (mips && (std::max(w, h) >> n))
            n++;
        return makeTexture(f, w, h, 1, 1, n, 1, u);
    }
    MTLTexture tex3(MTLPixelFormat f, int x, int y, int z, MTLTextureUsage u = MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite) {
        return makeTexture(f, x, y, z, 1, 1, 1, u);
    }
    static void put(const MTLTexture& t, const void* p, size_t, int lv = 0) {
        if (t)
            fillTexture(t, p, lv);
    }
    static MTLBuffer buf(const void* p, size_t n) { return p ? makeStatic(p, n) : makeBuffer(n, MAPPED); }
    static void d1(MTLComputeCommandEncoder& e, const MTLComputePipelineState& p, size_t n) {
        e.setComputePipelineState(p);
        e.threads((uint32_t)n, 1, 1);
    }
    static void d2(MTLComputeCommandEncoder& e, const MTLComputePipelineState& p, size_t w, size_t h) {
        e.setComputePipelineState(p);
        e.threads((uint32_t)w, (uint32_t)h, 1);
    }
    static void d3(MTLComputeCommandEncoder& e, const MTLComputePipelineState& p, size_t x, size_t y, size_t z) {
        e.setComputePipelineState(p);
        e.threads((uint32_t)x, (uint32_t)y, (uint32_t)z);
    }
    MTLComputePipelineState kern(const char* n, int lite = 0) {
        MTLComputePipelineState p = makeKernel(n, lite);
        if (!p)
            fail(std::string("kernel ") + n);
        return p;
    }
    MTLRenderPipelineState rend(const char* v, const char* f, MTLPixelFormat col, MTLPixelFormat dep, int ms, int blend, bool a2c,
                                int lite = 0) { // blend: 1 premultiplied, 2 multiply
        RenderSetup o;
        o.v = v;
        o.f = f;
        o.lite = lite;
        if (col != MTLPixelFormatInvalid)
            o.color = {col};
        o.depth = dep;
        o.samples = ms;
        o.blend = blend;
        o.coverage = a2c;
        o.clampDepth = o.bias = dep == MTLPixelFormatDepth16Unorm; // the sun maps
        if (lite == 2 && dep == F_DEP) { // the temporal scene pass carries the rider's motion beside the colour
            o.color.push_back(MTLPixelFormatRGBA32Float);
            o.writes = !strcmp(f, "haloF") || (strcmp(v, "riderV") && strcmp(v, "treeV") && strcmp(v, "lifeV") && strcmp(v, "fallV") && strcmp(v, "sparkV")) ? 1 : 2; // and that of flags, crowd, Life.h, falling snow
            o.samples = 1;
            o.coverage = false;
        }
        MTLRenderPipelineState p = makeRender(o);
        if (!p)
            fail(std::string("pipeline ") + v);
        return p;
    }
    static F4 tInstRot(const Tree& t) { return {std::cos(t.yaw), std::sin(t.yaw), t.tx, t.tz}; }
    static TInst tInst(const Tree& t, float fade) {
        uint h = hashu((uint)(int)(t.x * 131) ^ hashu((uint)(int)(t.z * 57)));
        return {{t.x, t.y, t.z, t.s}, tInstRot(t), {u01(h), fade, t.H, (float)t.var}};
    }

    // ------------------------------------------------ the sun map of an open mountain
    // Everywhere else the whole run is baked once. Here the run is as wide as it is long, so a few tiles take turns: those the
    // rider is on and coming to are kept, each centred on where he is likely to cross it, and the next is drawn into a spare
    // layer a few hundred trees at a time, then put into use all at once.
    static const int LAYERS = 5, CASTS = 6000, CAST_STEP = 220, STRIPS = 10;
    static constexpr float SUN_STRIDE = 230, SUN_EXT = 300;
    struct { // what the last frame cost the processor, ms, and what it did to the sun map: for --hidden
        float sun = 0, cull = 0, all = 0;
        int strips = 0, casts = 0;
    } cost;
    struct SunLayer {
        int tile = 1 << 30; // which stretch along the sun map's first axis; this one is none
        F4 at{};
        bool ready = false;
    } layer[LAYERS];
    struct {
        int layer = -1;
        size_t done = 0; // of the casters
        int ground = 0; // strips of it down so far, then whatever was built on it
        std::vector<std::pair<int, TInst>> casts; // mesh, and where
    } sunJob;
    float sunA = 0, sunB = 0, sunDrift = 0; // where he was a little while ago, and how he is moving across for each metre along
    F4 sunTile(float a, float b, V3 near) const { // the point of the mountain that the middle of a tile falls on
        const V3 A = {base.shA.x, base.shA.y, base.shA.z}, B = {base.shB.x, base.shB.y, base.shB.z};
        const V3 q = near + A * (a - dot(near, A)) + B * (b - dot(near, B));
        float best = 0, least = 1e9f;
        for (float t = -500; t <= 500; t += 8) {
            const V3 p = q + sun * t;
            const float e = std::fabs(p.y - W->H(p.x, p.z) - 5) + .02f * std::fabs(t);
            if (e < least)
                least = e, best = t;
        }
        return {a, b, dot(q + sun * best, sun), -9999};
    }
    void sunFollow(MTLCommandBuffer& cb, Slot& S, FrameU& F, V3 rider, bool cut) {
        const V3 A = {base.shA.x, base.shA.y, base.shA.z}, B = {base.shB.x, base.shB.y, base.shB.z};
        const float a = dot(rider, A), b = dot(rider, B);
        const int mine = (int)std::floor((a - base.shA.w) / SUN_STRIDE);
        const float into = (a - base.shA.w) / SUN_STRIDE - (float)mine;
        // his way across the hill over the last few seconds, not over the last turn: or every carve would move the tiles ahead
        if (cut || std::fabs(b - sunB) > 60 || a < sunA - 5)
            sunA = a, sunB = b, sunDrift = 0;
        else if (a > sunA + 45) {
            sunDrift = lrp(sunDrift, mx(-.6f, mn(.6f, (b - sunB) / (a - sunA))), .5f);
            sunA = a, sunB = b;
        }
        static const int WANT[4] = {0, 1, 2, -1};
        auto across = [&](int k) { return b + (k > 0 ? mx(-90.f, mn(90.f, .7f * sunDrift * SUN_STRIDE * ((float)k + .5f - into))) : 0.f); };
        auto held = [&](int tile) {
            for (int i = 0; i < LAYERS; i++)
                if (layer[i].ready && layer[i].tile == tile)
                    return i;
            return -1;
        };
        size_t room = CASTS, at = 0;
        for (int turn = 0; turn < 3; turn++) {
            if (sunJob.layer < 0) { // what is missing, or has been left to one side, soonest needed first
                int k = 0;
                for (; k < 4; k++) {
                    const int i = held(mine + WANT[k]);
                    if (i < 0 || std::fabs(layer[i].at.y - across(WANT[k])) > (WANT[k] == 0 ? 75.f : WANT[k] < 0 ? 1e9f : 85.f + 25 * (float)WANT[k]))
                        break;
                }
                if (k == 4)
                    break;
                int spare = -1, worst = -1;
                for (int i = 0; i < LAYERS; i++) {
                    const int d = layer[i].tile - mine, need = !layer[i].ready ? 100 : d < -1 || d > 2 ? 50 : held(layer[i].tile) != i ? 40 : 0;
                    if (need > worst)
                        worst = need, spare = i;
                }
                if (worst <= 0)
                    break;
                sunJob.layer = spare;
                sunJob.done = 0;
                sunJob.ground = 0;
                sunJob.casts.clear();
                SunLayer& L = layer[spare];
                L.ready = false;
                L.tile = mine + WANT[k];
                L.at = sunTile(base.shA.w + ((float)L.tile + .5f) * SUN_STRIDE, across(WANT[k]), rider);
                const float half = SUN_EXT * .5f + 16;
                auto add = [&](const Tree& t, int m) {
                    const V3 p = {t.x, t.y, t.z};
                    if (std::fabs(dot(p, A) - L.at.x) < half && std::fabs(dot(p, B) - L.at.y) < half)
                        sunJob.casts.push_back({m, tInst(t, 1)});
                };
                for (auto& t : W->nearT)
                    add(t, L1 + t.var);
                for (auto& t : W->rocks)
                    add(t, R1 + t.var);
                std::stable_sort(sunJob.casts.begin(), sunJob.casts.end(), [](const auto& p, const auto& q) { return p.first < q.first; });
            }
            SunLayer& L = layer[sunJob.layer];
            const bool now = held(mine) < 0; // nothing to stand on: all of it, this once
            // a little each frame: a strip of the ground, or what was built, or some of the trees
            const size_t n = !now && sunJob.ground <= STRIPS ? 0 : std::min({sunJob.casts.size() - sunJob.done, now ? room : (size_t)CAST_STEP, room});
            MTLRenderPassDescriptor rp;
            rp.depth.texture = tSM;
            rp.depth.slice = sunJob.layer;
            rp.depth.loadAction = sunJob.ground ? MTLLoadActionLoad : MTLLoadActionClear;
            rp.depth.clear[0] = 1;
            MTLRenderCommandEncoder e = cb.renderCommandEncoder(rp);
            e.setDepthStencilState(dShadow);
            e.setDepthBias(3, 1.5f, .01f);
            e.setVertexBytes(&base, sizeof base, 0);
            e.setVertexBytes(&W->G, sizeof W->G, 1);
            e.setVertexBytes(&L.at, sizeof L.at, 3);
            e.setVertexTexture(tC, 0);
            e.setVertexTexture(tW, 1);
            e.setFragmentTexture(tBG, 0);
            const int until = now ? STRIPS + 1 : std::min(STRIPS + 1, sunJob.ground + 1);
            if (sunJob.ground < STRIPS && until > sunJob.ground) {
                const int r0 = 340 * sunJob.ground / STRIPS, r1 = 340 * std::min(until, STRIPS) / STRIPS;
                e.setRenderPipelineState(pTerSh);
                e.drawPrimitives(MTLPrimitiveTypeTriangle, (size_t)r0 * 510 * 6, (size_t)(r1 - r0) * 510 * 6);
                cost.strips += until - sunJob.ground;
            }
            if (until == STRIPS + 1 && sunJob.ground <= STRIPS) { // tunnels, bridges, signs: those that stand on this tile
                const TInst whole = {{0, 0, 0, 1}, {1, 0, 0, 0}, {0, 1, 0, -1}};
                const MR& q = lifeMr[LM_STATIC];
                e.setRenderPipelineState(pTreeSh);
                e.setVertexBuffer(bLV, 0, 1);
                e.setVertexBytes(&whole, sizeof whole, 2);
                for (const LifeChunk& k : W->life->chunks)
                    if (std::fabs(dot(k.c, A) - L.at.x) < SUN_EXT * .5f + k.r && std::fabs(dot(k.c, B) - L.at.y) < SUN_EXT * .5f + k.r)
                        e.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, k.count, MTLIndexTypeUInt32, bLI, (q.i + k.first) * 4, 1, (int)q.v, 0);
            }
            const bool begun = sunJob.ground <= STRIPS;
            sunJob.ground = std::max(sunJob.ground, until);
            if (n) {
                e.setRenderPipelineState(pTreeSh);
                e.setVertexBuffer(bMV, 0, 1);
                e.setVertexBuffer(S.cast, 0, 2);
                TInst* to = (TInst*)S.cast.contents + at;
                for (size_t i = 0; i < n; i++)
                    to[i] = sunJob.casts[sunJob.done + i].second;
                for (size_t i = 0; i < n;) {
                    size_t j = i;
                    const int m = sunJob.casts[sunJob.done + i].first;
                    while (j < n && sunJob.casts[sunJob.done + j].first == m)
                        j++;
                    e.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, mr[(size_t)m].n, MTLIndexTypeUInt32, bMI, mr[(size_t)m].i * 4, j - i, (int)mr[(size_t)m].v, at + i);
                    i = j;
                }
            }
            e.endEncoding();
            at += n;
            room -= n;
            sunJob.done += n;
            cost.casts += (int)n;
            if (sunJob.ground > STRIPS && (!begun || now) && sunJob.done >= sunJob.casts.size()) {
                for (int i = 0; i < LAYERS; i++) // the one it replaces
                    if (i != sunJob.layer && layer[i].tile == L.tile)
                        layer[i].ready = false, layer[i].tile = 1 << 30;
                L.ready = true;
                sunJob.layer = -1;
                sunTiles++;
                sunRushed += now;
            }
            if (!now)
                break;
        }
        F.shA.w = base.shA.w + (float)(mine - 1) * SUN_STRIDE;
        F.shB.w = 4;
        for (int k = 0; k < 4; k++) {
            const int i = held(mine - 1 + k);
            F.tile[k] = i < 0 ? F4{-1e6f, 0, 0, 0} : layer[i].at;
            if (i >= 0)
                F.tile[k].w = (float)i;
        }
    }

    // ------------------------------------------------ launch
    // Again for another mountain: the pipelines stay, everything baked is made anew. No frame may be in flight.
    bool init(World* w) {
        double t0 = nowS();
        W = w;
        mr.clear();
        forest.clear();
        lastPrims.clear();
        trailInit = false;
        lit = 1;
        lastT = 0;
        memset(&base, 0, sizeof base);
        std::vector<Mesh> meshes(NMESH);
        Bake bough;
        std::vector<__fp16> tile, fbm;
        const int TN = 1024, FN2 = 512;
        if (w->T.empty())
            w->buildCourse();
        std::vector<std::future<void>> g;
        auto later = [&](std::function<void()> f) { g.push_back(std::async(std::launch::async, std::move(f))); };
        later([&] { w->buildRange(); });
        later([&] { bough = makeBough(); });
        later([&] {
            tile = makeSnowTile(TN);
            fbm = makeFbm(FN2);
        });
        later([&] {
            par(PROPS, [&](int m) {
                if (m < R0) {
                    int v = m % 6;
                    meshes[m] = makeTree(m >= L1, v == 4 ? GHOST : v == 5 ? SNAG : FIR, 50 + v, TREE_H[v], TREE_W[v]);
                } else if (m < R1)
                    meshes[m] = makeRock(900 + (m - R0) * 17, 44, 64);
                else
                    meshes[m] = makeRock(900 + (m - R1) * 17, 18, 26);
            });
        });
        if (w->C.empty()) {
            w->buildSurface();
            w->plantNear();
        }
        MTLPixelFormat no = MTLPixelFormatInvalid;
        const bool built = bool(kCompose);
        std::vector<std::function<void()>>
            jobs; // both builds of every pipeline up front, side by side: nothing compiles during play
        for (int v = 0; v < 3; v++) {
            Pipes* p = &pipe[v];
            const int ms = 4;
            jobs.push_back([=, this] { p->imp = rend("impV", "impF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->shaft = kern("shafts", v); });
            jobs.push_back([=, this] { p->rider = rend("riderV", "riderF", F_HDR, F_DEP, ms, 0, true, v); });
            jobs.push_back([=, this] { p->halo = rend("riderV", "haloF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->tree = rend("treeV", "treeF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->life = rend("lifeV", "treeF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->ter = rend("terrainV", "terrainF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->far = rend("farV", "farF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->sky = rend("skyV", "skyF", F_HDR, F_DEP, ms, 0, false, v); });
            jobs.push_back([=, this] { p->grain = rend("grainV", "grainF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->puff = rend("puffV", "puffF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->glow = rend("glowV", "glowF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->spark = rend("sparkV", "glowF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->flake = rend("flakeV", "grainF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->fall = rend("fallV", "fallF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->wind = rend("windV", "windF", F_HDR, F_DEP, ms, 1, false, v); });
            jobs.push_back([=, this] { p->fin = rend("finalV", "finalF", F_OUT, no, 1, 0, false, v); });
            jobs.push_back([=, this] { p->pow = kern("powder", v); });
            jobs.push_back([=, this] { p->light = kern("lightVol", v); });
        }
        jobs.push_back([=, this] {
            pUp = rend("skyV", "upF", F_OUT, no, 1, 0, false);
            pUI = rend("uiV", "uiF", F_OUT, no, 1, 1, false);
        });
        jobs.push_back([=, this] {
            pTreeSh = rend("treeShV", "treeShF", no, MTLPixelFormatDepth16Unorm, 1, 0, false);
            pTerSh = rend("terShV", nullptr, no, MTLPixelFormatDepth16Unorm, 1, 0, false);
        });
        jobs.push_back([=, this] {
            kWide = kern("wideBake");
            kFarV = kern("farVerts");
        });
        jobs.push_back([=, this] { kFarB = kern("farBake"); });
        jobs.push_back([=, this] {
            kClear = kern("trailClear");
            kStamp = kern("trailStamp");
            kMip = kern("trailMip");
        });
        jobs.push_back([=, this] {
            kSplat = kern("splat");
            kRes = kern("resolveDens");
            kOcc = kern("occupancy");
        });
        jobs.push_back([=, this] {
            kGrains = kern("grains");
            kDown = kern("bloomDown");
            kBlur = kern("blurK");
        });
        jobs.push_back([=, this] { kRidSh = kern("riderShadow"); });
        jobs.push_back([=, this] { kCompose = kern("compose"); });
        jobs.push_back([=, this] {
            kSky = kern("skyBake");
            kGClr = kern("gridClear");
            pShade = rend("shadeV", "shadeF", MTLPixelFormatR8Unorm, no, 1, 2, false);
        });
        jobs.push_back([=, this] {
            RenderSetup o;
            o.v = "impBakeV";
            o.f = "impBakeF";
            o.color = {MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm};
            o.writes = 2;
            o.depth = F_DEP;
            pImpB = makeRender(o);
            if (!pImpB)
                fail("pipeline impBake");
        });
        if (!built)
            par((int)jobs.size(), [&](int i) { jobs[(size_t)i](); });
        if (!err.empty())
            return false;
        dWrite = {MTLCompareFunctionGreaterEqual, true};
        dRead = {MTLCompareFunctionGreaterEqual, false};
        dShadow = {MTLCompareFunctionLess, true};
        for (auto& f : g)
            f.get();
        if (w->farT.empty())
            w->plantFar();
        meshes[PROPS] = makeProps(*w, PROP_FIXED);
        meshes[GATES_] = makeProps(*w, PROP_GATES);
        meshes[POLES] = makeProps(*w, PROP_POLES);
        fprintf(stderr, "world ready %.2fs  %zu + %zu trees\n", nowS() - t0, w->nearT.size(), w->farT.size());
        upload(meshes, bough, tile, TN, fbm, FN2);
        if (!err.empty())
            return false;
        setupSun();
        bake();
        if (!err.empty())
            return false;
        fprintf(stderr, "startup %.2fs on %s, GPU memory %.2f GB\n", nowS() - t0, gpu.name.c_str(),
                gpu.allocated.load() / 1e9);
        return true;
    }
    // the lead calls this when WEATHER or WEATHER_TURN changes. Nothing is baked from it; only the upscaler's history is stale
    void weatherChanged() { cutW = 0; }
    // what the snow is like, everywhere on the run. Again when the player asks for other snow; the GPU must be idle
    void snowfall() {
        const Geo& g = W->G;
        std::vector<__fp16> pack((size_t)g.cnx * g.cnz * 4);
        par(g.cnz, [&, this](int j) {
            for (int i = 0; i < g.cnx; i++) {
                float half;
                const float x = g.cx0 + i * g.ccell, z = g.cz0 + j * g.ccell, dx = W->across(x, z, half);
                const F4 snow = W->snowAt(x, z);
                __fp16* o = &pack[((size_t)j * g.cnx + i) * 4];
                o[0] = snow.x;
                o[1] = snow.y;
                o[2] = snow.z;
                o[3] = dx;
            }
        });
        put(tPack, pack.data(), (size_t)g.cnx * 8);
    }
    void upload(std::vector<Mesh>& M, const Bake& bough, const std::vector<__fp16>& tile, int TN,
                const std::vector<__fp16>& fbm, int FN2) {
        const Geo& G = W->G;
        const MTLTextureUsage R = MTLTextureUsageShaderRead, RW = R | MTLTextureUsageShaderWrite;
        tC = tex2(MTLPixelFormatR32Float, G.cnx, G.cnz, false, R);
        put(tC, W->C.data(), (size_t)G.cnx * 4);
        // Bake the board's actual contact materials once. The last channel follows
        // the piste centreline, so groomer ribs stay continuous around its bends.
        std::vector<__fp16> cn((size_t)G.cnx * G.cnz * 4);
        par(G.cnz, [&, this](int j) {
            for (int i = 0; i < W->G.cnx; i++) {
                const Geo& g = W->G;
                float x = g.cx0 + i * g.ccell, z = g.cz0 + j * g.ccell, gx, gz;
                W->grad(x, z, .25f, gx, gz);
                size_t k = (size_t)j * g.cnx + i;
                float half;
                const float dx = W->across(x, z, half);
                float rock = ss(1.0f, 1.5f, std::sqrt(gx * gx + gz * gz)) * ss(2, 8, std::fabs(dx) - half);
                cn[k * 4] = gx;
                cn[k * 4 + 1] = gz;
                cn[k * 4 + 2] = W->AO[k] < 0 ? -W->AO[k] : mx(.35f, W->AO[k]); // under nought: inside a tunnel
                if (!CO.gorges.empty() && W->gorgeAt(x, z, 4) >= 0) // its walls are rock, run or no run
                    rock = ss(.95f, 1.35f, std::sqrt(gx * gx + gz * gz));
                if (W->AO[k] < 0) // ice, not rock
                    rock = 0;
                // below a fifth of dye, and no rock: the lee of a bump
                cn[k * 4 + 3] = W->DYE[k] > 0 || rock > 0 ? W->DYE[k] - rock : .2f * W->LEE[k];
            }
        });
        tCN = tex2(MTLPixelFormatRGBA16Float, G.cnx, G.cnz, true, R);
        put(tCN, cn.data(), (size_t)G.cnx * 8);
        if (CO.open) // a wide mountain's sheets are big, and these have done their work
            for (auto* v : {&W->AO, &W->DYE, &W->LEE})
                std::vector<float>().swap(*v);
        tPack = tex2(MTLPixelFormatRGBA16Float, G.cnx, G.cnz, true, R);
        tWear = CO.open ? tex2(MTLPixelFormatRGBA8Unorm, 4, 4, true, R) : tex2(MTLPixelFormatRGBA8Unorm, G.cnx, G.cnz, true, R);
        if (CO.open) { // nobody has worn a line here
            const std::vector<uint8_t> none(4 * 4 * 4, 0);
            put(tWear, none.data(), 16);
        } else {
            std::vector<uint8_t> wear((size_t)G.cnx * G.cnz * 4);
            par(G.cnz, [&, this](int j) {
                for (int i = 0; i < W->G.cnx; i++) {
                    const float x = W->G.cx0 + i * W->G.ccell, z = W->G.cz0 + j * W->G.ccell;
                    float ribbon, dark, polish, side;
                    W->rough.paint(x, z, x - W->xc(z), ribbon, dark, polish, side);
                    uint8_t* o = &wear[((size_t)j * W->G.cnx + i) * 4];
                    o[0] = (uint8_t)(ribbon * 255 + .5f);
                    o[1] = (uint8_t)(dark * 255 + .5f);
                    o[2] = (uint8_t)(polish * 255 + .5f);
                    o[3] = (uint8_t)(sat(side / 8 + .5f) * 255 + .5f);
                }
            });
            put(tWear, wear.data(), (size_t)G.cnx * 4);
        }
        snowfall();
        tTL = tex2(MTLPixelFormatRGBA16Float, TN, TN, true, R);
        put(tTL, tile.data(), (size_t)TN * 8);
        tFb = tex2(MTLPixelFormatRGBA16Float, FN2, FN2, true, R);
        put(tFb, fbm.data(), (size_t)FN2 * 8);
        tBG = tex2(MTLPixelFormatRGBA8Unorm, bough.w, bough.h, true, R);
        for (int l = 0; l < (int)bough.mip.size() && l < (int)tBG.mipmapLevelCount; l++)
            put(tBG, bough.mip[l].data(), (size_t)std::max(1, bough.w >> l) * 4, l);
        {
            std::vector<uint16_t> n(64 * 64 * 64);
            Rng r{99};
            for (auto& v : n)
                v = (uint16_t)(r() * 65535);
            tNT = tex3(MTLPixelFormatR16Unorm, 64, 64, 64, R);
            put(tNT, n.data(), 128);
        }
        tW = tex2(MTLPixelFormatR32Float, G.wn, G.wn, false, RW);
        tFC = tex2(gpu.canShrink(MTLPixelFormatRG11B10Float) ? MTLPixelFormatRG11B10Float : MTLPixelFormatRGBA16Float, 8192, 4096, true, RW | MTLTextureUsageRenderTarget);
        tTrail = tex2(MTLPixelFormatRGBA16Float, TRAIL_N, TRAIL_N, true, RW | MTLTextureUsageRenderTarget);
        tRS[0] = tex2(MTLPixelFormatR32Float, 512, 512, false, RW);
        tRS[1] = tex2(MTLPixelFormatR32Float, 256, 256, false, RW);
        for (int l = 0; l <= TRAIL_MIPS; l++)
            tTrailLv[l] = tTrail.level(l);
        vDens = tex3(MTLPixelFormatR16Float, GX, GY, GZ);
        vLight = tex3(MTLPixelFormatR16Float, GX / 2, GY / 2, GZ / 2);
        vOcc = tex3(MTLPixelFormatR16Float, GX / BRICK, GY / BRICK, GZ / BRICK);
        tSky = tex2(MTLPixelFormatRG8Unorm, 8192, 1024, false, RW);
        tShade = tex2(MTLPixelFormatR8Unorm, 4096, 4096, true, R | MTLTextureUsageRenderTarget);
        {
            tImA = makeTexture(MTLPixelFormatRGBA8Unorm, IMP_W, IMP_H, 1, 6 * IMP_AZ, 9, 1, R | MTLTextureUsageRenderTarget);
            tImB = makeTexture(MTLPixelFormatRGBA8Unorm, IMP_W, IMP_H, 1, 6 * IMP_AZ, 9, 1, R | MTLTextureUsageRenderTarget);
            for (int v = 0; v < 6; v++) {
                float w = .5f, h = 1;
                for (auto& q : M[(size_t)(L0 + v)].v) {
                    w = mx(w, std::hypot(q.p[0], q.p[2]));
                    h = mx(h, q.p[1]);
                }
                impDim[v] = {w * 1.02f, -.5f, h + .1f, 0};
            }
        }
        size_t nv = 0, ni = 0;
        for (auto& m : M) {
            mr.push_back({(uint32_t)nv, (uint32_t)ni, (uint32_t)m.i.size()});
            nv += m.v.size();
            ni += m.i.size();
        }
        std::vector<MV> av(nv);
        std::vector<uint32_t> ai(ni);
        for (size_t k = 0; k < M.size(); k++) {
            memcpy(&av[mr[k].v], M[k].v.data(), M[k].v.size() * sizeof(MV));
            memcpy(&ai[mr[k].i], M[k].i.data(), M[k].i.size() * 4);
        }
        bMV = buf(av.data(), nv * sizeof(MV));
        thingsSeen = 0;
        bMI = buf(ai.data(), ni * 4);
        {
            std::vector<MV> lv;
            std::vector<uint32_t> li;
            for (int k = 0; k < LM_N; k++) {
                const Mesh& m = W->life->mesh[k];
                lifeMr[k] = {(uint32_t)lv.size(), (uint32_t)li.size(), (uint32_t)m.i.size()};
                lv.insert(lv.end(), m.v.begin(), m.v.end());
                li.insert(li.end(), m.i.begin(), m.i.end());
            }
            if (li.empty())
                lv.resize(1), li.resize(3);
            bLV = buf(lv.data(), lv.size() * sizeof(MV));
            bLI = buf(li.data(), li.size() * 4);
            const LInst still = {{0, 0, 0, 1}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, -1}};
            bLiftI = buf(&still, sizeof still);
        }
        std::vector<uint16_t> pi;
        for (int z = 0; z < 32; z++)
            for (int x = 0; x < 32; x++) {
                uint16_t a = (uint16_t)(z * 33 + x), b = a + 1, c = a + 33, d = c + 1;
                for (uint16_t v : {a, c, d, a, d, b})
                    pi.push_back(v);
            }
        bPatchI = buf(pi.data(), pi.size() * 2);
        static const int FS[3][2] = {
            {1, 2},
            {1, 4},
            {2, 4}}; // column and row strides over the one vertex sheet. Shading is baked, so only outlines feel them
        for (int k = 0; k < 3; k++) {
            FarLod& L = farLod[k];
            L.cs = FS[k][0];
            L.rs = FS[k][1];
            const int SC = COLS / SECT;
            std::vector<uint32_t> fi;
            L.bands = 0;
            for (int z = 0; z + 1 < ROWS; z += L.rs, L.bands++) {
                int z1 = std::min(ROWS - 1, z + L.rs);
                for (int x = 0; x < SC; x += L.cs) {
                    uint32_t a = (uint32_t)(z * (COLS + 1) + x), b = a + (uint32_t)L.cs,
                             c = (uint32_t)(z1 * (COLS + 1) + x), d = c + (uint32_t)L.cs;
                    for (uint32_t v : {a, c, d, a, d, b})
                        fi.push_back(v);
                }
            }
            L.b = buf(fi.data(), fi.size() * 4);
        }
        bFarV = makeBuffer((size_t)(COLS + 1) * ROWS * 12, LOCAL);
        bGrid = makeBuffer((size_t)GX * GY * GZ * 4, LOCAL);
        bGrain = makeBuffer(MAXGRAIN * 32, LOCAL);
        // Tree poses, varieties and dither seeds never change. Bake them in draw order.
        forest.reserve(W->nearT.size() + W->farT.size());
        for (auto* stand : {&W->nearT, &W->farT})
            for (const Tree& t : *stand)
                forest.push_back(tInst(t, 1));
        instCap = (W->nearT.size() + W->farT.size()) * 5 / 4 + W->rocks.size() * 2 + 64;
        for (auto& s : slot) {
            s.patch = buf(nullptr, 640 * sizeof(PatchI));
            s.inst = buf(nullptr, instCap * sizeof(TInst));
            s.prim = buf(nullptr, (1 + MAXGUEST) * 128 * sizeof(Prim)); // the player, then the rivals; 128 of them end on a 256-byte boundary
            s.was = buf(nullptr, (1 + MAXGUEST) * 128 * sizeof(Prim));
            s.puff = buf(nullptr, MAXPUFF * sizeof(PuffI));
            s.glow = buf(nullptr, MAXGLOW * sizeof(LifeGlow));
            s.life = buf(nullptr, MAXLIFE * sizeof(LInst));
            s.cast = CO.open ? buf(nullptr, CASTS * sizeof(TInst)) : MTLBuffer();
            s.em = buf(nullptr, 400 * sizeof(EmState));
            s.cum = buf(nullptr, 400 * 4);
            s.ui = buf(nullptr, UIMAX * sizeof(UIQ));
            if (!s.inst || !s.ui || !s.was)
                fail("frame buffer allocation failed");
        }
        for (const MTLTexture& t :              {tC, tCN, tPack, tWear, tTL, tFb, tBG, tNT, tW, tFC, tTrail, tTrailLv[0], tTrailLv[TRAIL_MIPS],
              tRS[0], tRS[1], tSky, tShade, tImA, tImB, vDens, vLight, vOcc})
            if (!t)
                fail("texture allocation failed");
        if (!bMV || !bFarV || !bGrid)
            fail("buffer allocation failed");
        makeBanner();
    }
    void makeBanner() { // the finish cloth, lettered with a system face
        const int w = 1536, h = 144;
        std::vector<uint8_t> px((size_t)w * h, 0);
        Face f("Jost-Medium", 92);
        float wd = 0;
        for (const char* c = "DOWNHILL"; *c; c++)
            wd += f.advance((uint32_t)*c) + 26;
        float x = (w - wd + 26) * .5f;
        for (const char* c = "DOWNHILL"; *c; c++) {
            f.draw((uint32_t)*c, px.data(), w, h, x, h - 40.f);
            x += f.advance((uint32_t)*c) + 26;
        }
        for (int y = 0; y < h; y++)
            if (y < 5 || y >= h - 5)
                memset(&px[(size_t)y * w], 255, w);
        tWM = tex2(MTLPixelFormatR8Unorm, w, h, false, MTLTextureUsageShaderRead);
        put(tWM, px.data(), w);
        if (ads.valid()) { // once: the art is handed over the first time, and the next mountain raised keeps the texture
            tAds = tex2(MTLPixelFormatRGBA8Unorm, AdArt::W, AdArt::H, true, MTLTextureUsageShaderRead | MTLTextureUsageRenderTarget);
            put(tAds, ads.get().px.data(), AdArt::W * 4);
        }
    }
    std::future<AdArt> ads = std::async(std::launch::async, [] { return AdArt(); }); // drawn while everything else is made ready
    void setupSun() {
        auto dir = [](float el, float az) {
            el *= PI / 180;
            az *= PI / 180;
            return v3(std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el));
        };
        sun = dir(CO.sun[0], CO.sun[1]);
        sunF = dir(CO.sunFar[0], CO.sunFar[1]);
        base.jit = {0, 0, 0, CO.fog};
        V3 r0 = norm(cross(UP, sun)), w0 = cross(sun, r0), s = v3(0, W->H(0, 1440) - W->H(0, 0), 1440),
           A = norm(r0 * dot(s, r0) + w0 * dot(s, w0)), B = cross(sun, A);
        float lo = 1e9f, hi = -1e9f;
        for (float z = -60; z <= W->zRun() - 15; z += 20) // the whole run, however long
            for (float dx = -75; dx <= 75; dx += 75) {
                float x = W->xc(z) + dx, a = dot(v3(x, W->H(x, z), z), A);
                lo = mn(lo, a);
                hi = mx(hi, a);
            }
        if (CO.open) {
            base.sun = f4(sun, 0);
            base.sunF = f4(sunF, 0);
            base.shA = f4(A, 0); // the tiles are counted from the start, either way
            base.shB = f4(B, (float)LAYERS);
            base.shP = {SUN_STRIDE, SUN_EXT, 700, SUN_EXT / 4096};
            for (auto& q : layer)
                q = SunLayer();
            sunJob.layer = -1;
            return;
        }
        const float ext = 160;
        // each tile is another 4096 depth map, so a long run takes them wider rather than more of them
        int n = std::min(CO.longRun() ? 16 : MAXTILE, (int)std::ceil((hi - lo) / 152));
        float stride = mx(152.f, (hi - lo) / n);
        base.sun = f4(sun, 0);
        base.sunF = f4(sunF, 0);
        base.shA = f4(A, lo);
        base.shB = f4(B, (float)n);
        base.shP = {stride, mx(ext, stride + 6), 700, ext / 4096};
        for (int k = 0; k < n; k++) {
            float ak = lo + (k + .5f) * stride, bz = 0, be = 1e9f;
            for (float z = -80; z < W->zRun() + 25; z += 1) {
                float d = std::fabs(dot(v3(W->xc(z), W->H(W->xc(z), z), z), A) - ak);
                if (d < be) {
                    be = d;
                    bz = z;
                }
            }
            V3 p = v3(W->xc(bz), W->H(W->xc(bz), bz) + 5, bz);
            base.tile[k] = {ak, dot(p, B), dot(p, sun), bz};
        }
    }
    // cloud over the dome, a portrait of every tree on eight bearings, and the shade of the outer forest
    void bakeScenery(std::vector<MTLCommandBuffer>& cbs) {
        MTLCommandBuffer cb = queue.commandBuffer();
        MTLComputeCommandEncoder e = cb.computeCommandEncoder();
        e.setTexture(tSky, 0);
        d2(e, kSky, tSky.width, tSky.height);
        e.endEncoding();
        MTLTexture z = tex2(F_DEP, IMP_W, IMP_H, false, MTLTextureUsageRenderTarget);
        if (!z) {
            fail("portrait depth allocation failed");
            return;
        }
        for (int v = 0; v < 6; v++)
            for (int k = 0; k < IMP_AZ; k++) {
                MTLRenderPassDescriptor rp;
                for (auto& t : {tImA, tImB}) {
                    Attachment a;
                    a.texture = t;
                    a.slice = v * IMP_AZ + k;
                    a.loadAction = MTLLoadActionClear;
                    rp.color.push_back(a);
                }
                rp.depth.texture = z;
                rp.depth.loadAction = MTLLoadActionClear;
                rp.depth.keep = false;
                float an = 2 * PI * k / IMP_AZ;
                F4 A = {std::cos(an), std::sin(an), 0, 0};
                const MR& q = mr[(size_t)(L0 + v)];
                MTLRenderCommandEncoder r = cb.renderCommandEncoder(rp);
                r.setRenderPipelineState(pImpB);
                r.setDepthStencilState(dWrite);
                r.setVertexBuffer(bMV, 0, 1);
                r.setVertexBytes(&A, sizeof A, 2);
                r.setVertexBytes(&impDim[v], sizeof(F4), 3);
                r.setFragmentBytes(&A, sizeof A, 2);
                r.setFragmentTexture(tBG, 0);
                r.setFragmentTexture(tNT, 1);
                r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, q.n, MTLIndexTypeUInt32, bMI, q.i * 4, 1, q.v, 0);
                r.endEncoding();
            }
        const World* w = W;
        std::vector<Tree> all; // on an open mountain, of every tree: the sun map only reaches so far
        if (CO.open) {
            all = w->nearT;
            all.insert(all.end(), w->farT.begin(), w->farT.end());
        }
        const std::vector<Tree>& ft = CO.open ? all : w->farT;
        std::vector<F4> sh(ft.size() + 1, F4{-9999, -9999, 1, 1});
        F4* sp = sh.data();
        const float hh = std::hypot(sun.x, sun.z), hx = -sun.x / hh, hz = -sun.z / hh, te = sun.y / hh;
        const int NJ = 64;
        par(NJ, [=, &ft](int j) {
            for (size_t i = ft.size() * (size_t)j / NJ; i < ft.size() * (size_t)(j + 1) / NJ;
                 i++) { // length follows the slope the shade falls on
                const Tree& t = ft[i];
                const float *T0 = w->T.data(), *M0 = w->MAP.data(),
                            sl = (groundW(t.x + hx * 12, t.z + hz * 12, 9, T0, M0, w->G) -
                                  groundW(t.x, t.z, 9, T0, M0, w->G)) /
                                 12;
                sp[i] = {t.x, t.z, mx(3, mn(60, t.H / mx(.16f, te + sl))), TREE_W[t.var] * t.s};
            }
        });
        MTLBuffer bs = buf(sh.data(), sh.size() * sizeof(F4));
        MTLRenderPassDescriptor rp;
        rp.color.resize(1);
        rp.color[0].texture = tShade;
        rp.color[0].loadAction = MTLLoadActionClear;
        for (float& c : rp.color[0].clear)
            c = 1;
        F4 A = {hx, hz, 0, 0};
        MTLRenderCommandEncoder r = cb.renderCommandEncoder(rp);
        r.setRenderPipelineState(pShade);
        r.setVertexBuffer(bs, 0, 0);
        r.setVertexBytes(&A, sizeof A, 1);
        r.setVertexBytes(&w->G, sizeof w->G, 2);
        r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, sh.size());
        r.endEncoding();
        cb.generateMipmaps(tImA);
        cb.generateMipmaps(tAds);
        cb.generateMipmaps(tImB);
        cb.generateMipmaps(tShade);
        cb.commit();
        cbs.push_back(cb);
    }
    void bake() {
        Geo G = W->G;
        MTLBuffer bT = buf(W->T.data(), W->T.size() * 4), bM = buf(W->MAP.data(), W->MAP.size() * 4);
        size_t N = (size_t)G.fn * G.fn;
        std::vector<uint16_t> hm(N);
        const float* mp = W->MAP.data();
        uint16_t* hp = hm.data();
        const float lo = G.lo, span = G.span;
        par(G.fn, [=](int j) {
            for (int i = 0; i < G.fn; i++) {
                size_t k = (size_t)j * G.fn + i;
                hp[k] = (uint16_t)(sat((mp[k] - lo) / span) * 65535);
            }
        });
        MTLTexture tH =
            tex2(MTLPixelFormatR16Unorm, G.fn, G.fn, false, MTLTextureUsageShaderRead);
        put(tH, hm.data(), (size_t)G.fn * 2);
        std::vector<MTLCommandBuffer> cbs;
        {
            MTLCommandBuffer cb = queue.commandBuffer();
            cb.generateMipmaps(tCN);
            cb.generateMipmaps(tPack);
            cb.generateMipmaps(tWear);
            cb.generateMipmaps(tTL);
            cb.generateMipmaps(tFb);
            MTLComputeCommandEncoder e = cb.computeCommandEncoder();
            e.setBytes(&G, sizeof G, 0);
            e.setBuffer(bT, 0, 1);
            e.setBuffer(bM, 0, 2);
            e.setTexture(tW, 0);
            d2(e, kWide, G.wn, G.wn);
            e.setBuffer(bFarV, 0, 3);
            d2(e, kFarV, COLS + 1, ROWS);
            e.endEncoding();
            cb.commit();
            cbs.push_back(cb);
        }
        bakeScenery(cbs);
        PostU U;
        U.a = f4(sun, 0);
        U.b = f4(sunF, 0);
        const uint FW = 8192, FH = 4096, step = 256;
        for (uint y = 0; y < FH; y += step) { // in slices, so no single submission holds the display
            MTLCommandBuffer cb = queue.commandBuffer();
            MTLComputeCommandEncoder e = cb.computeCommandEncoder();
            uint R[4] = {y, FW, FH, 0};
            e.setBytes(&G, sizeof G, 0);
            e.setBuffer(bT, 0, 1);
            e.setBuffer(bM, 0, 2);
            e.setBytes(&U, sizeof U, 3);
            e.setBytes(R, 16, 4);
            e.setTexture(tH, 0);
            e.setTexture(tFC, 1);
            e.setTexture(tNT, 2);
            d2(e, kFarB, FW, step);
            e.endEncoding();
            if (y + step >= FH) {
                cb.generateMipmaps(tFC);
            }
            cb.commit();
            cbs.push_back(cb);
        }
        int n = (int)base.shB.w;
        tSM = makeTexture(MTLPixelFormatDepth16Unorm, 4096, 4096, 1, std::max(2, n), 1, 1, MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead);
        if (!tSM) {
            fail("sun map allocation failed");
            return;
        }
        V3 A = {base.shA.x, base.shA.y, base.shA.z}, B = {base.shB.x, base.shB.y, base.shB.z};
        float half = base.shP.y * .5f + 16;
        for (int k = 0; k < (CO.open ? 0 : n); k++) {
            std::vector<TInst> in[NMESH];
            F4 tl = base.tile[k];
            auto add = [&](const Tree& t, int m) {
                V3 p = {t.x, t.y, t.z};
                if (std::fabs(dot(p, A) - tl.x) < half && std::fabs(dot(p, B) - tl.y) < half)
                    in[m].push_back(tInst(t, 1));
            };
            for (auto& t : W->nearT)
                add(t, (std::fabs(t.x - W->xc(t.z)) < 27 ? L0 : L1) + t.var);
            for (auto& t : W->farT)
                if (t.z < W->zRun() + 25 && std::fabs(t.x - W->xc(t.z)) < 100)
                    add(t, L1 + t.var);
            for (auto& t : W->rocks)
                add(t, R0 + t.var);
            std::vector<TInst> all;
            size_t off[NMESH];
            for (int m = 0; m < NMESH; m++) {
                off[m] = all.size();
                all.insert(all.end(), in[m].begin(), in[m].end());
            }
            if (all.empty())
                all.push_back(TInst());
            MTLBuffer bi = buf(all.data(), all.size() * sizeof(TInst));
            MTLRenderPassDescriptor rp;
            rp.depth.texture = tSM;
            rp.depth.slice = k;
            rp.depth.loadAction = MTLLoadActionClear;
            rp.depth.clear[0] = 1;
            MTLCommandBuffer cb = queue.commandBuffer();
            MTLRenderCommandEncoder e = cb.renderCommandEncoder(rp);
            e.setDepthStencilState(dShadow);
            e.setDepthBias(3, 1.5f, .01f);
            e.setVertexBytes(&base, sizeof base, 0);
            e.setVertexBytes(&G, sizeof G, 1);
            e.setVertexBytes(&tl, sizeof tl, 3);
            e.setVertexTexture(tC, 0);
            e.setVertexTexture(tW, 1);
            e.setRenderPipelineState(pTerSh);
            e.drawPrimitives(MTLPrimitiveTypeTriangle, 0, (CO.real() ? 510 : 310) * 340 * 6);
            e.setRenderPipelineState(pTreeSh);
            e.setVertexBuffer(bMV, 0, 1);
            e.setFragmentTexture(tBG, 0);
            for (int m = 0; m < NMESH; m++)
                if (!in[m].empty()) {
                    e.setVertexBuffer(bi, 0, 2);
                    e.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, mr[m].n, MTLIndexTypeUInt32, bMI, mr[m].i * 4, in[m].size(), (int)mr[m].v, off[m]);
                }
            if (!W->life->chunks.empty()) { // the towers and stations throw shadows too
                const TInst whole = {{0, 0, 0, 1}, {1, 0, 0, 0}, {0, 1, 0, -1}};
                const MR& q = lifeMr[LM_STATIC];
                e.setVertexBuffer(bLV, 0, 1);
                e.setVertexBytes(&whole, sizeof whole, 2);
                e.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, q.n, MTLIndexTypeUInt32, bLI, q.i * 4, 1, (int)q.v, 0);
            }
            e.endEncoding();
            cb.commit();
            cbs.push_back(cb);
        }
        if (CO.open) { // all lit, until the rider is known
            for (int k = 0; k < n; k++) {
                MTLRenderPassDescriptor rp;
                rp.depth.texture = tSM;
                rp.depth.slice = k;
                rp.depth.loadAction = MTLLoadActionClear;
                rp.depth.clear[0] = 1;
                MTLCommandBuffer cb = queue.commandBuffer();
                cb.renderCommandEncoder(rp).endEncoding();
                cb.commit();
                cbs.push_back(cb);
            }
        } else
            for (int k = 0; k < n; k++) // from here on a tile says which layer it is in
                base.tile[k].w = (float)k;
        for (auto& cb : cbs) {
            cb.waitUntilCompleted();
            if (cb.failed()) {
                fail("launch bake");
                return;
            }
        }
        W->MAP.clear();
        W->MAP.shrink_to_fit();
    }

    // ------------------------------------------------ per frame
    // With an output size the temporal path is set up: one sample a pixel, finished at that size.
    bool resize(int w, int h, int ow = 0, int oh = 0) {
        w = std::max(320, w & ~1);
        h = std::max(180, h & ~1);
        const int sm = ow ? 1 : 4;
        if (!ow) {
            ow = w;
            oh = h;
        }
        if (T.W == w && T.H == h && T.S == sm && T.OW == ow && T.OH == oh)
            return true;
        // Reuse the largest map seen so far across detail changes. In-flight buffers stay alive
        // until their frame has finished even if a window resize replaces them here.
        size_t bytes = (riderTiles(512, 512) + 64 + 4 * riderTiles(w, h) + MAXGUEST * 64) * sizeof(RiderTile);
        for (auto& s : slot) {
            if (!s.tiles || s.tiles.length < bytes)
                s.tiles = buf(nullptr, bytes);
            if (!s.tiles)
                return false;
        }
        for (auto& p : pool)
            if (p.W == w && p.H == h && p.S == sm && p.OW == ow && p.OH == oh) {
                T = p;
                return true;
            } // a tier seen before costs nothing to return to
        T = Targets();
        const MTLTextureUsage R = MTLTextureUsageShaderRead, A = MTLTextureUsageRenderTarget, C = MTLTextureUsageShaderWrite;
        const bool temporal = sm == 1;
        std::vector<MTLTexture*> all;
        auto make = [&](MTLTexture& t, MTLPixelFormat f, int x, int y, MTLTextureUsage u, int n = 1) {
            t = makeTexture(f, x, y, 1, 1, 1, n, u);
            all.push_back(&t);
        };
        if (temporal) {
            make(T.own, MTLPixelFormatRGBA32Float, w, h, A | R);
            make(T.mix, F_HDR, w, h, R | C);
            make(T.mv, MTLPixelFormatRG16Float, w, h, R | C);
            make(T.out, F_HDR, ow, oh, R | C);
            make(T.ui, F_OUT, ow, oh, A | R);
        } else {
            make(T.msC, F_HDR, w, h, A, sm);
            make(T.msD, F_DEP, w, h, A, sm);
        }
        make(T.hdr, F_HDR, w, h, A | R);
        make(T.dep, F_DEP, w, h, A | R);
        make(T.pow, F_HDR, w / 2, h / 2, R | C);
        int a = (ow + 3) / 4, b = (oh + 3) / 4, c = (a + 3) / 4, d = (b + 3) / 4;
        make(T.b0, F_HDR, a, b, R | C);
        make(T.b1, F_HDR, a, b, R | C);
        make(T.c0, F_HDR, c, d, R | C);
        make(T.c1, F_HDR, c, d, R | C);
        make(T.ldr, F_OUT, ow, oh, A | R);
        for (auto* t : all)
            if (!*t) {
                T = Targets();
                return false;
            }
        T.W = w;
        T.H = h;
        T.S = sm;
        T.OW = ow;
        T.OH = oh;
        if ((int)pool.size() >= NTIER)
            pool.erase(pool.begin());
        pool.push_back(T);
        return true;
    }
    void setTier(int i) { ql = TIERS[std::max(0, std::min(NTIER - 1, i))]; }
    void windowChanged() {
        pool.clear();
    } // sizes kept for the old window are no use; frames in flight hold their own references
    static void budget(int dw, int dh, float scale, int& w, int& h) {
        double px = 1600.0 * 900 * scale * scale, s = std::min(1.0, std::sqrt(px / std::max(1.0, (double)dw * dh)));
        w = (int)std::lround(dw * s);
        h = (int)std::lround(dh * s);
    }
    void sunlit(V3 p, bool snap) { // is the snow round the rider in sun? tints the bounce light
        float v = 1;
        int b = (int)((p.z + 60) / 8);
        for (int k = std::max(0, b); k <= std::min((int)W->bins.size() - 1, b + 8); k++)
            for (int i : W->bins[k]) {
                const Obst& o = W->obst[i];
                if (o.kind)
                    continue;
                float dx = o.x - p.x, dz = o.z - p.z, hh = std::hypot(sun.x, sun.z),
                      t = (dx * sun.x + dz * sun.z) / (hh * hh);
                if (t <= 0)
                    continue;
                float l = std::fabs(dx * sun.z - dz * sun.x) / hh, y = p.y + 1 + t * sun.y - o.y, u = y / o.h;
                if (u < 0 || u > 1)
                    continue;
                v = mn(v, ss(.45f, 1.5f, l / (1.9f * (1 - u) * o.h / 13 + .05f)));
            }
        lit = snap ? v : lit + (v - lit) * .16f;
    }
    // Limit the expensive per-ray sphere tests to parts of the rider that can reach this tile.
    // Allocate the camera map and orthographic shadow map together, once per in-flight slot.
    static size_t riderTiles(int w, int h) {
        return size_t((w + RIDER_TILE - 1) / RIDER_TILE) * ((h + RIDER_TILE - 1) / RIDER_TILE);
    }
    static void binRider(RiderTile* tiles, int w, int h, const Rig& rig, int n, V3 origin, V3 right, V3 up, V3 forward,
                         float halfWidth, bool sunMap, float pad = 0) {
        const int pitch = (w + RIDER_TILE - 1) / RIDER_TILE;
        const float scale = .5f * w / halfWidth;
        memset(tiles, 0, riderTiles(w, h) * sizeof(*tiles));
        for (int i = 0; i < n; ++i) {
            const Prim& b = rig.P[i];
            V3 c = {b.o.x, b.o.y, b.o.z};
            if (b.m.x < .5f || b.m.x > 3.5f)
                c = c + v3(b.Y.x, b.Y.y, b.Y.z) * (.5f * b.o.w);
            c = c - origin;
            // Include both gather pads, plus a little slack for float error far down the run.
            float r = b.e.w + b.m.z + .032f + pad;
            float x = dot(c, right), y = dot(c, up) * (sunMap ? 1.f : -1.f);
            float z = sunMap ? 1.f : dot(c, forward), dz = sunMap ? 0.f : r;
            int x0 = 0, y0 = 0, x1 = w - 1, y1 = h - 1;
            if (z > dz + .001f) {
                // Project the enclosing box. A sphere crossing the eye plane takes the full map.
                auto project = [&](float a, float sign, int dim) {
                    float q = a + sign * r;
                    float pixel = .5f * dim + scale * q / (z - (q * sign > 0 ? dz : -dz));
                    return int(mx(0, mn(dim - 1, pixel + sign * 2)));
                };
                x0 = project(x, -1, w);
                x1 = project(x, 1, w);
                y0 = project(y, -1, h);
                y1 = project(y, 1, h);
            }
            for (int v = y0 / RIDER_TILE; v <= y1 / RIDER_TILE; v++)
                for (int u = x0 / RIDER_TILE; u <= x1 / RIDER_TILE; u++)
                    tiles[v * pitch + u].bits[i / 32] |= 1u << (i % 32);
        }
    }

    // binRider for the screen, kept to one rectangle of tiles
    static void binPart(std::vector<RiderTile>& out, int x0, int y0, int x1, int y1, int w, int h, const Rig& rig, int n, const Cam& cam) {
        const int pitch = x1 - x0 + 1;
        out.assign((size_t)pitch * (y1 - y0 + 1), RiderTile{});
        const float scale = .5f * w / cam.tanH;
        for (int i = 0; i < n; ++i) {
            const Prim& b = rig.P[(size_t)i];
            V3 c = {b.o.x, b.o.y, b.o.z};
            if (b.m.x < .5f || b.m.x > 3.5f)
                c = c + v3(b.Y.x, b.Y.y, b.Y.z) * (.5f * b.o.w);
            c = c - cam.p;
            const float r = b.e.w + b.m.z + .032f, x = dot(c, cam.r), y = -dot(c, cam.u), z = dot(c, cam.f);
            int a0 = x0, b0 = y0, a1 = x1, b1 = y1;
            if (z > r + .001f) {
                auto project = [&](float a, float sign, int dim) {
                    const float q = a + sign * r, pixel = .5f * dim + scale * q / (z - (q * sign > 0 ? r : -r));
                    return (int)mx(-1e6f, mn(1e6f, pixel + sign * 2));
                };
                a0 = std::max(x0, project(x, -1, w) / RIDER_TILE - 1); // one more than needed: division rounds toward zero
                a1 = std::min(x1, project(x, 1, w) / RIDER_TILE);
                b0 = std::max(y0, project(y, -1, h) / RIDER_TILE - 1);
                b1 = std::min(y1, project(y, 1, h) / RIDER_TILE);
            }
            for (int v = b0; v <= b1; v++)
                for (int u = a0; u <= a1; u++)
                    out[(size_t)(v - y0) * pitch + (u - x0)].bits[i / 32] |= 1u << (i % 32);
        }
    }
    std::vector<RiderTile> guestTiles;

    // s.stamps is consumed. target may be a drawable or an offscreen texture.
    std::vector<Prim> lastPrims;
    std::vector<RiderTile> tileScratch;
    F4 lastCamF4[4]{};
    int cutW = 0;
    // the others in the picture. Filled by the game for each frame, and used up by it
    struct Guest {
        Body body;
        Suit suit;
        bool ghost = false;
        int who = 0; // the same rider from frame to frame
        int board = 0;  // their board's graphic (Kit.h), 0 the plain one
        float size = 1; // and how tall they are drawn
        Worn worn{};    // what they have on (Wardrobe.h); its suit is the one above
    };
    struct PuffI {
        float x, y, z, r, a, spin, dye, hot;
    };
    static const int MAXGUEST = 16; // riders besides the player that can be drawn; MAXRIV of them throw sun shadows
    static const int MAXPUFF = 760; // the rivals' snow first, then whatever Life.h is stirring
    static const int MAXGLOW = 6000; // lamps, flares, flashes and sparks (Night.h)
    int torch = 0;                   // the head torch option: 0 at dusk and by night, 1 on, 2 off
    int torchOwn = -1;               // the player's torch as pressed on the run, over the option; -1 until it is
    int lampsLit = 0;                // how many lit the last picture, for tests and proofs
    std::vector<Guest> guests;
    Suit suit{}; // the player's jacket, set by the game and kept; all zero is the orange it was made in
    Worn worn{};      // and everything they have on; all zero is the figure as first made
    bool deck = false; // show the board by itself, large
    int board = 0; // the player's board graphic and height, likewise
    float size = 1;
    std::vector<Puff> puffs;
    std::vector<std::pair<int, LInst>> extra; // pick-ups (src/ItemDraw.h): shapes posed by whoever runs the race, and their lights
    std::vector<LifeGlow> extraGlow;
    uint32_t thingsSeen = 0, thingsNext = 0; // World::thingsSerial as last written to the card
    MTLBuffer thingsStage[4];                // more than can be in flight, so none is written while it is read
    std::vector<Prim> guestPrims[MAXGUEST];
    struct Drawn { // a guest on his way to the screen
        F4 q, bb0, bb1, own;
        Suit suit;
        int board;
        Worn worn;
        int nPrim;
        size_t prim, tiles;
        float glow;
    };
    static bool rect(V3 lo, V3 hi, const Cam& cam, float asp, F4& q) { // the part of the screen a box covers, in clip units
        q = {1, 1, -1, -1};
        bool full = false;
        int behind = 0;
        for (int k = 0; k < 8; k++) {
            V3 p = v3(k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z) - cam.p;
            float z = dot(p, cam.f);
            if (z < .15f) {
                full = true;
                behind++;
                continue;
            }
            float x = dot(p, cam.r) / z / cam.tanH, y = dot(p, cam.u) / z / (cam.tanH * asp);
            q = {mn(q.x, x), mn(q.y, y), mx(q.z, x), mx(q.w, y)};
        }
        if (behind == 8)
            return false;
        if (full)
            q = {-1, -1, 1, 1};
        q = {mx(-1, q.x - .004f), mx(-1, q.y - .006f), mn(1, q.z + .004f), mn(1, q.w + .006f)};
        return q.x < q.z && q.y < q.w;
    }
    // the grade of the hour and the lamps that reach the snow this frame, for the shaders
    void lampFrame(FrameU& F, Life& life, V3 rider, V3 ahead, float z) {
        Hour hr = HOURS[CO.light];
        { // under cloud the low sun has less of its colour to give
            const float k = .62f * skyAt(z).cloud;
            for (float* c : {hr.hi, hr.lo}) {
                const float l = .3f * c[0] + .5f * c[1] + .2f * c[2];
                for (int i = 0; i < 3; i++)
                    c[i] = lrp(c[i], l * (i == 2 ? 1.10f : i ? 1.f : .95f), k);
            }
        }
        F.gradeHi = {hr.hi[0], hr.hi[1], hr.hi[2], hr.fade};
        F.gradeLo = {hr.lo[0], hr.lo[1], hr.lo[2], hr.amount};
        const bool lit = nightHour();
        Life::Lamp got[MAXLAMP];
        float weight[MAXLAMP];
        static const std::vector<Life::Lamp> none;
        const V3 focus = rider + norm(v3(ahead.x, 0, ahead.z) + v3(0, 0, 1e-3f)) * 14.f;
        const int n = pickLamps(lit ? life.lamps : none, life.moving, life.passing, focus, got, weight);
        const float dusk = CO.light == 2 ? .72f : 1.f;
        for (int i = 0; i < n; i++) {
            const Life::Lamp& l = got[i];
            const bool round = l.cone >= PI;
            const float out = round ? -2.f : std::cos(l.cone), in = round ? -1.f : std::cos(l.cone * (l.cone < TORCH_CONE ? .08f : .45f));
            const float k = weight[i] * dusk;
            F.spot[i * 3] = f4(l.p, l.range);
            F.spot[i * 3 + 1] = f4(l.dir, out);
            F.spot[i * 3 + 2] = f4(l.col * k, 1.f / mx(.05f, in - out));
        }
        F.night = {(float)n, lit ? 1.f : 0.f, 0, 0};
        lampsLit = n;
    }
    void frame(MTLCommandBuffer cb, MTLTexture target, Sim& s, const Body& b, const Cam& cam, double simT,
               double wall, float fade, const UIBatch& ui) {
        Slot& S = slot[ring];
        ring = (ring + 1) % RINGN;
        frameNo++;
        const bool temporal = T.S == 1;
        const Pipes& PL = pipe[temporal ? 2 : ql.lite];
        MTLTexture RSM = tRS[ql.rs];
        const Geo G = W->G;
        FrameU F = base;
        F.suit[0] = suit.jacket, F.suit[1] = suit.pants, F.suit[2] = suit.helmet;
        F.suit[1].w = (float)board; // which graphic is on the deck and the base
        for (int i = 0; i < 4; i++)
            F.wear[i] = worn.wear[i];
        if (deck && F.wear[3].w > 0)
            F.wear[3].z += 2; // on show, not in the snow
        float asp = (float)T.H / T.W;
        V3 cp = cam.p;
        float dtc = (float)mx(1e-3f, (float)(wall - lastT));
        V3 cv = (cp - lastCam) * (1 / dtc);
        const bool cut = dtc > .25f || len(cv) > 60 || cutW != T.W * T.S; // nothing on screen follows from the last picture
        cutW = T.W * T.S;
        if (dtc > .25f || len(cv) > 60)
            cv = v3(0, 0, 0);
        lastCam = cp;
        lastT = wall;
        F.camP = f4(cp, (float)std::fmod(wall, 4096));
        F.camR = f4(cam.r, cam.tanH);
        F.camU = f4(cam.u, cam.tanH * asp);
        F.camF = f4(cam.f, 2 * cam.tanH / T.W * std::sqrt(float(T.W) / T.OW)); // detail finer than a drawn pixel survives upscaling
        F.W = T.W;
        F.Hh = T.H;
        F.frame = frameNo;
        F.cvel = f4(cv, shutter / 110);
        if (temporal) {
            const F4 now[4] = {F.camP, F.camR, F.camU, F.camF};
            if (cut)
                memcpy(lastCamF4, now, sizeof now);
            F.pP = lastCamF4[0];
            F.pR = lastCamF4[1];
            F.pU = lastCamF4[2];
            F.pF = lastCamF4[3];
            memcpy(lastCamF4, now, sizeof now);
            auto halton = [](int i, int b) {
                float f = 1, v = 0;
                for (; i > 0; i /= b)
                    v += (f /= b) * (i % b);
                return v;
            };
            const float up = float(T.OW) / T.W;
            const int phase = 1 + frameNo % std::max(8, int(8 * up * up + .5f));
            jx = halton(phase, 2) - .5f;
            jy = halton(phase, 3) - .5f;
            F.jit = {2 * jx / T.W, -2 * jy / T.H, 5.588238f * (frameNo & 63), CO.fog};
        }
        sunlit(b.p, s.trailReset);
        const double c0_ = nowS();
        cost = {};
        if (CO.open)
            sunFollow(cb, S, F, b.p, cut || s.trailReset);
        cost.sun = (float)((nowS() - c0_) * 1000);
        const SkyNow sk = skyAt(b.p.z);
        F.rider = f4(b.p, lrp(lit, .6f, .8f * sk.cloud));
        {
            const float gust = gustAt(wall), step = std::min(dtc, .1f);
            const V3 gale = v3(.9f + sk.storm * (4 + 7 * gust), -(1.0f + .2f * sk.storm), .3f + 2.2f * sk.storm * gust);
            auto carry = [&](float& a, float v, float span) { a = std::fmod(a + v * step, span); }; // spans the snow's boxes divide
            carry(drifted.x, gale.x, 4032);
            carry(drifted.y, gale.y, 96);
            carry(drifted.z, gale.z, 192);
            float haze = sk.fall / (lrp(200.f, 115.f, sk.storm) * (1 + .12f * sk.storm * (1 - gust)));
            haze += bank * bank * bank * .5f; // in the cloud between two stages of a long descent: at 1 there is nothing to be seen
            const float in = W->caves.empty() ? 0.f : W->inCave(cp);
            shut = cut ? in : shut + (in - shut) * (1 - std::exp(-3 * step));
            haze *= 1 - in;
            F.wx = {mx(sk.cloud, sat(2.5f * bank)), mx(sk.fall * (1 - in), sat(1.6f * bank - .4f)), sk.storm * (1 - in), haze};
            F.wind = f4(drifted, gust);
            F.gale = f4(gale, step);
            float landing = 0; // how much of the last half second's spray is from a landing or a fall
            for (size_t i = s.em.size() > 60 ? s.em.size() - 60 : 0; i < s.em.size(); i++)
                landing = mx(landing, sat(s.em[i].v.w) * sat(s.em[i].p.w));
            // streaks follow the camera's own speed, so a still or paused view has none; less with calm, none with no motion blur
            const float rush = .85f * ss(13.f, 30.f, len(cv)) + (len(cv) > 8 ? .75f * b.nitro : 0.f);
            F.fx = {landing, sat(rush) * sat(shutter * (1 + .5f * b.nitro)) * (calm ? .3f : 1.f) * (1 - .6f * s.focusS), ss(1.25f, 1.9f, HOURS[CO.light].window), ss(9.f, 24.f, len(cv)) * (calm ? .3f : 1.f)};
            float gx, gz;
            W->grad(b.p.x, b.p.z, 2.5f, gx, gz);
            F.slope = {gx, gz, 0, 0};
        }
        F.slope.z = b.glow; // the Aurora about him
        F.slope.w = calm ? 1.f : 0.f;
        // up over a second and a half when the glow is complete, away over three as it goes
        const bool skyNew = skyLit <= 0;
        skyLit = sat(skyLit + (b.glow > .01f ? dtc / 1.5f : -dtc / 3.f));
        // the hem a third of the way down the picture, following the lens only slowly so that it stays put in the sky
        const float hem = std::clamp(std::asin(std::clamp(F.camF.y, -1.f, 1.f)) + std::atan(.27f * F.camU.w), -.30f, .20f);
        skyHem = skyNew ? hem : skyHem + (hem - skyHem) * (1 - std::exp(-dtc * 1.2f));
        F.aur = {skyLit, calm ? 1.f : 0.f, CO.light >= 3 ? 1.f : CO.light == 2 ? .6f : CO.light == 1 ? .2f : 0.f, skyHem};
        Rig rig;
        rig.cut = worn.cut;
        if (deck)
            buildDeck(b, rig);
        else {
            buildRider(b, (float)std::fmod(wall, 4096), rig);
            sizeRig(rig, b, size);
        }
        F.nPrim = (int)std::min<size_t>(rig.P.size(), 32 * RIDER_WORDS);
        memcpy(S.prim.contents, rig.P.data(), (size_t)F.nPrim * sizeof(Prim));
        if (temporal) {
            if (cut || lastPrims.size() != rig.P.size())
                lastPrims = rig.P;
            memcpy(S.was.contents, lastPrims.data(), (size_t)F.nPrim * sizeof(Prim));
            lastPrims = rig.P;
        }
        V3 lo, hi;
        rig.bounds(lo, hi);
        const float halo = b.glow > .02f ? .27f : 0.f; // room for the glow about him (HALO in the shader)
        lo = lo - v3(halo, halo, halo), hi = hi + v3(halo, halo, halo);
        F.bb0 = f4(lo, 0);
        F.bb1 = f4(hi, 0);
        V3 rr = norm(cross(UP, sun)), ru = cross(sun, rr), rc = (lo + hi) * .5f;
        F.rsO = f4(rc, 1.55f);
        F.rsR = f4(rr, 0);
        F.rsU = f4(ru, 0);
        int rs = (int)RSM.width;
        size_t sunTiles = (riderTiles(rs, rs) + 63) & ~(size_t)63; // keeps the second map on a 256-byte boundary
        tileScratch.resize(sunTiles + riderTiles(T.W, T.H)); // built in ordinary memory: the mapped kind is slow to read back
        auto* tiles = tileScratch.data();
        binRider(tiles, rs, rs, rig, F.nPrim, rc, rr, ru, sun, F.rsO.w, true);
        binRider(tiles + sunTiles, T.W, T.H, rig, F.nPrim, cp, cam.r, cam.u, cam.f, cam.tanH, false, halo);
        memcpy(S.tiles.contents, tiles, tileScratch.size() * sizeof(RiderTile));
        // the others: the same figure in his own colours. Each gets a tile map of just the part of the screen he covers
        std::vector<Drawn> drawn;
        int cast = 0;
        // whose head torches are to be lit: where each head is, and which way its owner is going
        std::vector<Life::Torch> torches;
        auto torchOf = [&](const Rig& g, const Body& body, int who, bool own) {
            for (const Prim& q : g.P)
                if ((int)q.m.y == M_HELMET) {
                    V3 way = v3(body.v.x, 0, body.v.z);
                    torches.push_back({v3(q.o.x, q.o.y, q.o.z), len(way) > 2 ? norm(way) : headOf(body.yaw), who, own});
                    return;
                }
        };
        if (!deck)
            torchOf(rig, b, 0, true);
        {
            size_t at = (tileScratch.size() + 63) & ~(size_t)63;
            const size_t room = S.tiles.length / sizeof(RiderTile);
            if (guests.size() > MAXRIV) // a crowd: nearest first, so that they get the shadows and the room
                std::stable_sort(guests.begin(), guests.end(), [&](const Guest& x, const Guest& y) { return len(x.body.p - b.p) < len(y.body.p - b.p); });
            const float sight = guests.size() > MAXRIV ? 260.f : 700.f; // and the far ones of a crowd are a few pixels each
            for (const Guest& g : guests) {
                if (g.who < 0 || g.who >= MAXGUEST)
                    continue;
                auto& was = guestPrims[g.who];
                const float away = len(g.body.p - cp);
                if (away > sight) {
                    was.clear();
                    continue;
                }
                if (!g.ghost && len(g.body.p - b.p) < 60 && cast < MAXRIV)
                    F.riv[cast++] = f4(g.body.p + UP * .1f, .55f + .75f * g.body.stance);
                bool veil = g.ghost; // one who gets between the lens and the player is seen through
                {
                    const V3 way = b.p + UP * .7f - cp, q = g.body.p + UP * .7f - cp;
                    const float L = len(way), f = L > .1f ? dot(q, way) / L : 0;
                    veil |= L < 12 && f < L - .7f && f > -.5f && len(q - way * (f / mx(L, .1f))) < .85f;
                    veil |= away < 1.9f;
                }
                Rig h;
                h.cut = g.worn.cut;
                buildRider(g.body, (float)std::fmod(wall, 4096) + 7.3f * g.who, h);
                sizeRig(h, g.body, g.size);
                if (!g.ghost)
                    torchOf(h, g.body, 1 + g.who, false);
                const size_t n = std::min<size_t>(h.P.size(), 32 * RIDER_WORDS);
                Drawn d;
                d.prim = (size_t)(1 + g.who) * 128;
                memcpy((Prim*)S.prim.contents + d.prim, h.P.data(), n * sizeof(Prim));
                if (temporal) {
                    if (cut || was.size() != h.P.size() || len(v3(was[0].o.x, was[0].o.y, was[0].o.z) - v3(h.P[0].o.x, h.P[0].o.y, h.P[0].o.z)) > 4)
                        was = h.P;
                    memcpy((Prim*)S.was.contents + d.prim, was.data(), n * sizeof(Prim));
                }
                was = h.P;
                V3 a, z;
                h.bounds(a, z);
                if (!rect(a, z, cam, asp, d.q))
                    continue;
                const int x0 = std::max(0, (int)((d.q.x * .5f + .5f) * T.W) - 2) / RIDER_TILE, x1 = std::min(T.W - 1, (int)((d.q.z * .5f + .5f) * T.W) + 2) / RIDER_TILE,
                          y0 = std::max(0, (int)((.5f - d.q.w * .5f) * T.H) - 2) / RIDER_TILE, y1 = std::min(T.H - 1, (int)((.5f - d.q.y * .5f) * T.H) + 2) / RIDER_TILE;
                const size_t need = (size_t)(x1 - x0 + 1) * (y1 - y0 + 1);
                if (at + need > room)
                    continue;
                binPart(guestTiles, x0, y0, x1, y1, T.W, T.H, h, (int)n, cam);
                memcpy((RiderTile*)S.tiles.contents + at, guestTiles.data(), need * sizeof(RiderTile));
                d.tiles = at;
                at = (at + need + 63) & ~(size_t)63;
                d.nPrim = (int)n;
                d.bb0 = f4(a, 0);
                d.bb1 = f4(z, 0);
                d.suit = g.suit;
                d.worn = g.worn;
                d.glow = g.ghost ? 0.f : g.body.glow;
                d.board = g.board;
                d.own = {(float)(x0 * RIDER_TILE), (float)(y0 * RIDER_TILE), (float)((x1 - x0 + 1) * RIDER_TILE), veil ? 2.f : 1.f};
                drawn.push_back(d);
            }
        }
        Life& life = *W->life; // posed here, so that play, replays and pictures all have it without asking
        life.torches = torches, life.torchMode = torch, life.torchOwn = torchOwn, life.calm = calm, life.gale = v3(F.gale.x, F.gale.y, F.gale.z);
        life.haze = sat(mx(F.wx.y, 160 * F.wx.w * sat(F.wx.x)));
        {
            const float tH = cam.tanH, tV = cam.tanH * asp, kH = std::sqrt(1 + tH * tH), kV = std::sqrt(1 + tV * tV);
            life.update(*W, cp, cam.r, b.p, b.speed, wall, [&](V3 c, float rad) {
                const V3 q = c - cp;
                const float f = dot(q, cam.f), g = mx(f, 0);
                return f > -rad && std::fabs(dot(q, cam.r)) < g * tH + rad * kH && std::fabs(dot(q, cam.u)) < g * tV + rad * kV;
            });
            for (const auto& [m, i] : extra)
                life.draw[m].push_back(i);
            life.glows.insert(life.glows.end(), extraGlow.begin(), extraGlow.end());
            extra.clear(), extraGlow.clear();
            nitroJet(life, b, wall, calm);
            auraTrail(life, b, wall, calm);
            turboBlur = b.nitro;
            for (const Guest& g : guests)
                if (!g.ghost && len(g.body.p - cp) < 90)
                    nitroJet(life, g.body, wall + .37 * g.who, calm);
            for (const LifePuff& p : life.puffs) // age zero of a life of one: drawn as given
                if (puffs.size() < MAXPUFF)
                    puffs.push_back({p.p, {0, 0, 0}, p.r, p.a, p.spin, 0, -1.f, p.dye, p.hot});
        }
        const int nPuff = (int)std::min<size_t>(puffs.size(), MAXPUFF);
        for (int i = 0; i < nPuff; i++) {
            const Puff& p = puffs[(size_t)i];
            const float u = p.age / p.life, fade = p.life < 0 ? 1 : ss(0, .08f, u) * (1 - u) * (1 - u);
            ((PuffI*)S.puff.contents)[i] = {p.p.x, p.p.y, p.p.z, p.r, p.a * fade, p.spin + (p.life < 0 ? 0 : .8f * p.age), p.dye, p.hot};
        }
        guests.clear();
        puffs.clear();
        // powder window
        const int maxN = (int)((EM_LIFE + .08f) * EM_RATE);
        int n = std::min<int>(maxN, (int)s.em.size());
        PartU pu;
        memset(&pu, 0, sizeof pu);
        PartU pg = pu;
        bool pow = false;
        if (n > 2) {
            size_t o = s.em.size() - n;
            memcpy(S.em.contents, &s.em[o], n * sizeof(EmState));
            uint* c = (uint*)S.cum.contents;
            for (int i = 0; i < n; i++)
                c[i] = (uint)s.cum[o + i];
            float t1 = (float)std::fmod(s.emT, 4096), t0 = t1 - (n - 1) / EM_RATE;
            pu.t0 = t0;
            pu.time = t1 - (float)(s.time - simT);
            pu.n = n;
            pu.first = c[0];
            pu.count = c[n - 1] - c[0];
            if (pu.count > MAXSPLAT) {
                pu.first += pu.count - MAXSPLAT;
                pu.count = MAXSPLAT;
            }
            pu.scale = .185f;
            pu.cam = f4(cp, 0);
            pu.pxAngle = F.camF.w;
            int j = std::max(0, n - 1 - (int)(GRAIN_LIFE * EM_RATE));
            pg = pu;
            uint a = (uint)std::ceil(c[j] / GRAIN_RATIO), e = (uint)(c[n - 1] / GRAIN_RATIO);
            pg.first = a;
            pg.count = e > a ? e - a : 0;
            if (pg.count > MAXGRAIN) {
                pg.first += pg.count - MAXGRAIN;
                pg.count = MAXGRAIN;
            }
            // thinner tiers keep every nth particle by its own number, so the ones that stay never flicker, and each splat carries more snow
            auto thin = [](PartU& u, int st) {
                uint k = (uint)st, end = u.first + u.count, f = (u.first + k - 1) / k * k;
                u.count = end > f ? (end - f + k - 1) / k : 0;
                u.first = f;
                u.stride = (float)st;
            };
            thin(pu, ql.splat);
            thin(pg, ql.grain);
            pu.scale *= (float)ql.splat;
            pow = pu.count > 0;
        }
        float gy = W->H(b.p.x, b.p.z);
        // The wake belongs to the board even when the lens cuts to the other
        // side of the piste. Bias the lattice towards the last third-second of track.
        float wakeX = b.p.x;
        if (n)
            wakeX += std::clamp((s.em[s.em.size() - std::min(n, 1 + int(.34f * EM_RATE))].p.x - b.p.x) * .4f,
                                -1.5f, 1.5f);
        F.grid = {std::floor(wakeX / GH - GX * .5f), std::floor((gy + GSHEAR * b.p.z - 1.5f) / GH),
                  std::floor((b.p.z - 10.f) / GH), float(pg.first & 65535u)};
        pu.grid = F.grid;
        pg.grid = F.grid;
        F.mood = {HOURS[CO.light].window, (float)SNOWDAY, (float)cast, contrast ? 1.f : 0.f};
        F.lamp = life.lamp;
        lampFrame(F, life, b.p, cam.f, b.p.z);
        const int nGlow = (int)std::min<size_t>(life.glows.size(), MAXGLOW), nSpark = (int)std::min<size_t>(life.sparks.size(), (size_t)(MAXGLOW - nGlow));
        if (nGlow)
            memcpy(S.glow.contents, life.glows.data(), (size_t)nGlow * sizeof(LifeGlow));
        if (nSpark)
            memcpy((LifeGlow*)S.glow.contents + nGlow, life.sparks.data(), (size_t)nSpark * sizeof(LifeGlow));
        if (W->thingsSerial != thingsSeen) { // snowmen, letters and the rest (Goals.h)
            uint32_t from = W->thingsFrom, to = std::min<uint32_t>(W->thingsTo, (uint32_t)W->things.size());
            if (!thingsSeen) // new buffers: all of it
                from = 0, to = (uint32_t)W->things.size();
            if (from < to)
                patchStatic(bMV, (mr[PROPS].v + W->thingsAt + from) * sizeof(MV), &W->things[from], (to - from) * sizeof(MV),
                            thingsStage[thingsNext++ % 4]);
            W->thingsFrom = ~0u, W->thingsTo = 0;
            thingsSeen = W->thingsSerial;
        }
        { // the flags on the ground nearest the lens
            const auto& down = W->down;
            std::vector<std::pair<float, int>> near;
            for (size_t i = 0; i < down.size(); i++) {
                const V3 q = W->posts[(size_t)down[i].post].p - cp;
                const float d = dot(q, q);
                if (d < 160 * 160)
                    near.push_back({d, (int)i});
            }
            const size_t n = std::min<size_t>(near.size(), MAXDOWN);
            std::partial_sort(near.begin(), near.begin() + (long)n, near.end());
            for (size_t i = 0; i < MAXDOWN; i++) {
                F.downA[i] = {0, 0, 0, 0}, F.downB[i] = {0, -1, 0, 0};
                if (i >= n)
                    continue;
                const auto& q = down[(size_t)near[i].second];
                const auto& post = W->posts[(size_t)q.post];
                F.downA[i] = f4(post.p, q.yaw);
                F.downB[i] = {q.fall, mx(0.f, (float)s.time - q.at), post.half + .25f, 0};
            }
        }
        F.own = {0, 0, (float)T.W, 0};
        F.misc = {(float)(s.play == PLAY_SLALOM ? s.nextPole : s.nextGate), calm ? 0.f : s.gateGlow, sat(b.speed / 26), pow ? 1.f : 0.f};

        // terrain patches round the rider
        const float c0 = .07f;
        const int LV = 8;
        PatchI* PI2 = (PatchI*)S.patch.contents;
        int np = 0;
        // Project all four corners into the horizontal plane. Pitch and roll
        // widen the footprint at the bottom of a downhill or crane shot.
        float fl = mx(std::hypot(cam.f.x, cam.f.z), 1e-5f), fx = cam.f.x / fl, fz = cam.f.z / fl;
        float th = 0, vx = b.p.x, vz = b.p.z;
        bool overhead = false;
        for (float i : {-1.f, 1.f})
            for (float j : {-1.f, 1.f}) {
                V3 corner = cam.f + cam.r * (i * cam.tanH) + cam.u * (j * cam.tanH * asp);
                float front = corner.x * fx + corner.z * fz;
                if (front <= .01f)
                    overhead = true;
                else
                    th = mx(th, std::fabs(corner.x * fz - corner.z * fx) / front);
            }
        float edgeRadius = std::sqrt(1 + th * th);
        auto vis = [&](float x, float z, float r) {
            float dx = x - cp.x, dz = z - cp.z, f = dx * fx + dz * fz, l = std::fabs(dx * fz - dz * fx);
            return overhead || (f > -r && l < mx(f, 0) * th + r * edgeRadius);
        };
        auto org = [&](int l, float v) {
            float sp = 32 * c0 * (1 << l);
            return (std::floor((v - 4 * sp) / (2 * sp) + .5f)) * 2 * sp;
        };
        for (int l = ql.first; l < LV; l++) {
            const bool hole = l > ql.first;
            float c = c0 * (1 << l), sp = 32 * c, ox = org(l, vx), oz = org(l, vz), ix = 0, iz = 0;
            if (hole) {
                ix = org(l - 1, vx);
                iz = org(l - 1, vz);
            }
            for (int j = 0; j < 8; j++)
                for (int i = 0; i < 8; i++) {
                    float x = ox + i * sp, z = oz + j * sp, mxx = x + sp * .5f, mz = z + sp * .5f;
                    if (hole && mxx > ix && mxx < ix + 4 * sp && mz > iz && mz < iz + 4 * sp)
                        continue;
                    if (!vis(mxx, mz, sp * .75f))
                        continue;
                    if (np < 640)
                        PI2[np++] = {x, z, c, ox, oz, 8 * sp, 0, 0};
                }
            if (l == LV - 1)
                F.clip = {ox, oz, 8 * sp, 0};
        }

        // timber: distance picks the model, a dithered band hides the change
        const double c1_ = nowS();
        for (auto& v : bucket)
            v.clear();
        const float D[2] = {17 * ql.lod, 42 * ql.lod}, tH = cam.tanH, tV = cam.tanH * asp, kH = std::sqrt(1 + tH * tH),
                    kV = std::sqrt(1 + tV * tV), tiny = F.camF.w * 1.6f;
        auto seen = [&](V3 c, float rad) {
            V3 q = c - cp;
            float f = dot(q, cam.f), g = mx(f, 0);
            return f > -rad && std::fabs(dot(q, cam.r)) < g * tH + rad * kH &&
                   std::fabs(dot(q, cam.u)) < g * tV + rad * kV;
        }; // the true view cone, roll and all
        for (const TInst& t : forest) {
            float dx = t.p.x - cp.x, dz = t.p.z - cp.z;
            if (!seen(v3(t.p.x, t.p.y + t.m.z * .5f, t.p.z), t.m.z * .5f + 2.2f))
                continue;
            float d = std::sqrt(dx * dx + dz * dz);
            if (t.m.z < d * tiny)
                continue;
            int l = d < D[0] ? 0 : d < D[1] ? 1 : 2;
            const int var = int(t.m.w);
            auto pick = [&](int q) { return q == 0 ? L0 + var : q == 1 ? L1 + var : (int)IMP; };
            if (l < 2 && d > D[l] * .88f) {
                float k = mx(.004f, mn(.996f, (D[l] - d) / (D[l] * .12f)));
                TInst crossfade = t;
                crossfade.m.y = k;
                bucket[pick(l)].push_back(crossfade);
                crossfade.m.y = -k;
                bucket[pick(l + 1)].push_back(crossfade);
            } else
                bucket[pick(l)].push_back(t);
        }
        for (auto& t : W->rocks) {
            float d = std::hypot(t.x - cp.x, t.z - cp.z);
            if (d < 420 && seen(v3(t.x, t.y, t.z), 1.6f * t.s + .4f)) {
                TInst in = tInst(t, 1);
                if (d < 90) {
                    const float e = .9f * t.s, low = mn(mn(W->H(t.x - e, t.z), W->H(t.x + e, t.z)), mn(W->H(t.x, t.z - e), W->H(t.x, t.z + e)));
                    in.p.y -= mn(t.s, mx(0, W->H(t.x, t.z) - low - .45f * t.s));
                }
                bucket[(d < 34 * ql.lod ? R0 : R1) + t.var].push_back(in);
            }
        }
        const TInst whole = {{0, 0, 0, 1}, {1, 0, 0, 0}, {.5f, 1, 0, -1}};
        bucket[PROPS].push_back(whole);
        if (s.play == PLAY_SLALOM)
            bucket[POLES].push_back(whole);
        else if (s.play != PLAY_FREE)
            bucket[GATES_].push_back(whole);
        size_t at = 0, off[NBUCKET];
        TInst* TI = (TInst*)S.inst.contents;
        lastTris = np * 2048;
        for (int m = 0; m < NBUCKET; m++) {
            size_t k = std::min(bucket[m].size(), instCap - at);
            bucket[m].resize(k);
            off[m] = at;
            if (k)
                memcpy(TI + at, bucket[m].data(), k * sizeof(TInst));
            at += k;
            lastTris += (int)(m == IMP ? k * 2 : k * mr[m].n / 3);
        }

        cost.cull = (float)((nowS() - c1_) * 1000);
        size_t lifeOff[LM_N] = {}, lifeN = 0;
        for (int m = 0; m < LM_N; m++) {
            const size_t k = std::min(life.draw[m].size(), (size_t)MAXLIFE - lifeN);
            lifeOff[m] = lifeN;
            life.draw[m].resize(k);
            if (k)
                memcpy((LInst*)S.life.contents + lifeN, life.draw[m].data(), k * sizeof(LInst));
            lifeN += k;
            lastTris += (int)(k * lifeMr[m].n / 3);
        }

        // ---- simulation of snow on the GPU
        // as few encoders as will do: on a GPU shared with other work, every boundary is another wait in the queue
        struct Rect {
            int x, z, w, h;
        };
        std::vector<Rect> dirty;
        MTLComputeCommandEncoder e = cb.computeCommandEncoder();
        if (pow) {
            e.setBuffer(bGrid, 0, 0);
            d1(e, kGClr, GX * GY * GZ / 4);
        }
        {
            int ox = (int)std::floor(b.p.x / TRAIL_C) - TRAIL_N / 2,
                oz = (int)std::floor(b.p.z / TRAIL_C) - TRAIL_N / 2;
            e.setTexture(tTrail, 0);
            auto clear = [&](int x, int z, int w, int h) {
                if (w <= 0 || h <= 0)
                    return;
                TrailU u = {x, z, 0, 0};
                e.setBytes(&u, sizeof u, 0);
                d2(e, kClear, w, h);
                dirty.push_back({x, z, w, h});
            };
            int dx = ox - tox, dz = oz - toz;
            if (!trailInit || s.trailReset || std::abs(dx) >= TRAIL_N || std::abs(dz) >= TRAIL_N)
                clear(ox, oz, TRAIL_N, TRAIL_N);
            else {
                if (dx > 0)
                    clear(tox + TRAIL_N, oz, dx, TRAIL_N);
                else
                    clear(ox, oz, -dx, TRAIL_N);
                if (dz > 0)
                    clear(ox, toz + TRAIL_N, TRAIL_N, dz);
                else
                    clear(ox, oz, TRAIL_N, -dz);
            }
            // A replay can pre-roll the entire visible trail on its first frame.
            trailInit = true;
            s.trailReset = false;
            tox = ox;
            toz = oz;
            for (size_t i = 0; i < s.stamps.size(); i += 32) {
                int k = (int)std::min<size_t>(32, s.stamps.size() - i);
                float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f, room = 2.1f;
                for (int j = 0; j < k; j++) {
                    if (s.stamps[i + j].b.x > 5)
                        room = 3.6f; // a landing throws snow wider than a turn
                    F4 a = s.stamps[i + j].a;
                    x0 = mn(x0, mn(a.x, a.z));
                    x1 = mx(x1, mx(a.x, a.z));
                    z0 = mn(z0, mn(a.y, a.w));
                    z1 = mx(z1, mx(a.y, a.w));
                }
                int ax = std::max(ox, (int)std::floor((x0 - room) / TRAIL_C)),
                    bx = std::min(ox + TRAIL_N, (int)std::ceil((x1 + room) / TRAIL_C)),
                    az = std::max(oz, (int)std::floor((z0 - room) / TRAIL_C)),
                    bz = std::min(oz + TRAIL_N, (int)std::ceil((z1 + room) / TRAIL_C));
                if (bx <= ax || bz <= az)
                    continue;
                TrailU u = {ax, az, k, 0};
                e.setBytes(&u, sizeof u, 0);
                e.setBytes(&s.stamps[i], (size_t)k * sizeof(StampU), 1);
                d2(e, kStamp, (bx - ax), (bz - az));
                dirty.push_back({ax, az, bx - ax, bz - az});
            }
            for (int l = 1; l <= TRAIL_MIPS && !dirty.empty();
                 l++) { // refresh the mips under what changed, not all four million texels
                e.setTexture(tTrailLv[l - 1], 0);
                e.setTexture(tTrailLv[l], 1);
                for (auto& q : dirty) {
                    int x0 = q.x >> l, z0 = q.z >> l, x1 = (q.x + q.w - 1) >> l, z1 = (q.z + q.h - 1) >> l;
                    TrailU u = {x0, z0, 0, 0};
                    e.setBytes(&u, sizeof u, 0);
                    d2(e, kMip, (x1 - x0 + 1), (z1 - z0 + 1));
                }
            }
            s.stamps.clear();
            F.trail = {b.p.x, b.p.z, TRAIL_N * TRAIL_C * .47f, pg.stride};
        }
        e.setBytes(&F, sizeof F, 0);
        e.setBuffer(S.prim, 0, 1);
        e.setBuffer(S.tiles, 0, 2);
        e.setTexture(RSM, 0);
        e.setTexture(tNT, 1);
        d2(e, kRidSh, RSM.width, RSM.height);
        if (pow) {
            e.setBytes(&pu, sizeof pu, 0);
            e.setBuffer(S.cum, 0, 1);
            e.setBuffer(S.em, 0, 2);
            e.setBuffer(bGrid, 0, 3);
            e.setTexture(tNT, 0);
            d1(e, kSplat, pu.count);
            e.setBuffer(bGrid, 0, 0);
            e.setBytes(&pu, sizeof pu, 1);
            e.setTexture(vDens, 0);
            d3(e, kRes, GX, GY, GZ);
            e.setTexture(vOcc, 1);
            e.setComputePipelineState(kOcc);
            e.groups(GX / BRICK, GY / BRICK, GZ / BRICK);
            e.setBytes(&F, sizeof F, 0);
            e.setTexture(vLight, 1);
            d3(e, PL.light, GX / 2, GY / 2, GZ / 2);
            if (pg.count) {
                e.setBytes(&pg, sizeof pg, 0);
                e.setBuffer(S.cum, 0, 1);
                e.setBuffer(S.em, 0, 2);
                e.setBuffer(bGrain, 0, 3);
                e.setTexture(tNT, 0);
                d1(e, kGrains, pg.count);
            }
        }
        e.endEncoding();

        // ---- the picture
        MTLRenderPassDescriptor rp;
        rp.color.resize(temporal ? 2 : 1);
        if (temporal) {
            rp.color[0].texture = T.hdr;
            rp.color[1].texture = T.own;
            rp.color[1].loadAction = MTLLoadActionClear;
            rp.depth.texture = T.dep;
        } else {
            rp.color[0].texture = T.msC;
            rp.color[0].resolveTexture = T.hdr;
            rp.color[0].keep = rp.depth.keep = false;
            rp.depth.texture = T.msD;
            rp.depth.resolveTexture = T.dep;
        }
        rp.depth.loadAction = MTLLoadActionClear;
        MTLRenderCommandEncoder r = cb.renderCommandEncoder(rp);
        r.s->samplers = temporal;
        r.setDepthStencilState(dWrite);
        r.setVertexBytes(&F, sizeof F, 0);
        r.setFragmentBytes(&F, sizeof F, 0);
        auto mesh = [&](int a, int z) {
            r.setRenderPipelineState(PL.tree);
            r.setVertexBuffer(bMV, 0, 1);
            r.setFragmentTextures({tBG, tSM, tNT, tFb, tWM, vLight, RSM, tAds});
            for (int m = a; m < z; m++)
                if (!bucket[m].empty()) {
                    r.setVertexBuffer(S.inst, 0, 2);
                    r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, mr[m].n, MTLIndexTypeUInt32, bMI, mr[m].i * 4, bucket[m].size(), (int)mr[m].v, off[m]);
                }
        };
        F4 haloQ = {1, 1, -1, -1}; // where the glow about him is drawn, once the sky is in
        { // rider: one quad over his bounds, marched per pixel
            F4 q = {1, 1, -1, -1};
            bool full = false;
            for (int k = 0; k < 8; k++) {
                V3 p = v3(k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z) - cp;
                float z = dot(p, cam.f);
                if (z < .15f) {
                    full = true;
                    break;
                }
                float x = dot(p, cam.r) / z / cam.tanH, y = dot(p, cam.u) / z / (cam.tanH * asp);
                q.x = mn(q.x, x);
                q.y = mn(q.y, y);
                q.z = mx(q.z, x);
                q.w = mx(q.w, y);
            }
            if (full)
                q = {-1, -1, 1, 1};
            q = {mx(-1, q.x - .004f), mx(-1, q.y - .006f), mn(1, q.z + .004f), mn(1, q.w + .006f)};
            if (q.x < q.z && q.y < q.w) {
                haloQ = q;
                r.setRenderPipelineState(PL.rider);
                r.setVertexBytes(&q, sizeof q, 1);
                r.setFragmentBuffer(S.prim, 0, 1);
                if (temporal)
                    r.setFragmentBuffer(S.was, 0, 3);
                r.setFragmentBuffer(S.tiles, sunTiles * sizeof(RiderTile), 2);
                r.setFragmentTextures({tNT, tSM, RSM, vLight, tAds});
                r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4);
            }
        }
        for (const Drawn& d : drawn) {
            r.setRenderPipelineState(PL.rider);
            FrameU Q = F;
            Q.nPrim = d.nPrim;
            Q.bb0 = d.bb0;
            Q.bb1 = d.bb1;
            Q.own = d.own;
            Q.slope.z = d.glow;
            Q.suit[0] = d.suit.jacket;
            Q.suit[1] = d.suit.pants;
            Q.suit[1].w = (float)d.board;
            Q.suit[2] = d.suit.helmet;
            for (int i = 0; i < 4; i++)
                Q.wear[i] = d.worn.wear[i];
            r.setFragmentBytes(&Q, sizeof Q, 0);
            r.setVertexBytes(&d.q, sizeof d.q, 1);
            r.setFragmentBuffer(S.prim, d.prim * sizeof(Prim), 1);
            if (temporal)
                r.setFragmentBuffer(S.was, d.prim * sizeof(Prim), 3);
            r.setFragmentBuffer(S.tiles, d.tiles * sizeof(RiderTile), 2);
            r.setFragmentTextures({tNT, tSM, RSM, vLight, tAds});
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4);
        }
        if (!drawn.empty())
            r.setFragmentBytes(&F, sizeof F, 0);
        mesh(0, NMESH);
        { // the lift, then everything that moves
            r.setRenderPipelineState(PL.life);
            r.setVertexBuffer(bLV, 0, 1);
            r.setFragmentTextures({tBG, tSM, tNT, tFb, tWM, vLight, RSM, tAds});
            const MR& still = lifeMr[LM_STATIC];
            if (!life.visible.empty())
                r.setVertexBuffer(bLiftI, 0, 2);
            for (uint32_t c : life.visible) {
                const LifeChunk& q = life.chunks[c];
                r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, q.count, MTLIndexTypeUInt32, bLI, (still.i + q.first) * 4, 1, (int)still.v, 0);
                lastTris += (int)(q.count / 3);
            }
            if (lifeN)
                r.setVertexBuffer(S.life, 0, 2);
            for (int m = 0; m < LM_N; m++)
                if (!life.draw[m].empty())
                    r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, lifeMr[m].n, MTLIndexTypeUInt32, bLI, lifeMr[m].i * 4, life.draw[m].size(), (int)lifeMr[m].v, lifeOff[m]);
        }
        {
            r.setRenderPipelineState(PL.ter);
            r.setVertexBytes(&G, sizeof G, 1);
            r.setFragmentBytes(&G, sizeof G, 1);
            r.setVertexBuffer(S.patch, 0, 2);
            r.setVertexTextures({tC, tW, tTL, tTrail, tPack});
            r.setFragmentTextures({tCN, tFC, tTL, tTrail, tSM, RSM, vLight, tFb, tNT, tShade, tPack, tWear});
            if (np)
                r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, 6144, MTLIndexTypeUInt16, bPatchI, 0, np);
        }
        if (!bucket[IMP].empty()) {
            r.setRenderPipelineState(PL.imp);
            r.setVertexBytes(impDim, sizeof impDim, 1);
            r.setVertexBuffer(S.inst, 0, 2);
            r.setFragmentTextures({tImA, tImB, tSM, tFb});
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, bucket[IMP].size(), off[IMP]);
        }
        {
            r.setRenderPipelineState(PL.far);
            r.setVertexBuffer(bFarV, 0, 1);
            r.setFragmentBytes(&G, sizeof G, 1);
            r.setFragmentTexture(tFC, 0);
            r.setFragmentTexture(tFb, 1);
            const int SC = COLS / SECT;
            const FarLod& L = farLod[ql.farLod];
            float rin = .90f * mn(mn(-F.clip.x, F.clip.x + F.clip.z), mn(W->G.pcz - F.clip.y, F.clip.y + F.clip.z - W->G.pcz));
            int b0 = rin > 200 ? std::max(0, std::min(L.bands - 1, (int)(ringV(rin) * (ROWS - 1) / L.rs) - 1))
                               : 0; // rings wholly under the near terrain are never sent
            const size_t per = (SC / L.cs) * 6, ic = (L.bands - b0) * per,
                             io = b0 * per * 4;
            for (int k = 0; k < SECT; k++) {
                bool on = false;
                for (int a = 0; a < 5 && !on; a++)
                    for (float rad : {900.f, 2500.f, 8000.f, 40000.f}) {
                        float an = ((k + a * .25f) / SECT - .5f) * 2 * PI;
                        if (vis(rad * std::sin(an), W->G.pcz + rad * std::cos(an), 90 + rad * .04f)) {
                            on = true;
                            break;
                        }
                    }
                if (on) {
                    r.drawIndexedPrimitives(MTLPrimitiveTypeTriangle, ic, MTLIndexTypeUInt32, L.b, io, 1, k * SC, 0);
                    lastTris += (int)(ic / 3);
                }
            }
        }
        r.setDepthStencilState(dRead);
        r.setRenderPipelineState(PL.sky);
        r.setFragmentTexture(tSky, 0);
        r.drawPrimitives(MTLPrimitiveTypeTriangle, 0, 3);
        if (F.slope.z > .02f && haloQ.x < haloQ.z) {
            r.setRenderPipelineState(PL.halo);
            r.setVertexBytes(&haloQ, sizeof haloQ, 1);
            r.setFragmentBytes(&F, sizeof F, 0);
            r.setFragmentBuffer(S.prim, 0, 1);
            r.setFragmentBuffer(S.tiles, sunTiles * sizeof(RiderTile), 2);
            r.setFragmentTextures({tNT});
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4);
            r.setFragmentTexture(tSky, 0);
        }
        if (pow && pg.count) {
            r.setRenderPipelineState(PL.grain);
            r.setVertexBuffer(bGrain, 0, 1);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, pg.count);
        }
        if (nPuff) {
            r.setRenderPipelineState(PL.puff);
            r.setVertexBuffer(S.puff, 0, 1);
            r.setFragmentTextures({tSM, tFb});
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, nPuff);
        }
        r.setRenderPipelineState(PL.flake);
        if (shut < .5f)
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, 2 * (SNOWDAY == SNOW_POWDER ? 4 * FLAKES : SNOWDAY == SNOW_SLUSH ? 0 : FLAKES));
        if (F.wx.y > 0) {
            r.setRenderPipelineState(PL.fall);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, (int)(lrp(7000.f, 12000.f, F.wx.z) * (ql.lite ? .6f : 1.f)));
        }
        if (nGlow) {
            r.setRenderPipelineState(PL.glow);
            r.setVertexBuffer(S.glow, 0, 1);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, nGlow);
        }
        if (nSpark) {
            r.setRenderPipelineState(PL.spark);
            r.setVertexBuffer(S.glow, (size_t)nGlow * sizeof(LifeGlow), 1);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, nSpark);
        }
        if (F.fx.y > .01f) {
            r.setRenderPipelineState(PL.wind);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, 110);
        }
        r.endEncoding();

        e = cb.computeCommandEncoder();
        e.setBytes(&F, sizeof F, 0);
        {
            e.setTextures({T.dep, vDens, vLight, vOcc, tNT, tSM, T.pow});
            d2(e, PL.pow, T.pow.width, T.pow.height);
        }
        if (temporal) { // upscaled here: everything after this works on the finished size
            e.setTextures({T.hdr, T.pow, T.dep, T.own, T.mix, T.mv});
            d2(e, kCompose, T.W, T.H);
            e.endEncoding();
            Upscale u;
            u.color = T.mix;
            u.out = T.out;
            u.depth = T.dep;
            u.motion = T.mv;
            u.jx = jx;
            u.jy = jy;
            u.reset = cut;
            memcpy(u.now, &F.camP, sizeof u.now);
            memcpy(u.was, &F.pP, sizeof u.was);
            dlss.upscale(cb, u);
            e = cb.computeCommandEncoder();
        }
        const MTLTexture& hdr = temporal ? T.out : T.hdr;
        auto down = [&](MTLTexture a, MTLTexture o) {
            e.setTexture(a, 0);
            e.setTexture(o, 1);
            d2(e, kDown, o.width, o.height);
        };
        auto blur = [&](MTLTexture a, MTLTexture o, float x, float y, float sg) {
            F4 u = {x, y, sg, 0};
            e.setBytes(&u, sizeof u, 0);
            e.setTexture(a, 0);
            e.setTexture(o, 1);
            d2(e, kBlur, o.width, o.height);
        };
        float un = T.OW / 1920.f;
        down(hdr, T.b0);
        blur(T.b0, T.b1, 1, 0, mx(.8f, 3.2f * un));
        blur(T.b1, T.b0, 0, 1, mx(.8f, 3.2f * un));
        down(T.b0, T.c0);
        blur(T.c0, T.c1, 1, 0, mx(.8f, 6 * un));
        blur(T.c1, T.c0, 0, 1, mx(.8f, 6 * un));

        PostU U;
        float sz = dot(sun, cam.f), sx = 0, sy = 0, sv = 0;
        if (sz > .08f) {
            sx = dot(sun, cam.r) / sz / cam.tanH;
            sy = dot(sun, cam.u) / sz / (cam.tanH * asp);
            sv = 1 - ss(1.0f, 1.7f, mx(std::fabs(sx), std::fabs(sy)));
        }
        U.a = {.41f * gain * (1 + 1.1f * shut) * (1 + .05f * F.wx.x), (float)(frameNo & 1023), .14f * vignette, 1.13f};
        U.b = {sx, sy, sv * (1 - F.wx.x), fade};
        { // about a sixtieth of a second of smear, whatever the frame rate; none on a cut or a standing picture
            const float dt = mx(1 / 240.f, dtc), k = len(cv) > .5f && dtc > 0 ? mn(4.f, shutter / 60 / dt) * (calm ? .35f : 1 + .9f * turboBlur) : 0;
            U.s = {k / F.W, k / F.Hh, .045f, temporal && k > 0 ? 1.f : 0.f};
        }
        U.m = F.gradeHi;
        U.n = F.gradeLo;
        { // Focus keeps its colour round the rider
            const V3 d = b.p + UP * .8f - cam.p;
            const float z = mx(.5f, dot(d, cam.f));
            U.f = {dot(d, cam.r) / z / cam.tanH, dot(d, cam.u) / z / (cam.tanH * asp), s.focusS, 0};
        }
        e.setBytes(&U, sizeof U, 0);
        e.setTexture(T.b0, 0);
        e.setTexture(T.b1, 1);
        d2(e, PL.shaft, T.b1.width, T.b1.height);
        e.endEncoding();
        // finishing runs at the internal size; a larger window gets one cheap upscale, with the lettering drawn over it at full sharpness
        const bool direct = target.width <= T.OW + 2 && !gen;
        MTLRenderPassDescriptor fp;
        fp.color.resize(1);
        fp.color[0].texture = direct ? target : T.ldr;
        r = cb.renderCommandEncoder(fp);
        r.setRenderPipelineState(PL.fin);
        r.setVertexBytes(&U, sizeof U, 0);
        r.setVertexTexture(T.dep, 0);
        r.setFragmentBytes(&U, sizeof U, 0);
        {
            if (temporal)
                r.setFragmentTextures({hdr, T.b0, T.c0, T.pow, T.dep, T.b1, T.mv});
            else
                r.setFragmentTextures({hdr, T.b0, T.c0, T.pow, T.dep, T.b1});
        }
        r.drawPrimitives(MTLPrimitiveTypeTriangle, 0, 3);
        if (!direct) {
            r.endEncoding();
            fp.color[0].texture = target;
            if (gen) { // the picture without lettering is kept for frame generation
                cb.copyTexture(T.ldr, target);
                fp.color[0].loadAction = MTLLoadActionLoad;
            }
            r = cb.renderCommandEncoder(fp);
            if (!gen) {
                r.setRenderPipelineState(pUp);
                r.setFragmentTexture(T.ldr, 0);
                r.drawPrimitives(MTLPrimitiveTypeTriangle, 0, 3);
            }
        }
        size_t nu = std::min<size_t>(ui.q.size(), UIMAX);
        if (nu)
            memcpy(S.ui.contents, ui.q.data(), nu * sizeof(UIQ));
        auto letters = [&] {
            if (!nu || !ui.atlas)
                return;
            F4 z = {(float)target.width, (float)target.height, 0, 0};
            r.setRenderPipelineState(pUI);
            r.setVertexBuffer(S.ui, 0, 0);
            r.setVertexBytes(&z, sizeof z, 1);
            r.setFragmentTexture(ui.atlas, 0);
            r.setFragmentTexture(tAds, 1);
            r.drawPrimitives(MTLPrimitiveTypeTriangleStrip, 0, 4, nu);
        };
        letters();
        r.endEncoding();
        if (gen) { // and the lettering alone, so generated frames move the snow and not the score
            fp.color[0].texture = T.ui;
            fp.color[0].loadAction = MTLLoadActionClear;
            r = cb.renderCommandEncoder(fp);
            letters();
            r.endEncoding();
            dlss.tagGeneration(cb, T.dep, T.mv, T.ldr, T.ui);
        }
    }
};

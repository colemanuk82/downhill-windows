// DOWNHILL for Windows - DLSS Super Resolution, DLSS Frame Generation and Reflex, through NVIDIA Streamline. Streamline is loaded only if
// its DLLs lie beside the game and carry NVIDIA's signature. Without them, or on another make of card, the game draws as on the Mac.
#pragma once
#include "Gpu.h"
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#pragma GCC diagnostic ignored "-Wunknown-pragmas"
#endif
#include "third_party/streamline/sl.h"
#include "third_party/streamline/sl_consts.h"
#include "third_party/streamline/sl_dlss.h"
#include "third_party/streamline/sl_dlss_g.h"
#include "third_party/streamline/sl_reflex.h"
#include "third_party/streamline/sl_pcl.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
#include <softpub.h>
#include <wincrypt.h>
#include <wintrust.h>
#include <cmath>

struct Upscale {
    MTLTexture color, out, depth, motion;
    float jx = 0, jy = 0; // pixels, y down
    bool reset = false;
    float now[16], was[16]; // position; right and tan(half width); up and tan(half height); forward
};
enum DlssMode { DLSS_OFF, DLSS_DLAA, DLSS_QUALITY, DLSS_BALANCED, DLSS_PERFORMANCE, DLSS_ULTRA, NDLSS };
static const char* const DLSS_NAMES[NDLSS] = {"Off", "DLAA", "Quality", "Balanced", "Performance", "Ultra perf"};

struct Dlss {
    HMODULE lib = nullptr;
    bool ready = false, canUpscale = false, canGenerate = false; // what this PC can do
    bool generating = false, live = false;                       // swapchain made for generation; generation running this frame
    int failures = 0, shown = 1;
    std::string why = "Streamline files not found";
    sl::ViewportHandle view{0};
    sl::FrameToken* token = nullptr;
    uint32_t frame = 0;
    float limitHz = 0;
    PFun_slInit* init_ = nullptr;
    PFun_slShutdown* shutdown_ = nullptr;
    PFun_slIsFeatureSupported* supported_ = nullptr;
    PFun_slSetFeatureLoaded* load_ = nullptr;
    PFun_slEvaluateFeature* evaluate_ = nullptr;
    PFun_slSetTagForFrame* tag_ = nullptr;
    PFun_slSetConstants* constants_ = nullptr;
    PFun_slGetFeatureFunction* function_ = nullptr;
    PFun_slGetNewFrameToken* token_ = nullptr;
    PFun_slFreeResources* free_ = nullptr;
    PFun_slDLSSGetOptimalSettings* optimal_ = nullptr;
    PFun_slDLSSSetOptions* options_ = nullptr;
    PFun_slDLSSGSetOptions* genOptions_ = nullptr;
    PFun_slDLSSGGetState* genState_ = nullptr;
    PFun_slReflexSetOptions* reflexOptions_ = nullptr;
    PFun_slReflexSleep* sleep_ = nullptr;
    PFun_slPCLSetMarker* marker_ = nullptr;

    static void log(sl::LogType t, const char* m) {
        // Two kinds of message come with every start and mean nothing here: the updater we do not use, and hooks for the other way of
        // linking to Streamline.
        const bool usual = strstr(m, "ota.cpp") || strstr(m, "processPluginHooks");
        if ((t != sl::LogType::eInfo && !usual) || getenv("DOWNHILL_SL_LOG"))
            fprintf(stderr, "%s", m);
    }
    static bool ok(sl::Result r, const char* what) {
        if (r == sl::Result::eOk)
            return true;
        fprintf(stderr, "Streamline: %s failed, %d\n", what, (int)r);
        return false;
    }
    // Only NVIDIA's own signed file is ever loaded.
    static bool genuine(const std::wstring& path) {
        WINTRUST_FILE_INFO f{sizeof f, path.c_str(), nullptr, nullptr};
        WINTRUST_DATA d{};
        d.cbStruct = sizeof d;
        d.dwUIChoice = WTD_UI_NONE;
        d.fdwRevocationChecks = WTD_REVOKE_NONE;
        d.dwUnionChoice = WTD_CHOICE_FILE;
        d.pFile = &f;
        d.dwStateAction = WTD_STATEACTION_VERIFY;
        d.dwProvFlags = WTD_CACHE_ONLY_URL_RETRIEVAL;
        GUID g = WINTRUST_ACTION_GENERIC_VERIFY_V2;
        bool good = WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &g, &d) == ERROR_SUCCESS;
        if (good) {
            good = false;
            auto* p = WTHelperProvDataFromStateData(d.hWVTStateData);
            auto* s = p ? WTHelperGetProvSignerFromChain(p, 0, FALSE, 0) : nullptr;
            auto* c = s ? WTHelperGetProvCertFromChain(s, 0) : nullptr;
            wchar_t n[256] = L"";
            if (c && CertGetNameStringW(c->pCert, CERT_NAME_SIMPLE_DISPLAY_TYPE, 0, nullptr, n, 256))
                good = wcsstr(n, L"NVIDIA") != nullptr;
        }
        d.dwStateAction = WTD_STATEACTION_CLOSE;
        WinVerifyTrust((HWND)INVALID_HANDLE_VALUE, &g, &d);
        return good;
    }
    // Before any Vulkan call. Gives back the entry point that Vulkan should be reached through, or null.
    PFN_vkGetInstanceProcAddr load(const std::wstring& folder) {
        const std::wstring path = folder + L"sl.interposer.dll";
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES)
            return nullptr;
        if (!genuine(path)) {
            why = "Streamline is not signed by NVIDIA";
            return nullptr;
        }
        lib = LoadLibraryExW(path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if (!lib)
            return nullptr;
        auto get = [&](auto*& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>((void*)GetProcAddress(lib, n)); };
        get(init_, "slInit");
        get(shutdown_, "slShutdown");
        get(supported_, "slIsFeatureSupported");
        get(load_, "slSetFeatureLoaded");
        get(evaluate_, "slEvaluateFeature");
        get(tag_, "slSetTagForFrame");
        get(constants_, "slSetConstants");
        get(function_, "slGetFeatureFunction");
        get(token_, "slGetNewFrameToken");
        get(free_, "slFreeResources");
        if (!init_ || !tag_ || !function_ || !token_)
            return nullptr;
        static const sl::Feature want[] = {sl::kFeatureDLSS, sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
        static const wchar_t* dirs[1];
        static std::wstring dir;
        dir = folder;
        dirs[0] = dir.c_str();
        sl::Preferences p{};
        p.logLevel = sl::LogLevel::eDefault;
        p.logMessageCallback = &Dlss::log;
        p.pathsToPlugins = dirs;
        p.numPathsToPlugins = 1;
        p.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseFrameBasedResourceTagging;
        p.featuresToLoad = want;
        p.numFeaturesToLoad = 4;
        p.engine = sl::EngineType::eCustom;
        p.engineVersion = "1.0";
        p.projectId = "6a1d6f0e-52b7-4c0c-9d0e-6e5c1f2b7a31";
        p.renderAPI = sl::RenderAPI::eVulkan;
        if (!ok(init_(p, sl::kSDKVersion), "slInit")) {
            why = "Streamline could not start";
            return nullptr;
        }
        ready = true;
        return (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(lib, "vkGetInstanceProcAddr");
    }
    // Once the device exists.
    void open() {
        if (!ready)
            return;
        sl::AdapterInfo a{};
        a.vkPhysicalDevice = gpu.phys;
        sl::Result r = supported_(sl::kFeatureDLSS, a);
        canUpscale = r == sl::Result::eOk;
        if (!canUpscale)
            why = !gpu.nvidia ? "needs an RTX card" : r == sl::Result::eErrorDriverOutOfDate ? "needs a newer driver" : "not supported here";
        r = supported_(sl::kFeatureDLSS_G, a);
        canGenerate = canUpscale && r == sl::Result::eOk && supported_(sl::kFeatureReflex, a) == sl::Result::eOk;
        fprintf(stderr, "DLSS %s, frame generation %s (%d)\n", canUpscale ? "available" : why.c_str(), canGenerate ? "available" : "not available", (int)r);
        auto fn = [&](sl::Feature f, const char* n, auto*& out) {
            void* p = nullptr;
            if (function_(f, n, p) == sl::Result::eOk)
                out = reinterpret_cast<std::remove_reference_t<decltype(out)>>(p);
        };
        fn(sl::kFeatureDLSS, "slDLSSGetOptimalSettings", optimal_);
        fn(sl::kFeatureDLSS, "slDLSSSetOptions", options_);
        fn(sl::kFeatureReflex, "slReflexSetOptions", reflexOptions_);
        fn(sl::kFeatureReflex, "slReflexSleep", sleep_);
        fn(sl::kFeaturePCL, "slPCLSetMarker", marker_);
        fn(sl::kFeatureDLSS_G, "slDLSSGSetOptions", genOptions_);
        fn(sl::kFeatureDLSS_G, "slDLSSGGetState", genState_);
        canUpscale = canUpscale && optimal_ && options_;
        canGenerate = canGenerate && genOptions_ && genState_ && marker_ && sleep_ && reflexOptions_;
        if (load_)
            load_(sl::kFeatureDLSS_G, false); // until it is asked for: it owns the swapchain while loaded
        reflex(0);
    }
    void close() {
        if (ready)
            shutdown_();
        ready = false;
    }
    // ---- one frame
    void begin() { // sleeps until it is time to read the controls
        if (!ready)
            return;
        ++frame;
        token_(token, &frame);
        if (sleep_ && token)
            sleep_(*token);
        mark(sl::PCLMarker::eSimulationStart);
    }
    void mark(sl::PCLMarker m) {
        if (marker_ && token)
            marker_(m, *token);
    }
    void reflex(float hz) {
        if (!reflexOptions_)
            return;
        sl::ReflexOptions o{};
        o.mode = canUpscale ? sl::ReflexMode::eLowLatency : sl::ReflexMode::eOff;
        o.frameLimitUs = hz > 0 ? (uint32_t)(1e6f / hz) : 0;
        limitHz = hz;
        reflexOptions_(o);
    }
    static sl::DLSSMode native(int m) {
        static const sl::DLSSMode M[NDLSS] = {sl::DLSSMode::eOff, sl::DLSSMode::eDLAA, sl::DLSSMode::eMaxQuality, sl::DLSSMode::eBalanced, sl::DLSSMode::eMaxPerformance, sl::DLSSMode::eUltraPerformance};
        return M[m];
    }
    int mode = DLSS_OFF;
    bool size(int m, int ow, int oh, int& w, int& h) {
        sl::DLSSOptions o{};
        o.mode = native(m);
        o.outputWidth = (uint32_t)ow;
        o.outputHeight = (uint32_t)oh;
        sl::DLSSOptimalSettings s{};
        if (!canUpscale || !ok(optimal_(o, s), "slDLSSGetOptimalSettings") || !s.optimalRenderWidth)
            return false;
        w = (int)s.optimalRenderWidth & ~1;
        h = (int)s.optimalRenderHeight & ~1;
        mode = m;
        return true;
    }
    static sl::Resource resource(const MTLTexture& t) {
        sl::Resource r(sl::ResourceType::eTex2d, (void*)t.p->i, (void*)t.p->m, (void*)t.p->whole, (uint32_t)t.p->rest);
        r.width = (uint32_t)t.width;
        r.height = (uint32_t)t.height;
        r.nativeFormat = (uint32_t)t.p->fmt;
        r.mipLevels = r.arrayLayers = 1;
        r.flags = 0;
        r.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT |
                  (t.p->usage & MTLTextureUsageShaderWrite ? VK_IMAGE_USAGE_STORAGE_BIT : 0) |
                  (t.p->usage & MTLTextureUsageRenderTarget ? (isDepth(t.p->fmt) ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) : 0);
        return r;
    }
    void upscale(MTLCommandBuffer& cb, const Upscale& u) {
        if (!canUpscale)
            return;
        if (!token) { // offline drawing has no frame loop
            ++frame;
            token_(token, &frame);
        }
        const float *n = u.now, *o = u.was;
        const float N = .08f, th = n[7], tv = n[11], pth = o[7], ptv = o[11];
        auto row = [](sl::float4x4& m, int i, float a, float b, float c, float d) { m.setRow((uint32_t)i, sl::float4(a, b, c, d)); };
        auto clip = [&](sl::float4x4& m, float h, float v) { // row vectors; reversed depth with no far plane
            row(m, 0, 1 / h, 0, 0, 0);
            row(m, 1, 0, 1 / v, 0, 0);
            row(m, 2, 0, 0, 0, 1);
            row(m, 3, 0, 0, N, 0);
        };
        auto unclip = [&](sl::float4x4& m, float h, float v) {
            row(m, 0, h, 0, 0, 0);
            row(m, 1, 0, v, 0, 0);
            row(m, 2, 0, 0, 0, 1 / N);
            row(m, 3, 0, 0, 1, 0);
        };
        auto mul = [](const sl::float4x4& a, const sl::float4x4& b) {
            sl::float4x4 r;
            for (uint32_t i = 0; i < 4; i++) {
                const float *x = &a[i].x;
                float q[4];
                for (int j = 0; j < 4; j++)
                    q[j] = x[0] * (&b[0].x)[j] + x[1] * (&b[1].x)[j] + x[2] * (&b[2].x)[j] + x[3] * (&b[3].x)[j];
                r.setRow(i, sl::float4(q[0], q[1], q[2], q[3]));
            }
            return r;
        };
        auto d3 = [](const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        auto across = [&](const float* a, const float* b) { // one camera's space to another's
            sl::float4x4 m;
            for (int i = 0; i < 3; i++)
                row(m, i, d3(a + 4 + 4 * i, b + 4), d3(a + 4 + 4 * i, b + 8), d3(a + 4 + 4 * i, b + 12), 0);
            const float t[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
            row(m, 3, d3(t, b + 4), d3(t, b + 8), d3(t, b + 12), 1);
            return m;
        };
        sl::Constants c{};
        sl::float4x4 pc, pu;
        clip(c.cameraViewToClip, th, tv);
        unclip(c.clipToCameraView, th, tv);
        clip(pc, pth, ptv);
        unclip(pu, pth, ptv);
        c.clipToPrevClip = mul(mul(c.clipToCameraView, across(n, o)), pc);
        c.prevClipToClip = mul(mul(pu, across(o, n)), c.cameraViewToClip);
        for (int i = 0; i < 4; i++)
            row(c.clipToLensClip, i, i == 0, i == 1, i == 2, i == 3);
        c.jitterOffset = {u.jx, u.jy};
        c.mvecScale = {1.f / u.color.width, 1.f / u.color.height};
        c.cameraPinholeOffset = {0, 0};
        c.cameraPos = {n[0], n[1], n[2]};
        c.cameraRight = {n[4], n[5], n[6]};
        c.cameraUp = {n[8], n[9], n[10]};
        c.cameraFwd = {n[12], n[13], n[14]};
        c.cameraNear = N;
        c.cameraFar = 60000;
        c.cameraFOV = 2 * std::atan(tv);
        c.cameraAspectRatio = th / tv;
        c.depthInverted = sl::Boolean::eTrue;
        c.cameraMotionIncluded = sl::Boolean::eTrue;
        c.motionVectors3D = sl::Boolean::eFalse;
        c.reset = u.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        bool good = ok(constants_(c, *token, view), "slSetConstants");
        sl::DLSSOptions s{};
        s.mode = native(mode);
        s.outputWidth = (uint32_t)u.out.width;
        s.outputHeight = (uint32_t)u.out.height;
        s.colorBuffersHDR = sl::Boolean::eTrue;
        s.useAutoExposure = sl::Boolean::eTrue;
        good = good && ok(options_(view, s), "slDLSSSetOptions");
        sl::Resource a = resource(u.color), b = resource(u.out), d = resource(u.depth), m = resource(u.motion);
        const auto keep = sl::ResourceLifecycle::eValidUntilPresent;
        const sl::ResourceTag tags[] = {sl::ResourceTag(&a, sl::kBufferTypeScalingInputColor, keep), sl::ResourceTag(&b, sl::kBufferTypeScalingOutputColor, keep),
                                        sl::ResourceTag(&d, sl::kBufferTypeDepth, keep), sl::ResourceTag(&m, sl::kBufferTypeMotionVectors, keep)};
        good = good && ok(tag_(*token, view, tags, 4, cb.p->c), "slSetTagForFrame");
        const sl::BaseStructure* in[] = {&view};
        fullBarrier(cb.p->c);
        good = good && ok(evaluate_(sl::kFeatureDLSS, *token, in, 1, cb.p->c), "slEvaluateFeature");
        fullBarrier(cb.p->c);
        failures = good ? 0 : failures + 1;
    }
    void endOffline() { token = nullptr; } // the next picture starts a new frame
    void tagGeneration(MTLCommandBuffer& cb, const MTLTexture& depth, const MTLTexture& motion, const MTLTexture& plain, const MTLTexture& letters) {
        sl::Resource d = resource(depth), m = resource(motion), p = resource(plain), l = resource(letters);
        const auto keep = sl::ResourceLifecycle::eValidUntilPresent;
        const sl::ResourceTag tags[] = {sl::ResourceTag(&d, sl::kBufferTypeDepth, keep), sl::ResourceTag(&m, sl::kBufferTypeMotionVectors, keep),
                                        sl::ResourceTag(&p, sl::kBufferTypeHUDLessColor, keep), sl::ResourceTag(&l, sl::kBufferTypeUIColorAndAlpha, keep)};
        ok(tag_(*token, view, tags, 4, cb.p->c), "slSetTagForFrame");
    }
    // ---- frame generation. Turning it on or off means a new swapchain, so the caller drops the old one first.
    void prepare(bool on) {
        if (!canGenerate || on == generating)
            return;
        run(false);
        if (!on && free_)
            free_(sl::kFeatureDLSS_G, view);
        ok(load_(sl::kFeatureDLSS_G, on), "slSetFeatureLoaded");
        generating = on;
    }
    void run(bool on) { // cheap: menus and pauses only suspend it
        if (!generating || on == live)
            return;
        sl::DLSSGOptions o{};
        o.mode = on ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
        o.numFramesToGenerate = 1;
        o.flags = sl::DLSSGFlags::eRetainResourcesWhenOff;
        ok(genOptions_(view, o), "slDLSSGSetOptions");
        live = on;
    }
    // Pictures shown per picture drawn since last asked, and whether generation is healthy.
    int count(std::string& trouble) {
        if (!generating || !live)
            return 1;
        sl::DLSSGState s{};
        if (genState_(view, s, nullptr) != sl::Result::eOk)
            return 1;
        if (s.status != sl::DLSSGStatus::eOk)
            trouble = "status " + std::to_string((uint32_t)s.status);
        return std::max(1, (int)s.numFramesActuallyPresented);
    }
};
static Dlss dlss;

// Opens the GPU, through Streamline when it is there.
static std::wstring exeFolder() {
    wchar_t p[4096];
    DWORD n = GetModuleFileNameW(nullptr, p, 4096);
    std::wstring s(p, n);
    return s.substr(0, s.find_last_of(L"\\/") + 1);
}
static bool openGpu(bool window) {
    PFN_vkGetInstanceProcAddr g = getenv("DOWNHILL_NO_DLSS") ? nullptr : dlss.load(exeFolder());
    if (!g) {
        HMODULE v = LoadLibraryExW(L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!v)
            v = LoadLibraryW(L"vulkan-1.dll");
        g = v ? (PFN_vkGetInstanceProcAddr)(void*)GetProcAddress(v, "vkGetInstanceProcAddr") : nullptr;
    }
    if (!g) {
        gpu.err = "Vulkan is not installed. Update your graphics driver.";
        return false;
    }
    if (!gpu.open(g, window))
        return false;
    dlss.open();
    return true;
}

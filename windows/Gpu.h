// DOWNHILL for Windows - the slice of Metal the renderer uses, on Vulkan 1.3. The names follow Metal so that Renderer.h stays close to
// the Mac original: command buffers, encoders, numbered buffer and texture slots, bytes copied into the command stream.
//
// Every texture has one resting layout and is always in it outside a render pass, so there is no layout tracking. Compute dispatches in
// one encoder run in order, as on Metal: each is preceded by a memory barrier.
#pragma once
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "Shaders.inc"

#define VK_GLOBAL_FUNCS(X) X(vkCreateInstance) X(vkEnumerateInstanceExtensionProperties)
#define VK_INSTANCE_FUNCS(X)                                                                                            \
    X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties2) X(vkGetPhysicalDeviceFeatures2)                      \
    X(vkGetPhysicalDeviceMemoryProperties) X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkCreateDevice)                 \
    X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceSurfaceSupportKHR)                                      \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR)                                 \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) X(vkCreateWin32SurfaceKHR) X(vkDestroySurfaceKHR)                       \
    X(vkGetDeviceProcAddr) X(vkDestroyInstance) X(vkGetPhysicalDeviceFormatProperties)
#define VK_DEVICE_FUNCS(X)                                                                                              \
    X(vkGetDeviceQueue) X(vkQueueSubmit) X(vkDeviceWaitIdle) X(vkDestroyDevice) X(vkCreateFence) X(vkDestroyFence)       \
    X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkCreateCommandPool)                \
    X(vkDestroyCommandPool) X(vkResetCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer)                    \
    X(vkEndCommandBuffer) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory)    \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView)         \
    X(vkDestroyImageView) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) X(vkCreateSampler)                          \
    X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateShaderModule) X(vkDestroyShaderModule)            \
    X(vkCreateGraphicsPipelines) X(vkCreateComputePipelines) X(vkCreateDescriptorPool) X(vkResetDescriptorPool)          \
    X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateQueryPool) X(vkResetQueryPool)                       \
    X(vkGetQueryPoolResults) X(vkCmdWriteTimestamp) X(vkCmdPipelineBarrier) X(vkCmdBindPipeline)                         \
    X(vkCmdBindDescriptorSets) X(vkCmdPushConstants) X(vkCmdDispatch) X(vkCmdBeginRendering) X(vkCmdEndRendering)        \
    X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetDepthTestEnable) X(vkCmdSetDepthWriteEnable)                        \
    X(vkCmdSetDepthCompareOp) X(vkCmdSetDepthBias) X(vkCmdSetPrimitiveTopology) X(vkCmdBindIndexBuffer) X(vkCmdDraw)     \
    X(vkCmdDrawIndexed) X(vkCmdBlitImage) X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdCopyBuffer)         \
    X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR)                 \
    X(vkQueuePresentKHR)
#define X(n) static PFN_##n n;
VK_GLOBAL_FUNCS(X) VK_INSTANCE_FUNCS(X) VK_DEVICE_FUNCS(X)
#undef X
static PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;

// ================================================================ formats and usage, by their Metal names
enum MTLPixelFormat {
    MTLPixelFormatInvalid = VK_FORMAT_UNDEFINED,
    MTLPixelFormatBGRA8Unorm = VK_FORMAT_B8G8R8A8_UNORM,
    MTLPixelFormatRGBA8Unorm = VK_FORMAT_R8G8B8A8_UNORM,
    MTLPixelFormatRG8Unorm = VK_FORMAT_R8G8_UNORM,
    MTLPixelFormatR8Unorm = VK_FORMAT_R8_UNORM,
    MTLPixelFormatR16Unorm = VK_FORMAT_R16_UNORM,
    MTLPixelFormatR16Float = VK_FORMAT_R16_SFLOAT,
    MTLPixelFormatRG16Float = VK_FORMAT_R16G16_SFLOAT,
    MTLPixelFormatRGBA16Float = VK_FORMAT_R16G16B16A16_SFLOAT,
    MTLPixelFormatRGBA32Float = VK_FORMAT_R32G32B32A32_SFLOAT,
    MTLPixelFormatR32Float = VK_FORMAT_R32_SFLOAT,
    MTLPixelFormatRG11B10Float = VK_FORMAT_B10G11R11_UFLOAT_PACK32,
    MTLPixelFormatDepth32Float = VK_FORMAT_D32_SFLOAT,
    MTLPixelFormatDepth16Unorm = VK_FORMAT_D16_UNORM
};
typedef unsigned MTLTextureUsage;
static const MTLTextureUsage MTLTextureUsageShaderRead = 1, MTLTextureUsageShaderWrite = 2, MTLTextureUsageRenderTarget = 4;
enum MTLCompareFunction { MTLCompareFunctionLess = VK_COMPARE_OP_LESS, MTLCompareFunctionGreaterEqual = VK_COMPARE_OP_GREATER_OR_EQUAL };
enum MTLPrimitiveType {
    MTLPrimitiveTypeTriangle = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    MTLPrimitiveTypeTriangleStrip = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP
};
enum MTLIndexType { MTLIndexTypeUInt16 = VK_INDEX_TYPE_UINT16, MTLIndexTypeUInt32 = VK_INDEX_TYPE_UINT32 };
enum MTLLoadAction { MTLLoadActionDontCare, MTLLoadActionClear, MTLLoadActionLoad };
static int formatBytes(int f) {
    switch (f) {
    case VK_FORMAT_R8_UNORM: return 1;
    case VK_FORMAT_R8G8_UNORM: case VK_FORMAT_R16_UNORM: case VK_FORMAT_R16_SFLOAT: case VK_FORMAT_D16_UNORM: return 2;
    case VK_FORMAT_R16G16B16A16_SFLOAT: return 8;
    case VK_FORMAT_R32G32B32A32_SFLOAT: return 16;
    default: return 4;
    }
}
static bool isDepth(int f) { return f == VK_FORMAT_D32_SFLOAT || f == VK_FORMAT_D16_UNORM; }

// ================================================================ the device
struct Gpu {
    VkInstance inst = nullptr;
    VkPhysicalDevice phys = nullptr;
    VkDevice dev = nullptr;
    VkQueue queue = nullptr;
    uint32_t family = 0;
    std::string name, err;
    VkPhysicalDeviceMemoryProperties mem{};
    float tick = 1;
    bool resolveMax = false, lost = false, nvidia = false;
    VkSampler samplers[2][9]{};
    VkDescriptorSetLayout samplerLayout = nullptr;
    VkDescriptorSet samplerSet[2]{}; // plain, and sharpened by the upscaling ratio
    VkDescriptorPool samplerPool = nullptr;
    std::atomic<uint64_t> allocated{0};
    std::recursive_mutex lock; // the queue, the graveyard and the setup stream

    // ---- things the GPU may still be reading are freed once the command buffer that could name them has finished
    uint64_t submitted = 0;
    std::atomic<uint64_t> completed{0};
    std::deque<std::pair<uint64_t, std::function<void()>>> dead;
    void bury(std::function<void()> f) {
        std::lock_guard<std::recursive_mutex> g(lock);
        dead.push_back({submitted + 1, std::move(f)});
    }
    void sweep() {
        while (!dead.empty() && dead.front().first <= completed.load()) {
            auto f = std::move(dead.front().second);
            dead.pop_front();
            f();
        }
    }

    bool check(VkResult r, const char* what) {
        if (r >= 0)
            return true;
        if (r == VK_ERROR_DEVICE_LOST)
            lost = true;
        if (err.empty())
            err = std::string(what) + " failed (Vulkan error " + std::to_string((int)r) + ")";
        fprintf(stderr, "GPU: %s failed, %d\n", what, (int)r);
        return false;
    }
    int memoryType(uint32_t bits, VkMemoryPropertyFlags want) const {
        for (uint32_t i = 0; i < mem.memoryTypeCount; i++)
            if ((bits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & want) == want)
                return (int)i;
        return -1;
    }
    bool allocate(const VkMemoryRequirements& q, std::initializer_list<VkMemoryPropertyFlags> wants, VkDeviceMemory& m) {
        for (VkMemoryPropertyFlags w : wants) {
            int t = memoryType(q.memoryTypeBits, w);
            if (t < 0)
                continue;
            VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, q.size, (uint32_t)t};
            if (vkAllocateMemory(dev, &a, nullptr, &m) == VK_SUCCESS) {
                allocated += q.size;
                return true;
            }
        }
        return check(VK_ERROR_OUT_OF_DEVICE_MEMORY, "memory allocation");
    }

    bool canShrink(int f) const { // may the GPU make this format's mips?
        VkFormatProperties p{};
        vkGetPhysicalDeviceFormatProperties(phys, (VkFormat)f, &p);
        const auto want = VK_FORMAT_FEATURE_BLIT_DST_BIT | VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
        return (p.optimalTilingFeatures & want) == want;
    }
    // gipa comes from vulkan-1.dll, or from Streamline, which stands in front of it.
    bool open(PFN_vkGetInstanceProcAddr gipa, bool window) {
        vkGetInstanceProcAddr = gipa;
#define X(n) n = (PFN_##n)gipa(nullptr, #n);
        VK_GLOBAL_FUNCS(X)
#undef X
        if (!vkCreateInstance) {
            err = "Vulkan is not installed. Update your graphics driver.";
            return false;
        }
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO, nullptr, "Downhill", 1, "Downhill", 1, VK_API_VERSION_1_3};
        std::vector<const char*> ext;
        if (window)
            ext = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
        VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ic.pApplicationInfo = &app;
        ic.enabledExtensionCount = (uint32_t)ext.size();
        ic.ppEnabledExtensionNames = ext.data();
        const char* layer = "VK_LAYER_KHRONOS_validation";
        if (getenv("DOWNHILL_VALIDATE")) {
            ic.enabledLayerCount = 1;
            ic.ppEnabledLayerNames = &layer;
        }
        if (!check(vkCreateInstance(&ic, nullptr, &inst), "vkCreateInstance"))
            return false;
#define X(n) n = (PFN_##n)gipa(inst, #n);
        VK_INSTANCE_FUNCS(X)
#undef X
        uint32_t n = 0;
        vkEnumeratePhysicalDevices(inst, &n, nullptr);
        std::vector<VkPhysicalDevice> all(n);
        vkEnumeratePhysicalDevices(inst, &n, all.data());
        int best = -1;
        for (auto p : all) {
            VkPhysicalDeviceProperties2 q{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
            vkGetPhysicalDeviceProperties2(p, &q);
            auto t = q.properties.deviceType;
            int s = t == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 : t == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
            if (q.properties.apiVersion < VK_API_VERSION_1_3 || s <= best)
                continue;
            best = s;
            phys = p;
        }
        if (!phys) {
            err = "Downhill needs a graphics card and driver with Vulkan 1.3. Try updating the driver.";
            return false;
        }
        VkPhysicalDeviceDepthStencilResolveProperties dr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DEPTH_STENCIL_RESOLVE_PROPERTIES};
        VkPhysicalDeviceProperties2 pr{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &dr};
        vkGetPhysicalDeviceProperties2(phys, &pr);
        name = pr.properties.deviceName;
        nvidia = pr.properties.vendorID == 0x10DE;
        tick = pr.properties.limits.timestampPeriod;
        resolveMax = dr.supportedDepthResolveModes & VK_RESOLVE_MODE_MAX_BIT;
        vkGetPhysicalDeviceMemoryProperties(phys, &mem);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, nullptr);
        std::vector<VkQueueFamilyProperties> fam(n);
        vkGetPhysicalDeviceQueueFamilyProperties(phys, &n, fam.data());
        for (family = 0; family < n; family++)
            if ((fam[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) && (fam[family].queueFlags & VK_QUEUE_COMPUTE_BIT))
                break;
        if (family == n) {
            err = "The graphics card has no usable queue.";
            return false;
        }
        VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
        f13.dynamicRendering = f13.synchronization2 = VK_TRUE;
        VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
        f12.hostQueryReset = VK_TRUE;
        VkPhysicalDeviceFeatures f{};
        f.samplerAnisotropy = f.depthClamp = f.depthBiasClamp = f.independentBlend = VK_TRUE;
        f.shaderStorageImageExtendedFormats = f.shaderStorageImageReadWithoutFormat = f.shaderStorageImageWriteWithoutFormat = VK_TRUE;
        f.vertexPipelineStoresAndAtomics = f.fragmentStoresAndAtomics = VK_FALSE;
        VkPhysicalDeviceFeatures2 has{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        vkGetPhysicalDeviceFeatures2(phys, &has);
        const VkBool32 *a = &f.robustBufferAccess, *b = &has.features.robustBufferAccess;
        for (size_t i = 0; i < sizeof f / sizeof *a; i++)
            if (a[i] && !b[i]) {
                err = name + " lacks a Vulkan feature that Downhill needs.";
                return false;
            }
        float one = 1;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &one};
        std::vector<const char*> dx;
        if (window)
            dx.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f12};
        dc.queueCreateInfoCount = 1;
        dc.pQueueCreateInfos = &qi;
        dc.enabledExtensionCount = (uint32_t)dx.size();
        dc.ppEnabledExtensionNames = dx.data();
        dc.pEnabledFeatures = &f;
        if (!check(vkCreateDevice(phys, &dc, nullptr, &dev), "vkCreateDevice"))
            return false;
#define X(n) n = (PFN_##n)vkGetDeviceProcAddr(dev, #n);
        VK_DEVICE_FUNCS(X)
#undef X
        vkGetDeviceQueue(dev, family, 0, &queue);
        // set 1: the shaders' nine fixed samplers
        VkDescriptorSetLayoutBinding sb[9];
        for (uint32_t i = 0; i < 9; i++)
            sb[i] = {i, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_ALL, nullptr};
        VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 9, sb};
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_SAMPLER, 18};
        VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 2, 1, &ps};
        if (!check(vkCreateDescriptorSetLayout(dev, &sl, nullptr, &samplerLayout), "sampler layout") ||
            !check(vkCreateDescriptorPool(dev, &pc, nullptr, &samplerPool), "sampler pool"))
            return false;
        VkDescriptorSetLayout two[2] = {samplerLayout, samplerLayout};
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, samplerPool, 2, two};
        if (!check(vkAllocateDescriptorSets(dev, &ai, samplerSet), "sampler set"))
            return false;
        makeSamplers(0, 0);
        makeSamplers(1, -.58f);
        return true;
    }
    void makeSamplers(int which, float bias) {
        const auto E = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, R = VK_SAMPLER_ADDRESS_MODE_REPEAT, B = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
        // sLin sRepL sRep sAni sZero sNear sTri sPan sCmp. A Metal sampler without a mip filter reads the base level only.
        const struct {
            VkSamplerAddressMode u, v;
            bool mips, aniso, nearest;
        } S[9] = {{E, E}, {R, R}, {R, R, true, true}, {E, E, true, true}, {B, B}, {E, E, false, false, true}, {E, E, true}, {R, E}, {E, E}};
        for (uint32_t i = 0; i < 9; i++) {
            VkSamplerCreateInfo c{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            c.magFilter = c.minFilter = S[i].nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
            c.mipmapMode = S[i].mips ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
            c.addressModeU = S[i].u;
            c.addressModeV = c.addressModeW = S[i].v;
            c.mipLodBias = S[i].mips ? bias : 0;
            c.anisotropyEnable = S[i].aniso;
            c.maxAnisotropy = S[i].aniso ? 8.f : 1.f;
            c.compareEnable = i == 8;
            c.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
            c.maxLod = S[i].mips ? VK_LOD_CLAMP_NONE : .25f;
            c.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
            check(vkCreateSampler(dev, &c, nullptr, &samplers[which][i]), "sampler");
            VkDescriptorImageInfo im{samplers[which][i], nullptr, VK_IMAGE_LAYOUT_UNDEFINED};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, samplerSet[which], i, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLER, &im};
            vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
        }
    }

    // ---- uploads and first layouts go into a stream that is submitted ahead of the next command buffer
    VkCommandPool setupPool = nullptr;
    VkCommandBuffer setup = nullptr;
    VkCommandBuffer setupStream() {
        if (setup)
            return setup;
        VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, family};
        check(vkCreateCommandPool(dev, &p, nullptr, &setupPool), "command pool");
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, setupPool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        check(vkAllocateCommandBuffers(dev, &a, &setup), "command buffer");
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        vkBeginCommandBuffer(setup, &b);
        return setup;
    }
};
static Gpu gpu;

static void imageBarrier(VkCommandBuffer c, VkImage i, int fmt, VkImageLayout from, VkImageLayout to, uint32_t mip = 0,
                         uint32_t mips = VK_REMAINING_MIP_LEVELS, uint32_t layer = 0, uint32_t layers = VK_REMAINING_ARRAY_LAYERS) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT,
                           VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, from, to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i,
                           {(VkImageAspectFlags)(isDepth(fmt) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), mip, mips, layer, layers}};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}
static void fullBarrier(VkCommandBuffer c, VkPipelineStageFlags to = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT) {
    VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, to, 0, 1, &b, 0, nullptr, 0, nullptr);
}

// ================================================================ buffers
struct BufferImpl {
    VkBuffer b = nullptr;
    VkDeviceMemory m = nullptr;
    VkDeviceSize size = 0;
    ~BufferImpl() {
        VkBuffer x = b;
        VkDeviceMemory y = m;
        VkDeviceSize s = size;
        gpu.bury([=] {
            vkDestroyBuffer(gpu.dev, x, nullptr);
            vkFreeMemory(gpu.dev, y, nullptr);
            gpu.allocated -= s;
        });
    }
};
enum Where { HOST, LOCAL, MAPPED }; // staging; video memory; video memory the CPU writes straight into, where there is any
struct MTLBuffer {
    std::shared_ptr<BufferImpl> p;
    void* contents = nullptr;
    size_t length = 0;
    explicit operator bool() const { return p && p->m; }
};
static MTLBuffer makeBuffer(size_t n, Where where) {
    MTLBuffer r;
    n = std::max<size_t>(16, (n + 15) & ~(size_t)15);
    auto p = std::make_shared<BufferImpl>();
    VkBufferCreateInfo c{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, nullptr, 0, n,
                         VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT |
                             VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    if (!gpu.check(vkCreateBuffer(gpu.dev, &c, nullptr, &p->b), "buffer"))
        return r;
    VkMemoryRequirements q;
    vkGetBufferMemoryRequirements(gpu.dev, p->b, &q);
    const VkMemoryPropertyFlags H = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, L = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    bool ok = where == LOCAL    ? gpu.allocate(q, {L, 0}, p->m)
              : where == MAPPED ? gpu.allocate(q, {H | L, H}, p->m)
                                : gpu.allocate(q, {H | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, H}, p->m);
    if (!ok)
        return r;
    p->size = q.size;
    vkBindBufferMemory(gpu.dev, p->b, p->m, 0);
    if (where != LOCAL)
        vkMapMemory(gpu.dev, p->m, 0, VK_WHOLE_SIZE, 0, &r.contents);
    r.p = p;
    r.length = n;
    return r;
}
// Data that never changes belongs in video memory.
static MTLBuffer makeStatic(const void* data, size_t n) {
    MTLBuffer s = makeBuffer(n, HOST), d = makeBuffer(n, LOCAL);
    if (!s || !d)
        return {};
    memcpy(s.contents, data, n);
    std::lock_guard<std::recursive_mutex> g(gpu.lock);
    VkBufferCopy c{0, 0, n};
    vkCmdCopyBuffer(gpu.setupStream(), s.p->b, d.p->b, 1, &c);
    return d;
}
// A small part of it that changes now and then (a smashed snowman): written again between frames, after whatever is still
// reading. `stage` is the caller's, one for each frame that may be in flight
static void patchStatic(const MTLBuffer& d, size_t off, const void* data, size_t n, MTLBuffer& stage) {
    if (!d || !n || off + n > d.length)
        return;
    if (!stage || stage.length < n)
        stage = makeBuffer(n + n / 2, HOST);
    if (!stage)
        return;
    memcpy(stage.contents, data, n);
    std::lock_guard<std::recursive_mutex> g(gpu.lock);
    VkCommandBuffer c = gpu.setupStream();
    fullBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferCopy q{0, off, n};
    vkCmdCopyBuffer(c, stage.p->b, d.p->b, 1, &q);
}

// ================================================================ textures
struct TextureImpl {
    VkImage i = nullptr;
    VkDeviceMemory m = nullptr;
    VkDeviceSize size = 0;
    VkImageView whole = nullptr, base = nullptr; // every mip, for sampling; the first, for writing
    std::map<uint32_t, VkImageView> layer;
    VkImageLayout rest = VK_IMAGE_LAYOUT_GENERAL;
    int fmt = 0, w = 0, h = 0, d = 1, mips = 1, layers = 1, firstMip = 0;
    unsigned usage = 0;
    bool window = false;
    std::shared_ptr<TextureImpl> parent;
    VkImageView view(VkImageViewType t, uint32_t mip, uint32_t n, uint32_t l, uint32_t ln) const {
        VkImageViewCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        c.image = i;
        c.viewType = t;
        c.format = (VkFormat)fmt;
        c.subresourceRange = {(VkImageAspectFlags)(isDepth(fmt) ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT), mip, n, l, ln};
        VkImageView v = nullptr;
        gpu.check(vkCreateImageView(gpu.dev, &c, nullptr, &v), "image view");
        return v;
    }
    VkImageView target(uint32_t l) {
        auto& v = layer[l];
        if (!v)
            v = view(VK_IMAGE_VIEW_TYPE_2D, 0, 1, l, 1);
        return v;
    }
    ~TextureImpl() {
        std::vector<VkImageView> v = {whole, base};
        for (auto& q : layer)
            v.push_back(q.second);
        VkImage x = parent || window ? nullptr : i;
        VkDeviceMemory y = m;
        VkDeviceSize s = size;
        gpu.bury([=] {
            for (auto q : v)
                if (q)
                    vkDestroyImageView(gpu.dev, q, nullptr);
            if (x)
                vkDestroyImage(gpu.dev, x, nullptr);
            if (y) {
                vkFreeMemory(gpu.dev, y, nullptr);
                gpu.allocated -= s;
            }
        });
    }
};
struct MTLTexture {
    std::shared_ptr<TextureImpl> p;
    int width = 0, height = 0, mipmapLevelCount = 1;
    explicit operator bool() const { return p && p->i; }
    MTLTexture level(int l) const { // one mip as a texture of its own
        MTLTexture r;
        auto q = std::make_shared<TextureImpl>();
        q->parent = p;
        q->i = p->i;
        q->rest = p->rest;
        q->fmt = p->fmt;
        q->usage = p->usage;
        q->firstMip = l;
        q->w = r.width = std::max(1, width >> l);
        q->h = r.height = std::max(1, height >> l);
        q->whole = q->view(VK_IMAGE_VIEW_TYPE_2D, (uint32_t)l, 1, 0, 1);
        q->base = q->view(VK_IMAGE_VIEW_TYPE_2D, (uint32_t)l, 1, 0, 1);
        r.p = q;
        return r;
    }
};
static MTLTexture makeTexture(int fmt, int w, int h, int d, int layers, int mips, int samples, unsigned usage) {
    MTLTexture r;
    auto p = std::make_shared<TextureImpl>();
    p->fmt = fmt;
    p->w = w;
    p->h = h;
    p->d = d;
    p->layers = layers;
    p->mips = mips;
    p->usage = usage;
    const bool dep = isDepth(fmt);
    VkImageCreateInfo c{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    c.imageType = d > 1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    c.format = (VkFormat)fmt;
    c.extent = {(uint32_t)w, (uint32_t)h, (uint32_t)d};
    c.mipLevels = (uint32_t)mips;
    c.arrayLayers = (uint32_t)layers;
    c.samples = (VkSampleCountFlagBits)samples;
    c.tiling = VK_IMAGE_TILING_OPTIMAL;
    if (usage & MTLTextureUsageShaderRead)
        c.usage |= VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if (usage & MTLTextureUsageShaderWrite)
        c.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    if (usage & MTLTextureUsageRenderTarget)
        c.usage |= dep ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT : VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const bool transient = samples > 1;
    if (transient)
        c.usage |= VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
    if (!gpu.check(vkCreateImage(gpu.dev, &c, nullptr, &p->i), "image"))
        return r;
    VkMemoryRequirements q;
    vkGetImageMemoryRequirements(gpu.dev, p->i, &q);
    if (!(transient ? gpu.allocate(q, {VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0}, p->m)
                    : gpu.allocate(q, {VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0}, p->m)))
        return r;
    p->size = q.size;
    vkBindImageMemory(gpu.dev, p->i, p->m, 0);
    p->rest = usage & MTLTextureUsageShaderWrite  ? VK_IMAGE_LAYOUT_GENERAL
              : usage & MTLTextureUsageShaderRead ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
              : dep                               ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                                  : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    if (usage & (MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite)) {
        auto t = d > 1 ? VK_IMAGE_VIEW_TYPE_3D : layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
        p->whole = p->view(t, 0, (uint32_t)mips, 0, (uint32_t)layers);
        p->base = p->view(t, 0, 1, 0, (uint32_t)layers);
    }
    std::lock_guard<std::recursive_mutex> g(gpu.lock);
    imageBarrier(gpu.setupStream(), p->i, fmt, VK_IMAGE_LAYOUT_UNDEFINED, p->rest);
    r.p = p;
    r.width = w;
    r.height = h;
    r.mipmapLevelCount = mips;
    return r;
}
static void fillTexture(const MTLTexture& t, const void* data, int lv) {
    const uint32_t w = (uint32_t)std::max(1, t.p->w >> lv), h = (uint32_t)std::max(1, t.p->h >> lv), d = (uint32_t)std::max(1, t.p->d >> lv);
    size_t n = (size_t)w * h * d * formatBytes(t.p->fmt);
    MTLBuffer s = makeBuffer(n, HOST);
    if (!s)
        return;
    memcpy(s.contents, data, n);
    std::lock_guard<std::recursive_mutex> g(gpu.lock);
    VkCommandBuffer c = gpu.setupStream();
    imageBarrier(c, t.p->i, t.p->fmt, t.p->rest, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)lv, 1);
    VkBufferImageCopy q{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)lv, 0, 1}, {0, 0, 0}, {w, h, d}};
    vkCmdCopyBufferToImage(c, s.p->b, t.p->i, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &q);
    imageBarrier(c, t.p->i, t.p->fmt, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, t.p->rest, (uint32_t)lv, 1);
}

// ================================================================ pipelines
// Slots, in the order windows/tools/shaders.py numbers them.
enum { VB = 0, VT = 8, FB = 32, FT = 40, NSLOT = 64 };
struct MTLPipeline {
    VkPipeline p = nullptr;
    VkPipelineLayout layout = nullptr;
    VkDescriptorSetLayout set = nullptr;
    int kind[NSLOT]; // descriptor type, or -1
    int group[3] = {1, 1, 1};
    explicit operator bool() const { return p != nullptr; }
};
typedef MTLPipeline MTLRenderPipelineState, MTLComputePipelineState;
struct MTLDepthStencilState {
    MTLCompareFunction f = MTLCompareFunctionGreaterEqual;
    bool write = true;
};
struct PipelineLayoutMaker {
    // Reads the resource slots straight out of the SPIR-V.
    static void reflect(const ShaderBlob& s, MTLPipeline& p) {
        const uint32_t* w = s.code;
        size_t n = s.bytes / 4;
        std::map<uint32_t, uint32_t> set, bind, pointee, image, storage;
        std::map<uint32_t, uint32_t> varType, varClass;
        for (size_t i = 5; i < n;) {
            uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
            if (op == 71 && w[i + 2] == 34)
                set[w[i + 1]] = w[i + 3];
            else if (op == 71 && w[i + 2] == 33)
                bind[w[i + 1]] = w[i + 3];
            else if (op == 25)
                image[w[i + 1]] = w[i + 7]; // 1 sampled, 2 storage
            else if (op == 32)
                pointee[w[i + 1]] = w[i + 3];
            else if (op == 59) {
                varType[w[i + 2]] = w[i + 1];
                varClass[w[i + 2]] = w[i + 3];
            } else if (op == 16 && w[i + 2] == 17)
                for (int k = 0; k < 3; k++)
                    p.group[k] = (int)w[i + 3 + k];
            if (!len)
                break;
            i += len;
        }
        for (auto& v : varType) {
            auto b = bind.find(v.first);
            if (b == bind.end() || set[v.first] != 0 || b->second >= NSLOT)
                continue;
            int k = varClass[v.first] == 2    ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER
                    : varClass[v.first] == 12 ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER
                    : image[pointee[v.second]] == 2 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE
                                                    : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
            p.kind[b->second] = k;
        }
    }
    static bool finish(MTLPipeline& p) {
        std::vector<VkDescriptorSetLayoutBinding> b;
        for (uint32_t i = 0; i < NSLOT; i++)
            if (p.kind[i] >= 0)
                b.push_back({i, (VkDescriptorType)p.kind[i], 1, VK_SHADER_STAGE_ALL, nullptr});
        VkDescriptorSetLayoutCreateInfo s{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, (uint32_t)b.size(), b.data()};
        if (!gpu.check(vkCreateDescriptorSetLayout(gpu.dev, &s, nullptr, &p.set), "set layout"))
            return false;
        VkDescriptorSetLayout both[2] = {p.set, gpu.samplerLayout};
        VkPushConstantRange pc{VK_SHADER_STAGE_ALL, 0, 16};
        VkPipelineLayoutCreateInfo l{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 2, both, 1, &pc};
        return gpu.check(vkCreatePipelineLayout(gpu.dev, &l, nullptr, &p.layout), "pipeline layout");
    }
};
static const ShaderBlob* findShader(const char* name, int lite) {
    for (int want : {lite, 0})
        for (auto& s : SHADERS)
            if (s.lite == want && !strcmp(s.name, name))
                return &s;
    return nullptr;
}
static VkShaderModule makeModule(const ShaderBlob& s) {
    VkShaderModuleCreateInfo c{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, s.bytes, s.code};
    VkShaderModule m = nullptr;
    gpu.check(vkCreateShaderModule(gpu.dev, &c, nullptr, &m), s.name);
    return m;
}
static MTLPipeline makeKernel(const char* name, int lite) {
    MTLPipeline p;
    std::fill(p.kind, p.kind + NSLOT, -1);
    const ShaderBlob* s = findShader(name, lite);
    if (!s)
        return p;
    PipelineLayoutMaker::reflect(*s, p);
    if (!PipelineLayoutMaker::finish(p))
        return p;
    VkShaderModule m = makeModule(*s);
    VkComputePipelineCreateInfo c{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    c.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, m, name, nullptr};
    c.layout = p.layout;
    gpu.check(vkCreateComputePipelines(gpu.dev, nullptr, 1, &c, nullptr, &p.p), name);
    vkDestroyShaderModule(gpu.dev, m, nullptr);
    return p;
}
struct RenderSetup {
    const char *v = nullptr, *f = nullptr;
    int lite = 0;
    std::vector<int> color; // formats
    int depth = 0, samples = 1, blend = 0;
    bool coverage = false, clampDepth = false, bias = false;
    int writes = 1; // how many of the colour targets this shader writes
};
static MTLPipeline makeRender(const RenderSetup& o) {
    MTLPipeline p;
    std::fill(p.kind, p.kind + NSLOT, -1);
    const ShaderBlob *v = findShader(o.v, o.lite), *f = o.f ? findShader(o.f, o.lite) : nullptr;
    if (!v || (o.f && !f))
        return p;
    PipelineLayoutMaker::reflect(*v, p);
    if (f)
        PipelineLayoutMaker::reflect(*f, p);
    if (!PipelineLayoutMaker::finish(p))
        return p;
    VkShaderModule mv = makeModule(*v), mf = f ? makeModule(*f) : nullptr;
    VkPipelineShaderStageCreateInfo st[2] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, mv, o.v, nullptr},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, mf, o.f, nullptr}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1, nullptr};
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.depthClampEnable = o.clampDepth;
    rs.depthBiasEnable = o.bias;
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = (VkSampleCountFlagBits)o.samples;
    ms.alphaToCoverageEnable = o.coverage;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    std::vector<VkPipelineColorBlendAttachmentState> at(o.color.size());
    for (size_t i = 0; i < at.size(); i++) {
        auto& a = at[i];
        a = {};
        a.colorWriteMask = (int)i < o.writes ? 15 : 0;
        if (o.blend && !i) {
            a.blendEnable = VK_TRUE;
            a.colorBlendOp = a.alphaBlendOp = VK_BLEND_OP_ADD;
            a.srcColorBlendFactor = a.srcAlphaBlendFactor = o.blend == 2 ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
            a.dstColorBlendFactor = o.blend == 2 ? VK_BLEND_FACTOR_SRC_COLOR : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            a.dstAlphaBlendFactor = o.blend == 2 ? VK_BLEND_FACTOR_SRC_ALPHA : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        }
    }
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = (uint32_t)at.size();
    cb.pAttachments = at.data();
    const VkDynamicState dy[] = {VK_DYNAMIC_STATE_VIEWPORT,           VK_DYNAMIC_STATE_SCISSOR,          VK_DYNAMIC_STATE_DEPTH_TEST_ENABLE,
                                 VK_DYNAMIC_STATE_DEPTH_WRITE_ENABLE, VK_DYNAMIC_STATE_DEPTH_COMPARE_OP, VK_DYNAMIC_STATE_PRIMITIVE_TOPOLOGY,
                                 VK_DYNAMIC_STATE_DEPTH_BIAS};
    VkPipelineDynamicStateCreateInfo dc{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, o.bias ? 7u : 6u, dy};
    std::vector<VkFormat> cf;
    for (int c : o.color)
        cf.push_back((VkFormat)c);
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, nullptr, 0, (uint32_t)cf.size(), cf.data(), (VkFormat)o.depth};
    VkGraphicsPipelineCreateInfo c{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, &ri};
    c.stageCount = f ? 2 : 1;
    c.pStages = st;
    c.pVertexInputState = &vi;
    c.pInputAssemblyState = &ia;
    c.pViewportState = &vp;
    c.pRasterizationState = &rs;
    c.pMultisampleState = &ms;
    c.pDepthStencilState = &ds;
    c.pColorBlendState = &cb;
    c.pDynamicState = &dc;
    c.layout = p.layout;
    gpu.check(vkCreateGraphicsPipelines(gpu.dev, nullptr, 1, &c, nullptr, &p.p), o.v);
    vkDestroyShaderModule(gpu.dev, mv, nullptr);
    if (mf)
        vkDestroyShaderModule(gpu.dev, mf, nullptr);
    return p;
}

// ================================================================ command buffers
struct CmdImpl {
    VkCommandPool pool = nullptr;
    VkCommandBuffer c = nullptr;
    VkFence fence = nullptr;
    VkQueryPool times = nullptr;
    std::vector<VkDescriptorPool> sets;
    size_t setAt = 0;
    std::vector<MTLBuffer> arena; // bytes copied into the command stream
    size_t arenaAt = 0, arenaOff = 0;
    VkSemaphore wait = nullptr, signal = nullptr;
    uint64_t serial = 0;
    double gpuTime = 0, endTime = 0;
    bool done = false, failed = false, committed = false;
    std::vector<std::function<void(CmdImpl&)>> handlers;
    std::mutex m;
    std::condition_variable cv;

    bool make() {
        VkCommandPoolCreateInfo p{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, 0, gpu.family};
        VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, nullptr, 0, VK_QUERY_TYPE_TIMESTAMP, 2, 0};
        if (!gpu.check(vkCreateCommandPool(gpu.dev, &p, nullptr, &pool), "command pool") ||
            !gpu.check(vkCreateFence(gpu.dev, &f, nullptr, &fence), "fence") ||
            !gpu.check(vkCreateQueryPool(gpu.dev, &q, nullptr, &times), "query pool"))
            return false;
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
        return gpu.check(vkAllocateCommandBuffers(gpu.dev, &a, &c), "command buffer");
    }
    void begin() {
        vkResetCommandPool(gpu.dev, pool, 0);
        vkResetFences(gpu.dev, 1, &fence);
        vkResetQueryPool(gpu.dev, times, 0, 2);
        for (size_t i = 0; i <= setAt && i < sets.size(); i++)
            vkResetDescriptorPool(gpu.dev, sets[i], 0);
        setAt = arenaAt = arenaOff = 0;
        wait = signal = nullptr;
        done = failed = committed = false;
        gpuTime = endTime = 0;
        handlers.clear();
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        vkBeginCommandBuffer(c, &b);
        vkCmdWriteTimestamp(c, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, times, 0);
    }
    VkDescriptorSet set(VkDescriptorSetLayout l) {
        for (;;) {
            if (setAt >= sets.size()) {
                const VkDescriptorPoolSize z[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1024},
                                                  {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1024},
                                                  {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 2048},
                                                  {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 512}};
                VkDescriptorPoolCreateInfo p{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 256, 4, z};
                VkDescriptorPool q = nullptr;
                if (!gpu.check(vkCreateDescriptorPool(gpu.dev, &p, nullptr, &q), "descriptor pool"))
                    return nullptr;
                sets.push_back(q);
            }
            VkDescriptorSet s = nullptr;
            VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, sets[setAt], 1, &l};
            if (vkAllocateDescriptorSets(gpu.dev, &a, &s) == VK_SUCCESS)
                return s;
            setAt++;
        }
    }
    VkDescriptorBufferInfo bytes(const void* d, size_t n) {
        const size_t need = (n + 255) & ~(size_t)255;
        while (arenaAt < arena.size() && arenaOff + need > arena[arenaAt].length) {
            arenaAt++;
            arenaOff = 0;
        }
        if (arenaAt == arena.size())
            arena.push_back(makeBuffer(std::max<size_t>(need, 256 << 10), MAPPED));
        auto& b = arena[arenaAt];
        VkDescriptorBufferInfo r{b.p->b, arenaOff, (n + 15) & ~(size_t)15};
        memcpy((char*)b.contents + arenaOff, d, n);
        arenaOff += need;
        return r;
    }
};

// What an encoder has bound. A descriptor set is written when something changed since the last draw or dispatch.
struct Slots {
    VkDescriptorBufferInfo buf[NSLOT]{};
    MTLTexture tex[NSLOT];
    MTLPipeline pipe;
    bool dirty = true;
    int samplers = 0;
    void flush(CmdImpl& cmd, VkPipelineBindPoint at) {
        if (!dirty)
            return;
        dirty = false;
        VkDescriptorSet s[2] = {cmd.set(pipe.set), gpu.samplerSet[samplers]};
        VkWriteDescriptorSet w[NSLOT];
        VkDescriptorImageInfo im[NSLOT];
        uint32_t n = 0;
        for (uint32_t i = 0; i < NSLOT; i++) {
            const int k = pipe.kind[i];
            if (k < 0)
                continue;
            w[n] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, s[0], i, 0, 1, (VkDescriptorType)k};
            if (k == VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE || k == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE) {
                if (!tex[i].p)
                    continue;
                im[n] = {nullptr, k == VK_DESCRIPTOR_TYPE_STORAGE_IMAGE ? tex[i].p->base : tex[i].p->whole, tex[i].p->rest};
                w[n].pImageInfo = &im[n];
            } else {
                if (!buf[i].buffer)
                    continue;
                w[n].pBufferInfo = &buf[i];
            }
            n++;
        }
        vkUpdateDescriptorSets(gpu.dev, n, w, 0, nullptr);
        vkCmdBindDescriptorSets(cmd.c, at, pipe.layout, 0, 2, s, 0, nullptr);
    }
    void buffer(int i, const MTLBuffer& b, size_t off) {
        buf[i] = {b.p->b, off, b.length - off};
        dirty = true;
    }
    void texture(int i, const MTLTexture& t) {
        tex[i] = t;
        dirty = true;
    }
};

struct MTLComputeCommandEncoder {
    std::shared_ptr<CmdImpl> cmd;
    std::shared_ptr<Slots> s = std::make_shared<Slots>();
    void setBytes(const void* d, size_t n, int i) {
        s->buf[VB + i] = cmd->bytes(d, n);
        s->dirty = true;
    }
    void setBuffer(const MTLBuffer& b, size_t off, int i) { s->buffer(VB + i, b, off); }
    void setTexture(const MTLTexture& t, int i) { s->texture(VT + i, t); }
    void setTextures(std::initializer_list<MTLTexture> t) {
        int i = 0;
        for (auto& x : t)
            setTexture(x, i++);
    }
    void setComputePipelineState(const MTLPipeline& p) {
        s->pipe = p;
        s->dirty = true;
        vkCmdBindPipeline(cmd->c, VK_PIPELINE_BIND_POINT_COMPUTE, p.p);
    }
    void groups(uint32_t x, uint32_t y, uint32_t z) {
        fullBarrier(cmd->c, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
        s->flush(*cmd, VK_PIPELINE_BIND_POINT_COMPUTE);
        vkCmdDispatch(cmd->c, x, y, z);
    }
    void threads(uint32_t x, uint32_t y, uint32_t z) { // the shader drops the threads past the edge of the grid
        const uint32_t g[4] = {x, y, z, 0};
        if (!x || !y || !z)
            return;
        vkCmdPushConstants(cmd->c, s->pipe.layout, VK_SHADER_STAGE_ALL, 0, 16, g);
        const int* q = s->pipe.group;
        groups((x + q[0] - 1) / q[0], (y + q[1] - 1) / q[1], (z + q[2] - 1) / q[2]);
    }
    void endEncoding() { fullBarrier(cmd->c); }
};
struct Attachment {
    MTLTexture texture, resolveTexture;
    int slice = 0;
    MTLLoadAction loadAction = MTLLoadActionDontCare;
    float clear[4] = {0, 0, 0, 0};
    bool keep = true;
};
struct MTLRenderPassDescriptor {
    std::vector<Attachment> color;
    Attachment depth;
};
struct MTLRenderCommandEncoder {
    std::shared_ptr<CmdImpl> cmd;
    MTLRenderPassDescriptor rp;
    std::shared_ptr<Slots> s = std::make_shared<Slots>();
    int topology = -1;
    static VkImageLayout live(const MTLTexture& t) {
        return isDepth(t.p->fmt) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    }
    void move(const MTLTexture& t, int slice, bool in, bool keep) {
        if (!t.p || t.p->rest == live(t))
            return;
        VkImageLayout from = in ? (keep ? t.p->rest : VK_IMAGE_LAYOUT_UNDEFINED) : live(t), to = in ? live(t) : t.p->rest;
        imageBarrier(cmd->c, t.p->i, t.p->fmt, from, to, 0, 1, (uint32_t)slice, 1);
    }
    void eachTarget(bool in) {
        for (auto& a : rp.color) {
            move(a.texture, a.slice, in, a.loadAction == MTLLoadActionLoad);
            move(a.resolveTexture, 0, in, false);
        }
        move(rp.depth.texture, rp.depth.slice, in, rp.depth.loadAction == MTLLoadActionLoad);
        move(rp.depth.resolveTexture, 0, in, false);
    }
    void start() {
        fullBarrier(cmd->c);
        eachTarget(true);
        int w = 1, h = 1;
        std::vector<VkRenderingAttachmentInfo> c;
        auto info = [&](Attachment& a) {
            VkRenderingAttachmentInfo i{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            if (!a.texture.p)
                return i;
            w = a.texture.p->w;
            h = a.texture.p->h;
            i.imageView = a.texture.p->target((uint32_t)a.slice);
            i.imageLayout = live(a.texture);
            i.loadOp = a.loadAction == MTLLoadActionClear  ? VK_ATTACHMENT_LOAD_OP_CLEAR
                       : a.loadAction == MTLLoadActionLoad ? VK_ATTACHMENT_LOAD_OP_LOAD
                                                           : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            i.storeOp = a.keep ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
            memcpy(&i.clearValue, a.clear, 16);
            if (a.resolveTexture.p) {
                i.resolveImageView = a.resolveTexture.p->target(0);
                i.resolveImageLayout = live(a.resolveTexture);
                i.resolveMode = !isDepth(a.texture.p->fmt) ? VK_RESOLVE_MODE_AVERAGE_BIT
                                : gpu.resolveMax           ? VK_RESOLVE_MODE_MAX_BIT
                                                           : VK_RESOLVE_MODE_SAMPLE_ZERO_BIT;
            }
            return i;
        };
        for (auto& a : rp.color)
            c.push_back(info(a));
        VkRenderingAttachmentInfo d = info(rp.depth);
        VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO};
        r.renderArea = {{0, 0}, {(uint32_t)w, (uint32_t)h}};
        r.layerCount = 1;
        r.colorAttachmentCount = (uint32_t)c.size();
        r.pColorAttachments = c.data();
        if (rp.depth.texture.p)
            r.pDepthAttachment = &d;
        vkCmdBeginRendering(cmd->c, &r);
        VkViewport v{0, (float)h, (float)w, -(float)h, 0, 1}; // clip space has y up, as on Metal
        vkCmdSetViewport(cmd->c, 0, 1, &v);
        vkCmdSetScissor(cmd->c, 0, 1, &r.renderArea);
        setDepth(false, false, VK_COMPARE_OP_ALWAYS);
    }
    void setDepth(bool test, bool write, VkCompareOp f) {
        vkCmdSetDepthTestEnable(cmd->c, test);
        vkCmdSetDepthWriteEnable(cmd->c, write);
        vkCmdSetDepthCompareOp(cmd->c, f);
    }
    void setDepthStencilState(const MTLDepthStencilState& d) { setDepth(true, d.write, (VkCompareOp)d.f); }
    void setDepthBias(float constant, float slope, float clamp) { vkCmdSetDepthBias(cmd->c, constant, clamp, slope); }
    void setRenderPipelineState(const MTLPipeline& p) {
        s->pipe = p;
        s->dirty = true;
        vkCmdBindPipeline(cmd->c, VK_PIPELINE_BIND_POINT_GRAPHICS, p.p);
    }
    void bytes(int slot, const void* d, size_t n) {
        s->buf[slot] = cmd->bytes(d, n);
        s->dirty = true;
    }
    void setVertexBytes(const void* d, size_t n, int i) { bytes(VB + i, d, n); }
    void setFragmentBytes(const void* d, size_t n, int i) { bytes(FB + i, d, n); }
    void setVertexBuffer(const MTLBuffer& b, size_t off, int i) { s->buffer(VB + i, b, off); }
    void setFragmentBuffer(const MTLBuffer& b, size_t off, int i) { s->buffer(FB + i, b, off); }
    void setVertexTexture(const MTLTexture& t, int i) { s->texture(VT + i, t); }
    void setFragmentTexture(const MTLTexture& t, int i) { s->texture(FT + i, t); }
    void setVertexTextures(std::initializer_list<MTLTexture> t) {
        int i = 0;
        for (auto& x : t)
            setVertexTexture(x, i++);
    }
    void setFragmentTextures(std::initializer_list<MTLTexture> t) {
        int i = 0;
        for (auto& x : t)
            setFragmentTexture(x, i++);
    }
    void ready(MTLPrimitiveType t) {
        if (topology != (int)t)
            vkCmdSetPrimitiveTopology(cmd->c, (VkPrimitiveTopology)(topology = t));
        s->flush(*cmd, VK_PIPELINE_BIND_POINT_GRAPHICS);
    }
    void drawPrimitives(MTLPrimitiveType t, size_t first, size_t n, size_t instances = 1, size_t firstInstance = 0) {
        ready(t);
        vkCmdDraw(cmd->c, (uint32_t)n, (uint32_t)instances, (uint32_t)first, (uint32_t)firstInstance);
    }
    void drawIndexedPrimitives(MTLPrimitiveType t, size_t n, MTLIndexType it, const MTLBuffer& ib, size_t off, size_t instances = 1,
                               int baseVertex = 0, size_t firstInstance = 0) {
        ready(t);
        vkCmdBindIndexBuffer(cmd->c, ib.p->b, off, (VkIndexType)it);
        vkCmdDrawIndexed(cmd->c, (uint32_t)n, (uint32_t)instances, 0, baseVertex, (uint32_t)firstInstance);
    }
    void endEncoding() {
        vkCmdEndRendering(cmd->c);
        eachTarget(false);
    }
};

struct MTLCommandBuffer;
struct Submitter { // one thread watches the fences, in order
    std::thread t;
    std::mutex m;
    std::condition_variable cv;
    std::deque<std::shared_ptr<CmdImpl>> flying;
    std::vector<std::shared_ptr<CmdImpl>> idle;
    bool quit = false;
    static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
    void watch() {
        for (;;) {
            std::shared_ptr<CmdImpl> c;
            {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [&] { return quit || !flying.empty(); });
                if (flying.empty())
                    return;
                c = flying.front();
                flying.pop_front();
            }
            VkResult r = c->failed ? VK_ERROR_DEVICE_LOST : vkWaitForFences(gpu.dev, 1, &c->fence, VK_TRUE, 20000000000ull);
            c->endTime = now();
            if (r != VK_SUCCESS) {
                c->failed = true;
                gpu.lost = true;
            } else {
                uint64_t q[2] = {};
                if (vkGetQueryPoolResults(gpu.dev, c->times, 0, 2, sizeof q, q, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
                    c->gpuTime = double(q[1] - q[0]) * gpu.tick * 1e-9;
            }
            for (auto& h : c->handlers)
                h(*c);
            c->handlers.clear();
            gpu.completed = c->serial;
            {
                std::lock_guard<std::mutex> l(c->m);
                c->done = true;
            }
            c->cv.notify_all();
            std::lock_guard<std::mutex> l(m);
            idle.push_back(c);
        }
    }
    void stop() {
        {
            std::lock_guard<std::mutex> l(m);
            quit = true;
        }
        cv.notify_all();
        if (t.joinable())
            t.join();
    }
};
static Submitter submitter;

struct MTLCommandBuffer {
    std::shared_ptr<CmdImpl> p;
    explicit operator bool() const { return p != nullptr; }
    MTLComputeCommandEncoder computeCommandEncoder() {
        fullBarrier(p->c);
        MTLComputeCommandEncoder e;
        e.cmd = p;
        return e;
    }
    MTLRenderCommandEncoder renderCommandEncoder(const MTLRenderPassDescriptor& d) {
        MTLRenderCommandEncoder r;
        r.cmd = p;
        r.rp = d;
        r.start();
        return r;
    }
    void generateMipmaps(const MTLTexture& t) {
        auto& i = *t.p;
        VkCommandBuffer c = p->c;
        const auto S = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, D = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        imageBarrier(c, i.i, i.fmt, i.rest, S, 0, 1);
        for (int l = 1; l < i.mips; l++) {
            imageBarrier(c, i.i, i.fmt, VK_IMAGE_LAYOUT_UNDEFINED, D, (uint32_t)l, 1);
            VkImageBlit b{};
            b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)l - 1, 0, (uint32_t)i.layers};
            b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, (uint32_t)l, 0, (uint32_t)i.layers};
            b.srcOffsets[1] = {std::max(1, i.w >> (l - 1)), std::max(1, i.h >> (l - 1)), 1};
            b.dstOffsets[1] = {std::max(1, i.w >> l), std::max(1, i.h >> l), 1};
            vkCmdBlitImage(c, i.i, S, i.i, D, 1, &b, VK_FILTER_LINEAR);
            imageBarrier(c, i.i, i.fmt, D, S, (uint32_t)l, 1);
        }
        imageBarrier(c, i.i, i.fmt, S, i.rest);
    }
    void copyToBuffer(const MTLTexture& t, const MTLBuffer& b) {
        const auto S = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        imageBarrier(p->c, t.p->i, t.p->fmt, t.p->rest, S, 0, 1);
        VkBufferImageCopy q{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {(uint32_t)t.width, (uint32_t)t.height, 1}};
        vkCmdCopyImageToBuffer(p->c, t.p->i, S, b.p->b, 1, &q);
        imageBarrier(p->c, t.p->i, t.p->fmt, S, t.p->rest, 0, 1);
        fullBarrier(p->c);
    }
    void copyTexture(const MTLTexture& a, const MTLTexture& b) { // same size
        const auto S = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, D = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        imageBarrier(p->c, a.p->i, a.p->fmt, a.p->rest, S, 0, 1);
        imageBarrier(p->c, b.p->i, b.p->fmt, VK_IMAGE_LAYOUT_UNDEFINED, D, 0, 1);
        VkImageBlit q{{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {a.width, a.height, 1}}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {b.width, b.height, 1}}};
        vkCmdBlitImage(p->c, a.p->i, S, b.p->i, D, 1, &q, VK_FILTER_NEAREST);
        imageBarrier(p->c, a.p->i, a.p->fmt, S, a.p->rest, 0, 1);
        imageBarrier(p->c, b.p->i, b.p->fmt, D, b.p->rest, 0, 1);
    }
    void addCompletedHandler(std::function<void(CmdImpl&)> f) { p->handlers.push_back(std::move(f)); }
    void commit() {
        CmdImpl& q = *p;
        q.committed = true;
        fullBarrier(q.c);
        vkCmdWriteTimestamp(q.c, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, q.times, 1);
        gpu.check(vkEndCommandBuffer(q.c), "vkEndCommandBuffer");
        std::lock_guard<std::recursive_mutex> g(gpu.lock);
        VkCommandBuffer run[2];
        uint32_t n = 0;
        if (gpu.setup) {
            fullBarrier(gpu.setup);
            gpu.check(vkEndCommandBuffer(gpu.setup), "vkEndCommandBuffer");
            run[n++] = gpu.setup;
            VkCommandPool old = gpu.setupPool;
            gpu.setup = nullptr;
            gpu.setupPool = nullptr;
            gpu.bury([=] { vkDestroyCommandPool(gpu.dev, old, nullptr); });
        }
        run[n++] = q.c;
        VkPipelineStageFlags at = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        s.waitSemaphoreCount = q.wait ? 1 : 0;
        s.pWaitSemaphores = &q.wait;
        s.pWaitDstStageMask = &at;
        s.commandBufferCount = n;
        s.pCommandBuffers = run;
        s.signalSemaphoreCount = q.signal ? 1 : 0;
        s.pSignalSemaphores = &q.signal;
        q.serial = ++gpu.submitted;
        if (!gpu.check(vkQueueSubmit(gpu.queue, 1, &s, q.fence), "vkQueueSubmit"))
            q.failed = true;
        gpu.sweep();
        std::lock_guard<std::mutex> l(submitter.m);
        if (!submitter.t.joinable())
            submitter.t = std::thread([] { submitter.watch(); });
        submitter.flying.push_back(p);
        submitter.cv.notify_all();
    }
    void waitUntilCompleted() {
        std::unique_lock<std::mutex> l(p->m);
        p->cv.wait(l, [&] { return p->done; });
    }
    bool failed() const { return p->failed; }
    double seconds() const { return p->gpuTime; }
};
struct MTLCommandQueue {
    MTLCommandBuffer commandBuffer() {
        MTLCommandBuffer r;
        {
            std::lock_guard<std::mutex> l(submitter.m);
            for (size_t i = 0; i < submitter.idle.size(); i++)
                if (submitter.idle[i].use_count() == 1) {
                    r.p = submitter.idle[i];
                    submitter.idle.erase(submitter.idle.begin() + (long)i);
                    break;
                }
        }
        if (!r.p) {
            r.p = std::make_shared<CmdImpl>();
            if (!r.p->make())
                return {};
        }
        r.p->begin();
        return r;
    }
};
static MTLCommandQueue mainQueue;
static bool readTexture(const MTLTexture& t, std::vector<uint8_t>& px) {
    MTLBuffer b = makeBuffer((size_t)t.width * t.height * 4, HOST);
    MTLCommandBuffer c = mainQueue.commandBuffer();
    if (!b || !c)
        return false;
    c.copyToBuffer(t, b);
    c.commit();
    c.waitUntilCompleted();
    px.resize((size_t)t.width * t.height * 4);
    memcpy(px.data(), b.contents, px.size());
    return !c.failed();
}

// ================================================================ the window's pictures
struct Swapchain {
    VkSurfaceKHR surface = nullptr;
    VkSwapchainKHR chain = nullptr;
    std::vector<MTLTexture> images;
    std::vector<VkSemaphore> ready; // one per picture: drawn, may be shown
    VkSemaphore free[4]{};          // one per frame in flight: handed back by the screen
    int turn = 0, w = 0, h = 0;
    uint32_t at = 0;
    bool stale = true, vsync = true;
    bool attach(HINSTANCE i, HWND win) {
        VkWin32SurfaceCreateInfoKHR c{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR, nullptr, 0, i, win};
        if (!gpu.check(vkCreateWin32SurfaceKHR(gpu.inst, &c, nullptr, &surface), "window surface"))
            return false;
        VkBool32 ok = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(gpu.phys, gpu.family, surface, &ok);
        if (!ok) {
            gpu.err = "The graphics card cannot draw to this window.";
            return false;
        }
        VkSemaphoreCreateInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        for (auto& f : free)
            vkCreateSemaphore(gpu.dev, &s, nullptr, &f);
        return true;
    }
    void drain() {
        std::lock_guard<std::recursive_mutex> g(gpu.lock);
        vkDeviceWaitIdle(gpu.dev);
    }
    void drop() {
        if (!chain)
            return;
        drain();
        images.clear();
        for (auto s : ready)
            vkDestroySemaphore(gpu.dev, s, nullptr);
        ready.clear();
        // Views of the old pictures have to go before the pictures do.
        std::lock_guard<std::recursive_mutex> g(gpu.lock);
        while (gpu.completed.load() < gpu.submitted)
            std::this_thread::yield();
        for (auto& d : gpu.dead)
            d.first = 0;
        gpu.sweep();
        vkDestroySwapchainKHR(gpu.dev, chain, nullptr);
        chain = nullptr;
    }
    bool build() { // false while the window has no size
        VkSurfaceCapabilitiesKHR c{};
        if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu.phys, surface, &c) < 0 || c.currentExtent.width < 16 || c.currentExtent.height < 16)
            return false;
        drop();
        uint32_t n = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.phys, surface, &n, nullptr);
        std::vector<VkPresentModeKHR> m(n);
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu.phys, surface, &n, m.data());
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        if (!vsync)
            for (auto want : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR})
                if (std::find(m.begin(), m.end(), want) != m.end()) {
                    mode = want;
                    break;
                }
        VkSwapchainCreateInfoKHR s{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        s.surface = surface;
        s.minImageCount = std::max(3u, c.minImageCount);
        if (c.maxImageCount)
            s.minImageCount = std::min(s.minImageCount, c.maxImageCount);
        s.imageFormat = VK_FORMAT_B8G8R8A8_UNORM;
        s.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
        s.imageExtent = c.currentExtent;
        s.imageArrayLayers = 1;
        s.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | (c.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT));
        s.preTransform = c.currentTransform;
        s.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        s.presentMode = mode;
        s.clipped = VK_TRUE;
        if (!gpu.check(vkCreateSwapchainKHR(gpu.dev, &s, nullptr, &chain), "swapchain"))
            return false;
        vkGetSwapchainImagesKHR(gpu.dev, chain, &n, nullptr);
        std::vector<VkImage> im(n);
        vkGetSwapchainImagesKHR(gpu.dev, chain, &n, im.data());
        w = (int)c.currentExtent.width;
        h = (int)c.currentExtent.height;
        for (auto i : im) {
            MTLTexture t;
            t.p = std::make_shared<TextureImpl>();
            t.p->i = i;
            t.p->window = true;
            t.p->fmt = VK_FORMAT_B8G8R8A8_UNORM;
            t.p->rest = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            t.p->w = t.width = w;
            t.p->h = t.height = h;
            images.push_back(t);
            VkSemaphoreCreateInfo q{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VkSemaphore a = nullptr;
            vkCreateSemaphore(gpu.dev, &q, nullptr, &a);
            ready.push_back(a);
        }
        stale = false;
        return true;
    }
    // The next picture to draw into, or none when the window is changing. The command buffer waits for the screen to let go of it.
    MTLTexture next(MTLCommandBuffer& cb) {
        if (stale && !build())
            return {};
        turn = (turn + 1) % 4;
        VkResult r = vkAcquireNextImageKHR(gpu.dev, chain, 1000000000ull, free[turn], nullptr, &at);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_ERROR_SURFACE_LOST_KHR) {
            stale = true;
            return {};
        }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR)
            return {};
        cb.p->wait = free[turn];
        cb.p->signal = ready[at];
        return images[at];
    }
    void present() {
        VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, nullptr, 1, &ready[at], 1, &chain, &at};
        std::lock_guard<std::recursive_mutex> g(gpu.lock);
        VkResult r = vkQueuePresentKHR(gpu.queue, &p);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR)
            stale = true;
        else if (r < 0)
            gpu.check(r, "vkQueuePresentKHR");
    }
};

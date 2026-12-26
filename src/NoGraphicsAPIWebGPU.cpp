#include <NoGraphicsAPI/NoGraphicsAPI.hpp>

#if defined(__EMSCRIPTEN__)
#include <emscripten.h>
#include <emscripten/html5.h>
#include <webgpu/webgpu.h>
#elif defined(__APPLE__)
#include <CoreGraphics/CGColorSpace.h>
#include <dawn/webgpu.h>
#include <objc/message.h>
#include <objc/runtime.h>
#else
#include <webgpu/webgpu.h>
#endif

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(NDEBUG)
#undef assert
#define assert(expression) ((void)sizeof(static_cast<bool>(expression)))
#endif

#if defined(__EMSCRIPTEN__)
static WGPUInstance g_adopted_instance = nullptr;
static WGPUAdapter g_adopted_adapter = nullptr;

extern "C" void nographicsapi_webgpu_adopt_probed_adapter(WGPUInstance inst, WGPUAdapter adapter) noexcept
{
    if (g_adopted_adapter != nullptr)
    {
        wgpuAdapterRelease(g_adopted_adapter);
    }
    if (g_adopted_instance != nullptr)
    {
        wgpuInstanceRelease(g_adopted_instance);
    }
    g_adopted_instance = inst;
    g_adopted_adapter = adapter;
}
#endif

namespace gpu
{
struct Device;
} // namespace gpu

struct NoGraphicsAPIWebGpuSwVisBuffer
{
    gpu::Device* device = nullptr;
    WGPUBuffer buffer = nullptr;
    WGPUBindGroup rw_bind_group = nullptr;
    WGPUBindGroup ro_bind_group = nullptr;
    uint64 byte_size = 0;
};

namespace gpu
{

namespace
{

thread_local ErrorCallback error_callback = nullptr;

void report_error(const char* operation, const char* message, bool fatal = false) noexcept
{
    if (error_callback)
    {
        char buffer[1024];
        snprintf(buffer, sizeof(buffer), "WebGPU %s: %s", operation, message ? message : "unknown error");
        error_callback(buffer, fatal);
    }
    else
    {
        fprintf(stderr, "NoGraphicsAPI WebGPU: %s: %s\n", operation, message ? message : "unknown error");
    }
}

void on_uncaptured_error(WGPUDevice const*, WGPUErrorType type, WGPUStringView message, void*, void*) noexcept
{
    (void)type;
    report_error("uncaptured_error", message.data ? message.data : "unknown error");
}

void on_device_lost(WGPUDevice const*, WGPUDeviceLostReason reason, WGPUStringView message, void*, void*) noexcept
{
    (void)reason;
    report_error("device_lost", message.data ? message.data : "device lost", true);
}

struct AdapterSync
{
    WGPUAdapter adapter = nullptr;
    bool done = false;
};

void on_request_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void* u1, void*) noexcept
{
    AdapterSync* sync = static_cast<AdapterSync*>(u1);
    if (status == WGPURequestAdapterStatus_Success)
    {
        sync->adapter = adapter;
    }
    else
    {
        report_error("request_adapter", message.data ? message.data : "adapter request failed");
    }
    sync->done = true;
}

struct DeviceSync
{
    WGPUDevice device = nullptr;
    bool done = false;
};

void on_request_device(WGPURequestDeviceStatus status, WGPUDevice dev, WGPUStringView message, void* u1, void*) noexcept
{
    DeviceSync* sync = static_cast<DeviceSync*>(u1);
    if (status == WGPURequestDeviceStatus_Success)
    {
        sync->device = dev;
    }
    else
    {
        report_error("request_device", message.data ? message.data : "device request failed");
    }
    sync->done = true;
}

void on_idle_work_done(WGPUQueueWorkDoneStatus, WGPUStringView, void*, void*) noexcept
{
}

WGPUTextureFormat to_wgpu_format(Format format) noexcept
{
    switch (format)
    {
    case Format::r8_unorm: return WGPUTextureFormat_R8Unorm;
    case Format::r8_uint: return WGPUTextureFormat_R8Uint;
    case Format::rg8_unorm: return WGPUTextureFormat_RG8Unorm;
    case Format::rg8_uint: return WGPUTextureFormat_RG8Uint;
    case Format::rgba8_unorm: return WGPUTextureFormat_RGBA8Unorm;
    case Format::rgba8_srgb: return WGPUTextureFormat_RGBA8UnormSrgb;
    case Format::rgba8_uint: return WGPUTextureFormat_RGBA8Uint;
    case Format::bgra8_unorm: return WGPUTextureFormat_BGRA8Unorm;
    case Format::bgra8_srgb: return WGPUTextureFormat_BGRA8UnormSrgb;
    case Format::r16_unorm: return WGPUTextureFormat_R16Unorm;
    case Format::r16_uint: return WGPUTextureFormat_R16Uint;
    case Format::r16_float: return WGPUTextureFormat_R16Float;
    case Format::rg16_unorm: return WGPUTextureFormat_RG16Unorm;
    case Format::rg16_uint: return WGPUTextureFormat_RG16Uint;
    case Format::rg16_float: return WGPUTextureFormat_RG16Float;
    case Format::rgba16_unorm: return WGPUTextureFormat_RGBA16Unorm;
    case Format::rgba16_uint: return WGPUTextureFormat_RGBA16Uint;
    case Format::rgba16_float: return WGPUTextureFormat_RGBA16Float;
    case Format::r32_uint: return WGPUTextureFormat_R32Uint;
    case Format::r32_float: return WGPUTextureFormat_R32Float;
    case Format::rg32_uint: return WGPUTextureFormat_RG32Uint;
    case Format::rg32_float: return WGPUTextureFormat_RG32Float;
    case Format::rgba32_uint: return WGPUTextureFormat_RGBA32Uint;
    case Format::rgba32_float: return WGPUTextureFormat_RGBA32Float;
    case Format::rgb10a2_unorm: return WGPUTextureFormat_RGB10A2Unorm;
    case Format::rg11b10_float: return WGPUTextureFormat_RG11B10Ufloat;
    case Format::d16_unorm: return WGPUTextureFormat_Depth16Unorm;
    case Format::d24_unorm_s8_uint: return WGPUTextureFormat_Depth24PlusStencil8;
    case Format::d32_float: return WGPUTextureFormat_Depth32Float;
    case Format::s8_uint: return WGPUTextureFormat_Stencil8;
    case Format::d32_float_s8_uint: return WGPUTextureFormat_Depth32FloatStencil8;
    case Format::eac_rg: return WGPUTextureFormat_EACRG11Unorm;
    case Format::astc_4x4_unorm: return WGPUTextureFormat_ASTC4x4Unorm;
    case Format::astc_4x4_srgb: return WGPUTextureFormat_ASTC4x4UnormSrgb;
    case Format::bc3_unorm: return WGPUTextureFormat_BC3RGBAUnorm;
    case Format::bc3_srgb: return WGPUTextureFormat_BC3RGBAUnormSrgb;
    case Format::bc5_rg: return WGPUTextureFormat_BC5RGUnorm;
    case Format::bc6h_ufloat: return WGPUTextureFormat_BC6HRGBUfloat;
    case Format::bc6h_sfloat: return WGPUTextureFormat_BC6HRGBFloat;
    case Format::bc7_unorm: return WGPUTextureFormat_BC7RGBAUnorm;
    case Format::bc7_srgb: return WGPUTextureFormat_BC7RGBAUnormSrgb;
    default: return WGPUTextureFormat_Undefined;
    }
}

WGPUCullMode to_wgpu_cull_mode(CullMode cull) noexcept
{
    switch (cull)
    {
    case CullMode::none: return WGPUCullMode_None;
    case CullMode::clockwise: return WGPUCullMode_Back;
    case CullMode::counter_clockwise: return WGPUCullMode_Front;
    }
    return WGPUCullMode_None;
}

WGPUBlendFactor to_wgpu_blend_factor(BlendFactor factor) noexcept
{
    switch (factor)
    {
    case BlendFactor::zero: return WGPUBlendFactor_Zero;
    case BlendFactor::one: return WGPUBlendFactor_One;
    case BlendFactor::source_color: return WGPUBlendFactor_Src;
    case BlendFactor::one_minus_source_color: return WGPUBlendFactor_OneMinusSrc;
    case BlendFactor::destination_color: return WGPUBlendFactor_Dst;
    case BlendFactor::one_minus_destination_color: return WGPUBlendFactor_OneMinusDst;
    case BlendFactor::source_alpha: return WGPUBlendFactor_SrcAlpha;
    case BlendFactor::one_minus_source_alpha: return WGPUBlendFactor_OneMinusSrcAlpha;
    case BlendFactor::destination_alpha: return WGPUBlendFactor_DstAlpha;
    case BlendFactor::one_minus_destination_alpha: return WGPUBlendFactor_OneMinusDstAlpha;
    case BlendFactor::source_alpha_saturate: return WGPUBlendFactor_SrcAlphaSaturated;
    }
    return WGPUBlendFactor_One;
}

WGPUBlendOperation to_wgpu_blend_op(BlendOp op) noexcept
{
    switch (op)
    {
    case BlendOp::add: return WGPUBlendOperation_Add;
    case BlendOp::subtract: return WGPUBlendOperation_Subtract;
    case BlendOp::reverse_subtract: return WGPUBlendOperation_ReverseSubtract;
    case BlendOp::minimum: return WGPUBlendOperation_Min;
    case BlendOp::maximum: return WGPUBlendOperation_Max;
    }
    return WGPUBlendOperation_Add;
}

WGPUAddressMode to_wgpu_address_mode(AddressMode mode) noexcept
{
    switch (mode)
    {
    case AddressMode::repeat: return WGPUAddressMode_Repeat;
    case AddressMode::mirrored_repeat: return WGPUAddressMode_MirrorRepeat;
    case AddressMode::clamp_to_edge: return WGPUAddressMode_ClampToEdge;
    }
    return WGPUAddressMode_ClampToEdge;
}

WGPUFilterMode to_wgpu_filter(Filter filter) noexcept
{
    switch (filter)
    {
    case Filter::nearest: return WGPUFilterMode_Nearest;
    case Filter::linear: return WGPUFilterMode_Linear;
    }
    return WGPUFilterMode_Nearest;
}

WGPUMipmapFilterMode to_wgpu_mip_filter(Filter filter) noexcept
{
    switch (filter)
    {
    case Filter::nearest: return WGPUMipmapFilterMode_Nearest;
    case Filter::linear: return WGPUMipmapFilterMode_Linear;
    }
    return WGPUMipmapFilterMode_Nearest;
}

WGPUCompareFunction to_wgpu_compare(CompareOp op) noexcept
{
    switch (op)
    {
    case CompareOp::never: return WGPUCompareFunction_Never;
    case CompareOp::less: return WGPUCompareFunction_Less;
    case CompareOp::equal: return WGPUCompareFunction_Equal;
    case CompareOp::less_equal: return WGPUCompareFunction_LessEqual;
    case CompareOp::greater: return WGPUCompareFunction_Greater;
    case CompareOp::not_equal: return WGPUCompareFunction_NotEqual;
    case CompareOp::greater_equal: return WGPUCompareFunction_GreaterEqual;
    case CompareOp::always: return WGPUCompareFunction_Always;
    }
    return WGPUCompareFunction_Undefined;
}

WGPUStencilOperation to_wgpu_stencil_op(StencilOp op) noexcept
{
    switch (op)
    {
    case StencilOp::keep: return WGPUStencilOperation_Keep;
    case StencilOp::zero: return WGPUStencilOperation_Zero;
    case StencilOp::replace: return WGPUStencilOperation_Replace;
    case StencilOp::increment_clamp: return WGPUStencilOperation_IncrementClamp;
    case StencilOp::decrement_clamp: return WGPUStencilOperation_DecrementClamp;
    case StencilOp::invert: return WGPUStencilOperation_Invert;
    case StencilOp::increment_wrap: return WGPUStencilOperation_IncrementWrap;
    case StencilOp::decrement_wrap: return WGPUStencilOperation_DecrementWrap;
    }
    return WGPUStencilOperation_Keep;
}

enum class QueueKind : uint8 { general, compute, copy };

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static inline uintptr get_current_thread_id() noexcept
{
    return static_cast<uintptr>(GetCurrentThreadId());
}
#elif defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
#include <sched.h>
static inline uintptr get_current_thread_id() noexcept
{
    return 1;
}
#else
#include <pthread.h>
#include <sched.h>
static inline uintptr get_current_thread_id() noexcept
{
    return (uintptr)pthread_self();
}
#endif

// Backend-specific exception documented per AGENTS.md:
// Dawn Native WGPUQueue and WGPUBuffer are externally synchronized objects; concurrent
// wgpuQueueWriteBuffer and wgpuQueueSubmit on the shared primary_queue trigger
// Dawn's kConcurrentUseError ("Concurrent buffer operations are not allowed") and Metal command
// encoder assertion failures. We serialize native queue submissions and shared heap bookkeeping
// using lightweight re-entrant atomic spinlocks.
struct AtomicSpinLock
{
    uintptr owner = 0;
    uint32 recursion_count = 0;

    void lock() noexcept
    {
        const uintptr self = get_current_thread_id();
        if (__atomic_load_n(&owner, __ATOMIC_RELAXED) == self)
        {
            recursion_count++;
            return;
        }

        uintptr expected = 0;
        uint32 spin_count = 0;
        while (!__atomic_compare_exchange_n(&owner, &expected, self, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
        {
            expected = 0;
            if (++spin_count < 64)
            {
#if defined(__x86_64__) || defined(_M_X64)
                __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(_M_ARM64)
                asm volatile("yield");
#endif
            }
            else
            {
#if defined(_WIN32)
                SwitchToThread();
#elif !defined(__EMSCRIPTEN__)
                sched_yield();
#endif
                spin_count = 0;
            }
        }
        recursion_count = 1;
    }

    void unlock() noexcept
    {
        assert(owner == get_current_thread_id());
        if (--recursion_count == 0)
        {
            __atomic_store_n(&owner, uintptr{0}, __ATOMIC_RELEASE);
        }
    }

    bool is_locked_by_current_thread() const noexcept
    {
        return __atomic_load_n(&owner, __ATOMIC_RELAXED) == get_current_thread_id();
    }
};

} // namespace

struct TimelineSemaphore;

struct PendingPoint
{
    uint64 value = 0;
    WGPUFuture future = {};
};

struct TimelineSemaphore
{
    Device* device = nullptr;
    uint64 completed_value = 0;
    uint64 last_submitted_value = 0;
    static constexpr uint32 max_pending = 64;
    PendingPoint pending[max_pending] = {};
    uint32 pending_head = 0;
    uint32 pending_tail = 0;
};

static void advance_timeline_value(uint64* target, uint64 value) noexcept
{
    uint64 cur = __atomic_load_n(target, __ATOMIC_RELAXED);
    while (value > cur && !__atomic_compare_exchange_n(target, &cur, value, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED))
    {
    }
}

void on_timeline_work_done(WGPUQueueWorkDoneStatus status, WGPUStringView, void* u1, void* u2) noexcept
{
    if (status != WGPUQueueWorkDoneStatus_Success || !u1) return;
    TimelineSemaphore* s = static_cast<TimelineSemaphore*>(u1);
    advance_timeline_value(&s->completed_value, static_cast<uint64>(reinterpret_cast<uintptr>(u2)));
}

struct Queue
{
    Device* device = nullptr;
    WGPUQueue queue = nullptr;
    uint32 queue_index = 0;
    QueueKind kind = QueueKind::general;
};

struct RenderView
{
    WGPUTextureView view = nullptr;
    WGPUTexture texture = nullptr;
    Format format = Format::undefined;
    uint32 mip = 0;
    uint32 slice = 0;
};

struct Texture
{
    Device* device = nullptr;
    WGPUTexture texture = nullptr;
    TextureDesc desc = {};
};

struct Swapchain
{
    WGPUSurface surface = nullptr;
    WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
    uint32 width = 0;
    uint32 height = 0;
    WGPUSurfaceTexture current_texture = {};
    WGPUTextureView current_view = nullptr;
    RenderView render_view = {};
    bool configured = false;
    bool acquired = false;
};

struct StorageTextureList
{
    static constexpr uint32 inline_capacity = 16;
    WGPUTexture inline_textures[inline_capacity] = {};
    WGPUTexture* overflow_textures = nullptr;
    uint32 overflow_capacity = 0;
    uint32 count = 0;
};

static bool storage_texture_list_contains(const StorageTextureList& list, WGPUTexture tex) noexcept
{
    const WGPUTexture* textures = list.overflow_textures ? list.overflow_textures : list.inline_textures;
    for (uint32 i = 0; i < list.count; ++i)
    {
        if (textures[i] == tex) return true;
    }
    return false;
}

static void storage_texture_list_add_unique(StorageTextureList* list, WGPUTexture tex) noexcept
{
    if (!list || !tex || storage_texture_list_contains(*list, tex)) return;
    if (!list->overflow_textures && list->count < StorageTextureList::inline_capacity)
    {
        wgpuTextureAddRef(tex);
        list->inline_textures[list->count++] = tex;
        return;
    }
    if (!list->overflow_textures)
    {
        const uint32 new_cap = StorageTextureList::inline_capacity * 2u;
        WGPUTexture* buf = static_cast<WGPUTexture*>(malloc(new_cap * sizeof(WGPUTexture)));
        memcpy(buf, list->inline_textures, list->count * sizeof(WGPUTexture));
        list->overflow_textures = buf;
        list->overflow_capacity = new_cap;
    }
    else if (list->count == list->overflow_capacity)
    {
        const uint32 new_cap = list->overflow_capacity * 2u;
        WGPUTexture* buf = static_cast<WGPUTexture*>(malloc(new_cap * sizeof(WGPUTexture)));
        memcpy(buf, list->overflow_textures, list->count * sizeof(WGPUTexture));
        free(list->overflow_textures);
        list->overflow_textures = buf;
        list->overflow_capacity = new_cap;
    }
    wgpuTextureAddRef(tex);
    list->overflow_textures[list->count++] = tex;
}

static void storage_texture_list_clear(StorageTextureList* list, bool free_overflow) noexcept
{
    if (!list) return;
    WGPUTexture* textures = list->overflow_textures ? list->overflow_textures : list->inline_textures;
    for (uint32 i = 0; i < list->count; ++i)
    {
        if (textures[i]) wgpuTextureRelease(textures[i]);
    }
    list->count = 0;
    if (free_overflow && list->overflow_textures)
    {
        free(list->overflow_textures);
        list->overflow_textures = nullptr;
        list->overflow_capacity = 0;
    }
}

static void storage_texture_list_copy_from(StorageTextureList* dst, const StorageTextureList& src) noexcept
{
    if (!dst) return;
    storage_texture_list_clear(dst, false);
    if (src.count == 0) return;
    const WGPUTexture* src_textures = src.overflow_textures ? src.overflow_textures : src.inline_textures;
    if (!dst->overflow_textures && src.count <= StorageTextureList::inline_capacity)
    {
        for (uint32 i = 0; i < src.count; ++i)
        {
            wgpuTextureAddRef(src_textures[i]);
            dst->inline_textures[i] = src_textures[i];
        }
        dst->count = src.count;
        return;
    }
    if (dst->overflow_capacity < src.count)
    {
        uint32 new_cap = StorageTextureList::inline_capacity * 2u;
        while (new_cap < src.count) new_cap *= 2u;
        if (dst->overflow_textures) free(dst->overflow_textures);
        dst->overflow_textures = static_cast<WGPUTexture*>(malloc(new_cap * sizeof(WGPUTexture)));
        dst->overflow_capacity = new_cap;
    }
    for (uint32 i = 0; i < src.count; ++i)
    {
        wgpuTextureAddRef(src_textures[i]);
        dst->overflow_textures[i] = src_textures[i];
    }
    dst->count = src.count;
}

struct StorageBufferList
{
    static constexpr uint32 inline_capacity = 16;
    WGPUBuffer inline_buffers[inline_capacity] = {};
    WGPUBuffer* overflow_buffers = nullptr;
    uint32 overflow_capacity = 0;
    uint32 count = 0;
};

static bool storage_buffer_list_contains(const StorageBufferList& list, WGPUBuffer buf) noexcept
{
    const WGPUBuffer* buffers = list.overflow_buffers ? list.overflow_buffers : list.inline_buffers;
    for (uint32 i = 0; i < list.count; ++i)
    {
        if (buffers[i] == buf) return true;
    }
    return false;
}

static void storage_buffer_list_add_unique(StorageBufferList* list, WGPUBuffer buf) noexcept
{
    if (!list || !buf || storage_buffer_list_contains(*list, buf)) return;
    if (!list->overflow_buffers && list->count < StorageBufferList::inline_capacity)
    {
        wgpuBufferAddRef(buf);
        list->inline_buffers[list->count++] = buf;
        return;
    }
    if (!list->overflow_buffers)
    {
        const uint32 new_cap = StorageBufferList::inline_capacity * 2u;
        WGPUBuffer* dst = static_cast<WGPUBuffer*>(malloc(new_cap * sizeof(WGPUBuffer)));
        memcpy(dst, list->inline_buffers, list->count * sizeof(WGPUBuffer));
        list->overflow_buffers = dst;
        list->overflow_capacity = new_cap;
    }
    else if (list->count == list->overflow_capacity)
    {
        const uint32 new_cap = list->overflow_capacity * 2u;
        WGPUBuffer* dst = static_cast<WGPUBuffer*>(malloc(new_cap * sizeof(WGPUBuffer)));
        memcpy(dst, list->overflow_buffers, list->count * sizeof(WGPUBuffer));
        free(list->overflow_buffers);
        list->overflow_buffers = dst;
        list->overflow_capacity = new_cap;
    }
    wgpuBufferAddRef(buf);
    list->overflow_buffers[list->count++] = buf;
}

static void storage_buffer_list_clear(StorageBufferList* list, bool free_overflow) noexcept
{
    if (!list) return;
    WGPUBuffer* buffers = list->overflow_buffers ? list->overflow_buffers : list->inline_buffers;
    for (uint32 i = 0; i < list->count; ++i)
    {
        if (buffers[i]) wgpuBufferRelease(buffers[i]);
    }
    list->count = 0;
    if (free_overflow && list->overflow_buffers)
    {
        free(list->overflow_buffers);
        list->overflow_buffers = nullptr;
        list->overflow_capacity = 0;
    }
}

struct DepthStencilKey
{
    uint8 depth_write = 0;
    uint8 depth_compare = static_cast<uint8>(CompareOp::always);
    uint8 stencil_test = 0;
    uint8 stencil_read_mask = 0;
    uint8 stencil_write_mask = 0;
    uint8 front_compare = static_cast<uint8>(CompareOp::always);
    uint8 front_fail = static_cast<uint8>(StencilOp::keep);
    uint8 front_depth_fail = static_cast<uint8>(StencilOp::keep);
    uint8 front_pass = static_cast<uint8>(StencilOp::keep);
    uint8 back_compare = static_cast<uint8>(CompareOp::always);
    uint8 back_fail = static_cast<uint8>(StencilOp::keep);
    uint8 back_depth_fail = static_cast<uint8>(StencilOp::keep);
    uint8 back_pass = static_cast<uint8>(StencilOp::keep);

    bool operator==(const DepthStencilKey&) const noexcept = default;
};
static_assert(sizeof(DepthStencilKey) == 13);

struct DepthStencilVariant
{
    DepthStencilKey key = {};
    WGPURenderPipeline pipeline = nullptr;
};

struct PSO
{
    Device* device = nullptr;
    WGPURenderPipeline render = nullptr;
    WGPUComputePipeline compute = nullptr;
    WGPUShaderModule vs_module = nullptr;
    WGPUShaderModule fs_module = nullptr;
    WGPUPipelineLayout pipeline_layout = nullptr;
    char vs_entry[128] = {};
    char fs_entry[128] = {};
    ColorTargetDesc color_targets[8] = {};
    uint32 color_target_count = 0;
    Format ds_format = Format::undefined;
    RasterizationState rasterization = {};
    bool is_compute = false;
    bool uses_resource_table = true;
    bool uses_storage_textures = false;
    bool uses_rw_storage_buffers = false;
    bool uses_group0_storage = false;
    bool uses_group0_storage_rw = false;

    static constexpr uint32 max_depth_stencil_variants = 32;
    mutable DepthStencilVariant ds_variants[max_depth_stencil_variants] = {};
    mutable uint32 ds_variant_count = 0;
    mutable AtomicSpinLock ds_variant_lock = {};
};

struct TextureDescriptorEntry
{
    WGPUTextureView view = nullptr;
    const Texture* texture = nullptr;
    TextureDescriptorType type = TextureDescriptorType::sampled;
    TextureDescriptorDesc desc = {};
};

struct TextureDescriptorHeap
{
    Device* device = nullptr;
    uint32 capacity = 0;
    TextureDescriptorEntry* entries = nullptr;
    uint64 generation = 1;
    TextureDescriptorHeap* next_heap = nullptr;
    TextureDescriptorHeap* prev_heap = nullptr;
};

struct SamplerDescriptorEntry
{
    WGPUSampler sampler = nullptr;
    SamplerDesc desc = {};
};

struct SamplerDescriptorHeap
{
    Device* device = nullptr;
    uint32 capacity = 0;
    SamplerDescriptorEntry* entries = nullptr;
    uint64 generation = 1;
};

struct ResourceTableCacheEntry
{
    const TextureDescriptorHeap* texture_heap = nullptr;
    const SamplerDescriptorHeap* sampler_heap = nullptr;
    uint64 texture_generation = 0;
    uint64 sampler_generation = 0;
    uint64 last_use_tick = 0;
    WGPUResourceTable table = nullptr;
    StorageTextureList storage_textures = {};
};

struct TextureHeapOwner
{
    Device* device = nullptr;
};

struct GpuHeapOwner;

struct ReadbackRange
{
    GpuHeapOwner* heap = nullptr;
    uint64 offset = 0;
    uint64 size = 0;
};

struct GpuHeapOwner
{
    Device* device = nullptr;
    WGPUBuffer buffer = nullptr;
    uint64 byte_count = 0;
    uint64 aligned_size = 0;
    MemoryType memory = MemoryType::cpu_visible;
    byte* cpu_shadow = nullptr;
    byte* synced_snapshot = nullptr;
    void* raw_allocation = nullptr;
    void* raw_snapshot = nullptr;
    uint64 base_address = 0;
    uint32 heap_id = 0;
    uint32 table_slot = 0;
#if defined(__wasm32__)
    uint32 first_page = 0;
    uint32 page_count = 0;
#endif
    GpuHeapOwner* next = nullptr;
    GpuHeapOwner* prev = nullptr;
    GpuHeapOwner* readback_next = nullptr;
    GpuHeapOwner* readback_prev = nullptr;
    TimelineSemaphore* last_writer_semaphore = nullptr;
    uint64 last_writer_value = 0;
    bool pending_readback_sync = false;
    ReadbackRange* pending_ranges = nullptr;
    uint32 pending_range_count = 0;
    uint32 pending_range_capacity = 0;
};

struct CommandBuffer
{
    Device* device = nullptr;
    CommandPool* pool = nullptr;
    CommandBuffer* next = nullptr;
    WGPUCommandEncoder encoder = nullptr;
    WGPURenderPassEncoder render_pass = nullptr;
    WGPUComputePassEncoder compute_pass = nullptr;
    WGPUCommandBuffer recorded = nullptr;
    const PSO* current_pso = nullptr;
    const PSO* bound_render_pso = nullptr;
    WGPURenderPipeline bound_render_pipeline = nullptr;
    bool render_immediates_bound = false;
    uint32 bound_render_immediates[2] = {};
    WGPUBuffer bound_index_buffer = nullptr;
    WGPUIndexFormat bound_index_format = WGPUIndexFormat_Undefined;
    uint64 bound_index_offset = 0;
    uint64 bound_index_size = 0;
    DepthStencilState depth_stencil_state = {};
    bool depth_stencil_dirty = true;
    TextureDescriptorHeap* active_texture_heap = nullptr;
    SamplerDescriptorHeap* active_sampler_heap = nullptr;
    static constexpr uint32 max_referenced_heaps = 16;
    GpuHeapOwner* referenced_heaps[max_referenced_heaps] = {};
    uint32 referenced_heap_count = 0;
    bool recording = false;
    bool ended = false;
    bool submitted = false;
    bool acquired = false;
    bool pass_resource_table_bound = false;
    bool pass_has_dispatched = false;
    bool encoder_has_shader_writes = false;
    bool compute_pass_has_rw = false;
    bool compute_pass_has_rw_buffers = false;
    bool compute_pass_is_concurrent = false;
    bool compute_pass_barrier_pending = false;
    const TextureDescriptorHeap* pass_rt_tex_heap = nullptr;
    const SamplerDescriptorHeap* pass_rt_samp_heap = nullptr;
    uint64 pass_rt_tex_gen = 0;
    uint64 pass_rt_samp_gen = 0;
    uint64 pass_rt_heap_gen = 0;
    WGPUResourceTable compute_rt_rw_table = nullptr;
    uint64 compute_rt_rw_tex_gen = 0;
    uint64 compute_rt_rw_heap_gen = 0;
    StorageTextureList compute_rt_rw_textures = {};
    StorageBufferList compute_rt_rw_buffers = {};
    NoGraphicsAPIWebGpuSwVisBuffer* active_sw_vis_buffer = nullptr;
    WGPUBindGroup pass_sw_vis_bg = nullptr;
    bool pass_sw_vis_bound = false;
    bool pass_sw_vis_is_rw = false;
    bool indirect_dispatch_cache_valid = false;
    WGPUBuffer indirect_dispatch_src_buffer = nullptr;
    uint64 indirect_dispatch_src_offset = 0;
    uint64 indirect_dispatch_dst_offset = 0;
    uint64 indirect_dispatch_copy_size = 0;

    struct TimestampRecord
    {
        uint64* destination = nullptr;
        uint64 recorded_time = 0;
        uint32 query_index = 0xFFFFFFFFu;
    };
    TimestampRecord* timestamp_records = nullptr;
    uint32 timestamp_capacity = 0;
    uint32 timestamp_count = 0;
    WGPUQuerySet timestamp_query_set = nullptr;
    WGPUBuffer timestamp_resolve_buffer = nullptr;
    WGPUBuffer timestamp_readback_buffer = nullptr;
    const uint64* timestamp_readback_mapped = nullptr;
    uint32 timestamp_query_capacity = 0;
    uint32 hw_timestamp_count = 0;
    uint32 pending_begin_ts_record = 0xFFFFFFFFu;
    uint32 last_pass_end_ts_query = 0xFFFFFFFFu;
    uint32 prev_end_ts_query = 0xFFFFFFFFu;

    ReadbackRange* readback_ranges = nullptr;
    uint32 readback_range_count = 0;
    uint32 readback_range_capacity = 0;
};

struct CommandPool
{
    Device* device = nullptr;
    uint32 queue_index = 0;
    CommandBuffer* first = nullptr;
    CommandBuffer* last = nullptr;
    CommandBuffer* next_buffer = nullptr;
    WGPUBuffer scratch_buffer = nullptr;
    uint64 scratch_capacity = 0;
    bool timestamps = false;
};

struct DeferredSubmit
{
    CommandBuffer* commands_storage[64] = {};
    uint32 command_count = 0;
    TimelinePoint waits_storage[8] = {};
    uint32 wait_count = 0;
    TimelinePoint completion = {};
    uint32 queue_index = 0;
    bool active = false;
};

struct ShaderModuleCacheEntry
{
    uint64 hash_lo = 0;
    uint64 hash_hi = 0;
    size_t size = 0;
    uint64 last_used_tick = 0;
    WGPUShaderModule module = nullptr;
    bool uses_resource_table = false;
    bool uses_storage_textures = false;
    bool uses_rw_storage_buffers = false;
    bool uses_group0_storage = false;
    bool uses_group0_storage_rw = false;
};

struct Device
{
    WGPUInstance instance = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    Queue* queues = nullptr;
    Swapchain swapchain = {};
    CommandBuffer* acquired = nullptr;
    DeviceCaps caps = {};
    char device_name[128] = {};
    void* native_window = nullptr;
    Format swapchain_format = Format::bgra8_srgb;
    ColorSpace swapchain_color_space = ColorSpace::srgb;
    bool swapchain_vsync = true;
    WGPUResourceTable resource_table = nullptr;
    static constexpr uint32 resource_table_size = 65536u;
    static constexpr uint32 sampler_slot_base = 32768u;
    static constexpr uint32 buffer_heap_slot_base = 65280u;
    static constexpr uint32 resource_table_cache_size = 32;
    ResourceTableCacheEntry resource_table_cache[resource_table_cache_size] = {};
    uint64 resource_table_tick = 0;
    static constexpr uint32 shader_module_cache_size = 128;
    ShaderModuleCacheEntry shader_module_cache[shader_module_cache_size] = {};
    uint64 shader_module_tick = 0;
    TextureDescriptorHeap* texture_heaps = nullptr;
    WGPUPipelineLayout default_pipeline_layout = nullptr;
    WGPUPipelineLayout default_pipeline_layout_no_rt = nullptr;
    WGPUBindGroupLayout sw_vis_rw_bgl = nullptr;
    WGPUBindGroupLayout sw_vis_ro_bgl = nullptr;
    WGPUPipelineLayout sw_vis_rw_pipeline_layout = nullptr;
    WGPUPipelineLayout sw_vis_ro_pipeline_layout = nullptr;
    WGPUPipelineLayout sw_vis_rw_pipeline_layout_no_rt = nullptr;
    WGPUPipelineLayout sw_vis_ro_pipeline_layout_no_rt = nullptr;

    AtomicSpinLock submit_lock = {};
    AtomicSpinLock heap_lock = {};
    AtomicSpinLock table_lock = {};
    AtomicSpinLock shader_cache_lock = {};

    static constexpr uint32 max_deferred_submits = 8;
    DeferredSubmit deferred_submits[max_deferred_submits] = {};
    uint32 deferred_submit_count = 0;

    static constexpr uint32 indirect_dispatch_buffer_capacity = 256 * 1024;
    static constexpr uint32 indirect_dispatch_slot_size = 256;
    static constexpr uint32 indirect_dispatch_slot_count = indirect_dispatch_buffer_capacity / indirect_dispatch_slot_size;
    WGPUBuffer indirect_dispatch_buffer = nullptr;
    uint32 indirect_dispatch_cursor = 0;

    static constexpr uint32 max_heaps = 256u;
#if defined(__wasm32__)
    static constexpr uint32 root_immediate_size = 4u;
    static constexpr uint32 page_table_slot = buffer_heap_slot_base;
    static constexpr uint32 wasm32_page_shift = 20u;
    static constexpr uint32 wasm32_page_size = 1u << wasm32_page_shift;
    static constexpr uint32 wasm32_page_count = 4096u;
    static constexpr uint64 max_heap_bytes = static_cast<uint64>(wasm32_page_count - 1u) * wasm32_page_size;
    uint8 page_owner_heap_id[wasm32_page_count] = {};
    uint32 page_table_shadow[wasm32_page_count * 2u] = {};
    WGPUBuffer page_table_buffer = nullptr;
#else
    static constexpr uint32 root_immediate_size = 8u;
#endif
    uint64 max_buffer_size = 0;
    uint64 max_storage_buffer_binding_size = 0;
    GpuHeapOwner* heap_table[max_heaps] = {};
    GpuHeapOwner* cpu_visible_heaps = nullptr;
    GpuHeapOwner* readback_heaps = nullptr;
    uint32 gpu_only_heap_count = 0;
    uint64 heap_generation = 1;
    uint64 max_frames = 0;
    uint64 presented_frames = 0;
    uint32 next_heap_id = 1;
    uint32 timestamp_query_count = 256;
    bool has_heterogeneous_resource_table = false;
    bool has_concurrent_execution = false;
    bool has_persistent_map = false;
    bool has_rg11b10_renderable = false;
    bool has_texture_formats_tier1 = false;
    bool has_texture_compression_etc2 = false;
    bool has_shader_f16 = false;
    bool has_subgroups = false;
    bool has_timestamp_query = false;
    bool has_bgra8_unorm_storage = false;
    bool has_float32_filterable = false;
    bool has_atomic_vec2u_min_max = false;
    uint32 subgroup_min_size = 0;
    uint32 subgroup_max_size = 0;
};

struct ResolvedResourceTable
{
    WGPUResourceTable table = nullptr;
    uint64 texture_generation = 0;
    uint64 sampler_generation = 0;
};

static void release_resource_table_cache_entry(ResourceTableCacheEntry* entry, bool destroy_table) noexcept
{
    if (!entry) return;
    if (entry->table)
    {
        if (destroy_table) wgpuResourceTableDestroy(entry->table);
        wgpuResourceTableRelease(entry->table);
    }
    storage_texture_list_clear(&entry->storage_textures, true);
    *entry = {};
}

static void release_command_buffer_rw_state(CommandBuffer* commands, bool free_overflow) noexcept
{
    if (!commands) return;
    if (commands->compute_rt_rw_table)
    {
        wgpuResourceTableRelease(commands->compute_rt_rw_table);
        commands->compute_rt_rw_table = nullptr;
    }
    commands->compute_rt_rw_tex_gen = 0;
    commands->compute_rt_rw_heap_gen = 0;
    storage_texture_list_clear(&commands->compute_rt_rw_textures, free_overflow);
    storage_buffer_list_clear(&commands->compute_rt_rw_buffers, free_overflow);
}

static void populate_resource_table_buffer_heaps_locked(Device* device, WGPUResourceTable table) noexcept
{
    if (!device || !table || !device->has_heterogeneous_resource_table) return;
#if defined(__wasm32__)
    if (device->page_table_buffer)
    {
        const WGPUBindingResource pt_resource = {
            .nextInChain = nullptr,
            .buffer = device->page_table_buffer,
            .offset = 0,
            .size = sizeof(device->page_table_shadow),
            .sampler = nullptr,
            .textureView = nullptr,
        };
        wgpuResourceTableUpdate(table, Device::page_table_slot, &pt_resource);
        wgpuResourceTableSetBufferUsage(table, device->page_table_buffer, WGPUResourceTableUsage_ReadOnly);
    }
#endif
    for (uint32 i = 1; i < Device::max_heaps; ++i)
    {
        GpuHeapOwner* h = device->heap_table[i];
        if (!h || !h->buffer || h->memory == MemoryType::readback) continue;
        const WGPUBindingResource resource = {
            .nextInChain = nullptr,
            .buffer = h->buffer,
            .offset = 0,
            .size = h->aligned_size,
            .sampler = nullptr,
            .textureView = nullptr,
        };
        wgpuResourceTableUpdate(table, h->table_slot, &resource);
    }
}

static ResolvedResourceTable resolve_resource_table(Device* device, const TextureDescriptorHeap* tex_heap,
                                                    const SamplerDescriptorHeap* samp_heap,
                                                    StorageTextureList* out_storage_textures) noexcept
{
    if (!device)
    {
        if (out_storage_textures) storage_texture_list_clear(out_storage_textures, false);
        return {};
    }
    if (!tex_heap && !samp_heap)
    {
        if (out_storage_textures) storage_texture_list_clear(out_storage_textures, false);
        if (device->resource_table) wgpuResourceTableAddRef(device->resource_table);
        return { .table = device->resource_table, .texture_generation = 0, .sampler_generation = 0 };
    }

    device->table_lock.lock();

    uint64 tex_gen = tex_heap ? __atomic_load_n(&tex_heap->generation, __ATOMIC_ACQUIRE) : 0;
    uint64 samp_gen = samp_heap ? __atomic_load_n(&samp_heap->generation, __ATOMIC_ACQUIRE) : 0;

    for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
    {
        ResourceTableCacheEntry& entry = device->resource_table_cache[i];
        if (entry.table && entry.texture_heap == tex_heap && entry.sampler_heap == samp_heap &&
            entry.texture_generation == tex_gen && entry.sampler_generation == samp_gen)
        {
            entry.last_use_tick = ++device->resource_table_tick;
            const WGPUResourceTable hit = entry.table;
            wgpuResourceTableAddRef(hit);
            if (out_storage_textures)
            {
                storage_texture_list_copy_from(out_storage_textures, entry.storage_textures);
            }
            device->table_lock.unlock();
            return { .table = hit, .texture_generation = tex_gen, .sampler_generation = samp_gen };
        }
    }

    device->table_lock.unlock();

    // Cache miss: acquire locks in strict heap_lock -> table_lock order to snapshot active storage heaps consistently.
    device->heap_lock.lock();
    device->table_lock.lock();

    tex_gen = tex_heap ? __atomic_load_n(&tex_heap->generation, __ATOMIC_ACQUIRE) : 0;
    samp_gen = samp_heap ? __atomic_load_n(&samp_heap->generation, __ATOMIC_ACQUIRE) : 0;

    int32 stale_same_pair = -1;
    int32 free_slot = -1;
    uint32 lru_slot = 0;
    uint64 lru_tick = UINT64_MAX;

    for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
    {
        ResourceTableCacheEntry& entry = device->resource_table_cache[i];
        if (entry.table)
        {
            if (entry.texture_heap == tex_heap && entry.sampler_heap == samp_heap)
            {
                if (entry.texture_generation == tex_gen && entry.sampler_generation == samp_gen)
                {
                    entry.last_use_tick = ++device->resource_table_tick;
                    const WGPUResourceTable hit = entry.table;
                    wgpuResourceTableAddRef(hit);
                    if (out_storage_textures)
                    {
                        storage_texture_list_copy_from(out_storage_textures, entry.storage_textures);
                    }
                    device->table_lock.unlock();
                    device->heap_lock.unlock();
                    return { .table = hit, .texture_generation = tex_gen, .sampler_generation = samp_gen };
                }
                stale_same_pair = static_cast<int32>(i);
            }
            if (entry.last_use_tick < lru_tick)
            {
                lru_tick = entry.last_use_tick;
                lru_slot = i;
            }
        }
        else if (free_slot < 0)
        {
            free_slot = static_cast<int32>(i);
        }
    }

    const WGPUResourceTableDescriptor table_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Bindless Heap Resource Table", .length = WGPU_STRLEN },
        .size = 65536,
    };
    const WGPUResourceTable new_table = wgpuDeviceCreateResourceTable(device->device, &table_desc);
    if (!new_table)
    {
        const WGPUResourceTable fallback = device->resource_table;
        if (fallback) wgpuResourceTableAddRef(fallback);
        if (out_storage_textures) storage_texture_list_clear(out_storage_textures, false);
        device->table_lock.unlock();
        device->heap_lock.unlock();
        return { .table = fallback, .texture_generation = 0, .sampler_generation = 0 };
    }

    StorageTextureList new_storage_textures = {};
    if (tex_heap && tex_heap->entries)
    {
        for (uint32 index = 0; index < tex_heap->capacity; ++index)
        {
            const TextureDescriptorEntry& te = tex_heap->entries[index];
            if (!te.view) continue;
            const bool is_storage = (te.type == TextureDescriptorType::storage);
            if (is_storage && !device->has_heterogeneous_resource_table) continue;
            const WGPUBindingResource resource = {
                .nextInChain = nullptr,
                .buffer = nullptr,
                .offset = 0,
                .size = 0,
                .sampler = nullptr,
                .textureView = te.view,
            };
            wgpuResourceTableUpdate(new_table, index, &resource);
            if (is_storage && te.texture && te.texture->texture)
            {
                storage_texture_list_add_unique(&new_storage_textures, te.texture->texture);
            }
        }
    }

    if (samp_heap && samp_heap->entries)
    {
        for (uint32 index = 0; index < samp_heap->capacity; ++index)
        {
            if (samp_heap->entries[index].sampler)
            {
                const WGPUBindingResource resource = {
                    .nextInChain = nullptr,
                    .buffer = nullptr,
                    .offset = 0,
                    .size = 0,
                    .sampler = samp_heap->entries[index].sampler,
                    .textureView = nullptr,
                };
                wgpuResourceTableUpdate(new_table, index + 32768, &resource);
            }
        }
    }

    populate_resource_table_buffer_heaps_locked(device, new_table);

    const uint32 target_slot = (stale_same_pair >= 0)
        ? static_cast<uint32>(stale_same_pair)
        : ((free_slot >= 0) ? static_cast<uint32>(free_slot) : lru_slot);
    ResourceTableCacheEntry& dst = device->resource_table_cache[target_slot];
    release_resource_table_cache_entry(&dst, false);
    dst = {
        .texture_heap = tex_heap,
        .sampler_heap = samp_heap,
        .texture_generation = tex_gen,
        .sampler_generation = samp_gen,
        .last_use_tick = ++device->resource_table_tick,
        .table = new_table,
        .storage_textures = new_storage_textures,
    };
    wgpuResourceTableAddRef(new_table);
    if (out_storage_textures)
    {
        storage_texture_list_copy_from(out_storage_textures, dst.storage_textures);
    }

    device->table_lock.unlock();
    device->heap_lock.unlock();
    return { .table = new_table, .texture_generation = tex_gen, .sampler_generation = samp_gen };
}

static void evict_resource_tables_for_heap(Device* device, const TextureDescriptorHeap* tex_heap, const SamplerDescriptorHeap* samp_heap) noexcept
{
    if (!device) return;
    device->table_lock.lock();
    for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
    {
        ResourceTableCacheEntry& entry = device->resource_table_cache[i];
        if (entry.table && ((tex_heap && entry.texture_heap == tex_heap) || (samp_heap && entry.sampler_heap == samp_heap)))
        {
            release_resource_table_cache_entry(&entry, false);
        }
    }
    device->table_lock.unlock();
}

static bool is_core_storage_format(WGPUTextureFormat fmt) noexcept
{
    switch (fmt)
    {
    case WGPUTextureFormat_RGBA8Unorm:
    case WGPUTextureFormat_RGBA8Uint:
    case WGPUTextureFormat_RGBA16Uint:
    case WGPUTextureFormat_RGBA16Float:
    case WGPUTextureFormat_R32Uint:
    case WGPUTextureFormat_R32Float:
    case WGPUTextureFormat_RG32Uint:
    case WGPUTextureFormat_RG32Float:
    case WGPUTextureFormat_RGBA32Uint:
    case WGPUTextureFormat_RGBA32Float:
        return true;
    default:
        return false;
    }
}

static bool storage_format_requires_tier1(WGPUTextureFormat fmt) noexcept
{
    switch (fmt)
    {
    case WGPUTextureFormat_RG11B10Ufloat:
    case WGPUTextureFormat_RGB10A2Unorm:
    case WGPUTextureFormat_RGB10A2Uint:
    case WGPUTextureFormat_R8Unorm:
    case WGPUTextureFormat_R8Uint:
    case WGPUTextureFormat_RG8Unorm:
    case WGPUTextureFormat_RG8Uint:
    case WGPUTextureFormat_R16Float:
    case WGPUTextureFormat_RG16Float:
    case WGPUTextureFormat_R16Uint:
    case WGPUTextureFormat_RG16Uint:
        return true;
    default:
        return false;
    }
}

static bool supports_storage_format(const Device* device, WGPUTextureFormat fmt) noexcept
{
    if (is_core_storage_format(fmt)) return true;
    if (fmt == WGPUTextureFormat_BGRA8Unorm) return device && device->has_bgra8_unorm_storage;
    if (storage_format_requires_tier1(fmt)) return device && device->has_texture_formats_tier1;
    return false;
}

static void reset_pass_binding_state(CommandBuffer* commands) noexcept
{
    if (!commands) return;
    commands->pass_resource_table_bound = false;
    commands->compute_pass_has_rw = false;
    commands->compute_pass_has_rw_buffers = false;
    commands->compute_pass_is_concurrent = false;
    commands->compute_pass_barrier_pending = false;
    commands->pass_rt_tex_heap = nullptr;
    commands->pass_rt_samp_heap = nullptr;
    commands->pass_rt_tex_gen = 0;
    commands->pass_rt_samp_gen = 0;
    commands->pass_rt_heap_gen = 0;
    commands->pass_sw_vis_bound = false;
    commands->pass_sw_vis_is_rw = false;
    commands->pass_sw_vis_bg = nullptr;
}

static void reset_render_pipeline_state(CommandBuffer* commands) noexcept
{
    if (!commands) return;
    commands->bound_render_pso = nullptr;
    commands->bound_render_pipeline = nullptr;
    commands->render_immediates_bound = false;
    commands->bound_index_buffer = nullptr;
    commands->bound_index_format = WGPUIndexFormat_Undefined;
    commands->bound_index_offset = 0;
    commands->bound_index_size = 0;
    commands->depth_stencil_state = {};
    commands->depth_stencil_dirty = true;
}

static void restore_compute_rt_rw_state(CommandBuffer* commands) noexcept
{
    if (!commands || !commands->compute_rt_rw_table) return;
    if (commands->encoder && commands->device && commands->device->has_heterogeneous_resource_table)
    {
        const WGPUTexture* rw_textures = commands->compute_rt_rw_textures.overflow_textures
            ? commands->compute_rt_rw_textures.overflow_textures
            : commands->compute_rt_rw_textures.inline_textures;
        for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
        {
            wgpuCommandEncoderSetResourceUsage(commands->encoder, commands->compute_rt_rw_table,
                                               rw_textures[i], WGPUResourceTableUsage_ReadOnly);
        }
        const WGPUBuffer* rw_buffers = commands->compute_rt_rw_buffers.overflow_buffers
            ? commands->compute_rt_rw_buffers.overflow_buffers
            : commands->compute_rt_rw_buffers.inline_buffers;
        for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
        {
            wgpuCommandEncoderSetBufferUsage(commands->encoder, commands->compute_rt_rw_table,
                                             rw_buffers[i], WGPUResourceTableUsage_ReadOnly);
        }
    }
    commands->compute_rt_rw_tex_gen = 0;
    commands->compute_rt_rw_heap_gen = 0;
    release_command_buffer_rw_state(commands, false);
}

static void end_active_compute_pass(CommandBuffer* commands, bool restore_rw = true) noexcept
{
    if (!commands) return;
    if (commands->compute_pass)
    {
        const bool had_pending_barrier = commands->compute_pass_is_concurrent && commands->compute_pass_barrier_pending;
        wgpuComputePassEncoderEnd(commands->compute_pass);
        wgpuComputePassEncoderRelease(commands->compute_pass);
        commands->compute_pass = nullptr;
        if (restore_rw)
        {
            restore_compute_rt_rw_state(commands);
        }
        if (had_pending_barrier && commands->encoder && commands->device &&
            (commands->device->has_concurrent_execution || commands->device->has_heterogeneous_resource_table))
        {
            wgpuCommandEncoderMemoryBarrier(commands->encoder);
            commands->encoder_has_shader_writes = false;
        }
        commands->pass_has_dispatched = false;
        reset_pass_binding_state(commands);
    }
    else if (restore_rw && commands->compute_rt_rw_table)
    {
        restore_compute_rt_rw_state(commands);
    }
}

struct MapCallbackContext
{
    bool done = false;
    WGPUMapAsyncStatus status = WGPUMapAsyncStatus_Error;
};

static void on_buffer_mapped(WGPUMapAsyncStatus status, WGPUStringView, void* userdata1, void*) noexcept
{
    MapCallbackContext* ctx = static_cast<MapCallbackContext*>(userdata1);
    if (ctx)
    {
        ctx->status = status;
        ctx->done = true;
    }
}

static void sync_readback_heaps_locked(Device* device, const TimelineSemaphore* sem = nullptr, uint64 value = 0) noexcept
{
    if (!device) return;
    for (GpuHeapOwner* heap = device->readback_heaps; heap != nullptr; heap = heap->readback_next)
    {
        if (!heap->buffer || !heap->cpu_shadow || heap->aligned_size == 0) continue;
        if (!heap->pending_readback_sync) continue;
        if (!heap->raw_allocation)
        {
            heap->pending_readback_sync = false;
            heap->pending_range_count = 0;
            continue;
        }

        if (sem && heap->last_writer_semaphore && (heap->last_writer_semaphore != sem || heap->last_writer_value > value))
        {
            continue;
        }

        uint64 map_offset = 0;
        uint64 map_size = heap->aligned_size;
        if (heap->pending_range_count > 0)
        {
            uint64 min_off = heap->aligned_size;
            uint64 max_end = 0;
            for (uint32 r = 0; r < heap->pending_range_count; ++r)
            {
                const ReadbackRange& range = heap->pending_ranges[r];
                if (range.offset < heap->byte_count && range.size > 0)
                {
                    const uint64 copy_size = (range.offset + range.size <= heap->byte_count)
                        ? range.size : (heap->byte_count - range.offset);
                    if (range.offset < min_off) min_off = range.offset;
                    if (range.offset + copy_size > max_end) max_end = range.offset + copy_size;
                }
            }
            if (min_off >= max_end)
            {
                heap->pending_readback_sync = false;
                heap->pending_range_count = 0;
                continue;
            }
            map_offset = min_off & ~7ull;
            uint64 map_end = (max_end + 3ull) & ~3ull;
            if (map_end > heap->aligned_size) map_end = heap->aligned_size;
            map_size = map_end - map_offset;
        }

        MapCallbackContext map_ctx = { .done = false, .status = WGPUMapAsyncStatus_Error };
        const WGPUBufferMapCallbackInfo cb_info = {
            .nextInChain = nullptr,
            .mode = WGPUCallbackMode_WaitAnyOnly,
            .callback = on_buffer_mapped,
            .userdata1 = &map_ctx,
            .userdata2 = nullptr,
        };
        const WGPUFuture map_future = wgpuBufferMapAsync(
            heap->buffer, WGPUMapMode_Read, static_cast<size_t>(map_offset), static_cast<size_t>(map_size), cb_info);
        if (map_future.id != 0)
        {
            WGPUFutureWaitInfo wait_info = { .future = map_future, .completed = WGPU_FALSE };
            const WGPUWaitStatus wait_status = wgpuInstanceWaitAny(device->instance, 1, &wait_info, UINT64_MAX);
            if (wait_status != WGPUWaitStatus_Success)
            {
                continue;
            }
        }
        if (map_ctx.done && map_ctx.status == WGPUMapAsyncStatus_Success)
        {
            const void* mapped = wgpuBufferGetConstMappedRange(
                heap->buffer, static_cast<size_t>(map_offset), static_cast<size_t>(map_size));
            if (mapped)
            {
                if (heap->pending_range_count > 0)
                {
                    for (uint32 r = 0; r < heap->pending_range_count; ++r)
                    {
                        const ReadbackRange& range = heap->pending_ranges[r];
                        if (range.offset < heap->byte_count && range.size > 0)
                        {
                            const uint64 copy_size = (range.offset + range.size <= heap->byte_count)
                                ? range.size : (heap->byte_count - range.offset);
                            const byte* src = static_cast<const byte*>(mapped) + (range.offset - map_offset);
                            memcpy(heap->cpu_shadow + range.offset, src, static_cast<size_t>(copy_size));
                            if (heap->synced_snapshot)
                            {
                                memcpy(heap->synced_snapshot + range.offset, src, static_cast<size_t>(copy_size));
                            }
                        }
                    }
                }
                else
                {
                    memcpy(heap->cpu_shadow, mapped, static_cast<size_t>(heap->byte_count));
                    if (heap->synced_snapshot)
                    {
                        memcpy(heap->synced_snapshot, mapped, static_cast<size_t>(heap->byte_count));
                    }
                }
            }
            wgpuBufferUnmap(heap->buffer);
            heap->pending_readback_sync = false;
            heap->pending_range_count = 0;
        }
    }
}

static void sync_readback_heaps(Device* device, const TimelineSemaphore* sem = nullptr, uint64 value = 0) noexcept
{
    if (!device) return;
    device->submit_lock.lock();
    sync_readback_heaps_locked(device, sem, value);
    device->submit_lock.unlock();
}

static inline void track_command_buffer_heap(CommandBuffer* commands, GpuHeapOwner* owner) noexcept
{
    if (!commands || !owner) return;
    for (uint32 i = 0; i < commands->referenced_heap_count; ++i)
    {
        if (commands->referenced_heaps[i] == owner) return;
    }
    if (commands->referenced_heap_count < CommandBuffer::max_referenced_heaps)
    {
        commands->referenced_heaps[commands->referenced_heap_count++] = owner;
    }
}

static void record_readback_write(CommandBuffer* commands, GpuHeapOwner* heap, uint64 offset, uint64 size) noexcept
{
    if (!commands || !heap || heap->memory != MemoryType::readback || size == 0) return;
    if (commands->readback_range_count > 0)
    {
        ReadbackRange& last = commands->readback_ranges[commands->readback_range_count - 1];
        if (last.heap == heap && last.offset + last.size == offset)
        {
            last.size += size;
            return;
        }
    }
    if (commands->readback_range_count == commands->readback_range_capacity)
    {
        const uint32 new_cap = commands->readback_range_capacity == 0 ? 32 : commands->readback_range_capacity * 2;
        ReadbackRange* new_ranges = static_cast<ReadbackRange*>(malloc(new_cap * sizeof(ReadbackRange)));
        if (commands->readback_ranges)
        {
            memcpy(new_ranges, commands->readback_ranges, commands->readback_range_count * sizeof(ReadbackRange));
            free(commands->readback_ranges);
        }
        commands->readback_ranges = new_ranges;
        commands->readback_range_capacity = new_cap;
    }
    commands->readback_ranges[commands->readback_range_count++] = {
        .heap = heap,
        .offset = offset,
        .size = size,
    };
}

static WGPUBuffer get_or_create_pool_scratch(CommandPool* pool, uint64 required_size) noexcept
{
    assert(pool && pool->device);
    if (pool->scratch_buffer && pool->scratch_capacity >= required_size)
    {
        return pool->scratch_buffer;
    }
    if (pool->scratch_buffer)
    {
        wgpuBufferDestroy(pool->scratch_buffer);
        wgpuBufferRelease(pool->scratch_buffer);
        pool->scratch_buffer = nullptr;
    }
    const uint64 new_cap = (required_size > 1024 * 1024) ? required_size : 1024 * 1024;
    const WGPUBufferDescriptor desc = {
        .nextInChain = nullptr,
        .label = { .data = "CommandPool Scratch Buffer", .length = WGPU_STRLEN },
        .usage = WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst,
        .size = new_cap,
        .mappedAtCreation = WGPU_FALSE,
    };
    pool->device->heap_lock.lock();
    pool->scratch_buffer = wgpuDeviceCreateBuffer(pool->device->device, &desc);
    pool->device->heap_lock.unlock();
    pool->scratch_capacity = new_cap;
    return pool->scratch_buffer;
}

struct GpuAddressInfo
{
    WGPUBuffer buffer = nullptr;
    uint64 offset = 0;
    uint32 slot = 0;
    GpuHeapOwner* owner = nullptr;
};

inline GpuAddressInfo resolve_gpu_address(Device* device, const void* gpu_ptr) noexcept
{
    if (!gpu_ptr || !device) return {};

#if defined(__wasm32__)
    const uint32 addr = static_cast<uint32>(reinterpret_cast<uintptr>(gpu_ptr));
    const uint32 page = addr >> Device::wasm32_page_shift;
    if (page == 0u) return {};
    const uint8 heap_id = __atomic_load_n(&device->page_owner_heap_id[page], __ATOMIC_ACQUIRE);
    if (heap_id == 0u) return {};
    GpuHeapOwner* heap = __atomic_load_n(&device->heap_table[heap_id], __ATOMIC_ACQUIRE);
    if (!heap) return {};
    const uint32 base_addr = static_cast<uint32>(heap->base_address);
    assert(addr >= base_addr && "Invalid GPU address: precedes owning heap base");
    const uint32 offset = addr - base_addr;
    assert(offset <= heap->byte_count && "Invalid GPU address: offset exceeds heap bounds");
    return {
        .buffer = heap->buffer,
        .offset = offset,
        .slot = heap->table_slot,
        .owner = heap,
    };
#else
    const uint64 addr = reinterpret_cast<uintptr>(gpu_ptr);
    const uint32 hi = static_cast<uint32>(addr >> 32);
    const uint32 offset = static_cast<uint32>(addr & 0xFFFFFFFFull);
    if (hi > Device::buffer_heap_slot_base && hi < Device::buffer_heap_slot_base + Device::max_heaps)
    {
        const uint32 heap_id = hi - Device::buffer_heap_slot_base;
        GpuHeapOwner* heap = __atomic_load_n(&device->heap_table[heap_id], __ATOMIC_ACQUIRE);
        if (!heap) return {};
        assert(offset <= heap->byte_count && "Invalid GPU address: offset exceeds heap bounds");
        return {
            .buffer = heap->buffer,
            .offset = offset,
            .slot = hi,
            .owner = heap,
        };
    }
    if (hi > 0x8000'0000u && hi < 0x8000'0000u + Device::max_heaps)
    {
        const uint32 heap_id = hi - 0x8000'0000u;
        GpuHeapOwner* heap = __atomic_load_n(&device->heap_table[heap_id], __ATOMIC_ACQUIRE);
        if (!heap) return {};
        assert(offset <= heap->byte_count && "Invalid GPU address: offset exceeds heap bounds");
        return {
            .buffer = heap->buffer,
            .offset = offset,
            .slot = 0,
            .owner = heap,
        };
    }
    return {};
#endif
}

void set_error_callback(ErrorCallback callback) noexcept
{
    error_callback = callback;
}

const DeviceCaps& get_device_caps(const Device* device) noexcept
{
    assert(device);
    return device->caps;
}

static inline bool is_bc_format(Format format) noexcept
{
    switch (format)
    {
    case Format::bc3_srgb:
    case Format::bc3_unorm:
    case Format::bc5_rg:
    case Format::bc6h_ufloat:
    case Format::bc6h_sfloat:
    case Format::bc7_srgb:
    case Format::bc7_unorm:
        return true;
    default:
        return false;
    }
}

static inline bool is_astc_format(Format format) noexcept
{
    return format == Format::astc_4x4_srgb || format == Format::astc_4x4_unorm;
}

static inline bool is_etc2_format(Format format) noexcept
{
    return format == Format::eac_rg;
}

bool supports_texture_format(const Device* device, Format format, TextureUsage usage) noexcept
{
    if (to_wgpu_format(format) == WGPUTextureFormat_Undefined)
    {
        return false;
    }
    const TextureFormatInfo info = get_texture_format_info(format);
    if (info.depth && (static_cast<uint32>(usage) & static_cast<uint32>(TextureUsage::transfer_destination)) != 0)
    {
        return false;
    }
    if (is_bc_format(format) && (!device || !device->caps.texture_compression_bc))
    {
        return false;
    }
    if (is_astc_format(format) && (!device || !device->caps.texture_compression_astc))
    {
        return false;
    }
    if (is_etc2_format(format) && (!device || !device->has_texture_compression_etc2))
    {
        return false;
    }
    const bool is_compressed = info.block_extent.x > 1 || info.block_extent.y > 1;
    const uint32 usage_bits = static_cast<uint32>(usage);
    if (is_compressed &&
        (usage_bits & (static_cast<uint32>(TextureUsage::color_attachment) |
                       static_cast<uint32>(TextureUsage::depth_stencil_attachment) |
                       static_cast<uint32>(TextureUsage::storage))) != 0)
    {
        return false;
    }
    const bool wants_storage = (usage_bits & static_cast<uint32>(TextureUsage::storage)) != 0;
    if (wants_storage)
    {
        if (!device || !device->has_heterogeneous_resource_table || !supports_storage_format(device, to_wgpu_format(format)))
        {
            return false;
        }
    }
    const bool wants_transient = (usage_bits & static_cast<uint32>(TextureUsage::transient_attachment)) != 0;
    if (wants_transient)
    {
        const uint32 attachment_bits =
            static_cast<uint32>(TextureUsage::color_attachment) |
            static_cast<uint32>(TextureUsage::depth_stencil_attachment);
        const uint32 non_attachment_bits =
            static_cast<uint32>(TextureUsage::sampled) |
            static_cast<uint32>(TextureUsage::storage) |
            static_cast<uint32>(TextureUsage::transfer_source) |
            static_cast<uint32>(TextureUsage::transfer_destination);
        if (!device || !device->caps.transient_attachments ||
            (usage_bits & attachment_bits) == 0 || (usage_bits & non_attachment_bits) != 0)
        {
            return false;
        }
    }
    if (format == Format::rg11b10_float)
    {
        if ((usage_bits & static_cast<uint32>(TextureUsage::color_attachment)) != 0 &&
            (!device || !device->has_rg11b10_renderable))
        {
            return false;
        }
    }
    return true;
}

uint32x2 get_drawable_extent(Device* device) noexcept
{
    if (!device || !device->native_window) return {};
#if defined(__EMSCRIPTEN__)
    const char* selector = static_cast<const char*>(device->native_window);
    double css_w = 0.0, css_h = 0.0;
    emscripten_get_element_css_size(selector, &css_w, &css_h);
    int width = 0, height = 0;
    if (css_w > 0.0 && css_h > 0.0)
    {
        double dpr = emscripten_get_device_pixel_ratio();
        if (dpr <= 0.0) dpr = 1.0;
        width = static_cast<int>(css_w * dpr + 0.5);
        height = static_cast<int>(css_h * dpr + 0.5);
    }
    if (width <= 0 || height <= 0)
    {
        emscripten_get_canvas_element_size(selector, &width, &height);
    }
    return {.x = static_cast<uint32>(width > 0 ? width : 1), .y = static_cast<uint32>(height > 0 ? height : 1)};
#elif defined(__APPLE__)
    struct CGSizeCompat { double width; double height; };
    const CGSizeCompat size = reinterpret_cast<CGSizeCompat (*)(id, SEL)>(objc_msgSend)(
        static_cast<id>(device->native_window), sel_registerName("drawableSize"));
    return {.x = static_cast<uint32>(size.width), .y = static_cast<uint32>(size.height)};
#else
    return {};
#endif
}

static bool swapchain_format_supported(Format format, ColorSpace color_space) noexcept
{
    if (color_space == ColorSpace::extended_srgb_linear)
    {
        return format == Format::rgba16_float;
    }
    return color_space == ColorSpace::srgb &&
           (format == Format::bgra8_unorm || format == Format::bgra8_srgb || format == Format::rgba8_unorm);
}

#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
static void configure_apple_metal_layer_edr(void* native_layer, bool edr) noexcept
{
    if (!native_layer) return;
    id layer = static_cast<id>(native_layer);
    const SEL sel_responds = sel_registerName("respondsToSelector:");
    const SEL sel_set_cs = sel_registerName("setColorspace:");
    const SEL sel_set_edr_meta = sel_registerName("setEDRMetadata:");
    const SEL sel_set_wants_edr = sel_registerName("setWantsExtendedDynamicRangeContent:");
    using RespondsFn = BOOL (*)(id, SEL, SEL);
    const RespondsFn responds = reinterpret_cast<RespondsFn>(objc_msgSend);
    Class cat_cls = objc_getClass("CATransaction");
    if (cat_cls)
    {
        reinterpret_cast<void (*)(Class, SEL)>(objc_msgSend)(cat_cls, sel_registerName("begin"));
        reinterpret_cast<void (*)(Class, SEL, BOOL)>(objc_msgSend)(cat_cls, sel_registerName("setDisableActions:"), YES);
    }
    if (responds(layer, sel_responds, sel_set_cs))
    {
        CGColorSpaceRef cs = CGColorSpaceCreateWithName(edr ? kCGColorSpaceExtendedLinearSRGB : kCGColorSpaceSRGB);
        if (cs)
        {
            reinterpret_cast<void (*)(id, SEL, CGColorSpaceRef)>(objc_msgSend)(layer, sel_set_cs, cs);
            CGColorSpaceRelease(cs);
        }
    }
    if (responds(layer, sel_responds, sel_set_edr_meta))
    {
        reinterpret_cast<void (*)(id, SEL, id)>(objc_msgSend)(layer, sel_set_edr_meta, nullptr);
    }
    if (responds(layer, sel_responds, sel_set_wants_edr))
    {
        reinterpret_cast<void (*)(id, SEL, BOOL)>(objc_msgSend)(layer, sel_set_wants_edr, edr ? YES : NO);
    }
    if (cat_cls)
    {
        reinterpret_cast<void (*)(Class, SEL)>(objc_msgSend)(cat_cls, sel_registerName("commit"));
    }
}
#endif

static void configure_surface_internal(Device* device, uint32 width, uint32 height) noexcept
{
    assert(device && device->swapchain.surface && device->device);
    if (width == 0 || height == 0) return;

    const bool wants_edr = (device->swapchain_color_space == ColorSpace::extended_srgb_linear);

#if defined(__EMSCRIPTEN__)
    if (device->native_window)
    {
        emscripten_set_canvas_element_size(
            static_cast<const char*>(device->native_window), static_cast<int>(width), static_cast<int>(height));
    }
    const WGPUPresentMode present_mode = WGPUPresentMode_Fifo;
    WGPUSurfaceColorManagement color_mgmt = {
        .chain = { .next = nullptr, .sType = WGPUSType_SurfaceColorManagement },
        .colorSpace = WGPUPredefinedColorSpace_SRGB,
        .toneMappingMode = WGPUToneMappingMode_Extended,
    };
    WGPUChainedStruct* surface_chain = wants_edr ? &color_mgmt.chain : nullptr;
#else
    const WGPUPresentMode present_mode = device->swapchain_vsync ? WGPUPresentMode_Fifo : WGPUPresentMode_Immediate;
    WGPUChainedStruct* surface_chain = nullptr;
#endif

    const WGPUSurfaceConfiguration config = {
        .nextInChain = surface_chain,
        .device = device->device,
        .format = device->swapchain.format,
        .usage = WGPUTextureUsage_RenderAttachment,
        .width = width,
        .height = height,
        .viewFormatCount = 0,
        .viewFormats = nullptr,
        .alphaMode = WGPUCompositeAlphaMode_Opaque,
        .presentMode = present_mode,
    };
    wgpuSurfaceConfigure(device->swapchain.surface, &config);
#if defined(__APPLE__) && !defined(__EMSCRIPTEN__)
    configure_apple_metal_layer_edr(device->native_window, wants_edr);
#endif
    device->swapchain.width = width;
    device->swapchain.height = height;
    device->swapchain.configured = true;
}

Error set_swapchain_format(Device* device, Format format, ColorSpace color_space) noexcept
{
    assert(device && !device->acquired);
    if (!device->swapchain.surface || !swapchain_format_supported(format, color_space)) return Error::unsupported;

    if (device->swapchain.configured && device->swapchain_format == format &&
        device->swapchain_color_space == color_space)
    {
        return Error::none;
    }

    device->swapchain_format = format;
    device->swapchain_color_space = color_space;
    device->swapchain.format = to_wgpu_format(format);

    if (device->swapchain.width > 0 && device->swapchain.height > 0)
    {
        configure_surface_internal(device, device->swapchain.width, device->swapchain.height);
    }
    return Error::none;
}

Error set_swapchain_vsync(Device* device, bool enabled) noexcept
{
    assert(device && !device->acquired);
    if (!device->swapchain.surface) return Error::unsupported;
#if defined(__EMSCRIPTEN__)
    return enabled ? Error::none : Error::unsupported;
#else
    if (device->swapchain_vsync == enabled) return Error::none;
    device->swapchain_vsync = enabled;
    if (device->swapchain.width > 0 && device->swapchain.height > 0)
    {
        configure_surface_internal(device, device->swapchain.width, device->swapchain.height);
    }
    return Error::none;
#endif
}

bool set_present_interval(Device* device, uint64 nanoseconds) noexcept
{
    assert(device);
    (void)nanoseconds;
    return false;
}

DeviceInit create_device(const DeviceDesc& desc) noexcept
{
    if (desc.desired_compute_queue_count > 0 || desc.desired_copy_queue_count > 0)
    {
        return {.device = nullptr, .error = Error::unsupported};
    }

#if defined(__EMSCRIPTEN__)
    if (desc.window && !desc.vsync)
    {
        report_error("create_device", "disabling vsync is unsupported on Emscripten");
        return {.device = nullptr, .error = Error::unsupported};
    }
#endif

    const Format resolved_swapchain_format =
        desc.swapchain_format != Format::undefined ? desc.swapchain_format : Format::bgra8_srgb;
    if (!swapchain_format_supported(resolved_swapchain_format, desc.swapchain_color_space))
    {
        report_error("create_device", "unsupported swapchain format or color space");
        return {.device = nullptr, .error = Error::unsupported};
    }

    Device* device = new Device{};
    device->native_window = desc.window;
    device->swapchain_format = resolved_swapchain_format;
    device->swapchain_color_space = desc.swapchain_color_space;
    device->swapchain_vsync = desc.vsync;
    device->timestamp_query_count = desc.timestamp_query_count;

#if !defined(__EMSCRIPTEN__)
    const char* const instance_enabled_toggles[] = {
        "allow_unsafe_apis",
    };

    WGPUDawnTogglesDescriptor instance_toggles = {
        .chain = { .next = nullptr, .sType = WGPUSType_DawnTogglesDescriptor },
        .enabledToggleCount = 1,
        .enabledToggles = instance_enabled_toggles,
        .disabledToggleCount = 0,
        .disabledToggles = nullptr,
    };

    const char* const device_enabled_toggles[] = {
        "allow_unsafe_apis",
        "disable_robustness",
        "disable_workgroup_init",
        "disable_polyfills_on_integer_div_and_mod",
    };

    WGPUDawnTogglesDescriptor dawn_toggles = {
        .chain = { .next = nullptr, .sType = WGPUSType_DawnTogglesDescriptor },
        .enabledToggleCount = 4,
        .enabledToggles = device_enabled_toggles,
        .disabledToggleCount = 0,
        .disabledToggles = nullptr,
    };

    const WGPUInstanceFeatureName instance_features[] = {
        WGPUInstanceFeatureName_TimedWaitAny,
    };

    const WGPUInstanceDescriptor instance_desc = {
        .nextInChain = &instance_toggles.chain,
        .requiredFeatureCount = 1,
        .requiredFeatures = instance_features,
        .requiredLimits = nullptr,
    };
#endif

#if defined(__EMSCRIPTEN__)
    if (g_adopted_instance != nullptr && g_adopted_adapter != nullptr)
    {
        device->instance = g_adopted_instance;
        device->adapter = g_adopted_adapter;
        g_adopted_instance = nullptr;
        g_adopted_adapter = nullptr;
    }
    else
    {
        const WGPUInstanceDescriptor instance_desc = {};
        device->instance = wgpuCreateInstance(&instance_desc);
        if (!device->instance)
        {
            report_error("create_device", "failed to create WGPUInstance");
            destroy_device(device);
            return {.device = nullptr, .error = Error::driver_error};
        }

        AdapterSync adapter_sync = {};
        const WGPURequestAdapterCallbackInfo adapter_cb_info = {
            .nextInChain = nullptr,
            .mode = WGPUCallbackMode_WaitAnyOnly,
            .callback = on_request_adapter,
            .userdata1 = &adapter_sync,
            .userdata2 = nullptr,
        };
        const WGPURequestAdapterOptions adapter_opts = {
            .nextInChain = nullptr,
            .featureLevel = WGPUFeatureLevel_Undefined,
            .powerPreference = WGPUPowerPreference_HighPerformance,
            .forceFallbackAdapter = WGPU_FALSE,
            .backendType = WGPUBackendType_Undefined,
            .compatibleSurface = nullptr,
        };
        const WGPUFuture adapter_future = wgpuInstanceRequestAdapter(device->instance, &adapter_opts, adapter_cb_info);
        WGPUFutureWaitInfo wait_adapter = { .future = adapter_future, .completed = WGPU_FALSE };
        wgpuInstanceWaitAny(device->instance, 1, &wait_adapter, UINT64_MAX);
        device->adapter = adapter_sync.adapter;
    }
#else
    device->instance = wgpuCreateInstance(&instance_desc);
    if (!device->instance)
    {
        report_error("create_device", "failed to create WGPUInstance");
        destroy_device(device);
        return {.device = nullptr, .error = Error::driver_error};
    }

    AdapterSync adapter_sync = {};

    const WGPURequestAdapterCallbackInfo adapter_cb_info = {
        .nextInChain = nullptr,
        .mode = WGPUCallbackMode_WaitAnyOnly,
        .callback = on_request_adapter,
        .userdata1 = &adapter_sync,
        .userdata2 = nullptr,
    };

    const WGPURequestAdapterOptions adapter_opts = {
        .nextInChain = nullptr,
        .featureLevel = WGPUFeatureLevel_Undefined,
        .powerPreference = WGPUPowerPreference_HighPerformance,
        .forceFallbackAdapter = WGPU_FALSE,
#if defined(__APPLE__)
        .backendType = WGPUBackendType_Metal,
#else
        .backendType = WGPUBackendType_Undefined,
#endif
        .compatibleSurface = nullptr,
    };

    const WGPUFuture adapter_future = wgpuInstanceRequestAdapter(device->instance, &adapter_opts, adapter_cb_info);
    WGPUFutureWaitInfo wait_adapter = { .future = adapter_future, .completed = WGPU_FALSE };
    wgpuInstanceWaitAny(device->instance, 1, &wait_adapter, UINT64_MAX);
    device->adapter = adapter_sync.adapter;
#endif
    if (!device->adapter)
    {
        report_error("create_device", "no suitable WebGPU adapter found");
        destroy_device(device);
        return {.device = nullptr, .error = Error::unsupported};
    }

    WGPULimits supported_limits = {};
    const bool has_adapter_limits = (wgpuAdapterGetLimits(device->adapter, &supported_limits) == WGPUStatus_Success);

    DeviceSync device_sync = {};

    const WGPURequestDeviceCallbackInfo device_cb_info = {
        .nextInChain = nullptr,
        .mode = WGPUCallbackMode_WaitAnyOnly,
        .callback = on_request_device,
        .userdata1 = &device_sync,
        .userdata2 = nullptr,
    };

    WGPUFeatureName required_features[24] = {
        WGPUFeatureName_ChromiumExperimentalSamplingResourceTable,
    };
    uint32 required_feature_count = 1;
    const bool has_hetero_rt =
        wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_ChromiumExperimentalHeterogeneousResourceTable) != 0;
    if (has_hetero_rt)
    {
        required_features[required_feature_count++] = WGPUFeatureName_ChromiumExperimentalHeterogeneousResourceTable;
    }
    const bool has_concurrent_exec =
        wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_ChromiumExperimentalConcurrentExecution) != 0;
    if (has_concurrent_exec)
    {
        required_features[required_feature_count++] = WGPUFeatureName_ChromiumExperimentalConcurrentExecution;
    }
    const char* disable_pmap_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_PERSISTENT_MAP");
    const bool allow_pmap = !(disable_pmap_env && disable_pmap_env[0] == '1');
    const bool has_extended_usages =
        wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_BufferMapExtendedUsages) != 0;
    const bool has_persistent_map_feature =
        wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_ChromiumExperimentalPersistentMap) != 0;
    const bool has_persistent_map = allow_pmap && has_extended_usages && has_persistent_map_feature;
    if (has_persistent_map)
    {
        required_features[required_feature_count++] = WGPUFeatureName_BufferMapExtendedUsages;
        required_features[required_feature_count++] = WGPUFeatureName_ChromiumExperimentalPersistentMap;
    }
    const bool has_bc = wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TextureCompressionBC) != 0;
    if (has_bc)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TextureCompressionBC;
    }
    const bool has_astc = wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TextureCompressionASTC) != 0;
    if (has_astc)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TextureCompressionASTC;
    }
    const bool has_etc2 = wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TextureCompressionETC2) != 0;
    if (has_etc2)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TextureCompressionETC2;
    }
    const bool has_rg11b10 = wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_RG11B10UfloatRenderable) != 0;
    if (has_rg11b10)
    {
        required_features[required_feature_count++] = WGPUFeatureName_RG11B10UfloatRenderable;
    }
    device->has_rg11b10_renderable = has_rg11b10;
    // Request TextureFormatsTier1 when supported so storage textures support rgb10a2_unorm and rg11b10_float.
    const char* disable_tier1_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_TIER1");
    const bool allow_tier1 = !(disable_tier1_env && disable_tier1_env[0] == '1');
    const bool has_tier1 = allow_tier1 && (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TextureFormatsTier1) != 0);
    if (has_tier1)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TextureFormatsTier1;
    }
    const char* disable_f16_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_SHADER_F16");
    const bool allow_shader_f16 = !(disable_f16_env && disable_f16_env[0] == '1');
    if (allow_shader_f16 && (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_ShaderF16) != 0))
    {
        required_features[required_feature_count++] = WGPUFeatureName_ShaderF16;
    }
    const char* disable_sg_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_SUBGROUPS");
    const bool allow_subgroups = !(disable_sg_env && disable_sg_env[0] == '1');
    if (allow_subgroups && (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_Subgroups) != 0))
    {
        required_features[required_feature_count++] = WGPUFeatureName_Subgroups;
    }
    if (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TimestampQuery) != 0)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TimestampQuery;
    }
    const char* enable_bgra8_storage_env = getenv("NOGRAPHICSAPI_WEBGPU_ENABLE_BGRA8_STORAGE");
    if (enable_bgra8_storage_env && enable_bgra8_storage_env[0] == '1' &&
        wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_BGRA8UnormStorage) != 0)
    {
        required_features[required_feature_count++] = WGPUFeatureName_BGRA8UnormStorage;
    }
    if (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_Float32Filterable) != 0)
    {
        required_features[required_feature_count++] = WGPUFeatureName_Float32Filterable;
    }
    const char* disable_atomic_vec2u_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_ATOMIC_VEC2U");
    const bool allow_atomic_vec2u = !(disable_atomic_vec2u_env && disable_atomic_vec2u_env[0] == '1');
    if (allow_atomic_vec2u && (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_AtomicVec2uMinMax) != 0))
    {
        required_features[required_feature_count++] = WGPUFeatureName_AtomicVec2uMinMax;
    }
    if (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_TransientAttachments) != 0)
    {
        required_features[required_feature_count++] = WGPUFeatureName_TransientAttachments;
    }
    if (wgpuAdapterHasFeature(device->adapter, WGPUFeatureName_FramebufferFetch) != 0)
    {
        required_features[required_feature_count++] = WGPUFeatureName_FramebufferFetch;
    }
    device->has_heterogeneous_resource_table = has_hetero_rt;
    device->has_concurrent_execution = has_concurrent_exec;
    device->has_persistent_map = has_persistent_map;
    device->has_texture_formats_tier1 = has_tier1;

    const WGPUDeviceDescriptor device_desc = {
#if !defined(__EMSCRIPTEN__)
        .nextInChain = &dawn_toggles.chain,
#else
        .nextInChain = nullptr,
#endif
        .label = { .data = "NoGraphicsAPI Device", .length = WGPU_STRLEN },
        .requiredFeatureCount = required_feature_count,
        .requiredFeatures = required_features,
        .requiredLimits = has_adapter_limits ? &supported_limits : nullptr,
        .defaultQueue = {
            .nextInChain = nullptr,
            .label = { .data = "NoGraphicsAPI Queue", .length = WGPU_STRLEN },
        },
        .deviceLostCallbackInfo = {
            .nextInChain = nullptr,
            .mode = WGPUCallbackMode_AllowProcessEvents,
            .callback = on_device_lost,
            .userdata1 = device,
            .userdata2 = nullptr,
        },
        .uncapturedErrorCallbackInfo = {
            .nextInChain = nullptr,
            .callback = on_uncaptured_error,
            .userdata1 = device,
            .userdata2 = nullptr,
        },
    };

    const WGPUFuture device_future = wgpuAdapterRequestDevice(device->adapter, &device_desc, device_cb_info);
    WGPUFutureWaitInfo wait_dev = { .future = device_future, .completed = WGPU_FALSE };
    wgpuInstanceWaitAny(device->instance, 1, &wait_dev, UINT64_MAX);
    device->device = device_sync.device;
    if (!device->device)
    {
        report_error("create_device", "failed to create WGPUDevice");
        destroy_device(device);
        return {.device = nullptr, .error = Error::driver_error};
    }

    device->has_heterogeneous_resource_table =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_ChromiumExperimentalHeterogeneousResourceTable) != 0;
    device->has_concurrent_execution =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_ChromiumExperimentalConcurrentExecution) != 0;
    device->has_persistent_map = allow_pmap &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_BufferMapExtendedUsages) != 0) &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_ChromiumExperimentalPersistentMap) != 0);
    device->has_rg11b10_renderable = wgpuDeviceHasFeature(device->device, WGPUFeatureName_RG11B10UfloatRenderable) != 0;
    device->has_texture_formats_tier1 = allow_tier1 &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_TextureFormatsTier1) != 0);
    device->caps.texture_compression_bc =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_TextureCompressionBC) != 0;
    device->caps.texture_compression_astc =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_TextureCompressionASTC) != 0;
    device->has_texture_compression_etc2 =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_TextureCompressionETC2) != 0;
    device->has_shader_f16 = allow_shader_f16 &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_ShaderF16) != 0);
    device->has_subgroups = allow_subgroups &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_Subgroups) != 0);
    device->has_timestamp_query =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_TimestampQuery) != 0;
    device->has_bgra8_unorm_storage =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_BGRA8UnormStorage) != 0;
    device->has_float32_filterable =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_Float32Filterable) != 0;
    device->has_atomic_vec2u_min_max = allow_atomic_vec2u &&
        (wgpuDeviceHasFeature(device->device, WGPUFeatureName_AtomicVec2uMinMax) != 0);
    device->caps.transient_attachments =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_TransientAttachments) != 0;
    device->caps.framebuffer_fetch =
        wgpuDeviceHasFeature(device->device, WGPUFeatureName_FramebufferFetch) != 0;

    WGPULimits device_limits = {};
    if (wgpuDeviceGetLimits(device->device, &device_limits) == WGPUStatus_Success)
    {
        if (device_limits.maxBufferSize != 0 && device_limits.maxBufferSize != WGPU_LIMIT_U64_UNDEFINED)
        {
            device->max_buffer_size = device_limits.maxBufferSize;
        }
        if (device_limits.maxStorageBufferBindingSize != 0 &&
            device_limits.maxStorageBufferBindingSize != WGPU_LIMIT_U64_UNDEFINED)
        {
            device->max_storage_buffer_binding_size = device_limits.maxStorageBufferBindingSize;
        }
    }

    const WGPUQueue primary_queue = wgpuDeviceGetQueue(device->device);
    device->caps.general_queue_count = 1;
    device->caps.compute_queue_count = 0;
    device->caps.copy_queue_count = 0;
    device->caps.queue_count = 1;
    device->queues = new Queue[1]{};
    device->queues[0].device = device;
    device->queues[0].queue = primary_queue;
    device->queues[0].queue_index = 0;
    device->queues[0].kind = QueueKind::general;

    if (desc.window)
    {
#if defined(__EMSCRIPTEN__)
        const char* selector = static_cast<const char*>(desc.window);
        if (!selector || selector[0] == '\0') selector = "#canvas";
        WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas_source = {
            .chain = { .next = nullptr, .sType = WGPUSType_EmscriptenSurfaceSourceCanvasHTMLSelector },
            .selector = { .data = selector, .length = strlen(selector) },
        };
        const WGPUSurfaceDescriptor surface_desc = {
            .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&canvas_source),
            .label = { .data = "Canvas Surface", .length = WGPU_STRLEN },
        };
        device->swapchain.surface = wgpuInstanceCreateSurface(device->instance, &surface_desc);
#elif defined(__APPLE__)
        WGPUSurfaceSourceMetalLayer metal_source = {
            .chain = { .next = nullptr, .sType = WGPUSType_SurfaceSourceMetalLayer },
            .layer = desc.window,
        };
        const WGPUSurfaceDescriptor surface_desc = {
            .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&metal_source),
            .label = { .data = "Metal Surface", .length = WGPU_STRLEN },
        };
        device->swapchain.surface = wgpuInstanceCreateSurface(device->instance, &surface_desc);
#endif
        device->swapchain.format = to_wgpu_format(device->swapchain_format);
    }

    const WGPUResourceTableDescriptor table_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Default Resource Table", .length = WGPU_STRLEN },
        .size = 65536,
    };
    device->resource_table = wgpuDeviceCreateResourceTable(device->device, &table_desc);

#if defined(__wasm32__)
    if (device->has_heterogeneous_resource_table)
    {
        device->page_table_shadow[0] = 0xFFFFFFFFu;
        device->page_table_shadow[1] = 0u;
        const WGPUBufferDescriptor pt_desc = {
            .nextInChain = nullptr,
            .label = { .data = "Wasm32 GPU Page Table", .length = WGPU_STRLEN },
            .usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst,
            .size = sizeof(device->page_table_shadow),
            .mappedAtCreation = WGPU_FALSE,
        };
        device->page_table_buffer = wgpuDeviceCreateBuffer(device->device, &pt_desc);
        if (!device->page_table_buffer)
        {
            report_error("create_device", "failed to create Wasm32 GPU page table buffer");
            destroy_device(device);
            return {.device = nullptr, .error = Error::driver_error};
        }
        wgpuQueueWriteBuffer(device->queues[0].queue, device->page_table_buffer, 0,
                             device->page_table_shadow, sizeof(device->page_table_shadow));
        if (device->resource_table)
        {
            const WGPUBindingResource pt_resource = {
                .nextInChain = nullptr,
                .buffer = device->page_table_buffer,
                .offset = 0,
                .size = sizeof(device->page_table_shadow),
                .sampler = nullptr,
                .textureView = nullptr,
            };
            wgpuResourceTableUpdate(device->resource_table, Device::page_table_slot, &pt_resource);
            wgpuResourceTableSetBufferUsage(device->resource_table, device->page_table_buffer,
                                            WGPUResourceTableUsage_ReadOnly);
        }
    }
#endif

    WGPUPipelineLayoutResourceTable rt_chain = {
        .chain = { .next = nullptr, .sType = WGPUSType_PipelineLayoutResourceTable },
        .usesResourceTable = WGPU_TRUE,
    };
    const WGPUPipelineLayoutDescriptor default_layout_desc = {
        .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&rt_chain),
        .label = { .data = "Bindless Pipeline Layout", .length = WGPU_STRLEN },
        .bindGroupLayoutCount = 0,
        .bindGroupLayouts = nullptr,
        .immediateSize = Device::root_immediate_size,
    };
    device->default_pipeline_layout = wgpuDeviceCreatePipelineLayout(device->device, &default_layout_desc);

    const WGPUPipelineLayoutDescriptor no_rt_layout_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Pipeline Layout (No ResourceTable)", .length = WGPU_STRLEN },
        .bindGroupLayoutCount = 0,
        .bindGroupLayouts = nullptr,
        .immediateSize = Device::root_immediate_size,
    };
    device->default_pipeline_layout_no_rt = wgpuDeviceCreatePipelineLayout(device->device, &no_rt_layout_desc);

    const WGPUBindGroupLayoutEntry sw_vis_rw_entry = {
        .nextInChain = nullptr,
        .binding = 0u,
        .visibility = WGPUShaderStage_Fragment | WGPUShaderStage_Compute,
        .bindingArraySize = 0u,
        .buffer = {
            .nextInChain = nullptr,
            .type = WGPUBufferBindingType_Storage,
            .hasDynamicOffset = WGPU_FALSE,
            .minBindingSize = 0u,
        },
        .sampler = {},
        .texture = {},
        .storageTexture = {},
    };
    const WGPUBindGroupLayoutDescriptor sw_vis_rw_bgl_desc = {
        .nextInChain = nullptr,
        .label = { .data = "SW VisBuffer RW BGL", .length = WGPU_STRLEN },
        .entryCount = 1u,
        .entries = &sw_vis_rw_entry,
    };
    device->sw_vis_rw_bgl = wgpuDeviceCreateBindGroupLayout(device->device, &sw_vis_rw_bgl_desc);

    const WGPUBindGroupLayoutEntry sw_vis_ro_entry = {
        .nextInChain = nullptr,
        .binding = 0u,
        .visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment | WGPUShaderStage_Compute,
        .bindingArraySize = 0u,
        .buffer = {
            .nextInChain = nullptr,
            .type = WGPUBufferBindingType_ReadOnlyStorage,
            .hasDynamicOffset = WGPU_FALSE,
            .minBindingSize = 0u,
        },
        .sampler = {},
        .texture = {},
        .storageTexture = {},
    };
    const WGPUBindGroupLayoutDescriptor sw_vis_ro_bgl_desc = {
        .nextInChain = nullptr,
        .label = { .data = "SW VisBuffer RO BGL", .length = WGPU_STRLEN },
        .entryCount = 1u,
        .entries = &sw_vis_ro_entry,
    };
    device->sw_vis_ro_bgl = wgpuDeviceCreateBindGroupLayout(device->device, &sw_vis_ro_bgl_desc);

    if (device->sw_vis_rw_bgl)
    {
        const WGPUPipelineLayoutDescriptor rw_rt_desc = {
            .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&rt_chain),
            .label = { .data = "Hybrid Bindless + SW Vis RW Layout", .length = WGPU_STRLEN },
            .bindGroupLayoutCount = 1u,
            .bindGroupLayouts = &device->sw_vis_rw_bgl,
            .immediateSize = Device::root_immediate_size,
        };
        device->sw_vis_rw_pipeline_layout = wgpuDeviceCreatePipelineLayout(device->device, &rw_rt_desc);

        const WGPUPipelineLayoutDescriptor rw_no_rt_desc = {
            .nextInChain = nullptr,
            .label = { .data = "SW Vis RW Layout (No ResourceTable)", .length = WGPU_STRLEN },
            .bindGroupLayoutCount = 1u,
            .bindGroupLayouts = &device->sw_vis_rw_bgl,
            .immediateSize = Device::root_immediate_size,
        };
        device->sw_vis_rw_pipeline_layout_no_rt = wgpuDeviceCreatePipelineLayout(device->device, &rw_no_rt_desc);
    }
    if (device->sw_vis_ro_bgl)
    {
        const WGPUPipelineLayoutDescriptor ro_rt_desc = {
            .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&rt_chain),
            .label = { .data = "Hybrid Bindless + SW Vis RO Layout", .length = WGPU_STRLEN },
            .bindGroupLayoutCount = 1u,
            .bindGroupLayouts = &device->sw_vis_ro_bgl,
            .immediateSize = Device::root_immediate_size,
        };
        device->sw_vis_ro_pipeline_layout = wgpuDeviceCreatePipelineLayout(device->device, &ro_rt_desc);

        const WGPUPipelineLayoutDescriptor ro_no_rt_desc = {
            .nextInChain = nullptr,
            .label = { .data = "SW Vis RO Layout (No ResourceTable)", .length = WGPU_STRLEN },
            .bindGroupLayoutCount = 1u,
            .bindGroupLayouts = &device->sw_vis_ro_bgl,
            .immediateSize = Device::root_immediate_size,
        };
        device->sw_vis_ro_pipeline_layout_no_rt = wgpuDeviceCreatePipelineLayout(device->device, &ro_no_rt_desc);
    }

    const WGPUBufferDescriptor ind_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Indirect Dispatch Buffer", .length = WGPU_STRLEN },
        .usage = WGPUBufferUsage_Indirect | WGPUBufferUsage_CopyDst,
        .size = Device::indirect_dispatch_buffer_capacity,
        .mappedAtCreation = WGPU_FALSE,
    };
    device->indirect_dispatch_buffer = wgpuDeviceCreateBuffer(device->device, &ind_desc);

    bool populated_device_name = false;
    WGPUAdapterInfo adapter_info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(device->adapter, &adapter_info) == WGPUStatus_Success)
    {
        const WGPUStringView name_view =
            (adapter_info.device.data && adapter_info.device.length != 0) ? adapter_info.device : adapter_info.description;
        if (name_view.data)
        {
            const size_t raw_len = (name_view.length == WGPU_STRLEN) ? strlen(name_view.data) : name_view.length;
            if (raw_len > 0)
            {
                const size_t copy_len = (raw_len < sizeof(device->device_name) - 1) ? raw_len : (sizeof(device->device_name) - 1);
                memcpy(device->device_name, name_view.data, copy_len);
                device->device_name[copy_len] = '\0';
                populated_device_name = true;
            }
        }
        if (device->has_subgroups)
        {
            device->subgroup_min_size = adapter_info.subgroupMinSize;
            device->subgroup_max_size = adapter_info.subgroupMaxSize;
        }
        wgpuAdapterInfoFreeMembers(adapter_info);
    }
    if (!populated_device_name)
    {
        snprintf(device->device_name, sizeof(device->device_name), "Dawn WebGPU");
    }
    device->caps.device_name = device->device_name;
    device->caps.root_alignment = 16;
    device->caps.texture_heap_alignment = 256;
    device->caps.max_push_data_size = 256;
    device->caps.timestamp_period_ns = 1.0f;
    device->caps.storage_push_constant16 = false;
    device->caps.storage_root16 = false;
    device->caps.descriptor_buffer_fallback = false;

#if !defined(__EMSCRIPTEN__)
    const char* max_frames_str = getenv("NOGRAPHICSAPI_MAX_FRAMES");
    if (max_frames_str)
    {
        device->max_frames = static_cast<uint64>(strtoull(max_frames_str, nullptr, 10));
    }
#endif

    return {.device = device, .error = Error::none};
}

void destroy_device(Device* device) noexcept
{
    if (!device) return;
    wait_idle(device);

    if (device->swapchain.current_view) wgpuTextureViewRelease(device->swapchain.current_view);
    if (device->swapchain.current_texture.texture) wgpuTextureRelease(device->swapchain.current_texture.texture);
    if (device->swapchain.surface) wgpuSurfaceRelease(device->swapchain.surface);

    for (uint32 i = 0; i < Device::shader_module_cache_size; ++i)
    {
        if (device->shader_module_cache[i].module)
        {
            wgpuShaderModuleRelease(device->shader_module_cache[i].module);
            device->shader_module_cache[i] = {};
        }
    }
    for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
    {
        if (device->resource_table_cache[i].table)
        {
            release_resource_table_cache_entry(&device->resource_table_cache[i], true);
        }
    }
    if (device->resource_table)
    {
        wgpuResourceTableDestroy(device->resource_table);
        wgpuResourceTableRelease(device->resource_table);
    }
#if defined(__wasm32__)
    if (device->page_table_buffer)
    {
        wgpuBufferDestroy(device->page_table_buffer);
        wgpuBufferRelease(device->page_table_buffer);
        device->page_table_buffer = nullptr;
    }
#endif
    if (device->default_pipeline_layout) wgpuPipelineLayoutRelease(device->default_pipeline_layout);
    if (device->default_pipeline_layout_no_rt) wgpuPipelineLayoutRelease(device->default_pipeline_layout_no_rt);
    if (device->sw_vis_rw_pipeline_layout) wgpuPipelineLayoutRelease(device->sw_vis_rw_pipeline_layout);
    if (device->sw_vis_ro_pipeline_layout) wgpuPipelineLayoutRelease(device->sw_vis_ro_pipeline_layout);
    if (device->sw_vis_rw_pipeline_layout_no_rt) wgpuPipelineLayoutRelease(device->sw_vis_rw_pipeline_layout_no_rt);
    if (device->sw_vis_ro_pipeline_layout_no_rt) wgpuPipelineLayoutRelease(device->sw_vis_ro_pipeline_layout_no_rt);
    if (device->sw_vis_rw_bgl) wgpuBindGroupLayoutRelease(device->sw_vis_rw_bgl);
    if (device->sw_vis_ro_bgl) wgpuBindGroupLayoutRelease(device->sw_vis_ro_bgl);
    if (device->indirect_dispatch_buffer)
    {
        wgpuBufferDestroy(device->indirect_dispatch_buffer);
        wgpuBufferRelease(device->indirect_dispatch_buffer);
        device->indirect_dispatch_buffer = nullptr;
    }

    if (device->queues)
    {
        if (device->queues[0].queue) wgpuQueueRelease(device->queues[0].queue);
        delete[] device->queues;
        device->queues = nullptr;
    }

    if (device->device)
    {
        wgpuDeviceDestroy(device->device);
        wgpuDeviceRelease(device->device);
    }
    if (device->adapter) wgpuAdapterRelease(device->adapter);
    if (device->instance) wgpuInstanceRelease(device->instance);

    delete device;
}

static void retire_completed(TimelineSemaphore* sem) noexcept
{
    if (!sem) return;
    const uint64 completed = __atomic_load_n(&sem->completed_value, __ATOMIC_ACQUIRE);
    while (sem->pending_head < sem->pending_tail)
    {
        const PendingPoint& p = sem->pending[sem->pending_head % TimelineSemaphore::max_pending];
        if (p.value <= completed)
        {
            sem->pending_head++;
        }
        else
        {
            break;
        }
    }
}

static void flush_deferred_submits_locked(Device* device) noexcept;

TimelineSemaphore* create_timeline_semaphore(Device* device, uint64 initial_value) noexcept
{
    assert(device);
    TimelineSemaphore* sem = new TimelineSemaphore{};
    sem->device = device;
    sem->completed_value = initial_value;
    sem->last_submitted_value = initial_value;
    return sem;
}

void destroy_timeline_semaphore(TimelineSemaphore* semaphore) noexcept
{
    if (!semaphore) return;
    if (semaphore->device && semaphore->device->instance)
    {
        Device* device = semaphore->device;
        device->submit_lock.lock();
        wgpuInstanceProcessEvents(device->instance);
        retire_completed(semaphore);
        const bool has_pending = semaphore->pending_tail > semaphore->pending_head;
        const WGPUFuture newest_future = has_pending
            ? semaphore->pending[(semaphore->pending_tail - 1) % TimelineSemaphore::max_pending].future
            : WGPUFuture{};
        device->submit_lock.unlock();
        if (has_pending && newest_future.id != 0)
        {
            WGPUFutureWaitInfo wait_info = { .future = newest_future, .completed = WGPU_FALSE };
            (void)wgpuInstanceWaitAny(device->instance, 1, &wait_info, UINT64_MAX);
        }
        wgpuInstanceProcessEvents(device->instance);
    }
    delete semaphore;
}

uint64 timeline_completed_value(const TimelineSemaphore* semaphore) noexcept
{
    if (!semaphore || !semaphore->device) return 0;
    TimelineSemaphore* sem = const_cast<TimelineSemaphore*>(semaphore);
    sem->device->submit_lock.lock();
    wgpuInstanceProcessEvents(sem->device->instance);
    retire_completed(sem);
    const uint64 val = __atomic_load_n(&sem->completed_value, __ATOMIC_RELAXED);
    sem->device->submit_lock.unlock();
    return val;
}

void wait_timeline(TimelinePoint point) noexcept
{
    TimelineSemaphore* sem = point.semaphore;
    if (!sem || !sem->device) return;
    Device* device = sem->device;

    if (__atomic_load_n(&sem->completed_value, __ATOMIC_ACQUIRE) >= point.value)
    {
        sync_readback_heaps(device, sem, point.value);
        return;
    }

#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    uint32 spin_count = 0;
#endif
    while (__atomic_load_n(&sem->completed_value, __ATOMIC_ACQUIRE) < point.value)
    {
        WGPUFuture future_to_wait = {};
        bool has_future = false;

        device->submit_lock.lock();
        wgpuInstanceProcessEvents(device->instance);
        retire_completed(sem);

        if (__atomic_load_n(&sem->completed_value, __ATOMIC_ACQUIRE) >= point.value)
        {
            device->submit_lock.unlock();
            break;
        }

        for (uint32 i = sem->pending_head; i < sem->pending_tail; ++i)
        {
            const uint32 slot = i % TimelineSemaphore::max_pending;
            if (sem->pending[slot].value >= point.value)
            {
                future_to_wait = sem->pending[slot].future;
                has_future = true;
                break;
            }
        }

        device->submit_lock.unlock();

        if (has_future)
        {
            if (future_to_wait.id == 0)
            {
                break;
            }
            WGPUFutureWaitInfo wait_info = {
                .future = future_to_wait,
                .completed = WGPU_FALSE,
            };
            const WGPUWaitStatus wait_status = wgpuInstanceWaitAny(device->instance, 1, &wait_info, UINT64_MAX);
            wgpuInstanceProcessEvents(device->instance);

            device->submit_lock.lock();
            retire_completed(sem);
            device->submit_lock.unlock();

            if (wait_status != WGPUWaitStatus_Success)
            {
                break;
            }
        }
        else
        {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
            break;
#else
            if (++spin_count < 64)
            {
#if defined(__x86_64__) || defined(_M_X64)
                __builtin_ia32_pause();
#elif defined(__aarch64__) || defined(_M_ARM64)
                asm volatile("yield");
#endif
            }
            else
            {
#if defined(_WIN32)
                SwitchToThread();
#elif !defined(__EMSCRIPTEN__)
                sched_yield();
#endif
                spin_count = 0;
            }
#endif
        }
    }

    sync_readback_heaps(device, sem, point.value);
}

void wait_idle(Device* device) noexcept
{
    if (!device || !device->queues || !device->queues[0].queue || !device->instance) return;

    const WGPUQueueWorkDoneCallbackInfo cb_info = {
        .nextInChain = nullptr,
        .mode = WGPUCallbackMode_AllowProcessEvents,
        .callback = on_idle_work_done,
        .userdata1 = nullptr,
        .userdata2 = nullptr,
    };

    device->submit_lock.lock();
    const WGPUFuture idle_future = wgpuQueueOnSubmittedWorkDone(device->queues[0].queue, cb_info);
    device->submit_lock.unlock();

    if (idle_future.id != 0)
    {
        WGPUFutureWaitInfo wait_info = { .future = idle_future, .completed = WGPU_FALSE };
        (void)wgpuInstanceWaitAny(device->instance, 1, &wait_info, UINT64_MAX);
    }
    wgpuInstanceProcessEvents(device->instance);
    sync_readback_heaps(device, nullptr, 0);
}

CommandPool* create_command_pool(Device* device, uint32 queue_index) noexcept
{
    assert(device);
    CommandPool* pool = new CommandPool{};
    pool->device = device;
    pool->queue_index = queue_index;
    return pool;
}

void destroy_command_pool(CommandPool* pool) noexcept
{
    if (!pool) return;
    if (pool->scratch_buffer)
    {
        wgpuBufferDestroy(pool->scratch_buffer);
        wgpuBufferRelease(pool->scratch_buffer);
        pool->scratch_buffer = nullptr;
    }
    CommandBuffer* current = pool->first;
    while (current)
    {
        CommandBuffer* next = current->next;
        release_command_buffer_rw_state(current, true);
        if (current->timestamp_readback_buffer)
        {
            wgpuBufferDestroy(current->timestamp_readback_buffer);
            wgpuBufferRelease(current->timestamp_readback_buffer);
        }
        if (current->timestamp_resolve_buffer)
        {
            wgpuBufferDestroy(current->timestamp_resolve_buffer);
            wgpuBufferRelease(current->timestamp_resolve_buffer);
        }
        if (current->timestamp_query_set)
        {
            wgpuQuerySetDestroy(current->timestamp_query_set);
            wgpuQuerySetRelease(current->timestamp_query_set);
        }
        if (current->timestamp_records) free(current->timestamp_records);
        if (current->readback_ranges) free(current->readback_ranges);
        if (current->recorded) wgpuCommandBufferRelease(current->recorded);
        if (current->encoder) wgpuCommandEncoderRelease(current->encoder);
        delete current;
        current = next;
    }
    delete pool;
}

void reset_command_pool(CommandPool* pool) noexcept
{
    assert(pool);
    for (CommandBuffer* cb = pool->first; cb; cb = cb->next)
    {
        cb->referenced_heap_count = 0;
        cb->timestamp_count = 0;
        cb->hw_timestamp_count = 0;
        cb->pending_begin_ts_record = 0xFFFFFFFFu;
        cb->last_pass_end_ts_query = 0xFFFFFFFFu;
        cb->prev_end_ts_query = 0xFFFFFFFFu;
        cb->readback_range_count = 0;
        release_command_buffer_rw_state(cb, false);
        if (cb->recorded)
        {
            wgpuCommandBufferRelease(cb->recorded);
            cb->recorded = nullptr;
        }
        if (cb->encoder)
        {
            wgpuCommandEncoderRelease(cb->encoder);
            cb->encoder = nullptr;
        }
        cb->render_pass = nullptr;
        cb->compute_pass = nullptr;
        cb->pass_has_dispatched = false;
        cb->encoder_has_shader_writes = false;
        cb->indirect_dispatch_cache_valid = false;
        cb->indirect_dispatch_src_buffer = nullptr;
        reset_pass_binding_state(cb);
        reset_render_pipeline_state(cb);
        cb->current_pso = nullptr;
        cb->active_texture_heap = nullptr;
        cb->active_sampler_heap = nullptr;
        cb->active_sw_vis_buffer = nullptr;
        cb->recording = false;
        cb->ended = false;
        cb->submitted = false;
        cb->acquired = false;
    }
    pool->next_buffer = pool->first;
}

CommandBuffer* begin_commands(CommandPool* pool) noexcept
{
    assert(pool);
    CommandBuffer* commands = nullptr;
    if (pool->next_buffer)
    {
        commands = pool->next_buffer;
        pool->next_buffer = pool->next_buffer->next;
    }
    else
    {
        commands = new CommandBuffer{};
        commands->device = pool->device;
        commands->pool = pool;
        if (!pool->first) pool->first = commands;
        if (pool->last) pool->last->next = commands;
        pool->last = commands;
    }

    commands->current_pso = nullptr;
    commands->active_texture_heap = nullptr;
    commands->active_sampler_heap = nullptr;
    commands->active_sw_vis_buffer = nullptr;
    commands->pass_has_dispatched = false;
    commands->encoder_has_shader_writes = false;
    commands->indirect_dispatch_cache_valid = false;
    commands->indirect_dispatch_src_buffer = nullptr;
    release_command_buffer_rw_state(commands, false);
    reset_pass_binding_state(commands);
    reset_render_pipeline_state(commands);
    commands->recording = true;
    commands->ended = false;
    commands->submitted = false;
    commands->acquired = false;
    commands->timestamp_count = 0;
    commands->hw_timestamp_count = 0;
    commands->pending_begin_ts_record = 0xFFFFFFFFu;
    commands->last_pass_end_ts_query = 0xFFFFFFFFu;
    commands->prev_end_ts_query = 0xFFFFFFFFu;

    const WGPUCommandEncoderDescriptor enc_desc = {
        .nextInChain = nullptr,
        .label = { .data = "CommandBuffer Encoder", .length = WGPU_STRLEN },
    };
    commands->encoder = wgpuDeviceCreateCommandEncoder(pool->device->device, &enc_desc);
    return commands;
}

void end_commands(CommandBuffer* commands) noexcept
{
    assert(commands && commands->recording && !commands->ended);
    if (commands->render_pass)
    {
        wgpuRenderPassEncoderEnd(commands->render_pass);
        wgpuRenderPassEncoderRelease(commands->render_pass);
        commands->render_pass = nullptr;
        reset_pass_binding_state(commands);
        reset_render_pipeline_state(commands);
    }
    end_active_compute_pass(commands);
    if (commands->hw_timestamp_count > 1u && commands->timestamp_query_set &&
        commands->timestamp_resolve_buffer && commands->timestamp_readback_buffer)
    {
        if (commands->prev_end_ts_query != 0xFFFFFFFFu)
        {
            for (uint32 i = 0; i < commands->timestamp_count; ++i)
            {
                if (commands->timestamp_records[i].query_index == 0xFFFFFFFFu)
                {
                    commands->timestamp_records[i].query_index = commands->prev_end_ts_query;
                }
            }
        }
        const uint32 resolve_count = commands->hw_timestamp_count - 1u;
        const uint64 resolve_bytes = static_cast<uint64>(resolve_count) * sizeof(uint64);
        wgpuCommandEncoderResolveQuerySet(commands->encoder, commands->timestamp_query_set, 1u,
                                         resolve_count, commands->timestamp_resolve_buffer, 0u);
        wgpuCommandEncoderCopyBufferToBuffer(commands->encoder, commands->timestamp_resolve_buffer, 0u,
                                             commands->timestamp_readback_buffer, 0u, resolve_bytes);
    }
    const WGPUCommandBufferDescriptor buf_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Recorded Commands", .length = WGPU_STRLEN },
    };
    commands->recorded = wgpuCommandEncoderFinish(commands->encoder, &buf_desc);
    wgpuCommandEncoderRelease(commands->encoder);
    commands->encoder = nullptr;
    commands->recording = false;
    commands->ended = true;
}

SwapchainFrame acquire(CommandBuffer* commands) noexcept
{
    assert(commands && commands->recording && !commands->render_pass);
    Device* device = commands->device;
    assert(device && device->swapchain.surface && !device->acquired);

    const uint32x2 extent = get_drawable_extent(device);
    if (!extent.x || !extent.y) return {};

    if (!device->swapchain.configured || device->swapchain.width != extent.x || device->swapchain.height != extent.y)
    {
        configure_surface_internal(device, extent.x, extent.y);
    }

    wgpuSurfaceGetCurrentTexture(device->swapchain.surface, &device->swapchain.current_texture);
    if (device->swapchain.current_texture.status == WGPUSurfaceGetCurrentTextureStatus_Outdated)
    {
        configure_surface_internal(device, extent.x, extent.y);
        wgpuSurfaceGetCurrentTexture(device->swapchain.surface, &device->swapchain.current_texture);
    }

    if (device->swapchain.current_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        device->swapchain.current_texture.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal)
    {
        if (device->swapchain.current_texture.texture)
        {
            wgpuTextureRelease(device->swapchain.current_texture.texture);
            device->swapchain.current_texture.texture = nullptr;
        }
        return {};
    }

    const WGPUTextureViewDescriptor view_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Swapchain View", .length = WGPU_STRLEN },
        .format = device->swapchain.format,
        .dimension = WGPUTextureViewDimension_2D,
        .baseMipLevel = 0,
        .mipLevelCount = 1,
        .baseArrayLayer = 0,
        .arrayLayerCount = 1,
        .aspect = WGPUTextureAspect_All,
        .usage = WGPUTextureUsage_RenderAttachment,
    };
    device->swapchain.current_view = wgpuTextureCreateView(device->swapchain.current_texture.texture, &view_desc);
    device->swapchain.render_view.view = device->swapchain.current_view;
    device->swapchain.render_view.texture = device->swapchain.current_texture.texture;
    device->swapchain.render_view.format = device->swapchain_format;

    device->acquired = commands;
    commands->acquired = true;
    device->swapchain.acquired = true;

    return {.render_view = &device->swapchain.render_view, .extent = extent};
}

static inline uint64 get_monotonic_timestamp_ns() noexcept
{
    static uint64 last_ts = 0;
#if defined(__APPLE__)
    uint64 ts = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#elif defined(_WIN32)
    LARGE_INTEGER count, freq;
    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&freq);
    uint64 ts = static_cast<uint64>((static_cast<double>(count.QuadPart) / freq.QuadPart) * 1e9);
#else
    struct timespec ts_spec;
    clock_gettime(CLOCK_MONOTONIC, &ts_spec);
    uint64 ts = static_cast<uint64>(ts_spec.tv_sec) * 1000000000ull + static_cast<uint64>(ts_spec.tv_nsec);
#endif
    if (ts <= last_ts) ts = last_ts + 1;
    last_ts = ts;
    return ts;
}

static void sync_cpu_heap(WGPUQueue queue, GpuHeapOwner* heap) noexcept
{
    if (!heap || !heap->buffer || !heap->cpu_shadow || !heap->synced_snapshot || heap->byte_count == 0) return;
    constexpr uint64 sync_chunk_size = 256;
    const uint64 total_size = heap->byte_count;
    const byte* cpu_ptr = heap->cpu_shadow;
    byte* sync_ptr = heap->synced_snapshot;
    uint64 offset = 0;
    while (offset < total_size)
    {
        while (offset < total_size)
        {
            if (total_size - offset >= 4096 && memcmp(cpu_ptr + offset, sync_ptr + offset, 4096) == 0)
            {
                offset += 4096;
                continue;
            }
            const uint64 chunk = (total_size - offset < sync_chunk_size) ? (total_size - offset) : sync_chunk_size;
            if (memcmp(cpu_ptr + offset, sync_ptr + offset, static_cast<size_t>(chunk)) != 0) break;
            offset += chunk;
        }
        if (offset >= total_size) break;
        const uint64 dirty_start = offset;
        uint64 dirty_end = offset;
        while (offset < total_size)
        {
            const uint64 chunk = (total_size - offset < sync_chunk_size) ? (total_size - offset) : sync_chunk_size;
            if (memcmp(cpu_ptr + offset, sync_ptr + offset, static_cast<size_t>(chunk)) == 0) break;
            offset += chunk;
            dirty_end = offset;
        }
        const uint64 up_off = dirty_start & ~3ull;
        uint64 up_end = (dirty_end + 3ull) & ~3ull;
        if (up_end > heap->aligned_size) up_end = heap->aligned_size;
        const uint64 up_size = up_end - up_off;
        if (up_size > 0)
        {
            wgpuQueueWriteBuffer(queue, heap->buffer, up_off, cpu_ptr + up_off, static_cast<size_t>(up_size));
            memcpy(sync_ptr + up_off, cpu_ptr + up_off, static_cast<size_t>(up_size));
        }
    }
}

static void execute_submit_internal(Device* device, Span<CommandBuffer* const> commands, const TimelinePoint& completion, uint32 queue_index) noexcept
{
    Queue& cur_queue = device->queues[queue_index];
    if (!device->has_persistent_map)
    {
        device->heap_lock.lock();
        for (GpuHeapOwner* heap = device->cpu_visible_heaps; heap != nullptr; heap = heap->next)
        {
            sync_cpu_heap(cur_queue.queue, heap);
        }
        device->heap_lock.unlock();
    }

    uint32 total_referenced = 0;
    for (size_t i = 0; i < commands.size; ++i)
    {
        total_referenced += commands.data[i]->referenced_heap_count;
    }

    for (size_t i = 0; i < commands.size; ++i)
    {
        CommandBuffer* cb = commands.data[i];
        for (uint32 r = 0; r < cb->readback_range_count; ++r)
        {
            const ReadbackRange& range = cb->readback_ranges[r];
            GpuHeapOwner* heap = range.heap;
            if (!heap || heap->memory != MemoryType::readback) continue;
            heap->last_writer_semaphore = completion.semaphore;
            heap->last_writer_value = completion.value;
            heap->pending_readback_sync = true;
            if (heap->pending_range_count > 0)
            {
                ReadbackRange& last = heap->pending_ranges[heap->pending_range_count - 1];
                if (last.offset + last.size == range.offset)
                {
                    last.size += range.size;
                    continue;
                }
            }
            if (heap->pending_range_count == heap->pending_range_capacity)
            {
                const uint32 new_cap = heap->pending_range_capacity == 0 ? 32 : heap->pending_range_capacity * 2;
                ReadbackRange* new_ranges = static_cast<ReadbackRange*>(malloc(new_cap * sizeof(ReadbackRange)));
                if (heap->pending_ranges)
                {
                    memcpy(new_ranges, heap->pending_ranges, heap->pending_range_count * sizeof(ReadbackRange));
                    free(heap->pending_ranges);
                }
                heap->pending_ranges = new_ranges;
                heap->pending_range_capacity = new_cap;
            }
            heap->pending_ranges[heap->pending_range_count++] = range;
        }
    }

    if (total_referenced > 0)
    {
        for (size_t i = 0; i < commands.size; ++i)
        {
            CommandBuffer* cb = commands.data[i];
            for (uint32 h = 0; h < cb->referenced_heap_count; ++h)
            {
                GpuHeapOwner* heap = cb->referenced_heaps[h];
                if (heap && heap->memory == MemoryType::readback)
                {
                    heap->last_writer_semaphore = completion.semaphore;
                    heap->last_writer_value = completion.value;
                    heap->pending_readback_sync = true;
                }
            }
        }
    }
    else
    {
        for (GpuHeapOwner* heap = device->readback_heaps; heap != nullptr; heap = heap->readback_next)
        {
            heap->last_writer_semaphore = completion.semaphore;
            heap->last_writer_value = completion.value;
            heap->pending_readback_sync = true;
        }
    }

    WGPUCommandBuffer native_stack[64] = {};
    WGPUCommandBuffer* native_buffers = commands.size <= 64 ? native_stack :
        static_cast<WGPUCommandBuffer*>(malloc(commands.size * sizeof(WGPUCommandBuffer)));
    for (size_t i = 0; i < commands.size; ++i)
    {
        assert(commands.data[i]->ended && commands.data[i]->recorded);
        native_buffers[i] = commands.data[i]->recorded;
        CommandBuffer* cb = commands.data[i];
        cb->submitted = true;
        for (uint32 j = 0; j < cb->timestamp_count; ++j)
        {
            cb->timestamp_records[j].recorded_time = get_monotonic_timestamp_ns();
        }
    }

    wgpuQueueSubmit(cur_queue.queue, commands.size, native_buffers);
    if (native_buffers != native_stack)
    {
        free(native_buffers);
    }

    if (completion.semaphore)
    {
        TimelineSemaphore* sem = completion.semaphore;
        sem->last_submitted_value = completion.value;
        while (sem->pending_tail - sem->pending_head >= TimelineSemaphore::max_pending)
        {
            const uint32 oldest_slot = sem->pending_head % TimelineSemaphore::max_pending;
            const uint32 head_before = sem->pending_head;
            wait_timeline({.semaphore = sem, .value = sem->pending[oldest_slot].value});
            retire_completed(sem);
            if (sem->pending_head == head_before)
            {
                sem->pending_head++;
            }
        }
        assert(sem->pending_tail - sem->pending_head < TimelineSemaphore::max_pending);
        const uint32 slot_index = sem->pending_tail++ % TimelineSemaphore::max_pending;
        PendingPoint& point = sem->pending[slot_index];
        point.value = completion.value;

        const WGPUQueueWorkDoneCallbackInfo cb_info = {
            .nextInChain = nullptr,
            .mode = WGPUCallbackMode_AllowProcessEvents,
            .callback = on_timeline_work_done,
            .userdata1 = sem,
            .userdata2 = reinterpret_cast<void*>(static_cast<uintptr>(completion.value)),
        };
        point.future = wgpuQueueOnSubmittedWorkDone(cur_queue.queue, cb_info);
    }
}

static void flush_deferred_submits_locked(Device* device) noexcept
{
    bool progressed = true;
    while (progressed)
    {
        progressed = false;
        for (uint32 d = 0; d < device->deferred_submit_count; ++d)
        {
            DeferredSubmit& def = device->deferred_submits[d];
            if (!def.active) continue;

            bool ready = true;
            for (uint32 w = 0; w < def.wait_count; ++w)
            {
                const TimelinePoint& wait_pt = def.waits_storage[w];
                if (wait_pt.semaphore && wait_pt.semaphore->last_submitted_value < wait_pt.value)
                {
                    ready = false;
                    break;
                }
            }
            if (ready)
            {
                def.active = false;
                Span<CommandBuffer* const> cmd_span = {def.commands_storage, def.command_count};
                execute_submit_internal(device, cmd_span, def.completion, def.queue_index);
                progressed = true;
            }
        }
    }

    while (device->deferred_submit_count > 0 && !device->deferred_submits[device->deferred_submit_count - 1].active)
    {
        device->deferred_submit_count--;
    }
}

void submit(Device* device, const SubmitDesc& desc, uint32 queue_index) noexcept
{
    assert(device && queue_index < device->caps.queue_count);

    device->submit_lock.lock();

    bool must_defer = false;
    for (size_t w = 0; w < desc.waits.size; ++w)
    {
        const TimelinePoint& wait_pt = desc.waits.data[w];
        if (wait_pt.semaphore && wait_pt.semaphore->last_submitted_value < wait_pt.value)
        {
            must_defer = true;
            break;
        }
    }

    if (must_defer)
    {
        assert(device->deferred_submit_count < Device::max_deferred_submits);
        DeferredSubmit& def = device->deferred_submits[device->deferred_submit_count++];
        def.command_count = static_cast<uint32>(desc.commands.size);
        for (size_t i = 0; i < desc.commands.size && i < 64; ++i)
        {
            def.commands_storage[i] = desc.commands.data[i];
        }
        def.wait_count = static_cast<uint32>(desc.waits.size);
        for (size_t i = 0; i < desc.waits.size && i < 8; ++i)
        {
            def.waits_storage[i] = desc.waits.data[i];
        }
        def.completion = desc.completion;
        def.queue_index = queue_index;
        def.active = true;

        device->submit_lock.unlock();
        return;
    }

    execute_submit_internal(device, desc.commands, desc.completion, queue_index);
    flush_deferred_submits_locked(device);
    device->submit_lock.unlock();
}

void submit_and_present(Device* device, const SubmitDesc& desc) noexcept
{
    assert(device && device->swapchain.acquired && device->acquired);
    bool found = false;
    for (size_t i = 0; i < desc.commands.size; ++i)
    {
        if (desc.commands.data[i] == device->acquired)
        {
            found = true;
            break;
        }
    }
    assert(found && "Acquired command buffer must be included in submit_and_present");

    submit(device, desc, 0);

#if !defined(__EMSCRIPTEN__)
    wgpuSurfacePresent(device->swapchain.surface);
#endif

    if (device->swapchain.current_view)
    {
        wgpuTextureViewRelease(device->swapchain.current_view);
        device->swapchain.current_view = nullptr;
    }
    if (device->swapchain.current_texture.texture)
    {
        wgpuTextureRelease(device->swapchain.current_texture.texture);
        device->swapchain.current_texture.texture = nullptr;
    }

    device->swapchain.acquired = false;
    device->acquired->acquired = false;
    device->acquired = nullptr;
    device->swapchain.render_view = {};

#if !defined(__EMSCRIPTEN__)
    wgpuInstanceProcessEvents(device->instance);
    if (device->max_frames > 0 && ++device->presented_frames >= device->max_frames)
    {
        wait_idle(device);
        exit(0);
    }
#endif
}

static const WGPUPassTimestampWrites* attach_pass_timestamp_writes(
    CommandBuffer* commands, WGPUPassTimestampWrites& out_writes) noexcept
{
    if (!commands || !commands->timestamp_query_set || commands->timestamp_count == 0u ||
        commands->hw_timestamp_count == 0u ||
        commands->hw_timestamp_count + 2u > commands->timestamp_query_capacity)
    {
        return nullptr;
    }
    uint32 q_begin = WGPU_QUERY_SET_INDEX_UNDEFINED;
    if (commands->pending_begin_ts_record != 0xFFFFFFFFu)
    {
        q_begin = commands->hw_timestamp_count++;
        commands->timestamp_records[commands->pending_begin_ts_record].query_index = q_begin;
        if (commands->prev_end_ts_query == 0xFFFFFFFFu)
        {
            for (uint32 i = 0u; i < commands->pending_begin_ts_record; ++i)
            {
                if (commands->timestamp_records[i].query_index == 0xFFFFFFFFu)
                {
                    commands->timestamp_records[i].query_index = q_begin;
                }
            }
        }
        commands->pending_begin_ts_record = 0xFFFFFFFFu;
    }
    const uint32 q_end = commands->hw_timestamp_count++;
    commands->last_pass_end_ts_query = q_end;
    commands->prev_end_ts_query = q_end;
    out_writes = {
        .querySet = commands->timestamp_query_set,
        .beginningOfPassWriteIndex = q_begin,
        .endOfPassWriteIndex = q_end,
    };
    return &out_writes;
}

void begin_render_pass(CommandBuffer* commands, const RenderingDesc& desc, RenderingFlags flags) noexcept
{
    assert(commands && commands->recording && !commands->render_pass);
    commands->current_pso = nullptr;
    end_active_compute_pass(commands);

    const bool resuming = (static_cast<uint32>(flags) & static_cast<uint32>(RenderingFlags::resuming)) != 0;
    const bool suspending = (static_cast<uint32>(flags) & static_cast<uint32>(RenderingFlags::suspending)) != 0;

    WGPURenderPassColorAttachment color_attachments[8] = {};
    const size_t color_count = desc.colors.size < 8 ? desc.colors.size : 8;
    for (size_t i = 0; i < color_count; ++i)
    {
        const ColorAttachment& src = desc.colors.data[i];
        assert(src.render_view && src.render_view->view);
        color_attachments[i] = {
            .nextInChain = nullptr,
            .view = src.render_view->view,
            .depthSlice = WGPU_DEPTH_SLICE_UNDEFINED,
            .resolveTarget = nullptr,
            .loadOp = resuming ? WGPULoadOp_Load : ((src.load == LoadOp::load) ? WGPULoadOp_Load : WGPULoadOp_Clear),
            .storeOp = (suspending || src.store == StoreOp::store) ? WGPUStoreOp_Store : WGPUStoreOp_Discard,
            .clearValue = {
                .r = static_cast<double>(src.clear.x),
                .g = static_cast<double>(src.clear.y),
                .b = static_cast<double>(src.clear.z),
                .a = static_cast<double>(src.clear.w),
            },
        };
    }

    WGPURenderPassDepthStencilAttachment ds_attachment = {};
    bool has_ds = false;
    RenderView* ds_view = (desc.depth.render_view && desc.depth.render_view->view)
        ? desc.depth.render_view
        : ((desc.stencil.render_view && desc.stencil.render_view->view) ? desc.stencil.render_view : nullptr);
    if (ds_view)
    {
        has_ds = true;
        const TextureFormatInfo ds_info = get_texture_format_info(ds_view->format);
        ds_attachment.view = ds_view->view;
        if (ds_info.depth)
        {
            if (desc.depth.render_view && desc.depth.render_view->view)
            {
                ds_attachment.depthLoadOp = resuming ? WGPULoadOp_Load : ((desc.depth.load == LoadOp::load) ? WGPULoadOp_Load : WGPULoadOp_Clear);
                ds_attachment.depthStoreOp = (suspending || desc.depth.store == StoreOp::store) ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
                ds_attachment.depthClearValue = desc.depth.clear;
                ds_attachment.depthReadOnly = WGPU_FALSE;
            }
            else
            {
                ds_attachment.depthLoadOp = WGPULoadOp_Undefined;
                ds_attachment.depthStoreOp = WGPUStoreOp_Undefined;
                ds_attachment.depthReadOnly = WGPU_TRUE;
            }
        }
        else
        {
            ds_attachment.depthLoadOp = WGPULoadOp_Undefined;
            ds_attachment.depthStoreOp = WGPUStoreOp_Undefined;
            ds_attachment.depthReadOnly = WGPU_FALSE;
        }
        if (ds_info.stencil)
        {
            if (desc.stencil.render_view && desc.stencil.render_view->view)
            {
                ds_attachment.stencilLoadOp = resuming ? WGPULoadOp_Load : ((desc.stencil.load == LoadOp::load) ? WGPULoadOp_Load : WGPULoadOp_Clear);
                ds_attachment.stencilStoreOp = (suspending || desc.stencil.store == StoreOp::store) ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
                ds_attachment.stencilClearValue = desc.stencil.clear;
                ds_attachment.stencilReadOnly = WGPU_FALSE;
            }
            else
            {
                ds_attachment.stencilLoadOp = WGPULoadOp_Undefined;
                ds_attachment.stencilStoreOp = WGPUStoreOp_Undefined;
                ds_attachment.stencilReadOnly = WGPU_TRUE;
            }
        }
        else
        {
            ds_attachment.stencilLoadOp = WGPULoadOp_Undefined;
            ds_attachment.stencilStoreOp = WGPUStoreOp_Undefined;
            ds_attachment.stencilReadOnly = WGPU_FALSE;
        }
    }

    WGPUPassTimestampWrites pass_ts_writes = {};
    const WGPUPassTimestampWrites* pass_ts = attach_pass_timestamp_writes(commands, pass_ts_writes);
    const WGPURenderPassDescriptor pass_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Render Pass", .length = WGPU_STRLEN },
        .colorAttachmentCount = color_count,
        .colorAttachments = color_count ? color_attachments : nullptr,
        .depthStencilAttachment = has_ds ? &ds_attachment : nullptr,
        .occlusionQuerySet = nullptr,
        .timestampWrites = pass_ts,
    };

    commands->render_pass = wgpuCommandEncoderBeginRenderPass(commands->encoder, &pass_desc);
    reset_pass_binding_state(commands);
    reset_render_pipeline_state(commands);
}

void end_render_pass(CommandBuffer* commands) noexcept
{
    assert(commands && commands->render_pass);
    wgpuRenderPassEncoderEnd(commands->render_pass);
    wgpuRenderPassEncoderRelease(commands->render_pass);
    commands->render_pass = nullptr;
    commands->current_pso = nullptr;
    reset_pass_binding_state(commands);
    reset_render_pipeline_state(commands);
}

void set_viewport(CommandBuffer* commands, const Viewport& viewport) noexcept
{
    assert(commands);
    if (commands->render_pass)
    {
        wgpuRenderPassEncoderSetViewport(commands->render_pass, viewport.x, viewport.y, viewport.width, viewport.height,
                                         viewport.min_depth, viewport.max_depth);
    }
}

void set_scissor(CommandBuffer* commands, const Scissor& scissor) noexcept
{
    assert(commands);
    if (commands->render_pass)
    {
        const uint32 x = scissor.x < 0 ? 0 : static_cast<uint32>(scissor.x);
        const uint32 y = scissor.y < 0 ? 0 : static_cast<uint32>(scissor.y);
        wgpuRenderPassEncoderSetScissorRect(commands->render_pass, x, y, scissor.width, scissor.height);
    }
}

void set_depth_stencil(CommandBuffer* commands, const DepthStencilState& state) noexcept
{
    assert(commands);
    commands->depth_stencil_state = state;
    commands->depth_stencil_dirty = true;
    if (commands->render_pass)
    {
        wgpuRenderPassEncoderSetStencilReference(commands->render_pass, state.front.reference);
    }
}

static bool wgsl_contains_token(ByteSpan code, const char* token) noexcept
{
    if (!code.data || code.size == 0 || !token) return false;
    const size_t tlen = strlen(token);
    if (tlen == 0 || code.size < tlen) return false;
    const char* data = reinterpret_cast<const char*>(code.data);
    for (size_t i = 0; i + tlen <= code.size; ++i)
    {
        if (data[i] == token[0] && memcmp(data + i, token, tlen) == 0)
        {
            return true;
        }
    }
    return false;
}

static bool wgsl_uses_resource_table(ByteSpan code) noexcept
{
    return wgsl_contains_token(code, "getResource<") || wgsl_contains_token(code, "getResource(") ||
           wgsl_contains_token(code, "hasResource<") || wgsl_contains_token(code, "hasResource(");
}

static bool wgsl_uses_storage_textures(ByteSpan code) noexcept
{
    return wgsl_contains_token(code, "texture_storage_");
}

static bool wgsl_uses_rw_storage_buffers(ByteSpan code) noexcept
{
    return wgsl_contains_token(code, "storage_buffer<read_write>");
}

static bool wgsl_uses_group0_storage(ByteSpan code) noexcept
{
    return wgsl_contains_token(code, "atomic_vec2u_min_max") ||
           wgsl_contains_token(code, "@group(0) @binding(0)") ||
           wgsl_contains_token(code, "@binding(0) @group(0)") ||
           (wgsl_contains_token(code, "@group(0)") && wgsl_contains_token(code, "@binding(0)"));
}

static bool wgsl_uses_group0_storage_rw(ByteSpan code) noexcept
{
    return wgsl_contains_token(code, "atomic_vec2u_min_max") ||
           wgsl_contains_token(code, "var<storage, read_write>") ||
           wgsl_contains_token(code, "var<storage,read_write>");
}

struct CachedShaderModule
{
    WGPUShaderModule module = nullptr;
    bool uses_resource_table = false;
    bool uses_storage_textures = false;
    bool uses_rw_storage_buffers = false;
    bool uses_group0_storage = false;
    bool uses_group0_storage_rw = false;
};

static void hash_shader_code(ByteSpan code, uint64* out_lo, uint64* out_hi) noexcept
{
    uint64 h0 = 14695981039346656037ull ^ static_cast<uint64>(code.size);
    uint64 h1 = 0x9E3779B97F4A7C15ull ^ (static_cast<uint64>(code.size) * 0xBF58476D1CE4E5B9ull);
    const uint8* bytes = reinterpret_cast<const uint8*>(code.data);
    size_t i = 0;
    for (; i + 8 <= code.size; i += 8)
    {
        uint64 word = 0;
        memcpy(&word, bytes + i, sizeof(word));
        h0 = (h0 ^ word) * 1099511628211ull;
        h1 ^= word + 0x9E3779B97F4A7C15ull + (h1 << 6) + (h1 >> 2);
        h1 *= 0x94D049BB133111EBull;
    }
    for (; i < code.size; ++i)
    {
        const uint64 b = static_cast<uint64>(bytes[i]);
        h0 = (h0 ^ b) * 1099511628211ull;
        h1 = (h1 ^ (b + 0x517CC1B727220A95ull)) * 0x94D049BB133111EBull;
    }
    *out_lo = h0;
    *out_hi = h1;
}

static CachedShaderModule resolve_shader_module(Device* device, ByteSpan code, const char* label) noexcept
{
    if (!device || !code.data || code.size == 0) return {};

    uint64 hash_lo = 0;
    uint64 hash_hi = 0;
    hash_shader_code(code, &hash_lo, &hash_hi);

    device->shader_cache_lock.lock();
    for (uint32 i = 0; i < Device::shader_module_cache_size; ++i)
    {
        ShaderModuleCacheEntry& e = device->shader_module_cache[i];
        if (e.module && e.size == code.size && e.hash_lo == hash_lo && e.hash_hi == hash_hi)
        {
            e.last_used_tick = ++device->shader_module_tick;
            wgpuShaderModuleAddRef(e.module);
            const CachedShaderModule hit = {
                .module = e.module,
                .uses_resource_table = e.uses_resource_table,
                .uses_storage_textures = e.uses_storage_textures,
                .uses_rw_storage_buffers = e.uses_rw_storage_buffers,
                .uses_group0_storage = e.uses_group0_storage,
                .uses_group0_storage_rw = e.uses_group0_storage_rw,
            };
            device->shader_cache_lock.unlock();
            return hit;
        }
    }
    device->shader_cache_lock.unlock();

    WGPUShaderSourceWGSL source = {
        .chain = { .next = nullptr, .sType = WGPUSType_ShaderSourceWGSL },
        .code = { .data = reinterpret_cast<const char*>(code.data), .length = code.size },
    };
    const WGPUShaderModuleDescriptor desc = {
        .nextInChain = reinterpret_cast<WGPUChainedStruct*>(&source),
        .label = { .data = label, .length = WGPU_STRLEN },
    };
    const WGPUShaderModule created = wgpuDeviceCreateShaderModule(device->device, &desc);
    if (!created) return {};

    const bool uses_rt = wgsl_uses_resource_table(code);
    const bool uses_st = uses_rt && wgsl_uses_storage_textures(code);
    const bool uses_rw_buf = uses_rt && wgsl_uses_rw_storage_buffers(code);
    const bool uses_g0 = wgsl_uses_group0_storage(code);
    const bool uses_g0_rw = uses_g0 && wgsl_uses_group0_storage_rw(code);

    device->shader_cache_lock.lock();
    int32 free_slot = -1;
    uint32 lru_slot = 0;
    uint64 lru_tick = UINT64_MAX;
    for (uint32 i = 0; i < Device::shader_module_cache_size; ++i)
    {
        ShaderModuleCacheEntry& e = device->shader_module_cache[i];
        if (e.module && e.size == code.size && e.hash_lo == hash_lo && e.hash_hi == hash_hi)
        {
            e.last_used_tick = ++device->shader_module_tick;
            wgpuShaderModuleAddRef(e.module);
            const CachedShaderModule hit = {
                .module = e.module,
                .uses_resource_table = e.uses_resource_table,
                .uses_storage_textures = e.uses_storage_textures,
                .uses_rw_storage_buffers = e.uses_rw_storage_buffers,
                .uses_group0_storage = e.uses_group0_storage,
                .uses_group0_storage_rw = e.uses_group0_storage_rw,
            };
            device->shader_cache_lock.unlock();
            wgpuShaderModuleRelease(created);
            return hit;
        }
        if (!e.module && free_slot < 0)
        {
            free_slot = static_cast<int32>(i);
        }
        else if (e.module && e.last_used_tick < lru_tick)
        {
            lru_tick = e.last_used_tick;
            lru_slot = i;
        }
    }

    const uint32 slot = (free_slot >= 0) ? static_cast<uint32>(free_slot) : lru_slot;
    WGPUShaderModule evicted = nullptr;
    if (device->shader_module_cache[slot].module)
    {
        evicted = device->shader_module_cache[slot].module;
    }
    device->shader_module_cache[slot] = {
        .hash_lo = hash_lo,
        .hash_hi = hash_hi,
        .size = code.size,
        .last_used_tick = ++device->shader_module_tick,
        .module = created,
        .uses_resource_table = uses_rt,
        .uses_storage_textures = uses_st,
        .uses_rw_storage_buffers = uses_rw_buf,
        .uses_group0_storage = uses_g0,
        .uses_group0_storage_rw = uses_g0_rw,
    };
    wgpuShaderModuleAddRef(created);
    device->shader_cache_lock.unlock();

    if (evicted) wgpuShaderModuleRelease(evicted);
    return {
        .module = created,
        .uses_resource_table = uses_rt,
        .uses_storage_textures = uses_st,
        .uses_rw_storage_buffers = uses_rw_buf,
        .uses_group0_storage = uses_g0,
        .uses_group0_storage_rw = uses_g0_rw,
    };
}

static void collect_compute_writable_buffers(Device* device, StorageBufferList* out_buffers) noexcept
{
    if (!out_buffers) return;
    storage_buffer_list_clear(out_buffers, false);
    if (!device || !device->has_heterogeneous_resource_table) return;

    device->heap_lock.lock();
    const bool include_cpu_visible = (device->gpu_only_heap_count == 0);
    for (uint32 i = 1; i < Device::max_heaps; ++i)
    {
        GpuHeapOwner* h = device->heap_table[i];
        if (!h || !h->buffer) continue;
        if (h->memory == MemoryType::gpu_only || (include_cpu_visible && h->memory == MemoryType::cpu_visible))
        {
            storage_buffer_list_add_unique(out_buffers, h->buffer);
        }
    }
    device->heap_lock.unlock();
}

static bool heap_would_be_rw_in_compute(const CommandBuffer* commands, const GpuHeapOwner* owner) noexcept
{
    if (!commands || !commands->device || !owner || !owner->buffer) return false;
    if (!commands->device->has_heterogeneous_resource_table) return false;
    if (!commands->current_pso || !commands->current_pso->compute || !commands->current_pso->uses_rw_storage_buffers)
    {
        return false;
    }
    if (owner->memory == MemoryType::gpu_only) return true;
    if (owner->memory == MemoryType::cpu_visible)
    {
        return __atomic_load_n(&commands->device->gpu_only_heap_count, __ATOMIC_ACQUIRE) == 0;
    }
    return false;
}

static void ensure_pass_resource_table(CommandBuffer* commands, const PSO* pso) noexcept
{
    if (!commands || !pso || !pso->uses_resource_table) return;
    const TextureDescriptorHeap* tex_heap = commands->active_texture_heap;
    const SamplerDescriptorHeap* samp_heap = commands->active_sampler_heap;
    const uint64 cur_tex_gen = tex_heap ? __atomic_load_n(&tex_heap->generation, __ATOMIC_ACQUIRE) : 0;
    const uint64 cur_samp_gen = samp_heap ? __atomic_load_n(&samp_heap->generation, __ATOMIC_ACQUIRE) : 0;
    const uint64 cur_heap_gen = __atomic_load_n(&commands->device->heap_generation, __ATOMIC_ACQUIRE);
    const bool needs_rw_tex = (commands->compute_pass != nullptr) && pso->uses_storage_textures;
    const bool needs_rw_buf = (commands->compute_pass != nullptr) && pso->uses_rw_storage_buffers;
    if (commands->pass_resource_table_bound &&
        commands->pass_rt_tex_heap == tex_heap &&
        commands->pass_rt_samp_heap == samp_heap &&
        commands->pass_rt_tex_gen == cur_tex_gen &&
        commands->pass_rt_samp_gen == cur_samp_gen &&
        (!commands->compute_pass ||
         (commands->compute_pass_has_rw == needs_rw_tex &&
          (!needs_rw_buf || (commands->compute_pass_has_rw_buffers && commands->pass_rt_heap_gen == cur_heap_gen)))))
    {
        return;
    }
    if (commands->render_pass)
    {
        const ResolvedResourceTable resolved = resolve_resource_table(commands->device, tex_heap, samp_heap, nullptr);
        if (!resolved.table) return;
        wgpuRenderPassEncoderSetResourceTable(commands->render_pass, resolved.table);
        wgpuResourceTableRelease(resolved.table);
        commands->pass_resource_table_bound = true;
        commands->pass_rt_tex_heap = tex_heap;
        commands->pass_rt_samp_heap = samp_heap;
        commands->pass_rt_tex_gen = resolved.texture_generation;
        commands->pass_rt_samp_gen = resolved.sampler_generation;
        commands->pass_rt_heap_gen = cur_heap_gen;
    }
    else if (commands->compute_pass)
    {
        const bool can_bind_readonly_in_concurrent_pass =
            commands->compute_pass_is_concurrent && !commands->pass_resource_table_bound && !needs_rw_tex && !needs_rw_buf;
        if (commands->pass_has_dispatched && !can_bind_readonly_in_concurrent_pass)
        {
            end_active_compute_pass(commands, false);
            return;
        }
        if (commands->compute_rt_rw_table)
        {
            if (commands->device->has_heterogeneous_resource_table)
            {
                const WGPUTexture* old_textures = commands->compute_rt_rw_textures.overflow_textures
                    ? commands->compute_rt_rw_textures.overflow_textures
                    : commands->compute_rt_rw_textures.inline_textures;
                for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                {
                    wgpuComputePassEncoderSetResourceUsage(commands->compute_pass, commands->compute_rt_rw_table,
                                                           old_textures[i], WGPUResourceTableUsage_ReadOnly);
                }
                const WGPUBuffer* old_buffers = commands->compute_rt_rw_buffers.overflow_buffers
                    ? commands->compute_rt_rw_buffers.overflow_buffers
                    : commands->compute_rt_rw_buffers.inline_buffers;
                for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
                {
                    wgpuComputePassEncoderSetBufferUsage(commands->compute_pass, commands->compute_rt_rw_table,
                                                         old_buffers[i], WGPUResourceTableUsage_ReadOnly);
                }
            }
            release_command_buffer_rw_state(commands, false);
        }
        const ResolvedResourceTable resolved = resolve_resource_table(
            commands->device, tex_heap, samp_heap, needs_rw_tex ? &commands->compute_rt_rw_textures : nullptr);
        if (!resolved.table)
        {
            storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
            storage_buffer_list_clear(&commands->compute_rt_rw_buffers, false);
            commands->compute_pass_has_rw = false;
            commands->compute_pass_has_rw_buffers = false;
            return;
        }
        wgpuComputePassEncoderSetResourceTable(commands->compute_pass, resolved.table);
        if (commands->device->has_heterogeneous_resource_table)
        {
            if (needs_rw_tex && commands->compute_rt_rw_textures.count > 0)
            {
                const WGPUTexture* rw_textures = commands->compute_rt_rw_textures.overflow_textures
                    ? commands->compute_rt_rw_textures.overflow_textures
                    : commands->compute_rt_rw_textures.inline_textures;
                for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                {
                    wgpuComputePassEncoderSetResourceUsage(commands->compute_pass, resolved.table,
                                                           rw_textures[i], WGPUResourceTableUsage_WritableUnsynchronized);
                }
            }
            else
            {
                storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
            }
            if (needs_rw_buf)
            {
                collect_compute_writable_buffers(commands->device, &commands->compute_rt_rw_buffers);
                const WGPUBuffer* rw_buffers = commands->compute_rt_rw_buffers.overflow_buffers
                    ? commands->compute_rt_rw_buffers.overflow_buffers
                    : commands->compute_rt_rw_buffers.inline_buffers;
                for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
                {
                    wgpuComputePassEncoderSetBufferUsage(commands->compute_pass, resolved.table,
                                                         rw_buffers[i], WGPUResourceTableUsage_WritableUnsynchronized);
                }
            }
            else
            {
                storage_buffer_list_clear(&commands->compute_rt_rw_buffers, false);
            }
            if (commands->compute_rt_rw_textures.count > 0 || commands->compute_rt_rw_buffers.count > 0)
            {
                commands->compute_rt_rw_table = resolved.table;
                commands->compute_rt_rw_tex_gen = (commands->compute_rt_rw_textures.count > 0) ? resolved.texture_generation : 0;
                commands->compute_rt_rw_heap_gen = (commands->compute_rt_rw_buffers.count > 0) ? cur_heap_gen : 0;
                wgpuResourceTableAddRef(commands->compute_rt_rw_table);
            }
        }
        else
        {
            storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
            storage_buffer_list_clear(&commands->compute_rt_rw_buffers, false);
        }
        commands->compute_pass_has_rw = needs_rw_tex;
        commands->compute_pass_has_rw_buffers = needs_rw_buf;
        wgpuResourceTableRelease(resolved.table);
        commands->pass_resource_table_bound = true;
        commands->pass_rt_tex_heap = tex_heap;
        commands->pass_rt_samp_heap = samp_heap;
        commands->pass_rt_tex_gen = resolved.texture_generation;
        commands->pass_rt_samp_gen = resolved.sampler_generation;
        commands->pass_rt_heap_gen = cur_heap_gen;
    }
}

static void copy_entry_point(char* dst, size_t dst_size, const char* src) noexcept
{
    const char* name = (src && src[0] != '\0') ? src : "main";
    const size_t len = strlen(name);
    assert(len < dst_size);
    const size_t copy_len = (len < dst_size - 1) ? len : (dst_size - 1);
    memcpy(dst, name, copy_len);
    dst[copy_len] = '\0';
}

static DepthStencilKey make_depth_stencil_key(const DepthStencilState& state, bool has_depth, bool has_stencil) noexcept
{
    DepthStencilKey key = {};
    if (has_depth)
    {
        key.depth_write = state.depth_write ? 1u : 0u;
        key.depth_compare = static_cast<uint8>(state.depth_test ? state.depth_compare : CompareOp::always);
    }
    else
    {
        key.depth_write = 0u;
        key.depth_compare = static_cast<uint8>(CompareOp::always);
    }
    if (has_stencil && state.stencil_test)
    {
        key.stencil_test = 1u;
        key.stencil_read_mask = state.stencil_read_mask;
        key.stencil_write_mask = state.stencil_write_mask;
        key.front_compare = static_cast<uint8>(state.front.compare);
        key.front_fail = static_cast<uint8>(state.front.fail);
        key.front_depth_fail = static_cast<uint8>(state.front.depth_fail);
        key.front_pass = static_cast<uint8>(state.front.pass);
        key.back_compare = static_cast<uint8>(state.back.compare);
        key.back_fail = static_cast<uint8>(state.back.fail);
        key.back_depth_fail = static_cast<uint8>(state.back.depth_fail);
        key.back_pass = static_cast<uint8>(state.back.pass);
    }
    return key;
}

static WGPURenderPipeline build_render_pipeline(const PSO* pso, const DepthStencilKey* ds_key) noexcept
{
    assert(pso && pso->device && pso->device->device && pso->vs_module);

    WGPUColorTargetState color_targets[8] = {};
    WGPUBlendState blend_states[8] = {};
    const uint32 target_count = pso->color_target_count < 8u ? pso->color_target_count : 8u;
    for (uint32 i = 0; i < target_count; ++i)
    {
        const ColorTargetDesc& target = pso->color_targets[i];
        blend_states[i] = {
            .color = {
                .operation = to_wgpu_blend_op(target.blend.color.operation),
                .srcFactor = to_wgpu_blend_factor(target.blend.color.source),
                .dstFactor = to_wgpu_blend_factor(target.blend.color.destination),
            },
            .alpha = {
                .operation = to_wgpu_blend_op(target.blend.alpha.operation),
                .srcFactor = to_wgpu_blend_factor(target.blend.alpha.source),
                .dstFactor = to_wgpu_blend_factor(target.blend.alpha.destination),
            },
        };
        color_targets[i] = {
            .nextInChain = nullptr,
            .format = to_wgpu_format(target.format),
            .blend = target.blend.enabled ? &blend_states[i] : nullptr,
            .writeMask = target.write_mask,
        };
    }

    const WGPUFragmentState fragment_state = {
        .nextInChain = nullptr,
        .module = pso->fs_module,
        .entryPoint = { .data = pso->fs_entry, .length = WGPU_STRLEN },
        .constantCount = 0,
        .constants = nullptr,
        .targetCount = target_count,
        .targets = target_count ? color_targets : nullptr,
    };

    WGPUDepthStencilState ds_state = {};
    const bool has_ds = (pso->ds_format != Format::undefined);
    if (has_ds)
    {
        assert(ds_key != nullptr);
        const TextureFormatInfo ds_info = get_texture_format_info(pso->ds_format);
        ds_state.nextInChain = nullptr;
        ds_state.format = to_wgpu_format(pso->ds_format);
        if (ds_info.depth)
        {
            ds_state.depthWriteEnabled = ds_key->depth_write ? WGPUOptionalBool_True : WGPUOptionalBool_False;
            ds_state.depthCompare = to_wgpu_compare(static_cast<CompareOp>(ds_key->depth_compare));
        }
        else
        {
            ds_state.depthWriteEnabled = WGPUOptionalBool_False;
            ds_state.depthCompare = WGPUCompareFunction_Always;
        }
        if (ds_info.stencil && ds_key->stencil_test)
        {
            ds_state.stencilFront = {
                .compare = to_wgpu_compare(static_cast<CompareOp>(ds_key->front_compare)),
                .failOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->front_fail)),
                .depthFailOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->front_depth_fail)),
                .passOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->front_pass)),
            };
            ds_state.stencilBack = {
                .compare = to_wgpu_compare(static_cast<CompareOp>(ds_key->back_compare)),
                .failOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->back_fail)),
                .depthFailOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->back_depth_fail)),
                .passOp = to_wgpu_stencil_op(static_cast<StencilOp>(ds_key->back_pass)),
            };
            ds_state.stencilReadMask = ds_key->stencil_read_mask;
            ds_state.stencilWriteMask = ds_key->stencil_write_mask;
        }
        else
        {
            ds_state.stencilFront = {
                .compare = WGPUCompareFunction_Always,
                .failOp = WGPUStencilOperation_Keep,
                .depthFailOp = WGPUStencilOperation_Keep,
                .passOp = WGPUStencilOperation_Keep,
            };
            ds_state.stencilBack = {
                .compare = WGPUCompareFunction_Always,
                .failOp = WGPUStencilOperation_Keep,
                .depthFailOp = WGPUStencilOperation_Keep,
                .passOp = WGPUStencilOperation_Keep,
            };
            ds_state.stencilReadMask = 0;
            ds_state.stencilWriteMask = 0;
        }
        ds_state.depthBias = static_cast<int32>(pso->rasterization.depth_bias_constant);
        ds_state.depthBiasSlopeScale = pso->rasterization.depth_bias_slope;
        ds_state.depthBiasClamp = pso->rasterization.depth_bias_clamp;
    }

    const WGPURenderPipelineDescriptor pipe_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Graphics PSO", .length = WGPU_STRLEN },
        .layout = pso->pipeline_layout,
        .vertex = {
            .nextInChain = nullptr,
            .module = pso->vs_module,
            .entryPoint = { .data = pso->vs_entry, .length = WGPU_STRLEN },
            .constantCount = 0,
            .constants = nullptr,
            .bufferCount = 0,
            .buffers = nullptr,
        },
        .primitive = {
            .nextInChain = nullptr,
            .topology = WGPUPrimitiveTopology_TriangleList,
            .stripIndexFormat = WGPUIndexFormat_Undefined,
            .frontFace = WGPUFrontFace_CCW,
            .cullMode = to_wgpu_cull_mode(pso->rasterization.cull),
            .unclippedDepth = WGPU_FALSE,
        },
        .depthStencil = has_ds ? &ds_state : nullptr,
        .multisample = {
            .nextInChain = nullptr,
            .count = 1,
            .mask = 0xFFFFFFFF,
            .alphaToCoverageEnabled = WGPU_FALSE,
        },
        .fragment = pso->fs_module ? &fragment_state : nullptr,
    };

    return wgpuDeviceCreateRenderPipeline(pso->device->device, &pipe_desc);
}

static WGPURenderPipeline resolve_render_pipeline(const PSO* pso, const DepthStencilState& state) noexcept
{
    assert(pso && !pso->is_compute);
    if (pso->ds_format == Format::undefined)
    {
        return pso->render;
    }
    const TextureFormatInfo ds_info = get_texture_format_info(pso->ds_format);
    const DepthStencilKey key = make_depth_stencil_key(state, ds_info.depth, ds_info.stencil);

    const uint32 count = __atomic_load_n(&pso->ds_variant_count, __ATOMIC_ACQUIRE);
    for (uint32 i = 0; i < count; ++i)
    {
        if (pso->ds_variants[i].key == key)
        {
            return pso->ds_variants[i].pipeline;
        }
    }

    const WGPURenderPipeline created = build_render_pipeline(pso, &key);
    if (!created)
    {
        report_error("resolve_render_pipeline", "wgpuDeviceCreateRenderPipeline failed for depth-stencil variant");
        return pso->render;
    }

    pso->ds_variant_lock.lock();
    for (uint32 i = 0; i < pso->ds_variant_count; ++i)
    {
        if (pso->ds_variants[i].key == key)
        {
            const WGPURenderPipeline existing = pso->ds_variants[i].pipeline;
            pso->ds_variant_lock.unlock();
            wgpuRenderPipelineRelease(created);
            return existing;
        }
    }
    if (pso->ds_variant_count < PSO::max_depth_stencil_variants)
    {
        const uint32 slot = pso->ds_variant_count;
        pso->ds_variants[slot] = { .key = key, .pipeline = created };
        __atomic_store_n(&pso->ds_variant_count, slot + 1u, __ATOMIC_RELEASE);
        pso->ds_variant_lock.unlock();
        return created;
    }
    pso->ds_variant_lock.unlock();
    wgpuRenderPipelineRelease(created);
    assert(false && "exceeded PSO::max_depth_stencil_variants");
    report_error("resolve_render_pipeline", "exceeded max depth-stencil PSO variant capacity");
    return pso->render;
}

static void ensure_pass_sw_vis_bind_group(CommandBuffer* commands) noexcept
{
    if (!commands || !commands->current_pso || !commands->current_pso->uses_group0_storage) return;
    if (!commands->active_sw_vis_buffer) return;
    const bool want_rw = commands->current_pso->uses_group0_storage_rw;
    const WGPUBindGroup bg = want_rw
        ? commands->active_sw_vis_buffer->rw_bind_group
        : commands->active_sw_vis_buffer->ro_bind_group;
    if (!bg) return;
    if (commands->render_pass)
    {
        if (!commands->pass_sw_vis_bound || commands->pass_sw_vis_bg != bg)
        {
            wgpuRenderPassEncoderSetBindGroup(commands->render_pass, 0u, bg, 0u, nullptr);
            commands->pass_sw_vis_bound = true;
            commands->pass_sw_vis_is_rw = want_rw;
            commands->pass_sw_vis_bg = bg;
        }
    }
    else if (commands->compute_pass)
    {
        if (!commands->pass_sw_vis_bound || commands->pass_sw_vis_bg != bg)
        {
            wgpuComputePassEncoderSetBindGroup(commands->compute_pass, 0u, bg, 0u, nullptr);
            commands->pass_sw_vis_bound = true;
            commands->pass_sw_vis_is_rw = want_rw;
            commands->pass_sw_vis_bg = bg;
        }
    }
}

static inline void ensure_active_render_pipeline(CommandBuffer* commands) noexcept
{
    assert(commands && commands->render_pass && commands->current_pso && !commands->current_pso->is_compute);
    ensure_pass_resource_table(commands, commands->current_pso);
    ensure_pass_sw_vis_bind_group(commands);
    if (commands->current_pso->uses_rw_storage_buffers || commands->current_pso->uses_storage_textures ||
        commands->current_pso->uses_group0_storage_rw)
    {
        commands->encoder_has_shader_writes = true;
    }
    if (commands->current_pso == commands->bound_render_pso && !commands->depth_stencil_dirty)
    {
        return;
    }
    const WGPURenderPipeline target = resolve_render_pipeline(commands->current_pso, commands->depth_stencil_state);
    if (target && target != commands->bound_render_pipeline)
    {
        wgpuRenderPassEncoderSetPipeline(commands->render_pass, target);
        commands->bound_render_pipeline = target;
        commands->render_immediates_bound = false;
    }
    commands->bound_render_pso = commands->current_pso;
    commands->depth_stencil_dirty = false;
}

PSO* create_graphics_pso(Device* device, const GraphicsPSODesc& desc) noexcept
{
    assert(device && desc.vertex.code.size);

    const CachedShaderModule vs_cached = resolve_shader_module(device, desc.vertex.code, "Vertex Shader");
    if (!vs_cached.module)
    {
        report_error("create_graphics_pso", "failed to create vertex shader module");
        return nullptr;
    }

    const bool shared_vs_fs = (desc.fragment.code.size != 0) &&
                              (desc.fragment.code.data == desc.vertex.code.data) &&
                              (desc.fragment.code.size == desc.vertex.code.size);
    CachedShaderModule fs_cached = {};
    if (shared_vs_fs)
    {
        fs_cached = vs_cached;
        wgpuShaderModuleAddRef(fs_cached.module);
    }
    else if (desc.fragment.code.size)
    {
        fs_cached = resolve_shader_module(device, desc.fragment.code, "Fragment Shader");
        if (!fs_cached.module)
        {
            wgpuShaderModuleRelease(vs_cached.module);
            report_error("create_graphics_pso", "failed to create fragment shader module");
            return nullptr;
        }
    }

    const bool uses_rt = vs_cached.uses_resource_table || fs_cached.uses_resource_table;
    const bool uses_g0 = vs_cached.uses_group0_storage || fs_cached.uses_group0_storage;
    const bool uses_g0_rw = fs_cached.uses_group0_storage_rw;
    WGPUPipelineLayout gfx_layout = nullptr;
    if (uses_g0)
    {
        if (uses_g0_rw)
        {
            gfx_layout = uses_rt ? device->sw_vis_rw_pipeline_layout : device->sw_vis_rw_pipeline_layout_no_rt;
        }
        else
        {
            gfx_layout = uses_rt ? device->sw_vis_ro_pipeline_layout : device->sw_vis_ro_pipeline_layout_no_rt;
        }
    }
    if (!gfx_layout)
    {
        gfx_layout = (!uses_rt && device->default_pipeline_layout_no_rt)
            ? device->default_pipeline_layout_no_rt
            : device->default_pipeline_layout;
    }
    if (gfx_layout) wgpuPipelineLayoutAddRef(gfx_layout);

    PSO* pso = new PSO{};
    pso->device = device;
    pso->vs_module = vs_cached.module;
    pso->fs_module = fs_cached.module;
    pso->pipeline_layout = gfx_layout;
    copy_entry_point(pso->vs_entry, sizeof(pso->vs_entry), desc.vertex.entry_point);
    if (pso->fs_module)
    {
        copy_entry_point(pso->fs_entry, sizeof(pso->fs_entry), desc.fragment.entry_point);
    }
    const uint32 target_count = static_cast<uint32>(desc.color_targets.size < 8 ? desc.color_targets.size : 8);
    pso->color_target_count = target_count;
    for (uint32 i = 0; i < target_count; ++i)
    {
        pso->color_targets[i] = desc.color_targets.data[i];
    }
    pso->ds_format = (desc.depth_format != Format::undefined) ? desc.depth_format : desc.stencil_format;
    pso->rasterization = desc.rasterization;
    pso->is_compute = false;
    pso->uses_resource_table = uses_rt;
    pso->uses_storage_textures = vs_cached.uses_storage_textures || fs_cached.uses_storage_textures;
    pso->uses_rw_storage_buffers = vs_cached.uses_rw_storage_buffers || fs_cached.uses_rw_storage_buffers;
    pso->uses_group0_storage = uses_g0;
    pso->uses_group0_storage_rw = uses_g0_rw;

    const bool has_ds = (pso->ds_format != Format::undefined);
    DepthStencilKey initial_key = {};
    if (has_ds)
    {
        const TextureFormatInfo ds_info = get_texture_format_info(pso->ds_format);
        const DepthStencilState initial_state = {
            .depth_test = ds_info.depth,
            .depth_write = ds_info.depth,
            .depth_compare = CompareOp::less_equal,
        };
        initial_key = make_depth_stencil_key(initial_state, ds_info.depth, ds_info.stencil);
    }

    const WGPURenderPipeline pipeline = build_render_pipeline(pso, has_ds ? &initial_key : nullptr);
    if (!pipeline)
    {
        destroy_pso(pso);
        report_error("create_graphics_pso", "wgpuDeviceCreateRenderPipeline failed");
        return nullptr;
    }

    pso->render = pipeline;
    if (has_ds)
    {
        pso->ds_variants[0] = { .key = initial_key, .pipeline = pipeline };
        pso->ds_variant_count = 1u;
    }
    else
    {
        if (pso->vs_module)
        {
            wgpuShaderModuleRelease(pso->vs_module);
            pso->vs_module = nullptr;
        }
        if (pso->fs_module)
        {
            wgpuShaderModuleRelease(pso->fs_module);
            pso->fs_module = nullptr;
        }
        if (pso->pipeline_layout)
        {
            wgpuPipelineLayoutRelease(pso->pipeline_layout);
            pso->pipeline_layout = nullptr;
        }
    }
    return pso;
}

PSO* create_mesh_pso(Device* device, const MeshPSODesc& desc) noexcept
{
    assert(device && desc.mesh.code.size);
    const GraphicsPSODesc gfx_desc = {
        .vertex = desc.mesh,
        .fragment = desc.fragment,
        .color_targets = desc.color_targets,
        .depth_format = desc.depth_format,
        .stencil_format = desc.stencil_format,
        .rasterization = desc.rasterization,
    };
    return create_graphics_pso(device, gfx_desc);
}

PSO* create_compute_pso(Device* device, const ShaderStage& compute) noexcept
{
    assert(device && compute.code.size);

    const CachedShaderModule cs_cached = resolve_shader_module(device, compute.code, "Compute Shader");
    if (!cs_cached.module) return nullptr;

    WGPUPipelineLayout comp_layout = nullptr;
    if (cs_cached.uses_group0_storage)
    {
        if (cs_cached.uses_group0_storage_rw)
        {
            comp_layout = cs_cached.uses_resource_table
                ? device->sw_vis_rw_pipeline_layout
                : device->sw_vis_rw_pipeline_layout_no_rt;
        }
        else
        {
            comp_layout = cs_cached.uses_resource_table
                ? device->sw_vis_ro_pipeline_layout
                : device->sw_vis_ro_pipeline_layout_no_rt;
        }
    }
    if (!comp_layout)
    {
        comp_layout = (!cs_cached.uses_resource_table && device->default_pipeline_layout_no_rt)
            ? device->default_pipeline_layout_no_rt
            : device->default_pipeline_layout;
    }

    const WGPUComputePipelineDescriptor pipe_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Compute PSO", .length = WGPU_STRLEN },
        .layout = comp_layout,
        .compute = {
            .nextInChain = nullptr,
            .module = cs_cached.module,
            .entryPoint = { .data = compute.entry_point, .length = WGPU_STRLEN },
            .constantCount = 0,
            .constants = nullptr,
        },
    };

    const WGPUComputePipeline pipeline = wgpuDeviceCreateComputePipeline(device->device, &pipe_desc);
    wgpuShaderModuleRelease(cs_cached.module);
    if (!pipeline) return nullptr;

    PSO* pso = new PSO{};
    pso->device = device;
    pso->compute = pipeline;
    pso->is_compute = true;
    pso->uses_resource_table = cs_cached.uses_resource_table;
    pso->uses_storage_textures = cs_cached.uses_storage_textures;
    pso->uses_rw_storage_buffers = cs_cached.uses_rw_storage_buffers;
    pso->uses_group0_storage = cs_cached.uses_group0_storage;
    pso->uses_group0_storage_rw = cs_cached.uses_group0_storage_rw;
    return pso;
}

void destroy_pso(PSO* pso) noexcept
{
    if (!pso) return;
    if (pso->ds_variant_count > 0)
    {
        for (uint32 i = 0; i < pso->ds_variant_count; ++i)
        {
            if (pso->ds_variants[i].pipeline) wgpuRenderPipelineRelease(pso->ds_variants[i].pipeline);
        }
    }
    else if (pso->render)
    {
        wgpuRenderPipelineRelease(pso->render);
    }
    if (pso->compute) wgpuComputePipelineRelease(pso->compute);
    if (pso->vs_module) wgpuShaderModuleRelease(pso->vs_module);
    if (pso->fs_module) wgpuShaderModuleRelease(pso->fs_module);
    if (pso->pipeline_layout) wgpuPipelineLayoutRelease(pso->pipeline_layout);
    delete pso;
}

void bind_pso(CommandBuffer* commands, const PSO* pso) noexcept
{
    assert(commands && commands->recording && pso);
    assert(pso->is_compute ? (commands->render_pass == nullptr) : (commands->render_pass != nullptr));
    commands->current_pso = pso;
    if (commands->render_pass && pso->render)
    {
        ensure_pass_resource_table(commands, pso);
    }
    else if (commands->compute_pass && pso->compute)
    {
        ensure_pass_resource_table(commands, pso);
        if (commands->compute_pass)
        {
            wgpuComputePassEncoderSetPipeline(commands->compute_pass, pso->compute);
        }
    }
}

struct RootImmediateData
{
#if defined(__wasm32__)
    uint32 words[1] = {};
#else
    uint32 words[2] = {};
#endif
};

static inline RootImmediateData encode_root_immediate(CommandBuffer* commands, const void* root) noexcept
{
    RootImmediateData data = {};
    if (!root) return data;
    const GpuAddressInfo root_info = resolve_gpu_address(commands->device, root);
    track_command_buffer_heap(commands, root_info.owner);
#if defined(__wasm32__)
    data.words[0] = static_cast<uint32>(reinterpret_cast<uintptr>(root));
#else
    data.words[0] = static_cast<uint32>(root_info.offset);
    data.words[1] = root_info.slot;
#endif
    return data;
}

static inline void set_render_immediates_cached(CommandBuffer* commands, const RootImmediateData& root_data) noexcept
{
    constexpr uint32 word_count = static_cast<uint32>(sizeof(root_data.words) / sizeof(uint32));
    bool match = commands->render_immediates_bound;
    for (uint32 i = 0; match && i < word_count; ++i)
    {
        if (commands->bound_render_immediates[i] != root_data.words[i]) match = false;
    }
    if (match) return;
    wgpuRenderPassEncoderSetImmediates(commands->render_pass, 0, root_data.words, sizeof(root_data.words));
    for (uint32 i = 0; i < word_count; ++i) commands->bound_render_immediates[i] = root_data.words[i];
    commands->render_immediates_bound = true;
}

static inline void set_index_buffer_cached(CommandBuffer* commands, WGPUBuffer buffer, WGPUIndexFormat format, uint64 offset, uint64 size) noexcept
{
    if (commands->bound_index_buffer == buffer && commands->bound_index_format == format &&
        commands->bound_index_offset == offset && commands->bound_index_size == size)
    {
        return;
    }
    wgpuRenderPassEncoderSetIndexBuffer(commands->render_pass, buffer, format, offset, size);
    commands->bound_index_buffer = buffer;
    commands->bound_index_format = format;
    commands->bound_index_offset = offset;
    commands->bound_index_size = size;
}

void draw(CommandBuffer* commands, const void* root, uint32 vertex_count, uint32 instance_count, uint32 first_vertex, uint32 first_instance) noexcept
{
    assert(commands && commands->render_pass);
    ensure_active_render_pipeline(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    wgpuRenderPassEncoderDraw(commands->render_pass, vertex_count, instance_count, first_vertex, first_instance);
}

void draw_indexed(CommandBuffer* commands, const void* root, GpuRange indices, IndexType type, uint32 index_count, uint32 instance_count,
                  uint32 first_index, int32 vertex_offset, uint32 first_instance) noexcept
{
    assert(commands && commands->render_pass);
    ensure_active_render_pipeline(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    if (indices.gpu)
    {
        const GpuAddressInfo idx_info = resolve_gpu_address(commands->device, indices.gpu);
        track_command_buffer_heap(commands, idx_info.owner);
        const WGPUIndexFormat format = (type == IndexType::uint16) ? WGPUIndexFormat_Uint16 : WGPUIndexFormat_Uint32;
        const uint64 elem_size = (type == IndexType::uint16) ? 2ull : 4ull;
        if (idx_info.owner && idx_info.owner->aligned_size > 0 && (idx_info.offset % elem_size) == 0)
        {
            set_index_buffer_cached(commands, idx_info.buffer, format, 0, idx_info.owner->aligned_size);
            first_index += static_cast<uint32>(idx_info.offset / elem_size);
        }
        else
        {
            set_index_buffer_cached(commands, idx_info.buffer, format, idx_info.offset, indices.size);
        }
    }
    wgpuRenderPassEncoderDrawIndexed(commands->render_pass, index_count, instance_count, first_index, vertex_offset, first_instance);
}

void draw_indirect(CommandBuffer* commands, const void* root, GpuRange arguments, uint32 draw_count, uint32 stride) noexcept
{
    assert(commands && commands->render_pass);
    ensure_active_render_pipeline(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    if (arguments.gpu)
    {
        const GpuAddressInfo arg_info = resolve_gpu_address(commands->device, arguments.gpu);
        track_command_buffer_heap(commands, arg_info.owner);
        const uint32 actual_stride = stride ? stride : 16;
        for (uint32 i = 0; i < draw_count; ++i)
        {
            wgpuRenderPassEncoderDrawIndirect(commands->render_pass, arg_info.buffer, arg_info.offset + i * actual_stride);
        }
    }
}

void draw_indexed_indirect(CommandBuffer* commands, const void* root, GpuRange indices, IndexType type, GpuRange arguments,
                           uint32 draw_count, uint32 stride) noexcept
{
    assert(commands && commands->render_pass);
    ensure_active_render_pipeline(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    if (indices.gpu)
    {
        const GpuAddressInfo idx_info = resolve_gpu_address(commands->device, indices.gpu);
        track_command_buffer_heap(commands, idx_info.owner);
        const WGPUIndexFormat format = (type == IndexType::uint16) ? WGPUIndexFormat_Uint16 : WGPUIndexFormat_Uint32;
        set_index_buffer_cached(commands, idx_info.buffer, format, idx_info.offset, indices.size);
    }
    if (arguments.gpu)
    {
        const GpuAddressInfo arg_info = resolve_gpu_address(commands->device, arguments.gpu);
        track_command_buffer_heap(commands, arg_info.owner);
        const uint32 actual_stride = stride ? stride : 20;
        for (uint32 i = 0; i < draw_count; ++i)
        {
            wgpuRenderPassEncoderDrawIndexedIndirect(commands->render_pass, arg_info.buffer, arg_info.offset + i * actual_stride);
        }
    }
}

void ensure_compute_pass(CommandBuffer* commands) noexcept
{
    assert(commands && commands->recording && !commands->render_pass);
    if (!commands->compute_pass)
    {
        ResolvedResourceTable resolved = {};
        const bool wants_rt = commands->current_pso && commands->current_pso->compute && commands->current_pso->uses_resource_table;
        const bool wants_rw_tex = wants_rt && commands->current_pso->uses_storage_textures;
        const bool wants_rw_buf = wants_rt && commands->current_pso->uses_rw_storage_buffers;
        const TextureDescriptorHeap* tex_heap = commands->active_texture_heap;
        const SamplerDescriptorHeap* samp_heap = commands->active_sampler_heap;
        const uint64 cur_heap_gen = __atomic_load_n(&commands->device->heap_generation, __ATOMIC_ACQUIRE);
        if (wants_rt)
        {
            const bool reusing_same_table_cand =
                commands->compute_rt_rw_table != nullptr && commands->device->has_heterogeneous_resource_table;
            resolved = resolve_resource_table(commands->device, tex_heap, samp_heap, nullptr);
            if (!resolved.table || !commands->device->has_heterogeneous_resource_table)
            {
                restore_compute_rt_rw_state(commands);
            }
            else if (reusing_same_table_cand && commands->compute_rt_rw_table == resolved.table)
            {
                if (wants_rw_tex)
                {
                    if (commands->compute_rt_rw_textures.count == 0 || commands->compute_rt_rw_tex_gen != resolved.texture_generation)
                    {
                        const WGPUTexture* old_tex = commands->compute_rt_rw_textures.overflow_textures
                            ? commands->compute_rt_rw_textures.overflow_textures
                            : commands->compute_rt_rw_textures.inline_textures;
                        for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                        {
                            wgpuCommandEncoderSetResourceUsage(commands->encoder, resolved.table, old_tex[i],
                                                               WGPUResourceTableUsage_ReadOnly);
                        }
                        storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
                        ResolvedResourceTable rw_res =
                            resolve_resource_table(commands->device, tex_heap, samp_heap, &commands->compute_rt_rw_textures);
                        if (rw_res.table) wgpuResourceTableRelease(rw_res.table);
                        const WGPUTexture* rw_tex = commands->compute_rt_rw_textures.overflow_textures
                            ? commands->compute_rt_rw_textures.overflow_textures
                            : commands->compute_rt_rw_textures.inline_textures;
                        for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                        {
                            wgpuCommandEncoderSetResourceUsage(commands->encoder, resolved.table, rw_tex[i],
                                                               WGPUResourceTableUsage_WritableUnsynchronized);
                        }
                        commands->compute_rt_rw_tex_gen =
                            (commands->compute_rt_rw_textures.count > 0) ? resolved.texture_generation : 0;
                    }
                }
                else if (commands->compute_rt_rw_textures.count > 0)
                {
                    const WGPUTexture* old_tex = commands->compute_rt_rw_textures.overflow_textures
                        ? commands->compute_rt_rw_textures.overflow_textures
                        : commands->compute_rt_rw_textures.inline_textures;
                    for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                    {
                        wgpuCommandEncoderSetResourceUsage(commands->encoder, resolved.table, old_tex[i],
                                                           WGPUResourceTableUsage_ReadOnly);
                    }
                    storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
                    commands->compute_rt_rw_tex_gen = 0;
                }

                if (wants_rw_buf)
                {
                    if (commands->compute_rt_rw_buffers.count == 0 || commands->compute_rt_rw_heap_gen != cur_heap_gen)
                    {
                        const WGPUBuffer* old_buf = commands->compute_rt_rw_buffers.overflow_buffers
                            ? commands->compute_rt_rw_buffers.overflow_buffers
                            : commands->compute_rt_rw_buffers.inline_buffers;
                        for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
                        {
                            wgpuCommandEncoderSetBufferUsage(commands->encoder, resolved.table, old_buf[i],
                                                             WGPUResourceTableUsage_ReadOnly);
                        }
                        collect_compute_writable_buffers(commands->device, &commands->compute_rt_rw_buffers);
                        const WGPUBuffer* rw_buf = commands->compute_rt_rw_buffers.overflow_buffers
                            ? commands->compute_rt_rw_buffers.overflow_buffers
                            : commands->compute_rt_rw_buffers.inline_buffers;
                        for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
                        {
                            wgpuCommandEncoderSetBufferUsage(commands->encoder, resolved.table, rw_buf[i],
                                                             WGPUResourceTableUsage_WritableUnsynchronized);
                        }
                        commands->compute_rt_rw_heap_gen = (commands->compute_rt_rw_buffers.count > 0) ? cur_heap_gen : 0;
                    }
                }
                // Keep already-writable compute buffers in WritableUnsynchronized across consecutive compute passes
                // (storage_buffer<read> accepts WritableUnsynchronized); render/copy/submit paths restore to ReadOnly.

                if (commands->compute_rt_rw_textures.count == 0 && commands->compute_rt_rw_buffers.count == 0)
                {
                    wgpuResourceTableRelease(commands->compute_rt_rw_table);
                    commands->compute_rt_rw_table = nullptr;
                }
            }
            else
            {
                restore_compute_rt_rw_state(commands);
                if (wants_rw_tex)
                {
                    ResolvedResourceTable rw_res =
                        resolve_resource_table(commands->device, tex_heap, samp_heap, &commands->compute_rt_rw_textures);
                    if (rw_res.table) wgpuResourceTableRelease(rw_res.table);
                    const WGPUTexture* rw_textures = commands->compute_rt_rw_textures.overflow_textures
                        ? commands->compute_rt_rw_textures.overflow_textures
                        : commands->compute_rt_rw_textures.inline_textures;
                    for (uint32 i = 0; i < commands->compute_rt_rw_textures.count; ++i)
                    {
                        wgpuCommandEncoderSetResourceUsage(commands->encoder, resolved.table, rw_textures[i],
                                                           WGPUResourceTableUsage_WritableUnsynchronized);
                    }
                }
                else
                {
                    storage_texture_list_clear(&commands->compute_rt_rw_textures, false);
                }
                if (wants_rw_buf)
                {
                    collect_compute_writable_buffers(commands->device, &commands->compute_rt_rw_buffers);
                    const WGPUBuffer* rw_buffers = commands->compute_rt_rw_buffers.overflow_buffers
                        ? commands->compute_rt_rw_buffers.overflow_buffers
                        : commands->compute_rt_rw_buffers.inline_buffers;
                    for (uint32 i = 0; i < commands->compute_rt_rw_buffers.count; ++i)
                    {
                        wgpuCommandEncoderSetBufferUsage(commands->encoder, resolved.table, rw_buffers[i],
                                                         WGPUResourceTableUsage_WritableUnsynchronized);
                    }
                }
                else
                {
                    storage_buffer_list_clear(&commands->compute_rt_rw_buffers, false);
                }
                if (commands->compute_rt_rw_textures.count > 0 || commands->compute_rt_rw_buffers.count > 0)
                {
                    commands->compute_rt_rw_table = resolved.table;
                    commands->compute_rt_rw_tex_gen =
                        (commands->compute_rt_rw_textures.count > 0) ? resolved.texture_generation : 0;
                    commands->compute_rt_rw_heap_gen = (commands->compute_rt_rw_buffers.count > 0) ? cur_heap_gen : 0;
                    wgpuResourceTableAddRef(commands->compute_rt_rw_table);
                }
            }
        }
        else
        {
            restore_compute_rt_rw_state(commands);
        }

        const bool use_concurrent = commands->device && commands->device->has_concurrent_execution;
        WGPUComputePassDescriptorConcurrentDispatches concurrent_ext = {
            .chain = { .next = nullptr, .sType = WGPUSType_ComputePassDescriptorConcurrentDispatches },
            .concurrentDispatches = WGPU_TRUE,
        };
        WGPUPassTimestampWrites pass_ts_writes = {};
        const WGPUPassTimestampWrites* pass_ts = attach_pass_timestamp_writes(commands, pass_ts_writes);
        const WGPUComputePassDescriptor comp_desc = {
            .nextInChain = use_concurrent ? &concurrent_ext.chain : nullptr,
            .label = { .data = "Compute Pass", .length = WGPU_STRLEN },
            .timestampWrites = pass_ts,
        };
        commands->compute_pass = wgpuCommandEncoderBeginComputePass(commands->encoder, &comp_desc);
        commands->pass_has_dispatched = false;
        reset_pass_binding_state(commands);
        commands->compute_pass_is_concurrent = use_concurrent && (commands->compute_pass != nullptr);
        if (commands->compute_pass)
        {
            if (commands->current_pso && commands->current_pso->compute)
            {
                wgpuComputePassEncoderSetPipeline(commands->compute_pass, commands->current_pso->compute);
                if (wants_rt && resolved.table)
                {
                    wgpuComputePassEncoderSetResourceTable(commands->compute_pass, resolved.table);
                    commands->pass_resource_table_bound = true;
                    commands->compute_pass_has_rw = wants_rw_tex;
                    commands->compute_pass_has_rw_buffers = (commands->compute_rt_rw_buffers.count > 0);
                    commands->pass_rt_tex_heap = tex_heap;
                    commands->pass_rt_samp_heap = samp_heap;
                    commands->pass_rt_tex_gen = resolved.texture_generation;
                    commands->pass_rt_samp_gen = resolved.sampler_generation;
                    commands->pass_rt_heap_gen =
                        (commands->compute_rt_rw_buffers.count > 0) ? commands->compute_rt_rw_heap_gen : cur_heap_gen;
                }
            }
        }
        else if (commands->compute_rt_rw_table)
        {
            release_command_buffer_rw_state(commands, false);
        }
        if (resolved.table)
        {
            wgpuResourceTableRelease(resolved.table);
        }
    }
}

void dispatch(CommandBuffer* commands, const void* root, uint32x3 group_count) noexcept
{
    assert(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    if (commands->compute_pass && commands->current_pso)
    {
        if (commands->pass_has_dispatched && commands->pass_sw_vis_bound &&
            (!commands->current_pso->uses_group0_storage ||
             commands->current_pso->uses_group0_storage_rw != commands->pass_sw_vis_is_rw))
        {
            end_active_compute_pass(commands, false);
        }
        else
        {
            ensure_pass_resource_table(commands, commands->current_pso);
        }
    }
    ensure_compute_pass(commands);
    assert(commands->compute_pass);
    ensure_pass_sw_vis_bind_group(commands);
    if (commands->compute_pass_is_concurrent && commands->compute_pass_barrier_pending)
    {
        wgpuComputePassEncoderMemoryBarrier(commands->compute_pass);
        commands->compute_pass_barrier_pending = false;
    }
    wgpuComputePassEncoderSetImmediates(commands->compute_pass, 0, root_data.words, sizeof(root_data.words));
    wgpuComputePassEncoderDispatchWorkgroups(commands->compute_pass, group_count.x, group_count.y, group_count.z);
    commands->pass_has_dispatched = true;
    commands->encoder_has_shader_writes = true;
}

void dispatch_indirect(CommandBuffer* commands, const void* root, GpuRange arguments) noexcept
{
    assert(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    if (arguments.gpu)
    {
        const GpuAddressInfo arg_info = resolve_gpu_address(commands->device, arguments.gpu);
        track_command_buffer_heap(commands, arg_info.owner);
        assert(arg_info.offset % 4 == 0);
        if (commands->compute_pass && commands->current_pso)
        {
            if (commands->pass_has_dispatched && commands->pass_sw_vis_bound &&
                (!commands->current_pso->uses_group0_storage ||
                 commands->current_pso->uses_group0_storage_rw != commands->pass_sw_vis_is_rw))
            {
                end_active_compute_pass(commands, false);
            }
            else
            {
                ensure_pass_resource_table(commands, commands->current_pso);
            }
        }
        const bool arg_is_rw = !commands->device->has_concurrent_execution &&
                               (storage_buffer_list_contains(commands->compute_rt_rw_buffers, arg_info.buffer) ||
                                (!commands->compute_pass && heap_would_be_rw_in_compute(commands, arg_info.owner)));
        if (arg_is_rw && commands->device->indirect_dispatch_buffer && arg_info.owner)
        {
            constexpr uint64 min_dispatch_size = 12ull;
            constexpr uint64 max_dispatch_size = Device::indirect_dispatch_slot_size;
            if (commands->indirect_dispatch_cache_valid &&
                commands->indirect_dispatch_src_buffer == arg_info.buffer &&
                arg_info.offset >= commands->indirect_dispatch_src_offset &&
                arg_info.offset + min_dispatch_size <= commands->indirect_dispatch_src_offset + commands->indirect_dispatch_copy_size)
            {
                ensure_compute_pass(commands);
                assert(commands->compute_pass);
                ensure_pass_sw_vis_bind_group(commands);
                const uint64 cached_dst = commands->indirect_dispatch_dst_offset + (arg_info.offset - commands->indirect_dispatch_src_offset);
                if (commands->compute_pass_is_concurrent && commands->compute_pass_barrier_pending)
                {
                    wgpuComputePassEncoderMemoryBarrier(commands->compute_pass);
                    commands->compute_pass_barrier_pending = false;
                }
                wgpuComputePassEncoderSetImmediates(commands->compute_pass, 0, root_data.words, sizeof(root_data.words));
                wgpuComputePassEncoderDispatchWorkgroupsIndirect(commands->compute_pass, commands->device->indirect_dispatch_buffer, cached_dst);
                commands->pass_has_dispatched = true;
                commands->encoder_has_shader_writes = true;
                return;
            }
            end_active_compute_pass(commands, false);
            uint64 copy_size = max_dispatch_size;
            if (arg_info.offset + copy_size > arg_info.owner->aligned_size)
            {
                copy_size = (arg_info.owner->aligned_size > arg_info.offset)
                                ? ((arg_info.owner->aligned_size - arg_info.offset) & ~3ull)
                                : 0ull;
            }
            const uint32 slot_index = __atomic_fetch_add(&commands->device->indirect_dispatch_cursor, 1u, __ATOMIC_RELAXED) &
                                      (Device::indirect_dispatch_slot_count - 1);
            const uint64 dst_offset = static_cast<uint64>(slot_index) * Device::indirect_dispatch_slot_size;
            if (copy_size >= min_dispatch_size)
            {
                wgpuCommandEncoderCopyBufferToBuffer(commands->encoder, arg_info.buffer, arg_info.offset,
                                                    commands->device->indirect_dispatch_buffer, dst_offset, copy_size);
            }
            ensure_compute_pass(commands);
            assert(commands->compute_pass);
            ensure_pass_sw_vis_bind_group(commands);
            if (copy_size >= min_dispatch_size)
            {
                commands->indirect_dispatch_cache_valid = true;
                commands->indirect_dispatch_src_buffer = arg_info.buffer;
                commands->indirect_dispatch_src_offset = arg_info.offset;
                commands->indirect_dispatch_dst_offset = dst_offset;
                commands->indirect_dispatch_copy_size = copy_size;
            }
            wgpuComputePassEncoderSetImmediates(commands->compute_pass, 0, root_data.words, sizeof(root_data.words));
            wgpuComputePassEncoderDispatchWorkgroupsIndirect(commands->compute_pass, commands->device->indirect_dispatch_buffer, dst_offset);
            commands->pass_has_dispatched = true;
            commands->encoder_has_shader_writes = true;
            return;
        }
        ensure_compute_pass(commands);
        assert(commands->compute_pass);
        ensure_pass_sw_vis_bind_group(commands);
        if (commands->compute_pass_is_concurrent && commands->compute_pass_barrier_pending)
        {
            wgpuComputePassEncoderMemoryBarrier(commands->compute_pass);
            commands->compute_pass_barrier_pending = false;
        }
        wgpuComputePassEncoderSetImmediates(commands->compute_pass, 0, root_data.words, sizeof(root_data.words));
        wgpuComputePassEncoderDispatchWorkgroupsIndirect(commands->compute_pass, arg_info.buffer, arg_info.offset);
        commands->pass_has_dispatched = true;
        commands->encoder_has_shader_writes = true;
        return;
    }
    ensure_compute_pass(commands);
    assert(commands->compute_pass);
    ensure_pass_sw_vis_bind_group(commands);
    wgpuComputePassEncoderSetImmediates(commands->compute_pass, 0, root_data.words, sizeof(root_data.words));
}

void draw_meshlets(CommandBuffer* commands, const void* root, uint32x3 group_count) noexcept
{
    assert(commands && commands->render_pass);
    const uint32 instance_count = group_count.x * group_count.y * group_count.z;
    if (instance_count == 0) return;
    ensure_active_render_pipeline(commands);

    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    wgpuRenderPassEncoderDraw(commands->render_pass, 36, instance_count, 0, 0);
}

void draw_meshlets_indirect(CommandBuffer* commands, const void* root, GpuRange arguments, uint32 draw_count, uint32 stride) noexcept
{
    assert(commands && commands->render_pass);
    ensure_active_render_pipeline(commands);
    const RootImmediateData root_data = encode_root_immediate(commands, root);
    set_render_immediates_cached(commands, root_data);
    if (arguments.gpu)
    {
        const GpuAddressInfo arg_info = resolve_gpu_address(commands->device, arguments.gpu);
        track_command_buffer_heap(commands, arg_info.owner);
        const uint32 actual_stride = stride ? stride : 12;
        for (uint32 i = 0; i < draw_count; ++i)
        {
            wgpuRenderPassEncoderDrawIndirect(commands->render_pass, arg_info.buffer, arg_info.offset + i * actual_stride);
        }
    }
}

void set_texture_descriptor_heap(CommandBuffer* commands, TextureDescriptorHeap* heap) noexcept
{
    assert(commands);
    if (commands->active_texture_heap == heap)
    {
        const uint64 cur_gen = heap ? __atomic_load_n(&heap->generation, __ATOMIC_ACQUIRE) : 0;
        if (!commands->pass_resource_table_bound ||
            (commands->pass_rt_tex_heap == heap && commands->pass_rt_tex_gen == cur_gen))
        {
            return;
        }
    }
    commands->active_texture_heap = heap;
    if (commands->compute_pass && commands->pass_has_dispatched)
    {
        end_active_compute_pass(commands);
        return;
    }
    commands->pass_resource_table_bound = false;
    commands->compute_pass_has_rw = false;
    commands->compute_pass_has_rw_buffers = false;
    commands->pass_rt_tex_heap = nullptr;
    commands->pass_rt_tex_gen = 0;
    commands->pass_rt_heap_gen = 0;
    if ((commands->render_pass || commands->compute_pass) && commands->current_pso)
    {
        ensure_pass_resource_table(commands, commands->current_pso);
    }
}

void set_sampler_descriptor_heap(CommandBuffer* commands, SamplerDescriptorHeap* heap) noexcept
{
    assert(commands);
    if (commands->active_sampler_heap == heap)
    {
        const uint64 cur_gen = heap ? __atomic_load_n(&heap->generation, __ATOMIC_ACQUIRE) : 0;
        if (!commands->pass_resource_table_bound ||
            (commands->pass_rt_samp_heap == heap && commands->pass_rt_samp_gen == cur_gen))
        {
            return;
        }
    }
    commands->active_sampler_heap = heap;
    if (commands->compute_pass && commands->pass_has_dispatched)
    {
        end_active_compute_pass(commands);
        return;
    }
    commands->pass_resource_table_bound = false;
    commands->compute_pass_has_rw = false;
    commands->compute_pass_has_rw_buffers = false;
    commands->pass_rt_samp_heap = nullptr;
    commands->pass_rt_samp_gen = 0;
    commands->pass_rt_heap_gen = 0;
    if ((commands->render_pass || commands->compute_pass) && commands->current_pso)
    {
        ensure_pass_resource_table(commands, commands->current_pso);
    }
}

void copy_memory(CommandBuffer* commands, GpuRange source, GpuRange destination) noexcept
{
    assert(commands && commands->encoder);
    if (!source.gpu || !destination.gpu || source.size == 0 || destination.size == 0) return;
    const GpuAddressInfo src_info = resolve_gpu_address(commands->device, source.gpu);
    const GpuAddressInfo dst_info = resolve_gpu_address(commands->device, destination.gpu);
    if (!src_info.buffer || !dst_info.buffer) return;

    track_command_buffer_heap(commands, src_info.owner);
    track_command_buffer_heap(commands, dst_info.owner);

    const uint64 size = source.size < destination.size ? source.size : destination.size;
    if (size == 0) return;

    if (dst_info.owner && dst_info.owner->memory == MemoryType::readback)
    {
        record_readback_write(commands, dst_info.owner, dst_info.offset, size);
    }

    if (commands->indirect_dispatch_cache_valid && dst_info.buffer == commands->indirect_dispatch_src_buffer)
    {
        commands->indirect_dispatch_cache_valid = false;
        commands->indirect_dispatch_src_buffer = nullptr;
    }

    end_active_compute_pass(commands);

    if (src_info.buffer == dst_info.buffer)
    {
        if (src_info.offset == dst_info.offset) return;

        WGPUBuffer scratch_buf = get_or_create_pool_scratch(commands->pool, size);
        assert(scratch_buf);
        const uint64 scratch_cap = commands->pool->scratch_capacity;

        if (src_info.offset < dst_info.offset && src_info.offset + size > dst_info.offset)
        {
            uint64 remaining = size;
            while (remaining > 0)
            {
                const uint64 chunk = remaining < scratch_cap ? remaining : scratch_cap;
                const uint64 chunk_offset = remaining - chunk;
                wgpuCommandEncoderCopyBufferToBuffer(commands->encoder,
                    src_info.buffer, src_info.offset + chunk_offset,
                    scratch_buf, 0, chunk);
                wgpuCommandEncoderCopyBufferToBuffer(commands->encoder,
                    scratch_buf, 0,
                    dst_info.buffer, dst_info.offset + chunk_offset, chunk);
                remaining -= chunk;
            }
        }
        else
        {
            for (uint64 copied = 0; copied < size; copied += scratch_cap)
            {
                const uint64 chunk = (size - copied < scratch_cap) ? (size - copied) : scratch_cap;
                wgpuCommandEncoderCopyBufferToBuffer(commands->encoder,
                    src_info.buffer, src_info.offset + copied,
                    scratch_buf, 0, chunk);
                wgpuCommandEncoderCopyBufferToBuffer(commands->encoder,
                    scratch_buf, 0,
                    dst_info.buffer, dst_info.offset + copied, chunk);
            }
        }
    }
    else
    {
        wgpuCommandEncoderCopyBufferToBuffer(commands->encoder,
            src_info.buffer, src_info.offset,
            dst_info.buffer, dst_info.offset, size);
    }
}

void copy_memory_to_texture(CommandBuffer* commands, GpuRange source, Texture* destination, const TextureCopyDesc& copy) noexcept
{
    assert(commands && commands->encoder && destination && destination->texture);
    if (!source.gpu) return;
    const GpuAddressInfo src_info = resolve_gpu_address(commands->device, source.gpu);
    track_command_buffer_heap(commands, src_info.owner);

    end_active_compute_pass(commands);

    const uint32 mip_width = destination->desc.extent.x >> copy.mip_level;
    const uint32 mip_height = destination->desc.extent.y >> copy.mip_level;
    const uint32 mip_depth = destination->desc.extent.z >> copy.mip_level;
    const uint32 max_w = mip_width ? mip_width : 1;
    const uint32 max_h = mip_height ? mip_height : 1;
    const uint32 max_d = mip_depth ? mip_depth : 1;

    const uint32 width = copy.extent.x ? copy.extent.x : max_w - copy.offset.x;
    const uint32 height = copy.extent.y ? copy.extent.y : max_h - copy.offset.y;
    const uint32 depth = copy.extent.z ? copy.extent.z : max_d - copy.offset.z;
    const uint32 slices = copy.slice_count ? copy.slice_count : destination->desc.layer_count - copy.base_slice;

    const TextureFormatInfo format_info = get_texture_format_info(destination->desc.format);
    if (format_info.depth) return;
    const uint32 block_w = format_info.block_extent.x ? format_info.block_extent.x : 1;
    const uint32 block_h = format_info.block_extent.y ? format_info.block_extent.y : 1;
    const uint32 bytes_per_block = format_info.bytes_per_block ? format_info.bytes_per_block : 4;

    const uint32 width_in_blocks = (width + block_w - 1) / block_w;
    const uint32 height_in_blocks = (height + block_h - 1) / block_h;
    const uint32 aligned_copy_width = width_in_blocks * block_w;
    const uint32 aligned_copy_height = height_in_blocks * block_h;
    const uint64 row_bytes = static_cast<uint64>(width_in_blocks) * bytes_per_block;
    const uint64 row_pitch = copy.row_pitch_bytes ? copy.row_pitch_bytes : row_bytes;
    const uint64 slice_pitch = copy.slice_pitch_bytes ? copy.slice_pitch_bytes : row_pitch * height_in_blocks;

    WGPUTextureAspect aspect = WGPUTextureAspect_All;
    if (format_info.depth && !format_info.stencil) aspect = WGPUTextureAspect_DepthOnly;
    else if (!format_info.depth && format_info.stencil) aspect = WGPUTextureAspect_StencilOnly;

    // Fast path: single copy when height <= 1 and depth <= 1 and slices <= 1
    if (height_in_blocks <= 1 && depth <= 1 && slices <= 1)
    {
        const WGPUTexelCopyBufferInfo src_view = {
            .layout = {
                .offset = src_info.offset,
                .bytesPerRow = WGPU_COPY_STRIDE_UNDEFINED,
                .rowsPerImage = WGPU_COPY_STRIDE_UNDEFINED,
            },
            .buffer = src_info.buffer,
        };
        const WGPUTexelCopyTextureInfo dst_view = {
            .texture = destination->texture,
            .mipLevel = copy.mip_level,
            .origin = {
                .x = copy.offset.x,
                .y = copy.offset.y,
                .z = (destination->desc.type == TextureType::three_d ? copy.offset.z : copy.base_slice),
            },
            .aspect = aspect,
        };
        const WGPUExtent3D copy_size = { .width = aligned_copy_width, .height = aligned_copy_height, .depthOrArrayLayers = 1 };
        wgpuCommandEncoderCopyBufferToTexture(commands->encoder, &src_view, &dst_view, &copy_size);
        return;
    }

    // Fast path: 256-byte aligned row pitch
    if (row_pitch % 256 == 0 && ((slices <= 1 && depth <= 1) || slice_pitch % row_pitch == 0))
    {
        const WGPUTexelCopyBufferInfo src_view = {
            .layout = {
                .offset = src_info.offset,
                .bytesPerRow = static_cast<uint32>(row_pitch),
                .rowsPerImage = (slices <= 1 && depth <= 1) ? height_in_blocks : static_cast<uint32>(slice_pitch / row_pitch),
            },
            .buffer = src_info.buffer,
        };
        const WGPUTexelCopyTextureInfo dst_view = {
            .texture = destination->texture,
            .mipLevel = copy.mip_level,
            .origin = {
                .x = copy.offset.x,
                .y = copy.offset.y,
                .z = (destination->desc.type == TextureType::three_d ? copy.offset.z : copy.base_slice),
            },
            .aspect = aspect,
        };
        const WGPUExtent3D copy_size = {
            .width = aligned_copy_width,
            .height = aligned_copy_height,
            .depthOrArrayLayers = (destination->desc.type == TextureType::three_d ? depth : slices),
        };
        wgpuCommandEncoderCopyBufferToTexture(commands->encoder, &src_view, &dst_view, &copy_size);
        return;
    }

    // Robust path: row-by-row copy for unaligned / tightly packed row pitches
    for (uint32 s = 0; s < slices; ++s)
    {
        const uint32 slice_idx = copy.base_slice + s;
        for (uint32 z = 0; z < depth; ++z)
        {
            for (uint32 y = 0; y < height_in_blocks; ++y)
            {
                const uint64 plane_offset = (destination->desc.type == TextureType::three_d)
                                                ? (static_cast<uint64>(z) * slice_pitch)
                                                : (static_cast<uint64>(s) * slice_pitch);
                const uint64 row_offset = src_info.offset + plane_offset + static_cast<uint64>(y) * row_pitch;
                const WGPUTexelCopyBufferInfo src_view = {
                    .layout = {
                        .offset = row_offset,
                        .bytesPerRow = WGPU_COPY_STRIDE_UNDEFINED,
                        .rowsPerImage = WGPU_COPY_STRIDE_UNDEFINED,
                    },
                    .buffer = src_info.buffer,
                };
                const WGPUTexelCopyTextureInfo dst_view = {
                    .texture = destination->texture,
                    .mipLevel = copy.mip_level,
                    .origin = {
                        .x = copy.offset.x,
                        .y = copy.offset.y + y * block_h,
                        .z = (destination->desc.type == TextureType::three_d ? copy.offset.z + z : slice_idx),
                    },
                    .aspect = aspect,
                };
                const WGPUExtent3D copy_size = {
                    .width = aligned_copy_width,
                    .height = block_h,
                    .depthOrArrayLayers = 1,
                };
                wgpuCommandEncoderCopyBufferToTexture(commands->encoder, &src_view, &dst_view, &copy_size);
            }
        }
    }
}

void copy_texture_to_memory(CommandBuffer* commands, Texture* source, GpuRange destination, const TextureCopyDesc& copy) noexcept
{
    assert(commands && commands->encoder && source && source->texture);
    if (!destination.gpu) return;
    const GpuAddressInfo dst_info = resolve_gpu_address(commands->device, destination.gpu);
    track_command_buffer_heap(commands, dst_info.owner);

    end_active_compute_pass(commands);

    const uint32 mip_width = source->desc.extent.x >> copy.mip_level;
    const uint32 mip_height = source->desc.extent.y >> copy.mip_level;
    const uint32 mip_depth = source->desc.extent.z >> copy.mip_level;
    const uint32 max_w = mip_width ? mip_width : 1;
    const uint32 max_h = mip_height ? mip_height : 1;
    const uint32 max_d = mip_depth ? mip_depth : 1;

    const uint32 width = copy.extent.x ? copy.extent.x : max_w - copy.offset.x;
    const uint32 height = copy.extent.y ? copy.extent.y : max_h - copy.offset.y;
    const uint32 depth = copy.extent.z ? copy.extent.z : max_d - copy.offset.z;
    const uint32 slices = copy.slice_count ? copy.slice_count : source->desc.layer_count - copy.base_slice;

    const TextureFormatInfo format_info = get_texture_format_info(source->desc.format);
    const uint32 block_w = format_info.block_extent.x ? format_info.block_extent.x : 1;
    const uint32 block_h = format_info.block_extent.y ? format_info.block_extent.y : 1;
    const uint32 bytes_per_block = format_info.bytes_per_block ? format_info.bytes_per_block : 4;

    const uint32 width_in_blocks = (width + block_w - 1) / block_w;
    const uint32 height_in_blocks = (height + block_h - 1) / block_h;
    const uint32 aligned_copy_width = width_in_blocks * block_w;
    const uint32 aligned_copy_height = height_in_blocks * block_h;
    const uint64 row_bytes = static_cast<uint64>(width_in_blocks) * bytes_per_block;
    const uint64 row_pitch = copy.row_pitch_bytes ? copy.row_pitch_bytes : row_bytes;
    const uint64 slice_pitch = copy.slice_pitch_bytes ? copy.slice_pitch_bytes : row_pitch * height_in_blocks;

    WGPUTextureAspect aspect = WGPUTextureAspect_All;
    if (format_info.depth && !format_info.stencil) aspect = WGPUTextureAspect_DepthOnly;
    else if (!format_info.depth && format_info.stencil) aspect = WGPUTextureAspect_StencilOnly;

    // Fast path: single copy when height <= 1 and depth <= 1 and slices <= 1
    if (height_in_blocks <= 1 && depth <= 1 && slices <= 1)
    {
        const WGPUTexelCopyTextureInfo src_view = {
            .texture = source->texture,
            .mipLevel = copy.mip_level,
            .origin = {
                .x = copy.offset.x,
                .y = copy.offset.y,
                .z = (source->desc.type == TextureType::three_d ? copy.offset.z : copy.base_slice),
            },
            .aspect = aspect,
        };
        const WGPUTexelCopyBufferInfo dst_view = {
            .layout = {
                .offset = dst_info.offset,
                .bytesPerRow = WGPU_COPY_STRIDE_UNDEFINED,
                .rowsPerImage = WGPU_COPY_STRIDE_UNDEFINED,
            },
            .buffer = dst_info.buffer,
        };
        const WGPUExtent3D copy_size = { .width = aligned_copy_width, .height = aligned_copy_height, .depthOrArrayLayers = 1 };
        wgpuCommandEncoderCopyTextureToBuffer(commands->encoder, &src_view, &dst_view, &copy_size);
        if (dst_info.owner && dst_info.owner->memory == MemoryType::readback)
        {
            record_readback_write(commands, dst_info.owner, dst_info.offset, static_cast<uint64>(width_in_blocks) * bytes_per_block);
        }
        return;
    }

    // Fast path: 256-byte aligned row pitch
    if (row_pitch % 256 == 0 && ((slices <= 1 && depth <= 1) || slice_pitch % row_pitch == 0))
    {
        const WGPUTexelCopyTextureInfo src_view = {
            .texture = source->texture,
            .mipLevel = copy.mip_level,
            .origin = {
                .x = copy.offset.x,
                .y = copy.offset.y,
                .z = (source->desc.type == TextureType::three_d ? copy.offset.z : copy.base_slice),
            },
            .aspect = aspect,
        };
        const WGPUTexelCopyBufferInfo dst_view = {
            .layout = {
                .offset = dst_info.offset,
                .bytesPerRow = static_cast<uint32>(row_pitch),
                .rowsPerImage = (slices <= 1 && depth <= 1) ? height_in_blocks : static_cast<uint32>(slice_pitch / row_pitch),
            },
            .buffer = dst_info.buffer,
        };
        const WGPUExtent3D copy_size = {
            .width = aligned_copy_width,
            .height = aligned_copy_height,
            .depthOrArrayLayers = (source->desc.type == TextureType::three_d ? depth : slices),
        };
        wgpuCommandEncoderCopyTextureToBuffer(commands->encoder, &src_view, &dst_view, &copy_size);
        if (dst_info.owner && dst_info.owner->memory == MemoryType::readback)
        {
            const uint32 total_slices = (source->desc.type == TextureType::three_d ? depth : slices);
            for (uint32 s = 0; s < total_slices; ++s)
            {
                for (uint32 y = 0; y < height_in_blocks; ++y)
                {
                    const uint64 row_offset = dst_info.offset + static_cast<uint64>(s) * slice_pitch + static_cast<uint64>(y) * row_pitch;
                    record_readback_write(commands, dst_info.owner, row_offset, row_bytes);
                }
            }
        }
        return;
    }

    // Robust path: row-by-row copy for unaligned / tightly packed row pitches
    for (uint32 s = 0; s < slices; ++s)
    {
        const uint32 slice_idx = copy.base_slice + s;
        for (uint32 z = 0; z < depth; ++z)
        {
            for (uint32 y = 0; y < height_in_blocks; ++y)
            {
                const uint64 plane_offset = (source->desc.type == TextureType::three_d)
                                                ? (static_cast<uint64>(z) * slice_pitch)
                                                : (static_cast<uint64>(s) * slice_pitch);
                const uint64 row_offset = dst_info.offset + plane_offset + static_cast<uint64>(y) * row_pitch;
                const WGPUTexelCopyTextureInfo src_view = {
                    .texture = source->texture,
                    .mipLevel = copy.mip_level,
                    .origin = {
                        .x = copy.offset.x,
                        .y = copy.offset.y + y * block_h,
                        .z = (source->desc.type == TextureType::three_d ? copy.offset.z + z : slice_idx),
                    },
                    .aspect = aspect,
                };
                const WGPUTexelCopyBufferInfo dst_view = {
                    .layout = {
                        .offset = row_offset,
                        .bytesPerRow = WGPU_COPY_STRIDE_UNDEFINED,
                        .rowsPerImage = WGPU_COPY_STRIDE_UNDEFINED,
                    },
                    .buffer = dst_info.buffer,
                };
                const WGPUExtent3D copy_size = {
                    .width = aligned_copy_width,
                    .height = block_h,
                    .depthOrArrayLayers = 1,
                };
                wgpuCommandEncoderCopyTextureToBuffer(commands->encoder, &src_view, &dst_view, &copy_size);
                if (dst_info.owner && dst_info.owner->memory == MemoryType::readback)
                {
                    record_readback_write(commands, dst_info.owner, row_offset, row_bytes);
                }
            }
        }
    }
}

void barrier(CommandBuffer* commands, Stage before, Access before_access, Stage after, Access after_access) noexcept
{
    (void)before;
    const uint64 after_mask = static_cast<uint64>(after);
    const uint64 after_access_mask = static_cast<uint64>(after_access);
    const bool syncs_indirect =
        (after_mask & (static_cast<uint64>(Stage::indirect) | static_cast<uint64>(Stage::dispatch_indirect) |
                       static_cast<uint64>(Stage::all_commands))) != 0 ||
        (after_access_mask & static_cast<uint64>(Access::indirect_read)) != 0;
    if (commands && syncs_indirect)
    {
        commands->indirect_dispatch_cache_valid = false;
        commands->indirect_dispatch_src_buffer = nullptr;
    }
    if (commands && commands->compute_pass && commands->compute_pass_is_concurrent)
    {
        if (commands->pass_has_dispatched)
        {
            commands->compute_pass_barrier_pending = true;
        }
        return;
    }
    end_active_compute_pass(commands, false);
    const bool has_shader_write = (static_cast<uint64>(before_access) & static_cast<uint64>(Access::shader_write)) != 0;
    const bool has_gpu_consumer = (static_cast<uint64>(after) & ~static_cast<uint64>(Stage::host)) != 0;
    if (has_shader_write && has_gpu_consumer && commands && commands->encoder_has_shader_writes &&
        !commands->render_pass && commands->encoder && commands->device &&
        (commands->device->has_concurrent_execution || commands->device->has_heterogeneous_resource_table))
    {
        wgpuCommandEncoderMemoryBarrier(commands->encoder);
        commands->encoder_has_shader_writes = false;
    }
}

void write_timestamp(CommandBuffer* commands, uint64* cpu_destination, Stage stage) noexcept
{
    (void)stage;
    assert(commands);
    if (!commands->device || commands->device->timestamp_query_count == 0) return;
    if (!commands->recording || !cpu_destination) return;
    if (commands->timestamp_count >= commands->device->timestamp_query_count) return;
    if (commands->timestamp_count == commands->timestamp_capacity)
    {
        const uint32 new_cap = commands->timestamp_capacity == 0 ? 64 : commands->timestamp_capacity * 2;
        CommandBuffer::TimestampRecord* new_recs =
            static_cast<CommandBuffer::TimestampRecord*>(malloc(new_cap * sizeof(CommandBuffer::TimestampRecord)));
        if (commands->timestamp_records)
        {
            memcpy(new_recs, commands->timestamp_records, commands->timestamp_count * sizeof(CommandBuffer::TimestampRecord));
            free(commands->timestamp_records);
        }
        commands->timestamp_records = new_recs;
        commands->timestamp_capacity = new_cap;
    }
    uint32 query_index = 0xFFFFFFFFu;
    const uint32 rec_idx = commands->timestamp_count;
    if (commands->device->has_timestamp_query && !commands->render_pass && commands->encoder)
    {
        if (!commands->timestamp_query_set)
        {
            // Reserve query slot 0 unused (macOS Apple Silicon Metal slot-0 counter workaround) and size for pass-level writes.
            const uint32 req_cap = commands->device->timestamp_query_count * 4u + 1u;
            const uint32 cap = req_cap > 512u ? req_cap : 512u;
            const uint64 buf_bytes = static_cast<uint64>(cap) * sizeof(uint64);
            const WGPUQuerySetDescriptor qs_desc = {
                .nextInChain = nullptr,
                .label = { .data = "CommandBuffer Timestamp QuerySet", .length = WGPU_STRLEN },
                .type = WGPUQueryType_Timestamp,
                .count = cap,
            };
            commands->timestamp_query_set = wgpuDeviceCreateQuerySet(commands->device->device, &qs_desc);
            if (commands->timestamp_query_set)
            {
                const WGPUBufferDescriptor res_desc = {
                    .nextInChain = nullptr,
                    .label = { .data = "Timestamp Resolve Buffer", .length = WGPU_STRLEN },
                    .usage = WGPUBufferUsage_QueryResolve | WGPUBufferUsage_CopySrc,
                    .size = buf_bytes,
                    .mappedAtCreation = WGPU_FALSE,
                };
#if !defined(__EMSCRIPTEN__)
                const bool pmap_rb = commands->device->has_persistent_map;
#else
                const bool pmap_rb = false;
#endif
                const WGPUBufferDescriptor rb_desc = {
                    .nextInChain = nullptr,
                    .label = { .data = "Timestamp Readback Buffer", .length = WGPU_STRLEN },
                    .usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead,
                    .size = buf_bytes,
                    .mappedAtCreation = pmap_rb ? WGPU_TRUE : WGPU_FALSE,
                };
                commands->timestamp_resolve_buffer = wgpuDeviceCreateBuffer(commands->device->device, &res_desc);
                commands->timestamp_readback_buffer = wgpuDeviceCreateBuffer(commands->device->device, &rb_desc);
                if (commands->timestamp_resolve_buffer && commands->timestamp_readback_buffer)
                {
                    if (pmap_rb)
                    {
                        commands->timestamp_readback_mapped = static_cast<const uint64*>(
                            wgpuBufferGetMappedRange(commands->timestamp_readback_buffer, 0u, static_cast<size_t>(buf_bytes)));
                    }
                    commands->timestamp_query_capacity = cap;
                }
                else
                {
                    if (commands->timestamp_resolve_buffer)
                    {
                        wgpuBufferDestroy(commands->timestamp_resolve_buffer);
                        wgpuBufferRelease(commands->timestamp_resolve_buffer);
                        commands->timestamp_resolve_buffer = nullptr;
                    }
                    if (commands->timestamp_readback_buffer)
                    {
                        wgpuBufferDestroy(commands->timestamp_readback_buffer);
                        wgpuBufferRelease(commands->timestamp_readback_buffer);
                        commands->timestamp_readback_buffer = nullptr;
                    }
                    wgpuQuerySetDestroy(commands->timestamp_query_set);
                    wgpuQuerySetRelease(commands->timestamp_query_set);
                    commands->timestamp_query_set = nullptr;
                }
            }
        }
        if (commands->timestamp_query_set && commands->timestamp_query_capacity > 1u)
        {
            end_active_compute_pass(commands, false);
            if (commands->hw_timestamp_count == 0u)
            {
                commands->hw_timestamp_count = 1u;
            }
            if (commands->last_pass_end_ts_query != 0xFFFFFFFFu)
            {
                query_index = commands->last_pass_end_ts_query;
                commands->last_pass_end_ts_query = 0xFFFFFFFFu;
            }
            else if (commands->pending_begin_ts_record != 0xFFFFFFFFu)
            {
                if (commands->prev_end_ts_query != 0xFFFFFFFFu)
                {
                    commands->timestamp_records[commands->pending_begin_ts_record].query_index = commands->prev_end_ts_query;
                    query_index = commands->prev_end_ts_query;
                }
                commands->pending_begin_ts_record = 0xFFFFFFFFu;
            }
            else
            {
                commands->pending_begin_ts_record = rec_idx;
            }
        }
    }
    commands->timestamp_records[commands->timestamp_count++] = {
        .destination = cpu_destination,
        .recorded_time = 0,
        .query_index = query_index,
    };
}

void read_timestamps(CommandPool* pool) noexcept
{
    assert(pool);
    for (CommandBuffer* cb = pool->first; cb != nullptr; cb = cb->next)
    {
        if (!cb->submitted || cb->timestamp_count == 0) continue;
        const uint32 resolve_count = cb->hw_timestamp_count > 1u ? (cb->hw_timestamp_count - 1u) : 0u;
        if (resolve_count > 0u && cb->timestamp_readback_buffer && pool->device && pool->device->instance)
        {
            if (cb->timestamp_readback_mapped)
            {
                for (uint32 i = 0; i < cb->timestamp_count; ++i)
                {
                    const uint32 qidx = cb->timestamp_records[i].query_index;
                    if (qidx >= 1u && qidx < cb->hw_timestamp_count && cb->timestamp_readback_mapped[qidx - 1u] != 0u)
                    {
                        cb->timestamp_records[i].recorded_time = cb->timestamp_readback_mapped[qidx - 1u];
                    }
                }
            }
            else
            {
                const uint64 resolve_bytes = static_cast<uint64>(resolve_count) * sizeof(uint64);
                MapCallbackContext map_ctx = { .done = false, .status = WGPUMapAsyncStatus_Error };
                const WGPUBufferMapCallbackInfo cb_info = {
                    .nextInChain = nullptr,
                    .mode = WGPUCallbackMode_WaitAnyOnly,
                    .callback = on_buffer_mapped,
                    .userdata1 = &map_ctx,
                    .userdata2 = nullptr,
                };
                const WGPUFuture map_future = wgpuBufferMapAsync(
                    cb->timestamp_readback_buffer, WGPUMapMode_Read, 0u, static_cast<size_t>(resolve_bytes), cb_info);
                WGPUWaitStatus wait_status = WGPUWaitStatus_Error;
                if (map_future.id != 0)
                {
                    WGPUFutureWaitInfo wait_info = { .future = map_future, .completed = WGPU_FALSE };
                    wait_status = wgpuInstanceWaitAny(pool->device->instance, 1, &wait_info, UINT64_MAX);
                }
                if (wait_status == WGPUWaitStatus_Success && map_ctx.done && map_ctx.status == WGPUMapAsyncStatus_Success)
                {
                    const uint64* gpu_ts = static_cast<const uint64*>(
                        wgpuBufferGetConstMappedRange(cb->timestamp_readback_buffer, 0u, static_cast<size_t>(resolve_bytes)));
                    if (gpu_ts)
                    {
                        for (uint32 i = 0; i < cb->timestamp_count; ++i)
                        {
                            const uint32 qidx = cb->timestamp_records[i].query_index;
                            if (qidx >= 1u && qidx < cb->hw_timestamp_count && gpu_ts[qidx - 1u] != 0u)
                            {
                                cb->timestamp_records[i].recorded_time = gpu_ts[qidx - 1u];
                            }
                        }
                    }
                }
                wgpuBufferUnmap(cb->timestamp_readback_buffer);
            }
        }
        for (uint32 i = 0; i < cb->timestamp_count; ++i)
        {
            if (cb->timestamp_records[i].destination)
            {
                *cb->timestamp_records[i].destination = cb->timestamp_records[i].recorded_time;
            }
        }
        cb->timestamp_count = 0;
        cb->hw_timestamp_count = 0;
        cb->pending_begin_ts_record = 0xFFFFFFFFu;
        cb->last_pass_end_ts_query = 0xFFFFFFFFu;
        cb->prev_end_ts_query = 0xFFFFFFFFu;
    }
}

GpuHeap create_gpu_heap(Device* device, uint64 byte_count, MemoryType memory) noexcept
{
    assert(device);
    if (byte_count == 0) return {};

    constexpr uint64 sync_chunk_size = 256;
#if defined(__wasm32__)
    if (byte_count > Device::max_heap_bytes)
    {
        report_error("create_gpu_heap", "heap size exceeds 4095 MB Wasm32 virtual address space limit");
        return {};
    }
    const uint64 aligned_size = (byte_count + sync_chunk_size - 1) & ~(sync_chunk_size - 1);
    if (aligned_size > Device::max_heap_bytes)
    {
        report_error("create_gpu_heap", "heap size exceeds 4095 MB Wasm32 virtual address space limit");
        return {};
    }
#else
    if (byte_count > UINT32_MAX)
    {
        report_error("create_gpu_heap", "heap size exceeds 4 GB ResourceTable storage buffer limit");
        return {};
    }
    const uint64 aligned_size = (byte_count + sync_chunk_size - 1) & ~(sync_chunk_size - 1);
    if (aligned_size > UINT32_MAX)
    {
        report_error("create_gpu_heap", "heap size exceeds 4 GB ResourceTable storage buffer limit");
        return {};
    }
#endif

    uint64 device_limit = device->max_buffer_size;
    if (memory != MemoryType::readback && device->max_storage_buffer_binding_size != 0 &&
        (device_limit == 0 || device->max_storage_buffer_binding_size < device_limit))
    {
        device_limit = device->max_storage_buffer_binding_size;
    }
    if (device_limit != 0 && aligned_size > device_limit)
    {
        char msg[160];
        snprintf(msg, sizeof(msg), "heap size (%llu bytes) exceeds WebGPU device limit (%llu bytes)",
                 static_cast<unsigned long long>(aligned_size), static_cast<unsigned long long>(device_limit));
        report_error("create_gpu_heap", msg);
        return {};
    }

#if defined(__wasm32__)
    const uint32 num_pages = static_cast<uint32>((aligned_size + Device::wasm32_page_size - 1u) >> Device::wasm32_page_shift);
    assert(num_pages >= 1u && num_pages < Device::wasm32_page_count);
#endif

    WGPUBufferDescriptor buffer_desc = {
        .nextInChain = nullptr,
        .label = { .data = "GpuHeap Buffer", .length = WGPU_STRLEN },
        .usage = WGPUBufferUsage_None,
        .size = aligned_size,
        .mappedAtCreation = WGPU_FALSE,
    };
    if (memory == MemoryType::readback)
    {
        buffer_desc.label = { .data = "GpuHeap Readback Buffer", .length = WGPU_STRLEN };
        buffer_desc.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
#if !defined(__EMSCRIPTEN__)
        buffer_desc.mappedAtCreation = device->has_persistent_map ? WGPU_TRUE : WGPU_FALSE;
#else
        buffer_desc.mappedAtCreation = WGPU_FALSE;
#endif
    }
    else if (memory == MemoryType::gpu_only)
    {
        buffer_desc.label = { .data = "GpuHeap Private Buffer", .length = WGPU_STRLEN };
        buffer_desc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst |
                            WGPUBufferUsage_Index | WGPUBufferUsage_Indirect;
        buffer_desc.mappedAtCreation = WGPU_FALSE;
    }
    else
    {
        buffer_desc.label = { .data = "GpuHeap Upload Buffer", .length = WGPU_STRLEN };
        if (device->has_persistent_map)
        {
            buffer_desc.usage = WGPUBufferUsage_MapWrite | WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc |
                                WGPUBufferUsage_CopyDst | WGPUBufferUsage_Index | WGPUBufferUsage_Indirect;
            buffer_desc.mappedAtCreation = WGPU_TRUE;
        }
        else
        {
            buffer_desc.usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopySrc | WGPUBufferUsage_CopyDst |
                                WGPUBufferUsage_Index | WGPUBufferUsage_Indirect;
            buffer_desc.mappedAtCreation = WGPU_FALSE;
        }
    }

    WGPUBuffer buffer = wgpuDeviceCreateBuffer(device->device, &buffer_desc);
    if (!buffer)
    {
        report_error("create_gpu_heap", "wgpuDeviceCreateBuffer failed");
        return {};
    }

    byte* cpu_shadow = nullptr;
    byte* synced_snapshot = nullptr;
    void* raw_alloc = nullptr;
    void* raw_snap = nullptr;

#if !defined(__EMSCRIPTEN__)
    const bool use_persistent_map = device->has_persistent_map &&
        (memory == MemoryType::cpu_visible || memory == MemoryType::readback);
#else
    const bool use_persistent_map = device->has_persistent_map && memory == MemoryType::cpu_visible;
#endif
    if (use_persistent_map)
    {
        cpu_shadow = static_cast<byte*>(wgpuBufferGetMappedRange(buffer, 0, static_cast<size_t>(aligned_size)));
        assert(cpu_shadow != nullptr);
        memset(cpu_shadow, 0, static_cast<size_t>(aligned_size));
    }
    else if (memory == MemoryType::cpu_visible || memory == MemoryType::readback)
    {
        const int ret1 = posix_memalign(&raw_alloc, 16, static_cast<size_t>(aligned_size));
        const int ret2 = posix_memalign(&raw_snap, 16, static_cast<size_t>(aligned_size));
        if (ret1 != 0 || !raw_alloc || ret2 != 0 || !raw_snap)
        {
            if (raw_alloc) free(raw_alloc);
            if (raw_snap) free(raw_snap);
            wgpuBufferDestroy(buffer);
            wgpuBufferRelease(buffer);
            report_error("create_gpu_heap", "failed to allocate 16-byte aligned CPU shadow memory");
            return {};
        }
        cpu_shadow = static_cast<byte*>(raw_alloc);
        synced_snapshot = static_cast<byte*>(raw_snap);
        memset(cpu_shadow, 0, static_cast<size_t>(aligned_size));
        memset(synced_snapshot, 0, static_cast<size_t>(aligned_size));
    }

    const WGPUBindingResource binding = {
        .nextInChain = nullptr,
        .buffer = buffer,
        .offset = 0,
        .size = aligned_size,
        .sampler = nullptr,
        .textureView = nullptr,
    };

    uint32 heap_id = 0;
    uint32 table_slot = 0;
    bool had_free_slot = false;
#if defined(__wasm32__)
    uint32 first_page = 0;
    bool va_exhausted = false;
#endif

    for (uint32 attempt = 0; attempt < 3 && heap_id == 0; ++attempt)
    {
        had_free_slot = false;
        device->heap_lock.lock();
#if defined(__wasm32__)
        first_page = 0;
        uint32 run_start = 1u;
        uint32 run_len = 0u;
        for (uint32 p = 1u; p < Device::wasm32_page_count; ++p)
        {
            if (device->page_owner_heap_id[p] == 0u)
            {
                if (run_len == 0u) run_start = p;
                if (++run_len == num_pages)
                {
                    first_page = run_start;
                    break;
                }
            }
            else
            {
                run_len = 0u;
            }
        }
        if (first_page == 0u)
        {
            va_exhausted = true;
            device->heap_lock.unlock();
            break;
        }
#endif
        if (memory != MemoryType::readback)
        {
            device->table_lock.lock();
        }

        for (uint32 i = 1; i < Device::max_heaps; ++i)
        {
            const uint32 candidate = (device->next_heap_id + i - 1) % (Device::max_heaps - 1) + 1;
            if (device->heap_table[candidate]) continue;
            had_free_slot = true;
            if (memory != MemoryType::readback)
            {
                const uint32 slot = Device::buffer_heap_slot_base + candidate;
                if (device->has_heterogeneous_resource_table && device->resource_table)
                {
                    if (wgpuResourceTableUpdate(device->resource_table, slot, &binding) != WGPUStatus_Success)
                    {
                        continue;
                    }
                    for (uint32 c = 0; c < Device::resource_table_cache_size; ++c)
                    {
                        ResourceTableCacheEntry& entry = device->resource_table_cache[c];
                        if (entry.table && wgpuResourceTableUpdate(entry.table, slot, &binding) != WGPUStatus_Success)
                        {
                            release_resource_table_cache_entry(&entry, false);
                        }
                    }
                }
                table_slot = slot;
            }
            heap_id = candidate;
            device->next_heap_id = (candidate % (Device::max_heaps - 1)) + 1;
            break;
        }

        if (heap_id != 0)
        {
            if (memory != MemoryType::readback)
            {
                device->table_lock.unlock();
            }
            break;
        }

        if (memory != MemoryType::readback)
        {
            device->table_lock.unlock();
        }
        device->heap_lock.unlock();

        if (!had_free_slot || memory == MemoryType::readback)
        {
            break;
        }
        if (attempt == 0)
        {
            wgpuInstanceProcessEvents(device->instance);
        }
        else
        {
            wait_idle(device);
        }
    }

    if (heap_id == 0)
    {
        if (raw_alloc) free(raw_alloc);
        if (raw_snap) free(raw_snap);
        wgpuBufferDestroy(buffer);
        wgpuBufferRelease(buffer);
#if defined(__wasm32__)
        if (va_exhausted)
        {
            report_error("create_gpu_heap", "virtual address space exhausted (4095 MB Wasm32 limit)");
            return {};
        }
#endif
        report_error("create_gpu_heap", had_free_slot
            ? "all free ResourceTable buffer slots are cooling down on GPU"
            : "exceeded maximum active GPU heaps");
        return {};
    }

    uint64 base_addr = 0;
#if defined(__wasm32__)
    base_addr = static_cast<uint64>(first_page) << Device::wasm32_page_shift;
#else
    if (memory == MemoryType::readback)
    {
        base_addr = static_cast<uint64>(0x8000'0000u + heap_id) << 32;
    }
    else
    {
        base_addr = static_cast<uint64>(table_slot) << 32;
    }
#endif

    GpuHeapOwner* owner = new GpuHeapOwner{
        .device = device,
        .buffer = buffer,
        .byte_count = byte_count,
        .aligned_size = aligned_size,
        .memory = memory,
        .cpu_shadow = cpu_shadow,
        .synced_snapshot = synced_snapshot,
        .raw_allocation = raw_alloc,
        .raw_snapshot = raw_snap,
        .base_address = base_addr,
        .heap_id = heap_id,
        .table_slot = table_slot,
#if defined(__wasm32__)
        .first_page = first_page,
        .page_count = num_pages,
#endif
        .next = nullptr,
        .prev = nullptr,
        .readback_next = nullptr,
        .readback_prev = nullptr,
    };

    __atomic_store_n(&device->heap_table[heap_id], owner, __ATOMIC_RELEASE);
#if defined(__wasm32__)
    for (uint32 p = first_page; p < first_page + num_pages; ++p)
    {
        __atomic_store_n(&device->page_owner_heap_id[p], static_cast<uint8>(heap_id), __ATOMIC_RELEASE);
    }
    if (memory != MemoryType::readback)
    {
        const uint32 base_addr_u32 = static_cast<uint32>(base_addr);
        for (uint32 p = first_page; p < first_page + num_pages; ++p)
        {
            device->page_table_shadow[p * 2u] = table_slot;
            device->page_table_shadow[p * 2u + 1u] = base_addr_u32;
        }
        if (device->page_table_buffer && device->queues && device->queues[0].queue)
        {
            wgpuQueueWriteBuffer(device->queues[0].queue, device->page_table_buffer,
                                 static_cast<uint64>(first_page) * 8ull,
                                 &device->page_table_shadow[first_page * 2u],
                                 static_cast<size_t>(num_pages) * 8u);
        }
    }
#endif
    if (memory == MemoryType::gpu_only)
    {
        __atomic_add_fetch(&device->gpu_only_heap_count, 1u, __ATOMIC_RELEASE);
    }
    if (memory != MemoryType::readback)
    {
        __atomic_add_fetch(&device->heap_generation, 1ull, __ATOMIC_RELEASE);
    }

    if (memory == MemoryType::cpu_visible)
    {
        owner->next = device->cpu_visible_heaps;
        if (device->cpu_visible_heaps) device->cpu_visible_heaps->prev = owner;
        device->cpu_visible_heaps = owner;
    }
    else if (memory == MemoryType::readback)
    {
        owner->readback_next = device->readback_heaps;
        if (device->readback_heaps) device->readback_heaps->readback_prev = owner;
        device->readback_heaps = owner;
    }

    device->heap_lock.unlock();

    return {
        .range = {
            .cpu = cpu_shadow,
            .gpu = reinterpret_cast<byte*>(static_cast<uintptr>(owner->base_address)),
            .size = byte_count,
        },
        .owner = owner,
    };
}

void destroy_gpu_heap(const GpuHeap& heap) noexcept
{
    if (!heap.owner) return;

    GpuHeapOwner* owner = const_cast<GpuHeapOwner*>(heap.owner);
    Device* device = owner->device;
    assert(device);

    device->heap_lock.lock();

    if (owner->memory == MemoryType::cpu_visible)
    {
        if (owner->prev) owner->prev->next = owner->next;
        else if (device->cpu_visible_heaps == owner) device->cpu_visible_heaps = owner->next;
        if (owner->next) owner->next->prev = owner->prev;
    }
    else if (owner->memory == MemoryType::readback)
    {
        if (owner->readback_prev) owner->readback_prev->readback_next = owner->readback_next;
        else if (device->readback_heaps == owner) device->readback_heaps = owner->readback_next;
        if (owner->readback_next) owner->readback_next->readback_prev = owner->readback_prev;
    }

#if defined(__wasm32__)
    if (owner->first_page > 0u && owner->page_count > 0u &&
        owner->first_page + owner->page_count <= Device::wasm32_page_count)
    {
        for (uint32 p = owner->first_page; p < owner->first_page + owner->page_count; ++p)
        {
            __atomic_store_n(&device->page_owner_heap_id[p], static_cast<uint8>(0u), __ATOMIC_RELEASE);
        }
        if (owner->memory != MemoryType::readback)
        {
            for (uint32 p = owner->first_page; p < owner->first_page + owner->page_count; ++p)
            {
                device->page_table_shadow[p * 2u] = 0xFFFFFFFFu;
                device->page_table_shadow[p * 2u + 1u] = 0u;
            }
            if (device->page_table_buffer && device->queues && device->queues[0].queue)
            {
                wgpuQueueWriteBuffer(device->queues[0].queue, device->page_table_buffer,
                                     static_cast<uint64>(owner->first_page) * 8ull,
                                     &device->page_table_shadow[owner->first_page * 2u],
                                     static_cast<size_t>(owner->page_count) * 8u);
            }
        }
    }
#endif

    if (owner->heap_id > 0 && owner->heap_id < Device::max_heaps)
    {
        assert(device->heap_table[owner->heap_id] == owner);
        __atomic_store_n(&device->heap_table[owner->heap_id], static_cast<GpuHeapOwner*>(nullptr), __ATOMIC_RELEASE);
    }

    if (owner->memory == MemoryType::gpu_only)
    {
        __atomic_sub_fetch(&device->gpu_only_heap_count, 1u, __ATOMIC_RELEASE);
    }

    if (owner->memory != MemoryType::readback)
    {
        __atomic_add_fetch(&device->heap_generation, 1ull, __ATOMIC_RELEASE);
        device->table_lock.lock();
        if (device->has_heterogeneous_resource_table && owner->table_slot > Device::buffer_heap_slot_base)
        {
            if (device->resource_table)
            {
                wgpuResourceTableRemove(device->resource_table, owner->table_slot);
            }
            for (uint32 c = 0; c < Device::resource_table_cache_size; ++c)
            {
                if (device->resource_table_cache[c].table)
                {
                    wgpuResourceTableRemove(device->resource_table_cache[c].table, owner->table_slot);
                }
            }
        }
        device->table_lock.unlock();
    }

    device->heap_lock.unlock();

    if (owner->buffer)
    {
        wgpuBufferDestroy(owner->buffer);
        wgpuBufferRelease(owner->buffer);
        owner->buffer = nullptr;
    }

    if (owner->raw_allocation)
    {
        free(owner->raw_allocation);
        owner->raw_allocation = nullptr;
        owner->cpu_shadow = nullptr;
    }
    if (owner->raw_snapshot)
    {
        free(owner->raw_snapshot);
        owner->raw_snapshot = nullptr;
        owner->synced_snapshot = nullptr;
    }
    if (owner->pending_ranges)
    {
        free(owner->pending_ranges);
        owner->pending_ranges = nullptr;
    }

    delete owner;
}

TextureHeap create_texture_heap(Device* device, uint64 byte_count) noexcept
{
    assert(device);
    TextureHeapOwner* owner = new TextureHeapOwner{};
    owner->device = device;
    return {
        .size = byte_count,
        .owner = owner,
    };
}

void destroy_texture_heap(const TextureHeap& heap) noexcept
{
    if (heap.owner)
    {
        delete const_cast<TextureHeapOwner*>(heap.owner);
    }
}

SizeAlign get_texture_size_align(Device* device, const TextureDesc& desc) noexcept
{
    (void)device;
    if ((static_cast<uint32>(desc.usage) & static_cast<uint32>(TextureUsage::transient_attachment)) != 0)
    {
        return {.size = 0, .align = 1};
    }
    const TextureFormatInfo info = get_texture_format_info(desc.format);
    const uint32 block_w = info.block_extent.x ? info.block_extent.x : 1;
    const uint32 block_h = info.block_extent.y ? info.block_extent.y : 1;
    const uint32 bytes_per_block = info.bytes_per_block ? info.bytes_per_block : 4;
    const uint32 base_w = desc.extent.x > 0 ? desc.extent.x : 1;
    const uint32 base_h = desc.extent.y > 0 ? desc.extent.y : 1;
    const uint32 base_d = (desc.type == TextureType::three_d) ? (desc.extent.z > 0 ? desc.extent.z : 1) : 1;
    const uint32 layers = (desc.type == TextureType::three_d) ? 1 : (desc.layer_count > 0 ? desc.layer_count : 1);
    const uint32 mips = desc.mip_levels > 0 ? desc.mip_levels : 1;

    uint64 total_size = 0;
    for (uint32 mip = 0; mip < mips; ++mip)
    {
        const uint32 mip_w = (base_w >> mip) > 0 ? (base_w >> mip) : 1;
        const uint32 mip_h = (base_h >> mip) > 0 ? (base_h >> mip) : 1;
        const uint32 mip_d = (desc.type == TextureType::three_d) ? ((base_d >> mip) > 0 ? (base_d >> mip) : 1) : 1;
        const uint64 blocks_w = (static_cast<uint64>(mip_w) + block_w - 1u) / block_w;
        const uint64 blocks_h = (static_cast<uint64>(mip_h) + block_h - 1u) / block_h;
        total_size += blocks_w * blocks_h * static_cast<uint64>(bytes_per_block) * mip_d * layers;
    }
    const uint64 aligned_size = (total_size + 255u) & ~255u;
    return {.size = aligned_size > 0 ? aligned_size : 256, .align = 256};
}

static constexpr Format srgb_view_pair(Format format) noexcept
{
    switch (format)
    {
    case Format::r8_srgb: return Format::r8_unorm;
    case Format::r8_unorm: return Format::r8_srgb;
    case Format::rg8_srgb: return Format::rg8_unorm;
    case Format::rg8_unorm: return Format::rg8_srgb;
    case Format::rgba8_srgb: return Format::rgba8_unorm;
    case Format::rgba8_unorm: return Format::rgba8_srgb;
    case Format::bgra8_srgb: return Format::bgra8_unorm;
    case Format::bgra8_unorm: return Format::bgra8_srgb;
    case Format::astc_4x4_srgb: return Format::astc_4x4_unorm;
    case Format::astc_4x4_unorm: return Format::astc_4x4_srgb;
    case Format::bc3_srgb: return Format::bc3_unorm;
    case Format::bc3_unorm: return Format::bc3_srgb;
    case Format::bc7_srgb: return Format::bc7_unorm;
    case Format::bc7_unorm: return Format::bc7_srgb;
    default: return Format::undefined;
    }
}

Texture* create_texture(Device* device, const TextureDesc& desc, const TextureHeap& heap, uint64 offset) noexcept
{
    (void)offset;
    const uint32 u = static_cast<uint32>(desc.usage);
    const bool is_transient = (u & static_cast<uint32>(TextureUsage::transient_attachment)) != 0;
    assert(device && (is_transient ? (!heap.owner || heap.owner->device == device) : (heap.owner && heap.owner->device == device)));

    WGPUTextureUsage usage = WGPUTextureUsage_None;
    if (u & static_cast<uint32>(TextureUsage::sampled))
        usage |= WGPUTextureUsage_TextureBinding;
    if (u & static_cast<uint32>(TextureUsage::storage))
        usage |= WGPUTextureUsage_StorageBinding;
    if (u & static_cast<uint32>(TextureUsage::color_attachment))
        usage |= WGPUTextureUsage_RenderAttachment;
    if (u & static_cast<uint32>(TextureUsage::depth_stencil_attachment))
        usage |= WGPUTextureUsage_RenderAttachment;
    if (u & static_cast<uint32>(TextureUsage::transfer_source))
        usage |= WGPUTextureUsage_CopySrc;
    if (u & static_cast<uint32>(TextureUsage::transfer_destination))
        usage |= WGPUTextureUsage_CopyDst;
    if (is_transient)
        usage |= WGPUTextureUsage_TransientAttachment;

    WGPUTextureDimension dim = WGPUTextureDimension_2D;
    if (desc.type == TextureType::one_d) dim = WGPUTextureDimension_1D;
    else if (desc.type == TextureType::three_d) dim = WGPUTextureDimension_3D;

    const WGPUTextureFormat base_format = to_wgpu_format(desc.format);
    WGPUTextureFormat view_formats[2] = {base_format, WGPUTextureFormat_Undefined};
    size_t view_format_count = 0;
    if (!is_transient && (desc.mutable_format || desc.srgb_views))
    {
        const WGPUTextureFormat paired_format = to_wgpu_format(srgb_view_pair(desc.format));
        if (paired_format != WGPUTextureFormat_Undefined)
        {
            view_formats[0] = base_format;
            view_formats[1] = paired_format;
            view_format_count = 2;
        }
    }

    const WGPUTextureDescriptor wgpu_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Texture", .length = WGPU_STRLEN },
        .usage = usage,
        .dimension = dim,
        .size = {
            .width = desc.extent.x > 0 ? desc.extent.x : 1,
            .height = desc.extent.y > 0 ? desc.extent.y : 1,
            .depthOrArrayLayers = (desc.type == TextureType::three_d) ? (desc.extent.z > 0 ? desc.extent.z : 1)
                                                                  : (desc.layer_count > 0 ? desc.layer_count : 1),
        },
        .format = base_format,
        .mipLevelCount = desc.mip_levels > 0 ? desc.mip_levels : 1,
        .sampleCount = 1,
        .viewFormatCount = view_format_count,
        .viewFormats = view_format_count ? view_formats : nullptr,
    };

    WGPUTexture tex = wgpuDeviceCreateTexture(device->device, &wgpu_desc);
    if (!tex)
    {
        report_error("create_texture", "wgpuDeviceCreateTexture failed");
        return nullptr;
    }

    Texture* result = new Texture{};
    result->device = device;
    result->texture = tex;
    result->desc = desc;
    return result;
}

void destroy_texture(Texture* texture) noexcept
{
    if (!texture) return;
    if (texture->device)
    {
        Device* device = texture->device;
        device->table_lock.lock();
        for (TextureDescriptorHeap* heap = device->texture_heaps; heap != nullptr; heap = heap->next_heap)
        {
            if (!heap->entries) continue;
            bool modified = false;
            for (uint32 i = 0; i < heap->capacity; ++i)
            {
                if (heap->entries[i].texture == texture)
                {
                    modified = true;
                    if (heap->entries[i].view) wgpuTextureViewRelease(heap->entries[i].view);
                    heap->entries[i] = {};
                }
            }
            if (modified)
            {
                __atomic_add_fetch(&heap->generation, 1ull, __ATOMIC_RELEASE);
                for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
                {
                    ResourceTableCacheEntry& rt = device->resource_table_cache[i];
                    if (rt.table && rt.texture_heap == heap)
                    {
                        release_resource_table_cache_entry(&rt, false);
                    }
                }
            }
        }
        if (texture->texture)
        {
            for (uint32 i = 0; i < Device::resource_table_cache_size; ++i)
            {
                ResourceTableCacheEntry& rt = device->resource_table_cache[i];
                if (rt.table && storage_texture_list_contains(rt.storage_textures, texture->texture))
                {
                    release_resource_table_cache_entry(&rt, false);
                }
            }
        }
        device->table_lock.unlock();
    }
    if (texture->texture)
    {
        wgpuTextureDestroy(texture->texture);
        wgpuTextureRelease(texture->texture);
    }
    delete texture;
}

void initialize_texture(CommandBuffer* commands, Texture* texture) noexcept
{
    assert(commands && commands->recording && !commands->render_pass && texture && texture->texture);
    end_active_compute_pass(commands);
}

static WGPUTextureViewDimension resolve_texture_view_dimension(const Texture* texture, TextureDescriptorType type,
                                                               const TextureDescriptorDesc& desc) noexcept
{
    if (texture->desc.type == TextureType::one_d) return WGPUTextureViewDimension_1D;
    if (texture->desc.type == TextureType::three_d) return WGPUTextureViewDimension_3D;
    if (type == TextureDescriptorType::storage &&
        (texture->desc.type == TextureType::cube || texture->desc.type == TextureType::cube_array))
    {
        return WGPUTextureViewDimension_2DArray;
    }
    if (texture->desc.type == TextureType::cube_array) return WGPUTextureViewDimension_CubeArray;
    if (texture->desc.type == TextureType::cube)
    {
        const uint32 layers = desc.layer_count ? desc.layer_count : (texture->desc.layer_count - desc.base_layer);
        return (layers > 6) ? WGPUTextureViewDimension_CubeArray : WGPUTextureViewDimension_Cube;
    }
    if (texture->desc.type == TextureType::two_d_array) return WGPUTextureViewDimension_2DArray;
    const uint32 layers = desc.layer_count ? desc.layer_count : (texture->desc.layer_count - desc.base_layer);
    return (layers > 1) ? WGPUTextureViewDimension_2DArray : WGPUTextureViewDimension_2D;
}

WGPUTextureView create_texture_view(const Texture* texture, TextureDescriptorType type, const TextureDescriptorDesc& desc) noexcept
{
    if (!texture || !texture->texture) return nullptr;

    const WGPUTextureFormat format = (desc.format != Format::undefined) ? to_wgpu_format(desc.format) : to_wgpu_format(texture->desc.format);
    const WGPUTextureViewDimension dimension = resolve_texture_view_dimension(texture, type, desc);

    WGPUTextureAspect aspect = WGPUTextureAspect_All;
    if (desc.aspect == TextureAspect::depth || texture->desc.format == Format::d32_float || texture->desc.format == Format::d16_unorm)
    {
        aspect = WGPUTextureAspect_DepthOnly;
    }
    else if (desc.aspect == TextureAspect::stencil || texture->desc.format == Format::s8_uint)
    {
        aspect = WGPUTextureAspect_StencilOnly;
    }

    const WGPUTextureUsage usage = (type == TextureDescriptorType::storage) ? WGPUTextureUsage_StorageBinding : WGPUTextureUsage_TextureBinding;
    const uint32 mip_level_count = (type == TextureDescriptorType::storage)
        ? 1u
        : (desc.mip_count ? desc.mip_count : (texture->desc.mip_levels > desc.base_mip ? (texture->desc.mip_levels - desc.base_mip) : 1u));

    const WGPUTextureViewDescriptor view_desc = {
        .nextInChain = nullptr,
        .label = { .data = "TextureView", .length = WGPU_STRLEN },
        .format = format,
        .dimension = dimension,
        .baseMipLevel = desc.base_mip,
        .mipLevelCount = mip_level_count,
        .baseArrayLayer = desc.base_layer,
        .arrayLayerCount = desc.layer_count ? desc.layer_count :
            (texture->desc.layer_count > desc.base_layer ? (texture->desc.layer_count - desc.base_layer) : 1),
        .aspect = aspect,
        .usage = usage,
    };

    return wgpuTextureCreateView(texture->texture, &view_desc);
}

void destroy_texture_view(WGPUTextureView view) noexcept
{
    if (view) wgpuTextureViewRelease(view);
}

WGPUSampler create_sampler(Device* device, const SamplerDesc& desc) noexcept
{
    if (!device || !device->device) return nullptr;

    const bool aniso = desc.anisotropic;
    const WGPUFilterMode min_f = aniso ? WGPUFilterMode_Linear : to_wgpu_filter(desc.min_filter);
    const WGPUFilterMode mag_f = aniso ? WGPUFilterMode_Linear : to_wgpu_filter(desc.mag_filter);
    const WGPUMipmapFilterMode mip_f = aniso ? WGPUMipmapFilterMode_Linear : to_wgpu_mip_filter(desc.mip_filter);

    const WGPUSamplerDescriptor s_desc = {
        .nextInChain = nullptr,
        .label = { .data = "Sampler", .length = WGPU_STRLEN },
        .addressModeU = to_wgpu_address_mode(desc.address_u),
        .addressModeV = to_wgpu_address_mode(desc.address_v),
        .addressModeW = to_wgpu_address_mode(desc.address_w),
        .magFilter = mag_f,
        .minFilter = min_f,
        .mipmapFilter = mip_f,
        .lodMinClamp = 0.0f,
        .lodMaxClamp = 32.0f,
        .compare = desc.compare_enabled ? to_wgpu_compare(desc.compare) : WGPUCompareFunction_Undefined,
        .maxAnisotropy = static_cast<uint16>(aniso ? 4 : 1),
    };

    return wgpuDeviceCreateSampler(device->device, &s_desc);
}

void destroy_sampler(WGPUSampler sampler) noexcept
{
    if (sampler) wgpuSamplerRelease(sampler);
}

RenderView* create_render_view(Texture* texture, const RenderViewDesc& desc) noexcept
{
    if (!texture || !texture->texture) return nullptr;

    const Format view_format = (desc.format != Format::undefined) ? desc.format : texture->desc.format;
    const WGPUTextureFormat wgpu_format = to_wgpu_format(view_format);
    if (wgpu_format == WGPUTextureFormat_Undefined) return nullptr;

    const WGPUTextureUsage view_usage =
        (static_cast<uint32>(texture->desc.usage) & static_cast<uint32>(TextureUsage::transient_attachment)) != 0
            ? WGPUTextureUsage_None
            : WGPUTextureUsage_RenderAttachment;
    const WGPUTextureViewDescriptor view_desc = {
        .nextInChain = nullptr,
        .label = { .data = "RenderView", .length = WGPU_STRLEN },
        .format = wgpu_format,
        .dimension = WGPUTextureViewDimension_2D,
        .baseMipLevel = desc.mip_level,
        .mipLevelCount = 1,
        .baseArrayLayer = desc.slice,
        .arrayLayerCount = 1,
        .aspect = WGPUTextureAspect_All,
        .usage = view_usage,
    };
    const WGPUTextureView view = wgpuTextureCreateView(texture->texture, &view_desc);
    if (!view) return nullptr;

    RenderView* rv = new RenderView{};
    rv->view = view;
    rv->texture = texture->texture;
    rv->format = view_format;
    rv->mip = desc.mip_level;
    rv->slice = desc.slice;
    return rv;
}

void destroy_render_view(RenderView* render_view) noexcept
{
    if (!render_view) return;
    if (render_view->view) wgpuTextureViewRelease(render_view->view);
    delete render_view;
}

TextureDescriptorHeap* create_texture_descriptor_heap(Device* device, uint32 capacity) noexcept
{
    assert(device && capacity > 0);
    assert(capacity <= 32768);
    TextureDescriptorHeap* heap = new TextureDescriptorHeap{};
    heap->device = device;
    heap->capacity = capacity;
    heap->entries = new TextureDescriptorEntry[capacity]{};
    device->table_lock.lock();
    heap->next_heap = device->texture_heaps;
    if (device->texture_heaps) device->texture_heaps->prev_heap = heap;
    device->texture_heaps = heap;
    device->table_lock.unlock();
    return heap;
}

void destroy_texture_descriptor_heap(TextureDescriptorHeap* heap) noexcept
{
    if (!heap) return;
    if (heap->device)
    {
        heap->device->table_lock.lock();
        if (heap->prev_heap) heap->prev_heap->next_heap = heap->next_heap;
        else if (heap->device->texture_heaps == heap) heap->device->texture_heaps = heap->next_heap;
        if (heap->next_heap) heap->next_heap->prev_heap = heap->prev_heap;
        heap->next_heap = nullptr;
        heap->prev_heap = nullptr;
        heap->device->table_lock.unlock();
    }
    evict_resource_tables_for_heap(heap->device, heap, nullptr);
    if (heap->entries)
    {
        for (uint32 i = 0; i < heap->capacity; ++i)
        {
            if (heap->entries[i].view)
            {
                destroy_texture_view(heap->entries[i].view);
                heap->entries[i].view = nullptr;
            }
        }
        delete[] heap->entries;
    }
    delete heap;
}

void write_texture_descriptor(TextureDescriptorHeap* heap, uint32 index, const Texture* texture, TextureDescriptorType type,
                              const TextureDescriptorDesc& desc) noexcept
{
    assert(heap && heap->device);
    assert(index < heap->capacity);
    if (!texture || !texture->texture) return;

    const WGPUTextureView view = create_texture_view(texture, type, desc);
    if (!view) return;

    heap->device->table_lock.lock();
    if (heap->entries[index].view)
    {
        destroy_texture_view(heap->entries[index].view);
    }

    heap->entries[index].view = view;
    heap->entries[index].texture = texture;
    heap->entries[index].type = type;
    heap->entries[index].desc = desc;
    __atomic_add_fetch(&heap->generation, 1ull, __ATOMIC_RELEASE);
    heap->device->table_lock.unlock();
}

void copy_texture_descriptors(const TextureDescriptorHeap* source, uint32 source_index, TextureDescriptorHeap* destination,
                              uint32 destination_index, uint32 count) noexcept
{
    assert(source && destination);
    assert(source_index + count <= source->capacity);
    assert(destination_index + count <= destination->capacity);
    if (count == 0 || (source == destination && source_index == destination_index)) return;

    destination->device->table_lock.lock();
    const bool backward = (source == destination && destination_index > source_index);
    bool modified = false;
    for (uint32 step = 0; step < count; ++step)
    {
        const uint32 i = backward ? (count - 1 - step) : step;
        const uint32 dst_slot = destination_index + i;
        const TextureDescriptorEntry src_entry = source->entries[source_index + i];
        if (src_entry.view)
        {
            wgpuTextureViewAddRef(src_entry.view);
            modified = true;
        }
        TextureDescriptorEntry& dst_entry = destination->entries[dst_slot];
        if (dst_entry.view)
        {
            modified = true;
            destroy_texture_view(dst_entry.view);
        }
        dst_entry = src_entry;
    }
    if (modified)
    {
        __atomic_add_fetch(&destination->generation, 1ull, __ATOMIC_RELEASE);
    }
    destination->device->table_lock.unlock();
}

SamplerDescriptorHeap* create_sampler_descriptor_heap(Device* device, uint32 capacity) noexcept
{
    assert(device && capacity > 0);
    assert(capacity <= Device::buffer_heap_slot_base - Device::sampler_slot_base);
    SamplerDescriptorHeap* heap = new SamplerDescriptorHeap{};
    heap->device = device;
    heap->capacity = capacity;
    heap->entries = new SamplerDescriptorEntry[capacity]{};
    return heap;
}

void destroy_sampler_descriptor_heap(SamplerDescriptorHeap* heap) noexcept
{
    if (!heap) return;
    evict_resource_tables_for_heap(heap->device, nullptr, heap);
    if (heap->entries)
    {
        for (uint32 i = 0; i < heap->capacity; ++i)
        {
            if (heap->entries[i].sampler)
            {
                destroy_sampler(heap->entries[i].sampler);
                heap->entries[i].sampler = nullptr;
            }
        }
        delete[] heap->entries;
    }
    delete heap;
}

void write_sampler_descriptor(SamplerDescriptorHeap* heap, uint32 index, const SamplerDesc& desc) noexcept
{
    assert(heap && heap->device);
    assert(index < heap->capacity);

    const WGPUSampler sampler = create_sampler(heap->device, desc);
    if (!sampler) return;

    if (heap->entries[index].sampler)
    {
        destroy_sampler(heap->entries[index].sampler);
    }

    heap->entries[index].sampler = sampler;
    heap->entries[index].desc = desc;
    __atomic_add_fetch(&heap->generation, 1ull, __ATOMIC_RELEASE);
}

void copy_sampler_descriptors(const SamplerDescriptorHeap* source, uint32 source_index, SamplerDescriptorHeap* destination,
                              uint32 destination_index, uint32 count) noexcept
{
    assert(source && destination);
    assert(source_index + count <= source->capacity);
    assert(destination_index + count <= destination->capacity);
    if (count == 0 || (source == destination && source_index == destination_index)) return;

    const bool backward = (source == destination && destination_index > source_index);
    for (uint32 step = 0; step < count; ++step)
    {
        const uint32 i = backward ? (count - 1 - step) : step;
        const SamplerDescriptorEntry src_entry = source->entries[source_index + i];
        if (src_entry.sampler)
        {
            wgpuSamplerAddRef(src_entry.sampler);
        }
        SamplerDescriptorEntry& dst_entry = destination->entries[destination_index + i];
        if (dst_entry.sampler)
        {
            destroy_sampler(dst_entry.sampler);
        }
        dst_entry = src_entry;
    }
    __atomic_add_fetch(&destination->generation, 1ull, __ATOMIC_RELEASE);
}

} // namespace gpu

extern "C" bool nographicsapi_webgpu_device_has_persistent_map(const gpu::Device* device) noexcept
{
    return device != nullptr && device->has_persistent_map;
}

extern "C" bool nographicsapi_webgpu_device_has_shader_f16(const gpu::Device* device) noexcept
{
    return device != nullptr && device->has_shader_f16;
}

extern "C" bool nographicsapi_webgpu_device_has_subgroups(const gpu::Device* device) noexcept
{
    return device != nullptr && device->has_subgroups;
}

extern "C" uint32 nographicsapi_webgpu_device_subgroup_min_size(const gpu::Device* device) noexcept
{
    return device != nullptr ? device->subgroup_min_size : 0u;
}

extern "C" uint32 nographicsapi_webgpu_device_subgroup_max_size(const gpu::Device* device) noexcept
{
    return device != nullptr ? device->subgroup_max_size : 0u;
}

extern "C" bool nographicsapi_webgpu_device_has_etc2(const gpu::Device* device) noexcept
{
    return device != nullptr && device->has_texture_compression_etc2;
}

extern "C" bool nographicsapi_webgpu_device_has_atomic_vec2u_min_max(const gpu::Device* device) noexcept
{
    return device != nullptr && device->has_atomic_vec2u_min_max;
}

extern "C" NoGraphicsAPIWebGpuSwVisBuffer* nographicsapi_webgpu_create_sw_vis_buffer(gpu::Device* device, uint64 byte_size) noexcept
{
    if (!device || !device->device || !device->sw_vis_rw_bgl || !device->sw_vis_ro_bgl || byte_size == 0)
    {
        return nullptr;
    }
    const uint64 aligned_size = (byte_size + 15ull) & ~15ull;
    const WGPUBufferDescriptor desc = {
        .nextInChain = nullptr,
        .label = { .data = "SW VisBuffer (Non-ResourceTable)", .length = WGPU_STRLEN },
        .usage = WGPUBufferUsage_Storage | WGPUBufferUsage_CopyDst | WGPUBufferUsage_CopySrc,
        .size = aligned_size,
        .mappedAtCreation = WGPU_FALSE,
    };
    const WGPUBuffer buf = wgpuDeviceCreateBuffer(device->device, &desc);
    if (!buf) return nullptr;

    const WGPUBindGroupEntry bg_entry = {
        .nextInChain = nullptr,
        .binding = 0u,
        .buffer = buf,
        .offset = 0u,
        .size = aligned_size,
        .sampler = nullptr,
        .textureView = nullptr,
    };
    const WGPUBindGroupDescriptor rw_desc = {
        .nextInChain = nullptr,
        .label = { .data = "SW VisBuffer RW BindGroup", .length = WGPU_STRLEN },
        .layout = device->sw_vis_rw_bgl,
        .entryCount = 1u,
        .entries = &bg_entry,
    };
    const WGPUBindGroup rw_bg = wgpuDeviceCreateBindGroup(device->device, &rw_desc);

    const WGPUBindGroupDescriptor ro_desc = {
        .nextInChain = nullptr,
        .label = { .data = "SW VisBuffer RO BindGroup", .length = WGPU_STRLEN },
        .layout = device->sw_vis_ro_bgl,
        .entryCount = 1u,
        .entries = &bg_entry,
    };
    const WGPUBindGroup ro_bg = wgpuDeviceCreateBindGroup(device->device, &ro_desc);

    if (!rw_bg || !ro_bg)
    {
        if (rw_bg) wgpuBindGroupRelease(rw_bg);
        if (ro_bg) wgpuBindGroupRelease(ro_bg);
        wgpuBufferDestroy(buf);
        wgpuBufferRelease(buf);
        return nullptr;
    }

    NoGraphicsAPIWebGpuSwVisBuffer* out = new NoGraphicsAPIWebGpuSwVisBuffer{
        .device = device,
        .buffer = buf,
        .rw_bind_group = rw_bg,
        .ro_bind_group = ro_bg,
        .byte_size = aligned_size,
    };
    return out;
}

extern "C" void nographicsapi_webgpu_destroy_sw_vis_buffer(NoGraphicsAPIWebGpuSwVisBuffer* sw_vis) noexcept
{
    if (!sw_vis) return;
    if (sw_vis->rw_bind_group) wgpuBindGroupRelease(sw_vis->rw_bind_group);
    if (sw_vis->ro_bind_group) wgpuBindGroupRelease(sw_vis->ro_bind_group);
    if (sw_vis->buffer)
    {
        wgpuBufferDestroy(sw_vis->buffer);
        wgpuBufferRelease(sw_vis->buffer);
    }
    delete sw_vis;
}

extern "C" void nographicsapi_webgpu_clear_sw_vis_buffer(gpu::CommandBuffer* commands, NoGraphicsAPIWebGpuSwVisBuffer* sw_vis) noexcept
{
    if (!commands || !commands->recording || !commands->encoder || commands->render_pass || !sw_vis || !sw_vis->buffer)
    {
        return;
    }
    gpu::end_active_compute_pass(commands);
    wgpuCommandEncoderClearBuffer(commands->encoder, sw_vis->buffer, 0u, sw_vis->byte_size);
}

extern "C" void nographicsapi_webgpu_bind_sw_vis_buffer(gpu::CommandBuffer* commands, NoGraphicsAPIWebGpuSwVisBuffer* sw_vis) noexcept
{
    if (!commands || !commands->recording) return;
    commands->active_sw_vis_buffer = sw_vis;
}

extern "C" void nographicsapi_webgpu_copy_sw_vis_buffer_to_memory(gpu::CommandBuffer* commands,
                                                                  NoGraphicsAPIWebGpuSwVisBuffer* src,
                                                                  void* dst_gpu_ptr, uint64 byte_size) noexcept
{
    if (!commands || !commands->recording || !commands->encoder || commands->render_pass || !src || !src->buffer ||
        !dst_gpu_ptr || byte_size == 0)
    {
        return;
    }
    const gpu::GpuAddressInfo dst_info = gpu::resolve_gpu_address(commands->device, dst_gpu_ptr);
    if (!dst_info.buffer) return;
    gpu::track_command_buffer_heap(commands, dst_info.owner);
    const uint64 copy_size = (byte_size < src->byte_size) ? ((byte_size + 3ull) & ~3ull) : src->byte_size;
    if (copy_size == 0) return;
    if (dst_info.owner && dst_info.owner->memory == gpu::MemoryType::readback)
    {
        gpu::record_readback_write(commands, dst_info.owner, dst_info.offset, copy_size);
    }
    gpu::end_active_compute_pass(commands);
    wgpuCommandEncoderCopyBufferToBuffer(commands->encoder, src->buffer, 0u, dst_info.buffer, dst_info.offset, copy_size);
}

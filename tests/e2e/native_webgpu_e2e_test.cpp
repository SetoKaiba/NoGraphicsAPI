#if defined(_CPPUNWIND) || defined(__EXCEPTIONS) || defined(__cpp_exceptions)
#error NoGraphicsAPI E2E tests must be compiled with C++ exceptions disabled
#endif

#if defined(_CPPRTTI) || defined(__GXX_RTTI)
#error NoGraphicsAPI E2E tests must be compiled with RTTI disabled
#endif

#if defined(__clang__)
#if __has_feature(cxx_exceptions) || __has_feature(cxx_rtti)
#error NoGraphicsAPI E2E tests must be compiled with C++ exceptions and RTTI disabled
#endif
#endif

#include <NoGraphicsAPI/NoGraphicsAPI.hpp>
#include <NoGraphicsAPI/traits.hpp>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>

// Pure C WebGPU API header
#include <webgpu/webgpu.h>

extern "C" bool nographicsapi_webgpu_device_has_persistent_map(const gpu::Device* device) noexcept;

namespace
{

bool test_webgpu_c_abi_and_extension_types()
{
    // Verify ResourceTable SType, Feature Name, and ResourceTableUsage enum codes
    const gpu::uint32 feature_res_table = WGPUFeatureName_ChromiumExperimentalSamplingResourceTable;
    const gpu::uint32 feature_hetero_res_table = WGPUFeatureName_ChromiumExperimentalHeterogeneousResourceTable;
    const gpu::uint32 feature_concurrent_exec = WGPUFeatureName_ChromiumExperimentalConcurrentExecution;
    const gpu::uint32 feature_buf_map_ext = WGPUFeatureName_BufferMapExtendedUsages;
    const gpu::uint32 feature_persistent_map = WGPUFeatureName_ChromiumExperimentalPersistentMap;
    const gpu::uint32 stype_res_table = WGPUSType_PipelineLayoutResourceTable;
    const gpu::uint32 stype_concurrent_compute = WGPUSType_ComputePassDescriptorConcurrentDispatches;

    if (feature_res_table != 0x0005003Au)
    {
        fprintf(stderr, "FAIL: WGPUFeatureName_ChromiumExperimentalSamplingResourceTable expected 0x0005003A, got 0x%08X\n", feature_res_table);
        return false;
    }
    if (feature_hetero_res_table != 0x00050043u)
    {
        fprintf(stderr, "FAIL: WGPUFeatureName_ChromiumExperimentalHeterogeneousResourceTable expected 0x00050043, got 0x%08X\n",
                feature_hetero_res_table);
        return false;
    }
    if (feature_concurrent_exec != 0x00050044u)
    {
        fprintf(stderr, "FAIL: WGPUFeatureName_ChromiumExperimentalConcurrentExecution expected 0x00050044, got 0x%08X\n",
                feature_concurrent_exec);
        return false;
    }
    if (feature_buf_map_ext != 0x00050013u)
    {
        fprintf(stderr, "FAIL: WGPUFeatureName_BufferMapExtendedUsages expected 0x00050013, got 0x%08X\n",
                feature_buf_map_ext);
        return false;
    }
    if (feature_persistent_map != 0x00050045u)
    {
        fprintf(stderr, "FAIL: WGPUFeatureName_ChromiumExperimentalPersistentMap expected 0x00050045, got 0x%08X\n",
                feature_persistent_map);
        return false;
    }
    if (stype_concurrent_compute != 0x00050057u)
    {
        fprintf(stderr, "FAIL: WGPUSType_ComputePassDescriptorConcurrentDispatches expected 0x00050057, got 0x%08X\n",
                stype_concurrent_compute);
        return false;
    }
    if (WGPUResourceTableUsage_None != 0u || WGPUResourceTableUsage_ReadOnly != 1u ||
        WGPUResourceTableUsage_Writable != 2u || WGPUResourceTableUsage_WritableUnsynchronized != 3u)
    {
        fprintf(stderr, "FAIL: WGPUResourceTableUsage enum values mismatch\n");
        return false;
    }
    const WGPUProcResourceTableSetBufferUsage fn_rt_set_buf = &wgpuResourceTableSetBufferUsage;
    const WGPUProcCommandEncoderSetBufferUsage fn_enc_set_buf = &wgpuCommandEncoderSetBufferUsage;
    const WGPUProcComputePassEncoderSetBufferUsage fn_cp_set_buf = &wgpuComputePassEncoderSetBufferUsage;
    const WGPUProcCommandEncoderMemoryBarrier fn_enc_barrier = &wgpuCommandEncoderMemoryBarrier;
    if (fn_rt_set_buf == nullptr || fn_enc_set_buf == nullptr ||
        fn_cp_set_buf == nullptr || fn_enc_barrier == nullptr)
    {
        fprintf(stderr, "FAIL: Missing ResourceTable buffer usage or CommandEncoderMemoryBarrier C ABI symbols\n");
        return false;
    }
    if (stype_res_table != 0x00050050u)
    {
        fprintf(stderr, "FAIL: WGPUSType_PipelineLayoutResourceTable expected 0x00050050, got 0x%08X\n", stype_res_table);
        return false;
    }

    // Verify WGPUResourceTableDescriptor struct
    WGPUResourceTableDescriptor table_desc{};
    table_desc.size = 65536;
    if (table_desc.size != 65536)
    {
        return false;
    }

    // Verify WGPUBindingResource struct layout
    WGPUBindingResource binding{};
    binding.buffer = nullptr;
    binding.offset = 0;
    binding.size = 1024;
    binding.sampler = nullptr;
    binding.textureView = nullptr;
    if (binding.size != 1024)
    {
        return false;
    }

    // Verify WGPUPipelineLayoutResourceTable chaining
    WGPUPipelineLayoutResourceTable layout_table{};
    layout_table.chain.sType = static_cast<WGPUSType>(stype_res_table);
    layout_table.usesResourceTable = WGPU_TRUE;
    if (layout_table.usesResourceTable != WGPU_TRUE)
    {
        return false;
    }

    // Verify WGPUSurfaceSourceMetalLayer chaining
    WGPUSurfaceSourceMetalLayer metal_surface{};
    metal_surface.chain.sType = WGPUSType_SurfaceSourceMetalLayer;
    metal_surface.layer = nullptr;
    if (metal_surface.chain.sType != WGPUSType_SurfaceSourceMetalLayer)
    {
        return false;
    }

    return true;
}

bool test_nographicsapi_structures()
{
    // Test pointer size for 64-bit virtual GPU address offsets
    if (sizeof(void*) != 8)
    {
        fprintf(stderr, "FAIL: Target pointer size != 8 bytes (64-bit BDA required)\n");
        return false;
    }

    // Test GpuRange structure layout
    gpu::GpuRange range{
        .gpu = reinterpret_cast<void*>(0x2000),
        .size = 4096,
    };
    if (range.size != 4096 || range.gpu != reinterpret_cast<void*>(0x2000))
    {
        return false;
    }

    // Test GpuCpuRange structure layout
    gpu::uint32 dummy_val = 12345;
    gpu::GpuCpuRange<gpu::uint32> cpu_gpu_range{
        .cpu = &dummy_val,
        .gpu = reinterpret_cast<gpu::uint32*>(0x4000),
        .size = sizeof(gpu::uint32),
    };
    if (cpu_gpu_range.size != 4 || *cpu_gpu_range.cpu != 12345 || cpu_gpu_range.gpu != reinterpret_cast<gpu::uint32*>(0x4000))
    {
        return false;
    }

    // Test Span value semantics and initialization from array
    gpu::uint32 numbers[] = {10, 20, 30};
    gpu::Span<gpu::uint32> span = {numbers, 3};
    if (span.size != 3 || span.data[1] != 20)
    {
        return false;
    }

    return true;
}

bool test_live_bindless_and_arena_semantics()
{
    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in live E2E test\n");
        return false;
    }
    gpu::Device* device = dev_res.device;

    // 0. Verify runtime adaptive persistent-map gating (ON by default on Dawn Metal, OFF when disabled via env).
    const char* disable_pmap_env = getenv("NOGRAPHICSAPI_WEBGPU_DISABLE_PERSISTENT_MAP");
    const bool expect_pmap = !(disable_pmap_env && disable_pmap_env[0] == '1');
    if (nographicsapi_webgpu_device_has_persistent_map(device) != expect_pmap)
    {
        fprintf(stderr, "FAIL: Runtime persistent-map mismatch: expected %s, got %s\n",
                expect_pmap ? "ON" : "OFF",
                nographicsapi_webgpu_device_has_persistent_map(device) ? "ON" : "OFF");
        gpu::wait_idle(device);
        gpu::destroy_device(device);
        return false;
    }

    // 1. Verify independent physical ResourceTable buffer slots for cpu_visible vs gpu_only heaps.
    const gpu::GpuHeap cpu_probe = gpu::create_gpu_heap(device, 256, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap gpu_probe = gpu::create_gpu_heap(device, 256, gpu::MemoryType::gpu_only);
    const gpu::uint64 cpu_addr = reinterpret_cast<gpu::uintptr>(cpu_probe.range.gpu);
    const gpu::uint64 gpu_addr = reinterpret_cast<gpu::uintptr>(gpu_probe.range.gpu);
    const gpu::uint32 cpu_slot = static_cast<gpu::uint32>(cpu_addr >> 32u);
    const gpu::uint32 gpu_slot = static_cast<gpu::uint32>(gpu_addr >> 32u);
    const bool independent = (cpu_slot >= 65281u && cpu_slot <= 65535u) &&
                             (gpu_slot >= 65281u && gpu_slot <= 65535u) &&
                             (cpu_slot != gpu_slot) &&
                             ((cpu_addr & 0xFFFFFFFFull) == 0u) &&
                             ((gpu_addr & 0xFFFFFFFFull) == 0u) &&
                             (cpu_probe.range.cpu != nullptr) &&
                             (gpu_probe.range.cpu == nullptr);
    gpu::destroy_gpu_heap(gpu_probe);
    gpu::destroy_gpu_heap(cpu_probe);
    if (!independent)
    {
        fprintf(stderr, "FAIL: Independent ResourceTable buffer slots invalid: cpu=0x%llx (slot %u) gpu=0x%llx (slot %u)\n",
                static_cast<unsigned long long>(cpu_addr), cpu_slot,
                static_cast<unsigned long long>(gpu_addr), gpu_slot);
        gpu::wait_idle(device);
        gpu::destroy_device(device);
        return false;
    }

    // 2. Verify bindless multi-heap isolation, mid-compute-pass switching, overlap/self copy, and slot overwrite.
    static constexpr const char kWgslCode[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_main(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let out_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let tex_slot : u32 = bufferLoad(rbuf, r + 8u) + gid.x;\n"
        "    let out_slot : u32 = bufferLoad(rbuf, r + 12u) + gid.x;\n"
        "    let tex : texture_2d<f32> = getResource<texture_2d<f32>>(tex_slot);\n"
        "    let px : vec4<f32> = textureLoad(tex, vec2<i32>(0, 0), 0);\n"
        "    let obuf = getResource<storage_buffer<read_write>>(out_ptr.y);\n"
        "    bufferStore(obuf, out_ptr.x + out_slot * 4u, u32(round(px.x * 255.0)));\n"
        "}\n";

    gpu::PSO* pso = gpu::create_compute_pso(device, {
        .code = {reinterpret_cast<const gpu::byte*>(kWgslCode), sizeof(kWgslCode) - 1},
        .entry_point = "cs_main",
    });
    if (!pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in live E2E test\n");
        gpu::wait_idle(device);
        gpu::destroy_device(device);
        return false;
    }

    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 4096, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap output = gpu::create_gpu_heap(device, 1024, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 1024, gpu::MemoryType::readback);
    const gpu::TextureHeap tex_heap = gpu::create_texture_heap(device, 64 * 1024);

    const gpu::TextureDesc tex_desc = {
        .usage = gpu::TextureUsage::sampled | gpu::TextureUsage::transfer_destination,
    };
    gpu::Texture* textures[4] = {};
    const gpu::uint8 kValues[4] = {10, 20, 30, 40};
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        textures[i] = gpu::create_texture(device, tex_desc, tex_heap, static_cast<gpu::uint64>(i) * 4096ull);
        gpu::uint8* px = upload.range.cpu + i * 256u;
        px[0] = kValues[i];
        px[1] = 0;
        px[2] = 0;
        px[3] = 255;
    }

    // Populate heap_a in reverse order [40, 30, 20, 10] BEFORE heap_b [10, 20, 30, 40].
    gpu::TextureDescriptorHeap* heap_a = gpu::create_texture_descriptor_heap(device, 4);
    gpu::TextureDescriptorHeap* heap_b = gpu::create_texture_descriptor_heap(device, 5);
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::write_texture_descriptor(heap_a, i, textures[3 - i], gpu::TextureDescriptorType::sampled);
    }
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::write_texture_descriptor(heap_b, i, textures[i], gpu::TextureDescriptorType::sampled);
    }

    const gpu::uint64 out_ptr = reinterpret_cast<gpu::uintptr>(output.range.gpu);
    // Root structs at 256B-aligned offsets in upload heap starting at +1024: { u64 out_ptr, u32 tex_base, u32 out_base }.
    gpu::uint32* root0_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 1024);
    root0_cpu[0] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    root0_cpu[1] = static_cast<gpu::uint32>(out_ptr >> 32u);
    root0_cpu[2] = 0;
    root0_cpu[3] = 0;
    gpu::uint32* root1_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 1280);
    root1_cpu[0] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    root1_cpu[1] = static_cast<gpu::uint32>(out_ptr >> 32u);
    root1_cpu[2] = 0;
    root1_cpu[3] = 4;

    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);
    gpu::uint64 timeline_val = 0;

    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::initialize_texture(cmd, textures[i]);
        gpu::copy_memory_to_texture(cmd, {.gpu = upload.range.gpu + i * 256u, .size = 4}, textures[i]);
    }
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, pso);
    gpu::set_texture_descriptor_heap(cmd, heap_a);
    gpu::dispatch(cmd, upload.range.gpu + 1024, {.x = 4, .y = 1, .z = 1});
    // Switch descriptor heap mid-compute-pass without ending the pass.
    gpu::set_texture_descriptor_heap(cmd, heap_b);
    gpu::dispatch(cmd, upload.range.gpu + 1280, {.x = 4, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = output.range.gpu, .size = 32}, {.gpu = readback.range.gpu, .size = 32});
    gpu::end_commands(cmd);
    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = ++timeline_val}});
    gpu::wait_timeline({.semaphore = sem, .value = timeline_val});

    const gpu::uint32* rb_words = reinterpret_cast<const gpu::uint32*>(readback.range.cpu);
    const gpu::uint32 expected_pass1[8] = {40, 30, 20, 10, 10, 20, 30, 40};
    bool ok = true;
    for (gpu::uint32 i = 0; i < 8; ++i)
    {
        if (rb_words[i] != expected_pass1[i])
        {
            fprintf(stderr, "FAIL: pass1 rb_words[%u] expected %u, got %u\n", i, expected_pass1[i], rb_words[i]);
            ok = false;
        }
    }

    // Destroy heap_a, then perform overlapping forward copy, self-copy, and slot overwrite on heap_b.
    gpu::destroy_texture_descriptor_heap(heap_a);
    heap_a = nullptr;

    if (ok)
    {
        // heap_b slots [0..3] are [10, 20, 30, 40]. Overlapping forward copy [0..3] -> [1..4] => [10, 10, 20, 30, 40].
        gpu::copy_texture_descriptors(heap_b, 0, heap_b, 1, 4);
        // Self-copy [0..4] -> [0..4] must be a safe no-op.
        gpu::copy_texture_descriptors(heap_b, 0, heap_b, 0, 5);
        // Overwrite slot 0 with textures[3] (40) => [40, 10, 20, 30, 40].
        gpu::write_texture_descriptor(heap_b, 0, textures[3], gpu::TextureDescriptorType::sampled);

        gpu::reset_command_pool(pool);
        gpu::CommandBuffer* cmd2 = gpu::begin_commands(pool);
        gpu::bind_pso(cmd2, pso);
        gpu::set_texture_descriptor_heap(cmd2, heap_b);
        gpu::dispatch(cmd2, upload.range.gpu + 1024, {.x = 5, .y = 1, .z = 1});
        gpu::barrier(cmd2, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
        gpu::copy_memory(cmd2, {.gpu = output.range.gpu, .size = 20}, {.gpu = readback.range.gpu, .size = 20});
        gpu::end_commands(cmd2);
        gpu::submit(device, {.commands = {cmd2}, .completion = {.semaphore = sem, .value = ++timeline_val}});
        gpu::wait_timeline({.semaphore = sem, .value = timeline_val});

        const gpu::uint32 expected_pass2[5] = {40, 10, 20, 30, 40};
        for (gpu::uint32 i = 0; i < 5; ++i)
        {
            if (rb_words[i] != expected_pass2[i])
            {
                fprintf(stderr, "FAIL: pass2 rb_words[%u] expected %u, got %u\n", i, expected_pass2[i], rb_words[i]);
                ok = false;
            }
        }
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    if (heap_a) gpu::destroy_texture_descriptor_heap(heap_a);
    gpu::destroy_texture_descriptor_heap(heap_b);
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::destroy_texture(textures[i]);
    }
    gpu::destroy_texture_heap(tex_heap);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(output);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(pso);
    gpu::destroy_device(device);
    return ok;
}

bool test_adjacent_heaps_timeline_wrap_and_resize_churn()
{
    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in regression E2E test\n");
        return false;
    }
    gpu::Device* device = dev_res.device;

    static constexpr const char kWgslCode[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_main() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let mode : u32 = bufferLoad(rbuf, r + 0u);\n"
        "    let arg : u32 = bufferLoad(rbuf, r + 4u);\n"
        "    let dst_ptr : vec2<u32> = bufferLoad2(rbuf, r + 8u);\n"
        "    let obuf = getResource<storage_buffer<read_write>>(dst_ptr.y);\n"
        "    if (mode == 0u) {\n"
        "        bufferStore(obuf, dst_ptr.x, arg);\n"
        "    } else {\n"
        "        let tex : texture_2d<f32> = getResource<texture_2d<f32>>(arg);\n"
        "        let px : vec4<f32> = textureLoad(tex, vec2<i32>(0, 0), 0);\n"
        "        bufferStore(obuf, dst_ptr.x, u32(round(px.x * 255.0)));\n"
        "    }\n"
        "}\n";

    gpu::PSO* pso = gpu::create_compute_pso(device, {
        .code = {reinterpret_cast<const gpu::byte*>(kWgslCode), sizeof(kWgslCode) - 1},
        .entry_point = "cs_main",
    });
    if (!pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in regression E2E test\n");
        gpu::wait_idle(device);
        gpu::destroy_device(device);
        return false;
    }

    // 1. Distinct 256-byte cpu_visible heaps + fresh heap zero-initialization on recreate.
    const gpu::GpuHeap h1 = gpu::create_gpu_heap(device, 256, gpu::MemoryType::cpu_visible);
    gpu::GpuHeap h2 = gpu::create_gpu_heap(device, 256, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap out_gpu = gpu::create_gpu_heap(device, 256, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap rb = gpu::create_gpu_heap(device, 256, gpu::MemoryType::readback);
    const gpu::uint64 h1_addr = reinterpret_cast<gpu::uintptr>(h1.range.gpu);
    const gpu::uint64 h2_addr = reinterpret_cast<gpu::uintptr>(h2.range.gpu);
    const gpu::uint64 out_ptr = reinterpret_cast<gpu::uintptr>(out_gpu.range.gpu);

    bool ok = true;
    if ((h1_addr >> 32u) == (h2_addr >> 32u) || (h1_addr >> 32u) < 65281u || (h2_addr >> 32u) < 65281u)
    {
        fprintf(stderr, "FAIL: expected distinct ResourceTable buffer slots (h1=0x%llx, h2=0x%llx)\n",
                static_cast<unsigned long long>(h1_addr), static_cast<unsigned long long>(h2_addr));
        ok = false;
    }

    gpu::uint32* h1_words = reinterpret_cast<gpu::uint32*>(h1.range.cpu);
    h1_words[0] = 0u;
    h1_words[1] = 0x11223344u;
    h1_words[2] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    h1_words[3] = static_cast<gpu::uint32>(out_ptr >> 32u);

    gpu::uint32* h2_words = reinterpret_cast<gpu::uint32*>(h2.range.cpu);
    h2_words[0] = 0u;
    h2_words[1] = 0xAABBCCDDu;
    h2_words[2] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    h2_words[3] = static_cast<gpu::uint32>(out_ptr >> 32u);

    gpu::CommandPool* pools[2] = {
        gpu::create_command_pool(device),
        gpu::create_command_pool(device),
    };
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);
    gpu::uint64 timeline_val = 0;

    gpu::CommandBuffer* cmd = gpu::begin_commands(pools[0]);
    gpu::bind_pso(cmd, pso);
    gpu::dispatch(cmd, h2.range.gpu, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = out_gpu.range.gpu, .size = 4}, {.gpu = rb.range.gpu, .size = 4});
    gpu::end_commands(cmd);
    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = ++timeline_val}});
    gpu::wait_timeline({.semaphore = sem, .value = timeline_val});

    const gpu::uint32* rb_words = reinterpret_cast<const gpu::uint32*>(rb.range.cpu);
    if (rb_words[0] != 0xAABBCCDDu)
    {
        fprintf(stderr, "FAIL: independent h2 root dispatch expected 0xAABBCCDD, got 0x%08X\n", rb_words[0]);
        ok = false;
    }

    // Recreate h2 and verify untouched words are zeroed on GPU.
    gpu::destroy_gpu_heap(h2);
    h2 = gpu::create_gpu_heap(device, 256, gpu::MemoryType::cpu_visible);
    reinterpret_cast<gpu::uint32*>(h2.range.cpu)[3] = 0x55667788u;
    gpu::reset_command_pool(pools[0]);
    cmd = gpu::begin_commands(pools[0]);
    gpu::copy_memory(cmd, {.gpu = h2.range.gpu, .size = 16}, {.gpu = rb.range.gpu, .size = 16});
    gpu::end_commands(cmd);
    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = ++timeline_val}});
    gpu::wait_timeline({.semaphore = sem, .value = timeline_val});
    if (rb_words[0] != 0u || rb_words[1] != 0u || rb_words[2] != 0u || rb_words[3] != 0x55667788u)
    {
        fprintf(stderr, "FAIL: recreated heap not zeroed: [%08X, %08X, %08X, %08X]\n",
                rb_words[0], rb_words[1], rb_words[2], rb_words[3]);
        ok = false;
    }

    // 2. TimelineSemaphore >64 ring-buffer wraparound (80 overlapped submissions) + unretired future drain.
    gpu::uint64 prev_completed = gpu::timeline_completed_value(sem);
    for (gpu::uint32 step = 0; step < 80 && ok; ++step)
    {
        const gpu::uint32 slot = step & 1u;
        if (step >= 2)
        {
            gpu::wait_timeline({.semaphore = sem, .value = timeline_val - 1});
            const gpu::uint64 now_completed = gpu::timeline_completed_value(sem);
            if (now_completed < prev_completed || now_completed < timeline_val - 1)
            {
                fprintf(stderr, "FAIL: non-monotonic timeline completion (%llu -> %llu)\n",
                        static_cast<unsigned long long>(prev_completed), static_cast<unsigned long long>(now_completed));
                ok = false;
                break;
            }
            prev_completed = now_completed;
        }
        gpu::reset_command_pool(pools[slot]);
        gpu::CommandBuffer* step_cmd = gpu::begin_commands(pools[slot]);
        gpu::uint32* root_cpu = reinterpret_cast<gpu::uint32*>(h1.range.cpu + slot * 128u);
        root_cpu[0] = 0u;
        root_cpu[1] = 1000u + step;
        root_cpu[2] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
        root_cpu[3] = static_cast<gpu::uint32>(out_ptr >> 32u);
        gpu::bind_pso(step_cmd, pso);
        gpu::dispatch(step_cmd, h1.range.gpu + slot * 128u, {.x = 1, .y = 1, .z = 1});
        if (step == 79)
        {
            gpu::barrier(step_cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
            gpu::copy_memory(step_cmd, {.gpu = out_gpu.range.gpu, .size = 4}, {.gpu = rb.range.gpu, .size = 4});
        }
        gpu::end_commands(step_cmd);
        gpu::submit(device, {.commands = {step_cmd}, .completion = {.semaphore = sem, .value = ++timeline_val}});
    }
    gpu::wait_timeline({.semaphore = sem, .value = timeline_val});
    if (ok && (gpu::timeline_completed_value(sem) != timeline_val || rb_words[0] != 1079u))
    {
        fprintf(stderr, "FAIL: 80-step timeline wraparound mismatch (completed=%llu, expected=%llu, rb=%u)\n",
                static_cast<unsigned long long>(gpu::timeline_completed_value(sem)),
                static_cast<unsigned long long>(timeline_val), rb_words[0]);
        ok = false;
    }

    gpu::TimelineSemaphore* drain_sem = gpu::create_timeline_semaphore(device, 0);
    for (gpu::uint32 i = 0; i < 2; ++i)
    {
        gpu::reset_command_pool(pools[i]);
        gpu::CommandBuffer* dcmd = gpu::begin_commands(pools[i]);
        gpu::end_commands(dcmd);
        gpu::submit(device, {.commands = {dcmd}, .completion = {.semaphore = drain_sem, .value = i + 1}});
    }
    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(drain_sem);

    // 3. 16 rapid G-buffer resize cycles with 2-frame-in-flight retirement and ping-pong TextureDescriptorHeap rows.
    const gpu::TextureHeap resize_heap = gpu::create_texture_heap(device, 8 * 1024 * 1024);
    gpu::TextureDescriptorHeap* desc_heap = gpu::create_texture_descriptor_heap(device, 4);
    gpu::Texture* in_flight_tex[2] = {};
    gpu::RenderView* in_flight_rv[2] = {};

    for (gpu::uint32 iter = 0; iter < 16 && ok; ++iter)
    {
        const gpu::uint32 slot = iter & 1u;
        if (iter >= 2)
        {
            gpu::wait_timeline({.semaphore = sem, .value = timeline_val - 1});
            gpu::destroy_render_view(in_flight_rv[slot]);
            gpu::destroy_texture(in_flight_tex[slot]);
            in_flight_rv[slot] = nullptr;
            in_flight_tex[slot] = nullptr;
        }

        const gpu::uint32 expected_r = 16u + iter * 12u;
        const gpu::TextureDesc rt_desc = {
            .extent = {.x = 32u + iter * 8u, .y = 24u + iter * 4u, .z = 1u},
            .format = gpu::Format::rgba8_unorm,
            .usage = gpu::TextureUsage::color_attachment | gpu::TextureUsage::sampled,
        };
        in_flight_tex[slot] = gpu::create_texture(device, rt_desc, resize_heap, static_cast<gpu::uint64>(slot) * 2ull * 1024ull * 1024ull);
        in_flight_rv[slot] = gpu::create_render_view(in_flight_tex[slot]);
        gpu::write_texture_descriptor(desc_heap, slot, in_flight_tex[slot], gpu::TextureDescriptorType::sampled);

        const gpu::uint64 dst_ptr = out_ptr + slot * 4u;
        gpu::uint32* root_cpu = reinterpret_cast<gpu::uint32*>(h1.range.cpu + slot * 128u);
        root_cpu[0] = 1u;
        root_cpu[1] = slot;
        root_cpu[2] = static_cast<gpu::uint32>(dst_ptr & 0xFFFFFFFFull);
        root_cpu[3] = static_cast<gpu::uint32>(dst_ptr >> 32u);

        gpu::reset_command_pool(pools[slot]);
        gpu::CommandBuffer* rcmd = gpu::begin_commands(pools[slot]);
        gpu::initialize_texture(rcmd, in_flight_tex[slot]);
        gpu::begin_render_pass(rcmd, {
            .colors = {{
                .render_view = in_flight_rv[slot],
                .load = gpu::LoadOp::clear,
                .clear = {.x = static_cast<float>(expected_r) / 255.0f, .y = 0.25f, .z = 0.75f, .w = 1.0f},
            }},
        });
        gpu::end_render_pass(rcmd);
        gpu::barrier(rcmd, gpu::Stage::color_output, gpu::Access::color_write, gpu::Stage::compute, gpu::Access::shader_read);
        gpu::bind_pso(rcmd, pso);
        gpu::set_texture_descriptor_heap(rcmd, desc_heap);
        gpu::dispatch(rcmd, h1.range.gpu + slot * 128u, {.x = 1, .y = 1, .z = 1});
        gpu::barrier(rcmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
        gpu::copy_memory(rcmd, {.gpu = out_gpu.range.gpu + slot * 4u, .size = 4}, {.gpu = rb.range.gpu + iter * 4u, .size = 4});
        gpu::end_commands(rcmd);
        gpu::submit(device, {.commands = {rcmd}, .completion = {.semaphore = sem, .value = ++timeline_val}});
    }

    gpu::wait_timeline({.semaphore = sem, .value = timeline_val});
    for (gpu::uint32 iter = 0; iter < 16 && ok; ++iter)
    {
        const gpu::uint32 expected_r = 16u + iter * 12u;
        if (rb_words[iter] != expected_r)
        {
            fprintf(stderr, "FAIL: resize cycle %u expected %u, got %u\n", iter, expected_r, rb_words[iter]);
            ok = false;
        }
    }

    gpu::wait_idle(device);
    for (gpu::uint32 slot = 0; slot < 2; ++slot)
    {
        if (in_flight_rv[slot]) gpu::destroy_render_view(in_flight_rv[slot]);
        if (in_flight_tex[slot]) gpu::destroy_texture(in_flight_tex[slot]);
        gpu::destroy_command_pool(pools[slot]);
    }
    gpu::destroy_texture_descriptor_heap(desc_heap);
    gpu::destroy_texture_heap(resize_heap);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_gpu_heap(rb);
    gpu::destroy_gpu_heap(out_gpu);
    gpu::destroy_gpu_heap(h2);
    gpu::destroy_gpu_heap(h1);
    gpu::destroy_pso(pso);
    gpu::destroy_device(device);
    return ok;
}

gpu::uint32 g_hetero_error_count = 0;

void on_hetero_test_error(const char* message, bool) noexcept
{
    ++g_hetero_error_count;
    fprintf(stderr, "FAIL: WebGPU error during heterogeneous RT test: %s\n", message ? message : "(null)");
}

bool test_heterogeneous_resource_table_storage_and_render_sampling()
{
    g_hetero_error_count = 0;
    gpu::set_error_callback(on_hetero_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in heterogeneous RT test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    const gpu::TextureUsage storage_sample_copy =
        gpu::TextureUsage::storage | gpu::TextureUsage::sampled | gpu::TextureUsage::transfer_source;
    if (!gpu::supports_texture_format(device, gpu::Format::rgba16_float, storage_sample_copy) ||
        !gpu::supports_texture_format(device, gpu::Format::rgb10a2_unorm, storage_sample_copy) ||
        !gpu::supports_texture_format(device, gpu::Format::rg11b10_float, storage_sample_copy))
    {
        fprintf(stderr, "FAIL: expected heterogeneous storage support for RGBA16F, RGB10A2, and RG11B10F\n");
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }
    if (gpu::supports_texture_format(device, gpu::Format::rgba8_srgb, gpu::TextureUsage::storage) ||
        gpu::supports_texture_format(device, gpu::Format::d32_float, gpu::TextureUsage::storage))
    {
        fprintf(stderr, "FAIL: sRGB and depth formats must not report TextureUsage::storage support\n");
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    static constexpr const char kComputeWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(4, 4, 1)\n"
        "fn cs_write(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let mode : u32 = bufferLoad(rbuf, r + 0u);\n"
        "    let slot_rgba16f : u32 = bufferLoad(rbuf, r + 4u);\n"
        "    let slot_rgb10a2 : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let slot_rg11b10f : u32 = bufferLoad(rbuf, r + 12u);\n"
        "    let coord = vec2<i32>(i32(gid.x), i32(gid.y));\n"
        "    if (mode == 0u) {\n"
        "        textureStore(getResource<texture_storage_2d<f32, write>>(slot_rgba16f), coord, vec4<f32>(0.25, 0.5, 0.75, 1.0));\n"
        "        textureStore(getResource<texture_storage_2d<f32, write>>(slot_rgb10a2), coord, vec4<f32>(0.5, 0.25, 1.0, 1.0));\n"
        "        textureStore(getResource<texture_storage_2d<f32, write>>(slot_rg11b10f), coord, vec4<f32>(0.5, 0.75, 0.25, 1.0));\n"
        "    } else {\n"
        "        textureStore(getResource<texture_storage_2d<f32, write>>(slot_rgba16f), coord, vec4<f32>(1.0, 0.25, 0.5, 1.0));\n"
        "    }\n"
        "}\n";

    static constexpr const char kGraphicsWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@vertex\n"
        "fn vs_main(@builtin(vertex_index) vid : u32) -> @builtin(position) vec4<f32> {\n"
        "    var pos = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));\n"
        "    return vec4<f32>(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "@fragment\n"
        "fn fs_main(@builtin(position) frag_coord : vec4<f32>) -> @location(0) vec4<f32> {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let s0 : u32 = bufferLoad(rbuf, r + 16u);\n"
        "    let s1 : u32 = bufferLoad(rbuf, r + 20u);\n"
        "    let s2 : u32 = bufferLoad(rbuf, r + 24u);\n"
        "    let coord = vec2<i32>(i32(frag_coord.x), i32(frag_coord.y));\n"
        "    let c0 = textureLoad(getResource<texture_2d<f32>>(s0), coord, 0);\n"
        "    let c1 = textureLoad(getResource<texture_2d<f32>>(s1), coord, 0);\n"
        "    let c2 = textureLoad(getResource<texture_2d<f32>>(s2), coord, 0);\n"
        "    return vec4<f32>(c0.x, c1.x, c2.y, 1.0);\n"
        "}\n";

    gpu::PSO* cs_pso = gpu::create_compute_pso(device, {
        .code = {reinterpret_cast<const gpu::byte*>(kComputeWgsl), sizeof(kComputeWgsl) - 1},
        .entry_point = "cs_write",
    });
    const gpu::ColorTargetDesc color_targets[1] = {
        {.format = gpu::Format::rgba8_unorm},
    };
    gpu::PSO* gfx_pso = gpu::create_graphics_pso(device, {
        .vertex = {.code = {reinterpret_cast<const gpu::byte*>(kGraphicsWgsl), sizeof(kGraphicsWgsl) - 1}, .entry_point = "vs_main"},
        .fragment = {.code = {reinterpret_cast<const gpu::byte*>(kGraphicsWgsl), sizeof(kGraphicsWgsl) - 1}, .entry_point = "fs_main"},
        .color_targets = {color_targets, 1},
    });
    if (!cs_pso || !gfx_pso)
    {
        fprintf(stderr, "FAIL: PSO creation failed in heterogeneous RT test (cs=%p, gfx=%p)\n",
                static_cast<void*>(cs_pso), static_cast<void*>(gfx_pso));
        if (cs_pso) gpu::destroy_pso(cs_pso);
        if (gfx_pso) gpu::destroy_pso(gfx_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 1024, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 8192, gpu::MemoryType::readback);
    const gpu::TextureHeap tex_heap = gpu::create_texture_heap(device, 256 * 1024);

    gpu::Texture* tex_rgba16f = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rgba16_float,
        .usage = storage_sample_copy,
    }, tex_heap, 0);
    gpu::Texture* tex_rgb10a2 = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rgb10a2_unorm,
        .usage = storage_sample_copy,
    }, tex_heap, 16 * 1024);
    gpu::Texture* tex_rg11b10f = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rg11b10_float,
        .usage = storage_sample_copy,
    }, tex_heap, 32 * 1024);
    gpu::Texture* tex_render_out = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rgba8_unorm,
        .usage = gpu::TextureUsage::color_attachment | gpu::TextureUsage::transfer_source,
    }, tex_heap, 48 * 1024);
    gpu::RenderView* rv_out = gpu::create_render_view(tex_render_out);

    gpu::TextureDescriptorHeap* desc_heap = gpu::create_texture_descriptor_heap(device, 8);
    gpu::write_texture_descriptor(desc_heap, 0, tex_rgba16f, gpu::TextureDescriptorType::storage);
    gpu::write_texture_descriptor(desc_heap, 1, tex_rgb10a2, gpu::TextureDescriptorType::storage);
    gpu::write_texture_descriptor(desc_heap, 2, tex_rg11b10f, gpu::TextureDescriptorType::storage);
    gpu::write_texture_descriptor(desc_heap, 3, tex_rgba16f, gpu::TextureDescriptorType::sampled);
    gpu::write_texture_descriptor(desc_heap, 4, tex_rgb10a2, gpu::TextureDescriptorType::sampled);
    gpu::write_texture_descriptor(desc_heap, 5, tex_rg11b10f, gpu::TextureDescriptorType::sampled);

    gpu::uint32* root0 = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 0);
    root0[0] = 0u;
    root0[1] = 0u;
    root0[2] = 1u;
    root0[3] = 2u;
    root0[4] = 3u;
    root0[5] = 4u;
    root0[6] = 5u;

    gpu::uint32* root1 = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 256);
    root1[0] = 1u;
    root1[1] = 0u;
    root1[2] = 1u;
    root1[3] = 2u;

    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);

    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    gpu::initialize_texture(cmd, tex_rgba16f);
    gpu::initialize_texture(cmd, tex_rgb10a2);
    gpu::initialize_texture(cmd, tex_rg11b10f);
    gpu::initialize_texture(cmd, tex_render_out);

    // 1. Compute pass writes all 3 formats via format-less getResource<texture_storage_2d<f32, write>>.
    gpu::bind_pso(cmd, cs_pso);
    gpu::set_texture_descriptor_heap(cmd, desc_heap);
    gpu::dispatch(cmd, upload.range.gpu + 0, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);

    // 2. Copy all 3 storage textures to readback at 1024-byte-aligned blocks (row_pitch_bytes = 256).
    const gpu::TextureCopyDesc full_copy = {
        .extent = {.x = 4, .y = 4, .z = 1},
        .row_pitch_bytes = 256,
    };
    gpu::copy_texture_to_memory(cmd, tex_rgba16f, {.gpu = readback.range.gpu + 0, .size = 1024}, full_copy);
    gpu::copy_texture_to_memory(cmd, tex_rgb10a2, {.gpu = readback.range.gpu + 1024, .size = 1024}, full_copy);
    gpu::copy_texture_to_memory(cmd, tex_rg11b10f, {.gpu = readback.range.gpu + 2048, .size = 1024}, full_copy);

    // 3. RenderPass samples all 3 textures via the SAME heterogeneous ResourceTable (WritableUnsynchronized -> ReadOnly).
    gpu::begin_render_pass(cmd, {
        .colors = {{
            .render_view = rv_out,
            .load = gpu::LoadOp::clear,
            .store = gpu::StoreOp::store,
            .clear = {.x = 0.0f, .y = 0.0f, .z = 0.0f, .w = 0.0f},
        }},
    });
    gpu::set_viewport(cmd, {.width = 4.0f, .height = 4.0f});
    gpu::set_scissor(cmd, {.width = 4, .height = 4});
    gpu::bind_pso(cmd, gfx_pso);
    gpu::draw(cmd, upload.range.gpu + 0, 3, 1, 0, 0);
    gpu::end_render_pass(cmd);
    gpu::barrier(cmd, gpu::Stage::color_output, gpu::Access::color_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_texture_to_memory(cmd, tex_render_out, {.gpu = readback.range.gpu + 3072, .size = 1024}, full_copy);

    // 4. Second Compute pass after RenderPass (ReadOnly -> WritableUnsynchronized -> ReadOnly round-trip) overwrites RGBA16F.
    gpu::bind_pso(cmd, cs_pso);
    gpu::dispatch(cmd, upload.range.gpu + 256, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_texture_to_memory(cmd, tex_rgba16f, {.gpu = readback.range.gpu + 4096, .size = 1024}, full_copy);

    gpu::end_commands(cmd);
    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    bool ok = (g_hetero_error_count == 0);

    // Verify RGBA16F pass 1 at (0,0) and (3,3): (0.25, 0.5, 0.75, 1.0) -> (0x3400, 0x3800, 0x3A00, 0x3C00)
    const gpu::uint32 check_coords[2][2] = {{0, 0}, {3, 3}};
    for (gpu::uint32 c = 0; c < 2; ++c)
    {
        const gpu::uint32 x = check_coords[c][0];
        const gpu::uint32 y = check_coords[c][1];

        const gpu::uint16* fp16 = reinterpret_cast<const gpu::uint16*>(readback.range.cpu + 0 + y * 256u + x * 8u);
        if (fp16[0] != 0x3400u || fp16[1] != 0x3800u || fp16[2] != 0x3A00u || fp16[3] != 0x3C00u)
        {
            fprintf(stderr, "FAIL: RGBA16F(%u,%u) expected [3400,3800,3A00,3C00], got [%04X,%04X,%04X,%04X]\n",
                    x, y, fp16[0], fp16[1], fp16[2], fp16[3]);
            ok = false;
        }

        const gpu::uint32 packed_10a2 = *reinterpret_cast<const gpu::uint32*>(readback.range.cpu + 1024 + y * 256u + x * 4u);
        const gpu::uint32 r10 = packed_10a2 & 0x3FFu;
        const gpu::uint32 g10 = (packed_10a2 >> 10u) & 0x3FFu;
        const gpu::uint32 b10 = (packed_10a2 >> 20u) & 0x3FFu;
        const gpu::uint32 a2 = (packed_10a2 >> 30u) & 0x3u;
        if (r10 < 511u || r10 > 512u || g10 < 255u || g10 > 256u || b10 != 1023u || a2 != 3u)
        {
            fprintf(stderr, "FAIL: RGB10A2(%u,%u) expected [511..512,255..256,1023,3], got [%u,%u,%u,%u]\n",
                    x, y, r10, g10, b10, a2);
            ok = false;
        }

        const gpu::uint32 packed_11b10 = *reinterpret_cast<const gpu::uint32*>(readback.range.cpu + 2048 + y * 256u + x * 4u);
        const gpu::uint32 expected_11b10 = 0x380u | (0x3A0u << 11u) | (0x1A0u << 22u);
        if (packed_11b10 != expected_11b10)
        {
            fprintf(stderr, "FAIL: RG11B10F(%u,%u) expected 0x%08X, got 0x%08X\n", x, y, expected_11b10, packed_11b10);
            ok = false;
        }

        const gpu::uint8* rt_px = readback.range.cpu + 3072 + y * 256u + x * 4u;
        if (rt_px[0] < 63u || rt_px[0] > 65u || rt_px[1] < 127u || rt_px[1] > 129u ||
            rt_px[2] < 190u || rt_px[2] > 192u || rt_px[3] != 255u)
        {
            fprintf(stderr, "FAIL: RenderPass sample(%u,%u) expected [~64,~128,~191,255], got [%u,%u,%u,%u]\n",
                    x, y, rt_px[0], rt_px[1], rt_px[2], rt_px[3]);
            ok = false;
        }

        const gpu::uint16* fp16_2 = reinterpret_cast<const gpu::uint16*>(readback.range.cpu + 4096 + y * 256u + x * 8u);
        if (fp16_2[0] != 0x3C00u || fp16_2[1] != 0x3400u || fp16_2[2] != 0x3800u || fp16_2[3] != 0x3C00u)
        {
            fprintf(stderr, "FAIL: RGBA16F pass2(%u,%u) expected [3C00,3400,3800,3C00], got [%04X,%04X,%04X,%04X]\n",
                    x, y, fp16_2[0], fp16_2[1], fp16_2[2], fp16_2[3]);
            ok = false;
        }
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_texture_descriptor_heap(desc_heap);
    gpu::destroy_render_view(rv_out);
    gpu::destroy_texture(tex_render_out);
    gpu::destroy_texture(tex_rg11b10f);
    gpu::destroy_texture(tex_rgb10a2);
    gpu::destroy_texture(tex_rgba16f);
    gpu::destroy_texture_heap(tex_heap);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(gfx_pso);
    gpu::destroy_pso(cs_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_hetero_error_count == 0);
}

gpu::uint32 g_ds_error_count = 0;

void on_ds_test_error(const char* message, bool) noexcept
{
    ++g_ds_error_count;
    fprintf(stderr, "FAIL: WebGPU error during depth-stencil variant test: %s\n", message ? message : "(null)");
}

bool test_dynamic_depth_stencil_and_depth_only_fragment_pass()
{
    g_ds_error_count = 0;
    gpu::set_error_callback(on_ds_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in depth-stencil variant test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    // Pass 1 shader: 0-color-target fragment shader writing @builtin(frag_depth) to d16_unorm.
    static constexpr const char kEmitDepthWgsl[] =
        "@vertex\n"
        "fn vs_main(@builtin(vertex_index) vid : u32) -> @builtin(position) vec4<f32> {\n"
        "    var pos = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));\n"
        "    return vec4<f32>(pos[vid], 0.0, 1.0);\n"
        "}\n"
        "@fragment\n"
        "fn fs_emit_depth(@builtin(position) frag_coord : vec4<f32>) -> @builtin(frag_depth) f32 {\n"
        "    let x = u32(frag_coord.x);\n"
        "    let y = u32(frag_coord.y);\n"
        "    if (x < 2u && y < 2u) { return 1.0 / 65535.0; }\n"
        "    if (x >= 2u && y < 2u) { return 2.0 / 65535.0; }\n"
        "    if (x >= 2u && y >= 2u) { return 3.0 / 65535.0; }\n"
        "    discard;\n"
        "    return 0.0;\n"
        "}\n";

    // Pass 2/3 shader: reads (z_bits, r_bits, g_bits, b_bits) from root in ResourceTable storage buffer.
    static constexpr const char kDepthKeyedColorWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@vertex\n"
        "fn vs_main(@builtin(vertex_index) vid : u32) -> @builtin(position) vec4<f32> {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let z : f32 = bitcast<f32>(bufferLoad(rbuf, nga_root_ptr.x + 0u));\n"
        "    var pos = array<vec2<f32>, 3>(vec2<f32>(-1.0, -1.0), vec2<f32>(3.0, -1.0), vec2<f32>(-1.0, 3.0));\n"
        "    return vec4<f32>(pos[vid], z, 1.0);\n"
        "}\n"
        "@fragment\n"
        "fn fs_main() -> @location(0) vec4<f32> {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let vals : vec4<u32> = bufferLoad4(rbuf, nga_root_ptr.x);\n"
        "    return vec4<f32>(bitcast<f32>(vals.y), bitcast<f32>(vals.z), bitcast<f32>(vals.w), 1.0);\n"
        "}\n";

    gpu::PSO* emit_depth_pso = gpu::create_graphics_pso(device, {
        .vertex = {.code = {reinterpret_cast<const gpu::byte*>(kEmitDepthWgsl), sizeof(kEmitDepthWgsl) - 1}, .entry_point = "vs_main"},
        .fragment = {.code = {reinterpret_cast<const gpu::byte*>(kEmitDepthWgsl), sizeof(kEmitDepthWgsl) - 1}, .entry_point = "fs_emit_depth"},
        .color_targets = {},
        .depth_format = gpu::Format::d16_unorm,
    });
    const gpu::ColorTargetDesc color_target[1] = {
        {.format = gpu::Format::rgba8_unorm},
    };
    gpu::PSO* depth_keyed_pso = gpu::create_graphics_pso(device, {
        .vertex = {.code = {reinterpret_cast<const gpu::byte*>(kDepthKeyedColorWgsl), sizeof(kDepthKeyedColorWgsl) - 1}, .entry_point = "vs_main"},
        .fragment = {.code = {reinterpret_cast<const gpu::byte*>(kDepthKeyedColorWgsl), sizeof(kDepthKeyedColorWgsl) - 1}, .entry_point = "fs_main"},
        .color_targets = {color_target, 1},
        .depth_format = gpu::Format::d16_unorm,
    });
    if (!emit_depth_pso || !depth_keyed_pso)
    {
        fprintf(stderr, "FAIL: depth-stencil PSO creation failed (emit=%p, keyed=%p)\n",
                static_cast<void*>(emit_depth_pso), static_cast<void*>(depth_keyed_pso));
        if (emit_depth_pso) gpu::destroy_pso(emit_depth_pso);
        if (depth_keyed_pso) gpu::destroy_pso(depth_keyed_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 1024, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 4096, gpu::MemoryType::readback);
    const gpu::TextureHeap tex_heap = gpu::create_texture_heap(device, 64 * 1024);

    gpu::Texture* depth_tex = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::d16_unorm,
        .usage = gpu::TextureUsage::depth_stencil_attachment | gpu::TextureUsage::transfer_source,
    }, tex_heap, 0);
    gpu::Texture* color_tex = gpu::create_texture(device, {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rgba8_unorm,
        .usage = gpu::TextureUsage::color_attachment | gpu::TextureUsage::transfer_source,
    }, tex_heap, 16 * 1024);
    gpu::RenderView* rv_depth = gpu::create_render_view(depth_tex);
    gpu::RenderView* rv_color = gpu::create_render_view(color_tex);

    // Root 0 (+0): model 0 -> z = 1/65535, red (1, 0, 0)
    float* r0 = reinterpret_cast<float*>(upload.range.cpu + 0);
    r0[0] = 1.0f / 65535.0f;
    r0[1] = 1.0f;
    r0[2] = 0.0f;
    r0[3] = 0.0f;

    // Root 1 (+256): model 1 -> z = 2/65535, green (0, 1, 0)
    float* r1 = reinterpret_cast<float*>(upload.range.cpu + 256);
    r1[0] = 2.0f / 65535.0f;
    r1[1] = 0.0f;
    r1[2] = 1.0f;
    r1[3] = 0.0f;

    // Root 2 (+512): disabled depth test verification -> z = 0.5, magenta (1, 0, 1)
    float* r2 = reinterpret_cast<float*>(upload.range.cpu + 512);
    r2[0] = 0.5f;
    r2[1] = 1.0f;
    r2[2] = 0.0f;
    r2[3] = 1.0f;

    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);

    const gpu::TextureCopyDesc full_copy = {
        .extent = {.x = 4, .y = 4, .z = 1},
        .row_pitch_bytes = 256,
    };

    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    gpu::initialize_texture(cmd, depth_tex);
    gpu::initialize_texture(cmd, color_tex);

    // Pass 1: depth-only d16_unorm (0 color targets), clear = 0.0f, bind_pso BEFORE set_depth_stencil (CompareOp::always, write=true).
    gpu::begin_render_pass(cmd, {
        .colors = {},
        .depth = {
            .render_view = rv_depth,
            .load = gpu::LoadOp::clear,
            .store = gpu::StoreOp::store,
            .clear = 0.0f,
        },
    });
    gpu::set_viewport(cmd, {.width = 4.0f, .height = 4.0f});
    gpu::set_scissor(cmd, {.width = 4, .height = 4});
    gpu::bind_pso(cmd, emit_depth_pso);
    gpu::set_depth_stencil(cmd, {
        .depth_test = true,
        .depth_write = true,
        .depth_compare = gpu::CompareOp::always,
    });
    gpu::draw(cmd, nullptr, 3, 1, 0, 0);
    gpu::end_render_pass(cmd);

    // Pass 2: color + d16_unorm (load = load), set_depth_stencil BEFORE bind_pso (CompareOp::equal, write=false).
    gpu::begin_render_pass(cmd, {
        .colors = {{
            .render_view = rv_color,
            .load = gpu::LoadOp::clear,
            .store = gpu::StoreOp::store,
            .clear = {.x = 0.0f, .y = 0.0f, .z = 1.0f, .w = 1.0f},
        }},
        .depth = {
            .render_view = rv_depth,
            .load = gpu::LoadOp::load,
            .store = gpu::StoreOp::store,
        },
    });
    gpu::set_viewport(cmd, {.width = 4.0f, .height = 4.0f});
    gpu::set_scissor(cmd, {.width = 4, .height = 4});
    gpu::set_depth_stencil(cmd, {
        .depth_test = true,
        .depth_write = false,
        .depth_compare = gpu::CompareOp::equal,
    });
    gpu::bind_pso(cmd, depth_keyed_pso);
    gpu::draw(cmd, upload.range.gpu + 0, 3, 1, 0, 0);
    gpu::draw(cmd, upload.range.gpu + 256, 3, 1, 0, 0);
    gpu::end_render_pass(cmd);

    gpu::barrier(cmd, gpu::Stage::color_output | gpu::Stage::depth_stencil_tests,
                 gpu::Access::color_write | gpu::Access::depth_stencil_write,
                 gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_texture_to_memory(cmd, color_tex, {.gpu = readback.range.gpu + 0, .size = 1024}, full_copy);
    gpu::copy_texture_to_memory(cmd, depth_tex, {.gpu = readback.range.gpu + 1024, .size = 1024}, full_copy);

    // Pass 3: verify begin_render_pass resets depth-stencil to disabled (depth_test=false, depth_write=false) without set_depth_stencil.
    gpu::begin_render_pass(cmd, {
        .colors = {{
            .render_view = rv_color,
            .load = gpu::LoadOp::load,
            .store = gpu::StoreOp::store,
        }},
        .depth = {
            .render_view = rv_depth,
            .load = gpu::LoadOp::load,
            .store = gpu::StoreOp::store,
        },
    });
    gpu::set_viewport(cmd, {.width = 4.0f, .height = 4.0f});
    gpu::set_scissor(cmd, {.x = 0, .y = 2, .width = 2, .height = 2});
    gpu::bind_pso(cmd, depth_keyed_pso);
    gpu::draw(cmd, upload.range.gpu + 512, 3, 1, 0, 0);
    gpu::end_render_pass(cmd);

    gpu::barrier(cmd, gpu::Stage::color_output | gpu::Stage::depth_stencil_tests,
                 gpu::Access::color_write | gpu::Access::depth_stencil_write,
                 gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_texture_to_memory(cmd, color_tex, {.gpu = readback.range.gpu + 2048, .size = 1024}, full_copy);
    gpu::copy_texture_to_memory(cmd, depth_tex, {.gpu = readback.range.gpu + 3072, .size = 1024}, full_copy);

    gpu::end_commands(cmd);
    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    bool ok = (g_ds_error_count == 0);
    for (gpu::uint32 y = 0; y < 4 && ok; ++y)
    {
        for (gpu::uint32 x = 0; x < 4 && ok; ++x)
        {
            const gpu::uint8* p2_px = readback.range.cpu + 0 + y * 256u + x * 4u;
            const gpu::uint16 p2_d = *reinterpret_cast<const gpu::uint16*>(readback.range.cpu + 1024 + y * 256u + x * 2u);
            const gpu::uint8* p3_px = readback.range.cpu + 2048 + y * 256u + x * 4u;
            const gpu::uint16 p3_d = *reinterpret_cast<const gpu::uint16*>(readback.range.cpu + 3072 + y * 256u + x * 2u);

            gpu::uint8 exp_r = 0, exp_g = 0, exp_b = 255;
            gpu::uint16 exp_d = 0;
            if (x < 2u && y < 2u) { exp_r = 255; exp_g = 0; exp_b = 0; exp_d = 1u; }
            else if (x >= 2u && y < 2u) { exp_r = 0; exp_g = 255; exp_b = 0; exp_d = 2u; }
            else if (x >= 2u && y >= 2u) { exp_r = 0; exp_g = 0; exp_b = 255; exp_d = 3u; }

            if (p2_px[0] != exp_r || p2_px[1] != exp_g || p2_px[2] != exp_b || p2_px[3] != 255u)
            {
                fprintf(stderr, "FAIL: Pass 2 color(%u,%u) expected [%u,%u,%u,255], got [%u,%u,%u,%u]\n",
                        x, y, exp_r, exp_g, exp_b, p2_px[0], p2_px[1], p2_px[2], p2_px[3]);
                ok = false;
            }
            if (p2_d != exp_d)
            {
                fprintf(stderr, "FAIL: Pass 2 depth(%u,%u) expected %u, got %u\n", x, y, exp_d, p2_d);
                ok = false;
            }

            const gpu::uint8 p3_exp_r = (x < 2u && y >= 2u) ? 255u : exp_r;
            const gpu::uint8 p3_exp_g = (x < 2u && y >= 2u) ? 0u : exp_g;
            const gpu::uint8 p3_exp_b = (x < 2u && y >= 2u) ? 255u : exp_b;
            if (p3_px[0] != p3_exp_r || p3_px[1] != p3_exp_g || p3_px[2] != p3_exp_b || p3_px[3] != 255u)
            {
                fprintf(stderr, "FAIL: Pass 3 color(%u,%u) expected [%u,%u,%u,255], got [%u,%u,%u,%u]\n",
                        x, y, p3_exp_r, p3_exp_g, p3_exp_b, p3_px[0], p3_px[1], p3_px[2], p3_px[3]);
                ok = false;
            }
            if (p3_d != exp_d)
            {
                fprintf(stderr, "FAIL: Pass 3 depth(%u,%u) expected unchanged %u, got %u\n", x, y, exp_d, p3_d);
                ok = false;
            }
        }
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_render_view(rv_color);
    gpu::destroy_render_view(rv_depth);
    gpu::destroy_texture(color_tex);
    gpu::destroy_texture(depth_tex);
    gpu::destroy_texture_heap(tex_heap);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(depth_keyed_pso);
    gpu::destroy_pso(emit_depth_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_ds_error_count == 0);
}

gpu::uint32 g_indirect_error_count = 0;

void on_indirect_test_error(const char* message, bool) noexcept
{
    ++g_indirect_error_count;
    fprintf(stderr, "FAIL: WebGPU error during indirect dispatch cache test: %s\n", message ? message : "(null)");
}

bool test_batched_indirect_dispatch_cache_and_invalidation()
{
    g_indirect_error_count = 0;
    gpu::set_error_callback(on_indirect_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in indirect dispatch cache test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    // Writes out[slot + gid.x] = tag + gid.x using root = { u64 out_ptr, u32 slot, u32 tag }
    static constexpr const char kIndirectWriteWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_write(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let out_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let slot : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let tag : u32 = bufferLoad(rbuf, r + 12u);\n"
        "    let obuf = getResource<storage_buffer<read_write>>(out_ptr.y);\n"
        "    bufferStore(obuf, out_ptr.x + (slot + gid.x) * 4u, tag + gid.x);\n"
        "}\n";

    // Overwrites gpu_only indirect_args[0] = (3, 1, 1) on GPU to prove barrier() invalidates the cached indirect window.
    static constexpr const char kPatchArgsWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_patch() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let args_ptr : vec2<u32> = bufferLoad2(rbuf, nga_root_ptr.x + 0u);\n"
        "    let abuf = getResource<storage_buffer<read_write>>(args_ptr.y);\n"
        "    bufferStore(abuf, args_ptr.x + 0u, 3u);\n"
        "    bufferStore(abuf, args_ptr.x + 4u, 1u);\n"
        "    bufferStore(abuf, args_ptr.x + 8u, 1u);\n"
        "}\n";

    gpu::PSO* write_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kIndirectWriteWgsl), sizeof(kIndirectWriteWgsl) - 1}, .entry_point = "cs_write"});
    gpu::PSO* patch_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kPatchArgsWgsl), sizeof(kPatchArgsWgsl) - 1}, .entry_point = "cs_patch"});
    if (!write_pso || !patch_pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in indirect dispatch cache test\n");
        if (write_pso) gpu::destroy_pso(write_pso);
        if (patch_pso) gpu::destroy_pso(patch_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    gpu::GpuHeap upload = gpu::create_gpu_heap(device, 4096, gpu::MemoryType::cpu_visible);
    gpu::GpuHeap storage = gpu::create_gpu_heap(device, 4096, gpu::MemoryType::gpu_only);
    gpu::GpuHeap readback = gpu::create_gpu_heap(device, 4096, gpu::MemoryType::readback);
    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);

    // Layout:
    // upload[0..64): 4 contiguous 16-byte indirect args (copied to storage[256..320) for RW fallback test, also used directly for RO zero-copy test)
    // upload[256..576): root params for 4 batched dispatches, patch pass, post-barrier re-dispatch, and RO zero-copy dispatch
    // upload[1024..1280): 256 zero bytes for clearing storage[0..256)
    for (gpu::uint32 i = 0; i < 4096; ++i)
    {
        upload.range.cpu[i] = 0u;
    }
    gpu::uint32* args_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 0);
    const gpu::uint32 init_x[4] = {1u, 0u, 2u, 1u};
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        args_cpu[i * 4 + 0] = init_x[i];
        args_cpu[i * 4 + 1] = 1u;
        args_cpu[i * 4 + 2] = 1u;
        args_cpu[i * 4 + 3] = 0u;
    }

    const gpu::uint64 out_ptr = reinterpret_cast<gpu::uintptr>(storage.range.gpu);
    const gpu::uint64 gpu_args_ptr = reinterpret_cast<gpu::uintptr>(storage.range.gpu + 256u);

    const gpu::uint32 root_slots[4] = {0u, 2u, 4u, 8u};
    const gpu::uint32 root_tags[4] = {100u, 200u, 300u, 400u};
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::uint32* r = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 256u + i * 32u);
        r[0] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
        r[1] = static_cast<gpu::uint32>(out_ptr >> 32u);
        r[2] = root_slots[i];
        r[3] = root_tags[i];
    }
    gpu::uint32* patch_root = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 512u);
    patch_root[0] = static_cast<gpu::uint32>(gpu_args_ptr & 0xFFFFFFFFull);
    patch_root[1] = static_cast<gpu::uint32>(gpu_args_ptr >> 32u);
    gpu::uint32* post_root = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 544u);
    post_root[0] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    post_root[1] = static_cast<gpu::uint32>(out_ptr >> 32u);
    post_root[2] = 10u;
    post_root[3] = 900u;
    gpu::uint32* zerocopy_root = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 576u);
    zerocopy_root[0] = static_cast<gpu::uint32>(out_ptr & 0xFFFFFFFFull);
    zerocopy_root[1] = static_cast<gpu::uint32>(out_ptr >> 32u);
    zerocopy_root[2] = 14u;
    zerocopy_root[3] = 700u;

    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 1024u, .size = 256u}, {.gpu = storage.range.gpu, .size = 256u});
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 0u, .size = 64u}, {.gpu = storage.range.gpu + 256u, .size = 64u});
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_write);

    // 4 contiguous dispatch_indirect calls from gpu_only storage (WritableUnsynchronized fallback + 256B cache)
    gpu::bind_pso(cmd, write_pso);
    for (gpu::uint32 i = 0; i < 4; ++i)
    {
        gpu::dispatch_indirect(cmd, upload.range.gpu + 256u + i * 32u,
                               {.gpu = storage.range.gpu + 256u + i * 16u, .size = 12u});
    }

    // Mutate storage indirect args[0] on GPU from (1,1,1) -> (3,1,1), then barrier + re-dispatch args[0]
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_write);
    gpu::bind_pso(cmd, patch_pso);
    gpu::dispatch(cmd, upload.range.gpu + 512u, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write,
                 gpu::Stage::compute | gpu::Stage::indirect, gpu::Access::indirect_read);
    gpu::bind_pso(cmd, write_pso);
    gpu::dispatch_indirect(cmd, upload.range.gpu + 544u, {.gpu = storage.range.gpu + 256u, .size = 12u});

    // Zero-copy dispatch_indirect directly from ReadOnly cpu_visible upload heap (args[2] = (2,1,1)) in the same pass
    gpu::dispatch_indirect(cmd, upload.range.gpu + 576u, {.gpu = upload.range.gpu + 32u, .size = 12u});

    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = storage.range.gpu, .size = 80}, {.gpu = readback.range.gpu, .size = 80});
    gpu::end_commands(cmd);

    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    const gpu::uint32* out = reinterpret_cast<const gpu::uint32*>(readback.range.cpu);
    bool ok = (g_indirect_error_count == 0);
    if (out[0] != 100u || out[2] != 0u || out[4] != 300u || out[5] != 301u || out[8] != 400u ||
        out[10] != 900u || out[11] != 901u || out[12] != 902u || out[14] != 700u || out[15] != 701u)
    {
        fprintf(stderr, "FAIL: batched indirect outputs mismatch: [%u,%u,%u,%u,%u,%u,%u,%u,%u,%u]\n",
                out[0], out[2], out[4], out[5], out[8], out[10], out[11], out[12], out[14], out[15]);
        ok = false;
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(storage);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(patch_pso);
    gpu::destroy_pso(write_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_indirect_error_count == 0);
}

gpu::uint32 g_concurrent_error_count = 0;

void on_concurrent_test_error(const char* message, bool) noexcept
{
    ++g_concurrent_error_count;
    fprintf(stderr, "FAIL: WebGPU error during concurrent compute pass test: %s\n", message ? message : "(null)");
}

bool test_concurrent_compute_pass_and_in_pass_memory_barrier()
{
    g_concurrent_error_count = 0;
    gpu::set_error_callback(on_concurrent_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in concurrent compute pass test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    // 1. Storage-buffer RAW/WAW/WAR chain via ResourceTable: root = { u64 data_ptr }
    static constexpr const char kChainWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "var<workgroup> prev_vals : array<u32, 64>;\n"
        "@compute @workgroup_size(64, 1, 1)\n"
        "fn cs_chain(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let base_ptr : vec2<u32> = bufferLoad2(rbuf, nga_root_ptr.x);\n"
        "    let dbuf_r = getResource<storage_buffer<read>>(base_ptr.y);\n"
        "    let dbuf_w = getResource<storage_buffer<read_write>>(base_ptr.y);\n"
        "    let idx : u32 = gid.x;\n"
        "    prev_vals[idx] = bufferLoad(dbuf_r, base_ptr.x + idx * 4u);\n"
        "    workgroupBarrier();\n"
        "    let prev : u32 = prev_vals[(idx + 63u) & 63u];\n"
        "    bufferStore(dbuf_w, base_ptr.x + idx * 4u, prev + idx + 1u);\n"
        "}\n";

    // 2. Disjoint 6-bucket indirect heterogeneous ResourceTable texture writer: root = { bucket_id, storage_slot, 0, 0 }
    static constexpr const char kBucketWriteTexWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(8, 8, 1)\n"
        "fn cs_bucket_write(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let b : u32 = bufferLoad(rbuf, r + 0u);\n"
        "    let dst_slot : u32 = bufferLoad(rbuf, r + 4u);\n"
        "    let dst = getResource<texture_storage_2d<f32, write>>(dst_slot);\n"
        "    let x : u32 = b * 8u + gid.x;\n"
        "    let y : u32 = gid.y;\n"
        "    let val : f32 = f32((b + 1u) * 100u + y * 8u + gid.x);\n"
        "    textureStore(dst, vec2<u32>(x, y), vec4<f32>(val, f32(b), 1.0, 1.0));\n"
        "}\n";

    // 3. Read-only ResourceTable sampled texture reader: root = { u64 out_ptr, u32 sampled_slot, 0 }
    static constexpr const char kBucketReadTexWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(6, 1, 1)\n"
        "fn cs_bucket_read(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let out_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let src_slot : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let b : u32 = gid.x;\n"
        "    let src = getResource<texture_2d<f32>>(src_slot);\n"
        "    var sum : u32 = 0u;\n"
        "    for (var y : u32 = 0u; y < 8u; y = y + 1u) {\n"
        "        for (var x : u32 = 0u; x < 8u; x = x + 1u) {\n"
        "            let v : vec4<f32> = textureLoad(src, vec2<u32>(b * 8u + x, y), 0);\n"
        "            sum = sum + u32(v.x + 0.5);\n"
        "        }\n"
        "    }\n"
        "    let obuf = getResource<storage_buffer<read_write>>(out_ptr.y);\n"
        "    bufferStore(obuf, out_ptr.x + b * 4u, sum);\n"
        "}\n";

    // 4. Indirect eval -> direct scan -> indirect scatter: root = { u64 out_ptr, u32 mode, 0 }
    static constexpr const char kCompactStepWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_step(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let base_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let mode : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let dbuf_r = getResource<storage_buffer<read>>(base_ptr.y);\n"
        "    let dbuf_w = getResource<storage_buffer<read_write>>(base_ptr.y);\n"
        "    if (mode == 0u) {\n"
        "        bufferStore(dbuf_w, base_ptr.x + gid.x * 4u, (gid.x + 1u) * 10u);\n"
        "    } else if (mode == 1u) {\n"
        "        var total : u32 = 0u;\n"
        "        for (var i : u32 = 0u; i < 4u; i = i + 1u) { total = total + bufferLoad(dbuf_r, base_ptr.x + i * 4u); }\n"
        "        bufferStore(dbuf_w, base_ptr.x + 16u, total);\n"
        "    } else {\n"
        "        let t = bufferLoad(dbuf_r, base_ptr.x + 16u);\n"
        "        let v = bufferLoad(dbuf_r, base_ptr.x + gid.x * 4u);\n"
        "        bufferStore(dbuf_w, base_ptr.x + (8u + gid.x) * 4u, t + v);\n"
        "    }\n"
        "}\n";

    gpu::PSO* chain_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kChainWgsl), sizeof(kChainWgsl) - 1}, .entry_point = "cs_chain"});
    gpu::PSO* write_tex_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kBucketWriteTexWgsl), sizeof(kBucketWriteTexWgsl) - 1}, .entry_point = "cs_bucket_write"});
    gpu::PSO* read_tex_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kBucketReadTexWgsl), sizeof(kBucketReadTexWgsl) - 1}, .entry_point = "cs_bucket_read"});
    gpu::PSO* step_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kCompactStepWgsl), sizeof(kCompactStepWgsl) - 1}, .entry_point = "cs_step"});
    if (!chain_pso || !write_tex_pso || !read_tex_pso || !step_pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in concurrent compute pass test\n");
        if (chain_pso) gpu::destroy_pso(chain_pso);
        if (write_tex_pso) gpu::destroy_pso(write_tex_pso);
        if (read_tex_pso) gpu::destroy_pso(read_tex_pso);
        if (step_pso) gpu::destroy_pso(step_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    gpu::GpuHeap upload = gpu::create_gpu_heap(device, 8192, gpu::MemoryType::cpu_visible);
    gpu::GpuHeap storage = gpu::create_gpu_heap(device, 8192, gpu::MemoryType::gpu_only);
    gpu::GpuHeap readback = gpu::create_gpu_heap(device, 8192, gpu::MemoryType::readback);
    gpu::TextureHeap tex_heap = gpu::create_texture_heap(device, 256 * 1024);
    gpu::TextureDescriptorHeap* td_heap = gpu::create_texture_descriptor_heap(device, 16);
    gpu::SamplerDescriptorHeap* sd_heap = gpu::create_sampler_descriptor_heap(device, 4);
    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);

    gpu::Texture* rw_tex = gpu::create_texture(device, {
        .extent = {.x = 48, .y = 8, .z = 1},
        .format = gpu::Format::rgba32_float,
        .usage = gpu::TextureUsage::sampled | gpu::TextureUsage::storage,
    }, tex_heap, 0);
    gpu::write_texture_descriptor(td_heap, 0, rw_tex, gpu::TextureDescriptorType::sampled, {.format = gpu::Format::rgba32_float});
    gpu::write_texture_descriptor(td_heap, 1, rw_tex, gpu::TextureDescriptorType::storage, {.format = gpu::Format::rgba32_float});

    for (gpu::uint32 i = 0; i < 8192; ++i) upload.range.cpu[i] = 0u;

    // Upload layout:
    // [0..256): initial chain data (64 u32)
    // [256..352): 6 contiguous 16B indirect args (1,1,1) for buckets 0..5
    // [384..400): 16B indirect arg (4,1,1) for compact eval/scatter
    // [512..544): chain root
    // [544..736): 6 bucket writer roots (32B stride)
    // [768..800): reader root (reads sampled slot 0 -> storage + 256)
    // [800..832): reader root 2 (tests no_rt -> read-only RT mid-pass bind -> storage + 320)
    // [832..928): 3 compact step roots (mode 0, 1, 2 -> storage + 512)
    gpu::uint32 chain_expected[64] = {};
    gpu::uint32* init_chain_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 0u);
    for (gpu::uint32 i = 0; i < 64; ++i)
    {
        init_chain_cpu[i] = i + 1u;
        chain_expected[i] = i + 1u;
    }
    constexpr gpu::uint32 kChainSteps = 16;
    for (gpu::uint32 s = 0; s < kChainSteps; ++s)
    {
        gpu::uint32 next[64] = {};
        for (gpu::uint32 i = 0; i < 64; ++i) next[i] = chain_expected[(i + 63u) & 63u] + i + 1u;
        for (gpu::uint32 i = 0; i < 64; ++i) chain_expected[i] = next[i];
    }

    gpu::uint32* ind_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 256u);
    for (gpu::uint32 b = 0; b < 6; ++b)
    {
        ind_cpu[b * 4 + 0] = 1u;
        ind_cpu[b * 4 + 1] = 1u;
        ind_cpu[b * 4 + 2] = 1u;
        ind_cpu[b * 4 + 3] = 0u;
    }
    gpu::uint32* compact_ind_cpu = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 384u);
    compact_ind_cpu[0] = 4u;
    compact_ind_cpu[1] = 1u;
    compact_ind_cpu[2] = 1u;
    compact_ind_cpu[3] = 0u;

    const gpu::uint64 stor_ptr = reinterpret_cast<gpu::uintptr>(storage.range.gpu);
    gpu::uint32* chain_root = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 512u);
    chain_root[0] = static_cast<gpu::uint32>(stor_ptr & 0xFFFFFFFFull);
    chain_root[1] = static_cast<gpu::uint32>(stor_ptr >> 32u);
    for (gpu::uint32 b = 0; b < 6; ++b)
    {
        gpu::uint32* br = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 544u + b * 32u);
        br[0] = b;
        br[1] = 1u;
    }
    const gpu::uint64 rr0_out_ptr = stor_ptr + 256u;
    gpu::uint32* rr0 = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 768u);
    rr0[0] = static_cast<gpu::uint32>(rr0_out_ptr & 0xFFFFFFFFull);
    rr0[1] = static_cast<gpu::uint32>(rr0_out_ptr >> 32u);
    rr0[2] = 0u;
    const gpu::uint64 rr1_out_ptr = stor_ptr + 320u;
    gpu::uint32* rr1 = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 800u);
    rr1[0] = static_cast<gpu::uint32>(rr1_out_ptr & 0xFFFFFFFFull);
    rr1[1] = static_cast<gpu::uint32>(rr1_out_ptr >> 32u);
    rr1[2] = 0u;
    const gpu::uint64 compact_out_ptr = stor_ptr + 512u;
    for (gpu::uint32 m = 0; m < 3; ++m)
    {
        gpu::uint32* sr = reinterpret_cast<gpu::uint32*>(upload.range.cpu + 832u + m * 32u);
        sr[0] = static_cast<gpu::uint32>(compact_out_ptr & 0xFFFFFFFFull);
        sr[1] = static_cast<gpu::uint32>(compact_out_ptr >> 32u);
        sr[2] = m;
    }

    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    gpu::initialize_texture(cmd, rw_tex);
    gpu::set_texture_descriptor_heap(cmd, td_heap);
    gpu::set_sampler_descriptor_heap(cmd, sd_heap);
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 0u, .size = 256u}, {.gpu = storage.range.gpu + 0u, .size = 256u});
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_read | gpu::Access::shader_write);

    // Phase A: 16-step storage RAW/WAW/WAR chain inside ONE concurrent compute pass
    gpu::bind_pso(cmd, chain_pso);
    for (gpu::uint32 s = 0; s < kChainSteps; ++s)
    {
        if (s > 0)
        {
            gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
        }
        gpu::dispatch(cmd, upload.range.gpu + 512u, {.x = 1, .y = 1, .z = 1});
    }

    // Phase B: 6 disjoint indirect heterogeneous ResourceTable writes -> in-pass MemoryBarrier -> read-only RT dispatch in SAME pass
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, write_tex_pso);
    for (gpu::uint32 b = 0; b < 6; ++b)
    {
        gpu::dispatch_indirect(cmd, upload.range.gpu + 544u + b * 32u, {.gpu = upload.range.gpu + 256u + b * 16u, .size = 12u});
    }
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, read_tex_pso);
    gpu::dispatch(cmd, upload.range.gpu + 768u, {.x = 1, .y = 1, .z = 1});

    // Phase C: Cached indirect eval -> barrier(compute) -> direct scan -> barrier(compute) -> cached indirect scatter,
    //          then mid-pass bind of read-only RT PSO in the same concurrent compute pass.
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute | gpu::Stage::indirect, gpu::Access::indirect_read);
    gpu::bind_pso(cmd, step_pso);
    gpu::dispatch_indirect(cmd, upload.range.gpu + 832u, {.gpu = upload.range.gpu + 384u, .size = 12u});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::dispatch(cmd, upload.range.gpu + 864u, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::dispatch_indirect(cmd, upload.range.gpu + 896u, {.gpu = upload.range.gpu + 384u, .size = 12u});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, read_tex_pso);
    gpu::dispatch(cmd, upload.range.gpu + 800u, {.x = 1, .y = 1, .z = 1});

    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = storage.range.gpu, .size = 1024u}, {.gpu = readback.range.gpu, .size = 1024u});
    gpu::end_commands(cmd);

    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    const gpu::uint32* out = reinterpret_cast<const gpu::uint32*>(readback.range.cpu);
    bool ok = (g_concurrent_error_count == 0);
    for (gpu::uint32 i = 0; i < 64 && ok; ++i)
    {
        if (out[i] != chain_expected[i])
        {
            fprintf(stderr, "FAIL: concurrent chain[%u] expected %u, got %u\n", i, chain_expected[i], out[i]);
            ok = false;
        }
    }
    for (gpu::uint32 b = 0; b < 6 && ok; ++b)
    {
        gpu::uint32 exp_sum = 0;
        for (gpu::uint32 i = 0; i < 64; ++i) exp_sum += (b + 1u) * 100u + i;
        if (out[64u + b] != exp_sum || out[80u + b] != exp_sum)
        {
            fprintf(stderr, "FAIL: concurrent bucket_sum[%u] expected %u, got (%u, %u)\n", b, exp_sum, out[64u + b], out[80u + b]);
            ok = false;
        }
    }
    if (ok && (out[128u + 4u] != 100u || out[128u + 8u] != 110u || out[128u + 9u] != 120u ||
               out[128u + 10u] != 130u || out[128u + 11u] != 140u))
    {
        fprintf(stderr, "FAIL: compact step outputs mismatch: total=%u [%u,%u,%u,%u]\n",
                out[128u + 4u], out[128u + 8u], out[128u + 9u], out[128u + 10u], out[128u + 11u]);
        ok = false;
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_sampler_descriptor_heap(sd_heap);
    gpu::destroy_texture_descriptor_heap(td_heap);
    gpu::destroy_texture(rw_tex);
    gpu::destroy_texture_heap(tex_heap);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(storage);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(step_pso);
    gpu::destroy_pso(read_tex_pso);
    gpu::destroy_pso(write_tex_pso);
    gpu::destroy_pso(chain_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_concurrent_error_count == 0);
}

bool test_concurrent_compute_pass_adversarial_transitions()
{
    g_concurrent_error_count = 0;
    gpu::set_error_callback(on_concurrent_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in adversarial concurrent test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    // 1. Buffer-only write PSO: writes u32 value to *dst_ptr using root = { u64 dst_ptr, u32 val, 0 }
    static constexpr const char kNoRtWriteWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_nort() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let dst_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let val : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let dbuf = getResource<storage_buffer<read_write>>(dst_ptr.y);\n"
        "    bufferStore(dbuf, dst_ptr.x, val);\n"
        "}\n";

    // 2. Sampled-texture RO PSO: reads tex(slot) at (0,0) + *src_ptr -> *out_ptr
    //    root = { u64 out_ptr, u64 src_ptr, u32 slot, 0 }
    static constexpr const char kRoReadWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_ro() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let out_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let src_ptr : vec2<u32> = bufferLoad2(rbuf, r + 8u);\n"
        "    let slot : u32 = bufferLoad(rbuf, r + 16u);\n"
        "    let tex = getResource<texture_2d<f32>>(slot);\n"
        "    let px = textureLoad(tex, vec2<i32>(0, 0), 0);\n"
        "    let sbuf = getResource<storage_buffer<read>>(src_ptr.y);\n"
        "    let obuf = getResource<storage_buffer<read_write>>(out_ptr.y);\n"
        "    bufferStore(obuf, out_ptr.x, u32(px.x + 0.5) + bufferLoad(sbuf, src_ptr.x));\n"
        "}\n";

    // 3. Storage-texture RW PSO: reads *src_ptr and stores (*src_ptr + add_val) into storage slot dst_slot
    //    root = { u64 src_ptr, u32 dst_slot, u32 add_val }
    static constexpr const char kRwWriteWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_rw() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let src_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let dst_slot : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let add_val : u32 = bufferLoad(rbuf, r + 12u);\n"
        "    let sbuf = getResource<storage_buffer<read>>(src_ptr.y);\n"
        "    let dst = getResource<texture_storage_2d<f32, write>>(dst_slot);\n"
        "    let v : f32 = f32(bufferLoad(sbuf, src_ptr.x) + add_val);\n"
        "    textureStore(dst, vec2<u32>(0u, 0u), vec4<f32>(v, 0.0, 0.0, 1.0));\n"
        "}\n";

    gpu::PSO* nort_pso = gpu::create_compute_pso(device, {
        .code = gpu::ByteSpan(reinterpret_cast<const gpu::byte*>(kNoRtWriteWgsl), sizeof(kNoRtWriteWgsl) - 1u),
        .entry_point = "cs_nort",
    });
    gpu::PSO* ro_pso = gpu::create_compute_pso(device, {
        .code = gpu::ByteSpan(reinterpret_cast<const gpu::byte*>(kRoReadWgsl), sizeof(kRoReadWgsl) - 1u),
        .entry_point = "cs_ro",
    });
    gpu::PSO* rw_pso = gpu::create_compute_pso(device, {
        .code = gpu::ByteSpan(reinterpret_cast<const gpu::byte*>(kRwWriteWgsl), sizeof(kRwWriteWgsl) - 1u),
        .entry_point = "cs_rw",
    });
    if (!nort_pso || !ro_pso || !rw_pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in adversarial concurrent test\n");
        if (rw_pso) gpu::destroy_pso(rw_pso);
        if (ro_pso) gpu::destroy_pso(ro_pso);
        if (nort_pso) gpu::destroy_pso(nort_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 8192u, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap storage = gpu::create_gpu_heap(device, 4096u, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 4096u, gpu::MemoryType::readback);

    const gpu::TextureDesc tex_desc = {
        .extent = {.x = 4, .y = 4, .z = 1},
        .format = gpu::Format::rgba32_float,
        .usage = gpu::TextureUsage::sampled | gpu::TextureUsage::storage,
    };
    const gpu::TextureHeap tex_heap = gpu::create_texture_heap(device, 256u * 1024u);
    gpu::Texture* tex_a = gpu::create_texture(device, tex_desc, tex_heap, 0u);
    gpu::Texture* tex_b = gpu::create_texture(device, tex_desc, tex_heap, 65536u);

    gpu::TextureDescriptorHeap* td_heap = gpu::create_texture_descriptor_heap(device, 16u);
    gpu::SamplerDescriptorHeap* sd_heap = gpu::create_sampler_descriptor_heap(device, 4u);
    // Slot 0: tex_a sampled, Slot 1: tex_a storage, Slot 2: tex_b storage
    gpu::write_texture_descriptor(td_heap, 0u, tex_a, gpu::TextureDescriptorType::sampled, {.format = gpu::Format::rgba32_float});
    gpu::write_texture_descriptor(td_heap, 1u, tex_a, gpu::TextureDescriptorType::storage, {.format = gpu::Format::rgba32_float});
    gpu::write_texture_descriptor(td_heap, 2u, tex_b, gpu::TextureDescriptorType::storage, {.format = gpu::Format::rgba32_float});

    const gpu::uint64 storage_ptr = reinterpret_cast<gpu::uintptr>(storage.range.gpu);
    gpu::uint32* up = reinterpret_cast<gpu::uint32*>(upload.range.cpu);
    for (gpu::uint32 i = 0; i < 8192u; ++i) upload.range.cpu[i] = 0u;

    // Zero init storage[0..255]
    // Indirect burst args at upload + 2048..2048 + 40*16: 40x {1,1,1,0}
    constexpr gpu::uint32 kBurst = 40u;
    for (gpu::uint32 i = 0; i < kBurst; ++i)
    {
        up[512u + i * 4u + 0u] = 1u;
        up[512u + i * 4u + 1u] = 1u;
        up[512u + i * 4u + 2u] = 1u;
        up[512u + i * 4u + 3u] = 0u;
    }

    // Roots in upload[0..511] at 32-byte stride:
    // Root 0 (off 0):   rw write tex_a (slot 1) = storage[0](0) + 10 = 10
    up[0] = static_cast<gpu::uint32>((storage_ptr + 0u) & 0xFFFFFFFFull);
    up[1] = static_cast<gpu::uint32>((storage_ptr + 0u) >> 32u);
    up[2] = 1u; up[3] = 10u;
    // Root 1 (off 32):  rw write tex_b (slot 2) = storage[0](0) + 200 = 200
    up[8] = static_cast<gpu::uint32>((storage_ptr + 0u) & 0xFFFFFFFFull);
    up[9] = static_cast<gpu::uint32>((storage_ptr + 0u) >> 32u);
    up[10] = 2u; up[11] = 200u;
    // Root 2 (off 64):  buf-only write storage[1] = 55
    up[16] = static_cast<gpu::uint32>((storage_ptr + 4u) & 0xFFFFFFFFull);
    up[17] = static_cast<gpu::uint32>((storage_ptr + 4u) >> 32u);
    up[18] = 55u;
    // Root 3 (off 96):  ro read slot 0 (tex_a=10) + storage[1](55) -> storage[2] (expect 65)
    up[24] = static_cast<gpu::uint32>((storage_ptr + 8u) & 0xFFFFFFFFull);
    up[25] = static_cast<gpu::uint32>((storage_ptr + 8u) >> 32u);
    up[26] = static_cast<gpu::uint32>((storage_ptr + 4u) & 0xFFFFFFFFull);
    up[27] = static_cast<gpu::uint32>((storage_ptr + 4u) >> 32u);
    up[28] = 0u;
    // Root 4 (off 128): rw write tex_a (slot 1) = storage[2](65) + 35 = 100 (pass upgrade RO -> RW!)
    up[32] = static_cast<gpu::uint32>((storage_ptr + 8u) & 0xFFFFFFFFull);
    up[33] = static_cast<gpu::uint32>((storage_ptr + 8u) >> 32u);
    up[34] = 1u; up[35] = 35u;
    // Root 5 (off 160): ro read slot 0 (tex_a=100) + storage[1](55) -> storage[3] (expect 155)
    up[40] = static_cast<gpu::uint32>((storage_ptr + 12u) & 0xFFFFFFFFull);
    up[41] = static_cast<gpu::uint32>((storage_ptr + 12u) >> 32u);
    up[42] = static_cast<gpu::uint32>((storage_ptr + 4u) & 0xFFFFFFFFull);
    up[43] = static_cast<gpu::uint32>((storage_ptr + 4u) >> 32u);
    up[44] = 0u;
    // Root 6 (off 192): ro read slot 0 (NOW tex_b=200 after mid-pass write_texture_descriptor!) + storage[1](55) -> storage[4] (expect 255)
    up[48] = static_cast<gpu::uint32>((storage_ptr + 16u) & 0xFFFFFFFFull);
    up[49] = static_cast<gpu::uint32>((storage_ptr + 16u) >> 32u);
    up[50] = static_cast<gpu::uint32>((storage_ptr + 4u) & 0xFFFFFFFFull);
    up[51] = static_cast<gpu::uint32>((storage_ptr + 4u) >> 32u);
    up[52] = 0u;
    // Burst roots 0..39 at upload + 4096 (u32 idx 1024 + i*4): storage[16 + i] = 1000 + i
    for (gpu::uint32 i = 0; i < kBurst; ++i)
    {
        const gpu::uint64 dst_i = storage_ptr + (16u + i) * 4u;
        up[1024u + i * 4u + 0u] = static_cast<gpu::uint32>(dst_i & 0xFFFFFFFFull);
        up[1024u + i * 4u + 1u] = static_cast<gpu::uint32>(dst_i >> 32u);
        up[1024u + i * 4u + 2u] = 1000u + i;
    }

    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);
    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    gpu::initialize_texture(cmd, tex_a);
    gpu::initialize_texture(cmd, tex_b);
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 3072u, .size = 1024u}, {.gpu = storage.range.gpu, .size = 1024u});
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_read);

    gpu::set_texture_descriptor_heap(cmd, td_heap);
    gpu::set_sampler_descriptor_heap(cmd, sd_heap);

    // Seed tex_a = 10 and tex_b = 200.
    gpu::bind_pso(cmd, rw_pso);
    gpu::dispatch(cmd, upload.range.gpu + 0u, {.x = 1, .y = 1, .z = 1});
    gpu::dispatch(cmd, upload.range.gpu + 32u, {.x = 1, .y = 1, .z = 1});
    // Force a fresh pass starting with buf-only:
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 3072u, .size = 4u}, {.gpu = storage.range.gpu, .size = 4u});
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_read);

    // Test 1: buf-only -> barrier -> sampled-RO -> barrier -> storage-RW -> barrier -> sampled-RO
    gpu::bind_pso(cmd, nort_pso);
    gpu::dispatch(cmd, upload.range.gpu + 64u, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, ro_pso);
    gpu::dispatch(cmd, upload.range.gpu + 96u, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, rw_pso);
    gpu::dispatch(cmd, upload.range.gpu + 128u, {.x = 1, .y = 1, .z = 1});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, ro_pso);
    gpu::dispatch(cmd, upload.range.gpu + 160u, {.x = 1, .y = 1, .z = 1});

    // Test 2: Mid-pass write_texture_descriptor(slot 0 -> tex_b) WITHOUT rebinding ro_pso!
    gpu::write_texture_descriptor(td_heap, 0u, tex_b, gpu::TextureDescriptorType::sampled, {.format = gpu::Format::rgba32_float});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::dispatch(cmd, upload.range.gpu + 192u, {.x = 1, .y = 1, .z = 1});

    // Test 3: set_texture_descriptor_heap before first dispatch of fresh pass + 40 indirect dispatches in 1 concurrent pass
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute | gpu::Stage::indirect, gpu::Access::indirect_read);
    gpu::set_texture_descriptor_heap(cmd, td_heap);
    gpu::bind_pso(cmd, nort_pso);
    for (gpu::uint32 i = 0; i < kBurst; ++i)
    {
        gpu::dispatch_indirect(cmd, upload.range.gpu + 4096u + i * 16u, {.gpu = upload.range.gpu + 2048u + i * 16u, .size = 12u});
    }

    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = storage.range.gpu, .size = 1024u}, {.gpu = readback.range.gpu, .size = 1024u});
    gpu::end_commands(cmd);

    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    const gpu::uint32* out = reinterpret_cast<const gpu::uint32*>(readback.range.cpu);
    bool ok = (g_concurrent_error_count == 0);
    if (ok && (out[1] != 55u || out[2] != 65u || out[3] != 155u || out[4] != 255u))
    {
        fprintf(stderr, "FAIL: adversarial RT transitions expected [55,65,155,255], got [%u,%u,%u,%u]\n",
                out[1], out[2], out[3], out[4]);
        ok = false;
    }
    for (gpu::uint32 i = 0; i < kBurst && ok; ++i)
    {
        if (out[16u + i] != 1000u + i)
        {
            fprintf(stderr, "FAIL: adversarial burst[%u] expected %u, got %u\n", i, 1000u + i, out[16u + i]);
            ok = false;
        }
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_sampler_descriptor_heap(sd_heap);
    gpu::destroy_texture_descriptor_heap(td_heap);
    gpu::destroy_texture(tex_b);
    gpu::destroy_texture(tex_a);
    gpu::destroy_texture_heap(tex_heap);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(storage);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(rw_pso);
    gpu::destroy_pso(ro_pso);
    gpu::destroy_pso(nort_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_concurrent_error_count == 0);
}

gpu::uint32 g_rt_bda_error_count = 0;

void on_rt_bda_test_error(const char* message, bool) noexcept
{
    ++g_rt_bda_error_count;
    fprintf(stderr, "FAIL: WebGPU error during ResourceTable BDA E2E test: %s\n", message ? message : "(null)");
}

bool test_multi_heap_bda_concurrent_atomics_and_barriers()
{
    g_rt_bda_error_count = 0;
    gpu::set_error_callback(on_rt_bda_test_error);

    const gpu::DeviceInit dev_res = gpu::create_device({});
    if (dev_res.error != gpu::Error::none || !dev_res.device)
    {
        fprintf(stderr, "FAIL: create_device failed in multi-heap BDA E2E test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = dev_res.device;

    // 1. Producer shader: writes vec4<u32> pattern to a gpu_only heap using bufferStore4.
    //    root = { u64 dst_ptr, u32 seed, u32 count }
    static constexpr const char kFillWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(64, 1, 1)\n"
        "fn cs_fill(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let dst_ptr : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let seed : u32 = bufferLoad(rbuf, r + 8u);\n"
        "    let count : u32 = bufferLoad(rbuf, r + 12u);\n"
        "    if (gid.x >= count) { return; }\n"
        "    let dbuf = getResource<storage_buffer<read_write>>(dst_ptr.y);\n"
        "    let base_v : u32 = seed + gid.x * 4u;\n"
        "    bufferStore4(dbuf, dst_ptr.x + gid.x * 16u, vec4<u32>(base_v, base_v + 1u, base_v + 2u, base_v + 3u));\n"
        "}\n";

    // 2. Consumer + Atomic reducer shader: reads heap_a & heap_b via storage_buffer<read> (ConvertsFrom on RW!)
    //    and accumulates sum, max, and CAS winner into heap_c via bufferAtomicAdd/Max/CompareExchange.
    //    root = { u64 ptr_a, u64 ptr_b, u64 ptr_c, u32 count, 0 }
    static constexpr const char kReduceAtomicWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(64, 1, 1)\n"
        "fn cs_reduce(@builtin(global_invocation_id) gid : vec3<u32>) {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let ptr_a : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let ptr_b : vec2<u32> = bufferLoad2(rbuf, r + 8u);\n"
        "    let ptr_c : vec2<u32> = bufferLoad2(rbuf, r + 16u);\n"
        "    let count : u32 = bufferLoad(rbuf, r + 24u);\n"
        "    if (gid.x >= count) { return; }\n"
        "    let abuf = getResource<storage_buffer<read>>(ptr_a.y);\n"
        "    let bbuf = getResource<storage_buffer<read>>(ptr_b.y);\n"
        "    let cbuf = getResource<storage_buffer<read_write>>(ptr_c.y);\n"
        "    let va : vec4<u32> = bufferLoad4(abuf, ptr_a.x + gid.x * 16u);\n"
        "    let vb : vec4<u32> = bufferLoad4(bbuf, ptr_b.x + gid.x * 16u);\n"
        "    let sum_lane : u32 = (va.x + va.y + va.z + va.w) + (vb.x + vb.y + vb.z + vb.w);\n"
        "    _ = bufferAtomicAdd(cbuf, ptr_c.x + 0u, sum_lane);\n"
        "    _ = bufferAtomicMax(cbuf, ptr_c.x + 4u, vb.w);\n"
        "    if (gid.x == 7u) {\n"
        "        let old_cas : u32 = bufferAtomicCompareExchange(cbuf, ptr_c.x + 8u, 0x1234u, 0xCAFEBABEu);\n"
        "        bufferStore(cbuf, ptr_c.x + 12u, old_cas);\n"
        "    }\n"
        "}\n";

    // 3. Cross-pass reader shader (runs after CommandEncoderMemoryBarrier in a second compute pass):
    //    reads ptr_c[0..3] via storage_buffer<read> and writes verified copy + sum_check to ptr_out.
    //    root = { u64 ptr_c, u64 ptr_out }
    static constexpr const char kPostBarrierWgsl[] =
        "enable chromium_experimental_resource_table;\n"
        "requires immediate_address_space;\n"
        "var<immediate> nga_root_ptr : vec2<u32>;\n"
        "@compute @workgroup_size(1, 1, 1)\n"
        "fn cs_post() {\n"
        "    let rbuf = getResource<storage_buffer<read>>(nga_root_ptr.y);\n"
        "    let r : u32 = nga_root_ptr.x;\n"
        "    let ptr_c : vec2<u32> = bufferLoad2(rbuf, r + 0u);\n"
        "    let ptr_out : vec2<u32> = bufferLoad2(rbuf, r + 8u);\n"
        "    let cbuf = getResource<storage_buffer<read>>(ptr_c.y);\n"
        "    let obuf = getResource<storage_buffer<read_write>>(ptr_out.y);\n"
        "    let vals : vec4<u32> = bufferLoad4(cbuf, ptr_c.x);\n"
        "    bufferStore4(obuf, ptr_out.x, vals);\n"
        "    bufferStore(obuf, ptr_out.x + 16u, vals.x ^ vals.y ^ vals.z ^ vals.w);\n"
        "}\n";

    gpu::PSO* fill_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kFillWgsl), sizeof(kFillWgsl) - 1}, .entry_point = "cs_fill"});
    gpu::PSO* reduce_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kReduceAtomicWgsl), sizeof(kReduceAtomicWgsl) - 1}, .entry_point = "cs_reduce"});
    gpu::PSO* post_pso = gpu::create_compute_pso(
        device, {.code = {reinterpret_cast<const gpu::byte*>(kPostBarrierWgsl), sizeof(kPostBarrierWgsl) - 1}, .entry_point = "cs_post"});
    if (!fill_pso || !reduce_pso || !post_pso)
    {
        fprintf(stderr, "FAIL: create_compute_pso failed in multi-heap BDA E2E test\n");
        if (post_pso) gpu::destroy_pso(post_pso);
        if (reduce_pso) gpu::destroy_pso(reduce_pso);
        if (fill_pso) gpu::destroy_pso(fill_pso);
        gpu::destroy_device(device);
        gpu::set_error_callback(nullptr);
        return false;
    }

    constexpr gpu::uint32 kCount = 256u; // 4 workgroups of 64 threads
    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 4096u, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap heap_a = gpu::create_gpu_heap(device, kCount * 16u, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap heap_b = gpu::create_gpu_heap(device, kCount * 16u, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap heap_c = gpu::create_gpu_heap(device, 1024u, gpu::MemoryType::gpu_only);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 1024u, gpu::MemoryType::readback);

    const gpu::uint64 ptr_a = reinterpret_cast<gpu::uintptr>(heap_a.range.gpu);
    const gpu::uint64 ptr_b = reinterpret_cast<gpu::uintptr>(heap_b.range.gpu);
    const gpu::uint64 ptr_c = reinterpret_cast<gpu::uintptr>(heap_c.range.gpu);
    const gpu::uint64 ptr_out = ptr_c + 256u;
    const gpu::uint32 sa = static_cast<gpu::uint32>(ptr_a >> 32u);
    const gpu::uint32 sb = static_cast<gpu::uint32>(ptr_b >> 32u);
    const gpu::uint32 sc = static_cast<gpu::uint32>(ptr_c >> 32u);
    bool ok = (sa != sb && sb != sc && sa != sc && sa >= 65281u && sb >= 65281u && sc >= 65281u);
    if (!ok)
    {
        fprintf(stderr, "FAIL: independent gpu_only heaps do not have distinct slots (%u, %u, %u)\n", sa, sb, sc);
    }

    for (gpu::uint32 i = 0; i < 4096u; ++i) upload.range.cpu[i] = 0u;
    gpu::uint32* up = reinterpret_cast<gpu::uint32*>(upload.range.cpu);
    // Init payload for heap_c[0..3] at upload + 0: { sum=0, max=0, cas=0x1234, old_cas=0 }
    up[0] = 0u;
    up[1] = 0u;
    up[2] = 0x1234u;
    up[3] = 0u;
    // ReadOnly indirect dispatch args at upload + 64: (4, 1, 1)
    up[16] = 4u;
    up[17] = 1u;
    up[18] = 1u;
    // Root fill A at upload + 256: { ptr_a, seed=10, count=256 }
    up[64] = static_cast<gpu::uint32>(ptr_a & 0xFFFFFFFFull);
    up[65] = static_cast<gpu::uint32>(ptr_a >> 32u);
    up[66] = 10u;
    up[67] = kCount;
    // Root fill B at upload + 288: { ptr_b, seed=2000, count=256 }
    up[72] = static_cast<gpu::uint32>(ptr_b & 0xFFFFFFFFull);
    up[73] = static_cast<gpu::uint32>(ptr_b >> 32u);
    up[74] = 2000u;
    up[75] = kCount;
    // Root reduce at upload + 320: { ptr_a, ptr_b, ptr_c, count=256 }
    up[80] = static_cast<gpu::uint32>(ptr_a & 0xFFFFFFFFull);
    up[81] = static_cast<gpu::uint32>(ptr_a >> 32u);
    up[82] = static_cast<gpu::uint32>(ptr_b & 0xFFFFFFFFull);
    up[83] = static_cast<gpu::uint32>(ptr_b >> 32u);
    up[84] = static_cast<gpu::uint32>(ptr_c & 0xFFFFFFFFull);
    up[85] = static_cast<gpu::uint32>(ptr_c >> 32u);
    up[86] = kCount;
    // Root post-barrier at upload + 384: { ptr_c, ptr_out }
    up[96] = static_cast<gpu::uint32>(ptr_c & 0xFFFFFFFFull);
    up[97] = static_cast<gpu::uint32>(ptr_c >> 32u);
    up[98] = static_cast<gpu::uint32>(ptr_out & 0xFFFFFFFFull);
    up[99] = static_cast<gpu::uint32>(ptr_out >> 32u);

    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* sem = gpu::create_timeline_semaphore(device, 0);
    gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
    // Copy initial atomic counters into heap_c + barrier outside compute pass (CommandEncoderMemoryBarrier)
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu, .size = 16u}, {.gpu = heap_c.range.gpu, .size = 16u});
    gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::compute, gpu::Access::shader_read | gpu::Access::shader_write);

    // Concurrent dispatches writing disjoint gpu_only heaps (heap_a via direct dispatch, heap_b via zero-copy ReadOnly dispatch_indirect)
    gpu::bind_pso(cmd, fill_pso);
    gpu::dispatch(cmd, upload.range.gpu + 256u, {.x = 4u, .y = 1u, .z = 1u});
    gpu::dispatch_indirect(cmd, upload.range.gpu + 288u, {.gpu = upload.range.gpu + 64u, .size = 12u});

    // In-pass ComputePassEncoderMemoryBarrier before atomic consumer reads heap_a & heap_b
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read | gpu::Access::shader_write);
    gpu::bind_pso(cmd, reduce_pso);
    gpu::dispatch_indirect(cmd, upload.range.gpu + 320u, {.gpu = upload.range.gpu + 64u, .size = 12u});

    // Force compute pass close via dummy copy of unrelated slice, then exercise cross-pass CommandEncoderMemoryBarrier
    gpu::copy_memory(cmd, {.gpu = upload.range.gpu + 512u, .size = 16u}, {.gpu = heap_c.range.gpu + 512u, .size = 16u});
    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::compute, gpu::Access::shader_read);
    gpu::bind_pso(cmd, post_pso);
    gpu::dispatch(cmd, upload.range.gpu + 384u, {.x = 1u, .y = 1u, .z = 1u});

    gpu::barrier(cmd, gpu::Stage::compute, gpu::Access::shader_write, gpu::Stage::transfer, gpu::Access::transfer_read);
    gpu::copy_memory(cmd, {.gpu = heap_c.range.gpu + 256u, .size = 32u}, {.gpu = readback.range.gpu, .size = 32u});
    gpu::end_commands(cmd);

    gpu::submit(device, {.commands = {cmd}, .completion = {.semaphore = sem, .value = 1}});
    gpu::wait_timeline({.semaphore = sem, .value = 1});

    gpu::uint32 expected_sum = 0u;
    gpu::uint32 expected_max = 0u;
    for (gpu::uint32 i = 0; i < kCount; ++i)
    {
        const gpu::uint32 a0 = 10u + i * 4u;
        const gpu::uint32 b0 = 2000u + i * 4u;
        expected_sum += (a0 + a0 + 1u + a0 + 2u + a0 + 3u) + (b0 + b0 + 1u + b0 + 2u + b0 + 3u);
        expected_max = b0 + 3u;
    }
    const gpu::uint32 expected_xor = expected_sum ^ expected_max ^ 0xCAFEBABEu ^ 0x1234u;
    const gpu::uint32* out = reinterpret_cast<const gpu::uint32*>(readback.range.cpu);
    if (out[0] != expected_sum || out[1] != expected_max || out[2] != 0xCAFEBABEu || out[3] != 0x1234u || out[4] != expected_xor)
    {
        fprintf(stderr, "FAIL: multi-heap BDA atomics mismatch: expected [%u,%u,0xCAFEBABE,0x1234,0x%08X], got [%u,%u,0x%08X,0x%08X,0x%08X]\n",
                expected_sum, expected_max, expected_xor, out[0], out[1], out[2], out[3], out[4]);
        ok = false;
    }

    // Rapid heap create/destroy stress (>255 cycles) to verify ResourceTable slot cooldown handling.
    for (gpu::uint32 iter = 0; iter < 300u && ok; ++iter)
    {
        const gpu::GpuHeap tmp = gpu::create_gpu_heap(device, 256u, (iter & 1u) ? gpu::MemoryType::gpu_only : gpu::MemoryType::cpu_visible);
        if (!tmp.owner || !tmp.range.gpu)
        {
            fprintf(stderr, "FAIL: rapid heap churn failed at iteration %u\n", iter);
            ok = false;
            break;
        }
        gpu::destroy_gpu_heap(tmp);
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(heap_c);
    gpu::destroy_gpu_heap(heap_b);
    gpu::destroy_gpu_heap(heap_a);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_pso(post_pso);
    gpu::destroy_pso(reduce_pso);
    gpu::destroy_pso(fill_pso);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok && (g_rt_bda_error_count == 0);
}

static int g_limit_error_count = 0;

void on_limit_test_error(const char* message, bool fatal) noexcept
{
    (void)message;
    (void)fatal;
    ++g_limit_error_count;
}

bool test_device_limits_and_oversize_heap_rejection()
{
    g_limit_error_count = 0;
    gpu::set_error_callback(on_limit_test_error);
    const gpu::DeviceInit init = gpu::create_device({});
    if (init.error != gpu::Error::none || !init.device)
    {
        fprintf(stderr, "FAIL: create_device failed in limits test\n");
        gpu::set_error_callback(nullptr);
        return false;
    }
    gpu::Device* device = init.device;

    // Verify adapter maxBufferSize & maxStorageBufferBindingSize allow >128 MB single gpu_only heap.
    const gpu::uint64 large_bytes = 256ull * 1024ull * 1024ull;
    const gpu::GpuHeap large_heap = gpu::create_gpu_heap(device, large_bytes, gpu::MemoryType::gpu_only);
    bool ok = (large_heap.owner != nullptr && large_heap.range.gpu != nullptr && g_limit_error_count == 0);
    if (!ok)
    {
        fprintf(stderr, "FAIL: 256 MB gpu_only heap failed (owner=%p, errors=%d)\n",
                static_cast<const void*>(large_heap.owner), g_limit_error_count);
    }
    if (large_heap.owner)
    {
        gpu::destroy_gpu_heap(large_heap);
    }

    // Verify oversize request (>4 GB) fails cleanly via report_error with zero Dawn crash.
    const int errors_before = g_limit_error_count;
    const gpu::GpuHeap oversize = gpu::create_gpu_heap(device, 5ull * 1024ull * 1024ull * 1024ull, gpu::MemoryType::gpu_only);
    if (oversize.owner != nullptr || oversize.range.gpu != nullptr || g_limit_error_count <= errors_before)
    {
        fprintf(stderr, "FAIL: oversize 5 GB heap was not cleanly rejected (owner=%p, errors=%d)\n",
                static_cast<const void*>(oversize.owner), g_limit_error_count);
        if (oversize.owner) gpu::destroy_gpu_heap(oversize);
        ok = false;
    }

    gpu::wait_idle(device);
    gpu::destroy_device(device);
    gpu::set_error_callback(nullptr);
    return ok;
}

bool test_petafab_api_extensions() noexcept
{
    const gpu::DeviceInit init = gpu::create_device({.timestamp_query_count = 0});
    if (init.error != gpu::Error::none || !init.device)
    {
        fprintf(stderr, "FAIL: create_device failed in test_petafab_api_extensions\n");
        return false;
    }
    gpu::Device* device = init.device;
    bool ok = true;

    const gpu::DeviceCaps& caps = gpu::get_device_caps(device);
    if (caps.root_alignment != 16 || caps.storage_push_constant16)
    {
        fprintf(stderr, "FAIL: unexpected DeviceCaps (root_alignment=%llu, storage_push_constant16=%d)\n",
                static_cast<unsigned long long>(caps.root_alignment), caps.storage_push_constant16 ? 1 : 0);
        ok = false;
    }

    if (gpu::set_swapchain_vsync(device, true) != gpu::Error::unsupported)
    {
        fprintf(stderr, "FAIL: headless set_swapchain_vsync did not return Error::unsupported\n");
        ok = false;
    }
    if (gpu::set_present_interval(device, 16666667ull))
    {
        fprintf(stderr, "FAIL: set_present_interval unexpectedly returned true on WebGPU\n");
        ok = false;
    }

    // Verify post-submit host writes released by signal_timeline() (petafab host-write contract).
    const gpu::GpuHeap upload = gpu::create_gpu_heap(device, 256, gpu::MemoryType::cpu_visible);
    const gpu::GpuHeap readback = gpu::create_gpu_heap(device, 256, gpu::MemoryType::readback);
    gpu::CommandPool* pool = gpu::create_command_pool(device);
    gpu::TimelineSemaphore* host_sem = gpu::create_timeline_semaphore(device, 0);
    gpu::TimelineSemaphore* done_sem = gpu::create_timeline_semaphore(device, 0);
    if (!upload.owner || !readback.owner || !pool || !host_sem || !done_sem)
    {
        fprintf(stderr, "FAIL: resource creation failed in test_petafab_api_extensions\n");
        ok = false;
    }
    else
    {
        memset(upload.range.cpu, 0, 256);
        gpu::CommandBuffer* cmd = gpu::begin_commands(pool);
        gpu::barrier(cmd, gpu::Stage::host, gpu::Access::host_write, gpu::Stage::transfer | gpu::Stage::dispatch_indirect,
                     gpu::Access::transfer_read | gpu::Access::indirect_read);
        gpu::copy_memory(cmd, gpu::gpu_range(upload), gpu::gpu_range(readback));
        gpu::barrier(cmd, gpu::Stage::transfer, gpu::Access::transfer_write, gpu::Stage::host, gpu::Access::host_read);
        gpu::end_commands(cmd);

        const gpu::TimelinePoint host_ready = {.semaphore = host_sem, .value = 1};
        const gpu::TimelinePoint gpu_done = {.semaphore = done_sem, .value = 1};
        gpu::submit(device, {.commands = {cmd}, .waits = {host_ready}, .completion = gpu_done});

        // Write upload data AFTER submit(), then release GPU work with signal_timeline().
        uint32* dst = reinterpret_cast<uint32*>(upload.range.cpu);
        for (uint32 i = 0; i < 64; ++i) dst[i] = 0xCAFE1234u + i;
        gpu::signal_timeline(host_ready);

        if (gpu::timeline_completed_value(host_sem) != 1)
        {
            fprintf(stderr, "FAIL: signal_timeline did not advance completed_value to 1\n");
            ok = false;
        }
        gpu::wait_timeline(gpu_done);

        uint32 result[64] = {};
        memcpy(result, readback.range.cpu, sizeof(result));
        for (uint32 i = 0; i < 64; ++i)
        {
            if (result[i] != 0xCAFE1234u + i)
            {
                fprintf(stderr, "FAIL: post-submit host write mismatch at [%u]: got 0x%08X expected 0x%08X\n",
                        i, result[i], 0xCAFE1234u + i);
                ok = false;
                break;
            }
        }
    }

    gpu::wait_idle(device);
    gpu::destroy_timeline_semaphore(done_sem);
    gpu::destroy_timeline_semaphore(host_sem);
    gpu::destroy_command_pool(pool);
    gpu::destroy_gpu_heap(readback);
    gpu::destroy_gpu_heap(upload);
    gpu::destroy_device(device);
    return ok;
}

} // namespace

int main()
{
    printf("Starting Native WebGPU E2E Verification...\n");

    if (!test_webgpu_c_abi_and_extension_types())
    {
        fprintf(stderr, "FAIL: test_webgpu_c_abi_and_extension_types failed\n");
        return 1;
    }
    printf("  [PASS] WebGPU C ABI and Dawn ResourceTable extensions verified.\n");

    if (!test_nographicsapi_structures())
    {
        fprintf(stderr, "FAIL: test_nographicsapi_structures failed\n");
        return 1;
    }
    printf("  [PASS] NoGraphicsAPI data structures and Span semantics verified.\n");

    if (!test_live_bindless_and_arena_semantics())
    {
        fprintf(stderr, "FAIL: test_live_bindless_and_arena_semantics failed\n");
        return 1;
    }
    printf("  [PASS] Live GPU bindless multi-heap, overlap copy, slot overwrite, and independent buffer slots verified.\n");

    if (!test_adjacent_heaps_timeline_wrap_and_resize_churn())
    {
        fprintf(stderr, "FAIL: test_adjacent_heaps_timeline_wrap_and_resize_churn failed\n");
        return 1;
    }
    printf("  [PASS] Independent ResourceTable heaps, >64 timeline wraparound, and 16-cycle resize churn verified.\n");

    if (!test_heterogeneous_resource_table_storage_and_render_sampling())
    {
        fprintf(stderr, "FAIL: test_heterogeneous_resource_table_storage_and_render_sampling failed\n");
        return 1;
    }
    printf("  [PASS] Heterogeneous ResourceTable multi-format storage (RGBA16F/RGB10A2/RG11B10F), readback, and RenderPass sampling verified.\n");

    if (!test_dynamic_depth_stencil_and_depth_only_fragment_pass())
    {
        fprintf(stderr, "FAIL: test_dynamic_depth_stencil_and_depth_only_fragment_pass failed\n");
        return 1;
    }
    printf("  [PASS] Dynamic depth-stencil variant cache and 0-color-target d16_unorm Depth Keyed pass verified.\n");

    if (!test_batched_indirect_dispatch_cache_and_invalidation())
    {
        fprintf(stderr, "FAIL: test_batched_indirect_dispatch_cache_and_invalidation failed\n");
        return 1;
    }
    printf("  [PASS] Batched indirect dispatch RW fallback cache, barrier invalidation, and zero-copy RO fast path verified.\n");

    if (!test_concurrent_compute_pass_and_in_pass_memory_barrier())
    {
        fprintf(stderr, "FAIL: test_concurrent_compute_pass_and_in_pass_memory_barrier failed\n");
        return 1;
    }
    printf("  [PASS] Concurrent compute pass, in-pass MemoryBarrier(), WritableUnsynchronized->ReadOnly transition, and indirect reuse verified.\n");

    if (!test_concurrent_compute_pass_adversarial_transitions())
    {
        fprintf(stderr, "FAIL: test_concurrent_compute_pass_adversarial_transitions failed\n");
        return 1;
    }
    printf("  [PASS] Adversarial concurrent pass transitions (buf->RO->RW upgrade, mid-pass descriptor write, heap switch, 40-indirect burst) verified.\n");

    if (!test_multi_heap_bda_concurrent_atomics_and_barriers())
    {
        fprintf(stderr, "FAIL: test_multi_heap_bda_concurrent_atomics_and_barriers failed\n");
        return 1;
    }
    printf("  [PASS] Multi-heap ResourceTable BDA, concurrent dispatches, raw-pointer atomics, CommandEncoderMemoryBarrier, and 300-heap churn verified.\n");

    if (!test_device_limits_and_oversize_heap_rejection())
    {
        fprintf(stderr, "FAIL: test_device_limits_and_oversize_heap_rejection failed\n");
        return 1;
    }
    printf("  [PASS] Adapter max buffer/storage limits (256 MB gpu_only heap) and clean oversize rejection verified.\n");

    if (!test_petafab_api_extensions())
    {
        fprintf(stderr, "FAIL: test_petafab_api_extensions failed\n");
        return 1;
    }
    printf("  [PASS] petafab API extensions (root_alignment, vsync/interval, signal_timeline post-submit host writes) verified.\n");

    printf("All Native WebGPU E2E checks passed successfully.\n");
    return 0;
}

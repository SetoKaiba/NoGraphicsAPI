#include <NoGraphicsAPI/NoGraphicsAPI.hpp>
#include "shader_code.h"

#include <stdio.h>

namespace
{

constexpr uint32 width = 8;
constexpr uint32 height = 8;
constexpr uint64 pixel_bytes = width * height * 4;

bool channel_near(uint8 value, uint32 expected) noexcept
{
    return value + 1u >= expected && value <= expected + 1u;
}

} // namespace

int main()
{
    using namespace gpu;
    const DeviceInit init = create_device({.timestamp_query_count = 0});
    if (init.error == Error::unsupported) return 77;
    if (!init.device) return 1;
    Device* device = init.device;
    const DeviceCaps& caps = get_device_caps(device);

    if (supports_texture_format(device, Format::rgba8_unorm, TextureUsage::transient_attachment) ||
        supports_texture_format(device, Format::rgba8_unorm, TextureUsage::transient_attachment | TextureUsage::sampled) ||
        supports_texture_format(device, Format::rgba8_unorm, TextureUsage::transient_attachment | TextureUsage::color_attachment | TextureUsage::sampled) ||
        supports_texture_format(device, Format::rgba8_unorm, TextureUsage::transient_attachment | TextureUsage::color_attachment | TextureUsage::storage) ||
        supports_texture_format(device, Format::rgba8_unorm,
                                TextureUsage::transient_attachment | TextureUsage::color_attachment | TextureUsage::transfer_source) ||
        supports_texture_format(device, Format::rgba8_unorm,
                                TextureUsage::transient_attachment | TextureUsage::color_attachment | TextureUsage::transfer_destination))
    {
        fprintf(stderr, "supports_texture_format accepted an invalid transient_attachment usage combination.\n");
        destroy_device(device);
        return 2;
    }

    if (!caps.transient_attachments || !caps.framebuffer_fetch)
    {
        printf("Skipping GPU FBF execution: transient_attachments=%u framebuffer_fetch=%u\n",
               static_cast<uint32>(caps.transient_attachments), static_cast<uint32>(caps.framebuffer_fetch));
        destroy_device(device);
        return 77;
    }

    if (!supports_texture_format(device, Format::rgba8_unorm, TextureUsage::color_attachment | TextureUsage::transient_attachment) ||
        !supports_texture_format(device, Format::d32_float, TextureUsage::depth_stencil_attachment | TextureUsage::transient_attachment))
    {
        fprintf(stderr, "supports_texture_format rejected a valid transient_attachment format.\n");
        destroy_device(device);
        return 3;
    }

    const TextureDesc transient_desc{
        .extent = {.x = width, .y = height, .z = 1},
        .format = Format::rgba8_unorm,
        .usage = TextureUsage::color_attachment | TextureUsage::transient_attachment,
    };
    const SizeAlign transient_req = get_texture_size_align(device, transient_desc);
    if (transient_req.size != 0 || transient_req.align != 1)
    {
        fprintf(stderr, "Expected transient size/align {0, 1}, got {%llu, %llu}.\n",
                static_cast<unsigned long long>(transient_req.size), static_cast<unsigned long long>(transient_req.align));
        destroy_device(device);
        return 4;
    }

    const TextureDesc out_desc{
        .extent = {.x = width, .y = height, .z = 1},
        .format = Format::rgba8_unorm,
        .usage = TextureUsage::color_attachment | TextureUsage::transfer_source,
    };
    const TextureDesc persist_desc{
        .extent = {.x = width, .y = height, .z = 1},
        .format = Format::rgba8_unorm,
        .usage = TextureUsage::color_attachment,
    };
    const SizeAlign out_req = get_texture_size_align(device, out_desc);
    const SizeAlign persist_req = get_texture_size_align(device, persist_desc);
    const uint64 persist_offset = (out_req.size + persist_req.align - 1u) & ~(persist_req.align - 1u);
    const TextureHeap heap = create_texture_heap(device, persist_offset + persist_req.size);
    Texture* out_tex = create_texture(device, out_desc, heap, 0);
    Texture* transient_tex = create_texture(device, transient_desc, {}, 0);
    Texture* persist_tex = create_texture(device, persist_desc, heap, persist_offset);
    RenderView* out_view = create_render_view(out_tex);
    RenderView* transient_view = create_render_view(transient_tex);
    RenderView* persist_view = create_render_view(persist_tex);
    if (!out_tex || !transient_tex || !persist_tex || !out_view || !transient_view || !persist_view)
    {
        fprintf(stderr, "Failed to create transient or persistent textures/render views.\n");
        return 5;
    }

    const Span<byte> vert = read_shader(NOGRAPHICSAPI_TRANSIENT_FBF_VERTEX_SHADER);
    const Span<byte> gbuf_frag = read_shader(NOGRAPHICSAPI_TRANSIENT_FBF_GBUF_SHADER);
    const Span<byte> light_frag = read_shader(NOGRAPHICSAPI_TRANSIENT_FBF_LIGHT_SHADER);
    if (!vert.size || !gbuf_frag.size || !light_frag.size)
    {
        fprintf(stderr, "Failed to load transient_fbf shaders.\n");
        free(vert.data);
        free(gbuf_frag.data);
        free(light_frag.data);
        return 6;
    }

    const ColorTargetDesc gbuf_targets[] = {
        {.format = Format::rgba8_unorm, .write_mask = 0},
        {.format = Format::rgba8_unorm, .write_mask = 0xf},
        {.format = Format::rgba8_unorm, .write_mask = 0xf},
    };
    const ColorTargetDesc light_targets[] = {
        {.format = Format::rgba8_unorm, .write_mask = 0xf},
        {.format = Format::rgba8_unorm, .write_mask = 0},
        {.format = Format::rgba8_unorm, .write_mask = 0},
    };
    PSO* gbuf_pso = create_graphics_pso(device, {
        .vertex = {.code = {vert.data, vert.size}, .entry_point = "vertexMain"},
        .fragment = {.code = {gbuf_frag.data, gbuf_frag.size}, .entry_point = "gbufMain"},
        .color_targets = gbuf_targets,
    });
    PSO* light_pso = create_graphics_pso(device, {
        .vertex = {.code = {vert.data, vert.size}, .entry_point = "vertexMain"},
        .fragment = {.code = {light_frag.data, light_frag.size}, .entry_point = "lightMain"},
        .color_targets = light_targets,
    });
    free(vert.data);
    free(gbuf_frag.data);
    free(light_frag.data);
    if (!gbuf_pso || !light_pso)
    {
        fprintf(stderr, "Failed to create FBF graphics PSOs.\n");
        return 7;
    }

    CommandPool* pool = create_command_pool(device);
    TimelinePoint completion{.semaphore = create_timeline_semaphore(device), .value = 1};
    const GpuHeap readback = create_gpu_heap(device, pixel_bytes, MemoryType::readback);
    CommandBuffer* commands = begin_commands(pool);
    initialize_texture(commands, out_tex);
    initialize_texture(commands, transient_tex);
    initialize_texture(commands, persist_tex);

    const ColorAttachment attachments[] = {
        {.render_view = out_view, .load = LoadOp::clear, .store = StoreOp::store},
        {.render_view = transient_view, .load = LoadOp::clear, .store = StoreOp::discard},
        {.render_view = persist_view, .load = LoadOp::clear, .store = StoreOp::store},
    };
    begin_render_pass(commands, {.colors = attachments});
    bind_pso(commands, gbuf_pso);
    draw(commands, {}, 3);
    barrier(commands, Stage::color_output, Access::color_write, Stage::fragment, Access::input_attachment_read);
    bind_pso(commands, light_pso);
    draw(commands, {}, 3);
    end_render_pass(commands);

    barrier(commands, Stage::color_output, Access::color_write, Stage::transfer, Access::transfer_read);
    copy_texture_to_memory(commands, out_tex, {.gpu = readback.range.gpu, .size = pixel_bytes});
    barrier(commands, Stage::transfer, Access::transfer_write, Stage::host, Access::host_read);
    end_commands(commands);

    submit(device, {.commands = {commands}, .completion = completion});
    wait_timeline(completion);

    bool valid = true;
    const byte* pixels = readback.range.cpu;
    for (uint32 i = 0; i < width * height; ++i)
    {
        const uint8 r = static_cast<uint8>(pixels[i * 4 + 0]);
        const uint8 g = static_cast<uint8>(pixels[i * 4 + 1]);
        const uint8 b = static_cast<uint8>(pixels[i * 4 + 2]);
        const uint8 a = static_cast<uint8>(pixels[i * 4 + 3]);
        if (!channel_near(r, 191u) || !channel_near(g, 191u) || !channel_near(b, 223u) || a != 255u)
        {
            if (valid)
            {
                fprintf(stderr, "Pixel %u mismatch: got (%u, %u, %u, %u), expected (191, 191, 223, 255).\n", i, r, g, b, a);
            }
            valid = false;
        }
    }
    if (valid)
    {
        printf("PASS: transient_fbf pixel=(%u, %u, %u, %u)\n",
               static_cast<uint8>(pixels[0]), static_cast<uint8>(pixels[1]),
               static_cast<uint8>(pixels[2]), static_cast<uint8>(pixels[3]));
    }

    wait_idle(device);
    reset_command_pool(pool);
    destroy_command_pool(pool);
    destroy_timeline_semaphore(completion.semaphore);
    destroy_gpu_heap(readback);
    destroy_pso(light_pso);
    destroy_pso(gbuf_pso);
    destroy_render_view(persist_view);
    destroy_render_view(transient_view);
    destroy_render_view(out_view);
    destroy_texture(persist_tex);
    destroy_texture(transient_tex);
    destroy_texture(out_tex);
    destroy_texture_heap(heap);
    destroy_device(device);
    return valid ? 0 : 8;
}

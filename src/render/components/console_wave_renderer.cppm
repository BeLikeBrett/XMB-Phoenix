/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
 *
 * Rewritten for XMB Phoenix's engine in December 2026 from OpenXMB's
 * firmware_wave_renderer.cppm (https://github.com/phenom64/OpenXMB). The passes
 * and their numbers are OpenXMB's; docs/WAVE.md explains them.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

module;

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../wave/console_wave.hpp"

export module phoenix.render:console_wave_renderer;

import dreamrender;
import glm;
import vma;
import vulkan_hpp;
import :shaders;

namespace render {

using namespace phoenix::wave;

export struct console_wave_input {
    int month = 6;              // 1..12
    int day = 15;
    float hour = 12.0f;         // 0..24
    double seconds = 0.0;       // how long the wave has been moving
    bool sparkles = true;       // Original has them, Classic does not
    bool fine = true;           // the ribbon at twice the resolution
    bool custom_colour = false;
    glm::vec3 colour{0.2f, 0.4f, 0.7f};
};

/* The PS3's background, drawn the way the console draws it: a small sky picture,
 * the ribbon added up as light, tone mapping, a glow, and the sparkles on top. It
 * all happens in pictures of its own, outside the shell's render pass; render()
 * only puts the result on the screen. */
export class console_wave_renderer {
  public:
    console_wave_renderer(vk::Device device, vma::Allocator allocator)
      : device(device), allocator(allocator) {}

    void preload(const std::vector<vk::RenderPass>& renderPasses, vk::SampleCountFlagBits sampleCount,
                 vk::Format targetFormat, vk::PipelineCache cache = {})
    {
        decode_on_output = targetFormat == vk::Format::eB8G8R8A8Srgb || targetFormat == vk::Format::eR8G8B8A8Srgb;
        clamped = make_sampler(vk::SamplerAddressMode::eClampToEdge);
        repeating = make_sampler(vk::SamplerAddressMode::eRepeat);
        for(auto format : {sky_format, light_format, picture_format}) {
            passes[format] = make_pass(format);
        }

        const std::array<vk::DescriptorPoolSize, 2> sizes{
            vk::DescriptorPoolSize(vk::DescriptorType::eCombinedImageSampler, 128),
            vk::DescriptorPoolSize(vk::DescriptorType::eUniformBuffer, 2*max_frames)};
        pool = device.createDescriptorPoolUnique(vk::DescriptorPoolCreateInfo(
            vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, 96, sizes));

        using stage = vk::ShaderStageFlagBits;
        using type = vk::DescriptorType;
        const auto texture_at = [](std::uint32_t b) { return binding{b, type::eCombinedImageSampler, 1, stage::eFragment}; };
        const vk::PipelineColorBlendAttachmentState copy(false, {}, {}, {}, {}, {}, {}, all_channels);
        const vk::PipelineColorBlendAttachmentState add(true,
            vk::BlendFactor::eOne, vk::BlendFactor::eOne, vk::BlendOp::eAdd,
            vk::BlendFactor::eOne, vk::BlendFactor::eOne, vk::BlendOp::eAdd, all_channels);

        const auto cover = shaders::console_fullscreen::vert(device);
        const auto screen = [&](vk::UniqueShaderModule frag, std::uint32_t textures, std::uint32_t push,
                                const vk::PipelineColorBlendAttachmentState& blend, vk::RenderPass pass,
                                vk::SampleCountFlagBits samples, const char* name) {
            std::vector<binding> bindings;
            for(std::uint32_t i = 0; i < textures; ++i) { bindings.push_back(texture_at(i)); }
            return make_pipeline(cover.get(), frag.get(), bindings, push, stage::eFragment, blend, {pass}, samples,
                vk::PrimitiveTopology::eTriangleList, {}, {}, cache, name);
        };
        constexpr auto one = vk::SampleCountFlagBits::e1;
        const auto sky_pass = passes.at(sky_format).get(), light_pass = passes.at(light_format).get(),
                   picture_pass = passes.at(picture_format).get();
        sky_pipe = screen(shaders::console_bg::frag(device), 4, sizeof(sky_push), copy, sky_pass, one, "Wave Sky");
        composite_pipe = screen(shaders::console_composite::frag(device), 2, sizeof(composite_push), copy, picture_pass, one, "Wave Composite");
        glare_pre_pipe = screen(shaders::console_glare_pre::frag(device), 1, sizeof(glm::vec4), copy, sky_pass, one, "Wave Glare Source");
        glare_blur_pipe = screen(shaders::console_glare_blur::frag(device), 1, sizeof(blur_push), copy, sky_pass, one, "Wave Glare Blur");
        glare_sum_pipe = screen(shaders::console_glare_acc::frag(device), 1, sizeof(glm::vec4), add, sky_pass, one, "Wave Glare Sum");
        present_pipe = screen(shaders::console_present::frag(device), 2, sizeof(present_push), copy, picture_pass, one, "Wave Present");

        {
            const auto vert = shaders::console_ribbon::vert(device);
            const auto frag = shaders::console_ribbon::frag(device);
            auto red_only = add;
            red_only.colorWriteMask = vk::ColorComponentFlagBits::eR;
            ribbon_pipe = make_pipeline(vert.get(), frag.get(), {{0, type::eUniformBuffer, 1, stage::eVertex}},
                2*sizeof(glm::vec4), stage::eVertex | stage::eFragment, red_only, {light_pass}, one,
                vk::PrimitiveTopology::eTriangleStrip, {}, {}, cache, "Wave Ribbon");
        }
        {
            const auto vert = shaders::console_particles::vert(device);
            const auto frag = shaders::console_particles::frag(device);
            const vk::VertexInputBindingDescription instance(0, sizeof(ConsoleParticleInstance), vk::VertexInputRate::eInstance);
            const std::vector<vk::VertexInputAttributeDescription> attributes{
                {0, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(ConsoleParticleInstance, pos_alpha)},
                {1, 0, vk::Format::eR32G32B32A32Sfloat, offsetof(ConsoleParticleInstance, rot_quat)}};
            sparkle_pipe = make_pipeline(vert.get(), frag.get(),
                {{1, type::eUniformBuffer, 1, stage::eVertex | stage::eFragment}, texture_at(2)},
                sizeof(glm::vec4), stage::eVertex | stage::eFragment, add, {picture_pass}, one,
                vk::PrimitiveTopology::eTriangleList, {instance}, attributes, cache, "Wave Sparkles");
        }
        {
            const auto frag = shaders::console_out::frag(device);
            out_pipe = make_pipeline(cover.get(), frag.get(), {texture_at(0)}, sizeof(float), stage::eFragment, copy,
                renderPasses, sampleCount, vk::PrimitiveTopology::eTriangleList, {}, {}, cache, "Wave Output");
        }

        const auto order = build_console_ribbon_indices();
        index_count = static_cast<std::uint32_t>(order.size());
        indices = make_buffer(order.size()*sizeof(order[0]), vk::BufferUsageFlagBits::eIndexBuffer);
        write(indices, order.data(), order.size()*sizeof(order[0]));

        for(auto& p : palettes) {
            p = make_picture({kConsolePaletteWidth, kConsolePaletteHeight}, sky_format, 8);
        }
        sheen = make_picture({128, 128}, picture_format, 4);
        const auto pattern = sheen_pattern();
        write(sheen.staging, pattern.data(), pattern.size());

        sky = make_target({64, 32}, sky_format);
        glare_source = make_target({128, 540}, sky_format);
        for(std::size_t i = 0; i < glare_sizes.size(); ++i) {
            glare_small[i] = make_target(glare_sizes[i], sky_format);
            glare_across[i] = make_target(glare_sizes[i], sky_format);
            glare_down[i] = make_target(glare_sizes[i], sky_format);
        }
        glare = make_target(glare_sizes[0], sky_format);

        sky_set = make_set(sky_pipe, {palettes[0].view(), palettes[1].view(), palettes[2].view(), palettes[3].view()});
        for(std::size_t i = 0; i < glare_sizes.size(); ++i) {
            small_sets[i] = make_set(glare_blur_pipe, {i == 0 ? glare_source.view() : glare_small[i - 1].view()});
            across_sets[i] = make_set(glare_blur_pipe, {glare_small[i].view()});
            down_sets[i] = make_set(glare_blur_pipe, {glare_across[i].view()});
            sum_sets[i] = make_set(glare_sum_pipe, {glare_down[i].view()});
        }
    }

    /* The window's size changed, or it has gone (imageCount 0). */
    void prepare(std::size_t imageCount, vk::Extent2D size) {
        image_count = imageCount;
        frames.clear();
        composite_set.reset();
        glare_pre_set.reset();
        present_set.reset();
        out_set.reset();
        light = {};
        composite = {};
        picture = {};
        extent = size;
        if(imageCount == 0 || size.width == 0 || size.height == 0) {
            return;
        }
        const std::uint32_t scale = fine ? 2 : 1;
        light = make_target({size.width*scale, size.height*scale}, light_format);
        composite = make_target(size, picture_format);
        picture = make_target(size, picture_format);
        composite_set = make_set(composite_pipe, {light.view(), sky.view()});
        glare_pre_set = make_set(glare_pre_pipe, {composite.view()});
        present_set = make_set(present_pipe, {composite.view(), glare.view()});
        out_set = make_set(out_pipe, {picture.view()});

        frames.resize(std::min(imageCount, max_frames));
        for(auto& f : frames) {
            f.grid = make_buffer(sizeof(control_grid), vk::BufferUsageFlagBits::eUniformBuffer);
            f.sparkle_state = make_buffer(sizeof(sparkle_block), vk::BufferUsageFlagBits::eUniformBuffer);
            f.sparkles = make_buffer(sizeof(ConsoleParticleInstance)*kConsoleMaxParticles, vk::BufferUsageFlagBits::eVertexBuffer);
            f.grid_set = allocate(ribbon_pipe);
            f.sparkle_set = allocate(sparkle_pipe);
            const vk::DescriptorBufferInfo grid(f.grid.buffer.get(), 0, vk::WholeSize);
            const vk::DescriptorBufferInfo state(f.sparkle_state.buffer.get(), 0, vk::WholeSize);
            const vk::DescriptorImageInfo pattern(repeating.get(), sheen.view(), vk::ImageLayout::eShaderReadOnlyOptimal);
            device.updateDescriptorSets(std::array{
                vk::WriteDescriptorSet(f.grid_set.get(), 0, 0, vk::DescriptorType::eUniformBuffer, {}, grid),
                vk::WriteDescriptorSet(f.sparkle_set.get(), 1, 0, vk::DescriptorType::eUniformBuffer, {}, state),
                vk::WriteDescriptorSet(f.sparkle_set.get(), 2, 0, vk::DescriptorType::eCombinedImageSampler, pattern)}, {});
        }
    }

    /* The ribbon always has the screen's own resolution. Fine draws it at twice
     * that, so each pixel of its thin folds is an average of four. */
    void set_fine(bool on) {
        if(on == fine) {
            return;
        }
        fine = on;
        if(image_count > 0) {
            device.waitIdle();
            prepare(image_count, extent);
        }
    }

    /* Draws the whole picture. Call it outside any render pass. */
    void prerender(vk::CommandBuffer cmd, int frame, const console_wave_input& in) {
        if(frame < 0 || static_cast<std::size_t>(frame) >= frames.size()) {
            return;
        }
        auto& f = frames[static_cast<std::size_t>(frame)];
        const auto scene = resolve_console_scene(in.hour);
        const auto day = resolve_console_background_uniforms(in.month - 1, in.day, in.hour, scene);
        update_palettes(cmd, day.month_curr, day.month_next);

        const float aspect = static_cast<float>(extent.width)/static_cast<float>(extent.height);
        wave.update(in.seconds, scene, aspect, in.sparkles, false);
        write(f.grid, wave.control_grid().data(), sizeof(control_grid));

        // The sky: this month's and next month's colours, and the hour's light.
        begin(cmd, sky);
        bind(cmd, sky_pipe, sky_set.get());
        push(cmd, sky_pipe, sky_push{
            {day.day_time, day.night_time, day.month_time, day.night_brightness},
            {day.night_day_blend, day.alpha, in.custom_colour ? 1.0f : 0.0f, scene.colour_shader > 0 ? 1.0f : 0.0f},
            glm::vec4(in.colour, 0.0f)});
        cmd.draw(3, 1, 0, 0);
        cmd.endRenderPass();

        // The ribbon: every fold adds its light.
        begin(cmd, light);
        bind(cmd, ribbon_pipe, f.grid_set.get());
        push(cmd, ribbon_pipe, std::array{
            glm::vec4(scene.mipmap_bias, scene.brightness, scene.fresnel, scene.thinness),
            glm::vec4(scene.spacing, 1.0f, scene.falloff, 0.0f)});
        cmd.bindIndexBuffer(indices.buffer.get(), 0, vk::IndexType::eUint32);
        cmd.drawIndexed(index_count, 1, 0, 0, 0);
        cmd.endRenderPass();

        // Both together, tone mapped.
        const float white = 1.0f/std::max(scene.white_level*scene.white_level, 1e-4f);
        const auto rgb = [](const std::array<float, 3>& c) { return glm::vec4(c[0], c[1], c[2], 1.0f); };
        begin(cmd, composite);
        bind(cmd, composite_pipe, composite_set.get());
        push(cmd, composite_pipe, composite_push{
            rgb(scene.bg_colour1), rgb(scene.bg_colour2), rgb(scene.ribbon_colour3), rgb(scene.ribbon_colour4),
            {scene.exposure, white, scene.glare_thresh, 1.0f},
            {extent.width, extent.height, 1.0f/static_cast<float>(extent.width), 1.0f/static_cast<float>(extent.height)}});
        cmd.draw(3, 1, 0, 0);
        cmd.endRenderPass();

        draw_glare(cmd, scene, white);

        // The glow over the picture, then the sparkles over both.
        begin(cmd, picture);
        bind(cmd, present_pipe, present_set.get());
        push(cmd, present_pipe, present_push{{1.0f, 0.0f, 1.0f, 1.0f}, glm::vec4(0.0f), {0.82f, 0.95f, 1.35f, 1.85f}});
        cmd.draw(3, 1, 0, 0);
        const std::uint32_t count = std::min(wave.active_particle_count(), kConsoleMaxParticles);
        const float strength = std::clamp(scene.particle_global_alpha, 0.0f, 1.0f);
        if(in.sparkles && count > 0 && strength > 0.001f) {
            write(f.sparkles, wave.particles().data(), sizeof(ConsoleParticleInstance)*count);
            write(f.sparkle_state, sparkle_state(scene.particles, aspect));
            bind(cmd, sparkle_pipe, f.sparkle_set.get());
            cmd.bindVertexBuffers(0, f.sparkles.buffer.get(), vk::DeviceSize{0});
            for(const float glint : {0.0f, 1.0f}) {     // the discs, then their glints
                push(cmd, sparkle_pipe, glm::vec4(glint, strength, 0.0f, 0.0f));
                cmd.draw(6, count, 0, 0);
            }
        }
        cmd.endRenderPass();
        drawn = true;
    }

    void render(vk::CommandBuffer cmd, vk::RenderPass pass) const {
        const auto pipeline = out_pipe.pipelines.find(pass);
        if(!drawn || !out_set || pipeline == out_pipe.pipelines.end()) {
            return;
        }
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline->second.get());
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, out_pipe.layout.get(), 0, out_set.get(), {});
        push(cmd, out_pipe, decode_on_output ? 1.0f : 0.0f);
        cmd.draw(3, 1, 0, 0);
    }

    /* Lets the wave run on before the first picture. A fresh one always starts
     * with the same folds; tests compare folds that have had time to change. */
    void run_ahead(const console_wave_input& in, double seconds) {
        const auto scene = resolve_console_scene(in.hour);
        for(double t = 0.0; t < seconds; t += 0.25) {
            wave.update(t, scene, 16.0f/9.0f, in.sparkles, false);
        }
    }

    /* Moving through the menu stirs the sparkles, as it does on the console. */
    void stir(float x, float y) { wave.inject_ui_wind(x, y); }

  private:
    using binding = vk::DescriptorSetLayoutBinding;
    using control_grid = std::array<std::array<float, 4>, kConsoleControlGridSize*kConsoleControlGridSize>;

    static constexpr std::size_t max_frames = 8;
    static constexpr vk::Format sky_format = vk::Format::eR16G16B16A16Sfloat;
    static constexpr vk::Format light_format = vk::Format::eR16Sfloat;
    static constexpr vk::Format picture_format = vk::Format::eR8G8B8A8Unorm;
    static constexpr vk::ColorComponentFlags all_channels = vk::ColorComponentFlagBits::eR |
        vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
    static constexpr std::array<vk::Extent2D, 6> glare_sizes{{{128, 64}, {64, 32}, {32, 16}, {16, 8}, {8, 4}, {4, 2}}};

    struct buffer {
        vma::UniqueBuffer buffer;
        vma::UniqueAllocation allocation;
    };
    struct target {
        std::unique_ptr<dreamrender::texture> texture;
        vk::UniqueFramebuffer framebuffer;
        vk::Extent2D size;
        vk::RenderPass pass;
        [[nodiscard]] vk::ImageView view() const { return texture->imageView.get(); }
    };
    struct still {          // a picture filled in from memory
        std::unique_ptr<dreamrender::texture> texture;
        buffer staging;
        vk::Extent2D size;
        bool stale = true;
        [[nodiscard]] vk::ImageView view() const { return texture->imageView.get(); }
    };
    struct pipe {
        vk::UniqueDescriptorSetLayout set_layout;
        vk::UniquePipelineLayout layout;
        dreamrender::UniquePipelineMap pipelines;
        vk::ShaderStageFlags push_stages;
    };
    struct frame_data {
        buffer grid, sparkle_state, sparkles;
        vk::UniqueDescriptorSet grid_set, sparkle_set;
    };

    struct sky_push { glm::vec4 times, blends, colour; };
    struct composite_push { glm::vec4 sky_top, sky_bottom, ribbon_left, ribbon_right, hdr, resolution; };
    struct blur_push { glm::vec4 step; std::array<glm::vec4, 6> weights; };
    struct present_push { glm::vec4 params, corner, corner_shape; };
    struct sparkle_block {
        std::array<float, 16> modelview{}, mvp{}, light{};
        glm::vec4 facing{0.0f, 0.0f, 0.0f, 1.0f};
        glm::vec4 size{}, focus{}, focus_curves{}, near_control{}, transparency{}, darkness{}, glare{};
        glm::vec4 bounds_min{-10.5f, -3.8f, -12.0f, 0.0f}, bounds_max{10.5f, 3.8f, -2.0f, 0.0f};
        glm::vec4 colour_gamma{1.0f, 0.96f, 0.91f, 0.72f};
        glm::vec4 pass{};
    };

    static sparkle_block sparkle_state(const ConsoleParticleParams& p, float aspect) {
        sparkle_block b;
        std::array<float, 16> projection{};
        build_console_camera_matrices(aspect, b.modelview, projection, b.mvp);
        b.light = {0.0f, 0.0f, 2.0f, p.lambert_coeff,
                   4.16f, 2.63f, -7.6f, p.specular_coeff,
                   1.0f, 0.0f, 0.0f, p.exposure,
                   0.0f, p.specular_power, 0.0f, p.color_control};
        b.size = {p.size_middle, p.size_near, p.size_far, 0.0f};
        b.focus = {p.near_focus - p.near_focus_dist, p.near_focus, p.far_focus, p.far_focus + p.far_focus_dist};
        b.focus_curves = {p.near_focus_pow, p.far_focus_pow, glm::radians(71.846f), 0.0f};
        b.near_control = {p.size_align, p.near_fuzziness, p.near_align, 0.0f};
        b.transparency = {p.fresnel, 1.0f, 0.0f, 0.0f};
        b.darkness = {p.near_darkness, p.far_darkness, 0.0f, 0.0f};
        b.glare = {p.glare, p.glare_scale, p.glare_p1, p.glare_p2};
        b.pass.x = p.iridescent_exp;
        return b;
    }

    void draw_glare(vk::CommandBuffer cmd, const ConsoleSceneParams& scene, float white) {
        begin(cmd, glare_source);
        bind(cmd, glare_pre_pipe, glare_pre_set.get());
        push(cmd, glare_pre_pipe, glm::vec4(scene.exposure, white, 0.0f, 0.25f/128.0f));
        cmd.draw(3, 1, 0, 0);
        cmd.endRenderPass();

        const auto r = compute_console_gaussian_weights(scene.gaussian_rad[0]);
        const auto g = compute_console_gaussian_weights(scene.gaussian_rad[1]);
        const auto b = compute_console_gaussian_weights(scene.gaussian_rad[2]);
        blur_push p{};
        for(int c = 0; const auto* w : {&r, &g, &b}) {
            p.weights[c++] = {(*w)[0], (*w)[1], (*w)[2], (*w)[3]};
            p.weights[c++] = {(*w)[4], (*w)[5], (*w)[6], (*w)[7]};
        }
        const auto step = [&](target& to, vk::DescriptorSet from, glm::vec4 how) {
            begin(cmd, to);
            bind(cmd, glare_blur_pipe, from);
            p.step = how;
            push(cmd, glare_blur_pipe, p);
            cmd.draw(3, 1, 0, 0);
            cmd.endRenderPass();
        };
        for(std::size_t i = 0; i < glare_sizes.size(); ++i) {
            /* 540 rows into 64 the first time: averaged, or the glow blinks as
             * a thin fold crosses. */
            step(glare_small[i], small_sets[i].get(), i == 0
                ? glm::vec4(0.0f, 1.0f/(8.0f*64.0f), 0.0f, -1.0f) : glm::vec4(0.0f));
        }
        for(std::size_t i = 0; i < glare_sizes.size(); ++i) {
            step(glare_across[i], across_sets[i].get(), {1.0f/static_cast<float>(glare_sizes[i].width), 0.0f, 0.0f, 1.0f});
            step(glare_down[i], down_sets[i].get(), {0.0f, 1.0f/static_cast<float>(glare_sizes[i].height), 0.0f, 1.0f});
        }
        const auto weights = compute_console_glare_weights(scene.glare_level, scene.glare_sum_pow);
        begin(cmd, glare);
        for(std::size_t i = 0; i < glare_sizes.size(); ++i) {
            bind(cmd, glare_sum_pipe, sum_sets[i].get());
            push(cmd, glare_sum_pipe, glm::vec4(weights[i], 0.0f, 0.0f, 0.0f));
            cmd.draw(3, 1, 0, 0);
        }
        cmd.endRenderPass();
    }

    void update_palettes(vk::CommandBuffer cmd, int month, int next) {
        if(std::pair{month, next} != palette_months) {
            /* These change once a month, so waiting for the frames still using
             * them costs nothing. */
            if(palette_months.first >= 0) { device.waitIdle(); }
            palette_months = {month, next};
            std::array<float, kConsolePaletteWidth*kConsolePaletteHeight*4> colours{};
            std::array<std::uint16_t, colours.size()> halves{};
            const std::array<std::pair<int, bool>, 4> which{{{month, false}, {next, false}, {month, true}, {next, true}}};
            for(std::size_t i = 0; i < which.size(); ++i) {
                evaluate_console_palette_64x32(which[i].first, which[i].second, colours);
                std::ranges::transform(colours, halves.begin(), [](float v) { return std::bit_cast<std::uint16_t>(static_cast<_Float16>(v)); });
                write(palettes[i].staging, halves.data(), sizeof(halves));
                palettes[i].stale = true;
            }
        }
        for(auto& p : palettes) { upload(cmd, p); }
        upload(cmd, sheen);
    }

    /* The soft pastel marbling the sparkles catch the light with. */
    static std::vector<std::uint8_t> sheen_pattern() {
        constexpr int size = 128;
        constexpr float tau = 6.28318530718f;
        std::vector<std::uint8_t> out;
        out.reserve(size*size*4);
        const auto byte = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 1.0f)*255.0f + 0.5f); };
        for(int y = 0; y < size; ++y) {
            for(int x = 0; x < size; ++x) {
                const float u = static_cast<float>(x)/size, v = static_cast<float>(y)/size;
                const float p = u + 0.22f*std::sin(tau*(u*2 + v) + 0.4f) + 0.11f*std::cos(tau*(u*3 - v*2) + 1.7f);
                const float q = v + 0.22f*std::cos(tau*(u - v*2) + 2.1f) + 0.11f*std::sin(tau*(u*2 + v*3) + 0.9f);
                out.push_back(byte(0.67f + 0.28f*std::sin(tau*(p + q) + 0.3f) + 0.10f*std::cos(tau*(p*2 - q))));
                out.push_back(byte(0.54f + 0.22f*std::sin(tau*(p - q) + 2.2f) + 0.09f*std::sin(tau*(p*2 + q*2))));
                out.push_back(byte(0.67f + 0.25f*std::cos(tau*(p + q*2) + 4.1f) + 0.10f*std::sin(tau*(p - q*2))));
                out.push_back(255);
            }
        }
        return out;
    }

    // ---- Vulkan, kept short

    vk::UniqueSampler make_sampler(vk::SamplerAddressMode mode) {
        return device.createSamplerUnique(vk::SamplerCreateInfo({}, vk::Filter::eLinear, vk::Filter::eLinear,
            vk::SamplerMipmapMode::eNearest, mode, mode, mode));
    }

    vk::UniqueRenderPass make_pass(vk::Format format) {
        const vk::AttachmentDescription attachment({}, format, vk::SampleCountFlagBits::e1,
            vk::AttachmentLoadOp::eClear, vk::AttachmentStoreOp::eStore,
            vk::AttachmentLoadOp::eDontCare, vk::AttachmentStoreOp::eDontCare,
            vk::ImageLayout::eUndefined, vk::ImageLayout::eShaderReadOnlyOptimal);
        const vk::AttachmentReference colour(0, vk::ImageLayout::eColorAttachmentOptimal);
        const vk::SubpassDescription subpass({}, vk::PipelineBindPoint::eGraphics, {}, colour);
        /* The pictures are shared by every frame in flight, so a new one waits
         * for the last reader of the old one. */
        const std::array<vk::SubpassDependency, 2> order{
            vk::SubpassDependency(vk::SubpassExternal, 0,
                vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eColorAttachmentOutput,
                vk::PipelineStageFlagBits::eFragmentShader | vk::PipelineStageFlagBits::eColorAttachmentOutput,
                vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eColorAttachmentWrite,
                vk::AccessFlagBits::eShaderRead | vk::AccessFlagBits::eColorAttachmentRead | vk::AccessFlagBits::eColorAttachmentWrite),
            vk::SubpassDependency(0, vk::SubpassExternal,
                vk::PipelineStageFlagBits::eColorAttachmentOutput, vk::PipelineStageFlagBits::eFragmentShader,
                vk::AccessFlagBits::eColorAttachmentWrite, vk::AccessFlagBits::eShaderRead)};
        return device.createRenderPassUnique(vk::RenderPassCreateInfo({}, attachment, subpass, order));
    }

    pipe make_pipeline(vk::ShaderModule vert, vk::ShaderModule frag, const std::vector<binding>& bindings,
                       std::uint32_t push_size, vk::ShaderStageFlags push_stages,
                       const vk::PipelineColorBlendAttachmentState& blend, const std::vector<vk::RenderPass>& into,
                       vk::SampleCountFlagBits samples, vk::PrimitiveTopology topology,
                       const std::vector<vk::VertexInputBindingDescription>& inputs,
                       const std::vector<vk::VertexInputAttributeDescription>& attributes,
                       vk::PipelineCache cache, const std::string& name)
    {
        pipe p;
        p.push_stages = push_stages;
        p.set_layout = device.createDescriptorSetLayoutUnique(vk::DescriptorSetLayoutCreateInfo({}, bindings));
        const vk::PushConstantRange range(push_stages, 0, push_size);
        p.layout = device.createPipelineLayoutUnique(vk::PipelineLayoutCreateInfo({}, p.set_layout.get(), range));
        const std::array<vk::PipelineShaderStageCreateInfo, 2> stages{
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vert, "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, frag, "main")};
        const vk::PipelineVertexInputStateCreateInfo vertex_input({}, inputs, attributes);
        const vk::PipelineInputAssemblyStateCreateInfo assembly({}, topology, topology == vk::PrimitiveTopology::eTriangleStrip);
        const vk::PipelineViewportStateCreateInfo viewport({}, 1, nullptr, 1, nullptr);
        const vk::PipelineRasterizationStateCreateInfo raster({}, false, false, vk::PolygonMode::eFill,
            vk::CullModeFlagBits::eNone, vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
        const vk::PipelineMultisampleStateCreateInfo multisample({}, samples);
        const vk::PipelineDepthStencilStateCreateInfo depth({}, false, false);
        const vk::PipelineColorBlendStateCreateInfo blending({}, false, vk::LogicOp::eClear, blend);
        const std::array dynamic_states{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
        const vk::PipelineDynamicStateCreateInfo dynamic({}, dynamic_states);
        const vk::GraphicsPipelineCreateInfo info({}, stages, &vertex_input, &assembly, nullptr, &viewport, &raster,
            &multisample, &depth, &blending, &dynamic, p.layout.get(), {});
        p.pipelines = dreamrender::createPipelines(device, cache, info, into, name);
        return p;
    }

    target make_target(vk::Extent2D size, vk::Format format) {
        target t;
        t.size = size;
        t.pass = passes.at(format).get();
        t.texture = std::make_unique<dreamrender::texture>(device, allocator, size,
            vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eSampled, format,
            vk::SampleCountFlagBits::e1, false);
        t.framebuffer = device.createFramebufferUnique(vk::FramebufferCreateInfo({}, t.pass, t.texture->imageView.get(),
            size.width, size.height, 1));
        return t;
    }

    buffer make_buffer(std::size_t bytes, vk::BufferUsageFlags usage) {
        buffer b;
        std::tie(b.buffer, b.allocation) = allocator.createBufferUnique(vk::BufferCreateInfo({}, bytes, usage),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
        return b;
    }
    void write(const buffer& b, const void* data, std::size_t bytes) {
        allocator.copyMemoryToAllocation(data, b.allocation.get(), 0, bytes);
    }
    void write(const buffer& b, const sparkle_block& data) { write(b, &data, sizeof(data)); }

    still make_picture(vk::Extent2D size, vk::Format format, std::size_t bytes_per_pixel) {
        still s;
        s.size = size;
        s.texture = std::make_unique<dreamrender::texture>(device, allocator, size,
            vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst, format);
        s.staging = make_buffer(size.width*size.height*bytes_per_pixel, vk::BufferUsageFlagBits::eTransferSrc);
        return s;
    }
    static void upload(vk::CommandBuffer cmd, still& s) {
        if(!s.stale) {
            return;
        }
        s.stale = false;
        const vk::ImageSubresourceRange whole(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTopOfPipe, vk::PipelineStageFlagBits::eTransfer, {}, {}, {},
            vk::ImageMemoryBarrier({}, vk::AccessFlagBits::eTransferWrite,
                vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, s.texture->image, whole));
        cmd.copyBufferToImage(s.staging.buffer.get(), s.texture->image, vk::ImageLayout::eTransferDstOptimal,
            vk::BufferImageCopy(0, 0, 0, vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                {0, 0, 0}, vk::Extent3D(s.size, 1)));
        cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {},
            vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, s.texture->image, whole));
    }

    vk::UniqueDescriptorSet allocate(const pipe& p) {
        return std::move(device.allocateDescriptorSetsUnique(
            vk::DescriptorSetAllocateInfo(pool.get(), p.set_layout.get())).front());
    }
    vk::UniqueDescriptorSet make_set(const pipe& p, const std::vector<vk::ImageView>& views) {
        auto set = allocate(p);
        std::vector<vk::DescriptorImageInfo> images;
        images.reserve(views.size());
        for(auto view : views) {
            images.emplace_back(clamped.get(), view, vk::ImageLayout::eShaderReadOnlyOptimal);
        }
        std::vector<vk::WriteDescriptorSet> writes;
        for(std::uint32_t i = 0; i < images.size(); ++i) {
            writes.emplace_back(set.get(), i, 0, 1, vk::DescriptorType::eCombinedImageSampler, &images[i]);
        }
        device.updateDescriptorSets(writes, {});
        return set;
    }

    static void begin(vk::CommandBuffer cmd, const target& t) {
        const vk::ClearValue black(vk::ClearColorValue(std::array{0.0f, 0.0f, 0.0f, 0.0f}));
        cmd.beginRenderPass(vk::RenderPassBeginInfo(t.pass, t.framebuffer.get(), vk::Rect2D({0, 0}, t.size), black),
            vk::SubpassContents::eInline);
        cmd.setViewport(0, vk::Viewport(0.0f, 0.0f, static_cast<float>(t.size.width), static_cast<float>(t.size.height), 0.0f, 1.0f));
        cmd.setScissor(0, vk::Rect2D({0, 0}, t.size));
    }
    static void bind(vk::CommandBuffer cmd, const pipe& p, vk::DescriptorSet set) {
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, p.pipelines.begin()->second.get());
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, p.layout.get(), 0, set, {});
    }
    template<typename T>
    static void push(vk::CommandBuffer cmd, const pipe& p, const T& values) {
        cmd.pushConstants(p.layout.get(), p.push_stages, 0, sizeof(T), &values);
    }

    vk::Device device;
    vma::Allocator allocator;
    vk::Extent2D extent;
    bool decode_on_output = true;
    bool drawn = false;
    bool fine = false;
    std::size_t image_count = 0;

    vk::UniqueSampler clamped, repeating;
    std::map<vk::Format, vk::UniqueRenderPass> passes;
    vk::UniqueDescriptorPool pool;
    pipe sky_pipe, ribbon_pipe, composite_pipe, glare_pre_pipe, glare_blur_pipe, glare_sum_pipe, present_pipe,
         sparkle_pipe, out_pipe;

    buffer indices;
    std::uint32_t index_count = 0;
    std::array<still, 4> palettes;      // this month and the next by day, then by night
    std::pair<int, int> palette_months{-1, -1};
    still sheen;

    target sky, light, composite, picture, glare_source, glare;
    std::array<target, glare_sizes.size()> glare_small, glare_across, glare_down;
    vk::UniqueDescriptorSet sky_set, composite_set, glare_pre_set, present_set, out_set;
    std::array<vk::UniqueDescriptorSet, glare_sizes.size()> small_sets, across_sets, down_sets, sum_sets;
    std::vector<frame_data> frames;

    ConsoleWaveSimulation wave;
};

}

/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Draws the PS3 background: a per-month two-stop gradient, then the spline wave
 * as a displaced translucent mesh. Ported from linkev/PlayStation-3-XMB (MIT,
 * Copyright (c) 2025 Mart). See docs/RESEARCH.md §8.6.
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
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

export module openxmb.render:spline_renderer;

import dreamrender;
import :shaders;
import :ps3_spline;

import glm;
import spdlog;
import vma;
import vulkan_hpp;

namespace render {

/* Mesh resolution. The reference uses 100; the cost is CPU-side spline
 * sampling, which is linear in vertex count. */
constexpr int grid_res = 100;

/* Sparkle count, size and opacity as the reference ships them. */
constexpr int particle_count = 2000;
constexpr float particle_opacity = 0.75f;
constexpr float particle_size_base = 2.6f;
constexpr float particle_size_var = 1.5f;

export class spline_renderer {
  public:
    spline_renderer(vk::Device device, vma::Allocator allocator, vk::Extent2D frameSize)
      : device(device), allocator(allocator), frameSize(frameSize) {}

    void preload(const std::vector<vk::RenderPass>& renderPasses,
                 vk::SampleCountFlagBits sampleCount,
                 vk::PipelineCache pipelineCache = {})
    {
        build_mesh();

        // ---- background gradient pipeline (fullscreen triangle, no inputs)
        {
            vk::PushConstantRange range(vk::ShaderStageFlagBits::eFragment, 0, sizeof(BgPush));
            bgLayout = device.createPipelineLayoutUnique(vk::PipelineLayoutCreateInfo({}, {}, range));

            auto vert = shaders::original_bg::vert(device);   // shared fullscreen triangle
            auto frag = shaders::spline_bg::frag(device);
            std::array<vk::PipelineShaderStageCreateInfo,2> stages{
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vert.get(), "main"),
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, frag.get(), "main")
            };

            vk::PipelineVertexInputStateCreateInfo vertex_input({},{},{});
            vk::PipelineInputAssemblyStateCreateInfo input_assembly({}, vk::PrimitiveTopology::eTriangleList);
            vk::Viewport v{}; vk::Rect2D s{};
            vk::PipelineViewportStateCreateInfo viewport({}, v, s);
            vk::PipelineRasterizationStateCreateInfo rasterization({}, false, false,
                vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
                vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
            vk::PipelineMultisampleStateCreateInfo multisample({}, sampleCount);
            vk::PipelineDepthStencilStateCreateInfo depthStencil({}, false, false);
            vk::PipelineColorBlendAttachmentState attachment(false);
            attachment.colorWriteMask = vk::ColorComponentFlagBits::eR|vk::ColorComponentFlagBits::eG|
                                        vk::ColorComponentFlagBits::eB|vk::ColorComponentFlagBits::eA;
            vk::PipelineColorBlendStateCreateInfo colorBlend({}, false, vk::LogicOp::eClear, attachment);
            std::array<vk::DynamicState,2> dyn{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic({}, dyn);

            vk::GraphicsPipelineCreateInfo info({}, stages, &vertex_input, &input_assembly, {},
                &viewport, &rasterization, &multisample, &depthStencil, &colorBlend, &dynamic,
                bgLayout.get(), {});
            bgPipelines = dreamrender::createPipelines(device, pipelineCache, info, renderPasses,
                "PS3 Spline Background Pipeline");
        }

        // ---- wave mesh pipeline
        {
            vk::PushConstantRange range(vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                0, sizeof(WavePush));
            waveLayout = device.createPipelineLayoutUnique(vk::PipelineLayoutCreateInfo({}, {}, range));

            auto vert = shaders::spline_wave::vert(device);
            auto frag = shaders::spline_wave::frag(device);
            std::array<vk::PipelineShaderStageCreateInfo,2> stages{
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vert.get(), "main"),
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, frag.get(), "main")
            };

            /* Two streams: static grid positions, and the per-frame displacement
             * the CPU spline pass writes. */
            std::array<vk::VertexInputBindingDescription,2> bindings{
                vk::VertexInputBindingDescription(0, sizeof(glm::vec2), vk::VertexInputRate::eVertex),
                vk::VertexInputBindingDescription(1, sizeof(glm::vec2), vk::VertexInputRate::eVertex)
            };
            std::array<vk::VertexInputAttributeDescription,2> attribs{
                vk::VertexInputAttributeDescription(0, 0, vk::Format::eR32G32Sfloat, 0),
                vk::VertexInputAttributeDescription(1, 1, vk::Format::eR32G32Sfloat, 0)
            };
            vk::PipelineVertexInputStateCreateInfo vertex_input({}, bindings, attribs);
            vk::PipelineInputAssemblyStateCreateInfo input_assembly({}, vk::PrimitiveTopology::eTriangleList);
            vk::Viewport v{}; vk::Rect2D s{};
            vk::PipelineViewportStateCreateInfo viewport({}, v, s);
            vk::PipelineRasterizationStateCreateInfo rasterization({}, false, false,
                vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
                vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
            vk::PipelineMultisampleStateCreateInfo multisample({}, sampleCount);
            vk::PipelineDepthStencilStateCreateInfo depthStencil({}, false, false);

            /* Straight alpha over the gradient, as the reference does. The
             * ribbons overlap and accumulate, which is where the soft banding
             * comes from. */
            vk::PipelineColorBlendAttachmentState attachment(true,
                vk::BlendFactor::eSrcAlpha, vk::BlendFactor::eOneMinusSrcAlpha, vk::BlendOp::eAdd,
                vk::BlendFactor::eZero, vk::BlendFactor::eOne, vk::BlendOp::eAdd);
            attachment.colorWriteMask = vk::ColorComponentFlagBits::eR|vk::ColorComponentFlagBits::eG|
                                        vk::ColorComponentFlagBits::eB|vk::ColorComponentFlagBits::eA;
            vk::PipelineColorBlendStateCreateInfo colorBlend({}, false, vk::LogicOp::eClear, attachment);
            std::array<vk::DynamicState,2> dyn{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic({}, dyn);

            vk::GraphicsPipelineCreateInfo info({}, stages, &vertex_input, &input_assembly, {},
                &viewport, &rasterization, &multisample, &depthStencil, &colorBlend, &dynamic,
                waveLayout.get(), {});
            wavePipelines = dreamrender::createPipelines(device, pipelineCache, info, renderPasses,
                "PS3 Spline Wave Pipeline");
        }

        // ---- sparkle particles
        {
            vk::PushConstantRange range(vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                0, sizeof(ParticlePush));
            particleLayout = device.createPipelineLayoutUnique(vk::PipelineLayoutCreateInfo({}, {}, range));

            auto vert = shaders::spline_particles::vert(device);
            auto frag = shaders::spline_particles::frag(device);
            std::array<vk::PipelineShaderStageCreateInfo,2> stages{
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vert.get(), "main"),
                vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, frag.get(), "main")
            };

            vk::VertexInputBindingDescription binding(0, sizeof(glm::vec3), vk::VertexInputRate::eVertex);
            vk::VertexInputAttributeDescription attrib(0, 0, vk::Format::eR32G32B32Sfloat, 0);
            vk::PipelineVertexInputStateCreateInfo vertex_input({}, binding, attrib);
            vk::PipelineInputAssemblyStateCreateInfo input_assembly({}, vk::PrimitiveTopology::ePointList);
            vk::Viewport v{}; vk::Rect2D s{};
            vk::PipelineViewportStateCreateInfo viewport({}, v, s);
            vk::PipelineRasterizationStateCreateInfo rasterization({}, false, false,
                vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
                vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
            vk::PipelineMultisampleStateCreateInfo multisample({}, sampleCount);
            vk::PipelineDepthStencilStateCreateInfo depthStencil({}, false, false);

            /* Additive, so sparkles only ever brighten what is behind them. */
            vk::PipelineColorBlendAttachmentState attachment(true,
                vk::BlendFactor::eOne, vk::BlendFactor::eOne, vk::BlendOp::eAdd,
                vk::BlendFactor::eZero, vk::BlendFactor::eOne, vk::BlendOp::eAdd);
            attachment.colorWriteMask = vk::ColorComponentFlagBits::eR|vk::ColorComponentFlagBits::eG|
                                        vk::ColorComponentFlagBits::eB|vk::ColorComponentFlagBits::eA;
            vk::PipelineColorBlendStateCreateInfo colorBlend({}, false, vk::LogicOp::eClear, attachment);
            std::array<vk::DynamicState,2> dyn{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
            vk::PipelineDynamicStateCreateInfo dynamic({}, dyn);

            vk::GraphicsPipelineCreateInfo info({}, stages, &vertex_input, &input_assembly, {},
                &viewport, &rasterization, &multisample, &depthStencil, &colorBlend, &dynamic,
                particleLayout.get(), {});
            particlePipelines = dreamrender::createPipelines(device, pipelineCache, info, renderPasses,
                "PS3 Spline Particle Pipeline");
        }
    }

    void prepare(int /*imageCount*/) {}

    /* month is 1-12; night selects the console's after-dark variant. */
    void render(vk::CommandBuffer cmd, vk::RenderPass renderPass,
                int month, bool night, float brightness, float time,
                ps3::gradient_style style = ps3::gradient_style::monthly)
    {
        auto bgIt = bgPipelines.find(renderPass);
        auto waveIt = wavePipelines.find(renderPass);
        if(bgIt == bgPipelines.end() || waveIt == wavePipelines.end()) return;

        vk::Viewport viewport(0.0f, 0.0f, static_cast<float>(frameSize.width),
            static_cast<float>(frameSize.height), 0.0f, 1.0f);
        vk::Rect2D scissor({0,0}, frameSize);
        cmd.setViewport(0, viewport);
        cmd.setScissor(0, scissor);

        // ---- gradient
        {
            const auto g = ps3::gradient_for(month, night, style);
            const float rad = glm::radians(g.angle_deg);
            const glm::vec2 dir(std::cos(rad), std::sin(rad));

            /* The gradient runs over the unit square, so normalise by the
             * projection of its corners onto the direction. */
            const std::array<float,4> corners{
                0.0f, dir.x, dir.y, dir.x + dir.y
            };
            const float tMin = *std::min_element(corners.begin(), corners.end());
            const float tMax = *std::max_element(corners.begin(), corners.end());

            /* Applying the fit to the endpoints is equivalent to applying it
             * per pixel, because the shader only mixes linearly between them. */
            const auto shade = [](glm::vec3 c) {
                return srgb_to_linear(c) * ps3::gradient_intensity + ps3::gradient_ambient;
            };
            BgPush pc{
                glm::vec4(shade(g.start), tMin),
                glm::vec4(shade(g.end), std::max(1e-6f, tMax - tMin)),
                dir, std::clamp(brightness, 0.0f, 1.0f), 0.0f
            };
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, bgIt->second.get());
            cmd.pushConstants(bgLayout.get(), vk::ShaderStageFlagBits::eFragment, 0, sizeof(pc), &pc);
            cmd.draw(3, 1, 0, 0);
        }

        // ---- wave
        {
            update_displacement(time);

            WavePush pc{
                glm::vec4(settings.ffd_scale1, time),
                glm::vec4(settings.ffd_scale2, settings.flow_speed),
                glm::vec4(settings.ffd_offset, settings.time_step),
                glm::vec4(settings.wave_cos_amp, settings.wave_bias,
                          settings.wave_height_scale, settings.wave_soft_clip),
                glm::vec4(settings.tension, settings.length, settings.damping, settings.spacing),
                glm::vec4(settings.perturbation, settings.perturbation_scale,
                          settings.ffd_y_amp, settings.ffd_z_amp),
                glm::vec4(settings.opacity, settings.brightness,
                          settings.fresnel_power, settings.fresnel_scale),
                glm::vec4(settings.wave_offset_y, 0.0f, 0.0f, 0.0f)
            };
            cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, waveIt->second.get());
            cmd.pushConstants(waveLayout.get(),
                vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                0, sizeof(pc), &pc);

            std::array<vk::Buffer,2> vbs{posVB.get(), dispVB.get()};
            std::array<vk::DeviceSize,2> offs{0, 0};
            cmd.bindVertexBuffers(0, vbs.size(), vbs.data(), offs.data());
            cmd.bindIndexBuffer(indexBuffer.get(), 0, vk::IndexType::eUint16);
            cmd.drawIndexed(indexCount, 1, 0, 0, 0);
        }

        // ---- sparkles, over everything
        {
            auto ptIt = particlePipelines.find(renderPass);
            if(ptIt != particlePipelines.end()) {
                const float aspect = static_cast<float>(frameSize.width) / static_cast<float>(frameSize.height);
                /* Sprite sizes are in pixels and the reference is authored
                 * against the console's 720p output, so they have to scale with
                 * resolution or the sparkles shrink to specks at 1440p. */
                const float dpiScale = static_cast<float>(frameSize.height) / 720.0f;
                ParticlePush pc{
                    glm::vec4(time, settings.flow_speed,
                              std::clamp(aspect, 1.0f, 2.0f) * 0.375f, particle_opacity),
                    glm::vec4(particle_size_base * dpiScale, particle_size_var * dpiScale, 0.0f, 0.0f)
                };
                cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, ptIt->second.get());
                cmd.pushConstants(particleLayout.get(),
                    vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment,
                    0, sizeof(pc), &pc);
                std::array<vk::Buffer,1> vbs{seedVB.get()};
                std::array<vk::DeviceSize,1> offs{0};
                cmd.bindVertexBuffers(0, vbs.size(), vbs.data(), offs.data());
                cmd.draw(particle_count, 1, 0, 0);
            }
        }
    }

    ps3::settings settings{};

  private:
    struct BgPush {
        glm::vec4 colorStart;
        glm::vec4 colorEnd;
        glm::vec2 dir;
        float brightness;
        float pad;
    };

    struct ParticlePush {
        glm::vec4 params;
        glm::vec4 params2;
    };

    struct WavePush {
        glm::vec4 ffdScale1;
        glm::vec4 ffdScale2;
        glm::vec4 ffdOffset;
        glm::vec4 waveParams;
        glm::vec4 waveParams2;
        glm::vec4 perturbParams;
        glm::vec4 shading;
        glm::vec4 extra;
    };

    /* The .dds stops are sRGB bytes but the swapchain encodes on write, so they
     * have to be linearised before they are interpolated. */
    static glm::vec3 srgb_to_linear(glm::vec3 c) {
        auto f = [](float v) {
            return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        };
        return {f(c.r), f(c.g), f(c.b)};
    }

    void build_mesh() {
        std::vector<glm::vec2> positions;
        positions.reserve(static_cast<std::size_t>(grid_res) * grid_res);
        for(int y = 0; y < grid_res; y++) {
            for(int x = 0; x < grid_res; x++) {
                positions.emplace_back(
                    (static_cast<float>(x) / (grid_res - 1)) * 2.0f - 1.0f,
                    (static_cast<float>(y) / (grid_res - 1)) * 2.0f - 1.0f);
            }
        }

        /* The reference builds a triangle strip with degenerate joins; a plain
         * triangle list is equivalent here and avoids primitive restart. */
        std::vector<std::uint16_t> indices;
        indices.reserve(static_cast<std::size_t>(grid_res - 1) * (grid_res - 1) * 6);
        for(int y = 0; y < grid_res - 1; y++) {
            for(int x = 0; x < grid_res - 1; x++) {
                const auto i0 = static_cast<std::uint16_t>(y * grid_res + x);
                const auto i1 = static_cast<std::uint16_t>(i0 + 1);
                const auto i2 = static_cast<std::uint16_t>(i0 + grid_res);
                const auto i3 = static_cast<std::uint16_t>(i2 + 1);
                indices.insert(indices.end(), {i0, i2, i1, i1, i2, i3});
            }
        }
        indexCount = static_cast<std::uint32_t>(indices.size());

        std::tie(posVB, posVBAlloc) = allocator.createBufferUnique(
            vk::BufferCreateInfo({}, positions.size()*sizeof(positions[0]), vk::BufferUsageFlagBits::eVertexBuffer),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
        allocator.copyMemoryToAllocation(positions.data(), posVBAlloc.get(), 0, positions.size()*sizeof(positions[0]));
        allocator.flushAllocation(posVBAlloc.get(), 0, positions.size()*sizeof(positions[0]));

        std::tie(indexBuffer, indexAlloc) = allocator.createBufferUnique(
            vk::BufferCreateInfo({}, indices.size()*sizeof(indices[0]), vk::BufferUsageFlagBits::eIndexBuffer),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
        allocator.copyMemoryToAllocation(indices.data(), indexAlloc.get(), 0, indices.size()*sizeof(indices[0]));
        allocator.flushAllocation(indexAlloc.get(), 0, indices.size()*sizeof(indices[0]));

        /* Particle seeds are fixed for the lifetime of the renderer; all the
         * motion comes from the seed and the clock. The z seed is biased hard
         * toward small values so most sparkles are tiny and a few are large. */
        std::vector<glm::vec3> seeds;
        seeds.reserve(particle_count);
        std::mt19937 rng(0x50533300u);
        std::uniform_real_distribution<float> dist(0.0f, 1.0f);
        for(int i = 0; i < particle_count; i++) {
            seeds.emplace_back(dist(rng), dist(rng), std::pow(dist(rng), 8.0f) + 0.1f);
        }
        std::tie(seedVB, seedVBAlloc) = allocator.createBufferUnique(
            vk::BufferCreateInfo({}, seeds.size()*sizeof(seeds[0]), vk::BufferUsageFlagBits::eVertexBuffer),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
        allocator.copyMemoryToAllocation(seeds.data(), seedVBAlloc.get(), 0, seeds.size()*sizeof(seeds[0]));
        allocator.flushAllocation(seedVBAlloc.get(), 0, seeds.size()*sizeof(seeds[0]));

        displacement.assign(positions.size(), glm::vec2(0.0f));
        dispBytes = displacement.size() * sizeof(displacement[0]);
        std::tie(dispVB, dispVBAlloc) = allocator.createBufferUnique(
            vk::BufferCreateInfo({}, dispBytes, vk::BufferUsageFlagBits::eVertexBuffer),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
    }

    /* Runs the spline pipeline and samples it at every grid vertex. */
    void update_displacement(float time) {
        pipeline.write_displacement_field(settings, time, field);

        const float scroll = time * settings.flow_speed * 0.04f * settings.time_step;
        for(int y = 0; y < grid_res; y++) {
            const float v = static_cast<float>(y) / (grid_res - 1);
            for(int x = 0; x < grid_res; x++) {
                const float u = static_cast<float>(x) / (grid_res - 1);
                float u2 = std::fmod(u - scroll, 1.0f);
                if(u2 < 0.0f) u2 += 1.0f;
                displacement[static_cast<std::size_t>(y) * grid_res + x] = {
                    ps3::spline_pipeline::sample(field, u, v),
                    ps3::spline_pipeline::sample(field, u2, v) * settings.z_detail_scale
                };
            }
        }

        allocator.copyMemoryToAllocation(displacement.data(), dispVBAlloc.get(), 0, dispBytes);
        allocator.flushAllocation(dispVBAlloc.get(), 0, dispBytes);
    }

    vk::Device device;
    vma::Allocator allocator;
    vk::Extent2D frameSize;

    vk::UniquePipelineLayout bgLayout;
    vk::UniquePipelineLayout waveLayout;
    vk::UniquePipelineLayout particleLayout;
    dreamrender::UniquePipelineMap bgPipelines;
    dreamrender::UniquePipelineMap wavePipelines;
    dreamrender::UniquePipelineMap particlePipelines;

    vma::UniqueBuffer posVB;
    vma::UniqueAllocation posVBAlloc;
    vma::UniqueBuffer dispVB;
    vma::UniqueAllocation dispVBAlloc;
    vma::UniqueBuffer indexBuffer;
    vma::UniqueAllocation indexAlloc;
    vma::UniqueBuffer seedVB;
    vma::UniqueAllocation seedVBAlloc;
    std::uint32_t indexCount = 0;
    std::size_t dispBytes = 0;

    ps3::spline_pipeline pipeline;
    std::vector<float> field;
    std::vector<glm::vec2> displacement;
};

}

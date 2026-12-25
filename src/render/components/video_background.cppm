/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 *
 * Draws the background from a video file instead of a shader. The procedural
 * wave never matched the console, so the console's own background was recorded
 * off RPCS3 as video and is played back here. See docs/research/RESEARCH.md §9 and
 * rpcs3-xmb/wave/README.md for how the capture was made.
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
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixfmt.h>
#include <libswscale/swscale.h>
}

export module phoenix.render:video_background;

import dreamrender;
import glm;
import spdlog;
import vma;
import vulkan_hpp;
import :shaders;

namespace render {

/* Decoded frames waiting to be shown. Deep enough that a decode hitch -- a read
 * that misses the page cache, a scheduler delay while a game launches -- is
 * absorbed instead of stalling the background and then jumping to catch up.
 * Each slot costs width*height*4 bytes, 14 MB at 1440p. */
constexpr std::size_t queue_depth = 8;

/* How far playback may fall behind the wall clock before the clock is rebased
 * onto the decoder rather than the decoder being asked to catch up. Catching up
 * is not possible for a source this large. Keep it small: the rebase is a jump,
 * and letting half a second of deficit build before jumping is exactly what
 * reads as the background lurching. */
constexpr double resync_threshold = 0.15;

/* The console's background is a single continuous take, so the presentation
 * clock is a plain steady_clock -- there is no seeking and nothing to sync to. */
using video_clock = std::chrono::steady_clock;

/* Plays a video file as the shell background.
 *
 * Decoding, colour conversion and the RGBA staging copy all happen on one
 * private thread; the render thread only ever memcpys a finished frame into a
 * staging buffer and records the upload. Frames are presented against a clock
 * started at the first frame, so playback runs at the source's own rate no
 * matter what the shell renders at, and the file plays start to finish from
 * the moment the shell boots, looping when it reaches the end.
 */
export class video_background {
  public:
    /* `rect` is where the recording belongs on screen, in screen UV: the crop
     * the capture took out of the console's frame. {0,0,1,1} fills the screen,
     * which is only right for a recording of a whole frame. */
    video_background(vk::Device device, vma::Allocator allocator, std::filesystem::path path,
                     glm::vec4 rect, float sharpness)
      : device(device), allocator(allocator), path(std::move(path)), rect(rect), sharpness(sharpness) {
        build_segment_list();
    }

    /* Live-tunable: the shell reapplies this from the config without a
     * rebuild, and nothing is cached from it. */
    void set_sharpness(float value) { sharpness = value; }

    ~video_background() {
        /* The decode thread is stopped and joined by ~jthread before anything
         * it touches is destroyed, since it is declared last. */
    }

    video_background(const video_background&) = delete;
    video_background& operator=(const video_background&) = delete;

    /* Starts decoding and builds the pipeline that draws the result. Opening
     * the file can probe for a while on a large container, so that happens on
     * the decode thread and the shell keeps drawing the shader background
     * until the first frame lands. */
    void preload(const std::vector<vk::RenderPass>& renderPasses,
                 vk::SampleCountFlagBits sampleCount,
                 vk::PipelineCache pipelineCache = {})
    {
        /* Clamped, so sampling outside the crop continues its edge rather than
         * wrapping the wave around or reading black. */
        sampler = device.createSamplerUnique(vk::SamplerCreateInfo({},
            vk::Filter::eLinear, vk::Filter::eLinear, vk::SamplerMipmapMode::eLinear,
            vk::SamplerAddressMode::eClampToEdge, vk::SamplerAddressMode::eClampToEdge,
            vk::SamplerAddressMode::eClampToEdge));

        vk::DescriptorSetLayoutBinding binding(0, vk::DescriptorType::eCombinedImageSampler, 1,
            vk::ShaderStageFlagBits::eFragment);
        descriptorSetLayout = device.createDescriptorSetLayoutUnique(vk::DescriptorSetLayoutCreateInfo({}, binding));
        vk::DescriptorPoolSize poolSize(vk::DescriptorType::eCombinedImageSampler, 1);
        descriptorPool = device.createDescriptorPoolUnique(vk::DescriptorPoolCreateInfo({}, 1, poolSize));
        descriptorSet = device.allocateDescriptorSets(
            vk::DescriptorSetAllocateInfo(descriptorPool.get(), descriptorSetLayout.get())).front();

        vk::PushConstantRange range(vk::ShaderStageFlagBits::eFragment, 0, sizeof(push_constants));
        pipelineLayout = device.createPipelineLayoutUnique(
            vk::PipelineLayoutCreateInfo({}, descriptorSetLayout.get(), range));

        auto vert = shaders::fullscreen::vert(device); // shared fullscreen triangle
        auto frag = shaders::video_bg::frag(device);
        std::array<vk::PipelineShaderStageCreateInfo, 2> stages{
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eVertex, vert.get(), "main"),
            vk::PipelineShaderStageCreateInfo({}, vk::ShaderStageFlagBits::eFragment, frag.get(), "main")
        };
        vk::PipelineVertexInputStateCreateInfo vertex_input({}, {}, {});
        vk::PipelineInputAssemblyStateCreateInfo input_assembly({}, vk::PrimitiveTopology::eTriangleList);
        vk::Viewport viewport{};
        vk::Rect2D scissor{};
        vk::PipelineViewportStateCreateInfo viewport_state({}, viewport, scissor);
        vk::PipelineRasterizationStateCreateInfo rasterization({}, false, false,
            vk::PolygonMode::eFill, vk::CullModeFlagBits::eNone,
            vk::FrontFace::eCounterClockwise, false, 0.0f, 0.0f, 0.0f, 1.0f);
        vk::PipelineMultisampleStateCreateInfo multisample({}, sampleCount);
        vk::PipelineDepthStencilStateCreateInfo depth_stencil({}, false, false);
        vk::PipelineColorBlendAttachmentState attachment(false);
        attachment.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG |
                                    vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA;
        vk::PipelineColorBlendStateCreateInfo color_blend({}, false, vk::LogicOp::eClear, attachment);
        std::array<vk::DynamicState, 2> dynamic_states{vk::DynamicState::eViewport, vk::DynamicState::eScissor};
        vk::PipelineDynamicStateCreateInfo dynamic({}, dynamic_states);

        for(auto renderPass : renderPasses) {
            vk::GraphicsPipelineCreateInfo info({}, stages, &vertex_input, &input_assembly, nullptr,
                &viewport_state, &rasterization, &multisample, &depth_stencil, &color_blend, &dynamic,
                pipelineLayout.get(), renderPass);
            auto [result, pipeline] = device.createGraphicsPipelineUnique(pipelineCache, info).asTuple();
            if(result != vk::Result::eSuccess) {
                spdlog::error("Background video: could not create the pipeline");
                return;
            }
            pipelines[renderPass] = std::move(pipeline);
        }

        decode_thread = std::jthread([this](std::stop_token stop) { decode_loop(stop); });
    }

    void prepare(std::size_t imageCount) {
        staging_buffers.clear();
        staging_allocations.clear();
        pending_uploads = imageCount;
        if(imageCount == 0) {
            return;
        }
        staging_buffers.reserve(imageCount);
        staging_allocations.reserve(imageCount);
    }

    /* Records the upload of the frame that is due now, if there is one, into
     * the current command buffer. Must be called before the background render
     * pass begins: it leaves the image in eShaderReadOnlyOptimal. */
    void upload(vk::CommandBuffer cmd, int frame) {
        if(!open_ok.load(std::memory_order_acquire) || frame < 0) {
            return;
        }
        if(!ensure_resources(static_cast<std::size_t>(frame))) {
            return;
        }

        std::size_t chosen = no_slot;
        {
            std::unique_lock lock(queue_mutex);
            if(ready_slots.empty()) {
                return;
            }
            if(!clock_started) {
                chosen = take_front();
                start_time = video_clock::now() - to_duration(slots[chosen].pts);
                clock_started = true;
            } else {
                const double now = std::chrono::duration<double>(video_clock::now() - start_time).count();
                while(!ready_slots.empty() && slots[ready_slots.front()].pts <= now) {
                    if(chosen != no_slot) {
                        free_slots.push_back(chosen); // a frame we are late for; drop it
                    }
                    chosen = take_front();
                }
                if(chosen == no_slot) {
                    return; // the next frame is not due yet, keep showing the current one
                }
                if(now - slots[chosen].pts > resync_threshold) {
                    start_time = video_clock::now() - to_duration(slots[chosen].pts);
                }
            }
        }

        allocator.copyMemoryToAllocation(slots[chosen].rgba.data(),
            staging_allocations[static_cast<std::size_t>(frame)].get(), 0, rgba_size);
        {
            std::lock_guard lock(queue_mutex);
            free_slots.push_back(chosen);
        }
        queue_cv.notify_all();

        cmd.pipelineBarrier(
            vk::PipelineStageFlagBits::eFragmentShader, vk::PipelineStageFlagBits::eTransfer,
            {}, {}, {},
            vk::ImageMemoryBarrier(
                {}, vk::AccessFlagBits::eTransferWrite,
                vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                frame_texture->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
            )
        );
        cmd.copyBufferToImage(staging_buffers[static_cast<std::size_t>(frame)].get(),
            frame_texture->image, vk::ImageLayout::eTransferDstOptimal,
            vk::BufferImageCopy(0, 0, 0,
                vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                vk::Offset3D(0, 0, 0),
                vk::Extent3D(static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1)));
        cmd.pipelineBarrier(
            vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader,
            {}, {}, {},
            vk::ImageMemoryBarrier(
                vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                vk::QueueFamilyIgnored, vk::QueueFamilyIgnored,
                frame_texture->image, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)
            )
        );
        has_frame = true;
    }

    /* Draws the current frame at the place and size the recording came from. */
    void render(vk::CommandBuffer cmd, vk::RenderPass renderPass) const {
        if(!has_frame || !frame_texture) {
            return;
        }
        auto pipeline = pipelines.find(renderPass);
        if(pipeline == pipelines.end()) {
            return;
        }
        cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, pipeline->second.get());
        cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, pipelineLayout.get(), 0, descriptorSet, {});
        push_constants push{glm::vec2{rect.x, rect.y}, glm::vec2{rect.z, rect.w}, sharpness, 0.0f};
        cmd.pushConstants<push_constants>(pipelineLayout.get(), vk::ShaderStageFlagBits::eFragment, 0, push);
        cmd.draw(3, 1, 0, 0);
    }

    /* True once a frame has been uploaded and the video is what the screen is
     * showing. The shell keeps the shader background until then, so a slow
     * open or a missing file never leaves the screen empty. */
    [[nodiscard]] bool showing() const { return has_frame; }
    [[nodiscard]] bool failed() const { return open_failed.load(std::memory_order_acquire); }

  private:
    struct slot {
        std::vector<uint8_t> rgba;
        double pts = 0.0;
    };

    struct push_constants {
        glm::vec2 offset;
        glm::vec2 scale;
        float sharpness;
        float pad;
    };

    static constexpr std::size_t no_slot = static_cast<std::size_t>(-1);

    static video_clock::duration to_duration(double seconds) {
        return std::chrono::duration_cast<video_clock::duration>(std::chrono::duration<double>(seconds));
    }

    std::size_t take_front() {
        const std::size_t index = ready_slots.front();
        ready_slots.pop_front();
        return index;
    }

    /* The image and the staging buffers cannot be built until the decoder has
     * reported the video's size, which happens on the decode thread. */
    bool ensure_resources(std::size_t frame) {
        if(!frame_texture) {
            frame_texture = std::make_unique<dreamrender::texture>(device, allocator, width, height,
                vk::ImageUsageFlagBits::eSampled, vk::Format::eR8G8B8A8Srgb);
            vk::DescriptorImageInfo image_info(sampler.get(), frame_texture->imageView.get(),
                vk::ImageLayout::eShaderReadOnlyOptimal);
            device.updateDescriptorSets(
                vk::WriteDescriptorSet(descriptorSet, 0, 0, vk::DescriptorType::eCombinedImageSampler, image_info), {});
        }
        if(frame >= pending_uploads) {
            return false;
        }
        while(staging_buffers.size() <= frame) {
            vk::BufferCreateInfo buffer_info({}, rgba_size, vk::BufferUsageFlagBits::eTransferSrc, vk::SharingMode::eExclusive);
            vma::AllocationCreateInfo alloc_info({}, vma::MemoryUsage::eCpuToGpu);
            auto [buffer, allocation] = allocator.createBufferUnique(buffer_info, alloc_info);
            staging_buffers.push_back(std::move(buffer));
            staging_allocations.push_back(std::move(allocation));
        }
        return true;
    }

    void decode_loop(std::stop_token stop) {
        if(!open_input()) {
            open_failed.store(true, std::memory_order_release);
            close_input();
            return;
        }
        open_ok.store(true, std::memory_order_release);

        while(!stop.stop_requested()) {
            std::size_t index = no_slot;
            {
                std::unique_lock lock(queue_mutex);
                queue_cv.wait(lock, stop, [this] { return !free_slots.empty(); });
                if(stop.stop_requested()) {
                    break;
                }
                index = free_slots.front();
                free_slots.pop_front();
            }

            double pts = 0.0;
            if(!decode_into(slots[index].rgba, pts)) {
                std::lock_guard lock(queue_mutex);
                free_slots.push_back(index);
                break;
            }
            slots[index].pts = pts;
            {
                std::lock_guard lock(queue_mutex);
                ready_slots.push_back(index);
            }
        }
        close_input();
    }

    bool open_input() {
        const std::string input = current_source().string();
        if(avformat_open_input(&format_ctx, input.c_str(), nullptr, nullptr) != 0) {
            spdlog::error("Background video: could not open {}", input);
            return false;
        }
        if(avformat_find_stream_info(format_ctx, nullptr) < 0) {
            spdlog::error("Background video: no stream information in {}", input);
            return false;
        }
        const AVCodec* codec = nullptr;
        video_stream_index = av_find_best_stream(format_ctx, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if(video_stream_index < 0 || !codec) {
            spdlog::error("Background video: no video stream in {}", input);
            return false;
        }
        codec_ctx = avcodec_alloc_context3(codec);
        if(!codec_ctx) {
            return false;
        }
        if(avcodec_parameters_to_context(codec_ctx, format_ctx->streams[video_stream_index]->codecpar) < 0) {
            return false;
        }
        if(use_hardware) {
            /* Not every decoder of a format can hand it to the card: the usual
             * one for AV1 is software only. So look for one that can. */
            const AVCodec* able = hardware_decoder(codec->id);
            if(able && av_hwdevice_ctx_create(&hw_device, AV_HWDEVICE_TYPE_VAAPI, nullptr, nullptr, 0) == 0) {
                avcodec_free_context(&codec_ctx);
                codec_ctx = avcodec_alloc_context3(able);
                if(!codec_ctx || avcodec_parameters_to_context(codec_ctx,
                    format_ctx->streams[video_stream_index]->codecpar) < 0) {
                    return false;
                }
                codec = able;
                codec_ctx->hw_device_ctx = av_buffer_ref(hw_device);
                codec_ctx->get_format = [](AVCodecContext*, const AVPixelFormat* offered) {
                    for(; *offered != AV_PIX_FMT_NONE; offered++) {
                        if(*offered == AV_PIX_FMT_VAAPI) {
                            return *offered;
                        }
                    }
                    return AV_PIX_FMT_NONE;     // an error, which sends us back to software
                };
            } else {
                use_hardware = false;
            }
        }
        codec_ctx->thread_count = use_hardware ? 1 : 0; // let FFmpeg pick; 1440p HEVC needs more than one
        if(avcodec_open2(codec_ctx, codec, nullptr) < 0) {
            spdlog::error("Background video: could not open the {} decoder", codec->name);
            return false;
        }

        packet = av_packet_alloc();
        frame = av_frame_alloc();
        hw_frame = av_frame_alloc();
        if(!packet || !frame || !hw_frame) {
            return false;
        }

        width = codec_ctx->width;
        height = codec_ctx->height;
        const int size = av_image_get_buffer_size(AV_PIX_FMT_RGBA, width, height, 1);
        if(width <= 0 || height <= 0 || size <= 0) {
            spdlog::error("Background video: unusable frame size {}x{}", width, height);
            return false;
        }
        rgba_size = static_cast<vk::DeviceSize>(size);

        /* Only on the first open: advancing to the next segment reuses the
         * queue, and re-pushing the free list would hand out duplicate slots. */
        if(slots.empty()) {
            slots.resize(queue_depth);
            for(std::size_t i = 0; i < slots.size(); ++i) {
                slots[i].rgba.resize(static_cast<std::size_t>(size));
                free_slots.push_back(i);
            }
        } else if(static_cast<vk::DeviceSize>(size) != rgba_size) {
            spdlog::error("Background video: {} is {}x{}, which does not match the first segment",
                input, width, height);
            return false;
        }

        const auto& stream = *format_ctx->streams[video_stream_index];
        frame_interval = stream.avg_frame_rate.num > 0 ? 1.0 / av_q2d(stream.avg_frame_rate) : 1.0 / 60.0;
        spdlog::info("Background video: {}x{} at {:.3f} fps, decoded by the {}, from {}",
            width, height, 1.0 / frame_interval, use_hardware ? "graphics card" : "processor", input);
        return true;
    }

    void close_input() {
        if(sws_ctx) { sws_freeContext(sws_ctx); sws_ctx = nullptr; }
        if(split_ctx) { sws_freeContext(split_ctx); split_ctx = nullptr; }
        if(frame) { av_frame_free(&frame); }
        if(hw_frame) { av_frame_free(&hw_frame); }
        if(packet) { av_packet_free(&packet); }
        if(codec_ctx) { avcodec_free_context(&codec_ctx); }
        if(hw_device) { av_buffer_unref(&hw_device); }
        if(format_ctx) { avformat_close_input(&format_ctx); }
    }

    static const AVCodec* hardware_decoder(AVCodecID id) {
        void* at = nullptr;
        while(const AVCodec* c = av_codec_iterate(&at)) {
            if(c->id != id || !av_codec_is_decoder(c)) {
                continue;
            }
            for(int i = 0; const AVCodecHWConfig* hw = avcodec_get_hw_config(c, i); i++) {
                if(hw->device_type == AV_HWDEVICE_TYPE_VAAPI
                   && (hw->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) {
                    return c;
                }
            }
        }
        return nullptr;
    }

    /* The card's two colour planes come back woven together, which swscale turns
     * into RGBA four times slower than the three planes the file holds. Pulling
     * them apart first is nearly free and gives the very same picture. */
    int split_planes() {
        if(!split_ctx) {
            split_ctx = sws_getContext(width, height, AV_PIX_FMT_NV12, width, height, AV_PIX_FMT_YUV420P,
                SWS_POINT, nullptr, nullptr, nullptr);
            if(!split_ctx) {
                return AVERROR(ENOMEM);
            }
        }
        AVFrame* apart = av_frame_alloc();
        if(!apart) {
            return AVERROR(ENOMEM);
        }
        apart->format = AV_PIX_FMT_YUV420P;
        apart->width = width;
        apart->height = height;
        int ret = av_frame_get_buffer(apart, 0);
        if(ret == 0) {
            sws_scale(split_ctx, hw_frame->data, hw_frame->linesize, 0, height, apart->data, apart->linesize);
            ret = av_frame_copy_props(apart, hw_frame);
        }
        if(ret == 0) {
            av_frame_unref(hw_frame);
            av_frame_move_ref(hw_frame, apart);
        }
        av_frame_free(&apart);
        return ret;
    }

    /* The card could not do it after all: the same file again, in software. */
    bool give_up_hardware(int error) {
        spdlog::warn("Background video: the graphics card cannot decode this ({}); using the processor", error);
        use_hardware = false;
        loop_offset += last_pts;
        last_pts = 0.0;
        close_input();
        return open_input();
    }

    /* Pulls the next frame, feeding the decoder as needed, and converts it to
     * RGBA. libswscale is what does the conversion deliberately: the capture is
     * untagged full-range yuvj420p, and swscale's defaults are the exact
     * inverse of what wf-recorder used to encode it, so what the shell shows
     * matches a frame pulled out of the same file with ffmpeg. */
    bool decode_into(std::vector<uint8_t>& out, double& pts_out) {
        while(true) {
            int ret = avcodec_receive_frame(codec_ctx, frame);
            if(ret == 0 && frame->format == AV_PIX_FMT_VAAPI) {
                ret = av_hwframe_transfer_data(hw_frame, frame, 0);
                if(ret == 0) {
                    ret = av_frame_copy_props(hw_frame, frame);
                }
                av_frame_unref(frame);
                if(ret == 0 && hw_frame->format == AV_PIX_FMT_NV12) {
                    ret = split_planes();
                }
                if(ret == 0) {
                    av_frame_move_ref(frame, hw_frame);
                }
            }
            if(ret == 0) {
                const auto& stream = *format_ctx->streams[video_stream_index];
                const int64_t ts = frame->best_effort_timestamp;
                const double pts = ts == AV_NOPTS_VALUE
                    ? last_pts + frame_interval
                    : static_cast<double>(ts) * av_q2d(stream.time_base);
                last_pts = pts;
                pts_out = loop_offset + pts;

                if(!sws_ctx && !open_converter()) {
                    av_frame_unref(frame);
                    return false;
                }
                std::array<uint8_t*, 4> dst{};
                std::array<int, 4> dst_linesize{};
                av_image_fill_arrays(dst.data(), dst_linesize.data(), out.data(), AV_PIX_FMT_RGBA, width, height, 1);
                sws_scale(sws_ctx, frame->data, frame->linesize, 0, height, dst.data(), dst_linesize.data());
                av_frame_unref(frame);
                return true;
            }
            if(ret == AVERROR_EOF) {
                if(!rewind_stream()) {
                    return false;
                }
                continue;
            }
            if(ret != AVERROR(EAGAIN)) {
                if(use_hardware) {
                    if(!give_up_hardware(ret)) {
                        return false;
                    }
                    continue;
                }
                spdlog::warn("Background video: decode error {}", ret);
                return false;
            }

            const int read = av_read_frame(format_ctx, packet);
            if(read == AVERROR_EOF) {
                avcodec_send_packet(codec_ctx, nullptr); // drain, then rewind on AVERROR_EOF above
                continue;
            }
            if(read < 0) {
                spdlog::warn("Background video: read error {}", read);
                return false;
            }
            if(packet->stream_index == video_stream_index) {
                const int sent = avcodec_send_packet(codec_ctx, packet);
                if(sent < 0 && sent != AVERROR(EAGAIN) && use_hardware) {
                    if(!give_up_hardware(sent)) {
                        return false;
                    }
                    continue;
                }
            }
            av_packet_unref(packet);
        }
    }

    /* Builds the YUV->RGBA converter.
     *
     * The capture is full-range yuvj420p. Handing swscale the J format works
     * but warns once per frame that the format is deprecated, so the range is
     * stated explicitly instead and the plain format is used. SWS_CS_DEFAULT
     * is deliberate: the capture carries no colour tags, and swscale's default
     * is the exact inverse of what wf-recorder used to encode it, so a frame on
     * screen matches one pulled from the file with ffmpeg. Verified identical,
     * every pixel, in docs/research/RESEARCH.md §9. */
    bool open_converter() {
        // The frame's own: a card's come back in another layout than the file's.
        auto src_format = static_cast<AVPixelFormat>(frame->format);
        bool src_full_range = codec_ctx->color_range == AVCOL_RANGE_JPEG;
        switch(src_format) {
            case AV_PIX_FMT_YUVJ420P: src_format = AV_PIX_FMT_YUV420P; src_full_range = true; break;
            case AV_PIX_FMT_YUVJ422P: src_format = AV_PIX_FMT_YUV422P; src_full_range = true; break;
            case AV_PIX_FMT_YUVJ444P: src_format = AV_PIX_FMT_YUV444P; src_full_range = true; break;
            default: break;
        }
        sws_ctx = sws_getContext(width, height, src_format, width, height, AV_PIX_FMT_RGBA,
            SWS_BILINEAR, nullptr, nullptr, nullptr);
        if(!sws_ctx) {
            spdlog::error("Background video: could not create the colour converter");
            return false;
        }
        /* Tagged clips are converted with the matrix they claim. The 24 h master
         * carries no tags at all, and there swscale's default is the right
         * answer rather than a guess: it is the exact inverse of what
         * wf-recorder used to encode it. */
        int matrix = SWS_CS_DEFAULT;
        switch(codec_ctx->colorspace) {
            case AVCOL_SPC_BT709:      matrix = SWS_CS_ITU709; break;
            case AVCOL_SPC_BT470BG:
            case AVCOL_SPC_SMPTE170M:  matrix = SWS_CS_ITU601; break;
            case AVCOL_SPC_SMPTE240M:  matrix = SWS_CS_SMPTE240M; break;
            case AVCOL_SPC_BT2020_NCL:
            case AVCOL_SPC_BT2020_CL:  matrix = SWS_CS_BT2020; break;
            default: break;
        }
        const int* coefficients = sws_getCoefficients(matrix);
        sws_setColorspaceDetails(sws_ctx, coefficients, src_full_range ? 1 : 0,
            coefficients, 1, 0, 1 << 16, 1 << 16);
        spdlog::debug("Background video: converting {} ({} range, matrix {})",
            av_get_pix_fmt_name(src_format), src_full_range ? "full" : "limited", matrix);
        return true;
    }

    /* Back to the top. The presentation clock must not go backwards with it,
     * so the loop count is folded into an offset the timestamps ride on. */
    bool rewind_stream() {
        loop_offset += last_pts + frame_interval;
        last_pts = 0.0;

        /* With a segment set, the end of one hour is the start of the next:
         * close this file and open the following one, so the shell walks the
         * console's day in order instead of replaying a single hour. */
        if(segments.size() > 1) {
            segment_index = (segment_index + 1) % segments.size();
            close_input();
            if(!open_input()) {
                spdlog::error("Background video: could not open the next segment");
                return false;
            }
            spdlog::info("Background video: advanced to console hour {:05.2f} ({})",
                segment_hours[segment_index], current_source().filename().string());
            return true;
        }

        if(av_seek_frame(format_ctx, video_stream_index, 0, AVSEEK_FLAG_BACKWARD) < 0) {
            spdlog::error("Background video: could not seek back to the start");
            return false;
        }
        avcodec_flush_buffers(codec_ctx);
        spdlog::info("Background video: looped");
        return true;
    }

    [[nodiscard]] std::filesystem::path current_source() const {
        return segments.empty() ? path : segments[segment_index];
    }

    /* A directory of hour-tagged segments plays as a day: the files are named
     * seg-NN-hHH.HH.<ext>, the hour is read out of the name, and playback
     * starts at the segment covering the current local time so the shell opens
     * on the sky that is actually outside. A single file is left alone. */
    void build_segment_list() {
        std::error_code ec;
        if(!std::filesystem::is_directory(path, ec)) {
            return;
        }

        std::vector<std::pair<double, std::filesystem::path>> found;
        for(const auto& entry : std::filesystem::directory_iterator(path, ec)) {
            if(!entry.is_regular_file()) {
                continue;
            }
            const std::string name = entry.path().filename().string();
            const auto h = name.find("-h");
            if(name.rfind("seg-", 0) != 0 || h == std::string::npos) {
                continue;
            }
            try {
                found.emplace_back(std::stod(name.substr(h + 2)), entry.path());
            } catch(const std::exception&) {
                spdlog::warn("Background video: cannot read an hour out of {}", name);
            }
        }

        if(found.empty()) {
            spdlog::error("Background video: {} holds no seg-NN-hHH.HH segments", path.string());
            return;
        }

        std::ranges::sort(found, {}, &std::pair<double, std::filesystem::path>::first);
        for(auto& [hour, file] : found) {
            segment_hours.push_back(hour);
            segments.push_back(std::move(file));
        }

        const std::time_t now = std::time(nullptr);
        std::tm lt{};
        localtime_r(&now, &lt);
        const double now_hour = lt.tm_hour + lt.tm_min / 60.0;

        /* The segment covering now is the last one that started at or before
         * it; before the first segment's hour we are still inside the last
         * one, which began yesterday. */
        segment_index = segments.size() - 1;
        for(std::size_t i = 0; i < segment_hours.size(); ++i) {
            if(segment_hours[i] <= now_hour) {
                segment_index = i;
            }
        }

        spdlog::info("Background video: {} segments, starting at console hour {:05.2f} for local {:05.2f}",
            segments.size(), segment_hours[segment_index], now_hour);
    }

    vk::Device device;
    vma::Allocator allocator;
    std::filesystem::path path;
    std::vector<std::filesystem::path> segments;   /* ordered by console hour */
    std::vector<double> segment_hours;
    std::size_t segment_index = 0;
    glm::vec4 rect;
    float sharpness = 0.0f;

    vk::UniqueSampler sampler;
    vk::UniqueDescriptorSetLayout descriptorSetLayout;
    vk::UniqueDescriptorPool descriptorPool;
    vk::DescriptorSet descriptorSet;
    vk::UniquePipelineLayout pipelineLayout;
    std::map<vk::RenderPass, vk::UniquePipeline> pipelines;

    int width = 0;
    int height = 0;
    vk::DeviceSize rgba_size = 0;
    std::unique_ptr<dreamrender::texture> frame_texture;
    std::vector<vma::UniqueBuffer> staging_buffers;
    std::vector<vma::UniqueAllocation> staging_allocations;
    std::size_t pending_uploads = 0;
    bool has_frame = false;

    AVFormatContext* format_ctx = nullptr;
    AVCodecContext* codec_ctx = nullptr;
    AVPacket* packet = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* hw_frame = nullptr;
    AVBufferRef* hw_device = nullptr;
    /* Decoding on the graphics card, until it turns out that it cannot. */
    bool use_hardware = std::getenv("PHOENIX_VIDEO_SOFTWARE") == nullptr;
    SwsContext* sws_ctx = nullptr;
    SwsContext* split_ctx = nullptr;
    int video_stream_index = -1;
    double frame_interval = 1.0 / 60.0;
    double last_pts = 0.0;
    double loop_offset = 0.0;

    std::atomic<bool> open_ok{false};
    std::atomic<bool> open_failed{false};

    std::vector<slot> slots;
    std::deque<std::size_t> free_slots;
    std::deque<std::size_t> ready_slots;
    std::mutex queue_mutex;
    std::condition_variable_any queue_cv;

    bool clock_started = false;
    video_clock::time_point start_time;

    std::jthread decode_thread;
};

}

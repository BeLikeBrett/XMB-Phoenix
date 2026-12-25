/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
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
#include <clocale>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <mpv/client.h>
#include <mpv/render.h>

export module phoenix.app:media_player;

import dreamrender;
import glm;
import spdlog;
import vulkan_hpp;
import vma;
import i18n;
import phoenix.config;
import phoenix.utils;
import :component;
import :programs;
import :choice_overlay;
import :message_overlay;
import :base_viewer;
import phoenix.app;

namespace programs {

using namespace app;
using namespace mfk::i18n::literals;

/*
 * Plays films and music through libmpv, which brings what a player is made of:
 * sound, sync, hardware decoding, seeking, subtitles, cover art.
 *
 * mpv draws into plain memory on a thread of its own, at the size it is shown,
 * and the shell uploads the newest finished picture. The shell never waits for
 * a decoder, so a stutter in the film is not a stutter in the menus.
 */
export class media_player : private base_viewer, public component, public action_receiver, public event_receiver,
    public joystick_receiver, public mouse_receiver
{
        using clock = std::chrono::steady_clock;
        static constexpr double seek_step = 10.0;
        static constexpr auto controls_linger = std::chrono::seconds(4);
        static constexpr uint32_t art_size = 720;

    public:
        media_player(std::filesystem::path path, dreamrender::resource_loader& loader)
            : device(loader.getDevice()), allocator(loader.getAllocator()),
              music(mime_type_for(path).starts_with("audio/")),
              files(music ? siblings_of(path, "audio/") : std::vector{path}),
              no_art(loader.getDevice(), loader.getAllocator())
        {
            index = static_cast<std::size_t>(std::ranges::find(files, path) - files.begin());
            loader.loadTexture(&no_art, config::CONFIG.asset_directory / "icons/icon_files_music.png");
        }

        ~media_player() override {
            {
                std::lock_guard l(lock);
                quit = true;
            }
            wake.notify_all();
            if(drawer.joinable()) {
                drawer.join();
            }
            // In this order: mpv wants its renderer gone before the player.
            if(render_context) {
                mpv_render_context_free(render_context);
            }
            if(mpv) {
                mpv_terminate_destroy(mpv);
            }
            if(image) {
                device.waitIdle();
            }
            if(shell_ref) {
                shell_ref->set_media_playing(false);
            }
        }

        result tick(shell* xmb) override {
            if(!mpv) {
                try {
                    start(xmb);
                } catch(const std::exception& e) {
                    return fail(xmb, e.what());
                }
            }
            while(true) {
                const mpv_event* event = mpv_wait_event(mpv, 0);
                if(event->event_id == MPV_EVENT_NONE) {
                    break;
                }
                if(event->event_id == MPV_EVENT_SHUTDOWN) {
                    return result::close;
                }
                if(event->event_id == MPV_EVENT_FILE_LOADED) {
                    ever_loaded = true;
                    show_controls();
                    spdlog::info("Player: playing {}", text("path"));
                }
                if(event->event_id == MPV_EVENT_END_FILE) {
                    const auto* end = static_cast<const mpv_event_end_file*>(event->data);
                    if(end->reason == MPV_END_FILE_REASON_ERROR) {
                        error = mpv_error_string(end->error);
                        spdlog::error("Player: {}", error);
                    }
                }
                if(event->event_id == MPV_EVENT_COMMAND_REPLY && event->error < 0) {
                    spdlog::warn("Player: a command failed: {}", mpv_error_string(event->error));
                }
                if(event->event_id == MPV_EVENT_PROPERTY_CHANGE) {
                    on_property(*static_cast<const mpv_event_property*>(event->data));
                }
            }
            if(finished) {
                return ever_loaded ? result::close : fail(xmb, error);
            }
            base_viewer::tick();
            return result::success;
        }

        void prerender(vk::CommandBuffer cmd, int frame, shell* xmb) override {
            if(!image || frame < 0 || static_cast<std::size_t>(frame) >= staging.size()) {
                return;
            }
            {
                std::lock_guard l(lock);
                if(!fresh) {
                    return;
                }
                fresh = false;
                std::swap(ready, showing);
            }
            allocator.copyMemoryToAllocation(showing.data(), staging_memory[frame].get(), 0, showing.size());

            const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
            cmd.pipelineBarrier(vk::PipelineStageFlagBits::eFragmentShader, vk::PipelineStageFlagBits::eTransfer, {}, {}, {},
                vk::ImageMemoryBarrier({}, vk::AccessFlagBits::eTransferWrite,
                    vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal,
                    vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, image.get(), range));
            cmd.copyBufferToImage(staging[frame].get(), image.get(), vk::ImageLayout::eTransferDstOptimal,
                vk::BufferImageCopy(0, 0, 0, vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
                    vk::Offset3D(0, 0, 0), vk::Extent3D(image_width, image_height, 1)));
            cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {},
                vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
                    vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
                    vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, image.get(), range));
            has_picture = true;
        }

        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override {
            if(music) {
                render_music(renderer);
            } else {
                renderer.draw_rect(glm::vec2(0.0f), glm::vec2(1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
                if(has_picture) {
                    base_viewer::render(view.get(), 1.0f, renderer);
                }
            }
            if(!music && !controls_visible()) {
                return;
            }
            render_progress(renderer);
            const std::string_view play = paused ? "Play" : "Pause";
            if(music) {
                render_controller_buttons(xmb, renderer, std::array{
                    std::pair{action::ok, play},
                    std::pair{action::page_left, std::string_view{"Previous"}},
                    std::pair{action::page_right, std::string_view{"Next"}},
                    std::pair{action::cancel, std::string_view{"Back"}},
                });
            } else {
                render_controller_buttons(xmb, renderer, std::array{
                    std::pair{action::ok, play},
                    std::pair{action::options, std::string_view{"Options"}},
                    std::pair{action::cancel, std::string_view{"Back"}},
                });
            }
        }

        result on_action(action action) override {
            if(action == action::cancel) {
                return result::close;
            }
            if(!mpv) {
                return result::unsupported;
            }
            show_controls();
            switch(action) {
                case action::ok:
                case action::start_button:
                    command({"cycle", "pause"});
                    return result::success | result::ok_sound;
                case action::left:
                    command({"seek", std::to_string(-seek_step).c_str(), "relative+exact"});
                    return result::success;
                case action::right:
                    command({"seek", std::to_string(seek_step).c_str(), "relative+exact"});
                    return result::success;
                case action::page_left:
                    // As every player does it: back to the start first, then back a file.
                    if(position > 3.0 || index == 0) {
                        command({"seek", "0", "absolute"});
                    } else {
                        command({"playlist-prev"});
                    }
                    return result::success;
                case action::page_right:
                    if(index + 1 >= files.size()) {
                        return result::unsupported | result::error_rumble;
                    }
                    command({"playlist-next"});
                    return result::success;
                case action::options:
                    show_options();
                    return result::success;
                default:
                    return music ? result::unsupported : base_viewer::on_action(action);
            }
        }

        result on_joystick(unsigned int index, float x, float y) override {
            return music ? result::unsupported : base_viewer::on_joystick(index, x, y);
        }
        result on_mouse_move(float, float) override {
            show_controls();
            return result::success;
        }
        result on_event(const event& event) override {
            if(auto* d = event.get<events::joystick_axis>()) {
                return on_joystick(static_cast<unsigned int>(d->index), d->x, d->y);
            }
            if(auto* d = event.get<events::mouse_move>()) {
                return on_mouse_move(d->x, d->y);
            }
            return on_action(event.action);
        }

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool covers_background() const override { return !music; }

    private:
        void start(shell* xmb) {
            shell_ref = xmb;
            const auto extent = xmb->get_window()->swapchainExtent;
            image_width = music ? art_size : extent.width;
            image_height = music ? art_size : extent.height;

            std::setlocale(LC_NUMERIC, "C"); // mpv refuses to start under any other
            mpv = mpv_create();
            if(!mpv) {
                throw std::runtime_error("mpv could not start");
            }
            option("vo", "libmpv");
            option("hwdec", "auto-copy-safe");
            option("idle", "yes");
            option("audio-client-name", "XMB Phoenix");
            option("audio-display", music ? "embedded-first" : "no");
            option("volume-max", "100");
            // A frame dump or a muted run has nobody listening.
            const char* driver = std::getenv("SDL_AUDIODRIVER");
            if(std::getenv("DREAMRENDER_HEADLESS") || (driver && std::string_view{driver} == "dummy")) {
                option("ao", "null");
            }
            check(mpv_initialize(mpv));

            int advanced = 0;
            std::array<mpv_render_param, 3> params{{
                {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_SW)},
                {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            }};
            check(mpv_render_context_create(&render_context, mpv, params.data()));

            create_image(xmb->get_window()->swapchainImageCount);
            mpv_render_context_set_update_callback(render_context, [](void* self) {
                auto* player = static_cast<media_player*>(self);
                {
                    std::lock_guard l(player->lock);
                    player->due = true;
                }
                player->wake.notify_all();
            }, this);
            drawer = std::thread([this] { draw_loop(); });

            mpv_observe_property(mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
            mpv_observe_property(mpv, 0, "duration", MPV_FORMAT_DOUBLE);
            mpv_observe_property(mpv, 0, "pause", MPV_FORMAT_FLAG);
            mpv_observe_property(mpv, 0, "playlist-pos", MPV_FORMAT_INT64);
            mpv_observe_property(mpv, 0, "media-title", MPV_FORMAT_STRING);
            mpv_observe_property(mpv, 0, "metadata/by-key/artist", MPV_FORMAT_STRING);
            mpv_observe_property(mpv, 0, "metadata/by-key/album", MPV_FORMAT_STRING);
            mpv_observe_property(mpv, 0, "vid", MPV_FORMAT_STRING);

            for(const auto& file : files) {
                command({"loadfile", file.c_str(), "append"});
            }
            command({"playlist-play-index", std::to_string(index).c_str()});
            xmb->set_media_playing(true);
            show_controls();
        }

        void create_image(std::size_t frames) {
            const vk::DeviceSize size = static_cast<vk::DeviceSize>(image_width) * image_height * 4;
            for(auto* buffer : {&drawing, &ready, &showing}) {
                buffer->resize(size);
            }
            const vk::ImageCreateInfo image_info({}, vk::ImageType::e2D, vk::Format::eR8G8B8A8Srgb,
                vk::Extent3D(image_width, image_height, 1), 1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
                vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst);
            std::tie(image, image_memory) = allocator.createImageUnique(image_info,
                vma::AllocationCreateInfo({}, vma::MemoryUsage::eGpuOnly));
            // mpv leaves the fourth byte of each pixel undefined.
            const vk::ComponentMapping solid(vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity,
                vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eOne);
            view = device.createImageViewUnique(vk::ImageViewCreateInfo({}, image.get(), vk::ImageViewType::e2D,
                vk::Format::eR8G8B8A8Srgb, solid, vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
            staging.resize(frames);
            staging_memory.resize(frames);
            for(std::size_t i = 0; i < frames; i++) {
                std::tie(staging[i], staging_memory[i]) = allocator.createBufferUnique(
                    vk::BufferCreateInfo({}, size, vk::BufferUsageFlagBits::eTransferSrc),
                    vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
            }
        }

        // The only thing this thread may call is the render API.
        void draw_loop() {
            while(true) {
                {
                    std::unique_lock l(lock);
                    wake.wait(l, [this] { return due || quit; });
                    if(quit) {
                        return;
                    }
                    due = false;
                }
                if(!(mpv_render_context_update(render_context) & MPV_RENDER_UPDATE_FRAME)) {
                    continue;
                }
                std::array<int, 2> size{static_cast<int>(image_width), static_cast<int>(image_height)};
                std::size_t stride = static_cast<std::size_t>(image_width) * 4;
                std::array<mpv_render_param, 5> params{{
                    {MPV_RENDER_PARAM_SW_SIZE, size.data()},
                    {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char*>("rgb0")},
                    {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                    {MPV_RENDER_PARAM_SW_POINTER, drawing.data()},
                    {MPV_RENDER_PARAM_INVALID, nullptr},
                }};
                if(mpv_render_context_render(render_context, params.data()) < 0) {
                    continue;
                }
                std::lock_guard l(lock);
                std::swap(drawing, ready);
                fresh = true;
            }
        }

        void on_property(const mpv_event_property& p) {
            const std::string_view name = p.name;
            const bool known = p.format != MPV_FORMAT_NONE && p.data;
            const auto string = [&] { return known ? std::string{*static_cast<char**>(p.data)} : std::string{}; };
            if(name == "time-pos") {
                position = known ? *static_cast<double*>(p.data) : 0.0;
            } else if(name == "duration") {
                duration = known ? *static_cast<double*>(p.data) : 0.0;
            } else if(name == "pause") {
                paused = known && *static_cast<int*>(p.data) != 0;
            } else if(name == "media-title") {
                title = string();
            } else if(name == "metadata/by-key/artist") {
                artist = string();
            } else if(name == "metadata/by-key/album") {
                album = string();
            } else if(name == "vid") {
                has_art = known && string() != "no";
            } else if(name == "playlist-pos" && known) {
                const auto at = *static_cast<int64_t*>(p.data);
                if(at >= 0) {
                    index = static_cast<std::size_t>(at);
                    begun = true;
                } else if(begun) {
                    finished = true; // ran off the end of the list
                }
            }
        }

        void render_music(dreamrender::gui_renderer& renderer) {
            constexpr float side = 0.36f; // of the screen's height
            const float width = side / renderer.aspect_ratio;
            const glm::vec2 at{0.14f, 0.5f - side / 2.0f};
            if(has_art && has_picture) {
                renderer.draw_image(view.get(), at.x, at.y, side, side);
            } else if(no_art.loaded) {
                renderer.draw_image(no_art.imageView.get(), at.x, at.y, side, side);
            }
            const float x = at.x + width + 0.035f;
            constexpr glm::vec4 dim{1.0f, 1.0f, 1.0f, 0.75f};
            renderer.draw_text(title, x, 0.40f, 0.055f);
            renderer.draw_text(artist, x, 0.48f, 0.04f, dim);
            renderer.draw_text(album, x, 0.54f, 0.04f, dim);
            if(files.size() > 1) {
                renderer.draw_text(std::to_string(index + 1) + " / " + std::to_string(files.size()), x, 0.62f, 0.035f, dim);
            }
        }

        void render_progress(dreamrender::gui_renderer& renderer) {
            constexpr glm::vec2 at{0.14f, 0.775f};
            constexpr glm::vec2 size{0.72f, 0.006f};
            const float done = duration > 0.0 ? static_cast<float>(std::clamp(position / duration, 0.0, 1.0)) : 0.0f;
            if(!music) { // legible over a bright picture
                renderer.draw_rect(glm::vec2(0.0f, 0.64f), glm::vec2(1.0f, 0.36f), glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));
            }
            renderer.draw_rect(at, size, glm::vec4(1.0f, 1.0f, 1.0f, 0.25f));
            renderer.draw_rect(at, glm::vec2(size.x * done, size.y), glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));
            renderer.draw_text(time_text(position) + " / " + time_text(duration), at.x, at.y - 0.05f, 0.035f);
            if(!music) {
                renderer.draw_text(title, at.x, at.y - 0.105f, 0.045f);
            }
        }

        static std::string time_text(double seconds) {
            const auto total = static_cast<long>(std::max(seconds, 0.0));
            const auto two = [](long n) { return (n < 10 ? "0" : "") + std::to_string(n); };
            const long hours = total / 3600;
            return (hours ? std::to_string(hours) + ":" + two(total / 60 % 60) : std::to_string(total / 60))
                + ":" + two(total % 60);
        }

        void show_options() {
            const auto track = [this](const char* property) {
                const auto value = text(property);
                return value.empty() || value == "no" ? std::string{"Off"_()} : value;
            };
            shell_ref->emplace_overlay<app::choice_overlay>(std::vector<std::string>{
                paused ? "Play"_() : "Pause"_(),
                "Play from Beginning"_(),
                std::string{"Audio Track: "_()} + track("aid"),
                std::string{"Subtitles: "_()} + track("sid"),
            }, 0, [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                if(alive.expired()) {
                    return; // the film ended while the list was open
                }
                switch(choice) {
                    case 0: command({"cycle", "pause"}); break;
                    case 1: command({"seek", "0", "absolute"}); break;
                    case 2: command({"cycle", "aid"}); break;
                    case 3: command({"cycle", "sid"}); break;
                    default: break;
                }
            });
        }

        void show_controls() { controls_until = clock::now() + controls_linger; }
        [[nodiscard]] bool controls_visible() const { return paused || clock::now() < controls_until; }

        result fail(shell* xmb, const std::string& why) {
            xmb->emplace_overlay<app::message_overlay>(
                music ? "Failed to play music"_() : "Failed to open video"_(),
                files[std::min(index, files.size() - 1)].filename().string() + (why.empty() ? "" : "\n" + why),
                std::vector<std::string>{"OK"_()});
            return result::close;
        }

        static void check(int status) {
            if(status < 0) {
                throw std::runtime_error(mpv_error_string(status));
            }
        }
        void option(const char* name, const char* value) { check(mpv_set_option_string(mpv, name, value)); }
        void command(std::initializer_list<const char*> words) {
            std::vector<const char*> args(words);
            args.push_back(nullptr);
            if(const int status = mpv_command_async(mpv, 0, args.data()); status < 0) {
                spdlog::warn("Player: {} failed: {}", args[0], mpv_error_string(status));
            }
        }
        std::string text(const char* property) {
            char* value = mpv_get_property_string(mpv, property);
            std::string copy = value ? value : "";
            mpv_free(value);
            return copy;
        }

        vk::Device device;
        vma::Allocator allocator;
        const bool music;
        const std::vector<std::filesystem::path> files;
        std::size_t index = 0;
        shell* shell_ref = nullptr;

        mpv_handle* mpv = nullptr;
        mpv_render_context* render_context = nullptr;
        std::thread drawer;
        std::mutex lock; // guards the four below, and which buffer is `ready`
        std::condition_variable wake;
        bool due = false;
        bool quit = false;
        bool fresh = false;
        std::vector<uint8_t> drawing, ready, showing;

        vma::UniqueImage image;
        vma::UniqueAllocation image_memory;
        vk::UniqueImageView view;
        std::vector<vma::UniqueBuffer> staging;
        std::vector<vma::UniqueAllocation> staging_memory;
        dreamrender::texture no_art;
        bool has_picture = false;
        bool has_art = false;

        double position = 0.0;
        double duration = 0.0;
        bool paused = false;
        bool begun = false;
        bool finished = false;
        bool ever_loaded = false;
        std::string title, artist, album, error;
        clock::time_point controls_until{};
        std::shared_ptr<bool> exists = std::make_shared<bool>(true);
};

namespace {
const inline register_program<media_player> media_player_program{
    "media_player",
    {
        "video/mp4", "video/x-matroska", "video/x-msvideo", "video/quicktime", "video/webm", "video/mpeg",
        "video/x-ms-wmv", "video/x-flv", "video/mp2t",
        "audio/mpeg", "audio/wav", "audio/ogg", "audio/opus", "audio/flac", "audio/mp4", "audio/aac",
        "audio/x-ms-wma", "audio/aiff",
    },
    {}
};
}

}

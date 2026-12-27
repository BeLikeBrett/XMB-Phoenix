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
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <future>
#include <map>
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
import :control_panel;
import :media_art;
import phoenix.app;

namespace programs {

using namespace app;
using namespace mfk::i18n::literals;

/*
 * The video player is the console's: its control panel, its status icons and its
 * speeds (`videoplayer_plugin.rco`, docs/MEDIA.md). Two things are ours. Left and
 * right jump 15 seconds, which is the panel's Instant Replay and Advance; the
 * console has fast reverse and forward there as well as on L2 and R2. And (down)
 * opens Scene Search without the way through the panel.
 *
 * Plays films and music through libmpv, which brings what a player is made of:
 * sound, sync, hardware decoding, seeking, subtitles, cover art.
 *
 * mpv draws into plain memory on a thread of its own, at the size it is shown,
 * and the shell uploads the newest finished picture. The shell never waits for
 * a decoder, so a stutter in the film is not a stutter in the menus.
 */
export class media_player : public component, public action_receiver, public event_receiver, public mouse_receiver
{
        using clock = std::chrono::steady_clock;
        static constexpr double jump = 15.0;
        static constexpr std::array<double, 5> speeds{1.0, 1.5, 10.0, 30.0, 120.0};
        static constexpr std::array<double, 8> intervals{2, 5, 10, 30, 60, 120, 300, 600};
        static constexpr auto controls_linger = std::chrono::seconds(4);
        static constexpr uint32_t art_size = 720;

    public:
        media_player(std::filesystem::path path, dreamrender::resource_loader& loader)
            : device(loader.getDevice()), allocator(loader.getAllocator()),
              music(mime_type_for(path).starts_with("audio/")),
              files(siblings_of(path, music ? "audio/" : "video/")),
              loader(&loader),
              no_art(loader.getDevice(), loader.getAllocator()),
              panel(loader, "video", {"scene_search", "audio", "subtitle", "volume", "screen_mode", "change_icon", "delete", "display",
                  "prev", "next", "search_b", "search_f", "play", "pause", "stop", "flash_b", "flash_f", "slow_f", "step_b", "step", "repeat"},
                  {"key_l1", "key_r1", "key_l2", "key_r2", "key_select", "key_start", "i_flash_b", "i_flash_f", "i_search_b", "i_search_f",
                   "i_15", "i_10", "i_30", "i_120", "i_f15", "i_f30", "i_f45", "i_f60", "i_f75", "i_f90", "i_f105", "i_f120", "i_f135",
                   "i_f150", "i_f165", "i_f180"}),
              bar_art{load("bar"), load("bar_in"), load("under"), load("upper")}
        {
            panel.at = {1, 4};
            index = static_cast<std::size_t>(std::ranges::find(files, path) - files.begin());
            loader.loadTexture(&no_art, config::CONFIG.asset_directory / "icons/icon_files_music.png");
        }

        ~media_player() override {
            leave_file(false);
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
            device.waitIdle();      // a frame in flight may still be drawing any of it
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
                    enter_file();
                    spdlog::info("Player: playing {}", text("path"));
                }
                if(event->event_id == MPV_EVENT_END_FILE) {
                    const auto* end = static_cast<const mpv_event_end_file*>(event->data);
                    leave_file(end->reason == MPV_END_FILE_REASON_EOF);
                    if(end->reason == MPV_END_FILE_REASON_ERROR) {
                        error = mpv_error_string(end->error);
                        spdlog::error("Player: {}", error);
                    }
                    // One video and back to the list, as on the console; songs go on.
                    if(!music && end->reason == MPV_END_FILE_REASON_EOF) {
                        return result::close;
                    }
                    if(!music && end->reason == MPV_END_FILE_REASON_ERROR) {
                        return fail(xmb, error);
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
            const auto now = clock::now();
            const float dt = std::min(0.1f, std::chrono::duration<float>(now - ticked).count());
            ticked = now;
            panel.tick(dt);
            strip.tick(dt);
            search_on(now);
            look_after_scenes(now);
            controls += ((controls_visible() ? 1.0f : 0.0f) - controls)*(1.0f - std::exp(-dt/0.06f));
            if(icon_made.valid() && icon_made.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                const bool done = icon_made.get();
                panel.note("change_icon", done ? "The icon has been changed."_() : "The icon could not be created."_());
                if(done) {
                    note_change();
                }
            }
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
                    renderer.draw_image(view.get(), 0.0f, 0.0f, static_cast<float>(renderer.aspect_ratio), 1.0f);
                }
            }
            if(music) {
                render_progress(renderer);
                const std::string play = paused ? "Play"_() : "Pause"_(), before = "Previous"_(), after = "Next"_(), leave = "Back"_();
                render_controller_buttons(xmb, renderer, std::array{
                    std::pair{action::ok, std::string_view{play}},
                    std::pair{action::page_left, std::string_view{before}},
                    std::pair{action::page_right, std::string_view{after}},
                    std::pair{action::cancel, std::string_view{leave}},
                });
                return;
            }
            render_video(renderer, xmb);
        }

        result on_action(action action) override {
            if(action == action::cancel && !panel.open && !strip.open) {
                return result::close;
            }
            if(!mpv) {
                return result::unsupported;
            }
            if(!music) {
                return on_video_action(action);
            }
            switch(action) {
                case action::ok:
                case action::start_button:
                    command({"cycle", "pause"});
                    return result::success | result::ok_sound;
                case action::left: return seek_by(-jump);
                case action::right: return seek_by(jump);
                case action::page_left: return step(-1);
                case action::page_right: return step(1);
                case action::options:
                    show_music_options();
                    return result::success;
                default:
                    return result::unsupported;
            }
        }

        result on_mouse_move(float, float) override {
            show_controls();
            return result::success;
        }
        result on_event(const event& event) override {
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
            option("volume-max", "150");     // the console goes four steps above normal too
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
                if(known && !seen_file.empty()) {
                    seen_at = position;
                    duration_seen = duration;
                }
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
            renderer.draw_rect(at, size, glm::vec4(1.0f, 1.0f, 1.0f, 0.25f));
            renderer.draw_rect(at, glm::vec2(size.x * done(), size.y), glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));
            renderer.draw_text(time_text(position) + " / " + time_text(duration), at.x, at.y - 0.05f, 0.035f);
        }
        [[nodiscard]] float done() const {
            return duration > 0.0 ? static_cast<float>(std::clamp(position / duration, 0.0, 1.0)) : 0.0f;
        }
        static std::string time_text(double seconds) { return media_art::time_text(seconds); }

        // ---- the video player

        void render_video(dreamrender::gui_renderer& renderer, shell* xmb) {
            const float aspect = static_cast<float>(renderer.aspect_ratio);
            const float k = controls*(1.0f - strip.shown());
            if(k > 0.004f) {
                const glm::vec4 light(1.0f, 1.0f, 1.0f, k);
                // Sony's shades along both edges, 200 lines high
                renderer.draw_image(*bar_art[3], 0.0f, 0.0f, aspect, 0.185f, light);
                const float up = panel.shown()*0.215f, y = 0.850f - up;
                renderer.draw_image(*bar_art[2], 0.0f, 0.785f - up, aspect, 0.215f + up, light);
                constexpr float scale = 0.040f, x = 0.05f, wide = 0.90f, high = 20.0f/1080.0f;
                const std::string place = files.size() > 1 ? std::to_string(index + 1) + " / " + std::to_string(files.size()) : std::string{};
                const float place_w = renderer.measure_text(place, scale).x;
                renderer.draw_text(control_panel::shortened(renderer, name(), scale, wide - place_w - 0.03f), x, 0.045f, scale, light);
                renderer.draw_text(place, x + wide - place_w, 0.045f, scale, glm::vec4(1.0f, 1.0f, 1.0f, 0.75f*k));
                renderer.draw_image_hslice(*bar_art[0], x, y, wide, high, 0.4f, light);
                if(done() > 0.0f) {
                    renderer.draw_image_hslice(*bar_art[1], x, y, std::max(wide*done(), high/aspect), high, 0.4f, light);
                }
                const std::string now = time_text(position), whole = time_text(duration);
                renderer.draw_text(now, x, y - 0.042f, scale, light);
                renderer.draw_text(whole, x + wide - renderer.measure_text(whole, scale).x, y - 0.042f, scale, light);
            }
            render_status(renderer, aspect);
            panel.render_note(renderer);
            strip.render(renderer, scene_count(), [this](std::size_t i) {
                const auto it = scenes.find(i);
                return picture_strip::cell{it != scenes.end() ? it->second.texture.get() : nullptr, time_text(static_cast<double>(i)*interval())};
            }, "Scene Search"_(), interval() >= 60.0 ? std::to_string(static_cast<int>(interval()/60.0)) + " " + "min."_()
                : std::to_string(static_cast<int>(interval())) + " " + "sec."_());
            panel.render(renderer, buttons());
            if(strip.open) {
                const std::string pick = "Play"_(), leave = "Back"_(), span = "Interval"_();
                render_controller_buttons(xmb, renderer, std::array{std::pair{action::ok, std::string_view{pick}},
                    std::pair{action::up, std::string_view{span}}, std::pair{action::cancel, std::string_view{leave}}});
            } else if(!panel.open && controls_visible()) {
                const std::string play = paused || searching ? "Play"_() : "Pause"_(), scene = "Scene Search"_(),
                    more = "Control Panel"_(), leave = "Back"_();
                render_controller_buttons(xmb, renderer, std::array{std::pair{action::ok, std::string_view{play}},
                    std::pair{action::down, std::string_view{scene}}, std::pair{action::options, std::string_view{more}},
                    std::pair{action::cancel, std::string_view{leave}}});
            }
        }
        /* What it is doing other than playing, top left, in the console's own signs. */
        void render_status(dreamrender::gui_renderer& renderer, float aspect) {
            const float x = 0.085f, y = 0.165f;
            const auto pair = [&](const std::string& sign, const std::string& number, float k) {
                panel.draw_art(renderer, sign, x, y, k);
                panel.draw_art(renderer, number, x + 0.072f/aspect, y, k);
            };
            if(searching != 0) {
                constexpr std::array names{"", "i_15", "i_10", "i_30", "i_120"};
                pair(searching < 0 ? "i_search_b" : "i_search_f", names[static_cast<std::size_t>(std::abs(searching))], 1.0f);
                return;
            }
            const float t = std::chrono::duration<float>(clock::now() - jumped_at).count();
            if(const float k = std::clamp((1.2f - t)/0.3f, 0.0f, 1.0f); jumped != 0 && k > 0.0f) {
                pair(jumped < 0 ? "i_flash_b" : "i_flash_f", "i_f" + std::to_string(std::min(180, std::abs(jumped))), k);
            }
        }

        result on_video_action(action a) {
            if(a == action::cancel) {       // only reached with something open
                panel.open = strip.open = false;
                return result::success;
            }
            show_controls();
            if(strip.open) {
                return on_strip_action(a);
            }
            switch(a) {
                case action::options:
                    panel.open = !panel.open;
                    if(panel.open) {
                        panel.at = {1, paused || searching != 0 ? 4 : 5};       // Play or Pause, whichever it can do
                    }
                    return result::success | result::ok_sound;
                case action::start_button: return play_or_pause();
                case action::page_left: return step(-1);
                case action::page_right: return step(1);
                case action::l2: return search(-1);
                case action::r2: return search(1);
                case action::select_button: return toggle_display();
                default: break;
            }
            if(panel.open) {
                return panel.on_action(a, buttons());
            }
            switch(a) {
                case action::ok: return play_or_pause();
                case action::left: return flash(-1);
                case action::right: return flash(1);
                case action::down: return open_scenes();
                case action::up: return result::success;       // the bar once more
                default: return result::unsupported;
            }
        }
        result on_strip_action(action a) {
            const auto move = [this](std::ptrdiff_t by) {
                const auto to = std::clamp<std::ptrdiff_t>(static_cast<std::ptrdiff_t>(strip.at) + by, 0, static_cast<std::ptrdiff_t>(scene_count()) - 1);
                if(to == static_cast<std::ptrdiff_t>(strip.at)) {
                    return result::unsupported | result::error_rumble;
                }
                strip.at = static_cast<std::size_t>(to);
                return result::success;
            };
            switch(a) {
                case action::left: return move(-1);
                case action::right: return move(1);
                case action::page_left: return move(-10);
                case action::page_right: return move(10);
                case action::up:
                case action::down: {        // the console's: the time between two pictures
                    const auto to = interval_at + (a == action::up ? 1 : static_cast<std::size_t>(-1));
                    if(to >= intervals.size() || intervals[to]*2.0 > duration) {
                        return result::unsupported | result::error_rumble;
                    }
                    const double here = static_cast<double>(strip.at)*interval();
                    interval_at = to;
                    drop_scenes();
                    strip.at = std::min(scene_count() - 1, static_cast<std::size_t>(std::lround(here/interval())));
                    return result::success;
                }
                case action::ok: {
                    const double to = static_cast<double>(strip.at)*interval();
                    strip.open = false;
                    end_search();
                    command({"seek", std::to_string(to).c_str(), "absolute+exact"});
                    command({"set", "pause", "no"});
                    return result::success | result::ok_sound;
                }
                default: return result::unsupported;
            }
        }

        control_panel::rows buttons() {
            const auto did = result::success | result::ok_sound;
            const bool still = paused && searching == 0;
            return {
                {{"scene_search", "Scene Search"_(), [this] { panel.open = false; return open_scenes(); }, duration >= 4.0},
                 {"audio", "Audio Options"_(), [this] { return choose_track("audio", "aid"); }},
                 {"subtitle", "Subtitle Options"_(), [this] { return choose_track("sub", "sid"); }},
                 {"volume", "Volume Control"_(), [this] { return choose_volume(); }},
                 {"screen_mode", "Screen Mode"_(), [this, did] {
                    mode = (mode + 1)%3;
                    command({"set", "keepaspect", mode == 2 ? "no" : "yes"});
                    command({"set", "panscan", mode == 1 ? "1" : "0"});
                    panel.note("screen_mode", std::array{"Normal"_(), "Zoom"_(), "Full Screen"_()}[static_cast<std::size_t>(mode)]);
                    return did;
                 }},
                 {"change_icon", "Change Icon"_(), [this, did] {
                    if(!icon_made.valid()) {
                        icon_made = std::async(std::launch::async, [file = files[index], at = position] { return media_art::set_icon(file, at); });
                    }
                    return did;
                 }, !icon_made.valid()},
                 {"delete", "Delete"_(), [this, did] { ask_delete(); return did; }},
                 {"display", "Display"_(), [this] { return toggle_display(); }, true, "key_select"}},
                {{"prev", position > 3.0 || index == 0 ? "Return to Beginning"_() : "Previous"_(), [this] { return step(-1); }, true, "key_l1"},
                 {"next", "Next"_(), [this] { return step(1); }, index + 1 < files.size(), "key_r1"},
                 {"search_b", "Fast Reverse"_(), [this] { return search(-1); }, true, "key_l2"},
                 {"search_f", "Fast Forward"_(), [this] { return search(1); }, true, "key_r2"},
                 {"play", "Play"_(), [this] { return play_or_pause(); }, paused || searching != 0, "key_start"},
                 {"pause", "Pause"_(), [this] { return play_or_pause(); }, !paused && searching == 0, "key_start"},
                 {"stop", "Stop"_(), [] { return result::close | result::cancel_sound; }}},
                {{"flash_b", "Instant Replay"_(), [this] { return flash(-1); }},
                 {"flash_f", "Instant Advance"_(), [this] { return flash(1); }},
                 {"slow_f", "Slow (Forward)"_(), [this, did] {
                    end_search();
                    slow = !slow;
                    command({"set", "speed", slow ? "0.5" : "1"});
                    command({"set", "pause", "no"});
                    panel.note("slow_f", slow ? "Slow (Forward)"_() : "Play"_());
                    return did;
                 }},
                 {"step_b", "Frame Reverse"_(), [this] { command({"frame-back-step"}); return result::success; }, still},
                 {"step", "Frame Advance"_(), [this] { command({"frame-step"}); return result::success; }, still},
                 {"repeat", "Repeat"_(), [this, did] {
                    repeat = !repeat;
                    command({"set", "loop-file", repeat ? "inf" : "no"});
                    panel.note("repeat", repeat ? "Repeat On"_() : "Repeat Off"_());
                    return did;
                 }}},
            };
        }

        result play_or_pause() {
            if(searching != 0) {
                end_search();
                command({"set", "pause", "no"});
                return result::success | result::ok_sound;
            }
            if(slow) {
                slow = false;
                command({"set", "speed", "1"});
            }
            command({"cycle", "pause"});
            return result::success | result::ok_sound;
        }
        result seek_by(double seconds) {
            show_controls();
            command({"seek", std::to_string(seconds).c_str(), "relative+exact"});
            return result::success;
        }
        /* Instant Replay and Advance. Pressed again soon, the sign counts on, up to
         * the 180 there is art for. */
        result flash(int way) {
            const auto now = clock::now();
            const bool on = jumped*way > 0 && now - jumped_at < std::chrono::milliseconds(1200);
            jumped = (on ? jumped : 0) + way*static_cast<int>(jump);
            jumped_at = now;
            end_search();
            return seek_by(way*jump);
        }
        /* Each press one speed faster, the other way round slower, as on the console. */
        result search(int way) {
            if(duration <= 0.0) {
                return result::unsupported | result::error_rumble;
            }
            const int most = static_cast<int>(speeds.size()) - 1;
            int next = searching*way < 0 ? way : searching == way*most ? searching : searching + way;
            if(next == -1) {
                next = -2;      // mpv has no ×1.5 backwards
            }
            const bool started = searching == 0;
            if(next != 1 && (started || searching == 1)) {
                searched = position;
                command({"set", "speed", "1"});
                command({"set", "pause", "yes"});       // silence, and only the frames asked for
            }
            if(next == 1) {
                command({"set", "speed", "1.5"});
                command({"set", "pause", "no"});
            }
            slow = false;
            searching = next;
            searched_at = clock::now();
            show_controls();
            return result::success;
        }
        void search_on(clock::time_point now) {
            if(searching == 0 || searching == 1 || now - searched_at < std::chrono::milliseconds(150)) {
                return;
            }
            const double passed = std::chrono::duration<double>(now - searched_at).count();
            searched_at = now;
            searched += passed*speeds[static_cast<std::size_t>(std::abs(searching))]*(searching < 0 ? -1.0 : 1.0);
            show_controls();
            const bool end = searched <= 0.0 || searched >= duration - 1.0;
            searched = std::clamp(searched, 0.0, std::max(0.0, duration - 1.0));
            command({"seek", std::to_string(searched).c_str(), "absolute+keyframes"});
            if(end) {
                end_search();
                command({"set", "pause", "no"});
            }
        }
        void end_search() {
            if(searching != 0) {
                searching = 0;
                command({"set", "speed", "1"});
            }
        }
        /* As every player does it: back to the start first, then back a file. */
        result step(int by) {
            show_controls();
            if(by < 0 && (position > 3.0 || index == 0)) {
                end_search();
                command({"seek", "0", "absolute"});
                return result::success;
            }
            if(by > 0 && index + 1 >= files.size()) {
                return result::unsupported | result::error_rumble;
            }
            end_search();
            command({by < 0 ? "playlist-prev" : "playlist-next"});
            return result::success;
        }
        result toggle_display() {
            display = !display;
            controls_until = {};
            return result::success;
        }

        result choose_track(const std::string& type, const char* property) {
            struct found { std::string id, name; };
            std::vector<found> tracks;
            const std::string count = text("track-list/count");
            unsigned int chosen = 0;
            if(type == "sub") {
                tracks.push_back({"no", "Off"_()});
            }
            for(int i = 0; i < std::atoi(count.c_str()); i++) {
                const std::string at = "track-list/" + std::to_string(i) + "/";
                if(text((at + "type").c_str()) != type) {
                    continue;
                }
                const auto lang = text((at + "lang").c_str()), label = text((at + "title").c_str());
                if(text((at + "selected").c_str()) == "yes") {
                    chosen = static_cast<unsigned int>(tracks.size());
                }
                const auto id = text((at + "id").c_str());
                tracks.push_back({id, label.empty() ? lang.empty() ? id : lang : lang.empty() ? label : label + " (" + lang + ")"});
            }
            if(tracks.size() < (type == "sub" ? 2u : 1u)) {
                panel.note(type == "sub" ? "subtitle" : "audio",
                    type == "sub" ? "There are no subtitle options available."_() : "There is no audio."_());
                return result::unsupported | result::error_rumble;
            }
            std::vector<std::string> names;
            for(const auto& t : tracks) { names.push_back(t.name); }
            shell_ref->emplace_overlay<app::choice_overlay>(names, chosen,
                [this, tracks, property, alive = std::weak_ptr{exists}](unsigned int choice) {
                    if(!alive.expired() && choice < tracks.size()) {
                        command({"set", property, tracks[choice].id.c_str()});
                    }
                });
            return result::success;
        }
        /* The console's nine levels. */
        result choose_volume() {
            std::vector<std::string> names;
            for(int level = 4; level >= -4; level--) { names.push_back((level > 0 ? "+" : "") + std::to_string(level)); }
            shell_ref->emplace_overlay<app::choice_overlay>(names, static_cast<unsigned int>(4 - volume),
                [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                    if(!alive.expired()) {
                        volume = 4 - static_cast<int>(choice);
                        command({"set", "volume", std::to_string(100 + volume*(volume < 0 ? 20 : 12)).c_str()});
                    }
                });
            return result::success;
        }
        void ask_delete() {
            panel.open = false;
            command({"set", "pause", "yes"});
            shell_ref->emplace_overlay<app::message_overlay>("Delete"_(),
                "The title that is currently playing will be moved to the trash.\nAre you sure you want to continue?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                    if(choice != 0 || alive.expired()) {
                        return;
                    }
                    if(move_to_trash(files[index])) {
                        seen_at = 0.0;
                        finished = true;
                    } else {
                        panel.note("delete", "An error occurred during the delete operation."_());
                    }
                }, true, [] {}, 1);     // starts on No
        }

        // ---- where one was

        void enter_file() {
            const auto path = text("path");
            if(const auto it = std::ranges::find(files, std::filesystem::path{path}); it != files.end()) {
                index = static_cast<std::size_t>(it - files.begin());
            }
            seen_file = files[index];
            seen_at = 0.0;
            note_viewed(files[index]);
            drop_scenes();
            scene_source.reset();
            strip.open = false;
            if(music) {
                return;
            }
            if(const double at = media_art::place_in(files[index]); at > 0.0) {
                spdlog::info("Player: Resuming at {}", time_text(at));
                command({"seek", std::to_string(at).c_str(), "absolute+exact"});
                panel.note("play", "Resumed at"_() + std::string{" "} + time_text(at));
            }
        }
        void leave_file(bool ended) {
            if(music || seen_file.empty()) {
                return;
            }
            const bool worth = !ended && seen_at > 20.0 && seen_at < duration_seen - std::max(10.0, 0.03*duration_seen);
            if(worth || media_art::place_in(seen_file) > 0.0) {
                media_art::remember_place(seen_file, worth ? seen_at : 0.0);
            }
            seen_file.clear();
        }

        // ---- Scene Search

        struct shown_scene { std::shared_ptr<media_art::scene> wanted; std::shared_ptr<dreamrender::texture> texture; };
        [[nodiscard]] double interval() const { return intervals[interval_at]; }
        [[nodiscard]] std::size_t scene_count() const { return static_cast<std::size_t>(std::max(0.0, duration)/interval()) + 1; }
        result open_scenes() {
            if(duration < 4.0) {
                return result::unsupported | result::error_rumble;
            }
            end_search();
            interval_at = 0;
            while(interval_at + 1 < intervals.size() && duration/interval() > 30.0) { interval_at++; }
            drop_scenes();
            strip.at = std::min(scene_count() - 1, static_cast<std::size_t>(position/interval()));
            strip.open = true;
            panel.open = false;
            return result::success | result::ok_sound;
        }
        void drop_scenes() {
            for(auto& s : scenes) { retired.emplace_back(clock::now(), std::move(s.second.texture)); }
            scenes.clear();
        }
        void look_after_scenes(clock::time_point now) {
            std::erase_if(retired, [&](const auto& r) { return now - r.first > std::chrono::seconds(1); });
            if(!strip.open) {
                return;
            }
            if(!scene_source) {
                scene_source = std::make_unique<media_art::scene_reader>(files[index]);
            }
            constexpr std::size_t reach = picture_strip::reach + 3;
            for(std::size_t away = reach + 1; away-- > 0;) {
                for(const std::size_t i : {strip.at - away, strip.at + away}) {
                    if(i >= scene_count()) {
                        continue;       // below 0 it wraps to far above
                    }
                    auto& s = scenes[i];
                    if(!s.wanted) {
                        s.wanted = scene_source->request(static_cast<double>(i)*interval());
                    } else if(!s.texture && s.wanted->done && !s.wanted->pixels.empty()) {
                        s.texture = std::make_shared<dreamrender::texture>(device, allocator, s.wanted->w, s.wanted->h);
                        loader->loadTexture(s.texture.get(), dreamrender::LoaderFunction{[from = s.wanted](uint8_t* to, std::size_t room) {
                            std::memcpy(to, from->pixels.data(), std::min(room, from->pixels.size()));
                        }});
                    }
                }
            }
            std::erase_if(scenes, [&](auto& s) {
                const bool far = s.first + 2*reach < strip.at || s.first > strip.at + 2*reach;
                if(far && s.second.texture) { retired.emplace_back(now, std::move(s.second.texture)); }
                return far;
            });
        }

        void show_music_options() {
            shell_ref->emplace_overlay<app::choice_overlay>(std::vector<std::string>{
                paused ? "Play"_() : "Pause"_(),
                "Play from Beginning"_(),
            }, 0, [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                if(!alive.expired()) {      // the song may have ended while the list was open
                    choice == 0 ? command({"cycle", "pause"}) : command({"seek", "0", "absolute"});
                }
            });
        }

        [[nodiscard]] std::string name() const { return files[std::min(index, files.size() - 1)].stem().string(); }
        std::shared_ptr<dreamrender::texture> load(const std::string& picture) {
            auto t = std::make_shared<dreamrender::texture>(device, allocator);
            loader->loadTexture(t.get(), config::CONFIG.asset_directory / "icons/video" / (picture + ".png"));
            return t;
        }

        void show_controls() { controls_until = clock::now() + controls_linger; }
        [[nodiscard]] bool controls_visible() const {
            return display || panel.open || paused || searching != 0 || clock::now() < controls_until;
        }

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
        dreamrender::resource_loader* loader;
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
        uint32_t image_width = 0, image_height = 0;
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
        clock::time_point controls_until{}, ticked = clock::now();
        float controls = 0.0f;                  // how far in the bars are

        control_panel panel;
        picture_strip strip;
        std::array<std::shared_ptr<dreamrender::texture>, 4> bar_art;
        bool display = false, slow = false, repeat = false;
        int mode = 0, volume = 0;
        int searching = 0;                      // into `speeds`, below 0 for backwards
        double searched = 0.0;
        clock::time_point searched_at{}, jumped_at{};
        int jumped = 0;                         // seconds, both ways
        std::future<bool> icon_made;
        std::filesystem::path seen_file;        // what leave_file() is to remember, and where
        double seen_at = 0.0, duration_seen = 0.0;

        std::size_t interval_at = 0;
        std::unique_ptr<media_art::scene_reader> scene_source;
        std::map<std::size_t, shown_scene> scenes;
        std::vector<std::pair<clock::time_point, std::shared_ptr<dreamrender::texture>>> retired;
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

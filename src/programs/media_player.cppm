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
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module phoenix.app:media_player;

import dreamrender;
import glm;
import spdlog;
import vulkan_hpp;
import vma;
import i18n;
import phoenix.config;
import phoenix.playback;
import phoenix.utils;
import :component;
import :programs;
import :choice_overlay;
import :message_overlay;
import :media_art;
import :main_menu;
import phoenix.app;

namespace programs {

using namespace app;
using namespace mfk::i18n::literals;

/*
 * Films and songs. One screen, one bar and no modes (docs/MEDIA.md):
 *
 *   left, right      ten seconds; held, the place runs, faster the longer
 *   right stick      the same, as fast as it is pushed
 *   mouse            press or drag anywhere on the bar
 *
 * All three move the one place, `playback::position()`, which is where the line is
 * from the moment of the press. While it runs the film shows the nearest picture
 * that is quick to reach; let go, it plays from exactly there.
 *
 * The bar is Sony's, the way it works is not.
 */
export class media_player : public component, public action_receiver, public event_receiver
{
        using clock = std::chrono::steady_clock;
        using strings = std::vector<std::string>;
        static constexpr double tap = 10.0, leap = 60.0;
        static constexpr auto bar_linger = std::chrono::milliseconds(2500);
        static constexpr float bar_x = 0.12f, bar_w = 0.76f, bar_y = 0.855f, bar_h = 14.0f/1080.0f;
        static constexpr std::uint32_t art_size = 720;

    public:
        media_player(std::filesystem::path path, dreamrender::resource_loader& loader)
            : device(loader.getDevice()), allocator(loader.getAllocator()), loader(&loader),
              music(mime_type_for(path).starts_with("audio/")),
              files(siblings_of(path, music ? "audio/" : "video/")),
              first(static_cast<std::size_t>(std::ranges::find(files, path) - files.begin())),
              no_art(load("icon_files_music")), bar(load("video/bar")), bar_in(load("video/bar_in")),
              play_sign(load("video/play")), pause_sign(load("video/pause"))
        {}

        ~media_player() override {
            leave_file(false);
            player.reset();
            device.waitIdle();      // a frame in flight may still be drawing any of it
            if(shell_ref) {
                shell_ref->set_media_playing(false);
            }
        }

        result tick(shell* xmb) override {
            if(!player) {
                try {
                    start(xmb);
                } catch(const std::exception& e) {
                    return fail(xmb, e.what());
                }
            }
            for(auto e = player->next_event(); e != playback::event::none; e = player->next_event()) {
                switch(e) {
                    case playback::event::loaded: enter_file(); break;
                    case playback::event::ended:
                        leave_file(true);
                        if(!music) { return result::close; }    // one film and back to the list; songs go on
                        break;
                    case playback::event::failed:
                        if(!music) { return fail(xmb, player->error()); }
                        break;
                    case playback::event::finished:
                        return seen_file.empty() && !player->error().empty() ? fail(xmb, player->error()) : result::close;
                    default: break;
                }
            }
            if(gone) {
                return result::close;
            }
            const auto now = clock::now();
            const float dt = std::min(0.1f, std::chrono::duration<float>(now - ticked).count());
            ticked = now;
            if(resume_at > 0.0 && player->duration() > 0.0) {
                player->seek(resume_at);
                say("Resumed at"_() + std::string{" "} + media_art::time_text(resume_at));
                resume_at = 0.0;
            }
            run(now, dt);
            if(!seen_file.empty() && player->duration() > 0.0) {
                seen_at = player->position();
                seen_length = player->duration();
            }
            shown += ((bar_wanted(now) ? 1.0f : 0.0f) - shown)*(1.0f - std::exp(-dt/0.06f));
            if(icon_made.valid() && icon_made.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                const bool done = icon_made.get();
                say(done ? "The icon has been changed."_() : "The icon could not be created."_());
                if(done) {
                    note_change();
                }
            }
            return result::success;
        }

        void prerender(vk::CommandBuffer cmd, int frame, shell* xmb) override {
            if(!image || frame < 0 || static_cast<std::size_t>(frame) >= staging.size() || !player->take_picture(showing)) {
                return;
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
                render_song(renderer);
            } else {
                renderer.draw_rect(glm::vec2(0.0f), glm::vec2(1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
                if(has_picture) {
                    renderer.draw_image(view.get(), 0.0f, 0.0f, static_cast<float>(renderer.aspect_ratio), 1.0f);
                }
            }
            if(shown <= 0.004f || !player) {
                return;
            }
            if(!music) {
                shade(renderer, 0.0f, 0.20f, 0.60f*shown, 0.0f);
                shade(renderer, 0.60f, 1.0f, 0.0f, 0.80f*shown);
                renderer.draw_text(name(), 0.05f, 0.045f, 0.044f, white(shown));
                if(const auto place = place_in_folder(); !place.empty()) {
                    renderer.draw_text(place, 0.95f - renderer.measure_text(place, 0.040f).x, 0.047f, 0.040f, white(0.75f*shown));
                }
            }
            render_bar(renderer);
            if(bar_wanted(clock::now())) {
                const std::string play = still() ? "Play"_() : "Pause"_(), more = "Options"_(), leave = "Back"_();
                render_controller_buttons(xmb, renderer, std::array{std::pair{action::ok, std::string_view{play}},
                    std::pair{action::options, std::string_view{more}}, std::pair{action::cancel, std::string_view{leave}}});
            }
        }

        result on_event(const event& event) override {
            if(!player) {
                return event.action == action::cancel ? result::close | result::cancel_sound : result::unsupported;
            }
            if(event.get<events::key_up>() || event.get<events::controller_button_up>()) {
                let_go();
                return result::success;
            }
            if(const auto* d = event.get<events::joystick_axis>()) {
                if(d->index == events::logical_joystick_index::right) {
                    // Squared, so a little is slow and all the way is quick.
                    const float push = std::clamp((std::abs(d->x) - 0.2f)/0.8f, 0.0f, 1.0f);
                    stick = std::copysign(push*push, d->x);
                    return result::success;
                }
                if(event.action == action::none) {
                    if(std::abs(d->x) < 0.3f) { let_go(); }
                    return result::success;
                }
            }
            if(const auto* d = event.get<events::mouse_move>()) {
                pointer = {d->x, d->y};
                show_bar();
                return result::success;
            }
            if(const auto* d = event.get<events::mouse_button_down>()) {
                if(d->button != events::logical_mouse_button::left) {
                    return result::unsupported;
                }
                show_bar();
                if(over_bar()) {
                    dragging = true;
                    return result::success;
                }
                return play_or_pause();
            }
            if(event.get<events::mouse_button_up>()) {
                dragging = false;
                return result::success;
            }
            if(const auto* d = event.get<events::mouse_scroll>()) {
                return louder(d->x > 0.0f ? 1 : -1);
            }
            return on_action(event.action);
        }

        result on_action(action a) override {
            if(a == action::cancel) {
                return result::close | result::cancel_sound;
            }
            if(!player || a == action::none) {
                return result::unsupported;
            }
            show_bar();
            switch(a) {
                case action::ok:
                case action::start_button: return play_or_pause();
                case action::left: return press(-1);
                case action::right: return press(1);
                case action::up: return louder(1);
                case action::down: return louder(-1);
                case action::l2: return jump(-leap);
                case action::r2: return jump(leap);
                case action::page_left: return step(-1);
                case action::page_right: return step(1);
                case action::options: return show_options();
                case action::select_button:
                    pinned = !pinned;
                    if(!pinned) { bar_until = {}; }
                    return result::success;
                default: return result::unsupported;
            }
        }

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool covers_background() const override { return !music; }

    private:
        void start(shell* xmb) {
            shell_ref = xmb;
            const auto extent = xmb->get_window()->swapchainExtent;
            image_width = music ? art_size : extent.width;
            image_height = music ? art_size : extent.height;
            create_image(xmb->get_window()->swapchainImageCount);
            player = std::make_unique<playback>(files, first, music, static_cast<int>(image_width), static_cast<int>(image_height));
            player->volume(volume);
            xmb->set_media_playing(true);
            show_bar();
        }
        void create_image(std::size_t frames) {
            const vk::DeviceSize size = static_cast<vk::DeviceSize>(image_width)*image_height*4;
            showing.resize(size);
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

        // ---- where we are

        /* The place running along: held left or right, the stick, or the mouse on the bar. */
        void run(clock::time_point now, float dt) {
            if(held != 0 && now - held_seen > std::chrono::milliseconds(400)) {
                held = 0;
            }
            const double length = player->duration();
            const bool moving = held != 0 || stick != 0.0f || dragging;
            if(!moving || length <= 0.0) {
                if(running) {
                    running = false;
                    player->seek(place);
                    player->pause(was_paused);
                }
                return;
            }
            if(!running) {
                running = true;
                run_since = now;
                place = player->position();
                was_paused = player->paused();
                player->pause(true);        // no shreds of sound on the way
            }
            /* Quickest, the whole of it takes eight seconds. */
            const double quickest = std::max(4.0, length/8.0);
            if(dragging) {
                place = length*std::clamp((pointer.x - bar_x)/bar_w, 0.0f, 1.0f);
            } else if(stick != 0.0f) {
                place += stick*quickest*dt;
            } else {
                const double t = std::chrono::duration<double>(now - run_since).count();
                place += held*std::min(quickest, 12.0*std::exp(1.1*t))*dt;
            }
            place = std::clamp(place, 0.0, std::max(0.0, length - 1.0));
            player->seek(place, true);
            show_bar();
        }
        [[nodiscard]] bool still() const { return running ? was_paused : player->paused(); }
        [[nodiscard]] double position() const { return running ? place : player->position(); }

        /* A press is ten seconds. Pressed again without having come up, it is the shell
         * repeating a button that is held (after 300 ms, then every 50): the place runs. */
        void let_go() {
            held = 0;
            down = false;
        }
        result press(int way) {
            const auto now = clock::now();
            const bool on = down && way == pressed_way && now - pressed_at < std::chrono::milliseconds(400);
            down = true;
            pressed_way = way;
            pressed_at = now;
            if(on) {
                held = way;
                held_seen = now;
                return result::success;
            }
            return jump(way*tap);
        }
        result jump(double by) {
            const double length = player->duration();
            if(length <= 0.0 || running) {
                return result::unsupported;
            }
            const double from = player->position();
            const double to = std::clamp(from + by, 0.0, std::max(0.0, length - 1.0));
            player->seek(to);
            const auto now = clock::now();
            jumped = (jumped*by > 0.0 && now - said_at < std::chrono::milliseconds(1000) ? jumped : 0.0) + by;
            const auto sum = static_cast<int>(std::abs(jumped));
            say((by < 0.0 ? "-" : "+") + (sum < 60 ? std::to_string(sum) + " s" : media_art::time_text(sum)), true);
            return result::success;
        }
        /* As every player does it: back to the start first, then back a file. */
        result step(int by) {
            if(by < 0 && position() > 3.0) {
                player->seek(0.0);
                return result::success;
            }
            return player->step(by) ? result::success : result::unsupported | result::error_rumble;
        }
        result play_or_pause() {
            if(running) {
                was_paused = !was_paused;
            } else {
                player->pause(!player->paused());
            }
            return result::success;
        }
        result louder(int way) {
            volume = std::clamp(volume + way*5, 0, 100);
            player->volume(volume);
            show_bar();
            say("Volume"_() + std::string{" "} + std::to_string(volume));
            return result::success;
        }

        // ---- the list on triangle

        struct choice {
            std::string label;
            std::function<void()> run;
        };
        void choose(std::vector<choice> list, unsigned int at = 0) {
            strings names;
            for(const auto& c : list) { names.push_back(c.label); }
            auto* overlay = shell_ref->emplace_overlay<app::choice_overlay>(names, at,
                [this, list = std::move(list), alive = std::weak_ptr{exists}](unsigned int n) {
                    if(!alive.expired() && n < list.size()) {      // the film may have ended while it was open
                        list[n].run();
                    }
                });
            if(!music) {
                overlay->set_shade(0.65f);
            }
        }
        result show_options() {
            let_go();
            std::vector<choice> list{{"Play from Beginning"_(), [this] { player->seek(0.0); player->pause(false); }}};
            if(music) {
                list.push_back({shuffled ? "Shuffle Off"_() : "Shuffle On"_(), [this] {
                    shuffled = !shuffled;
                    player->shuffle(shuffled);
                    say(shuffled ? "Shuffle On"_() : "Shuffle Off"_());
                }});
                list.push_back({"Repeat"_(), [this] { choose_repeat(); }});
            } else {
                list.push_back({"Subtitle Options"_(), [this] { choose_track("sub", "sid"); }});
                list.push_back({"Audio Options"_(), [this] { choose_track("audio", "aid"); }});
                list.push_back({"Speed"_(), [this] { choose_speed(); }});
                list.push_back({"Screen Mode"_(), [this] { choose_shape(); }});
                list.push_back({repeat ? "Repeat Off"_() : "Repeat On"_(), [this] {
                    repeat = repeat ? 0 : 1;
                    player->set("loop-file", repeat ? "inf" : "no");
                    say(repeat ? "Repeat On"_() : "Repeat Off"_());
                }});
                if(!icon_made.valid()) {
                    list.push_back({"Change Icon"_(), [this] {
                        icon_made = std::async(std::launch::async,
                            [file = files[player->index()], at = position()] { return media_art::set_icon(file, at); });
                    }});
                }
                list.push_back({"Delete"_(), [this] { ask_delete(); }});
            }
            choose(std::move(list));
            return result::success | result::ok_sound;
        }
        void choose_repeat() {
            const auto set = [this](int to, const char* all, const char* one) {
                return [this, to, all, one] {
                    repeat = to;
                    player->set("loop-playlist", all);
                    player->set("loop-file", one);
                };
            };
            choose({{"Off"_(), set(0, "no", "no")}, {"All"_(), set(1, "inf", "no")}, {"This Song"_(), set(2, "no", "inf")}},
                static_cast<unsigned int>(repeat));
        }
        void choose_speed() {
            std::vector<choice> list;
            unsigned int at = 0;
            for(const char* s : {"0.5", "0.75", "1", "1.25", "1.5", "2"}) {
                if(speed == s) { at = static_cast<unsigned int>(list.size()); }
                list.push_back({std::string{s} + "x", [this, s] { speed = s; player->set("speed", s); }});
            }
            choose(std::move(list), at);
        }
        void choose_shape() {
            const auto set = [this](unsigned int to) {
                return [this, to] {
                    shape = to;
                    player->set("keepaspect", to == 2 ? "no" : "yes");
                    player->set("panscan", to == 1 ? "1" : "0");
                };
            };
            choose({{"Normal"_(), set(0)}, {"Zoom"_(), set(1)}, {"Full Screen"_(), set(2)}}, shape);
        }
        void choose_track(const std::string& type, const char* property) {
            std::vector<choice> list;
            unsigned int at = 0;
            const auto add = [&](const std::string& id, std::string label) {
                list.push_back({std::move(label), [this, id, property] { player->set(property, id); }});
            };
            if(type == "sub") {
                add("no", "Off"_());
            }
            const int count = std::atoi(player->get("track-list/count").c_str());
            for(int i = 0; i < count; i++) {
                const auto get = [&](const char* what) { return player->get(("track-list/" + std::to_string(i) + "/" + what).c_str()); };
                if(get("type") != type) {
                    continue;
                }
                if(get("selected") == "yes") {
                    at = static_cast<unsigned int>(list.size());
                }
                const auto id = get("id"), lang = get("lang"), title = get("title");
                add(id, title.empty() ? (lang.empty() ? id : lang) : (lang.empty() ? title : title + " (" + lang + ")"));
            }
            if(list.size() < (type == "sub" ? 2u : 1u)) {
                say(type == "sub" ? "There are no subtitle options available."_() : "There is no audio."_());
                return;
            }
            choose(std::move(list), at);
        }
        void ask_delete() {
            player->pause(true);
            shell_ref->emplace_overlay<app::message_overlay>("Delete"_(),
                "The title that is currently playing will be moved to the trash.\nAre you sure you want to continue?"_(),
                strings{"Yes"_(), "No"_()},
                [this, alive = std::weak_ptr{exists}](unsigned int n) {
                    if(n != 0 || alive.expired()) {
                        return;
                    }
                    if(move_to_trash(files[player->index()])) {
                        media_art::remember_place(seen_file, 0.0);
                        seen_file.clear();
                        gone = true;
                    } else {
                        say("An error occurred during the delete operation."_());
                    }
                }, true, [] {}, 1);     // starts on No
        }

        // ---- where one was

        void enter_file() {
            leave_file(false);
            seen_file = files[player->index()];
            seen_at = seen_length = 0.0;
            let_go();
            dragging = running = false;
            note_viewed(seen_file);
            show_bar();
            if(music) {
                title = player->get("media-title");
                artist = player->get("metadata/by-key/artist");
                album = player->get("metadata/by-key/album");
                const auto cover = player->get("vid");
                has_cover = !cover.empty() && cover != "no";
                const std::filesystem::path after = player->coming_up();
                next_song = after.empty() ? std::string{} : after.stem().string();
                return;
            }
            if(const double at = media_art::place_in(seen_file); at > 0.0) {
                spdlog::info("Player: Resuming at {}", media_art::time_text(at));
                resume_at = at;
            }
        }
        void leave_file(bool ended) {
            if(music || seen_file.empty()) {
                return;
            }
            if(player) {
                spdlog::info("Player: {} pictures were late", player->get("frame-drop-count"));
            }
            const bool worth = !ended && seen_at > 20.0 && seen_at < seen_length - std::max(10.0, 0.03*seen_length);
            if(worth || media_art::place_in(seen_file) > 0.0) {
                media_art::remember_place(seen_file, worth ? seen_at : 0.0);
            }
            seen_file.clear();
        }

        // ---- drawing

        void render_song(dreamrender::gui_renderer& renderer) {
            constexpr float side = 0.42f, y = 0.24f;    // of the screen's height
            if(has_cover && has_picture) {
                renderer.draw_image(view.get(), bar_x, y, side, side);
            } else if(no_art->loaded) {
                renderer.draw_image(*no_art, bar_x, y, side, side);
            }
            const float x = bar_x + side/static_cast<float>(renderer.aspect_ratio) + 0.035f;
            const auto line = [&](const std::string& text, float at, float size, float k) {
                draw_text_shadow(renderer, text, x, at, size, k);
                renderer.draw_text(text, x, at, size, white(k));
            };
            line(title.empty() ? name() : title, 0.33f, 0.062f, 1.0f);
            line(artist, 0.41f, 0.044f, 0.85f);
            line(album, 0.465f, 0.044f, 0.85f);
            if(!next_song.empty()) {
                line("Next"_() + std::string{":  "} + next_song, 0.60f, 0.036f, 0.65f);
            }
        }
        void render_bar(dreamrender::gui_renderer& renderer) {
            const float aspect = static_cast<float>(renderer.aspect_ratio), k = shown;
            const double at = position(), length = player->duration();
            const float done = length > 0.0 ? static_cast<float>(std::clamp(at/length, 0.0, 1.0)) : 0.0f;
            const float middle = bar_y + bar_h*0.5f;
            constexpr float text = 0.040f;

            const auto& sign = still() ? *pause_sign : *play_sign;
            constexpr float sign_side = 58.0f/1080.0f;
            renderer.draw_image(sign, 0.062f, middle - sign_side*0.5f, sign_side, sign_side, white(k));

            renderer.draw_image_hslice(*bar, bar_x, bar_y, bar_w, bar_h, 0.4f, white(k));
            if(done > 0.0f) {
                renderer.draw_image_hslice(*bar_in, bar_x, bar_y, std::max(bar_w*done, bar_h/aspect), bar_h, 0.4f, white(k));
            }
            // The knob, larger while it is being moved
            const float x = bar_x + bar_w*done, r = (running ? 17.0f : 12.0f)/1080.0f;
            dreamrender::simple_renderer::params round{};
            round.border_radius = {0.5f, 0.5f, 0.5f, 0.5f};
            renderer.draw_rect({x - r/aspect, middle - r}, {2.0f*r/aspect, 2.0f*r}, white(k), round);

            // The time stands over the knob and goes along with it.
            const std::string now = media_art::time_text(at), whole = media_art::time_text(length);
            const float size = running ? 0.056f : text, now_w = renderer.measure_text(now, size).x;
            renderer.draw_text(now, std::clamp(x - now_w*0.5f, bar_x, bar_x + bar_w - now_w), bar_y - 0.016f - size, size, white(k));
            renderer.draw_text(whole, bar_x + bar_w + 0.012f, middle - 0.5f*cap_height*text*0.72f + 0.002f, text, white(0.8f*k));

            const float t = std::chrono::duration<float>(clock::now() - said_at).count();
            if(const float s = k*std::clamp((1.8f - t)/0.3f, 0.0f, 1.0f); !said.empty() && s > 0.0f && !running) {
                const float y = music ? 0.735f : 0.745f;
                renderer.draw_text(said, 0.5f - renderer.measure_text(said, 0.046f).x*0.5f, y, 0.046f, white(s));
            }
        }

        /* Black from `top` to `bottom`, as strong as said at either end. */
        static void shade(dreamrender::gui_renderer& renderer, float top, float bottom, float from, float to) {
            using vertex = dreamrender::simple_renderer::vertex_data;
            const glm::vec4 a{0.0f, 0.0f, 0.0f, from}, b{0.0f, 0.0f, 0.0f, to};
            renderer.draw_quad(std::array{vertex{{0.0f, top}, a, {0.0f, 0.0f}}, vertex{{1.0f, top}, a, {1.0f, 0.0f}},
                vertex{{0.0f, bottom}, b, {0.0f, 1.0f}}, vertex{{1.0f, bottom}, b, {1.0f, 1.0f}}});
        }
        static glm::vec4 white(float a) { return {1.0f, 1.0f, 1.0f, a}; }
        [[nodiscard]] std::string name() const { return files[player ? player->index() : first].stem().string(); }
        [[nodiscard]] std::string place_in_folder() const {
            return files.size() > 1 ? std::to_string(player->index() + 1) + " / " + std::to_string(files.size()) : std::string{};
        }
        /* Easier to hit than it is to see. */
        [[nodiscard]] bool over_bar() const {
            return pointer.x > bar_x - 0.015f && pointer.x < bar_x + bar_w + 0.015f && std::abs(pointer.y - bar_y) < 0.045f;
        }
        std::unique_ptr<dreamrender::texture> load(const std::string& picture) {
            auto t = std::make_unique<dreamrender::texture>(device, allocator);
            loader->loadTexture(t.get(), config::CONFIG.asset_directory/"icons"/(picture + ".png"));
            return t;
        }
        void say(std::string what, bool jump = false) {
            said = std::move(what);
            said_at = clock::now();
            if(!jump) { jumped = 0.0; }
            show_bar();
        }
        void show_bar() { bar_until = clock::now() + bar_linger; }
        [[nodiscard]] bool bar_wanted(clock::time_point now) const {
            return music || pinned || running || (player && player->paused()) || now < bar_until;
        }

        result fail(shell* xmb, const std::string& why) {
            xmb->emplace_overlay<app::message_overlay>(
                music ? "Failed to play music"_() : "Failed to open video"_(),
                files[player ? player->index() : first].filename().string() + (why.empty() ? "" : "\n" + why), strings{"OK"_()});
            return result::close;
        }

        vk::Device device;
        vma::Allocator allocator;
        dreamrender::resource_loader* loader;
        const bool music;
        const std::vector<std::filesystem::path> files;
        const std::size_t first;
        const std::unique_ptr<dreamrender::texture> no_art, bar, bar_in, play_sign, pause_sign;
        shell* shell_ref = nullptr;
        std::unique_ptr<playback> player;

        vma::UniqueImage image;
        vma::UniqueAllocation image_memory;
        vk::UniqueImageView view;
        std::vector<vma::UniqueBuffer> staging;
        std::vector<vma::UniqueAllocation> staging_memory;
        std::vector<std::uint8_t> showing;
        std::uint32_t image_width = 0, image_height = 0;
        bool has_picture = false, has_cover = false;
        std::string title, artist, album, next_song;

        // Moving along
        double place = 0.0;             // while `running`
        bool down = false, running = false, was_paused = false, dragging = false;
        clock::time_point run_since{}, held_seen{}, pressed_at{};
        int held = 0, pressed_way = 0;
        float stick = 0.0f;
        glm::vec2 pointer{0.0f};
        double jumped = 0.0;            // what the presses so far add up to

        // The bar and what it says
        clock::time_point bar_until{}, ticked = clock::now(), said_at{};
        float shown = 0.0f;
        bool pinned = false;
        std::string said;

        // Chosen
        static inline int volume = 100;     // stays for the next film
        int repeat = 0;                     // songs: off, all, one
        bool shuffled = false;
        std::string speed = "1";
        unsigned int shape = 0;

        std::future<bool> icon_made;
        bool gone = false;
        std::filesystem::path seen_file;    // what leave_file() is to remember, and where
        double seen_at = 0.0, seen_length = 0.0;
        double resume_at = 0.0;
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

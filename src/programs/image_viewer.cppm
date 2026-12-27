/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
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
#include <ctime>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <sys/stat.h>

export module phoenix.app:image_viewer;

import dreamrender;
import glm;
import spdlog;
import vulkan_hpp;
import i18n;
import phoenix.config;
import phoenix.utils;
import :component;
import :programs;
import :message_overlay;
import :control_panel;
import :media_art;
import phoenix.app;

namespace programs {

using namespace app;
using namespace mfk::i18n::literals;

/*
 * The console's photo viewer: one picture on black, the next fading in over it,
 * and a control panel on (triangle).
 *
 * The panel's buttons, their order in three rows, their art, their names and the
 * controller button each one stands for are Sony's (`photoviewer_plugin.rco`,
 * docs/MEDIA.md). Left out are the ones with nothing behind them here:
 * Trimming, Add to Playlist and Print. The strip of small pictures on (down) and
 * ✕ for a closer look are ours: the console has neither.
 */
export class image_viewer : public component, public action_receiver, public event_receiver,
    public joystick_receiver, public mouse_receiver
{
        using clock = std::chrono::steady_clock;
        using texture_ptr = std::shared_ptr<dreamrender::texture>;
        static constexpr float quarter = 1.5707963f;
        static constexpr float largest = 8.0f;          // times the size it is shown at first
        static constexpr float closer = 2.5f;           // what ✕ goes to
        static constexpr auto bar_linger = std::chrono::milliseconds(2500);

    public:
        image_viewer(std::filesystem::path path, dreamrender::resource_loader& loader)
            : loader(&loader), files(siblings_of(path, "image/")),
              panel(loader, "photo", {"viewmode", "effect_change", "wpaper", "delete", "showinfo", "zoom_in", "zoom_out",
                  "rotate_left", "rotate_right", "cursor_up", "cursor_down", "cursor_left", "cursor_right",
                  "prev", "next", "play", "pause", "stop", "repeat", "slide_speed"},
                  {"key_l1", "key_r1", "key_l2", "key_r2", "key_start", "key_select"}) {
            index = static_cast<std::size_t>(std::ranges::find(files, path) - files.begin());
            if(index >= files.size()) {
                files = {path};
                index = 0;
            }
            fetch(index);
        }
        ~image_viewer() override {
            if(loader) {
                loader->getDevice().waitIdle();     // a frame in flight may still be drawing them
            }
        }
        /* Opened as a slideshow. */
        void start_playing() { show = files.size() > 1 ? slideshow::playing : slideshow::off; }
        image_viewer(const image_viewer&) = delete;
        image_viewer& operator=(const image_viewer&) = delete;

        result tick(shell* xmb) override {
            shell_ref = xmb;
            const auto now = clock::now();
            const float dt = std::min(0.1f, std::chrono::duration<float>(now - ticked).count());
            ticked = now;
            std::erase_if(retired, [&](const auto& r) { return now - r.second > std::chrono::seconds(1); });
            if(files.empty()) {
                return result::close;
            }
            look_after_small(now);
            const auto next = near.find(index);
            const bool whole = next != near.end() && next->second->loaded;
            if(current.texture && current.file == files[index]) {
                if(current.rough && whole) {
                    // Sharp in the place of the small one, without a second fade
                    retired.emplace_back(std::move(current.texture), now);
                    current.texture = next->second;
                    current.rough = false;
                }
            } else if(const auto quick = whole ? next->second : small_of(index); quick) {
                previous = std::move(current);
                previous_drawn = previous.texture != nullptr;
                current = {};
                current.texture = quick;
                current.rough = !whole;
                current.file = files[index];
                current.since = now;
                note_viewed(files[index]);
                facts = dreamrender::read_photo_facts(files[index]);
            }
            // The neighbours, so that turning the page waits for nothing; but not
            // every picture on the way while somebody runs through them.
            if(now - stepped > std::chrono::milliseconds(140)) {
                fetch(index);
                if(current.texture && !current.rough && current.file == files[index]) {
                    if(index + 1 < files.size()) { fetch(index + 1); }
                    if(index > 0) { fetch(index - 1); }
                }
            }
            std::erase_if(near, [&](auto& n) {
                const bool far = n.first + 1 < index || n.first > index + 1;
                if(far) { retired.emplace_back(std::move(n.second), now); }
                return far;
            });
            if(!current.texture) {
                return result::success;
            }
            if(previous_drawn && arrival() >= 1.0f) {
                retired.emplace_back(std::move(previous.texture), now);
                previous = {};
                previous_drawn = false;
            }

            const auto chase = [dt](float& v, float goal, float tau) {
                v += (goal - v)*(1.0f - std::exp(-dt/tau));
                if(std::abs(goal - v) < 0.0005f) { v = goal; }
            };
            // Sticks: the right one zooms, the left one scrolls.
            if(std::abs(right.y) > 0.15f) {
                zoom_by(std::exp(-right.y*1.6f*dt));
            }
            if(std::hypot(left.x, left.y) > 0.15f) {
                current.goal -= left*(0.9f*dt);
            }
            chase(current.zoom, current.zoom_goal, 0.06f);
            chase(current.angle, quarter*static_cast<float>(current.turns), 0.06f);
            chase(filled, fill ? 1.0f : 0.0f, 0.06f);
            const glm::vec2 reach = overhang(current, current.zoom_goal);
            current.goal = glm::clamp(current.goal, -reach, reach);
            chase(current.offset.x, current.goal.x, 0.05f);
            chase(current.offset.y, current.goal.y, 0.05f);
            panel.tick(dt);
            strip.at = index;
            strip.tick(dt);
            chase(bar, bar_wanted(now) ? 1.0f : 0.0f, 0.06f);

            if(show == slideshow::playing && current.file == files[index]
                && now - current.since > std::chrono::milliseconds(std::array{3000, 6000, 12000}[speed]))
            {
                if(index + 1 < files.size()) {
                    index++;
                } else if(repeat && files.size() > 1) {
                    index = 0;
                    fetch(0);
                } else {
                    stop();
                }
            }
            return result::success;
        }

        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override {
            aspect = static_cast<float>(renderer.aspect_ratio);
            if(!current.texture) {
                return;
            }
            renderer.draw_rect(glm::vec2(0.0f), glm::vec2(1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            const float p = arrival();
            if(previous_drawn) {
                // It stays until the new one is half there, so the light never dips.
                draw(renderer, previous, std::min(1.0f, 2.0f*(1.0f - p)));
            }
            draw(renderer, current, p);

            if(display == showing::details) {
                render_information(renderer);
            }
            if(bar > 0.004f) {
                render_bar(renderer);
            }
            panel.render_note(renderer);
            strip.render(renderer, files.size(), [this](std::size_t i) { return picture_strip::cell{small_of(i).get()}; },
                name_of(current.file), place_text());
            if(panel.shown() > 0.004f) {
                panel.render(renderer, buttons());
            }
            // The shell takes the hint away by itself after a moment.
            if(!panel.open && panel.shown() < 0.1f && show == slideshow::off) {
                const std::string browse = "Browse"_(), look = closer_now() ? "Whole Picture"_() : "Look Closer"_(),
                    more = "Control Panel"_(), leave = "Back"_(), pick = "Select"_();
                if(strip.open) {
                    render_controller_buttons(xmb, renderer, std::array{
                        std::pair{action::ok, std::string_view{pick}}, std::pair{action::cancel, std::string_view{leave}}});
                } else {
                    render_controller_buttons(xmb, renderer, std::array{
                        std::pair{action::ok, std::string_view{look}}, std::pair{action::down, std::string_view{browse}},
                        std::pair{action::options, std::string_view{more}}, std::pair{action::cancel, std::string_view{leave}}});
                }
            }
        }

        result on_action(action action) override {
            if(files.empty()) {
                return result::close;
            }
            switch(action) {
                case action::cancel:
                    if(panel.open || strip.open) {
                        panel.open = strip.open = false;
                        return result::success;
                    }
                    if(show != slideshow::off) {
                        stop();
                        return result::success;
                    }
                    if(closer_now()) {
                        whole();
                        return result::success;
                    }
                    return result::close;
                case action::options:
                    panel.open = !panel.open;
                    strip.open = false;
                    if(panel.open) {
                        choose_page();
                    }
                    return result::success | result::ok_sound;
                case action::page_left: return step(strip.open ? -10 : -1);
                case action::page_right: return step(strip.open ? 10 : 1);
                case action::l2: return turn(-1);
                case action::r2: return turn(1);
                case action::select_button:     // as on the console: bar, details, nothing
                    display = display == showing::nothing ? showing::bar : display == showing::bar ? showing::details : showing::nothing;
                    return result::success;
                case action::start_button:
                    return play();
                case action::extra:
                    whole();
                    return result::success;
                default: break;
            }
            if(panel.open) {
                return panel.on_action(action, buttons());
            }
            if(show != slideshow::off && action == action::ok) {
                return play();
            }
            if(strip.open && (action == action::ok || action == action::up)) {
                strip.open = false;
                return result::success | result::ok_sound;
            }
            /* Closer than the whole picture, the four directions look around in it. */
            if(closer_now() && !strip.open) {
                switch(action) {
                    case action::ok: whole(); return result::success;
                    case action::left: return scroll(1.0f, 0.0f);
                    case action::right: return scroll(-1.0f, 0.0f);
                    case action::up: return scroll(0.0f, 1.0f);
                    case action::down: return scroll(0.0f, -1.0f);
                    default: return result::unsupported;
                }
            }
            switch(action) {
                case action::ok: zoom_by(closer); return result::success;
                case action::left: return step(-1);
                case action::right: return step(1);
                case action::up: stepped = clock::now(); return result::success;    // the bar once more
                case action::down:
                    if(files.size() < 2 || show != slideshow::off) {
                        return result::unsupported | result::error_rumble;
                    }
                    strip.open = true;
                    return result::success | result::ok_sound;
                default: return result::unsupported;
            }
        }

        result on_joystick(unsigned int index, float x, float y) override {
            (index == 0 ? left : right) = {x, y};
            return index < 2 ? result::success : result::unsupported;
        }
        /* The mouse looks around a picture that is larger than the screen. */
        result on_mouse_move(float x, float y) override {
            if(current.texture && current.zoom_goal > 1.0f) {
                current.goal = -overhang(current, current.zoom_goal)*(2.0f*glm::vec2(x, y) - 1.0f);
            }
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

        [[nodiscard]] bool is_opaque() const override { return current.texture != nullptr; }
        [[nodiscard]] bool covers_background() const override { return current.texture != nullptr; }
        [[nodiscard]] bool do_fade_out() const override { return true; }

    private:
        struct picture {
            texture_ptr texture;
            bool rough = false;                 // the small one, until the whole one is there
            std::filesystem::path file;
            clock::time_point since;
            int turns = 0;                      // quarters, clockwise
            float angle = 0.0f;
            float zoom = 1.0f, zoom_goal = 1.0f;
            glm::vec2 offset{0.0f}, goal{0.0f}; // of its middle from the screen's, in screen heights
        };
        using button = control_panel::button;
        enum class showing { nothing, bar, details };       // what SELECT goes through
        enum class slideshow { off, playing, paused };

        texture_ptr load(const std::filesystem::path& path) {
            auto t = std::make_shared<dreamrender::texture>(loader->getDevice(), loader->getAllocator());
            loader->loadTexture(t.get(), path);
            return t;
        }
        void fetch(std::size_t i) {
            if(i < files.size() && !near.contains(i)) {
                near[i] = load(files[i]);
            }
        }

        /* The small ones of the strip, which also stand in for a whole one that is
         * still being read. */
        struct small_picture { std::shared_ptr<media_art::item> wanted; texture_ptr texture; };
        void look_after_small(clock::time_point now) {
            const std::size_t reach = strip.open ? picture_strip::reach + 6 : 3;
            for(std::size_t away = reach + 1; away-- > 0;) {        // the nearest is asked for last, and made first
                for(const std::size_t i : {index - away, index + away}) {
                    if(i >= files.size()) {
                        continue;       // below 0 it wraps to far above
                    }
                    auto& s = small[i];
                    if(!s.wanted) {
                        s.wanted = media_art::request(files[i], media_art::kind::photo, false);
                    } else if(!s.texture && s.wanted->done && !s.wanted->picture.empty()) {
                        s.texture = load(s.wanted->picture);
                    }
                }
            }
            std::erase_if(small, [&](auto& s) {
                const bool far = s.first + reach + 8 < index || s.first > index + reach + 8;
                if(far && s.second.texture) { retired.emplace_back(std::move(s.second.texture), now); }
                return far;
            });
        }
        texture_ptr small_of(std::size_t i) const {
            const auto it = small.find(i);
            return it != small.end() && it->second.texture && it->second.texture->loaded ? it->second.texture : nullptr;
        }

        [[nodiscard]] bool closer_now() const { return current.zoom_goal > 1.001f; }
        void whole() {
            current.zoom_goal = 1.0f;
            current.goal = {0.0f, 0.0f};
        }
        [[nodiscard]] bool bar_wanted(clock::time_point now) const {
            return !strip.open && !panel.open && display != showing::details
                && (display == showing::bar || (show == slideshow::off && now - stepped < bar_linger));
        }

        /* How far in the picture on screen is, 0 to 1. */
        [[nodiscard]] float arrival() const {
            const float length = !fade && previous_drawn ? 0.0f : show == slideshow::off ? 0.25f : 0.9f;
            const float t = std::chrono::duration<float>(clock::now() - current.since).count();
            return length <= 0.0f ? 1.0f : std::clamp(t/length, 0.0f, 1.0f);
        }

        /* Its size in screen heights before turning, at `zoom`. */
        [[nodiscard]] glm::vec2 size_of(const picture& p, float zoom) const {
            const float w = static_cast<float>(p.texture->width)/static_cast<float>(std::max(1, static_cast<int>(p.texture->height)));
            const glm::vec2 taken = extent({w, 1.0f}, p.angle);
            const float whole = std::min(aspect/taken.x, 1.0f/taken.y), over = std::max(aspect/taken.x, 1.0f/taken.y);
            return glm::vec2(w, 1.0f)*(glm::mix(whole, over, filled)*zoom);
        }
        static glm::vec2 extent(glm::vec2 size, float angle) {
            const float c = std::abs(std::cos(angle)), s = std::abs(std::sin(angle));
            return {size.x*c + size.y*s, size.x*s + size.y*c};
        }
        /* How much of it is off the screen on each side. */
        [[nodiscard]] glm::vec2 overhang(const picture& p, float zoom) const {
            const glm::vec2 e = extent(size_of(p, zoom), p.angle);
            return glm::max((e - glm::vec2(aspect, 1.0f))*0.5f, glm::vec2(0.0f));
        }

        void draw(dreamrender::gui_renderer& renderer, const picture& p, float alpha) {
            const glm::vec2 size = size_of(p, p.zoom);
            renderer.draw_image_turned(p.texture->imageView.get(), 0.5f + p.offset.x/aspect, 0.5f + p.offset.y,
                size.x, size.y, p.angle, glm::vec4(1.0f, 1.0f, 1.0f, alpha));
        }

        void zoom_by(float factor) {
            const float before = current.zoom_goal;
            current.zoom_goal = std::clamp(before*factor, 1.0f, largest);
            current.goal *= current.zoom_goal/before;       // about the middle of the screen
        }
        result step(int by) {
            const auto last = static_cast<std::ptrdiff_t>(files.size()) - 1, from = static_cast<std::ptrdiff_t>(index);
            const auto to = std::clamp<std::ptrdiff_t>(from + by, 0, last);
            const auto now = clock::now();
            if(to == from) {
                panel.note({}, "There is no image available."_());
                return result::unsupported | result::error_rumble;
            }
            /* One press shows the next picture at once. Held, the pictures run by
             * small, and the one it stops at is read whole. */
            const bool running = now - stepped < std::chrono::milliseconds(140);
            index = static_cast<std::size_t>(to);
            stepped = now;
            if(!running) {
                fetch(index);
            }
            return result::success;
        }
        result turn(int by) {
            current.turns += by;
            return result::success;
        }
        result scroll(float x, float y) {
            current.goal += glm::vec2(x, y)*0.15f;
            return result::success;
        }

        result play() {
            if(files.size() < 2) {
                panel.note({}, "The slideshow cannot be started."_());
                return result::unsupported | result::error_rumble;
            }
            show = show == slideshow::playing ? slideshow::paused : slideshow::playing;
            current.since = clock::now() - std::chrono::seconds(1);     // already here: no second fade
            if(show == slideshow::playing) {
                current.zoom_goal = 1.0f;
            }
            panel.note(show == slideshow::playing ? "play" : "pause", show == slideshow::playing ? "Play"_() : "Pause"_());
            if(panel.open) {
                choose_page();
            }
            return result::success;
        }
        void stop() {
            show = slideshow::off;
            panel.note("stop", "Stop"_());
            if(panel.open) {
                choose_page();
            }
        }

        void set_wallpaper() {
            panel.open = false;
            shell_ref->emplace_overlay<message_overlay>("Set as Wallpaper"_(),
                "Do you want to overwrite the wallpaper?\nIf you do, the current wallpaper will be replaced."_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [this, alive = std::weak_ptr{exists}, file = files[index]](unsigned int choice) {
                    if(choice != 0) {
                        return;
                    }
                    config::CONFIG.setBackgroundImage(file.string());
                    config::CONFIG.setBackgroundType(config::config::background_type::image);
                    config::CONFIG.save_config();
                    if(!alive.expired()) {
                        panel.note("wpaper", "Set as Wallpaper"_());
                    }
                });
        }
        /* To the desktop's trash, from where it can be brought back. */
        void ask_delete() {
            panel.open = false;
            shell_ref->emplace_overlay<message_overlay>("Delete"_(),
                "The image will be moved to the trash.\nAre you sure you want to continue?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                    if(choice != 0 || alive.expired()) {
                        return;
                    }
                    if(!move_to_trash(files[index])) {
                        panel.note("delete", "An error occurred during the delete operation."_());
                        return;
                    }
                    files.erase(files.begin() + static_cast<std::ptrdiff_t>(index));
                    // Every number after it has moved down by one.
                    for(auto& n : near) {
                        retired.emplace_back(std::move(n.second), clock::now());
                    }
                    near.clear();
                    for(auto& s : small) {
                        if(s.second.texture) { retired.emplace_back(std::move(s.second.texture), clock::now()); }
                    }
                    small.clear();
                    if(!files.empty()) {
                        index = std::min(index, files.size() - 1);
                        fetch(index);
                    }
                    panel.note("delete", "Delete completed."_());
                }, true, [] {}, 1);   // starts on No
        }

        /* The pictures' panel, or the slideshow's while one runs. */
        void choose_page() {
            const bool sliding = show != slideshow::off;
            if(sliding != on_slideshow_page || !chosen_once) {
                on_slideshow_page = sliding;
                chosen_once = true;
                panel.at = sliding ? std::pair<std::size_t, std::size_t>{1, 2} : std::pair<std::size_t, std::size_t>{2, 2};
            }
        }
        control_panel::rows buttons() {
            const auto done = [](auto&& what) { return [what] { what(); return result::success | result::ok_sound; }; };
            const bool first = index == 0, last = index + 1 >= files.size();
            const button before{"prev", "Previous"_(), [this] { return step(-1); }, !first, "key_l1"};
            const button after{"next", "Next"_(), [this] { return step(1); }, !last, "key_r1"};
            if(on_slideshow_page) {
                return {
                    {{"slide_speed", std::string{"Slideshow Speed"_()}, done([this] {
                        speed = (speed + 1)%3;
                        panel.note("slide_speed", std::array{"Fast"_(), "Normal"_(), "Slow"_()}[speed]);
                    })}},
                    {before, after,
                        {"play", "Play"_(), [this] { return play(); }, show != slideshow::playing, "key_start"},
                        {"pause", "Pause"_(), [this] { return play(); }, show == slideshow::playing, "key_start"},
                        {"stop", "Stop"_(), done([this] { stop(); }), show != slideshow::off}},
                    {{"repeat", "Repeat"_(), done([this] {
                        repeat = !repeat;
                        panel.note("repeat", std::string{"Repeat"_()} + ": " + std::string{repeat ? "On"_() : "Off"_()});
                    })}},
                };
            }
            const glm::vec2 hidden = overhang(current, current.zoom_goal);
            const bool larger = hidden.x + hidden.y > 0.0f;
            return {
                {{"viewmode", "Display Mode"_(), done([this] {
                    fill = !fill;
                    panel.note("viewmode", fill ? "Zoom"_() : "Normal"_());
                 })},
                 {"effect_change", "Change Effect"_(), done([this] {
                    fade = !fade;
                    panel.note("effect_change", fade ? "Fade"_() : "Normal"_());
                 })},
                 {"wpaper", "Set as Wallpaper"_(), done([this] { set_wallpaper(); })},
                 {"delete", "Delete"_(), done([this] { ask_delete(); })},
                 {"showinfo", "Display"_(), done([this] { display = display == showing::details ? showing::nothing : showing::details; }), true, "key_select"}},
                {{"zoom_in", "Zoom In"_(), [this] { zoom_by(1.25f); return result::success; }, current.zoom_goal < largest},
                 {"zoom_out", "Zoom Out"_(), [this] { zoom_by(0.8f); return result::success; }, current.zoom_goal > 1.0f},
                 {"rotate_left", "Rotate Left"_(), [this] { return turn(-1); }, true, "key_l2"},
                 {"rotate_right", "Rotate Right"_(), [this] { return turn(1); }, true, "key_r2"},
                 {"cursor_up", "Up"_(), [this] { return scroll(0.0f, 1.0f); }, larger},
                 {"cursor_down", "Down"_(), [this] { return scroll(0.0f, -1.0f); }, larger},
                 {"cursor_left", "Left"_(), [this] { return scroll(1.0f, 0.0f); }, larger},
                 {"cursor_right", "Right"_(), [this] { return scroll(-1.0f, 0.0f); }, larger}},
                {before, after, {"play", "Slideshow"_(), [this] { return play(); }, files.size() > 1, "key_start"}},
            };
        }
        static std::string name_of(const std::filesystem::path& file) { return file.stem().string(); }
        [[nodiscard]] std::string place_text() const { return std::to_string(index + 1) + " / " + std::to_string(files.size()); }
        /* The console's information bar: name, which of how many, and when. */
        void render_bar(dreamrender::gui_renderer& renderer) {
            constexpr float height = 0.062f, scale = 0.038f, y = 0.075f - 0.0165f;
            renderer.draw_rect({0.0f, y}, {1.0f, height}, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f*bar));
            const glm::vec4 light(1.0f, 1.0f, 1.0f, bar), soft(1.0f, 1.0f, 1.0f, 0.75f*bar);
            const float ty = y + 0.014f;
            const std::string when = facts.taken.empty() ? file_date(current.file) : exif_date(facts.taken);
            const float when_x = 0.95f - renderer.measure_text(when, scale).x;
            const std::string place = place_text();
            const float place_x = when_x - 0.03f - renderer.measure_text(place, scale).x;
            renderer.draw_text(control_panel::shortened(renderer, name_of(current.file), scale, place_x - 0.08f), 0.05f, ty, scale, light);
            renderer.draw_text(place, place_x, ty, scale, soft);
            renderer.draw_text(when, when_x, ty, scale, soft);
        }
        void render_information(dreamrender::gui_renderer& renderer) {
            std::vector<std::pair<std::string, std::string>> lines;
            lines.emplace_back("", current.file.filename().string());
            lines.emplace_back("Date taken"_(), facts.taken.empty() ? file_date(current.file) : exif_date(facts.taken));
            const auto w = facts.width ? facts.width : static_cast<unsigned int>(current.texture->width);
            const auto h = facts.height ? facts.height : static_cast<unsigned int>(current.texture->height);
            lines.emplace_back("Image size"_(), std::to_string(w) + " x " + std::to_string(h));
            if(!facts.model.empty()) {
                // Most makers put their own name in front of the model as well.
                const bool named = facts.maker.empty() || facts.model.starts_with(facts.maker);
                lines.emplace_back("Model name"_(), named ? facts.model : facts.maker + " " + facts.model);
            }
            lines.emplace_back("", std::to_string(index + 1) + " / " + std::to_string(files.size()));

            constexpr float scale = 0.036f, pitch = 0.040f, pad = 0.022f;
            float names = 0.0f, values = 0.0f, alone = 0.0f;
            for(const auto& [name, value] : lines) {
                (name.empty() ? alone : values) = std::max(name.empty() ? alone : values, renderer.measure_text(value, scale).x);
                names = std::max(names, renderer.measure_text(name, scale).x);
            }
            const float gap = names > 0.0f ? 0.03f/aspect : 0.0f;
            const float width = std::min(0.9f, std::max(names + gap + values, alone) + 2.0f*pad/aspect);
            const float height = pitch*static_cast<float>(lines.size()) + 1.4f*pad;
            const float x = 0.95f - width, y = 0.075f;
            renderer.draw_rect({x, y}, {width, height}, glm::vec4(0.0f, 0.0f, 0.0f, 0.65f));
            renderer.set_clip(x, y, width, height);
            for(std::size_t i = 0; i < lines.size(); i++) {
                const auto& [name, value] = lines[i];
                const float ty = y + pad + pitch*static_cast<float>(i);
                renderer.draw_text(name, x + pad/aspect, ty, scale, glm::vec4(1.0f, 1.0f, 1.0f, 0.6f));
                renderer.draw_text(value, x + pad/aspect + (name.empty() ? 0.0f : names + gap), ty, scale);
            }
            renderer.reset_clip();
        }
        static std::string date_text(const std::tm& t) {
            std::array<char, 64> s{};
            return std::strftime(s.data(), s.size(), "%x %H:%M", &t) ? std::string{s.data()} : std::string{};
        }
        static std::string file_date(const std::filesystem::path& file) {
            struct stat st{};
            std::tm t{};
            return ::stat(file.c_str(), &st) == 0 && ::localtime_r(&st.st_mtime, &t) ? date_text(t) : "-";
        }
        static std::string exif_date(const std::string& taken) {    // 2026:12:24 20:15:00
            std::tm t{};
            const char* end = ::strptime(taken.c_str(), "%Y:%m:%d %H:%M:%S", &t);
            return end ? date_text(t) : taken;
        }

        dreamrender::resource_loader* loader = nullptr;
        shell* shell_ref = nullptr;
        std::vector<std::filesystem::path> files;
        std::size_t index = 0;
        std::map<std::size_t, texture_ptr> near;        // this one and its neighbours, by place in `files`
        std::vector<std::pair<texture_ptr, clock::time_point>> retired;     // until no frame can be drawing them
        picture current, previous;
        bool previous_drawn = false;
        dreamrender::photo_facts facts;
        clock::time_point ticked = clock::now(), stepped = ticked;
        float aspect = 16.0f/9.0f;
        glm::vec2 left{0.0f}, right{0.0f};

        bool fill = false;                              // Display Mode: Zoom covers the screen
        float filled = 0.0f;
        bool fade = true;
        showing display = showing::nothing;
        float bar = 0.0f;
        bool repeat = false;
        std::size_t speed = 1;
        slideshow show = slideshow::off;

        std::map<std::size_t, small_picture> small;     // by place in `files`, like `near`
        control_panel panel;
        picture_strip strip;
        bool on_slideshow_page = false, chosen_once = false;
        std::shared_ptr<bool> exists = std::make_shared<bool>(true);
};

namespace {
const inline register_program<image_viewer> image_viewer_program{
    "image_viewer",
    {
        "image/bmp", "image/gif", "image/jpeg", "image/vnd.zbrush.pcx",
        "image/png", "image/x-portable-bitmap", "image/x-portable-graymap",
        "image/x-portable-pixmap", "image/x-portable-anymap", "image/svg+xml",
        "image/x-targa", "image/x-tga", "image/tiff", "image/webp", "image/x-xcf",
        "image/x-xpixmap",
    },
    {
        ".bmp", ".gif", ".jpg", ".jpeg", ".pcx", ".png",
        ".pbm", ".pgm", ".ppm", ".pnm", ".svg", ".tga", ".tiff",
        ".webp", ".xcf", ".xpm"
    }
};
}

}

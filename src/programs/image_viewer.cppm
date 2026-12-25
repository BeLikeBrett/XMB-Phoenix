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
#include <cerrno>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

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
 * docs/PHOTO-VIEWER.md). Left out are the ones with nothing behind them here:
 * Trimming, Add to Playlist and Print. Where the panel sits on the screen is
 * decided in the firmware's code, not in that file, so it is inferred.
 */
export class image_viewer : public component, public action_receiver, public event_receiver,
    public joystick_receiver, public mouse_receiver
{
        using clock = std::chrono::steady_clock;
        using texture_ptr = std::shared_ptr<dreamrender::texture>;
        static constexpr float quarter = 1.5707963f;
        static constexpr float largest = 8.0f;          // times the size it is shown at first
        static constexpr float button_pitch = 76.0f/1080.0f;
        static constexpr float button_size = 70.0f/1080.0f;
        static constexpr std::array row_y{0.700f, 0.772f, 0.844f};
        static constexpr float label_y = 0.905f;

    public:
        image_viewer(std::filesystem::path path, dreamrender::resource_loader& loader)
            : loader(&loader), files(siblings_of(path, "image/")) {
            index = static_cast<std::size_t>(std::ranges::find(files, path) - files.begin());
            if(index >= files.size()) {
                files = {path};
                index = 0;
            }
            fetch(index);
            for(const char* name : {"viewmode", "effect_change", "wpaper", "delete", "showinfo", "zoom_in", "zoom_out",
                "rotate_left", "rotate_right", "cursor_up", "cursor_down", "cursor_left", "cursor_right",
                "prev", "next", "play", "pause", "stop", "repeat", "slide_speed"})
            {
                auto& a = art[name];
                for(auto [texture, kind] : {std::pair{&a.icon, ""}, std::pair{&a.focus, "_focus"}, std::pair{&a.shadow, "_shadow"}}) {
                    *texture = load(config::CONFIG.asset_directory/"icons"/"photo"/(std::string{name} + kind + ".png"));
                }
            }
            for(const char* name : {"l1", "r1", "l2", "r2", "start", "select"}) {
                art[name].icon = load(config::CONFIG.asset_directory/"icons"/"photo"/("key_" + std::string{name} + ".png"));
            }
        }
        ~image_viewer() override {
            if(loader) {
                loader->getDevice().waitIdle();     // a frame in flight may still be drawing them
            }
        }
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
            if(const auto next = near.find(index); (!current.texture || current.file != files[index])
                && next != near.end() && next->second->loaded)
            {
                previous = std::move(current);
                previous_drawn = previous.texture != nullptr;
                current = {};
                current.texture = next->second;
                current.file = files[index];
                current.since = now;
                facts = dreamrender::read_photo_facts(files[index]);
                // The neighbours, so that turning the page waits for nothing.
                if(index + 1 < files.size()) { fetch(index + 1); }
                if(index > 0) { fetch(index - 1); }
                std::erase_if(near, [&](auto& n) {
                    const bool far = n.first + 1 < index || n.first > index + 1;
                    if(far) { retired.emplace_back(std::move(n.second), now); }
                    return far;
                });
            }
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
            chase(panel_shown, panel ? 1.0f : 0.0f, 0.05f);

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

            if(information) {
                render_information(renderer);
            }
            render_note(renderer);
            if(panel_shown > 0.004f) {
                render_panel(renderer);
            }
            // The shell takes the hint away by itself after a moment.
            if(!panel && panel_shown < 0.1f && show == slideshow::off) {
                const std::string panel_hint = "Control Panel"_(), back_hint = "Back"_();
                render_controller_buttons(xmb, renderer, std::array{
                    std::pair{action::options, std::string_view{panel_hint}},
                    std::pair{action::cancel, std::string_view{back_hint}},
                });
            }
        }

        result on_action(action action) override {
            if(files.empty()) {
                return result::close;
            }
            switch(action) {
                case action::cancel:
                    if(panel) {
                        panel = false;
                        return result::success;
                    }
                    if(show != slideshow::off) {
                        stop();
                        return result::success;
                    }
                    return result::close;
                case action::options:
                    panel = !panel;
                    if(panel) {
                        choose_page();
                    }
                    return result::success | result::ok_sound;
                case action::page_left: return step(-1);
                case action::page_right: return step(1);
                case action::l2: return turn(-1);
                case action::r2: return turn(1);
                case action::select_button:
                    information = !information;
                    return result::success;
                case action::start_button:
                    return play();
                case action::extra:
                    current.zoom_goal = 1.0f;
                    current.goal = {0.0f, 0.0f};
                    return result::success;
                default: break;
            }
            if(panel) {
                return on_panel_action(action);
            }
            switch(action) {
                case action::ok: return show == slideshow::off ? result::unsupported : play();
                case action::left: return step(-1);
                case action::right: return step(1);
                case action::up: zoom_by(1.25f); return result::success;
                case action::down: zoom_by(1.0f/1.25f); return result::success;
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
            std::filesystem::path file;
            clock::time_point since;
            int turns = 0;                      // quarters, clockwise
            float angle = 0.0f;
            float zoom = 1.0f, zoom_goal = 1.0f;
            glm::vec2 offset{0.0f}, goal{0.0f}; // of its middle from the screen's, in screen heights
        };
        struct button_art { texture_ptr icon, focus, shadow; };
        struct button {
            const char* art;
            std::string label;
            std::function<result()> run;
            bool enabled = true;
            const char* key = nullptr;          // the controller button that does the same
        };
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
            if(by < 0 ? index == 0 : index + 1 >= files.size()) {
                note({}, "There is no image available."_());
                return result::unsupported | result::error_rumble;
            }
            index += static_cast<std::size_t>(by);
            fetch(index);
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
                note({}, "The slideshow cannot be started."_());
                return result::unsupported | result::error_rumble;
            }
            show = show == slideshow::playing ? slideshow::paused : slideshow::playing;
            current.since = clock::now() - std::chrono::seconds(1);     // already here: no second fade
            if(show == slideshow::playing) {
                current.zoom_goal = 1.0f;
            }
            note(show == slideshow::playing ? "play" : "pause", show == slideshow::playing ? "Play"_() : "Pause"_());
            if(panel) {
                choose_page();
            }
            return result::success;
        }
        void stop() {
            show = slideshow::off;
            note("stop", "Stop"_());
            if(panel) {
                choose_page();
            }
        }

        void set_wallpaper() {
            panel = false;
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
                        note("wpaper", "Set as Wallpaper"_());
                    }
                });
        }
        /* To the desktop's trash, from where it can be brought back. */
        void ask_delete() {
            panel = false;
            shell_ref->emplace_overlay<message_overlay>("Delete"_(),
                "The image will be moved to the trash.\nAre you sure you want to continue?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [this, alive = std::weak_ptr{exists}](unsigned int choice) {
                    if(choice != 0 || alive.expired()) {
                        return;
                    }
                    std::string path = files[index].string();
                    std::string command = "gio", verb = "trash", rest = "--";
                    std::array<char*, 5> argv{command.data(), verb.data(), rest.data(), path.data(), nullptr};
                    pid_t pid{};
                    int status = -1;
                    if(::posix_spawnp(&pid, "gio", nullptr, nullptr, argv.data(), environ) == 0) {
                        while(::waitpid(pid, &status, 0) == -1 && errno == EINTR) {}
                    }
                    if(status != 0) {
                        spdlog::error("Could not move {} to the trash", path);
                        note("delete", "An error occurred during the delete operation."_());
                        return;
                    }
                    files.erase(files.begin() + static_cast<std::ptrdiff_t>(index));
                    // Every number after it has moved down by one.
                    for(auto& n : near) {
                        retired.emplace_back(std::move(n.second), clock::now());
                    }
                    near.clear();
                    if(!files.empty()) {
                        index = std::min(index, files.size() - 1);
                        fetch(index);
                    }
                    note("delete", "Delete completed."_());
                }, true, [] {}, 1);   // starts on No
        }

        /* The pictures' panel, or the slideshow's while one runs. */
        void choose_page() {
            const bool sliding = show != slideshow::off;
            if(sliding != on_slideshow_page || !chosen_once) {
                on_slideshow_page = sliding;
                chosen_once = true;
                at = sliding ? std::pair<std::size_t, std::size_t>{1, 2} : std::pair<std::size_t, std::size_t>{2, 2};
            }
        }
        std::vector<std::vector<button>> buttons() {
            const auto done = [](auto&& what) { return [what] { what(); return result::success | result::ok_sound; }; };
            const bool first = index == 0, last = index + 1 >= files.size();
            const button before{"prev", "Previous"_(), [this] { return step(-1); }, !first, "l1"};
            const button after{"next", "Next"_(), [this] { return step(1); }, !last, "r1"};
            if(on_slideshow_page) {
                return {
                    {{"slide_speed", std::string{"Slideshow Speed"_()}, done([this] {
                        speed = (speed + 1)%3;
                        note("slide_speed", std::array{"Fast"_(), "Normal"_(), "Slow"_()}[speed]);
                    })}},
                    {before, after,
                        {"play", "Play"_(), [this] { return play(); }, show != slideshow::playing, "start"},
                        {"pause", "Pause"_(), [this] { return play(); }, show == slideshow::playing, "start"},
                        {"stop", "Stop"_(), done([this] { stop(); }), show != slideshow::off}},
                    {{"repeat", "Repeat"_(), done([this] {
                        repeat = !repeat;
                        note("repeat", std::string{"Repeat"_()} + ": " + std::string{repeat ? "On"_() : "Off"_()});
                    })}},
                };
            }
            const glm::vec2 hidden = overhang(current, current.zoom_goal);
            const bool larger = hidden.x + hidden.y > 0.0f;
            return {
                {{"viewmode", "Display Mode"_(), done([this] {
                    fill = !fill;
                    note("viewmode", fill ? "Zoom"_() : "Normal"_());
                 })},
                 {"effect_change", "Change Effect"_(), done([this] {
                    fade = !fade;
                    note("effect_change", fade ? "Fade"_() : "Normal"_());
                 })},
                 {"wpaper", "Set as Wallpaper"_(), done([this] { set_wallpaper(); })},
                 {"delete", "Delete"_(), done([this] { ask_delete(); })},
                 {"showinfo", "Display"_(), done([this] { information = !information; }), true, "select"}},
                {{"zoom_in", "Zoom In"_(), [this] { zoom_by(1.25f); return result::success; }, current.zoom_goal < largest},
                 {"zoom_out", "Zoom Out"_(), [this] { zoom_by(0.8f); return result::success; }, current.zoom_goal > 1.0f},
                 {"rotate_left", "Rotate Left"_(), [this] { return turn(-1); }, true, "l2"},
                 {"rotate_right", "Rotate Right"_(), [this] { return turn(1); }, true, "r2"},
                 {"cursor_up", "Up"_(), [this] { return scroll(0.0f, 1.0f); }, larger},
                 {"cursor_down", "Down"_(), [this] { return scroll(0.0f, -1.0f); }, larger},
                 {"cursor_left", "Left"_(), [this] { return scroll(1.0f, 0.0f); }, larger},
                 {"cursor_right", "Right"_(), [this] { return scroll(-1.0f, 0.0f); }, larger}},
                {before, after, {"play", "Slideshow"_(), [this] { return play(); }, files.size() > 1, "start"}},
            };
        }
        static float column(std::size_t i, std::size_t count) {
            return static_cast<float>(i) - 0.5f*static_cast<float>(count - 1);
        }
        result on_panel_action(action a) {
            const auto rows = buttons();
            at.first = std::min(at.first, rows.size() - 1);
            at.second = std::min(at.second, rows[at.first].size() - 1);
            if(a == action::ok) {
                const auto& b = rows[at.first][at.second];
                return b.enabled ? b.run() : result::unsupported | result::error_rumble;
            }
            if(a == action::left || a == action::right) {
                const std::size_t count = rows[at.first].size();
                if(a == action::left ? at.second == 0 : at.second + 1 >= count) {
                    return result::unsupported;
                }
                at.second += a == action::left ? static_cast<std::size_t>(-1) : 1;
                return result::success;
            }
            if(a == action::up || a == action::down) {
                if(a == action::up ? at.first == 0 : at.first + 1 >= rows.size()) {
                    return result::unsupported;
                }
                // To whichever button is nearest straight above or below.
                const float x = column(at.second, rows[at.first].size());
                at.first += a == action::up ? static_cast<std::size_t>(-1) : 1;
                const auto& row = rows[at.first];
                at.second = 0;
                for(std::size_t i = 1; i < row.size(); i++) {
                    if(std::abs(column(i, row.size()) - x) < std::abs(column(at.second, row.size()) - x) - 0.01f) {
                        at.second = i;
                    }
                }
                return result::success;
            }
            return result::unsupported;
        }

        void draw_art(dreamrender::gui_renderer& renderer, const texture_ptr& t, float cx, float cy, float alpha, float scale = 1.0f) {
            if(t && t->loaded) {
                const float h = scale*static_cast<float>(t->height)/1080.0f, w = scale*static_cast<float>(t->width)/1080.0f;
                renderer.draw_image(*t, cx - w*0.5f/aspect, cy - h*0.5f, w, h, glm::vec4(1.0f, 1.0f, 1.0f, alpha));
            }
        }
        void render_panel(dreamrender::gui_renderer& renderer) {
            const auto rows = buttons();
            const float k = panel_shown;
            for(std::size_t r = 0; r < rows.size(); r++) {
                for(std::size_t i = 0; i < rows[r].size(); i++) {
                    const auto& b = rows[r][i];
                    const float x = 0.5f + column(i, rows[r].size())*button_pitch/aspect, y = row_y[r];
                    const bool here = r == at.first && i == at.second;
                    const auto& a = art[b.art];
                    const float strength = k*(b.enabled ? 1.0f : 0.35f);
                    draw_art(renderer, a.shadow, x + 2.0f/1080.0f/aspect, y + 2.0f/1080.0f, strength);
                    draw_art(renderer, a.icon, x, y, strength*(here ? 1.0f : 0.8f));
                    if(here) {
                        draw_art(renderer, a.focus, x, y, strength);
                    }
                }
            }
            const auto& chosen = rows[std::min(at.first, rows.size() - 1)];
            const auto& b = chosen[std::min(at.second, chosen.size() - 1)];
            constexpr float scale = 0.0444f;
            const float w = renderer.measure_text(b.label, scale).x;
            const texture_ptr key = b.key ? art[b.key].icon : nullptr;
            const float key_w = key && key->loaded ? (static_cast<float>(key->width) + 10.0f)/1080.0f/aspect : 0.0f;
            const float x = 0.5f - 0.5f*(w + key_w);
            draw_text_shadow(renderer, b.label, x, label_y, scale, k);
            renderer.draw_text(b.label, x, label_y, scale, glm::vec4(1.0f, 1.0f, 1.0f, k));
            if(key_w > 0.0f) {
                draw_art(renderer, key, x + w + key_w*0.5f + 5.0f/1080.0f/aspect, label_y + 0.5f*cap_height*scale*0.5f + 0.006f, 0.8f*k);
            }
        }

        /* A word on what just changed: Sony's little icon plate with its text beside it. */
        void note(std::string_view icon, std::string text) {
            note_icon = icon;
            note_text = std::move(text);
            noted = clock::now();
        }
        void render_note(dreamrender::gui_renderer& renderer) {
            const float t = std::chrono::duration<float>(clock::now() - noted).count();
            const float k = std::clamp((2.2f - t)/0.3f, 0.0f, 1.0f);
            if(note_text.empty() || k <= 0.0f) {
                return;
            }
            constexpr float side = 58.0f/1080.0f, y = 0.075f, scale = 0.040f;
            const glm::vec4 plate(0.0f, 0.0f, 0.0f, 0.65f*k);
            float x = 0.05f;
            if(!note_icon.empty()) {
                renderer.draw_rect({x, y}, {side/aspect, side}, plate);
                draw_art(renderer, art[note_icon].icon, x + side*0.5f/aspect, y + side*0.5f, k, 0.72f);
                x += (side + 6.0f/1080.0f)/aspect;
            }
            const float pad = 18.0f/1080.0f/aspect;
            renderer.draw_rect({x, y}, {renderer.measure_text(note_text, scale).x + 2.0f*pad, side}, plate);
            renderer.draw_text(note_text, x + pad, y + side*0.5f - 0.5f*cap_height*scale*0.72f, scale, glm::vec4(1.0f, 1.0f, 1.0f, k));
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
        clock::time_point ticked = clock::now(), noted{};
        float aspect = 16.0f/9.0f;
        glm::vec2 left{0.0f}, right{0.0f};

        bool fill = false;                              // Display Mode: Zoom covers the screen
        float filled = 0.0f;
        bool fade = true;
        bool information = false;
        bool repeat = false;
        std::size_t speed = 1;
        slideshow show = slideshow::off;

        std::map<std::string, button_art, std::less<>> art;
        bool panel = false, on_slideshow_page = false, chosen_once = false;
        float panel_shown = 0.0f;
        std::pair<std::size_t, std::size_t> at{2, 2};   // row and place in it
        std::string note_icon, note_text;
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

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
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

export module openxmb.app:image_viewer;

import dreamrender;
import glm;
import spdlog;
import openxmb.utils;
import :component;
import :programs;
import :base_viewer;

namespace programs {

using namespace app;

export class image_viewer : private base_viewer, public component, public action_receiver, public event_receiver, public joystick_receiver, public mouse_receiver {
    public:
        image_viewer(std::filesystem::path path, dreamrender::resource_loader& loader)
            : loader(&loader), files(siblings_of(path, "image/")) {
            index = static_cast<std::size_t>(std::ranges::find(files, path) - files.begin());
            load();
        }
        image_viewer(std::shared_ptr<dreamrender::texture> texture) : texture(std::move(texture)) {
        }

        result tick(shell*) override {
            // The picture on screen stays up until the next one is ready.
            if(incoming && incoming->loaded) {
                if(texture) {
                    loader->getDevice().waitIdle(); // a frame in flight may still be drawing it
                }
                texture = std::move(incoming);
                zoom = 1.0f;
                offset = {0.0f, 0.0f};
                shown_at = std::chrono::steady_clock::now();
            }
            if(!ready()) {
                return result::success;
            }
            image_width = texture->width;
            image_height = texture->height;

            base_viewer::tick();
            return result::success;
        }

        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override {
            if(!ready()) {
                return;
            }
            renderer.draw_rect(glm::vec2(0.0f), glm::vec2(1.0f), glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            base_viewer::render(texture->imageView.get(), 1.0f, renderer);

            // The hints would sit on the photograph, so they leave after a moment.
            if(std::chrono::steady_clock::now() - shown_at > std::chrono::seconds(4)) {
                return;
            }
            render_controller_buttons(xmb, renderer, std::array{
                std::pair{action::up, std::string_view{"Zoom In"}},
                std::pair{action::down, std::string_view{"Zoom Out"}},
                std::pair{action::extra, std::string_view{"Reset"}},
                std::pair{action::cancel, std::string_view{"Back"}},
            });
        }
        result on_action(action action) override {
            shown_at = std::chrono::steady_clock::now();
            if(action == action::cancel) {
                return result::close;
            }
            const bool back = action == action::left || action == action::page_left;
            const bool forward = action == action::right || action == action::page_right;
            if(back || forward) {
                if(incoming) {
                    return result::success; // still fetching the last one asked for
                }
                if(back ? index == 0 : index + 1 >= files.size()) {
                    return result::unsupported | result::error_rumble;
                }
                index += back ? -1 : 1;
                load();
                return result::success;
            }
            const result r = base_viewer::on_action(action);
            return r != result::unsupported ? r : result::failure;
        }

        result on_joystick(unsigned int index, float x, float y) override {
            return base_viewer::on_joystick(index, x, y);
        }

        result on_mouse_move(float x, float y) override {
            return base_viewer::on_mouse_move(x, y);
        }

        result on_event(const event& event) override {
            if(auto* d = event.get<events::joystick_axis>()) {
                return base_viewer::on_joystick(static_cast<unsigned int>(d->index), d->x, d->y);
            }
            if(auto* d = event.get<events::mouse_move>()) {
                return base_viewer::on_mouse_move(d->x, d->y);
            }
            return on_action(event.action);
        }

        [[nodiscard]] bool is_opaque() const override {
            return ready();
        }
        [[nodiscard]] bool covers_background() const override {
            return ready();
        }
    private:
        [[nodiscard]] bool ready() const { return texture && texture->loaded; }

        void load() {
            incoming = std::make_shared<dreamrender::texture>(loader->getDevice(), loader->getAllocator());
            loader->loadTexture(incoming.get(), files[index]);
        }

        dreamrender::resource_loader* loader = nullptr;
        std::vector<std::filesystem::path> files;
        std::size_t index = 0;
        std::shared_ptr<dreamrender::texture> texture;
        std::shared_ptr<dreamrender::texture> incoming;
        std::chrono::steady_clock::time_point shown_at = std::chrono::steady_clock::now();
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

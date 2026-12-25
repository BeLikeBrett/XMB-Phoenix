/* XMB Phoenix — the web browser
 *
 * Copyright (C) 2026 Brett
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

#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

export module phoenix.app:browser_view;

import dreamrender;
import glm;
import vma;
import vulkan_hpp;
import phoenix.utils;
import :component;

namespace app {

/*
 * The Internet Browser: a web page over the whole screen, and the console's own
 * bar, menu, pointer and window list drawn over that.
 *
 * The page comes from a process of its own (src/browser/helper.cpp), as a
 * picture in shared memory. The controls are the console's, from Sony's manual;
 * docs/BROWSER.md has the list and what was changed.
 */
export class browser_view : public component, public event_receiver {
    public:
        /* Whether this build came with the browser process. Without it, web
         * addresses go to the desktop's default browser. */
        static bool available();
        /* What was typed, as an address: one is completed, anything else is
         * searched for. */
        static std::string to_url(std::string text);

        /* Opens `url`, or the home page without one. */
        browser_view(std::string url, dreamrender::resource_loader& loader);
        ~browser_view() override;

        result tick(app::shell*) override;
        void prerender(vk::CommandBuffer cmd, int frame, app::shell*) override;
        void render(dreamrender::gui_renderer& renderer, app::shell*) override;
        result on_event(const event& e) override;

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool covers_background() const override { return true; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }

    private:
        using clock = std::chrono::steady_clock;
        using json = nlohmann::json;

        /* A picture that is replaced now and then from memory. */
        struct picture {
            std::uint32_t width = 0, height = 0;
            vma::UniqueImage image;
            vma::UniqueAllocation memory;
            vk::UniqueImageView view;
            std::vector<vma::UniqueBuffer> staging;
            std::vector<vma::UniqueAllocation> staging_memory;
            bool filled = false;

            void create(vk::Device device, vma::Allocator allocator, std::uint32_t w, std::uint32_t h, std::size_t frames);
            void upload(vma::Allocator allocator, vk::CommandBuffer cmd, std::size_t frame, const void* pixels);
        };

        struct tab {
            int id = 0;
            std::string title, url;
            bool loading = false, back = false, forward = false, secure = false;
            double zoom = 1.0;
        };

        /* One line of the menu. */
        struct item {
            std::string label;
            std::function<void()> run;
            dreamrender::texture* icon = nullptr;
            std::string detail;              // a second, smaller line
            bool enabled = true;
            bool chosen = false;             // the setting's present value
            bool stays = false;              // running it leads to another list
            std::function<void()> options;   // on triangle
        };
        struct list {
            std::string title;
            std::vector<item> items;
            std::size_t selected = 0;
            std::size_t first = 0;
            float at = 0.0f;                 // where the highlight is, moving
        };

        void start(app::shell*);
        void stop();
        void send(const json& message);
        void receive(app::shell*);
        void on_message(const json& m, app::shell*);

        void press(bool down);
        void click_at_pointer(bool down);
        void scroll(float dx, float dy);
        void step(action a);
        result on_page_action(action a);
        result on_menu_action(action a);
        result on_windows_action(action a);
        bool on_key(unsigned int scancode, bool down);

        void open_menu();
        void open_windows_menu();
        void open_bookmarks();
        void open_history();
        void open_list(std::string title, std::vector<item> items, std::size_t selected = 0);
        void close_menu();
        void enter_address(bool new_window = false);
        void search();
        void ask_quit();
        void show_windows(bool on);
        void add_bookmark();
        void show_bar(std::chrono::milliseconds how_long);
        void load(const std::string& url);
        void notice(const std::string& line, const std::string& more = {});

        void read_store();
        void write_store();
        void remember(const std::string& url, const std::string& title);

        void render_bar(dreamrender::gui_renderer& renderer, app::shell*, float shown);
        void render_status(dreamrender::gui_renderer& renderer);
        void render_menu(dreamrender::gui_renderer& renderer, float shown);
        void render_windows(dreamrender::gui_renderer& renderer, app::shell*, float shown);
        void render_pointer(dreamrender::gui_renderer& renderer);

        [[nodiscard]] const tab* current() const { return active < tabs.size() ? &tabs[active] : nullptr; }
        [[nodiscard]] static std::string fit(dreamrender::gui_renderer& renderer, std::string text, float scale, float width);

        vk::Device device;
        vma::Allocator allocator;
        dreamrender::resource_loader& loader;
        app::shell* shell_ref = nullptr;

        /* the other process */
        int pid = 0;
        int socket = -1;
        void* memory = nullptr;
        std::size_t memory_size = 0;
        std::uint32_t reading = 2;          // our share of the triple buffer
        std::string first_url;
        bool failed = false;
        bool leaving = false;

        picture page;
        std::array<picture, 8> thumbs;
        std::array<std::uint32_t, 8> thumb_seen{};

        std::vector<tab> tabs;
        std::size_t active = 0;
        bool popup = false;                 // a drop-down list is open on the page
        bool fullscreen = false;            // the page asked for the whole screen
        bool typing = false;                // a real keyboard goes to the page
        std::string status, cursor;

        /* pointer and sticks */
        glm::vec2 pointer{0.5f, 0.45f};
        glm::vec2 sent_pointer{-1.0f, -1.0f};
        glm::vec2 left_stick{0.0f}, right_stick{0.0f};
        glm::vec2 scroll_rest{0.0f};
        glm::vec2 glide{0.0f};              // the notches of a wheel, being spent
        clock::time_point last_tick = clock::now();
        clock::time_point pointer_moved = clock::now();
        std::optional<glm::vec2> jumping_to;
        bool stepping = false;
        clock::time_point stepped{};
        bool square = false;
        bool shift = false, ctrl = false, alt = false;

        /* cross and circle: a press, or a hold */
        std::optional<clock::time_point> cross_since, circle_since;
        bool cross_sent = false;
        static constexpr auto hold = std::chrono::milliseconds(600);

        /* menu */
        std::vector<list> menus;
        std::vector<list> closing;          // still fading
        clock::time_point menu_since{};
        /* window mode */
        bool windows = false;
        clock::time_point windows_since{};
        std::size_t window_selected = 0;
        /* bar */
        clock::time_point bar_until{};
        float bar = 0.0f;

        /* kept between visits */
        json store;

        struct art { std::string_view name; std::unique_ptr<dreamrender::texture> texture; };
        std::vector<art> icons;
        dreamrender::texture* icon(std::string_view name);
};

}

/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
 *
 * Modified by Syndromatic Ltd for OpenXMB.
 * Portions Copyright (C) 2025 Syndromatic Ltd, Kavish Krishnakumar.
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

#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module openxmb.app:main_menu;

import :menu_base;
import dreamrender;
import sdl2;
import vulkan_hpp;
import vma;
import openxmb.utils;
import openxmb.layout;

namespace app {

class main_menu : public action_receiver {
    public:
        main_menu(class shell* xmb);
        void preload(vk::Device device, vma::Allocator allocator, dreamrender::resource_loader& loader);
        void render(dreamrender::gui_renderer& renderer);

        result on_action(action action) override;
    private:
        using time_point = std::chrono::time_point<std::chrono::system_clock>;

        class shell* xmb;

        void render_crossbar(dreamrender::gui_renderer& renderer, time_point now);
        void render_submenu(dreamrender::gui_renderer& renderer, time_point now);

        /* Builds every column from layout::load(). Safe to call again at
         * runtime: it tears down submenu state first and keeps the highlighted
         * column by id where it still exists. */
        void build_menus(dreamrender::resource_loader& loader);
        std::unique_ptr<menu::menu> make_column(const layout::column_spec& column,
            dreamrender::resource_loader& loader);

        /* Polls the layout file's mtime and rebuilds on change. Called once per
         * frame from render(), throttled to layout_check_interval. */
        void check_layout_reload();

        dreamrender::resource_loader* loader = nullptr;
        std::vector<std::string> column_ids;
        std::optional<std::filesystem::file_time_type> layout_mtime;
        std::chrono::steady_clock::time_point last_layout_check{};
        constexpr static auto layout_check_interval = std::chrono::seconds(1);

        enum class direction {
            left,
            right,
            up,
            down
        };

        void select(int index);
        void select_menu_item(int index);
        void select_submenu_item(int index);
        bool select_relative(direction dir);
        bool activate_current(action action);
        bool back();

        std::vector<std::unique_ptr<menu::menu>> menus;
        int selected = 0;

        /*
         * Crossbar motion, measured off firmware 4.93's vsh.self under RPCS3.
         *
         * The console does not tween over a fixed duration. Every frame it
         * moves the rendered position a constant fraction of the *remaining*
         * distance toward the selection, which itself jumps instantly on
         * input:
         *
         *     pos += (target - pos) * k,   k = 0.2411 per frame at 60 Hz
         *
         * Captured at 165 fps with a direction held, the remaining distance
         * decays by a constant 0.759 every console frame — the signature of
         * this model and of no other. Fitted against the same step, the
         * exponential scores RMS 0.0128 where the 167 ms out-quad this
         * replaced scores 0.1115, and simulating the full eight-step slide
         * tracks the capture to within 0.024 icon pitches.
         *
         * Held direction: the console repeats after 300 ms, then every 50 ms.
         * Because the target runs ahead of a position that only ever closes a
         * fraction of the gap, the lag grows from 1.00 to 1.31 icon widths and
         * the bar visibly speeds up — a 1.3x wind-up that emerges from a
         * constant k rather than from any acceleration curve, and that a
         * per-step tween cannot produce because it restarts at zero velocity.
         *
         * Stored as a time constant so it is frame-rate independent; OpenXMB
         * does not run at the console's 60 Hz.
         *     tau = -1 / (60 * ln(1 - 0.2411)) = 60.4 ms
         *
         * Measurements: /satassd/rpcs3-xmb/notes/xmb-scroll-timing.md.
         */
        constexpr static float scroll_time_constant = 0.0604f;

        /* Advances real_selection toward `selected`. Called once per frame. */
        void advance_crossbar(time_point now);

        /* Rendered crossbar position, in column indices. This chases the
         * selection continuously instead of being replayed from a transition
         * timestamp, which is what lets a held direction wind up rather than
         * restart from rest on every step. */
        float real_selection = 0.0f;
        std::optional<time_point> last_frame;

        int last_selected = 0;

        int last_selected_menu_item = 0;
        time_point last_selected_menu_item_transition;
        constexpr static auto transition_menu_item_duration = std::chrono::milliseconds(167);

        bool in_submenu = false;
        menu::menu* current_submenu = nullptr;
        std::vector<menu::menu*> submenu_stack;
        time_point last_submenu_transition;
        /* Opening a column is a snappier move than scrolling one. */
        constexpr static auto transition_submenu_activate_duration = std::chrono::milliseconds(133);

        int last_selected_submenu_item = 0;
        time_point last_selected_submenu_item_transition;
        constexpr static auto transition_submenu_item_duration = std::chrono::milliseconds(133);
};

/*
 * Crossbar proportions, measured against PS3 captures.
 *
 * The category label is much smaller than the icon it sits under — roughly
 * three tenths of it — and sits just below with a small gap, not flush against
 * it. Getting either wrong is immediately obvious next to a real XMB.
 */
constexpr float category_label_scale = 0.28f;
constexpr float category_label_gap = 1.06f;

/*
 * Horizontal pitch of the crossbar, as a multiple of the icon's own drawn size.
 *
 * Re-measured 2026-08-11, and this supersedes the 2.545 recorded before it.
 * That figure divided the console's icon *spacing* by the width of the visible
 * glyph, but the code multiplies by `base_size`, which is the drawn quad — and
 * the quad is wider than the glyph, because the firmware's icon art carries
 * transparent padding. Dividing by the two different things inflated the pitch
 * by about half.
 *
 * Measured the same way on both, from captures at 2560x1440: the console
 * spaces icons 241.5px apart with an 84px visible glyph, where OpenXMB drew
 * them 367px apart with an 86px glyph. The glyphs match; only the spacing was
 * wrong. Correcting against the drawn quad gives 241.5 / 140.6 = 1.717.
 *
 * The arithmetic check is decisive: at 2.545 the eight gaps between nine
 * categories span 2936px on a 2560px screen, so the crossbar ran off both
 * edges and only six icons were ever visible. At 1.717 it spans 1932px and all
 * nine fit, as they do on the console.
 */
constexpr float crossbar_pitch = 1.717f;

/* Position easing: fast departure, gentle settle. RetroArch's XMB_EASING_XY. */
constexpr float ease_out_quad(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * (2.0f - t);
}

/* Fade easing, which holds full brightness longer than a quad would.
 * RetroArch's XMB_EASING_ALPHA. */
inline float ease_out_circ(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return std::sqrt(1.0f - (t - 1.0f) * (t - 1.0f));
}

}

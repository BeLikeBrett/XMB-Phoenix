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
#include <functional>
#include <string>
#include <vector>

export module phoenix.app:choice_overlay;

import dreamrender;
import sdl2;
import vulkan_hpp;
import vma;
import phoenix.utils;
import :component;
import glm;

namespace app {

export class choice_overlay : public component, public action_receiver {
    public:
        choice_overlay(std::vector<std::string> choices, unsigned int selection_index = 0,
            std::function<void(unsigned int)> confirm_callback = [](unsigned int){},
            std::function<void()> cancel_callback = [](){}
        );
        // Optional colour swatches to display next to each choice (same length as choices or empty)
        void set_colour_swatches(const std::vector<glm::vec3>& cols) { swatches = cols; }
        /* For over a film, where nobody knows how bright it is behind the words. */
        void set_shade(float k) { shade = k; }

        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;

        [[nodiscard]] bool is_opaque() const override { return false; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        /* The console draws an option list inside the column, under the value it
         * belongs to, rather than in a dialog that takes the screen -- so the
         * shell must not dim or blur behind it. It does sit on a translucent
         * plate down the right-hand band, which the list draws itself; see
         * option_panel_* in main_menu.cppm and §7.3c. */
        [[nodiscard]] bool is_inline() const override { return true; }
        /* The panel follows a moment behind the row that comes forward for it, and
         * goes at once (docs/ANIMATIONS.md, §7.3c). */
        [[nodiscard]] std::chrono::milliseconds fade_duration(bool in) const override {
            return std::chrono::milliseconds(in ? 250 : 100);
        }
    private:
        using time_point = std::chrono::time_point<std::chrono::system_clock>;

        std::vector<std::string> choices;
        std::function<void(unsigned int)> confirm_callback;
        std::function<void()> cancel_callback;

        bool select_relative(action dir);

        /* Where the list starts, and how many of its rows fit above the button
         * prompts. Both in screen-height units, from the column's geometry. */
        static float list_top();
        static unsigned int visible_rows();

        unsigned int selection_index = 0;
        unsigned int last_selection_index = 0;
        time_point last_selection_time = std::chrono::system_clock::now();

        constexpr static auto transition_duration = std::chrono::milliseconds(100);

        /* Index of the first option drawn. A list only ever gets the space
         * between the setting row and the button prompts, and the console's own
         * kit has a Scroll widget for lists (§7.3b), so a long one scrolls
         * rather than running off the bottom. How the console picks the window
         * is not filmed; this keeps the selection inside it and moves as little
         * as possible. */
        unsigned int first_visible = 0;

        std::vector<glm::vec3> swatches;
        float shade = 0.0f;
};

}

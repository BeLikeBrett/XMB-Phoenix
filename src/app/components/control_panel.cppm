/* XMB Phoenix — the control panel and picture strip of the viewers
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

#include <chrono>
#include <cstddef>
#include <functional>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module phoenix.app:control_panel;

import dreamrender;
import phoenix.utils;

namespace app {

/*
 * The panel the console's photo viewer and video player have on (triangle): rows of
 * small buttons, the name of the chosen one below, and the controller button that
 * does the same beside it. Art and names are Sony's (docs/MEDIA.md). Where it sits
 * on the screen is decided in the firmware's code, not in its files, so it is inferred.
 */
export class control_panel {
    public:
        struct button {
            const char* art;
            std::string label;
            std::function<result()> run;
            bool enabled = true;
            const char* key = nullptr;
        };
        using rows = std::vector<std::vector<button>>;

        /* `folder` is where in icons/ the art is; each name has an icon, a focus and a shadow. */
        control_panel(dreamrender::resource_loader& loader, std::string folder,
            std::initializer_list<const char*> names, std::initializer_list<const char*> plain);

        bool open = false;
        std::pair<std::size_t, std::size_t> at{0, 0};       // row and place in it

        void tick(float dt);
        [[nodiscard]] float shown() const { return strength; }
        result on_action(action a, const rows& buttons);
        void render(dreamrender::gui_renderer& renderer, const rows& buttons);

        /* A word on what just changed: Sony's little icon plate with its text beside it. */
        void note(std::string_view icon, std::string text);
        void render_note(dreamrender::gui_renderer& renderer);
        /* Centred, at the size the console has it on its 1080 lines, times `scale`. */
        void draw_art(dreamrender::gui_renderer& renderer, std::string_view name, float cx, float cy, float alpha, float scale = 1.0f);

        /* `text` cut to `width` of the screen, with dots. */
        static std::string shortened(dreamrender::gui_renderer& renderer, std::string text, float scale, float width);
    private:
        using clock = std::chrono::steady_clock;
        std::map<std::string, std::unique_ptr<dreamrender::texture>, std::less<>> art;
        float strength = 0.0f;
        std::string note_icon, note_text;
        clock::time_point noted{};
};

/* A row of small pictures along the bottom, the chosen one large in the middle. */
export class picture_strip {
    public:
        struct cell {
            const dreamrender::texture* texture = nullptr;      // none, or not loaded: a grey plate
            std::string label = {};
        };
        bool open = false;
        std::size_t at = 0;

        void tick(float dt);
        [[nodiscard]] float shown() const { return strength; }
        /* Cells on either side of the chosen one that can be seen. */
        static constexpr std::size_t reach = 7;
        void render(dreamrender::gui_renderer& renderer, std::size_t count, const std::function<cell(std::size_t)>& cell_at,
            std::string_view above_left, std::string_view above_right);
    private:
        float strength = 0.0f, place = 0.0f;
        bool settled = false;
};

}

/* XMB Phoenix, a PS3-style console shell for Linux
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

/* A page with a table on it: the console's access point list, its Settings and
 * Connection Status List and its Internet Connection Test are all this. A line of
 * text on top, names of the columns if there are any, the rows, a note below. */
module;

#include <chrono>
#include <string>
#include <vector>

export module phoenix.app:list_page;

import dreamrender;
import phoenix.utils;
import :component;

namespace app {

export class list_page : public component, public action_receiver {
    public:
        struct column {
            float x = 0.0f;         // its left edge
            std::string name = {};
        };

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;
    protected:
        explicit list_page(std::string title) : title(std::move(title)) {}

        /* ✕ on a row, or on a page that cannot be chosen from (row is 0). */
        virtual result picked(unsigned int /*row*/) { return result::unsupported; }

        std::string title, heading, note, enter, back;
        std::vector<column> columns;
        std::vector<std::vector<std::string>> rows;
        bool selectable = false;
        unsigned int selected = 0;
        float first_row = 0.340f, pitch = 0.0465f;
        unsigned int visible = 9;
    private:
        using clock = std::chrono::steady_clock;
        clock::time_point opened = clock::now(), last_frame = opened;
        /* 0 to 1 as something opens over it, such as the side panel with what can
         * be done: the page then makes room, and only the chosen row stays bright. */
        float behind = 0.0f;
        float scroll = 0.0f;        // rows above the first one shown
        /* When each cell got something in it: it eases in from there. */
        std::vector<std::vector<clock::time_point>> filled;
};

}

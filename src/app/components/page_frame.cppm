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

/* What the console's full-screen pages share: two rules across the screen, the
 * title above the first, the buttons below the second. Measured; the numbers and
 * where they come from are with message_overlay::render. */
module;

#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module phoenix.app:page_frame;

import dreamrender;
import glm;
import phoenix.utils;

namespace app {

export class shell;

export namespace page {
    constexpr float top_rule = 0.1851f;
    constexpr float bottom_rule = 0.8177f;

    void frame(dreamrender::gui_renderer& renderer, std::string_view title);
    /* One or two buttons; an empty label leaves its place open. */
    void prompts(dreamrender::gui_renderer& renderer, shell* xmb, std::string_view ok, std::string_view cancel);
    /* Text as the console draws it when it is the one chosen: a soft halo, no box. */
    void chosen_text(dreamrender::gui_renderer& renderer, std::string_view text, float x, float y, float scale);
    /* 0 to 1 over a time, without a jolt at either end. */
    float ease(float value);
}

}

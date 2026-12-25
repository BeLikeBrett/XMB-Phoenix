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

module;

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

module phoenix.app;

import :page_frame;
import :main_menu; // text_scale / cap_height, so type here matches the crossbar's

import dreamrender;
import glm;

namespace app::page {

float ease(float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    return value * value * (3.0f - 2.0f * value);
}

void frame(dreamrender::gui_renderer& renderer, std::string_view title) {
    const float rule_h = std::max(1.0f, static_cast<float>(renderer.frame_size.height)/720.0f)
        / static_cast<float>(renderer.frame_size.height);

    /* The band between the rules is washed a little darker so the question
     * reads over whatever the shell left behind; the bands outside it are
     * darker still. The rules themselves are near-white hairlines. */
    renderer.draw_rect(glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, top_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.42f));
    renderer.draw_rect(glm::vec2(0.0f, bottom_rule), glm::vec2(1.0f, 1.0f - bottom_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.42f));
    renderer.draw_rect(glm::vec2(0.0f, top_rule), glm::vec2(1.0f, bottom_rule - top_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.22f));
    renderer.draw_rect(glm::vec2(0.0f, top_rule), glm::vec2(1.0f, rule_h),
        glm::vec4(1.0f, 1.0f, 1.0f, 0.80f));
    renderer.draw_rect(glm::vec2(0.0f, bottom_rule), glm::vec2(1.0f, rule_h),
        glm::vec4(1.0f, 1.0f, 1.0f, 0.80f));

    /*
     * Title, above the top rule and left-aligned — not centred.
     *
     * Placed by its *descender* rather than its cap top: a cap top of
     * 0.1563 H puts the ink bottom of a word like "Settings" at
     * 0.1563 + 0.0298 + 0.193x0.0382 = 0.1935, i.e. straight through the
     * rule at 0.1851. Rodin's descender is 193/1000 em (§5.1), so the line
     * is lifted to clear the rule by a comfortable margin instead.
     */
    if(!title.empty()) {
        constexpr float title_em = 0.0298f/cap_height;
        constexpr float descender = 0.193f*title_em;
        constexpr float title_gap = 0.008f;
        renderer.draw_text(title, 0.0888f,
            top_rule - title_gap - descender - 0.0298f,
            text_scale(title_em), glm::vec4(1.0f));
    }
}

void chosen_text(dreamrender::gui_renderer& renderer, std::string_view text, float x, float y, float scale) {
    draw_glowing_text(renderer, text, x, y, scale, 1.0f);     // the halo only
    renderer.draw_text(text, x, y, scale, glm::vec4(1.0f));
}

void prompts(dreamrender::gui_renderer& renderer, shell* xmb, std::string_view ok, std::string_view cancel) {
    /* The prompt row, below the bottom rule: centred pairs, white glyphs,
     * no plate. */
    const float prompt_scale = text_scale(0.0149f/cap_height);
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    constexpr float prompt_y = 0.8344f;
    constexpr float glyph_h = 0.0177f;
    const float glyph_w_x = glyph_h/aspect;
    constexpr float glyph_gap = 0.0091f;
    const std::array<std::pair<::action, std::string_view>, 2> prompts{{
        {action::ok, ok},
        {action::cancel, cancel},
    }};
    constexpr std::array<float, 2> prompt_centres{0.4021f, 0.6251f};
    for(std::size_t i = 0; i < prompts.size(); i++) {
        const auto& [a, label] = prompts[i];
        if(label.empty()) {
            continue;
        }
        const float label_w = renderer.measure_text(label, prompt_scale).x;
        const float total = glyph_w_x + glyph_gap + label_w;
        float x = prompt_centres[i] - total/2.0f;
        xmb->draw_button_glyph(renderer, a, x, prompt_y - (glyph_h - 0.0149f)/2.0f, glyph_h, false);
        renderer.draw_text(label, x + glyph_w_x + glyph_gap, prompt_y, prompt_scale);
    }
}

}

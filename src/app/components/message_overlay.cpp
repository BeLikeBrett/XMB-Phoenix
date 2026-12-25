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
#include <functional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include <chrono>
#include <cmath>

module phoenix.app;
import :message_overlay;
import :main_menu; // text_scale / cap_height, so type here matches the crossbar's

import dreamrender;
import glm;
import spdlog;

namespace app {
    namespace {
        float smooth01(float value) {
            value = std::clamp(value, 0.0f, 1.0f);
            return value * value * (3.0f - 2.0f * value);
        }
    }

    message_overlay::message_overlay(std::string title, std::string message, std::vector<std::string> choices,
        std::function<void(unsigned int)> confirm_callback, bool cancelable, std::function<void()> cancel_callback,
        unsigned int selected
    ) : title(std::move(title)), message(std::move(message)), choices(std::move(choices)),
        confirm_callback(std::move(confirm_callback)), cancelable(cancelable), cancel_callback(std::move(cancel_callback)),
        selected(selected)
    {
    }

    /*
     * The console's confirmation screen, measured off a real one
     * (docs/notes, the author's capture of Restore Default Settings, 2026-08-15;
     * 1915x1075, i.e. 16:9). It is not a floating box — it is a *page*: two
     * full-width rules with the question and the answers in the band between
     * them, the row's own icon and title above the top rule, and the button
     * prompts below the bottom one.
     *
     *   top rule              0.1851 H        bottom rule       0.8177 H
     *   title left edge       0.0888 W        title cap height  0.0298 H
     *   title cap top         0.1563 H        icon left edge    0.0574 W
     *   question cap top      0.4586 H        cap height        0.0214 H, centred
     *   answers cap top       0.5265 H        cap height        0.0177 H
     *   answer centres        0.4603 W and 0.5431 W
     *   prompt row cap top    0.8344 H        label cap height  0.0149 H
     *   prompt glyph          0.0167-0.0186 H, 0.009 W to its label
     *   prompt group centres  0.4021 W and 0.6251 W
     *
     * Cap heights are converted to ems through Rodin's 0.780 (§5.1) and drawn
     * with main_menu's text_scale(), so the type here is on the same footing as
     * the crossbar's.
     *
     * Note the prompt row is *centred* here and carries no plate, where the
     * shell's own corner row is right-aligned on a grey plate. Both are
     * measured; they are simply different rows, which is why this draws its own
     * rather than calling shell::render_controller_buttons.
     */
    void message_overlay::render(dreamrender::gui_renderer& renderer, shell* xmb) {
        if(choices.empty()) {
            selected = 0;
        } else {
            selected = std::min<unsigned int>(selected, static_cast<unsigned int>(choices.size() - 1));
        }

        using clock = std::chrono::steady_clock;
        const float age = std::chrono::duration<float>(clock::now() - start_time).count();
        const float settle = smooth01(age / 0.28f);
        renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, settle));

        const float aspect = static_cast<float>(renderer.aspect_ratio);
        const float rule_h = std::max(1.0f, static_cast<float>(renderer.frame_size.height)/720.0f)
            / static_cast<float>(renderer.frame_size.height);

        constexpr float top_rule = 0.1851f;
        constexpr float bottom_rule = 0.8177f;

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

        /* The question. Multi-line messages stack upward from the measured
         * line so the first line keeps its place. */
        const float msg_scale = text_scale(0.0214f/cap_height);
        std::vector<std::string_view> lines;
        for(const auto line : std::views::split(message, '\n')) {
            lines.emplace_back(line);
        }
        const float line_gap = 0.0214f*1.6f;
        float y = 0.4586f;
        for(const auto& line : lines) {
            const float w = renderer.measure_text(line, msg_scale).x;
            renderer.draw_text(line, 0.5005f - w/2.0f, y, msg_scale, glm::vec4(1.0f));
            y += line_gap;
        }

        /*
         * The answers. The selected one is simply brighter — peak 255 against
         * 229 on the console, with a soft glyph-shaped halo around it (its
         * local background reads 70 against 44) and *no* outline, box or
         * underline. The glow does not pulse; the console's is static.
         */
        const float choice_scale = text_scale(0.0177f/cap_height);
        constexpr float first_centre = 0.4603f;
        constexpr float centre_pitch = 0.5431f - 0.4603f;
        const float choice_y = 0.5265f + (static_cast<float>(lines.size()) - 1)*line_gap;
        for(unsigned int i = 0; i < choices.size(); i++) {
            const auto& choice = choices[i];
            const float w = renderer.measure_text(choice, choice_scale).x;
            const float x = first_centre + centre_pitch*static_cast<float>(i) - w/2.0f;
            if(i == selected) {
                const float px = 1.3f/static_cast<float>(renderer.frame_size.width);
                const float py = 1.3f/static_cast<float>(renderer.frame_size.height);
                for(int ring = 1; ring <= 3; ring++) {
                    const glm::vec4 glow(1.0f, 1.0f, 1.0f, 0.10f/static_cast<float>(ring));
                    const float ox = px*static_cast<float>(ring);
                    const float oy = py*static_cast<float>(ring);
                    for(auto o : {glm::vec2{ox,0}, {-ox,0}, {0,oy}, {0,-oy},
                                  {ox,oy}, {-ox,oy}, {ox,-oy}, {-ox,-oy}}) {
                        renderer.draw_text(choice, x+o.x, choice_y+o.y, choice_scale, glow);
                    }
                }
            }
            renderer.draw_text(choice, x, choice_y, choice_scale,
                i == selected ? glm::vec4(1.0f) : glm::vec4(0.72f, 0.72f, 0.72f, 1.0f));
        }

        /* The prompt row, below the bottom rule: centred pairs, white glyphs,
         * no plate. */
        const float prompt_scale = text_scale(0.0149f/cap_height);
        constexpr float prompt_y = 0.8344f;
        constexpr float glyph_h = 0.0177f;
        const float glyph_w_x = glyph_h/aspect;
        constexpr float glyph_gap = 0.0091f;
        const std::array<std::pair<::action, std::string_view>, 2> prompts{{
            {action::ok, "Enter"},
            {cancelable ? action::cancel : action::none, "Back"},
        }};
        constexpr std::array<float, 2> prompt_centres{0.4021f, 0.6251f};
        for(std::size_t i = 0; i < prompts.size(); i++) {
            const auto& [a, label] = prompts[i];
            if(a == action::none) {
                continue;
            }
            const float label_w = renderer.measure_text(label, prompt_scale).x;
            const float total = glyph_w_x + glyph_gap + label_w;
            float x = prompt_centres[i] - total/2.0f;
            xmb->draw_button_glyph(renderer, a, x, prompt_y - (glyph_h - 0.0149f)/2.0f, glyph_h, false);
            renderer.draw_text(label, x + glyph_w_x + glyph_gap, prompt_y, prompt_scale);
        }
        renderer.pop_color();
    }

    result message_overlay::on_action(action action) {
        switch(action) {
            case action::cancel:
                if(cancelable) {
                    if(cancel_callback) {
                        cancel_callback();
                    }
                    return result::success | result::close | result::cancel_sound;
                }
                return result::unsupported;
            case action::ok:
                if(confirm_callback) {
                    confirm_callback(selected);
                }
                return result::success | result::close | result::confirm_sound;
            case action::left:
                if(choices.empty()) {
                    return result::unsupported | result::error_rumble;
                }
                if(selected > 0) {
                    selected--;
                    return result::success | result::ok_sound;
                }
                return result::unsupported | result::error_rumble;
            case action::right:
                if(choices.empty()) {
                    return result::unsupported | result::error_rumble;
                }
                if(selected + 1 < choices.size()) {
                    selected++;
                    return result::success | result::ok_sound;
                }
                return result::unsupported | result::error_rumble;
            default:
                return result::unsupported;
        }
    }
}

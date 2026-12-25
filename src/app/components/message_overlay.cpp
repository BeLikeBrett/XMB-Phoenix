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
import :page_frame;
import :main_menu; // text_scale / cap_height, so type here matches the crossbar's

import dreamrender;
import glm;
import i18n;
import spdlog;

namespace app {
    using namespace mfk::i18n::literals;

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
        const float settle = page::ease(age / 0.28f);
        renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, settle));

        page::frame(renderer, title);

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
        /* A pair sits either side of the middle; one on its own is in it. */
        const float first_centre = choices.size() == 1 ? 0.5f : 0.4603f;
        constexpr float centre_pitch = 0.5431f - 0.4603f;
        const float choice_y = 0.5265f + (static_cast<float>(lines.size()) - 1)*line_gap;
        // Long answers would touch at that pitch: then side by side, around the middle.
        constexpr float between = 0.0300f;
        float row = -between, widest = 0.0f;
        for(const auto& c : choices) {
            const float w = renderer.measure_text(c, choice_scale).x;
            row += w + between;
            widest = std::max(widest, w);
        }
        const bool wide = widest > centre_pitch*0.7f;
        float next = 0.5f - row/2.0f;
        for(unsigned int i = 0; i < choices.size(); i++) {
            const auto& choice = choices[i];
            const float w = renderer.measure_text(choice, choice_scale).x;
            const float x = wide ? next : first_centre + centre_pitch*static_cast<float>(i) - w/2.0f;
            next += w + between;
            if(i == selected) {
                page::chosen_text(renderer, choice, x, choice_y, choice_scale);
            } else {
                renderer.draw_text(choice, x, choice_y, choice_scale, glm::vec4(0.72f, 0.72f, 0.72f, 1.0f));
            }
        }

        page::prompts(renderer, xmb, "Enter"_(), cancelable ? "Back"_() : std::string{});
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

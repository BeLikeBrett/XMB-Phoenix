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

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

module phoenix.app;
import :choice_overlay;
import :main_menu; // the column's measured geometry, shared with the option list

import dreamrender;
import glm;
import phoenix.utils;
import vulkan_hpp;
import vma;

namespace app {

choice_overlay::choice_overlay(std::vector<std::string> choices, unsigned int selection_index,
    std::function<void(unsigned int)> confirm_callback, std::function<void()> cancel_callback)
    : choices{std::move(choices)}, confirm_callback{std::move(confirm_callback)}, cancel_callback{std::move(cancel_callback)}
{
    if(this->choices.empty()) {
        this->selection_index = 0;
        this->last_selection_index = 0;
    } else {
        this->selection_index = std::min<unsigned int>(selection_index, static_cast<unsigned int>(this->choices.size() - 1));
        this->last_selection_index = this->selection_index;
    }
}

result choice_overlay::on_action(action action) {
    switch(action) {
        case action::cancel:
            if(cancel_callback) {
                cancel_callback();
            }
            return result::close | result::back_sound;
        case action::ok:
            if(choices.empty()) {
                return result::unsupported | result::error_rumble;
            }
            if(confirm_callback) {
                confirm_callback(selection_index);
            }
            return result::close | result::confirm_sound;
        case action::up:
            return select_relative(action::up) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::down:
            return select_relative(action::down) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        default:
            return result::unsupported | result::error_rumble;
    }
}

bool choice_overlay::select_relative(action dir) {
    if(choices.empty()) {
        return false;
    }

    if(dir == action::up) {
        if(selection_index <= 0) {
            return false;
        }
        last_selection_index = selection_index;
        last_selection_time = std::chrono::system_clock::now();
        selection_index = (selection_index + choices.size() - 1) % choices.size();
    } else if(dir == action::down) {
        if(selection_index >= choices.size() - 1) {
            return false;
        }
        last_selection_index = selection_index;
        last_selection_time = std::chrono::system_clock::now();
        selection_index = (selection_index + 1) % choices.size();
    } else {
        return false;
    }
    return true;
}

/*
 * The list's first row is centred on the setting row's own centre line — it
 * takes the place of the value rather than opening underneath it.
 *
 * Measured on the console's own frame (`31-optionlist-open.png`, the *PS -
 * Upscaler* list): the first option's centre solves to 0.4668 H against 0.4667 H
 * for the row's icon, i.e. the same line to within a pixel at 1080p.
 *
 * The capture cannot distinguish this from "the *selected* option lands on the
 * row line", because the setting's value there was the list's first option. This
 * takes the simpler reading; a capture of a setting sitting on a later option
 * would settle it.
 */
float choice_overlay::list_top() {
    return row_center_y(0.0f);
}

unsigned int choice_overlay::visible_rows() {
    /* A list has the room between its first row and the button prompts. That
     * bound is ours: §7.3c fixes the pitch and the column but never filmed a
     * list long enough to need scrolling. */
    const float span = button_row_y - option_row_pitch - list_top();
    const auto rows = static_cast<int>(span/option_row_pitch) + 1;
    return static_cast<unsigned int>(std::max(1, rows));
}

void choice_overlay::render(dreamrender::gui_renderer& renderer, class shell* xmb) {
    if(choices.empty()) {
        return;
    }

    /* Frost what is behind the plate. Asked for every frame the list is drawn,
     * so it ends the moment the list does — see shell::request_blur_region. */
    if(xmb != nullptr) {
        xmb->request_blur_region({option_panel_x, 0.0f, 1.0f - option_panel_x, 1.0f});
    }

    auto now = std::chrono::system_clock::now();
    double selected = selection_index;
    auto time_since_transition = std::chrono::duration<double>(now - last_selection_time);
    if(time_since_transition < transition_duration) {
        double p = std::clamp(time_since_transition / transition_duration, 0.0, 1.0);
        p = p * p * (3.0 - 2.0 * p);
        selected = last_selection_index + (selected - last_selection_index) * p;
    }

    const unsigned int visible = std::min<unsigned int>(visible_rows(),
        static_cast<unsigned int>(choices.size()));
    if(selection_index < first_visible) {
        first_visible = selection_index;
    } else if(selection_index >= first_visible + visible) {
        first_visible = selection_index - visible + 1;
    }
    if(first_visible + visible > choices.size()) {
        first_visible = static_cast<unsigned int>(choices.size()) - visible;
    }

    /*
     * The panel the list sits on, the full height of the screen: brightest at its
     * left edge and gone well before the right one. It comes in from a little to
     * the right, and the rows with it. See option_panel_* in main_menu.cppm.
     */
    const float in = xmb != nullptr ? xmb->inline_overlay_progress() : 1.0f;
    const float slide = option_panel_slide*(1.0f - in)*(1.0f - in);
    const float panel_x = option_panel_x + slide;
    if(shade > 0.0f) {
        renderer.draw_rect({panel_x, 0.0f}, {1.0f - panel_x, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, shade));
    }
    {
        using vertex = dreamrender::simple_renderer::vertex_data;
        const auto tint = [](float a) {
            return glm::vec4{option_panel_colour.r, option_panel_colour.g, option_panel_colour.b, a};
        };
        for(std::size_t i = 0; i + 1 < option_panel_falloff.size(); i++) {
            const auto [x0, a0] = option_panel_falloff[i];
            const auto [x1, a1] = option_panel_falloff[i + 1];
            /* One stretch of texture over all the strips: the renderer softens the
             * edges of each, and inner ones would show as lines. */
            const float u0 = x0/option_panel_falloff.back().x, u1 = x1/option_panel_falloff.back().x;
            renderer.draw_quad(std::array{
                vertex{{panel_x + x0, 0.0f}, tint(a0), {u0, 0.0f}},
                vertex{{panel_x + x1, 0.0f}, tint(a1), {u1, 0.0f}},
                vertex{{panel_x + x0, 1.0f}, tint(a0), {u0, 1.0f}},
                vertex{{panel_x + x1, 1.0f}, tint(a1), {u1, 1.0f}},
            });
        }
    }
    renderer.draw_rect({panel_x, 0.0f}, {option_panel_edge_w, 1.0f}, option_panel_edge_colour);

    const float column = option_column_x + slide;
    const float top = list_top();
    const float scale = text_scale(option_label_size);
    /* draw_text's y is the cap top, so a row's text sits half a cap height
     * above its centre line -- the same correction the column's labels make. */
    const float cap_offset = cap_height*option_label_size/2.0f;

    for(unsigned int i = first_visible; i < first_visible + visible; i++) {
        const double d = std::abs(static_cast<double>(i) - selected);
        double focus = 1.0 - std::clamp(d, 0.0, 1.0);
        focus = focus * focus * (3.0 - 2.0 * focus);

        const float y = top + option_row_pitch*static_cast<float>(i - first_visible);
        const float alpha = static_cast<float>(glm::mix<double>(option_alpha, 1.0, focus));

        // Optional colour swatch square, to the left of the option's label.
        if(i < swatches.size()) {
            const float sq = option_label_size*cap_height;
            const glm::vec2 pos{column - (sq + option_label_size*0.4f)/static_cast<float>(renderer.aspect_ratio),
                                y - sq/2.0f};
            const glm::vec2 size{sq/static_cast<float>(renderer.aspect_ratio), sq};
            renderer.draw_rect(pos - glm::vec2{0.0015f, 0.0015f}, size + glm::vec2{0.003f, 0.003f},
                glm::vec4(0.0f, 0.0f, 0.0f, 0.34f));
            renderer.draw_rect(pos, size, glm::vec4(swatches[i], alpha));
        }

        const std::string& entry = choices[i];
        if(focus > 0.02) {
            draw_glowing_text(renderer, entry, column, y - cap_offset, scale,
                static_cast<float>(focus));
        }
        renderer.draw_text(entry, column, y - cap_offset, scale, glm::vec4(1, 1, 1, alpha));
    }
}

}

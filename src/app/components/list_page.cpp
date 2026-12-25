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
#include <chrono>
#include <cmath>
#include <string>
#include <vector>

module phoenix.app;

import :list_page;
import :page_frame;
import :main_menu; // text_scale / cap_height, so type here matches the crossbar's

import dreamrender;
import glm;

namespace app {

void list_page::render(dreamrender::gui_renderer& renderer, shell* xmb) {
    const auto now = clock::now();
    const float dt = std::min(std::chrono::duration<float>(now - last_frame).count(), 0.1f);
    last_frame = now;
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, page::ease(std::chrono::duration<float>(now - opened).count()/0.28f)));
    page::frame(renderer, title);
    behind += ((xmb->on_top(this) ? 0.0f : 1.0f) - behind)*(1.0f - std::exp(-dt/0.06f));
    // How much is left of something this wide: nothing where the panel is.
    const auto left_of = [&](float x, float width) { return 1.0f - behind*(x + width > option_panel_x ? 1.0f : 0.65f); };
    const auto text = [&](const std::string& s, float x, float y, float scale, float brightness) {
        const float a = left_of(x, renderer.measure_text(s, scale).x);
        renderer.draw_text(s, x, y, scale, glm::vec4(brightness, brightness, brightness, a));
    };

    // The console's sizes of the question and of the answers
    const float big = text_scale(0.0214f/cap_height);
    const float small = text_scale(0.0177f/cap_height);
    const float tiny = text_scale(0.0149f/cap_height);
    if(!heading.empty()) {
        text(heading, 0.5f - renderer.measure_text(heading, big).x/2.0f, 0.2370f, big, 1.0f);
    }
    for(const auto& c : columns) {
        text(c.name, c.x, first_row - 0.0400f, tiny, 0.72f);
    }

    const auto count = static_cast<unsigned int>(rows.size());
    selected = count == 0 ? 0 : std::min(selected, count - 1);
    const float last = count > visible ? static_cast<float>(count - visible) : 0.0f;
    const float at = static_cast<float>(selected);
    const float most = std::min(at, last);
    const float least = std::clamp(at - static_cast<float>(visible) + 1.0f, 0.0f, most);
    const float target = std::clamp(std::round(scroll), least, most);
    scroll += (std::clamp(scroll, 0.0f, last) - scroll) + (target - scroll)*(1.0f - std::exp(-dt/0.05f));

    filled.resize(rows.size());
    for(unsigned int r = 0; r < count; r++) {
        filled[r].resize(rows[r].size());
        const float place = static_cast<float>(r) - scroll;
        // Rows leaving at either end fade over half a step.
        const float edge = std::clamp(std::min(place + 1.0f, static_cast<float>(visible) - place)*2.0f - 1.0f, 0.0f, 1.0f);
        const float y = first_row + place*pitch;
        for(std::size_t c = 0; c < rows[r].size() && c < columns.size(); c++) {
            const auto& cell = rows[r][c];
            if(cell.empty()) {
                filled[r][c] = {};
                continue;
            }
            if(filled[r][c] == clock::time_point{}) {
                filled[r][c] = now;
            }
            const float in = page::ease(std::chrono::duration<float>(now - filled[r][c]).count()/0.25f);
            if(edge <= 0.0f) {
                continue;
            }
            // A long name stops where the next column starts.
            const float end = c + 1 < columns.size() ? columns[c + 1].x - 0.012f : 0.96f;
            std::string cut = cell;
            while(cut.size() > 4 && renderer.measure_text(cut, small).x > end - columns[c].x) {
                cut.resize(cut.size() - (cut.ends_with("...") ? 4 : 1));
                while(!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80) { cut.pop_back(); }
                if(!cut.empty() && static_cast<unsigned char>(cut.back()) >= 0xC0) { cut.pop_back(); }
                cut += "...";
            }
            renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, edge*in));
            if(selectable && r == selected) {
                const bool under = columns[c].x + renderer.measure_text(cut, small).x > option_panel_x;
                renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, under ? 1.0f - behind : 1.0f));
                page::chosen_text(renderer, cut, columns[c].x, y, small);
                renderer.pop_color();
            } else {
                text(cut, columns[c].x, y, small, selectable ? 0.72f : 1.0f);
            }
            renderer.pop_color();
        }
    }
    if(last > 0.0f) {
        // The console's scroll bar: eight by 172 on its 1080 lines, at the side
        const float height = static_cast<float>(visible)*pitch;
        const float share = static_cast<float>(visible)/static_cast<float>(count);
        const float width = 0.0030f, x = 0.9112f;
        renderer.draw_rect({x, first_row}, {width, height}, glm::vec4(1.0f, 1.0f, 1.0f, 0.12f*(1.0f - behind)));
        renderer.draw_rect({x, first_row + height*(1.0f - share)*scroll/last}, {width, height*share}, glm::vec4(1.0f, 1.0f, 1.0f, 0.60f*(1.0f - behind)));
    }

    if(!note.empty()) {
        text(note, 0.5f - renderer.measure_text(note, tiny).x/2.0f, 0.7850f, tiny, 0.80f);
    }
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, 1.0f - behind));
    page::prompts(renderer, xmb, enter, back);
    renderer.pop_color();
    if(behind > 0.001f) {
        // The wave is quieter there too, so the panel's own rows stand out.
        renderer.draw_rect({option_panel_x, 0.0f}, {1.0f - option_panel_x, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f*behind));
    }
    renderer.pop_color();
}

result list_page::on_action(action action) {
    switch(action) {
        case action::cancel:
            return result::success | result::close | result::cancel_sound;
        case action::ok:
            return enter.empty() || (selectable && rows.empty()) ? result::unsupported : picked(selected);
        case action::up:
        case action::down: {
            const bool can = selectable && (action == action::up ? selected > 0 : selected + 1 < rows.size());
            if(!can) {
                return result::unsupported | result::error_rumble;
            }
            selected += action == action::up ? -1 : 1;
            return result::success | result::ok_sound;
        }
        default:
            return result::unsupported;
    }
}

}

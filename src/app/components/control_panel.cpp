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

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module phoenix.app;

import :control_panel;
import :main_menu;

import dreamrender;
import glm;
import phoenix.config;

namespace app {

namespace {

constexpr float line = 1.0f/1080.0f;
constexpr float button_pitch = 76.0f*line;
constexpr float panel_top = 0.700f, panel_pitch = 0.072f;
constexpr float label_y = 0.905f, label_scale = 0.0444f;

float column(std::size_t i, std::size_t count) {
    return static_cast<float>(i) - 0.5f*static_cast<float>(count - 1);
}
void chase(float& v, float goal, float dt, float tau) {
    v += (goal - v)*(1.0f - std::exp(-dt/tau));
    if(std::abs(goal - v) < 0.0005f) { v = goal; }
}
glm::vec4 white(float a) { return {1.0f, 1.0f, 1.0f, a}; }

}

control_panel::control_panel(dreamrender::resource_loader& loader, std::string folder,
    std::initializer_list<const char*> names, std::initializer_list<const char*> plain)
{
    const auto load = [&](const std::string& name) {
        auto t = std::make_unique<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
        loader.loadTexture(t.get(), config::CONFIG.asset_directory/"icons"/folder/(name + ".png"));
        art[name] = std::move(t);
    };
    for(const std::string name : names) {
        for(const char* kind : {"", "_focus", "_shadow"}) { load(name + kind); }
    }
    for(const char* name : plain) { load(name); }
}

void control_panel::tick(float dt) {
    chase(strength, open ? 1.0f : 0.0f, dt, 0.05f);
}

result control_panel::on_action(action a, const rows& buttons) {
    at.first = std::min(at.first, buttons.size() - 1);
    at.second = std::min(at.second, buttons[at.first].size() - 1);
    if(a == action::ok) {
        const auto& b = buttons[at.first][at.second];
        return b.enabled ? b.run() : result::unsupported | result::error_rumble;
    }
    if(a == action::left || a == action::right) {
        const std::size_t count = buttons[at.first].size();
        if(a == action::left ? at.second == 0 : at.second + 1 >= count) {
            return result::unsupported;
        }
        at.second += a == action::left ? static_cast<std::size_t>(-1) : 1;
        return result::success;
    }
    if(a == action::up || a == action::down) {
        if(a == action::up ? at.first == 0 : at.first + 1 >= buttons.size()) {
            return result::unsupported;
        }
        // To whichever button is nearest straight above or below.
        const float x = column(at.second, buttons[at.first].size());
        at.first += a == action::up ? static_cast<std::size_t>(-1) : 1;
        const auto& row = buttons[at.first];
        at.second = 0;
        for(std::size_t i = 1; i < row.size(); i++) {
            if(std::abs(column(i, row.size()) - x) < std::abs(column(at.second, row.size()) - x) - 0.01f) {
                at.second = i;
            }
        }
        return result::success;
    }
    return result::unsupported;
}

void control_panel::draw_art(dreamrender::gui_renderer& renderer, std::string_view name, float cx, float cy, float alpha, float scale) {
    const auto it = art.find(name);
    if(it == art.end() || !it->second->loaded) {
        return;
    }
    const auto& t = *it->second;
    const float h = scale*static_cast<float>(t.height)*line, w = scale*static_cast<float>(t.width)*line;
    renderer.draw_image(t, cx - w*0.5f/static_cast<float>(renderer.aspect_ratio), cy - h*0.5f, w, h, white(alpha));
}

void control_panel::render(dreamrender::gui_renderer& renderer, const rows& buttons) {
    if(strength <= 0.004f) {
        return;
    }
    const float k = strength, aspect = static_cast<float>(renderer.aspect_ratio);
    const std::size_t row_at = std::min(at.first, buttons.size() - 1);
    const std::size_t col_at = std::min(at.second, buttons[row_at].size() - 1);
    for(std::size_t r = 0; r < buttons.size(); r++) {
        for(std::size_t i = 0; i < buttons[r].size(); i++) {
            const auto& b = buttons[r][i];
            const float x = 0.5f + column(i, buttons[r].size())*button_pitch/aspect, y = panel_top + static_cast<float>(r)*panel_pitch;
            const bool here = r == row_at && i == col_at;
            const float strong = k*(b.enabled ? 1.0f : 0.35f);
            const std::string name = b.art;
            draw_art(renderer, name + "_shadow", x + 2.0f*line/aspect, y + 2.0f*line, strong);
            draw_art(renderer, name, x, y, strong*(here ? 1.0f : 0.8f));
            if(here) {
                draw_art(renderer, name + "_focus", x, y, strong);
            }
        }
    }
    const auto& b = buttons[row_at][col_at];
    const float w = renderer.measure_text(b.label, label_scale).x;
    const auto key = b.key ? art.find(b.key) : art.end();
    const float key_w = key != art.end() && key->second->loaded ? (static_cast<float>(key->second->width) + 10.0f)*line/aspect : 0.0f;
    const float x = 0.5f - 0.5f*(w + key_w);
    draw_text_shadow(renderer, b.label, x, label_y, label_scale, k);
    renderer.draw_text(b.label, x, label_y, label_scale, white(k));
    if(key_w > 0.0f) {
        draw_art(renderer, b.key, x + w + key_w*0.5f + 5.0f*line/aspect, label_y + 0.25f*cap_height*label_scale + 0.006f, 0.8f*k);
    }
}

void control_panel::note(std::string_view icon, std::string text) {
    note_icon = icon;
    note_text = std::move(text);
    noted = clock::now();
}
void control_panel::render_note(dreamrender::gui_renderer& renderer) {
    const float t = std::chrono::duration<float>(clock::now() - noted).count();
    const float k = std::clamp((2.2f - t)/0.3f, 0.0f, 1.0f);
    if(note_text.empty() || k <= 0.0f) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    constexpr float side = 58.0f*line, y = 0.075f, scale = 0.040f;
    const glm::vec4 plate(0.0f, 0.0f, 0.0f, 0.65f*k);
    float x = 0.05f;
    if(!note_icon.empty()) {
        renderer.draw_rect({x, y}, {side/aspect, side}, plate);
        draw_art(renderer, note_icon, x + side*0.5f/aspect, y + side*0.5f, k, 0.72f);
        x += (side + 6.0f*line)/aspect;
    }
    const float pad = 18.0f*line/aspect;
    renderer.draw_rect({x, y}, {renderer.measure_text(note_text, scale).x + 2.0f*pad, side}, plate);
    renderer.draw_text(note_text, x + pad, y + side*0.5f - 0.36f*cap_height*scale, scale, white(k));
}

std::string control_panel::shortened(dreamrender::gui_renderer& renderer, std::string text, float scale, float width) {
    if(renderer.measure_text(text, scale).x <= width) {
        return text;
    }
    while(text.size() > 1 && renderer.measure_text(text + "...", scale).x > width) {
        while(text.size() > 1 && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) { text.pop_back(); }
        text.pop_back();
    }
    return text + "...";
}

void picture_strip::tick(float dt) {
    chase(strength, open ? 1.0f : 0.0f, dt, 0.05f);
    if(!settled) {
        place = static_cast<float>(at);     // it opens where it is, without a run-up
        settled = true;
    }
    chase(place, static_cast<float>(at), dt, 0.055f);
    if(!open && strength <= 0.0f) {
        settled = false;
    }
}

void picture_strip::render(dreamrender::gui_renderer& renderer, std::size_t count, const std::function<cell(std::size_t)>& cell_at,
    std::string_view above_left, std::string_view above_right)
{
    if(strength <= 0.004f || count == 0) {
        return;
    }
    const float k = strength, aspect = static_cast<float>(renderer.aspect_ratio);
    /* Every cell is as wide as a 16:9 picture, so running along it is even. */
    constexpr float height = 0.105f, wide = height*16.0f/9.0f, gap = 0.012f, large = 1.36f;
    constexpr float middle = 0.835f, scale = 0.034f;
    const float rise = (1.0f - k)*0.04f;
    renderer.draw_rect({0.0f, 0.690f + rise}, {1.0f, 0.310f}, glm::vec4(0.0f, 0.0f, 0.0f, 0.62f*k));

    const auto first = static_cast<std::size_t>(std::max(0.0f, std::floor(place) - static_cast<float>(reach)));
    for(std::size_t i = first; i < count && static_cast<float>(i) <= place + static_cast<float>(reach) + 1.0f; i++) {
        const float away = static_cast<float>(i) - place;
        const float near = std::clamp(1.0f - std::abs(away), 0.0f, 1.0f);
        const float size = 1.0f + (large - 1.0f)*near;
        // The large one pushes its neighbours aside by what it has grown.
        const float push = std::clamp(away, -1.0f, 1.0f)*(large - 1.0f)*0.5f*wide;
        const float cx = 0.5f + (away*(wide + gap) + push)/aspect, cy = middle + rise;
        const auto c = cell_at(i);
        float w = wide*size, h = height*size;
        const glm::vec2 box{w, h};
        const float light = k*(0.55f + 0.45f*near);
        if(c.texture && c.texture->loaded && c.texture->height > 0) {
            const float shape = static_cast<float>(c.texture->width)/static_cast<float>(c.texture->height);
            if(shape > box.x/box.y) { h = w/shape; } else { w = h*shape; }
        }
        if(near > 0.0f) {
            const float rim = 0.0035f;
            renderer.draw_rect({cx - (w*0.5f + rim)/aspect, cy - h*0.5f - rim}, {(w + 2.0f*rim)/aspect, h + 2.0f*rim}, white(0.95f*near*k));
        }
        if(c.texture && c.texture->loaded) {
            renderer.draw_rect({cx - w*0.5f/aspect, cy - h*0.5f}, {w/aspect, h}, glm::vec4(0.0f, 0.0f, 0.0f, k));
            renderer.draw_image(*c.texture, cx - w*0.5f/aspect, cy - h*0.5f, w, h, white(light));
        } else {
            renderer.draw_rect({cx - w*0.5f/aspect, cy - h*0.5f}, {w/aspect, h}, glm::vec4(0.16f, 0.16f, 0.17f, k));
        }
        if(near > 0.5f && !c.label.empty()) {
            const float text_w = renderer.measure_text(c.label, scale).x;
            renderer.draw_text(c.label, 0.5f - text_w*0.5f, 0.925f + rise, scale, white(k*(2.0f*near - 1.0f)));
        }
    }
    renderer.draw_text(above_left, 0.05f, 0.703f + rise, scale, white(k));
    renderer.draw_text(above_right, 0.95f - renderer.measure_text(above_right, scale).x, 0.703f + rise, scale, white(0.8f*k));
}

}

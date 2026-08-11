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
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

module openxmb.app;

import sdl2;
import spdlog;
import i18n;
import glm;
import vulkan_hpp;
import vma;
import dreamrender;

import openxmb.config;
import openxmb.layout;
import openxmb.session;
import :menu_base;
import :menu_utils;
import :applications_menu;
import :games_menu;
import :settings_menu;
import :users_menu;
import :files_menu;

using namespace mfk::i18n::literals;

namespace app {

main_menu::main_menu(app::shell* xmb) : xmb(xmb) {

}

namespace {

/* Translated fallback name for a stock column id. Layout files may override it
 * with an explicit "name", but then the name is verbatim and untranslated —
 * which is the right trade for a personal layout. */
std::string default_column_name(const std::string& id) {
    if(id == "users")       return "Users"_();
    if(id == "settings")    return "Settings"_();
    if(id == "photo")       return "Photo"_();
    if(id == "music")       return "Music"_();
    if(id == "video")       return "Video"_();
    if(id == "tv")          return "TV"_();
    if(id == "game")        return "Game"_();
    if(id == "application") return "Application"_();
    if(id == "network")     return "Network"_();
    if(id == "friends")     return "Friends"_();
    return id;
}

std::filesystem::path resolve_icon(const layout::column_spec& column) {
    const auto& assets = config::CONFIG.asset_directory;
    if(column.icon.empty()) {
        return assets / ("icons/icon_category_" + column.id + ".png");
    }
    std::filesystem::path icon{column.icon};
    return icon.is_absolute() ? icon : assets / icon;
}

std::filesystem::path resolve_path(const std::string& path) {
    if(path == "$pictures") return config::CONFIG.picturesPath;
    if(path == "$music")    return config::CONFIG.musicPath;
    if(path == "$videos")   return config::CONFIG.videosPath;

    if(path.starts_with("~/")) {
        if(const char* home = std::getenv("HOME"); home && *home) {
            return std::filesystem::path(home) / path.substr(2);
        }
    }
    return path;
}

}

std::unique_ptr<menu::menu> main_menu::make_column(
    const layout::column_spec& column, dreamrender::resource_loader& loader)
{
    using ::menu::make_simple;
    using ::menu::make_simple_of;

    auto name = column.name.empty() ? default_column_name(column.id) : column.name;
    auto icon = resolve_icon(column);

    if(column.type == "users") {
        return make_simple<menu::users_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "settings") {
        return make_simple<menu::settings_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "files") {
        return make_simple<menu::files_menu>(std::move(name), std::move(icon), loader, xmb,
            resolve_path(column.path), loader);
    }
    if(column.type == "applications") {
        if(column.category.empty()) {
            return make_simple<menu::applications_menu>(std::move(name), std::move(icon), loader, xmb, loader);
        }
        return make_simple<menu::applications_menu>(std::move(name), std::move(icon), loader, xmb, loader,
            ::menu::categoryFilter(column.category));
    }
    if(column.type == "games") {
        auto order = column.category == "alphabetical"
            ? menu::games_menu::sort_order::alphabetical
            : menu::games_menu::sort_order::recent;
        return make_simple<menu::games_menu>(std::move(name), std::move(icon), loader, xmb, loader, order);
    }
    if(column.type == "placeholder") {
        return make_simple_of<menu::menu>(std::move(name), std::move(icon), loader);
    }

    spdlog::warn("Layout: column \"{}\" has unknown type \"{}\", rendering it as a placeholder",
        column.id, column.type);
    return make_simple_of<menu::menu>(std::move(name), std::move(icon), loader);
}

void main_menu::build_menus(dreamrender::resource_loader& loader) {
    auto spec = layout::load();

    /* Submenu state points into the old `menus`, so it has to go before the
     * vector is replaced. Reloading the layout drops you back to the crossbar. */
    if(current_submenu) {
        current_submenu->on_close();
    }
    submenu_stack.clear();
    current_submenu = nullptr;
    in_submenu = false;

    /* Keep the highlighted column across a reload where we can — matching by id
     * rather than index, so inserting a column to the left doesn't move you. */
    std::string previously_selected;
    if(selected >= 0 && static_cast<std::size_t>(selected) < column_ids.size()) {
        previously_selected = column_ids[selected];
    }

    menus.clear();
    column_ids.clear();
    menus.reserve(spec.columns.size());
    column_ids.reserve(spec.columns.size());

    for(const auto& column : spec.columns) {
        menus.push_back(make_column(column, loader));
        column_ids.push_back(column.id);
    }

    selected = 0;
    if(!previously_selected.empty()) {
        auto it = std::ranges::find(column_ids, previously_selected);
        if(it != column_ids.end()) {
            selected = static_cast<int>(std::distance(column_ids.begin(), it));
        }
    }
    last_selected = selected;

    if(menus.empty()) {
        /* layout::load() always yields at least one column, so this means every
         * factory call failed. Better an empty crossbar than a crash. */
        spdlog::error("Layout produced no columns at all");
        return;
    }
    menus[selected]->on_open();
}

void main_menu::preload(vk::Device device, vma::Allocator allocator, dreamrender::resource_loader& loader) {
    this->loader = &loader;
    layout_mtime = layout::layout_mtime();
    build_menus(loader);
}

void main_menu::check_layout_reload() {
    if(!loader) {
        return;
    }

    auto now = std::chrono::steady_clock::now();
    if(now - last_layout_check < layout_check_interval) {
        return;
    }
    last_layout_check = now;

    auto mtime = layout::layout_mtime();
    if(mtime == layout_mtime) {
        return;
    }
    layout_mtime = mtime;

    spdlog::info("Layout file changed, rebuilding the crossbar");
    build_menus(*loader);
}

result main_menu::on_action(action action) {
    switch(action) {
        case action::left:
            return select_relative(direction::left) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::right:
            return select_relative(direction::right) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::up:
            return select_relative(direction::up) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::down:
            return select_relative(direction::down) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::ok:
        case action::options:
        case action::extra:
            return activate_current(action) ? result::success : result::unsupported | result::error_rumble;
        case action::cancel:
            return back() ? (result::success | result::back_sound) : result::unsupported | result::error_rumble;
        default:
            return result::unsupported;
    }
    return result::unsupported;
}

bool main_menu::select_relative(direction dir) {
    if(menus.empty()) {
        return false;
    }
    if(!in_submenu) {
        if(dir == direction::left) {
            if(selected > 0) {
                select(selected-1);
                return true;
            }
        } else if(dir == direction::right) {
            if(selected < menus.size()-1) {
                select(selected+1);
                return true;
            }
        } else if(dir == direction::up) {
            auto& menu = menus[selected];
            if(menu->get_selected_submenu() > 0) {
                select_menu_item(menu->get_selected_submenu()-1);
                return true;
            }
        } else if(dir == direction::down) {
            auto& menu = menus[selected];
            if(menu->get_selected_submenu() < menu->get_submenus_count()-1) {
                select_menu_item(menu->get_selected_submenu()+1);
                return true;
            }
        }
    } else {
        auto& menu = current_submenu;
        if(dir == direction::up) {
            if(menu->get_selected_submenu() > 0) {
                select_submenu_item(menu->get_selected_submenu()-1);
                return true;
            }
        } else if(dir == direction::down) {
            if(menu->get_selected_submenu() < menu->get_submenus_count()-1) {
                select_submenu_item(menu->get_selected_submenu()+1);
                return true;
            }
        }
    }
    return false;
}
bool main_menu::activate_current(action action) {
    auto& menu = *menus[selected];
    auto res = menu.activate(action);
    if(res == result::submenu) {
        /* Same stale-index hazard as render_crossbar: a menu can shrink under
         * the selection while a rebuild is in flight. */
        menu::menu* target = current_submenu ? current_submenu : &menu;
        if(target->get_selected_submenu() >= target->get_submenus_count()) {
            return false;
        }
        auto& entry = target->get_submenu(target->get_selected_submenu());
        if(auto submenu = dynamic_cast<menu::menu*>(&entry)) {
            if(submenu->get_submenus_count() > 0) {
                if(current_submenu) {
                    submenu_stack.push_back(current_submenu);
                }

                current_submenu = submenu;
                current_submenu->on_open();

                if(!in_submenu) {
                    in_submenu = true;
                    last_submenu_transition = std::chrono::system_clock::now();
                }
                return true;
            }
        }
        return false;
    }
    return res == result::success;
}
bool main_menu::back() {
    if(in_submenu) {
        current_submenu->on_close();
        if(submenu_stack.empty()) {
            current_submenu = nullptr;
            in_submenu = false;
            last_submenu_transition = std::chrono::system_clock::now();
        } else {
            current_submenu = submenu_stack.back();
            submenu_stack.pop_back();
        }
        return true;
    }
    return false;
}

void main_menu::select(int index) {
    if(index == selected) {
        return;
    }
    if(index < 0 || index >= menus.size()) {
        return;
    }

    last_selected = selected;
    selected = index;

    menus[last_selected]->on_close();
    menus[selected]->on_open();

    last_selected_menu_item = menus[selected]->get_selected_submenu();
}
void main_menu::select_menu_item(int index) {
    auto& menu = menus[selected];
    if(index == menu->get_selected_submenu()) {
        return;
    }
    if(index < 0 || index >= menu->get_submenus_count()) {
        return;
    }

    last_selected_menu_item = menu->get_selected_submenu();
    last_selected_menu_item_transition = std::chrono::system_clock::now();
    menu->select_submenu(index);
}
void main_menu::select_submenu_item(int index) {
    auto& menu = current_submenu;
    if(index == menu->get_selected_submenu()) {
        return;
    }
    if(index < 0 || index >= menu->get_submenus_count()) {
        return;
    }

    last_selected_submenu_item = menu->get_selected_submenu();
    last_selected_submenu_item_transition = std::chrono::system_clock::now();
    menu->select_submenu(index);
}

void main_menu::render(dreamrender::gui_renderer& renderer) {
    constexpr glm::vec4 active_color(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr glm::vec4 inactive_color(0.25f, 0.25f, 0.25f, 0.25f);

    check_layout_reload();

    /* Global, not per-column: the supervisor must keep tracking a running game
     * while the user browses other columns. */
    session::poll();

    if(menus.empty()) {
        return;
    }
    menus[selected]->tick();

    auto now = std::chrono::system_clock::now();
    advance_crossbar(now);

    auto time_since_transition = std::chrono::duration<double>(now - last_submenu_transition);
    double partial = std::clamp(time_since_transition / transition_submenu_activate_duration, 0.0, 1.0);
    partial = in_submenu ? partial : 1.0 - partial;
    bool in_submenu_now = in_submenu || partial > 0.0;

    renderer.push_color(glm::mix(active_color, inactive_color, partial));
    render_crossbar(renderer, now);
    renderer.pop_color();

    std::vector<std::pair<action, std::string>> buttons{};
    buttons.reserve(5);
    menus[selected]->get_button_actions(buttons);
    if(in_submenu_now && current_submenu) {
        render_submenu(renderer, now);
        current_submenu->get_button_actions(buttons);
    }
    xmb->render_controller_buttons(renderer, 0.5f, 0.9f, buttons);
}

/*
 * The console applies a fixed fraction per 60 Hz frame; expressing that as
 * 1 - exp(-dt/tau) reproduces it exactly at 60 Hz and stays correct at the
 * refresh rates OpenXMB actually runs at.
 */
void main_menu::advance_crossbar(time_point now) {
    const float target = static_cast<float>(selected);
    if(!last_frame) {
        last_frame = now;
        real_selection = target;
        return;
    }
    const float dt = std::chrono::duration<float>(now - *last_frame).count();
    last_frame = now;

    /* A stalled frame — a column rebuilding, a surface handover — must not
     * teleport the bar, so the step is capped rather than trusted. */
    real_selection += (target - real_selection) *
        (1.0f - std::exp(-std::min(dt, 0.1f) / scroll_time_constant));

    /* An exponential only approaches its target. Below a hundredth of a column
     * the rest is sub-pixel, so settle exactly instead of creeping forever. */
    if(std::abs(target - real_selection) < 0.01f) {
        real_selection = target;
    }
}

void main_menu::render_crossbar(dreamrender::gui_renderer& renderer, time_point now) {
    double submenu_transition = ease_out_quad(static_cast<float>(std::clamp(
        std::chrono::duration<double>(now - last_submenu_transition) / transition_submenu_activate_duration, 0.0, 1.0)));
    submenu_transition = in_submenu ? submenu_transition : 1.0 - submenu_transition;
    bool in_submenu_now = in_submenu || submenu_transition > 0.0;

    const glm::vec2 base_pos = glm::mix(
        glm::vec2(0.35f/renderer.aspect_ratio, 0.25f),
        glm::vec2(0.30f/renderer.aspect_ratio, 0.25f),
        submenu_transition);
    /*
     * Category icon size, measured off the console rather than guessed.
     *
     * Icon *height* is the honest measure here: the glyphs are drawn into a
     * square quad but differ in width (a music note against a film strip), so
     * comparing widths compares artwork, not scale.
     *
     * From 2560x1440 captures of both, with a column open: the console's icon
     * glyphs stand 124px tall where OpenXMB's stood 74px — the console's are
     * 1.68x larger, which is the whole of the "it looks zoomed out" problem.
     * The glyph fills about 51% of its quad (74px of 144px at base_size 0.1),
     * so the console's quad is 124/0.514 = 241px = 0.167 of screen height.
     * Two earlier passes got this wrong by comparing "median icon height"
     * across all the icons at once — useless, because the glyphs fill wildly
     * different fractions of their quads (0.42 for game, 0.70 for
     * application), so each capture averaged a different mix. Comparing the
     * same crop of both at the same scale instead: 0.185 was about 1.3x too
     * large, and 0.145 matches.
     *
     * It does not shrink when a column opens; the console dims the crossbar
     * instead of scaling it.
     */
    const double base_size = 0.145;

    const float selected_f = static_cast<float>(selected);

    const auto selected_menu_x = base_pos.x;
    float x = selected_menu_x - (base_size*crossbar_pitch)/renderer.aspect_ratio*real_selection;

    for (int i = 0; i < menus.size(); i++) {
        if(i == selected && in_submenu_now) {
            x += (base_size*crossbar_pitch)/renderer.aspect_ratio;
            continue; // the selected menu is rendered as part of the submenu
        }

        auto& menu = menus[i];
        renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, category_icon_alpha));
        if(config::CONFIG.iconGlassRefraction) {
            renderer.draw_image_glass(menu->get_icon(), x, base_pos.y, base_size, base_size);
        } else {
            renderer.draw_image_a(menu->get_icon(), x, base_pos.y, base_size, base_size);
        }
        renderer.pop_color();
        if(i == selected) {
            /* The label is centred on the icon and noticeably smaller than it.
             * draw_image_a's horizontal extent is scaleX/aspect_ratio, so the
             * icon's centre is half of that from its left edge. */
            renderer.draw_text(menu->get_name(),
                x + (base_size*0.5f)/renderer.aspect_ratio,
                base_pos.y + base_size*category_label_gap,
                base_size*category_label_scale,
                glm::vec4(1, 1, 1, 1), true);
        }
        x += (base_size*crossbar_pitch)/renderer.aspect_ratio;
    }

    // This is spectacularly bad code, but it will work for now
    x = selected_menu_x - ((base_size*crossbar_pitch)/renderer.aspect_ratio)*(real_selection - selected_f);
    auto& menu = menus[selected];
    /* Menus rebuild themselves off-thread (the file scanner, the game library),
     * so between a rebuild starting and the selection being reset the stored
     * index can point past the end. Clamp here rather than trusting it: an
     * out-of-range get_submenu() throws, and nothing above catches it. */
    const int submenu_count = static_cast<int>(menu->get_submenus_count());
    int selected_submenu = std::min(static_cast<int>(menu->get_selected_submenu()),
        std::max(0, submenu_count - 1));
    float partial_transition = 1.0f;
    float partial_y = 0.0f;
    if(selected_submenu != last_selected_menu_item) {
        auto time_since_transition = std::chrono::duration<double>(now - last_selected_menu_item_transition);
        if(time_since_transition > transition_menu_item_duration) {
            last_selected_menu_item = selected_submenu;
        } else {
            partial_transition = ease_out_quad(static_cast<float>(
                std::clamp(time_since_transition / transition_menu_item_duration, 0.0, 1.0)));
            partial_y = (selected_submenu - last_selected_menu_item) * (1.0f - partial_transition);
        }
    }
    {
        float y = base_pos.y - (base_size*submenu_head_gap) + partial_y*base_size*submenu_head_gap;
        if(last_selected_menu_item > selected_submenu) {
            y += base_size*glm::mix(submenu_row_pitch, submenu_head_gap, 1.0f-partial_transition);
        } else if(last_selected_menu_item < selected_submenu) {
            y += base_size*glm::mix(-submenu_head_gap, 0.0f, partial_transition);
            y += base_size*glm::mix(submenu_row_pitch, 0.0f, partial_transition);
            y += base_size*submenu_row_pitch;
        } else {
            y += base_size*submenu_row_pitch;
        }
        for(int i=selected_submenu-1; i >= 0 && y >= -base_size*submenu_row_pitch; i--) {
            auto& submenu = menu->get_submenu(i);
            if(config::CONFIG.iconGlassRefraction) {
                renderer.draw_image_glass(submenu.get_icon(), x+(base_size*0.2f)/renderer.aspect_ratio, y, base_size*0.6f, base_size*0.6f);
            } else {
                renderer.draw_image_a(submenu.get_icon(), x+(base_size*0.2f)/renderer.aspect_ratio, y, base_size*0.6f, base_size*0.6f);
            }
            if(!in_submenu_now)
                renderer.draw_text(submenu.get_name(), x+(base_size*crossbar_pitch)/renderer.aspect_ratio, y+(base_size*0.3f), base_size*0.4f, glm::vec4(0.7, 0.7, 0.7, 1), false, true);
            y -= base_size*submenu_row_pitch;
        }
    }
    {
        float y = base_pos.y + (base_size*submenu_head_gap) - (base_size*submenu_row_pitch) + partial_y*base_size*submenu_head_gap;
        if(last_selected_menu_item > selected_submenu) {
            y += base_size*glm::mix(submenu_row_pitch, submenu_head_gap, 1.0f-partial_transition);
        } else {
            y += base_size*submenu_row_pitch;
        }
        for(int i=selected_submenu, count = menu->get_submenus_count(); i<count && y < 1.0f; i++) {
            auto& submenu = menu->get_submenu(i);
            if(i == selected_submenu) {
                if(!in_submenu_now) {
                    double size = base_size*glm::mix(0.6, 1.2, partial_transition);
                double text_size = base_size*glm::mix(0.4, 0.6, partial_transition);
                    if(config::CONFIG.iconGlassRefraction) {
                        renderer.draw_image_glass(submenu.get_icon(), x+(base_size*0.5f-size/2.0f)/renderer.aspect_ratio, y, size, size);
                    } else {
                        renderer.draw_image_a(submenu.get_icon(), x+(base_size*0.5f-size/2.0f)/renderer.aspect_ratio, y, size, size);
                    }
                    if(!in_submenu_now)
                        {
                            // Consistent glow with message overlay (two rings + pulse)
                            auto t = submenu.get_name();
                            float tx = x+(base_size*crossbar_pitch)/renderer.aspect_ratio;
                            float ty = y+size/2;
                            float ts = text_size;
                            using clock = std::chrono::steady_clock;
                            static clock::time_point t0 = clock::now();
                            float pulse = 0.5f + 0.5f*std::sin(std::chrono::duration<float>(clock::now()-t0).count()*3.6f);
                            float px = 1.3f / static_cast<float>(renderer.frame_size.width);
                            float py = 1.3f / static_cast<float>(renderer.frame_size.height);
                            glm::vec4 g1(1.0f,1.0f,1.0f,0.09f*(0.6f+0.4f*pulse));
                            glm::vec4 g2(1.0f,1.0f,1.0f,0.05f*(0.6f+0.4f*pulse));
                            const glm::vec2 ring1[8]={{px,0},{-px,0},{0,py},{0,-py},{px,py},{-px,py},{px,-py},{-px,-py}};
                            for(auto o:ring1) renderer.draw_text(t, tx+o.x, ty+o.y, ts, g1, false, true);
                            const glm::vec2 ring2[8]={{2*px,0},{-2*px,0},{0,2*py},{0,-2*py},{2*px,2*py},{-2*px,2*py},{2*px,-2*py},{-2*px,-2*py}};
                            for(auto o:ring2) renderer.draw_text(t, tx+o.x, ty+o.y, ts, g2, false, true);
                            renderer.draw_text(t, tx, ty, ts, glm::vec4(1, 1, 1, 1), false, true);
                        }
                }
                y += base_size*glm::mix(submenu_row_pitch, submenu_head_gap, partial_transition);
            }
            else if(i == last_selected_menu_item) {
                double size = base_size*glm::mix(0.6, 1.2, 1.0f-partial_transition);
                double text_size = base_size*glm::mix(0.4, 0.6, 1.0f-partial_transition);
                if(config::CONFIG.iconGlassRefraction) {
                    renderer.draw_image_glass(submenu.get_icon(), x+(0.05f-size/2.0f)/renderer.aspect_ratio, y, size, size);
                } else {
                    renderer.draw_image_a(submenu.get_icon(), x+(0.05f-size/2.0f)/renderer.aspect_ratio, y, size, size);
                }
                if(!in_submenu_now)
                    // Non-selected submenu entries: no glow, just text
                    renderer.draw_text(submenu.get_name(), x+(base_size*crossbar_pitch)/renderer.aspect_ratio, y+size/2, text_size, glm::vec4(1, 1, 1, 1), false, true);
                y += base_size*glm::mix(submenu_row_pitch, submenu_head_gap, 1.0f-partial_transition);
            }
            else {
                if(config::CONFIG.iconGlassRefraction) {
                    renderer.draw_image_glass(submenu.get_icon(), x+(base_size*0.2f)/renderer.aspect_ratio, y, base_size*0.6f, base_size*0.6f);
                } else {
                    renderer.draw_image_a(submenu.get_icon(), x+(base_size*0.2f)/renderer.aspect_ratio, y, base_size*0.6f, base_size*0.6f);
                }
                if(!in_submenu_now)
                    renderer.draw_text(submenu.get_name(), x+(base_size*crossbar_pitch)/renderer.aspect_ratio, y+base_size*0.3f, base_size*0.4f, glm::vec4(0.7, 0.7, 0.7, 1), false, true);
                y += base_size*submenu_row_pitch;
            }
        }
    }
}

void main_menu::render_submenu(dreamrender::gui_renderer& renderer, time_point now) {
    double submenu_transition = ease_out_quad(static_cast<float>(std::clamp(
        std::chrono::duration<double>(now - last_submenu_transition) / transition_submenu_activate_duration, 0.0, 1.0)));
    submenu_transition = in_submenu ? submenu_transition : 1.0 - submenu_transition;

    constexpr auto offset = (0.1f-0.075f)/2.0f;
    const glm::vec2 base_pos = glm::mix(
        glm::vec2(0.35f/renderer.aspect_ratio, 0.25f),
        glm::vec2((0.15f-offset)/renderer.aspect_ratio, 0.25f-2*offset),
        submenu_transition);
    const double base_size = 0.1;

    const auto& selected_menu = *menus[selected];
    const auto& selected_submenu = *current_submenu;

    if(config::CONFIG.iconGlassRefraction) {
        renderer.draw_image_glass(selected_menu.get_icon(), base_pos.x, base_pos.y, 0.1f, 0.1f);
        renderer.draw_image_glass(selected_submenu.get_icon(), base_pos.x, base_pos.y+0.15f, 0.1f, 0.1f);
    } else {
        renderer.draw_image_a(selected_menu.get_icon(), base_pos.x, base_pos.y, 0.1f, 0.1f);
        renderer.draw_image_a(selected_submenu.get_icon(), base_pos.x, base_pos.y+0.15f, 0.1f, 0.1f);
    }

    if(!in_submenu)
        return;
    if(const auto* submenu = dynamic_cast<const menu::menu*>(&selected_submenu)) {
        double selected = submenu->get_selected_submenu();
        auto time_since_transition = std::chrono::duration<double>(now - last_selected_submenu_item_transition);
        if(time_since_transition < transition_submenu_item_duration) {
            selected = last_selected_submenu_item + (selected - last_selected_submenu_item) *
                time_since_transition / transition_submenu_item_duration;
        }

        double offsetY = 0.15f - selected*0.15f;

        for(int i=0; i<submenu->get_submenus_count(); i++) {
            double partial_selection = 0.0;
            if(i == selected) {
                partial_selection = std::clamp(time_since_transition / transition_submenu_item_duration, 0.0, 1.0);
            }

            double size = base_size*glm::mix(0.75, 1.0, partial_selection);
            double offset = (base_size - size) / 4.0;

            double y = base_pos.y+offsetY+0.15f*i;
            if(y < -size || y > 1.0+size)
                continue;

            auto& entry = submenu->get_submenu(i);
            if(config::CONFIG.iconGlassRefraction) {
                renderer.draw_image_glass(entry.get_icon(), base_pos.x + 0.1 + offset, y, size, size);
            } else {
                renderer.draw_image_a(entry.get_icon(), base_pos.x + 0.1 + offset, y, size, size);
            }
            renderer.draw_text(entry.get_name(), base_pos.x + 0.2, y+size/2, size/2, glm::vec4(1, 1, 1, 1), false, true);
            if(i == selected) {
                auto s = renderer.measure_text(entry.get_name(), size/2);
                renderer.draw_text(entry.get_description(), base_pos.x + 0.2, y+size/2 + s.y, size / 3);
            }
        }
    }
}

}

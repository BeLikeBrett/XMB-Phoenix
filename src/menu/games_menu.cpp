/* OpenXMB — unified game library menu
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
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

module openxmb.app;

import spdlog;
import i18n;
import dreamrender;
import openxmb.config;
import openxmb.library;
import :menu_base;
import :menu_utils;
import :games_menu;

using namespace mfk::i18n::literals;

namespace menu {

games_menu::games_menu(std::string name, dreamrender::texture&& icon,
    app::shell* xmb, dreamrender::resource_loader& loader, sort_order order)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader), order(order)
{
    /* Show the cached library straight away so the column is never empty while
     * the rescan runs. On a first ever run the cache is empty and the column
     * fills in a moment later. */
    games = library::load_cache();
    sort_games();
    rebuild_entries();

    start_scan();
}

games_menu::~games_menu() {
    if(scan_thread.joinable()) {
        scan_thread.join();
    }
}

void games_menu::start_scan() {
    if(scanning.exchange(true)) {
        return;
    }
    if(scan_thread.joinable()) {
        scan_thread.join();
    }

    scan_thread = std::thread([this]{
        auto found = library::scan();
        library::save_cache(found);
        {
            std::lock_guard lock(scan_mutex);
            scanned = std::move(found);
        }
        scan_ready = true;
        scanning = false;
    });
}

void games_menu::tick() {
    if(!scan_ready.exchange(false)) {
        return;
    }

    {
        std::lock_guard lock(scan_mutex);
        games = std::move(scanned);
        scanned.clear();
    }
    sort_games();
    rebuild_entries();
    spdlog::debug("Games: rebuilt column with {} entr(y/ies)", entries.size());
}

void games_menu::sort_games() {
    if(order == sort_order::alphabetical) {
        std::ranges::sort(games, [](const library::game& a, const library::game& b) {
            return a.title < b.title;
        });
        return;
    }

    /* Recently played first; anything never played falls to the back in
     * alphabetical order rather than in scan order. */
    std::ranges::sort(games, [](const library::game& a, const library::game& b) {
        if(a.last_played != b.last_played) {
            return a.last_played > b.last_played;
        }
        return a.title < b.title;
    });
}

std::unique_ptr<action_menu_entry> games_menu::make_entry(const library::game& game) {
    dreamrender::texture texture(loader.getDevice(), loader.getAllocator());

    auto entry = std::make_unique<action_menu_entry>(game.title, std::move(texture),
        std::function<result()>{},
        [this, game](action a) {
            if(a == action::ok) {
                return launch(game);
            }
            return result::unsupported;
        });

    /* Cover art if the source gave us any, otherwise the generic category icon
     * so the row still reads as a game rather than as a blank. */
    std::filesystem::path art = game.cover;
    if(art.empty()) {
        art = config::CONFIG.asset_directory / "icons/icon_category_game.png";
    }
    loader.loadTexture(&entry->get_icon(), art);

    return entry;
}

void games_menu::rebuild_entries() {
    entries.clear();
    entries.reserve(games.size());
    for(const auto& game : games) {
        entries.push_back(make_entry(game));
    }
    if(selected_submenu >= entries.size()) {
        selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
    }
}

result games_menu::launch(const library::game& game) {
    if(game.launch_args.empty()) {
        spdlog::warn("Games: {} has no launch command", game.title);
        return result::failure;
    }

    spdlog::info("Games: launching {} ({})", game.title, library::source_name(game.src));
    if(!launch_detached(game.launch_args)) {
        spdlog::warn("Games: failed to launch {}", game.title);
        return result::failure;
    }
    return result::success;
}

result games_menu::activate(action action) {
    if(action == action::extra) {
        spdlog::info("Games: rescanning library");
        start_scan();
        return result::success;
    }
    return simple_menu::activate(action);
}

void games_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
    v.emplace_back(action::ok, "Start"_());
    v.emplace_back(action::extra, "Rescan"_());
}

}

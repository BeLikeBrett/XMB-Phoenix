/* OpenXMB — the PlayStation™Network column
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

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <utility>

module openxmb.app;

import spdlog;
import dreamrender;
import openxmb.config;
import openxmb.friends;
import openxmb.utils;
import :menu_base;
import :psn_menu;

namespace menu {

psn_menu::psn_menu(std::string name, dreamrender::texture&& icon,
    dreamrender::resource_loader& loader)
    : simple_menu(std::move(name), std::move(icon)), loader(loader)
{
    rebuild_entries();
}

void psn_menu::tick() {
    if(::friends::current().revision() == revision) {
        return;
    }
    rebuild_entries();
}

void psn_menu::rebuild_entries() {
    auto& provider = ::friends::current();
    revision = provider.revision();
    const bool in = provider.signed_in();

    /*
     * The console's own Sign In art, decoded out of the firmware's
     * explore_category_psn RCO (tex_Sign_In) rather than drawn by hand. It is
     * the dark disc carrying the four face-button glyphs. Signing out keeps it:
     * the firmware has no separate Sign Out disc, and reusing this one reads
     * better than the blank the row used to have.
     */
    dreamrender::texture signin_icon(loader.getDevice(), loader.getAllocator());
    {
        const auto path = config::CONFIG.asset_directory / "icons" / "icon_psn_signin.png";
        std::error_code ec;
        if(std::filesystem::is_regular_file(path, ec) && !ec) {
            try {
                loader.loadTexture(&signin_icon, path);
            } catch(const std::exception& e) {
                spdlog::debug("PSN: could not load {}: {}", path.string(), e.what());
            }
        }
    }

    auto row = std::make_unique<action_menu_entry>(
        in ? std::string{"Sign Out"} : std::string{"Sign In"},
        std::move(signin_icon),
        [in]() {
            auto& p = ::friends::current();
            const bool ok = in ? p.sign_out() : p.sign_in();
            if(!ok) {
                spdlog::warn("PSN: the provider refused to sign {}", in ? "out" : "in");
                return result::failure;
            }
            return result::success;
        });

    entries.clear();
    entries.push_back(std::move(row));
    selected_submenu = 0;
}

}

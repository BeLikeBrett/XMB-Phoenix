/* XMB Phoenix — the PlayStation™Network column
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
#include <vector>

module phoenix.app;

import spdlog;
import dreamrender;
import i18n;
import phoenix.config;
import phoenix.friends;
import phoenix.steam;
import phoenix.utils;
import :menu_base;
import :menu_utils;
import :choice_overlay;
import :message_overlay;
import :steam_store;
import :psn_menu;

using namespace mfk::i18n::literals;

namespace menu {

psn_menu::psn_menu(std::string name, dreamrender::texture&& icon,
    app::shell* xmb, dreamrender::resource_loader& loader)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader)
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
     * explore_category_psn RCO (tex_Sign_In) rather than drawn by hand — the dark
     * disc carrying the four face-button glyphs. Signing out keeps it: the
     * firmware has no separate Sign Out disc, and reusing this one reads better
     * than a blank.
     *
     * **Loaded through make_simple, not into a local texture** (by request,
     * 2026-08-16): the resource loader fills the icon asynchronously, so it must
     * write into the entry's *own* texture, which lives on the heap for the
     * entry's lifetime. The previous code loaded into a stack texture and then
     * *moved* it into the entry, so the async write landed in the moved-from husk
     * and the disc never appeared. make_simple loads into `entry->get_icon()`,
     * exactly as the Message Box rows do.
     */
    /*
     * Signed **out**: the console's Sign In disc + "Sign In", which signs in.
     * Signed **in**: it becomes **Account Management** (2026-08-16),
     * wearing the firmware's own account icon (explore_category_psn's
     * item_tex_account — a face card with a magnifier).
     *
     * Its options live behind **△**, not behind ✕ (2026-08-16). The
     * account *screen* is still not built, so ✕ has nothing to open; the two
     * things you actually want from this row — signing out, and whether the
     * account comes up by itself next time — are exactly what the console's
     * option list is for, and putting them there costs no screen that does not
     * exist yet. See open_options.
     */
    auto row = in
        ? make_simple<action_menu_entry>(
            std::string{"Account Management"},
            config::CONFIG.asset_directory / "icons/icon_psn_account.png",
            loader,
            []() {
                spdlog::info("PSN: Account Management is not wired up yet");
                return result::unsupported;
            },
            [this](action a) -> result {
                switch(a) {
                    case action::options:
                        return open_options();
                    case action::ok:
                        spdlog::info("PSN: Account Management is not wired up yet");
                        return result::unsupported;
                    default:
                        return result::unsupported;
                }
            },
            std::string{"Adjust settings for your account"})
        : make_simple<action_menu_entry>(
            std::string{"Sign In"},
            config::CONFIG.asset_directory / "icons/icon_psn_signin.png",
            loader,
            [this]() {
                if(!::friends::current().sign_in()) {
                    spdlog::warn("PSN: the provider refused to sign in");
                    xmb->emplace_overlay<app::message_overlay>("Sign In"_(),
                        "Friends are not set up on this computer, or their helper is not running."_(),
                        std::vector<std::string>{"OK"_()}, [](unsigned int){});
                    return result::failure;
                }
                return result::success;
            });

    const auto was = selected_submenu;
    entries.clear();
    entries.push_back(std::move(row));
    if(steam::installed()) {
        /* The console's own shopping bag, `item_tex_ps_store`. */
        entries.push_back(make_simple<action_menu_entry>("Steam Store"_(),
            config::CONFIG.asset_directory / "icons/icon_psn_store.png", loader,
            [this]() {
                xmb->emplace_overlay<app::steam_store>();
                return result::success | result::ok_sound;
            }));
    }
    selected_submenu = was < entries.size() ? was : 0;
}

void psn_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
    if(!v.empty()) {
        return;
    }
    /* Sign In has nothing behind △. Only Account Management offers the prompt,
     * and it is the same row test rebuild_entries used to build it. */
    if(!::friends::current().signed_in()) {
        return;
    }
    v.emplace_back(action::options, "Options");
}

/*
 * The console's option list for the account row: sign out, and the Auto
 * Sign-In switch.
 *
 * **Auto Sign-In does not sign you in or out.** It says what happens the *next*
 * time the account comes up, and the thing that acts on it is the sidecar, in
 * its own process — so flipping it writes config.json (which the sidecar reads
 * at startup) and tells any running sidecar the new value so it need not watch
 * the file. Nothing about the current session changes, which is what stops one
 * switch doing two jobs. docs/DISCORD-CLIENT.md §4.
 */
result psn_menu::open_options() {
    const bool on = config::CONFIG.friendsAutoSignIn;
    std::vector<std::string> options{
        "Sign Out",
        std::string{"Auto Sign-In "} + (on ? "On" : "Off"),
    };

    xmb->emplace_overlay<app::choice_overlay>(options, 0, [](unsigned int index) {
        switch(index) {
            case 0:
                if(!::friends::current().sign_out()) {
                    spdlog::warn("PSN: the provider refused to sign out");
                }
                break;
            case 1: {
                const bool next = !config::CONFIG.friendsAutoSignIn;
                config::CONFIG.setFriendsAutoSignIn(next);
                config::CONFIG.save_config();
                /* Best effort: a provider that cannot take it (the stub, or a
                 * sidecar that is not running) still has the value waiting for
                 * it in config.json the next time it starts. */
                ::friends::current().set_auto_signin(next);
                spdlog::info("PSN: auto sign-in is now {}", next ? "on" : "off");
                break;
            }
            default:
                break;
        }
    });
    return result::success;
}

}

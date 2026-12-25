/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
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
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
#if !defined(_WIN32)
#include <pwd.h>
#include <grp.h>
#include <unistd.h>
#endif

module openxmb.app;

import :users_menu;
import :menu_base;
import :menu_utils;
import :message_overlay;
import :choice_overlay;
import sdl2;
import openxmb.config;
import openxmb.utils;
import dreamrender;
import spdlog;
import i18n;

namespace menu {
    using namespace mfk::i18n::literals;

    namespace {

    std::string clean_gecos(const char* gecos, const std::string& fallback)
    {
        if(gecos == nullptr || *gecos == '\0') {
            return fallback;
        }

        std::string value{gecos};
        if(auto comma = value.find(','); comma != std::string::npos) {
            value.erase(comma);
        }
        return value.empty() ? fallback : value;
    }

#if !defined(_WIN32)
    bool group_contains_user(const char* group_name, const std::string& username, gid_t primary_gid)
    {
        auto* group = getgrnam(group_name);
        if(group == nullptr) {
            return false;
        }

        if(group->gr_gid == primary_gid) {
            return true;
        }

        if(group->gr_mem == nullptr) {
            return false;
        }

        for(int i = 0; group->gr_mem[i] != nullptr; ++i) {
            if(username == group->gr_mem[i]) {
                return true;
            }
        }
        return false;
    }

    bool is_admin_user(const std::string& username, gid_t primary_gid)
    {
        return group_contains_user("wheel", username, primary_gid) ||
            group_contains_user("sudo", username, primary_gid) ||
            group_contains_user("admin", username, primary_gid);
    }
#endif

    bool is_login_shell(const char* shell)
    {
        if(shell == nullptr || *shell == '\0') {
            return false;
        }

        std::string shell_name = std::filesystem::path(shell).filename().string();
        return shell_name != "false" && shell_name != "nologin";
    }

    bool load_icon_if_present(dreamrender::resource_loader& loader, action_menu_entry& entry, const std::filesystem::path& path)
    {
        std::error_code ec;
        /* A row with no icon name asks for no icon at all — the check has to be
         * for a regular file, since the empty name resolves to the icons
         * *directory*, which exists and which the loader will happily try (and
         * fail) to decode. */
        if(!std::filesystem::is_regular_file(path, ec) || ec) {
            return false;
        }

        try {
            loader.loadTexture(&entry.get_icon(), path);
            return true;
        } catch(const std::exception& e) {
            spdlog::debug("Failed to load user menu icon {}: {}", path.string(), e.what());
            return false;
        }
    }

    std::unique_ptr<action_menu_entry> make_user_action_entry(
        const std::string& label,
        const std::string& icon_name,
        dreamrender::resource_loader& loader,
        std::function<result()> callback
    ) {
        dreamrender::texture icon_texture(loader.getDevice(), loader.getAllocator());
        auto entry = std::make_unique<action_menu_entry>(
            label,
            std::move(icon_texture),
            std::move(callback)
        );
        load_icon_if_present(loader, *entry, config::CONFIG.asset_directory / "icons" / icon_name);
        return entry;
    }

    void confirm_and_launch(app::shell* xmb, const std::string& title, const std::string& message, std::vector<std::string> args)
    {
        xmb->emplace_overlay<app::message_overlay>(
            title,
            message,
            std::vector<std::string>{"Yes"_(), "No"_()},
            [xmb, title, args = std::move(args)](unsigned int choice) {
                if(choice != 0) {
                    return;
                }
                if(!launch_detached(args)) {
                    xmb->emplace_overlay<app::message_overlay>(
                        title,
                        "The requested system action could not be started."_()
                    );
                }
            },
            true
        );
    }

    bool add_guarded_system_actions(
        std::vector<std::unique_ptr<menu_entry>>& entries,
        app::shell* xmb,
        dreamrender::resource_loader& loader
    ) {
        bool added = false;

        /* No Lock Screen and no Enter Sleep Mode: Brett does not want either,
         * 2026-08-11. The console's own Users column has neither. No Sign Out
         * either, 2026-08-15, for the same reason — the console's Users column
         * offers "Create New User" and "Turn Off System" and nothing else, and
         * the row had no console art to wear. */
#if defined(__linux__)

        if(command_available("systemctl")) {
            entries.push_back(make_user_action_entry("Restart System"_(), "icon_action_reboot.png", loader, [xmb]() {
                confirm_and_launch(
                    xmb,
                    "Restart System"_(),
                    "Are you sure you want to restart the system?"_(),
                    {"systemctl", "reboot"}
                );
                return result::success;
            }));
            entries.push_back(make_user_action_entry("Turn Off System"_(), "icon_action_poweroff.png", loader, [xmb]() {
                confirm_and_launch(
                    xmb,
                    "Turn Off System"_(),
                    "Are you sure you want to turn off the system?"_(),
                    {"systemctl", "poweroff"}
                );
                return result::success;
            }));
            added = true;
        }
#elif defined(__APPLE__)
        if(command_available("osascript")) {
            entries.push_back(make_user_action_entry("Restart System"_(), "icon_action_reboot.png", loader, [xmb]() {
                confirm_and_launch(
                    xmb,
                    "Restart System"_(),
                    "Are you sure you want to restart the system?"_(),
                    {"osascript", "-e", "tell application \"System Events\" to restart"}
                );
                return result::success;
            }));
            entries.push_back(make_user_action_entry("Turn Off System"_(), "icon_action_poweroff.png", loader, [xmb]() {
                confirm_and_launch(
                    xmb,
                    "Turn Off System"_(),
                    "Are you sure you want to turn off the system?"_(),
                    {"osascript", "-e", "tell application \"System Events\" to shut down"}
                );
                return result::success;
            }));
            added = true;
        }
#endif

        return added;
    }

    } // namespace

    user_info::user_info(const std::string& name) : username(name) {
#if defined(_WIN32)
        real_name = name;
        if(const char* profile = std::getenv("USERPROFILE"); profile != nullptr) {
            home_directory = profile;
        } else {
            home_directory = "";
        }
        shell = "";
        uid = 0;
        gid = 0;
        is_active = true;
        is_admin = false;
#else
        struct passwd* pwd = getpwnam(name.c_str());
        if (pwd) {
            real_name = clean_gecos(pwd->pw_gecos, name);
            home_directory = pwd->pw_dir ? pwd->pw_dir : "";
            shell = pwd->pw_shell ? pwd->pw_shell : "";
            uid = static_cast<std::uint64_t>(pwd->pw_uid);
            gid = static_cast<std::uint64_t>(pwd->pw_gid);
            is_active = is_login_shell(pwd->pw_shell);
            is_admin = is_admin_user(name, pwd->pw_gid);
        } else {
            real_name = name;
            home_directory = "";
            shell = "";
            uid = 0;
            gid = 0;
            is_active = false;
            is_admin = false;
        }
#endif
    }

    users_menu::users_menu(std::string name, dreamrender::texture&& icon, app::shell* xmb, dreamrender::resource_loader& loader)
        : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader)
    {
        reload();
    }

    std::vector<user_info> users_menu::scan_users() {
        std::vector<user_info> user_list;

#if defined(_WIN32)
        if(const char* username = std::getenv("USERNAME"); username != nullptr && *username != '\0') {
            user_list.emplace_back(username);
        }
        return user_list;
#else
        try {
            constexpr uid_t min_user_uid =
#if defined(__APPLE__)
                500;
#else
                1000;
#endif

            setpwent();
            while (auto* pwd = getpwent()) {
                if(pwd->pw_uid < min_user_uid || !is_login_shell(pwd->pw_shell)) {
                    continue;
                }

                user_info user(pwd->pw_name ? pwd->pw_name : "");
                if (user.is_active && !user.username.empty()) {
                    user_list.push_back(user);
                }
            }
            endpwent();
        } catch (const std::exception& e) {
            spdlog::warn("Error scanning users: {}", e.what());
            endpwent();
        }

        auto my_uid = static_cast<std::uint64_t>(getuid());
        // Sort users by username
        std::sort(user_list.begin(), user_list.end(), [my_uid](const user_info& a, const user_info& b) {
            if(a.uid == my_uid && b.uid != my_uid) {
                return true;
            }
            if(a.uid != my_uid && b.uid == my_uid) {
                return false;
            }
            return a.username < b.username;
        });

        return user_list;
#endif
    }

    void users_menu::reload() {
        std::string selected_name;
        if(selected_submenu < entries.size()) {
            selected_name = std::string(entries[selected_submenu]->get_name());
        }

        entries.clear();
        users = scan_users();

        /* The console puts the accounts at the *bottom* of this column and the
         * system actions above them — its own order is Turn Off System, Create
         * New User, then the users, with the signed-in one selected. So the
         * rows are built here and appended after the actions below.
         *
         * A profile is shown by its chosen name and picture rather than by a
         * Unix login and a uid. */
        std::vector<std::unique_ptr<menu_entry>> user_entries;
        for (const auto& user : users) {
            dreamrender::texture icon_texture(loader.getDevice(), loader.getAllocator());

#if defined(_WIN32)
            const bool is_me = true;   // the scan only ever yields the current user
#else
            const bool is_me = user.uid == static_cast<std::uint64_t>(getuid());
#endif
            std::string display_name = user.username;
            if(is_me && !config::CONFIG.profileName.empty()) {
                display_name = config::CONFIG.profileName;
            }

            auto entry = std::make_unique<action_menu_entry>(
                display_name,
                std::move(icon_texture),
                std::function<result()>{},
                [this, user](action a) {
                    return activate_user(user, a);
                }
            );

            /* A picture the user picked wins; otherwise the console's own
             * default avatar, so the entry is never a blank square.
             *
             * Not the crossbar's Users glyph: that is a house, and the console
             * draws a *square* avatar plate on the row — the stock set it ships
             * in dev_flash/vsh/resource/explore/user/, of which 000.png is the
             * grey default. Using the house here is what made our user row read
             * as a triangle where the console's is a square. */
            bool loaded = false;
            if(is_me && !config::CONFIG.profilePicture.empty()) {
                loaded = load_icon_if_present(loader, *entry, config::CONFIG.profilePicture);
            }
            if(!loaded) {
                loaded = load_icon_if_present(loader, *entry,
                    config::CONFIG.asset_directory / "icons" / "icon_user_avatar.png");
            }
            if(!loaded) {
                load_icon_if_present(loader, *entry,
                    config::CONFIG.asset_directory / "icons" / "icon_category_users.png");
            }

            user_entries.push_back(std::move(entry));
        }

        // Add Quit option (PS3-style behavior under Users column)
        entries.push_back(make_user_action_entry("Quit XMB"_(), "icon_action_quit.png", loader, [this]() {
            xmb->emplace_overlay<app::message_overlay>(
                "Quit XMB"_(),
                "Are you sure you want to quit the XMB?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [](unsigned int idx) {
                    if(idx == 0) {
                        sdl::Event e{};
                        e.type = sdl::EventType::SDL_QUIT;
                        sdl::PushEvent(&e);
                    }
                },
                true
            );
            return result::success;
        }));

        add_guarded_system_actions(entries, xmb, loader);

        /* The accounts go last, and the signed-in one is where the cursor
         * starts — the console opens this column on the current user, not on
         * its first row. */
        const auto first_user = entries.size();
        first_user_index = static_cast<unsigned int>(first_user);
        for(auto& entry : user_entries) {
            entries.push_back(std::move(entry));
        }

        selected_submenu = static_cast<unsigned int>(
            first_user < entries.size() ? first_user : 0);
        if(!selected_name.empty()) {
            if(auto it = std::ranges::find_if(entries, [&selected_name](const std::unique_ptr<menu_entry>& entry) {
                return std::string_view{entry->get_name()} == selected_name;
            }); it != entries.end()) {
                selected_submenu = static_cast<unsigned int>(std::distance(entries.begin(), it));
            }
        }
    }

    result users_menu::choose_profile_picture() {
        /* Whatever is in the configured Pictures directory, plus the stock XMB
         * user icon so there is always something to pick. */
        std::vector<std::filesystem::path> paths;
        std::vector<std::string> labels;

        auto stock = config::CONFIG.asset_directory / "icons" / "icon_category_users.png";
        std::error_code ec;
        if(std::filesystem::exists(stock, ec)) {
            paths.push_back(stock);
            labels.emplace_back("Default"_());
        }

        constexpr std::array image_extensions{".png", ".jpg", ".jpeg", ".bmp", ".webp"};
        if(std::filesystem::is_directory(config::CONFIG.picturesPath, ec)) {
            for(const auto& entry : std::filesystem::directory_iterator(
                    config::CONFIG.picturesPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
                if(!entry.is_regular_file(ec)) {
                    continue;
                }
                auto extension = entry.path().extension().string();
                std::ranges::transform(extension, extension.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if(std::ranges::find(image_extensions, extension) == image_extensions.end()) {
                    continue;
                }
                paths.push_back(entry.path());
                labels.push_back(entry.path().filename().string());
                if(paths.size() >= 64) {   // a choice list, not a file browser
                    break;
                }
            }
        }

        if(paths.empty()) {
            xmb->emplace_overlay<app::message_overlay>(
                "Change Profile Picture"_(),
                "No pictures were found to choose from."_()
            );
            return result::unsupported;
        }

        xmb->emplace_overlay<app::choice_overlay>(labels, 0,
            [this, paths](unsigned int index) {
                if(index < paths.size()) {
                    config::CONFIG.setProfilePicture(paths[index].string());
                    config::CONFIG.save_config();
                    reload();
                }
            });
        return result::success;
    }

    result users_menu::activate_user(const user_info& user, action action) {
        if (action == action::ok) {
            // Show user information
            std::string info = "Username: " + user.username + "\n";
            info += "Real Name: " + user.real_name + "\n";
            info += "UID: " + std::to_string(user.uid) + "\n";
            info += "GID: " + std::to_string(user.gid) + "\n";
            info += "Home Directory: " + user.home_directory + "\n";
            info += "Shell: " + user.shell + "\n";
            info += "Status: " + std::string(user.is_active ? "Active" : "Inactive") + "\n";
            info += "Role: " + std::string(user.is_admin ? "Administrator" : "User");
            
            xmb->emplace_overlay<app::message_overlay>(
                "User Information"_(),
                info
            );
            return result::success;
        } else if (action == action::options) {
#if defined(_WIN32)
            const bool is_me = true;
#else
            const bool is_me = user.uid == static_cast<std::uint64_t>(getuid());
#endif
            /* Your own profile gets the XMB's profile editing first, the way
             * the console puts Edit Profile at the top of a user's options. */
            if(is_me) {
                std::vector<std::string> options = {
                    "Change Profile Picture"_(),
                    "Reset Profile Picture"_(),
                    "View Information"_(),
                };
                xmb->emplace_overlay<app::choice_overlay>(
                    options, 0, [this, user](unsigned int index) {
                        switch(index) {
                            case 0: return choose_profile_picture();
                            case 1:
                                config::CONFIG.setProfilePicture("");
                                config::CONFIG.save_config();
                                reload();
                                return result::success;
                            default: return activate_user(user, action::ok);
                        }
                    }
                );
                return result::success;
            }

            // Show user options
            std::vector<std::string> options = {
                "View Information"_(),
                "Switch User"_(),
                "Change Password"_()
            };
            
            xmb->emplace_overlay<app::choice_overlay>(
                options, 0, [this, user](unsigned int index) {
                    switch (index) {
                        case 0: // View Information
                            return activate_user(user, action::ok);
                        case 1: { // Switch User
#if defined(__linux__)
                            if(command_available("dm-tool")) {
                                if(!launch_detached({"dm-tool", "switch-to-user", user.username})) {
                                    xmb->emplace_overlay<app::message_overlay>(
                                        "Switch User"_(),
                                        "User switching could not be started."_()
                                    );
                                }
                            } else
#elif defined(__APPLE__)
                            if(command_available("osascript")) {
                                if(!launch_detached({"osascript", "-e", "tell application \"System Events\" to keystroke \"q\" using {control down, command down}"})) {
                                    xmb->emplace_overlay<app::message_overlay>(
                                        "Switch User"_(),
                                        "User switching could not be started."_()
                                    );
                                }
                            } else
#endif
                            {
                                xmb->emplace_overlay<app::message_overlay>(
                                    "Not Available"_(),
                                    "User switching is not available on this system."_()
                                );
                            }
                            return result::close;
                        }
                        case 2: { // Change Password
#if defined(_WIN32)
                            xmb->emplace_overlay<app::message_overlay>(
                                "Not Available"_(),
                                "Password changing is not available on this system."_()
                            );
#else
                            if(auto args = terminal_command({"passwd", user.username}); !args.empty()) {
                                if(!launch_detached(args)) {
                                    xmb->emplace_overlay<app::message_overlay>(
                                        "Change Password"_(),
                                        "Password changing could not be started."_()
                                    );
                                }
                            } else {
                                xmb->emplace_overlay<app::message_overlay>(
                                    "Not Available"_(),
                                    "No terminal emulator is available to run passwd."_()
                                );
                            }
#endif
                            return result::close;
                        }
                        default:
                            return result::unsupported;
                    }
                }
            );
            return result::success;
        }
        return result::unsupported;
    }

    result users_menu::activate(action action) {
        if (action == action::extra) {
            reload();
            return result::success;
        }
        return simple_menu::activate(action);
    }

    void users_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
        if(!v.empty()) {
            return;
        }
        /* Options only while an account is under the cursor. Quit XMB, Restart
         * System and Turn Off System have nothing behind a options press, and
         * offering it there advertises a menu that does not exist. No Refresh
         * prompt at all — reloading the column is not something worth a corner
         * of the screen (Brett, 2026-08-15); the button still works. */
        if(get_selected_submenu() < first_user_index) {
            return;
        }
        v.emplace_back(action::options, "Options"_());
    }

}

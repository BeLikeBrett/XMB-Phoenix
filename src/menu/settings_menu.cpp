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
#include <type_traits>
#include <limits>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <ranges>
#include <string>
#include <vector>


module phoenix.app;

import spdlog;
import i18n;
import dreamrender;
import phoenix.config;
import vulkan_hpp;
import glm;

import :settings_menu;
import :system_rows;

import :choice_overlay;
import :message_overlay;


namespace menu {
    using namespace mfk::i18n::literals;

    namespace {
        /*
         * The console has no toggle widget anywhere: its Settings UI is 161 list
         * widgets against 9 checkbox groups and 5 spinners, and a two-state
         * setting is a two-row list reading `Off` then `On`, in that order — 55
         * of its 101 two-option lists are exactly that (§7.3b). Negative first
         * is the house style throughout: `Disable | Enable`,
         * `Do Not Display | Display`.
         *
         * These readers exist because a row now has to *show* its current value
         * as well as offer the list (§7.3c), and both have to come from the same
         * place or they will drift.
         */
        bool bool_setting(const std::string& key) {
            if(key == "vsync")                   return config::CONFIG.preferredPresentMode == vk::PresentModeKHR::eFifoRelaxed;
            if(key == "controller-rumble")       return config::CONFIG.controllerRumble;
            if(key == "controller-analog-stick") return config::CONFIG.controllerAnalogStick;
            if(key == "show-fps")                return config::CONFIG.showFPS;
            if(key == "show-mem")                return config::CONFIG.showMemory;
            if(key == "icon-glass-refraction")   return config::CONFIG.iconGlassRefraction;
            if(key == "hide-login1-options")     return config::CONFIG.hideLogin1Options;
            if(key == "hide-power-options")      return config::CONFIG.hidePowerOptions;
            if(key == "autostart")               return config::CONFIG.autostart;
            if(key == "background-music")        return config::CONFIG.backgroundMusic;
            if(key == "background-blur")         return config::CONFIG.backgroundBlur;
            if(key == "ingame-mode")             return config::CONFIG.ingameMode;
            if(key == "game-discs")              return config::CONFIG.gameDiscs;
            if(key == "ingame-xmb")              return config::CONFIG.ingameXmb;
            if(key == "steam-in-background")     return config::CONFIG.steamInBackground;
            if(key == "notify-friend-online")    return config::CONFIG.notifyFriendOnline;
            if(key == "notify-friend-offline")   return config::CONFIG.notifyFriendOffline;
            if(key == "notify-message")          return config::CONFIG.notifyMessage;
            return false;
        }

        /* Choosing commits immediately — the console's contract is
         * OnActivatePage -> OnInitMlist -> OnScrollInMlist -> OnPushMlist
         * (commits) -> OnCancelConfig, with no apply step (§7.3b/§7.3c). */
        void set_bool_setting(const std::string& key, bool on) {
            bool changed = false;
            if(key == "vsync") {
                /*
                 * Off means *Immediate*, not Mailbox. Mailbox is still
                 * synchronised to the display -- it just swaps the queued frame
                 * instead of blocking -- so it presents at the refresh rate and
                 * "VSync Off" with a 200 FPS limit sat at 60 anyway, which is
                 * exactly what the author saw (2026-08-15). Immediate presents as
                 * soon as a frame is ready and can tear, which is what turning
                 * VSync off is supposed to mean.
                 */
                auto desired = on ? vk::PresentModeKHR::eFifoRelaxed : vk::PresentModeKHR::eImmediate;
                changed = (config::CONFIG.preferredPresentMode != desired);
                config::CONFIG.setVSync(on);
            } else if(key == "controller-rumble") {
                changed = (config::CONFIG.controllerRumble != on);
                config::CONFIG.setControllerRumble(on);
            } else if(key == "controller-analog-stick") {
                changed = (config::CONFIG.controllerAnalogStick != on);
                config::CONFIG.setControllerAnalogStick(on);
            } else if(key == "show-fps") {
                changed = (config::CONFIG.showFPS != on);
                config::CONFIG.setShowFPS(on);
            } else if(key == "show-mem") {
                changed = (config::CONFIG.showMemory != on);
                config::CONFIG.setShowMemory(on);
            } else if(key == "background-music") {
                changed = (config::CONFIG.backgroundMusic != on);
                config::CONFIG.setBackgroundMusic(on);
            } else if(key == "icon-glass-refraction") {
                changed = (config::CONFIG.iconGlassRefraction != on);
                config::CONFIG.setIconGlassRefraction(on);
            } else if(key == "hide-login1-options") {
                changed = (config::CONFIG.hideLogin1Options != on);
                config::CONFIG.setHideLogin1Options(on);
            } else if(key == "hide-power-options") {
                changed = (config::CONFIG.hidePowerOptions != on);
                config::CONFIG.setHidePowerOptions(on);
            } else if(key == "autostart") {
                changed = (config::CONFIG.autostart != on);
                config::CONFIG.setAutostart(on);
            } else if(key == "background-blur") {
                changed = (config::CONFIG.backgroundBlur != on);
                config::CONFIG.setBackgroundBlur(on);
            } else if(key == "ingame-mode") {
                changed = (config::CONFIG.ingameMode != on);
                config::CONFIG.setIngameMode(on);
            } else if(key == "ingame-xmb") {
                changed = (config::CONFIG.ingameXmb != on);
                config::CONFIG.ingameXmb = on;
            } else if(key == "steam-in-background") {
                changed = (config::CONFIG.steamInBackground != on);
                config::CONFIG.steamInBackground = on;
            } else if(key == "game-discs") {
                changed = (config::CONFIG.gameDiscs != on);
                config::CONFIG.gameDiscs = on;
            } else if(key == "notify-friend-online") {
                changed = (config::CONFIG.notifyFriendOnline != on);
                config::CONFIG.setNotifyFriendOnline(on);
            } else if(key == "notify-friend-offline") {
                changed = (config::CONFIG.notifyFriendOffline != on);
                config::CONFIG.setNotifyFriendOffline(on);
            } else if(key == "notify-message") {
                changed = (config::CONFIG.notifyMessage != on);
                config::CONFIG.setNotifyMessage(on);
            }
            if(changed) {
                config::CONFIG.save_config();
            }
        }

        int int_setting(const std::string& key) {
            if(key == "sample-count") {
                switch(config::CONFIG.sampleCount) {
                    case vk::SampleCountFlagBits::e1:  return 1;
                    case vk::SampleCountFlagBits::e2:  return 2;
                    case vk::SampleCountFlagBits::e8:  return 8;
                    case vk::SampleCountFlagBits::e16: return 16;
                    case vk::SampleCountFlagBits::e32: return 32;
                    case vk::SampleCountFlagBits::e64: return 64;
                    default: return 4;
                }
            }
            if(key == "max-fps") {
                return static_cast<int>(std::clamp(config::CONFIG.maxFPS, 0.0, 1000.0));
            }
            if(key == "controller-cursor-speed") {
                return static_cast<int>(std::round(config::CONFIG.controllerCursorSpeed * 100.0));
            }
            return 0;
        }

        /* The XMB colour swatches. At namespace scope because the row has to
         * name the current one beside its label as well as offer the list. */
        struct colour_item { const char* name; glm::vec3 rgb; bool original; };
        const std::array colour_items{
            colour_item{"Original", {}, true},
            colour_item{"Silver",     {0.75f, 0.75f, 0.80f}, false},
            colour_item{"Gold",       {0.90f, 0.80f, 0.35f}, false},
            colour_item{"Green",      {0.30f, 0.65f, 0.25f}, false},
            colour_item{"Pink",       {0.95f, 0.60f, 0.80f}, false},
            colour_item{"Dark Green", {0.15f, 0.50f, 0.20f}, false},
            colour_item{"Cyan",       {0.50f, 0.85f, 0.95f}, false},
            colour_item{"Blue",       {0.20f, 0.45f, 0.95f}, false},
            colour_item{"Navy",       {0.18f, 0.18f, 0.45f}, false},
            colour_item{"Purple",     {0.60f, 0.30f, 0.70f}, false},
            colour_item{"Orange",     {0.80f, 0.50f, 0.25f}, false},
            colour_item{"Red",        {0.90f, 0.25f, 0.25f}, false},
            colour_item{"Lavender",   {0.70f, 0.60f, 0.90f}, false},
            colour_item{"Grey",       {0.60f, 0.60f, 0.65f}, false},
        };

        /* Original is index 0; anything else is stored as a raw colour, so the
         * current swatch is whichever one it is nearest. */
        unsigned int current_colour() {
            if(config::CONFIG.themeOriginalColour) {
                return 0;
            }
            const auto target = config::CONFIG.themeCustomColour;
            unsigned int best_index = 1;
            float best = std::numeric_limits<float>::max();
            for(size_t i = 1; i < colour_items.size(); ++i) {
                const auto delta = target - colour_items[i].rgb;
                const float d = delta.x*delta.x + delta.y*delta.y + delta.z*delta.z;
                if(d < best) { best = d; best_index = static_cast<unsigned int>(i); }
            }
            return best_index;
        }

        std::string enum_setting(const std::string& key) {
            if(key == "background-type") {
                switch(config::CONFIG.backgroundType) {
                    case config::config::background_type::original: return "original";
                    case config::config::background_type::classic:  return "classic";
                    case config::config::background_type::color:    return "color";
                    case config::config::background_type::image:    return "image";
                    case config::config::background_type::video:    return "video";
                }
            } else if(key == "background-detail") {
                return config::CONFIG.backgroundFine ? "high" : "normal";
            } else if(key == "language") {
                return config::CONFIG.language.empty() ? std::string{"auto"} : config::CONFIG.language;
            } else if(key == "date-time-format") {
                return config::CONFIG.dateTimeFormat;
            } else if(key == "controller-type") {
                auto v = config::CONFIG.controllerType;
                return v.empty() ? std::string{"auto"} : v;
            }
            return {};
        }
    }

    std::unique_ptr<action_menu_entry> entry_base(dreamrender::resource_loader& loader,
        std::string name, std::string description, const std::string& /*key*/,
        std::function<result()> callback, std::function<std::string()> value = {})
    {
        /*
         * Every *leaf* setting row carries the plain wrench, not art of its own.
         * The console is consistent about this: Theme, Colour, Background and
         * Font all take the same bare wrench, and so do PS - Upscaler and PS -
         * Smoothing. A composite wrench+object icon marks a row that *opens* a
         * submenu — Theme Settings, Sound Settings — never a setting inside one.
         *
         * This used to give each row `icon_settings_<key>.png`, which in
         * practice handed leaf rows their parent group's art: Background Type
         * drew Theme Settings' own wrench-and-bar beside it.
         *
         * Glass refraction (if enabled) is applied at draw time.
         */
        return make_simple<option_menu_entry>(std::move(name),
                                              config::CONFIG.asset_directory/"icons"/"icon_settings_generic.png",
                                              loader, std::move(callback), std::move(value), std::move(description));
    }

    std::unique_ptr<action_menu_entry> entry_bool(dreamrender::resource_loader& loader, app::shell* xmb,
        std::string name, std::string description, const std::string& key)
    {
        return entry_base(loader, std::move(name), std::move(description), key,
            [xmb, key](){
                xmb->emplace_overlay<app::choice_overlay>(
                    std::vector<std::string>{"Off"_(), "On"_()}, bool_setting(key) ? 1u : 0u,
                    [key](unsigned int choice) { set_bool_setting(key, choice == 1); }
                );
                return result::success;
            },
            [key]{ return bool_setting(key) ? "On"_() : "Off"_(); });
    }

    /*
     * A two-state row worded the console's way for a *notification*:
     * **`Do Not Display | Display`**, verbatim from Sony's own Notification
     * Messages setting (docs/FRIENDS.md §1.8) — not `Off | On`.
     *
     * Negative first, which is the house style throughout the console's Settings
     * (§7.3b) and the same order `entry_bool` uses.
     */
    std::unique_ptr<action_menu_entry> entry_display(dreamrender::resource_loader& loader, app::shell* xmb,
        std::string name, std::string description, const std::string& key)
    {
        return entry_base(loader, std::move(name), std::move(description), key,
            [xmb, key](){
                xmb->emplace_overlay<app::choice_overlay>(
                    std::vector<std::string>{"Do Not Display"_(), "Display"_()},
                    bool_setting(key) ? 1u : 0u,
                    [key](unsigned int choice) { set_bool_setting(key, choice == 1); }
                );
                return result::success;
            },
            [key]{ return bool_setting(key) ? "Display"_() : "Do Not Display"_(); });
    }

    std::unique_ptr<action_menu_entry> entry_int(dreamrender::resource_loader& loader, app::shell* xmb,
        std::string name, std::string description, const std::string& key, int min, int max, int step = 1)
    {
        return entry_base(loader, std::move(name), std::move(description), key, [xmb, key, min, max, step](){
            std::vector<std::string> choices;
            for(int i = min; i <= max; i += step) {
                choices.push_back(std::to_string(i));
            }

            int value = int_setting(key);
            if(key == "max-fps" && value <= 0) {
                value = min; // treat unlimited as min for selection
            }
            auto current_choice = static_cast<unsigned int>((std::clamp(value, min, max) - min) / step);

            xmb->emplace_overlay<app::choice_overlay>(
                choices, current_choice,
                [key, min, step](unsigned int choice) {
                    int value = static_cast<int>(choice)*step + min;
                    if(key == "sample-count") {
                        vk::SampleCountFlagBits sc = vk::SampleCountFlagBits::e4;
                        switch(value) {
                            case 1: sc = vk::SampleCountFlagBits::e1; break;
                            case 2: sc = vk::SampleCountFlagBits::e2; break;
                            case 4: sc = vk::SampleCountFlagBits::e4; break;
                            case 8: sc = vk::SampleCountFlagBits::e8; break;
                            case 16: sc = vk::SampleCountFlagBits::e16; break;
                            case 32: sc = vk::SampleCountFlagBits::e32; break;
                            case 64: sc = vk::SampleCountFlagBits::e64; break;
                            default: sc = vk::SampleCountFlagBits::e4; break;
                        }
                        if(config::CONFIG.sampleCount != sc) {
                            config::CONFIG.setSampleCount(sc);
                            config::CONFIG.save_config();
                        }
                    } else if(key == "max-fps") {
                        config::CONFIG.setMaxFPS(static_cast<double>(value));
                        config::CONFIG.save_config();
                    } else if(key == "controller-cursor-speed") {
                        double speed = static_cast<double>(value) / 100.0;
                        if(std::abs(config::CONFIG.controllerCursorSpeed - speed) > 0.001) {
                            config::CONFIG.setControllerCursorSpeed(speed);
                            config::CONFIG.save_config();
                        }
                    }
                }
            );
            return result::success;
        },
        [key]{ return std::to_string(int_setting(key)); });
    }
    std::unique_ptr<action_menu_entry> entry_int(dreamrender::resource_loader& loader, app::shell* xmb,
        std::string name, std::string description, const std::string& key, std::ranges::range auto values)
        requires std::is_integral_v<std::ranges::range_value_t<decltype(values)>>
    {
        return entry_base(loader, std::move(name), std::move(description), key, [xmb, key, values](){
            std::vector<std::string> choices;
            for(auto v : values) {
                choices.push_back(std::to_string(v));
            }
            /* Was hardcoded to 0, so the list always opened on its first option
             * whatever the setting was actually set to. It has to be right now
             * that the row shows the value beside it. */
            unsigned int current_choice = 0;
            const int current = int_setting(key);
            unsigned int i = 0;
            for(auto v : values) {
                if(static_cast<int>(v) == current) {
                    current_choice = i;
                    break;
                }
                i++;
            }
            xmb->emplace_overlay<app::choice_overlay>(
                choices, current_choice,
                [key, values](unsigned int choice) {
                    int value = *std::ranges::next(std::ranges::cbegin(values), choice);
                    if(key == "sample-count") {
                        vk::SampleCountFlagBits sc = vk::SampleCountFlagBits::e4;
                        switch(value) {
                            case 1: sc = vk::SampleCountFlagBits::e1; break;
                            case 2: sc = vk::SampleCountFlagBits::e2; break;
                            case 4: sc = vk::SampleCountFlagBits::e4; break;
                            case 8: sc = vk::SampleCountFlagBits::e8; break;
                            case 16: sc = vk::SampleCountFlagBits::e16; break;
                            case 32: sc = vk::SampleCountFlagBits::e32; break;
                            case 64: sc = vk::SampleCountFlagBits::e64; break;
                        }
                        if(config::CONFIG.sampleCount != sc) {
                            config::CONFIG.setSampleCount(sc);
                            config::CONFIG.save_config();
                        }
                    }
                }
            );
            return result::success;
        },
        [key]{ return std::to_string(int_setting(key)); });
    }
    std::unique_ptr<action_menu_entry> entry_enum(dreamrender::resource_loader& loader, app::shell* xmb,
        std::string name, std::string description, const std::string& key, std::ranges::range auto values)
    {
        /* The label the row shows and the option the list opens on are the same
         * lookup: the config's key matched against the list's own keys. */
        auto current_label = [key, values]() -> std::string {
            const std::string current = enum_setting(key);
            for(const auto& [k, n] : values) {
                if(k == current) {
                    return std::string{n};
                }
            }
            return {};
        };
        return entry_base(loader, std::move(name), std::move(description), key, [xmb, key, values](){
            std::vector<std::string> labels;
            std::vector<std::string> keys;
            labels.reserve(std::ranges::distance(values));
            keys.reserve(std::ranges::distance(values));
            for(const auto& [k, n] : values) {
                labels.push_back(n);
                keys.push_back(k);
            }

            auto current_index = 0u;
            const std::string current_value = enum_setting(key);
            if(!current_value.empty()) {
                for(size_t i=0; i<keys.size(); ++i) {
                    if(keys[i] == current_value) { current_index = static_cast<unsigned int>(i); break; }
                }
            }

            xmb->emplace_overlay<app::choice_overlay>(
                labels, current_index,
                [key, keys](unsigned int choice) {
                    auto value = keys[choice];
                    if(key == "background-type") {
                        config::CONFIG.setBackgroundType(value);
                        config::CONFIG.save_config();
                    } else if(key == "background-detail") {
                        config::CONFIG.setBackgroundFine(value == "high");
                        config::CONFIG.save_config();
                    } else if(key == "language") {
                        config::CONFIG.setLanguage(value);
                        config::CONFIG.save_config();
                    } else if(key == "date-time-format") {
                        config::CONFIG.setDateTimeFormat(value);
                        config::CONFIG.save_config();
                    } else if(key == "controller-type") {
                        config::CONFIG.setControllerType(value);
                        config::CONFIG.save_config();
                    }
                }
            );
            return result::success;
        }, current_label);
    }

    namespace {
        /* "Colour" repaints the wave, so it is hidden when a picture or a
         * recording is the background. It is the last entry, so hiding it is
         * simply a shorter count. */
        class theme_settings_menu : public simple_menu {
            public:
                using simple_menu::simple_menu;

                unsigned int get_submenus_count() const override {
                    const auto count = simple_menu::get_submenus_count();
                    return colour_applies() || count == 0 ? count : count - 1;
                }
                void on_open() override {
                    simple_menu::on_open();
                    if(selected_submenu >= get_submenus_count()) {
                        selected_submenu = 0;
                    }
                }
            private:
                static bool colour_applies() {
                    using type = config::config::background_type;
                    return config::CONFIG.backgroundType == type::original || config::CONFIG.backgroundType == type::classic;
                }
        };
    }

    settings_menu::settings_menu(std::string name, dreamrender::texture&& icon, app::shell* xmb, dreamrender::resource_loader& loader) : simple_menu(std::move(name), std::move(icon)) {
        const std::filesystem::path& asset_dir = config::CONFIG.asset_directory;
        /* System Update. A placeholder -- pressing it does nothing yet -- but it
         * is the console's own first Settings row and carries its own icon
         * (tex_update), so the column reads right meanwhile.
         *
         * Order below is By request, 2026-08-15: System Update and System
         * Settings always at the top, Debug Settings always at the bottom. */
        entries.push_back(make_simple<action_menu_entry>("System Update"_(), asset_dir/"icons/icon_settings_update.png", loader,
            [](){ return result::unsupported; }, std::function<result(action)>{},
            "Updates the system software on this system."_()));

        /*
         * Built as a vector of the common base rather than a `std::array`,
         * because this list is no longer all one type: **Notification Messages**
         * is a submenu among leaf rows, and `std::array` deduction needs them
         * identical.
         */
        std::vector<std::unique_ptr<menu_entry>> system_rows;
        system_rows.push_back(entry_enum(loader, xmb, "Language"_(), "Preferred language for the shell"_(), "language", std::array{
                    std::pair{"auto", "Use system language"_()},
                    std::pair{"en", "English"_()},
                    std::pair{"de", "German"_()},
                    std::pair{"pl", "Polish"_()},
                    std::pair{"fr", "French"_()},
                    std::pair{"hi", "Hindi"_()},
                }));
        std::vector<std::unique_ptr<menu_entry>> clock_rows;
        add_clock_rows(clock_rows, loader, xmb);
        /*
         * **Notification Messages** — the console's own row name
         * (`sysconf_plugin/msg_notification_message`) and its own description,
         * verbatim.
         *
         * On the PS3 this is a single leaf row switching both triggers at once.
         * Here it opens a submenu with one row per trigger, because the author asked
         * to switch them separately (2026-08-20) — the one deliberate divergence
         * on this screen. Everything else is the console's: the name, the
         * explanation, the `Do Not Display | Display` pair, and negative-first
         * ordering.
         *
         * A composite wrench icon marks a row that *opens* a submenu, which is
         * the rule §7.3b sets and why this one does not use
         * `icon_settings_generic`.
         */
        {
            std::vector<std::unique_ptr<menu_entry>> notify_rows;
            notify_rows.push_back(entry_display(loader, xmb, "Friend Signs In"_(),
                "Notify when a Friend comes online"_(), "notify-friend-online"));
            notify_rows.push_back(entry_display(loader, xmb, "Friend Signs Out"_(),
                "Notify when a Friend goes offline"_(), "notify-friend-offline"));
            notify_rows.push_back(entry_display(loader, xmb, "Message Received"_(),
                "Notify when a message has been received from a Friend"_(), "notify-message"));
            system_rows.push_back(make_simple<simple_menu>("Notification Messages"_(),
                asset_dir/"icons/icon_settings_system.png", loader, std::move(notify_rows),
                "Sets whether or not to notify when Friends are online or when a message has been received from a Friend."_()));
        }
        system_rows.push_back(entry_bool(loader, xmb, "Autostart"_(), "Save startup preference for future platform integration"_(), "autostart"));
        system_rows.push_back(entry_bool(loader, xmb, "Hide Power Options"_(), "Hide shutdown and reboot entries where supported"_(), "hide-power-options"));
        system_rows.push_back(entry_bool(loader, xmb, "Hide Login1 Options"_(), "Hide systemd login1 actions where supported"_(), "hide-login1-options"));
        system_rows.push_back(make_simple<action_menu_entry>("Restore Default Settings"_(), asset_dir/"icons/icon_settings_generic.png", loader, [xmb](){
            xmb->emplace_overlay<app::message_overlay>(
                "Restore Default Settings"_(),
                "Are you sure you want to restore settings?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()},
                [](unsigned int idx) {
                    if(idx == 0) {
                        spdlog::info("Restoring default settings");
                        config::CONFIG.load();
                        config::CONFIG.save_config();
                    }
                },
                true
            );
            return result::success;
        }));

        entries.push_back(make_simple<simple_menu>("System Settings"_(),
            asset_dir/"icons/icon_settings_system.png", loader, std::move(system_rows)));

        entries.push_back(make_simple<simple_menu>("Game Settings"_(), asset_dir/"icons/icon_settings_game.png", loader,
            std::array{
                entry_bool(loader, xmb, "Game Discs"_(), "Choosing a game puts its disc in. Start the game from the disc."_(), "game-discs"),
                entry_bool(loader, xmb, "In-Game XMB"_(), "Displays the XMB over a game when the PS button is pressed."_(), "ingame-xmb"),
                entry_bool(loader, xmb, "Steam in the Background"_(), "Starts Steam without a window along with the XMB, so that games start sooner."_(), "steam-in-background"),
            }
        ));

        entries.push_back(make_simple<theme_settings_menu>("Theme Settings"_(), asset_dir/"icons/icon_settings_personalization.png", loader,
            std::array{
                entry_enum(loader, xmb, "Theme"_(), "Original has sparkles drifting over the wave, Classic does not."_(), "background-type", std::array{
                    std::pair{"original", "Original"_()},
                    std::pair{"classic", "Classic"_()},
                }),
                entry_enum(loader, xmb, "Detail"_(), "High smooths the finest folds of the wave. Normal is lighter on the graphics card."_(), "background-detail", std::array{
                    std::pair{"normal", "Normal"_()},
                    std::pair{"high", "High"_()},
                }),
                // XMB colour (PS3 Original or custom palette)
                std::unique_ptr<action_menu_entry>{make_simple<option_menu_entry>("Colour"_(), asset_dir/"icons/icon_settings_generic.png", loader,
                    [xmb]() {
                        std::vector<std::string> labels; labels.reserve(colour_items.size());
                        std::vector<glm::vec3> swatches; swatches.reserve(colour_items.size());
                        for(const auto& it : colour_items) {
                            labels.emplace_back(it.name);
                            swatches.emplace_back(it.rgb);
                        }
                        auto* overlay = xmb->emplace_overlay<app::choice_overlay>(labels, current_colour(),
                            [](unsigned int idx) {
                                const auto& it = colour_items[idx];
                                config::CONFIG.setThemeOriginalColour(it.original);
                                if(!it.original) {
                                    config::CONFIG.setThemeCustomColour(it.rgb);
                                }
                                config::CONFIG.save_config();
                            });
                        // Provide swatches for display
                        overlay->set_colour_swatches(swatches);
                        return result::success;
                    },
                    []{ return std::string{colour_items[current_colour()].name}; },
                    "Sets the colour of the background and options menu."_())},
            }
        ));

        std::vector<std::unique_ptr<menu_entry>> accessory_rows;
        accessory_rows.push_back(bluetooth_row(loader, xmb));
        for(auto& entry : std::array{
                entry_enum(loader, xmb, "Controller Type"_(), "Type of connected controller and corresponding button prompts"_(), "controller-type", std::array{
                    std::pair{"none", "controllertype|None"_()},
                    std::pair{"auto", "controllertype|Automatic"_()},
                    std::pair{"keyboard", "controllertype|Keyboard"_()},
                    std::pair{"playstation", "controllertype|PlayStation"_()},
                    std::pair{"xbox", "controllertype|Xbox"_()},
                    std::pair{"steam", "controllertype|Steam Controller / Steamdeck"_()},
                    std::pair{"ouya", "controllertype|Ouya"_()},
                }),
                entry_bool(loader, xmb, "Controller Rumble"_(), "Enable controller rumble as feedback for actions"_(), "controller-rumble"),
                entry_bool(loader, xmb, "Navigate Menus with Analog Stick"_(), "Allow navigating all menus using the analog stick in addition to the D-Pad"_(), "controller-analog-stick"),
                entry_int(loader, xmb, "Controller Cursor Speed (%)"_(), "Pointer movement multiplier for controller cursor input"_(), "controller-cursor-speed", 25, 200, 25),
            }) {
            accessory_rows.push_back(std::move(entry));
        }
        entries.push_back(make_simple<simple_menu>("Accessory Settings"_(), asset_dir/"icons/icon_settings_input.png", loader, std::move(accessory_rows)));

        entries.push_back(make_simple<simple_menu>("Display Settings"_(), asset_dir/"icons/icon_settings_video.png", loader,
            std::array{
                entry_bool(loader, xmb, "VSync"_(), "Avoid tearing and limit FPS to refresh rate of display"_(), "vsync"),
                entry_int(loader, xmb, "Sample Count"_(), "Number of samples used for Multisample Anti-Aliasing"_(), "sample-count", std::array{1, 2, 4, 8, 16}),
                entry_int(loader, xmb, "Max FPS"_(), "FPS limit used if VSync is disabled"_(), "max-fps", 15, 200, 5),
                /* The top row of the crossbar is glass whichever way this is
                 * set; only the icons under it follow the option (by request,
                 * 2026-08-15). */
                entry_bool(loader, xmb, "Icon Glass Refraction"_(), "Apply liquid-glass effect to the icons below the top row"_(), "icon-glass-refraction"),
            }
        ));

        std::vector<std::unique_ptr<menu_entry>> sound_rows;
        add_sound_rows(sound_rows, loader, xmb);
        sound_rows.push_back(entry_bool(loader, xmb, "Background Music"_(), "Play the console's background ambience on a loop"_(), "background-music"));
        entries.push_back(make_simple<simple_menu>("Sound Settings"_(), asset_dir/"icons/icon_settings_sound.png", loader, std::move(sound_rows)));

        entries.push_back(make_simple<simple_menu>("Date and Time Settings"_(), asset_dir/"icons/icon_settings_datetime.png", loader, std::move(clock_rows)));

        entries.push_back(network_settings(loader, xmb));

        entries.push_back(make_simple<simple_menu>("Debug Settings"_(), asset_dir/"icons/icon_settings_generic.png", loader,
            std::array{
                entry_bool(loader, xmb, "Show FPS"_(), "", "show-fps"),
                entry_bool(loader, xmb, "Show Memory Usage"_(), "", "show-mem"),
                /* A list like every other two-state setting, not an in-place
                 * toggle. Note this is only the *ambient* blur: a settings
                 * submenu blurs whatever this says, and turning it off must
                 * never take that away (2026-08-15). */
                entry_bool(loader, xmb, "Background Blur"_(), "Blur the background behind the shell"_(), "background-blur"),
                /* A list, like every other two-state setting, and persisted --
                 * it used to be an in-place toggle that forgot itself on
                 * restart (2026-08-15). */
                entry_bool(loader, xmb, "Ingame Mode"_(), "Draw the shell over a transparent surface"_(), "ingame-mode"),
            }
        ));
    }
}

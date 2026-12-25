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

#include <array>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <map>
#include <stdexcept>
#include <unordered_set>
#include <version>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

export module openxmb.config;

import vulkan_hpp;
import openxmb.constants;

export namespace config
{
    class config
    {
        public:
            config();

            enum class background_type {
                original, wave, color, image,
                /* The PS3's own background: per-month gradient plus the spline
                 * wave. See src/render/ps3_spline.cppm. */
                spline,
                /* The console's background played back from a recording of it.
                 * See src/render/components/video_background.cppm. */
                video
            };

#if __linux__
            std::filesystem::path exe_directory = std::filesystem::canonical("/proc/self/exe").parent_path();
#elif _WIN32
            std::filesystem::path exe_directory = [](){
                std::array<char, 32768> buffer{};
                const auto length = GetModuleFileNameA(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
                if (length == 0 || length >= buffer.size()) {
                    return std::filesystem::current_path();
                }
                return std::filesystem::path(buffer.data()).parent_path();
            }();
#else
            std::filesystem::path exe_directory = std::filesystem::current_path(); // best guess for other platforms
#endif
            std::filesystem::path asset_directory = [this](){
                if(auto v = std::getenv("XMB_ASSET_DIR"); v != nullptr) {
                    return std::filesystem::path(v);
                }
                return exe_directory / std::string(constants::asset_directory);
            }();
            std::filesystem::path locale_directory = [this](){
                if(auto v = std::getenv("XMB_LOCALE_DIR"); v != nullptr) {
                    return std::filesystem::path(v);
                }
                // Prefer build-tree locales (CMake symlinks) when running from build dir
                auto build_locales = exe_directory / "locales";
                if(std::filesystem::exists(build_locales)) {
                    return build_locales;
                }
                return exe_directory / std::string(constants::locale_directory);
            }();
            std::filesystem::path fallback_font = exe_directory / std::string(constants::fallback_font);

            vk::PresentModeKHR      preferredPresentMode = vk::PresentModeKHR::eFifoRelaxed; //aka VSync
            vk::SampleCountFlagBits sampleCount = vk::SampleCountFlagBits::e4; // aka Anti-aliasing

            double                          maxFPS = 60;
            std::chrono::duration<double>   frameTime = std::chrono::duration<double>(std::chrono::seconds(1))/maxFPS;

            /* The *ambient* background blur, the one the user chooses. It is
             * deliberately not the whole story: opening a settings submenu
             * blurs regardless, and turning this off must never take that away
             * (Brett, 2026-08-15). See main_menu::render. */
            bool backgroundBlur = false;
            /* "borderless" (SDL's FULLSCREEN_DESKTOP) is what this shell has
             * always done when told to go fullscreen; "on" is real
             * mode-setting fullscreen; "off" is a plain window. */
            std::string fullscreenMode = "borderless";
            /* Ingame mode draws the shell over a transparent surface. It was a
             * debug toggle with no persistence; it is a setting now. */
            bool ingameMode = false;
            bool showFPS    = false;
            bool showMemory = false;
            /* On by default (Brett, 2026-08-15). It is what gives the flat
             * icon art its moulded, lit look -- see image_renderer.glass.frag.
             * It was off because the effect used to be a radial blur that made
             * icons worse, and because the glass path aliased its descriptors
             * and drew every icon as the same texture. Both are fixed. */
            bool iconGlassRefraction = true;

            std::filesystem::path   fontPath;
            background_type			backgroundType = background_type::spline;
            /* "monthly" follows current firmware, whose gradient changes with
             * the month; "original" is the dark launch-era background. */
            std::string             splineGradientStyle = "classic";
            glm::vec3               backgroundColor{};
            std::filesystem::path   backgroundImage;
            /* Read once at startup, when background-type is "video". */
            std::filesystem::path   backgroundVideo;
            /* Where the recording belongs on screen, as x, y, width, height in
             * screen fractions. The captures are a crop of the console's frame
             * rather than a whole one, so stretching them over the screen
             * magnifies the wave; this puts the crop back where it came from.
             * {0,0,1,1} fills the screen. See docs/RESEARCH.md §9. */
            glm::vec4               backgroundVideoRect{0.0f, 0.0f, 1.0f, 1.0f};
            /* Contrast-adaptive sharpening applied to the recording at draw
             * time, 0 (off) to 1. The shell shows the file's pixels exactly, so
             * anything soft is soft in the file; sharpening here costs no
             * encode generation and can be retuned live. */
            float                   backgroundVideoSharpness = 0.0f;
            glm::vec3               waveColor{};
            std::string             dateTimeFormat = constants::fallback_datetime_format;
            double                  dateTimeOffset = 0.0;
            std::string             language;

            // Theme/colour scheme (PS3‑style)
            // When 'themeOriginalColour' is true, use dynamic month/day colour; otherwise use 'themeCustomColour'.
            bool                    themeOriginalColour = true;
            glm::vec3               themeCustomColour{0.65f, 0.30f, 0.65f};
            std::array<std::string, 12> themeMonthColourStrings{};
            std::array<std::array<std::string, 24>, 12> themeMonthTimeColourStrings{};

            /* The XMB's user profile: the name shown in the Users column and
             * the picture beside it. Empty name falls back to the login name,
             * empty picture to the stock user icon. */
            std::string             profileName;
            std::filesystem::path   profilePicture;

            std::filesystem::path   picturesPath;
            std::filesystem::path   musicPath;
            std::filesystem::path   videosPath;

            std::unordered_set<std::string> excludedApplications;
            bool hideLogin1Options = false;
            bool hidePowerOptions = false;
            bool autostart = false;
            /* The console's background ambience, looping under the shell.
             * Needs sounds/background.flac in the asset directory; without it
             * this does nothing. */
            bool backgroundMusic = true;

            /*
             * **Notification Messages** — the console's own setting, split three
             * ways (docs/NOTIFICATIONS.md §5.5).
             *
             * The PS3 has one row, `msg_notification_message`, reading *"Sets
             * whether or not to notify when Friends are online or when a message
             * has been received from a Friend"* — one switch over both triggers.
             * Brett wanted them separately switchable (2026-08-20), so this is
             * one row per trigger under a submenu of the console's name. A
             * **deliberate divergence**, and the only one on this screen: the
             * wording, the ordering and the `Do Not Display | Display` pair are
             * all the console's.
             *
             * All three default to on, which is the console's default.
             */
            bool notifyFriendOnline = true;
            bool notifyFriendOffline = true;
            bool notifyMessage = true;

            /* Where the Friends column gets its Friends.
             *
             * "stub" is the fixed cast — no account, no network — and it is the
             * default on purpose: the Discord path automates a user account,
             * which violates Discord's ToS (docs/FRIENDS.md §2.0), so it is
             * something you turn on rather than something you get.
             *
             * "sidecar" talks to tools/discord-friends over a Unix socket. An
             * empty path means the default,
             * $XDG_RUNTIME_DIR/openxmb/discord-friends.sock. */
            std::string             friendsProvider = "stub";
            std::filesystem::path   friendsSocket;

            /*
             * The console's **Auto Sign-In** switch, which lives under Account
             * Management (docs/FRIENDS.md §1.1) and answers one question: does
             * the account come up by itself, or do you sign in by hand?
             *
             * It is a *launch-time* setting, and the thing it governs runs in
             * another process — the sidecar signs itself in when it starts, or
             * waits for this column to ask. So the shell owns the value and the
             * sidecar reads this file at startup; toggling it here changes what
             * happens next time, never what is happening now. See
             * docs/DISCORD-CLIENT.md §4.
             *
             * Defaults on, which is what the sidecar did before the switch
             * existed.
             */
            bool                    friendsAutoSignIn = true;

            bool controllerRumble = true;
            bool controllerAnalogStick = true;
            double controllerCursorSpeed = 1.0;

            std::string controllerType;

            void load();
            void reload();
            void save_config();
            void addCallback(const std::string& key, std::function<void(const std::string&)> callback);

            void setSampleCount(vk::SampleCountFlagBits count);
            void setMaxFPS(double fps);
            void setFontPath(std::string path);
            void setBackgroundType(background_type type);
            void setBackgroundType(std::string_view type);
            void setBackgroundType(const std::string& type);
            void setBackgroundImage(std::string path);
            void setProfileName(std::string name);
            void setProfilePicture(std::string path);
            void setBackgroundColor(glm::vec3 color);
            void setBackgroundColor(std::string_view hex);
            void setBackgroundColor(const std::string& hex);
            void setWaveColor(glm::vec3 color);
            void setWaveColor(std::string_view hex);
            void setWaveColor(const std::string& hex);
            void setThemeOriginalColour(bool original);
            void setThemeCustomColour(glm::vec3 color);
            void setThemeCustomColour(std::string_view hex);
            void setThemeCustomColour(const std::string& hex);
            void setDateTimeFormat(const std::string& format);
            void setDateTimeOffset(double offset);
            void setLanguage(const std::string& lang);
            void setVSync(bool enabled);
            void setBackgroundBlur(bool blur);
            void setFullscreenMode(const std::string& mode);
            void setIngameMode(bool ingame);
            void setShowFPS(bool show);
            void setShowMemory(bool show);
            void setIconGlassRefraction(bool enabled);
            void setControllerRumble(bool enabled);
            void setControllerAnalogStick(bool enabled);
            void setControllerCursorSpeed(double speed);
            void setControllerType(const std::string& type);
            void setHideLogin1Options(bool hide);
            void setHidePowerOptions(bool hide);
            void setAutostart(bool enabled);
            void setBackgroundMusic(bool enabled);
            void setNotifyFriendOnline(bool enabled);
            void setNotifyFriendOffline(bool enabled);
            void setNotifyMessage(bool enabled);
            void setFriendsAutoSignIn(bool enabled);
            void setBackgroundVideoSharpness(float sharpness);

            void excludeApplication(const std::string& application, bool exclude = true);
        private:
            std::multimap<std::string, std::function<void(const std::string&)>> callbacks;
            void notifyCallbacks(const std::string& key, const std::string& value = {});
            std::filesystem::path config_path_for_read() const;
            std::filesystem::path config_path_for_write() const;
            void resetThemeColourStrings();
            void load_from_json();
            void save_to_json();
    };
    inline class config CONFIG;
}

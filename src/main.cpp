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

#include <iostream>
#include <thread>
#include <cstdlib>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string_view>
#include <vector>

#include <libintl.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>


#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>

import sdl2;
import spdlog;
import vulkan_hpp;
import dreamrender;
import argparse;
import phoenix.app;
import phoenix.debug;
import phoenix.config;
import phoenix.constants;
import phoenix.friends;
import phoenix.messages;
import phoenix.library;
import phoenix.overlay;
import phoenix.session;
import phoenix.stage;


#undef main
int main(int argc, char *argv[])
{
#ifndef NDEBUG
    spdlog::set_level(spdlog::level::trace);
#endif
    spdlog::cfg::load_env_levels();
    spdlog::flush_on(spdlog::level::err);
    spdlog::cfg::load_env_levels();
    spdlog::cfg::load_argv_levels(argc, argv);

    /* `ctl toggle|show|hide|status|quit` talks to the overlay that is already
     * running. Before anything else, because it has to be quick on a hotkey. */
    if(argc == 3 && std::string_view{argv[1]} == "ctl") {
        return overlay::send_command(argv[2]);
    }

    argparse::ArgumentParser program("XMB Phoenix");
    /* Windowed default is the display this fork targets: 1440p. Fullscreen,
     * which is the default mode, takes the output's own mode instead. */
    program.add_argument("--width")
        .help("Width of the window")
        .metavar("WIDTH")
        .scan<'i', int>()
        .default_value(2560);
    program.add_argument("--height")
        .help("Height of the window")
        .metavar("HEIGHT")
        .scan<'i', int>()
        .default_value(1440);
    program.add_argument("--display")
        .help("Index of the display to open on (0-based, in SDL's order). Fullscreen uses that monitor's native mode.")
        .metavar("N")
        .scan<'i', int>()
        .default_value(0);
    program.add_argument("--screen").flag()
        .help("Print the size and refresh rate of the display, and quit");
    program.add_argument("--no-fullscreen").flag()
        .help("Do not start in fullscreen mode");
    program.add_argument("--background-only").flag()
        .help("Only render the background");
    program.add_argument("--ingame").flag()
        .help("Start in in-game overlay mode: no wave background, dimmed transparent clear");
#ifdef DREAMRENDER_HAVE_WAYLAND
    program.add_argument("--overlay").flag()
        .help("Stay resident and out of sight; the PS button, or \"ctl toggle\", brings the XMB up over the running game");
    program.add_argument("--with")
        .help("For --overlay: the process of the shell it belongs to, and ends with")
        .metavar("PID")
        .scan<'i', int>()
        .default_value(0);
    program.add_argument("--layer-shell").flag()
        .help("Render into a wlr-layer-shell surface above other windows instead of a window");
    program.add_argument("--layer")
        .help("Layer to place the surface on: background, bottom, top or overlay")
        .metavar("LAYER")
        .default_value(std::string{"overlay"});
    program.add_argument("--layer-keyboard")
        .help("Layer surface keyboard interactivity: none, on-demand or exclusive")
        .metavar("MODE")
        .default_value(std::string{"none"});
    program.add_argument("--layer-output")
        .help("Name of the output to appear on, e.g. DP-1. Defaults to the compositor's choice")
        .metavar("OUTPUT")
        .default_value(std::string{});
#endif
    program.add_argument("--interfacefx-debug").flag()
        .help("Enable interface/UI graphics debug overlays (e.g., font atlas)");
    program.add_argument("--osk-demo").flag()
        .help("Open the on-screen keyboard at startup and log what it returns (harness hook)");
    program.add_argument("--compose-demo").flag()
        .help("Open the compose card at startup, pre-filled as a reply; never sends (harness hook)");
    program.add_argument("--message-demo").flag()
        .help("Open the message card at startup in read mode (harness hook)");

    program.add_argument("--profile-demo").flag()
        .help("Open a Friend's profile screen at startup (harness hook)");

    program.add_argument("--comment-demo").flag()
        .help("Open the Comment screen at startup, pre-filled (harness hook)");

    program.add_argument("--notify-demo").flag()
        .help("Raise a run of notification toasts at startup (harness hook)");

    try {
        program.parse_args(argc, argv);
    }
    catch (const std::exception& err) {
        std::cerr << err.what() << std::endl;
        std::cerr << program;
        std::exit(1);
    }

    /* Before anything can write a line of its own: the launcher reads this one.
     * Unless a display was asked for it is the largest, and the quickest of those. */
    if(program.get<bool>("--screen")) {
        if(SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << SDL_GetError() << std::endl;
            return 1;
        }
        SDL_DisplayMode best{};
        const bool chosen = program.is_used("--display");
        for(int i = 0; i < SDL_GetNumVideoDisplays(); i++) {
            SDL_DisplayMode mode{};
            if((chosen && i != program.get<int>("--display")) || SDL_GetDesktopDisplayMode(i, &mode) != 0) {
                continue;
            }
            if(std::pair{mode.w*mode.h, mode.refresh_rate} > std::pair{best.w*best.h, best.refresh_rate}) {
                best = mode;
            }
        }
        if(best.w <= 0) {
            return 1;
        }
        std::cout << best.w << ' ' << best.h << ' ' << best.refresh_rate << std::endl;
        return 0;
    }

    spdlog::info("Welcome to XMB Phoenix!");
    // Initialize interface/FX debug mode from compile-time, env, or runtime flag
#ifdef IFXDEBUG
    phoenix::debug::interfacefx_debug = true;
#endif
    if(const char* e = std::getenv("PHOENIX_IFXDEBUG")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::interfacefx_debug = true;
        }
    }
    if(program.get<bool>("--interfacefx-debug")) {
        phoenix::debug::interfacefx_debug = true;
    }
    if(const char* e = std::getenv("PHOENIX_OSK_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::osk_demo = true;
        }
    }
    if(program.get<bool>("--osk-demo")) {
        phoenix::debug::osk_demo = true;
    }
    if(const char* e = std::getenv("PHOENIX_COMPOSE_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::compose_demo = true;
        }
    }
    if(program.get<bool>("--compose-demo")) {
        phoenix::debug::compose_demo = true;
    }
    if(const char* e = std::getenv("PHOENIX_MESSAGE_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::message_demo = true;
        }
    }
    if(program.get<bool>("--message-demo")) {
        phoenix::debug::message_demo = true;
    }
    if(const char* e = std::getenv("PHOENIX_PROFILE_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::profile_demo = true;
        }
    }
    if(program.get<bool>("--profile-demo")) {
        phoenix::debug::profile_demo = true;
    }
    if(const char* e = std::getenv("PHOENIX_COMMENT_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::comment_demo = true;
        }
    }
    if(program.get<bool>("--comment-demo")) {
        phoenix::debug::comment_demo = true;
    }
    if(const char* e = std::getenv("PHOENIX_NOTIFY_DEMO")) {
        std::string_view sv{e};
        if(sv == "1" || sv == "true" || sv == "on") {
            phoenix::debug::notify_demo = true;
        }
    }
    if(program.get<bool>("--notify-demo")) {
        phoenix::debug::notify_demo = true;
    }
#ifdef DREAMRENDER_HAVE_WAYLAND
    const bool resident = program.get<bool>("--overlay");
#else
    const bool resident = false;
#endif

    std::set_terminate([]() {
        spdlog::critical("Uncaught exception");

        try {
            std::rethrow_exception(std::current_exception());
        } catch(const std::exception& e) {
            spdlog::critical("Exception: {}", e.what());
        } catch(...) {
            spdlog::critical("Unknown exception");
        }

        spdlog::default_logger()->flush();
        std::abort();
    });

    setlocale(LC_ALL, "");

    config::CONFIG.load();
    // Initialize gettext/i18n: bind domain to our locale directory and use UTF-8
    // Note: even without compiled translations, gettext will fall back to the
    // original strings, so text should still render in English.
    bindtextdomain(constants::name, config::CONFIG.locale_directory.string().c_str());
    bind_textdomain_codeset(constants::name, "UTF-8");
    textdomain(constants::name);
    spdlog::debug("Config loaded");

    /*
     * Where the Friends column gets its Friends. The stub is the default and
     * needs nothing; the sidecar is opted into, because the process behind it
     * is connected to a real Discord account (docs/DISCORD-CLIENT.md). Selecting it here
     * costs nothing if the sidecar is not running — the provider connects on its
     * own thread, retries with a backoff, and reports a signed-out column until
     * it succeeds.
     */
    /* Never from a run with no screen. Connecting makes the sidecar sign in to a
     * real account, and a few test runs side by side were enough to get it
     * refused (2026-12-24). PHOENIX_FRIENDS_LIVE=1 overrides. */
    const bool friends_live = std::getenv("DREAMRENDER_HEADLESS") == nullptr
        || std::getenv("PHOENIX_FRIENDS_LIVE") != nullptr;
    if(config::CONFIG.friendsProvider == "sidecar" && !friends_live) {
        spdlog::info("Friends: headless run, using the stand-in cast");
    } else if(config::CONFIG.friendsProvider == "sidecar") {
        auto path = config::CONFIG.friendsSocket;
        if(path.empty()) {
            const char* runtime = std::getenv("XDG_RUNTIME_DIR");
            path = std::filesystem::path(runtime != nullptr ? runtime : "/tmp")
                 / "xmb-phoenix" / "discord-friends.sock";
        }
        spdlog::info("Friends: using the sidecar at {}", path.string());
        /* Auto Sign-In is applied on the first snapshot after we connect; see
         * the constructor's comment for why the shell's launch is the moment
         * that matters rather than the sidecar's. */
        friends::set_provider(std::make_unique<friends::socket_provider>(
            path, config::CONFIG.friendsAutoSignIn));
        /* The same sidecar serves the Message Box over the same socket, so the
         * Friends column and the Message Box come from one Discord process. */
        spdlog::info("Messages: using the sidecar at {}", path.string());
        messages::set_provider(std::make_unique<messages::socket_provider>(std::move(path)));
    }

    SDL_SetMainReady();

    /* For the launcher, which has to tell gamescope: "2560 1440 165". */
    dreamrender::window_config window_config;
    window_config.name = "XMB Phoenix";
    window_config.title = "XMB Phoenix";
    window_config.preferredPresentMode = config::CONFIG.preferredPresentMode;
    window_config.sampleCount = config::CONFIG.sampleCount;
    window_config.fpsLimit = config::CONFIG.maxFPS;
    window_config.width = program.get<int>("--width");
    window_config.height = program.get<int>("--height");
    /* Which monitor to open on. SDL positions the window on this display and a
     * fullscreen-desktop surface then takes that monitor's own mode, so a 1080p
     * screen is driven at 1080p rather than inheriting the primary's size — which
     * is what a multi-monitor setup with different resolutions needs. */
    window_config.display_index = static_cast<unsigned int>(std::max(0, program.get<int>("--display")));
    /* The setting decides, unless --no-fullscreen was passed, which is the
     * escape hatch for getting a window back when the setting has locked you
     * into something unusable. */
    /* The window is filled with this the instant it maps, well before the shell
     * has drawn anything — black, because the console boots to black and the
     * startup overlay carries straight on from it. In-game mode is the one
     * exception: it is an overlay on a live game, so it starts invisible. */
    if(resident) {
        window_config.start_hidden = true;
        window_config.sdl_gamepads = false;
    }
    if(resident || program.get<bool>("--ingame") || config::CONFIG.ingameMode) {
        window_config.initialColor = {0.0f, 0.0f, 0.0f, 0.0f};
    }
    window_config.fullscreen = program.get<bool>("--no-fullscreen")
        ? dreamrender::fullscreen_mode::windowed
        : (config::CONFIG.fullscreenMode == "on"  ? dreamrender::fullscreen_mode::exclusive
         : config::CONFIG.fullscreenMode == "off" ? dreamrender::fullscreen_mode::windowed
                                                  : dreamrender::fullscreen_mode::borderless);

    if(stage::inside()) {
        window_config.width = window_config.height = static_cast<unsigned int>(-1);     // all of it
        window_config.fullscreen = dreamrender::fullscreen_mode::borderless;
        if(!resident) {
            stage::open();
        }
    }

    dreamrender::window window{window_config};

#ifdef DREAMRENDER_HAVE_WAYLAND
    if(resident && stage::inside()) {
        window.set_surface_provider(std::make_unique<dreamrender::gamescope_surface_provider>());
    } else if(resident || program.get<bool>("--layer-shell")) {
        if(!dreamrender::wayland_surface_provider::available()) {
            spdlog::error("--layer-shell needs a Wayland compositor, but WAYLAND_DISPLAY is not set");
            return 1;
        }

        dreamrender::layer_shell_config layer_config;
        const auto layer = program.get<std::string>("--layer");
        if(layer == "background") layer_config.layer = dreamrender::layer_shell_layer::background;
        else if(layer == "bottom") layer_config.layer = dreamrender::layer_shell_layer::bottom;
        else if(layer == "top") layer_config.layer = dreamrender::layer_shell_layer::top;
        else if(layer == "overlay") layer_config.layer = dreamrender::layer_shell_layer::overlay;
        else {
            spdlog::error("Unknown layer \"{}\"; expected background, bottom, top or overlay", layer);
            return 1;
        }

        /* The keyboard is the overlay's for as long as it is on screen, the
         * same bargain as the pad. The surface does not exist while hidden, so
         * nothing is held then. */
        const auto keyboard = resident ? std::string{"exclusive"}
                                       : program.get<std::string>("--layer-keyboard");
        if(keyboard == "none") layer_config.keyboard = dreamrender::layer_shell_keyboard::none;
        else if(keyboard == "on-demand") layer_config.keyboard = dreamrender::layer_shell_keyboard::on_demand;
        else if(keyboard == "exclusive") layer_config.keyboard = dreamrender::layer_shell_keyboard::exclusive;
        else {
            spdlog::error("Unknown keyboard interactivity \"{}\"; expected none, on-demand or exclusive", keyboard);
            return 1;
        }

        layer_config.output_name = program.get<std::string>("--layer-output");
        layer_config.surface_namespace = "xmb-phoenix";
        layer_config.first_takes_input = !resident;

        spdlog::info("Using the wlr-layer-shell surface backend ({} layer, keyboard {})", layer, keyboard);
        window.set_surface_provider(
            std::make_unique<dreamrender::wayland_surface_provider>(std::move(layer_config)));
    }
#endif

    try {
        window.init();
    } catch(const std::exception& e) {
        /* A missing zwlr_layer_shell_v1 or a refused surface should read as an
         * error, not as std::terminate's stack trace. */
        spdlog::critical("Failed to bring up the window: {}", e.what());
        return 1;
    }

    spdlog::debug("Creating XMB Phoenix shell phase");
    auto* shell = new app::shell(&window);
    if(program.get<bool>("--background-only")) {
        shell->set_background_only(true);
    }
    if(resident || program.get<bool>("--ingame")) {
        shell->set_ingame_mode(true);
    }

    std::unique_ptr<overlay::control> control;
    if(resident) {
        control = std::make_unique<overlay::control>([&window]{ window.wake(); });
        if(!control->start(program.get<int>("--with"))) {
            return 1;
        }
        const auto set_open = [&window, &control, shell](bool open) {
            shell->release_input();
            if(open) {
                /* Whatever is running now, however it was started. */
                session::look_around(library::load_cache());
                if(session::current().state != session::state::idle) {
                    shell->show_running_game();
                }
                window.set_visible(true);
            }
            /* Closing leaves the surface up until the fade is over; the pad goes
             * back to the game at once. */
            shell->fade_ingame(open);
            control->set_open(open);
        };
        shell->fade_ingame(false);
        shell->on_back_out = [set_open]{ set_open(false); };
        shell->pad_is_mouse = [&control]{ return control->mouse(); };
        shell->make_pad_mouse = [&control, set_open](bool on) {
            control->set_mouse(on);
            set_open(false);
        };
        window.poll_hook = [&window, &control, shell, set_open]() {
            if(!shell->ingame_open() && window.is_visible() && shell->ingame_fade() <= 0.0f) {
                window.set_visible(false);
            }
            /* Hidden, nothing else keeps an eye on the game. */
            session::poll();
            if(control->mouse() && session::current().state == session::state::idle) {
                control->set_mouse(false);
            }
            for(auto command : control->take_commands()) {
                const bool open = shell->ingame_open();
                switch(command) {
                    case overlay::command::toggle: set_open(!open); break;
                    case overlay::command::show:   if(!open) { set_open(true); } break;
                    case overlay::command::hide:   if(open) { set_open(false); } break;
                    case overlay::command::launched: {
                        if(control->launched_game() == session::store_id) {
                            session::follow_store();
                            break;
                        }
                        const auto games = library::load_cache();
                        if(const auto it = std::ranges::find(games, control->launched_game(), &library::game::id);
                            it != games.end())
                        {
                            session::follow(*it);
                        }
                        break;
                    }
                    case overlay::command::quit: {
                        SDL_Event event{};
                        event.type = SDL_QUIT;
                        SDL_PushEvent(&event);
                        break;
                    }
                }
            }
            for(const auto& e : control->take_pad_events()) {
                if(e.type == overlay::pad_event::kind::axis) {
                    shell->axis_motion(nullptr, static_cast<sdl::GameControllerAxis>(e.code),
                        static_cast<int16_t>(e.value));
                } else if(e.value != 0) {
                    shell->button_down(nullptr, static_cast<sdl::GameControllerButton>(e.code));
                } else {
                    shell->button_up(nullptr, static_cast<sdl::GameControllerButton>(e.code));
                }
            }
        };
    }
    spdlog::debug("Installing XMB Phoenix shell phase");
    window.set_phase(shell, shell, shell);

    spdlog::debug("Entering XMB Phoenix main loop");
    try {
        window.loop();
    } catch(const vk::SurfaceLostKHRError&) {
        /* Whatever showed the window has gone: closed from outside. */
        spdlog::info("The window was closed from outside");
    }
    spdlog::debug("XMB Phoenix main loop exited");

    return 0;
}

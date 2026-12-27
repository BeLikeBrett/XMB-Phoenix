/* XMB Phoenix — game session supervisor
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

#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

export module phoenix.session;

import phoenix.library;

export namespace session {

enum class state {
    idle,      // nothing launched
    starting,  // launched, waiting for the real game process to appear
    running,   // game process identified and alive
};

struct status {
    session::state state = state::idle;
    std::string game_id;
    std::string title;

    /* The game's own pid once identified. 0 while starting. Note this is not
     * the pid we spawned: Steam re-parents games, so the launcher exits
     * immediately and the real process is found by scanning /proc. */
    int pid = 0;

    /* The game has a window up. Only niri can be asked; `windows_known` is false
     * where nobody can, and `window` says nothing then. */
    bool window = false;
    bool windows_known = false;

    std::chrono::steady_clock::time_point started_at{};
};

/*
 * Launches a game and begins supervising it.
 *
 * The child is spawned detached with environment injected — notably
 * SDL_JOYSTICK_HIDAPI=0, which forces SDL games onto the evdev path so that
 * EVIOCGRAB can take the pad away from them when the overlay opens (M5).
 * Games that read hidraw directly cannot be isolated, which is exactly why we
 * set this for everything we start ourselves.
 *
 * Returns false if the game has no launch command or the spawn failed.
 * Launching while another game is being supervised replaces the supervision
 * target; it does not kill the previous game.
 */
bool launch(const library::game& game);

/* Supervises a game that another of our processes has just launched, and puts it
 * on screen once it has a window, unless that other process does. */
void follow(const library::game& game, bool raise = false);

/* Steam's store is something that runs, like a game: on screen, under the
 * overlay, and quit from there. */
constexpr const char* store_id = "steam-store";
void open_store();
void follow_store(bool raise = false);
/* For the overlay, about to open: a game may have been started from the store, or
 * have ended and left it. */
void look_around(const std::vector<library::game>& games);

/* Puts the running game's window in front. False where that cannot be asked. */
bool show_game();

/*
 * Supervises a game somebody else started -- Steam itself, usually -- so the
 * overlay can name it and quit it. Looks for a running process belonging to any
 * of `games`; does nothing if a game is already being supervised. Returns true
 * when it found one.
 */
bool adopt(const std::vector<library::game>& games);

/* Advances the state machine: finds the real game process after a launch, and
 * notices when it exits. Cheap enough to call once a frame — it rate-limits
 * its own /proc scanning internally. */
void poll();

status current();

/* True while a game is starting or running. */
bool busy();

/*
 * Asks the running game to exit: SIGTERM to each process found inside the
 * game's install directory, individually.
 *
 * Never signals a process group. Games launched via Steam share a process group
 * with the compositor under a systemd user session, so a group kill logs the
 * user out — see the comment in session.cpp before changing this.
 *
 * Returns false if nothing is running or nothing could be signalled.
 */
/* `force` is for one that was asked and stayed: SIGKILL, to the same processes. */
bool quit_current(bool force = false);

/* Drops supervision without touching the game. Used when we give up waiting. */
void clear();

}

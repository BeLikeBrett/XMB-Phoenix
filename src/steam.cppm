/* XMB Phoenix — Steam, behind the shell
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

#include <string>
#include <string_view>
#include <vector>

export module phoenix.steam;

import phoenix.stage;

/*
 * Steam as something that runs behind the shell: it starts without a window,
 * leaves the controllers alone, and is told what to do by address or app id.
 * docs/STEAM.md.
 */
export namespace steam {

/* A program called steam, and somebody's games. */
bool installed();
/* The client is up, whoever started it. */
bool running();
/* Up, and not reading the controllers. One that we did not start does read them. */
bool leaves_pads_alone();

/* Up, but on the desktop and not in here with us. What it opens would come up
 * there, so asking it for anything has it close and start again in here first. */
bool elsewhere();

/* Steam is started by what needs it, never along with the shell.
 *
 * Has the client open a steam:// address, starting it if need be. */
bool open(const std::string& address);
/* What starts a game: through the client that is up, or starting one. */
std::vector<std::string> launch_args(std::string_view app_id);

/* The Proton a game is set to in Steam, if it is not installed any more; else
 * empty. Steam says nothing about it and starts the .exe with none at all. */
std::string missing_proton(std::string_view app_id);

/* Whether a window is one of the client's own, and whether it is Big Picture. */
bool is_window(const stage::window& w);
bool is_big_picture(const stage::window& w);

/*
 * What everything started from the shell gets to hear about controllers. Reading
 * them raw goes around the overlay taking them away, so both ways of doing that
 * are off: SDL's, and Proton's.
 */
const std::vector<std::string>& pad_env();

}

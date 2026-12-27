/* XMB Phoenix — the one screen everything is on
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

#include <optional>
#include <string>
#include <vector>

export module phoenix.stage;

/*
 * The one screen everything happens on.
 *
 * The launcher starts gamescope and the shell in it, so Steam, its store and
 * every game are windows inside ours and none of them ever reaches the desktop.
 * gamescope shows what it is told to; this is what tells it. A window nobody has
 * asked for stays unseen, and when the one on screen goes, the one before it is
 * back, down to the shell at the bottom.
 *
 * Without gamescope `inside()` is false, `windows()` knows nothing, and a game
 * opens wherever the desktop puts it.
 */
export namespace stage {

enum class kind {
    shell,
    overlay,        // the XMB over a game: always on top, never listed
    big_picture,
    steam,          // any other window of the client's
    game,
};

struct window {
    unsigned int id = 0;
    std::string app;        // "steam", "steam_app_620"
    std::string title;
    int pid = 0;
    stage::kind kind = stage::kind::game;
    bool focused = false;   // on screen now
};

[[nodiscard]] bool inside();

/* The shell's: sorts every window that turns up, from now until it ends. */
void open();

std::optional<std::vector<window>> windows();
bool focus(const window& w);
bool close(const window& w);
/* The shell itself, whatever else is open behind it. */
bool focus_self();

/* Starts a program on its own, with `extra_env` ("NAME=value") on top of ours. */
bool start(const std::vector<std::string>& args, const std::vector<std::string>& extra_env = {});

}

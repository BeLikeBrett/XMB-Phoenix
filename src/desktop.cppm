/* XMB Phoenix — what it asks of the desktop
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

export module phoenix.desktop;

/*
 * What the shell asks of the desktop it runs on: which windows there are, to put
 * one in front or close it, and to start a program that outlives us. Windows are
 * known on niri and Sway; elsewhere `windows()` says nothing, and callers make do
 * with whether our own window has the focus.
 */
export namespace desktop {

struct window {
    long long id = 0;
    std::string app;        // "steam", "steam_app_620"
    std::string title;
    int pid = 0;
    bool focused = false;
};

std::optional<std::vector<window>> windows();
bool focus(const window& w);
bool close(const window& w);
/* Puts this shell's own window in front. */
bool focus_self();

/* Starts a program on its own, with `extra_env` ("NAME=value") on top of ours. */
bool start(const std::vector<std::string>& args, const std::vector<std::string>& extra_env = {});

}

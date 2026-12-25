/* XMB Phoenix — data-driven XMB layout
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
#include <optional>
#include <string>
#include <vector>

export module phoenix.layout;

export namespace layout {

/*
 * One column of the crossbar.
 *
 * `type` selects which C++ menu class backs the column; the remaining fields are
 * parameters for that class. Adding a *new kind* of column is still a C++ change
 * (see the factory in main_menu.cpp) — that is deliberate, this is a schema and
 * not a plugin system. Adding, removing, reordering, renaming or re-pointing
 * columns is pure JSON.
 */
struct column_spec {
    /* Stable identity. Also selects the translated fallback name and the stock
     * icon when `name` / `icon` are omitted. */
    std::string id;

    /* One of: "users", "settings", "files", "applications", "games", "psn",
     * "friends", "placeholder". */
    std::string type;

    /* Display name. Empty means "use the translated default for `id`". */
    std::string name;

    /* Icon path, relative to the asset directory unless absolute. Empty means
     * "use icons/icon_category_<id>.png". */
    std::string icon;

    /* type == "files": directory to browse. Supports the tokens "$pictures",
     * "$music" and "$videos", which resolve to the configured media paths, and
     * a leading "~" for the home directory. */
    std::string path;

    /* type == "applications": .desktop category to filter on. Empty = no
     * filter, i.e. every application. */
    std::string category;

    /* Keeps the column out of the crossbar while leaving it configured, so it
     * can be brought back by editing the file rather than rewriting it. */
    bool hidden = false;
};

struct spec {
    std::vector<column_spec> columns;
};

/*
 * The layout file actually in use, by resolution order:
 *   1. $PHOENIX_LAYOUT
 *   2. <user config dir>/layout.json
 *   3. <asset dir>/layout.json
 * Returns an empty path when none of those exist, in which case load() yields
 * builtin_default().
 */
std::filesystem::path layout_path();

/* The stock ten-column PS3 layout, compiled in. Used when no layout file
 * exists, and when one exists but cannot be parsed. */
spec builtin_default();

/* Never throws and never returns an empty spec: on any error it logs and falls
 * back to builtin_default(), because a bad layout file must not stop the shell
 * from booting. */
spec load();

/* Modification time of the active layout file, for hot-reload polling.
 * nullopt when there is no layout file. */
std::optional<std::filesystem::file_time_type> layout_mtime();

}

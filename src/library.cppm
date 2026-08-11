/* OpenXMB — game library service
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

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

export module openxmb.library;

export namespace library {

enum class source {
    steam,
    lutris,
    heroic,
    unknown,
};

std::string_view source_name(source s);

/*
 * One launchable title, normalised across every source.
 *
 * Artwork paths may be empty; the menu is responsible for falling back to a
 * generic icon. `cover` is portrait box art (Steam's library_600x900 or a
 * Lutris coverart file), `banner` is the wide header image.
 */
struct game {
    /* Stable across scans and unique across sources: "steam:1086940",
     * "lutris:3". Used as the cache key and to preserve selection. */
    std::string id;

    std::string title;
    source src = source::unknown;

    /* argv for launching. Empty means the entry is not launchable. */
    std::vector<std::string> launch_args;

    std::filesystem::path cover;
    std::filesystem::path banner;

    /* Unix seconds; 0 means never played. Drives "recently played" ordering. */
    std::int64_t last_played = 0;

    std::uint64_t size_on_disk = 0;
    std::string install_dir;
};

/*
 * Scans every available source. Synchronous and safe to call off the render
 * thread: it only touches the filesystem and, for Lutris, runs `lutris
 * --list-games --json`. Never throws; a source that fails is logged and
 * skipped so one broken launcher cannot empty the whole library.
 *
 * Results are sorted by title, case-insensitively.
 */
std::vector<game> scan();

/* Individual scanners, exposed for testing and for skipping a source. */
std::vector<game> scan_steam();
std::vector<game> scan_lutris();

/* ~/.cache/openxmb/library.json */
std::filesystem::path cache_path();
std::vector<game> load_cache();
bool save_cache(const std::vector<game>& games);

}

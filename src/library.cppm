/* XMB Phoenix — game library service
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

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

export module phoenix.library;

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
    /*
     * The full-screen backdrop, and the console's own idea rather than ours.
     *
     * A PS3 digital title ships a **`PIC1.PNG`, 1920x1080**, and the XMB puts it
     * behind everything while that title is highlighted — Sony's manual says so
     * outright ("An image is displayed when the icon is selected") and a real
     * retail package confirms the size to the pixel (docs/DIGITAL-GAMES.md §1a).
     * It is the single most recognisable thing about browsing a PS3 game list.
     *
     * Steam's `library_hero.jpg` is the same asset by another name. It is
     * 1920x620 rather than 16:9, so it is scaled to the screen's height and
     * centre-cropped — which is what Steam itself does with it, and why hero art
     * is composed with its subject central (§5).
     */
    std::filesystem::path hero;
    /* The title's logo on its own, transparent. */
    std::filesystem::path logo;
    /* The title's ICON0: the tile its row draws. Made by prepare_art(). */
    std::filesystem::path tile;
    /* How bright `hero` is behind the menu's type, 0 to 1; negative if unknown. */
    float hero_light = -1.0f;

    /*
     * **The album this title has been filed under**, or empty.
     *
     * This is the console's own folder mechanism, and it is not a grouping rule
     * — it is a field you type. On a PS3 you press △ on a game, choose
     * `Information`, and edit its **Album**; every title sharing a name collects
     * into that folder under `Group Content > By Album`
     * (docs/DIGITAL-GAMES.md §4). Sony ships `msg_album` for the field,
     * `msg_albumname_f` for the sort key and `msg_album_folder` for the grouping,
     * which is three strings for one idea.
     *
     * Stored per title in XMB Phoenix's own config, never in the game's directory —
     * a Steam install belongs to Steam and gets rewritten under us.
     */
    std::string album;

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

/*
 * Gives every title an ICON0-shaped tile, made from its hero art and logo, and
 * points `hero` at a double-size backdrop if one has been fetched. Finished
 * tiles are kept, so only the first run is slow. `previous` is the last saved
 * library, for what need not be worked out again. Not for the render thread.
 */
void prepare_art(std::vector<game>& games, const std::vector<game>& previous);

/*
 * Fetches double-size backdrops from Steam's store, a title at a time, until
 * `stop`. Steam keeps them 620 pixels tall, which is soft on anything larger.
 * True if any title got a new one.
 */
bool fetch_backdrops(std::vector<game>& games, const std::atomic<bool>& stop);

/* ~/.cache/xmb-phoenix/art */
std::filesystem::path art_cache_dir();

/* ~/.cache/xmb-phoenix/library.json */
std::filesystem::path cache_path();

/*
 * **A folder of your own, one per title**, under the shell's config directory:
 *
 *     <config>/games/<id>/          e.g. games/steam_1782210/
 *         info.json                 { "album": "..." }
 *         PIC1.png | PIC1.jpg       your own 16:9 backdrop, if you drop one in
 *         ICON0.png | ICON0.jpg     your own 320x176 tile, likewise
 *
 * Named `PIC1` on purpose: that is what the console calls the full-screen image
 * a digital title shows while it is selected (docs/DIGITAL-GAMES.md §1), so the
 * filename says what the file is for without a README next to it.
 *
 * Anything you put there wins over what the scanner found. A hand-picked
 * backdrop beats Steam's hero art, which is 1920x620 and has to be cropped to
 * fill the screen; a 16:9 image is used as-is.
 *
 * The id has its separator swapped — "steam:1782210" becomes "steam_1782210" —
 * because a colon is legal in the id and awkward in a path.
 */
std::filesystem::path game_config_dir(const std::string& id);

/* Reads `info.json` and any dropped-in `PIC1.*` for one title, filling `album`
 * and overriding `hero`. Missing files are not an error. */
void apply_user_overrides(game& g);

/* Files a title under an album, or clears it when `album` is empty. Writes
 * `<config>/games/<id>/info.json`, preserving anything else in that file. */
void set_album(const game& g, const std::string& album);
std::vector<game> load_cache();
bool save_cache(const std::vector<game>& games);

}

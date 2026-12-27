/* XMB Phoenix — unified game library menu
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

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

export module phoenix.app:games_menu;

import :menu_base;
import dreamrender;
import phoenix.library;
import phoenix.session;
import phoenix.utils;

namespace app {
    class shell;
}

export namespace menu {

/*
 * Every launchable game from every source, in one column.
 *
 * Startup shows the cached library immediately so the column is never empty
 * while scanning, then a background rescan swaps in fresh results. Sorting is
 * "recently played first, then alphabetical", which is what a console front-end
 * wants and what a plain .desktop scan cannot do.
 */
/*
 * **A folder is a real submenu**, not a rebuild of the column in place.
 *
 * That is what buys the console's animation for nothing: `main_menu` already
 * dims the crossbar, slides the selected row left into a parked marker and
 * fades the contents in whenever an entry turns out to be a `menu::menu`
 * (docs/DIGITAL-GAMES.md §19). Rebuilding `entries` under the cursor — which is
 * what the first implementation did — swaps the list with no transition at all.
 *
 * `simple_menu` already carries a name, an icon, a description and a list of
 * child entries, and returns `result::submenu` when it is activated while
 * closed. Only the two things that make it *look* like a folder are ours.
 */
/* A title's row, which knows whose it is: rows and `games` do not line up once
 * there are folders or a Quit row. */
class game_row : public wide_action_menu_entry {
    public:
        using wide_action_menu_entry::wide_action_menu_entry;
        std::string id;

        /*
         * The disc in the drive. Once the cursor has rested on it, and the console
         * has read it, it turns into the title's own tile and the backdrop comes.
         */
        bool disc = false;
        std::shared_ptr<dreamrender::texture> disc_art;
        std::chrono::steady_clock::time_point disc_since{};
        bool read = false;
        float read_part = 0.0f;     // how far the disc has turned into the title's tile

        const dreamrender::texture* get_disc() const override {
            return disc_art && disc_art->loaded ? disc_art.get() : nullptr;
        }
        float get_disc_read() const override { return read_part; }
        /* How far in it is, for a disc that has just gone in. */
        float get_disc_progress() const override {
            return std::min(1.0f, std::chrono::duration<float>(
                std::chrono::steady_clock::now() - disc_since).count()/0.35f);
        }
        const std::filesystem::path& get_backdrop() const override {
            return disc && !read ? menu_entry::get_backdrop() : wide_action_menu_entry::get_backdrop();
        }
};

/* The two rows that are not titles. */
class quit_row : public action_menu_entry { public: using action_menu_entry::action_menu_entry; };
class store_row : public action_menu_entry { public: using action_menu_entry::action_menu_entry; };

class game_folder : public simple_menu {
    public:
        using simple_menu::simple_menu;

        std::string key;        // what its titles have in common
        /* The title of the row the cursor is on. */
        [[nodiscard]] const game_row* selected_row() const {
            return selected_submenu < entries.size()
                ? dynamic_cast<const game_row*>(entries[selected_submenu].get()) : nullptr;
        }
        /* Takes over what `fresh` holds, so that a folder being looked at can
         * change without being replaced. Gives back the rows it had. */
        std::vector<std::unique_ptr<menu_entry>> become(game_folder&& fresh) {
            auto gone = std::exchange(entries, std::move(fresh.entries));
            folder_art = std::move(fresh.folder_art);
            description = std::move(fresh.description);
            if(selected_submenu >= entries.size()) {
                selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
            }
            return gone;
        }

        /* The frame's own aspect, so the chrome is not stretched. Defined in
         * the .cpp: `app::ps3_folder_icon_aspect` lives in the :main_menu
         * partition, which this interface does not import. */
        float get_icon_aspect() const override;
        const dreamrender::texture* get_folder_art() const override {
            return folder_art && folder_art->loaded ? folder_art.get() : nullptr;
        }
        /* Lets the menu know it is showing. */
        [[nodiscard]] bool showing() const { return is_open; }
        void set_folder_art(std::shared_ptr<dreamrender::texture> tex) {
            folder_art = std::move(tex);
        }
    private:
        std::shared_ptr<dreamrender::texture> folder_art;
};

class games_menu : public simple_menu {
    public:
        /*
         * **Two separate mechanisms**, and the console keeps them apart: `Sort
         * By` (`msg_sort`) orders the rows, `Group Content`
         * (`msg_folder_class_with_icon`) collects them into folders. Both live
         * under △.
         */
        /*
         * **The console's views of the Game column.** `registory.xml`'s
         * `view_game` lists `all`, `format` and `tags`; □ steps through them.
         *
         * We implement the two that mean anything here. `format` groups on
         * `Game.category` — the CATEGORY field of each title's PARAM.SFO, which
         * is what makes a PS3 split its list into PS3 / PS1 Classic / PS2
         * Classic / minis. Every title we have is a Steam or Lutris install, so
         * the launcher is our only honest reading of "what kind of thing is
         * this".
         *
         * `tags` is **not** implemented and must not be guessed at again: it is
         * not user-typed folder names. The PS3 has no such feature, and a
         * previous attempt to add one (docs/DIGITAL-GAMES.md §14) was built on a
         * junk web source rather than on this file.
         */
        enum class grouping {
            none,       // "all"    — a flat list
            by_format,  // "format" — msg_format_folder, on Game.category
        };

        enum class sort_order {
            recent,      // last played descending, never-played last
            alphabetical,
        };

        games_menu(std::string name, dreamrender::texture&& icon,
            app::shell* xmb, dreamrender::resource_loader& loader,
            sort_order order = sort_order::recent);
        ~games_menu() override;

        result activate(action action) override;
        void get_button_actions(std::vector<std::pair<action, std::string>>& v) override;

        /* Swaps in background scan results when they are ready. Called once per
         * frame for the selected column. */
        void tick() override;

        /* Puts the cursor on the running game's Quit row. */
        void show_running();
    private:
        void start_scan();
        void rebuild_entries();
        void fill_entries();
        /* The title the cursor is on, here or in the open folder, or null. */
        [[nodiscard]] const library::game* selected_game() const;
        void sort_games();
        result launch(const library::game& game);
        std::unique_ptr<menu_entry> make_entry(const library::game& game, bool disc = false);
        /* Puts a game's disc in, or takes out the one that is. The column follows
         * on the next tick, not under the row that asked. */
        void insert_disc(std::string id);
        [[nodiscard]] bool on_disc() const;
        /* The one whose disc is in is not in the list as well. */
        [[nodiscard]] bool is_in_drive(const library::game& game) const;
        std::shared_ptr<dreamrender::texture> disc_art;
        std::chrono::steady_clock::time_point disc_since{};
        bool disc_changed = false;
        void read_disc();
        std::chrono::steady_clock::time_point resting_since{}, ticked{};
        /* The first row that is a title, where the cursor starts. */
        [[nodiscard]] unsigned int first_title() const;
        /* The tile a title's row draws, shared by every row that shows it: the
         * list is rebuilt whenever a game starts or stops, and loading sixty
         * pictures again each time left the column blank for a moment. */
        std::shared_ptr<dreamrender::texture> tile(const library::game& game);
        std::unordered_map<std::string, std::shared_ptr<dreamrender::texture>> tiles;
        /* Rows just replaced. The last frame may still be drawing them. */
        struct retired_rows {
            std::chrono::steady_clock::time_point since;
            std::vector<std::unique_ptr<menu_entry>> rows;
            std::vector<std::shared_ptr<dreamrender::texture>> art;
        };
        std::vector<retired_rows> retired;
        /* True while one of the folders is open: its rows are on screen, and the
         * menu is holding on to them. */
        [[nodiscard]] bool folder_open() const;
        bool rebuild_wanted = false;
        std::unique_ptr<action_menu_entry> make_quit_entry(const session::status& status);

        app::shell* xmb;
        dreamrender::resource_loader& loader;
        sort_order order;
        /* Whether the ordering runs newest-first or oldest-first. The console
         * shows this in the label itself — "Creation Date ▲" / "▼" — rather than
         * as a separate toggle (docs/DIGITAL-GAMES.md §4). */
        bool descending = true;
        grouping group = grouping::none;
        [[nodiscard]] std::string group_key(const library::game& g) const;
        /* △ > Information: the console's per-title screen, and the only place
         * the Album is set. See the .cpp. */
        void show_information();
        /* The install date drawn under a game's title, or empty. See the .cpp. */
        [[nodiscard]] static std::string installed_when(const library::game& game);

        /*
         * **Which album is open, or empty at the top of the column.**
         *
         * `Group Content > By Album` does not merely order the list — the
         * console draws a *folder* you press X on and step into, and ○ steps
         * back out (docs/DIGITAL-GAMES.md §12). This is that one level of
         * nesting; the console has no more than one either, sub-folders are not
         * something the XMB does.
         */
        std::unique_ptr<menu_entry> make_folder_entry(
            const std::string& key, const library::game& first, unsigned int count);
        /* The name a format folder carries. The console writes `PlayStation®3`
         * for `HG`/`DG`; ours writes the launcher. */
        [[nodiscard]] static std::string format_label(const library::game& g);
        [[nodiscard]] static std::string format_label_for_key(const std::string& key);

        std::vector<library::game> games;

        /* Mirrors session::current().game_id so tick() can notice when a game
         * starts or stops and refresh the "Quit <title>" row. */
        std::string running_game_id;

        /* Scan runs on its own thread; results land in scanned under the mutex
         * and tick() picks them up on the render thread. */
        std::thread scan_thread;
        std::mutex scan_mutex;
        std::vector<library::game> scanned;
        std::atomic<bool> scan_ready{false};
        std::atomic<bool> scanning{false};
        std::atomic<bool> stopping{false};
};

}

/* OpenXMB — unified game library menu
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
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

export module openxmb.app:games_menu;

import :menu_base;
import dreamrender;
import openxmb.library;
import openxmb.session;
import openxmb.utils;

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
class games_menu : public simple_menu {
    public:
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

    private:
        void start_scan();
        void rebuild_entries();
        void sort_games();
        result launch(const library::game& game);
        std::unique_ptr<action_menu_entry> make_entry(const library::game& game);
        std::unique_ptr<action_menu_entry> make_quit_entry(const session::status& status);

        app::shell* xmb;
        dreamrender::resource_loader& loader;
        sort_order order;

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
};

}

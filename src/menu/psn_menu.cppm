/* XMB Phoenix — the PlayStation™Network column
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
#include <string>
#include <utility>
#include <vector>

export module phoenix.app:psn_menu;

import :menu_base;
import dreamrender;

namespace app {
    class shell;
}

export namespace menu {

/*
 * Sign-in, and for now nothing else.
 *
 * The console's own `category_psn.xml` has far more than this, but its
 * `seg_fixed_items` reads `sel://localhost/nplogin` and that is the row this
 * milestone builds: **Sign In** while signed out, **Sign Out** while signed in.
 * Activating it flips the provider, which is what makes the Friends column's
 * two states reachable without a backend.
 *
 * The column's category icon is drawn in full colour rather than translucent
 * silver; that is keyed off the column id in main_menu and is not this class's
 * business.
 */
class psn_menu : public simple_menu {
    public:
        psn_menu(std::string name, dreamrender::texture&& icon,
            app::shell* xmb, dreamrender::resource_loader& loader);
        ~psn_menu() override = default;

        /* The row's label follows the provider, which something other than this
         * column may have changed. */
        void tick() override;

        /* The △ prompt, and only while signed in — Account Management has
         * options behind it, Sign In does not, and advertising the button on a
         * row that ignores it is the same mistake users_menu already fixed. */
        void get_button_actions(std::vector<std::pair<action, std::string>>& v) override;

    private:
        void rebuild_entries();
        /* The option list △ opens on Account Management. */
        result open_options();

        /* Needed to raise the option list; the column has no other use for it. */
        app::shell* xmb;
        dreamrender::resource_loader& loader;
        std::uint64_t revision = 0;
};

}

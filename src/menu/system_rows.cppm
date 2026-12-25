/* XMB Phoenix, a PS3-style console shell for Linux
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

/* The settings that change the computer rather than the shell: sound devices,
 * network, Bluetooth and the clock. The rows read the last known value and never
 * wait; anything slow happens behind a "please wait" page. */
module;

#include <string>
#include <memory>
#include <vector>

export module phoenix.app:system_rows;

import dreamrender;
import :menu_base;
import :menu_utils;

namespace app {
    class shell;
}

export namespace menu {
    using rows = std::vector<std::unique_ptr<menu_entry>>;

    std::unique_ptr<menu_entry> network_settings(dreamrender::resource_loader& loader, app::shell* xmb);
    std::unique_ptr<menu_entry> bluetooth_row(dreamrender::resource_loader& loader, app::shell* xmb);
    void add_sound_rows(rows& to, dreamrender::resource_loader& loader, app::shell* xmb);
    void add_clock_rows(rows& to, dreamrender::resource_loader& loader, app::shell* xmb);
}

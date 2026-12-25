/* XMB Phoenix — the Message Box column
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
#include <memory>
#include <string>
#include <unordered_map>

export module phoenix.app:message_box_menu;

import dreamrender;
import phoenix.messages;
import :menu_base;
import :message_view;

namespace app {
    class shell;
}

export namespace menu {

/*
 * The compose card's two collaborators, shared so every screen that can write a
 * message writes it the same way:
 *
 *  * `compose_editor` opens the on-screen keyboard on a field, live-filling the
 *    card underneath as you type and putting the original back on cancel.
 *  * `compose_sender` resolves the recipient (an id from a reply, or an Online
 *    ID typed into the To field, matched against the Friends list) and **sends
 *    for real** through `messages::provider::send`. `context` is the title the
 *    failure dialog wears.
 */
app::message_view::edit_fn compose_editor(app::shell* shell);
app::message_view::send_fn compose_sender(app::shell* shell, std::string context);


/*
 * The Message Box, as the console lays it out (docs/FRIENDS.md §1.5a): a column
 * of three fixed children —
 *
 *     Message Box
 *       ├── Create Message
 *       ├── Received
 *       └── Sent
 *
 * Received and Sent are submenus that open into the messages in that box, newest
 * first; opening a message shows its body. The split into two boxes is the
 * console's, not Discord's — the provider projects DM history into the two boxes
 * (§1.5's modelling note), and this column never sees a thread.
 *
 * Like the Friends and PlayStation™Network columns, it reads the provider through
 * the `messages` seam and rebuilds when the provider's revision changes, so a
 * message arriving while the column is on screen shows up without a reopen.
 *
 * Signed out it is still the three rows — Create Message and two empty boxes —
 * because the structure is the console's regardless; the boxes just have nothing
 * in them, which is what §1.5a's "can neither send nor receive" looks like.
 */
class message_box_menu : public simple_menu {
    public:
        message_box_menu(std::string name, dreamrender::texture&& icon,
            app::shell* xmb, dreamrender::resource_loader& loader);
        ~message_box_menu() override = default;

        /* The box can change while the column is not the one being looked at —
         * a message received, one sent from the compose flow — so the revision
         * is picked up here rather than only on open. */
        void tick() override;

    private:
        void rebuild();
        /* One message's row: correspondent and preview, the timestamp under it,
         * and — for an unread received message — a mark that it is unread.
         * Activating it opens the body and marks it read. */
        std::unique_ptr<menu_entry> message_row(const messages::message_info& m);
        /* A whole box (Received or Sent) as a submenu of message rows, wearing
         * its tray icon (inbox/outbox). */
        std::unique_ptr<menu_entry> box_menu(std::string name, messages::box which,
            const char* icon_rel);

        /*
         * The correspondent's avatar, for the message view's From row. Resolved
         * from the Friends provider by id (a DM's other party is a Friend), loaded
         * once and cached by path — so opening several messages from the same
         * person, or the same message twice, does not reload the picture. Null
         * when the person is not a Friend or has no picture; the view then draws
         * the name alone.
         */
        std::shared_ptr<dreamrender::texture> avatar_for_correspondent(const std::string& id);
        std::unordered_map<std::string, std::shared_ptr<dreamrender::texture>> avatar_cache;

        app::shell* xmb;
        dreamrender::resource_loader& loader;
        /* Loaded once and handed to every message view. The Friends card beside
         * the "Message" title, and the console's own dialog button plate (base
         * and lit) for the Reply button. */
        std::shared_ptr<dreamrender::texture> title_icon;
        std::shared_ptr<dreamrender::texture> button;
        std::shared_ptr<dreamrender::texture> button_focus;
        std::uint64_t revision = 0;
};

}

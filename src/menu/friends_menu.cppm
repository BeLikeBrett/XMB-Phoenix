/* OpenXMB — the Friends column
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
#include <functional>
#include <utility>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

export module openxmb.app:friends_menu;

import :menu_base;
import dreamrender;
import glm;
import openxmb.friends;

namespace app {
    class shell;
}

export namespace menu {

/*
 * One Friend's row, as Sony's own Friends-list screenshot has it:
 *
 *     [avatar]  [badge] Online ID
 *                       Last Sign-In: 5 Minutes Ago
 *
 * The avatar is drawn plain, filling the row's icon quad like every other row's
 * art. **There is no plate behind the name** — the background wave shows
 * through, exactly as it does behind every other row in the shell — and there is
 * no frame around the picture either. See the note on the card art in
 * friends_menu.cpp for why the frame the firmware ships cannot be the thin
 * outline the screenshot shows.
 *
 * The state is carried by a coloured `tex_indi_*` badge immediately left of the
 * Online ID — blue for Online, amber clock for Not Available, red cross for
 * Offline. **The status is never written as a word.** Carrying it in colour and
 * symbol is the badge's whole job, and a row that also prints "Online"
 * underneath is not what the console does.
 *
 * **In a game is an activity, not a status**, and it has its own slot on the
 * second line:
 *
 *     [avatar]  [status] Online ID
 *               [pad]    DC Universe Online
 *
 * The console's own frames show a Friend wearing the blue Online disc beside the
 * name *and* the grey controller beside the game title, both at once. Someone in
 * a game is by definition signed in, so the two are never in competition for one
 * slot, and an earlier build that put the controller *in place of* the disc was
 * reading two facts as if they were one.
 *
 * The second line is the only text under the Online ID, and it exists for two
 * states and no others: the "Last Sign-In: … Ago" caption for an offline Friend,
 * and the game title for a Friend in a game — which is where the firmware's own
 * `msg_game_title` field goes. Online and Not Available rows have one line.
 *
 * **Focus adds to that row; it does not re-lay it out.** The A/B pair of real
 * hardware photographs (`~/Pictures/ps3-reference/hw-SAME-friend-*.png`, the
 * same Friend with and without focus) shows the avatar, the badge, the Online ID
 * and the activity line in the same places in both states. What focus adds is a
 * glossy themed card *behind* the row, a brighter name — which the column
 * already does for every selected row — and the Friend's **comment** in a white
 * speech balloon above the name. So a row carries one layout and the card is a
 * decoration drawn around it; see draw_friend_card in main_menu.cpp.
 *
 * Where the badge, the second line, the card and the balloon are actually
 * *placed* is main_menu.cpp's business, next to the rest of the column's
 * geometry; the row only carries the art and the strings.
 */
class friend_row : public simple_menu_entry_shared {
    public:
        friend_row(std::string id, std::string name,
            std::shared_ptr<dreamrender::texture> icon,
            std::string second_line, std::shared_ptr<dreamrender::texture> badge,
            std::shared_ptr<dreamrender::texture> activity,
            std::string comment, std::shared_ptr<dreamrender::texture> balloon,
            glm::vec3 frame_colour,
            std::shared_ptr<dreamrender::texture> me_marker = {})
            : simple_menu_entry_shared(std::move(name), std::move(icon), std::move(second_line)),
              id(std::move(id)), badge(std::move(badge)), activity(std::move(activity)),
              comment(std::move(comment)), balloon(std::move(balloon)),
              frame_colour(frame_colour), me_marker(std::move(me_marker)) {}
        ~friend_row() override = default;

        /*
         * The Friend's stable id, so the column can find *this same Friend* again
         * after a rebuild — the list re-sorts when anyone's presence changes, and
         * the selection must follow the Friend rather than the row index it
         * happened to sit at. See friends_menu::rebuild_entries.
         */
        const std::string& get_id() const { return id; }

        /*
         * The **avatar** shared with whatever holds it in the column's cache. It
         * is a shared_ptr, not an owned texture, precisely so a rebuild reuses the
         * already-loaded GPU texture instead of making a fresh empty one and
         * loading it again — that empty window between the two was the flicker you
         * saw scrolling (Brett, 2026-08-15).
         */

        /*
         * The **status** disc, beside the Online ID. Null when the firmware art
         * is not installed; the row then draws the avatar and the name and no
         * badge, rather than a stand-in.
         */
        const dreamrender::texture* get_badge() const { return badge.get(); }

        /*
         * The **activity** icon, beside the second line: the grey controller for
         * a Friend in a game, and null otherwise.
         *
         * Status and activity are two different things and the console shows
         * both at once — its own frames have a Friend wearing the blue Online
         * disc next to the name *and* a controller next to the game title on the
         * line below. A row that swapped the disc for a controller was reading
         * one slot as if it held both.
         */
        const dreamrender::texture* get_activity() const { return activity.get(); }

        /* The comment shows on focus only, and only when there is one — a Friend
         * without one draws no balloon rather than an empty one. */
        const std::string& get_comment() const { return comment; }
        const dreamrender::texture* get_balloon() const { return balloon.get(); }

        /* The colour of the frame around this Friend's picture. */
        glm::vec3 get_frame_colour() const { return frame_colour; }

        /* The diamond drawn to the left of the card on your own row, and null on
         * every Friend's — how "you" is marked (docs/FRIENDS.md §1.4c). */
        const dreamrender::texture* get_me_marker() const { return me_marker.get(); }

        /*
         * **Unread messages from this Friend**, and the envelope that announces
         * them. Sony, of the icon beside a Friend in the list: *"Indicates the
         * number of unread messages from the selected Friend"* — so it is unread
         * **from them**, not a tally of everything you have exchanged, and it
         * shares the left margin with the Me diamond (§7.7i).
         *
         * Zero means no badge at all rather than a badge reading 0.
         */
        void set_unread(int n, std::shared_ptr<dreamrender::texture> art) {
            unread = n;
            unread_icon = std::move(art);
        }
        [[nodiscard]] int get_unread() const { return unread; }
        [[nodiscard]] const dreamrender::texture* get_unread_icon() const {
            return unread_icon.get();
        }

        /*
         * What ✕ on this row does: open the Friend's **profile screen**, the one
         * with the option row on it (`friend_profile`, §7.7). The row does not
         * know how — it is a menu entry, and pushing an overlay is the shell's
         * business — so the column hands it a closure when it builds the row.
         *
         * The whole action is handed over, not just "activated", because **△
         * matters as much as ✕ here**: the console's options menu on a Friend is
         * where Message List, Create Message, Compare Trophies, Delete and the
         * block list live (docs/PS3-XMB-REFERENCE.md §7.7f). One closure, both
         * buttons.
         *
         * Without one, ✕ and △ are unsupported, which is what every row did
         * before this screen existed.
         */
        void set_on_activate(std::function<result(action)> fn) { on_activate = std::move(fn); }
        result activate(action a) override {
            if(!on_activate) { return result::unsupported; }
            return on_activate(a);
        }

    private:
        std::function<result(action)> on_activate;
        std::string id;
        /* Shared, because it is the same art on every row wearing that state —
         * eleven Friends must not mean eleven copies of one disc on the GPU. */
        std::shared_ptr<dreamrender::texture> badge;
        std::shared_ptr<dreamrender::texture> activity;

        std::string comment;
        std::shared_ptr<dreamrender::texture> balloon;
        glm::vec3 frame_colour;
        std::shared_ptr<dreamrender::texture> me_marker;
        int unread = 0;
        std::shared_ptr<dreamrender::texture> unread_icon;
};

/*
 * The Friends column.
 *
 * Signed out it is blank — no rows at all, not a "sign in" row, because
 * sign-in belongs to the PlayStation™Network column (docs/FRIENDS.md §1.1,
 * `seg_fixed_items` reads `sel://localhost/nplogin`).
 *
 * Signed in it shows whatever the provider serves, ordered by the console's own
 * rule: online Friends first, grouped and alphabetical within each group;
 * offline Friends last, most recently seen first.
 */
class friends_menu : public simple_menu {
    public:
        friends_menu(std::string name, dreamrender::texture&& icon,
            app::shell* xmb, dreamrender::resource_loader& loader);
        ~friends_menu() override = default;

        /* Sign-in happens in another column, so the list can change while this
         * one is not looking. Picked up here rather than in on_open() so a
         * provider that gains Friends while the column is on screen shows them. */
        void tick() override;

    private:
        void rebuild_entries();
        std::unique_ptr<menu_entry> make_row(const ::friends::friend_info& f);

        /* △ = Options, in the corner. */
        void get_button_actions(std::vector<std::pair<action, std::string>>& v) override;
        static std::string second_line(const ::friends::friend_info& f);

        /*
         * The avatar for a Friend, from a cache keyed by the picture's path.
         *
         * This is the whole flicker fix (Brett, 2026-08-15). The column rebuilds
         * every time anyone's presence changes — which, with a live account, is
         * every few seconds — and the old code gave each rebuilt row a brand-new
         * empty texture and kicked off an async load from disk, so every avatar
         * blinked out and back on every rebuild. Now a path is loaded **once**,
         * held here, and handed to the row as a shared_ptr, so a rebuild reuses a
         * texture that is already on the GPU and nothing ever unloads.
         *
         * Keyed by path rather than by Friend id so that a Friend who *changes*
         * their picture gets the new one (the sidecar puts the avatar hash in the
         * filename); the stale entry is pruned when no row references it.
         */
        std::shared_ptr<dreamrender::texture> avatar_for(const std::string& avatar);
        void prune_avatar_cache();
        /* Block until every avatar queued this rebuild has finished loading, so a
         * row is never drawn with a half-loaded texture. See the comment in the
         * implementation — this is what stops the pictures flickering in as you
         * scroll into rows whose load had not caught up yet. */
        void wait_for_pending_loads();
        std::vector<std::future<void>> pending_loads;

        /* Loaded once, in the constructor, and handed to every row. */
        void load_badges();
        std::shared_ptr<dreamrender::texture> load_shared(const char* relative);
        const std::shared_ptr<dreamrender::texture>& badge_for(::friends::friend_status s) const;

        /* The Message Box row, prepended to the column above your own entry and
         * the Friends, exactly as the console has it (docs/FRIENDS.md §1.4c: the
         * fixed rows, then your Online ID, then the Friends). It opens into the
         * Received/Sent submenu. Needs the shell to raise the message-view
         * overlay from inside that submenu. */
        std::unique_ptr<menu_entry> make_message_box_row();

        app::shell* xmb;
        dreamrender::resource_loader& loader;
        std::uint64_t revision = 0;

        std::shared_ptr<dreamrender::texture> badge_online;
        std::shared_ptr<dreamrender::texture> badge_not_available;
        /* Ours: the console has no Do Not Disturb badge because it has no such
         * state. Generated by tools/ps3-assets/make-dnd-badge.py onto the
         * console's own disc, so it is the same art with a different mark. */
        std::shared_ptr<dreamrender::texture> badge_do_not_disturb;
        std::shared_ptr<dreamrender::texture> badge_in_game;
        std::shared_ptr<dreamrender::texture> badge_offline;
        /* The diamond that marks your own entry, in the badge slot where a Friend
         * wears a status disc (docs/FRIENDS.md §1.4c, `tex_indi_Me`). Our own art,
         * not firmware — a plain white rounded diamond. */
        std::shared_ptr<dreamrender::texture> badge_me;
        std::shared_ptr<dreamrender::texture> badge_message;
        std::shared_ptr<dreamrender::texture> balloon;

        /* Loaded avatars, kept alive across rebuilds; see avatar_for. The
         * console's own grey default is one entry among them, under an empty
         * key. */
        std::unordered_map<std::string, std::shared_ptr<dreamrender::texture>> avatar_cache;

        /* Which of the four avatar frame colours this Friend wears. */
        static glm::vec3 frame_colour_for(const ::friends::friend_info& f);
};

}

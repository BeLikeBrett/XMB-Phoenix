/* OpenXMB — a Friend's profile screen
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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module openxmb.app:friend_profile;

import dreamrender;
import glm;
import openxmb.friends;
import openxmb.utils;
import :component;

namespace app {

/*
 * What ✕ on a Friend opens: their card, their trophy summary, and a **row of
 * option buttons** — the thing you actually came here to press.
 *
 * Sourced twice over, and the two agree:
 *
 *  * **`profile_plugin.rco`** ships nine 90x60 icon textures and one plate for
 *    them to sit on (`tex_card_button`, lit `tex_card_button_f`), plus the
 *    labels they are captioned with. Every icon has a matching `msg_*` string in
 *    the same RCO, which is what pins icon to wording.
 *  * **Sony's own manual**, `manuals.playstation.net/document/en/ps3/3_10/
 *    friends/profile.html`, lists the same nine in order with a sentence each,
 *    and `imgs/profile001.jpg` is a screenshot of the screen.
 *
 * | Option | Icon | Firmware string |
 * | --- | --- | --- |
 * | Menu (%1) | `tex_button_game` | `msg_menu_title` |
 * | Add a Friend | `tex_button_new_friend` | `msg_friend_register` |
 * | Message List | `tex_button_message` | `msg_msg_list` |
 * | Create Message | `tex_button_new_message` | `msg_new_msg` |
 * | Compare Trophies | `tex_button_trophy` | `msg_compare_trophy` |
 * | Start New Chat | `tex_button_chat` | `msg_start_new_chat` |
 * | Reply to Request to Add a Friend | `tex_button_reply` | `msg_reply_to_friend_register` |
 * | Add to Block List | `tex_button_blocklist` | `msg_add_ignore_list` |
 * | Delete from Block List | `tex_button_omit_blocklist` | `msg_del_from_ignore_list` |
 *
 * **The row is not fixed.** Sony's screenshot shows a Friend with only three
 * buttons — Create Message, Compare Trophies, Start New Chat — so the set is
 * built from the Friend's state, and each entry has a condition. Which is also
 * the answer to "where does the message count come from": Message List appears
 * when there *are* messages, and the console counts them per correspondent with
 * `msg_received_msg_count_with_variable` / `msg_sent_msg_count_with_variable`
 * ("Received Messages %1", "Sent Messages %1", both in
 * `explore_category_friend`).
 *
 * **Only the focused button is captioned.** The label is centred under the row
 * and changes as the cursor moves; there is no text on the buttons themselves.
 * And there is **no screen title** — the band above the top rule is empty on
 * this screen, unlike the message screens (measured on profile001, §7.7).
 */
export class friend_profile : public component, public action_receiver,
                             public joystick_receiver {
    public:
        /* The nine, in the manual's order — which is the order they appear in. */
        enum class option {
            game,             // Menu (<game title>) — only while they are in one
            add_friend,       // only when they are not a Friend yet
            message_list,     // only when messages exist between you
            create_message,
            compare_trophies,
            new_chat,
            reply_request,    // only when they have asked to add you
            block,            // when not already blocked
            unblock,          // when blocked
        };

        /*
         * Everything the screen draws, gathered by the caller. It is deliberately
         * *not* `friends::friend_info`: half of this (the counts, the trophy
         * summary, the pending-request flag) comes from elsewhere, and widening
         * `friend_info` to carry it would push profile-screen concerns into every
         * row of the column.
         */
        struct info {
            std::string id;
            std::string online_id;      // msg_online_id

            /*
             * **The card's colour.** Brett's capture of a real console
             * (2026-08-19) shows the identity plate in a strong blue with the
             * avatar on a near-black tile — the plate is *not* grey, it wears the
             * colour that Friend has been given, the same one the column already
             * draws around their picture. `page_profile_change_color` is the
             * screen that changes it and `tex_card_color` is the tintable strip
             * it changes (§7.7d).
             */
            glm::vec3 card_colour{0.30f, 0.58f, 0.94f};
            std::string comment;        // the white balloon
            ::friends::friend_status status = ::friends::friend_status::offline;
            std::string game_title;     // msg_game_title, when in a game

            /* Counted off the message provider, per correspondent. */
            int received = 0;
            int sent = 0;

            /*
             * Trophy summary, the detail panel's lower strip.
             *
             * **Level starts at 1 and the count is blank.** A PSN account with
             * no trophies is level 1, not level 0, and OpenXMB has no trophy
             * store — so the honest reading of "how many trophies does this
             * Friend have" is *no answer*, which the console writes as nothing
             * rather than as a zero (Brett, 2026-08-19). A negative count means
             * "not known" and draws blank.
             */
            int level = 1;
            int level_progress = 0;     // percent to the next level
            int trophies = -1;          // < 0 = unknown, drawn blank
            /* The Steam persona behind those two numbers, when they came from a
             * linked Steam account. Shown on the information page so the numbers
             * are attributable rather than mysterious. */
            std::string steam_name;
            /* Loaded art for the strip across the top of the panel. */
            std::vector<std::shared_ptr<dreamrender::texture>> recent;

            /*
             * Page 2 — "the number of trophies earned for each grade", Sony's
             * own words. Same convention: < 0 is unknown and draws blank, so an
             * account with no trophy store shows the grades and no numbers
             * rather than four zeroes it cannot vouch for.
             */
            int platinum = -1;
            int gold = -1;
            int silver = -1;
            int bronze = -1;

            /*
             * Page 3 — "detailed information about your Friends". Two halves,
             * which is why the object tree splits it into `basic_data1` and
             * `basic_data2`: identity on the left, what they are playing on the
             * right. Empty strings draw the firmware's `msg_info_none` dash.
             */
            std::string about_me;                  // msg_about_me
            std::vector<std::string> languages;    // msg_my_lang, up to three
            std::string played;                    // msg_played_date_hour
            std::vector<std::string> game_info;    // msg_information, up to three

            bool is_friend = true;
            bool blocked = false;
            bool request_pending = false;
        };

        using choose_fn = std::function<void(option, const info&)>;

        /*
         * Refill this card from the provider, and say whether anything changed.
         *
         * **The screen outlives the snapshot it was built from.** Opening a
         * profile *asks* for the bio and the Steam level (`request_profile`), and
         * those arrive a moment later in a new snapshot — by which time the
         * overlay is already on screen holding the old values. Without this the
         * card would show a blank About Me and level 1 forever, which is exactly
         * what it did (Brett, 2026-08-19).
         *
         * Called only when the provider's revision moves, not per frame: the
         * mapping lives in the Friends column, which is the one place that knows
         * how a `friend_info` becomes one of these.
         */
        using refresh_fn = std::function<bool(info&)>;

        friend_profile(info who, std::shared_ptr<dreamrender::texture> avatar,
            choose_fn on_choose, refresh_fn refresh = {});

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;
        result on_joystick(unsigned int index, float x, float y) override;

        /* The options this Friend's state actually offers, in order. Public so a
         * test can assert the conditions without standing up a renderer. */
        [[nodiscard]] std::vector<option> options() const;

        /* The firmware wording for one option, with `Menu (%1)` filled in. */
        [[nodiscard]] std::string label_for(option opt) const;

    private:
        info who;
        std::shared_ptr<dreamrender::texture> avatar;
        choose_fn choose_callback;
        refresh_fn refresh_callback;
        std::uint64_t last_revision = 0;

        std::size_t cursor = 0;

        /*
         * Which of the detail strip's **three pages** is showing. L1/R1 page
         * between them and the dots follow (§7.7h). Clamped rather than wrapped:
         * three dots with a hard stop at each end is what a paged strip does, and
         * no capture shows it wrapping.
         */
        std::size_t page = 0;
        /* How far the badge strip is scrolled, in whole slots. The right stick
         * moves it, because there are usually more completed badges than the
         * eight the strip shows. */
        using time_point = std::chrono::time_point<std::chrono::steady_clock>;
        std::size_t strip_offset = 0;         // the slot the strip is scrolled to
        float strip_shown = 0.0f;             // what is drawn — eases toward it
        float strip_axis = 0.0f;              // last right-stick x, for the latch
        float strip_stick = 0.0f;             // right-stick x, held: a scroll speed
        float strip_last = 0.0f;              // seconds, for the easing
        /* How many pages this Friend's data actually fills, and which panel the
         * cursor is on once the empty ones are skipped. */
        [[nodiscard]] std::size_t page_count() const;
        [[nodiscard]] std::size_t page_kind() const;

        time_point start_time { std::chrono::steady_clock::now() };
};

}

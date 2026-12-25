/* OpenXMB — the message view screen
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

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <chrono>
#include <vector>

export module openxmb.app:message_view;

import dreamrender;
import openxmb.messages;
import :component;

namespace app {

/*
 * Reading one message — and writing one.
 *
 * **Both screens are this one class**, because on the console they are one
 * design. `friendim_plugin`'s object tree (T2, RCO dump 2026-08-17) carries
 * `recv_page` and `send_page` side by side with the same element set in the same
 * order:
 *
 *     recv_page                       send_page
 *     ---------                       ---------
 *     tex_back_paper                  tex_back_paper
 *     Text msg_from                   Text msg_to
 *     (to value, read-only Text)      EditBox editbox_to
 *     tex_line                        tex_line
 *     Text msg_subject                Text msg_subject
 *     EditBox …title_in_area          EditBox editbox_title
 *     tex_line                        tex_line
 *     EditBox …body_in_area           EditBox editbox_body
 *     tex_line ×4                     tex_line ×4
 *     arrow_up/down_large             arrow_up/down_large
 *     Button reply_button             Button send_button
 *                                     Base_Clip + attach button
 *
 * So compose is read with three edits: the label reads **To** instead of From
 * (firmware strings `msg_to` / `msg_from`), the fields take the on-screen
 * keyboard, and the button reads **Send** (`msg_send`) instead of **Reply**
 * (`msg_reply_msg`). Building it as a mode rather than a second component is what
 * makes "the compose screen looks exactly like the message card" true by
 * construction instead of by maintenance.
 *
 * The *chrome* around it is still borrowed from the one message screen that is
 * measured — the system message dialog (message_overlay, §7.3c): the two
 * near-white rules at 0.1851 H and 0.8177 H, the darkened bands, the
 * left-aligned title above the top rule, the prompts below the bottom one.
 *
 * The body is **exactly four ruled lines** and scrolls, which is firmware, not
 * taste: `edit_body_line1`…`line4` and nothing further, with `tex_arrow_up_large`
 * / `tex_arrow_down_large` to say there is more. An earlier revision drew as many
 * rules as would fit and a single ▼; that was a guess, and this replaces it.
 */
export class message_view : public component, public action_receiver {
    public:
        /* Which of `friendim_plugin`'s two pages this is. */
        enum class mode { read, compose };

        /*
         * Run the on-screen keyboard on one field. The caller owns the OSK (it
         * owns the overlay stack), so the view asks rather than pushes: it hands
         * over a title, the field's current text, and what to do with the result.
         *
         * **Two callbacks, because the console's keyboard is a window and not a
         * modal.** `live` runs on every keystroke, so the field on the card fills
         * in *underneath* the keyboard while you type — which is the whole reason
         * the keyboard can be dragged out of the way (§7.5e). `done` runs once, on
         * accept. Cancelling runs `cancelled` instead, and the caller is
         * responsible for putting back what `live` had already changed *before*
         * it fires.
         *
         * **`cancelled` is not optional.** Exactly one of `done`/`cancelled`
         * always runs, because this screen hides itself while the keyboard is up
         * (see `editing`) and has no other way to learn the keyboard is gone. A
         * cancel that ran nothing left the card invisible and the shell looking
         * like the bare XMB, with the card still on the overlay stack eating the
         * next ○ (Brett, 2026-08-20).
         */
        using edit_fn = std::function<void(std::string title, std::string current,
            std::function<void(std::string)> done,
            std::function<void(const std::string&)> live,
            std::function<void()> cancelled)>;

        /* Reading: `recv_page`. */
        message_view(::messages::message_info message,
            std::shared_ptr<dreamrender::texture> avatar = {},
            std::shared_ptr<dreamrender::texture> title_icon = {},
            std::shared_ptr<dreamrender::texture> button = {},
            std::shared_ptr<dreamrender::texture> button_focus = {},
            std::function<void(const std::string& correspondent_id)> reply = {});

        /*
         * Writing: `send_page`. A reply arrives here pre-filled — `to` is the
         * correspondent and `subject` already carries the firmware's `msg_re_header`
         * ("Re:") — which is why a reply is not a bare keyboard: the console shows
         * you the card you are about to send.
         *
         * `send` is handed the recipient *both ways*: `to_id` is set when the
         * recipient was already known (a reply), and empty when the user typed an
         * Online ID into the To field, in which case the caller resolves `to_name`
         * against the Friends list. `on_cancel`, when set, is asked before the
         * screen closes on ○ — the console confirms with `msg_create_msg_cancel_ask`
         * rather than throwing a written message away.
         */
        struct compose_init {
            std::string to_id;     // known recipient, or empty to be resolved
            std::string to_name;   // display name / typed Online ID
            std::string subject;
            std::string body;
        };
        using send_fn = std::function<void(const std::string& to_id,
            const std::string& to_name, const std::string& subject,
            const std::string& body)>;

        message_view(compose_init init,
            std::shared_ptr<dreamrender::texture> avatar,
            std::shared_ptr<dreamrender::texture> title_icon,
            std::shared_ptr<dreamrender::texture> button,
            std::shared_ptr<dreamrender::texture> button_focus,
            edit_fn edit, send_fn send, std::function<void()> on_cancel = {});

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;

    private:
        /*
         * Where the cursor is. Reading has three stops down the card — Subject,
         * the body, and the Reply button; composing has four, because the To
         * field is editable there (`editbox_to`) where reading shows it as a
         * plain Text. The focused one wears the white box, which is the firmware's
         * `tex_message_field`: a rounded rect that is *only* a bright rim, drawn
         * over whichever field has focus.
         *
         * `action` is the one button at the bottom — `reply_button` on recv_page,
         * `send_button` on send_page. One stop, two labels.
         */
        /* `attach` is the paperclip on the send page — `attach_init_button` in
         * the RCO. Reading has no such stop: an arriving attachment is a
         * different element (`recv_attach_button`) and only exists when the
         * message carries one. */
        enum class focus { to, subject, body, attach, action };

        /* The stops for this mode, in order, for Up/Down to walk. */
        [[nodiscard]] std::vector<focus> stops() const;

        /* Ask the caller for the keyboard on the focused field. */
        void edit_focused();

        ::messages::message_info message;
        std::shared_ptr<dreamrender::texture> avatar;        // correspondent's picture
        std::shared_ptr<dreamrender::texture> title_icon;    // Friends card, by the title
        std::shared_ptr<dreamrender::texture> button;        // the dialog plate
        std::shared_ptr<dreamrender::texture> button_focus;  // its lit state
        std::function<void(const std::string&)> reply_callback;

        mode view_mode = mode::read;
        edit_fn edit_callback;
        send_fn send_callback;
        std::function<void()> cancel_callback;

        /* Reading opens on the button, so ✕ replies straight away the way it did
         * before the fields became navigable. Composing opens on the first thing
         * you have to fill in. */
        focus focused = focus::action;

        /* True while the keyboard is up for one of these fields. The card is not
         * drawn then — see `render`. */
        bool editing = false;

        /* First visible body line. The card shows four (`edit_body_line1..4`), so
         * anything longer scrolls under the up/down arrows. */
        std::size_t body_scroll = 0;
        /* How many lines the last render found — set in render(), read by the
         * scroll clamp in on_action, which has no renderer to re-measure with. */
        std::size_t body_lines = 0;

        using time_point = std::chrono::time_point<std::chrono::steady_clock>;
        time_point start_time { std::chrono::steady_clock::now() };
};

}

/* XMB Phoenix — the Comment screen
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
#include <functional>
#include <string>

export module phoenix.app:comment_view;

import dreamrender;
import :component;

namespace app {

/*
 * Your **comment** — the free-text line that rides in the white balloon above
 * your Online ID, and the screen that edits it. Reached with △ on your own row
 * in the Friends column, then [Comment] (§7.7f).
 *
 * `msg_comment` — "Comment" — is the firmware's own word for it, and it ships in
 * both `explore_category_friend` and `profile_plugin`. The screen itself is not
 * an RCO page: it is built natively, so the only picture of it is a photograph
 * the author took of his console (2026-08-19). What that shows:
 *
 *     ───────────────────────────────────  top rule
 *
 *                  Comment
 *
 *             [ Hello Youtube !        ]   a bordered field, focused
 *                    [ OK ]                a short button
 *
 *     ───────────────────────────────────  bottom rule
 *          ✕ Edit            ○ Back
 *
 * Everything is centred on the screen, which is what makes it a different animal
 * from the message card: no labels down the left, no ruled body, one field and
 * one button.
 *
 * **The geometry is approximate and says so.** A photograph of a television has
 * perspective in it, so the figures in the implementation are the photo's
 * proportions carried through the two hairlines this shell measures everywhere
 * (0.1815 and 0.8139) — good to a few percent, not to the pixel. Where a value
 * could be borrowed from a screen that *was* measured 1:1 — the type size, the
 * button plate, the prompt row — it is borrowed rather than re-guessed.
 */
export class comment_view : public component, public action_receiver {
    public:
        /* The keyboard, asked for rather than pushed — the overlay stack is the
         * shell's. Same shape as message_view's `edit_fn`, and for the same
         * reason: `live` fills the field in underneath while you type. */
        using edit_fn = std::function<void(std::string title, std::string current,
            std::function<void(std::string)> done,
            std::function<void(const std::string&)> live,
            std::function<void()> cancelled)>;

        comment_view(std::string comment, edit_fn edit,
            std::function<void(const std::string&)> on_accept);

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;

    private:
        /* Two stops: the field and the button. The photo has the field lit and
         * the prompt reading "✕ Edit", so this opens on the field. */
        enum class focus { field, ok };

        std::string comment;
        edit_fn edit_callback;
        std::function<void(const std::string&)> accept_callback;

        focus focused = focus::field;
        /* True while the keyboard is up — the screen steps aside for it, exactly
         * as the message card does (§7.6i). */
        bool editing = false;

        using time_point = std::chrono::time_point<std::chrono::steady_clock>;
        time_point start_time { std::chrono::steady_clock::now() };
};

}

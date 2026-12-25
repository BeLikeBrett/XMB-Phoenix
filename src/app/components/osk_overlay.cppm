/* XMB Phoenix — the on-screen keyboard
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

#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

export module phoenix.app:osk_overlay;

import dreamrender;
import glm;
import phoenix.utils;
import :component;

export namespace app {

/*
 * The console's on-screen keyboard, English full-keyboard mode.
 *
 * Everything here is sourced; docs/research/PS3-XMB-REFERENCE.md §7.5, §7.5b and §7.5c
 * carry the evidence and this is the implementation of it. The three things
 * that matter:
 *
 *  1. **The key tables are the console's own**, read out of
 *     `oskfullkeypanel_plugin.prx` at 0x403c0 (T1 — the firmware's code, the
 *     top of CLAUDE.md's hierarchy) and re-derivable with
 *     tools/ps3-assets/extract-osk-layouts.py into docs/data/osk-layouts.json.
 *     Ten columns, four rows, two shift states. They are transcribed into
 *     `unshifted`/`shifted` below rather than parsed at runtime, because a
 *     keyboard that cannot come up without a JSON file in the right place is
 *     worse than one with four string literals in it — but the literals must
 *     agree with the JSON, and osk_layout_test checks that they do.
 *
 *  2. **The pad map is Sony's**, printed above each function key in the User's
 *     Guide illustration (§7.5c): □ Backspace, △ Space, L1/R1 move the caret,
 *     L2 accent set, R2 case, SELECT input mode, START Enter. This is the part
 *     that was open longest, and it is not guessable — L1/R1 look like mode
 *     switches until you see the picture.
 *
 *  3. **Keys click.** Moving between them plays the cursor sound and pressing
 *     one plays decide, the same shared samples the crossbar uses (§7.5, a
 *     correction to an earlier reading that said the OSK was silent). Accept
 *     and cancel have their own, `snd_oskenter` and `snd_oskcancel`.
 *
 * What this deliberately does **not** do: the IME. docs/research/RESEARCH-PLAN.md §22 settles
 * that the conversion and prediction engines are out of scope while their
 * *chrome* is not, because the candidate window sets the geometry — so the
 * window is drawn and reserved, and stays empty.
 */
class osk_overlay : public component, public action_receiver, public event_receiver {
    public:
        /*
         * `title` is what the console puts in the OSK's own title bar, and it
         * is the *caller's* context rather than the word "Keyboard" — Sony's
         * screenshot shows it reading "Message" when opened from one (§7.5c).
         *
         * `accept` gets the finished text; `cancel` gets nothing. Exactly one
         * of them runs, once.
         */
        osk_overlay(std::string title, std::string text,
            std::function<void(std::string)> accept = [](std::string){},
            std::function<void()> cancel = [](){},
            std::size_t max_length = 2000,
            std::function<void(const std::string&)> live = {});
        ~osk_overlay() override = default;

        /* For a password: stars in the field, and it is neither suggested from
         * nor copied. */
        void hide_text() { secret = true; }

        void render(dreamrender::gui_renderer& renderer, class shell* xmb) override;
        result on_action(action action) override;
        /* The right stick drags the whole keyboard around; see `pan_x`/`pan_y`. */
        result on_event(const event& e) override;
        /* Integrates the drag. A held stick sends no further events, so the
         * movement has to happen per frame rather than per event. */
        result tick(class shell* xmb) override;

        /* A window over the shell, not a takeover: the console dims what is
         * behind the OSK and leaves the wave running. */
        /*
         * **The keyboard repeats its keys.** Holding ✕ types the focused
         * character over and over and holding □ (Backspace) deletes, both at the
         * shell's measured 300 ms delay / 50 ms interval — the console's own
         * figures (docs/research/CLOCK-AND-REPEAT.md §8.5). Nothing else on this screen
         * repeats: ○ closes once, and Enter accepts once.
         */
        [[nodiscard]] bool repeats(::action a) const override {
            return a == ::action::ok || a == ::action::extra
                || a == ::action::page_left || a == ::action::page_right;   // the caret
        }

        [[nodiscard]] bool is_opaque() const override { return false; }
        [[nodiscard]] bool do_fade_in() const override { return true; }
        [[nodiscard]] bool do_fade_out() const override { return true; }
        [[nodiscard]] bool is_window() const override { return true; }
        /* Measured: the wave goes from 255 to 110 behind the console's. */
        [[nodiscard]] float darkens() const override { return 0.84f; }

        /* Opens on the console's URL keys (Input Mode: `URL`), for an address. */
        void use_url_keys() { url = true; }
        /* What is there already is marked, and typing replaces it, as in any
         * browser's address box. Moving the caret keeps it. */
        void select_all() { marked = !text.empty(); }

        /* The text as it stands, for a caller that wants to watch it. */
        [[nodiscard]] const std::string& get_text() const { return text; }

        /* The console's own tables, exposed so the layout test can check them
         * against docs/data/osk-layouts.json rather than trusting a
         * transcription. §7.5, oskfullkeypanel_plugin.prx 0x403c0/0x40420. */
        static constexpr unsigned int columns = 10;
        static constexpr unsigned int rows = 4;
        /* The function band below the grid is two rows wide-for-wide with it
         * (§7.5c). Public alongside the grid's dimensions because it is the same
         * kind of sourced constant. */
        static constexpr unsigned int band_rows = 2;
        static constexpr std::array<std::string_view, rows> unshifted{
            "1234567890",
            "qwertyuiop",
            "asdfghjkl'",
            "zxcvbnm,.?",
        };
        static constexpr std::array<std::string_view, rows> shifted{
            "!@#$%^&*()",
            "QWERTYUIOP",
            "ASDFGHJKL\"",
            "ZXCVBNM-_/",
        };
        /* URL mode, read off the console (docs/ref-osk/mode-url.png): only the ends
         * of the two lower rows differ. Its capitals were not captured, so those
         * are the same marks beside capital letters. */
        static constexpr std::array<std::string_view, rows> url_keys{
            "1234567890",
            "qwertyuiop",
            "asdfghjkl-",
            "zxcvbnm/._",
        };
        static constexpr std::array<std::string_view, rows> url_capitals{
            "1234567890",
            "QWERTYUIOP",
            "ASDFGHJKL-",
            "ZXCVBNM/._",
        };
        /*
         * The **ABCÀ table**, read off the console (§7.5p, `docs/ref-osk/
         * mode-accent.png`). `a/à` replaces all forty cells with this and pressing
         * it again puts the alphabet back, so it is a toggle and not a per-letter
         * cycle — which is what an earlier note guessed it might be.
         *
         * These are UTF-8, so unlike the two tables above a row is not ten bytes
         * and cannot be indexed by column. Hence the array of cells.
         */
        static constexpr std::array<std::array<std::string_view, columns>, rows> accented{{
            {"à", "á", "â", "ã", "ä", "å", "æ", "ç", "[", "]"},
            {"è", "é", "ê", "ë", "ì", "í", "î", "ï", ";", ":"},
            {"ñ", "ò", "ó", "ô", "õ", "ö", "ø", "œ", "`", "¡"},
            {"ß", "ù", "ú", "û", "ü", "ý", "ÿ", ",", ".", "¿"},
        }};

        /*
         * The symbol palette behind `@#:`, and it is **a rule rather than a
         * table**: the 32 ASCII punctuation code points in order, seven to a row
         * (§7.5p). Generated rather than transcribed because a transcription of
         * something this mechanical is just an opportunity to typo it.
         *
         * §7.5c had this down as "a 7x7 scrolling grid whose per-cell characters
         * are in no resource". The grid is 7x7; it does not scroll; and the
         * characters were in the console all along.
         */
        static constexpr unsigned int symbol_columns = 7;
        static constexpr auto symbol_chars = []{
            std::array<char, 32> out{};
            std::size_t n = 0;
            for(char c = 0x21; c <= 0x2F; c++) { out[n++] = c; }   // ! .. /
            for(char c = 0x3A; c <= 0x40; c++) { out[n++] = c; }   // : .. @
            for(char c = 0x5B; c <= 0x60; c++) { out[n++] = c; }   // [ .. `
            for(char c = 0x7B; c <= 0x7E; c++) { out[n++] = c; }   // { .. ~
            return out;
        }();
        static constexpr unsigned int symbol_rows =
            (static_cast<unsigned int>(symbol_chars.size()) + symbol_columns - 1) / symbol_columns;

    private:
        /*
         * The function band below the grid. **Two rows of exactly ten cells**,
         * aligned to the grid's ten columns — read off Sony's own illustration of
         * the screen (`keyboard001.jpg`) and its per-key crops (`in_key_*.jpg`),
         * with the widths cross-checked against the art's single 72x54 and double
         * 144x54 keys. docs/research/PS3-XMB-REFERENCE.md §7.5c, "The function band,
         * settled".
         *
         * They are a separate band so that the 10x4 grid stays exactly the
         * firmware's table — mixing a Space key into the grid would corrupt the
         * thing this is trying to reproduce.
         */
        enum class fn {
            /* Row 1 — gold, "what characters am I entering". */
            symbol, blank_gold, accent_set, case_toggle,
            /* Row 1 — light blue, editing. */
            backspace, space, line_break,
            /* Row 2 — light blue, the cursor. */
            cursor_up, cursor_down, caret_left, caret_right,
            /* Row 2 — mint, mode and commit. */
            mini_keyboard, blank_mint, input_mode, enter,
        };

        /*
         * The console colour-codes the band, and the grouping is a real taxonomy
         * rather than decoration (§7.5c): gold for the character-set keys, blue
         * for editing, mint for mode and commit.
         */
        enum class fn_tint { gold, blue, mint };

        struct fn_key {
            fn action;
            std::string_view label;
            /* Width in grid columns. The art has double-width keys at exactly
             * 2x72 px (§7.5), so a function key is 1 or 2 cells and never a
             * fraction of one. Each band row sums to exactly `columns`. */
            unsigned int span;
            fn_tint tint;
        };
        /* Row 0 is the upper band row, row 1 the lower. */
        static const std::vector<fn_key>& function_row(unsigned int band_row);

        /* Resets the caret blink and pushes the text at `live`. Every edit goes
         * through here so none of them can forget to. */
        void edited();
        void insert(std::string_view s);
        void backspace();
        void delete_all();
        void caret_step(int by);        // whole characters, not bytes
        void caret_line(int by);
        void complete(const std::string& word);
        void copy();
        void paste();
        bool on_key(unsigned int scancode, bool down, result& out);
        /* Breaks the text into the lines the field shows. */
        void wrap(dreamrender::gui_renderer& renderer, float scale, float width);
        [[nodiscard]] std::string_view row_text(unsigned int row) const;
        /* The character under the cursor, or empty when the cursor is on a
         * function key. */
        [[nodiscard]] std::string key_at(unsigned int row, unsigned int col) const;

        /* The prediction list for what is currently being typed: the word itself
         * first, then completions in frequency order. Empty when the caret is not
         * inside a word, which is when the console shows nothing either. */
        [[nodiscard]] std::vector<std::string> candidates() const;

        bool move(action dir);

        std::string title;
        std::string text;
        bool secret = false;
        std::string stars;
        const std::string& visible_text() {
            if(!secret) { return text; }
            stars.assign(text.size(), '*');
            return stars;
        }
        std::function<void(std::string)> accept;
        std::function<void()> cancel;
        std::size_t max_length;
        /*
         * Fired on **every edit**, not just on accept. This is the half of the
         * console's behaviour that was missing: the keyboard is a window over the
         * screen that opened it, and the field underneath fills in *as you type*
         * rather than at the end. `cellOskDialog`'s separate-window mode is
         * exactly this — the input field and the key panel are two independently
         * placed windows (`CellOskDialogSeparateWindowOption`), and the field can
         * belong to the caller.
         */
        std::function<void(const std::string&)> live;

        /*
         * Where the user has dragged the window to, as a screen-fraction offset
         * from where it opens. The console lets you push the whole keyboard out of
         * the way of what you are typing into, which is the point of the field
         * being on the screen behind rather than only in the keyboard.
         *
         * **The right stick, not the left.** The left stick is aliased to the
         * d-pad and moves the key cursor; the right stick moves the window. From
         * `cellOskDialog`'s own implementation, which gates it on the caller's
         * `CELL_OSKDIALOG_NO_INPUT_ANALOG` flag — see
         * docs/research/PS3-XMB-REFERENCE.md §7.5e.
         */
        float pan_x = 0.0f;
        float pan_y = 0.0f;
        /* Current right-stick deflection, recorded by on_event and integrated by
         * tick. Not the pan itself: a held stick stops sending events. */
        float stick_x = 0.0f;
        float stick_y = 0.0f;

        /* Where the caret sits *in the text*, in bytes. Separate from the key
         * cursor: L1/R1 move this, the d-pad moves the other (§7.5c). */
        std::size_t caret = 0;
        bool marked = false;        // all of it, see select_all

        /* The key cursor. `row == rows` means the cursor is down on the
         * function band, and `col` indexes function_row() there. */
        unsigned int cursor_row = 1;
        unsigned int cursor_col = 0;

        /* The column right of the keys: the word list, then Copy and Paste. The
         * console reaches it by going right from the last key. */
        enum class side { none, list, copy, paste };
        side beside = side::none;
        unsigned int list_row = 0;
        mutable std::size_t list_size = 0;

        /* Input Mode: `a 0`, or `URL`. */
        bool url = false;

        /* The field's lines, as byte ranges of the text. It is one line high until
         * there is more to show, then grows to `most_lines`, then scrolls. */
        static constexpr std::size_t most_lines = 5;
        struct line { std::size_t from, to; };
        std::vector<line> lines{{0, 0}};
        std::string wrapped;            // what `lines` was worked out for
        float lines_shown = 1.0f;       // on its way to the number wanted
        std::size_t first_line = 0;
        std::chrono::steady_clock::time_point drawn_at{std::chrono::steady_clock::now()};
        std::chrono::steady_clock::time_point clip_asked{};
        bool clip_full = false;

        /* A real keyboard is being typed on: Enter accepts, and the arrows move
         * the caret, until the pad or an up/down arrow takes over again. */
        bool hardware = false;
        bool key_shift = false, key_ctrl = false;

        /* Where the keys were drawn, for a mouse. */
        struct hit { float x, y, w, h; side beside; unsigned int row, col; };
        std::vector<hit> hits;
        [[nodiscard]] const hit* hit_at(float x, float y) const;
        void focus(const hit& h);
        float mouse_x = -1.0f, mouse_y = -1.0f;

        bool shift = false;
        /* `a/à` — the ABCÀ table is up. Independent of `shift`: the console lets
         * neither modify the other, they simply replace the grid. */
        bool accent = false;
        /* The symbol palette, and where its own cursor is when it is open. */
        bool symbol_open = false;
        unsigned int symbol_row = 0, symbol_col = 0;

        using time_point = std::chrono::time_point<std::chrono::steady_clock>;
        time_point opened_at{std::chrono::steady_clock::now()};
        /* Drives the caret blink, and is reset on every edit so the caret is
         * solid while you type rather than blinking through it. */
        time_point last_edit{std::chrono::steady_clock::now()};
        /* For the drag's per-frame integration. */
        time_point last_tick{std::chrono::steady_clock::now()};
};

}

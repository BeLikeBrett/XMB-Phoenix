/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
 *
 * Modified by Syndromatic Ltd for OpenXMB.
 * Portions Copyright (C) 2025 Syndromatic Ltd, Kavish Krishnakumar.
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
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <array>
#include <cmath>
#include <string>
#include <tuple>
#include <string_view>
#include <vector>

export module phoenix.app:main_menu;

import :menu_base;
import dreamrender;
import glm;
import sdl2;
import vulkan_hpp;
import vma;
import phoenix.utils;
import phoenix.layout;

namespace app {

class main_menu : public action_receiver {
    public:
        main_menu(class shell* xmb);
        void preload(vk::Device device, vma::Allocator allocator, dreamrender::resource_loader& loader);
        void render(dreamrender::gui_renderer& renderer);

        result on_action(action action) override;
        /* Lands on the running game's row, wherever the cursor was left. */
        void show_running_game();
        /* One level out. False at the column. */
        bool back();
        /* The background goes soft behind anything that is open. */
        [[nodiscard]] bool wants_blur() const { return blur_wanted; }
    private:
        using time_point = std::chrono::time_point<std::chrono::system_clock>;

        class shell* xmb;

        void render_crossbar(dreamrender::gui_renderer& renderer, time_point now);
        /* The selected title's PIC1 backdrop; see the .cpp. */
        void render_backdrop(dreamrender::gui_renderer& renderer, time_point now);
        /*
         * Backdrops are loaded as the cursor nears them and dropped again: a
         * full-screen picture for each of sixty games would be most of a
         * gigabyte of video memory.
         */
        struct backdrop {
            std::filesystem::path path;
            std::unique_ptr<dreamrender::texture> texture;
            float light = 0.5f;
            float alpha = 0.0f;
            std::chrono::steady_clock::time_point last_used;
        };
        /* Drawn in order, so the one arriving is last. */
        std::vector<std::unique_ptr<backdrop>> backdrops;
        std::filesystem::path backdrop_wanted;
        std::chrono::steady_clock::time_point backdrop_wanted_since;
        std::optional<std::chrono::steady_clock::time_point> backdrop_frame;
        backdrop* load_backdrop(const std::filesystem::path& path, float light);
        static constexpr std::size_t max_backdrops = 6;
        /* None of the timing is measured; the captures are all stills. */
        static constexpr float backdrop_fade_seconds = 0.30f;
        /* The cursor has to stop on a title before its picture comes up, so that
         * running down the list does not flash one after another. */
        static constexpr float backdrop_settle_seconds = 0.12f;
        /* The one before stays until the next is ready, but not longer than this. */
        static constexpr float backdrop_linger_seconds = 0.35f;
        /*
         * The console draws PIC1 at full strength (docs/DIGITAL-GAMES.md §8), and
         * so does this unless the art is bright where the type sits on it: a PS3
         * publisher knew the menu would be there and a Steam one did not.
         */
        static constexpr float backdrop_scrim = 0.42f;
        static constexpr float backdrop_scrim_right = 0.16f;
        static constexpr float backdrop_scrim_panel = 0.72f;
        static constexpr float backdrop_light_none = 0.22f;
        static constexpr float backdrop_light_full = 0.45f;
        void render_submenu(dreamrender::gui_renderer& renderer, time_point now);

        /* Builds every column from layout::load(). Safe to call again at
         * runtime: it tears down submenu state first and keeps the highlighted
         * column by id where it still exists. */
        void build_menus(dreamrender::resource_loader& loader);
        std::unique_ptr<menu::menu> make_column(const layout::column_spec& column,
            dreamrender::resource_loader& loader);

        /* Polls the layout file's mtime and rebuilds on change. Called once per
         * frame from render(), throttled to layout_check_interval. */
        void check_layout_reload();

        dreamrender::resource_loader* loader = nullptr;
        std::vector<std::string> column_ids;
        std::optional<std::filesystem::file_time_type> layout_mtime;
        std::chrono::steady_clock::time_point last_layout_check{};
        constexpr static auto layout_check_interval = std::chrono::seconds(1);

        enum class direction {
            left,
            right,
            up,
            down
        };

        void select(int index);
        void select_menu_item(int index);
        void select_submenu_item(int index);
        bool select_relative(direction dir);
        bool activate_current(action action);

        std::vector<std::unique_ptr<menu::menu>> menus;
        int selected = 0;

        /*
         * Crossbar motion, measured off firmware 4.93's vsh.self under RPCS3.
         *
         * The console does not tween over a fixed duration. Every frame it
         * moves the rendered position a constant fraction of the *remaining*
         * distance toward the selection, which itself jumps instantly on
         * input:
         *
         *     pos += (target - pos) * k,   k = 0.2411 per frame at 60 Hz
         *
         * Captured at 165 fps with a direction held, the remaining distance
         * decays by a constant 0.759 every console frame — the signature of
         * this model and of no other. Fitted against the same step, the
         * exponential scores RMS 0.0128 where the 167 ms out-quad this
         * replaced scores 0.1115, and simulating the full eight-step slide
         * tracks the capture to within 0.024 icon pitches.
         *
         * Held direction: the console repeats after 300 ms, then every 50 ms.
         * Because the target runs ahead of a position that only ever closes a
         * fraction of the gap, the lag grows from 1.00 to 1.31 icon widths and
         * the bar visibly speeds up — a 1.3x wind-up that emerges from a
         * constant k rather than from any acceleration curve, and that a
         * per-step tween cannot produce because it restarts at zero velocity.
         *
         * Stored as a time constant so it is frame-rate independent; XMB Phoenix
         * does not run at the console's 60 Hz.
         *     tau = -1 / (60 * ln(1 - 0.2411)) = 60.4 ms
         *
         * Measurements: rpcs3-xmb/notes/xmb-scroll-timing.md.
         */
        constexpr static float scroll_time_constant = 0.0604f;

        /* Advances real_selection toward `selected`. Called once per frame. */
        void advance_crossbar(time_point now);

        /* Rendered crossbar position, in column indices. This chases the
         * selection continuously instead of being replayed from a transition
         * timestamp, which is what lets a held direction wind up rather than
         * restart from rest on every step. */
        float real_selection = 0.0f;
        std::optional<time_point> last_frame;

        /*
         * The vertical scrolls — the selected row of a column, and of an open
         * submenu — chase their target the same continuous way (by request,
         * 2026-08-16). They used to replay a fixed-duration ease from the
         * *previous* row index, so a held Up/Down snapped to each index and
         * re-eased from rest on every auto-repeat: rough, and worse the higher
         * the refresh rate. An exponential that approaches the live target from
         * wherever the row currently is winds up smoothly instead, and being
         * per-frame `dt`-based it is identical at 60 Hz and 144 Hz. Sentinels
         * mean "not placed yet", so the first paint snaps rather than sliding in
         * from row zero. */
        float real_menu_item = -1.0f;
        float real_submenu_item = -1.0f;

        int last_selected = 0;

        int last_selected_menu_item = 0;
        time_point last_selected_menu_item_transition;
        constexpr static auto transition_menu_item_duration = std::chrono::milliseconds(167);

        bool in_submenu = false;
        /* Set by activate_current when that press actually opened a submenu, so
         * handle() can play the confirm sound for it and nothing else. */
        bool entered_submenu = false;
        bool blur_wanted = false;
        menu::menu* current_submenu = nullptr;
        std::vector<menu::menu*> submenu_stack;
        /*
         * How the shell moves when something opens, all of it read frame by frame
         * off the console (docs/ANIMATIONS.md).
         *
         * `depth` is how many levels in the picture is, on its way to how many
         * levels in you are. It closes a fixed share of the gap every frame, the
         * same share as the crossbar's own slide, so opening, closing, going a
         * level deeper and changing your mind half way are all the one motion.
         * It replaces a 305/133 ms tween that only knew about the first level.
         */
        float depth = 0.0f;
        /* The open level's rows, fading in where they stand. */
        float arrival = 0.0f;
        time_point arrived_at;
        /* An option list or menu being open, for what the shell does about it. */
        float list_depth = 0.0f;
        constexpr static float list_time_constant = 0.036f;
        constexpr static auto arrival_delay = std::chrono::milliseconds(33);
        /* A level that was just left: its rows fade out in a straight line, and
         * only then is it told that it closed, because closing empties it. */
        constexpr static auto leaving_duration = std::chrono::milliseconds(172);
        menu::menu* leaving = nullptr;
        time_point left_at;
        float leaving_row = 0.0f;
        void finish_leaving();
        float leaving_strength = 1.0f;
        /* Where each level that was gone through stands, for coming back to. */
        std::vector<float> row_positions;

        [[nodiscard]] std::size_t levels() const {
            return in_submenu ? submenu_stack.size() + 1 : 0;
        }
        /* The menu shown at a level: 0 is the column on the crossbar. */
        [[nodiscard]] menu::menu* level(std::size_t i) const {
            return i == 0 ? menus[selected].get()
                : i <= submenu_stack.size() ? submenu_stack[i - 1] : current_submenu;
        }
        [[nodiscard]] float level_shift() const;
        void render_level(dreamrender::gui_renderer& renderer, const menu::menu& submenu,
            float row_at, float gone, float strength, bool message_box, bool in_message_box);
        void draw_level_marker(dreamrender::gui_renderer& renderer, float row_x, float alpha) const;
        static bool is_message_box(const menu::menu* m);

        int last_selected_submenu_item = 0;
        time_point last_selected_submenu_item_transition;
        constexpr static auto transition_submenu_item_duration = std::chrono::milliseconds(133);
};

/*
 * Crossbar and column geometry, every length a fraction of *screen height*.
 *
 * One unit is the same length in both axes: image_renderer scales x by
 * scaleX/aspect_ratio and the font renderer does the same, so a quad drawn at
 * s is s*H wide and s*H tall whatever shape the window is. Lengths that run
 * across the screen are therefore divided by the aspect ratio at the point of
 * use, not baked in here.
 *
 * The numbers come from two captures of firmware 4.93's vsh.self under RPCS3
 * (rpcs3-xmb/reference), measured with
 * tools/ps3-assets/measure-xmb.py — icon quads by correlating the console's
 * own art against the gradient-cancelled frame, type by solving Rodin's
 * advance width. The layout is resolution-independent: native 720p and native
 * 1080p captures of the same state overlay to 0.0 px.
 *
 * Where a figure here disagrees with docs/research/PS3-XMB-REFERENCE.md, the
 * disagreement and the evidence that settles it are in
 * docs/research/IMPLEMENTATION-NOTES.md. Nothing below is a fit to make our own output
 * match; each is either measured or marked as an assumption.
 */

// measured: 0.1856 H +/- 0.0007, docs/research/IMPLEMENTATION-BRIEF.md "The numbers" / §6.2a
constexpr float crossbar_pitch = 0.1856f;

/* measured: the *unselected* category icons' centre line, 193/720 — five ink
 * centres across two captures span 192.5 to 194.5. A centre, not a top edge:
 * the selected icon is drawn larger and is placed against the same line. */
constexpr float crossbar_y = 0.2681f;

/* measured: the selected icon does not sit on that line, it rides 7 px above
 * it. The same art (tex_sysconf) has its ink centre at 192.5 unselected and
 * 186.0 selected, on two captures, which rules out an artefact of the art. It
 * is a plain offset — neither top nor bottom edge lines up. */
constexpr float category_selected_rise = 0.0097f;

/* measured: the gap either side of the selected column is wider than the
 * pitch — 141.5 px against 133.7 measured directly, and 1.055x / 1.059x by
 * two other captures. This was open question 4 in the reference; three
 * measurements agree, so it is implemented. */
constexpr float crossbar_gap_factor = 1.057f;

/* measured: 81.1 px @720p, 13 unselected icons across two captures, template
 * correlation 0.86-0.97 with a sharp peak. §6.2's 0.0930 H does not reproduce
 * by the method §10.2 documents — see docs/research/IMPLEMENTATION-NOTES.md. */
constexpr float category_icon_size = 0.1126f;
/* measured: 116-118 px @720p on both captures, i.e. 1.44x the unselected quad.
 * That the selected category is drawn larger at all is the structural point;
 * one base_size for every column can never match a capture. */
constexpr float category_icon_size_selected = 0.1618f;

/*
 * Category icons are glass on the console, not paint. Solving
 * rendered = white*a + background*(1-a) over the glyph core gives a ~= 0.20
 * unselected (0.196, 0.196, 0.205, 0.117 across two captures) and ~= 0.28
 * selected. docs/research/RESEARCH.md's long-standing 0.59 is far too high: at 0.59 an
 * icon reads as a solid white sticker, where at 0.20 it takes its colour from
 * whatever is behind it, which over a moving wave is the shifting glassy look
 * the console has.
 *
 * Alpha and tint are entangled, so this measures their product. The honest
 * statement is "the result equals compositing white at 0.20 over the
 * background", not that the firmware sets alpha 0.20 on pure white.
 *
 * The label is *not* dimmed with them.
 *
 * PlayStation Network is the exception and is special-cased in the firmware
 * too — it is a solid blue disc at full opacity, and it is the one column with
 * no icon_* theme slot (§7.3), so a theme cannot restyle it either.
 */
constexpr float category_icon_alpha = 0.506f;
/*
 * Raised on the author's call, 2026-08-15, in steps: 0.20 -> 0.23 -> 0.265 -> 0.40
 * -> 0.46 -> 0.506 unselected, 0.28 -> ... -> 0.638 -> 0.702 selected. The
 * measurement above stands and
 * is why the ratio between the two is preserved rather than each being nudged
 * separately; this is a deliberate divergence for legibility over this fork's
 * brighter wave, not a correction to §6.2b.
 */
/* The selected icon is drawn a little more solid than its neighbours. */
constexpr float category_icon_alpha_selected = 0.702f;

/* measured: the selected category's label cap sits 35 px below the icon centre
 * at 720p. draw_text's y is the cap top for Rodin, whose hhea ascent and cap
 * height are both 780/1000 em. */
constexpr float category_label_gap = 0.0486f;

/*
 * The vertical column.
 *
 * The column hangs off the selected category and shares its centre line: the
 * bar's selected slot measured x=377.5 and the row icons x=375.5, two pixels
 * apart at 720p, so one constant serves both and they cannot drift.
 */
constexpr float column_x = 0.5215f;          // measured: 375.5/720
constexpr float row_label_x = 0.1090f;       // measured: 454-375.5 = 78.5 px, from column_x

// measured: 53.5 px @720p, five gaps on the Settings column; confirmed three times
constexpr float row_pitch = 0.0743f;

/* measured: 0.0715-0.0792 H across five measurements in two sessions, centre
 * ~0.0755; using 0.0764. Mine are Video, Music and Chat Settings
 * template-matched against their own art from explore_category_sysconf
 * (57, 53, 55 px @720p, correlation 0.93-0.97). This closes an open question in
 * the reference, which had only ink extents.
 *
 * Re-measured after the research session found that both matchers in use
 * subtracted the search window's mean once and reused it for every candidate
 * patch, instead of subtracting each patch's own mean. That is not normalised
 * cross-correlation and it biases the peak low, which is the direction its
 * errors went. These are from a corrected matcher; the category quads below
 * came back within a pixel of their old values under the same correction, so
 * only the row figures moved. */
constexpr float row_icon_size = 0.0764f;
/* measured: 127 px @720p, the selected Game Settings row, correlation 0.88.
 * 2.31x the unselected quad. The biased matcher put this at 118 px / 0.82. */
constexpr float row_icon_size_selected = 0.1764f;

/*
 * The Friend row's status badge (docs/research/BRIEF-friend-row.md).
 *
 * **Size: measured against the Online ID's cap height**, which is the one thing
 * in these photographs this fork already has a hard number for. On
 * `hw-focused-card-comment-game.png` the badge and the name's caps both measure
 * 33 px; the brief's eyeball put the badge at 1.1x the cap. 1.05 splits them.
 * Cross-checks agree: the badge is 0.12 to 0.143 of the card's height across
 * three photographs, and 1.05 caps is 0.126 of it.
 *
 * This **replaces** an earlier reading that the badge is drawn at its own native
 * pixel size, 28/720 of screen height. That was reasonable — the XMB's internal
 * frame is 1280x720 and firmware art is authored in those pixels — but it draws
 * the badge half again too big, which is what a fresh pair of eyes saw
 * immediately (2026-08-15) and what three photographs then confirmed. The
 * firmware evidently does not draw this art 1:1.
 *
 * The badge is **one size on every row**, focused or not: on
 * `hw-focused-card-orange.png` the focused row's badge measures 21 px and an
 * unfocused one 20. So it is a fraction of screen height rather than of the
 * row's icon, and the 38x24 controller keeps its own shape at the same scale as
 * the 28x28 discs.
 */
constexpr float badge_size = 1.05f*0.780f*0.0292f;   // 1.05 x cap_height x row_label_size
constexpr float badge_scale = badge_size/28.0f;      // per pixel of the 28x28 art

/*
 * Placement: **immediately left of the Online ID**, vertically centred on the
 * name's cap height. Confirmed by the console — it is what Sony's screenshot
 * shows — where it started life as the author's design decision (2026-08-15), the
 * firmware itself carrying no geometry for it at all.
 *
 * The gap to the name is 12 px against a 230 px card on
 * `hw-focused-card-comment-game.png`, i.e. 0.36 of the badge's own height. It
 * was 12 px at the old, larger scale by choice, and the measurement has now
 * overtaken the choice.
 */
constexpr float badge_gap = 0.36f*badge_size;

/*
 * **Clearance from the avatar**, and the reason a focused Friend row's text sits
 * further right than an unfocused one's.
 *
 * The console keeps a constant gap between the avatar's right edge and the
 * badge, and lets the Online ID follow the badge — it does not hold the label on
 * a fixed line. `hw-focused-card-orange.png` shows both states in one frame: the
 * avatar's right edge moves 133 -> 174 px between an unfocused row and the
 * focused one (+41) and the badge moves 152 -> 196 (+44), leaving 18.7 px of gap
 * unfocused and 22 px focused. ~20 px at that frame's scale is 0.0186 H.
 *
 * This fork holds row_label_x fixed, which is measured and is left alone, so the
 * rule is applied as a **floor**: the badge sits at its measured place beside the
 * Online ID *or* this far right of the avatar, whichever is further right, and
 * the name, the second line and the comment balloon all move with it. On an
 * unfocused row the floor never binds and nothing moves; on the focused row the
 * avatar is 2.31x and it does, which is what stops a badge from being drawn on
 * top of a Friend's face.
 */
constexpr float badge_avatar_clearance = 0.0186f;

/*
 * The focused Friend row's card (docs/research/BRIEF-friend-row.md, "FINAL SPEC").
 *
 * The console draws a glossy, theme-coloured, rounded card behind the *selected*
 * Friend row and behind no other. Unfocused rows have no card at all — the wave
 * shows through, as it does behind every other row in the shell.
 *
 * **These figures come from photographs of real hardware**, not from the
 * firmware: `~/Pictures/ps3-reference/hw-focused-card-orange.png` (a whole
 * column, card 803x175 px), `hw-focused-card-comment-game.png` (1063x230) and
 * `hw-focused-card-closeup.png` (~1290x285). Three cards on three consoles
 * wearing three theme colours. A photograph of a screen is a soft ruler, so
 * everything here is a *ratio* between things in the same frame — which survives
 * the photograph's scale, tilt and white balance — and nothing is quoted tighter
 * than the evidence supports.
 *
 * The card is sized from the avatar rather than from the screen, because the
 * avatar is the one thing in it this fork already has a measured size for.
 * **A caveat worth stating:** scaled by either landmark that can be checked
 * against our own constants (the unfocused row pitch in one photograph, the
 * Online ID's cap height in another), the console's *focused* Friend avatar
 * comes out at ~0.15 H, where this fork draws the selected row's icon at
 * row_icon_size_selected = 0.1764 H. The card follows our avatar, so it is
 * correctly proportioned to the row it decorates but sits ~18% larger on screen
 * than the console's. Whether the Friends column enlarges its selected avatar
 * less than the crossbar's other columns do is an open question, and it belongs
 * to the row geometry rather than to the card.
 */
constexpr float friend_card_avatar_fraction = 0.93f;  // measured: 0.95, 0.92 on two cards
constexpr float friend_card_aspect = 4.6f;            // measured: 4.59, 4.62, 4.53
/* The avatar is inset from the card's left edge by this much of the card's
 * height; the card is centred on the row's own centre line, which the photographs
 * confirm — the Online ID's cap centre lands at 0.498 of the card's height. */
constexpr float friend_card_avatar_inset = 0.035f;    // measured: 0.034, 0.040
/* measured off the top-right and bottom-right corners of the orange card:
 * 14 px and 18 px of run on a 175 px card. */
constexpr float friend_card_corner_radius = 0.09f;

/*
 * The gloss. Sampling a clean column of the orange card and solving each row for
 * "the theme colour mixed with this much white" gives 0.47 at the top edge,
 * 0.34 a quarter down, 0.19 at halfway and 0.0 from about 0.55 down — a ramp
 * over the top half and flat theme colour below it, not a gradient across the
 * whole card. The red and blue channels agree to 0.01 where neither is clipped.
 */
constexpr float friend_card_gloss = 0.48f;
constexpr float friend_card_gloss_end = 0.55f;

/*
 * The rim. The closeup photograph shows a lighter line around the card about
 * 4 px wide on a 285 px card, which is where the thickness comes from. Its
 * *colour* is **a choice**: in that frame the card's own blue channel is clipped
 * at 255, so the photograph cannot say how much lighter the rim is, and on the
 * orange card the fill's glossy top is already lighter than any rim would be.
 * A third of the way to white is picked to read as an edge without becoming a
 * second colour.
 */
constexpr float friend_card_border = 0.015f;
constexpr float friend_card_border_gloss = 0.30f;

/*
 * The comment balloon, drawn for the focused row only and only when the Friend
 * has a comment. All of these are fractions of the card's height, measured on
 * `hw-focused-card-comment-game.png` (card 1063x230, balloon body 591x59).
 *
 * The balloon's left edge lands on the status badge's left edge — 508 against
 * 506 px there, and 258 against 250 on a second console — so it is placed from
 * the badge rather than from the name, and its tail, which sits near the left of
 * the art, comes down on the badge. That is what the balloon points at.
 *
 * **Its width does not follow the text.** In that frame the balloon is 591 px
 * wide for 181 px of comment, with 19 px of padding on the left and 391 px of
 * empty white on the right, so it is a fixed plate rather than a fitted one. One
 * comment on one console cannot rule out a *minimum* width that a longer comment
 * would exceed, so the row clips its text to the balloon instead of stretching
 * to fit: an unsourced clip is recoverable, an unsourced stretch is not.
 */
constexpr float friend_balloon_width = 2.57f;
constexpr float friend_balloon_body = 0.257f;
/* The body's bottom edge above the row's centre line; the tail hangs below it,
 * pointing down at the badge. */
constexpr float friend_balloon_rise = 0.196f;
constexpr float friend_balloon_text_inset = 0.083f;  // measured: 19 px of 230

/*
 * `item_tex_CardBallon` is 120x66 and is **not** drawn by stretching the whole
 * texture. The console's balloon keeps a crisp rounded corner at each end and a
 * tail that stays near the left however wide the plate is — on one console the
 * body is stretched 5.3x and the tail is still 20 px from the left edge, which a
 * uniform stretch cannot do. So it is drawn as three slices: the left cap and
 * the right cap at their own scale, and the middle filled from a single uniform
 * column of the art, each clipped to its own band.
 *
 * The art's layout, read off the decoded PNG: an opaque body in cols 1-113 and
 * rows 1-46, the tail in cols 14-30 below it, and a soft drop shadow reaching
 * cols 114-119 and row 65. The caps take 44 px each, which is past the tail and
 * past both corners.
 */
constexpr float balloon_art_w = 120.0f;
constexpr float balloon_art_h = 66.0f;
constexpr float balloon_body_x = 1.0f;
constexpr float balloon_body_y = 1.0f;
constexpr float balloon_body_w = 113.0f;
constexpr float balloon_body_h = 46.0f;
constexpr float balloon_cap = 44.0f;
constexpr float balloon_middle_col = 60.0f;

/*
 * The frame around a Friend's picture. Every avatar on the console sits in a
 * thin, brightly coloured rounded frame; *which* colour is friends_menu.cpp's
 * business, because nothing sources it and the choice belongs with the row. Only
 * the shape is here, with the rest of the column's geometry.
 *
 * The ring measures about 3 px around an 80 px avatar on
 * `hw-focused-card-orange.png`, i.e. 0.0375 of the picture, and that measurement
 * is what the thickness is now set from. It was drawn at 0.055 for a while on the
 * theory that a heavier line reads better at a distance; on screen it read as a
 * band rather than a frame and ate an eighth of the picture's width between the
 * two sides, so the measured number wins (2026-08-15).
 *
 * **The rules the picture and its outline obey, so every row looks the same:**
 *
 *  1. The frame's slot is a **true square** — `friend_avatar_fit` of the row's
 *     icon quad, the same length in both axes on screen whatever the window's
 *     shape.
 *  2. The **outline is that square exactly**. It is never inset, never outset, so
 *     it cannot drift out of register with the block everything else is placed
 *     from.
 *  3. The picture sits **inside** the outline rather than under it — see
 *     `friend_picture_size` in main_menu.cpp. The frame is a rounded shape and a
 *     photograph is not, so a picture filling the square edge to edge pushed its
 *     four square corners out past the frame's curves while the frame covered the
 *     middle of each edge. Shrinking the picture until its corners meet the
 *     frame's inner curve fixes both at once: nothing of the picture is hidden,
 *     and nothing of it escapes.
 *  4. The picture keeps its own aspect and is centred, so a non-square provider
 *     image is letterboxed inside the slot rather than stretched.
 *  5. Every *visible* outline is the same size, because the only rows that draw
 *     one are the unfocused ones, and every unfocused row's square is identical.
 *
 * One consequence worth knowing rather than hiding: the console's stock account
 * icons are transparent-background art in three different silhouettes — a
 * circle, a floating figure, a rounded square — so inside a square outline they
 * fill differently from one another. That is the art, not the layout; anything
 * full-bleed fills the square exactly.
 *
 * **The corners are square, and there is a hard reason they have to be.** The
 * outline is one filled rounded shape drawn four times, each clipped to one band
 * of itself, because nothing here subtracts one shape from another — so the
 * line's *outer* edge is rounded by this radius while its *inner* edge is the
 * clip, which is a sharp rectangle. Along the diagonal the rounded outer edge
 * starts r(sqrt2-1) from the corner and the sharp inner edge ends b*sqrt2 from
 * it, so the line's width at the corner is `b*sqrt2 - r*(sqrt2-1)`: it equals
 * the edge width when r = b, and thins as r grows past it. At r = 0.10 with a
 * line 0.0375 thick it came out at a third of its width and read as four holes
 * in the frame (2026-08-15). **Keep r <= avatar_frame_thickness or the
 * corners pinch.** Zero is the value that also lets a square picture meet the
 * line all the way round with no gap at all, which is why it is the one here.
 */
constexpr float avatar_frame_radius = 0.0f;     // of the frame's height; see above

/*
 * ...and the framed block is a little smaller than the row's icon quad, because
 * that quad does not fit the column.
 *
 * row_icon_size (0.0764 H) is *larger* than row_pitch (0.0743 H), so unframed
 * avatars in this column already overlap by 3 px and a frame turns the overlap
 * into one continuous painted strip. The console's own Friends column has a
 * clear gap: `hw-focused-card-orange.png` measures a 75 px avatar on an 80 px
 * pitch, i.e. 0.94 of the pitch.
 *
 * row_icon_size is not touched — it is measured, it serves every column, and it
 * was template-matched against category art that carries its own transparent
 * margin, which is the likeliest reason it comes out bigger than the pitch. A
 * Friend's picture has no such margin once the asset script has trimmed it, so
 * this column alone scales its avatar block to what the console shows:
 *
 *     0.94 x row_pitch / row_icon_size
 *
 * As a bonus, it lands the *selected* avatar on 0.161 H, where the console's own
 * focused Friend avatar measures ~0.15 H by two independent landmarks — closer
 * than the unscaled quad's 0.1764 H. The card follows the block, so the card's
 * measured proportions are unaffected.
 */
constexpr float friend_avatar_fit = 0.94f*row_pitch/row_icon_size;

/*
 * The outline's thickness — **one thickness on every row**, like the badge, and
 * for the same reason: the console's frames measure about 3 px whether the row
 * is focused or not, on avatars of 75 px and 165 px. Drawn as a fraction of the
 * avatar it would double on the selected row and stop looking like the same
 * frame. 0.0375 of an unfocused block — the console's own ratio — is where it is
 * set from.
 */
constexpr float avatar_frame_thickness = 0.0375f*row_icon_size*friend_avatar_fit;

/*
 * The crossbar interrupts the column, so the rows either side of it are pushed
 * out further than the pitch. All three gaps are measured rather than derived,
 * because no model tried here reproduces them from the pitch and the icon size.
 */
constexpr float row_gap_selected = 0.1944f;  // measured: bar centre -> selected row, 140 px
constexpr float row_gap_below = 0.1667f;     // measured: selected row -> the next one, 120 px
constexpr float row_gap_above = 0.1560f;     // measured: bar centre -> the row above it, 112.5 px

/*
 * Type, as em sizes in fractions of screen height.
 *
 * measured: every row label on both captures solves to 21 px @720p, and the
 * *selected* row's label solves to 21 px as well. The console does not enlarge
 * it — it draws it white with a glow where the others are grey. §5.4's 27 px /
 * 1.227x is a mis-measurement; see docs/research/IMPLEMENTATION-NOTES.md for the crops.
 */
constexpr float row_label_alpha = 0.32f;     // unselected; blended in linear light
constexpr float row_label_size = 0.0292f;    // measured: 21 px @720p
constexpr float row_subtitle_size = 0.0167f; // measured: 12 px @720p, selected row only

/*
 * The format plate at the right of a game row's subtitle line, measured off the
 * 4K reference (docs/DIGITAL-GAMES.md §11). Its right edge is a fixed column on
 * the console, not a margin from the text beside it.
 */
/*
 * Where a folder row's inset art sits inside the firmware's folder frame,
 * measured off the 4K reference (docs/DIGITAL-GAMES.md §14): the art is just
 * inside the rim at the sides and bottom, and clear of the tab at the top.
 */
/*
 * **A folder row, measured off the real console** — `ps3-folder-2-titles-4k.png`
 * in ~/Pictures/ps3-reference, at 3840x2160:
 *
 *     silver frame   391 x 264   aspect 1.4811
 *     art inside     376 x 207   aspect 1.8164  (a game tile's own aspect)
 *
 * The frame is drawn around the art, 1/0.9616 wider and proportionally taller,
 * with the extra height going to the tab above. The whole is smaller than a game
 * tile, which is 640x352 on the same scale: see game_folder_size_selected.
 */
constexpr float folder_frame_aspect = 1.4811f;
constexpr float folder_art_width    = 0.9616f;   // art / frame width
constexpr float folder_art_height   = 0.7841f;   // art / frame height
constexpr float folder_art_dy       = 0.0549f;   // art centre below frame centre

constexpr float row_badge_right = 2515.0f/3840.0f;
constexpr float row_badge_width = 158.0f/2160.0f;
constexpr float row_badge_height = 37.0f/2160.0f;
constexpr float row_badge_top = 64.0f/2160.0f;    // below the title's cap line
constexpr float row_badge_pad = 22.0f/2160.0f;
constexpr float row_badge_size = 0.0148f;
constexpr float row_subtitle_gap = 0.0306f;  // measured: 22 px cap-top to cap-top
constexpr float category_label_size = 0.0194f; // measured: 13-15 px @720p on two captures

/*
 * Settings rows and their option lists (§7.3c, filmed on the console
 * 2026-08-14; every figure below at 720p internal, i.e. a 1280x720 frame).
 *
 * These are fractions of screen *width*, not height, because that is what was
 * measured: the console's layout is resolution-independent but not
 * aspect-independent, and both figures were read off a 16:9 frame.
 *
 * A setting's row is two columns -- icon, label and subtitle on the left, the
 * setting's current value on the right -- and activating it opens the option
 * list under the *value*, not under the label.
 */
constexpr float setting_label_x = 0.3273f;   // measured: 419/1280 W
constexpr float option_column_x = 0.6648f;   // measured: 851/1280 W; value and list share it

/*
 * measured: 27 px @720p. This is almost exactly half the 0.0743 H settings row
 * pitch above (0.0375 against 0.0372, ~1%), but the two were measured
 * independently and neither is derived from the other.
 */
constexpr float option_row_pitch = 0.0372f;

/*
 * Opening a submenu slides the parent column left and dims it to a ghost. The
 * distance is measured: the Settings toolbox icon moves from x 565 to x 300 at
 * 1080p (§7.3c), i.e. 0.2943 W -> 0.1563 W. The start agrees with column_x
 * (0.5215 H = 0.2933 W) to a pixel, which is the cross-check that this is the
 * same landmark. Stored as a delta in height units for the crossbar's own
 * coordinate system, at 16:9: (0.2943 - 0.1563) * 16/9.
 */
constexpr float submenu_column_shift = 0.2453f;
/* The Game column goes further, its tiles being wider: 505 -> 145 px of 1920,
 * tracked over the recording of a folder opening (docs/ANIMATIONS.md). */
constexpr float submenu_column_shift_game = 0.3333f;

/*
 * What you came through moves left by that much and keeps its size. Everything
 * else in the picture drops back: it shrinks to this about the middle of the
 * screen, and slides less, which is what gives the shell its depth. As a share
 * of the column's own shift: rows 189 px of 360, categories 139.
 */
constexpr float recede_scale = 0.926f;
constexpr float recede_row_slide = 0.525f;
constexpr float recede_category_slide = 0.386f;
constexpr float recede_category_rise = 0.0055f;
/* The row you came through ends at this strength, from the same recording. */
constexpr float opened_row_alpha = 0.68f;

/*
 * With an option menu up, the row it belongs to comes forward and its title makes
 * room; the rest drops back about that row. Measured on a console's Game column.
 */
constexpr float list_row_growth = 0.36f;
constexpr float list_label_shift = 0.0542f;
constexpr float list_recede_scale = 0.956f;
constexpr float list_neighbour_shift = 0.018f;
constexpr float list_category_alpha = 0.28f;
constexpr float list_row_alpha = 0.47f;

/* The console mixes colours as they are shown; this shell mixes light. A fade of
 * light things over the wave has to be bent by this much to look the same. */
inline float shown_alpha(float a) { return std::pow(std::clamp(a, 0.0f, 1.0f), 1.5f); }

/*
 * A submenu row's label is the *same size* as a crossbar row's — 10.77 px of
 * advance per character at 720p on both, identical to two decimals by §5.4's
 * method (§7.3c). A submenu is the same list at the same size, moved; it is not
 * typeset smaller. So submenu rows use row_label_size above, unscaled.
 *
 * An option list's entries are smaller, at 0.7-0.8x the row label — 8.56 and
 * 7.58 px per character for *Normal* and *Full Screen*. That is deliberately a
 * range and not a number: two strings of different letter composition disagree,
 * so neither pins it. 0.75 is a range-derived choice, not a measurement.
 */
constexpr float option_label_size = 0.75f*row_label_size;

/*
 * The row's value, weaker still: one short string (*Off*) at 5.78 px per
 * character, i.e. 0.537x the row label. The same ratio method puts the subtitle
 * at 0.577x against the 0.572x measured directly for it, which is the only
 * check available that the method transfers — so this is derived, on one
 * string, and should be re-measured before anything is built on it.
 */
constexpr float row_value_size = 0.537f*row_label_size;

/*
 * What a parent column's rows fade to once you are inside one of them.
 *
 * the author's call, 2026-08-15, and deliberately not the console's own value: the
 * console ghosts these against the Classic theme's near-black field, where a
 * pale translucent shape reads perfectly, and the same treatment over this
 * fork's bright wave washes out to nothing. Tinting dark instead of light keeps
 * the silhouettes legible over the wave's light bands, which is the property
 * the console's own ghosts have against their background.
 *
 * The RGB darkens the art and the alpha thins it; both multiply what the icon
 * already carries.
 */
constexpr glm::vec4 row_ghost_colour{0.25f, 0.25f, 0.28f, 0.55f};

/*
 * measured: inside a list the selected option peaks at 183 against 160 for the
 * others -- a far smaller contrast than the ~2x between setting rows, because
 * within a list the glow does the work rather than brightness. Expressed
 * relative to the selected option, which is drawn white.
 */
constexpr float option_alpha = 160.0f/183.0f;

/*
 * The plate an option list sits on.
 *
 * Sourced from a hardware photograph of the console's Account Management row
 * with its △ list open (2026-08-16): the list is not naked text over the
 * wave, it sits inside a **translucent panel filling the right-hand band of the
 * screen, top edge to bottom edge**, with a brighter hairline down its left
 * side. The photo puts that edge at ~0.68 W, which lands just left of
 * option_column_x — the panel is anchored to the option column, with the labels
 * inset a little from its edge, and that is how it is expressed here so the two
 * cannot drift apart.
 *
 * This supersedes the earlier reading in §7.3c that a list is drawn inline over
 * the shell with no plate. That was inferred from a 720p capture where the
 * panel's wash is nearly invisible against a pale background; the photograph is
 * direct evidence and outranks it (docs/research/RESEARCH.md §8).
 *
 * The plate is **frosted glass**: the background behind it is really blurred,
 * through shell::request_blur_region, and this colour is only the tint laid
 * over the blur. So the alpha here is low — it is a wash on top of a blur, not
 * a wash standing in for one.
 *
 * A deliberate divergence, on the author's call (2026-08-16). §7.3c measured the
 * console with a list open and found *no* blur — edge energy against contrast²
 * unchanged from baseline — so the hardware composites a flat translucent
 * plate. The glass reads better on a 1440p panel than the console's flat wash
 * does, and this fork would rather look right than match a measurement. Noted
 * here so nobody "fixes" it back.
 */
constexpr float option_panel_inset = 0.0200f;   // labels sit this far in from the edge
constexpr float option_panel_x = option_column_x - option_panel_inset;
constexpr glm::vec4 option_panel_colour{0.87f, 0.89f, 0.93f, 0.10f};
constexpr glm::vec4 option_panel_edge_colour{1.0f, 1.0f, 1.0f, 0.30f};
constexpr float option_panel_edge_w = 0.0012f;
/* Across the panel, from its left edge: how strong the tint is. Read off a
 * console's option menu, as light added to the background. */
constexpr float option_panel_slide = 0.0094f;     // 12 px of 1280 to the right of its place
struct panel_stop { float x, alpha; };
constexpr std::array<panel_stop, 12> option_panel_falloff{{
    {0.0000f, 0.0550f},
    {0.0086f, 0.0700f},
    {0.0211f, 0.0985f},
    {0.0461f, 0.0925f},
    {0.0711f, 0.0820f},
    {0.0961f, 0.0610f},
    {0.1211f, 0.0475f},
    {0.1461f, 0.0290f},
    {0.1586f, 0.0180f},
    {0.1711f, 0.0106f},
    {0.1836f, 0.0050f},
    {0.2023f, 0.0000f},
}};

/*
 * The button-prompt row's left edge and baseline; see shell::render_controller_buttons
 * and docs/research/BRIEF-prompt-row.md. Named here because the option list has to stop
 * short of it.
 */
constexpr float button_row_x = 0.05f;
constexpr float button_row_y = 0.833f;

/*
 * draw_text's `scale` is one line height in NDC, and NDC spans 2 across the
 * screen, so a scale of s draws one line height at s/2 of screen height. Rodin
 * puts its line height at 1.035 em (hhea 780/-193 plus 62 of line gap, upem
 * 1000), so an em of `em` fractions of screen height is:
 */
constexpr float text_scale(float em) { return 2.0f * 1.035f * em; }

/*
 * The aspect a PS3 game tile is drawn at, width over height.
 *
 * Measured off the firmware: `game_tex_default_ps3` in
 * explore_category_game.rco is 232x128 = 1.8125, and every digital title's
 * ICON0.PNG is 320x176 = 1.818. The same ratio, from two independent places.
 */
constexpr float ps3_game_icon_aspect = 1.8182f;

/*
 * How big, and where. ICON0 is drawn at exactly its own 320x176 on a 1080-line
 * screen when it is selected and at 146x80 when it is not, by matching
 * Minecraft's own ICON0 against the capture (correlation 0.948, sharp peak) and
 * reading the edges off `ps3-two-games-flat-4k.png`. That is smaller than a
 * settings row's icon quad, and the title sits further from it.
 */
constexpr float game_tile_size          = 80.0f/1080.0f;
constexpr float game_tile_size_selected = 176.0f/1080.0f;
constexpr float game_tile_drop          = 11.0f/2160.0f;   // selected centre, 1010 of 2160
constexpr float game_label_gap          = 69.0f/2160.0f;   // tile's right edge to the title
/* A folder's frame, 391x264 on a 2160-line capture; the other size is by the
 * same proportion as a tile's. */
constexpr float game_folder_size_selected = 264.0f/2160.0f;
constexpr float game_folder_size          = game_folder_size_selected*80.0f/176.0f;
/* The folders of Photo, Music and Video, all three as tall as each other: 0.0655 and
 * 0.1165 of the screen on film of real consoles (docs/MEDIA.md). Their art is 178 lines
 * high, the folder in it 133. */
constexpr float media_folder_size_selected = 0.1165f*178.0f/133.0f;
constexpr float media_folder_size          = 0.0655f*178.0f/133.0f;
/* The firmware's folder frame, `item_tex_plain_folder` cropped to its own
 * bounds: 195x133. Taller than a game tile because of the tab. */
constexpr float ps3_folder_icon_aspect = 1.4662f;

/* Rodin's cap height, 780/1000 em (§5.1). draw_text's y is the cap top, so
 * centring a label on a row costs half of this. */
constexpr float cap_height = 0.780f;

/* Position easing: fast departure, gentle settle. RetroArch's XMB_EASING_XY. */
constexpr float ease_out_quad(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * (2.0f - t);
}

/* Symmetric ease in *and* out — soft at both ends. Used to scroll an overlong
 * comment so it eases away from a dwell and eases into the next one, never
 * starting or stopping with a jerk. */
constexpr float smoothstep01(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return t * t * (3.0f - 2.0f * t);
}

/* Fade easing, which holds full brightness longer than a quad would.
 * RetroArch's XMB_EASING_ALPHA. */
inline float ease_out_circ(float t) {
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return std::sqrt(1.0f - (t - 1.0f) * (t - 1.0f));
}

/*
 * Centre of the row `k` rows from the selection, in screen-height units.
 *
 * The crossbar interrupts the column, so the rows either side of the selection
 * sit further out than the pitch — 140 px down to the selected row, 120 px on
 * to the next, 112.5 px up to the one above the bar. Piecewise linear so all
 * three measured gaps are exact at rest and nothing jumps while `k` is moving.
 *
 * A submenu's rows sit on the same lines: §7.6 records that the 0.0743 H pitch
 * measured on the Settings column and the 0.0735 H recorded for submenu rows
 * are the same figure, and §7.3c has the submenu taking the column's place
 * rather than opening its own geometry.
 */
constexpr float row_center_y(float k) {
    const float selected = crossbar_y + row_gap_selected;
    const float above = crossbar_y - row_gap_above;
    if(k >= 1.0f)  return selected + row_gap_below + (k - 1.0f)*row_pitch;
    if(k >= 0.0f)  return selected + k*row_gap_below;
    if(k >= -1.0f) return selected - k*(above - selected);
    return above + (k + 1.0f)*row_pitch;
}

/*
 * The selected row's title is white in a wide, soft white glow; the console's
 * does not pulse. On the captures (2160 lines) the light is strongest against
 * the letters and melts away over 26 lines. The rings are for a GPU that cannot
 * blur it.
 */
inline void draw_glowing_text(dreamrender::gui_renderer& renderer, std::string_view text,
    float x, float y, float scale, float strength)
{
    if(strength <= 0.0f || renderer.draw_text_glow(text, x, y, scale, glm::vec4(1.0f, 1.0f, 1.0f, strength), 26.0f/2160.0f)) {
        return;
    }
    struct ring { float radius; int copies; float alpha; };
    constexpr std::array rings{
        ring{3.0f, 8, 0.022f}, ring{6.0f, 10, 0.020f}, ring{10.0f, 12, 0.013f}, ring{14.0f, 14, 0.007f},
    };
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    for(const auto& r : rings) {
        for(int i = 0; i < r.copies; i++) {
            const float a = 6.2831853f*(static_cast<float>(i) + 0.5f)/static_cast<float>(r.copies);
            renderer.draw_text(text, x + r.radius/2160.0f*std::cos(a)/aspect, y + r.radius/2160.0f*std::sin(a),
                scale, glm::vec4(1.0f, 1.0f, 1.0f, r.alpha*strength));
        }
    }
}

/* The dark, soft shadow under every other piece of type, down and to the right. */
inline void draw_text_shadow(dreamrender::gui_renderer& renderer, std::string_view text,
    float x, float y, float scale, float strength, bool centered = false)
{
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    for(const auto& [ox, oy, a] : std::array<std::tuple<float, float, float>, 5>{{
        {3.0f, 4.0f, 0.26f}, {6.0f, 6.0f, 0.14f}, {1.0f, 6.0f, 0.12f}, {7.0f, 2.0f, 0.12f}, {4.0f, 9.0f, 0.08f}}})
    {
        renderer.draw_text(text, x + ox/2160.0f/aspect, y + oy/2160.0f, scale,
            glm::vec4(0.0f, 0.0f, 0.0f, a*strength), centered);
    }
}

}

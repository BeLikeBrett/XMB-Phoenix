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

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <functional>
#include <fstream>
#include <ranges>
#include <string>
#include <array>
#include <string_view>
#include <utility>
#include <vector>

#include <SDL2/SDL_clipboard.h>
#include <SDL2/SDL_stdinc.h>

module phoenix.app;
import :osk_overlay;
import :main_menu; // cap_height and text_scale, shared with the rest of the shell

import spdlog;
import dreamrender;
import glm;
import phoenix.utils;

namespace app {

namespace {

/*
 * The window, measured from the art and expressed against a 1280x720 frame —
 * which is what §7.5's pixel figures are in. x and width are fractions of
 * screen *width*, y and height fractions of screen *height*, the same
 * convention gui_renderer::draw_rect uses everywhere else in this shell.
 *
 * The five row heights are the console's own `tbase<row>x<col>` texture heights
 * and they sum to its 512 px window exactly, so they are kept as five separate
 * constants rather than one total that would let them drift.
 */
/*
 * **The art's pixel figures are texture sizes, and the console draws the window
 * smaller than them.** This is the correction that made the keyboard stop looking
 * oversized: everything §7.5 measures — a 72x54 key, a 512 px window — is the size
 * of the *source texture*, and the OSK is composited at a uniform scale below 1.
 *
 * Measured off a real capture of the OSK at 1280x720 (the user-name field, via
 * `rpcs3-xmb/osk/oskrun.sh`, frame `OSK-REAL.png`):
 *
 *      window on screen        622 x 334 px      centred, to the pixel
 *      622 / 954 texture px  = 0.6520
 *      334 / 512 texture px  = 0.6523
 *
 * The same number both ways, from two independent dimensions, which is what makes
 * it a scale and not a coincidence — and note the height only agrees against
 * **512**, the single-line window, which is what a user-name field uses. The
 * message OSK is the 559 px three-line variant (row 1 below), so it comes out at
 * 559 x 0.652 = 365 px tall.
 *
 * Cross-checks at this scale, against the same capture:
 *
 *      key pitch          72 x 0.652 =  47   measured  47.3
 *      grid + left cap   730 x 0.652 = 476   measured 483
 *      prediction panel  204 x 0.652 = 133   measured 127
 *
 * So the scale goes here, in the two functions every other measurement in this
 * file is expressed through, rather than being sprinkled over the constants.
 */
/*
 * **The scale is exactly 2/3, not 0.652.** Four rows of the console capture
 * settle it at once (docs/research/PS3-XMB-REFERENCE.md §7.5n). Measuring the window's
 * bands off `OSK-REAL.png` and dividing by 2/3 returns §7.5's texture figures to
 * the pixel:
 *
 *      band            measured px   / (2/3)   §7.5 says
 *      title bar          30.5         45.8       46
 *      text field         39.5         59.3       59   (the one-line variant)
 *      key field         226.0        339.0      340
 *      below the band     28.0         42.0       42
 *
 * and the key grid falls out of the same constant without being fitted to: keys
 * measure 48.000 px across (72 x 2/3) and their rows 35.98 px (54 x 2/3), the
 * column pitch holding to three decimals over all ten columns. 0.652 was a
 * single-measurement estimate and it made every key 2 % small.
 */
constexpr float osk_scale = 2.0f/3.0f;
constexpr float px_h(float px) { return px*osk_scale/720.0f; }
constexpr float px_w(float px) { return px*osk_scale/1280.0f; }

constexpr float row0_h = px_h(46.0f);    // the title bar
/*
 * Row 1 is **the text field, and it is 106 px, not 59**.
 *
 * §7.5 records both: "row 1 — title area — a `_3L` variant at **106** for three
 * lines", and a window total of "512 px, or **559 px** with the three-line
 * title". The message OSK is the 559 variant, which a real capture of it settles
 * (2026-08-17). Measured against that screenshot, as fractions of the
 * window:
 *
 *      region        measured   559 px model
 *      title bar     0.079      46/559  = 0.082
 *      text field    0.182      106/559 = 0.190
 *      key field     0.613      340/559 = 0.608
 *      bottom        0.112      67/559  = 0.120
 *
 * Everything inside 1 %. This also **corrects the shape of the whole component**:
 * the field is a row *inside the window*, directly under the title, not a
 * detached plate floating above it with a gap. An earlier revision drew it
 * detached — reading `separate_input_window_base` as the message case — and that
 * is what made the assembly look wrong however well the keyboard itself matched.
 * The detached field belongs to `cellOskDialog`'s *separate-window* mode (§7.5e),
 * which is a different caller, not this one.
 */
/*
 * **The field is the 59 px row, not the 106 px three-line one** (by request,
 * 2026-08-20: "the message box a little too thick"). Measured on the console
 * capture `docs/ref-osk/mode-alphabet.png`: its window runs y 20..520 and the
 * field 66..123, so 58 of 500 — which is 59 of the spec's 559, the single-line
 * height. The `_3L` art is still what is drawn, squashed to fit, because it is
 * the field's own gradient; only the row's height changed.
 */
constexpr float row1_h = px_h(59.0f);    // the text field, one line
constexpr float row2_h = px_h(340.0f);   // the key field
constexpr float row3_h = px_h(42.0f);    // below the band
constexpr float row4_h = px_h(14.0f);    // bottom bar: measured 9.5 px = 14, not 25
constexpr float window_h = row0_h + row1_h + row2_h + row3_h + row4_h;   // 559 px

/*
 * The width is not fixed by the art — §7.5: "the width is whatever the middle
 * strips are stretched to" — so it is **measured off Sony's own screenshot of the
 * screen** (`keyboard001.jpg`, §7.5c) rather than guessed at from what has to fit.
 *
 * On the ten-column digit row of that image the grid spans 230 px and the whole
 * OSK window 305 px, so the grid is **0.754 of the window**, and the prediction
 * column beside it is **0.283 of the grid**. With the grid fixed at ten 72 px
 * columns, both ratios land on a **954 px** window (0.7547 and 0.2833 — inside
 * 0.1 % of the reference), which is the agreement that makes this a measurement
 * and not a fudge.
 *
 * It had been 1120 px, reasoned from "what has to fit". That made the grid 0.643
 * of the window and the prediction box half as wide again as it should be — an
 * error invisible to any single measurement, and caught only by blending this
 * render over the reference (tools/ps3-assets/overlay-compare.py).
 *
 * **933, not 954**, once the scale was corrected to 2/3. The console's window
 * measures 622.0 px wide edge to edge (328.5 to 950.5) and its grid 480.0
 * (327.44 to 807.44), so the grid is 0.7717 of the window — which ten 72 px
 * columns satisfy at 933, not at 954. The 954 came from reading the ratio off
 * Sony's JPEG rather than the capture, and it survived because it was paired with
 * the compensating 0.652.
 */
constexpr float window_w = px_w(933.0f);
constexpr float window_x = (1.0f - window_w)/2.0f;

/* 72x54 keys on a 72 px column grid, and the 198x36 focus bar. §7.5. */
constexpr float key_w = px_w(72.0f);
constexpr float key_h = px_h(54.0f);
constexpr float grid_w = key_w*10.0f;
constexpr float grid_h = key_h*4.0f;

/* The frame's caps, left 10 px and right 20 px (§7.5). Used as the inner
 * padding so the keys sit where the console's do rather than flush. */
constexpr float cap_left = px_w(10.0f);
constexpr float cap_right = px_w(17.0f);

/* The field is row 1 of the window now, so the window is the whole assembly and
 * it is simply centred. `assembly_h` is kept as the name the drag clamp uses. */
constexpr float assembly_h = window_h;
constexpr float window_y = (1.0f - window_h)/2.0f;

/*
 * The palette, **sampled from the console's own key art** — every value below is
 * the actual pixel colour at 25 % and 75 % of the texture's height, so these are
 * measurements rather than a designer's eye. Extract the art with
 * `tools/ps3-assets/gim2png.py` on `vsh__resource__oskpanel_plugin` to re-derive
 * them. §7.5f.
 *
 * **The gradient runs dark at the top to light at the bottom.** §7.5 said
 * "lighter at the top" and that was simply wrong — sampling `BUTTON_BASE_SHORT`
 * gives (156,199,203) at 25 % against (181,219,222) at 75 %, and every one of the
 * six base textures agrees. The old constants here had it inverted.
 *
 * **Which texture is which key — the full keyboard's set, not the panel's.**
 * §7.5 called the two plugins "one design with two art sets" and that turns out
 * to matter: `oskfullkeypanel_plugin` ships `BUTTON_BASE_E` and
 * `BUTTON_BASE_BLUE_GRAY` that `oskpanel_plugin` does not, and the full keyboard
 * uses a *different* base for its grid than the phone keypad does.
 *
 *   grid keys (all 40)          BUTTON_BASE_WHITE   neutral silver
 *   band character-set keys     BUTTON_BASE_E       olive (green above red)
 *   band blue single (arrows)   BUTTON_BASE_B_S     saturated blue
 *   band blue double            BUTTON_BASE_B       the same, doubled
 *   band mint single            BUTTON_BASE_P
 *   band mint double            BUTTON_BASE_G
 *   the phone keypad's own      BUTTON_BASE_SHORT ice blue, BUTTON_BASE_O gold
 *
 * How the grid was pinned down: on Sony's screenshot the band keys measure
 * saturation 35-39 while grid key "2" measures **(183,181,183), saturation 1** —
 * neutral, in an image that is demonstrably *not* desaturated because the band in
 * it is coloured. And (183,181,183) is `BUTTON_BASE_WHITE`'s (186,186,186) to
 * within a JPEG's rounding. An earlier pass here used `BUTTON_BASE_SHORT` and
 * rendered the whole grid ice blue, which the blend caught immediately.
 *
 * The band's character-set keys go the same way: the reference reads
 * (164,170,133), with **green above red**, which is `BUTTON_BASE_E` (170,183,101)
 * and not `BUTTON_BASE_O` (183,169,100), whose red is above its green.
 */
constexpr glm::vec4 key_top{0.729f, 0.729f, 0.729f, 1.0f};      // WHITE 25%
constexpr glm::vec4 key_bottom{0.925f, 0.929f, 0.925f, 1.0f};   // WHITE 75%
constexpr glm::vec4 fn_top{0.420f, 0.675f, 0.729f, 1.0f};       // B_S 25%
constexpr glm::vec4 fn_bottom{0.710f, 0.890f, 0.914f, 1.0f};    // B_S 75%
/*
 * The focus. **Not gold** — `BUTTON_FORCUS` is a pale grey bar at (219,220,219)
 * with alpha 194, and the focused `g` key in Sony's screenshot measures
 * (222,223,223), which is the same colour to within a JPEG's rounding. That
 * agreement is what identifies the texture as the key cursor. The previous
 * amber/gold highlight here was invented.
 *
 * On a silver grid the cursor has to be brighter than the key rather than a
 * different hue, which is exactly what FORCUS is.
 */
constexpr glm::vec4 focus_top{0.855f, 0.859f, 0.855f, 1.0f};
constexpr glm::vec4 focus_bottom{1.0f, 1.0f, 1.0f, 1.0f};
constexpr glm::vec4 window_fill{0.06f, 0.08f, 0.13f, 0.90f};
constexpr glm::vec4 window_rim{0.72f, 0.78f, 0.88f, 0.85f};
constexpr glm::vec4 bar_fill{0.10f, 0.13f, 0.20f, 0.92f};
/*
 * The keycap ink. **Neutral, not navy.** Sampled from the console capture, the
 * darkest 2 % of a keycap averages (55.1, 54.8, 55.1) — achromatic to within a
 * rounding error — while ours rendered (66, 73, 90), visibly blue. The value here
 * is darker than the measurement because that measurement is the *rendered* ink,
 * already lightened by antialiasing against a pale key.
 */
/*
 * **These are linear values, and that is the whole story behind "the console's
 * text is darker".**
 *
 * The shell renders into a `B8G8R8A8Srgb` framebuffer, so the colour a shader
 * writes is treated as linear and the hardware encodes it on the way out. 0.068
 * therefore does not land at 17/255 — it lands at 255*0.068^(1/2.2) = **75**,
 * which is exactly where our keycaps bottomed out (measured floor 67-68 against
 * the console's 38-41).
 *
 * Two wrong explanations were tested and killed first, which is worth recording
 * because both were plausible:
 *
 *  * *A lighter font weight.* Rejected: the ink bounding boxes match the console
 *    to 0 px median in both axes across all 39 shared keycaps, and rasterising
 *    the same Rodin at the same size in FreeType reaches full coverage.
 *  * *The 32 px atlas being minified to ~18 px on screen.* Rejected by rendering
 *    the same frame at 1440p, where the glyphs are magnified instead: peak
 *    coverage was 0.720 against 0.721 at 720p. A ceiling that does not move with
 *    resolution is not a sampling loss.
 *
 * What settled it: setting this to pure black made the darkest keycap pixel
 * **0**, not the ~55 an incomplete-coverage blend would leave. Coverage was
 * always reaching 1.0; the floor was the colour.
 *
 * So the values are the console's measured ink, converted through the piecewise
 * sRGB curve: the mean of each keycap's darkest twelve pixels is 44.3 on the
 * console, which is 0.0255 linear, and the pipeline lands about 5 % under that,
 * so 0.027. Note this is why `panel_fill` and friends below look too dark to be
 * their measurements — those were closed on the render rather than reasoned from
 * a sample, so they were already in this space.
 */
constexpr glm::vec4 label_colour{0.027f, 0.027f, 0.027f, 1.0f};
/*
 * The band's word labels are a **dark blue**, not the keycaps' neutral grey and
 * emphatically not white. Measured off the console capture: the darkest 40
 * pixels of "Backspace" average (7.4, 55.7, 96.1) against a (150, 177, 183) key.
 *
 * In linear, for the reason given at `label_colour`. Written in sRGB as 0.078 /
 * 0.259 / 0.406 the band read (94, 131, 138) — a washed-out slate where the
 * console has a near-black navy, and the single largest reason our band did not
 * look like the console's.
 *
 * This matters because `<LOCALE>_LABEL_*`, `MODE_FULLKEY` and `MODE_SYMBOL_PICT`
 * are **pure white alpha masks** — every opaque pixel is (255,255,255), carrying
 * shape and nothing else — so the console tints them and anything drawing them
 * untinted gets white text on a pale key. Verified by sampling the PNGs: the
 * `LABEL_L1`-style pad pills are *not* masks (mean ~76, min 0, max 235 — real
 * artwork) and must be drawn untinted, which is why the two go down different
 * paths below.
 */
constexpr glm::vec4 band_label_ink{0.0024f, 0.0413f, 0.1239f, 1.0f};
constexpr glm::vec4 text_colour{1.0f, 1.0f, 1.0f, 1.0f};
constexpr glm::vec4 dim_text{0.62f, 0.66f, 0.74f, 1.0f};
/*
 * The prediction column's plates, **neutral grey and not the shell's blue**.
 * Sampled from the capture: the candidate panel reads (110,110,110) and the
 * Prediction / `a 0` plates (96,98,100) — achromatic, like everything else in this
 * window. Drawing them with `bar_fill` put them at (97,107,127), visibly blue
 * against a grey frame.
 */
constexpr glm::vec4 panel_fill{0.163f, 0.163f, 0.163f, 1.0f};
constexpr glm::vec4 panel_plate{0.115f, 0.119f, 0.125f, 1.0f};
constexpr glm::vec4 panel_rim{0.58f, 0.58f, 0.59f, 0.85f};

/* cap_height and text_scale come from main_menu.cppm — the same Rodin metrics
 * every other label in the shell is laid out with, not a second copy. */
constexpr float key_label_em = px_h(26.0f);
constexpr float chrome_em = px_h(20.0f);
constexpr float field_em = px_h(28.0f);

/*
 * A key: vertical gradient, **dark at the top to light at the bottom** — sampled
 * from the art, correcting §7.5 (see the palette above).
 *
 * **One gradient quad, not a stack of one-pixel rows.** The clock plate in
 * shell.cpp is drawn row by row and that is fine for one plate, but the
 * renderer's vertex buffer holds 4096 vertices per frame
 * (simple_renderer::vertexCount) and a keyboard is 48 keys — drawn that way
 * the grid ran the buffer dry after three keys and the other 45 came out as
 * bare labels on nothing. draw_quad takes per-vertex colours, which is what a
 * gradient wants anyway: 6 vertices a key instead of ~160.
 *
 * The corners stay square. The console's are slightly rounded, and faking that
 * cheaply is possible, but not at the cost of going back to per-row rects.
 */
void draw_key(dreamrender::gui_renderer& renderer, float x, float y, float w, float h,
    glm::vec4 top, glm::vec4 bottom)
{
    using vertex = dreamrender::simple_renderer::vertex_data;
    const std::array quad{
        vertex{{x,     y    }, top,    {0.0f, 0.0f}},
        vertex{{x + w, y    }, top,    {1.0f, 0.0f}},
        vertex{{x,     y + h}, bottom, {0.0f, 1.0f}},
        vertex{{x + w, y + h}, bottom, {1.0f, 1.0f}},
    };
    renderer.draw_quad(quad);

    /*
     * The bright top rim. Sampling the art down the middle gives (183,212,219) at
     * y=2 against (156,199,203) at 25 % — so there is a bright edge, but it is a
     * *few pixels*, not a band across the top quarter. At 0.28 it fought the
     * dark-at-top gradient and flattened the key; ~4/54 px is what the texture
     * actually has.
     */
    const glm::vec4 gloss = glm::mix(top, glm::vec4(1.0f), 0.45f);
    const float gh = h*0.075f;
    const std::array sheen{
        vertex{{x,     y     }, gloss, {0.0f, 0.0f}},
        vertex{{x + w, y     }, gloss, {1.0f, 0.0f}},
        vertex{{x,     y + gh}, glm::vec4(gloss.r, gloss.g, gloss.b, 0.0f), {0.0f, 1.0f}},
        vertex{{x + w, y + gh}, glm::vec4(gloss.r, gloss.g, gloss.b, 0.0f), {1.0f, 1.0f}},
    };
    renderer.draw_quad(sheen);
}

/* A flat plate with a hairline rim: the window itself, the input field and the
 * candidate box are all this shape at different sizes. */
void draw_plate(dreamrender::gui_renderer& renderer, float x, float y, float w, float h,
    glm::vec4 fill, glm::vec4 rim)
{
    const float px = 1.0f/static_cast<float>(renderer.frame_size.width);
    const float py = 1.0f/static_cast<float>(renderer.frame_size.height);
    renderer.draw_rect({x, y}, {w, h}, fill);
    renderer.draw_rect({x, y}, {w, py}, rim);
    renderer.draw_rect({x, y + h - py}, {w, py}, rim);
    renderer.draw_rect({x, y}, {px, h}, rim);
    renderer.draw_rect({x + w - px, y}, {px, h}, rim);
}

}   // namespace

osk_overlay::osk_overlay(std::string title, std::string text,
    std::function<void(std::string)> accept, std::function<void()> cancel,
    std::size_t max_length, std::function<void(const std::string&)> live)
    : title(std::move(title)), text(std::move(text)), accept(std::move(accept)),
      cancel(std::move(cancel)), max_length(max_length), live(std::move(live))
{
    caret = this->text.size();
}

/*
 * The function band under the grid — the console's, not ours.
 *
 * Two rows of exactly ten cells, transcribed from Sony's illustration of the
 * screen (§7.5c, "The function band, settled"). Every span, label, order and
 * colour below is sourced; an earlier revision of this file had a single row of
 * eight that was **invented**, and it was wrong in all four.
 *
 * Row 1:  ☺/☻ | (empty) | a/à | a/A | Backspace | Space | Line Break
 * Row 2:   ▲  |    ▼    |  ◀  |  ▶  |    ▦     | (empty) | Input Mode | Enter
 *
 * Each row sums to `columns` (10): four singles and three doubles, then six
 * singles and two doubles. `band_sums_to_ten` below is not decoration — it is the
 * invariant that keeps the band aligned to the grid.
 *
 * Space and Backspace appear here *as well as* on △ and □. That is not
 * redundancy: the console shows them on screen so you can see what the pad
 * buttons do, which is the whole point of printing the glyph above the key in
 * Sony's own illustration.
 *
 * The two empty cells are the console's own. `BUTTON_BASE_WHITE` appears in
 * neither English row, and Japanese has Convert and kana toggles that English
 * does not — so these are almost certainly where a locale that needs more mode
 * keys puts them. Drawn as real, unusable keys because that is what is on screen.
 */
const std::vector<osk_overlay::fn_key>& osk_overlay::function_row(unsigned int band_row) {
    using t = fn_tint;
    /* An empty label means "drawn, not written": the render switches on the
     * action and draws a shape, because the bundled font carries no geometric
     * glyphs at all (see the render). The comment is the label. */
    static const std::vector<fn_key> upper{
        {fn::symbol,       "",           1, t::gold},   // ☺/☻ symbol & emoticon
        {fn::blank_gold,   "",           1, t::gold},   // the console's own blank
        {fn::accent_set,   "a/\xC3\xA0", 1, t::gold},   // a/à  — L2
        {fn::case_toggle,  "a/A",        1, t::gold},   //      — R2
        {fn::backspace,    "Backspace",  2, t::blue},   //      — □
        {fn::space,        "Space",      2, t::blue},   //      — △
        {fn::line_break,   "Line Break", 2, t::blue},
    };
    static const std::vector<fn_key> lower{
        {fn::cursor_up,    "",           1, t::blue},   // ▲
        {fn::cursor_down,  "",           1, t::blue},   // ▼
        {fn::caret_left,   "",           1, t::blue},   // ◀   — L1
        {fn::caret_right,  "",           1, t::blue},   // ▶   — R1
        {fn::mini_keyboard,"",           1, t::mint},   // ▦ switch to mini keyboard
        {fn::blank_mint,   "",           1, t::mint},   // the console's own blank
        {fn::input_mode,   "Input Mode", 2, t::mint},   //      — SELECT
        {fn::enter,        "Enter",      2, t::mint},   //      — START
    };
    return band_row == 0 ? upper : lower;
}

/* The invariant — each band row fills the grid's ten columns exactly, or the band
 * stops lining up with the keys. `tests/osk-layout-test.py` checks it against
 * these literals; it is stated here so a future edit reads it before adding a
 * key. */
static_assert(osk_overlay::band_rows == 2);

std::string_view osk_overlay::row_text(unsigned int row) const {
    if(url) {
        return shift ? url_capitals.at(row) : url_keys.at(row);
    }
    return shift ? shifted.at(row) : unshifted.at(row);
}

/*
 * **The prediction list.** §22 keeps *Sony's* engine out of scope — the console's
 * is a Japanese-first IME with conversion, and reverse-engineering it is not what
 * this fork is for. What the console *shows*, though, is a plain frequency-ordered
 * word list filtered by what you have typed, and that is worth having: with it
 * empty the candidate window is a grey rectangle for no reason, and a capture of
 * the real keyboard typing "t" fills it with `t, the, to, that, this, they, take,
 * taken` (docs/ref-osk/prediction-list.png).
 *
 * So: our own list, ours to be wrong about, in the console's shape. 1305 common
 * English words in rough frequency order, `assets/osk/prediction-en.txt`. A prefix
 * with nothing behind it shows only what you typed, which is what the console does
 * for a word it does not know.
 */
namespace {

const std::vector<std::string>& prediction_words() {
    static const std::vector<std::string> words = []{
        std::vector<std::string> out;
        const auto path = config::CONFIG.asset_directory/"osk"/"prediction-en.txt";
        std::ifstream in(path);
        if(!in) {
            spdlog::debug("No OSK prediction list at {}", path.string());
            return out;
        }
        std::string line;
        while(std::getline(in, line)) {
            while(!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if(!line.empty()) out.push_back(std::move(line));
            line.clear();
        }
        spdlog::debug("OSK prediction list: {} words", out.size());
        return out;
    }();
    return words;
}

}   // namespace

std::vector<std::string> osk_overlay::candidates() const {
    if(secret) {
        return {};
    }
    /* The word being typed is the run of letters immediately left of the caret.
     * Anything else — a space, punctuation, the start of the field — ends it, and
     * an empty word means an empty list rather than "every word we know". */
    std::size_t start = caret;
    const auto is_word = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    };
    while(start > 0 && is_word(text[start - 1])) {
        start--;
    }
    const std::string word = text.substr(start, caret - start);
    if(word.empty()) {
        return {};
    }
    std::string lower = word;
    std::ranges::transform(lower, lower.begin(),
        [](unsigned char c){ return static_cast<char>(std::tolower(c)); });

    std::vector<std::string> out{word};
    for(const auto& w : prediction_words()) {
        if(out.size() >= 12) break;
        if(w.size() <= lower.size() || !w.starts_with(lower)) continue;
        /* Match the case of what was typed, so `Th` suggests `That` and not
         * `that` — the console capitalises its completions the same way. */
        std::string s2 = w;
        for(std::size_t i = 0; i < word.size() && i < s2.size(); i++) {
            if(std::isupper(static_cast<unsigned char>(word[i]))) {
                s2[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(s2[i])));
            }
        }
        out.push_back(std::move(s2));
    }
    return out;
}

std::string osk_overlay::key_at(unsigned int row, unsigned int col) const {
    if(row >= rows || col >= columns) {
        return {};
    }
    /* The ABCÀ table is UTF-8 and replaces the grid outright, so it cannot go
     * through `row_text`, which hands back ten bytes. */
    if(accent && !url) {
        return std::string(accented[row][col]);
    }
    return std::string(1, row_text(row)[col]);
}

/*
 * Every edit resets the caret blink *and tells the caller*. The second half is
 * the console's behaviour that this was missing: the keyboard is a window over
 * the screen that opened it, and you watch the field underneath fill in as you
 * type. Firing on each keystroke rather than on accept is what makes that true.
 */
void osk_overlay::edited() {
    marked = false;
    last_edit = std::chrono::steady_clock::now();
    if(live) {
        live(text);
    }
}

void osk_overlay::insert(std::string_view s) {
    if(marked) {
        delete_all();
    }
    if(text.size() + s.size() > max_length) {
        return;
    }
    text.insert(caret, s);
    caret += s.size();
    edited();
}

void osk_overlay::backspace() {
    if(marked) {
        delete_all();
        return;
    }
    if(caret == 0) {
        return;
    }
    /* Step back over a whole UTF-8 sequence, not a byte: the accented sets and
     * the full-width modes are multi-byte, and deleting half a codepoint would
     * leave the string invalid. Continuation bytes are 10xxxxxx. */
    std::size_t n = 1;
    while(caret - n > 0 && (static_cast<unsigned char>(text[caret - n]) & 0xC0) == 0x80) {
        n++;
    }
    text.erase(caret - n, n);
    caret -= n;
    edited();
}

void osk_overlay::caret_step(int by) {
    marked = false;
    const auto inside = [this](std::size_t i) {
        return i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80;
    };
    if(by < 0 && caret > 0) {
        do { caret--; } while(caret > 0 && inside(caret));
    } else if(by > 0 && caret < text.size()) {
        do { caret++; } while(inside(caret));
    }
    last_edit = std::chrono::steady_clock::now();
}

/* Up or down a line of the field, or to the very end when there is none. */
void osk_overlay::caret_line(int by) {
    marked = false;
    std::size_t at = 0;
    for(std::size_t i = 0; i < lines.size(); i++) {
        if(caret >= lines[i].from) { at = i; }
    }
    last_edit = std::chrono::steady_clock::now();
    if((by < 0 && at == 0) || (by > 0 && at + 1 >= lines.size())) {
        caret = by < 0 ? 0 : text.size();
        return;
    }
    const auto& to = lines[at + static_cast<std::size_t>(static_cast<std::ptrdiff_t>(by))];
    caret = std::min(to.from + (caret - lines[at].from), to.to);
    while(caret > to.from && caret < text.size() && (static_cast<unsigned char>(text[caret]) & 0xC0) == 0x80) {
        caret--;
    }
}

/* Puts a word from the list in place of the one being typed. */
void osk_overlay::complete(const std::string& word) {
    std::size_t start = caret;
    while(start > 0 && std::isalnum(static_cast<unsigned char>(text[start - 1])) && static_cast<unsigned char>(text[start - 1]) < 0x80) {
        start--;
    }
    if(text.size() - (caret - start) + word.size() + 1 > max_length) {
        return;
    }
    text.replace(start, caret - start, word);
    caret = start + word.size();
    if(caret == text.size()) {
        text += ' ';
    }
    caret++;
    edited();
}

void osk_overlay::copy() {
    if(secret) {
        return;
    }
    SDL_SetClipboardText(text.c_str());
}

void osk_overlay::paste() {
    if(char* clip = SDL_GetClipboardText()) {
        std::string s = clip;
        SDL_free(clip);
        std::erase(s, '\r');
        if(url) {
            std::erase(s, '\n');
        }
        /* As much as there is room for, and never half a character. */
        if(marked) {
            delete_all();
        }
        std::size_t room = std::min(s.size(), max_length - std::min(max_length, text.size()));
        while(room > 0 && room < s.size() && (static_cast<unsigned char>(s[room]) & 0xC0) == 0x80) {
            room--;
        }
        insert(std::string_view{s}.substr(0, room));
    }
}

void osk_overlay::wrap(dreamrender::gui_renderer& renderer, float scale, float width) {
    if(text == wrapped && !lines.empty()) {
        return;
    }
    wrapped = text;
    lines.clear();
    std::size_t from = 0;
    while(true) {
        const std::size_t end = std::min(text.find('\n', from), text.size());
        std::size_t to = end;
        const std::string_view rest = std::string_view{visible_text()}.substr(from, end - from);
        if(renderer.measure_text(rest, scale).x > width) {
            /* The most characters that fit, then back to the last space. */
            std::size_t low = 1, high = rest.size();
            while(low < high) {
                const std::size_t mid = (low + high + 1)/2;
                if(renderer.measure_text(rest.substr(0, mid), scale).x <= width) { low = mid; }
                else { high = mid - 1; }
            }
            while(low > 1 && (static_cast<unsigned char>(rest[low]) & 0xC0) == 0x80) { low--; }
            const auto space = rest.substr(0, low + 1).rfind(' ');
            to = from + (space != std::string_view::npos && space > 0 ? space + 1 : low);
        }
        lines.push_back({from, to});
        if(to >= text.size()) {
            /* Text that ends in a line break has an empty line after it. */
            break;
        }
        from = text[to] == '\n' && to == end ? to + 1 : to;
        if(from >= text.size()) {
            lines.push_back({text.size(), text.size()});
            break;
        }
    }
}

const osk_overlay::hit* osk_overlay::hit_at(float x, float y) const {
    for(const auto& h : hits) {
        if(x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) {
            return &h;
        }
    }
    return nullptr;
}

void osk_overlay::focus(const hit& h) {
    beside = h.beside;
    if(beside == side::list) {
        list_row = h.row;
    } else if(beside == side::none) {
        cursor_row = h.row;
        cursor_col = h.col;
    }
}

/* A real keyboard. Returns whether the key is dealt with here. */
bool osk_overlay::on_key(unsigned int code, bool down, result& out) {
    if(code == 225 || code == 229) { key_shift = down; return true; }
    if(code == 224 || code == 228) { key_ctrl = down; return true; }
    if(!down) {
        return true;
    }
    out = result::success;
    if(key_ctrl) {
        switch(code) {
            case 6: copy(); return true;            // C
            case 25: paste(); return true;          // V
            case 42:                                // a whole word back
                while(caret > 0 && text[caret - 1] == ' ') { backspace(); }
                while(caret > 0 && text[caret - 1] != ' ' && text[caret - 1] != '\n') { backspace(); }
                return true;
            default: return true;
        }
    }
    if(const char c = typed_char(code, key_shift)) {
        hardware = true;
        beside = side::none;
        insert(std::string_view{&c, 1});
        return true;
    }
    if(code == 42) {
        hardware = true;
        backspace();
        return true;
    }
    if(code == 76 && caret < text.size()) {
        caret_step(1);
        backspace();
        return true;
    }
    if(code == 74 || code == 77) {
        marked = false;
        caret = code == 74 ? 0 : text.size();
        return true;
    }
    if(!hardware) {
        return false;
    }
    switch(code) {
        case 40: case 88:                           // Enter
            if(key_shift && !url) {
                insert("\n");
                return true;
            }
            accept(text);
            out = result::close | result::osk_enter_sound;
            return true;
        case 43: {                                  // Tab takes the first suggestion
            const auto list = candidates();
            if(list.size() > 1) {
                complete(list[1]);
            }
            return true;
        }
        case 80: caret_step(-1); return true;
        case 79: caret_step(1); return true;
        case 81: case 82:
            hardware = false;                       // back to walking the keys
            return false;
        default:
            return false;
    }
}

void osk_overlay::delete_all() {
    text.clear();
    caret = 0;
    edited();
}

/*
 * Cursor movement across the grid and the function band.
 *
 * The band is one row below the grid and has fewer, wider cells, so moving down
 * into it lands on whichever function key spans the column you left — the
 * cursor keeps its horizontal place on screen rather than jumping to index 0.
 */
bool osk_overlay::move(action dir) {
    if(beside == side::list) {
        switch(dir) {
            case action::up:
                if(list_row == 0) return false;
                list_row--;
                return true;
            case action::down:
                if(list_row + 1 < list_size) { list_row++; } else { beside = side::copy; }
                return true;
            case action::left:
                beside = side::none;
                cursor_row = std::min(list_row/2, rows - 1);
                cursor_col = columns - 1;
                return true;
            default:
                return false;
        }
    }
    if(beside != side::none) {
        switch(dir) {
            case action::left:
                if(beside == side::paste) {
                    beside = side::copy;
                } else {
                    beside = side::none;
                    cursor_row = rows + 1;
                    cursor_col = static_cast<unsigned int>(function_row(1).size()) - 1;
                }
                return true;
            case action::right:
                if(beside == side::paste) return false;
                beside = side::paste;
                return true;
            case action::up:
                if(list_size > 1) {
                    beside = side::list;
                    list_row = static_cast<unsigned int>(list_size) - 1;
                } else {
                    beside = side::none;
                    cursor_row = rows;
                    cursor_col = static_cast<unsigned int>(function_row(0).size()) - 1;
                }
                return true;
            default:
                return false;
        }
    }
    /* Which band row the cursor is on, and the keys there. `cursor_row == rows`
     * is the upper band row, `rows + 1` the lower. */
    const unsigned int band = cursor_row >= rows ? cursor_row - rows : 0;
    const auto& fns = function_row(band);

    /* The grid column a band key starts at, and the band key covering a column —
     * the pair that lets the cursor keep its place on screen when it crosses
     * between the grid and the band, or between the two band rows. */
    const auto span_start = [](const std::vector<fn_key>& ks, unsigned int idx) {
        unsigned int col = 0;
        for(unsigned int i = 0; i < idx && i < ks.size(); i++) {
            col += ks[i].span;
        }
        return col;
    };
    const auto key_covering = [](const std::vector<fn_key>& ks, unsigned int col) {
        unsigned int at = 0;
        for(unsigned int i = 0; i < ks.size(); i++) {
            if(col < at + ks[i].span) {
                return i;
            }
            at += ks[i].span;
        }
        return static_cast<unsigned int>(ks.size()) - 1;
    };

    if(cursor_row < rows) {
        switch(dir) {
            case action::left:
                if(cursor_col == 0) return false;
                cursor_col--;
                return true;
            case action::right:
                if(cursor_col + 1 >= columns) {
                    if(list_size < 2) return false;
                    beside = side::list;
                    list_row = std::min(cursor_row*2 + (cursor_row == 0 ? 1 : 0), static_cast<unsigned int>(list_size) - 1);
                    return true;
                }
                cursor_col++;
                return true;
            case action::up:
                if(cursor_row == 0) return false;
                cursor_row--;
                return true;
            case action::down: {
                if(cursor_row + 1 < rows) {
                    cursor_row++;
                    return true;
                }
                /* Into the band's upper row, keeping the column. */
                cursor_row = rows;
                cursor_col = key_covering(function_row(0), cursor_col);
                return true;
            }
            default:
                return false;
        }
    }

    /* On the function band. */
    switch(dir) {
        case action::left:
            if(cursor_col == 0) return false;
            cursor_col--;
            return true;
        case action::right:
            if(cursor_col + 1 >= fns.size()) {
                beside = side::copy;
                return true;
            }
            cursor_col++;
            return true;
        case action::down: {
            /* Upper band row down into the lower one, keeping the screen column.
             * The lower row is the last thing in the window — it does not wrap. */
            if(band + 1 >= band_rows) {
                return false;
            }
            const unsigned int col = span_start(fns, cursor_col);
            cursor_row = rows + band + 1;
            cursor_col = key_covering(function_row(band + 1), col);
            return true;
        }
        case action::up: {
            /* The lower band row backs up into the upper one; the upper one backs
             * up into the bottom grid row, at the left edge of the span that was
             * under the cursor. */
            const unsigned int col = span_start(fns, cursor_col);
            if(band > 0) {
                cursor_row = rows + band - 1;
                cursor_col = key_covering(function_row(band - 1), col);
                return true;
            }
            cursor_row = rows - 1;
            cursor_col = std::min(col, columns - 1);
            return true;
        }
        default:
            return false;
    }
}

/*
 * The pad map is Sony's, from the User's Guide illustration (§7.5c):
 *
 *   ✕ press the key under the cursor      △ Space
 *   ○ cancel text entry                   □ Backspace
 *
 * Those four are the face buttons and they arrive here as ok / options /
 * cancel / extra, which is exactly what this shell's input layer already
 * delivers — so the face-button half of the console's map is reproduced
 * one for one.
 *
 * The rest of Sony's map — L1/R1 caret, L2/R2 accent and case, SELECT input
 * mode, START Enter — has no action to arrive on: this shell's `action` enum
 * stops at the four face buttons and the d-pad, and every other controller
 * button dispatches action::none. Those functions therefore live on the
 * on-screen function band, where the console also puts them and where the
 * d-pad reaches them. Closing that gap means extending the input layer, which
 * is noted in docs/research/RESEARCH-PLAN.md rather than bodged here.
 */
/*
 * Dragging the window with the **right stick**.
 *
 * This is `cellOskDialog`'s own behaviour, from the implementation of the API the
 * console's OSK *is* (docs/research/PS3-XMB-REFERENCE.md §7.5e):
 *
 *  - the **right** stick moves the whole dialog — the input field and the key
 *    panel together — and the **left** stick is aliased to the d-pad and moves
 *    the key cursor instead. Getting these the wrong way round is easy: the left
 *    stick is the one you reach for, and it does the other thing.
 *  - it steps **5 units of a 1280x720 frame** per repeat tick, with a *faster*
 *    auto-repeat than the buttons (10 ms against the default), so the window
 *    glides rather than hops.
 *  - it is **clamped to a 50-unit margin** on all four sides, so the keyboard can
 *    never be pushed off the screen.
 *  - the caller can forbid it outright with `CELL_OSKDIALOG_NO_INPUT_ANALOG`.
 *    Nothing in this shell sets that yet, so it is always draggable here.
 *  - moving plays **no sound** — the only OSK action that does not.
 *
 * Why it matters at all: the point of a movable keyboard is that the thing you
 * are typing into is *behind* it. Together with `live` this is one feature —
 * watch the message card fill in, and push the keyboard aside to see it.
 */
result osk_overlay::on_event(const event& e) {
    /*
     * **This has to forward.** `shell`'s dispatch is
     * `if(event_receiver) on_event; else if(action_receiver) on_action`, so the
     * moment this class gained an `on_event` its `on_action` stopped being called
     * at all — every keypress would have gone nowhere and the keyboard would look
     * dead for no visible reason. Actions go through here first now.
     */
    const auto* axis = e.get<events::joystick_axis>();
    if(axis == nullptr || axis->index != events::logical_joystick_index::right) {
        if(auto* d = e.get<events::mouse_move>()) {
            if(std::abs(d->xrel) + std::abs(d->yrel) > 0.0f) {
                mouse_x = d->x;
                mouse_y = d->y;
                if(const auto* h = symbol_open ? nullptr : hit_at(d->x, d->y)) {
                    focus(*h);
                }
            }
            return result::success;
        }
        if(auto* d = e.get<events::mouse_button_down>()) {
            if(d->button == events::logical_mouse_button::left && !symbol_open) {
                if(const auto* h = hit_at(mouse_x, mouse_y)) {
                    focus(*h);
                    return on_action(action::ok);
                }
            }
            return result::success;
        }
        if(auto* d = e.get<events::key_down>(); d && !symbol_open) {
            if(result out = result::success; on_key(d->keycode, true, out)) {
                return out;
            }
        }
        if(auto* d = e.get<events::key_up>()) {
            result out = result::success;
            on_key(d->keycode, false, out);
            return result::success;
        }
        if(e.get<events::controller_button_down>()) {
            hardware = false;
        }
        if(e.action != action::none) {
            return on_action(e.action);
        }
        return result::unsupported;
    }

    /*
     * Only *record* the stick here; `tick` does the moving.
     *
     * SDL sends an axis event when the value **changes**, so a stick held at a
     * constant deflection produces one event and then silence. Integrating the
     * pan here would move the window a single step and stop, which reads as
     * "dragging is broken" — so the position is integrated per frame instead, and
     * this only keeps the current deflection.
     */
    constexpr float dead_zone = 10000.0f/32767.0f;
    stick_x = std::abs(axis->x) < dead_zone ? 0.0f : axis->x;
    stick_y = std::abs(axis->y) < dead_zone ? 0.0f : axis->y;

    /* No sound: moving the window is the one OSK action the console leaves
     * silent. */
    return result::success;
}

/*
 * Integrate the drag. `cellOskDialog` steps 5 units of a 1280x720 frame per
 * repeat tick at a 10 ms interval — 500 units a second at full deflection — so
 * that is the speed, applied continuously rather than in hops, and scaled by how
 * far the stick is actually pushed.
 */
result osk_overlay::tick(shell* xmb) {
    (void)xmb;
    using clock = std::chrono::steady_clock;
    const auto now = clock::now();
    const float dt = std::min(0.05f,
        std::chrono::duration<float>(now - last_tick).count());
    last_tick = now;

    if(stick_x != 0.0f || stick_y != 0.0f) {
        constexpr float units_per_second = 500.0f;
        pan_x += px_w(units_per_second)*stick_x*dt;
        pan_y += px_h(units_per_second)*stick_y*dt;

        /* The console's 50-unit margin on all four sides, so the keyboard can
         * never be pushed off the screen. The field sits above the window, so the
         * pair is clamped as one assembly — they move together, as one dialog. */
        constexpr float margin_x = px_w(50.0f);
        constexpr float margin_y = px_h(50.0f);
        pan_x = std::clamp(pan_x, margin_x - window_x,
            (1.0f - margin_x - window_w) - window_x);
        pan_y = std::clamp(pan_y, margin_y - window_y,
            (1.0f - margin_y - assembly_h) - window_y);
    }
    return result::success;
}

result osk_overlay::on_action(action a) {
    /*
     * The symbol palette owns the pad while it is up, which is what the console
     * does: the keyboard behind it is visible but inert. Tested on the console —
     * the cursor **wraps vertically at the last used row** (six downs from row 0
     * land on row 1, not on the bottom), cross inserts and closes, and there is no
     * second page to scroll to. §7.5p.
     */
    if(symbol_open) {
        const auto used = static_cast<unsigned int>(symbol_chars.size());
        const auto index = [&](unsigned int r, unsigned int c) { return r*symbol_columns + c; };
        switch(a) {
            case action::left:
                if(symbol_col == 0) return result::unsupported | result::error_rumble;
                symbol_col--;
                return result::success | result::ok_sound;
            case action::right:
                if(symbol_col + 1 >= symbol_columns
                   || index(symbol_row, symbol_col + 1) >= used) {
                    return result::unsupported | result::error_rumble;
                }
                symbol_col++;
                return result::success | result::ok_sound;
            case action::up:
                symbol_row = symbol_row == 0 ? symbol_rows - 1 : symbol_row - 1;
                while(index(symbol_row, symbol_col) >= used) { symbol_row--; }
                return result::success | result::ok_sound;
            case action::down:
                symbol_row = symbol_row + 1 >= symbol_rows ? 0 : symbol_row + 1;
                if(index(symbol_row, symbol_col) >= used) { symbol_row = 0; }
                return result::success | result::ok_sound;
            case action::ok:
                insert(std::string(1, symbol_chars.at(index(symbol_row, symbol_col))));
                symbol_open = false;
                return result::success | result::confirm_sound;
            case action::cancel:
                symbol_open = false;
                return result::success | result::back_sound;
            default:
                return result::unsupported;
        }
    }
    switch(a) {
        case action::left:
        case action::right:
        case action::up:
        case action::down:
            /* Every cursor move is logged, because a scripted driver cannot see
             * where the cursor is: the focus is a brighter silver on a silver key
             * and does not survive being looked for in a frame dump. Without this,
             * a sequence that lands on the wrong key is indistinguishable from one
             * whose presses were doubled. */
            spdlog::debug("OSK cursor: {} -> row {} col {}",
                utils::enum_name(a), cursor_row, cursor_col);
            /* Cursor move plays the shared cursor sound — the OSK is a grid
             * inside the XMB and moving in it is an ordinary cursor move
             * (§7.5's corrected sound table). */
            return move(a) ? result::success | result::ok_sound
                           : result::unsupported | result::error_rumble;

        case action::ok: {
            if(beside == side::list) {
                const auto list = candidates();
                if(list_row < list.size()) {
                    complete(list[list_row]);
                }
                beside = side::none;
                return result::success | result::confirm_sound;
            }
            if(beside == side::copy) {
                copy();
                return result::success | result::confirm_sound;
            }
            if(beside == side::paste) {
                paste();
                return result::success | result::confirm_sound;
            }
            if(cursor_row < rows) {
                insert(key_at(cursor_row, cursor_col));
                return result::success | result::confirm_sound;
            }
            const auto& fns = function_row(cursor_row - rows);
            if(cursor_col >= fns.size()) {
                return result::unsupported | result::error_rumble;
            }
            switch(fns[cursor_col].action) {
                case fn::space:         insert(" "); break;
                case fn::backspace:     backspace(); break;
                case fn::line_break:
                    if(url) return result::unsupported | result::error_rumble;
                    insert("\n");
                    break;
                case fn::caret_left:    caret_step(-1); break;
                case fn::caret_right:   caret_step(1); break;
                case fn::case_toggle:   shift = !shift; break;
                /* Toggles the ABCÀ table over the whole grid (§7.5p). */
                case fn::accent_set:
                    if(url) return result::unsupported | result::error_rumble;
                    accent = !accent;
                    break;
                case fn::symbol:
                    symbol_open = true;
                    symbol_row = symbol_col = 0;
                    break;
                case fn::cursor_up:     caret_line(-1); break;
                case fn::cursor_down:   caret_line(1); break;
                /* `snd_oskenter` — accepting the whole entry, which is the
                 * keyboard's own sound and not the shell's generic confirm. */
                case fn::enter:         accept(text); return result::close | result::osk_enter_sound;

                case fn::input_mode:    url = !url; break;

                /*
                 * The mini keyboard is a second *window*, not a mode of this one
                 * (`oskpanel_plugin`'s multi-tap keypad, `docs/ref-osk/
                 * mini-keyboard.png`), and is not built. The two empty cells do
                 * nothing on the console either.
                 */
                case fn::mini_keyboard:
                case fn::blank_gold:
                case fn::blank_mint:
                    return result::unsupported | result::error_rumble;
            }
            return result::success | result::confirm_sound;
        }

        /* △ — Space. */
        case action::options:
            insert(" ");
            return result::success | result::confirm_sound;

        /* □ — Backspace. */
        case action::extra:
            backspace();
            return result::success | result::confirm_sound;

        /*
         * **The band's printed buttons, now bound** (2026-08-20: they did
         * nothing). Sony prints a pad glyph above each function key in their own
         * illustration (§7.5's pad map), and until now only △ and □ actually did
         * what the print said — so L1, R1, L2, R2 and START were decoration.
         *
         *   L1 / R1  ◀ / ▶      move the caret
         *   L2       a/à        the accent table
         *   R2       a/A        the case toggle
         *   START    Enter      accept the whole entry
         *
         * SELECT is Input Mode and stays unsupported on purpose — see below.
         */
        case action::page_left:
            caret_step(-1);
            return result::success | result::ok_sound;

        case action::page_right:
            caret_step(1);
            return result::success | result::ok_sound;

        case action::l2:
            if(url) {
                return result::unsupported | result::error_rumble;
            }
            accent = !accent;
            return result::success | result::confirm_sound;

        case action::r2:
            shift = !shift;
            return result::success | result::confirm_sound;

        case action::start_button:
            accept(text);
            return result::close | result::osk_enter_sound;

        /* Input Mode walks `a 0` and `URL`, the two the console offers in English
         * (§7.5p). */
        case action::select_button:
            url = !url;
            return result::success | result::confirm_sound;

        /* ○ — cancel text entry. `snd_oskcancel`, waveform B. */
        case action::cancel:
            cancel();
            return result::close | result::osk_cancel_sound;

        default:
            return result::unsupported | result::error_rumble;
    }
}

void osk_overlay::render(dreamrender::gui_renderer& renderer, class shell* xmb) {

    const float px = 1.0f/static_cast<float>(renderer.frame_size.width);

    /*
     * Where the assembly is *now* — the constants say where it opens, and the
     * right stick has been moving it since (`pan_x`/`pan_y`, see on_event). These
     * deliberately shadow the namespace-scope constants of the same name so that
     * every position below is drag-aware without a hundred `+ pan_x`; the field
     * and the window move together, as one dialog, which is what the console does.
     */
    const float window_x = ::app::window_x + pan_x;
    /*
     * The field grows with what is typed: a line at a time, upwards, so that no
     * key ever moves from under the thumb. The console has the one-line box and a
     * three-line one for messages; longer ones are ours.
     */
    const float field_scale = text_scale(field_em);
    const float field_left = px_w(18.0f);           // measured: the text's own inset
    const float marker_room = px_w(4.0f + 13.0f + 4.0f);
    wrap(renderer, field_scale, window_w - 2.0f*field_left - marker_room);
    {
        const float want = static_cast<float>(std::clamp<std::size_t>(lines.size(), 1, most_lines));
        const float dt = std::chrono::duration<float>(std::chrono::steady_clock::now() - drawn_at).count();
        drawn_at = std::chrono::steady_clock::now();
        lines_shown += (want - lines_shown)*(1.0f - std::exp(-std::min(dt, 0.1f)*26.0f));
        if(std::abs(want - lines_shown) < 0.004f) { lines_shown = want; }
    }
    /* Asking the display for the clipboard is a round trip, so not every frame. */
    if(drawn_at - clip_asked > std::chrono::milliseconds(500)) {
        clip_asked = drawn_at;
        clip_full = SDL_HasClipboardText() == SDL_TRUE;
    }
    const float line_pitch = px_h(31.0f);
    const float grown = line_pitch*(lines_shown - 1.0f);
    const float row1_h = ::app::row1_h + grown;
    hits.clear();

    const float window_y = ::app::window_y + pan_y - grown;

    // What is behind is darkened by the shell, as it is behind every window.

    const float row0_y = window_y;
    const float row1_y = row0_y + row0_h;
    const float row2_y = row1_y + row1_h;
    const float row3_y = row2_y + row2_h;
    const float row4_y = row3_y + row3_h;

    /*
     * **The window is the console's own nine-slice, not a flat plate.**
     *
     * `osk_plugin` carries it as five rows of strips — `tbase<row>x<col>` — and
     * they are the whole reason the real keyboard has depth: each row has its own
     * fill, its own top and bottom edge shading, and the outer caps carry the
     * rounded corners and the drop shadow. A single rectangle with a hairline rim,
     * which is what this used to draw, cannot express any of that, and no amount
     * of tuning the fill colour gets close.
     *
     * The caps are **10 px left, 20 px right** (§7.5) and only the 1 px middle
     * stretches. Row 2 is the odd one: it has **four** pieces, not three, because
     * `tbase2x2` is a **divider column** standing between the key grid and the
     * prediction panel. That divider is a real part of the frame and was
     * previously missing entirely.
     *
     * Row 1 comes in two heights — 59 px, and `_3L` at 106 px for the three-line
     * field a message uses (§7.5). We are the three-line variant, so the `_3L`
     * strips are the ones to draw.
     *
     * Without the firmware tree the strips are absent and this falls back to the
     * old flat plate, so the keyboard still comes up.
     */
    {
        /* As `strip`, but sampling only the left `u1` of the source — for caps
         * whose tail is drop shadow we do not want drawn. */
        const auto strip_uv = [&](const char* name, float sx, float sy, float sw,
                                  float sh, float u1) {
            if(const auto* t = xmb->osk_texture(name)) {
                renderer.draw_image_uv(*t, sx, sy, sw, sh,
                    glm::vec4(0.0f, 0.0f, u1, 1.0f));
                return true;
            }
            return false;
        };
        const auto strip = [&](const char* name, float sx, float sy, float sw, float sh) {
            if(const auto* t = xmb->osk_texture(name)) {
                renderer.draw_image_uv(*t, sx, sy, sw, sh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
                return true;
            }
            return false;
        };
        const float cap_l = px_w(10.0f);
        const float cap_r = px_w(20.0f);
        /*
         * **The left caps have a soft edge too**, and it was showing as a thin
         * black line down the inside of the window (2026-08-20). Their
         * first column reads alpha 16 and the second 174 before the frame goes
         * solid — so drawn flush at `window_x` the first pixel and a half is
         * see-through and the background shows through it. Shifted left by that
         * much, the solid part starts exactly on the window's edge and the soft
         * columns fall outside, which is the same treatment `cap_r_solid` gives
         * the right-hand caps.
         */
        const float cap_l_soft = px_w(1.5f);
        /*
         * **Only 8 of the right cap's 20 columns are the frame.** `tbase2x3`'s
         * alpha runs 249 across columns 0-7 and then decays 208, 162, 132, 89, 43,
         * 17, 2 — the remaining twelve are an outward drop shadow, not border. Fit
         * inside the window's box the whole 20 they left the frame's visible edge
         * 8 px short of where the window ends, which is why ours measured 613 px
         * wide against the console's 622 with the same `window_w`. The cap starts
         * at the box's edge minus its *solid* part and the shadow falls outside,
         * which is what a shadow is for.
         */
        const float cap_r_solid = px_w(8.0f);
        const float div_w = px_w(1.0f);
        /* The divider sits just past the grid, where the prediction panel starts. */
        const float div_x = window_x + grid_w + px_w(8.0f);

        /*
         * **The bottom two rows carry a drop shadow, and it must hang outside.**
         *
         * Their art is taller than the bar it draws: `tbase3x*` is 62 px with
         * only 51 of frame, `tbase4x*` is 25 px with only 15. Squashing the whole
         * thing into the row's height puts the shadow *inside* the window — which
         * is what the author saw as "a break and another grey rectangle" at the bottom
         * (2026-08-20): row 3's solid part ended early leaving a dark band, then
         * row 4's solid part drew below that gap, reading as a duplicate bar.
         *
         * So each row is drawn at `h / solid`, which puts its **solid** part
         * exactly on the row and lets the shadow fall past it. Row 4's lands
         * outside the window, which is what a drop shadow is for; row 3's is
         * covered by row 4, because the rows draw in order. Exactly the treatment
         * the right cap already gets (see `cap_r_solid`).
         */
        struct row { const char* l; const char* m; const char* d; const char* r;
                     float y, h, solid; };
        const std::array<row, 5> rows{{
            {"tbase0x0",    "tbase0x1",    nullptr,    "tbase0x2",    row0_y, row0_h, 1.0f},
            {"tbase1x0_3L", "tbase1x1_3L", nullptr,    "tbase1x2_3L", row1_y, row1_h, 1.0f},
            {"tbase2x0",    "tbase2x1",    "tbase2x2", "tbase2x3",    row2_y, row2_h, 1.0f},
            {"tbase3x0",    "tbase3x1",    nullptr,    "tbase3x2",    row3_y, row3_h, 51.0f/62.0f},
            {"tbase4x0",    "tbase4x1",    nullptr,    "tbase4x2",    row4_y, row4_h, 15.0f/25.0f},
        }};
        bool have_frame = xmb->osk_texture("tbase2x1") != nullptr;
        if(!have_frame) {
            draw_plate(renderer, window_x, window_y, window_w, window_h,
                window_fill, window_rim);
        } else {
            for(const auto& rw : rows) {
                /*
                 * **Row 4 is not drawn** (2026-08-20, twice: "it's this
                 * very bottom strip that needs removed"). Its bar reads as a
                 * detached strip under the keyboard rather than as part of the
                 * frame. Its *height* stays in `window_h` so nothing else moves;
                 * what fills the space is row 3's own drop shadow, which now has
                 * nothing drawn over it and fades the window out — which is what
                 * a window bottom should look like.
                 */
                if(rw.l == std::string_view{"tbase4x0"}) { continue; }
                const float dh = rw.h/rw.solid;   // solid on the row, shadow past it
                strip(rw.l, window_x - cap_l_soft, rw.y, cap_l, dh);
                /*
                 * **The right cap's shadow is cropped off, not hung outside.**
                 * Twelve of its twenty columns are drop shadow, and drawn past
                 * the window they stack row on row into a full-height ghost band
                 * beside the keyboard — which on a dark wallpaper reads as a
                 * translucent box sitting on top of it (2026-08-20, with a
                 * zoom that shows it plainly). The window ends where the frame
                 * ends; only the solid eight columns are drawn.
                 */
                strip_uv(rw.r, window_x + window_w - cap_r_solid, rw.y, cap_r_solid, dh,
                    (8.0f - 0.5f)/20.0f);
                if(rw.d != nullptr) {
                    strip(rw.m, window_x + cap_l - cap_l_soft, rw.y,
                        div_x - (window_x + cap_l - cap_l_soft), dh);
                    strip(rw.d, div_x, rw.y, div_w, dh);
                    strip(rw.m, div_x + div_w, rw.y,
                        (window_x + window_w - cap_r_solid) - (div_x + div_w), dh);
                } else {
                    strip(rw.m, window_x + cap_l - cap_l_soft, rw.y,
                        window_w - (cap_l - cap_l_soft) - cap_r_solid, dh);
                }
            }
        }
    }


    /* Row 0 — the title bar. The console titles the OSK by its *context*: it
     * reads "Message" when opened from one, not "Keyboard" (§7.5c). It is the
     * lighter of the two bars. */
    {
        /* No fill here: row 0's own strip (`tbase0x*`) is the title bar. */
        /* The console puts its own 28x32 pencil (`osk_icon`) before the title. */
        float tx = window_x + cap_left;
        if(const auto* icon = xmb->osk_texture("osk_icon")) {
            const float ih = px_h(32.0f), iw = px_w(28.0f);
            renderer.draw_image_uv(*icon, tx, row0_y + row0_h/2.0f - ih/2.0f, iw, ih,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
            tx += iw + px_w(8.0f);
        }
        const float scale = text_scale(chrome_em);
        renderer.draw_text(title, tx,
            row0_y + row0_h/2.0f - cap_height*chrome_em/2.0f, scale, text_colour);
    }

    /*
     * Row 1 — **the text field**, inside the window and under the title, three
     * lines tall. This is where what you type appears, and the console left-aligns
     * it at the top of the field rather than centring it in the box: the field is
     * three lines, so a one-line entry sits on the first of them.
     */
    {
        /* No fill here either — `tbase1x*_3L` is the field, and it is far darker
         * than the flat bar this used to paint. */
        const float scale = text_scale(field_em);
        const float first_top = row1_y + px_h(17.0f);

        /* The lines on show: all of them, or the ones around the caret. */
        std::size_t caret_row = 0;
        for(std::size_t i = 0; i < lines.size(); i++) {
            if(caret >= lines[i].from) { caret_row = i; }
        }
        const std::size_t shown = std::min(lines.size(), most_lines);
        first_line = std::min(first_line, lines.size() - shown);
        if(caret_row < first_line) { first_line = caret_row; }
        if(caret_row >= first_line + shown) { first_line = caret_row - shown + 1; }

        const float tx = window_x + field_left;
        const auto part = [&](std::size_t from, std::size_t to) {
            return std::string_view{visible_text()}.substr(from, to - from);
        };
        renderer.set_clip(window_x, row1_y, window_w, row1_h);
        for(std::size_t i = first_line; i < first_line + shown; i++) {
            if(marked) {
                renderer.draw_rect({tx - px_w(2.0f), first_top + line_pitch*static_cast<float>(i - first_line) - px_h(4.0f)},
                    {renderer.measure_text(part(lines[i].from, lines[i].to), scale).x + px_w(4.0f), cap_height*field_em + px_h(10.0f)},
                    glm::vec4(0.05f, 0.17f, 0.42f, 1.0f));
            }
            renderer.draw_text(part(lines[i].from, lines[i].to), tx,
                first_top + line_pitch*static_cast<float>(i - first_line), scale, text_colour);
        }
        const auto& last = lines.back();
        const bool last_shown = first_line + shown == lines.size();
        const float typed_w = renderer.measure_text(part(last.from, last.to), scale).x;
        float baseline = first_top + line_pitch*static_cast<float>(shown - 1);
        const float cap_h = cap_height*field_em;

        /*
         * **The end-of-text marker**: a hollow left-pointing triangle sitting
         * just past whatever you have typed, and it is always there — including
         * on an empty field, where it is the only thing in the row.
         *
         * Measured off the console (§7.5r): 13 x 19 texture px, a 1-2 px stroke,
         * grey 188 against the text's 214, starting 4 px after the last glyph.
         * Drawn as three thin quads rather than a glyph because the bundled font
         * has no U+25C1 — the same reason the band's arrows are primitives.
         */
        if(last_shown) {
            constexpr glm::vec4 mark_ink{0.532f, 0.532f, 0.532f, 1.0f};   // 188 sRGB
            const float mx = tx + typed_w + px_w(4.0f);
            const float my = baseline - px_h(1.0f);
            const float mw = px_w(13.0f), mh = px_h(19.0f);
            const float t = 1.6f;
            /* A thin quad from p to q, both given in texture px from (mx, my), so
             * the stroke keeps its width in both axes despite x and y being
             * fractions of different screen dimensions. */
            const auto stroke = [&](glm::vec2 p1, glm::vec2 q1) {
                const glm::vec2 d = q1 - p1;
                const float len = std::sqrt(d.x*d.x + d.y*d.y);
                if(len < 1e-4f) return;
                const glm::vec2 n{-d.y/len*t/2.0f, d.x/len*t/2.0f};
                using vertex = dreamrender::simple_renderer::vertex_data;
                const auto V = [&](glm::vec2 v) {
                    return glm::vec2{mx + px_w(v.x), my + px_h(v.y)};
                };
                const std::array quad{
                    vertex{V(p1 - n), mark_ink, {0.0f, 0.0f}},
                    vertex{V(q1 - n), mark_ink, {1.0f, 0.0f}},
                    vertex{V(p1 + n), mark_ink, {0.0f, 1.0f}},
                    vertex{V(q1 + n), mark_ink, {1.0f, 1.0f}},
                };
                renderer.draw_quad(quad);
            };
            const glm::vec2 tip{0.0f, 9.5f}, top{13.0f, 0.0f}, bot{13.0f, 19.0f};
            stroke(top, tip); stroke(tip, bot); stroke(top, bot);
            (void)mw; (void)mh;
        }
        renderer.reset_clip();

        /*
         * **The caret is a green underline under the character you just typed**,
         * not a vertical bar between characters. Measured off a capture of the
         * console: 8 x 2 texture px, sitting 7 px below the cap baseline,
         * spanning the glyph to the caret's left, in (115, 184, 49). It blinks at
         * 20 frames on / 19 off in a 20 fps sample — 0.5 s each way, which is the
         * 1 Hz this already used.
         *
         * It stays solid for half a second after each edit so it never blinks out
         * mid-word.
         */
        const auto now = std::chrono::steady_clock::now();
        const auto since_edit = std::chrono::duration<double>(now - last_edit).count();
        const auto phase = std::chrono::duration<double>(now - opened_at).count();
        if(since_edit < 0.5 || std::fmod(phase, 1.0) < 0.5) {
            constexpr glm::vec4 caret_ink{0.182f, 0.507f, 0.032f, 1.0f};   // (115,184,49)
            const std::string_view before = part(lines[caret_row].from, std::max(caret, lines[caret_row].from));
            baseline = first_top + line_pitch*static_cast<float>(caret_row - first_line);
            const float w = renderer.measure_text(before, scale).x;
            /* The glyph to the caret's left, so the underline sits under it. One
             * UTF-8 character back, not one byte. */
            std::size_t n = 1;
            while(n < before.size() && (static_cast<unsigned char>(before[before.size() - n]) & 0xC0) == 0x80) {
                n++;
            }
            const float prev_w = before.empty() ? 0.0f
                : renderer.measure_text(before.substr(before.size() - n), scale).x;
            const float uw = before.empty() ? px_w(8.0f) : prev_w;
            renderer.draw_rect({tx + w - uw, baseline + cap_h + px_h(7.0f)},
                {uw, px_h(2.0f)}, caret_ink);
        }
    }

    /* Row 2 — the key field: the 10x4 grid on the left, the candidate window on
     * the right. The grid is centred in the row's height; §7.5's 340 px row is
     * taller than the 216 px of keys it holds. */
    /*
     * The grid is **flush with the window's inner edge**, not inset by the
     * frame's 10 px cap. On the capture the window's left edge is at x 328.5 and
     * the first key seam at 327.44 — the grid starts where the window does, to
     * within the softness of the edge itself. `cap_left` is the nine-slice's cap
     * and still insets the *title*, which is a different measurement.
     */
    const float grid_x = window_x;
    /*
     * The grid sits at the **top** of row 2 and the two band rows fill the rest of
     * it, which is what §7.5's row heights are for: 8 + 216 (4 keys) + 8 + 108
     * (2 keys) = 340, the row exactly. An earlier revision centred the grid and
     * put a single invented band row down in row 3; the band is two rows of the
     * same 54 px keys as the grid, directly beneath it (§7.5c).
     */
    const float grid_y = row2_y + px_h(9.0f);   // key field top 263 -> first seam 269 = 6 px
    const float band_y = grid_y + grid_h + px_h(1.0f);


    /*
     * A key drawn from the console's **own texture** when the firmware skin is
     * present, and from the gradient otherwise.
     *
     * `draw_image_hslice` rather than a plain stretch: the bases are rounded
     * rectangles, and squashing a 144 px double down onto a 72 px single smears the
     * corners. The caps are ~6 px of the source, which is the corner radius.
     *
     * The colour constants above are still the fallback and still correct — they
     * were sampled from these very textures (§7.5f) — so the two paths agree, and
     * a missing asset changes fidelity rather than breaking the screen.
     */
    const auto skin_key = [&](const char* tex_name, float kx, float ky, float kw, float kh,
        glm::vec4 top, glm::vec4 bottom, bool focused = false, float alpha = 1.0f)
    {
        if(const auto* tex = xmb->osk_texture(tex_name)) {
            constexpr float cap_uv = 0.045f;   // ~6 px of a 144 px base
            /*
             * **The focused keycap is nearly opaque.** Its neighbours are
             * composited at `key_alpha` (0.445); it goes down at 0.925, with a
             * light wash of 0.150 over the top.
             *
             * That distinction is the whole thing, and it is why a wash alone
             * never worked. Reading a glyph-free strip down the focused key and
             * its unfocused neighbours on the capture, the lift is +30.7 over a
             * 147.7 pixel and +39.6 over a 195.8 one — it *grows* with the key's
             * own brightness, ratio near 1.20 at both ends. A blend toward white
             * necessarily lifts the dark end further; fit one to those two points
             * and it returns a negative alpha. But raising the cap's opacity does
             * exactly what is needed, because the art it reveals is brighter than
             * the field behind it at the bottom of the key and darker at the top.
             *
             * The numbers were closed against **our own renders**, not a model of
             * the art: two frames with known (cap alpha, plate) recover the cap's
             * per-row alpha and colour as this renderer actually samples them, and
             * the search then runs with no model of the texture left in it.
             *
             *     cap 0.925, wash 0.150                       rms  3.33
             *     cap 0.930, wash 0.130, plate 0.06 under     rms  3.15
             *     cap 0.945 over a white plate at 0.30        rms  6.36
             *     cap left at key_alpha, white wash over      rms 13.73
             *
             * 3.33 is closer than the *unfocused* key manages (4.06), so this is
             * the mechanism and not a better curve. The plate variant is inside the
             * noise of it and is not worth a second draw call.
             *
             * The wash goes down as two overlapping rects (see below), which
             * compound to `w + (1-w)*w/2` in the middle of the key — 0.150 each
             * gives the 0.22 that measured right as a single rect.
             *
             * Also settled: `BUTTON_FORCUS` is not involved. Over the cap it is far
             * too bright at the top; under it, its dipping gradient fits worse than
             * a flat plate (rms 8.57). It is a list-row highlight, as §7.5j said,
             * and the reason it kept nearly working is that the *shape* was right —
             * the lift map is a rounded rectangle filling the whole cap — while the
             * mechanism was not.
             */
            constexpr float focus_cap = 0.925f, focus_wash = 0.150f;
            renderer.draw_image_hslice(*tex, kx, ky, kw, kh, cap_uv,
                glm::vec4(1.0f, 1.0f, 1.0f, focused ? focus_cap : alpha));
            if(focused) {
                /*
                 * Inset by the cap's corner radius. The cap is a rounded rectangle
                 * in its own alpha, so a wash drawn to the full rect lights the
                 * four corners the cap does not cover and squares it off — visible
                 * at 10x as a hard corner where the console has an arc. The lift
                 * map of the console's focused key is a rounded rectangle, radius
                 * about 5 px.
                 *
                 * Insetting a single rect on all four sides overshoots — the key is
                 * only 36 px tall, so 4 px off each end costs a fifth of it and the
                 * profile rms went from 5.2 to 12.9. Two overlapping rects instead,
                 * one inset horizontally and one vertically at half strength: their
                 * union is a chamfered rectangle, which is as close to an arc as
                 * axis-aligned quads get, and it leaves the middle of the key —
                 * where the profile is measured — alone.
                 */
                const float r = px_w(5.0f), rv = px_h(2.0f);
                renderer.draw_rect({kx + r, ky}, {kw - 2.0f*r, kh},
                    glm::vec4(1.0f, 1.0f, 1.0f, focus_wash));
                renderer.draw_rect({kx, ky + rv}, {kw, kh - 2.0f*rv},
                    glm::vec4(1.0f, 1.0f, 1.0f, focus_wash*0.5f));
            }
            return;
        }
        draw_key(renderer, kx, ky, kw, kh, top, bottom);
    };
    /*
     * **The band's words are drawn as text.** `<LOCALE>_LABEL_*` is not usable.
     *
     * Those textures are 140x44 pure-white alpha masks, and as extracted the word
     * **does not fit**: `EN_LABEL_MODE` contains "Input Mod" and half of the final
     * "e", cut flush at x=139 of 140. `EN_LABEL_CLOSE` loses the "r" of "Enter" the
     * same way. Their opaque content runs to the texture's last column, so nothing
     * is being cropped on the way in by this code — the extracted asset is already
     * truncated.
     *
     * The console plainly shows "Input Mode" and "Enter" in full, so it is not
     * drawing these for English. Either the firmware sets that word as text, or
     * these masks are a fallback for locales whose word is short enough. Drawing
     * them was tried three ways — full key width, the art's own 140-in-144 inset,
     * and squeezed by the aspect — and every one clipped the same letters, which is
     * the tell that the source is wrong rather than the placement.
     *
     * So: text, in Rodin, in the console's measured ink. Left as a live question in
     * docs/research/RESEARCH-PLAN.md rather than papered over — the extraction is worth a
     * second look, because a 140 px label that cannot hold its own word is more
     * likely a dump artefact than Sony shipping a broken asset.
     */

    /* Bases first, then every keycap — the same two passes the band needs. The
     * caps sit hard right in their keys, so drawing base-then-cap per key let the
     * next key's base paint over its neighbour's letter: pushing the cap right
     * made the *measured* glyph move left, which is the signature of it being
     * overdrawn rather than mispositioned. */
    for(unsigned int pass = 0; pass < 2; pass++) {
    for(unsigned int r = 0; r < rows; r++) {
        for(unsigned int c = 0; c < columns; c++) {
            const float x = grid_x + key_w*static_cast<float>(c);
            const float y = grid_y + key_h*static_cast<float>(r);
            const bool focused = (beside == side::none && cursor_row == r && cursor_col == c);
            if(pass == 0) {
                hits.push_back({x, y, key_w, key_h, side::none, r, c});
                /* A one-pixel gutter so neighbouring keys read as separate caps
                 * rather than one sheet. */
                /*
                 * **The grid keys are composited at about half opacity**, the same
                 * way the band's are (`band_alpha`), and this is measured rather
                 * than styled. Sampling one key's gradient at nine heights in both
                 * frames and solving `console = a*ours + (1-a)*bg` for a, against
                 * the key field's own grey:
                 *
                 *     height    12%   25%   37%   50%   62%   75%   87%
                 *     a         .55   .55   .53   .51   .50   .49   .51
                 *
                 * One constant across the whole gradient — which is what says the
                 * difference is an alpha and not a different set of endpoint
                 * colours. Drawn solid, our key peaked at 237 where the console's
                 * peaks at 197, and that 40-count blowout is what read as "too
                 * white" beside the console however the palette was retuned.
                 *
                 * The 0.445 is then closed on the render rather than taken from
                 * that solve: at 0.53 the face peaked at 205, and with the key
                 * field's background measured at 155 in both frames (console 153,
                 * ours 156) that fixes the solid peak at 249, which wants 0.445 to
                 * land on 197.
                 */
                constexpr float key_alpha = 0.445f;
                skin_key("BUTTON_BASE_WHITE",
                    x + px, y + px, key_w - 2.0f*px, key_h - 2.0f*px,
                    focused ? focus_top : key_top, focused ? focus_bottom : key_bottom,
                    focused, key_alpha);
                continue;
            }

            /*
             * The keycap, centred on the key's **visible body** rather than on its
             * texture. `BUTTON_BASE_*` is 72x54 with uneven transparent margins —
             * the alpha runs 42 at the top against 169 at the bottom — so the key
             * you see sits low and right of the texture's centre, and text centred
             * on the texture looks off even when the key itself is placed
             * perfectly.
             *
             * **The keycap is right-aligned, not centred.** Measured across 28 keys
             * of the capture, the glyph's centre sits at **0.763 of the key width**
             * against 0.5 for centred — it hugs the right side, with the console's
             * own bottom-right bias. Ours sat at 0.524, 17 texture px out, and it is
             * the most visible difference in a side-by-side.
             *
             * Worth recording *how that was missed*: an earlier pass cross-correlated
             * whole key cells against the capture and reported a horizontal residual
             * of zero. That measurement was dominated by the key body and its
             * gradient, which do line up — it was simply blind to where the glyph sat
             * inside them. Measuring the ink's own bounding box says otherwise.
             *
             * The vertical 3.1 stands, and comes from the art: `BUTTON_BASE_*` is
             * 72x54 with uneven transparent margins (alpha 42 at the top against 169
             * at the bottom), so the visible key sits low in its own cell.
             */
            /*
             * Re-fitted against the corrected grid (§7.5n). With the scale at 2/3
             * the horizontal offset was already right — measured across all 39
             * shared keycaps the median dx is -0.49 px, so 20.3 becomes 21.0 and
             * that is the whole of it. Most of the 6 px left bias an earlier pass
             * measured was the grid being 2 % narrow, not the offset.
             *
             * The vertical was genuinely wrong: median dy -2.74 px, our labels
             * sitting that much high in every row. 3.1 + 2.74/(2/3) = 7.2.
             */
            constexpr float cap_dx = 21.0f, cap_dy = 7.2f;
            const std::string label = key_at(r, c);
            const float scale = text_scale(key_label_em);
            const float w = renderer.measure_text(label, scale).x;
            renderer.draw_text(label, x + (key_w - w)/2.0f + px_w(cap_dx),
                y + key_h/2.0f - cap_height*key_label_em/2.0f + px_h(cap_dy),
                scale, label_colour);
        }
    }
    }   // pass

    /*
     * The candidate window. docs/research/RESEARCH-PLAN.md §22 settles the scope: build the
     * IME's *chrome* because it sets the geometry, but do not reverse-engineer
     * Sony's conversion or prediction engine. So the frame is drawn at its real
     * place and size and stays empty — the keyboard is the right shape, and
     * nothing pretends to predict.
     */
    const float cand_x = grid_x + grid_w + px_w(8.0f);
    const float cand_w = window_x + window_w - cap_right - cand_x;
    {
        /* It spans the grid **and the band's first row** — measured off a real
         * capture: the word list runs down to the level of Line Break, and only
         * the Prediction toggle and the mode indicator sit below it. */
        /* It starts level with the grid — both begin at the same y in a real
         * capture — and runs ~30 texture px past it. It does **not** swallow a
         * whole band row: an earlier pass read that off a screenshot whose
         * prediction *list was populated*, which makes the window taller. With the
         * list empty, which is all this build ever draws (§22), it is this. */
        if(cand_w > 0.0f) {
            const float ch = grid_h + px_h(15.0f);
            /*
             * The candidate window is its own **nine-slice**
             * (`CANDIDATE_WINDOW<r>x<c>`): 10 px left cap, 19 px right, a 9 px top
             * and an 18 px bottom, with the middles stretching. A flat plate was a
             * stand-in for it.
             */
            /*
             * Tinted down. The console's candidate window fills at 111 where ours
             * drew the same art at 133, measured across its whole interior in both
             * frames, so the art is a shade lighter than the console composites it.
             * Unlike the keys this is not an alpha — the window is *darker* than
             * the 155 field it sits on, so blending toward the field can only
             * lighten it.
             *
             * Its rect is measured too: the console's runs x 813..939 and
             * y 271..423, against a grid at x 327.4..807.4 and y 269..413. That is
             * an 8 px gutter (not 16), a 17 px right cap (not 20), and a height of
             * grid + 15 (not grid + 30) — it overhangs the grid by a third of what
             * this drew.
             */
            constexpr glm::vec4 cand_tint{0.660f, 0.660f, 0.660f, 1.0f};
            const auto* cw00 = xmb->osk_texture("CANDIDATE_WINDOW0x0");
            if(cw00 != nullptr) {
                /*
                 * The right and bottom caps carry a **drop shadow past their solid
                 * part**, like the window frame's do: `CANDIDATE_WINDOW1x2` is 19
                 * wide and holds alpha 242 for eight columns before decaying to 4,
                 * `2x1` is 18 tall and solid for seven rows. Sizing the middles
                 * against the full 19 and 18 pulled the panel's visible edge that
                 * far inside where it belongs — ours ended at x 928 against the
                 * console's 938. The caps are anchored to the panel's edge by their
                 * solid width and the shadow hangs outside it.
                 */
                const float lw = px_w(10.0f), rw = px_w(19.0f), rs = px_w(8.0f);
                const float th = px_h(9.0f),  bh = px_h(18.0f), bs = px_h(7.0f);
                const float mw = cand_w - lw - rs, mh = ch - th - bs;
                const std::array<float, 3> xs{cand_x, cand_x + lw, cand_x + cand_w - rs};
                const std::array<float, 3> ws{lw, mw, rw};
                const std::array<float, 3> ys{grid_y, grid_y + th, grid_y + ch - bs};
                const std::array<float, 3> hs{th, mh, bh};
                /*
                 * **The shadow is cropped off, not hung outside.** The right and
                 * bottom caps carry 11 and 11 rows/columns of drop shadow past
                 * their solid part, and letting it fall outside the panel puts a
                 * dark outline on the window's own frame — a thin black rectangle
                 * around the prediction panel, which is what the author kept seeing on
                 * the right (2026-08-20). On the console that shadow lands on the
                 * *wallpaper*, because the panel is the window's edge; here it is
                 * inset, so there is nothing for it to fall on but frame.
                 *
                 * So the outer column and row draw only their solid fraction:
                 * 8 of 19 across, 7 of 18 down.
                 */
                /*
                 * Half a texel short of the seam: sampling right up to column 8
                 * lets the filter reach into it, and column 8 is **pure black**.
                 * That removes a real hairline at the panel's own cap.
                 *
                 * It is **not** what the author kept seeing on the right, though —
                 * that was chased down by drawing the keyboard with this whole
                 * panel disabled, and the dark edge stayed. It is the *window's*
                 * drop shadow falling on the wallpaper outside the frame, plus
                 * `tbase2x2`, the divider column the frame puts between the grid
                 * and the panel. Both are the console's own art doing what it is
                 * for.
                 */
                constexpr float rsolid = (8.0f - 0.5f)/19.0f;
                constexpr float bsolid = (7.0f - 0.5f)/18.0f;
                const std::array<float, 3> dw{lw, mw, rs};
                const std::array<float, 3> dh2{th, mh, bs};
                for(int r2 = 0; r2 < 3; r2++) {
                    for(int c2 = 0; c2 < 3; c2++) {
                        const std::string nm = "CANDIDATE_WINDOW" + std::to_string(r2)
                            + "x" + std::to_string(c2);
                        const auto* t = xmb->osk_texture(nm);
                        if(t == nullptr) { continue; }
                        const float u1 = c2 == 2 ? rsolid : 1.0f;
                        const float v1 = r2 == 2 ? bsolid : 1.0f;
                        renderer.draw_image_uv(*t, xs[c2], ys[r2], dw[c2], dh2[r2],
                            glm::vec4(0.0f, 0.0f, u1, v1), cand_tint);
                    }
                }
            } else {
                draw_plate(renderer, cand_x, grid_y, cand_w, ch, panel_fill, panel_rim);
            }
            /*
             * The candidates. Measured off the console: rows at a **26.7 px**
             * pitch, the first row's ink 14.5 px below the window's top, text
             * inset 10.5 px from its left edge, in 233/255 white. Eight fit.
             */
            {
                constexpr glm::vec4 cand_ink{0.786f, 0.786f, 0.786f, 1.0f};   // 233 sRGB
                const float scale = text_scale(chrome_em);
                const auto list = candidates();
                const float row_h = px_h(26.7f);
                const unsigned int shown = std::min<unsigned int>(
                    static_cast<unsigned int>(list.size()),
                    static_cast<unsigned int>((ch - px_h(20.0f))/row_h));
                /*
                 * **Clipped to the panel.** A candidate longer than the box used
                 * to run out of it and across the whole screen — the prediction
                 * list is a fixed-width column and its contents belong inside it
                 * (2026-08-21).
                 */
                list_size = shown;
                if(beside == side::list && list_row >= shown) {
                    if(shown == 0) { beside = side::none; } else { list_row = shown - 1; }
                }
                renderer.set_clip(cand_x, grid_y, cand_w, ch);
                for(unsigned int i2 = 0; i2 < shown; i2++) {
                    const float ly = grid_y + px_h(14.5f) + row_h*static_cast<float>(i2);
                    hits.push_back({cand_x, ly - px_h(6.0f), cand_w - px_w(20.0f), row_h, side::list, i2, 0});
                    if(beside == side::list && list_row == i2) {
                        renderer.draw_rect({cand_x + px_w(4.0f), ly - px_h(6.0f)}, {cand_w - px_w(27.0f), row_h},
                            glm::vec4(1.0f, 1.0f, 1.0f, 0.30f));
                    }
                    renderer.draw_text(list[i2], cand_x + px_w(10.5f),
                        grid_y + px_h(14.5f) + row_h*static_cast<float>(i2),
                        scale, cand_ink);
                }
                renderer.reset_clip();
            }

            /*
             * **No scroll bar.** `SCROLL_BASE` and `SCROLL_KNOB` are real, and this
             * drew them on the reasoning that the console keeps the track visible
             * even with nothing in the list. It does not: across the candidate
             * window's full height the capture reads a flat 111 out to x=938, where
             * the window's own frame starts, with no track anywhere in it. Ours put
             * a 190-bright bar at 930-936, which is the single most obvious thing
             * left on that side of the window.
             *
             * The textures stay extracted for when there is a list to scroll (§22
             * keeps the prediction engine out of scope, so that is not now).
             */
        }
    }

    /*
     * The function band — two rows of ten, colour-coded the console's way
     * (§7.5c): gold for the character-set keys, blue for editing, mint for mode
     * and commit. The tints are `BUTTON_BASE_O` / `_SHORT`+`_B` / `_P`+`_G` read
     * off the art, each key a vertical gradient lighter at the top like every
     * other key here.
     */
    {
        /* Sampled off `BUTTON_BASE_O` and `_P`/`_G`, same as the pairs above:
         * dark at the top, light at the bottom. */
        const auto tint_of = [&](fn_tint t) -> std::pair<glm::vec4, glm::vec4> {
            switch(t) {
                /* BUTTON_BASE_E — olive, green above red. The full keyboard's
                 * character-set colour; `_O`'s gold belongs to the phone panel. */
                case fn_tint::gold: return {glm::vec4(0.667f, 0.718f, 0.396f, 1.0f),   // E 25%
                                            glm::vec4(0.894f, 0.925f, 0.710f, 1.0f)};  // E 75%
                case fn_tint::mint: return {glm::vec4(0.392f, 0.718f, 0.580f, 1.0f),   // P 25%
                                            glm::vec4(0.698f, 0.925f, 0.831f, 1.0f)};  // P 75%
                case fn_tint::blue:
                default:            return {fn_top, fn_bottom};
            }
        };

        /*
         * The cursor keys, the mini-keyboard key and the symbol key are **shapes,
         * not text**. The bundled Play-Regular has 827 glyphs and not one
         * geometric shape in it — no U+25B2/25BC/25C0/25B6, no arrows, no
         * U+263A — so a ▲ in a string renders as *nothing*, which looks exactly
         * like a layout bug and is how the old overflow marker had been invisible
         * all along. Drawn from primitives instead, so the band does not depend on
         * a font that happens to carry dingbats.
         *
         * Each triangle is eight stacked slices: ~48 vertices, and there are four
         * of them. That is deliberate restraint — `simple_renderer` holds 4096
         * vertices a frame and this band is already 15 keys (docs/TESTING.md).
         */
        /*
         * A triangle as **one quad with its far edge collapsed to a point** —
         * `draw_quad` takes four vertices, so putting two of them in the same place
         * gives an exact triangle for six vertices and no seams.
         *
         * It used to be a stack of horizontal slices. That is fine for a large
         * shape and wrong for this one: the band's arrows are about 14 px tall at
         * 720p, so twenty slices are sub-pixel, each antialiases to partial
         * coverage, and the arrow comes out striped *and* washed out. Raising the
         * slice count made it worse, which is the tell that the primitive was the
         * problem rather than its resolution.
         */
        const auto triangle = [&](float cx, float cy, float hw, float hh,
            unsigned int dir, glm::vec4 col)
        {
            using vertex = dreamrender::simple_renderer::vertex_data;
            glm::vec2 a, b, tip;
            switch(dir) {
                case 0:  a = {cx - hw, cy + hh}; b = {cx + hw, cy + hh}; tip = {cx, cy - hh}; break;
                case 1:  a = {cx - hw, cy - hh}; b = {cx + hw, cy - hh}; tip = {cx, cy + hh}; break;
                case 2:  a = {cx + hw, cy - hh}; b = {cx + hw, cy + hh}; tip = {cx - hw, cy}; break;
                default: a = {cx - hw, cy - hh}; b = {cx - hw, cy + hh}; tip = {cx + hw, cy}; break;
            }
            const std::array tri{
                vertex{{a.x, a.y},     col, {0.0f, 0.0f}},
                vertex{{b.x, b.y},     col, {1.0f, 0.0f}},
                vertex{{tip.x, tip.y}, col, {0.0f, 1.0f}},
                vertex{{tip.x, tip.y}, col, {1.0f, 1.0f}},
            };
            renderer.draw_quad(tri);
        };

        /*
         * The pad-button badge at a key's top-left corner, as the console prints
         * it, from the firmware's own 74x28 pills.
         */
        const auto pill_badge = [&](float kx, float ky, std::string_view text) {
            /* The console's own 74x28 pill. **All six exist**, L2 and R2 included:
             * an earlier note said the firmware carried those two only together in
             * `LR2_HELP` and drew them by hand. Found by listing every OSK texture
             * against the ones this file references. */
            const std::string art = "LABEL_" + std::string{text};
            if(const auto* tex = xmb->osk_texture(art)) {
                /*
                 * Drawn at the art's natural 74x28, which is the principled scale:
                 * the canvas is **fixed-width and the pill inside it is not**.
                 * `LABEL_L1`'s pill occupies x 5..32 of the 74, `LABEL_SELECT`'s
                 * x 5..71 — the canvas is sized for the longest label, so blitting
                 * it 1:1 onto a 72 px key sizes every pill correctly by itself.
                 * Scaling the canvas up to make L1 "look right" made SELECT and
                 * START overflow and swallow the arrows beneath them.
                 */
                /*
                 * Placed against the console's, not the key's corner: its pill ink
                 * starts at x 6, y 1 of the key where ours started at 8, 4, so the
                 * badge sits flush with the left edge and overhangs the top by a
                 * couple of pixels — which is why it reads as sitting *on* the key
                 * rather than inside it.
                 */
                const float bh = px_h(28.0f), bw = px_w(74.0f);
                renderer.draw_image_uv(*tex, kx, ky - px_h(3.5f), bw, bh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
                return;
            }
            const float scale = text_scale(chrome_em*0.72f);
            const float tw = renderer.measure_text(text, scale).x;
            const float pw = tw + px_w(10.0f), ph = px_h(19.0f);
            const float bx = kx + px_w(3.0f), by2 = ky + px_h(1.0f);
            dreamrender::simple_renderer::params prm{};
            prm.border_radius = {ph/2.0f, ph/2.0f, ph/2.0f, ph/2.0f};
            prm.aspect_ratio = 1.0f;
            renderer.draw_rect({bx, by2}, {pw, ph}, glm::vec4(0.10f, 0.13f, 0.18f, 0.88f), prm);
            renderer.draw_text(text, bx + (pw - tw)/2.0f,
                by2 + ph/2.0f - cap_height*chrome_em*0.72f/2.0f, scale,
                glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));
        };
        /*
         * The same slot for △ and □. **The console's own art, not the shell's
         * button glyph.** `LABEL_TRIANGLE` and `LABEL_SQUARE` are 74x28 with their
         * ink at x 6..25, y 5..25 — the identical canvas as the L1/SELECT pills, so
         * they place themselves exactly as those do. The shell's glyph drew a bare
         * white outline where the console has a dark rounded badge with the shape
         * inside it, which is why these two showed up in the difference map as
         * brightly as they did.
         */
        const auto glyph_badge = [&](float kx, float ky, ::action a, const char* art) {
            if(const auto* tex = xmb->osk_texture(art)) {
                renderer.draw_image_uv(*tex, kx, ky - px_h(3.5f), px_w(74.0f), px_h(28.0f),
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
                return;
            }
            const float sz = px_h(19.0f);
            xmb->draw_button_glyph(renderer, a, kx + px_w(4.0f), ky + px_h(1.0f), sz, false);
        };

        /* A filled dot, for the symbol key's two faces. `r_px` is in the same
         * 512-px-window units every other measurement here uses. */
        const auto dot = [&](float cx, float cy, float r_px, glm::vec4 col) {
            const float rx = px_w(r_px), ry = px_h(r_px);
            dreamrender::simple_renderer::params p{};
            p.border_radius = {ry, ry, ry, ry};
            p.aspect_ratio = 1.0f;
            renderer.draw_rect({cx - rx, cy - ry}, {2.0f*rx, 2.0f*ry}, col, p);
        };

        /*
         * **Two passes: every base first, then every face.**
         *
         * Drawn in one pass, a key's base painted over the *previous* key's label
         * where that label reached its own right edge — "Input Mode" lost its "e"
         * and "Enter" its "r". The `<LOCALE>_LABEL_*` art runs its glyphs to the
         * edge of the 140 px label by design (it is right-aligned), so the overlap
         * is inherent and insetting the label to dodge it just clips the same
         * letters a different way.
         */
        for(unsigned int pass = 0; pass < 2; pass++) {
        for(unsigned int b = 0; b < band_rows; b++) {
            const auto& fns = function_row(b);
            const float y = band_y + key_h*static_cast<float>(b);
            float x = grid_x;
            for(unsigned int i = 0; i < fns.size(); i++) {
                const float w = key_w*static_cast<float>(fns[i].span);
                const bool focused = (beside == side::none && cursor_row == rows + b && cursor_col == i);
                const auto [top, bottom] = tint_of(fns[i].tint);

                /* The firmware keeps a separate base for single and double width
                 * in blue and mint (`_B_S`/`_B`, `_P`/`_G`) and only a single in
                 * olive (`_E`), which is all the character-set keys ever are. */
                const bool dbl = fns[i].span > 1;
                const char* base = "BUTTON_BASE_WHITE";
                switch(fns[i].tint) {
                    case fn_tint::gold: base = "BUTTON_BASE_E"; break;
                    case fn_tint::mint: base = dbl ? "BUTTON_BASE_G" : "BUTTON_BASE_P"; break;
                    case fn_tint::blue: base = dbl ? "BUTTON_BASE_B" : "BUTTON_BASE_B_S"; break;
                }
                if(pass == 0) {
                    /*
                     * The band's coloured keys are **composited at roughly half
                     * opacity** over the frame's grey panel, not drawn solid.
                     *
                     * Measured: the console's band keys sit at saturation ~38 where
                     * a solid blit of the same art gives ~77 — exactly double — and
                     * they are darker with it (green 180 against 214). Solving
                     * rendered = a*art + (1-a)*panel against the 151 panel grey
                     * gives a = 0.45 / 0.46 / 0.57 from the gold key's three
                     * channels. One alpha explains the whole difference, which is
                     * why this is a single constant and not three retuned colours.
                     */
                    constexpr float band_alpha = 0.47f;
                    skin_key(base, x + px, y + px, w - 2.0f*px, key_h - 2.0f*px,
                        focused ? focus_top : top, focused ? focus_bottom : bottom,
                        focused, band_alpha);
                    hits.push_back({x, y, w, key_h, side::none, rows + b, i});
                    x += w;
                    continue;      // faces are pass 1, after every base is down
                }

                const float cx = x + w/2.0f, cy = y + key_h/2.0f;
                /* An 11-px half-extent both ways, so the arrows read square
                 * rather than stretched. */
                const float aw = px_w(11.0f), ah = px_h(11.0f);
                /*
                 * The arrows are the **same ink as the band's words**. Measured on
                 * the capture, the darkest 30 pixels of the up-arrow key average
                 * (2.0, 51.0, 93.0) against (7.4, 55.7, 96.1) for "Backspace" —
                 * the same near-black navy, so there is no second colour here to
                 * carry. It was (0.13, 0.30, 0.62), which the linear pipeline
                 * (see `label_colour`) put on screen at a pale (100, 148, 208).
                 */
                const glm::vec4 arrow_ink = band_label_ink;

                /*
                 * The cursor arrows are **drawn**, and the art is deliberately not
                 * used.
                 *
                 * `LABEL_UP` and friends are real 72x54 keycaps, but their solid
                 * arrow sits in the bottom-right corner (x 54..71, y 33..43) under a
                 * wide soft halo, and the console does not place its band arrows
                 * there: side by side, the console's are larger, vertically centred
                 * and a muted slate rather than a saturated blue. Blitting the whole
                 * texture tinted the halo and greyed the key; blitting just the
                 * corner put a small arrow in the wrong place. Primitives give exact
                 * control over all three, so they win here.
                 *
                 * Size, position and ink below are matched to the capture.
                 */
                /*
                 * **They are not square, and they are not centred.** Isolating the
                 * navy ink in the capture (blue at least 40 above red, and dark)
                 * gives, inside a 47x35 key:
                 *
                 *     up/down     12 wide x  7 tall   centre (31.5, 22.0)
                 *     left/right   8 wide x 12 tall   centre (32.5, 20.5)
                 *
                 * So each arrow is *flattened along its own axis* — a wide shallow
                 * chevron pointing up, a narrow tall one pointing left — and both
                 * sit at 0.68 of the key's width, the same right-hand bias the
                 * keycaps have. This drew all four as 13x13 centred at 0.47, which
                 * is why they read as chunky and too far left beside the console's.
                 *
                 * The half-extents below are a little over half those figures
                 * because a triangle's tip tapers away under the ink threshold the
                 * measurement uses — they are closed on the re-measured render, not
                 * computed from the table.
                 */
                const auto arrow_key = [&](unsigned int dir) {
                    const bool vertical = (dir < 2);
                    const float hw = vertical ? key_w*0.142f : key_w*0.083f;
                    const float hh = vertical ? key_h*0.099f : key_h*0.185f;
                    triangle(x + w*0.68f, y + key_h*0.60f, hw, hh, dir, arrow_ink);
                };
                if(url && (fns[i].action == fn::accent_set || fns[i].action == fn::line_break)) {
                    x += w;         // blank and dead, as on the console
                    continue;
                }
                switch(fns[i].action) {
                    case fn::cursor_up:    arrow_key(0); break;
                    case fn::cursor_down:  arrow_key(1); break;
                    case fn::caret_left:   arrow_key(2); break;
                    case fn::caret_right:  arrow_key(3); break;
                    /* The mini keyboard's icon is a 3x3 block of keys. */
                    case fn::mini_keyboard: {
                        /*
                         * **`MODE_10KEY`, not `MODE_FULLKEY`.** The key switches
                         * *to* the ten-key, so it carries the ten-key's icon: a
                         * clean 3x3. `MODE_FULLKEY` is the 4x3-with-a-spacebar
                         * that the *mini* keyboard shows to come back here, and
                         * drawing it was the reason this icon read as a size
                         * problem — it was the wrong picture, scaled to hide it.
                         * `MODE_10KEY`'s ink is 29x21 of a 72x54 canvas, which at
                         * the key's natural size is 19.3x14 against the console's
                         * measured 19x14. No scaling, no nudge.
                         */
                        if(const auto* t = xmb->osk_texture("MODE_10KEY")) {
                            /* 1.5 and 3 texture px, which is where the console's
                             * (24.0, 18.5) sits against this art's (25.0, 20.5). */
                            renderer.draw_image_uv(*t, x - px_w(1.5f), y - px_h(3.0f), w, key_h,
                                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), band_label_ink);
                            break;
                        }
                        const float sw = px_w(5.0f), sh = px_h(5.0f);
                        const float gw = px_w(9.0f), gh = px_h(9.0f);
                        for(int r = 0; r < 3; r++) {
                            for(int c = 0; c < 3; c++) {
                                renderer.draw_rect(
                                    {cx + (static_cast<float>(c) - 1.0f)*gw - sw/2.0f,
                                     cy + (static_cast<float>(r) - 1.0f)*gh - sh/2.0f},
                                    {sw, sh}, arrow_ink);
                            }
                        }
                        break;
                    }
                    /*
                     * `MODE_SYMBOL_PICT` — the keycap reads **`#/` then a face**,
                     * not two faces. Read off the texture; an earlier pass had it
                     * as "☺/☻" from squinting at a 21-px-wide crop of Sony's
                     * figure, which is exactly the kind of guess the art settles.
                     */
                    case fn::symbol: {
                        /*
                         * **The console writes `@#:`** on this key, plainly and in
                         * the band's ink, left-aligned in the cap. Not the
                         * `MODE_SYMBOL_PICT` art, which this drew until the capture
                         * was there to check it against — that texture exists, and
                         * reading "#/" plus a face off it was right about the
                         * *texture*, but the running console does not put it here.
                         * §7.5's own tiering says a T1 capture outranks a T2
                         * resource, so the capture wins.
                         */
                        /*
                         * And it is `MODE_SYMBOL`, the console's own art, now that
                         * the extractor is not eating a row's worth of bytes
                         * (§7.5o). Its ink sits at x 14..56, y 31..47 of the 72x54
                         * canvas, which at the key's natural size lands at x
                         * 9.3..37.3 — the console's measures 9.6..37.6, so the art
                         * places itself and only the vertical needs the 4.5 px
                         * nudge below. Drawn as a string it came out 23 px wide
                         * against the console's 29.
                         */
                        if(const auto* t = xmb->osk_texture("MODE_SYMBOL")) {
                            renderer.draw_image_uv(*t, x - px_w(3.0f), y - px_h(4.5f), key_w, key_h,
                                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), band_label_ink);
                            break;
                        }
                        const float scale = text_scale(chrome_em);
                        renderer.draw_text("@#:", x + px_w(6.0f),
                            cy - cap_height*chrome_em/2.0f, scale, band_label_ink);
                        break;
                    }
                    default: {
                        /*
                         * The word labels are **the console's own art**, at last.
                         * `EN_LABEL_SPACE` / `_DELETE` / `_RETURN` / `_MODE` /
                         * `_CLOSE`, one set per locale, 140x44 each — exactly five,
                         * which is exactly the number of double-width keys (§7.5f).
                         *
                         * §7.5i had these written off as unusable: `EN_LABEL_MODE`
                         * decoded to "Input Mod" and half an "e", `_CLOSE` lost the
                         * "r" of "Enter". That was the extractor, not the firmware —
                         * every uncompressed GIM in these plugins starts 16 bytes
                         * later than its header says, so each row came out rolled
                         * left by 16/bytes-per-pixel columns with the overflow
                         * wrapped round to the far side. At 140 wide on a 144 pitch
                         * that is exactly one lost letter. Fixed in
                         * `tools/ps3-assets/gim2png.py`, where the DXT path had
                         * already found the same off-by-one-alignment-unit and
                         * worked around it.
                         *
                         * 140 texture px come to 93.3 on screen and a double key is
                         * 96, so the art goes down at its natural size against the
                         * key's right edge — no scaling, which is how the words end
                         * up right-aligned without anything here aligning them.
                         */
                        const char* art = nullptr;
                        switch(fns[i].action) {
                            case fn::backspace:  art = "EN_LABEL_DELETE"; break;
                            case fn::space:      art = "EN_LABEL_SPACE";  break;
                            case fn::line_break: art = "EN_LABEL_RETURN"; break;
                            case fn::input_mode: art = "EN_LABEL_MODE";   break;
                            case fn::enter:      art = "EN_LABEL_CLOSE";  break;
                            default: break;
                        }
                        const auto* label_tex = art != nullptr ? xmb->osk_texture(art) : nullptr;
                        if(label_tex != nullptr) {
                            const float lw = px_w(140.0f), lh = px_h(44.0f);
                            renderer.draw_image_uv(*label_tex,
                                x + w - lw + px_w(1.5f), y + (key_h - lh)/2.0f + px_h(1.5f), lw, lh,
                                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), band_label_ink);
                        } else if(!fns[i].label.empty()) {
                            /*
                             * The single-cell words — `a/a` and `a/A` — have no art
                             * of their own, so they stay text. Measured against the
                             * console's: its ink sits at x 19..39 y 19..28 of a
                             * 48x36 key against ours at 23..42 and 15..25, so 3 px
                             * left and 4 px down.
                             */
                            const float em = chrome_em;
                            const float scale = text_scale(em);
                            const float tw = renderer.measure_text(fns[i].label, scale).x;
                            renderer.draw_text(fns[i].label, x + w - tw - px_w(14.5f),
                                cy - cap_height*em/2.0f + px_h(9.5f),
                                scale, band_label_ink);
                        }
                        break;
                    }
                }

                /*
                 * The pad button printed on the key, top-left. The console bakes
                 * these too — `LABEL_TRIANGLE`, `LABEL_SQUARE` as the shapes and
                 * `LABEL_L1`, `LABEL_R1`, `LABEL_SELECT`, `LABEL_START` as 74x28
                 * pills — which is the firmware confirming the pad map a third
                 * time, on the art itself (§7.5f).
                 *
                 * All eight come from the console's art. L1/R1/L2/R2/SELECT/START
                 * are not in the `action` enum and cannot be, so they are drawn as
                 * the pills the console draws — the label is honest either way: it says which console
                 * button does this, and on this build the on-screen key is how you
                 * reach it.
                 */
                switch(fns[i].action) {
                    case fn::space:     glyph_badge(x, y, ::action::options, "LABEL_TRIANGLE"); break;
                    case fn::backspace: glyph_badge(x, y, ::action::extra,   "LABEL_SQUARE");   break;
                    case fn::accent_set:   pill_badge(x, y, "L2"); break;
                    case fn::case_toggle:  pill_badge(x, y, "R2"); break;
                    case fn::caret_left:   pill_badge(x, y, "L1"); break;
                    case fn::caret_right:  pill_badge(x, y, "R1"); break;
                    case fn::input_mode:   pill_badge(x, y, "SELECT"); break;
                    case fn::enter:        pill_badge(x, y, "START"); break;
                    default: break;
                }
                x += w;
            }
        }
    }
        }   // pass

    /*
     * The right-hand column, beside the band — **not** part of the ten cells.
     *
     * Sony's screenshot puts three things here, level with the two band rows, and
     * blending this render over it (overlay-compare.py) is what showed they were
     * missing: level with band row 1, the **Prediction** toggle and the **`a 0`**
     * mode indicator; level with band row 2, **Copy** and **Paste** — which is
     * what `in_key_copy.jpg`'s two keys are, captioned "Copies or pastes text".
     * Copy and paste are therefore *outside* the band, which is why the band still
     * sums to ten without them.
     *
     * The Prediction/indicator split is measured (0.68/0.32 of the column). The
     * copy and paste keys are drawn as two equal halves: the reference shows them
     * inset from the column's left edge by an amount too small to measure reliably
     * at 351 px, so the inset is **not** reproduced rather than invented.
     */
    if(cand_w > 0.0f) {
        /*
         * Measured off the capture, all of it. The bar begins where the candidate
         * window ends (console: window 271..423, bar 424..445) and runs from the
         * candidate column's left edge to just inside the window's right one
         * (811..947). It is a flat plate at 76/255 — no rim; the rim this used to
         * draw is not on the console.
         */
        const float right_edge = window_x + window_w - px_w(5.0f);
        const float bar_y = grid_y + grid_h + px_h(15.0f);
        const float bar_h = px_h(33.0f);
        constexpr glm::vec4 bar_plate{0.073f, 0.073f, 0.074f, 1.0f};       // 76 sRGB
        constexpr glm::vec4 pred_text{0.527f, 0.730f, 0.815f, 1.0f};       // (192,222,233)
        renderer.draw_rect({cand_x, bar_y}, {right_edge - cand_x, bar_h}, bar_plate);
        {
            /* 0.79 em, not 0.9: the console's "Prediction" measures 51 px wide
             * and ours came out 58. Two pixels lower, too. */
            const float em = chrome_em*0.79f;
            const float scale = text_scale(em);
            renderer.draw_text("Prediction", cand_x + px_w(8.0f),
                bar_y + bar_h/2.0f - cap_height*em/2.0f + px_h(3.0f), scale, pred_text);
        }

        /*
         * The `a 0` indicator, **from the art this time**, and the reason the two
         * earlier attempts came out squashed is that they scaled it: `MODE_BASE` is
         * 62x30 and goes down at exactly that, right-aligned against the window's
         * inner edge and centred in the bar. On the console it measures 39 px wide
         * against the 41.3 that 62 texture px come to at this scale — the
         * difference is the art's own transparent margin, which is the giveaway
         * that it is drawn 1:1.
         *
         * It is two cells: `MODE_GUIDE_ALPHABET` (or `_CAP`, which is what makes it
         * read `A 0` after R2) in the left, `MODE_GUIDE_NM_H` in the right, each
         * 29x30 inside a 62-wide plate. The guides are white alpha masks like every
         * other `MODE_*`, so they are tinted rather than blitted.
         */
        {
            const float mw = px_w(62.0f), mh = px_h(30.0f);
            const float mx = right_edge - mw - px_w(1.0f);
            const float my = bar_y + (bar_h - mh)/2.0f;
            const auto* plate = xmb->osk_texture("MODE_BASE");
            /*
             * Four states, four textures, all of them shipped: the accent pair
             * `MODE_GUIDE_ALPHABET_ACCENT` / `_ACCENT_CAP` exists alongside the
             * plain pair, so `à` here is the console's own art rather than a
             * string. It was drawn as text for exactly as long as it took to list
             * what the plugin actually contains.
             */
            const char* guide_name = accent
                ? (shift ? "MODE_GUIDE_ALPHABET_ACCENT_CAP" : "MODE_GUIDE_ALPHABET_ACCENT")
                : (shift ? "MODE_GUIDE_ALPHABET_CAP"        : "MODE_GUIDE_ALPHABET");
            const auto* alpha_guide = xmb->osk_texture(guide_name);
            const auto* digit_guide = xmb->osk_texture("MODE_GUIDE_NM_H");
            const auto* url_guide = xmb->osk_texture("MODE_GUIDE_URL");
            if(url && plate != nullptr && url_guide != nullptr) {
                renderer.draw_image_uv(*plate, mx, my, mw, mh, glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
                renderer.draw_image_uv(*url_guide, mx + px_w(1.0f), my, px_w(29.0f)*static_cast<float>(url_guide->width)/29.0f, mh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4{0.880f, 0.880f, 0.880f, 1.0f});
            } else if(plate != nullptr && alpha_guide != nullptr && digit_guide != nullptr) {
                constexpr glm::vec4 guide_ink{0.880f, 0.880f, 0.880f, 1.0f};   // 241 sRGB
                const float gw = px_w(29.0f);
                renderer.draw_image_uv(*plate, mx, my, mw, mh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));
                renderer.draw_image_uv(*alpha_guide, mx + px_w(1.0f), my, gw, mh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), guide_ink);
                renderer.draw_image_uv(*digit_guide, mx + px_w(32.0f), my, gw, mh,
                    glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), guide_ink);
            } else {
                const float scale = text_scale(chrome_em*0.9f);
                const std::string mode = std::string{shift ? "A" : "a"} + " 0";
                const float tw = renderer.measure_text(mode, scale).x;
                renderer.draw_text(mode, mx + (mw - tw)/2.0f,
                    my + mh/2.0f - cap_height*chrome_em*0.9f/2.0f, scale, text_colour);
            }
        }

        /*
         * **Copy and Paste**, level with the band's second row and outside it —
         * which is why the band still sums to ten without them. Two equal keys
         * filling the candidate column: the console's measure 812..875 and
         * 881..946, so 64 wide with a 6 px gutter.
         *
         * A previous pass removed these on the reasoning that `cellOskDialog` gates
         * the clipboard on the caller's `clipboard_enabled` (§7.5e) and a capture
         * taken from a message did not show them. The gate is real; the conclusion
         * was too strong. This capture *does* show them, and it shows how the
         * console handles an empty clipboard — Copy in the band's navy, Paste
         * drawn at about a fifth of it, greyed rather than absent. So the state
         * being modelled here is "clipboard offered, nothing in it".
         */
        {
            const float cw = (right_edge - cand_x - px_w(6.0f))/2.0f;
            const float cy = band_y + key_h;
            const float px1 = px_w(1.0f);
            struct { const char* icon; float x; float ink; } keys[] = {
                {"KEYTOP_COPY",  cand_x,                     1.00f},
                {"KEYTOP_PASTE", cand_x + cw + px_w(6.0f),   clip_full ? 1.00f : 0.22f},
            };
            for(const auto& k : keys) {
                const auto which = &k == &keys[0] ? side::copy : side::paste;
                hits.push_back({k.x, cy, cw, key_h, which, 0, 0});
                skin_key("BUTTON_BASE_B_S", k.x + px1, cy + px1, cw - 2.0f*px1,
                    key_h - 2.0f*px1, fn_top, fn_bottom, beside == which, 0.47f);
            }
            for(const auto& k : keys) {
                if(const auto* t = xmb->osk_texture(k.icon)) {
                    /* The icon lives in the art's bottom-right corner, so the cap
                     * is placed at its natural 72x54 against the key's right edge
                     * rather than stretched across a key it was never drawn for. */
                    glm::vec4 ink = band_label_ink;
                    ink.a = k.ink;
                    renderer.draw_image_uv(*t, k.x + cw - key_w - px_w(4.0f), cy,
                        key_w, key_h,
                        glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), ink);
                }
            }
        }
    }


    /*
     * Rows 3 and 4 — the bar below the band, and **it is empty**.
     *
     * This is where the prompt row used to be: first spelling out
     * "Triangle Space  Square Backspace  Circle Cancel", then drawing the same
     * thing with proper ✕/△/□/○ glyphs. Both were wrong, because a capture of the
     * real OSK shows **nothing there at all** — the console does not repeat the pad
     * map at the bottom, it prints each button on the key that uses it (§7.5f), and
     * that is now what this does. Left as bare chrome rather than filled with
     * something invented.
     */
    /* Rows 3 and 4 are their own strips; nothing to fill. */

    /*
     * The symbol palette, drawn last because it is a window over the keyboard
     * rather than part of it. Everything here is measured off the console at
     * 1920x1080, where one screen pixel is one texture pixel, so the figures are
     * `px_*` units directly (§7.5p, `docs/ref-osk/palette-symbol.png`):
     *
     *     plate      328 x 328, flat, no rim, its top level with the grid's
     *     cells      7 x 7 of 42 px, 17 px of padding inside the plate
     *     fill       114/255      focused cell  190/255      glyph  225/255
     *
     * Its left edge sits 77 px right of the grid's, which is one column plus
     * five — a single measurement, so it is written as the offset it is rather
     * than dressed up as a rule.
     *
     * It is **very nearly opaque**, which is worth stating because it does not
     * look it: regressing what the panel renders against what is behind it, over
     * the two rows it leaves empty, gives a slope of 0.035. The keyboard shows
     * through at three and a half percent — enough to see if you go looking,
     * nowhere near enough to read.
     */
    if(symbol_open) {
        constexpr glm::vec4 pal_fill{0.178f, 0.178f, 0.178f, 0.965f};   // 114 sRGB, 3.5 % bleed
        constexpr glm::vec4 pal_cell{0.545f, 0.545f, 0.545f, 1.0f};    // 190
        constexpr glm::vec4 pal_ink{0.796f, 0.796f, 0.796f, 1.0f};     // 225
        const float pw = px_w(328.0f), ph = px_h(328.0f);
        const float pxx = grid_x + px_w(77.0f), pyy = grid_y - px_h(1.5f);
        const float cw = px_w(42.0f), ch2 = px_h(42.0f);
        const float pad_x = px_w(17.0f), pad_y = px_h(17.0f);
        renderer.draw_rect({pxx, pyy}, {pw, ph}, pal_fill);
        const float em = key_label_em;
        const float scale = text_scale(em);
        for(unsigned int i = 0; i < symbol_chars.size(); i++) {
            const unsigned int r = i / symbol_columns, c = i % symbol_columns;
            const float cx0 = pxx + pad_x + cw*static_cast<float>(c);
            const float cy0 = pyy + pad_y + ch2*static_cast<float>(r);
            if(r == symbol_row && c == symbol_col) {
                renderer.draw_rect({cx0, cy0}, {cw, ch2}, pal_cell);
            }
            const std::string ch(1, symbol_chars[i]);
            const float tw = renderer.measure_text(ch, scale).x;
            renderer.draw_text(ch, cx0 + (cw - tw)/2.0f,
                cy0 + ch2/2.0f - cap_height*em/2.0f, scale, pal_ink);
        }
    }
}

}

/* XMB Phoenix — the message view screen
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
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iterator>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module phoenix.app;

import :message_view;
import :main_menu;   // text_scale / cap_height, matching the crossbar's metrics
import dreamrender;
import glm;
import phoenix.messages;

namespace app {

namespace {

/* Ease-in-out over [0,1], the same settle message_overlay uses. */
float smooth01(float v) {
    v = std::clamp(v, 0.0f, 1.0f);
    return v * v * (3.0f - 2.0f * v);
}

/*
 * Greedy word wrap: break `text` into lines no wider than `max_w` (in the same
 * screen-x units draw_text takes), measuring with the renderer's own font so the
 * wrap matches what is drawn. Existing newlines are honoured as hard breaks, and
 * a word too long for a whole line — a URL, a sticker link — is **broken
 * character by character** so it never spills past the box (2026-08-16);
 * everything a Discord message can contain has to fit.
 */
std::vector<std::string> wrap(dreamrender::gui_renderer& renderer,
    const std::string& text, float scale, float max_w)
{
    std::vector<std::string> lines;

    /* Append `word` to `line`, breaking it across as many lines as it takes when
     * it does not fit even on a line of its own. `line` is left holding the tail
     * that still fits. */
    /* Break an over-long word (a URL) char by char onto the current line. */
    const auto break_word = [&](std::string& line, std::string_view word) {
        for(char c : word) {
            std::string grown = line + c;
            if(!line.empty() && renderer.measure_text(grown, scale).x > max_w) {
                lines.push_back(line);
                line.assign(1, c);
            } else {
                line = std::move(grown);
            }
        }
    };

    const auto place = [&](std::string& line, std::string_view word) {
        std::string candidate = line.empty() ? std::string{word} : line + " " + std::string{word};
        if(renderer.measure_text(candidate, scale).x <= max_w) {
            line = std::move(candidate);
            return;
        }
        /* The word does not fit here. If the line already has text, close it and
         * retry the word on a fresh line; otherwise the word alone is too wide,
         * so break it. (Not `line.empty() ||`: that would accept an over-long
         * first word whole and let it spill past the box.) */
        if(!line.empty()) {
            lines.push_back(line);
            line.clear();
            if(renderer.measure_text(std::string{word}, scale).x <= max_w) {
                line = std::string{word};
                return;
            }
        }
        break_word(line, word);
    };

    for(const auto para : std::views::split(text, '\n')) {
        std::string line;
        for(const auto word_range : std::views::split(std::string_view{para}, ' ')) {
            std::string_view word{word_range};
            if(word.empty()) {
                continue;
            }
            place(line, word);
        }
        lines.push_back(line);   // keep blank lines so paragraphs breathe
    }
    return lines;
}

}

message_view::message_view(::messages::message_info m,
    std::shared_ptr<dreamrender::texture> avatar_,
    std::shared_ptr<dreamrender::texture> title_icon_,
    std::shared_ptr<dreamrender::texture> button_,
    std::shared_ptr<dreamrender::texture> button_focus_,
    std::function<void(const std::string&)> reply)
    : message(std::move(m)), avatar(std::move(avatar_)),
      title_icon(std::move(title_icon_)), button(std::move(button_)),
      button_focus(std::move(button_focus_)), reply_callback(std::move(reply))
{
}

/*
 * Composing. The draft is stored in the very same `message_info` the read screen
 * renders — that is the point of the shared class: every field the card draws is
 * read from one place, so the two modes cannot drift apart. `which` is `sent`
 * because that is where this message is headed.
 */
message_view::message_view(compose_init init,
    std::shared_ptr<dreamrender::texture> avatar_,
    std::shared_ptr<dreamrender::texture> title_icon_,
    std::shared_ptr<dreamrender::texture> button_,
    std::shared_ptr<dreamrender::texture> button_focus_,
    edit_fn edit, send_fn send, std::function<void()> on_cancel)
    : avatar(std::move(avatar_)), title_icon(std::move(title_icon_)),
      button(std::move(button_)), button_focus(std::move(button_focus_)),
      view_mode(mode::compose), edit_callback(std::move(edit)),
      send_callback(std::move(send)), cancel_callback(std::move(on_cancel))
{
    message.which = ::messages::box::sent;
    message.correspondent_id = std::move(init.to_id);
    message.correspondent_name = std::move(init.to_name);
    message.subject = std::move(init.subject);
    message.body = std::move(init.body);

    /* Open on the subject when it is still blank, otherwise the body — the two
     * things you actually type. The recipient is not a stop at all. */
    focused = message.subject.empty() ? focus::subject : focus::body;
}

/*
 * recv_page shows the sender as a plain Text, so it is not a stop; send_page
 * has an `editbox_to`, so it is.
 */
std::vector<message_view::focus> message_view::stops() const {
    if(view_mode == mode::compose) {
        /*
         * **`to` is not a stop.** The recipient is never typed: the console fills
         * it from the caller — a friend picked in the Friends list with "Send
         * Message", or the correspondent of the message being replied to — and the
         * send page's `editbox_to` is only reachable through `select_page`, the
         * recipient *picker*, which is a different screen.
         *
         * Ours had it in the ring, so the first thing the cursor landed on was a
         * row the console never lets you edit, and every focus comparison against
         * a capture was one row out (by request, who noticed the mismatch).
         */
        return {focus::subject, focus::body, focus::attach, focus::action};
    }
    return {focus::subject, focus::body, focus::action};
}

namespace {

/* A rounded rectangle in screen-fraction coordinates. */
/*
 * A nine-slice of one of the message screens' own textures. Corners at their
 * natural size, edges stretched along one axis, the middle stretched both ways —
 * so a 42x42 source dressing a 600x200 box keeps its corner radius instead of
 * smearing it into an ellipse.
 *
 * `cap` is in source pixels, which is how the art is composed and how the caps
 * were measured (docs/research/PS3-XMB-REFERENCE.md 7.6).
 */
void nine_slice(dreamrender::gui_renderer& renderer, const dreamrender::texture& tex,
    float x, float y, float w, float h, float cap_px, float src_px,
    glm::vec4 tint = glm::vec4(1.0f))
{
    const float u = cap_px/src_px;
    const float cw = std::min(cap_px/1280.0f, w/2.0f);
    const float chh = std::min(cap_px/720.0f, h/2.0f);
    const std::array xs{x, x + cw, x + w - cw};
    const std::array ws{cw, w - 2.0f*cw, cw};
    const std::array ys{y, y + chh, y + h - chh};
    const std::array hs{chh, h - 2.0f*chh, chh};
    const std::array us{0.0f, u, 1.0f - u};
    const std::array uw{u, 1.0f - 2.0f*u, u};
    for(int r = 0; r < 3; r++) {
        for(int c = 0; c < 3; c++) {
            if(ws[c] <= 0.0f || hs[r] <= 0.0f) continue;
            renderer.draw_image_uv(tex, xs[c], ys[r], ws[c], hs[r],
                glm::vec4(us[c], us[r], us[c] + uw[c], us[r] + uw[r]), tint);
        }
    }
}

void rounded_rect(dreamrender::gui_renderer& renderer, float x, float y, float w, float h,
    glm::vec4 colour, float radius)
{
    dreamrender::simple_renderer::params p{};
    p.border_radius = {radius, radius, radius, radius};
    p.aspect_ratio = static_cast<float>(renderer.aspect_ratio) * w / h;
    renderer.draw_rect(glm::vec2(x, y), glm::vec2(w, h), colour, p);
}

}

void message_view::render(dreamrender::gui_renderer& renderer, shell* xmb) {
    /*
     * **While you are typing, this screen is not on it.**
     *
     * The keyboard does not float over the card the way ours did: on the console
     * the card *disappears* the moment a field is opened, and the OSK window is
     * alone on the wallpaper with its own title bar — "Subject" for the subject,
     * "Message" for the body — and its own text field. Type into that; press
     * Enter; the card comes back with the text in it. Sony's tutorial shows the
     * card at 24 s, no card at all from 25 s to 35 s while the message is typed,
     * and the card again at 36 s (docs/data/friends-manual, 7.6j).
     *
     * Which answers "how does the text go in the box": it does not. You never
     * watch it land. Ours drew the card behind the keyboard and updated it live,
     * which looked like a feature and is not what the console does.
     */
    if(editing) {
        return;
    }

    using clock = std::chrono::steady_clock;
    const float age = std::chrono::duration<float>(clock::now() - start_time).count();
    const float settle = smooth01(age / 0.28f);
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, settle));

    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float hair = std::max(1.0f, static_cast<float>(renderer.frame_size.height)/720.0f)
        / static_cast<float>(renderer.frame_size.height);
    const float hx = hair/aspect;   // one hairline's width, in x screen-fractions

    /*
     * The console's message screen is the system dialog's chrome (the two rules at
     * 0.1851/0.8177 H, the darkened bands, the title, the ✕/○ prompts) with the
     * message drawn in a **centred rounded "note" card** — not spread across the
     * whole band (2026-08-16, off the hardware capture Image #24). The note
     * holds From / Subject as a header over a ruled body, and the Reply button
     * sits just below the card.
     */
    /*
     * **Measured off Sony's own capture**, not estimated — `docs/data/
     * friends-manual/ps3-message-compose-1080.png`, a 1920x1080 frame of the
     * official "Creating a PSN Message" tutorial. A direct capture: no camera, no
     * television, no overscan, and the card centres at 0.5009 of the frame, which
     * is what says so.
     */
    constexpr float top_rule = 0.1815f;      // y 196 of 1080
    constexpr float bottom_rule = 0.8139f;   // y 879
    constexpr float margin_x = 0.0888f;

    renderer.draw_rect(glm::vec2(0.0f, 0.0f), glm::vec2(1.0f, top_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.42f));
    renderer.draw_rect(glm::vec2(0.0f, bottom_rule), glm::vec2(1.0f, 1.0f - bottom_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.42f));
    renderer.draw_rect(glm::vec2(0.0f, top_rule), glm::vec2(1.0f, bottom_rule - top_rule),
        glm::vec4(0.0f, 0.0f, 0.0f, 0.22f));
    renderer.draw_rect(glm::vec2(0.0f, top_rule), glm::vec2(1.0f, hair),
        glm::vec4(1.0f, 1.0f, 1.0f, 0.80f));
    renderer.draw_rect(glm::vec2(0.0f, bottom_rule), glm::vec2(1.0f, hair),
        glm::vec4(1.0f, 1.0f, 1.0f, 0.80f));

    /*
     * Title — the **friends** icon (two overlapping faces, `friend_icon`) then
     * "Message", above the top rule. Measured off Sony's 1080p frame
     * (`docs/data/friends-manual/ps3-message-compose-1080.png`, §7.6i):
     *
     *   icon  x 126..149, y 159..183   — 24x25 px
     *   text  x 169,      cap top 165, baseline 183, cap height 19 px
     *
     * So the icon's bottom edge and the text's baseline are the same line, and
     * the title is drawn at **0.0176 cap** — the same size as the card's field
     * labels, not the 0.0232 this had, which was a third too big. draw_image
     * divides scaleX by the aspect internally, so the width argument is the
     * on-screen fraction times the aspect (docs/research/PS3-XMB-REFERENCE.md §7.6i).
     */
    {
        constexpr float title_cap = 0.0176f;              // 19 px of 1080
        constexpr float title_em = title_cap/cap_height;
        constexpr float title_y = 0.1528f;                // cap top, y 165
        constexpr float text_x = 0.0870f;                 // x 169, less the bearing
        /*
         * `friend_icon.png` is 46x46 with the artwork **inset**: its opaque bbox
         * is x 15..40, y 12..38, so only 26x27 of it is ink. Drawing the texture
         * at the icon's measured on-screen size therefore draws the faces 43%
         * too small (13x14 against the console's 24x25 — measured, not guessed).
         * Size and place the *texture* so the **bbox** lands where the console
         * puts the ink.
         */
        constexpr float ib_x = 15.0f/46.0f, ib_y = 12.0f/46.0f;
        constexpr float ib_w = 26.0f/46.0f, ib_h = 27.0f/46.0f;
        constexpr float vis_w = 24.0f/1920.0f, vis_h = 25.0f/1080.0f;
        constexpr float draw_w = vis_w/ib_w, draw_h = vis_h/ib_h;
        constexpr float icon_x = 126.0f/1920.0f - ib_x*draw_w;
        constexpr float icon_y = 159.0f/1080.0f - ib_y*draw_h;
        const auto* icon = xmb->msg_texture("friend_icon");
        if(icon == nullptr && title_icon && title_icon->loaded) {
            icon = title_icon.get();
        }
        if(icon != nullptr) {
            renderer.draw_image(*icon, icon_x, icon_y, draw_w*aspect, draw_h);
        }
        renderer.draw_text("Message", text_x, title_y, text_scale(title_em), glm::vec4(1.0f));
    }

    /*
     * The card, measured: x **597.5 to 1326** of 1920 and y **270 to 806** of
     * 1080. It is a good deal narrower than this had it — 0.379 of the screen
     * against the 0.552 an eyeball estimate off a photo gave — and it sits lower.
     *
     * **Everything inside it is on a 48-pixel module.** The rules run 365, 414,
     * 462, 510, 558, 606, 654; the Send button is 48 tall as well. 48/1080 is
     * `card_module` below, and expressing the card that way rather than as a pile
     * of independent offsets is the single thing that makes this layout legible.
     */
    constexpr float note_x0 = 0.3112f, note_x1 = 0.6906f;
    constexpr float note_y0 = 0.2500f;
    constexpr float note_y1 = 0.7463f;
    constexpr float card_module = 0.04444f;   // 48 px of 1080
    constexpr float first_rule = 0.3380f;     // y 365 — under the To/From row
    const float note_w = note_x1 - note_x0;
    const float note_h = note_y1 - note_y0;
    const float pad = 0.0279f;
    constexpr float note_radius = 0.060f;
    /*
     * The card is **`tex_back_paper`**, the message screen's own plate, rather
     * than a rounded rectangle at an invented alpha. The source is 24x18 and
     * profiles as a translucent grey — rgb 163 at alpha 101, so 0.40 — with a
     * brighter rim two pixels in, which is where our 0.045 white wash was
     * standing in for a rim it does not have. Caps are 4 px, the width of that
     * rim (7.6).
     */
    if(const auto* paper = xmb->msg_texture("tex_back_paper")) {
        /*
         * **At 0.18, not the art's own 0.40.** Measured on Sony's capture: the
         * card lifts the background behind it from 67.7 to 79.6 — a lift of about
         * 12 counts, or 0.0220 in linear. Solving `a*art + (1-a)*bg` against the
         * art's 163 puts the composite at **0.071**, and the art already carries
         * 101/255 of its own, so the tint is 0.071/0.396 = 0.18.
         *
         * Drawn at full strength it lifted ours by 48 — four times the console —
         * and that single number is most of why the card read as a bright slab
         * rather than a pane of smoked glass.
         *
         * **0.30 in the end, not 0.18.** The 0.18 was solved against the console's
         * near-black wallpaper; ours sits on the day wave, and the same alpha lets
         * far more through, so the card read as glass rather than paper. The author's
         * call, and the right one — the console's card obscures what is behind it
         * and ours has to as well. Tinted very slightly cool and off-white so it
         * greys the wave rather than brightening it.
         */
        nine_slice(renderer, *paper, note_x0, note_y0, note_w, note_h, 4.0f, 24.0f,
            glm::vec4(0.92f, 0.92f, 0.96f, 0.68f));
    } else {
        rounded_rect(renderer, note_x0, note_y0, note_w, note_h,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.045f), note_radius);
    }

    /* Label column at x 651 of 1920 = card + 0.0279; value column at x 785 =
     * card + 0.0977. Ours had the value 0.026 further right than that. */
    const float lx = note_x0 + pad;
    const float note_r = note_x1 - pad;
    const float label_scale = text_scale(0.0176f/cap_height);
    const float value_scale = text_scale(0.0186f/cap_height);
    constexpr float value_cap = 0.0186f;
    /* **Both are full white.** Measured on Sony's capture, the "Subject" label
     * peaks at 255 and "onlineBOB" at 251 — the label is if anything the brighter
     * of the two. Ours drew the label at 0.82, which is why our text measured a
     * consistent 15 % lighter than the console's at the same size. */
    const glm::vec4 label_ink(1.0f, 1.0f, 1.0f, 1.0f);
    const glm::vec4 value_ink(1.0f, 1.0f, 1.0f, 1.0f);

    /* From / Subject carry a **dark drop shadow** behind the text, as the console
     * does (2026-08-16, Images #28/#29) — the label reads over the card
     * whatever the wallpaper behind it. Black first, one thin offset down-right,
     * then the ink on top. */
    /*
     * **The shadow, measured off the render rather than read off the resource.**
     *
     * The RCO gives every `Text` on both pages `shadowX="4" shadowY="-5"` with
     * `shadowRed/Green/Blue = 0.25` at `shadowAlpha="1"`, and taking those at face
     * value produces a *light* grey ghost four pixels away — which is wrong twice
     * over, because the console's shadow is dark and tight. Whatever space those
     * numbers are in, it is not this one.
     *
     * What the capture actually shows, sampling the rows under "onlineBOB": the
     * card sits at 80, and beneath the text it drops to **58** two pixels down,
     * recovering to 80 by twelve. A dark halo, deepest just under the baseline.
     * Solving `(1-a)*card` for that trough gives a = 0.47.
     */
    const float sh_x = 1.0f/1920.0f, sh_y = 2.0f/1080.0f;
    const auto shadow_text = [&](std::string_view s, float x, float ty, float scl, glm::vec4 ink) {
        renderer.draw_text(s, x + sh_x, ty + sh_y, scl, glm::vec4(0.0f, 0.0f, 0.0f, 0.47f));
        renderer.draw_text(s, x, ty, scl, ink);
    };
    /* Value column: tight against the labels — the gap after From/Subject is
     * ~30% smaller than before (2026-08-16). */
    const float value_x = note_x0 + 0.0977f;

    /* The white highlight a focused field wears (Images #21/#22): a faint sheen
     * and a bright rim; an unfocused field shows just a soft top hairline. */
    /*
     * **The focused row, measured off Sony's capture** at 24.6 s and after
     * (`docs/data/friends-manual/ps3-message-compose-1080.png` is the same take).
     *
     * It is a **rounded border and nothing else**. Sampling across the box, the
     * interior reads 81 against the card's own 81 — identical, so there is no
     * fill; ours was painting a 0.10 white wash inside it. The border is
     * (233, 230, 238), near-white.
     *
     * And it **pulses**, smoothly rather than blinking: sampling the top edge at
     * 30 fps gives a triangular ramp between 85 and 250 with peaks 0.40 s apart —
     * **2.5 Hz**, trough to peak in 0.2 s and back. Not the 1 Hz square blink the
     * OSK's caret uses.
     *
     * The rect is the row between two rules, inset: x from the value column to
     * 0.0234 short of the card's right edge, y filling the module with about 4 px
     * of clearance top and bottom.
     */
    const auto field_highlight = [&](float x, float fyy, float w, float h, float radius, bool on) {
        if(!on) {
            return;
        }
        const auto now = std::chrono::steady_clock::now();
        const double t = std::chrono::duration<double>(now.time_since_epoch()).count();
        const double phase = std::fmod(t, 0.40)/0.40;          // 2.5 Hz
        const float tri = static_cast<float>(phase < 0.5 ? phase*2.0 : (1.0 - phase)*2.0);
        /* 85 and 250 sRGB through the piecewise curve, because these are linear
         * values here (see osk_overlay's `label_colour`). */
        const float a0 = 0.12f, a1 = 0.75f;
        const glm::vec4 ink(1.0f, 1.0f, 1.0f, a0 + (a1 - a0)*tri);
        /* **Six pixels of 1920x1080**, measured: a vertical scan through the
         * console's lit body box gives a 6-sample run peaking at 215 over a base
         * of 80. Ours was a single pixel at 114 — a hairline where the console
         * has a band, which is most of why the highlight read as misplaced even
         * when its rect was right. */
        /* **Three pixels, not six.** Profiled across the console's lit body box
         * (`vid/all/0146`, `0121`): the bright core runs y 472..474 and x
         * 648..650 — three rows and three columns — with a soft outer falloff
         * that is the TV's, not the box's. Ours drew a 6 px slab. */
        const float t2 = 3.0f/1080.0f, tx2 = 3.0f/1920.0f;
        renderer.draw_rect(glm::vec2(x, fyy),             glm::vec2(w, t2),  ink);
        renderer.draw_rect(glm::vec2(x, fyy + h - t2),    glm::vec2(w, t2),  ink);
        renderer.draw_rect(glm::vec2(x, fyy),             glm::vec2(tx2, h), ink);
        renderer.draw_rect(glm::vec2(x + w - tx2, fyy),   glm::vec2(tx2, h), ink);
        (void)radius;
    };

    /* From / To row: the correspondent's avatar (a proper square, scaleX ==
     * scaleY), then their name. The label is the firmware's — `msg_from` on
     * recv_page, `msg_to` on send_page. Composing makes the row a stop, so it
     * takes the same lit box the Subject field does; reading leaves it plain,
     * because there it is a Text and not an `editbox_to`. */
    const bool composing = view_mode == mode::compose;
    /* Every row hangs off the rule below it: the console's To ink tops out
     * 0.0315 above its rule and Subject 0.0277 above its, so 0.029. The To row is
     * a *double* module — card top 0.2500 to the first rule 0.3380 — and every row
     * under it is a single one. */
    const float fy = first_rule - 0.029f;             // cap top of the From/To label
    const float row_mid = fy + value_cap/2.0f;
    shadow_text(composing ? "To" : "From", lx, fy, label_scale, label_ink);
    float name_x = value_x;
    if(avatar && avatar->loaded) {
        const float av_h = value_cap*2.3f;
        const float av_w = av_h/aspect;               // on-screen width of the square
        const float av_y = row_mid - av_h/2.0f;
        renderer.draw_image(*avatar, value_x, av_y, av_h, av_h);
        name_x = value_x + av_w + 0.012f;
    }
    /* An unaddressed draft prompts for a recipient the way the console does
     * (`msg_to_msg_select`, "Select recipients."); a read message with no name is
     * simply unknown. */
    const std::string from = message.correspondent_name.empty()
        ? (composing ? std::string{"Select recipients."} : std::string{"(unknown)"})
        : message.correspondent_name;
    shadow_text(from, name_x, row_mid - value_cap/2.0f, value_scale,
        message.correspondent_name.empty() ? label_ink : value_ink);
    /* No highlight on this row on either page: it is not a stop (see `stops`). */

    /* Subject row: a highlightable box, a touch more rounded (2026-08-16). */
    /* The label's cap top is y 384 on the console, three pixels lower than this
     * had it. */
    const float sy = first_rule + card_module - 0.029f + 3.0f/1080.0f;
    shadow_text("Subject", lx, sy, label_scale, label_ink);
    /* The box fills its module between the two rules with about 4 px of
     * clearance: measured x 779..1281 and y 369..412 of 1920x1080, against rules
     * at 365 and 414. No plate behind it — the console's interior reads 81
     * against the card's own 81. */
    const float sub_h = card_module - 0.0074f;
    const float sub_x = value_x - 0.0032f;
    const float sub_y = first_rule + 0.0037f;
    const float sub_w = (note_x1 - 0.0234f) - sub_x;
    if(!message.subject.empty()) {
        /* **The Subject value sits on the same left margin as the To value**, x
         * 786 of 1920 — not inset into its own box. Ours was 22 px right of the
         * name above it, which no console frame shows. */
        shadow_text(message.subject, value_x,
            sub_y + sub_h/2.0f - value_cap/2.0f, value_scale, value_ink);
    }
    field_highlight(sub_x, sub_y, sub_w, sub_h, 0.020f, focused == focus::subject);

    /* A divider under the header, then the **ruled body** (Image #19): evenly
     * spaced hairlines with each wrapped line sitting on a rule. */
    /*
     * **Reading, the header rows are separated by rules, not boxes.** Measured
     * off `docs/data/friends-manual/ps3-message-read-screen.png` — a hardware
     * capture — normalised to the card, because the photo's card centres at 0.554
     * of the frame rather than 0.5 and the whole shot is shifted by the TV's
     * overscan. Relative to the card: a rule under From at **0.186** of its
     * height and one under Subject at **0.281**, both spanning 0.086 to 0.981 of
     * its width.
     *
     * They are `tex_line`, the message plugin's own 180x8 rule, rather than a
     * one-pixel white rect: the art is a 2 px bright line whose alpha ramps in
     * from each end, so it fades into the card instead of stopping dead.
     */
    /* `n` counts rules down the ladder: 0 is the one under To/From at y 365,
     * and each next one is a module lower. They span the card's full inner
     * width. */
    const auto card_rule = [&](int n) {
        const float rx = note_x0 + note_w*0.03f;
        const float rw = note_w*0.94f;
        const float ry = first_rule + card_module*static_cast<float>(n);
        if(const auto* line = xmb->msg_texture("tex_line")) {
            /* Only the flat middle of the source. `tex_line`'s alpha ramps in
             * from both ends — 1, 1, 1, 2, 3, 5, 6, 9, 11, 14... over its first
             * fifth — so stretching the whole 180 px across the card turns that
             * ramp into a long fade and the rule stops looking like a rule. */
            renderer.draw_image_uv(*line, rx, ry, rw, hair*3.0f,
                glm::vec4(0.45f, 0.0f, 0.55f, 1.0f), glm::vec4(1.0f, 1.0f, 1.0f, 0.25f));
            return;
        }
        renderer.draw_rect(glm::vec2(rx, ry), glm::vec2(rw, hair),
            glm::vec4(1.0f, 1.0f, 1.0f, 0.34f));
    };
    /*
     * **Both pages rule their header rows.** `send_page` has `edit_to_line` and
     * `edit_title_line`; `recv_page` has `edit_recv_to_line` and
     * `edit_recv_title_line` — four `tex_line` planes, one under each row, and no
     * field box on either page. A previous revision here ruled the read page and
     * boxed the send page, on the reasoning that the send page's rows are edit
     * boxes. They are, and the console rules them anyway.
     */
    card_rule(0);   // under To / From
    card_rule(1);   // under Subject

    /* Composing keeps its single divider under the header: the send page's rows
     * are edit boxes, and the console boxes those rather than ruling them. */
    const float head_div_y = sub_y + sub_h + 0.020f;
    if(composing)
    renderer.draw_rect(glm::vec2(note_x0, head_div_y), glm::vec2(note_w, hair),
        glm::vec4(1.0f, 1.0f, 1.0f, 0.18f));

    /*
     * Reading, the body box starts at **0.338 of the card's height** — measured
     * off the capture, where it clears the Subject rule at 0.281 with a visible
     * gap. Ours ran the box straight off the divider, so its frame sat on the
     * rule. Composing keeps the old flow, where the header is boxes and there is
     * no rule to clear.
     */
    /* The body starts at the second rule and its lines are the same ladder. */
    const float body_top = first_rule + card_module;
    const float body_bot = note_y1;
    const float body_x = note_x0;
    const float body_w = note_w;

    /*
     * **Body type is the card's one type size.** 0.0176, the same as the field
     * labels and the header values — measured on the console's own "wanna play?"
     * (`vid/all/0146..0159`, median-composited to take the wave out): ascender
     * top 481, baseline 500 of 1080. This was 0.0164, about 9% small.
     *
     * It also starts at the **labels' left margin**, x 652 of 1920, not an
     * invented pad off the card edge.
     */
    constexpr float body_cap = 0.0176f;
    const float body_scale = text_scale(body_cap/cap_height);
    const float rule_x0 = note_x0 + pad;
    const float rule_w = (note_x1 - 0.0255f) - rule_x0;

    /*
     * **Four ruled lines, and only four** — `edit_body_line1`…`edit_body_line4`
     * in both `send_page` and `recv_page` (T2, friendim_plugin RCO). A longer
     * message scrolls under them, which is what the plugin's
     * `tex_arrow_up_large` / `tex_arrow_down_large` are for. The rules are also
     * not flat hairlines on the console: `tex_line` is 180×8 RGBA8888, brightest
     * in the middle and fading to nothing at both ends. Without that texture in
     * the asset tree the fade is approximated here by drawing the rule in three
     * segments; the shape is right even when the art is missing.
     */
    constexpr std::size_t body_rows = 4;
    const std::string text = message.body.empty()
        ? (composing ? std::string{} : std::string{"(no text)"})
        : message.body;
    const auto lines = wrap(renderer, text, body_scale, rule_w);
    body_lines = lines.size();

    /* Keep the window inside the text after the body shrank under an edit. */
    const std::size_t max_scroll = lines.size() > body_rows ? lines.size() - body_rows : 0;
    body_scroll = std::min(body_scroll, max_scroll);

    /* **The same 48 px module as everything else.** The four body rules land at
     * y 462, 510, 558 and 606 of 1080 on Sony's capture, which is `first_rule`
     * plus two, three, four and five modules. This used to divide whatever height
     * was left over by four, so the ladder drifted whenever the card moved. */
    const float line_gap = card_module;

    /*
     * **The body rules are the same rule as the header's**, and they do not fade.
     * Measured across three frames: each spans x 615..1310 of 1920 — the card
     * inset about 18 px each side — and lifts the card by a flat **40 counts**
     * from end to end, 37 to 49 mean with peaks 46 to 60. There is no falloff to
     * reproduce. This drew them with a triangular ramp to zero at both ends, which
     * is why they vanished towards the edges.
     *
     * So they go through `card_rule`, exactly like `edit_to_line` and
     * `edit_title_line` — six `tex_line` planes, one treatment.
     */

    for(std::size_t row = 0; row < body_rows; row++) {
        /* Straight off the ladder — rule n sits at `first_rule + n modules`, and
         * the body's four are modules two through five. Computing them from
         * `body_top` plus a pad put all four a uniform 0.0069 low. */
        card_rule(static_cast<int>(row) + 2);
        const std::size_t li = body_scroll + row;
        if(li < lines.size()) {
            /*
             * **A line sits on the rule at the bottom of its band, not the top.**
             * The console's first body line has its baseline at y 500 with the
             * rule at 509 — nine pixels of clearance — so line `row` rides rule
             * `row + 3`, and the band between rules 2 and 3 is the first line's,
             * not a gap. Ours rode rule `row + 2`, which put every line a whole
             * 48 px module high: the first one landed *above* the body's focus
             * box instead of inside it, which is exactly what the author saw. The
             * white box is not decoration — it frames the four lines.
             */
            const float rule_y = first_rule + card_module*(static_cast<float>(row) + 3.0f);
            renderer.draw_text(lines[li], rule_x0, rule_y - 9.0f/1080.0f - body_cap,
                body_scale, glm::vec4(1.0f, 1.0f, 1.0f, 0.94f));
        }
    }
    /*
     * **Seven rules, not six.** The ladder runs 365, 413, 461, 509, 557, 605 and
     * **653** of 1080 — the last one is the line the fourth body line sits on,
     * and it is where the body's focus box ends. It was missing, so the bottom of
     * the box had no rule under it.
     */
    card_rule(6);

    /* The body is highlightable too — a rim just inside the note's lower box. */
    /*
     * **No box around the body.** An earlier revision of this pass wrapped it in
     * `tex_message_field`, reasoning from the hardware photo. The object tree
     * settles it: `tex_message_field` has **zero users** in `friendim_plugin`, and
     * `recv_body_plane` carries no image at all. What the photo shows is the four
     * `tex_line` rules plus the card's own edge (7.6d).
     */
    /*
     * **The body's focus box is not the whole body area.** Measured on Sony's
     * capture with the body lit (30.1 s): x **648..1277** and y **472..653** of
     * 1920x1080 — it starts ten pixels below the first body rule and its bottom
     * edge lands exactly on `first_rule + 6 modules`, so it frames the four text
     * lines and nothing else. Ours drew it from the subject rule all the way to
     * the card's bottom, which is why it read as a bright slab covering half the
     * card.
     */
    {
        const float fx0 = note_x0 + 0.0263f;
        const float fx1 = note_x1 - 0.0255f;
        const float fy0 = first_rule + card_module*2.0f + 0.0093f;
        const float fy1 = first_rule + card_module*6.0f;
        field_highlight(fx0, fy0, fx1 - fx0, fy1 - fy0, 0.018f, focused == focus::body);
    }

    /*
     * **The attachment button.** A paperclip sits low in the card on every frame
     * of the send page — `attach_init_button` with `clip_attach_base_plane`
     * (image `Base_Clip`) in the RCO, and the console draws that art at its
     * natural 100x60, centred on the card, top edge at 0.6546 of the frame.
     * Composing only: `recv_page` has `recv_attach_*` for an attachment that
     * *arrived*, which is a different thing and not drawn until there is one.
     */
    if(composing) {
        if(const auto* clip = xmb->msg_texture("Base_Clip")) {
            const float cw = 100.0f/1920.0f, chh = 60.0f/1080.0f;
            const float cx = (note_x0 + note_x1)/2.0f - cw/2.0f;
            const float cy = 0.6546f;
            const bool lit = focused == focus::attach;
            renderer.draw_image_uv(*clip, cx, cy, cw, chh,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
                glm::vec4(1.0f, 1.0f, 1.0f, lit ? 1.0f : 0.86f));
            if(lit) {
                field_highlight(cx - 0.012f, cy - 0.012f, cw + 0.024f, chh + 0.024f,
                    0.014f, true);
            }
        }
    }

    /*
     * The scroll arrows, right-hand side, only when there is something that way.
     * The console's are `tex_arrow_up_large` / `_down_large`, 30×30 soft
     * triangles; these are **drawn from primitives** rather than set as ▲/▼,
     * because the bundled Play-Regular carries no geometric glyphs — a ▲ in a
     * string renders as nothing at all, which is why the previous revision's
     * overflow marker was never visible. Eight slices each, and at most two on
     * screen (docs/TESTING.md on the vertex budget).
     */
    const auto triangle = [&](float cx, float cy, float hw, float hh, bool up) {
        /* **The firmware's own, now that they are extracted.** The comment above
         * used to justify primitives on the grounds that the font has no ▲ — true,
         * and irrelevant: `tex_arrow_up_large` / `_down_large` are 30x30 textures
         * in `friendim_plugin`, and blitting art needs no glyph. */
        const auto* art = xmb->msg_texture(up ? "tex_arrow_up_large" : "tex_arrow_down_large");
        if(art != nullptr) {
            renderer.draw_image_uv(*art, cx - hw, cy - hh, 2.0f*hw, 2.0f*hh,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4(1.0f, 1.0f, 1.0f, 0.25f));
            return;
        }
        constexpr int N = 8;
        const glm::vec4 ink(1.0f, 1.0f, 1.0f, 0.55f);
        for(int s = 0; s < N; s++) {
            const float t0 = static_cast<float>(s)/N, t1 = static_cast<float>(s + 1)/N;
            const float ext = up ? t1 : 1.0f - t0;
            renderer.draw_rect(glm::vec2(cx - hw*ext, cy - hh + 2.0f*hh*t0),
                glm::vec2(2.0f*hw*ext, 2.0f*hh/N), ink);
        }
    };
    /*
     * **Centred below the body box**, which is where the console puts it: on the
     * capture the ▽ sits at 0.486 of the card's width — the body box's own centre
     * — and at 0.706 of its height, clear of the box's lower edge. This had it
     * inside the box against the right margin.
     */
    const float arrow_x = body_x + body_w*0.5f;
    constexpr float body_pad = 0.020f;   // the scroll arrows' clearance
    const float arrow_hh = body_cap*0.42f, arrow_hw = arrow_hh/aspect;
    if(body_scroll > 0) {
        triangle(arrow_x, body_top - body_pad*0.55f, arrow_hw, arrow_hh, true);
    }
    if(body_scroll < max_scroll) {
        triangle(arrow_x, body_bot + body_pad*0.55f, arrow_hw, arrow_hh, false);
    }

    /*
     * The **Reply** button — the console's *own* dialog plate (`tex_button` /
     * `tex_button_focus`), drawn through the engine's new **horizontal three-slice**
     * so its rounded ends stay crisp at the button's width instead of smearing the
     * way a plain stretch did (2026-08-16 — the "blurry hover"). `cap_uv`
     * is how much of the 60px source each rounded cap occupies; only the flat
     * middle stretches. Focus swaps to the lit plate. A missing firmware plate
     * falls back to a crisp vector button in the same greys.
     */
    const bool rsel = focused == focus::action;
    /* `reply_button` on recv_page, `send_button` on send_page — one button, two
     * firmware labels (`msg_reply_msg` / `msg_send`). */
    const std::string_view btn_label = composing ? "Send" : "Reply";
    /*
     * **Measured, not fitted.** The plate is x 911..1013 and y 817..865 of
     * 1920x1080 — **103 x 49**, centred on the screen — and it is a **fixed
     * size**, not one that grows with its label: this sized itself from the text
     * width, which came out 110 wide.
     *
     * The label is the card's one type size again, centred both ways: "Send" runs
     * x 932..991 with its baseline at 850, so its cap centres on 840 against the
     * plate's own 841.
     */
    constexpr float btn_cap = 0.0176f;
    const float btn_scale = text_scale(btn_cap/cap_height);
    constexpr float btn_w = 103.0f/1920.0f;
    constexpr float btn_h = 49.0f/1080.0f;
    constexpr float button_y = 817.0f/1080.0f;
    const float tw = renderer.measure_text(btn_label, btn_scale).x;
    const float bx = 0.5f - btn_w/2.0f;

    /*
     * The plate is `tex_bottom_button` — the message plugin's own button art,
     * the "bottom" pair being the one under the card — and the shading is the
     * whole point of using it. The console's plate is **not flat**: profiled down
     * a text-free column of Sony's frame it runs 153 at the top, 123 through the
     * middle and 162 at the bottom, which is exactly this texture's alpha ramp
     * (209 at the top edge, 134 in the middle, 208 at the bottom). Ours painted a
     * flat grey, which is why it read as a rectangle rather than a key.
     *
     * The art is inset like every other plane in this plugin: 46x46 of ink inside
     * 60x60. So the *texture* is drawn 60/46 larger than the plate and centred on
     * it — the ink then lands on the measured rect, and the focus variant's glow
     * halo, which lives out in that padding, falls outside it where it belongs.
     */
    const dreamrender::texture* plate =
        xmb->msg_texture(rsel ? "tex_bottom_button_focus" : "tex_bottom_button");
    if(plate == nullptr) {
        const auto& own = rsel ? button_focus : button;
        plate = own && own->loaded ? own.get() : nullptr;
    }
    if(plate != nullptr) {
        constexpr float ink = 46.0f/60.0f;
        const float dw = btn_w/ink;
        const float dh = btn_h/ink;
        renderer.draw_image(*plate, 0.5f - dw/2.0f, button_y + btn_h/2.0f - dh/2.0f,
            dw*aspect, dh);
    } else {
        const glm::vec4 base = rsel ? glm::vec4(0.86f, 0.86f, 0.89f, 0.98f)
                                    : glm::vec4(0.79f, 0.79f, 0.82f, 0.82f);
        rounded_rect(renderer, bx, button_y, btn_w, btn_h, base, btn_h*0.42f);
    }
    /* White label, with a soft dark shadow so it stays legible on the light
     * plate. */
    renderer.draw_text(btn_label, 0.5f - tw/2.0f + sh_x, button_y + btn_h/2.0f - btn_cap/2.0f + sh_y,
        btn_scale, glm::vec4(0.0f, 0.0f, 0.0f, 0.35f));
    renderer.draw_text(btn_label, 0.5f - tw/2.0f, button_y + btn_h/2.0f - btn_cap/2.0f,
        btn_scale, glm::vec4(1.0f, 1.0f, 1.0f, 0.98f));

    /* Prompts below the bottom rule. ✕ reads what ✕ will actually do from where
     * the cursor is — the console keeps a per-context string for this
     * (`cross_message_text`), so on a field it offers to edit and on the button it
     * offers the button. ○ backs out of a read message but *cancels* a draft,
     * which is a different enough thing to say differently. */
    constexpr float prompt_cap = 0.0167f;             // 18 px of 1080, y 897..914
    const float prompt_scale = text_scale(prompt_cap/cap_height);
    constexpr float prompt_y = 0.8306f;
    /*
     * The button art is inset in its texture the same way the friends icon is,
     * so the size that *reads* right is not the size that draws right: at 0.0177
     * the ✕ came out 12 px against the console's 17 and the ○ 14 against 20.
     * 0.0251 puts both within a pixel. `glyph_y` is likewise the box top that
     * lands the ink at y 898/896, not the text's cap top.
     */
    constexpr float glyph_h = 0.0251f;
    constexpr float glyph_y = 0.8269f;
    /*
     * **On the button, ✕ reads "Enter" — not the button's own label.** Sony's
     * video says so plainly: every frame with the Send button lit reads "✕ Enter"
     * (`vid/all/0150`, `0155`, `0159`), and every frame with a field lit reads
     * "✕ Edit". Ours echoed "Send" back at itself.
     */
    const std::string_view ok_label = rsel ? std::string_view{"Enter"}
        : (composing ? std::string_view{"Edit"} : std::string_view{"Reply"});
    const std::array<std::pair<::action, std::string_view>, 2> prompts{{
        {action::ok, ok_label},
        {action::cancel, std::string_view{"Back"}},
    }};
    /*
     * Left edges, not centres: the console's prompts are fixed planes whose text
     * grows rightward. Measured off the 1080p frame — ✕ ink at x 730 with "Edit"
     * at 765, ○ ink at 1158 with "Back" at 1194 — and the glyph and its label are
     * anchored **separately**, because the ✕ and ○ sit differently inside their
     * own art and a single advance cannot serve both.
     */
    constexpr std::array<float, 2> glyph_x{0.3758f, 0.5994f};
    constexpr std::array<float, 2> label_x{0.3972f, 0.6206f};
    for(std::size_t i = 0; i < prompts.size(); i++) {
        const auto& [a, label] = prompts[i];
        xmb->draw_button_glyph(renderer, a, glyph_x[i], glyph_y, glyph_h, false);
        renderer.draw_text(label, label_x[i], prompt_y, prompt_scale);
    }

    renderer.pop_color();
}

/*
 * Hand the focused field to the caller's keyboard. The OSK is pushed *above*
 * this screen and this screen cannot close while it is up, so capturing `this`
 * in the completion is safe: the view outlives the keyboard by construction.
 *
 * Each field's title is the console's own context-titling — the OSK is named for
 * what it is filling in, never "Keyboard" (§7.5c). The recipient field borrows
 * the firmware's `msg_enter_online_id`, because typing a recipient by hand is
 * exactly what that string is for.
 */
void message_view::edit_focused() {
    if(!edit_callback) {
        return;
    }
    /*
     * Each field hands over the *same* setter twice: once as `live`, so the card
     * shows what is being typed while the keyboard is still open, and once as
     * `done`. There is nothing extra to do on accept — the text is already in
     * place by then, keystroke by keystroke. That is the console's behaviour, and
     * it is why the keyboard is draggable rather than modal.
     */
    /*
     * Cancelling has to bring the card *back*. Nothing else can do it: this
     * screen draws nothing at all while `editing` is set (see `render`), so a
     * keyboard that closes without saying so leaves an invisible card sitting on
     * the overlay stack — the shell looks like the plain XMB and swallows the
     * next ○ putting itself away rather than backing out of the column (by request,
     * 2026-08-20). One lambda, handed to every field.
     */
    auto ended = [this]() { editing = false; };

    switch(focused) {
        case focus::to:
            /* Unreachable: `to` is not in `stops()`. Kept so the switch stays
             * exhaustive and the enum keeps its shape for the recipient picker,
             * which is the screen that would set this. */
            break;
        case focus::subject: {
            /* `done` ends the edit; `live` only carries the text. They were the
             * same lambda, so the first keystroke cleared `editing` and the card
             * reappeared behind the keyboard — the very thing this is for. */
            auto done = [this](std::string v) { editing = false; message.subject = std::move(v); };
            auto live = [this](const std::string& v) { message.subject = v; };
            editing = true;
            edit_callback("Subject", message.subject, done, live, ended);
            break;
        }
        case focus::body: {
            auto done = [this](std::string v) {
                editing = false;
                message.body = std::move(v);
                body_scroll = 0;
            };
            auto live = [this](const std::string& v) { message.body = v; body_scroll = 0; };
            editing = true;
            /* **"Message", not the recipient's name.** The console titles the
             * body's keyboard "Message" whoever it is going to — 32 s and 33.5 s
             * of the tutorial, addressed to onlineBOB. */
            edit_callback(std::string{"Message"}, message.body, done, live, ended);
            break;
        }
        case focus::attach:
            /* The picker itself is out of scope: `attach_page` in the RCO offers
             * photo, voice, clip and game data, and none of those has a source
             * behind it here. The stop is real and the art is the console's; what
             * it opens is not built. */
            break;
        case focus::action:
            break;
    }
}

result message_view::on_action(action action) {
    const bool composing = view_mode == mode::compose;
    const auto order = stops();
    const auto here = std::ranges::find(order, focused);
    const std::size_t max_scroll = body_lines > 4 ? body_lines - 4 : 0;

    switch(action) {
        /*
         * ○ leaves. The console asks first when a draft has been written
         * (`msg_create_msg_cancel_ask`, "Do you want to cancel the message?");
         * this does not, because the confirm dialog would have to outlive the
         * screen it is confirming and the overlay stack has no way to say that
         * yet. **Deliberate divergence** — see docs/research/RESEARCH-PLAN.md; do not
         * "fix" it by dropping the dialog idea.
         */
        case action::cancel:
            if(composing && cancel_callback) {
                cancel_callback();
            }
            return result::success | result::close | result::cancel_sound;

        /*
         * Up/Down walk the stops, moving the white box. Clamped: the ends do not
         * wrap. On the body they scroll it first, because a four-line window over
         * a longer message has somewhere to go before focus should leave.
         *
         * **Silent.** the author, from the console: this card makes no sound as the
         * cursor moves around it — the sounds you hear on this screen are the
         * keyboard's. It is not a crossbar column or a list, and it does not use
         * the shared cursor sample the way one does. Ours played `ok_sound` on
         * every step.
         */
        case action::up:
            if(focused == focus::body && body_scroll > 0) {
                body_scroll--;
                return result::success;
            }
            if(here == order.end() || here == order.begin()) {
                return result::unsupported | result::error_rumble;
            }
            focused = *std::prev(here);
            return result::success;

        case action::down:
            if(focused == focus::body && body_scroll < max_scroll) {
                body_scroll++;
                return result::success;
            }
            if(here == order.end() || std::next(here) == order.end()) {
                return result::unsupported | result::error_rumble;
            }
            focused = *std::next(here);
            return result::success;

        /*
         * ✕ does what the cursor is on. Reading, every stop replies — the fields
         * are read-only and Reply is the screen's one action. Composing, a field
         * opens the keyboard on itself and the button sends.
         */
        case action::ok:
            if(!composing) {
                if(reply_callback) {
                    reply_callback(message.correspondent_id);
                }
                return result::success | result::close | result::confirm_sound;
            }
            if(focused != focus::action) {
                /* Silent too: the keyboard that opens plays its own. */
                edit_focused();
                return result::success;
            }
            /*
             * A message with no recipient, or with nothing written in it at all,
             * is not a message. **Either field counts as writing**: the console
             * lists a message box by subject, so a subject on its own is a
             * message you can send, and so is a body with no subject (by request,
             * 2026-08-20). Only both-empty is refused.
             */
            if(message.correspondent_name.empty()
                || (message.body.empty() && message.subject.empty())) {
                return result::unsupported | result::error_rumble;
            }
            if(send_callback) {
                send_callback(message.correspondent_id, message.correspondent_name,
                    message.subject, message.body);
            }
            return result::success | result::close | result::confirm_sound;

        default:
            return result::unsupported;
    }
}

}

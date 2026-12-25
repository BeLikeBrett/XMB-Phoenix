/* XMB Phoenix — the notification toasts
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
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module phoenix.app;

import :notification;
import :main_menu;   // text_scale / cap_height, the crossbar's own metrics
import spdlog;
import dreamrender;
import glm;

namespace app {

namespace {

/*
 * The plate. `tex_notification` is 64x64 of flat grey — RGB (63, 64, 63), body
 * alpha 223, with a 2 px rim at alpha 245 and a 2 px transparent margin round
 * the outside, corners about 4-5 px. Nine-sliced with a cap that clears the
 * margin and the rim.
 */
constexpr float plate_cap_px = 8.0f;
constexpr float plate_src_px = 64.0f;

/*
 * **Measured off real footage** (docs/NOTIFICATIONS.md §3a), not guessed: two
 * HDMI captures of a real console, calibrated against the clock bar, whose right
 * edge comes out at 0.9401 in the 1080p clip and 0.9396 on our own RPCS3 rig
 * running real vsh at 4K — agreement to 0.0005 across unrelated sources, which
 * is what proves the video is full-frame and the fractions below are real.
 *
 * The clips are CFW *colour* mods, so their tint is worthless and their
 * **geometry is stock**: a texture swap moves nothing and animates nothing.
 *
 *   right edge  0.9474  (0.9477 in the second clip)
 *   top edge    0.0750  (0.0778 in the second clip)
 *
 * **The toast sits in the clock bar's corner, not under it.** The bar occupies
 * 0.069..0.123 and the toast starts at 0.075 — over it — and no clock is visible
 * in any frame while a toast is up. An earlier pass here put the toast *below*
 * the bar at 0.134, on the reasoning that two things cannot share a corner. On
 * this console they do, and the notification wins.
 */
constexpr float right_edge = 0.9474f;
constexpr float top_edge   = 0.0750f;
constexpr float pad_x      = 14.0f/1920.0f;
constexpr float pad_y      = 11.0f/1080.0f;
constexpr float icon_h     = 44.0f/1080.0f;
constexpr float icon_gap   = 12.0f/1920.0f;
/*
 * **One size for every line.** The toast's Text objects carry different values
 * in `unknownInt56` — 0x15 for `notification_message_a` and `_label0_b`, 0x14
 * for `_label1_b`, 0x16 for `_label2_b` — and an earlier pass here read that as
 * a type hierarchy and drew the three lines at 1.25x and 0.85x.
 *
 * **It measured false.** On the 720p capture, lines 0 and 2 both begin with the
 * word "PSN", and those same three letters come out 10 px and 11 px tall — one
 * pixel apart, which is nothing at that resolution. On the 1080p capture the two
 * lines measure 18 px and 17 px. The styles render at the same size.
 *
 * What `unknownInt56` actually indexes is almost certainly the **prerender
 * slot**: `notification_prerender_0b` / `_1b` / `_2b` carry 0x15 / 0x14 / 0x16
 * in the same order, and those are the rasterise-ahead buffers (§3c). A
 * reference to a text buffer, not a font size.
 *
 * The size itself is the shell's, from 0x15 being shared with the button-prompt
 * labels, which §7.3a measured 1:1 at Rodin 13 px of 720.
 */
constexpr float line_cap   = 0.0176f;   // 0x15, the prompt-row size (§7.3a)
constexpr float line_gap   = 9.0f/1080.0f;
constexpr float line_gap_last = line_gap*37.0f/20.0f;
constexpr float min_width  = 260.0f/1920.0f;
constexpr float max_width  = 640.0f/1920.0f;

/*
 * **The shadows are the console's, and they are in its own coordinate space.**
 * `page_notification` states both outright (§7.2, and the object tree itself):
 *
 *     notification_icon_shadow_a   posX="1"    posY="-1"
 *     notification_message_a       shadowX="4" shadowY="-5"
 *                                  shadowRed/Green/Blue="0.25" shadowAlpha="1"
 *
 * **RCO's +Y is up**, so those negative offsets are *downward* — the same tree
 * puts the mouse pointer's shadow at `posY="-5"`, and a cursor's shadow falls
 * down. An earlier pass here read them as screen coordinates and lifted the icon
 * shadow one pixel *up*, which is a highlight, not a shadow.
 *
 * The numbers are in the XMB's internal 1280x720 (§7.3a), not in our 1920x1080.
 *
 * **The icon's transfer; the text's do not, and that is informative.** Converted
 * literally, the text shadow lands 6 px right and 7.5 px down of a 19 px cap and
 * reads as a *second line of grey text* rather than a shadow — and `0.25` came
 * out mid-grey, not the near-black it should be, because this renderer
 * composites linearly and 0.25 linear is sRGB 137. Both say the same thing: the
 * console's text shadow is **soft**, spread over that offset by a blur we do not
 * have, and its 0.25 is not our 0.25.
 *
 * So the icon keeps the console's figures, and the text keeps the console's
 * *idea* — down and to the right, dark, subordinate — at an offset that reads
 * correctly as a hard-edged copy. Corrected here rather than in the source
 * numbers, so §7.2 stays a record of what the firmware says.
 */
constexpr float icon_shadow_x = 1.0f/1280.0f;
constexpr float icon_shadow_y = 1.0f/720.0f;
constexpr float text_shadow_x = 2.0f/1920.0f;
constexpr float text_shadow_y = 2.0f/1080.0f;

/*
 * The icons are 100x100 canvases with a ~60 px drawing inside them, so they are
 * placed and sized from their **ink**, not their canvas — the same trap the
 * friend icon and the button plates set (§7.6k, §7.7). These are the measured
 * ink boxes, as a fraction of the 100 px canvas: (x0, y0, w, h).
 */
struct ink_box { float x0, y0, w, h; };

ink_box ink_for(std::string_view tex) {
    if(tex == "tex_notification_friend")   { return {0.19f, 0.20f, 0.67f, 0.68f}; }
    if(tex == "tex_notification_info")     { return {0.22f, 0.23f, 0.61f, 0.62f}; }
    if(tex == "tex_notification_caution")  { return {0.23f, 0.23f, 0.59f, 0.61f}; }
    if(tex == "tex_notification_music")    { return {0.19f, 0.18f, 0.63f, 0.71f}; }
    if(tex == "tex_notification_settings") { return {0.13f, 0.23f, 0.80f, 0.61f}; }
    if(tex == "tex_notification_headset")  { return {0.24f, 0.23f, 0.57f, 0.62f}; }
    if(tex == "tex_notification_keypad")   { return {0.24f, 0.30f, 0.62f, 0.46f}; }
    if(tex == "tex_notification_mediasever") { return {0.23f, 0.23f, 0.59f, 0.61f}; }
    if(tex == "tex_notification_psbutton_insensitive") { return {0.14f, 0.14f, 0.77f, 0.78f}; }
    if(tex == "tex_notification_trophy_platinum") { return {0.04f, 0.02f, 0.92f, 0.96f}; }
    if(tex.starts_with("tex_notification_trophy_")) { return {0.05f, 0.04f, 0.90f, 0.91f}; }
    return {0.0f, 0.0f, 1.0f, 1.0f};
}

/*
 * Draw a texture's ink box into a screen rectangle. The whole canvas is the
 * source; the sub-rectangle that actually has drawing in it lands on the target,
 * which is what makes a 60-of-100 icon come out the size it was asked for.
 */
void draw_ink(dreamrender::gui_renderer& renderer, const dreamrender::texture& tex,
    const ink_box& box, float x, float y, float w, float h, glm::vec4 tint = glm::vec4(1.0f))
{
    renderer.draw_image_uv(tex, x, y, w, h,
        glm::vec4(box.x0, box.y0, box.x0 + box.w, box.y0 + box.h), tint);
}

/* The plate, nine-sliced. Half-texel inset on the inner edges so the caps do not
 * bleed the rim into the body (§7.7aa). */
void nine_slice(dreamrender::gui_renderer& renderer, const dreamrender::texture& tex,
    float x, float y, float w, float h, glm::vec4 tint)
{
    const float u = plate_cap_px/plate_src_px;
    const float ht = 0.5f/plate_src_px;
    const float cw  = std::min(plate_cap_px/1920.0f, w/2.0f);
    const float chh = std::min(plate_cap_px/1080.0f, h/2.0f);
    const std::array xs{x, x + cw, x + w - cw};
    const std::array ws{cw, w - 2.0f*cw, cw};
    const std::array ys{y, y + chh, y + h - chh};
    const std::array hs{chh, h - 2.0f*chh, chh};
    const std::array us{0.0f, u + ht, 1.0f - u + ht};
    const std::array uw{u - ht, 1.0f - 2.0f*(u + ht), u - ht};
    for(int r = 0; r < 3; r++) {
        for(int c = 0; c < 3; c++) {
            if(ws[c] <= 0.0f || hs[r] <= 0.0f) { continue; }
            renderer.draw_image_uv(tex, xs[c], ys[r], ws[c], hs[r],
                glm::vec4(us[c], us[r], us[c] + uw[c], us[r] + uw[r]), tint);
        }
    }
}

/* The gap *below* line `i`. The last gap of a three-line toast is the wide one
 * (see `line_gap_last`); everything else is the ordinary one. */
float gap_after(std::size_t line, std::size_t count) {
    return (count >= 3 && line == 0) ? line_gap : (count >= 3 ? line_gap_last : line_gap);
}

/* Ease-out, so the slide arrives rather than stopping dead. */
float smooth_out(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return 1.0f - (1.0f - t)*(1.0f - t);
}

}

std::string_view notification_center::texture_for(kind icon) {
    switch(icon) {
        case kind::plain:           return {};
        case kind::info:            return "tex_notification_info";
        case kind::caution:         return "tex_notification_caution";
        case kind::friend_:         return "tex_notification_friend";
        case kind::music:           return "tex_notification_music";
        case kind::settings:        return "tex_notification_settings";
        case kind::headset:         return "tex_notification_headset";
        case kind::keypad:          return "tex_notification_keypad";
        case kind::mediaserver:     return "tex_notification_mediasever";
        case kind::psbutton:        return "tex_notification_psbutton_insensitive";
        case kind::trophy_bronze:   return "tex_notification_trophy_bronze";
        case kind::trophy_silver:   return "tex_notification_trophy_silver";
        case kind::trophy_gold:     return "tex_notification_trophy_gold";
        case kind::trophy_platinum: return "tex_notification_trophy_platinum";
    }
    return {};
}

void notification_center::raise(kind icon, std::string line) {
    raise(icon, std::vector<std::string>{std::move(line)});
}

void notification_center::raise(kind icon, std::vector<std::string> lines) {
    std::erase_if(lines, [](const std::string& l) { return l.empty(); });
    if(lines.empty()) {
        return;
    }
    /* Three is the console's maximum: `notification_b` has exactly three Text
     * objects and there is no fourth slot to put a line in. */
    if(lines.size() > 3) {
        lines.resize(3);
    }
    /* Already queued? Then it has already been said. */
    const auto same = [&](const toast& t) {
        return t.icon == icon && t.lines == lines;
    };
    if(std::ranges::any_of(waiting, same) || (current && same(*current))) {
        return;
    }

    /* The rolling-minute cap. */
    const auto now = clock::now();
    while(!recent.empty() && now - recent.front() > std::chrono::seconds(60)) {
        recent.pop_front();
    }
    if(recent.size() >= max_per_minute) {
        if(dropped++ == 0) {
            spdlog::warn("Notification: more than {} in a minute; dropping the rest "
                "until the burst passes", max_per_minute);
        }
        return;
    }
    if(dropped > 0) {
        spdlog::info("Notification: dropped {} during the burst", dropped);
        dropped = 0;
    }
    recent.push_back(now);

    spdlog::info("Notification: {}", lines.front());
    waiting.push_back(toast{icon, std::move(lines)});
}

/*
 * **It fades; it does not slide.** Tracked frame by frame at 30 fps on the 1080p
 * capture, the plate's right edge never moves and neither does its left once it
 * is opaque — what looks like a slide is the fade crossing a detection
 * threshold. The rise takes 0.10-0.13 s and the fall 0.07-0.10 s
 * (docs/NOTIFICATIONS.md §3a).
 *
 * The name is kept because every caller multiplies an alpha by it; it is an
 * opacity now, not a position.
 */
float notification_center::slide_at(float age) const {
    const float out_at = fade_in_seconds + dwell_seconds;
    if(age < fade_in_seconds) {
        return smooth_out(age/fade_in_seconds);
    }
    if(age < out_at) {
        return 1.0f;
    }
    return 1.0f - smooth_out((age - out_at)/fade_out_seconds);
}

void notification_center::render(dreamrender::gui_renderer& renderer, shell* xmb) {
    /*
     * Take the next one when the last has finished leaving. **One at a time, and
     * that is settled** (the author asked the right question, 2026-08-20): the console
     * queues, it does not stack.
     *
     * `notification_a` and `notification_b` sit at **posX=0, posY=0, posZ=0** —
     * the identical position. Two planes at the same coordinates cannot both be
     * seen, so they are not two slots; they are **two shapes for one slot**, a
     * one-line toast and a three-line one. And 231 frames of real footage never
     * show two at once.
     */
    if(!current && !waiting.empty()) {
        current = std::move(waiting.front());
        waiting.pop_front();
        started = clock::now();
        logged = false;
    }
    if(!current) {
        return;
    }

    const float age = std::chrono::duration<float>(clock::now() - started).count();
    if(age > fade_in_seconds + dwell_seconds + fade_out_seconds) {
        current.reset();
        return;
    }

    const float slide = slide_at(age);
    if(slide <= 0.0f) {
        return;
    }

    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const std::string_view tex_name = texture_for(current->icon);
    const bool has_icon = !tex_name.empty();

    /* Wide enough for the longest line, within bounds. */
    float text_w = 0.0f;
    for(std::size_t i = 0; i < current->lines.size(); i++) {
        const float s = text_scale(line_cap/cap_height);
        text_w = std::max(text_w, renderer.measure_text(current->lines[i], s).x);
    }
    const float icon_w = has_icon ? icon_h/aspect : 0.0f;
    const float body_w = text_w + (has_icon ? icon_w + icon_gap : 0.0f);
    const float w = std::clamp(body_w + 2.0f*pad_x, min_width, max_width);

    const std::size_t count = current->lines.size();
    float text_h = 0.0f;
    for(std::size_t i = 0; i < count; i++) {
        text_h += line_cap;
        if(i + 1 < count) { text_h += gap_after(i, count); }
    }
    const float h = std::max(text_h, has_icon ? icon_h : 0.0f) + 2.0f*pad_y;

    /* Fixed. The console's plate does not travel — see `slide_at`. */
    const float x1 = right_edge;
    const float x0 = x1 - w;
    const float y0 = top_edge;

    /* Log the settled rect once per toast, so the geometry can be read off a
     * headless run instead of guessed at from a JPEG. */
    if(!logged && slide >= 1.0f) {
        logged = true;
        spdlog::debug("Notification rect: x {:.4f}..{:.4f} y {:.4f}..{:.4f} "
            "(w {:.4f} h {:.4f}, {} line(s))", x0, x1, y0, y0 + h, w, h,
            current->lines.size());
    }

    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, slide));

    if(const auto* plate = xmb->notif_texture("tex_notification"); plate != nullptr) {
        nine_slice(renderer, *plate, x0, y0, w, h, glm::vec4(1.0f));
    } else {
        /* No firmware tree: draw the plate ourselves, in its own colours. */
        renderer.draw_rect(glm::vec2(x0, y0), glm::vec2(w, h),
            glm::vec4(63.0f/255.0f, 64.0f/255.0f, 63.0f/255.0f, 223.0f/255.0f));
    }

    float text_x = x0 + pad_x;
    if(has_icon) {
        const float ix = x0 + pad_x;
        const float iy = y0 + (h - icon_h)/2.0f;
        if(const auto* icon = xmb->notif_texture(tex_name); icon != nullptr) {
            const auto box = ink_for(tex_name);
            /* The console shadows the icon at (+1, -1) — stated outright in the
             * object tree (§7.2), one of the few numbers this screen ships. */
            draw_ink(renderer, *icon, box, ix + icon_shadow_x, iy + icon_shadow_y,
                icon_w, icon_h, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));
            draw_ink(renderer, *icon, box, ix, iy, icon_w, icon_h);
        }
        text_x = ix + icon_w + icon_gap;
    }

    float ty = y0 + (h - text_h)/2.0f;
    for(std::size_t i = 0; i < current->lines.size(); i++) {
        const float s = text_scale(line_cap/cap_height);
        /* Down and to the right, and dark enough to sit *under* the type
         * rather than beside it. */
        renderer.draw_text(current->lines[i], text_x + text_shadow_x, ty + text_shadow_y,
            s, glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));
        renderer.draw_text(current->lines[i], text_x, ty, s,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.96f));
        ty += line_cap + gap_after(i, current->lines.size());
    }

    renderer.pop_color();
}

}

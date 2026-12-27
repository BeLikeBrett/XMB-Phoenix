/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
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
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

module phoenix.app;

import sdl2;
import spdlog;
import i18n;
import glm;
import vulkan_hpp;
import vma;
import dreamrender;

import phoenix.config;
import phoenix.layout;
import phoenix.session;
import phoenix.utils;
import :browser_view;
import :menu_base;
import :menu_utils;
import :applications_menu;
import :friends_menu;
import :games_menu;
import :message_box_menu;
import :psn_menu;
import :settings_menu;
import :users_menu;
import :files_menu;

using namespace mfk::i18n::literals;

namespace app {

main_menu::main_menu(app::shell* xmb) : xmb(xmb) {

}

namespace {

/* Translated fallback name for a stock column id. Layout files may override it
 * with an explicit "name", but then the name is verbatim and untranslated —
 * which is the right trade for a personal layout. */
std::string default_column_name(const std::string& id) {
    if(id == "users")       return "Users"_();
    if(id == "settings")    return "Settings"_();
    if(id == "photo")       return "Photo"_();
    if(id == "music")       return "Music"_();
    if(id == "video")       return "Video"_();
    if(id == "tv")          return "TV"_();
    if(id == "game")        return "Game"_();
    if(id == "application") return "Application"_();
    if(id == "network")     return "Network"_();
    /* The console's own string, from xmb_ingame.rco's English TextTree —
     * no space either side of the trademark (§7.3). */
    if(id == "psn")         return "Discord™Network";
    if(id == "friends")     return "Friends"_();
    return id;
}

std::filesystem::path resolve_icon(const layout::column_spec& column) {
    const auto& assets = config::CONFIG.asset_directory;
    if(column.icon.empty()) {
        return assets / ("icons/icon_category_" + column.id + ".png");
    }
    std::filesystem::path icon{column.icon};
    return icon.is_absolute() ? icon : assets / icon;
}

/*
 * Draw an icon centred on (cx, cy) — both in screen-height units from the top
 * left — fitted into a square quad of `size`, keeping its own aspect.
 *
 * The art genuinely comes in three aspect classes (§3.6, read off the files:
 * 314x178, 237x178, 178x178), but the only folder row the console has actually
 * been seen to draw uses the *square* 178x178 `tex_album_icon` in a square
 * quad, template-matched at 0.896. Nobody has yet observed a 314x178 texture
 * rendered, so whether those get a wider quad or are letterboxed into a square
 * one is unknown, and letterboxing is the conservative choice. What must not
 * happen either way is stretching art to fill the quad.
 */
void draw_icon(dreamrender::gui_renderer& renderer, const dreamrender::texture& icon,
    float cx, float cy, float size, float aspect = 0.0f, bool force_glass = false,
    bool no_glass = false)
{
    /* A row may deliberately carry no icon — see the Sign Out row, which has no
     * console counterpart and no art worth inventing for it. An unloaded
     * texture draws nothing rather than a placeholder. */
    if(!icon.loaded) {
        return;
    }

    float w = size;
    float h = size;
    if(aspect > 0.0f) {
        /*
         * A fixed-aspect tile: the quad is `size` *tall* and `aspect` times that
         * wide, and the art is letterboxed inside it. That is how a PS3 game
         * reads -- a landscape tile the height of its row -- and it also means a
         * Steam portrait cover used as a fallback sits inside the same frame as
         * a proper wide banner instead of changing the row's shape.
         */
        h = size;
        w = size*aspect;
        const float art = static_cast<float>(icon.width)/static_cast<float>(icon.height);
        if(art > aspect) {
            h = w/art;
        } else if(art < aspect) {
            w = h*art;
        }
    } else if(icon.width > icon.height) {
        h = size*static_cast<float>(icon.height)/static_cast<float>(icon.width);
    } else if(icon.height > icon.width) {
        w = size*static_cast<float>(icon.width)/static_cast<float>(icon.height);
    }
    const float x = (cx - w/2.0f)/static_cast<float>(renderer.aspect_ratio);
    const float y = cy - h/2.0f;
    /* The grandparent icons keep the glass whatever the option says — the
     * crossbar's top row is glass on the console and the setting only ever
     * governs what hangs below it (2026-08-15). */
    if(!no_glass && (force_glass || config::CONFIG.iconGlassRefraction)) {
        renderer.draw_image_glass(icon, x, y, w, h);
    } else {
        renderer.draw_image(icon, x, y, w, h);
    }
}

/*
 * Like `draw_icon`, but the art **fills** the box and the overflow is cut off,
 * rather than being letterboxed inside it.
 *
 * For a folder's face. The console never needs this — a PS3 `ICON0` is always
 * 320x176, so it already matches the slot it goes in — but a Steam or Lutris
 * title may have nothing but a portrait cover, and letterboxing a portrait into
 * a landscape folder leaves silver bars down both sides and reads as broken.
 *
 * Done with the scissor rather than UVs because `draw_image` takes no texture
 * coordinates: the art is scaled up until it covers, drawn centred, and clipped
 * to the box. Costs one scissor change.
 */
void draw_icon_cover(dreamrender::gui_renderer& renderer, const dreamrender::texture& icon,
    float cx, float cy, float size, float aspect)
{
    if(!icon.loaded || icon.width == 0 || icon.height == 0 || aspect <= 0.0f) {
        return;
    }
    const auto ar = static_cast<float>(renderer.aspect_ratio);

    /* The box the art must fill — `draw_icon`'s tile, `size` tall by `aspect`
     * times that wide, in the same units it uses. */
    const float box_h = size;
    const float box_w = size*aspect;

    /*
     * The same fit as `draw_icon`, with the comparison inverted: where that one
     * shrinks the axis that would overflow, this grows the axis that would
     * otherwise leave a gap.
     */
    float w = box_w;
    float h = box_h;
    const float art = static_cast<float>(icon.width)/static_cast<float>(icon.height);
    if(art > aspect) {
        w = h*art;          // wider than the box: spill left and right
    } else if(art < aspect) {
        h = w/art;          // taller: spill top and bottom
    }

    renderer.set_clip((cx - box_w/2.0f)/ar, cy - box_h/2.0f, box_w/ar, box_h);
    renderer.draw_image(icon, (cx - w/2.0f)/ar, cy - h/2.0f, w, h);
    renderer.reset_clip();
}

/*
 * The status badge — blue disc for Online, amber clock for Not Available, red
 * cross for Offline, controller for someone in a game.
 *
 * Immediately left of the Online ID, vertically centred on the name's cap
 * height — which is the row's own y: draw_text's y is the cap top and the label
 * is drawn at y - cap_height*row_label_size/2, so the cap is centred on y by
 * construction. The placement started as the author's design decision (2026-08-15)
 * and Sony's own screenshot has since confirmed it; the *gap* is still a choice,
 * see badge_gap_px in main_menu.cppm.
 *
 * On the selected row the avatar is drawn 2.31x and reaches under the badge,
 * which is drawn over it. That is a consequence of the column's measured
 * geometry rather than a layout of ours: there is only 0.021 H of clear space
 * between an enlarged avatar and the label, and the badge is wider than that.
 */
float badge_left_x(dreamrender::gui_renderer& renderer, const menu::friend_row& row,
    float label_x)
{
    const dreamrender::texture* badge = row.get_badge();
    if(badge == nullptr || !badge->loaded) {
        /* No firmware art, so no badge and nothing to align to; the balloon
         * falls back to the name's own left edge. */
        return label_x;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    return label_x - (badge_gap + static_cast<float>(badge->width)*badge_scale)/aspect;
}

/*
 * How far this row's text has to move right to keep the badge off the avatar.
 *
 * Zero on every row whose icon is small enough — which is every unfocused row —
 * so the column's measured geometry is untouched wherever it can be. See
 * badge_avatar_clearance for the console's own behaviour and why this is a floor
 * rather than a replacement.
 */
float friend_text_shift(dreamrender::gui_renderer& renderer, const menu::friend_row& row,
    float icon_cx, float label_x, float icon_size)
{
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float clear = (icon_cx + icon_size/2.0f + badge_avatar_clearance)/aspect;
    return std::max(0.0f, clear - badge_left_x(renderer, row, label_x));
}

/* One badge, drawn at `badge_scale` so the 28x28 discs and the 38x24 controller
 * each keep their own shape, centred on the line it belongs to. */
void draw_badge(dreamrender::gui_renderer& renderer, const dreamrender::texture* badge,
    float left_x, float centre_y)
{
    if(badge == nullptr || !badge->loaded) {
        return;
    }
    const float w = static_cast<float>(badge->width)*badge_scale;
    const float h = static_cast<float>(badge->height)*badge_scale;
    renderer.draw_image(*badge, left_x, centre_y - h/2.0f, w, h);
}


/*
 * A theme colour mixed towards white by `f`, ready for the renderer.
 *
 * Two conversions are folded into one place here, and both matter to how the
 * card looks:
 *
 * The **mix** is done in sRGB. The gloss and rim fractions were solved on
 * photographs, whose values are sRGB-encoded, and 0.48 of white mixed in linear
 * space comes out visibly brighter than the console's card does.
 *
 * The **result is converted to linear**, because the renderer takes linear
 * colour and the theme palette does not: `utils::xmb_month_colour`'s entries are
 * written as screen values — 0.20/0.45/0.95 annotated "blue", 0.80/0.50/0.25
 * "orange/brown" — which is an sRGB triple, not a linear one. Handed straight
 * through, the console's saturated blue card renders as pale sky. That the
 * background clear does hand them straight through is a real inconsistency in
 * this fork, but it is the *background's* to settle; a card that reproduces the
 * photographs is worth more here than one that matches a wave which is itself
 * washed out.
 */
glm::vec4 theme_colour(glm::vec3 srgb, float white, float alpha) {
    const auto to_linear = [](float v) {
        v = std::clamp(v, 0.0f, 1.0f);
        return v <= 0.04045f ? v/12.92f : std::pow((v + 0.055f)/1.055f, 2.4f);
    };
    glm::vec4 out{0.0f, 0.0f, 0.0f, alpha};
    for(int i = 0; i < 3; i++) {
        out[i] = to_linear(glm::mix(srgb[i], 1.0f, white));
    }
    return out;
}

/*
 * A rounded quad with a vertical gradient. draw_rect can round corners but is
 * one flat colour; draw_quad takes per-vertex colour but does not work out the
 * quad's own aspect for the corner shader, so that is passed explicitly. The
 * radii are fractions of *this quad's* height, which is why a strip laid over
 * part of a card needs its radius rescaled to match the card's.
 */
void draw_rounded_gradient(dreamrender::gui_renderer& renderer, float x, float y,
    float w, float h, glm::vec4 top, glm::vec4 bottom, float radius_top, float radius_bottom)
{
    dreamrender::simple_renderer::params p{};
    p.border_radius = {radius_top, radius_top, radius_bottom, radius_bottom};
    p.aspect_ratio = static_cast<float>(renderer.aspect_ratio)*w/h;
    const std::array<dreamrender::simple_renderer::vertex_data, 4> quad{{
        {{x,     y    }, top,    {0.0f, 0.0f}},
        {{x + w, y    }, top,    {1.0f, 0.0f}},
        {{x,     y + h}, bottom, {0.0f, 1.0f}},
        {{x + w, y + h}, bottom, {1.0f, 1.0f}},
    }};
    renderer.draw_quad(quad, p);
}

/* The card's height, from the avatar it is drawn around. */
float friend_card_height(float icon_size) {
    return icon_size/friend_card_avatar_fraction;
}

/*
 * How big the picture is drawn inside its frame: the largest centred square the
 * frame's inner edge contains.
 *
 * With the square corners the frame has (see avatar_frame_radius) that is simply
 * the block less the line on both sides, and the picture meets the line all the
 * way round. The rounded case is kept because the radius is a constant somebody
 * may turn up: a rounded frame does not fit a square picture at the corners, and
 * a picture drawn at the frame's own size pushes its four corners out past the
 * curves while the frame lies across the middle of each edge. Shrinking it until
 * its corners land on the inner curve fixes both at once.
 *
 * The corner sits at (p, p) from the centre; the inner curve's corner is an arc
 * of radius `inner_r` centred at `block/2 - radius` on both axes, and the corner
 * is contained when it is no further from that centre than the arc's own radius —
 * hence the sqrt(2), the diagonal of a square being that times its half-side. The
 * straight edges bound it too, which is what the min is for and what decides it
 * outright when the radius is zero.
 *
 * The frame's thickness is absolute (one line width on every row) while its
 * radius is proportional, so this is a function of the block rather than a
 * constant.
 */
float friend_picture_size(float block) {
    const float b = std::min(avatar_frame_thickness, block/4.0f);
    const float radius = avatar_frame_radius*block;
    const float inner_r = std::max(radius - b, 0.0f);
    constexpr float inv_sqrt2 = 0.70710678f;
    const float corner = block/2.0f - radius + inner_r*inv_sqrt2;
    return 2.0f*std::min(block/2.0f - b, corner);
}

/*
 * The frame around a Friend's picture: a rounded **outline** in the Friend's own
 * colour, drawn around the picture — and **only while the row is unfocused**.
 *
 * An outline and not a plate: a Friend's picture from a real provider is a square
 * photograph edge to edge, and a plate showing through around it would put a
 * coloured margin where the console has none (2026-08-15). The picture is
 * sized to sit inside the line rather than under it, so the line takes none of
 * the picture and the picture crosses none of the line — see friend_picture_size.
 *
 * **The outline is the unfocused state's whole share of the colour.** Focus
 * replaces it with the card, in that same colour, and the outline fades out as
 * the card fades in — an outline sitting on a card of its own colour has nothing
 * to say and reads as a smudge on the card's edge (2026-08-15). So a row
 * carries the colour either way: as a line around the picture when it is one of
 * many, as the whole card when it is the one you are on.
 *
 * There is no primitive here that draws a ring, so the same rounded rectangle is
 * drawn four times, each clipped to one edge of itself. The corners come out
 * round because every one of the four is the whole rounded shape.
 */
void draw_avatar_frame(dreamrender::gui_renderer& renderer, float icon_cx, float y,
    float size, glm::vec3 colour, float alpha)
{
    if(alpha <= 0.0f) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const glm::vec4 c = theme_colour(colour, 0.0f, alpha);
    const float x = (icon_cx - size/2.0f)/aspect;
    const float top = y - size/2.0f;
    const float w = size/aspect;
    const float b = std::min(avatar_frame_thickness, size/4.0f);   // vertical thickness
    const float bx = b/aspect;                                     // and across the screen

    const auto edge = [&](float cx, float cy, float cw, float ch) {
        renderer.set_clip(cx, cy, cw, ch);
        draw_rounded_gradient(renderer, x, top, w, size, c, c,
            avatar_frame_radius, avatar_frame_radius);
    };
    edge(x, top, w, b);
    edge(x, top + size - b, w, b);
    edge(x, top + b, bx, size - 2.0f*b);
    edge(x + w - bx, top + b, bx, size - 2.0f*b);
    renderer.reset_clip();
}

/*
 * The focused row's card: a rounded, theme-coloured plate with a lighter rim and
 * a gloss over its top half, drawn behind everything else in the row.
 *
 * **The card takes the Friend's own colour** — the same one the outline around
 * their picture is drawn in, so an unfocused row already tells you what colour it
 * will turn when you land on it, and the row reads as one object rather than a
 * frame and a plate that happen to share a line (2026-08-15).
 *
 * That is a deliberate divergence, and worth naming as one: on the console the
 * card takes the *theme* colour and the avatar frames do not. One photograph
 * shows an orange card behind a Friend whose picture is framed in green, with
 * silver, pink and blue frames on the rows below it. So the console has two
 * unrelated colours here and this fork has one.
 *
 * Either way it is the *undimmed* colour, never the hour-shaded one the
 * background is cleared to, because that is what the photographs show: a vivid
 * card against a background several stops darker.
 *
 * Nothing is drawn at the far right, where the console puts the Friend's trophy
 * level. That slot is deliberately left empty (2026-08-15): no provider
 * here can say what a Friend's level is, and a number invented for it would read
 * as a real one. The space is in the card, waiting for something that earns it.
 */
void draw_friend_card(dreamrender::gui_renderer& renderer, float icon_cx, float y,
    float icon_size, glm::vec3 base, float alpha)
{
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float h = friend_card_height(icon_size);
    const float w = friend_card_aspect*h;
    const float x = (icon_cx - icon_size/2.0f - friend_card_avatar_inset*h)/aspect;

    const glm::vec4 fill  = theme_colour(base, 0.0f, alpha);
    const glm::vec4 rim   = theme_colour(base, friend_card_border_gloss, alpha);
    const glm::vec4 gloss = theme_colour(base, friend_card_gloss, alpha);

    const float b = friend_card_border*h;
    /* Each layer's radius is the card's, less however far that layer is inset,
     * expressed in that layer's own height — so the curves stay concentric. */
    const float r = friend_card_corner_radius;
    const float inner_h = h - 2.0f*b;
    const float inner_r = (r - friend_card_border)*h/inner_h;

    draw_rounded_gradient(renderer, x, y - h/2.0f, w/aspect, h, rim, rim, r, r);
    draw_rounded_gradient(renderer, x + b/aspect, y - h/2.0f + b, (w - 2.0f*b)/aspect, inner_h,
        fill, fill, inner_r, inner_r);

    const float gloss_h = friend_card_gloss_end*h - b;
    draw_rounded_gradient(renderer, x + b/aspect, y - h/2.0f + b, (w - 2.0f*b)/aspect, gloss_h,
        gloss, fill, inner_r*inner_h/gloss_h, 0.0f);
}

/*
 * The comment balloon: `tex_speech_balloon` stretched to a fixed width, sitting
 * above the Online ID with its tail pointing down-left at it, and the Friend's
 * comment inside.
 *
 * The art is drawn as-is rather than tinted: `item_tex_CardBallon` is already
 * white, opaque and shadowed, so white is the identity here.
 *
 * **Three slices, not one stretch** (see the balloon_art_* constants): the caps
 * are drawn at their own scale so both rounded corners and the tail keep their
 * shape at any width, and the middle is filled from one uniform column of the
 * art. Each slice is the whole texture drawn at a different size and clipped to
 * its own band, which is the only way to take a sub-rectangle of a texture with
 * the primitives this renderer offers.
 *
 * The comment is set at row_subtitle_size. That is this fork's measured
 * second-line size rather than a new number: solving the photographed x-height
 * for an em gives 0.0181 H against the constant's 0.0167 H, and 8% is inside
 * what a photograph of a screen can resolve.
 */
void draw_comment_balloon(dreamrender::gui_renderer& renderer, const menu::friend_row& row,
    float label_x, float y, float icon_size, float alpha)
{
    const dreamrender::texture* art = row.get_balloon();
    if(art == nullptr || !art->loaded || row.get_comment().empty()) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float card = friend_card_height(icon_size);

    /* The body is what the measurements describe; the art around it — margin,
     * tail and shadow — follows from the scale the body implies. `s` is one
     * pixel of art in screen-height units, `su` the same across the screen.
     * draw_image takes both its sizes in height units, positions are in screen
     * fractions, hence the two. */
    const float body_w = friend_balloon_width*card;
    const float body_h = friend_balloon_body*card;
    const float s = body_h/balloon_body_h;
    const float su = s/aspect;

    const float body_left = badge_left_x(renderer, row, label_x);
    const float body_top = y - friend_balloon_rise*card - body_h;
    const float art_w = balloon_art_w*s;

    /* Left cap: art column balloon_body_x lands on the body's left edge. */
    const float left_x = body_left - balloon_body_x*su;
    const float art_y = body_top - balloon_body_y*s;
    /* Right cap: the far edge of the body lands on the body's right edge. */
    const float right_x = body_left + body_w/aspect
        - (balloon_body_x + balloon_body_w)*su;

    const float mid_from = left_x + balloon_cap*su;
    const float mid_to = right_x + (balloon_art_w - balloon_cap)*su;
    const glm::vec4 tint(1.0f, 1.0f, 1.0f, alpha);
    const float art_h = balloon_art_h*s;

    renderer.set_clip(left_x, art_y, balloon_cap*su, art_h);
    renderer.draw_image(*art, left_x, art_y, art_w, art_h, tint);

    if(mid_to > mid_from) {
        /* One art column stretched across the whole middle: drawn so wide that
         * column balloon_middle_col alone covers the band. Stretching the *whole*
         * texture here would drag a smeared copy of the tail into the middle.
         *
         * The band runs a pixel *past* each cap, because set_clip truncates to
         * whole pixels and three abutting scissors will otherwise leave a hairline
         * of card showing between them. Overlapping costs nothing: the art is
         * identical on both sides of each join. */
        const float px = 1.0f/static_cast<float>(renderer.frame_size.width);
        const float from = mid_from - px;
        const float span = (mid_to + px) - from;
        const float wide = balloon_art_w*span;
        renderer.set_clip(from, art_y, span, art_h);
        renderer.draw_image(*art, from - wide*balloon_middle_col/balloon_art_w,
            art_y, wide*aspect, art_h, tint);
    }

    renderer.set_clip(mid_to, art_y, (balloon_art_w - balloon_cap)*su, art_h);
    renderer.draw_image(*art, right_x, art_y, art_w, art_h, tint);

    /*
     * The comment, clipped to the body — the plate is a fixed width, so a comment
     * longer than fits must not run out onto the card.
     *
     * **When it does not fit, it scrolls** (2026-08-15). A custom Discord
     * status can be far longer than the balloon, and a comment you can only read
     * the first half of is no comment. So an overflowing line marquees: it dwells
     * at the start long enough to read, eases left until its end is flush with the
     * plate's right edge, dwells there, then eases back — a slow ping-pong rather
     * than a hard wrap-around, which reads without the jarring snap a reset-to-zero
     * would give. Everything is eased with smoothstep and paced slowly on purpose.
     * A comment that fits is drawn still, exactly as before.
     */
    const float inset = friend_balloon_text_inset*card/aspect;
    const float text_left = body_left + inset;
    const float text_y = body_top + body_h/2.0f - cap_height*row_subtitle_size/2.0f;
    const float scale = text_scale(row_subtitle_size);
    /* The comment reads as a mid grey, not black: the glyph cores in the
     * photograph bottom out at 114/255, which is 0.164 in linear. A photo of a
     * bright white plate blooms into thin dark strokes, so the real ink is this
     * dark or darker — never lighter. */
    const glm::vec4 ink(glm::vec3(0.164f), alpha);

    const float avail = body_w/aspect - 2.0f*inset;
    const float text_w = renderer.measure_text(row.get_comment(), scale).x;

    renderer.set_clip(body_left, body_top, body_w/aspect, body_h);
    if(text_w <= avail) {
        renderer.draw_text(row.get_comment(), text_left, text_y, scale, ink);
    } else {
        const float overflow = text_w - avail;
        /* Slow and soft: two seconds to read each end, and a crawl of 0.05 of the
         * screen's width per second between them, so even a long status ambles. */
        constexpr float dwell = 2.0f;
        constexpr float speed = 0.05f;
        const float travel = overflow/speed;
        const float cycle = 2.0f*(dwell + travel);

        /*
         * The scroll **restarts from the beginning every time this comment gains
         * focus** (2026-08-16): landing on a Friend part-way through their
         * status scroll is disorienting — you want to read it from the start. Only
         * one balloon is drawn at a time (the focused row's), so a single static
         * anchor is enough: when the focused comment changes, reset the clock. The
         * comment string is the identity, so re-selecting the *same* Friend also
         * restarts it, which is what "focus back on it" should do.
         */
        static std::string marquee_comment;
        static std::chrono::steady_clock::time_point marquee_start;
        const auto now = std::chrono::steady_clock::now();
        if(row.get_comment() != marquee_comment) {
            marquee_comment = row.get_comment();
            marquee_start = now;
        }
        const float elapsed = std::chrono::duration<float>(now - marquee_start).count();
        const float phase = std::fmod(elapsed, cycle);

        float shift;
        if(phase < dwell) {                              // dwell at the start
            shift = 0.0f;
        } else if(phase < dwell + travel) {              // ease out to the end
            shift = overflow*smoothstep01((phase - dwell)/travel);
        } else if(phase < 2.0f*dwell + travel) {         // dwell at the end
            shift = overflow;
        } else {                                         // ease back to the start
            shift = overflow*(1.0f - smoothstep01((phase - 2.0f*dwell - travel)/travel));
        }
        renderer.draw_text(row.get_comment(), text_left - shift, text_y, scale, ink);
    }
    renderer.reset_clip();
}

/*
 * The plate behind a title's format. Its shading is five stops read down the
 * capture's column of plate on black: a bright line along the top, dark by a
 * third of the way, then climbing to the brightest line at the bottom. Behind
 * art it lets a little under half through.
 */
void draw_format_plate(dreamrender::gui_renderer& renderer, float x, float y, float w, float alpha) {
    constexpr float cover = 0.56f;
    struct stop { float at; float level; };
    constexpr std::array stops{
        stop{0.00f, 99.0f}, stop{0.06f, 115.0f}, stop{0.18f, 92.0f}, stop{0.36f, 71.0f},
        stop{0.62f, 88.0f}, stop{0.95f, 140.0f}, stop{1.00f, 119.0f},
    };
    const auto colour = [&](float level) {
        const float v = std::pow(std::min(1.0f, level/255.0f), 2.2f)/cover;
        return glm::vec4(v, v, v*1.06f, cover*alpha);
    };
    constexpr float radius = 3.0f/2160.0f/row_badge_height;
    for(std::size_t i = 0; i + 1 < stops.size(); i++) {
        const float h = (stops[i + 1].at - stops[i].at)*row_badge_height;
        const float scaled = std::min(0.5f, radius*row_badge_height/h);
        draw_rounded_gradient(renderer, x, y + stops[i].at*row_badge_height, w, h,
            colour(stops[i].level), colour(stops[i + 1].level),
            i == 0 ? scaled : 0.0f, i + 2 == stops.size() ? scaled : 0.0f);
    }
}

/*
 * Horizontal offset of the column `u` columns from the rendered selection, in
 * screen-height units.
 *
 * Every gap is the pitch except the two either side of the selection, which
 * are 1.057x wider to make room for the larger icon. Linear inside the first
 * column either way so a slide stays smooth and the measured gap is exact once
 * it settles.
 */
float crossbar_offset(float u) {
    const float d = std::abs(u);
    if(d < 1.0f) {
        return u*crossbar_pitch*crossbar_gap_factor;
    }
    return std::copysign(crossbar_pitch*(d - 1.0f + crossbar_gap_factor), u);
}

/* Against the height of a title's tile: the disc under the cursor is 0.0905 of the
 * screen across in Sony's user's guide, and 84 of its picture's 96 lines. */
constexpr float disc_scale = 0.0905f*96.0f/84.0f/game_tile_size_selected;

/* The disc in the drive, the firmware's Blu-ray one (`item_tex_disc_bd`). It comes
 * in once and then lies still. */
void draw_disc(dreamrender::gui_renderer& renderer, const dreamrender::texture& disc,
    const menu::menu_entry& entry, float cx, float cy, float size)
{
    const float p = entry.get_disc_progress(), in = p*p*(3.0f - 2.0f*p);
    const float d = size*disc_scale*glm::mix(0.85f, 1.0f, in), shown = in*(1.0f - entry.get_disc_read());
    renderer.draw_image_turned(disc.imageView.get(), cx/static_cast<float>(renderer.aspect_ratio), cy,
        d, d, 0.0f, glm::vec4(1.0f, 1.0f, 1.0f, shown));
}

/*
 * One row of a column: its icon, and unless the caller has taken the text away,
 * its label, its subtitle and — if it is a setting — its current value.
 *
 * A setting's row is two columns (§7.3c): icon, label and subtitle on the left,
 * the value on the right at the same x the option list opens at, so the list
 * comes up under the value rather than under the label.
 *
 * `list` is how far an option list belonging to the *selected* row has opened.
 * While one is open the console dims that row's label and subtitle and takes
 * the text off every other row entirely, leaving their icons — the list
 * replaces the siblings rather than overlaying them.
 */
void draw_row(dreamrender::gui_renderer& renderer, const menu::menu_entry& entry,
    float icon_cx, float label_x, float y, float t, float list, float text, float icon_size,
    float idle)
{
    const auto thumbnail = entry.get_thumbnail();
    const bool picture = thumbnail && thumbnail->own;
    const auto& own_art = entry.get_icon();
    const float art_shape = own_art.loaded ? static_cast<float>(own_art.width)/static_cast<float>(own_art.height) : 1.0f;
    const float icon_aspect = picture ? ps3_game_icon_aspect : thumbnail ? art_shape : entry.get_icon_aspect();
    /*
     * A Friend's avatar fills a square of its own, outlined in the Friend's
     * colour. What a Friend row adds beyond that is a status badge beside the
     * name, a controller beside the game title when there is one, and a second
     * line that shows on **every** row rather than the selected one alone — an
     * unfocused Friend still says who they are and what they are playing, which
     * is the whole point of a Friends list you can read at a glance.
     *
     * Focus swaps the outline for a card in the same colour, and adds the
     * Friend's comment in a balloon above the name. **One row layout, plus a
     * focus decoration** — nothing is re-arranged when the card arrives, which is
     * what the console's own A/B pair of the same Friend shows. The card is sized
     * from `icon_size` rather than from the settled selected size so that it grows
     * with the avatar as the column scrolls, keeping the two in proportion
     * throughout, and it fades in on `t` exactly as the outline fades out.
     *
     * The one thing focus *does* move is the text, and only as far as it must:
     * the selected row's avatar is drawn 2.31x and would otherwise have the badge
     * sitting on the Friend's face. See friend_text_shift.
     */
    const auto* friend_entry = dynamic_cast<const menu::friend_row*>(&entry);
    float art_size = icon_size;
    const auto* folder_art = entry.get_folder_art();
    const bool game_row = icon_aspect > 0.0f;
    if(game_row) {
        const bool folder = icon_aspect != ps3_game_icon_aspect;
        art_size = glm::mix(folder ? game_folder_size : game_tile_size,
            folder ? game_folder_size_selected : game_tile_size_selected, t);
        if(thumbnail && !picture) {
            art_size = glm::mix(media_folder_size, media_folder_size_selected, t);
        }
        /* Coming forward for a menu or dropping back behind an open one: tiles
         * have sizes of their own, and take only that part of the row's. */
        art_size *= icon_size/glm::mix(row_icon_size, row_icon_size_selected, t);
        y += game_tile_drop*t;
    }
    /* The framed block, which is what everything else on a Friend row is placed
     * from: the card is sized to it, the outline is drawn on it, and the picture
     * is fitted inside it. */
    const float block = icon_size*friend_avatar_fit;
    if(friend_entry != nullptr) {
        if(t > 0.0f) {
            draw_friend_card(renderer, icon_cx, y, block,
                friend_entry->get_frame_colour(), t);
        }
        art_size = friend_picture_size(block);
        label_x += friend_text_shift(renderer, *friend_entry, icon_cx, label_x, block);
    }
    /*
     * **A folder row is a frame drawn around a normal-sized game tile.**
     *
     * The console composites exactly two things — a silver folder frame with a
     * tab, and the contained title's own `ICON0` inside it — and the art in
     * there is the same size the title's own row would be
     * (docs/DIGITAL-GAMES.md §15). So the frame is sized *from* the art rather
     * than the other way round: 1/0.9616 wider than the tile, and taller by its
     * own aspect, with the extra height becoming the tab.
     *
     * Drawing the frame at tile size instead — and shrinking the art to fit
     * inside it — is what left an oversized translucent slab around every
     * folder, which is what this replaced.
     */
    if(const auto* art = folder_art; art != nullptr) {
        const float frame_h = art_size;
        /*
         * **The chrome is drawn flat, without the glass refraction.** That
         * shader samples around the quad, and on a texture that is mostly
         * transparent it fringes — which is the stray line that appeared above
         * every folder's tab. Photographic art still gets the glass; a silver
         * frame with a hole in it must not.
         */
        draw_icon(renderer, entry.get_icon(), icon_cx, y, frame_h,
            folder_frame_aspect, false, true);
        /*
         * **Cover a portrait, fit a landscape.**
         *
         * A portrait cover letterboxed into a landscape folder leaves silver
         * bars down both sides and reads as broken, so it is scaled up and
         * cropped. A wide banner is a different case: cover would slice its
         * edges off — the first attempt cut `OVERWATCH` and `DARK SOULS` in half
         * — while letterboxing it costs a few pixels top and bottom and loses
         * nothing. The console needs neither; its `ICON0` is always 320x176.
         */
        /*
         * **The game tile's aspect, not the row's.** A folder entry carries the
         * *frame's* aspect (1.4662) so the chrome is not stretched, and reusing
         * that for the art letterboxed it into a box far narrower than the
         * folder's interior — most of the frame came out bare silver.
         */
        const float inner = frame_h*folder_art_height;
        const bool portrait = art->height > art->width;
        if(portrait) {
            draw_icon_cover(renderer, *art, icon_cx, y + frame_h*folder_art_dy,
                inner, ps3_game_icon_aspect);
        } else {
            draw_icon(renderer, *art, icon_cx, y + frame_h*folder_art_dy,
                inner, ps3_game_icon_aspect);
        }
    } else if(const auto* disc = entry.get_disc(); disc != nullptr) {
        if(const float read = entry.get_disc_read(); read > 0.0f) {
            renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, read));
            draw_icon(renderer, entry.get_icon(), icon_cx, y, art_size, icon_aspect);
            renderer.pop_color();
        }
        draw_disc(renderer, *disc, entry, icon_cx, y, art_size);
    } else {
        draw_icon(renderer, entry.get_icon(), icon_cx, y, art_size, icon_aspect);
    }

    /* The outline goes around the picture, which is drawn just small enough to
     * fit inside it — and it hands the colour over to the card as the row takes
     * focus. */
    if(friend_entry != nullptr) {
        draw_avatar_frame(renderer, icon_cx, y, block,
            friend_entry->get_frame_colour(), 1.0f - t);
    }
    /*
     * The "Me" diamond, in the margin to the *left* of your card — not in the
     * badge slot, which keeps your status disc like any Friend's. Small (a third
     * of the avatar) and a little way out from the picture's left edge, drawn
     * plain white in both focus states because it marks the row rather than
     * reacting to it. See docs/FRIENDS.md §1.4c.
     */
    if(friend_entry != nullptr) {
        if(const auto* marker = friend_entry->get_me_marker();
            marker != nullptr && marker->loaded)
        {
            const float aspect = static_cast<float>(renderer.aspect_ratio);
            const float ms = block*0.29f;                // 10% smaller than before
            const float mcx = icon_cx - block/2.0f - block*0.245f;  // moved another 15% in toward the card
            /*
             * **The extra divide stays here, on purpose** (2026-08-19 —
             * reverted after I "fixed" it).
             *
             * `draw_image` divides its width argument by the aspect ratio itself,
             * so `ms/aspect` divides twice — which is a bug everywhere else and
             * the right answer here. `indi_me.png` is an 88x88 canvas holding a
             * **flattened** diamond, 79 px wide against 52 tall: drawn at an
             * on-screen square it comes out visibly squat. The second divide
             * squeezes it by 1.78 against the ink's own 1.52, landing within a
             * few percent of symmetric — which is what the console shows and what
             * the author had already signed off.
             *
             * The unread envelope below does *not* want this: its art is a real
             * 42x30 envelope that is supposed to look wide.
             */
            renderer.draw_image(*marker, (mcx - ms/2.0f)/aspect, y - ms/2.0f,
                ms/aspect, ms);
        }
    }
    /*
     * **The unread envelope**, in the same left margin as the Me diamond and for
     * the same reason: it marks the row rather than describing the person, so it
     * does not belong in the status slot beside the name. Sony's own shot has it
     * there — `imgs/status001.jpg`, a small envelope with the count under it, out
     * past the left edge of the focused Friend's picture (§7.7i).
     *
     * The count sits *under* the envelope rather than beside it, which is what
     * that shot shows, and the pair is drawn plain white in both focus states.
     */
    if(friend_entry != nullptr && friend_entry->get_unread() > 0) {
        const float aspect = static_cast<float>(renderer.aspect_ratio);
        const float ew = block*0.30f;
        const float eh = ew*(30.0f/42.0f);           // tex_indi_Message is 42x30
        const float ecx = icon_cx - block/2.0f - block*0.245f;
        const float ey = y - eh - block*0.06f;
        if(const auto* env = friend_entry->get_unread_icon(); env != nullptr && env->loaded) {
            /* `draw_image` divides its width argument by the aspect ratio
             * itself, so the *height-fraction* width goes in undivided — passing
             * `ew/aspect` divides twice and draws the envelope as a sliver. */
            renderer.draw_image(*env, (ecx - ew/2.0f)/aspect, ey, ew, eh);
        }
        const float cap = 0.0176f;
        const std::string n = std::to_string(friend_entry->get_unread());
        const float scale = text_scale(cap/cap_height);
        const float tw = renderer.measure_text(n, scale).x;
        renderer.draw_text(n, (ecx)/aspect - tw/2.0f, ey + eh + block*0.04f, scale,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));
    }
    if(friend_entry != nullptr && text > 0.0f) {
        draw_badge(renderer, friend_entry->get_badge(),
            badge_left_x(renderer, *friend_entry, label_x), y);
    }
    if(text <= 0.0f) {
        return;
    }
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, text));
    const struct restore {
        dreamrender::gui_renderer& renderer;
        ~restore() { renderer.pop_color(); }
    } restore{renderer};

    /*
     * A selected tile is wider than the column's label line allows for, so its
     * title moves right to stay clear of it. An unselected one is not, and its
     * title stays on the same line as every other row's.
     */
    if(thumbnail) {
        const float width = picture ? art_size*std::min(art_shape, icon_aspect) : 0.0f;
        label_x = std::max(label_x, (icon_cx + std::max(thumbnail->name_at, width/2.0f + game_label_gap))
            / static_cast<float>(renderer.aspect_ratio));
    } else if(game_row) {
        const float width = art_size*(icon_aspect != ps3_game_icon_aspect ? folder_frame_aspect : icon_aspect);
        const float past = std::max(label_x, (icon_cx + width/2.0f + game_label_gap)
            / static_cast<float>(renderer.aspect_ratio));
        /* A disc is narrower than a tile, and the title makes room as it becomes one. */
        label_x = entry.get_disc() == nullptr ? past : glm::mix(label_x, past, entry.get_disc_read());
    }

    /*
     * Left alone, a column drops the labels of every row but the one under the
     * cursor and keeps their icons — so what is left on screen is where you are,
     * not the whole list. The selected row is unaffected.
     *
     * **The Friends column opts out** (2026-08-15). A Friends list you can
     * only read the moment you touch it is not a Friends list — the whole point
     * is to glance over and see who is on and what they are playing without
     * nudging the stick to wake the names up. So a Friend row holds its text
     * regardless of idle, which is a divergence from the crossbar's other columns
     * and a deliberate one. `row_idle` is 1 throughout for a Friend, so every
     * idle-driven fade below reads it as "active".
     */
    /* And so do the rows of Photo, Music and Video, on the console itself: every one
     * keeps its name and its second line (docs/MEDIA.md). */
    const float row_idle = friend_entry != nullptr || thumbnail ? 1.0f : idle;
    if(t <= 0.0f && row_idle <= 0.0f) {
        return;
    }

    /*
     * The parent row's label dims to 0.41 while its list is open: its ink peaks
     * at 76 on the console's own frame (`31-optionlist-open.png`) against §7.3c's
     * 186 for an undimmed selected label, and the two frames are on one scale —
     * the option text in the same capture peaks at 160-190, which is §7.3c's own
     * 160/183. One caveat: a single frame cannot separate "the list dimmed it"
     * from "a submenu is dimmer throughout", and §7.3c's wording is the only
     * reason for reading it the first way.
     */
    const float label_alpha = glm::mix(1.0f, t > 0.0f ? 0.41f : 0.0f, list)
        * (t > 0.0f ? 1.0f : row_idle);
    /* The list's first row lands on the selected row's own line, so the value
     * would be drawn twice over; it goes with the siblings' text instead. */
    const float value_alpha = (1.0f - list) * (t > 0.0f ? 1.0f : row_idle);

    const float label_y = y - cap_height*row_label_size/2.0f;
    const float scale = text_scale(row_label_size);
    /* Selected and unselected labels are the same size on the console — the
     * selected one is white and glowing, the rest are grey. */
    /* Unselected is white at under half strength, not solid grey, so it takes some
     * of its colour from what is behind it: 115 of 255 over black on every
     * capture, 92 against the selected row's 186 in Settings (§7.3c). A Friend's
     * name stays brighter, being there to be read at a glance. */
    const glm::vec4 tint = friend_entry != nullptr
        ? glm::mix(glm::vec4(0.7f, 0.7f, 0.7f, 1.0f), glm::vec4(1.0f), t)
        : glm::vec4(1.0f, 1.0f, 1.0f, glm::mix(row_label_alpha, 1.0f, t));

    /* A long title ends where the options panel begins, rather than running on
     * underneath its labels. */
    if(list > 0.0f) {
        renderer.set_clip(0.0f, 0.0f, glm::mix(1.0f, option_panel_x, list), 1.0f);
    }
    if(label_alpha > 0.0f) {
        /* White type has to hold up over a title's own backdrop. The console does
         * that with a shadow under the type and, on the selected row, light. */
        draw_text_shadow(renderer, entry.get_name(), label_x, label_y, scale,
            label_alpha*glm::mix(0.7f, 0.35f, t));
        if(t > 0.0f) {
            draw_glowing_text(renderer, entry.get_name(), label_x, label_y, scale, t*label_alpha);
        }
        renderer.draw_text(entry.get_name(), label_x, label_y, scale,
            tint*glm::vec4(1.0f, 1.0f, 1.0f, label_alpha));

        /*
         * Only the selected row shows its subtitle (§3.6, §7.3c); the others
         * show the label alone.
         *
         * A Friend row is the exception, and it is the console's exception, not
         * ours: Sony's Friends-list screenshot has the second line under *every*
         * Online ID, not just the highlighted one. It carries what the row is
         * ordered by — the "Last Sign-In: … Ago" caption — so hiding it on the
         * unselected rows would hide it on exactly the rows whose order it
         * explains. Same line, same measured gap and size; only the condition
         * for drawing it differs.
         */
        const float subtitle_alpha = friend_entry != nullptr || thumbnail ? label_alpha : t*label_alpha;
        if(subtitle_alpha > 0.0f && !entry.get_description().empty()) {
            const float subtitle_y = label_y + row_subtitle_gap;
            draw_text_shadow(renderer, entry.get_description(), label_x, subtitle_y,
                text_scale(row_subtitle_size), subtitle_alpha);
            renderer.draw_text(entry.get_description(), label_x, subtitle_y,
                text_scale(row_subtitle_size), tint*glm::vec4(1.0f, 1.0f, 1.0f, subtitle_alpha));

            /*
             * The format, on its plate at the right of the same line: `PS3` on
             * the console, the launcher here. The plate's place, size and shading
             * are read off `ps3-two-games-flat-4k.png`, where it lies on black.
             * Sony's lettering is a picture and there is none for "Steam".
             */
            if(const auto badge = entry.get_format_badge(); !badge.empty()) {
                const float aspect = static_cast<float>(renderer.aspect_ratio);
                const float bs = text_scale(row_badge_size);
                const float bw = renderer.measure_text(badge, bs).x;
                const float w = std::max(row_badge_width/aspect, bw + 2.0f*row_badge_pad/aspect);
                const float x = row_badge_right - w;
                const float top = label_y + row_badge_top;
                draw_format_plate(renderer, x, top, w, subtitle_alpha);
                const float ty = top + (row_badge_height - cap_height*row_badge_size)/2.0f;
                renderer.draw_text(badge, x + (w - bw)/2.0f + 2.0f/static_cast<float>(renderer.frame_size.width), ty + 2.0f/static_cast<float>(renderer.frame_size.height),
                    bs, glm::vec4(0.0f, 0.0f, 0.0f, 0.6f*subtitle_alpha));
                renderer.draw_text(badge, x + (w - bw)/2.0f, ty, bs,
                    glm::vec4(0.72f, 0.72f, 0.72f, subtitle_alpha));
            }
            /*
             * The controller goes in the badge's own column, one line down —
             * which is where the console has it: on its frames the controller's
             * left edge sits under the status disc's and the game title starts on
             * the same x as the Online ID above it. So the slot is shared by the
             * two lines and neither pushes the other about.
             */
            if(friend_entry != nullptr) {
                draw_badge(renderer, friend_entry->get_activity(),
                    badge_left_x(renderer, *friend_entry, label_x),
                    subtitle_y + cap_height*row_subtitle_size/2.0f);
            }
        }
    }
    if(list > 0.0f) {
        renderer.reset_clip();
    }

    /* Last, so it sits over the card it hangs on. A Friend with no comment gets
     * no balloon at all — an absent value is displayed as absent. */
    if(friend_entry != nullptr && t > 0.0f && label_alpha > 0.0f) {
        draw_comment_balloon(renderer, *friend_entry, label_x, y, block, t*label_alpha);
    }

    if(value_alpha > 0.0f) {
        if(auto value = entry.get_value(); !value.empty()) {
            renderer.draw_text(value, option_column_x, y - cap_height*row_value_size/2.0f,
                text_scale(row_value_size), tint*glm::vec4(1.0f, 1.0f, 1.0f, value_alpha));
        }
    }
}

std::filesystem::path resolve_path(const std::string& path) {
    if(path == "$pictures") return config::CONFIG.picturesPath;
    if(path == "$music")    return config::CONFIG.musicPath;
    if(path == "$videos")   return config::CONFIG.videosPath;

    if(path.starts_with("~/")) {
        if(const char* home = std::getenv("HOME"); home && *home) {
            return std::filesystem::path(home) / path.substr(2);
        }
    }
    return path;
}

}

std::unique_ptr<menu::menu> main_menu::make_column(
    const layout::column_spec& column, dreamrender::resource_loader& loader)
{
    using ::menu::make_simple;
    using ::menu::make_simple_of;

    auto name = column.name.empty() ? default_column_name(column.id) : column.name;
    auto icon = resolve_icon(column);

    if(column.type == "users") {
        return make_simple<menu::users_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "settings") {
        return make_simple<menu::settings_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "files") {
        return make_simple<menu::files_menu>(std::move(name), std::move(icon), loader, xmb,
            resolve_path(column.path), loader);
    }
    if(column.type == "applications") {
        if(column.category.empty()) {
            return make_simple<menu::applications_menu>(std::move(name), std::move(icon), loader, xmb, loader);
        }
        return make_simple<menu::applications_menu>(std::move(name), std::move(icon), loader, xmb, loader,
            ::menu::categoryFilter(column.category));
    }
    if(column.type == "games") {
        auto order = column.category == "alphabetical"
            ? menu::games_menu::sort_order::alphabetical
            : menu::games_menu::sort_order::recent;
        return make_simple<menu::games_menu>(std::move(name), std::move(icon), loader, xmb, loader, order);
    }
    if(column.type == "psn") {
        return make_simple<menu::psn_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "friends") {
        return make_simple<menu::friends_menu>(std::move(name), std::move(icon), loader, xmb, loader);
    }
    if(column.type == "placeholder") {
        /*
         * Network carries the console's own two rows, with the firmware's art
         * (tex_browser, tex_kensaku) and the console's wording. Both hand over
         * to the desktop's default browser; a search is typed on the on-screen
         * keyboard first.
         *
         * No subtitles: the console gives neither row one, and the names say
         * what they do (2026-08-15).
         */
        if(column.id == "network") {
            const auto& assets = config::CONFIG.asset_directory;
            std::array rows{
                make_simple<menu::action_menu_entry>("Internet Browser"_(),
                    assets/"icons/icon_network_browser.png", loader,
                    [this, &loader]{
                        if(app::browser_view::available()) {
                            xmb->emplace_overlay<app::browser_view>(std::string{}, loader);
                            return result::success;
                        }
                        return menu::open_browser("") ? result::success : result::failure;
                    }),
                make_simple<menu::action_menu_entry>("Internet Search"_(),
                    assets/"icons/icon_network_search.png", loader,
                    [this, &loader]{
                        xmb->emplace_overlay<app::osk_overlay>("Internet Search"_(), std::string{},
                            [this, &loader](std::string words) {
                                if(words.empty()) {
                                    return;
                                }
                                const auto url = "https://duckduckgo.com/?q=" + menu::url_encode(words);
                                if(app::browser_view::available()) {
                                    xmb->emplace_overlay<app::browser_view>(url, loader);
                                } else {
                                    menu::open_browser(url);
                                }
                            });
                        return result::success;
                    }),
            };
            return make_simple<menu::simple_menu>(std::move(name), std::move(icon), loader, std::move(rows));
        }
        return make_simple_of<menu::menu>(std::move(name), std::move(icon), loader);
    }

    spdlog::warn("Layout: column \"{}\" has unknown type \"{}\", rendering it as a placeholder",
        column.id, column.type);
    return make_simple_of<menu::menu>(std::move(name), std::move(icon), loader);
}

void main_menu::build_menus(dreamrender::resource_loader& loader) {
    auto spec = layout::load();

    /* Submenu state points into the old `menus`, so it has to go before the
     * vector is replaced. Reloading the layout drops you back to the crossbar. */
    if(current_submenu) {
        current_submenu->on_close();
    }
    finish_leaving();
    submenu_stack.clear();
    current_submenu = nullptr;
    in_submenu = false;
    depth = 0.0f;

    /* Keep the highlighted column across a reload where we can — matching by id
     * rather than index, so inserting a column to the left doesn't move you. */
    std::string previously_selected;
    if(selected >= 0 && static_cast<std::size_t>(selected) < column_ids.size()) {
        previously_selected = column_ids[selected];
    }

    menus.clear();
    column_ids.clear();
    menus.reserve(spec.columns.size());
    column_ids.reserve(spec.columns.size());

    for(const auto& column : spec.columns) {
        menus.push_back(make_column(column, loader));
        column_ids.push_back(column.id);
    }

    selected = 0;
    if(!previously_selected.empty()) {
        auto it = std::ranges::find(column_ids, previously_selected);
        if(it != column_ids.end()) {
            selected = static_cast<int>(std::distance(column_ids.begin(), it));
        }
    }
    last_selected = selected;

    if(menus.empty()) {
        /* layout::load() always yields at least one column, so this means every
         * factory call failed. Better an empty crossbar than a crash. */
        spdlog::error("Layout produced no columns at all");
        return;
    }
    menus[selected]->on_open();
}

void main_menu::preload(vk::Device device, vma::Allocator allocator, dreamrender::resource_loader& loader) {
    this->loader = &loader;
    layout_mtime = layout::layout_mtime();
    build_menus(loader);
}

void main_menu::check_layout_reload() {
    if(!loader) {
        return;
    }

    auto now = std::chrono::steady_clock::now();
    if(now - last_layout_check < layout_check_interval) {
        return;
    }
    last_layout_check = now;

    auto mtime = layout::layout_mtime();
    if(mtime == layout_mtime) {
        return;
    }
    layout_mtime = mtime;

    spdlog::info("Layout file changed, rebuilding the crossbar");
    build_menus(*loader);
}

result main_menu::on_action(action action) {
    switch(action) {
        case action::left:
            return select_relative(direction::left) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::right:
            return select_relative(direction::right) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::up:
            return select_relative(direction::up) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::down:
            return select_relative(direction::down) ? result::success | result::ok_sound : result::unsupported | result::error_rumble;
        case action::ok:
        case action::options:
        case action::extra:
            /*
             * **Entering a submenu confirms audibly.** Leaving one already
             * played `back_sound` while going in played nothing, which is
             * audibly lopsided and not what the console does — opening a folder
             * clicks. Only the submenu path gets it: `ok` also launches games
             * and drives option rows, and those make their own noise or
             * deliberately none.
             */
            if(!activate_current(action)) {
                return result::unsupported | result::error_rumble;
            }
            return entered_submenu ? (result::success | result::ok_sound)
                                   : result::success;
        case action::cancel:
            return back() ? (result::success | result::back_sound) : result::unsupported | result::error_rumble;
        case action::start_button:
            return activate_current(action) ? result::success : result::unsupported;
        /* Ours: L1 and R1 go eight rows at a time, for a folder of three thousand. */
        case action::page_left:
        case action::page_right: {
            if(menus.empty()) {
                return result::unsupported;
            }
            const auto& menu = in_submenu ? *current_submenu : *menus[selected];
            const int last = static_cast<int>(menu.get_submenus_count()) - 1;
            const int from = static_cast<int>(menu.get_selected_submenu());
            const int to = std::clamp(from + (action == action::page_left ? -8 : 8), 0, std::max(0, last));
            if(to == from) {
                return result::unsupported | result::error_rumble;
            }
            in_submenu ? select_submenu_item(to) : select_menu_item(to);
            return result::success | result::ok_sound;
        }
        default:
            return result::unsupported;
    }
    return result::unsupported;
}

bool main_menu::select_relative(direction dir) {
    if(menus.empty()) {
        return false;
    }
    if(!in_submenu) {
        if(dir == direction::left) {
            if(selected > 0) {
                select(selected-1);
                return true;
            }
        } else if(dir == direction::right) {
            if(selected < menus.size()-1) {
                select(selected+1);
                return true;
            }
        } else if(dir == direction::up) {
            auto& menu = menus[selected];
            if(menu->get_selected_submenu() > 0) {
                select_menu_item(menu->get_selected_submenu()-1);
                return true;
            }
        } else if(dir == direction::down) {
            auto& menu = menus[selected];
            if(menu->get_selected_submenu() < menu->get_submenus_count()-1) {
                select_menu_item(menu->get_selected_submenu()+1);
                return true;
            }
        }
    } else {
        auto& menu = current_submenu;
        if(dir == direction::up) {
            if(menu->get_selected_submenu() > 0) {
                select_submenu_item(menu->get_selected_submenu()-1);
                return true;
            }
        } else if(dir == direction::down) {
            if(menu->get_selected_submenu() < menu->get_submenus_count()-1) {
                select_submenu_item(menu->get_selected_submenu()+1);
                return true;
            }
        }
    }
    return false;
}
bool main_menu::activate_current(action action) {
    entered_submenu = false;
    finish_leaving();
    auto& menu = *menus[selected];
    auto res = menu.activate(action);
    if(res == result::submenu) {
        /* Same stale-index hazard as render_crossbar: a menu can shrink under
         * the selection while a rebuild is in flight. */
        menu::menu* target = current_submenu ? current_submenu : &menu;
        if(target->get_selected_submenu() >= target->get_submenus_count()) {
            return false;
        }
        auto& entry = target->get_submenu(target->get_selected_submenu());
        if(auto submenu = dynamic_cast<menu::menu*>(&entry)) {
            /* Open it even when it has no rows. `activate` already returned
             * `result::submenu`, so the entry *is* a container meant to be
             * entered, and an empty one is a real state — an empty Received or
             * Sent box (2026-08-16). The old `count > 0` guard made those
             * boxes impossible to open; render_submenu simply draws a blank list
             * for a count of zero, and Back leaves it. */
            if(current_submenu) {
                submenu_stack.push_back(current_submenu);
                row_positions.push_back(real_submenu_item);
            }

            current_submenu = submenu;
            entered_submenu = true;
            current_submenu->on_open();
            real_submenu_item = -1.0f;   // snap to the new submenu's row
            xmb->note_prompt_reset();

            in_submenu = true;
            arrival = 0.0f;
            arrived_at = std::chrono::system_clock::now();
            return true;
        }
        return false;
    }
    return res == result::success;
}
void main_menu::show_running_game() {
    for(std::size_t i = 0; i < menus.size(); i++) {
        if(auto* games = dynamic_cast<menu::games_menu*>(menus[i].get())) {
            while(back()) {}
            select(static_cast<int>(i));
            games->show_running();
            last_selected_menu_item = 0;
            real_menu_item = -1.0f;
            return;
        }
    }
}

/* Whether `m` is still a row of `parent`. A menu can be rebuilt while one of its
 * rows is fading out, and then there is nothing left to draw. */
static bool is_row_of(const menu::menu& parent, const menu::menu* m) {
    for(unsigned int i = 0; i < parent.get_submenus_count(); i++) {
        if(dynamic_cast<const menu::menu*>(&parent.get_submenu(i)) == m) {
            return true;
        }
    }
    return false;
}

void main_menu::finish_leaving() {
    if(leaving == nullptr) {
        return;
    }
    if(selected >= 0 && selected < static_cast<int>(menus.size()) && is_row_of(*level(levels()), leaving)) {
        leaving->on_close();
    }
    leaving = nullptr;
}

float main_menu::level_shift() const {
    return dynamic_cast<const menu::games_menu*>(menus[selected].get()) != nullptr
        ? submenu_column_shift_game : submenu_column_shift;
}

bool main_menu::back() {
    if(in_submenu) {
        xmb->note_prompt_reset();
        finish_leaving();
        leaving = current_submenu;
        left_at = std::chrono::system_clock::now();
        leaving_row = std::max(real_submenu_item, 0.0f);
        leaving_strength = arrival;
        if(submenu_stack.empty()) {
            current_submenu = nullptr;
            in_submenu = false;
        } else {
            current_submenu = submenu_stack.back();
            submenu_stack.pop_back();
            real_submenu_item = row_positions.empty() ? -1.0f : row_positions.back();
            if(!row_positions.empty()) { row_positions.pop_back(); }
            arrival = 1.0f;             // it never went away, only aside
        }
        return true;
    }
    return false;
}

void main_menu::select(int index) {
    if(index == selected) {
        return;
    }
    if(index < 0 || index >= menus.size()) {
        return;
    }

    /* New row, so the button prompts start their cycle again. */
    finish_leaving();
    xmb->note_prompt_reset();
    last_selected = selected;
    selected = index;
    /* New column: show its selected row at once rather than sliding to it from
     * wherever the last column's cursor sat. */
    real_menu_item = -1.0f;

    menus[last_selected]->on_close();
    menus[selected]->on_open();

    last_selected_menu_item = menus[selected]->get_selected_submenu();
}
void main_menu::select_menu_item(int index) {
    auto& menu = menus[selected];
    if(index == menu->get_selected_submenu()) {
        return;
    }
    if(index < 0 || index >= menu->get_submenus_count()) {
        return;
    }

    /* New row, so the button prompts start their cycle again. */
    xmb->note_prompt_reset();
    last_selected_menu_item = menu->get_selected_submenu();
    last_selected_menu_item_transition = std::chrono::system_clock::now();
    menu->select_submenu(index);
}
void main_menu::select_submenu_item(int index) {
    auto& menu = current_submenu;
    if(index == menu->get_selected_submenu()) {
        return;
    }
    if(index < 0 || index >= menu->get_submenus_count()) {
        return;
    }

    /* New row, so the button prompts start their cycle again. */
    xmb->note_prompt_reset();
    last_selected_submenu_item = menu->get_selected_submenu();
    last_selected_submenu_item_transition = std::chrono::system_clock::now();
    menu->select_submenu(index);
}

void main_menu::render(dreamrender::gui_renderer& renderer) {
    constexpr glm::vec4 active_color(1.0f, 1.0f, 1.0f, 1.0f);
    constexpr glm::vec4 inactive_color(0.25f, 0.25f, 0.25f, 0.25f);

    check_layout_reload();

    if(menus.empty()) {
        return;
    }
    menus[selected]->tick();

    auto now = std::chrono::system_clock::now();
    advance_crossbar(now);

    const bool in_submenu_now = in_submenu || depth > 0.0f;

    /*
     * Blur the background while a submenu is open, and only then (by request,
     * 2026-08-15).
     *
     * The console does this, and an earlier reading here that it does not was
     * wrong: its wave goes from sharp to soft over the same frames the column
     * slides, in both the recording of a folder and one of an option menu
     * (docs/ANIMATIONS.md).
     *
     * The Background Blur setting is ORed in rather than consulted: it turns
     * the blur on everywhere, but turning it *off* only takes away the ambient
     * blur on the crossbar and can never remove the submenu's (by request,
     * 2026-08-15). That is why this is `||` and not a plain assignment.
     *
     */
    blur_wanted = in_submenu || xmb->has_inline_overlay() || config::CONFIG.backgroundBlur;

    /* Under everything else. */
    render_backdrop(renderer, now);

    /* No blanket dim here any more. Opening a submenu does not fade the
     * crossbar uniformly — it removes the other categories and ghosts the
     * parent column's other rows, while the category and row you came through
     * stay bright. render_crossbar applies that per element. */
    render_crossbar(renderer, now);

    std::vector<std::pair<action, std::string>> buttons{};
    buttons.reserve(5);
    menus[selected]->get_button_actions(buttons);
    if(in_submenu_now) {
        render_submenu(renderer, now);
    }
    if(current_submenu) {
        current_submenu->get_button_actions(buttons);
    }
    /* Over a game the console says how to get back to it. */
    if(xmb->get_ingame_mode() && xmb->on_back_out && !in_submenu) {
        buttons.clear();
        if(!xmb->has_inline_overlay()) {
            buttons.emplace_back(action::cancel, "Back to Game Screen"_());
        }
    }
    /*
     * Left edge and row y, docs/research/BRIEF-prompt-row.md / docs/research/PS3-XMB-REFERENCE.md
     * §7.3a: row sits at y ~= 0.833 H. The x margin is not from §7.3a (that
     * measured one bounded dialog box, not a screen-relative margin) -- it's
     * the general PS3 TV-safe-area inset instead (screen -> 90% width,
     * §6.1), the closest sourced number for "how far from the left edge".
     * Flagged as inferred, not measured, in docs/PROGRESS.md. Both constants live in
     * main_menu.cppm, because the option list has to stop short of this row.
     */
    xmb->render_controller_buttons(renderer, buttons);
}

/*
 * The console applies a fixed fraction per 60 Hz frame; expressing that as
 * 1 - exp(-dt/tau) reproduces it exactly at 60 Hz and stays correct at the
 * refresh rates XMB Phoenix actually runs at.
 */
void main_menu::advance_crossbar(time_point now) {
    const float target = static_cast<float>(selected);
    if(!last_frame) {
        last_frame = now;
        real_selection = target;
        return;
    }
    const float dt = std::chrono::duration<float>(now - *last_frame).count();
    last_frame = now;

    /* A stalled frame — a column rebuilding, a surface handover — must not
     * teleport the bar, so the step is capped rather than trusted. */
    real_selection += (target - real_selection) *
        (1.0f - std::exp(-std::min(dt, 0.1f) / scroll_time_constant));

    /* An exponential only approaches its target. Below a hundredth of a column
     * the rest is sub-pixel, so settle exactly instead of creeping forever. */
    if(std::abs(target - real_selection) < 0.01f) {
        real_selection = target;
    }

    /* The vertical scrolls ride the same dt and the same time constant, so the
     * whole shell moves as one. Each chases the currently-selected row of its
     * column; a sentinel snaps the first placement instead of sliding up from
     * row zero. */
    const float step = 1.0f - std::exp(-std::min(dt, 0.1f) / scroll_time_constant);
    const auto settle = [](float& pos, float goal, float by) {
        pos += (goal - pos)*by;
        if(std::abs(goal - pos) < 0.0008f) { pos = goal; }
    };
    settle(depth, static_cast<float>(levels()), step);
    if(in_submenu && now - arrived_at >= arrival_delay) {
        settle(arrival, 1.0f, step);
    }
    settle(list_depth, xmb->has_inline_overlay() ? 1.0f : 0.0f,
        1.0f - std::exp(-std::min(dt, 0.1f) / list_time_constant));
    if(leaving != nullptr && (now - left_at >= leaving_duration || !is_row_of(*level(levels()), leaving))) {
        finish_leaving();
    }
    const auto chase = [step](float& pos, float goal) {
        if(pos < 0.0f) { pos = goal; return; }
        pos += (goal - pos) * step;
        if(std::abs(goal - pos) < 0.01f) { pos = goal; }
    };
    if(selected >= 0 && selected < static_cast<int>(menus.size())) {
        const auto& col = *menus[selected];
        if(col.get_submenus_count() > 0) {
            chase(real_menu_item, static_cast<float>(std::min(
                col.get_selected_submenu(), col.get_submenus_count() - 1)));
        }
    }
    if(current_submenu && current_submenu->get_submenus_count() > 0) {
        chase(real_submenu_item, static_cast<float>(std::min(
            current_submenu->get_selected_submenu(),
            current_submenu->get_submenus_count() - 1)));
    }
}

/*
 * Draw the highlighted row's `PIC1` full-screen, cross-fading from whatever was
 * there before.
 *
 * **Cover, not fit.** The console's own image is exactly 16:9 so it never has to
 * choose, but Steam's stand-in is 1920x620 and must fill the frame — scaled to
 * the screen's height and centre-cropped, which is what Steam itself does with
 * it and why hero art is composed with its subject central
 * (docs/DIGITAL-GAMES.md §5).
 */
main_menu::backdrop* main_menu::load_backdrop(const std::filesystem::path& path, float light) {
    const auto now = std::chrono::steady_clock::now();
    for(auto& b : backdrops) {
        if(b->path == path) {
            b->last_used = now;
            return b.get();
        }
    }
    /* Make room, oldest first, but never with one that is still loading or that
     * the last frame may still be drawing. */
    while(backdrops.size() >= max_backdrops) {
        auto oldest = backdrops.end();
        for(auto it = backdrops.begin(); it != backdrops.end(); ++it) {
            if((*it)->alpha <= 0.0f && (*it)->texture->loaded
                && now - (*it)->last_used > std::chrono::milliseconds(500)
                && (oldest == backdrops.end() || (*it)->last_used < (*oldest)->last_used))
            {
                oldest = it;
            }
        }
        if(oldest == backdrops.end()) {
            return nullptr;
        }
        backdrops.erase(oldest);
    }
    auto b = std::make_unique<backdrop>();
    b->path = path;
    b->light = light < 0.0f ? 0.5f : light;
    b->texture = std::make_unique<dreamrender::texture>(loader->getDevice(), loader->getAllocator());
    b->last_used = now;
    loader->loadTexture(b->texture.get(), path);
    backdrops.push_back(std::move(b));
    return backdrops.back().get();
}

void main_menu::render_backdrop(dreamrender::gui_renderer& renderer, time_point) {
    const auto now = std::chrono::steady_clock::now();
    const float dt = backdrop_frame
        ? std::clamp(std::chrono::duration<float>(now - *backdrop_frame).count(), 0.0f, 0.1f) : 0.0f;
    backdrop_frame = now;

    /* The row under the cursor: of the open folder if there is one, else of the
     * column. Every other kind of row answers with no path. */
    menu::menu* m = in_submenu && current_submenu ? current_submenu
        : menus.empty() ? nullptr : menus[selected].get();
    const int count = m ? static_cast<int>(m->get_submenus_count()) : 0;
    const int at = m ? static_cast<int>(m->get_selected_submenu()) : 0;
    const auto path_at = [&](int i) -> std::filesystem::path {
        return i >= 0 && i < count ? m->get_submenu(static_cast<unsigned int>(i)).get_backdrop()
                                   : std::filesystem::path{};
    };
    if(auto want = path_at(at); want != backdrop_wanted) {
        backdrop_wanted = std::move(want);
        backdrop_wanted_since = now;
    }

    const float waited = std::chrono::duration<float>(now - backdrop_wanted_since).count();
    backdrop* wanted = nullptr;
    if(!backdrop_wanted.empty() && waited >= backdrop_settle_seconds) {
        const auto light = [&](int i) { return m->get_submenu(static_cast<unsigned int>(i)).get_backdrop_light(); };
        wanted = load_backdrop(backdrop_wanted, light(at));
        /* The rows either side, ready for the next press. */
        if(wanted && wanted->texture->loaded) {
            for(const int i : {at + 1, at - 1}) {
                if(const auto next = path_at(i); !next.empty()) {
                    load_backdrop(next, light(i));
                }
            }
        }
    }
    const bool ready = wanted && wanted->texture->loaded;
    if(ready && backdrops.back().get() != wanted) {
        const auto it = std::ranges::find_if(backdrops, [&](const auto& b) { return b.get() == wanted; });
        std::rotate(it, it + 1, backdrops.end());
    }

    const float step = dt/backdrop_fade_seconds;
    const bool covered = ready && wanted->alpha + step >= 1.0f;
    float bright = 0.0f, shown = 0.0f;
    const float screen = static_cast<float>(renderer.aspect_ratio);
    for(auto& b : backdrops) {
        if(b.get() == wanted && ready) {
            b->alpha = std::min(1.0f, b->alpha + step);
        } else if(ready) {
            /* Underneath the one coming in, which covers it: fading this one out
             * as well would let the wave through half way. */
            b->alpha = covered ? 0.0f : b->alpha;
        } else if(backdrop_wanted.empty() || waited > backdrop_linger_seconds) {
            b->alpha = std::max(0.0f, b->alpha - step);
        }
        if(b->alpha <= 0.0f || !b->texture->loaded) {
            continue;
        }
        b->last_used = now;
        const float alpha = smoothstep01(b->alpha);
        const float art = static_cast<float>(b->texture->width)/static_cast<float>(b->texture->height);
        /* Fill the screen and centre whatever hangs over. */
        const float w = std::max(1.0f, art/screen);
        const float h = std::max(1.0f, screen/art);
        renderer.draw_image(*b->texture, (1.0f - w)/2.0f, (1.0f - h)/2.0f,
            w*screen, h, glm::vec4(1.0f, 1.0f, 1.0f, alpha));
        bright = glm::mix(bright, smoothstep01(std::clamp(
            (b->light - backdrop_light_none)/(backdrop_light_full - backdrop_light_none), 0.0f, 1.0f)), alpha);
        shown = glm::mix(shown, 1.0f, alpha);
    }

    /* Darkens bright art from the left, where the type is, to the right, where
     * there is none. One quad with a colour per corner: strips show their edges. */
    /* The options panel puts type on the right as well, over any art. */
    const float panel = xmb->inline_overlay_progress()*shown;
    if(bright > 0.0f || panel > 0.0f) {
        using vertex = dreamrender::simple_renderer::vertex_data;
        const glm::vec4 left(0.0f, 0.0f, 0.0f, backdrop_scrim*bright);
        const glm::vec4 right(0.0f, 0.0f, 0.0f, glm::mix(backdrop_scrim_right*bright, backdrop_scrim_panel, panel));
        const std::array ramp{
            vertex{{0.0f, 0.0f}, left,  {0.0f, 0.0f}},
            vertex{{1.0f, 0.0f}, right, {1.0f, 0.0f}},
            vertex{{0.0f, 1.0f}, left,  {0.0f, 1.0f}},
            vertex{{1.0f, 1.0f}, right, {1.0f, 1.0f}},
        };
        renderer.draw_quad(ramp);
    }
}
/* The small arrow between the row you came through and the rows it holds. Placed
 * and shaped as on the console's folder (360 px of 1920 with the row at 205). */
void main_menu::draw_level_marker(dreamrender::gui_renderer& renderer, float row_x, float alpha) const {
    if(alpha <= 0.004f) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float gap = level_shift() == submenu_column_shift_game ? 0.1435f : 0.108f;
    const float x = row_x + gap, y = row_center_y(0.0f);
    constexpr float half_w = 0.0088f, half_h = 0.0079f;
    using vertex = dreamrender::simple_renderer::vertex_data;
    const glm::vec4 tip{1.0f, 1.0f, 1.0f, 0.95f*alpha}, tail{1.0f, 1.0f, 1.0f, 0.30f*alpha};
    renderer.draw_quad(std::array{
        vertex{{(x - half_w)/aspect, y}, tip, {0.0f, 0.5f}},
        vertex{{(x + half_w)/aspect, y - half_h}, tail, {1.0f, 0.0f}},
        vertex{{(x - half_w)/aspect, y}, tip, {0.0f, 0.5f}},
        vertex{{(x + half_w)/aspect, y + half_h}, tail, {1.0f, 1.0f}},
    });
}

void main_menu::render_crossbar(dreamrender::gui_renderer& renderer, time_point now) {
    /*
     * Opening something leaves two things standing: the category you are in and
     * the row you came through, which slide left together. Every other category
     * and row drops back and fades — categories to nothing, rows to a ghost.
     */
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float open = std::min(depth, 1.0f);
    const float shift = level_shift();
    const float bar_x = column_x - open*shift;
    const float selected_f = static_cast<float>(selected);

    /* Where something that drops back ends up, by the depth and by an open menu. */
    const float back = glm::mix(1.0f, recede_scale, open);
    const float list_back = glm::mix(1.0f, list_recede_scale, list_depth);
    const auto dropped = [&](float x, float y, float slide, float rise) {
        x = (x - open*shift*slide - aspect/2.0f)*back + aspect/2.0f;
        y = (y - open*rise - 0.5f)*back + 0.5f;
        return glm::vec2{(x - column_x)*list_back + column_x,
            (y - row_center_y(0.0f))*list_back + row_center_y(0.0f)};
    };

    for (int i = 0; i < menus.size(); i++) {
        /* The selected category is drawn 1.44x the others. Interpolating on
         * distance from the *rendered* position rather than switching on the
         * index means the size grows with the slide instead of popping when
         * the selection changes. At rest it is exactly the measured pair. */
        const float u = static_cast<float>(i) - real_selection;
        const float t = std::clamp(1.0f - std::abs(u), 0.0f, 1.0f);
        const float size = glm::mix(category_icon_size, category_icon_size_selected, t);
        float cx = bar_x + crossbar_offset(u);
        float cy = crossbar_y - t*category_selected_rise;
        float drawn = size;

        /* Every category but the one we are inside fades out as the submenu
         * opens; that one keeps the brightness it had. */
        float stays = 1.0f;
        if(i != selected) {
            stays = shown_alpha((1.0f - open)*glm::mix(1.0f, list_category_alpha, list_depth));
            const auto at = dropped(column_x + crossbar_offset(u), cy, recede_category_slide, recede_category_rise);
            cx = at.x;
            cy = at.y;
            drawn *= back*list_back;
        }
        if(stays <= 0.002f) {
            continue;
        }

        /* PlayStation Network is full-opacity colour where every other glyph
         * is translucent silver — special-cased in the firmware too (§7.3). */
        const bool psn = i < static_cast<int>(column_ids.size()) && column_ids[i] == "psn";
        auto& menu = menus[i];
        const float alpha = psn ? 1.0f
            : glm::mix(category_icon_alpha, category_icon_alpha_selected, t);
        renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, alpha*stays));
        draw_icon(renderer, menu->get_icon(), cx, cy, drawn, 0.0f, true);
        renderer.pop_color();

        /* The label goes with them: inside a submenu the console shows no
         * category caption at all. */
        const float caption = shown_alpha((1.0f - open)*(1.0f - list_depth));
        if(i == selected && caption > 0.0f) {
            draw_text_shadow(renderer, menu->get_name(), cx/aspect, crossbar_y + category_label_gap,
                text_scale(category_label_size), caption, true);
            renderer.draw_text(menu->get_name(), cx/aspect, crossbar_y + category_label_gap,
                text_scale(category_label_size), glm::vec4(1, 1, 1, caption), true);
        }
    }

    /* The column hangs off the selected category and tracks it through a
     * slide, so it is placed from the same centre rather than from its own. */
    const float row_x = bar_x + crossbar_offset(selected_f - real_selection);
    auto& menu = menus[selected];
    /* Menus rebuild themselves off-thread (the file scanner, the game library),
     * so between a rebuild starting and the selection being reset the stored
     * index can point past the end. Clamp here rather than trusting it: an
     * out-of-range get_submenu() throws, and nothing above catches it. */
    const int submenu_count = static_cast<int>(menu->get_submenus_count());
    int selected_submenu = std::min(static_cast<int>(menu->get_selected_submenu()),
        std::max(0, submenu_count - 1));
    /* The continuous row position advance_crossbar has been chasing toward the
     * selected row — a smooth exponential that winds up under a held key instead
     * of snapping to each index and re-easing (see real_menu_item). Clamped to
     * the current count in case the menu shrank under a rebuild this frame. */
    const float row_pos = std::clamp(real_menu_item, 0.0f,
        static_cast<float>(std::max(0, submenu_count - 1)));

    /* A list opened from this column belongs to its selected row; while it is
     * open that row dims and the rest lose their text. */
    const float list = depth > 0.0f ? 0.0f : xmb->inline_overlay_progress();
    const float idle = xmb->idle_text_alpha();
    /* Two levels in, this column gives its place to the next one's row. */
    const float parked = 1.0f - std::clamp(depth - 1.0f, 0.0f, 1.0f);
    if(parked <= 0.0f) {
        return;
    }
    const float further = (1.0f - parked)*shift;
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, shown_alpha(parked)));
    for(int i = 0; i < submenu_count; i++) {
        const float k = static_cast<float>(i) - row_pos;
        const float y = row_center_y(k);
        if(y < -row_icon_size_selected || y > 1.0f + row_icon_size_selected) {
            continue;
        }

        /* Same interpolation as the crossbar: the selected row's icon is 2.13x
         * its neighbours', and grows into it rather than switching. */
        const float t = std::clamp(1.0f - std::abs(k), 0.0f, 1.0f);
        const auto& entry = menu->get_submenu(i);

        /* A row on its way between the two is placed between the two. */
        const float slot = crossbar_offset(selected_f - real_selection);
        const auto aside = dropped(column_x + slot, y, recede_row_slide, 0.0f);
        const float list_y = y + (k > 0.0f ? 1.0f : -1.0f)*list_neighbour_shift*list_depth*std::min(1.0f, std::abs(k));
        const float cx = glm::mix(open > 0.0f ? aside.x : row_x, row_x, t) - further;
        const float cy = open > 0.0f ? glm::mix(aside.y, y, t) : list_y;
        /* A Friend's row is a card as wide as the list's own band: it stays put. */
        const float forward = dynamic_cast<const menu::friend_row*>(&entry) != nullptr ? 0.0f : t*list_depth*(1.0f - open);
        const float size = glm::mix(row_icon_size*back, row_icon_size_selected, t)*(1.0f + list_row_growth*forward);

        renderer.push_color(glm::mix(
            glm::mix(glm::vec4(1.0f), row_ghost_colour, shown_alpha(open))
                *glm::vec4(1.0f, 1.0f, 1.0f, shown_alpha(glm::mix(1.0f, list_row_alpha, list_depth))),
            glm::vec4(1.0f, 1.0f, 1.0f, shown_alpha(glm::mix(1.0f, opened_row_alpha, open))), t));
        draw_row(renderer, entry, cx, (row_x - further + row_label_x + list_label_shift*forward)/aspect, cy, t, list,
            shown_alpha(1.0f - open), size, idle);
        renderer.pop_color();
    }
    renderer.pop_color();

    draw_level_marker(renderer, bar_x - further, shown_alpha(open*parked));
}

/*
 * The submenu's own column.
 *
 * §7.3c: activating a Settings row slides the parent column left and dims it to
 * a ghost — render_crossbar does that, under the inactive colour render() wraps
 * it in — while the submenu's rows take the centre. They are drawn on the same
 * lines and at the same pitch as the column they replaced, which §7.6 settles:
 * the 0.0743 H measured on the Settings column and the 0.0735 H recorded for
 * submenu rows are one figure measured twice.
 *
 * The parent column's own icons keep drawing behind this, ghosted, because that
 * is what the console leaves on screen. The old two-icon header this replaced
 * was upstream's and matched nothing measured.
 */
void main_menu::render_submenu(dreamrender::gui_renderer& renderer, time_point now) {
    /* Whatever was just left, on its way out where it stood. */
    if(leaving != nullptr) {
        const float gone = std::chrono::duration<float>(now - left_at)/leaving_duration;
        render_level(renderer, *leaving, leaving_row, 0.0f, leaving_strength*(1.0f - std::clamp(gone, 0.0f, 1.0f)),
            is_message_box(leaving), is_message_box(level(levels())));
    }
    /* The levels you came through and the one you are in. */
    for(std::size_t i = 1; i <= levels(); i++) {
        const float gone = std::max(0.0f, depth - static_cast<float>(i));
        if(gone >= 2.0f) {
            continue;
        }
        const bool here = i == levels();
        render_level(renderer, *level(i), here ? real_submenu_item : row_positions[i - 1], gone,
            here ? arrival : 1.0f, is_message_box(level(i)), i > 1 && is_message_box(level(i - 1)));
    }
}

bool main_menu::is_message_box(const menu::menu* m) {
    return dynamic_cast<const menu::message_box_menu*>(m) != nullptr;
}

/*
 * One level's rows. `gone` is how far it has been left behind by a deeper one: at
 * 0 it is the level you are in, at 1 its selected row is parked at the left and
 * the rest are ghosts, and past that it is on its way off.
 */
void main_menu::render_level(dreamrender::gui_renderer& renderer, const menu::menu& submenu,
    float row_at, float gone, float strength, bool message_box, bool in_message_box)
{
    const float parked = 1.0f - std::clamp(gone - 1.0f, 0.0f, 1.0f);
    strength = shown_alpha(strength)*shown_alpha(parked);
    if(strength <= 0.002f) {
        return;
    }
    const float open = std::min(gone, 1.0f);
    const float shift = level_shift();
    const float back = glm::mix(1.0f, recede_scale, open);
    const float aspect = static_cast<float>(renderer.aspect_ratio);

    /*
     * Both x's are measured, and they are not the column's own pair.
     *
     * The submenu's rows take the x the parent column vacated: its selected row
     * icon centres on 0.5227 H on the console's own frame, against column_x's
     * 0.5215 H — the same line to a pixel and a half at 1280.
     *
     * Its label, though, sits at 0.327 W = 0.582 H (§7.3c), which is only
     * 0.059 H right of the icon where the crossbar column's row_label_x is
     * 0.109 H. That is not a contradiction: row_label_x was measured against a
     * *selected* column row, whose icon is drawn 2.3x and needs the clearance.
     */
    const float label_x = setting_label_x;
    const float icon_cx = column_x;

    const int count = static_cast<int>(submenu.get_submenus_count());
    if(count == 0) {
        /*
         * The submenu opened but has no rows (see activate_current — empty boxes
         * are enterable). A message box with nothing in it — an empty Received or
         * Sent, which is what a signed-out account looks like — says so, so it is
         * clearly *open* rather than appearing not to have opened at all (by request,
         * 2026-08-16). Detected by its parent being the Message Box. Any other
         * empty submenu stays blank as before.
         */
        if(in_message_box) {
            renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, strength));
            renderer.draw_text("There are no messages.", 0.5f, 0.5f,
                text_scale(0.0176f/cap_height), glm::vec4(1.0f, 1.0f, 1.0f, 0.62f), true, true);
            renderer.pop_color();
        }
        return;
    }
    /* Continuous position, chased by advance_crossbar the same way the column's
     * is (see real_submenu_item) — smooth under a held key, and identical at any
     * refresh rate. Clamped to the live count against a mid-frame rebuild. */
    const float row_pos = std::clamp(row_at, 0.0f,
        static_cast<float>(std::max(0, count - 1)));

    const float list = xmb->inline_overlay_progress();
    /* The Message Box keeps its rows lit — Received / Sent / Create Message never
     * fade out after a few idle seconds, the way the Friends rows don't (by request,
     * 2026-08-16). Every other submenu still dims on idle. */
    const bool no_idle_fade = message_box;
    const float idle = no_idle_fade ? 1.0f : xmb->idle_text_alpha();
    renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, strength));
    for(int i = 0; i < count; i++) {
        const float k = static_cast<float>(i) - row_pos;
        const float y = row_center_y(k);
        if(y < -row_icon_size_selected || y > 1.0f + row_icon_size_selected) {
            continue;
        }
        const float t = std::clamp(1.0f - std::abs(k), 0.0f, 1.0f);
        /*
         * A submenu does *not* enlarge its selected row's icon the way the
         * column does. On the console's own frame the selected row's wrench and
         * the row below it are drawn the same, and the selected one's ink spans
         * 0.0407 H — far too little for the 0.1764 H quad a selected column row
         * gets, and consistent with the 0.0764 H unselected quad once a glyph's
         * fill fraction is allowed for. The quad itself is inferred from that
         * ink, not template-matched against the source art the way §6.2's
         * figures were, so it is the weaker kind of number.
         */
        /*
         * The Message Box is the one submenu whose rows carry **large** icons —
         * Received / Sent / Create Message are drawn near the size of the Message
         * Box's own card, not the small settings-row size (2026-08-16,
         * Image #31 vs the console's own). The selected row's icon grows a little
         * more, the way the console's focused Received tray does, and the label is
         * pushed right so the bigger icon still clears it.
         */
        float this_icon = row_icon_size;
        float this_label = label_x;
        if(no_idle_fade) {   // == this is the Message Box submenu
            this_icon = glm::mix(0.098f, 0.128f, t);
            this_label = label_x + 0.052f;
        }
        const auto& entry = submenu.get_submenu(i);
        float cx = icon_cx, cy = y;
        if(gone > 0.0f) {
            const float aside_x = (icon_cx - open*shift*recede_row_slide - aspect/2.0f)*back + aspect/2.0f;
            cx = glm::mix(aside_x, icon_cx - open*shift, t) - (1.0f - parked)*shift;
            cy = glm::mix((y - 0.5f)*back + 0.5f, y, t);
            this_label += (cx - icon_cx)/aspect;
            this_icon *= glm::mix(back, 1.0f, t);
        }
        if(entry.get_icon_aspect() > 0.0f || entry.get_thumbnail()) {
            this_icon *= glm::mix(1.0f, row_icon_size_selected/row_icon_size, t)*(1.0f + (1.0f - open)*list_row_growth*list_depth*t);
            this_label += list_label_shift*list_depth*t/aspect;
        }
        renderer.push_color(glm::mix(glm::mix(glm::vec4(1.0f), row_ghost_colour, shown_alpha(open)),
            glm::vec4(1.0f, 1.0f, 1.0f, shown_alpha(glm::mix(1.0f, opened_row_alpha, open))), t));
        draw_row(renderer, entry, cx, this_label, cy, t, list, shown_alpha(1.0f - open), this_icon, idle);
        renderer.pop_color();
    }
    renderer.pop_color();
    draw_level_marker(renderer, icon_cx - open*shift - (1.0f - parked)*shift, shown_alpha(open*parked));
}

}

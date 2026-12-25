/* XMB Phoenix — a Friend's profile screen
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
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module phoenix.app;

import :friend_profile;
import :main_menu;   // text_scale / cap_height, the crossbar's own metrics

import spdlog;
import dreamrender;
import glm;
import phoenix.friends;

namespace app {

namespace {

/*
 * A nine-slice, `cap_px` of source pixels held at their natural size in each
 * corner. Same helper as message_view.cpp's — both live in anonymous namespaces,
 * so this is a copy rather than a share; it is eight lines and moving it into a
 * header would drag the renderer into one.
 */
void nine_slice(dreamrender::gui_renderer& renderer, const dreamrender::texture& tex,
    float x, float y, float w, float h, float cap_px, float src_px,
    glm::vec4 tint = glm::vec4(1.0f), float screen_px = 0.0f)
{
    /*
     * `screen_px` decouples **how much source is a corner** from **how big that
     * corner is drawn**. They are the same thing by default, and must not be when
     * you want a radius the art does not have: `tex_card_bg`'s arc is 7 px of a
     * 60 px plate, so asking for a 24 px cap of *source* draws 7 px of arc and
     * then 17 px of the plate's transparent middle — a hollow ring around the
     * card, which is exactly the odd-shaded rectangle the author saw inside the
     * border. Sampling the 8 px that are actually opaque *into* 24 px scales the
     * arc instead, which is what a bigger radius means.
     */
    if(screen_px <= 0.0f) { screen_px = cap_px; }
    /*
     * **Caps at 1:1, against 1920x1080 — not 1280x720.**
     *
     * This helper came from the keyboard, whose art is authored for a 1280x720
     * frame. The profile's is not: §7.7c measured it drawn at its **native size
     * on a 1080p screen**. Dividing its caps by 1280/720 therefore blew every
     * corner up by 1.5 and stretched it, which is what made them look soft and
     * chewed — By request, 2026-08-20: *"the corners look rough, textures blending"*.
     * A 7 px corner arc drawn across 10.5 px cannot be crisp.
     */
    const float u = cap_px/src_px;
    const float cw = std::min(screen_px/1920.0f, w/2.0f);
    const float chh = std::min(screen_px/1080.0f, h/2.0f);
    /*
     * **Half a texel of inset at every seam.**
     *
     * Sampling right up to the boundary lets bilinear filtering reach across it,
     * so each cell drags a smear of its neighbour in — the frame's light grey
     * bleeding into the dark interior, and the interior's dark bleeding back out
     * around the picture. By request, 2026-08-20: *"the light grey is clipping into
     * the dark grey a shit ton… it's fusing into the profile picture, ruining the
     * edges"*. Pulling every seam in by half a source pixel keeps each cell
     * sampling only its own texels.
     */
    const float ht = 0.5f/src_px;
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

/* A rounded rectangle. The renderer takes a corner radius directly, so this is
 * one draw rather than a pile of quads. */
void rounded_rect(dreamrender::gui_renderer& renderer, float x, float y, float w, float h,
    glm::vec4 colour, float radius)
{
    dreamrender::simple_renderer::params p{};
    p.border_radius = {radius, radius, radius, radius};
    p.aspect_ratio = static_cast<float>(renderer.aspect_ratio) * w / h;
    renderer.draw_rect(glm::vec2(x, y), glm::vec2(w, h), colour, p);
}

/*
 * The screen's own chrome, shared with the message screens: two near-white
 * hairlines at 0.1815 and 0.8139 of the height with the darkened bands between
 * and beyond (§7.3c). Verified on this screen too — Sony's `profile001.jpg` puts
 * its rules at exactly those two fractions, which is how the screenshot was
 * scaled to 1920x1080 in the first place.
 */
constexpr float top_rule = 0.1815f;
constexpr float bottom_rule = 0.8139f;

/*
 * The card, measured off `profile001.jpg` normalised through those two rules:
 * x 558..1362 and y 240..708 of 1920x1080, centred.
 */
constexpr float card_x0 = 0.2908f, card_x1 = 0.7092f;
constexpr float card_y0 = 0.2225f, card_y1 = 0.6558f;
/* Where the light identity plate ends and the dark detail panel begins. */
constexpr float card_split = 0.3941f;

/*
 * The option row. **90x60 at 1:1** — the plate art is 90x60 with no padding
 * inside it, and it measures 15 source pixels wide on a screenshot whose frame
 * is 303.6 wide, which is 90.1 of 1920. So this screen's art is authored for
 * 1080p and drawn at its native size, unlike the keyboard's (§7.5, `osk_scale`
 * = 2/3).
 *
 * Pitch is 110: the three plates in Sony's shot sit 17.5 source pixels apart,
 * 110.7 of 1920, so 90 of plate and 20 of gap. The row is centred on the screen
 * (its measured centre is 0.5007) and sits at y 730.
 */
constexpr float btn_w = 90.0f/1920.0f;
constexpr float btn_h = 60.0f/1080.0f;
constexpr float btn_pitch = 110.0f/1920.0f;
constexpr float btn_y = 730.0f/1080.0f;
/* The caption under the row — only the focused button is named. */
constexpr float caption_y = 0.7612f;

}

friend_profile::friend_profile(info who_, std::shared_ptr<dreamrender::texture> avatar_,
    choose_fn on_choose, refresh_fn refresh)
    : who(std::move(who_)), avatar(std::move(avatar_)),
      choose_callback(std::move(on_choose)), refresh_callback(std::move(refresh))
{
    last_revision = ::friends::current().revision();
    /*
     * Open on Create Message. It is the one thing every state offers, it is what
     * Sony's own screenshot has lit, and starting on it means ✕✕ writes a
     * message from the Friends column — which is the path this screen exists for.
     */
    const auto opts = options();
    const auto it = std::ranges::find(opts, option::create_message);
    cursor = it == opts.end() ? 0 : static_cast<std::size_t>(it - opts.begin());
}

/*
 * Which buttons this Friend's state offers.
 *
 * The order is the manual's, and the manual's order is the screen's: Sony's shot
 * of a plain online Friend shows Create Message, Compare Trophies, Start New
 * Chat left to right, which is entries 4, 5 and 6 of the nine with the rest
 * filtered out.
 *
 * Every condition below is a *documented* one, not a guess:
 *
 *  * **Menu (%1)** is "a list of actions that can be performed in the game that
 *    is being played", so it needs a game.
 *  * **Add a Friend** is "send a request to add someone", so it is for people who
 *    are not Friends yet — the Players Met list, a chat room.
 *  * **Message List** is "a list of messages that you have exchanged", so it
 *    needs messages to have been exchanged. This is why Sony's screenshot has no
 *    envelope: that Friend has no messages.
 *  * **Reply to Request to Add a Friend** opens *the request*, so it needs one.
 *  * **Add to** and **Delete from Block List** are the two halves of one state.
 */
std::vector<friend_profile::option> friend_profile::options() const {
    /*
     * **Three of the nine.** By request, 2026-08-19, cutting the row down by name:
     * Add a Friend, Reply to Request and both block-list entries reach out and
     * change the account this list comes from; Compare Trophies has no trophy
     * store behind it; Start New Chat has no chat behind it.
     *
     * Create Message and Start New Chat are **not** duplicates on the console,
     * which is a fair thing to wonder: Create Message writes an offline message
     * into the other person's Message Box (`friendim_plugin`, `new_message`) the
     * way mail does, while Start New Chat opens a live session
     * (`avc2_text_plugin`, `new_chat`). Two plugins, two different things — and
     * only the first has anything behind it here, so it is the one that stays.
     *
     * The `option` enum still carries all nine because it is the console's
     * documented set (§7.7a). What changed is which ones this hands back. A
     * **deliberate divergence** — do not "restore" the six for fidelity.
     */
    /*
     * **Menu (game title) is dropped too** (2026-08-19). On the console it
     * opens the running game's own in-XMB actions; the thing that would have made
     * it worth keeping here — a Discord "join this Friend's game" — cannot be
     * built: Discord never sends the Rich Presence **join secret** to another
     * user's client, only to the game's own SDK client over local IPC. Our
     * sidecar sees the activity *name* and nothing else. A button that cannot act
     * does not ship.
     */
    std::vector<option> out;
    if(who.received + who.sent > 0) { out.push_back(option::message_list); }
    out.push_back(option::create_message);
    return out;
}

/* The firmware's own wording, `profile_plugin`'s English text tree. */
std::string friend_profile::label_for(option opt) const {
    switch(opt) {
        /* `msg_menu_title` is "Menu (%1)" and the manual glosses %1 as the game
         * title, not the Online ID. */
        case option::game:             return std::format("Menu ({})", who.game_title);
        case option::add_friend:       return "Add a Friend";
        case option::message_list:     return "Message List";
        case option::create_message:   return "Create Message";
        case option::compare_trophies: return "Compare Trophies";
        case option::new_chat:         return "Start New Chat";
        case option::reply_request:    return "Reply to Request to Add a Friend";
        case option::block:            return "Add to Block List";
        case option::unblock:          return "Delete from Block List";
    }
    return {};
}

namespace {

/* The 90x60 icon that captions each option, by its firmware name. */
std::string_view icon_for(friend_profile::option opt) {
    using option = friend_profile::option;
    switch(opt) {
        case option::game:             return "tex_button_game";
        case option::add_friend:       return "tex_button_new_friend";
        case option::message_list:     return "tex_button_message";
        case option::create_message:   return "tex_button_new_message";
        case option::compare_trophies: return "tex_button_trophy";
        case option::new_chat:         return "tex_button_chat";
        case option::reply_request:    return "tex_button_reply";
        case option::block:            return "tex_button_blocklist";
        case option::unblock:          return "tex_button_omit_blocklist";
    }
    return {};
}

}

/*
 * How many pages the strip actually has.
 *
 * **Not always three.** Sony's two images disagree — the full-screen shot has
 * three dots and the callout of this very panel (`imgs/profile002.jpg`) has two
 * — which says the count is *conditional*, not fixed. The reading that fits both
 * is that a page with nothing on it is not offered, so the trophies-by-grade
 * page appears only when the grades are known. With a Discord provider they
 * never are, and the strip is two pages: progress and information.
 */
std::size_t friend_profile::page_count() const {
    /*
     * **One page.** By request, 2026-08-19: *"I'm talking about the first page
     * information. Never the second page."*
     *
     * The card is the trophy-progress page and nothing else — no dots, no L1/R1,
     * nothing to page to. The other two panels are still written and still
     * measured against the object tree (§7.7h), because he means to come back to
     * them; they are simply not offered. To bring them back, return the
     * conditional count this used to:
     *
     *     const bool grades = who.platinum >= 0 || who.gold >= 0
     *         || who.silver >= 0 || who.bronze >= 0;
     *     return grades ? 3 : 2;
     */
    return 1;
}

/* Which panel page `page` shows, once the missing ones are skipped. */
std::size_t friend_profile::page_kind() const {
    if(page_count() == 3) { return page; }
    return page == 0 ? 0 : 2;      // 0 = progress, 2 = information
}

void friend_profile::render(dreamrender::gui_renderer& renderer, shell* xmb) {
    /*
     * Pick up anything that has landed since this opened — the bio and the Steam
     * level are both asked for on the way in and answered a moment later. Gated
     * on the provider's revision, so this is one list read per change and not one
     * per frame.
     */
    if(refresh_callback) {
        if(const auto rev = ::friends::current().revision(); rev != last_revision) {
            last_revision = rev;
            refresh_callback(who);
        }
    }

    const float aspect = renderer.aspect_ratio;
    const float hair = 2.0f/1080.0f;

    /* Chrome. Identical to the message screens' — and this screen has **no
     * title**: the band above the top rule is empty on Sony's shot, where the
     * message screens carry an icon and a word. */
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

    const float card_w = card_x1 - card_x0;

    /*
     * The identity plate. A light, slightly glossy card — the same family as the
     * Friends column's own row card, and for the same reason: `tex_card_color` in
     * this plugin is a *tintable* strip and `page_profile_change_color` is the
     * screen that tints it, so the plate's colour is user state, not a constant.
     * The default is the grey Sony's screenshot shows.
     */
    /*
     * **The card is one rounded container, not a stack of plates.**
     *
     * By request, 2026-08-20: *"ours looks like multiple pieces glued like a top piece
     * and a bottom piece"* — and it was: an identity plate with its own square
     * edges and, under it, a panel with its own. His 826 px capture shows a
     * single rounded rectangle with everything living inside it. Measured on that
     * frame: the card runs x 14..812 and y 22..494, and the top-right corner's
     * arc spans y 22..40 — a **16 px radius** at this scale, which is very nearly
     * 1:1 with ours (798 px of card against our 803).
     *
     * So the colour is laid down once, across the whole card, with rounded
     * corners; the detail panel is then inset *inside* it. Nothing draws its own
     * outer edge any more.
     */
    const float card_h = card_y1 - card_y0;
    /*
     * Drawn as **fill plus the firmware's own rounded plate**: `tex_card_bg` is a
     * 60x60 frame with a 7 px corner arc and nothing outside it, so nine-slicing
     * it over the card gives the corners, and a square fill inset by that radius
     * sits behind without poking through them. (`border_radius` on the renderer's
     * params did not round anything at this size, so this uses the art, which is
     * the console's own answer anyway.)
     */
    /*
     * **The container is a real rounded rectangle, not stretched art.**
     *
     * The previous cut scaled `tex_card_bg`'s 8 px of opaque plate into a 24 px
     * cap — a 3x upscale of a soft arc, which is why the whole outline went
     * washed out and lost its shape (2026-08-20). The renderer rounds
     * corners itself: `simple_params::border_radius` is measured in the rect's
     * own height, with `aspect_ratio` set to the rect's pixel aspect so x and y
     * are comparable — which is why 16/1080 did nothing earlier. It wanted
     * 24/468, not 24/1080.
     *
     * The shader's cutoff is hard, so the same rounded rect is drawn once a pixel
     * larger at low alpha underneath: a one-pixel skirt that softens the arc
     * without blurring the edge. Crisp shape, no jaggies.
     */
    const float card_r = 24.0f/(card_h*1080.0f);      // in the rect's own height
    {
        const float sx = 1.0f/1920.0f;
        const float sy = 1.0f/1080.0f;
        rounded_rect(renderer, card_x0 - sx, card_y0 - sy,
            card_w + 2.0f*sx, card_h + 2.0f*sy,
            glm::vec4(who.card_colour, 0.45f), card_r);
        rounded_rect(renderer, card_x0, card_y0, card_w, card_h,
            glm::vec4(who.card_colour, 0.94f), card_r);
    }

    /*
     * **The colour is the grandfather; everything else is a module on top of it**
     * (2026-08-20). Which means every module has to sit *inside* the
     * container's border, not across it. `tex_card_bg`'s opaque frame is 6 px
     * with a 7 px corner arc, so the caps are drawn at 8 and every module is
     * inset by the same 8 — then the colour reads as one even border all the way
     * round instead of being overlapped along the bottom, which is why the bottom
     * edge looked a different shade from the top.
     */
    constexpr float pad_x = 8.0f/1920.0f;
    constexpr float pad_y = 8.0f/1080.0f;
    /*
     * **No gloss.** `tex_card_highlight` was drawn as a rectangle over the top
     * half of the identity area, and a rectangle of a *slightly different shade*
     * is exactly that: a square outline sitting inside the card, which is what
     * the author kept seeing to the right of his picture. The container is one flat
     * colour; anything that wants to modulate it has to do so without an edge,
     * and this had one.
     */

    /* The avatar, square, filling the plate's left end. */
    /*
     * **Inset from the card, and rounded like it.** On the author's capture the tile
     * runs x 22..178 and y 30..190 against a card at x 14, y 22 — so it sits
     * **8 px inside** the card on both axes and is about 157 square, where this
     * had it 4 px in at 172. Being flush was why the card's rounded corner never
     * showed: the tile's square one was sitting on top of it.
     */
    const float av = 158.0f/1080.0f;
    const float av_x = card_x0 + pad_x;
    const float av_y = card_y0 + pad_y;
    /* The picture sits on a **near-black tile**, not on the coloured plate —
     * plainly visible in the capture, where the colour stops at the avatar's
     * edge — and the tile is rounded, so it uses the same plate art the card
     * does. */
    if(const auto* plate = xmb->prof_texture("tex_card_bg")) {
        nine_slice(renderer, *plate, av_x, av_y, av/aspect, av, 10.0f, 60.0f,
            glm::vec4(0.06f, 0.06f, 0.08f, 1.0f));
    }
    /* The dark fill runs the **whole** tile, not an inset copy of it: inset by
     * the same four pixels as the picture it was completely covered, and the ring
     * you were left with was the plate art's own light frame rather than the dark
     * border the console has. */
    renderer.draw_rect(glm::vec2(av_x, av_y), glm::vec2(av/aspect, av),
        glm::vec4(0.06f, 0.06f, 0.08f, 1.0f));
    /* The picture sits **inside** the tile, four pixels in, so the dark plate
     * reads as a thin frame around it the way the console's does — drawn flush
     * it covered the tile entirely and there was no frame at all. */
    const float pic = av - 8.0f/1080.0f;
    const float pic_x = av_x + 4.0f/1920.0f;
    const float pic_y = av_y + 4.0f/1080.0f;
    if(avatar && avatar->loaded) {
        renderer.draw_image(*avatar, pic_x, pic_y, pic, pic);
    } else if(const auto* def = xmb->prof_texture("tex_Avatar_Default")) {
        renderer.draw_image(*def, pic_x, pic_y, pic, pic);
    }

    const float text_x = av_x + av/aspect + 12.0f/1920.0f;

    /*
     * The **comment balloon** — `tex_card_balloon`, white, along the top of the
     * plate beside the avatar. The Friend writes it; an empty one is not drawn.
     */
    if(!who.comment.empty()) {
        /*
         * **The balloon is three-sliced, not nine-sliced.** `tex_card_balloon` is
         * 120x66 with the body in cols 1..113 of rows 1..46, the **tail hanging
         * below it** and a soft shadow past the right and bottom edges. A nine
         * slice of that is wrong twice over: the helper's vertical caps are in
         * screen units against a source whose height is not its width, so the
         * middle band collapsed and the v coordinates ran past 1.0 — which is why
         * only the top half of the plate drew and the text hung off the bottom of
         * it (2026-08-19) — and stretching the bottom row would smear the
         * tail across the whole width anyway.
         *
         * So it is drawn the way the Friends column draws the very same art
         * (`draw_comment_balloon` in main_menu.cpp): a left cap that keeps the
         * tail, one art column stretched across the middle, a right cap, each
         * clipped to its own band. The constants are that art's, shared.
         */
        const float body_left = text_x;
        const float body_w = (card_x1 - 6.0f/1920.0f) - body_left;   // screen fraction
        const float body_h = 53.0f/1080.0f;
        const float body_top = card_y0 + 12.0f/1080.0f;

        const float s = body_h/balloon_body_h;       // one art pixel, height units
        const float su = s/aspect;                   // and across the screen
        const float art_w = balloon_art_w*s;
        const float art_h = balloon_art_h*s;
        const float left_x = body_left - balloon_body_x*su;
        const float art_y = body_top - balloon_body_y*s;
        const float right_x = body_left + body_w - (balloon_body_x + balloon_body_w)*su;
        const float mid_from = left_x + balloon_cap*su;
        const float mid_to = right_x + (balloon_art_w - balloon_cap)*su;

        if(const auto* art = xmb->prof_texture("tex_card_balloon")) {
            renderer.set_clip(left_x, art_y, balloon_cap*su, art_h);
            renderer.draw_image(*art, left_x, art_y, art_w, art_h);
            if(mid_to > mid_from) {
                /* One column stretched across the band, a pixel past each cap so
                 * the three scissors cannot leave a hairline between them. */
                const float px = 1.0f/static_cast<float>(renderer.frame_size.width);
                const float from = mid_from - px;
                const float span = (mid_to + px) - from;
                const float wide = balloon_art_w*span;
                renderer.set_clip(from, art_y, span, art_h);
                renderer.draw_image(*art, from - wide*balloon_middle_col/balloon_art_w,
                    art_y, wide*aspect, art_h);
            }
            renderer.set_clip(mid_to, art_y, (balloon_art_w - balloon_cap)*su, art_h);
            renderer.draw_image(*art, right_x, art_y, art_w, art_h);
        } else {
            renderer.draw_rect(glm::vec2(body_left, body_top),
                glm::vec2(body_w, body_h), glm::vec4(1.0f));
        }

        /*
         * The comment, clipped to the body and **scrolling when it does not
         * fit** — the same slow ping-pong the column's balloon uses, because it
         * is the same string in the same plate and reading it should feel the
         * same in both places.
         */
        constexpr float ink_cap = 0.0176f;
        const float scale = text_scale(ink_cap/cap_height);
        const float inset = 10.0f/1920.0f;
        const float avail = body_w - 2.0f*inset;
        const float text_w = renderer.measure_text(who.comment, scale).x;
        const float text_y = body_top + body_h/2.0f - ink_cap/2.0f;
        const glm::vec4 ink(glm::vec3(0.164f), 1.0f);
        renderer.set_clip(body_left, body_top, body_w, body_h);
        float dx = 0.0f;
        if(text_w > avail) {
            const float overflow = text_w - avail;
            constexpr float dwell = 2.0f;
            constexpr float speed = 0.05f;      // of the screen's width per second
            const float travel = overflow/speed;
            const float cycle = 2.0f*(dwell + travel);
            const float t = std::fmod(static_cast<float>(std::chrono::duration<double>(
                std::chrono::steady_clock::now() - start_time).count()), cycle);
            const float leg = dwell + travel;
            const float phase = t < leg ? t : cycle - t;
            const float u = std::clamp((phase - dwell)/travel, 0.0f, 1.0f);
            dx = -overflow*(u*u*(3.0f - 2.0f*u));      // smoothstep, as the column does
        }
        renderer.draw_text(who.comment, body_left + inset + dx, text_y, scale, ink);
        renderer.reset_clip();
    }

    /*
     * Online ID and Online Name, one under the other, each with its own icon:
     * the status disc beside the ID and the controller beside the name — the
     * same two `tex_indi_*` families the column's rows wear.
     */
    const float id_cap = 0.0176f;
    const float id_scale = text_scale(id_cap/cap_height);
    const float id_y = 0.3116f;
    const float name_y = 0.3502f;
    const auto badge_name = [&]() -> std::string_view {
        switch(who.status) {
            case ::friends::friend_status::online:        return "tex_indi_Sign_in";
            case ::friends::friend_status::in_game:       return "tex_indi_Sign_in";
            case ::friends::friend_status::not_available: return "tex_indi_AFK";
            /* Ours. Generated onto the console's own disc by
             * tools/ps3-assets/make-dnd-badge.py, alongside the column's badge,
             * so the card and the row agree. Absent art draws no disc, as with
             * every other one here. */
            case ::friends::friend_status::do_not_disturb: return "tex_indi_DND";
            case ::friends::friend_status::offline:       return "tex_indi_Sign_out";
        }
        return "tex_indi_None";
    }();
    float tx = text_x;
    if(const auto* badge = xmb->prof_texture(badge_name)) {
        const float bh = 28.0f/1080.0f;
        renderer.draw_image(*badge, tx, id_y + id_cap/2.0f - bh/2.0f, bh, bh);
        tx += bh/aspect + 6.0f/1920.0f;
    }
    renderer.draw_text(who.online_id, tx, id_y, id_scale, glm::vec4(1.0f));
    /*
     * **One name, not two.** This drew the Online ID and then the Online Name
     * underneath, and with a Discord account those are the same string — so every
     * card showed the name twice (2026-08-19). The console's capture shows
     * a single line with the status disc beside it.
     *
     * The second line exists only when there is something else to say: the game
     * they are in, beside the grey controller, which is the console's own
     * `msg_game_title` slot.
     */
    if(!who.game_title.empty()) {
        tx = text_x;
        if(const auto* game = xmb->prof_texture("tex_indi_Game")) {
            const float gh = 24.0f/1080.0f;
            renderer.draw_image_uv(*game, tx, name_y + id_cap/2.0f - gh/2.0f,
                38.0f/1920.0f, gh, glm::vec4(0.0f, 0.0f, 1.0f, 1.0f),
                glm::vec4(1.0f, 1.0f, 1.0f, 0.85f));
            tx += 38.0f/1920.0f + 6.0f/1920.0f;
        }
        renderer.draw_text(who.game_title, tx, name_y, id_scale,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.85f));
    }

    /*
     * The detail panel — `tex_menu_bg`, the plugin's own dark plate. Its first
     * page carries the recently-played games and the trophy summary; L1/R1 page
     * between them, which is what `tex_l1` / `tex_r1` and the `tex_page_on` /
     * `tex_page_off` dots are for.
     *
     * **Only the summary strip is drawn here.** The game strip needs each title's
     * icon, and XMB Phoenix has no source for another player's recently-played list;
     * drawing four empty wells is honest where drawing invented art would not be.
     */
    /*
     * **One container, plain modules inside it, one padding everywhere.**
     *
     * By request, 2026-08-20, and he was right to be blunt about it: *"treat the
     * profile user colour as the grandfather and everything inside as modules…
     * this should be simple square boxes over each other."* What was here did not
     * do that. Every module carried its own hand-tuned left and right edge —
     * the panel at 0.006 and 0.994 of the card, the well at 0.020 and 0.978, the
     * header strip at 0.011 and **1.000**, which is the container's outer edge —
     * so the strip ran out over the border and broke it, the bottom border was
     * covered entirely, and the light grey read like paint smeared across the
     * dark boxes.
     *
     * So the geometry is now derived, not tuned. **Two numbers**: the padding
     * between the container and its modules, and the padding between the panel
     * and the modules inside it. Every module takes its left and right from the
     * same pair of variables, so they cannot drift apart again, and nothing can
     * reach the container's border.
     *
     * Square corners, deliberately — rounded modules inside a rounded container
     * is the thing that made this look smeared in the first place.
     */
    constexpr float cap = 0.0176f;                  // the card's one type size
    const float cap_scale = text_scale(cap/cap_height);
    const float mx0 = card_x0 + pad_x;              // module left, all of them
    const float mx1 = card_x1 - pad_x;              // module right, all of them
    const float panel_top = card_split;
    const float panel_bot = card_y1 - pad_y;        // the bottom border, kept clear

    /* The panel: one flat dark rectangle, edge to edge between the paddings. */
    renderer.draw_rect(glm::vec2(mx0, panel_top), glm::vec2(mx1 - mx0, panel_bot - panel_top),
        glm::vec4(0.105f, 0.105f, 0.115f, 1.0f));

    /* Inside it, a second padding, and every module shares these two edges. */
    constexpr float ipx = 7.0f/1920.0f;
    constexpr float ipy = 7.0f/1080.0f;
    const float ix0 = mx0 + ipx;
    const float ix1 = mx1 - ipx;
    const float iw_all = ix1 - ix0;

    const std::size_t kind = page_kind();
    if(kind == 0) {
        /*
         * Three stacked modules, in order, each the same width:
         *   the badge well, a gap, the Level/Badges strip, then the body.
         * Heights are proportions of the space between the paddings, so the
         * stack always ends exactly on the bottom padding.
         */
        const float top = panel_top + ipy;
        const float bot = panel_bot - ipy;
        const float H = bot - top;
        const float well_h = H*0.44f;
        const float gap = 6.0f/1080.0f;
        const float head_h = H*0.13f;
        const float well_y = top;
        const float head_y = well_y + well_h + gap;
        const float body_y = head_y + head_h;

        /* The badge well. */
        renderer.draw_rect(glm::vec2(ix0, well_y), glm::vec2(iw_all, well_h),
            glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));

        /*
         * Eight slots across the well, evenly, with the same gap at both ends —
         * and the strip **slides** between them rather than jumping. `strip_shown`
         * eases toward `strip_offset` a little each frame, so a press of R1 or a
         * flick of the stick reads as movement instead of a cut. A ninth slot is
         * drawn off each end while it is moving, which is what makes the icons
         * appear to come in from the side.
         */
        {
            constexpr std::size_t slots = 8;
            const float slot_gap = 8.0f/1920.0f;
            const float inner = iw_all - 2.0f*slot_gap;
            const float pitch = inner/static_cast<float>(slots);
            const float sw = pitch - slot_gap;
            const float sh = well_h - 2.0f*(8.0f/1080.0f) - 10.0f/1080.0f;
            const float sy = well_y + 8.0f/1080.0f;

            /*
             * Where the strip actually is. Two ways in, and they behave the way
             * their input should:
             *
             *  * **the stick glides** — its deflection is a speed, integrated
             *    here, so a held thumb scrolls continuously and faster the
             *    further it is pushed;
             *  * **L1/R1 step**, and the position eases toward the step.
             */
            {
                const double now = std::chrono::duration<double>(
                    std::chrono::steady_clock::now() - start_time).count();
                const float dt = std::clamp(static_cast<float>(now - strip_last), 0.0f, 0.1f);
                strip_last = static_cast<float>(now);
                const float last_slot = who.recent.size() > slots
                    ? static_cast<float>(who.recent.size() - slots) : 0.0f;
                if(strip_stick != 0.0f && last_slot > 0.0f) {
                    /*
                     * **Twelve slots a second at full push**, on a squared
                     * response: `x*|x|` keeps a gentle nudge fine-grained while a
                     * full push covers a long strip quickly. Linear at this speed
                     * makes the first millimetre of travel too fast to aim with.
                     */
                    constexpr float slots_per_second = 12.0f;
                    const float rate = strip_stick*std::abs(strip_stick);
                    strip_shown = std::clamp(
                        strip_shown + rate*slots_per_second*dt, 0.0f, last_slot);
                    strip_offset = static_cast<std::size_t>(std::lround(strip_shown));
                } else {
                    const float target = static_cast<float>(strip_offset);
                    strip_shown += (target - strip_shown)*std::min(1.0f, dt*12.0f);
                    if(std::abs(target - strip_shown) < 0.001f) { strip_shown = target; }
                }
            }

            renderer.set_clip(ix0, well_y, iw_all, well_h);
            const int first = static_cast<int>(std::floor(strip_shown)) - 1;
            for(int i = first; i < first + static_cast<int>(slots) + 2; i++) {
                if(i < 0) { continue; }
                const float sx = ix0 + slot_gap
                    + (static_cast<float>(i) - strip_shown)*pitch;
                if(sx + sw < ix0 || sx > ix1) { continue; }
                renderer.draw_rect(glm::vec2(sx, sy), glm::vec2(sw, sh),
                    glm::vec4(0.0f, 0.0f, 0.0f, 0.35f));
                const auto k = static_cast<std::size_t>(i);
                if(k < who.recent.size() && who.recent[k] && who.recent[k]->loaded) {
                    renderer.draw_image_uv(*who.recent[k], sx, sy, sw, sh,
                        glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4(1.0f));
                }
            }
            renderer.reset_clip();

            /*
             * A **thin scroll bar** under the icons, only when there is more than
             * fits. Track the width of the well, thumb proportional to how much of
             * the set is on screen and positioned by how far along it is —
             * unobtrusive, and it answers "is there more?" without a label.
             */
            if(who.recent.size() > slots) {
                const float total = static_cast<float>(who.recent.size());
                const float bar_h = 4.0f/1080.0f;
                const float bar_y = well_y + well_h - 7.0f/1080.0f;
                const float bx = ix0 + slot_gap;
                const float bw = iw_all - 2.0f*slot_gap;
                const float frac = static_cast<float>(slots)/total;
                const float last = total - static_cast<float>(slots);
                const float t = last > 0.0f ? strip_shown/last : 0.0f;
                renderer.draw_rect(glm::vec2(bx, bar_y), glm::vec2(bw, bar_h),
                    glm::vec4(1.0f, 1.0f, 1.0f, 0.10f));
                renderer.draw_rect(glm::vec2(bx + (bw - bw*frac)*t, bar_y),
                    glm::vec2(bw*frac, bar_h), glm::vec4(1.0f, 1.0f, 1.0f, 0.45f));
            }
        }

        /* The Level / Badges strip — **the same width as everything else**. */
        if(const auto* strip = xmb->prof_texture("tex_card_title")) {
            renderer.draw_image_uv(*strip, ix0, head_y, iw_all, head_h,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4(1.0f));
        } else {
            renderer.draw_rect(glm::vec2(ix0, head_y), glm::vec2(iw_all, head_h),
                glm::vec4(0.55f, 0.55f, 0.57f, 1.0f));
        }
        const float label_y = head_y + head_h/2.0f - cap/2.0f;
        renderer.draw_text("Level", ix0 + 10.0f/1920.0f, label_y, cap_scale,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));
        renderer.draw_text("Badges", ix0 + iw_all*0.50f, label_y, cap_scale,
            glm::vec4(1.0f, 1.0f, 1.0f, 0.95f));

        /* The body, filling to the bottom padding. */
        renderer.draw_rect(glm::vec2(ix0, body_y), glm::vec2(iw_all, bot - body_y),
            glm::vec4(0.0f, 0.0f, 0.0f, 0.55f));

        /* Star, level, badge count. */
        const float star = 48.0f/1080.0f;
        const float vy = body_y + 12.0f/1080.0f;
        float vx = ix0 + 10.0f/1920.0f;
        if(const auto* lv = xmb->prof_texture("tex_level")) {
            renderer.draw_image(*lv, vx, vy, star, star);
            vx += star/aspect + 10.0f/1920.0f;
        }
        const float big = 0.0333f;
        renderer.draw_text(std::format("{}", who.level), vx,
            vy + star/2.0f - big/2.0f, text_scale(big/cap_height), glm::vec4(1.0f));
        if(who.trophies >= 0) {
            renderer.draw_text(std::format("{}", who.trophies), ix0 + iw_all*0.50f,
                vy + star/2.0f - big/2.0f, text_scale(big/cap_height), glm::vec4(1.0f));
        }

        /* The bar, in the left half of the body, clear of the bottom padding. */
        const float bar_x0 = ix0 + 10.0f/1920.0f;
        const float bar_x1 = ix0 + iw_all*0.44f;
        const float pbh = 10.0f/1080.0f;
        const float pby = bot - 12.0f/1080.0f - pbh;
        {
            const std::string pct = std::format("{}%", who.level_progress);
            const float pw = renderer.measure_text(pct, cap_scale).x;
            renderer.draw_text(pct, bar_x1 - pw, pby - cap - 6.0f/1080.0f, cap_scale,
                glm::vec4(1.0f, 1.0f, 1.0f, 0.90f));
        }
        renderer.draw_rect(glm::vec2(bar_x0, pby), glm::vec2(bar_x1 - bar_x0, pbh),
            glm::vec4(0.165f, 0.125f, 0.400f, 1.0f));
        renderer.draw_rect(glm::vec2(bar_x0, pby),
            glm::vec2((bar_x1 - bar_x0)*static_cast<float>(who.level_progress)/100.0f, pbh),
            glm::vec4(0.470f, 0.110f, 0.200f, 1.0f));
    }

    /*
     * **The option row.** Plates first, then icons on top of them, then the
     * focused one's caption underneath. `tex_card_button_f` is the lit plate and
     * `tex_card_button` the resting one; both are 90x60 with no padding, so they
     * and the icon share one rect.
     */
    const auto opts = options();
    const float row_w = static_cast<float>(opts.size() - 1)*btn_pitch + btn_w;
    const float row_x = 0.5f - row_w/2.0f;
    for(std::size_t i = 0; i < opts.size(); i++) {
        const float x = row_x + static_cast<float>(i)*btn_pitch;
        const bool lit = i == cursor;
        const auto* plate = xmb->prof_texture(lit ? "tex_card_button_f" : "tex_card_button");
        if(plate != nullptr) {
            renderer.draw_image_uv(*plate, x, btn_y, btn_w, btn_h,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4(1.0f));
        } else {
            renderer.draw_rect(glm::vec2(x, btn_y), glm::vec2(btn_w, btn_h),
                lit ? glm::vec4(0.85f, 0.85f, 0.88f, 0.95f)
                    : glm::vec4(0.30f, 0.30f, 0.34f, 0.85f));
        }
        if(const auto* icon = xmb->prof_texture(icon_for(opts[i]))) {
            renderer.draw_image_uv(*icon, x, btn_y, btn_w, btn_h,
                glm::vec4(0.0f, 0.0f, 1.0f, 1.0f), glm::vec4(1.0f));
        }
    }
    if(!opts.empty()) {
        const std::string caption = label_for(opts[cursor]);
        const float cap = 0.0176f;
        const float scale = text_scale(cap/cap_height);
        const float w = renderer.measure_text(caption, scale).x;
        renderer.draw_text(caption, 0.5f - w/2.0f, caption_y, scale, glm::vec4(1.0f));
    }

    /*
     * Prompts, in the message screens' measured places (§7.6k): ✕ ink at x 730
     * with its label at 765, ○ ink at 1158 with its label at 1194, cap top 897.
     * ✕ reads **Enter** here for the same reason it does on the Send button —
     * it is a button that is being pressed, not a field being edited.
     */
    {
        constexpr float prompt_cap = 0.0167f;
        const float scale = text_scale(prompt_cap/cap_height);
        constexpr float prompt_y = 0.8306f;
        constexpr float glyph_h = 0.0251f;
        constexpr float glyph_y = 0.8269f;
        constexpr std::array<float, 2> glyph_x{0.3758f, 0.5994f};
        constexpr std::array<float, 2> label_x{0.3972f, 0.6206f};
        constexpr std::array<std::string_view, 2> labels{"Enter", "Back"};
        constexpr std::array<::action, 2> acts{::action::ok, ::action::cancel};
        for(std::size_t i = 0; i < 2; i++) {
            xmb->draw_button_glyph(renderer, acts[i], glyph_x[i], glyph_y, glyph_h, false);
            renderer.draw_text(labels[i], label_x[i], prompt_y, scale);
        }
    }
}

/*
 * Left and right walk the row; they do **not** wrap — it is a short row of
 * buttons, not a carousel, and the console's own cursor stops at the ends.
 *
 * **Silent.** The message card next door makes no sound as the cursor moves over
 * it (§7.6k, from the author on the console) and this row is the same family of
 * screen. No hardware capture of *this* screen's audio exists yet, so the
 * quieter of the two readings is the one taken; it is flagged in §7.7 as open.
 */
/*
 * **The right stick scrolls the badge strip.** Eight slots against a library of
 * however many completed badges, so the rest have to be reachable — and the
 * right stick is free here where the left one and the d-pad drive the option
 * row. Latched at 0.6 with a 0.3 release, so one flick is one step rather than a
 * stream (2026-08-20).
 */
result friend_profile::on_joystick(unsigned int index, float x, float /*y*/) {
    /*
     * **The stick is a speed, not a button.**
     *
     * It used to step-and-wait: trigger, then a 250 ms pause before the next
     * step, which is how a *button* repeats and feels wrong under a thumb —
     * By request, 2026-08-20: *"it feels like a button with pauses… for stick it
     * should be a smooth full hold just scroll."* So all this does is record the
     * deflection; `render` integrates it into the strip's position every frame,
     * so holding it glides and letting go stops. L1/R1 keep stepping, because a
     * button should.
     */
    if(index != 1) { return result::unsupported; }
    constexpr float dead = 0.20f;
    strip_stick = std::abs(x) < dead ? 0.0f : x;
    return strip_stick != 0.0f ? result::success : result::unsupported;
}

result friend_profile::on_action(action action) {
    const auto opts = options();
    switch(action) {
        case action::left:
            if(cursor == 0) { return result::unsupported | result::error_rumble; }
            cursor--;
            return result::success;

        case action::right:
            if(cursor + 1 >= opts.size()) { return result::unsupported | result::error_rumble; }
            cursor++;
            return result::success;

        case action::ok:
            if(opts.empty()) { return result::unsupported | result::error_rumble; }
            if(choose_callback) { choose_callback(opts[cursor], who); }
            return result::success | result::confirm_sound;

        /*
         * **L1 / R1 page the detail strip**, independently of the option row's
         * left/right — which is exactly why they are their own actions. Clamped
         * at both ends; nothing shows the console wrapping.
         */
        /*
         * **L1 and R1 scroll the badge strip.**
         *
         * They were the page keys, and with the card down to a single page they
         * had nothing to do — while the one thing that genuinely needs a
         * left/right control, the strip, was reachable only by the right stick,
         * which is not working on the author's pad however much the harness says it
         * should (2026-08-20). So the shoulder buttons drive it too. The stick
         * still does; this is a second way in, not a replacement.
         */
        case action::page_left:
            if(page_count() > 1 && page > 0) { page--; return result::success; }
            if(strip_offset == 0) { return result::unsupported | result::error_rumble; }
            strip_offset--;
            return result::success | result::ok_sound;

        case action::page_right: {
            if(page_count() > 1 && page + 1 < page_count()) { page++; return result::success; }
            const std::size_t last = who.recent.size() > 8 ? who.recent.size() - 8 : 0;
            if(strip_offset >= last) { return result::unsupported | result::error_rumble; }
            strip_offset++;
            return result::success | result::ok_sound;
        }

        case action::cancel:
            return result::success | result::close | result::cancel_sound;

        default:
            return result::unsupported;
    }
}

}

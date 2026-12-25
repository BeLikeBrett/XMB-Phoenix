/* OpenXMB — the Comment screen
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
#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>

module openxmb.app;

import :comment_view;
import :main_menu;   // text_scale / cap_height, the crossbar's own metrics
import dreamrender;
import glm;

namespace app {

namespace {

/* The chrome every one of these screens shares (§7.3c). */
constexpr float top_rule = 0.1815f;
constexpr float bottom_rule = 0.8139f;

/*
 * Off Brett's photograph, carried through those two hairlines. The photo's frame
 * works out at 989.5 x 556.6 of its own pixels, so one photo pixel is about 1.94
 * of 1920 — these are good to a few percent, not to the pixel, and the comment on
 * the class says so.
 */
/*
 * **Centred on 0.5, not on the photograph.** The measured x range was
 * 0.3507..0.6640, which centres on 0.50735 — 19 px right of the middle at
 * 2560 wide, while the title and the OK plate centre themselves exactly. That
 * is perspective in a photograph of a television, not a console that puts its
 * field off to one side, and it is what read as *"make the comment text look
 * more centered"* (Brett, 2026-08-20): the title was fine, the box under it was
 * not. The measured **width** is kept; only the centre is corrected.
 */
constexpr float field_w = 0.6640f - 0.3507f;
constexpr float field_x0 = 0.5f - field_w/2.0f;
constexpr float field_x1 = 0.5f + field_w/2.0f;
constexpr float field_y = 0.4492f;
constexpr float field_h = 0.0377f;

/*
 * The heading sits **centred in the space it has**: half way between the top
 * rule and the field, rather than the 0.2964 the photo gave, which rode 0.0205
 * closer to the rule than to the field and looked top-heavy (*"lower the text a
 * bit"*). Derived, not typed, so it follows the field if the field moves.
 */
constexpr float title_cap = 0.0176f;        // the type size, from §7.6k
constexpr float top_rule_v = 0.1815f;
constexpr float title_y = (top_rule_v + field_y)/2.0f - title_cap/2.0f;

/*
 * The field's corner radius, in the rect's own height — the shader wants it that
 * way (§7.7ag). 12 px of the 41 the field is tall at 1080: enough to read as a
 * rounded plate rather than a rectangle, well short of a pill.
 */
constexpr float field_r = 12.0f/41.0f;
/* The button is the message screens' plate at the height that *was* measured
 * 1:1 there (49 of 1080), just short: "OK" is a short word. */
constexpr float btn_w = 54.0f/1920.0f;
constexpr float btn_h = 49.0f/1080.0f;
constexpr float btn_y = 0.5192f;

/*
 * A rounded rectangle drawn by the shader rather than by art, exactly as the
 * profile card does it (§7.7ag): `border_radius` is measured in the rect's own
 * height, and `aspect_ratio` has to be the *rect's* pixel aspect for the corners
 * to come out circular.
 */
void rounded_rect(dreamrender::gui_renderer& renderer, float x, float y, float w, float h,
    glm::vec4 colour, float radius)
{
    dreamrender::simple_renderer::params p{};
    p.border_radius = {radius, radius, radius, radius};
    p.aspect_ratio = static_cast<float>(renderer.aspect_ratio) * w / h;
    renderer.draw_rect(glm::vec2(x, y), glm::vec2(w, h), colour, p);
}

/* One nine-slice, same helper as the sibling screens'. */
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
            if(ws[c] <= 0.0f || hs[r] <= 0.0f) { continue; }
            renderer.draw_image_uv(tex, xs[c], ys[r], ws[c], hs[r],
                glm::vec4(us[c], us[r], us[c] + uw[c], us[r] + uw[r]), tint);
        }
    }
}

}

comment_view::comment_view(std::string comment_, edit_fn edit,
    std::function<void(const std::string&)> on_accept)
    : comment(std::move(comment_)), edit_callback(std::move(edit)),
      accept_callback(std::move(on_accept)) {}

void comment_view::render(dreamrender::gui_renderer& renderer, shell* xmb) {
    /* The keyboard replaces this screen while it is up, the same way it replaces
     * the message card (§7.6i) — the console's OSK is the whole screen, not a
     * panel over one. */
    if(editing) { return; }

    const float aspect = renderer.aspect_ratio;
    const float hair = 2.0f/1080.0f;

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

    /* The title. **Centred**, not left-aligned above the rule the way the message
     * screens title themselves — this screen has no title bar at all, it has a
     * heading inside the working area. */
    constexpr float cap = title_cap;
    const float scale = text_scale(cap/cap_height);
    {
        const std::string_view t = "Comment";
        const float w = renderer.measure_text(t, scale).x;
        renderer.draw_text(t, 0.5f - w/2.0f, title_y, scale, glm::vec4(1.0f));
    }

    /* The field: a plate with the text on it, and a bright rim when it has the
     * cursor. The rim is the message card's — 3 px, pulsing at 2.5 Hz (§7.6k) —
     * because it is the same idea doing the same job on the same shell. */
    const float fw = field_x1 - field_x0;

    /*
     * The rim goes **outside** the plate as a skirt, not inside it as four bars.
     * Four bars on a rounded box leave square ears at the corners; a slightly
     * larger rounded rect behind it does not, and it is the same 3 px at the
     * same 2.5 Hz either way. Its radius is grown by the skirt so the two curves
     * stay concentric.
     */
    if(focused == focus::field) {
        const double t = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start_time).count();
        const double phase = std::fmod(t, 0.40)/0.40;
        const float tri = static_cast<float>(phase < 0.5 ? phase*2.0 : (1.0 - phase)*2.0);
        const glm::vec4 ink(1.0f, 1.0f, 1.0f, 0.12f + (0.75f - 0.12f)*tri);
        const float sy = 3.0f/1080.0f, sx = 3.0f/1920.0f;
        rounded_rect(renderer, field_x0 - sx, field_y - sy,
            fw + 2.0f*sx, field_h + 2.0f*sy, ink,
            (12.0f + 3.0f)/(41.0f + 6.0f));
    }
    rounded_rect(renderer, field_x0, field_y, fw, field_h,
        glm::vec4(0.78f, 0.78f, 0.82f, 0.86f), field_r);
    if(!comment.empty()) {
        /* Clear of the corner arc, and sitting on the plate's optical middle:
         * cap-centring alone rides high, because the cap height ignores the
         * descenders the line actually has. */
        renderer.draw_text(comment, field_x0 + 14.0f/1920.0f,
            field_y + field_h/2.0f - cap/2.0f + 1.0f/1080.0f, scale,
            glm::vec4(0.05f, 0.05f, 0.07f, 1.0f));
    }

    /* The OK button — `tex_bottom_button`, the same plate the Send button uses,
     * inset 46 of 60 the same way (§7.6k). */
    {
        const bool lit = focused == focus::ok;
        const auto* plate = xmb->msg_texture(lit ? "tex_bottom_button_focus"
                                                 : "tex_bottom_button");
        if(plate != nullptr) {
            constexpr float ink = 46.0f/60.0f;
            const float dw = btn_w/ink;
            const float dh = btn_h/ink;
            renderer.draw_image(*plate, 0.5f - dw/2.0f, btn_y + btn_h/2.0f - dh/2.0f,
                dw*aspect, dh);
        } else {
            renderer.draw_rect(glm::vec2(0.5f - btn_w/2.0f, btn_y),
                glm::vec2(btn_w, btn_h),
                lit ? glm::vec4(0.86f, 0.86f, 0.89f, 0.98f)
                    : glm::vec4(0.79f, 0.79f, 0.82f, 0.82f));
        }
        const std::string_view label = "OK";
        const float w = renderer.measure_text(label, scale).x;
        renderer.draw_text(label, 0.5f - w/2.0f + 1.0f/1920.0f,
            btn_y + btn_h/2.0f - cap/2.0f + 2.0f/1080.0f, scale,
            glm::vec4(0.0f, 0.0f, 0.0f, 0.35f));
        renderer.draw_text(label, 0.5f - w/2.0f, btn_y + btn_h/2.0f - cap/2.0f,
            scale, glm::vec4(1.0f, 1.0f, 1.0f, 0.98f));
    }

    /* Prompts, in the places measured on the message screen (§7.6k). ✕ reads
     * **Edit** on the field and **Enter** on the button, the same rule the
     * compose card follows. */
    {
        constexpr float prompt_cap = 0.0167f;
        const float pscale = text_scale(prompt_cap/cap_height);
        constexpr float prompt_y = 0.8306f;
        constexpr float glyph_h = 0.0251f;
        constexpr float glyph_y = 0.8269f;
        constexpr std::array<float, 2> glyph_x{0.3758f, 0.5994f};
        constexpr std::array<float, 2> label_x{0.3972f, 0.6206f};
        const std::array<std::string_view, 2> labels{
            focused == focus::ok ? std::string_view{"Enter"} : std::string_view{"Edit"},
            std::string_view{"Back"}};
        constexpr std::array<::action, 2> acts{::action::ok, ::action::cancel};
        for(std::size_t i = 0; i < 2; i++) {
            xmb->draw_button_glyph(renderer, acts[i], glyph_x[i], glyph_y, glyph_h, false);
            renderer.draw_text(labels[i], label_x[i], prompt_y, pscale);
        }
    }
}

result comment_view::on_action(action action) {
    switch(action) {
        case action::up:
            if(focused == focus::field) { return result::unsupported | result::error_rumble; }
            focused = focus::field;
            return result::success;

        case action::down:
            if(focused == focus::ok) { return result::unsupported | result::error_rumble; }
            focused = focus::ok;
            return result::success;

        case action::ok:
            if(focused == focus::field) {
                if(!edit_callback) { return result::unsupported | result::error_rumble; }
                /* `done` ends the edit, `live` only carries the text — two
                 * lambdas, not one, because sharing them is what once made the
                 * first keystroke drop the screen back out from under the
                 * keyboard (§7.6i). */
                auto done = [this](std::string v) { editing = false; comment = std::move(v); };
                auto live = [this](const std::string& v) { comment = v; };
                /* And `cancelled` puts the screen back, because this one hides
                 * itself while the keyboard is up exactly as the message card
                 * does — without it, ○ out of the keyboard leaves an invisible
                 * screen on the stack (Brett, 2026-08-20). */
                auto ended = [this]() { editing = false; };
                editing = true;
                edit_callback("Comment", comment, done, live, ended);
                return result::success;
            }
            if(accept_callback) { accept_callback(comment); }
            return result::success | result::close | result::confirm_sound;

        case action::cancel:
            return result::success | result::close | result::cancel_sound;

        default:
            return result::unsupported;
    }
}

}

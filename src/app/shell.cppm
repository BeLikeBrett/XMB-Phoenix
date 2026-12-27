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

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <algorithm>
#include <map>
#include <set>
#include <memory>
#include <optional>
#include <ranges>
#include <utility>
#include <variant>
#include <vector>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

export module phoenix.app:main;

import phoenix.render;
import phoenix.utils;
import dreamrender;
import glm;
import sdl2;
import vulkan_hpp;

import :component;
import :browser_view;
import :choice_overlay;
import :game_boot;
import phoenix.overlay;
import :main_menu;
import :message_overlay;
import :message_view;
import :friend_profile;
import :comment_view;
import :notification;
import :osk_overlay;
import :startup_overlay;

namespace app
{
    export using clipboard = std::variant<
        std::string, std::function<std::string()>,
        std::function<bool(std::filesystem::path)>
    >;

    enum class transition_direction {
        in, out
    };

    using namespace dreamrender;
    export class shell : public phase, public input::keyboard_handler, public input::controller_handler
    {
        public:
            shell(window* window);
            ~shell();
            void preload() override;
            void prepare(std::vector<vk::Image> swapchainImages, std::vector<vk::ImageView> swapchainViews) override;
            void render(int frame, vk::Semaphore imageAvailable, vk::Semaphore renderFinished, vk::Fence fence) override;
            void tick();

            void key_up(sdl::Keysym key) override;
            void mouse_wheel(float x, float y) override;
            void key_down(sdl::Keysym key) override;

            void add_controller(sdl::GameController* controller) override;
            void remove_controller(sdl::GameController* controller) override;
            void button_down(sdl::GameController* controller, sdl::GameControllerButton button) override;
            void button_up(sdl::GameController* controller, sdl::GameControllerButton button) override;
            void axis_motion(sdl::GameController* controller, sdl::GameControllerAxis axis, int16_t value) override;
            /* L2 and R2 are **axes, not buttons** — analogue triggers. Latched so
             * one pull is one press, with hysteresis so a trigger resting near
             * the threshold cannot chatter. */
            bool trigger_held[2] = {false, false};

            void reload_background();
            /* Whether this is what the buttons go to. */
            [[nodiscard]] bool on_top(const app::component* c) const { return !overlays.empty() && overlays.back().get() == c; }
            /* Nothing waiting to be loaded; what start-up waits for. */
            [[nodiscard]] bool finished_loading() const { return loader == nullptr || loader->idle(); }
            /* Brings up the video background if the config asks for one and it
             * is not running yet. Cheap and idempotent. */
            void ensure_video_background();
            [[nodiscard]] render::console_wave_input wave_moment() const;
            /* Starts or stops the looping background ambience to match the
             * config. Safe to call when there is no ambience file. `fade` eases
             * it in rather than dropping it in at volume — the boot splash
             * passes the length of its own dissolve. */
            /* A film or a song has the speakers to itself. */
            void set_media_playing(bool playing) {
                if(media_playing != playing) {
                    media_playing = playing;
                    apply_background_music(std::chrono::milliseconds(800));
                }
            }
            void apply_background_music(std::chrono::milliseconds fade = std::chrono::milliseconds(0));
            void reload_fonts();
            void reload_button_icons();
            void reload_language();

            void dispatch(const event& event);
            template<typename T, typename... Args>
            void dispatch(action action, Args&&... args) {
                dispatch(event{action, T{std::forward<Args>(args)...}});
            }
            void dispatch(action action) {
                dispatch(event{action, std::monostate{}});
            }
            void handle(result result);

            std::string get_controller_type() const;
            /*
             * The button-prompt row -- "X Enter   O Back   /\ Options".
             *
             * Measured off a real system modal dialog, docs/research/PS3-XMB-REFERENCE.md
             * §7.3a, 720p internal:
             *   - left-aligned, not centred: x is the row's *left* edge, not
             *     its centre (callers used to pass a centre x of 0.5f; that
             *     was wrong, see docs/research/BRIEF-prompt-row.md).
             *   - glyph 12x13 px, nearly square.
             *   - 12 px gap between a glyph and its label.
             *   - label is Rodin at a 13 px cap height (~0.6x an unselected
             *     row label).
             *   - glyph and label share one top edge: the glyph's ink top and
             *     the label's ink top land within 1 px of each other, so y
             *     (the row's shared top edge) is both the icon's top-left y
             *     and draw_text's y (which is Rodin's cap-top) directly, no
             *     extra offset needed.
             *   - no separator between prompts -- checked at four thresholds
             *     in §7.3a, none found.
             *
             * The gap *between* separate button+label pairs across the row
             * (as opposed to the glyph->label gap within one pair) isn't
             * given anywhere in the reference. min_width below is the
             * pre-existing, unsourced guess for that -- left alone rather
             * than re-guessed; see docs/PROGRESS.md.
             *
             * Show/hide: real firmware fades each button over 100 ms linear
             * (accelMode 0x0) on its shadow plane (§7.1). There's no separate
             * shadow layer here (§7.1's shadow textures were never part of
             * buttonTextures[]), so this fades the whole row uniformly
             * instead, triggered by the button set changing -- see
             * docs/PROGRESS.md for the caveats on that simplification.
             */
            /*
             * The swapchain is sRGB and the shaders take linear colour, so a
             * measured screen value has to be converted before it is handed to
             * the renderer. Passing 68/255 straight through displays as
             * 140/255 — the difference between the console's charcoal plate and
             * a pale grey one.
             */
            static glm::vec4 srgb_colour(int r, int g, int b, float a) {
                auto to_linear = [](int v) {
                    const float c = static_cast<float>(v)/255.0f;
                    return c <= 0.04045f ? c/12.92f : std::pow((c + 0.055f)/1.055f, 2.4f);
                };
                return {to_linear(r), to_linear(g), to_linear(b), a};
            }

            /*
             * The console tints its button glyphs; the firmware art is white
             * (tex_triangle and friends are 30x30 white outlines, checked in the
             * dump), so the colour is applied here rather than baked in.
             *
             * Triangle green is measured off the author's console reference: the ink
             * runs 2,163,73 at the median to 25,215,96 at its brightest. The
             * other three are the PlayStation button colours by convention and
             * are NOT measured — they should be replaced the first time a
             * capture shows them.
             */
            static glm::vec4 button_colour(::action a) {
                switch(a) {
                    case ::action::options: return srgb_colour( 20, 190,  85, 1.0f); // triangle, measured
                    case ::action::cancel:  return srgb_colour(232,  70,  70, 1.0f); // circle, conventional
                    case ::action::ok:      return srgb_colour( 70, 130, 235, 1.0f); // cross, conventional
                    case ::action::extra:   return srgb_colour(228, 110, 180, 1.0f); // square, conventional
                    default:                return {1.0f, 1.0f, 1.0f, 1.0f};
                }
            }

            /* One button glyph, tinted, at a caller-chosen size. Shared by the
             * corner prompt row and the confirmation page, which are laid out
             * differently but draw the same art. */
            /* One of the message screens' textures by firmware name, or null.
             * `friendim_plugin` / `friendml_plugin` — the message *view* and the
             * message *list*. Same arrangement as the OSK's skin: named by the
             * firmware so the mapping stays legible, absent means the component
             * draws that element itself. */
            [[nodiscard]] const texture* msg_texture(std::string_view name) const {
                auto it = msgTextures.find(name);
                if(it == msgTextures.end() || !it->second || !it->second->loaded) {
                    return nullptr;
                }
                return it->second.get();
            }

            /* One of the **friend profile** screen's textures by firmware name,
             * or null. `profile_plugin` — the screen X on a Friend opens. Same
             * arrangement as the OSK skin and the message art. */
            [[nodiscard]] const texture* prof_texture(std::string_view name) const {
                auto it = profTextures.find(name);
                if(it == profTextures.end() || !it->second || !it->second->loaded) {
                    return nullptr;
                }
                return it->second.get();
            }

            /* One of the **notification** textures by firmware name, or null.
             * `system_plugin` — the toast plate and its icon set (§7.2). Same
             * arrangement as the message art and the profile art. */
            [[nodiscard]] const texture* notif_texture(std::string_view name) const {
                auto it = notifTextures.find(name);
                if(it == notifTextures.end() || !it->second || !it->second->loaded) {
                    return nullptr;
                }
                return it->second.get();
            }

            /*
             * Raise a toast. The shell owns the queue because a notification
             * outlives whatever screen was up when it arrived — it is drawn over
             * everything, like the clock bar, rather than pushed on the overlay
             * stack (docs/NOTIFICATIONS.md §5.1).
             */
            void notify(app::notification_center::kind icon, std::string line);
            void notify(app::notification_center::kind icon, std::vector<std::string> lines);

            /* One of the OSK's skin textures by firmware name, or null. */
            [[nodiscard]] const texture* osk_texture(std::string_view name) const {
                auto it = oskTextures.find(name);
                if(it == oskTextures.end() || !it->second || !it->second->loaded) {
                    return nullptr;
                }
                return it->second.get();
            }

            void draw_button_glyph(gui_renderer& renderer, ::action a, float x, float y, float size,
                bool tinted = true)
            {
                auto icon = buttonTextures[std::to_underlying(a)].get();
                if(a == ::action::none || !icon) {
                    return;
                }
                /*
                 * Both scales are `size`. image_renderer already divides scaleX
                 * by the aspect ratio internally, so a square quad is (s, s) and
                 * *not* (s/aspect, s) — passing the latter divides twice and
                 * draws the glyph at 56% of its width on a 16:9 frame, which is
                 * what made the cross and circle look squashed.
                 *
                 * Only the *advance* between elements is a width fraction, so
                 * callers still step by size/aspect.
                 */
                /* The corner prompt row tints its glyphs; the confirmation page
                 * does not — its cross and circle are plain white on the
                 * console (the author's reference, 2026-08-15). */
                const glm::vec4 tint = tinted ? button_colour(a) : glm::vec4(1.0f);
                /* The callers' places were matched to the console with art whose
                 * ink sat 4 px of 30 too far right (a decoding fault, since
                 * corrected), so that much is given back here. */
                x += size*4.0f/30.0f/static_cast<float>(renderer.aspect_ratio);
                if(config::CONFIG.iconGlassRefraction) {
                    renderer.draw_image_glass(*icon, x, y, size, size, tint);
                } else {
                    renderer.draw_image(*icon, x, y, size, size, tint);
                }
            }

            /* The clock at the end of the top bar: the time, or the console's busy
             * sign, which is the same clock with its hands racing round. */
            void render_clock_glyph(gui_renderer& renderer, float alpha = 1.0f, bool busy = false,
                glm::vec2 centre = {0.0f, 0.0f});

            void render_controller_buttons(gui_renderer& renderer, std::ranges::range auto buttons) {
                constexpr float glyph_w = 38.0f/2160.0f;         // the disc
                constexpr float glyph_h = 13.0f/720.0f;          // §7.3a, = 0.0181 H
                /* Icon to colon, and the inks' places in the plate, are off the
                 * Game column's own prompt (`ps3-two-games-flat-4k.png`): a black
                 * disc 38 px across with the glyph inside it, 14 px, the colon. */
                constexpr float glyph_label_gap = 11.0f/2160.0f;
                constexpr float label_em = 41.0f/2160.0f;        // by width of "Options"
                // draw_text's scale is one line height in NDC; NDC spans 2
                // across the screen; Rodin's line height is 1.035 em -- same
                // derivation as main_menu.cppm's text_scale().
                const float label_scale = 2.0f * 1.035f * label_em;

                const float aspect = static_cast<float>(renderer.aspect_ratio);
                const float glyph_w_x = glyph_w / aspect;
                const float gap_x = glyph_label_gap / aspect;

                /*
                 * Refresh rides with Options: it is never offered on its own.
                 * A column that has nothing to configure has nothing worth
                 * reloading either, and a lone square in the corner reads as a
                 * stray. By request, 2026-08-15 — few things carry prompts, and that
                 * is intended.
                 */
                bool has_options = false;
                for(const auto& [action, text] : buttons) {
                    if(action == ::action::options) { has_options = true; break; }
                }

                std::vector<std::pair<::action, std::string>> current;
                for(const auto& [action, text] : buttons) {
                    if(action == ::action::extra && !has_options) {
                        continue;
                    }
                    current.emplace_back(action, std::string(text));
                }
                auto now = std::chrono::steady_clock::now();
                if(current != last_prompt_buttons) {
                    last_prompt_buttons = current;
                    note_prompt_reset();
                }

                /*
                 * The row's life cycle, all of it driven by *focus*, not by
                 * input in general (2026-08-15):
                 *
                 *   move to a new row -> if it is on screen it snaps away fast,
                 *   then the row stays hidden for a beat, eases in, sits for a
                 *   few seconds, fades out, and *stays* out until you move
                 *   again.
                 *
                 * The last part is the point: sitting on one row with the pad
                 * in your hand used to keep re-triggering it, because the timer
                 * was reset by any input at all rather than by arriving
                 * somewhere new.
                 */
                switch(prompt_state) {
                    case prompt_phase::hiding:
                        if(now - prompt_phase_start >= prompt_swap_out_duration) {
                            prompt_state = prompt_phase::waiting;
                            prompt_phase_start = now;
                        }
                        break;
                    case prompt_phase::waiting:
                        if(now - prompt_phase_start >= prompt_hidden_duration) {
                            prompt_state = prompt_phase::fading_in;
                            prompt_phase_start = now;
                            displayed_prompt_buttons = last_prompt_buttons;
                        }
                        break;
                    case prompt_phase::fading_in:
                        if(now - prompt_phase_start >= prompt_swap_in_duration) {
                            prompt_state = prompt_phase::visible;
                            prompt_phase_start = now;
                        }
                        break;
                    case prompt_phase::visible:
                        if(now - prompt_phase_start >= prompt_visible_duration) {
                            prompt_state = prompt_phase::auto_hiding;
                            prompt_phase_start = now;
                        }
                        break;
                    case prompt_phase::auto_hiding:
                        if(now - prompt_phase_start >= prompt_fade_out_duration) {
                            prompt_state = prompt_phase::hidden;
                        }
                        break;
                    case prompt_phase::hidden:
                        break;
                }

                float fade = 0.0f;
                switch(prompt_state) {
                    case prompt_phase::hiding:
                        fade = 1.0f - static_cast<float>(utils::progress(now, prompt_phase_start, prompt_swap_out_duration));
                        break;
                    case prompt_phase::fading_in:
                        fade = static_cast<float>(utils::progress(now, prompt_phase_start, prompt_swap_in_duration));
                        break;
                    case prompt_phase::visible:
                        fade = 1.0f;
                        break;
                    case prompt_phase::auto_hiding:
                        fade = 1.0f - static_cast<float>(utils::progress(now, prompt_phase_start, prompt_fade_out_duration));
                        break;
                    default:
                        return;
                }
                if(fade <= 0.0f) {
                    return;
                }
                current = displayed_prompt_buttons;
                if(current.empty()) {
                    return;
                }

                /*
                 * Each prompt gets its own plate, side by side with a hairline
                 * between them — the console does not put two prompts in one
                 * box (the author's reference, 2026-08-15) — and at most two are
                 * shown. Menus here offer more than the console ever did, and
                 * the row is meant to be a hint, not an index.
                 */
                if(current.size() > max_prompts) {
                    current.resize(max_prompts);
                }

                /*
                 * The plate, 20% tighter around its contents than the measured
                 * console figures (2026-08-15) -- 2.6/1.7/1.4 glyph
                 * heights become 2.08/1.36/1.12. The glyph and label inside are
                 * untouched; only the box shrinks around them.
                 */
                constexpr float plate_scale = 0.80f;
                const float box_h = 2.6f*plate_scale*glyph_h;
                const float pad_l = 44.0f/2160.0f/aspect;
                const float pad_r = 1.4f*plate_scale*glyph_h/aspect;
                const float sep = prompt_gap/aspect;

                float total = 0.0f;
                std::vector<float> widths;
                widths.reserve(current.size());
                for(const auto& [action, text] : current) {
                    if(action == action::none || !buttonTextures[std::to_underlying(action)]) {
                        widths.push_back(0.0f);
                        continue;
                    }
                    const float w = pad_l + glyph_w_x + gap_x
                        + renderer.measure_text(prompt_separator, label_scale).x
                        + renderer.measure_text(text, label_scale).x + pad_r;
                    widths.push_back(w);
                    total += w + sep;
                }
                if(total <= 0.0f) {
                    return;
                }
                total -= sep;

                /*
                 * Down in the corner rather than up on the 0.833 H line §7.3a
                 * measured for a dialog's own prompt row: the author wants it tucked
                 * into the bottom right, offset from the corner along a ~30°
                 * ray, so it clears the bottom edge by half what it clears the
                 * right edge by.
                 */
                const float box_y = 1.0f - prompt_bottom_margin - box_h;
                float x = 1.0f - prompt_right_margin/aspect - total;

                renderer.push_color(glm::vec4(1.0f, 1.0f, 1.0f, fade));
                for(std::size_t i = 0; i < current.size(); i++) {
                    const auto& [action, text] = current[i];
                    auto icon = buttonTextures[std::to_underlying(action)].get();
                    if(widths[i] <= 0.0f || !icon) {
                        continue;
                    }

                    /*
                     * The plate: a gradient from grey to near-charcoal with a
                     * bright line along the top and a fainter one at the bottom,
                     * read down the capture where it lies on black. It is about
                     * nine tenths solid.
                     */
                    struct stop { float at; int level; };
                    constexpr std::array stops{
                        stop{0.000f, 73}, stop{0.020f, 95}, stop{0.050f, 86}, stop{0.200f, 73},
                        stop{0.420f, 60}, stop{0.700f, 59}, stop{0.900f, 64}, stop{0.985f, 75}, stop{1.000f, 57},
                    };
                    constexpr float corner = 8.0f/2160.0f;
                    for(std::size_t k = 0; k + 1 < stops.size(); k++) {
                        const float h = (stops[k + 1].at - stops[k].at)*box_h;
                        const auto shade = [](int v) { return srgb_colour(v, v, v, 0.92f); };
                        /* One stretch of texture over all the slices: the renderer
                         * softens the edge of a texture, and a slice with edges of
                         * its own let a bright picture through between them. */
                        const std::array quad{
                            simple_renderer::vertex_data{{x, box_y + stops[k].at*box_h}, shade(stops[k].level), {0.0f, stops[k].at}},
                            simple_renderer::vertex_data{{x + widths[i], box_y + stops[k].at*box_h}, shade(stops[k].level), {1.0f, stops[k].at}},
                            simple_renderer::vertex_data{{x, box_y + stops[k].at*box_h + h}, shade(stops[k + 1].level), {0.0f, stops[k + 1].at}},
                            simple_renderer::vertex_data{{x + widths[i], box_y + stops[k].at*box_h + h}, shade(stops[k + 1].level), {1.0f, stops[k + 1].at}},
                        };
                        /* The slices nearest an end step in to round its corners. */
                        const float from = std::min(stops[k].at, 1.0f - stops[k + 1].at)*box_h;
                        auto cut = quad;
                        if(from < corner) {
                            const auto inset = [&](float d) {
                                const float u = 1.0f - std::min(1.0f, d/corner);
                                return corner*(1.0f - std::sqrt(1.0f - u*u))/aspect;
                            };
                            const float top_in = inset(std::min(stops[k].at, 1.0f - stops[k].at)*box_h);
                            const float bottom_in = inset(std::min(stops[k + 1].at, 1.0f - stops[k + 1].at)*box_h);
                            cut[0].position.x += top_in;    cut[1].position.x -= top_in;
                            cut[2].position.x += bottom_in; cut[3].position.x -= bottom_in;
                        }
                        renderer.draw_quad(cut);
                    }

                    /* Every face glyph's ink is centred on (15, 14.7) of its 30 px
                     * canvas; that goes on the disc's centre. */
                    const float cy = box_y + box_h/2.0f;
                    const float disc = 38.0f/2160.0f;
                    if(promptDisc && promptDisc->loaded) {
                        renderer.draw_image(*promptDisc, x + pad_l, cy - disc/2.0f, disc, disc,
                            glm::vec4(0.0f, 0.0f, 0.0f, 0.85f));
                    }
                    const float gx = x + pad_l + (disc/2.0f - glyph_h*15.0f/30.0f)/aspect;
                    const float gy = cy - glyph_h/2.0f;
                    renderer.draw_image(*icon, gx, cy - glyph_h*14.7f/30.0f, glyph_h, glyph_h,
                        button_colour(action));

                    float tx = x + pad_l + glyph_w_x + gap_x;
                    const float ty = gy + (glyph_h - label_scale/2.0f)/2.0f + 3.0f/2160.0f;
                    renderer.draw_text(prompt_separator, tx, ty, label_scale);
                    tx += renderer.measure_text(prompt_separator, label_scale).x;
                    renderer.draw_text(text, tx, ty, label_scale);

                    x += widths[i] + sep;
                }
                renderer.pop_color();
            }

            /*
             * Arriving somewhere new restarts the prompt row. Called when the
             * selection moves — column, row or submenu row — and when a menu
             * changes the prompts it offers, but *not* on input in general: a
             * held pad or a wandering mouse must not keep the row alive.
             */
            void note_prompt_reset() {
                const auto now = std::chrono::steady_clock::now();
                last_input_activity = now;
                switch(prompt_state) {
                    case prompt_phase::fading_in:
                    case prompt_phase::visible:
                        /* On screen: snap it away first, then start the wait. */
                        prompt_state = prompt_phase::hiding;
                        prompt_phase_start = now;
                        break;
                    case prompt_phase::hiding:
                        break; // already leaving; it will fall into the wait
                    default:
                        prompt_state = prompt_phase::waiting;
                        prompt_phase_start = now;
                        break;
                }
            }
            /* Kept for the idle row-label fade, which does follow raw input. */
            void note_activity() { last_input_activity = std::chrono::steady_clock::now(); }

            /*
             * 1 while the shell is being used, falling to 0 once it has been
             * idle for the same few seconds that hide the button prompts.
             *
             * The crossbar uses it to take the labels off every row except the
             * one under the cursor, so a column left alone settles to its
             * selected row and its icons. Same clock as the prompt row, so the
             * two fade together rather than on separate schedules.
             */
            [[nodiscard]] float idle_text_alpha() const {
                const auto idle = std::chrono::steady_clock::now() - last_input_activity;
                if(idle <= prompt_visible_duration) {
                    return 1.0f;
                }
                return 1.0f - static_cast<float>(utils::progress(std::chrono::steady_clock::now(),
                    last_input_activity + prompt_visible_duration, idle_fade_duration));
            }

            dreamrender::window* get_window() const { return this->win; }

            /* Overlay mode: the XMB fades over the game and away again. */
            void fade_ingame(bool in) {
                ingame_fade_from = ingame_fade();
                ingame_fade_to = in ? 1.0f : 0.0f;
                ingame_fade_start = std::chrono::steady_clock::now();
            }
            /* What was last asked for; the fade may still be on its way there. */
            /* What the overlay is to do with the pad (overlay::link) for as long as
             * something of ours is open; empty for the usual. */
            /* The overlay's: whether the pad is a mouse for the game below, and
             * making it one. Empty in the shell proper. */
            std::function<bool()> pad_is_mouse;
            std::function<void(bool)> make_pad_mouse;
            void hold_pads(std::string word) { pads_word = std::move(word); }
            [[nodiscard]] bool ingame_open() const { return ingame_fade_to > 0.0f; }
            [[nodiscard]] float ingame_fade() const {
                const auto p = static_cast<float>(utils::progress(std::chrono::steady_clock::now(),
                    ingame_fade_start, ingame_fade_length));
                return ingame_fade_from + (ingame_fade_to - ingame_fade_from) * p;
            }
            /* The screen under the one on top hides everything already. */
            [[nodiscard]] bool black_below() const {
                return overlays.size() > 1 && overlays[overlays.size() - 2]->covers_background();
            }
            void show_running_game() { menu.show_running_game(); }
            /* Back out to the column, for a menu whose open level is going away. */
            void leave_submenus() { while(menu.back()) {} }
            /* X on whatever is selected, for a menu's own "Open" row. */
            void open_selected() { menu.on_action(action::ok); }
            /* Forgets everything held down. For when the shell stops listening
             * with a button still pressed: the release goes to somebody else, and
             * a press with no release repeats for ever. */
            void release_input();

            /* Overlay mode: Back with nothing left to back out of. Unset, it is
             * the buzz it always was. */
            std::function<void()> on_back_out;

            void set_ingame_mode(bool ingame_mode) { this->ingame_mode = ingame_mode; }
            bool get_ingame_mode() const { return ingame_mode; }

            void set_background_only(bool background_only) {
                this->background_only = background_only;
                if(!this->background_only && !fixed_components_loaded) {
                    preload_fixed_components();
                }
            }
            bool get_background_only() const { return background_only; }

            void set_blur_background(bool blur) {
                if (blur == blur_background) return;
                blur_background = blur;
            }
            bool get_blur_background() const { return blur_background; }

            /*
             * Blur the background inside **one rectangle** and leave the rest of
             * the frame sharp — the frosted plate an option list sits on.
             *
             * set_blur_background is all-or-nothing: it swaps the whole
             * composited background for the blurred one, which is right for a
             * modal dialog and wrong for a panel covering a third of the screen.
             * This runs the same blur pass but composites only the given rect
             * over the sharp background, so what is behind the plate is frosted
             * and everything beside it stays crisp.
             *
             * The rect is (x, y, width, height) in screen fractions. Reset each
             * frame before the components draw, so a component that wants one
             * asks for it every frame and it disappears the moment it stops —
             * there is no matching "clear" call to forget.
             */
            void request_blur_region(glm::vec4 rect) { next_blur_region = rect; }
            const std::optional<glm::vec4>& get_blur_region() const { return blur_region; }

            /*
             * Whether an **inline** overlay is on screen — today that means an
             * option list, which claims the right-hand band of the screen.
             *
             * The clock lives in that band, so it stands down while a list is
             * open and comes back when you back out (2026-08-16). Asked
             * as "is something inline open" rather than "is a choice_overlay
             * open" because it is the *claim on the band* that matters, not
             * which class made it.
             *
             * Deliberately does not count `old_overlay`: a list that is fading
             * out has already been dismissed, and the clock returning with the
             * back press rather than 100 ms after it is what a button press
             * should feel like.
             */
            [[nodiscard]] bool has_inline_overlay() const {
                return std::ranges::any_of(overlays,
                    [](const auto& ov) { return ov->is_inline(); });
            }

            app::component* push_overlay(std::unique_ptr<app::component>&& component) {
                auto ptr = component.get();
                overlays.emplace_back(std::move(component));

                if(ptr->do_fade_in()) {
                    overlay_fade_direction = transition_direction::in;
                    overlay_fade_length = ptr->fade_duration(true);
                    overlay_fade_time = std::chrono::steady_clock::now();
                } else {
                    overlay_fade_length = overlay_transition_duration;
                    overlay_fade_time = std::chrono::steady_clock::now() - overlay_transition_duration;
                }

                // Auto-enable background blur for modal message overlays + play question sound
                if(dynamic_cast<app::message_overlay*>(ptr) != nullptr) {
                    set_blur_background(true);
                    if(question_sound && sdl::mix::PlayChannel(-1, question_sound.get(), 0) == -1) {
                        spdlog::debug("PlayChannel(question): {}", sdl::mix::GetError());
                    }
                }
                return ptr;
            }
            template<typename T, typename... Args>
            T* emplace_overlay(Args&&... args) {
                auto p = std::make_unique<T>(std::forward<Args>(args)...);
                auto ptr = p.get();
                overlays.emplace_back(std::move(p));

                if(ptr->do_fade_in()) {
                    overlay_fade_direction = transition_direction::in;
                    overlay_fade_length = ptr->fade_duration(true);
                    overlay_fade_time = std::chrono::steady_clock::now();
                } else {
                    overlay_fade_length = overlay_transition_duration;
                    overlay_fade_time = std::chrono::steady_clock::now() - overlay_transition_duration;
                }

                if(dynamic_cast<app::message_overlay*>(ptr) != nullptr) {
                    set_blur_background(true);
                    if(question_sound && sdl::mix::PlayChannel(-1, question_sound.get(), 0) == -1) {
                        spdlog::debug("PlayChannel(question): {}", sdl::mix::GetError());
                    }
                }
                return ptr;
            }
            void remove_overlay(unsigned int index) {
                if(index >= overlays.size()) return;
                if(index == overlays.size()-1 && overlays[index]->do_fade_out()) {
                    overlay_fade_direction = transition_direction::out;
                    overlay_fade_length = overlays[index]->fade_duration(false);
                    overlay_fade_time = std::chrono::steady_clock::now();
                    old_overlay = std::move(overlays[index]);
                } else {
                    overlay_fade_length = overlay_transition_duration;
                    overlay_fade_time = std::chrono::steady_clock::now() - overlay_transition_duration;
                }
                overlays.erase(overlays.begin()+index);

                // Disable blur when no more message overlays are present (including fading old_overlay)
                auto has_msg = false;
                for(auto& ov : overlays) {
                    if(dynamic_cast<app::message_overlay*>(ov.get()) != nullptr) { has_msg = true; break; }
                }
                if(!has_msg) {
                    if(old_overlay && dynamic_cast<app::message_overlay*>(old_overlay.get()) != nullptr && overlay_fade_direction == transition_direction::out) {
                        // keep blur until fade-out completes
                    } else {
                        set_blur_background(false);
                    }
                }
            }

            /*
             * How far an inline overlay -- in practice, a settings option list
             * -- has faded in: 0 when none is open, 1 when one is fully open,
             * and the overlay's own fade in between.
             *
             * The menu uses it to dim the row the list belongs to and to take
             * the text off its siblings, which is what the console does while a
             * list is open (§7.3c). Following the overlay's own fade means the
             * text leaves and returns with the list instead of popping.
             */
            float inline_overlay_progress() const;

            void set_clipboard(clipboard&& clipboard) {
                this->clipboard = std::move(clipboard);
            }
            const std::optional<clipboard>& get_clipboard() const { return clipboard; }
        private:
            friend class blur_layer;

            // Monotonic timing for input and fades
            using time_point = std::chrono::time_point<std::chrono::steady_clock>;

            std::unique_ptr<font_renderer> font_render;
            std::unique_ptr<image_renderer> image_render;
            std::unique_ptr<simple_renderer> simple_render;
            std::unique_ptr<render::console_wave_renderer> wave_render;
            std::unique_ptr<render::video_background> video_render;

            vk::UniqueRenderPass backgroundRenderPass, shellRenderPass;

            // Per-frame resolve target for background (offscreen, avoids reusing swapchain mid-frame)
            std::vector<std::unique_ptr<texture>> backgroundResolve;
            std::vector<vk::UniqueFramebuffer> backgroundFramebuffers;

            vk::UniqueDescriptorSetLayout blurDescriptorSetLayout;
            vk::UniquePipelineLayout blurPipelineLayout;
            vk::UniquePipeline blurPipeline;
            vk::UniquePipeline downsamplePipeline;
            vk::UniquePipeline upsamplePipeline;

            struct blur_frame_resources {
                std::unique_ptr<texture> fullSrc;
                std::unique_ptr<texture> fullDst;
                std::unique_ptr<texture> halfSrc;
                std::unique_ptr<texture> halfDst;
                std::unique_ptr<texture> quarterSrc;
                std::unique_ptr<texture> quarterDst;

                vk::DescriptorSet downsampleSet{};
                vk::DescriptorSet halfBlurSet{};
                vk::DescriptorSet upsampleSet{};
                vk::DescriptorSet downsample2Set{};
                vk::DescriptorSet quarterBlurSet{};
                vk::DescriptorSet upsample2Set{};
            };

            std::vector<vk::Image> swapchainImages;
            std::vector<std::unique_ptr<texture>> renderImages;
            std::vector<blur_frame_resources> blurFrames;
            std::vector<vk::UniqueFramebuffer> framebuffers;
            vk::UniqueDescriptorPool blurDescriptorPool;
            std::vector<vk::DescriptorSet> blurDescriptorSets;
            // Extra descriptor pool for downsample/upsample chain
            vk::UniqueDescriptorPool blurExtraDescriptorPool;

            std::unique_ptr<texture> backgroundTexture;
            main_menu menu{this};
            std::array<std::unique_ptr<texture>, std::to_underlying(action::_length)> buttonTextures;
            /*
             * The on-screen keyboard's skin, keyed by the firmware's own texture
             * name (`BUTTON_BASE_WHITE`, `EN_LABEL_SPACE`, `LABEL_L1`, …). Loaded
             * once here rather than by the overlay because the overlay is created
             * and destroyed per entry and has no resource_loader; it reaches them
             * through `osk_texture()` in render, which already receives the shell.
             *
             * Absent without a firmware tree, and that is fine: osk_overlay falls
             * back to drawing the key itself, so the keyboard still comes up
             * (CLAUDE.md — the build works without Sony's assets).
             */
            std::map<std::string, std::unique_ptr<texture>, std::less<>> oskTextures;
            std::map<std::string, std::unique_ptr<texture>, std::less<>> msgTextures;
            std::map<std::string, std::unique_ptr<texture>, std::less<>> profTextures;
            std::map<std::string, std::unique_ptr<texture>, std::less<>> notifTextures;
            /* The toast queue. Drawn last, over everything, takes no input. */
            app::notification_center notifications;

            /*
             * What the providers looked like last time we checked, so a *change*
             * can be spotted. Notifications are about transitions — a Friend
             * coming online, a message arriving — and neither provider sends
             * events, they publish state and bump a revision (docs/FRIENDS.md
             * §2.4: gateway-push into the sidecar, never polling out of it). So
             * the shell diffs consecutive snapshots rather than the sidecar
             * inventing an event type, which also keeps the protocol unchanged.
             */
            void poll_notifications();
            std::uint64_t friends_revision_seen = 0;
            std::string friends_detail_seen;
            std::uint64_t messages_revision_seen = 0;
            /* id -> was-online, from the last snapshot. */
            std::map<std::string, bool, std::less<>> friend_was_online;
            /* Ids of the received messages we have already seen. */
            std::set<std::string, std::less<>> messages_seen;
            /*
             * **The first snapshot raises nothing.** Signing in hands over the
             * whole Friends list at once, and every online Friend in it would
             * otherwise arrive as a toast (docs/NOTIFICATIONS.md §5.2).
             */
            bool friends_seeded = false;
            bool messages_seeded = false;
            std::unique_ptr<texture> cursorTexture;
            /* The clock bar's own glyph, beside the time. */
            std::unique_ptr<texture> clockTexture;   // the ring; the hands are drawn

            sdl::mix::unique_chunk ok_sound;
            sdl::mix::unique_chunk question_sound;
            /* `system_plugin/snd_trophy`. The only sound a notification makes. */
            sdl::mix::unique_chunk trophy_sound;
            sdl::mix::unique_chunk confirm_sound;
            sdl::mix::unique_chunk cancel_sound;
            sdl::mix::unique_chunk back_sound;
            /* The OSK's own pair, `snd_oskenter` / `snd_oskcancel` (§7.5g). */
            sdl::mix::unique_chunk osk_enter_sound;
            sdl::mix::unique_chunk osk_cancel_sound;
            sdl::mix::unique_music background_music;
            /* Under the UI sounds, not level with them. */
            constexpr static int background_music_volume = 48; // of MIX_MAX_VOLUME 128

            glm::vec2 cursor_position{0.5f, 0.5f};
            glm::vec2 cursor_joystick_delta{0.0f, 0.0f};
            glm::ivec2 last_mouse_position{0, 0};
            std::uint32_t last_mouse_buttons = 0;
            bool mouse_state_initialized = false;
            bool mouse_was_inside = false;
            bool pointer_shown = true;      // as SDL starts out; the first look hides it
            std::optional<std::chrono::steady_clock::time_point> mouse_used;
            void poll_mouse();
            void tick_cursor();
            bool handle_cursor(const event& event);

            bool fixed_components_loaded = false;
            void preload_fixed_components();

            void render_gui(gui_renderer& renderer);

            // input handling
            constexpr static int controller_axis_input_threshold = 10000;
            std::array<glm::vec2, 2> controller_axis_position;
            /* Which way each axis of the left stick is being held, if any. */
            std::array<std::optional<action>, 2> stick_direction;

            /*
             * Auto-repeat for a held direction.
             *
             * This has to live here rather than being inherited from the
             * source of the input, because the two sources disagree: a held
             * keyboard key arrives as a stream of SDL_KEYDOWNs at whatever
             * rate the compositor happens to use, while a held d-pad button
             * arrives exactly once. Repeating here makes both behave the same
             * and makes the rate independent of the compositor.
             *
             * The schedule is the console's, measured off firmware 4.93's
             * vsh.self under RPCS3: the first repeat lands 300 ms after the
             * press, then every 50 ms along the crossbar and every ~72 ms
             * down a column. See rpcs3-xmb/notes/xmb-scroll-timing.md
             * and docs/research/RESEARCH.md §8.5.
             *
             * Tracking the held direction here also filters the compositor's
             * auto-repeat for free: a repeat arrives as another key_down for a
             * direction already held, and is ignored.
             */
            static std::optional<action> direction_for_key(decltype(sdl::Keysym::sym) sym);
            static std::optional<action> direction_for_button(sdl::GameControllerButton button);
            void begin_hold(action direction, const event& source, bool is_direction = true);
            [[nodiscard]] bool action_repeats(action a) const;
            void end_hold(action direction);
            void tick_hold();

            std::optional<action> held_direction;
            std::optional<event> held_event;
            /* True when the held action is a direction, false when it is an
             * action a component opted into repeating (the OSK's keys). */
            bool held_is_direction = true;
            time_point next_repeat_time;
            /*
             * **Measured on the console** (docs/research/CLOCK-AND-REPEAT.md §8), not
             * guessed: 18 frames of delay then 3 frames between repeats
             * horizontally, 4 frames vertically, at 60 Hz.
             *
             * **There is no acceleration, and none should be added.** Three
             * independent measurements — 15 steps in a column, ~51 in an option
             * list, 217 on a date spinner — all fit a constant interval; the
             * spinner's seven consecutive 31-step cycles took 92, 93, 94, 93,
             * 93, 92, 94 frames with no trend across eleven seconds. What *feels*
             * like acceleration is the crossbar's exponential chase winding up
             * over the first few repeats (k = 0.2411/frame, tau = 60.4 ms) — an
             * animation property, not an input-timing one.
             */
            constexpr static auto repeat_delay = std::chrono::milliseconds(300);
            constexpr static auto repeat_interval_horizontal = std::chrono::milliseconds(50);
            /* 4 frames at 60 Hz = 66.7 ms. Was 72, which is neither a frame
             * count nor anything measured. */
            constexpr static auto repeat_interval_vertical =
                std::chrono::microseconds(66667);

            // state
            bool background_only = false;
            bool ingame_mode = false;
            /* Our own overlay, waiting for the PS button, and Steam: see tick_companions. */
            void tick_companions();
            overlay::link pads;
            std::string pads_word;
            bool companions_started = false;
            std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
            /* Settled at full strength, so in-game mode chosen in Settings looks as it did. */
            static constexpr auto ingame_fade_length = std::chrono::milliseconds(200);
            float ingame_fade_from = 1.0f;
            float ingame_fade_to = 1.0f;
            std::chrono::steady_clock::time_point ingame_fade_start{};

            bool blur_background = false;
            /* How soft the background is, on its way to wanted or not. */
            float blur_level = 0.0f;
            /* A question asked over a program that fills the screen: the program
             * stays in sight, darkened, for there is no wave behind it to show. */
            [[nodiscard]] bool question_over_program() const;
            /* How dark whatever is on top wants the picture below it. */
            [[nodiscard]] float wanted_darkness() const;
            float darkness = 0.0f;
            time_point last_eased{};
            /* What the components asked for this frame, and what the frame is
             * actually compositing. Two fields because the request is made while
             * the GUI draws, which is *after* the blur pass has already run —
             * so a region asked for now takes effect on the next frame, and the
             * one-frame lag is invisible against a 250 ms fade-in. */
            std::optional<glm::vec4> next_blur_region;
            std::optional<glm::vec4> blur_region;

            std::vector<std::unique_ptr<app::component>> overlays;

            transition_direction overlay_fade_direction{};
            time_point overlay_fade_time;
            /* How long the fade in progress lasts. Per-overlay and per-direction,
             * because the console's open and close are not the same length --
             * see component::fade_duration. */
            std::chrono::milliseconds overlay_fade_length{400};
            std::unique_ptr<app::component> old_overlay;

            std::optional<clipboard> clipboard;

            // transition duration constants
            /* The console's one easing constant (docs/research/CLOCK-AND-REPEAT.md). */
            constexpr static float ease_time_constant = 0.0604f;
            // Slightly longer fade, PS3-like but still snappy
            constexpr static auto overlay_transition_duration = std::chrono::milliseconds(400);

            bool media_playing = false;
            /* The dark disc behind a prompt's button glyph. */
            std::unique_ptr<texture> promptDisc;

            // Button-prompt row fade state -- see render_controller_buttons().
            // 100 ms linear is the real firmware number (§7.1); the
            // change-detection that drives it is this fork's own.
            std::vector<std::pair<action, std::string>> last_prompt_buttons;
            /* What is actually on screen, which lags the menu's wishes by one
             * fade-out whenever the set changes. */
            std::vector<std::pair<action, std::string>> displayed_prompt_buttons;
            enum class prompt_phase {
                hidden,      // gone, and staying gone until the selection moves
                waiting,     // the beat between arriving somewhere and showing
                fading_in,
                visible,
                auto_hiding, // the slow fade at the end of its welcome
                hiding,      // the fast one when the selection moved
            };
            prompt_phase prompt_state = prompt_phase::waiting;
            time_point prompt_phase_start{};
            constexpr static auto prompt_fade_duration = std::chrono::milliseconds(100);

            /*
             * The prompt row is transient: it appears on input and hides again.
             * Five seconds is the author's figure (2026-08-15) from watching the
             * console; it is not measured off a capture, and it could not be —
             * the row had already gone in every full frame captured so far,
             * which is itself the evidence that it hides.
             */
            time_point last_input_activity{};
            constexpr static auto prompt_visible_duration = std::chrono::seconds(5);
            /* The row labels take longer to go than the prompt plate does —
             * they are the thing you are reading, so they ease out rather than
             * blink off. Ours, not measured. */
            constexpr static auto idle_fade_duration = std::chrono::milliseconds(600);
            /* Bottom right, where the console puts it. The row's y is §7.3a's
             * measured 0.833 H, unchanged; the right margin is derived from the
             * same reference crop as the plate, scaled by the 13 px glyph. */
            /*
             * Tucked into the bottom-right corner, offset along a ~30 degree
             * ray from it, so it clears the bottom edge by about half what it
             * clears the right edge by. The author's placement, 2026-08-15 — the
             * 0.833 H line §7.3a measured belongs to a dialog's prompt row, not
             * to this one.
             */
            constexpr static float prompt_bottom_margin = 0.050f;
            constexpr static float prompt_right_margin = 0.050f;
            /* At most two prompts. The menus here offer more than the console
             * ever did, and the row is a hint rather than an index. */
            constexpr static std::size_t max_prompts = 2;
            /*
             * Switching prompts snaps the old set away and eases the new one
             * in, rather than crossfading: out fast, in a little slower.
             */
            constexpr static auto prompt_swap_out_duration = std::chrono::milliseconds(90);
            constexpr static auto prompt_swap_in_duration = std::chrono::milliseconds(220);
            /* How long a newly-selected row waits before its prompts appear,
             * and how gently they leave when their time is up. The author's, and
             * shortened on 2026-08-15: 2.75 s of wait plus the 220 ms fade puts
             * them on screen at about three seconds, which is what he asked
             * for. */
            constexpr static auto prompt_hidden_duration = std::chrono::milliseconds(2750);
            constexpr static auto prompt_fade_out_duration = std::chrono::milliseconds(320);
            /* Gap between one prompt and the next, and the console's own
             * separator between a glyph and its label. */
            constexpr static float prompt_gap = 24.0f/720.0f;
            constexpr static const char* prompt_separator = ": ";

            // Monotonic start time for shader time uniforms (avoid epoch-based float precision loss)
            time_point shader_time_zero { std::chrono::steady_clock::now() };
    };
}

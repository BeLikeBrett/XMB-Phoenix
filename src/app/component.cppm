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

#include <chrono>
#include <span>
#include <string_view>
#include <utility>
#include <variant>

export module phoenix.app:component;

import dreamrender;
import phoenix.utils;
import vulkan_hpp;

namespace app {

class shell;

export namespace events {
    enum class logical_controller_button {
        invalid = -1,
        a = 0,
        b = 1,
        x = 2,
        y = 3,
        back = 4,
        guide = 5,
        start = 6,
        leftstick = 7,
        rightstick = 8,
        leftshoulder = 9,
        rightshoulder = 10,
        dpad_up = 11,
        dpad_down = 12,
        dpad_left = 13,
        dpad_right = 14,
        misc1 = 15,
        paddle1 = 16,
        paddle2 = 17,
        paddle3 = 18,
        paddle4 = 19,
        touchpad = 20,
    };

    struct controller_button_down {
        logical_controller_button button;
    };
    struct controller_button_up {
        logical_controller_button button;
    };

    enum class logical_joystick_index {
        left = 0,
        right = 1
    };
    struct joystick_axis {
        logical_joystick_index index;
        float x;
        float y;

        joystick_axis(unsigned int index, float x, float y) :
            index(static_cast<logical_joystick_index>(index)), x(x), y(y) {}
        joystick_axis(logical_joystick_index index, float x, float y) :
            index(index), x(x), y(y) {}
    };

    struct mouse_move {
        float x;
        float y;
        float xrel;
        float yrel;
    };
    struct mouse_scroll {
        float x;    // notches, positive away from you
        float sideways = 0.0f;
    };

    enum class logical_mouse_button {
        left,
        middle,
        right,
        x1,
        x2
    };
    struct mouse_button_down {
        logical_mouse_button button;
    };
    struct mouse_button_up {
        logical_mouse_button button;
    };

    struct key_down {
        unsigned int keycode;
    };
    struct key_up {
        unsigned int keycode;
    };

    struct cursor_move {
        float x;
        float y;
    };
}

/*
 * What a key on a real keyboard types, by its scancode, on a US layout; 0 for a
 * key that types nothing. SDL's own text events do not reach the overlay, whose
 * keys come from the compositor.
 */
export constexpr char typed_char(unsigned int code, bool shift) {
    if(code >= 4 && code <= 29) {
        return static_cast<char>((shift ? 'A' : 'a') + (code - 4));
    }
    if(code >= 30 && code <= 39) {
        return shift ? "!@#$%^&*()"[code - 30] : "1234567890"[code - 30];
    }
    if(code == 44) {
        return ' ';
    }
    if(code >= 45 && code <= 56 && code != 50) {
        return shift ? "_+{}| :\"~<>?"[code - 45] : "-=[]\\ ;'`,./"[code - 45];
    }
    return 0;
}

export struct event {
    ::action action = ::action::none;

    std::variant<std::monostate,
                 events::controller_button_down, events::controller_button_up,
                 events::joystick_axis,
                 events::mouse_move, events::mouse_scroll, events::mouse_button_down, events::mouse_button_up,
                 events::key_down, events::key_up,
                 events::cursor_move
                > data;

    template<typename T>
    bool is() const {
        return std::holds_alternative<T>(data);
    }

    template<typename T>
    T* get() {
        return std::get_if<T>(&data);
    }

    template<typename T>
    const T* get() const {
        return std::get_if<T>(&data);
    }

    template<typename T, typename Pred>
    bool test(Pred pred, bool default_value = false) const {
        if(auto* d = std::get_if<T>(&data)) {
            return pred(*d);
        }
        return default_value;
    }
};

export class event_receiver {
    public:
        virtual ~event_receiver() = default;
        virtual result on_event(const event&) {
            return result::unsupported;
        }
};

export class component {
    public:
        virtual ~component() = default;
        virtual void prerender(vk::CommandBuffer cmd, int frame, app::shell* xmb) {};
        virtual void render(dreamrender::gui_renderer& renderer, app::shell* xmb) = 0;
        virtual result tick(app::shell* xmb) { return result::success; }
        [[nodiscard]] virtual bool is_opaque() const { return true; }
        /*
         * True for an overlay that is part of the shell's own layout rather
         * than a panel floating over it -- the settings option list, which the
         * console draws *inside* the column it belongs to (§7.3c). The shell
         * fades itself out behind an ordinary overlay; behind an inline one it
         * stays up, and the menu dims the row the list belongs to and drops
         * its siblings' text instead.
         */
        [[nodiscard]] virtual bool is_inline() const { return false; }
        /*
         * Whether holding this action down should **auto-repeat** it.
         *
         * Directions always repeat, everywhere — that is the crossbar's own
         * behaviour and the shell handles it without asking. This is for the
         * rest, and it defaults to *no* because holding ✕ on a menu row must not
         * activate it over and over.
         *
         * The on-screen keyboard is the case that needs it: on the console,
         * holding a key types it repeatedly and holding Backspace deletes
         * repeatedly, both at the same 300 ms / 50 ms the crossbar uses
         * (docs/research/CLOCK-AND-REPEAT.md §8).
         */
        [[nodiscard]] virtual bool repeats(action /*a*/) const { return false; }
        /*
         * How long this overlay takes, coming and going. It arrives on the
         * shell's own easing, nearly all of it in the first 120 ms, and leaves in
         * a straight line: 172 ms, or ten of the console's frames.
         */
        [[nodiscard]] virtual std::chrono::milliseconds fade_duration(bool in) const {
            return std::chrono::milliseconds(in ? 300 : 172);
        }
        /*
         * A window arrives a tenth too large and settles, and leaves by growing
         * again as it fades. Read off the console's keyboard, both ways
         * (docs/ANIMATIONS.md).
         */
        [[nodiscard]] virtual bool is_window() const { return false; }
        /* How dark the shell goes behind it, 0 to 1. */
        [[nodiscard]] virtual float darkens() const { return 0.0f; }
        [[nodiscard]] virtual bool do_fade_in() const { return false; }
        [[nodiscard]] virtual bool do_fade_out() const { return false; }
        /*
         * How much of the shell to draw underneath this overlay, 0 to 1, or a
         * negative value to leave the shell's own fade in charge — which is the
         * default, and means the shell is hidden while an overlay is up.
         *
         * The boot splash uses it to have the crossbar drawn at full strength
         * under its black, so that black lifting *is* the cross-fade, rather
         * than the shell fading the menu in separately once the splash has
         * gone.
         */
        [[nodiscard]] virtual float shell_visibility() const { return -1.0f; }
        [[nodiscard]] virtual bool enable_cursor() const { return false; }
        /* True while this covers every pixel, so the background behind it is
         * neither decoded nor drawn. */
        [[nodiscard]] virtual bool covers_background() const { return false; }
    protected:
        void render_controller_buttons(app::shell* xmb, dreamrender::gui_renderer& renderer, std::span<const std::pair<::action, std::string_view>> buttons) const;
};

}

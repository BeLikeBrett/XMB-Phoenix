/* XMB Phoenix — game library service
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

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

export module phoenix.overlay;

/*
 * What makes the in-game XMB reachable: the gamepads, read below any window, and
 * a control socket. docs/research/PLAN.md S4 and S5.
 *
 * A layer surface over a game gets no pad input of its own, and the game does not
 * stop reading the pad because something is drawn over it. So the pads are read
 * here through evdev, whatever has focus, and taken away from everybody else
 * (EVIOCGRAB) for exactly as long as the overlay is up.
 */
export namespace overlay {

struct pad_event {
    enum class kind { button, axis };
    kind type = kind::button;
    int code = 0;    // SDL_GameControllerButton or SDL_GameControllerAxis
    int value = 0;   // 0/1 for a button, SDL's own range for an axis
};

enum class command { toggle, show, hide, quit };

class control {
    public:
        /* `wake` is called from the reader thread whenever there is something to
         * take. */
        explicit control(std::function<void()> wake);
        ~control();
        control(const control&) = delete;
        control& operator=(const control&) = delete;

        /* False when another overlay already owns the socket. */
        bool start();

        std::vector<command> take_commands();
        std::vector<pad_event> take_pad_events();

        /* The overlay went up or down. Up takes the pads; down gives them back
         * once every button is released, so the press that closed the overlay
         * does not land in the game. */
        void set_open(bool open);

    private:
        struct impl;
        std::unique_ptr<impl> self;
};

/* `xmb-phoenix ctl <word>`: sends one word to a running overlay and prints its
 * answer. Returns a process exit code. */
int send_command(const std::string& word);

}

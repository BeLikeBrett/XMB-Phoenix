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

#include <chrono>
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

enum class command { toggle, show, hide, quit, launched };

class control {
    public:
        /* `wake` is called from the reader thread whenever there is something to
         * take. */
        explicit control(std::function<void()> wake);
        ~control();
        control(const control&) = delete;
        control& operator=(const control&) = delete;

        /* False when another overlay already owns the socket. With `shell`, the pid
         * of the shell that started this one, it ends when that does. */
        bool start(int shell = 0);
        /* The game the last command::launched was about. */
        std::string launched_game();

        std::vector<command> take_commands();
        std::vector<pad_event> take_pad_events();

        /* The overlay went up or down. Up takes the pads; down gives them back
         * once every button is released, so the press that closed the overlay
         * does not land in the game. */
        void set_open(bool open);

        /* The pad as a mouse, for a game's launcher that knows nothing else, until
         * switched off. The PS button goes on opening the XMB. */
        void set_mouse(bool on);
        [[nodiscard]] bool mouse() const;

    private:
        struct impl;
        std::unique_ptr<impl> self;
};

/*
 * The shell's line to its overlay, held open for as long as something is true:
 *
 *   front          the shell itself is what is on screen. The PS button is then
 *                  passed to it instead of opening the overlay.
 *   steam store    Steam has been brought up for the store. The pad works Big
 *   steam start    Picture, or a dialog of Steam's while a game starts, and the
 *                  PS button comes back from it.
 *
 * Held open rather than switched on and off, so that a shell that dies does not
 * leave the pad taken.
 */
class link {
    public:
        ~link();
        /* An empty word lets go. */
        void hold(const std::string& word);
        /* The PS button has been pressed since the last time this was asked. */
        bool ps_pressed();
        /* Says one thing and does not wait for an answer. */
        static void tell(const std::string& words);
    private:
        int fd = -1;
        std::string held;
        std::chrono::steady_clock::time_point tried{};
};

/* `xmb-phoenix ctl <word>`: sends one word to a running overlay and prints its
 * answer. Returns a process exit code. */
int send_command(const std::string& word);

}

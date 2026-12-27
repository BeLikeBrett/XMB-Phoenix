/* XMB Phoenix — a controller as keyboard and mouse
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
#include <map>
#include <set>
#include <vector>

struct xcb_connection_t;

export module phoenix.pad_keys;

/*
 * A keyboard and a mouse worked by the controller, for windows that know nothing
 * else: Steam runs without its own controller handling, so that games hear the
 * pad and nobody in between, and this is how it is steered instead.
 *
 * Buttons and axes are SDL's (SDL_GameControllerButton, SDL_GameControllerAxis).
 */
export class pad_keys {
    public:
        enum class mode {
            off,
            big_picture,    // the keys Big Picture reads as controller buttons
            mouse,          // a pointer, for an ordinary window
        };

        pad_keys() = default;
        ~pad_keys();
        pad_keys(const pad_keys&) = delete;
        pad_keys& operator=(const pad_keys&) = delete;

        /* Lets go of everything held before changing. False outside the stage. */
        bool set_mode(mode m);
        [[nodiscard]] mode current() const { return now; }

        void button(int code, bool down);
        void axis(int code, int value);
        /* Moves the pointer and the wheel. Wants calling every few milliseconds
         * while `moving()`. */
        void tick();
        [[nodiscard]] bool moving() const;

    private:
        struct chord { int key = 0; int with = 0; };
        [[nodiscard]] chord key_for(int code) const;
        bool open();
        void send(int type, int code, int value);
        void press(int code, bool down);
        void direction(int stick, int code, bool on);

        mode now = mode::off;
        int fd = -1;                    // the tests' file instead of an X server
        xcb_connection_t* server = nullptr;
        std::map<int, chord> held;      // button -> what it pressed
        std::set<int> leaning;          // directions a stick is pushed in
        float x = 0.0f, y = 0.0f, scroll = 0.0f;
        float dx = 0.0f, dy = 0.0f, wheel = 0.0f;   // what did not make a whole step yet
        std::chrono::steady_clock::time_point last{};
};

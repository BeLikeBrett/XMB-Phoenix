/* XMB Phoenix — playing a film or a song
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

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module phoenix.playback;

/*
 * libmpv, and the one honest answer to "where are we".
 *
 * A jump in a large film takes a few tenths of a second, and presses come faster
 * than that. So only one jump is ever under way: what is asked for meanwhile
 * replaces what was asked for before, and `position()` is the place asked for from
 * the moment it is asked, not wherever the decoder happens to be.
 *
 * Pictures are drawn into plain memory on a thread of their own, so a stutter in
 * the film is not a stutter in the menus.
 */
export class playback {
    public:
        enum class event { none, loaded, ended, failed, finished };

        playback(std::vector<std::filesystem::path> files, std::size_t first, bool music, int width, int height);
        ~playback();
        playback(const playback&) = delete;
        playback& operator=(const playback&) = delete;

        /* What has happened since the last time, one at a time until `none`. */
        event next_event();
        [[nodiscard]] const std::string& error() const;

        [[nodiscard]] double position() const;
        [[nodiscard]] double duration() const;
        [[nodiscard]] bool paused() const;
        [[nodiscard]] std::size_t index() const;    // into the files it was given

        void pause(bool on);
        /* `rough` lands on the nearest picture that is quick to reach, for while the
         * place is still moving. The last call wins. */
        void seek(double to, bool rough = false);
        /* Another file, `by` places on in the order they are played in. */
        bool step(int by);
        [[nodiscard]] std::string coming_up() const;     // its path, or empty
        void shuffle(bool on);

        void volume(int percent);
        void set(const char* property, const std::string& value);
        [[nodiscard]] std::string get(const char* property) const;

        /* Swaps in the newest finished picture, RGBx. False if there is no new one. */
        bool take_picture(std::vector<std::uint8_t>& into);
    private:
        struct impl;
        std::unique_ptr<impl> self;
};

/* XMB Phoenix — pictures for photos, music and videos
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

/* A photo made small, a frame out of a video, the cover inside a song, and for a
 * folder the console's own folder with one of those laid in it: its window is
 * 4:3 for photos, square for music and 16:9 for videos (docs/MEDIA.md). */

module;

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

export module phoenix.app:media_art;

export namespace media_art {

enum class kind { photo, music, video };

/* What a video or a song says about itself; empty and 0 where it says nothing. */
struct facts {
    double seconds = 0.0;
    int width = 0, height = 0;
    double fps = 0.0;
    std::string video, audio, title, artist, album;
};
facts read_facts(const std::filesystem::path& path);

/* "4:05", "1:02:09" */
std::string time_text(double seconds);

/* One file's or folder's picture. Everything else in it is there once `done`. */
struct item {
    std::atomic<bool> done = false;
    std::filesystem::path picture;      // empty if there is none
    std::string note;                   // "12 Images", "4:05"
};
/* Made on a thread of its own, the latest asked for first. Letting go of the
 * pointer before its turn takes it off the list. */
std::shared_ptr<item> request(std::filesystem::path path, kind what, bool folder);

/* Change Icon: this frame from now on. Takes a moment, so not on the render thread. */
bool set_icon(const std::filesystem::path& video, double seconds);

/* Where one stopped in a video, in seconds; 0 to forget it. */
void remember_place(const std::filesystem::path& video, double seconds);
double place_in(const std::filesystem::path& video);

/* Small frames of one video, for Scene Search. */
struct scene {
    std::atomic<bool> done = false;
    double seconds = 0.0;
    int w = 0, h = 0;
    std::vector<std::uint8_t> pixels;   // RGBA; empty if it could not be read
};
class scene_reader {
    public:
        explicit scene_reader(std::filesystem::path video);
        ~scene_reader();
        /* The latest asked for first, as above. */
        std::shared_ptr<scene> request(double seconds);
    private:
        struct impl;
        std::shared_ptr<impl> self;
};

}

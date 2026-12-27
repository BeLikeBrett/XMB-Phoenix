/* XMB Phoenix — small pictures made on the processor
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

/* Game tiles, thumbnails and folder faces are put together from these, once, on
 * a thread of their own, and kept as files. Nothing here is for every frame. */

module;

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

export module phoenix.picture;

export namespace pictures {

/* Colour is multiplied by alpha throughout, so invisible pixels weigh nothing. */
struct picture {
    int w = 0;
    int h = 0;
    std::vector<float> px;

    picture() = default;
    picture(int w, int h) : w(w), h(h), px(static_cast<std::size_t>(w)*h*4, 0.0f) {}
    [[nodiscard]] bool empty() const { return px.empty(); }
    float* at(int x, int y) { return &px[(static_cast<std::size_t>(y)*w + x)*4]; }
    [[nodiscard]] const float* at(int x, int y) const { return &px[(static_cast<std::size_t>(y)*w + x)*4]; }
};

/* `side`: about how large it is wanted, longest side; 0 for as it is. The result
 * is still up to four times that, for resample() to finish. */
picture load(const std::filesystem::path& path, int side = 0);
picture load(std::span<const std::uint8_t> file, int side = 0);
bool save(const picture& p, const std::filesystem::path& path, bool jpeg);

/* The rectangle (x, y, cw, ch) of `in`, drawn at w by h. */
picture resample(const picture& in, float x, float y, float cw, float ch, int w, int h);
/* Fills w by h, cutting off whatever does not fit. */
picture cover(const picture& in, int w, int h);
/* Whole, no side longer than `side`. */
picture fit(const picture& in, int side);
picture upright(picture in, int orientation);
void draw_over(picture& on, const picture& p, int left, int top);
/* Three box passes over one channel, which is as good as a gaussian. */
void blur(std::vector<float>& a, int w, int h, int r);

}

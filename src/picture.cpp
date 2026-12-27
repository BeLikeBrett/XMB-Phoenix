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

module;

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

module phoenix.picture;

import sdl2;

namespace pictures {

namespace {

/* Averages whole blocks, so that a 50 megapixel photo never becomes floats. */
picture from_surface(const sdl::unique_surface& raw, int side) {
    if(!raw) {
        return {};
    }
    const sdl::unique_surface s{sdl::ConvertSurfaceFormat(raw.get(), sdl::PixelFormatEnumVales::RGBA32, 0)};
    if(!s || s->w <= 0 || s->h <= 0) {
        return {};
    }
    const int k = side > 0 ? std::max(1, std::max(s->w, s->h)/(2*side)) : 1;
    picture out(std::max(1, s->w/k), std::max(1, s->h/k));
    const float share = 1.0f/static_cast<float>(k*k*255);
    for(int y = 0; y < out.h*k && y < s->h; y++) {
        const auto* in = static_cast<const std::uint8_t*>(s->pixels) + static_cast<std::ptrdiff_t>(y)*s->pitch;
        float* row = out.at(0, y/k);
        for(int x = 0; x < out.w*k && x < s->w; x++, in += 4) {
            float* to = row + static_cast<std::ptrdiff_t>(x/k)*4;
            const float a = static_cast<float>(in[3])*share;
            for(int c = 0; c < 3; c++) {
                to[c] += static_cast<float>(in[c])/255.0f*a;
            }
            to[3] += a;
        }
    }
    return out;
}

}

picture load(const std::filesystem::path& path, int side) {
    if(path.empty()) {
        return {};
    }
    return from_surface(sdl::unique_surface{sdl::image::Load(path.string().c_str())}, side);
}

picture load(std::span<const std::uint8_t> file, int side) {
    const sdl::unique_rwops in{sdl::RWFromConstMem(file.data(), static_cast<int>(file.size()))};
    return from_surface(sdl::unique_surface{sdl::image::LoadTyped_RW(in.get(), 0, nullptr)}, side);
}

bool save(const picture& p, const std::filesystem::path& path, bool jpeg) {
    const sdl::unique_surface s{sdl::CreateRGBSurfaceWithFormat(0, p.w, p.h, 32, sdl::PixelFormatEnumVales::RGBA32)};
    if(!s) {
        return false;
    }
    for(int y = 0; y < p.h; y++) {
        auto* to = static_cast<std::uint8_t*>(s->pixels) + static_cast<std::ptrdiff_t>(y)*s->pitch;
        const float* in = p.at(0, y);
        for(int x = 0; x < p.w; x++, in += 4, to += 4) {
            const float a = std::clamp(in[3], 0.0f, 1.0f);
            for(int c = 0; c < 3; c++) {
                const float v = a > 0.0f ? in[c]/a : 0.0f;
                to[c] = static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f)*255.0f));
            }
            to[3] = static_cast<std::uint8_t>(std::lround(a*255.0f));
        }
    }
    /* Under another name first, or a crash half way leaves a torn picture. */
    auto temp = path;
    temp += ".part";
    const auto name = temp.string();
    const int rc = jpeg ? sdl::image::SaveJPG(s.get(), name.c_str(), 93)
                        : sdl::image::SavePNG(s.get(), name.c_str());
    std::error_code ec;
    if(rc != 0) {
        std::filesystem::remove(temp, ec);
        return false;
    }
    std::filesystem::rename(temp, path, ec);
    return !ec;
}

namespace {

struct weights {
    int first = 0;
    std::vector<float> w;
};

/* Lanczos, widened when shrinking so that every source pixel counts. */
std::vector<weights> plan(int from, int to, float start, float length) {
    const float step = length/static_cast<float>(to);
    const float scale = std::max(1.0f, step);
    const float reach = 3.0f*scale;
    const auto sinc = [](float x) {
        if(std::abs(x) < 1e-5f) { return 1.0f; }
        x *= 3.14159265f;
        return std::sin(x)/x;
    };
    std::vector<weights> out(static_cast<std::size_t>(to));
    for(int i = 0; i < to; i++) {
        const float centre = start + (static_cast<float>(i) + 0.5f)*step - 0.5f;
        const int lo = std::max(0, static_cast<int>(std::ceil(centre - reach)));
        const int hi = std::min(from - 1, static_cast<int>(std::floor(centre + reach)));
        auto& o = out[static_cast<std::size_t>(i)];
        o.first = std::min(lo, from - 1);
        float sum = 0.0f;
        for(int s = o.first; s <= std::max(hi, o.first); s++) {
            const float x = (static_cast<float>(s) - centre)/scale;
            const float v = std::abs(x) < 3.0f ? sinc(x)*sinc(x/3.0f) : 0.0f;
            o.w.push_back(v);
            sum += v;
        }
        if(std::abs(sum) < 1e-6f) {
            o.w.assign(1, 1.0f);
            sum = 1.0f;
        }
        for(auto& v : o.w) { v /= sum; }
    }
    return out;
}

}

picture resample(const picture& in, float x, float y, float cw, float ch, int w, int h) {
    const auto across = plan(in.w, w, x, cw);
    const auto down = plan(in.h, h, y, ch);
    picture mid(w, in.h);
    for(int r = 0; r < in.h; r++) {
        for(int i = 0; i < w; i++) {
            const auto& k = across[static_cast<std::size_t>(i)];
            float* to = mid.at(i, r);
            const float* from = in.at(k.first, r);
            for(const float v : k.w) {
                for(int c = 0; c < 4; c++) { to[c] += from[c]*v; }
                from += 4;
            }
        }
    }
    picture out(w, h);
    for(int r = 0; r < h; r++) {
        const auto& k = down[static_cast<std::size_t>(r)];
        for(std::size_t n = 0; n < k.w.size(); n++) {
            const float* from = mid.at(0, k.first + static_cast<int>(n));
            float* to = out.at(0, r);
            for(int i = 0; i < w*4; i++) { to[i] += from[i]*k.w[n]; }
        }
    }
    /* Lanczos rings; keep it inside what a pixel can hold. */
    for(std::size_t i = 0; i < out.px.size(); i += 4) {
        out.px[i + 3] = std::clamp(out.px[i + 3], 0.0f, 1.0f);
        for(int c = 0; c < 3; c++) {
            out.px[i + c] = std::clamp(out.px[i + c], 0.0f, out.px[i + 3]);
        }
    }
    return out;
}

picture cover(const picture& in, int w, int h) {
    const float want = static_cast<float>(w)/static_cast<float>(h);
    float cw = static_cast<float>(in.w);
    float ch = static_cast<float>(in.h);
    if(cw/ch > want) { cw = ch*want; } else { ch = cw/want; }
    return resample(in, (static_cast<float>(in.w) - cw)/2.0f, (static_cast<float>(in.h) - ch)/2.0f, cw, ch, w, h);
}

void draw_over(picture& on, const picture& p, int left, int top) {
    for(int y = std::max(0, -top); y < p.h && y + top < on.h; y++) {
        for(int x = std::max(0, -left); x < p.w && x + left < on.w; x++) {
            const float* from = p.at(x, y);
            float* to = on.at(x + left, y + top);
            for(int c = 0; c < 4; c++) { to[c] = from[c] + to[c]*(1.0f - from[3]); }
        }
    }
}

void blur(std::vector<float>& a, int w, int h, int r) {
    std::vector<float> line(static_cast<std::size_t>(std::max(w, h)));
    const auto pass = [&](std::size_t start, std::size_t stride, int n) {
        for(int i = 0; i < n; i++) { line[static_cast<std::size_t>(i)] = a[start + static_cast<std::size_t>(i)*stride]; }
        float sum = 0.0f;
        for(int i = -r; i <= r; i++) { sum += i >= 0 && i < n ? line[static_cast<std::size_t>(i)] : 0.0f; }
        for(int i = 0; i < n; i++) {
            a[start + static_cast<std::size_t>(i)*stride] = sum/static_cast<float>(2*r + 1);
            sum += i + r + 1 < n ? line[static_cast<std::size_t>(i + r + 1)] : 0.0f;
            sum -= i - r >= 0 ? line[static_cast<std::size_t>(i - r)] : 0.0f;
        }
    };
    for(int k = 0; k < 3; k++) {
        for(int y = 0; y < h; y++) { pass(static_cast<std::size_t>(y)*w, 1, w); }
        for(int x = 0; x < w; x++) { pass(static_cast<std::size_t>(x), static_cast<std::size_t>(w), h); }
    }
}

/* How a camera held some other way asks for it to be turned: Exif's 1 to 8. */
picture upright(picture in, int orientation) {
    if(orientation < 2 || orientation > 8 || in.empty()) {
        return in;
    }
    const bool swapped = orientation >= 5;
    picture out(swapped ? in.h : in.w, swapped ? in.w : in.h);
    for(int y = 0; y < in.h; y++) {
        for(int x = 0; x < in.w; x++) {
            const int rx = in.w - 1 - x, ry = in.h - 1 - y;
            int tx = x, ty = y;
            switch(orientation) {
                case 2: tx = rx; break;
                case 3: tx = rx; ty = ry; break;
                case 4: ty = ry; break;
                case 5: tx = y; ty = x; break;
                case 6: tx = ry; ty = x; break;
                case 7: tx = ry; ty = rx; break;
                default: tx = y; ty = rx; break;
            }
            std::copy_n(in.at(x, y), 4, out.at(tx, ty));
        }
    }
    return out;
}

picture fit(const picture& in, int side) {
    const float k = static_cast<float>(side)/static_cast<float>(std::max(in.w, in.h));
    if(k >= 1.0f) {
        return in;
    }
    const auto size = [k](int v) { return std::max(1, static_cast<int>(std::lround(static_cast<float>(v)*k))); };
    return resample(in, 0.0f, 0.0f, static_cast<float>(in.w), static_cast<float>(in.h), size(in.w), size(in.h));
}

}

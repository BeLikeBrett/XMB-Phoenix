/* XMB Phoenix — game tiles and backdrops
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

/*
 * A PS3 title brings two pictures: ICON0, a 320x176 tile with its logo set
 * large over its art, and PIC1, the full-screen backdrop. No launcher ships an
 * ICON0, but Steam ships the two things one is made of — the hero art and the
 * logo on its own — so the tile is put together here, once, and kept.
 */

module;

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include <sys/wait.h>

module phoenix.library;

import spdlog;
import phoenix.picture;

namespace library {

using namespace pictures;

namespace {

/* Twice ICON0's own size: native on a 4K screen, sharp below it. */
constexpr int tile_w = 640;
constexpr int tile_h = 352;
/* Bump when the look of a tile changes, so the kept ones are made again. */
constexpr int tile_version = 1;

/* The logo's own box: Steam pads some of them out to a fixed canvas. */
picture trim(const picture& in) {
    int x0 = in.w, y0 = in.h, x1 = -1, y1 = -1;
    for(int y = 0; y < in.h; y++) {
        for(int x = 0; x < in.w; x++) {
            if(in.at(x, y)[3] > 0.06f) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
        }
    }
    if(x1 < x0) {
        return {};
    }
    picture out(x1 - x0 + 1, y1 - y0 + 1);
    for(int y = 0; y < out.h; y++) {
        std::copy_n(in.at(x0, y0 + y), static_cast<std::size_t>(out.w)*4, out.at(0, y));
    }
    return out;
}

/* Hero art with the logo set over it, which is what an ICON0 is. */
picture compose(const picture& hero, const picture& logo) {
    auto tile = cover(hero, tile_w, tile_h);

    /* Every logo gets about the same amount of tile, whatever its shape, so a
     * long thin one is not dwarfed by a square one. */
    const float shape = static_cast<float>(logo.w)/static_cast<float>(logo.h);
    float w = std::sqrt(0.26f*tile_w*tile_h*shape);
    float h = w/shape;
    const float k = std::min({1.0f, 0.84f*tile_w/w, 0.62f*tile_h/h});
    const int lw = std::max(1, static_cast<int>(std::lround(w*k)));
    const int lh = std::max(1, static_cast<int>(std::lround(h*k)));
    const auto mark = resample(logo, 0.0f, 0.0f, static_cast<float>(logo.w), static_cast<float>(logo.h), lw, lh);
    const int left = (tile_w - lw)/2;
    const int top = static_cast<float>(lh) < 0.4f*tile_h
        ? static_cast<int>(std::lround(0.90f*tile_h)) - lh
        : static_cast<int>(std::lround(0.62f*static_cast<float>(tile_h - lh)));

    /* A soft shadow under it, or a pale logo is lost on pale art. */
    std::vector<float> shade(static_cast<std::size_t>(tile_w)*tile_h, 0.0f);
    for(int y = 0; y < lh; y++) {
        for(int x = 0; x < lw; x++) {
            shade[static_cast<std::size_t>(top + y)*tile_w + left + x] = mark.at(x, y)[3];
        }
    }
    blur(shade, tile_w, tile_h, 13);
    for(std::size_t i = 0; i < shade.size(); i++) {
        for(int c = 0; c < 3; c++) { tile.px[i*4 + c] *= 1.0f - 0.75f*shade[i]; }
    }
    draw_over(tile, mark, left, top);
    return tile;
}

/* For a title with one flat picture: that picture whole, on a blurred and
 * darkened copy of itself, so the tile keeps its shape and loses no lettering. */
picture frame(const picture& art) {
    const float shape = static_cast<float>(art.w)/static_cast<float>(art.h);
    if(shape > 1.6f && shape < 2.0f) {
        return cover(art, tile_w, tile_h);
    }
    const auto small = cover(art, tile_w/16, tile_h/16);
    auto tile = resample(small, 0.0f, 0.0f, static_cast<float>(small.w), static_cast<float>(small.h), tile_w, tile_h);
    for(std::size_t i = 0; i < tile.px.size(); i += 4) {
        for(int c = 0; c < 3; c++) { tile.px[i + c] *= 0.45f; }
        tile.px[i + 3] = 1.0f;
    }
    const float k = std::min(static_cast<float>(tile_w)/static_cast<float>(art.w), static_cast<float>(tile_h)/static_cast<float>(art.h));
    const int w = std::max(1, static_cast<int>(std::lround(static_cast<float>(art.w)*k)));
    const int h = std::max(1, static_cast<int>(std::lround(static_cast<float>(art.h)*k)));
    draw_over(tile, resample(art, 0.0f, 0.0f, static_cast<float>(art.w), static_cast<float>(art.h), w, h),
        (tile_w - w)/2, (tile_h - h)/2);
    return tile;
}

/* How bright the backdrop is where the menu's type lands on it, 0 to 1. */
float lightness(const picture& art) {
    const auto p = cover(art, 64, 36);
    float sum = 0.0f;
    int n = 0;
    for(int y = 4; y < 30; y++) {
        for(int x = 8; x < 44; x++, n++) {
            const float* v = p.at(x, y);
            sum += 0.2126f*v[0] + 0.7152f*v[1] + 0.0722f*v[2];
        }
    }
    return sum/static_cast<float>(n);
}

std::string stamp(const std::filesystem::path& path) {
    std::error_code ec;
    const auto when = std::filesystem::last_write_time(path, ec);
    return path.string() + "@" + std::to_string(ec ? 0 : when.time_since_epoch().count());
}

std::string safe_name(const std::string& id) {
    std::string out = id;
    for(auto& c : out) {
        if(!std::isalnum(static_cast<unsigned char>(c)) && c != '-') { c = '_'; }
    }
    return out;
}

/* Where Steam keeps an asset names where its store keeps the same one:
 * librarycache/<appid>/[<hash>/]library_hero.jpg. Empty for anything else. */
std::string double_size_url(const std::filesystem::path& hero) {
    if(hero.filename() != "library_hero.jpg") {
        return {};
    }
    const auto all = [](const std::string& s, auto test) {
        return !s.empty() && std::ranges::all_of(s, [&](unsigned char c) { return test(c); });
    };
    const auto digits = [](unsigned char c) { return std::isdigit(c) != 0; };
    const auto hex = [](unsigned char c) { return std::isxdigit(c) != 0; };
    auto folder = hero.parent_path();
    std::string tail;
    if(const auto hash = folder.filename().string(); hash.size() == 40 && all(hash, hex)) {
        tail = hash + "/";
        folder = folder.parent_path();
    }
    const auto app = folder.filename().string();
    if(!all(app, digits) || folder.parent_path().filename() != "librarycache") {
        return {};
    }
    return "https://shared.steamstatic.com/store_item_assets/steam/apps/" + app + "/" + tail + "library_hero_2x.jpg";
}

std::filesystem::path large_backdrop(const game& g) {
    return art_cache_dir() / std::format("hero_{}_{:016x}.jpg", safe_name(g.id),
        std::hash<std::string>{}(double_size_url(g.hero)));
}

}

void prepare_art(std::vector<game>& games, const std::vector<game>& previous) {
    const auto dir = art_cache_dir();
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);

    std::unordered_map<std::string, const game*> before;
    for(const auto& g : previous) {
        before[g.id] = &g;
    }

    int made = 0;
    for(auto& g : games) {
        /* Your own picture, named after the console's and used as it is. */
        for(const char* name : {"ICON0.png", "ICON0.PNG", "ICON0.jpg", "ICON0.jpeg"}) {
            if(auto own = game_config_dir(g.id) / name; std::filesystem::is_regular_file(own, ec)) {
                g.tile = std::move(own);
                break;
            }
        }

        const bool both = !g.hero.empty() && !g.logo.empty();
        const auto& flat = g.banner.empty() ? g.cover : g.banner;
        if(g.tile.empty() && (both || !flat.empty())) {
            const auto from = both ? stamp(g.hero) + "|" + stamp(g.logo) : stamp(flat);
            const auto prefix = "tile_" + safe_name(g.id) + "_";
            const auto path = dir / std::format("{}{:016x}.png", prefix,
                std::hash<std::string>{}(from + "#" + std::to_string(tile_version)));
            if(std::filesystem::is_regular_file(path, ec)) {
                g.tile = path;
            } else {
                picture tile;
                if(both) {
                    const auto hero = load(g.hero);
                    const auto logo = trim(load(g.logo));
                    if(!hero.empty() && !logo.empty()) {
                        tile = compose(hero, logo);
                    }
                }
                if(tile.empty()) {
                    if(const auto art = load(flat); !art.empty()) {
                        tile = frame(art);
                    }
                }
                if(!tile.empty()) {
                    /* Tiles made from art this title no longer has. */
                    std::vector<std::filesystem::path> stale;
                    for(const auto& f : std::filesystem::directory_iterator(dir, ec)) {
                        if(f.path().filename().string().starts_with(prefix)) {
                            stale.push_back(f.path());
                        }
                    }
                    if(save(tile, path, false)) {
                        for(const auto& f : stale) { std::filesystem::remove(f, ec); }
                        g.tile = path;
                        made++;
                    }
                }
            }
        }

        if(const auto large = large_backdrop(g);
            !double_size_url(g.hero).empty() && std::filesystem::is_regular_file(large, ec))
        {
            g.hero = large;
        }
        if(!g.hero.empty()) {
            const auto it = before.find(g.id);
            if(it != before.end() && it->second->hero == g.hero && it->second->hero_light >= 0.0f) {
                g.hero_light = it->second->hero_light;
            } else if(const auto art = load(g.hero); !art.empty()) {
                g.hero_light = lightness(art);
            }
        }
    }
    if(made > 0) {
        spdlog::info("Library: made {} game tile(s)", made);
    }
}

bool fetch_backdrops(std::vector<game>& games, const std::atomic<bool>& stop) {
    if(const char* off = std::getenv("PHOENIX_NO_ART_DOWNLOAD"); off && *off && std::string_view{off} != "0") {
        return false;
    }
    bool changed = false;
    for(auto& g : games) {
        const auto url = double_size_url(g.hero);
        if(stop) {
            break;
        }
        if(url.empty()) {
            continue;
        }
        const auto path = large_backdrop(g);
        auto missing = path;
        missing.replace_extension(".missing");
        std::error_code ec;
        if(std::filesystem::exists(missing, ec)) {
            continue;
        }

        auto temp = path;
        temp += ".download";
        const std::string command = "curl -sSL --fail --max-time 8 -o '" + temp.string() + "' '" + url + "' 2>/dev/null";
        const int raw = std::system(command.c_str());
        const int code = WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;
        if(code == 0) {
            /* Only what a 16:9 screen shows of it is kept: the sides are cut off
             * at draw time anyway, and it is a third of the memory. */
            if(const auto art = load(temp); !art.empty()) {
                const int w = std::min(art.w, static_cast<int>(std::lround(static_cast<double>(art.h)*16.0/9.0)));
                picture cut(w, art.h);
                for(int y = 0; y < art.h; y++) {
                    std::copy_n(art.at((art.w - w)/2, y), static_cast<std::size_t>(w)*4, cut.at(0, y));
                }
                if(save(cut, path, true)) {
                    g.hero = path;
                    changed = true;
                }
            }
        } else if(code == 22) {
            /* The store said there is none, as against not being reachable. */
            std::ofstream{missing};
        }
        std::filesystem::remove(temp, ec);
    }
    return changed;
}

}

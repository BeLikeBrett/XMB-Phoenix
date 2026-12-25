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

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <sys/wait.h>

#include <nlohmann/json.hpp>

module phoenix.library;

import spdlog;

namespace library {

namespace {

std::filesystem::path env_path(const char* name) {
    if(const char* value = std::getenv(name); value && *value) {
        return value;
    }
    return {};
}

std::filesystem::path home_dir() {
    if(auto home = env_path("HOME"); !home.empty()) {
        return home;
    }
    return std::filesystem::current_path();
}

std::string to_lower(std::string_view s) {
    std::string out(s);
    std::ranges::transform(out, out.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

/* ------------------------------------------------------------------------
 * Text VDF (Valve Data Format)
 *
 * Both libraryfolders.vdf and appmanifest_*.acf are this format: quoted keys,
 * either a quoted value or a nested { } block. Keys are stored lower-cased
 * because Valve is inconsistent about case ("appid" but "LastPlayed").
 * ---------------------------------------------------------------------- */

struct vdf_node {
    std::map<std::string, std::string> values;
    std::map<std::string, vdf_node> children;

    const std::string* value(std::string_view key) const {
        auto it = values.find(to_lower(key));
        return it == values.end() ? nullptr : &it->second;
    }
    const vdf_node* child(std::string_view key) const {
        auto it = children.find(to_lower(key));
        return it == children.end() ? nullptr : &it->second;
    }
};

class vdf_parser {
public:
    explicit vdf_parser(std::string_view text) : text(text) {}

    /* Returns the root node. Tolerant: on malformed input it returns whatever
     * it parsed rather than throwing, because a single bad manifest should not
     * take out the library. */
    vdf_node parse() {
        vdf_node root;
        parse_into(root, 0);
        return root;
    }

private:
    std::string_view text;
    std::size_t pos = 0;

    void skip_whitespace_and_comments() {
        while(pos < text.size()) {
            char c = text[pos];
            if(c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                pos++;
            } else if(c == '/' && pos + 1 < text.size() && text[pos + 1] == '/') {
                while(pos < text.size() && text[pos] != '\n') {
                    pos++;
                }
            } else {
                return;
            }
        }
    }

    /* Reads a quoted token, honouring backslash escapes. */
    bool read_string(std::string& out) {
        if(pos >= text.size() || text[pos] != '"') {
            return false;
        }
        pos++;
        out.clear();
        while(pos < text.size()) {
            char c = text[pos++];
            if(c == '\\' && pos < text.size()) {
                char esc = text[pos++];
                switch(esc) {
                    case 'n': out.push_back('\n'); break;
                    case 't': out.push_back('\t'); break;
                    default:  out.push_back(esc);  break;
                }
            } else if(c == '"') {
                return true;
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    void parse_into(vdf_node& node, int depth) {
        /* Guard against a pathological or hostile file recursing us to death. */
        if(depth > 32) {
            return;
        }
        std::string key;
        while(true) {
            skip_whitespace_and_comments();
            if(pos >= text.size()) {
                return;
            }
            if(text[pos] == '}') {
                pos++;
                return;
            }
            if(!read_string(key)) {
                /* Unexpected token: give up on this level rather than spin. */
                pos++;
                continue;
            }
            skip_whitespace_and_comments();
            if(pos >= text.size()) {
                return;
            }
            if(text[pos] == '{') {
                pos++;
                vdf_node child;
                parse_into(child, depth + 1);
                node.children[to_lower(key)] = std::move(child);
            } else {
                std::string value;
                if(read_string(value)) {
                    node.values[to_lower(key)] = std::move(value);
                }
            }
        }
    }
};

vdf_node parse_vdf_file(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if(!file.is_open()) {
        return {};
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    std::string text = buffer.str();
    return vdf_parser(text).parse();
}

template<typename T>
T to_number(const std::string* s, T fallback = 0) {
    if(!s || s->empty()) {
        return fallback;
    }
    T out{};
    auto result = std::from_chars(s->data(), s->data() + s->size(), out);
    return result.ec == std::errc{} ? out : fallback;
}

/* ------------------------------------------------------------------------
 * Steam
 * ---------------------------------------------------------------------- */

std::filesystem::path steam_root() {
    std::error_code ec;
    const std::array<std::filesystem::path, 3> candidates{
        home_dir() / ".steam" / "steam",
        home_dir() / ".local" / "share" / "Steam",
        home_dir() / ".var" / "app" / "com.valvesoftware.Steam" / ".local" / "share" / "Steam",
    };
    for(const auto& candidate : candidates) {
        if(std::filesystem::exists(candidate / "steamapps", ec)) {
            return candidate;
        }
    }
    return {};
}

/*
 * Steam's own tooling and redistributables live in steamapps next to real
 * games. None of them are launchable titles.
 */
bool is_steam_non_game(std::uint64_t appid, std::string_view name) {
    static const std::unordered_set<std::uint64_t> blocked{
        228980,  // Steamworks Common Redistributables
        1070560, // Steam Linux Runtime 1.0 (scout)
        1391110, // Steam Linux Runtime 2.0 (soldier)
        1628350, // Steam Linux Runtime 3.0 (sniper)
        1493710, // Proton Experimental
        2180100, // Proton Hotfix
    };
    if(blocked.contains(appid)) {
        return true;
    }
    auto lower = to_lower(name);
    return lower.starts_with("proton ")
        || lower.starts_with("steam linux runtime")
        || lower.starts_with("steamworks common");
}

/*
 * Fetches cover art Steam never cached locally.
 *
 * Steam only populates appcache/librarycache for games it has actually
 * displayed in the library UI, so a large fraction of installed games have no
 * local art at all (24 of 45 on the machine this was written for). The public
 * store CDN serves the same images with no API key and no account, so this
 * fills the gap and caches the result forever.
 *
 * Shelling out to curl rather than linking libcurl keeps the dependency list
 * where it is; the library service already shells out to lutris. Set
 * PHOENIX_NO_ART_DOWNLOAD=1 to keep the scan strictly offline.
 *
 * A ".missing" marker is written when the CDN has nothing, so a game with
 * genuinely no art costs one request ever rather than one per scan.
 */
bool fetch_steam_art(std::uint64_t appid, std::filesystem::path& out) {
    static const bool disabled = [] {
        const char* value = std::getenv("PHOENIX_NO_ART_DOWNLOAD");
        return value && *value && std::string_view{value} != "0";
    }();

    std::error_code ec;
    auto dir = art_cache_dir();
    auto cached = dir / ("steam_" + std::to_string(appid) + ".jpg");
    auto missing = dir / ("steam_" + std::to_string(appid) + ".missing");

    if(std::filesystem::exists(cached, ec)) {
        out = cached;
        return true;
    }
    if(disabled || std::filesystem::exists(missing, ec)) {
        return false;
    }

    std::filesystem::create_directories(dir, ec);

    auto temp = cached;
    temp += ".part";
    auto url = "https://cdn.cloudflare.steamstatic.com/steam/apps/"
        + std::to_string(appid) + "/library_600x900.jpg";

    /* --fail so a 404 is a non-zero exit rather than a saved error page. */
    std::string command = "curl -sSL --fail --max-time 15 -o '" + temp.string()
        + "' '" + url + "' 2>/dev/null";

    int raw = std::system(command.c_str());
    int exit_code = WIFEXITED(raw) ? WEXITSTATUS(raw) : -1;

    if(exit_code == 0 && std::filesystem::exists(temp, ec)
        && std::filesystem::file_size(temp, ec) > 0)
    {
        std::filesystem::rename(temp, cached, ec);
        if(!ec) {
            spdlog::debug("Library: fetched cover art for Steam app {}", appid);
            out = cached;
            return true;
        }
    }

    std::filesystem::remove(temp, ec);

    /*
     * Only remember "this game has no art" when the CDN actually said so.
     * curl's exit 22 is an HTTP error (with --fail), i.e. a real 404; anything
     * else is a timeout, DNS failure or offline machine. Marking those as
     * permanently missing would mean one bad network moment costs a game its
     * cover art forever.
     */
    if(exit_code == 22) {
        std::ofstream marker(missing);
    } else {
        spdlog::debug("Library: could not reach the art CDN for Steam app {} (curl exit {}), will retry later",
            appid, exit_code);
    }
    return false;
}

/*
 * Artwork, best first. Everything here is already on disk — Steam populates
 * appcache/librarycache for games it has shown in the library. Games that have
 * never been displayed may have nothing, which is why callers must tolerate an
 * empty path.
 *
 * Note this is the newer per-appid directory layout. The old flat
 * "<appid>_library_600x900.jpg" naming is checked as a fallback for anything
 * left over from an older client.
 */
void resolve_steam_art(const std::filesystem::path& root, std::uint64_t appid, game& g) {
    std::error_code ec;
    auto cache = root / "appcache" / "librarycache";
    auto dir = cache / std::to_string(appid);

    const auto pick = [&](std::filesystem::path candidate) -> std::filesystem::path {
        return std::filesystem::exists(candidate, ec) ? candidate : std::filesystem::path{};
    };

    /*
     * Steam has moved this twice. The oldest layout is a flat
     * `librarycache/<appid>_header.jpg`; then it became
     * `librarycache/<appid>/header.jpg`; and the current client nests art one
     * level deeper still, under a per-asset hash:
     *
     *     librarycache/<appid>/<40-hex-hash>/library_header.jpg
     *
     * Only the first two were being checked, so on this machine every title
     * Steam had re-cached came back with no banner at all and fell through to
     * portrait art. Rather than keep bolting on paths, look one level down for
     * a known filename -- the directories are one per asset and tiny.
     */
    const auto find_nested = [&](std::string_view name) -> std::filesystem::path {
        if(!std::filesystem::is_directory(dir, ec)) {
            return {};
        }
        for(const auto& sub : std::filesystem::directory_iterator(dir, ec)) {
            if(!sub.is_directory()) {
                continue;
            }
            auto candidate = sub.path() / name;
            if(std::filesystem::exists(candidate, ec)) {
                return candidate;
            }
        }
        return {};
    };

    g.cover = pick(dir / "library_600x900.jpg");
    if(g.cover.empty()) {
        g.cover = pick(cache / (std::to_string(appid) + "_library_600x900.jpg"));
    }
    if(g.cover.empty()) {
        g.cover = find_nested("library_capsule.jpg");
    }

    /*
     * **The backdrop, kept separate from the tile.** `library_hero.jpg` is the
     * PS3's `PIC1.PNG` in all but name — the image the console throws behind the
     * whole screen while a title is highlighted. It used to be reachable only as
     * a last-resort *tile*, which is the wrong job for a 1920x620 image; now it
     * has its own field and the tile fallback is below.
     */
    g.hero = find_nested("library_hero.jpg");
    if(g.hero.empty()) {
        g.hero = pick(dir / "library_hero.jpg");
    }
    if(g.hero.empty()) {
        g.hero = pick(cache / (std::to_string(appid) + "_library_hero.jpg"));
    }

    g.logo = find_nested("logo.png");
    if(g.logo.empty()) {
        g.logo = pick(dir / "logo.png");
    }

    /* library_header.jpg is 460x215 -- the closest thing a Steam title has to a
     * PS3 ICON0, which is 320x176. library_hero is 1920x620 and far too wide to
     * read as a game tile, so it stays the last resort it always was. */
    g.banner = find_nested("library_header.jpg");
    if(g.banner.empty()) {
        g.banner = pick(dir / "header.jpg");
    }
    if(g.banner.empty()) {
        g.banner = pick(cache / (std::to_string(appid) + "_header.jpg"));
    }
    if(g.banner.empty()) {
        g.banner = find_nested("header.jpg");
    }
    if(g.banner.empty()) {
        g.banner = pick(dir / "library_hero.jpg");
    }

    /* Nothing local — try the store CDN, which has proper portrait art. */
    if(g.cover.empty()) {
        std::filesystem::path fetched;
        if(fetch_steam_art(appid, fetched)) {
            g.cover = std::move(fetched);
        }
    }

    /* Still nothing: better a wide banner than a blank row. */
    if(g.cover.empty()) {
        g.cover = g.banner;
    }
    if(g.cover.empty()) {
        g.cover = pick(dir / "logo.png");
    }
}

}

std::filesystem::path art_cache_dir() {
    auto base = env_path("XDG_CACHE_HOME");
    if(base.empty()) {
        base = home_dir() / ".cache";
    }
    return base / "xmb-phoenix" / "art";
}

std::string_view source_name(source s) {
    switch(s) {
        case source::steam:  return "steam";
        case source::lutris: return "lutris";
        case source::heroic: return "heroic";
        default:             return "unknown";
    }
}

std::vector<game> scan_steam() {
    std::vector<game> games;
    std::error_code ec;

    auto root = steam_root();
    if(root.empty()) {
        spdlog::debug("Library: no Steam installation found");
        return games;
    }

    /*
     * Every library folder, including the root one.
     *
     * Paths are canonicalised before de-duplication: ~/.steam/steam is a
     * symlink to ~/.local/share/Steam and libraryfolders.vdf names the latter,
     * so comparing the strings would scan the same steamapps directory twice
     * and list every game in it twice.
     */
    std::vector<std::filesystem::path> libraries;
    const auto add_library = [&](std::filesystem::path path) {
        std::error_code canon_ec;
        auto canonical = std::filesystem::weakly_canonical(path, canon_ec);
        if(canon_ec) {
            canonical = std::move(path);
        }
        if(std::ranges::find(libraries, canonical) == libraries.end()) {
            libraries.push_back(std::move(canonical));
        }
    };

    add_library(root);
    auto folders = parse_vdf_file(root / "steamapps" / "libraryfolders.vdf");
    const auto* list = folders.child("libraryfolders");
    /* Newer clients drop the wrapper object and list folders at the root. */
    const auto& entries = list ? list->children : folders.children;
    for(const auto& [key, entry] : entries) {
        if(const auto* path = entry.value("path")) {
            add_library(std::filesystem::path{*path});
        }
    }

    for(const auto& library : libraries) {
        auto steamapps = library / "steamapps";
        if(!std::filesystem::is_directory(steamapps, ec)) {
            continue;
        }

        for(const auto& file : std::filesystem::directory_iterator(steamapps, ec)) {
            auto name = file.path().filename().string();
            if(!name.starts_with("appmanifest_") || file.path().extension() != ".acf") {
                continue;
            }

            auto manifest = parse_vdf_file(file.path());
            const auto* state = manifest.child("AppState");
            if(!state) {
                spdlog::warn("Library: {} has no AppState block, skipping", name);
                continue;
            }

            auto appid = to_number<std::uint64_t>(state->value("appid"));
            const auto* title = state->value("name");
            if(appid == 0 || !title || title->empty()) {
                continue;
            }
            if(is_steam_non_game(appid, *title)) {
                continue;
            }

            /* Bit 2 of StateFlags is StateFullyInstalled. Anything else is a
             * partial download and not launchable yet. */
            auto flags = to_number<std::uint64_t>(state->value("StateFlags"));
            if((flags & 4u) == 0) {
                spdlog::debug("Library: skipping partially installed Steam app {} ({})", *title, appid);
                continue;
            }

            game g;
            g.id = "steam:" + std::to_string(appid);
            g.title = *title;
            g.src = source::steam;
            g.launch_args = {"steam", "-applaunch", std::to_string(appid)};
            g.last_played = to_number<std::int64_t>(state->value("LastPlayed"));
            g.size_on_disk = to_number<std::uint64_t>(state->value("SizeOnDisk"));
            if(const auto* dir = state->value("installdir")) {
                g.install_dir = (steamapps / "common" / *dir).string();
            }
            resolve_steam_art(root, appid, g);

            games.push_back(std::move(g));
        }
    }

    spdlog::info("Library: found {} Steam game(s) across {} librar(y/ies)", games.size(), libraries.size());
    return games;
}

std::vector<game> scan_lutris() {
    std::vector<game> games;

    /*
     * `lutris --list-games --json` is used rather than reading pga.db directly:
     * it needs no SQLite dependency, and it already resolves cover art paths.
     */
    std::FILE* pipe = ::popen("lutris --list-games --json 2>/dev/null", "r");
    if(!pipe) {
        spdlog::debug("Library: could not run lutris");
        return games;
    }

    std::string output;
    std::array<char, 4096> buffer{};
    while(std::size_t n = std::fread(buffer.data(), 1, buffer.size(), pipe)) {
        output.append(buffer.data(), n);
    }
    int status = ::pclose(pipe);

    if(status != 0 || output.empty()) {
        spdlog::debug("Library: lutris returned nothing (is it installed?)");
        return games;
    }

    try {
        auto json = nlohmann::json::parse(output);
        if(!json.is_array()) {
            spdlog::warn("Library: unexpected lutris output, ignoring it");
            return games;
        }

        for(const auto& entry : json) {
            if(!entry.is_object()) {
                continue;
            }
            /* Lutris used to print the id as a number and now prints it as a
             * string. value() throws on the mismatch, and that one throw used to
             * lose every Lutris game, so take either. */
            std::uint64_t id = 0;
            if(auto it = entry.find("id"); it != entry.end()) {
                if(it->is_number_unsigned()) {
                    id = it->get<std::uint64_t>();
                } else if(it->is_string()) {
                    const auto text = it->get<std::string>();
                    id = to_number<std::uint64_t>(&text);
                }
            }
            auto name = entry.value("name", std::string{});
            if(id == 0 || name.empty()) {
                continue;
            }

            game g;
            g.id = "lutris:" + std::to_string(id);
            g.title = std::move(name);
            g.src = source::lutris;
            g.launch_args = {"lutris", "lutris:rungameid/" + std::to_string(id)};
            if(entry.contains("directory") && entry["directory"].is_string()) {
                g.install_dir = entry["directory"].get<std::string>();
            }
            if(entry.contains("coverPath") && entry["coverPath"].is_string()) {
                std::filesystem::path cover{entry["coverPath"].get<std::string>()};
                std::error_code ec;
                if(std::filesystem::exists(cover, ec)) {
                    g.cover = std::move(cover);
                }
            }

            games.push_back(std::move(g));
        }
    } catch(const std::exception& e) {
        spdlog::warn("Library: failed to parse lutris output: {}", e.what());
        return {};
    }

    spdlog::info("Library: found {} Lutris game(s)", games.size());
    return games;
}

std::vector<game> scan() {
    std::vector<game> games;

    for(auto scanner : {&scan_steam, &scan_lutris}) {
        try {
            auto found = scanner();
            games.insert(games.end(),
                std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
        } catch(const std::exception& e) {
            /* One broken launcher must not empty the whole library. */
            spdlog::warn("Library: a source failed to scan: {}", e.what());
        }
    }

    /*
     * **Yours last, so yours wins.** A dropped-in `PIC1` beats the scanner's
     * hero art and the album comes from your own file, not from anything a
     * launcher knows (see `game_config_dir`).
     */
    for(auto& g : games) {
        apply_user_overrides(g);
    }

    std::ranges::sort(games, [](const game& a, const game& b) {
        return to_lower(a.title) < to_lower(b.title);
    });

    spdlog::info("Library: {} game(s) total", games.size());
    return games;
}

std::filesystem::path cache_path() {
    auto base = env_path("XDG_CACHE_HOME");
    if(base.empty()) {
        base = home_dir() / ".cache";
    }
    return base / "xmb-phoenix" / "library.json";
}

std::filesystem::path game_config_dir(const std::string& id) {
    auto base = env_path("XDG_CONFIG_HOME");
    if(base.empty()) {
        base = home_dir() / ".config";
    }
    /* "steam:1782210" -> "steam_1782210": a colon is legal in the id and
     * awkward in a path. */
    std::string safe = id;
    std::ranges::replace(safe, ':', '_');
    return base / "xmb-phoenix" / "games" / safe;
}

void apply_user_overrides(game& g) {
    std::error_code ec;
    const auto dir = game_config_dir(g.id);
    if(!std::filesystem::is_directory(dir, ec) || ec) {
        return;
    }

    /*
     * A backdrop you dropped in wins over anything the scanner found. Named
     * PIC1 after the console's own asset; any of the usual extensions.
     */
    for(const char* ext : {".png", ".jpg", ".jpeg", ".PNG", ".JPG"}) {
        auto candidate = dir / (std::string("PIC1") + ext);
        ec.clear();
        if(std::filesystem::is_regular_file(candidate, ec) && !ec) {
            g.hero = candidate;
            break;
        }
    }

    /* The album, which is the console's folder mechanism (§4). */
    auto info = dir / "info.json";
    ec.clear();
    if(!std::filesystem::is_regular_file(info, ec) || ec) {
        return;
    }
    try {
        std::ifstream in(info);
        nlohmann::json j;
        in >> j;
        if(j.contains("album") && j["album"].is_string()) {
            g.album = j["album"].get<std::string>();
            spdlog::debug("Library: {} filed under album \"{}\"", g.title, g.album);
        }
    } catch(const std::exception& e) {
        spdlog::warn("Library: could not read {}: {}", info.string(), e.what());
    }
}

/* Writes just the album back, leaving anything else in the file alone — the
 * folder is the user's and may hold notes we know nothing about. */
void set_album(const game& g, const std::string& album) {
    std::error_code ec;
    const auto dir = game_config_dir(g.id);
    std::filesystem::create_directories(dir, ec);

    nlohmann::json j;
    auto info = dir / "info.json";
    if(std::filesystem::is_regular_file(info, ec) && !ec) {
        try {
            std::ifstream in(info);
            in >> j;
        } catch(const std::exception&) {
            j = nlohmann::json::object();
        }
    }
    if(album.empty()) {
        j.erase("album");
    } else {
        j["album"] = album;
    }
    try {
        std::ofstream out(info);
        out << j.dump(2) << "\n";
    } catch(const std::exception& e) {
        spdlog::warn("Library: could not write {}: {}", info.string(), e.what());
    }
}

std::vector<game> load_cache() {
    std::vector<game> games;
    auto path = cache_path();

    std::error_code ec;
    if(!std::filesystem::exists(path, ec)) {
        return games;
    }

    try {
        std::ifstream file(path);
        if(!file.is_open()) {
            return games;
        }
        nlohmann::json json;
        file >> json;

        auto entries = json.find("games");
        if(entries == json.end() || !entries->is_array()) {
            return games;
        }

        for(const auto& entry : *entries) {
            game g;
            g.id = entry.value("id", std::string{});
            g.title = entry.value("title", std::string{});
            if(g.id.empty() || g.title.empty()) {
                continue;
            }
            auto src = entry.value("source", std::string{"unknown"});
            g.src = src == "steam"  ? source::steam
                  : src == "lutris" ? source::lutris
                  : src == "heroic" ? source::heroic
                                    : source::unknown;
            g.launch_args = entry.value("launch", std::vector<std::string>{});
            /* Steam keeps art under a per-asset hash and drops the old directory
             * when it re-caches, so a path saved last time may be gone. A missing
             * one is left empty and the background scan fills it in. */
            const auto art = [&](const char* key) -> std::filesystem::path {
                std::filesystem::path p{entry.value(key, std::string{})};
                std::error_code missing;
                return !p.empty() && std::filesystem::exists(p, missing) ? p : std::filesystem::path{};
            };
            g.cover = art("cover");
            g.banner = art("banner");
            g.hero = art("hero");
            g.logo = art("logo");
            g.tile = art("tile");
            g.hero_light = entry.value("hero_light", -1.0f);
            g.last_played = entry.value("last_played", std::int64_t{0});
            g.size_on_disk = entry.value("size_on_disk", std::uint64_t{0});
            g.install_dir = entry.value("install_dir", std::string{});
            games.push_back(std::move(g));
        }
    } catch(const std::exception& e) {
        spdlog::warn("Library: failed to read cache {}: {}", path.string(), e.what());
        return {};
    }

    spdlog::debug("Library: loaded {} game(s) from cache", games.size());
    return games;
}

bool save_cache(const std::vector<game>& games) {
    auto path = cache_path();

    try {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);

        nlohmann::json json;
        json["version"] = 1;
        json["games"] = nlohmann::json::array();
        for(const auto& g : games) {
            nlohmann::json entry;
            entry["id"] = g.id;
            entry["title"] = g.title;
            entry["source"] = std::string(source_name(g.src));
            entry["launch"] = g.launch_args;
            entry["cover"] = g.cover.string();
            entry["banner"] = g.banner.string();
            entry["hero"] = g.hero.string();
            entry["logo"] = g.logo.string();
            entry["tile"] = g.tile.string();
            entry["hero_light"] = g.hero_light;
            entry["last_played"] = g.last_played;
            entry["size_on_disk"] = g.size_on_disk;
            entry["install_dir"] = g.install_dir;
            json["games"].push_back(std::move(entry));
        }

        /* Write-then-rename so a crash mid-write cannot leave a torn cache. */
        auto temp = path;
        temp += ".tmp";
        {
            std::ofstream file(temp, std::ios::trunc);
            if(!file.is_open()) {
                spdlog::warn("Library: could not write cache to {}", temp.string());
                return false;
            }
            file << json.dump(2) << '\n';
        }
        std::filesystem::rename(temp, path, ec);
        if(ec) {
            spdlog::warn("Library: could not replace cache {}: {}", path.string(), ec.message());
            return false;
        }
        return true;
    } catch(const std::exception& e) {
        spdlog::warn("Library: failed to save cache: {}", e.what());
        return false;
    }
}

}

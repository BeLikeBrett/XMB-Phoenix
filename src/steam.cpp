/* XMB Phoenix — Steam, behind the shell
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
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include <unistd.h>

module phoenix.steam;

import spdlog;

namespace steam {

namespace {

/* -silent: no window. -nofriendsui: no friends list or chats popping up.
 * -nojoy: hands off the controllers. */
const std::vector<std::string> out_of_sight{"steam", "-silent", "-nofriendsui", "-nojoy"};

std::filesystem::path home() {
    const char* h = std::getenv("HOME");
    return h ? h : "";
}

std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

/* The client writes its pid here and leaves it when it goes, so the process has
 * to be looked at too: the number may be somebody else's by now. */
int client() {
    int pid = 0;
    std::istringstream(read(home() / ".steam/steam.pid")) >> pid;
    return pid > 0 && read("/proc/" + std::to_string(pid) + "/comm").starts_with("steam") ? pid : 0;
}

}

bool installed() {
    std::error_code ec;
    std::istringstream path(std::getenv("PATH") ? std::getenv("PATH") : "");
    for(std::string dir; std::getline(path, dir, ':');) {
        if(!dir.empty() && ::access((dir + "/steam").c_str(), X_OK) == 0) {
            return std::filesystem::exists(home() / ".steam", ec);
        }
    }
    return false;
}

bool running() { return client() != 0; }

bool leaves_pads_alone() {
    const int pid = client();
    if(pid == 0) {
        return false;
    }
    const auto line = '\0' + read("/proc/" + std::to_string(pid) + "/cmdline");
    return line.find(std::string("\0-nojoy\0", 8)) != std::string::npos;
}

bool elsewhere() {
    const int pid = client();
    const char* ours = std::getenv("PHOENIX_STAGE");
    if(pid == 0 || !stage::inside() || !ours) {
        return false;
    }
    const auto env = '\0' + read("/proc/" + std::to_string(pid) + "/environ");
    return env.find('\0' + std::string("PHOENIX_STAGE=") + ours + '\0') == std::string::npos;
}

namespace {

/* The client with something to do, starting it, or starting it over, if need be. */
std::vector<std::string> ask() {
    if(elsewhere()) {
        std::vector<std::string> args{"sh", "-c",
            "steam -shutdown; n=0; while kill -0 \"$0\" 2>/dev/null && [ $n -lt 150 ]; do sleep 0.2; n=$((n+1)); done; exec \"$@\"",
            std::to_string(client())};
        args.insert(args.end(), out_of_sight.begin(), out_of_sight.end());
        return args;
    }
    return running() ? std::vector<std::string>{"steam"} : out_of_sight;
}

}

bool open(const std::string& address) {
    auto args = ask();
    args.push_back(address);
    spdlog::info("Steam: {}", address);
    return stage::start(args, pad_env());
}

std::vector<std::string> launch_args(std::string_view app_id) {
    auto args = ask();
    args.insert(args.end(), {"-applaunch", std::string(app_id)});
    return args;
}

std::string missing_proton(std::string_view app_id) {
    /* config.vdf: "CompatToolMapping" { "<id>" { "name" "<tool>" ... } ... } */
    const auto root = home() / ".steam/steam";
    const auto text = read(root / "config/config.vdf");
    const auto between = [&text](std::size_t from) {     // the next thing in quotes
        const auto a = text.find('"', from), b = a == text.npos ? a : text.find('"', a + 1);
        return b == text.npos ? std::pair{std::string{}, text.npos} : std::pair{text.substr(a + 1, b - a - 1), b + 1};
    };
    auto at = text.find("\"CompatToolMapping\"");
    if(at == text.npos) {
        return {};
    }
    int depth = 0;
    std::string tool;
    for(at = text.find('{', at); at < text.size(); at++) {
        if(text[at] == '{') {
            depth++;
        } else if(text[at] == '}' && --depth <= 0) {
            break;
        } else if(text[at] == '"') {
            const auto [word, end] = between(at);
            if(end == text.npos) {
                break;
            }
            at = end - 1;
            if(depth == 1 && word == app_id) {
                const auto close = text.find('}', end), name = text.find("\"name\"", end);
                if(name < close) {
                    tool = between(name + 6).first;
                }
                break;
            }
        }
    }
    /* Valve's own are fetched by Steam when they are not there. */
    if(tool.empty() || tool.starts_with("proton_") || tool.starts_with("steamlinuxruntime")) {
        return {};
    }
    std::vector<std::filesystem::path> places{root / "compatibilitytools.d", home() / ".steam/root/compatibilitytools.d",
        "/usr/share/steam/compatibilitytools.d", "/usr/local/share/steam/compatibilitytools.d"};
    if(const char* more = std::getenv("STEAM_EXTRA_COMPAT_TOOLS_PATHS")) {
        std::istringstream dirs(more);
        for(std::string dir; std::getline(dirs, dir, ':');) {
            places.emplace_back(dir);
        }
    }
    bool any = false;
    for(const auto& place : places) {
        std::error_code ec;
        for(const auto& entry : std::filesystem::directory_iterator(place, ec)) {
            const auto said = read(entry.path() / "compatibilitytool.vdf");
            any = any || !said.empty();
            if(entry.path().filename() == tool || said.find('"' + tool + '"') != said.npos) {
                return {};
            }
        }
    }
    /* None found at all means they are kept somewhere we do not know. */
    return any ? tool : std::string{};
}

bool is_window(const stage::window& w) { return w.kind == stage::kind::steam || is_big_picture(w); }
bool is_big_picture(const stage::window& w) { return w.kind == stage::kind::big_picture; }

const std::vector<std::string>& pad_env() {
    static const std::vector<std::string> env{
        "SDL_JOYSTICK_HIDAPI=0", "PROTON_DISABLE_HIDRAW=1", "PHOENIX_LAUNCHED=1"};
    return env;
}

}

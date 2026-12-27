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

void start() {
    if(!running()) {
        spdlog::info("Steam: starting in the background");
        stage::start(out_of_sight, pad_env());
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

bool is_window(const stage::window& w) { return w.kind == stage::kind::steam || is_big_picture(w); }
bool is_big_picture(const stage::window& w) { return w.kind == stage::kind::big_picture; }

const std::vector<std::string>& pad_env() {
    static const std::vector<std::string> env{
        "SDL_JOYSTICK_HIDAPI=0", "PROTON_DISABLE_HIDRAW=1", "PHOENIX_LAUNCHED=1"};
    return env;
}

}

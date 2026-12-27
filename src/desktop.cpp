/* XMB Phoenix — what it asks of the desktop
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
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

module phoenix.desktop;

import spdlog;

namespace desktop {

namespace {

int connect_to(const char* path) {
    sockaddr_un address{};
    if(!path || std::strlen(path) >= sizeof(address.sun_path)) {
        return -1;
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if(fd < 0) {
        return -1;
    }
    const timeval patience{.tv_sec = 0, .tv_usec = 50'000};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    address.sun_family = AF_UNIX;
    std::strcpy(address.sun_path, path);
    if(::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

/* niri: one line of JSON each way. */
nlohmann::json ask_niri(const nlohmann::json& question) {
    const int fd = connect_to(std::getenv("NIRI_SOCKET"));
    if(fd < 0) {
        return nlohmann::json::value_t::discarded;
    }
    const auto line = question.dump() + "\n";
    std::string reply;
    if(::send(fd, line.data(), line.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(line.size())) {
        char part[16384];
        for(ssize_t n = 0; !reply.ends_with('\n') && (n = ::recv(fd, part, sizeof(part), 0)) > 0;) {
            reply.append(part, static_cast<std::size_t>(n));
        }
    }
    ::close(fd);
    return nlohmann::json::parse(reply, nullptr, false);
}

/* Sway: "i3-ipc", length, kind, then the text; the answer has the same header. */
constexpr std::uint32_t sway_run = 0, sway_tree = 4;
nlohmann::json ask_sway(std::uint32_t kind, std::string_view text) {
    const int fd = connect_to(std::getenv("SWAYSOCK"));
    if(fd < 0) {
        return nlohmann::json::value_t::discarded;
    }
    const auto header = [](std::uint32_t size, std::uint32_t of) {
        std::string h = "i3-ipc";
        h.append(reinterpret_cast<const char*>(&size), 4).append(reinterpret_cast<const char*>(&of), 4);
        return h;
    };
    const auto question = header(static_cast<std::uint32_t>(text.size()), kind) + std::string(text);
    std::string reply;
    std::size_t want = 14;
    if(::send(fd, question.data(), question.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(question.size())) {
        char part[16384];
        for(ssize_t n = 0; reply.size() < want && (n = ::recv(fd, part, sizeof(part), 0)) > 0;) {
            reply.append(part, static_cast<std::size_t>(n));
            if(want == 14 && reply.size() >= 14) {
                std::uint32_t size = 0;
                std::memcpy(&size, reply.data() + 6, 4);
                want += size;
            }
        }
    }
    ::close(fd);
    return reply.size() < 14 ? nlohmann::json(nlohmann::json::value_t::discarded)
        : nlohmann::json::parse(reply.substr(14), nullptr, false);
}

template<typename T>
T field(const nlohmann::json& object, const char* name, T otherwise) {
    const auto it = object.find(name);
    if constexpr(std::is_same_v<T, std::string>) {
        return it != object.end() && it->is_string() ? it->get<T>() : otherwise;
    } else if constexpr(std::is_same_v<T, bool>) {
        return it != object.end() && it->is_boolean() ? it->get<T>() : otherwise;
    } else {
        return it != object.end() && it->is_number_integer() ? it->get<T>() : otherwise;
    }
}

void collect(const nlohmann::json& node, std::vector<window>& out) {
    if(node.contains("pid")) {
        auto app = field<std::string>(node, "app_id", "");
        if(app.empty() && node.contains("window_properties")) {
            app = field<std::string>(node["window_properties"], "class", "");
        }
        out.push_back({field<long long>(node, "id", 0), std::move(app), field<std::string>(node, "name", ""),
            field<int>(node, "pid", 0), field<bool>(node, "focused", false)});
    }
    for(const char* below : {"nodes", "floating_nodes"}) {
        if(node.contains(below)) {
            for(const auto& n : node[below]) { collect(n, out); }
        }
    }
}

bool niri() { return std::getenv("NIRI_SOCKET") != nullptr; }

bool act(const window& w, const char* on_niri, std::string_view on_sway) {
    if(niri()) {
        const auto said = ask_niri({{"Action", {{on_niri, {{"id", w.id}}}}}});
        return !said.is_discarded() && said.contains("Ok");
    }
    const auto said = ask_sway(sway_run, std::format("[con_id={}] {}", w.id, on_sway));
    return said.is_array() && !said.empty() && field<bool>(said[0], "success", false);
}

}

std::optional<std::vector<window>> windows() {
    std::vector<window> out;
    if(niri()) {
        const auto said = ask_niri("Windows");
        if(said.is_discarded() || !said.contains("Ok") || !said["Ok"].contains("Windows")) {
            return std::nullopt;
        }
        for(const auto& w : said["Ok"]["Windows"]) {
            out.push_back({field<long long>(w, "id", 0), field<std::string>(w, "app_id", ""),
                field<std::string>(w, "title", ""), field<int>(w, "pid", 0), field<bool>(w, "is_focused", false)});
        }
        return out;
    }
    const auto tree = ask_sway(sway_tree, "");
    if(!tree.is_object()) {
        return std::nullopt;
    }
    collect(tree, out);
    return out;
}

bool focus(const window& w) { return act(w, "FocusWindow", "focus"); }
bool close(const window& w) { return act(w, "CloseWindow", "kill"); }

bool focus_self() {
    if(const auto all = windows()) {
        for(const auto& w : *all) {
            if(w.pid == ::getpid()) {
                return w.focused || focus(w);
            }
        }
    }
    return false;
}

/*
 * Double-fork so the program never becomes a zombie child of the shell: the
 * intermediate process exits immediately and init adopts the grandchild. The
 * grandchild also gets its own session, so signalling the shell never signals
 * the game and vice versa.
 */
bool start(const std::vector<std::string>& args, const std::vector<std::string>& extra_env) {
    if(args.empty() || args.front().empty()) {
        return false;
    }

    pid_t first = ::fork();
    if(first < 0) {
        spdlog::error("Could not start {}: {}", args.front(), std::strerror(errno));
        return false;
    }

    if(first == 0) {
        if(::fork() == 0) {
            ::setsid();

            for(const auto& entry : extra_env) {
                auto eq = entry.find('=');
                if(eq != std::string::npos) {
                    ::setenv(entry.substr(0, eq).c_str(), entry.substr(eq + 1).c_str(), 1);
                }
            }

            std::vector<char*> argv;
            argv.reserve(args.size() + 1);
            for(const auto& arg : args) {
                argv.push_back(const_cast<char*>(arg.c_str()));
            }
            argv.push_back(nullptr);

            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }
        ::_exit(0);
    }

    /* Reap the intermediate immediately so it does not linger as a zombie. */
    int status = 0;
    ::waitpid(first, &status, 0);
    return true;
}

}

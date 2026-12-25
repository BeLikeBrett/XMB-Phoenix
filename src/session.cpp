/* XMB Phoenix — game session supervisor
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
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

module phoenix.session;

import spdlog;

extern "C" char **environ;

namespace session {

namespace {

std::mutex mutex;
status current_status;
std::filesystem::path watch_dir;
std::chrono::steady_clock::time_point last_scan{};

/* /proc scanning is not free; once a second is plenty for "did the game start
 * or stop". */
constexpr auto scan_interval = std::chrono::seconds(1);

/* If the real process never shows up in this long, the launch failed (or the
 * user bounced off a Steam dialog) and we stop watching. */
constexpr auto start_timeout = std::chrono::seconds(180);

bool is_pid_alive(int pid) {
    return pid > 0 && ::kill(pid, 0) == 0;
}

/*
 * Reads the parent pid out of /proc/<pid>/stat.
 *
 * The comm field is wrapped in parentheses and may itself contain spaces or
 * parentheses, so parsing starts after the *last* ')' rather than splitting on
 * whitespace from the front. Returns 0 if it cannot be read.
 */
int parent_of(int pid) {
    std::ifstream stat("/proc/" + std::to_string(pid) + "/stat");
    if(!stat) {
        return 0;
    }

    std::string line;
    std::getline(stat, line);
    auto close = line.rfind(')');
    if(close == std::string::npos) {
        return 0;
    }

    /* After "<pid> (<comm>)" come the state character and then ppid. */
    int ppid = 0;
    std::istringstream rest(line.substr(close + 1));
    char state = 0;
    if(!(rest >> state >> ppid)) {
        return 0;
    }
    return ppid;
}

/*
 * Every pid between us and init.
 *
 * Used as a hard refusal list when signalling: our ancestors are the terminal,
 * the compositor and the session manager, and none of them is ever a game. See
 * the comment on quit_current for why this matters so much.
 */
std::unordered_set<int> ancestors_of_self() {
    std::unordered_set<int> out;
    int pid = ::getpid();
    /* Bounded so a corrupt /proc cannot spin forever. */
    for(int hops = 0; pid > 1 && hops < 64; ++hops) {
        out.insert(pid);
        pid = parent_of(pid);
    }
    out.insert(1);
    return out;
}

/*
 * Finds running processes whose executable or working directory lives inside
 * the game's install directory.
 *
 * This is how a Steam game is tracked at all: `steam -applaunch` hands off to
 * the already-running Steam client and exits immediately, so the pid we spawned
 * tells us nothing. The install directory is the reliable link between the
 * library entry and the actual process.
 *
 * Stops after the first match when `first_only`, which is what polling wants.
 */
/*
 * A working directory alone is weak evidence: a terminal, or an editor started
 * from one, sitting in the game's folder has it too, and quitting the game must
 * not close it. So it only counts for something Steam started, or something with
 * no terminal behind it.
 */
bool cwd_counts(int pid) {
    std::ifstream env("/proc/" + std::to_string(pid) + "/environ", std::ios::binary);
    std::string entry;
    while(std::getline(env, entry, '\0')) {
        if(entry.starts_with("SteamAppId=")) {
            return true;
        }
    }
    std::ifstream stat("/proc/" + std::to_string(pid) + "/stat");
    std::string line;
    std::getline(stat, line);
    const auto close = line.rfind(')');
    if(close == std::string::npos) {
        return false;
    }
    /* state, ppid, pgrp, session, tty_nr */
    std::istringstream rest(line.substr(close + 1));
    char state = 0;
    int ppid = 0, pgrp = 0, sid = 0, tty = 0;
    return (rest >> state >> ppid >> pgrp >> sid >> tty) && tty == 0;
}

std::vector<int> collect_processes_in(const std::filesystem::path& dir, bool first_only) {
    std::vector<int> found;
    if(dir.empty()) {
        return found;
    }

    std::error_code ec;
    auto prefix = std::filesystem::weakly_canonical(dir, ec);
    if(ec || prefix.empty()) {
        prefix = dir;
    }
    auto prefix_str = prefix.string();
    if(prefix_str.empty()) {
        return found;
    }

    while(prefix_str.size() > 1 && prefix_str.back() == '/') {
        prefix_str.pop_back();
    }

    /*
     * Match the directory itself or anything beneath it, but stop at a path
     * separator: a plain prefix test would let ".../common/Overwatch" claim a
     * process running from ".../common/Overwatch 2". A process whose cwd is
     * exactly the install directory is the common case, so it must still match.
     */
    const auto under_prefix = [&prefix_str](std::string_view path) {
        if(!path.starts_with(prefix_str)) {
            return false;
        }
        return path.size() == prefix_str.size() || path[prefix_str.size()] == '/';
    };

    for(const auto& entry : std::filesystem::directory_iterator("/proc", ec)) {
        auto name = entry.path().filename().string();
        if(name.empty() || !std::isdigit(static_cast<unsigned char>(name[0]))) {
            continue;
        }

        int pid = 0;
        if(std::from_chars(name.data(), name.data() + name.size(), pid).ec != std::errc{}) {
            continue;
        }

        /* Both are symlinks we may not be allowed to read; failures are normal
         * and simply mean "not our process". */
        for(const char* link : {"exe", "cwd"}) {
            std::error_code link_ec;
            auto target = std::filesystem::read_symlink(entry.path() / link, link_ec);
            if(link_ec) {
                continue;
            }
            if(under_prefix(target.string())
                && (std::string_view{link} == "exe" || cwd_counts(pid)))
            {
                found.push_back(pid);
                break;
            }
        }

        if(first_only && !found.empty()) {
            break;
        }
    }

    return found;
}

/*
 * Whether the game has a window up, asked of niri over its own socket: one line
 * of JSON each way. Steam's games are named after their app id there, which
 * matters because under Proton the window belongs to Xwayland's helper and not
 * to any process of the game's.
 */
std::optional<bool> has_window(const std::string& game_id, const std::filesystem::path& dir) {
    const char* path = std::getenv("NIRI_SOCKET");
    sockaddr_un address{};
    if(!path || std::strlen(path) >= sizeof(address.sun_path)) {
        return std::nullopt;
    }
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if(fd < 0) {
        return std::nullopt;
    }
    const timeval patience{.tv_sec = 0, .tv_usec = 50'000};
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    address.sun_family = AF_UNIX;
    std::strcpy(address.sun_path, path);
    std::string reply;
    constexpr std::string_view question = "\"Windows\"\n";
    if(::connect(fd, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == 0
        && ::send(fd, question.data(), question.size(), MSG_NOSIGNAL) == static_cast<ssize_t>(question.size()))
    {
        char part[16384];
        for(ssize_t n = 0; !reply.ends_with('\n') && (n = ::recv(fd, part, sizeof(part), 0)) > 0;) {
            reply.append(part, static_cast<std::size_t>(n));
        }
    }
    ::close(fd);

    const auto json = nlohmann::json::parse(reply, nullptr, false);
    if(json.is_discarded() || !json.contains("Ok") || !json["Ok"].contains("Windows")) {
        return std::nullopt;
    }
    const auto colon = game_id.find(':');
    const auto steam_name = game_id.starts_with("steam:") ? "steam_app_" + game_id.substr(colon + 1) : std::string{};
    const auto pids = collect_processes_in(dir, false);
    for(const auto& w : json["Ok"]["Windows"]) {
        const auto app = w.value("app_id", nlohmann::json{});
        const auto pid = w.value("pid", nlohmann::json{});
        if((!steam_name.empty() && app.is_string() && app.get<std::string>() == steam_name)
            || (pid.is_number_integer() && std::ranges::find(pids, pid.get<int>()) != pids.end()))
        {
            return true;
        }
    }
    return false;
}

int find_process_in(const std::filesystem::path& dir) {
    auto found = collect_processes_in(dir, true);
    return found.empty() ? 0 : found.front();
}

/*
 * Spawns argv detached, with extra environment applied.
 *
 * Double-fork so the game never becomes a zombie child of the shell: the
 * intermediate process exits immediately and init adopts the grandchild. The
 * grandchild also gets its own session, so signalling the shell never signals
 * the game and vice versa.
 */
bool spawn_detached(const std::vector<std::string>& args,
    const std::vector<std::string>& extra_env)
{
    if(args.empty() || args.front().empty()) {
        return false;
    }

    pid_t first = ::fork();
    if(first < 0) {
        spdlog::error("Session: fork failed: {}", std::strerror(errno));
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

bool launch(const library::game& game) {
    if(game.launch_args.empty()) {
        spdlog::warn("Session: {} has no launch command", game.title);
        return false;
    }

    /*
     * SDL_JOYSTICK_HIDAPI=0 forces SDL games onto evdev instead of reading
     * hidraw directly, which is what makes EVIOCGRAB able to take the pad away
     * when the overlay opens. See docs/research/PLAN.md §2 and docs/research/RESEARCH.md §4.
     */
    std::vector<std::string> env{
        "SDL_JOYSTICK_HIDAPI=0",
        "PHOENIX_LAUNCHED=1",
    };

    if(!spawn_detached(game.launch_args, env)) {
        spdlog::warn("Session: failed to launch {}", game.title);
        return false;
    }

    {
        std::lock_guard lock(mutex);
        current_status = status{};
        current_status.state = state::starting;
        current_status.game_id = game.id;
        current_status.title = game.title;
        current_status.started_at = std::chrono::steady_clock::now();
        watch_dir = game.install_dir;
        last_scan = {};
    }

    spdlog::info("Session: launched {}, waiting for its process", game.title);
    return true;
}

bool adopt(const std::vector<library::game>& games) {
    std::lock_guard lock(mutex);
    if(current_status.state != state::idle) {
        return false;
    }
    for(const auto& game : games) {
        if(game.install_dir.empty()) {
            continue;
        }
        if(const int pid = find_process_in(game.install_dir); pid != 0) {
            current_status = status{};
            current_status.state = state::running;
            current_status.game_id = game.id;
            current_status.title = game.title;
            current_status.pid = pid;
            current_status.started_at = std::chrono::steady_clock::now();
            watch_dir = game.install_dir;
            spdlog::info("Session: {} was already running as pid {}", game.title, pid);
            return true;
        }
    }
    return false;
}

void poll() {
    std::lock_guard lock(mutex);

    if(current_status.state == state::idle) {
        return;
    }

    auto now = std::chrono::steady_clock::now();
    if(now - last_scan < scan_interval) {
        return;
    }
    last_scan = now;

    if(!current_status.window) {
        const auto seen = has_window(current_status.game_id, watch_dir);
        current_status.windows_known = seen.has_value();
        current_status.window = seen.value_or(false);
    }

    if(current_status.state == state::starting) {
        if(watch_dir.empty()) {
            /*
             * No install directory to match on — Lutris entries can lack one.
             * We cannot tell when this game stops, so report it as running
             * briefly and then let go rather than watching forever.
             */
            spdlog::debug("Session: {} has no install directory to track", current_status.title);
            current_status = status{};
            return;
        }

        if(int pid = find_process_in(watch_dir); pid != 0) {
            current_status.state = state::running;
            current_status.pid = pid;
            spdlog::info("Session: {} is running as pid {}", current_status.title, pid);
            return;
        }

        if(now - current_status.started_at > start_timeout) {
            spdlog::info("Session: gave up waiting for {} to start", current_status.title);
            current_status = status{};
            watch_dir.clear();
        }
        return;
    }

    if(current_status.state == state::running) {
        if(is_pid_alive(current_status.pid)) {
            return;
        }

        /* The tracked process is gone, but a launcher may have swapped it for
         * another under the same install dir (Proton relaunches, for one). Only
         * declare the game over when nothing in the directory is left. */
        if(int pid = find_process_in(watch_dir); pid != 0) {
            current_status.pid = pid;
            return;
        }

        spdlog::info("Session: {} exited", current_status.title);
        current_status = status{};
        watch_dir.clear();
    }
}

status current() {
    std::lock_guard lock(mutex);
    return current_status;
}

bool busy() {
    std::lock_guard lock(mutex);
    return current_status.state != state::idle;
}

/*
 * Quits the running game.
 *
 * DO NOT reintroduce a process-group kill here. The first version of this
 * function did `kill(-getpgid(game_pid), SIGTERM)` on the theory that the game
 * and its children share a private process group. Under a systemd user session
 * that is false and the consequences are severe: the user manager starts the
 * compositor, the shell and the terminal all in one process group, and Steam
 * launched from that session inherits it, as do the games Steam launches. The
 * game's pgid is therefore the *compositor's* pgid, so one press of "Quit" sent
 * SIGTERM to niri, the bar, the wallpaper and every terminal, logging the user
 * out mid-session. Observed on 2026-08-11 with Overwatch 2; see docs/PROGRESS.md.
 *
 * So: signal processes individually, and only ones we have positively
 * identified as living inside the game's install directory. That set is exactly
 * the game by construction — no compositor has its exe under steamapps. The
 * ancestor check below is belt-and-braces for the same invariant.
 */
bool quit_current() {
    std::lock_guard lock(mutex);

    if(current_status.state != state::running || current_status.pid <= 0) {
        return false;
    }

    spdlog::info("Session: asking {} to quit", current_status.title);

    auto targets = collect_processes_in(watch_dir, false);
    if(targets.empty() && is_pid_alive(current_status.pid)) {
        /* The install directory stopped matching but the tracked process is
         * still there; it is the best target we have. */
        targets.push_back(current_status.pid);
    }

    const auto forbidden = ancestors_of_self();
    int signalled = 0;

    for(int pid : targets) {
        if(pid <= 1 || pid == ::getpid() || forbidden.contains(pid)) {
            spdlog::warn("Session: refusing to signal pid {} — it is us or one of our ancestors", pid);
            continue;
        }
        if(::kill(pid, SIGTERM) == 0) {
            ++signalled;
        }
    }

    spdlog::info("Session: sent SIGTERM to {} process(es) of {}", signalled, current_status.title);
    return signalled > 0;
}

void clear() {
    std::lock_guard lock(mutex);
    current_status = status{};
    watch_dir.clear();
}

}

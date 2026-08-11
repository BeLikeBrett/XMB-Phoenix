/* OpenXMB — game session supervisor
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

#include <array>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

module openxmb.session;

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
 * Finds a running process whose executable or working directory lives inside
 * the game's install directory.
 *
 * This is how a Steam game is tracked at all: `steam -applaunch` hands off to
 * the already-running Steam client and exits immediately, so the pid we spawned
 * tells us nothing. The install directory is the reliable link between the
 * library entry and the actual process.
 *
 * Returns 0 if nothing matches.
 */
int find_process_in(const std::filesystem::path& dir) {
    if(dir.empty()) {
        return 0;
    }

    std::error_code ec;
    auto prefix = std::filesystem::weakly_canonical(dir, ec);
    if(ec || prefix.empty()) {
        prefix = dir;
    }
    auto prefix_str = prefix.string();
    if(prefix_str.empty()) {
        return 0;
    }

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
            auto target_str = target.string();
            if(target_str.starts_with(prefix_str)) {
                return pid;
            }
        }
    }

    return 0;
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
     * when the overlay opens. See PLAN.md §2 and docs/RESEARCH.md §4.
     */
    std::vector<std::string> env{
        "SDL_JOYSTICK_HIDAPI=0",
        "OPENXMB_LAUNCHED=1",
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

bool quit_current() {
    std::lock_guard lock(mutex);

    if(current_status.state != state::running || current_status.pid <= 0) {
        return false;
    }

    spdlog::info("Session: asking {} (pid {}) to quit", current_status.title, current_status.pid);

    /* Signal the whole process group so the game's children go too. The pid we
     * found by scanning /proc is not necessarily the group leader, so ask the
     * kernel for the group rather than assuming pid == pgid. */
    pid_t group = ::getpgid(current_status.pid);
    if(group > 0 && ::kill(-group, SIGTERM) == 0) {
        return true;
    }
    ::kill(current_status.pid, SIGTERM);
    return true;
}

void clear() {
    std::lock_guard lock(mutex);
    current_status = status{};
    watch_dir.clear();
}

}

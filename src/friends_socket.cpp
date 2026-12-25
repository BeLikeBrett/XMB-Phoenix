/* XMB Phoenix — the Friends provider that talks to the sidecar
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
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

module phoenix.friends;

import spdlog;

namespace friends {

namespace {

/* Back off on a socket that is not there: 1s, 2s, 4s ... capped. The sidecar is
 * started by hand or by a user service and may simply not be running, which is
 * a normal state and not an error to spin on. */
constexpr auto reconnect_min = std::chrono::seconds(1);
constexpr auto reconnect_max = std::chrono::seconds(30);
/* How long a read waits before looking at the "stop" flag again. Nothing is
 * polled *over* the socket — this is only how promptly the thread notices it
 * has been asked to quit. */
constexpr int poll_interval_ms = 250;

friend_status status_from(std::string_view name) {
    if(name == "online")         return friend_status::online;
    if(name == "not_available")  return friend_status::not_available;
    /* Ours, and the sidecar's word for Discord's `dnd` — see the mapping table in
     * docs/DISCORD-CLIENT.md §5. A sidecar older than this simply never sends it,
     * and an unknown word still falls through to offline. */
    if(name == "do_not_disturb") return friend_status::do_not_disturb;
    if(name == "in_game")        return friend_status::in_game;
    return friend_status::offline;
}

/* ISO-8601 UTC, which is what the sidecar writes. Anything unparseable is
 * treated as absent rather than as an epoch, because a Friend with no last-seen
 * must draw no caption at all — displaying 1970 would be inventing one. */
std::optional<std::chrono::system_clock::time_point> time_from(const std::string& text) {
    std::tm tm{};
    if(::strptime(text.c_str(), "%Y-%m-%dT%H:%M:%S", &tm) == nullptr) {
        return std::nullopt;
    }
    const std::time_t seconds = ::timegm(&tm);
    if(seconds == static_cast<std::time_t>(-1)) {
        return std::nullopt;
    }
    return std::chrono::system_clock::from_time_t(seconds);
}

}

struct socket_provider::impl {
    std::filesystem::path path;

    mutable std::mutex mutex;
    std::vector<friend_info> friends;
    std::uint64_t rev = 1;
    bool signed_in = false;
    bool connected = false;
    std::string detail = "disconnected";

    std::atomic<bool> stop{false};
    /* Guards the descriptor against the writer (sign_in/sign_out on the render
     * thread) racing the reader closing it. */
    std::mutex fd_mutex;
    int fd = -1;
    std::thread thread;

    /* The Auto Sign-In switch, and whether it has been acted on yet. Both are
     * touched only by the reader thread, in handle(). */
    bool auto_signin = true;
    bool policy_applied = false;

    impl(std::filesystem::path p, bool auto_signin)
        : path(std::move(p)), auto_signin(auto_signin) {}

    void run();
    bool connect_once();
    void handle(const std::string& line);
    void disconnected(const char* why);
    /* `fields` is spliced into the object verbatim, so it carries its own
     * leading comma: `,"value":true`. Every caller is in this file and every
     * one of them passes a literal, so there is nothing to escape. */
    bool send(std::string_view command, std::string_view fields = {});
};

/* Every field is optional except the id: a sidecar that cannot supply an avatar,
 * an activity or a last-seen says so by leaving it out, and the row shows the
 * absence rather than a placeholder. */
void socket_provider::impl::handle(const std::string& line) {
    nlohmann::json message;
    try {
        message = nlohmann::json::parse(line);
    } catch(const nlohmann::json::exception& e) {
        spdlog::warn("Friends: unparseable line from the sidecar: {}", e.what());
        return;
    }
    const auto type = message.value("type", std::string{});
    if(type == "hello") {
        spdlog::info("Friends: sidecar attached (pid {})", message.value("pid", 0));
        return;
    }
    if(type != "friends") {
        return;
    }

    std::vector<friend_info> parsed;
    for(const auto& entry : message.value("friends", nlohmann::json::array())) {
        friend_info f;
        f.id = entry.value("id", std::string{});
        if(f.id.empty()) {
            continue;
        }
        f.display_name = entry.value("name", std::string{});
        f.avatar = entry.value("avatar", std::string{});
        f.status = status_from(entry.value("status", std::string{"offline"}));
        f.status_detail = entry.value("activity", std::string{});
        f.comment = entry.value("comment", std::string{});
        /* The profile screen's third page. All optional: an absent field is
         * absent, which is not the same as empty (§2.5). */
        f.about_me = entry.value("about_me", std::string{});
        f.steam_name = entry.value("steam_name", std::string{});
        f.steam_level = entry.value("steam_level", -1);
        f.steam_badges = entry.value("steam_badges", -1);
        if(auto art = entry.find("recent_art"); art != entry.end() && art->is_array()) {
            for(const auto& one : *art) {
                if(one.is_string()) { f.recent_art.push_back(one.get<std::string>()); }
            }
        }
        f.activity_details = entry.value("activity_details", std::string{});
        f.activity_state = entry.value("activity_state", std::string{});
        f.activity_party = entry.value("activity_party", std::string{});
        if(auto since = entry.value("activity_since", std::string{}); !since.empty()) {
            f.activity_since = time_from(since);
        }
        if(auto seen = entry.value("last_seen", std::string{}); !seen.empty()) {
            f.last_seen = time_from(seen);
        }
        f.is_me = entry.value("is_me", false);
        parsed.push_back(std::move(f));
    }

    bool now_signed_in{};
    {
        const std::lock_guard lock{mutex};
        friends = std::move(parsed);
        signed_in = message.value("signed_in", false);
        detail = message.value("detail", std::string{"unknown"});
        connected = true;
        rev++;
        now_signed_in = signed_in;
        spdlog::debug("Friends: snapshot, signed {}, {} Friend(s), state {}",
            signed_in ? "in" : "out", friends.size(), detail);
    }

    /*
     * Auto Sign-In, applied once per shell run on the first snapshot we see —
     * outside the state lock, because sending takes the descriptor lock.
     *
     * The account is made to agree with the switch, in both directions: off and
     * signed in means sign out, on and signed out means sign in. Anything else
     * would let a setting that says "sign in automatically" leave you signed in
     * when it is off, which is what happens when the sidecar has been running
     * since login and only the shell restarted.
     */
    if(!policy_applied) {
        policy_applied = true;
        if(auto_signin && !now_signed_in) {
            spdlog::info("Friends: auto sign-in is on and the account is out — signing in");
            send("sign_in");
        } else if(!auto_signin && now_signed_in) {
            spdlog::info("Friends: auto sign-in is off — signing the account out");
            send("sign_out");
        }
    }
}

void socket_provider::impl::disconnected(const char* why) {
    {
        const std::lock_guard lock{fd_mutex};
        if(fd >= 0) {
            ::close(fd);
            fd = -1;
        }
    }
    const std::lock_guard lock{mutex};
    if(connected) {
        spdlog::info("Friends: sidecar gone ({})", why);
    }
    connected = false;
    signed_in = false;
    detail = "disconnected";
    /* The column empties when the sidecar dies. Keeping the last snapshot on
     * screen would be showing presence we can no longer vouch for, and stale
     * presence is worse than none. */
    friends.clear();
    rev++;
}

bool socket_provider::impl::connect_once() {
    const int sock = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if(sock < 0) {
        return false;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string text = path.string();
    if(text.size() >= sizeof(address.sun_path)) {
        spdlog::error("Friends: socket path too long: {}", text);
        ::close(sock);
        return false;
    }
    std::memcpy(address.sun_path, text.c_str(), text.size());

    if(::connect(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(sock);
        return false;
    }
    const std::lock_guard lock{fd_mutex};
    fd = sock;
    return true;
}

void socket_provider::impl::run() {
    auto backoff = reconnect_min;
    std::string buffer;

    while(!stop.load()) {
        if(!connect_once()) {
            /* Sleep in slices so a shutdown does not wait out the whole backoff. */
            for(auto waited = std::chrono::milliseconds(0);
                waited < backoff && !stop.load();
                waited += std::chrono::milliseconds(poll_interval_ms))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(poll_interval_ms));
            }
            backoff = std::min(backoff*2, reconnect_max);
            continue;
        }
        spdlog::info("Friends: connected to the sidecar at {}", path.string());
        backoff = reconnect_min;
        buffer.clear();

        while(!stop.load()) {
            pollfd waiting{};
            {
                const std::lock_guard lock{fd_mutex};
                if(fd < 0) {
                    break;
                }
                waiting.fd = fd;
            }
            waiting.events = POLLIN;
            const int ready = ::poll(&waiting, 1, poll_interval_ms);
            if(ready < 0) {
                if(errno == EINTR) {
                    continue;
                }
                disconnected("poll failed");
                break;
            }
            if(ready == 0) {
                continue;
            }
            if((waiting.revents & (POLLHUP | POLLERR)) != 0) {
                disconnected("hung up");
                break;
            }

            std::array<char, 8192> chunk{};
            const ssize_t got = ::read(waiting.fd, chunk.data(), chunk.size());
            if(got <= 0) {
                disconnected(got == 0 ? "closed" : "read failed");
                break;
            }
            buffer.append(chunk.data(), static_cast<std::size_t>(got));

            /* Newline-delimited JSON: a snapshot can exceed one read, and two
             * can arrive in one. */
            std::size_t start = 0;
            for(std::size_t end = buffer.find('\n', start);
                end != std::string::npos;
                end = buffer.find('\n', start))
            {
                handle(buffer.substr(start, end - start));
                start = end + 1;
            }
            buffer.erase(0, start);
        }
    }
    disconnected("shutting down");
}

bool socket_provider::impl::send(std::string_view command, std::string_view fields) {
    const std::lock_guard lock{fd_mutex};
    if(fd < 0) {
        spdlog::warn("Friends: no sidecar to send '{}' to", command);
        return false;
    }
    const std::string line = "{\"cmd\":\"" + std::string(command) + "\"" + std::string(fields) + "}\n";
    /* MSG_NOSIGNAL: a sidecar that died between the check and the write must
     * return an error, not raise SIGPIPE in the shell. */
    return ::send(fd, line.data(), line.size(), MSG_NOSIGNAL)
        == static_cast<ssize_t>(line.size());
}

socket_provider::socket_provider(std::filesystem::path socket_path, bool auto_signin)
    : self(std::make_unique<impl>(std::move(socket_path), auto_signin))
{
    self->thread = std::thread([this]{ self->run(); });
}

socket_provider::~socket_provider() {
    self->stop.store(true);
    {
        /* Shut the socket down under the lock so a blocked read returns at once
         * instead of waiting out its poll slice. */
        const std::lock_guard lock{self->fd_mutex};
        if(self->fd >= 0) {
            ::shutdown(self->fd, SHUT_RDWR);
        }
    }
    if(self->thread.joinable()) {
        self->thread.join();
    }
}

bool socket_provider::signed_in() const {
    const std::lock_guard lock{self->mutex};
    return self->signed_in;
}

std::vector<friend_info> socket_provider::list() const {
    const std::lock_guard lock{self->mutex};
    /* Signed out, the column is genuinely blank — no cached Friends leak through
     * (2026-08-16). The sidecar may still be holding its last snapshot
     * while it reconnects or after a sign-out, so the gate is enforced here rather
     * than trusted to arrive empty. This is the friends.cppm contract: "Signed
     * out, this is empty." */
    if(!self->signed_in) {
        return {};
    }
    return self->friends;
}

std::uint64_t socket_provider::revision() const {
    const std::lock_guard lock{self->mutex};
    return self->rev;
}

bool socket_provider::connected() const {
    const std::lock_guard lock{self->mutex};
    return self->connected;
}

std::string socket_provider::detail() const {
    const std::lock_guard lock{self->mutex};
    return self->detail;
}

bool socket_provider::sign_in() {
    return self->send("sign_in");
}

bool socket_provider::sign_out() {
    return self->send("sign_out");
}

/*
 * Straight through to the sidecar, one line each, one gateway op each. The word
 * on the wire is Discord's rather than the console's — the mapping lives here so
 * the sidecar stays a thin relay:
 *
 *     online        -> "online"
 *     not_available -> "dnd"        (the console's `msg_afk`, chosen not inferred)
 *     offline       -> "invisible"  (ours; no PS3 state matches)
 *     in_game       -> "online"     (never set by hand; it is an observation)
 */
bool socket_provider::request_profile(const std::string& id) {
    /* One line, one HTTP read on the far side, cached there. Sent from opening a
     * profile screen and nowhere else. */
    if(id.empty()) { return false; }
    return self->send("fetch_profile", ",\"id\":\"" + id + "\"");
}

/*
 * **Show it now, publish it after.** Both setters change *our own record* in the
 * cached list and bump the revision before the command even goes out, so the
 * column and any open profile redraw on the next frame instead of waiting for
 * Discord to acknowledge and the sidecar to push a fresh snapshot (by request,
 * 2026-08-20: the XMB takes a second to catch up and it should not).
 *
 * The sidecar's snapshot is still the truth: when it arrives it overwrites this.
 * That is the point — an optimistic edit that is wrong gets corrected a moment
 * later, and one that is right is simply already on screen.
 */
void socket_provider::impl_apply_locally(const std::function<void(friend_info&)>& edit) {
    std::lock_guard lock(self->mutex);
    for(auto& f : self->friends) {
        if(!f.is_me) { continue; }
        edit(f);
        self->rev++;
        return;
    }
}

bool socket_provider::set_status(friend_status status) {
    const char* value = "online";
    switch(status) {
        /*
         * **Not Available is `idle`.** It was `dnd` for a few hours on
         * 2026-08-20, on the reasoning that idle is something Discord sets *for*
         * you while `msg_afk` is a state you choose. That was wrong in the way
         * that matters: it made the mapping **lossy and asymmetric**. Reading,
         * the sidecar turned both `idle` and `dnd` into Not Available; writing,
         * Not Available went out as `dnd` — so a Friend saw a red dot when you
         * had asked for amber, and a round trip through the two directions did
         * not land where it started. With Do Not Disturb now a state of its own
         * (see the enum), each console word maps to exactly one Discord word and
         * back again, and Not Available takes the yellow one it always looked
         * like on the badge.
         */
        case friend_status::not_available:  value = "idle"; break;
        case friend_status::do_not_disturb: value = "dnd"; break;
        case friend_status::offline:        value = "invisible"; break;
        case friend_status::online:
        case friend_status::in_game:        value = "online"; break;
    }
    impl_apply_locally([status](friend_info& f) { f.status = status; });
    return self->send("set_status", std::string(",\"value\":\"") + value + "\"");
}

bool socket_provider::set_comment(const std::string& comment) {
    /* Minimal JSON escaping — a comment is free text and can carry quotes and
     * backslashes, and a malformed line is dropped by the sidecar with a warning
     * rather than acted on. */
    std::string escaped;
    escaped.reserve(comment.size() + 8);
    for(char c : comment) {
        switch(c) {
            case '"':  escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': break;
            case '\t': escaped += "\\t"; break;
            default:   escaped += c; break;
        }
    }
    impl_apply_locally([&comment](friend_info& f) { f.comment = comment; });
    return self->send("set_comment", ",\"value\":\"" + escaped + "\"");
}

bool socket_provider::set_auto_signin(bool enabled) {
    return self->send("set_auto_signin", enabled ? ",\"value\":true" : ",\"value\":false");
}

}

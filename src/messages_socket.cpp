/* XMB Phoenix — the Message Box provider that talks to the sidecar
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

module phoenix.messages;

import spdlog;

namespace messages {

namespace {

constexpr auto reconnect_min = std::chrono::seconds(1);
constexpr auto reconnect_max = std::chrono::seconds(30);
constexpr int poll_interval_ms = 250;

box box_from(std::string_view name) {
    return name == "sent" ? box::sent : box::received;
}

std::chrono::system_clock::time_point time_from(const std::string& text) {
    std::tm tm{};
    if(::strptime(text.c_str(), "%Y-%m-%dT%H:%M:%S", &tm) == nullptr) {
        return {};
    }
    const std::time_t seconds = ::timegm(&tm);
    if(seconds == static_cast<std::time_t>(-1)) {
        return {};
    }
    return std::chrono::system_clock::from_time_t(seconds);
}

}

struct socket_provider::impl {
    std::filesystem::path path;

    mutable std::mutex mutex;
    std::vector<message_info> messages;
    std::uint64_t rev = 1;
    bool signed_in = false;
    bool connected = false;

    std::atomic<bool> stop{false};
    std::mutex fd_mutex;
    int fd = -1;
    std::thread thread;

    explicit impl(std::filesystem::path p) : path(std::move(p)) {}

    void run();
    bool connect_once();
    void handle(const std::string& line);
    void disconnected(const char* why);
    bool send_line(std::string_view json);
};

void socket_provider::impl::handle(const std::string& line) {
    nlohmann::json message;
    try {
        message = nlohmann::json::parse(line);
    } catch(const nlohmann::json::exception& e) {
        spdlog::warn("Messages: unparseable line from the sidecar: {}", e.what());
        return;
    }
    /* One socket carries both snapshots; the Friends provider reads "friends",
     * we read "messages", each ignores the other's. */
    const auto type = message.value("type", std::string{});
    if(type != "messages") {
        return;
    }

    std::vector<message_info> parsed;
    for(const auto& entry : message.value("messages", nlohmann::json::array())) {
        message_info m;
        m.id = entry.value("id", std::string{});
        if(m.id.empty()) {
            continue;
        }
        m.which = box_from(entry.value("box", std::string{"received"}));
        m.correspondent_id = entry.value("correspondent_id", std::string{});
        m.correspondent_name = entry.value("correspondent_name", std::string{});
        m.subject = entry.value("subject", std::string{});
        m.body = entry.value("body", std::string{});
        if(auto w = entry.value("when", std::string{}); !w.empty()) {
            m.when = time_from(w);
        }
        m.read = entry.value("read", true);
        m.has_attachment = entry.value("has_attachment", false);
        parsed.push_back(std::move(m));
    }

    const std::lock_guard lock{mutex};
    messages = std::move(parsed);
    signed_in = message.value("signed_in", false);
    connected = true;
    rev++;
    spdlog::debug("Messages: snapshot, signed {}, {} message(s)",
        signed_in ? "in" : "out", messages.size());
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
        spdlog::info("Messages: sidecar gone ({})", why);
    }
    connected = false;
    signed_in = false;
    messages.clear();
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
        spdlog::error("Messages: socket path too long: {}", text);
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
            for(auto waited = std::chrono::milliseconds(0);
                waited < backoff && !stop.load();
                waited += std::chrono::milliseconds(poll_interval_ms))
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(poll_interval_ms));
            }
            backoff = std::min(backoff*2, reconnect_max);
            continue;
        }
        spdlog::info("Messages: connected to the sidecar at {}", path.string());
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

            std::array<char, 16384> chunk{};
            const ssize_t got = ::read(waiting.fd, chunk.data(), chunk.size());
            if(got <= 0) {
                disconnected(got == 0 ? "closed" : "read failed");
                break;
            }
            buffer.append(chunk.data(), static_cast<std::size_t>(got));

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

bool socket_provider::impl::send_line(std::string_view json) {
    const std::lock_guard lock{fd_mutex};
    if(fd < 0) {
        spdlog::warn("Messages: no sidecar to send to");
        return false;
    }
    std::string line{json};
    line.push_back('\n');
    return ::send(fd, line.data(), line.size(), MSG_NOSIGNAL)
        == static_cast<ssize_t>(line.size());
}

socket_provider::socket_provider(std::filesystem::path socket_path)
    : self(std::make_unique<impl>(std::move(socket_path)))
{
    self->thread = std::thread([this]{ self->run(); });
}

socket_provider::~socket_provider() {
    self->stop.store(true);
    {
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

std::vector<message_info> socket_provider::list() const {
    const std::lock_guard lock{self->mutex};
    /* Signed out, both boxes are empty — no cached messages leak through while the
     * sidecar reconnects or after a sign-out (2026-08-16), matching the
     * messages.cppm contract and the Friends column's own gate. */
    if(!self->signed_in) {
        return {};
    }
    return self->messages;
}

std::uint64_t socket_provider::revision() const {
    const std::lock_guard lock{self->mutex};
    return self->rev;
}

bool socket_provider::send(const std::string& to_id, const std::string& body) {
    nlohmann::json j{{"cmd", "send_message"}, {"to", to_id}, {"body", body}};
    return self->send_line(j.dump());
}

bool socket_provider::mark_read(const std::string& id) {
    nlohmann::json j{{"cmd", "mark_read"}, {"id", id}};
    return self->send_line(j.dump());
}

bool socket_provider::remove(const std::string& id) {
    nlohmann::json j{{"cmd", "delete_message"}, {"id", id}};
    return self->send_line(j.dump());
}

bool socket_provider::set_protected(const std::string& /*id*/, bool /*on*/) {
    /* Protection is XMB Phoenix-local state with no Discord equivalent (§1.5a); the
     * sidecar has nowhere to put it yet, so this is not offered over the socket. */
    return false;
}

}

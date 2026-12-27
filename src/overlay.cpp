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
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <sys/syscall.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include <SDL2/SDL_gamecontroller.h>

module phoenix.overlay;

import spdlog;
import phoenix.desktop;
import phoenix.pad_keys;
import phoenix.steam;

namespace overlay {

namespace {

using clock = std::chrono::steady_clock;

constexpr std::uint16_t vendor_sony = 0x054c;
constexpr std::uint16_t vendor_valve = 0x28de;

/* A PS press shorter than this opens or closes the overlay. A longer hold is
 * left alone, because holding it is how a pad is switched off. */
constexpr auto tap_limit = std::chrono::milliseconds(700);
/* How long to wait for the pad to come to rest before giving it back anyway. */
constexpr auto release_limit = std::chrono::milliseconds(1500);
constexpr auto rescan_interval = std::chrono::seconds(2);

template<std::size_t Bits>
using bitset_words = std::array<unsigned long, (Bits + 8*sizeof(long) - 1)/(8*sizeof(long))>;

template<typename Words>
bool has_bit(const Words& words, unsigned int bit) {
    constexpr auto width = 8*sizeof(long);
    return (words[bit/width] >> (bit % width)) & 1ul;
}

std::filesystem::path socket_path() {
    const char* runtime = std::getenv("XDG_RUNTIME_DIR");
    return std::filesystem::path(runtime && *runtime ? runtime : "/tmp") / "xmb-phoenix" / "overlay.sock";
}

int connect_to(const std::filesystem::path& path) {
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if(fd < 0) {
        return -1;
    }
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto text = path.string();
    if(text.size() >= sizeof(address.sun_path)) {
        ::close(fd);
        return -1;
    }
    std::memcpy(address.sun_path, text.c_str(), text.size());
    if(::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

struct pad {
    int fd = -1;
    std::string node;
    std::string name;
    std::uint16_t vendor = 0;
    bool grabbed = false;
    std::map<int, input_absinfo> axes;
    clock::time_point ps_down{};
    int hat_x = 0;
    int hat_y = 0;

    bool any_button_down() const {
        bitset_words<KEY_CNT> keys{};
        if(::ioctl(fd, EVIOCGKEY(sizeof(keys)), keys.data()) < 0) {
            return false;
        }
        return std::ranges::any_of(keys, [](auto word) { return word != 0; });
    }

    int rest_value(const input_absinfo& info) const {
        /* A stick is centred on its range; a trigger and a d-pad rest at the
         * bottom and at zero. */
        return info.minimum < 0 ? 0 : (info.minimum + info.maximum + 1)/2;
    }

    /*
     * Puts the pad at rest in the eyes of whoever else is reading it, then takes
     * it. A grab does not tell the others anything: a game that last heard "stick
     * full forward" goes on walking for as long as the overlay is up. Events
     * written to an evdev node are delivered to its readers like real ones.
     */
    void take() {
        if(grabbed) {
            return;
        }
        std::vector<input_event> quiet;
        const auto push = [&](std::uint16_t type, int code, int value) {
            input_event e{};
            e.type = type;
            e.code = static_cast<std::uint16_t>(code);
            e.value = value;
            quiet.push_back(e);
        };
        bitset_words<KEY_CNT> keys{};
        if(::ioctl(fd, EVIOCGKEY(sizeof(keys)), keys.data()) >= 0) {
            for(int code = BTN_MISC; code < KEY_CNT; code++) {
                if(has_bit(keys, code)) {
                    push(EV_KEY, code, 0);
                }
            }
        }
        for(const auto& [code, info] : axes) {
            const bool trigger = code == ABS_Z || code == ABS_RZ;
            push(EV_ABS, code, trigger ? info.minimum : rest_value(info));
        }
        push(EV_SYN, SYN_REPORT, 0);
        if(::write(fd, quiet.data(), quiet.size()*sizeof(input_event)) < 0) {
            spdlog::warn("Overlay: could not settle \"{}\" first: {}", name, std::strerror(errno));
        }
        if(::ioctl(fd, EVIOCGRAB, 1) != 0) {
            spdlog::warn("Overlay: could not take \"{}\": {}. The game will see its input too",
                name, std::strerror(errno));
            return;
        }
        grabbed = true;
    }

    void give_back() {
        if(grabbed) {
            ::ioctl(fd, EVIOCGRAB, 0);
            grabbed = false;
        }
    }
};

}

struct control::impl {
    std::function<void()> wake;
    std::thread thread;
    int wake_fd = -1;
    int listen_fd = -1;
    std::atomic<bool> stop{false};
    std::atomic<bool> open{false};
    std::atomic<bool> as_mouse{false};
    /* The reader's own view: whether the pads are held, and since when it has
     * been waiting to let go of them. */
    bool holding = false;
    clock::time_point releasing_since{};
    std::vector<pad> pads;
    clock::time_point last_scan{};

    /* The shell that started us, and lines it holds open (see `link`). */
    int shell_pid = 0;
    int shell_fd = -1;
    struct line { int fd; std::string word; };
    std::vector<line> lines;
    [[nodiscard]] const std::string* line_word() const { return lines.empty() ? nullptr : &lines.back().word; }

    /* What is known of Steam's windows while it has been brought up. */
    pad_keys keys;
    clock::time_point last_look{};
    bool shell_in_front = false;
    bool big_picture_in_front = false;
    bool big_picture_seen = false;
    clock::time_point leaving{};
    std::map<long long, clock::time_point> dialogs;     // when each turned up
    std::set<long long> dealt_with;
    /* Its ordinary window can turn up when the shell is long back. */
    static constexpr auto leaving_time = std::chrono::seconds(8);
    [[nodiscard]] bool watching_steam() const {
        const auto* word = line_word();
        return (word && word->starts_with("steam"))
            || (leaving != clock::time_point{} && clock::now() - leaving < leaving_time);
    }
    void look_at_steam();
    void back_to_shell(const std::vector<desktop::window>& all);
    void ps_button();
    [[nodiscard]] bool wants_pads() const { return open || keys.current() != pad_keys::mode::off; }
    std::string launched;

    std::mutex mutex;
    std::vector<command> commands;
    std::vector<pad_event> events;

    void push(command c) {
        {
            std::scoped_lock lock(mutex);
            commands.push_back(c);
        }
        wake();
    }
    void push(pad_event e) {
        std::scoped_lock lock(mutex);
        events.push_back(e);
    }

    void scan();
    bool usable(const pad& p) const;
    void read_pad(pad& p, bool& gone);
    void handle(pad& p, const input_event& e);
    void serve();
    void settle();
    void run();
};

/* Opens every gamepad that is not open yet. A pad is something with a south face
 * button and a PS/Home button, which is what separates it from its own touchpad
 * and motion sensor nodes. */
void control::impl::scan() {
    last_scan = clock::now();
    /* For the tests: only pads whose name contains this. */
    const char* only = std::getenv("PHOENIX_PAD_FILTER");

    std::error_code ec;
    for(const auto& entry : std::filesystem::directory_iterator("/dev/input", ec)) {
        const auto node = entry.path().string();
        if(!entry.path().filename().string().starts_with("event")
            || std::ranges::any_of(pads, [&](const pad& p) { return p.node == node; }))
        {
            continue;
        }
        const int fd = ::open(node.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if(fd < 0) {
            continue;
        }
        bitset_words<KEY_CNT> keys{};
        std::array<char, 256> name{};
        input_id id{};
        ::ioctl(fd, EVIOCGNAME(name.size() - 1), name.data());
        if(::ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys.data()) < 0
            || !has_bit(keys, BTN_SOUTH) || !has_bit(keys, BTN_MODE)
            || (only && std::string_view{name.data()}.find(only) == std::string_view::npos))
        {
            ::close(fd);
            continue;
        }
        ::ioctl(fd, EVIOCGID, &id);

        pad p;
        p.fd = fd;
        p.node = node;
        p.name = name.data();
        p.vendor = id.vendor;
        for(int code : {ABS_X, ABS_Y, ABS_RX, ABS_RY, ABS_Z, ABS_RZ, ABS_HAT0X, ABS_HAT0Y}) {
            input_absinfo info{};
            if(::ioctl(fd, EVIOCGABS(code), &info) >= 0 && info.maximum > info.minimum) {
                p.axes[code] = info;
            }
        }
        spdlog::info("Overlay: reading \"{}\" at {}", p.name, p.node);
        if(holding) {
            p.take();
        }
        pads.push_back(std::move(p));
    }
}

/*
 * Steam mirrors a real pad into a virtual one, so with Steam running each press
 * arrives twice. Both have to be taken from the game, but only one may drive the
 * XMB: the real one, unless the virtual one is all there is.
 */
bool control::impl::usable(const pad& p) const {
    return p.vendor != vendor_valve
        || std::ranges::none_of(pads, [](const pad& other) { return other.vendor != vendor_valve; });
}

void control::impl::handle(pad& p, const input_event& e) {
    if(!usable(p)) {
        return;
    }

    if(e.type == EV_KEY && e.code == BTN_MODE) {
        /* On release, not on press: the game must see the button come back up
         * before the pad is taken away from it. */
        if(e.value == 1) {
            p.ps_down = clock::now();
        } else if(e.value == 0 && p.ps_down != clock::time_point{}) {
            if(clock::now() - p.ps_down < tap_limit) {
                ps_button();
            }
            p.ps_down = {};
        }
        return;
    }
    if(!wants_pads()) {
        return;
    }
    const bool typing = !open;

    const auto button = [&](int code, bool down) {
        if(typing) {
            keys.button(code, down);
            return;
        }
        push(pad_event{pad_event::kind::button, code, down ? 1 : 0});
    };

    if(e.type == EV_KEY && e.value != 2) {
        const bool down = e.value != 0;
        /* Sony's driver reports the face buttons by position; the Xbox one, and
         * Steam's copy of it, by the letter on the cap, which swaps these two. */
        const bool positional = p.vendor == vendor_sony;
        switch(e.code) {
            case BTN_SOUTH:  button(SDL_CONTROLLER_BUTTON_A, down); break;
            case BTN_EAST:   button(SDL_CONTROLLER_BUTTON_B, down); break;
            case BTN_NORTH:  button(positional ? SDL_CONTROLLER_BUTTON_Y : SDL_CONTROLLER_BUTTON_X, down); break;
            case BTN_WEST:   button(positional ? SDL_CONTROLLER_BUTTON_X : SDL_CONTROLLER_BUTTON_Y, down); break;
            case BTN_TL:     button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, down); break;
            case BTN_TR:     button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, down); break;
            case BTN_SELECT: button(SDL_CONTROLLER_BUTTON_BACK, down); break;
            case BTN_START:  button(SDL_CONTROLLER_BUTTON_START, down); break;
            case BTN_THUMBL: button(SDL_CONTROLLER_BUTTON_LEFTSTICK, down); break;
            case BTN_THUMBR: button(SDL_CONTROLLER_BUTTON_RIGHTSTICK, down); break;
            case BTN_DPAD_UP:    button(SDL_CONTROLLER_BUTTON_DPAD_UP, down); break;
            case BTN_DPAD_DOWN:  button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, down); break;
            case BTN_DPAD_LEFT:  button(SDL_CONTROLLER_BUTTON_DPAD_LEFT, down); break;
            case BTN_DPAD_RIGHT: button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, down); break;
            default: break;
        }
        return;
    }
    if(e.type != EV_ABS) {
        return;
    }

    const auto hat = [&](int& last, int negative, int positive) {
        const int now = e.value < 0 ? -1 : (e.value > 0 ? 1 : 0);
        if(now == last) {
            return;
        }
        if(last != 0) { button(last < 0 ? negative : positive, false); }
        if(now != 0)  { button(now < 0 ? negative : positive, true); }
        last = now;
    };
    if(e.code == ABS_HAT0X) {
        hat(p.hat_x, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
        return;
    }
    if(e.code == ABS_HAT0Y) {
        hat(p.hat_y, SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
        return;
    }

    const auto it = p.axes.find(e.code);
    if(it == p.axes.end()) {
        return;
    }
    const auto& range = it->second;
    const double part = static_cast<double>(e.value - range.minimum)/(range.maximum - range.minimum);
    const auto axis = [&](int code, double value) {
        if(typing) {
            keys.axis(code, static_cast<int>(std::clamp(value, -32768.0, 32767.0)));
            return;
        }
        push(pad_event{pad_event::kind::axis, code, static_cast<int>(std::clamp(value, -32768.0, 32767.0))});
    };
    const double stick = part*65535.0 - 32768.0;
    switch(e.code) {
        case ABS_X:  axis(SDL_CONTROLLER_AXIS_LEFTX, stick); break;
        case ABS_Y:  axis(SDL_CONTROLLER_AXIS_LEFTY, stick); break;
        case ABS_RX: axis(SDL_CONTROLLER_AXIS_RIGHTX, stick); break;
        case ABS_RY: axis(SDL_CONTROLLER_AXIS_RIGHTY, stick); break;
        case ABS_Z:  axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, part*32767.0); break;
        case ABS_RZ: axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, part*32767.0); break;
        default: break;
    }
}

void control::impl::read_pad(pad& p, bool& gone) {
    std::array<input_event, 64> buffer{};
    for(;;) {
        const auto n = ::read(p.fd, buffer.data(), sizeof(buffer));
        if(n < 0) {
            gone = errno != EAGAIN && errno != EINTR;
            return;
        }
        for(std::size_t i = 0; i < static_cast<std::size_t>(n)/sizeof(input_event); i++) {
            handle(p, buffer[i]);
        }
        if(static_cast<std::size_t>(n) < sizeof(buffer)) {
            return;
        }
    }
}

void control::impl::serve() {
    const int client = ::accept4(listen_fd, nullptr, nullptr, SOCK_CLOEXEC);
    if(client < 0) {
        return;
    }
    /* One word per connection, from our own `ctl`. The wait is bounded so that a
     * client which connects and says nothing cannot hold the pads up. */
    timeval limit{.tv_sec = 0, .tv_usec = 200'000};
    ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    std::array<char, 256> buffer{};
    const auto n = ::recv(client, buffer.data(), buffer.size() - 1, 0);
    std::string word(buffer.data(), n > 0 ? static_cast<std::size_t>(n) : 0);
    while(!word.empty() && std::isspace(static_cast<unsigned char>(word.back()))) {
        word.pop_back();
    }

    std::string answer = "ok\n";
    if(word == "toggle")      { push(command::toggle); }
    else if(word == "show")   { push(command::show); }
    else if(word == "hide")   { push(command::hide); }
    else if(word == "quit")   { push(command::quit); }
    else if(word == "front" || word.starts_with("steam ")) {
        ::send(client, "ok\n", 3, MSG_NOSIGNAL);
        ::fcntl(client, F_SETFL, O_NONBLOCK);
        lines.push_back({client, word});
        last_look = {};
        if(word == "front") {
            return;     // Steam may still be putting its windows away
        }
        big_picture_seen = big_picture_in_front = shell_in_front = false;
        leaving = {};
        dialogs.clear();
        dealt_with.clear();
        return;
    } else if(word.starts_with("launched ")) {
        {
            std::scoped_lock lock(mutex);
            launched = word.substr(9);
        }
        push(command::launched);
    }
    else if(word == "status") { answer = open ? "open\n" : "closed\n"; }
    else                      { answer = "unknown command\n"; }
    [[maybe_unused]] auto sent = ::send(client, answer.data(), answer.size(), MSG_NOSIGNAL);
    ::close(client);
}

/*
 * The PS button belongs to whatever is on screen: over a game it opens the XMB,
 * in the XMB it goes back to the game, and in Steam it goes back to the XMB.
 */
void control::impl::ps_button() {
    const auto* word = line_word();
    if(open || !word) {
        push(command::toggle);
    } else if(*word == "front") {
        ::send(lines.back().fd, "ps\n", 3, MSG_NOSIGNAL);
    } else if(big_picture_in_front) {
        steam::open("steam://close/bigpicture");
        leaving = clock::now();
    } else if(!shell_in_front) {
        if(keys.current() == pad_keys::mode::off) {
            push(command::toggle);      // a game started from the store
        } else if(const auto all = desktop::windows()) {
            back_to_shell(*all);        // a dialog; it stays, behind the shell
        }
    }
}

void control::impl::back_to_shell(const std::vector<desktop::window>& all) {
    const auto shell = std::ranges::find(all, shell_pid, &desktop::window::pid);
    if(shell != all.end() && !shell->focused) {
        desktop::focus(*shell);
    }
}

/*
 * While the shell has Steam up: which of its windows is in front decides what the
 * pad does, and the ones nobody asked for are kept off the screen.
 *
 * Starting a game puts up a small "Launching" window that goes by itself. It is
 * given a few seconds behind the shell, and only one that is still there after
 * that has a question to ask. Leaving Big Picture opens the client's ordinary
 * window; closing it is what sends it to the background.
 */
void control::impl::look_at_steam() {
    if(!watching_steam()) {
        keys.set_mode(as_mouse && !open ? pad_keys::mode::mouse : pad_keys::mode::off);
        return;
    }
    const auto now = clock::now();
    if(now - last_look < std::chrono::milliseconds(250)) {
        return;
    }
    last_look = now;
    const auto all = desktop::windows();
    if(!all) {
        return;
    }
    const auto front = std::ranges::find(*all, true, &desktop::window::focused);
    const bool big = std::ranges::any_of(*all, steam::is_big_picture);
    shell_in_front = front != all->end() && front->pid == shell_pid;
    big_picture_in_front = front != all->end() && steam::is_big_picture(*front);

    auto mode = pad_keys::mode::off;
    if(big) {
        big_picture_seen = true;
        dialogs.clear();
        if(!big_picture_in_front && shell_in_front && leaving == clock::time_point{}) {
            desktop::focus(*std::ranges::find_if(*all, steam::is_big_picture));
        }
        /* A client we did not start reads the pad itself. */
        if(big_picture_in_front && steam::leaves_pads_alone()) {
            mode = pad_keys::mode::big_picture;
        }
    } else if(big_picture_seen) {
        if(leaving == clock::time_point{}) {
            leaving = now;
        }
        if(now - leaving < leaving_time) {
            bool any = false;
            for(const auto& w : *all) {
                if(steam::is_window(w)) {
                    any = true;
                    if(dealt_with.insert(w.id).second) { desktop::close(w); }
                }
            }
            if(any || front == all->end()) { back_to_shell(*all); }
        }
    } else {
        for(const auto& w : *all) {
            if(!steam::is_window(w)) {
                continue;
            }
            const auto up = now - dialogs.try_emplace(w.id, now).first->second;
            if(up < std::chrono::seconds(4)) {
                if(w.focused) { back_to_shell(*all); }
            } else if(shell_in_front && dealt_with.insert(w.id).second) {
                desktop::focus(w);
            } else if(w.focused) {
                mode = pad_keys::mode::mouse;
            }
        }
    }
    keys.set_mode(mode);
}

/* Brings the grab into line with whether the pads are ours just now. */
void control::impl::settle() {
    if(wants_pads()) {
        releasing_since = {};
        if(!holding) {
            holding = true;
            for(auto& p : pads) {
                p.take();
            }
        }
        return;
    }
    if(!holding) {
        return;
    }
    const auto now = clock::now();
    if(releasing_since == clock::time_point{}) {
        releasing_since = now;
    }
    const bool busy = std::ranges::any_of(pads, [](const pad& p) { return p.any_button_down(); });
    if(busy && now - releasing_since < release_limit) {
        return;
    }
    for(auto& p : pads) {
        p.give_back();
    }
    holding = false;
    releasing_since = {};
    /* A game quit from up here leaves nothing with the focus. */
    if(shell_pid > 0) {
        if(const auto all = desktop::windows(); all && std::ranges::none_of(*all, &desktop::window::focused)) {
            back_to_shell(*all);
        }
    }
}

void control::impl::run() {
    while(!stop) {
        if(clock::now() - last_scan >= rescan_interval) {
            scan();
        }
        look_at_steam();
        settle();
        keys.tick();

        std::vector<pollfd> fds;
        fds.push_back({wake_fd, POLLIN, 0});
        fds.push_back({listen_fd, POLLIN, 0});
        for(const auto& p : pads) {
            fds.push_back({p.fd, POLLIN, 0});
        }
        for(const auto& l : lines) {
            fds.push_back({l.fd, POLLIN, 0});
        }
        if(shell_fd >= 0) {
            fds.push_back({shell_fd, POLLIN, 0});
        }
        const int timeout = keys.moving() ? 8 : holding && !wants_pads() ? 10 : watching_steam() ? 250 : 2000;
        if(::poll(fds.data(), fds.size(), timeout) <= 0) {
            continue;
        }
        if(fds[0].revents & POLLIN) {
            std::uint64_t count{};
            [[maybe_unused]] auto n = ::read(wake_fd, &count, sizeof(count));
        }
        if(shell_fd >= 0 && fds.back().revents != 0) {
            spdlog::info("Overlay: the shell has gone");
            ::close(shell_fd);
            shell_fd = -1;
            push(command::quit);
        }
        const std::size_t first_line = 2 + pads.size(), line_count = lines.size();
        std::set<int> let_go;
        for(std::size_t i = 0; i < line_count; i++) {
            if(fds[first_line + i].revents != 0) {     // it never says any more: this is the end of it
                let_go.insert(lines[i].fd);
            }
        }
        std::erase_if(lines, [&](const line& l) {
            if(let_go.contains(l.fd)) { ::close(l.fd); return true; }
            return false;
        });
        if(fds[1].revents & POLLIN) {
            serve();
        }

        std::vector<std::string> lost;
        bool got = false;
        for(std::size_t i = 0; i < pads.size(); i++) {
            if(fds[i + 2].revents == 0) {
                continue;
            }
            bool gone = (fds[i + 2].revents & (POLLERR | POLLHUP | POLLNVAL)) != 0;
            if(!gone) {
                read_pad(pads[i], gone);
                got = true;
            }
            if(gone) {
                lost.push_back(pads[i].node);
            }
        }
        std::erase_if(pads, [&](const pad& p) {
            if(std::ranges::find(lost, p.node) == lost.end()) {
                return false;
            }
            spdlog::info("Overlay: \"{}\" is gone", p.name);
            ::close(p.fd);
            return true;
        });
        if(got && open) {
            wake();
        }
    }
    keys.set_mode(pad_keys::mode::off);
    for(auto& p : pads) {
        p.give_back();
        ::close(p.fd);
    }
    pads.clear();
    for(const auto& l : lines) {
        ::close(l.fd);
    }
}

control::control(std::function<void()> wake) : self(std::make_unique<impl>()) {
    self->wake = std::move(wake);
}

control::~control() {
    self->stop = true;
    if(self->wake_fd >= 0) {
        const std::uint64_t one = 1;
        [[maybe_unused]] auto n = ::write(self->wake_fd, &one, sizeof(one));
    }
    if(self->thread.joinable()) {
        self->thread.join();
    }
    if(self->listen_fd >= 0) {
        ::close(self->listen_fd);
        std::error_code ec;
        std::filesystem::remove(socket_path(), ec);
    }
    if(self->wake_fd >= 0) {
        ::close(self->wake_fd);
    }
}

bool control::start(int shell) {
    self->shell_pid = shell;
    const auto path = socket_path();
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);

    if(const int probe = connect_to(path); probe >= 0) {
        ::close(probe);
        spdlog::error("An XMB Phoenix overlay is already running");
        return false;
    }
    /* Nobody answered, so whatever is there was left by one that died. */
    std::filesystem::remove(path, ec);

    self->listen_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const auto text = path.string();
    if(self->listen_fd < 0 || text.size() >= sizeof(address.sun_path)) {
        spdlog::error("Overlay: cannot make a socket at {}", text);
        return false;
    }
    std::memcpy(address.sun_path, text.c_str(), text.size());
    if(::bind(self->listen_fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0
        || ::chmod(text.c_str(), 0600) != 0 || ::listen(self->listen_fd, 4) != 0)
    {
        spdlog::error("Overlay: cannot listen on {}: {}", text, std::strerror(errno));
        return false;
    }
    self->wake_fd = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if(shell > 0) {
        self->shell_fd = static_cast<int>(::syscall(SYS_pidfd_open, shell, 0));
    }
    self->thread = std::thread([this]{ self->run(); });
    return true;
}

std::vector<command> control::take_commands() {
    std::scoped_lock lock(self->mutex);
    return std::exchange(self->commands, {});
}

std::vector<pad_event> control::take_pad_events() {
    std::scoped_lock lock(self->mutex);
    return std::exchange(self->events, {});
}

std::string control::launched_game() {
    std::scoped_lock lock(self->mutex);
    return self->launched;
}

void control::set_mouse(bool on) {
    self->as_mouse = on;
    const std::uint64_t one = 1;
    [[maybe_unused]] auto n = ::write(self->wake_fd, &one, sizeof(one));
}
bool control::mouse() const { return self->as_mouse; }

void control::set_open(bool open) {
    self->open = open;
    const std::uint64_t one = 1;
    [[maybe_unused]] auto n = ::write(self->wake_fd, &one, sizeof(one));
}

link::~link() { hold({}); }

void link::hold(const std::string& word) {
    const auto now = clock::now();
    if(word == held && (fd >= 0 || word.empty() || now - tried < std::chrono::seconds(1))) {
        return;
    }
    if(fd >= 0) {
        ::close(fd);
        fd = -1;
    }
    held = word;
    if(word.empty()) {
        return;
    }
    tried = now;
    fd = connect_to(socket_path());
    if(fd >= 0) {
        ::send(fd, word.data(), word.size(), MSG_NOSIGNAL);
        ::fcntl(fd, F_SETFL, O_NONBLOCK);
    }
}

bool link::ps_pressed() {
    if(fd < 0) {
        return false;
    }
    std::array<char, 64> buffer{};
    const auto n = ::recv(fd, buffer.data(), buffer.size(), 0);
    if(n == 0) {        // the overlay has gone; `hold` tries again
        ::close(fd);
        fd = -1;
    }
    return n > 0 && std::string_view(buffer.data(), static_cast<std::size_t>(n)).find("ps") != std::string_view::npos;
}

void link::tell(const std::string& words) {
    if(const int fd = connect_to(socket_path()); fd >= 0) {
        ::send(fd, words.data(), words.size(), MSG_NOSIGNAL);
        ::close(fd);
    }
}

int send_command(const std::string& word) {
    const int fd = connect_to(socket_path());
    if(fd < 0) {
        std::cerr << "xmb-phoenix: no overlay is running\n";
        return 1;
    }
    [[maybe_unused]] auto sent = ::send(fd, word.data(), word.size(), MSG_NOSIGNAL);
    std::array<char, 128> buffer{};
    const auto n = ::recv(fd, buffer.data(), buffer.size() - 1, 0);
    ::close(fd);
    const std::string answer(buffer.data(), n > 0 ? static_cast<std::size_t>(n) : 0);
    std::cout << answer;
    return answer.empty() || answer.starts_with("unknown") ? 1 : 0;
}

}

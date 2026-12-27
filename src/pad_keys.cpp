/* XMB Phoenix — a controller as keyboard and mouse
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
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>

#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>

#include <xcb/xcb.h>
#include <xcb/xtest.h>

#include <SDL2/SDL_gamecontroller.h>

module phoenix.pad_keys;

import spdlog;
import phoenix.stage;

namespace {

/* Stands in for the triggers, which are axes, among the buttons. */
constexpr int left_trigger = 1000, right_trigger = 1001;
constexpr int stick_on = 18000, stick_off = 12000, trigger_on = 12000, trigger_off = 6000;
constexpr float dead_zone = 0.16f;
constexpr float pointer_speed = 1500.0f;   // pixels a second, all the way over
constexpr float wheel_speed = 14.0f;       // notches a second

float lean(int value) {
    const float v = std::clamp(static_cast<float>(value)/32767.0f, -1.0f, 1.0f);
    const float a = std::max(0.0f, (std::abs(v) - dead_zone)/(1.0f - dead_zone));
    return std::copysign(a*a, v);       // fine near the middle
}

}

/*
 * Big Picture's own table of keys that stand for controller buttons, from the
 * client's interface code (steamui, `strKey`): F1 the Steam button, F3 and F4 the
 * upper two face buttons, F6 and F7 the shoulders, with Shift the triggers and
 * with Ctrl the sticks pressed in, F8 and F9 the two in the middle.
 */
pad_keys::chord pad_keys::key_for(int code) const {
    switch(code) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:    return {KEY_UP};
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  return {KEY_DOWN};
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  return {KEY_LEFT};
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return {KEY_RIGHT};
        case SDL_CONTROLLER_BUTTON_B:          return {KEY_ESC};
        default: break;
    }
    if(now == mode::big_picture) {
        switch(code) {
            case SDL_CONTROLLER_BUTTON_A:             return {KEY_ENTER};
            case SDL_CONTROLLER_BUTTON_X:             return {KEY_F3};
            case SDL_CONTROLLER_BUTTON_Y:             return {KEY_F4};
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return {KEY_F6};
            case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return {KEY_F7};
            case left_trigger:                        return {KEY_F6, KEY_LEFTSHIFT};
            case right_trigger:                       return {KEY_F7, KEY_LEFTSHIFT};
            case SDL_CONTROLLER_BUTTON_LEFTSTICK:     return {KEY_F6, KEY_LEFTCTRL};
            case SDL_CONTROLLER_BUTTON_RIGHTSTICK:    return {KEY_F7, KEY_LEFTCTRL};
            case SDL_CONTROLLER_BUTTON_BACK:          return {KEY_F8};
            case SDL_CONTROLLER_BUTTON_START:         return {KEY_F9};
            default: return {};
        }
    }
    switch(code) {
        case SDL_CONTROLLER_BUTTON_A:
        case right_trigger:                       return {BTN_LEFT};
        case SDL_CONTROLLER_BUTTON_X:
        case left_trigger:                        return {BTN_RIGHT};
        case SDL_CONTROLLER_BUTTON_Y:
        case SDL_CONTROLLER_BUTTON_START:         return {KEY_ENTER};
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER:  return {KEY_TAB, KEY_LEFTSHIFT};
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return {KEY_TAB};
        default: return {};
    }
}

pad_keys::~pad_keys() {
    set_mode(mode::off);
    if(fd >= 0) {
        ::close(fd);
    }
    if(server) {
        xcb_disconnect(server);
    }
}

bool pad_keys::open() {
    if(fd >= 0 || server) {
        return true;
    }
    /* For the tests: what would be typed goes to a file, not to the desktop. */
    if(const char* file = std::getenv("PHOENIX_KEYS_LOG")) {
        fd = ::open(file, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0600);
        return fd >= 0;
    }
    if(!stage::inside()) {
        return false;       // it would land in whatever the desktop has in front
    }
    server = xcb_connect(nullptr, nullptr);
    if(xcb_connection_has_error(server)) {
        spdlog::warn("Controller as keyboard: no X display");
        xcb_disconnect(std::exchange(server, nullptr));
        return false;
    }
    return true;
}

void pad_keys::send(int type, int code, int value) {
    if(fd >= 0) {
        if(type != EV_SYN) {
            const auto line = std::to_string(type) + " " + std::to_string(code) + " " + std::to_string(value) + "\n";
            [[maybe_unused]] auto n = ::write(fd, line.data(), line.size());
        }
        return;
    }
    if(!server) {
        return;
    }
    const auto fake = [this](int kind, int detail, int dx = 0, int dy = 0) {
        xcb_test_fake_input(server, static_cast<std::uint8_t>(kind), static_cast<std::uint8_t>(detail), XCB_CURRENT_TIME,
            XCB_NONE, static_cast<std::int16_t>(dx), static_cast<std::int16_t>(dy), 0);
    };
    if(type == EV_SYN) {
        xcb_flush(server);
    } else if(type == EV_REL && (code == REL_X || code == REL_Y)) {
        fake(XCB_MOTION_NOTIFY, 1, code == REL_X ? value : 0, code == REL_Y ? value : 0);     // 1: by, not to
    } else if(type == EV_REL) {
        for(int i = 0; i < std::abs(value); i++) {      // X has the wheel as two buttons
            fake(XCB_BUTTON_PRESS, value > 0 ? 4 : 5);
            fake(XCB_BUTTON_RELEASE, value > 0 ? 4 : 5);
        }
    } else if(code == BTN_LEFT || code == BTN_RIGHT) {
        fake(value != 0 ? XCB_BUTTON_PRESS : XCB_BUTTON_RELEASE, code == BTN_LEFT ? 1 : 3);
    } else {
        fake(value != 0 ? XCB_KEY_PRESS : XCB_KEY_RELEASE, code + 8);     // X counts the kernel's codes from 8
    }
}

bool pad_keys::set_mode(mode m) {
    if(m == now) {
        return true;
    }
    for(const auto& [button, what] : std::exchange(held, {})) {
        send(EV_KEY, what.key, 0);
        if(what.with != 0) { send(EV_KEY, what.with, 0); }
    }
    send(EV_SYN, SYN_REPORT, 0);
    leaning.clear();
    x = y = scroll = dx = dy = wheel = 0.0f;
    now = m;
    return m == mode::off || open();
}

void pad_keys::press(int code, bool down) {
    if(!down) {
        if(const auto it = held.find(code); it != held.end()) {
            send(EV_KEY, it->second.key, 0);
            if(it->second.with != 0) { send(EV_KEY, it->second.with, 0); }
            send(EV_SYN, SYN_REPORT, 0);
            held.erase(it);
        }
        return;
    }
    const auto what = key_for(code);
    if(what.key == 0 || held.contains(code)) {
        return;
    }
    if(what.with != 0) { send(EV_KEY, what.with, 1); }
    send(EV_KEY, what.key, 1);
    send(EV_SYN, SYN_REPORT, 0);
    held[code] = what;
}

void pad_keys::button(int code, bool down) {
    if(now != mode::off) {
        press(code, down);
    }
}

void pad_keys::direction(int stick, int code, bool on) {
    if(on == leaning.contains(stick)) {
        return;
    }
    on ? static_cast<void>(leaning.insert(stick)) : static_cast<void>(leaning.erase(stick));
    press(code, on);
}

void pad_keys::axis(int code, int value) {
    if(now == mode::off) {
        return;
    }
    const auto past = [this, value](int which, int on, int off) {
        return leaning.contains(which) ? value > off : value > on;
    };
    if(code == SDL_CONTROLLER_AXIS_TRIGGERLEFT || code == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) {
        const int as = code == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? left_trigger : right_trigger;
        direction(as, as, past(as, trigger_on, trigger_off));
        return;
    }
    if(moving() == false) {
        last = std::chrono::steady_clock::now();
    }
    if(code == SDL_CONTROLLER_AXIS_RIGHTY) {
        scroll = lean(value);
        return;
    }
    if(code != SDL_CONTROLLER_AXIS_LEFTX && code != SDL_CONTROLLER_AXIS_LEFTY) {
        return;
    }
    const bool across = code == SDL_CONTROLLER_AXIS_LEFTX;
    if(now == mode::mouse) {
        (across ? x : y) = lean(value);
        return;
    }
    const int back = across ? SDL_CONTROLLER_BUTTON_DPAD_LEFT : SDL_CONTROLLER_BUTTON_DPAD_UP;
    const int on = across ? SDL_CONTROLLER_BUTTON_DPAD_RIGHT : SDL_CONTROLLER_BUTTON_DPAD_DOWN;
    direction(2000 + on, on, leaning.contains(2000 + on) ? value > stick_off : value > stick_on);
    direction(2000 + back, back, leaning.contains(2000 + back) ? value < -stick_off : value < -stick_on);
}

bool pad_keys::moving() const {
    return now != mode::off && (x != 0.0f || y != 0.0f || scroll != 0.0f);
}

void pad_keys::tick() {
    if(!moving()) {
        return;
    }
    const auto at = std::chrono::steady_clock::now();
    const float dt = std::min(0.05f, std::chrono::duration<float>(at - std::exchange(last, at)).count());
    const auto whole = [](float& sum, float add) {
        sum += add;
        const float w = std::trunc(sum);
        sum -= w;
        return static_cast<int>(w);
    };
    const int mx = whole(dx, x*pointer_speed*dt), my = whole(dy, y*pointer_speed*dt);
    const int notch = whole(wheel, -scroll*wheel_speed*dt);
    if(mx != 0) { send(EV_REL, REL_X, mx); }
    if(my != 0) { send(EV_REL, REL_Y, my); }
    if(notch != 0) { send(EV_REL, REL_WHEEL, notch); }
    if(mx != 0 || my != 0 || notch != 0) { send(EV_SYN, SYN_REPORT, 0); }
}

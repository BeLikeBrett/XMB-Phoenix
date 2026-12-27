/* XMB Phoenix — Steam Store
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
#include <optional>
#include <string>
#include <vector>

module phoenix.app;
import :steam_store;

import dreamrender;
import glm;
import i18n;
import spdlog;
import phoenix.desktop;
import phoenix.steam;
import :component;
import :message_overlay;

using namespace mfk::i18n::literals;

namespace app {

namespace {
float seconds_since(std::chrono::steady_clock::time_point t) {
    return std::chrono::duration<float>(std::chrono::steady_clock::now() - t).count();
}
float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}
}

steam_store::~steam_store() {
    if(shell) {
        shell->hold_pads({});
        shell->get_window()->set_idle(false);
        shell->set_media_playing(false);
    }
}

float steam_store::black() const {
    return lifting_since ? lifting_from*(1.0f - smooth(seconds_since(*lifting_since)/fade_seconds))
        : smooth(seconds_since(since)/fade_seconds);
}

void steam_store::lift() {
    if(!lifting_since) {
        lifting_from = black();
        lifting_since = clock::now();
    }
}

result steam_store::tick(app::shell* xmb) {
    if(!shell) {
        shell = xmb;
        xmb->set_media_playing(true);
        xmb->hold_pads("steam store");
    }
    if(lifting_since) {
        xmb->get_window()->set_idle(false);
        return black() <= 0.0f ? result::close : result::success;
    }
    if(black() < 1.0f) {
        return result::success;
    }
    if(!asked) {
        asked = clock::now();
        steam::open("steam://open/bigpicture");
    }

    const bool focused = xmb->get_window()->focused();
    xmb->get_window()->set_idle(!focused);
    if(clock::now() - looked < std::chrono::milliseconds(300)) {
        return result::success;
    }
    looked = clock::now();
    const auto all = desktop::windows();
    const bool up = all ? std::ranges::any_of(*all, steam::is_big_picture) : !focused;
    if(up && !up_since) {
        up_since = clock::now();
    }
    /* It opens on its home screen, and takes a moment to listen. */
    if(up && !shop_asked && seconds_since(*up_since) > 1.5f) {
        shop_asked = true;
        steam::open("steam://openurl/https://store.steampowered.com/");
    }
    if(up_since && !up && focused) {
        lift();
    } else if(!up_since && focused && seconds_since(*asked) > patience_seconds) {
        spdlog::warn("Steam Store: Big Picture did not come up");
        lift();
        xmb->emplace_overlay<app::message_overlay>("Steam Store"_(), "Steam did not open."_(),
            std::vector<std::string>{"OK"_()}, [](unsigned int){});
    }
    return result::success;
}

void steam_store::render(dreamrender::gui_renderer& renderer, app::shell* xmb) {
    const float alpha = black();
    if(alpha <= 0.0f) {
        return;
    }
    renderer.draw_rect(glm::vec2{0.0f, 0.0f}, glm::vec2{1.0f, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, alpha));
    const float waited = seconds_since(since) - busy_after_seconds;
    if(waited > 0.0f && !lifting_since && !up_since) {
        xmb->render_clock_glyph(renderer, std::min(1.0f, waited/0.4f), true);
    }
}

result steam_store::on_action(action a) {
    if(a == action::cancel && black() >= 1.0f && !up_since) {
        lift();
        return result::success | result::back_sound;
    }
    return result::success;
}

}

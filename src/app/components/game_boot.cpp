/* XMB Phoenix — starting a game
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
#include <functional>
#include <optional>
#include <string>
#include <vector>

module phoenix.app;
import :game_boot;

import dreamrender;
import glm;
import spdlog;
import i18n;
import phoenix.overlay;
import phoenix.steam;
import phoenix.session;
import :component;
import :main_menu;
import :message_overlay;

using namespace mfk::i18n::literals;

namespace app {

game_boot::~game_boot() {
    if(shell) {
        shell->hold_pads({});
        shell->get_window()->set_idle(false);
        shell->set_media_playing(false);
    }
}

float game_boot::black() const {
    const auto now = clock::now();
    if(lifting_since) {
        const float t = std::chrono::duration<float>(now - *lifting_since).count()/fade_in_seconds;
        return lifting_from*(1.0f - smoothstep01(std::clamp(t, 0.0f, 1.0f)));
    }
    const float t = std::chrono::duration<float>(now - since).count()/fade_out_seconds;
    return smoothstep01(std::clamp(t, 0.0f, 1.0f));
}

void game_boot::lift() {
    if(!lifting_since) {
        lifting_from = black();
        lifting_since = clock::now();
    }
}

result game_boot::tick(app::shell* xmb) {
    const auto now = clock::now();
    if(!shell) {
        shell = xmb;
        xmb->set_media_playing(true);   // the shell's own music goes with the picture
        if(xmb->black_below()) {
            since -= std::chrono::seconds(1);   // one game was quit for this one
        }
    }
    if(lifting_since) {
        xmb->get_window()->set_idle(false);
        return black() <= 0.0f ? result::close : result::success;
    }

    const auto game = session::current();
    /* Steam may have a question first, and needs the pad to be answered. */
    xmb->hold_pads(game_id.starts_with("steam") && !window_since && !running_since ? "steam" : "");
    const bool alive = game.state != session::state::idle && game.game_id == game_id;
    const bool focused = xmb->get_window()->focused();
    const auto seconds = [now](clock::time_point t) { return std::chrono::duration<float>(now - t).count(); };

    if(alive && game.state == session::state::running && !running_since) {
        running_since = now;
    }
    if(alive && game.window && !window_since) {
        window_since = now;
    }

    /* Over a running desktop: the overlay closes, and the game is what it
     * uncovers. Where nobody can say whether there is a window, a few seconds
     * after the process turns up is the best guess there is. */
    if(xmb->get_ingame_mode() && xmb->on_back_out) {
        if(handed_over) {
            return xmb->ingame_open() || xmb->ingame_fade() <= 0.1f ? result::close : result::success;
        }
        const bool up = window_since ? seconds(*window_since) > 0.4f
            : running_since && seconds(*running_since) > (game.windows_known ? 45.0f : 5.0f);
        if(up) {
            handed_over = true;
            xmb->on_back_out();
        } else if(!alive && seconds(since) > untracked_seconds) {
            lift();
        }
        return result::success;
    }

    /* What takes the screen first may be a window of Steam's, which is not it. */
    if(!focused && black() >= 1.0f && (!game.windows_known || window_since || running_since)) {
        behind = true;
    }
    xmb->get_window()->set_idle(behind && !focused);
    if(behind) {
        /* Back to us: the game has gone, or whoever is playing came looking. */
        if(focused) {
            lift();
        }
    } else if(!alive) {
        /* It ended, or never came. Some titles cannot be followed at all and
         * read as neither from the first second, so those get a moment. */
        if(running_since || seconds(since) > untracked_seconds) {
            lift();
        }
    } else if((window_since && seconds(*window_since) > 6.0f)
        || (running_since && seconds(*running_since) > 45.0f))
    {
        /* Up, but not over us: on another screen, say. */
        lift();
    }
    return result::success;
}

void game_boot::render(dreamrender::gui_renderer& renderer, app::shell* xmb) {
    const float alpha = black();
    if(alpha <= 0.0f) {
        return;
    }
    renderer.draw_rect(glm::vec2{0.0f, 0.0f}, glm::vec2{1.0f, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, alpha));

    const float waited = std::chrono::duration<float>(clock::now() - since).count() - busy_after_seconds;
    if(waited > 0.0f && !lifting_since && !behind) {
        xmb->render_clock_glyph(renderer, std::min(1.0f, waited/0.4f), true);
    }
}

result game_boot::on_action(action a) {
    /* Circle brings the shell back while the game carries on loading. Everything
     * else is swallowed: there is nothing on screen to press it on. */
    if(a == action::cancel && black() >= 1.0f && !handed_over) {
        lift();
        return result::success | result::back_sound;
    }
    return result::success;
}

game_quit::~game_quit() {
    if(shell) {
        shell->set_media_playing(false);
    }
}

float game_quit::black() const {
    const auto now = clock::now();
    const auto part = [now](clock::time_point t) {
        return smoothstep01(std::clamp(std::chrono::duration<float>(now - t).count()/fade_seconds, 0.0f, 1.0f));
    };
    return lifting_since ? 1.0f - part(*lifting_since) : part(since);
}

result game_quit::tick(app::shell* xmb) {
    const auto now = clock::now();
    if(!shell) {
        shell = xmb;
        xmb->set_media_playing(true);
    }
    if(lifting_since) {
        return black() <= 0.0f ? result::close : result::success;
    }
    if(!asked) {
        if(black() >= 1.0f) {
            asked = now;
            session::quit_current();
        }
        return result::success;
    }
    if(session::current().state == session::state::idle) {
        if(!gone) {
            gone = now;
            if(then) {
                /* It puts a screen of its own over this one, and this one goes
                 * once that is black. */
                then();
                return result::success;
            }
            if(xmb->get_ingame_mode() && xmb->on_back_out) {
                xmb->on_back_out();     // the shell itself is below, coming out of black
                return result::success;
            }
        }
        const float waited = std::chrono::duration<float>(now - *gone).count();
        if(then) {
            return waited > 1.0f ? result::close : result::success;
        }
        if(xmb->get_ingame_mode() && xmb->on_back_out) {
            return xmb->ingame_open() || xmb->ingame_fade() <= 0.1f ? result::close : result::success;
        }
        lifting_since = now;
    } else if(std::chrono::duration<float>(now - *asked).count() > patience_seconds) {
        lifting_since = now;
        xmb->emplace_overlay<message_overlay>("Quit Game"_(),
            "The game is not responding.\nDo you want to force it to quit?\nAnything it has not saved is lost."_(),
            std::vector<std::string>{"Yes"_(), "No"_()},
            [xmb](unsigned int choice) {
                if(choice == 0) {
                    session::quit_current(true);
                    xmb->emplace_overlay<game_quit>();
                }
            }, true, []{}, 1u);
    }
    return result::success;
}

void game_quit::render(dreamrender::gui_renderer& renderer, app::shell* xmb) {
    const float alpha = black();
    renderer.draw_rect(glm::vec2{0.0f, 0.0f}, glm::vec2{1.0f, 1.0f}, glm::vec4(0.0f, 0.0f, 0.0f, alpha));
    const float waited = asked ? std::chrono::duration<float>(clock::now() - *asked).count() - busy_after_seconds : 0.0f;
    if(waited > 0.0f && !gone && !lifting_since) {
        xmb->render_clock_glyph(renderer, std::min(1.0f, waited/0.4f), true);
    }
}

void with_nothing_running(app::shell* xmb, std::function<void()> then) {
    if(session::current().state == session::state::idle) {
        then();
        return;
    }
    /* `msg_need_quit_game_to_operate_ask`. */
    xmb->emplace_overlay<message_overlay>("Quit Game"_(),
        "To perform this operation, you must quit the game.\nDo you want to quit the game now?"_(),
        std::vector<std::string>{"Yes"_(), "No"_()},
        [xmb, then = std::move(then)](unsigned int choice) {
            if(choice == 0) { xmb->emplace_overlay<game_quit>(then); }
        }, true);
}

void with_steam(app::shell* xmb, std::function<void()> then) {
    if(!steam::elsewhere()) {
        then();
        return;
    }
    xmb->emplace_overlay<message_overlay>("Steam"_(),
        "Steam is open on the desktop.\nIt has to close and open again in here, and anything running from it closes too.\nDo you want to continue?"_(),
        std::vector<std::string>{"Yes"_(), "No"_()},
        [then = std::move(then)](unsigned int choice) { if(choice == 0) { then(); } }, true);
}

result open_store(app::shell* xmb) {
    const auto now = session::current();
    if(now.game_id == session::store_id && session::show_game()) {
        return result::success | result::ok_sound;
    }
    with_nothing_running(xmb, [xmb] {
        with_steam(xmb, [xmb] {
            session::open_store();
            if(!xmb->get_ingame_mode()) {
                overlay::link::tell(std::string{"launched "} + session::store_id);
            }
            xmb->emplace_overlay<game_boot>("Steam Store"_(), session::store_id);
        });
    });
    return result::success | result::ok_sound;
}

}

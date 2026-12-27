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

#include <chrono>
#include <functional>
#include <optional>
#include <string>

export module phoenix.app:game_boot;

import dreamrender;
import glm;
import phoenix.session;
import :component;

namespace app {

/*
 * What the screen does between choosing a game and being back from it: the
 * shell goes to black, stays black behind the game, and comes back out of black
 * once the game is gone.
 *
 * In the shell proper the game's own window covers ours, and losing the focus to
 * it is how we know it is up. Over a running desktop (`--overlay`) it is ours
 * that covers the game's, so the black is lifted by closing the overlay.
 */
export class game_boot : public component, public action_receiver {
    public:
        game_boot(std::string title, std::string game_id) :
            title(std::move(title)), game_id(std::move(game_id)) {}
        ~game_boot() override;

        result tick(app::shell*) override;
        void render(dreamrender::gui_renderer& renderer, app::shell*) override;
        result on_action(action a) override;

        [[nodiscard]] bool is_opaque() const override { return true; }
        [[nodiscard]] float shell_visibility() const override { return black() >= 1.0f ? -1.0f : 1.0f; }
        [[nodiscard]] bool covers_background() const override { return black() >= 1.0f; }
    private:
        using clock = std::chrono::steady_clock;

        [[nodiscard]] float black() const;
        void lift();

        std::string title;
        std::string game_id;
        clock::time_point since = clock::now();
        std::optional<clock::time_point> running_since;
        std::optional<clock::time_point> lifting_since;
        float lifting_from = 1.0f;
        app::shell* shell = nullptr;
        /* The game's window has taken the screen from ours. */
        bool behind = false;
        bool handed_over = false;
        std::optional<clock::time_point> window_since;

        /* Not measured: no capture of a console starting a game exists here. */
        static constexpr float fade_out_seconds = 0.45f;
        static constexpr float fade_in_seconds = 0.70f;
        /* A game under Proton can take a minute to show anything. After this long
         * the console's busy sign says that something is happening. */
        static constexpr float busy_after_seconds = 2.5f;
        static constexpr float untracked_seconds = 8.0f;
};

/* Steam's store, on this screen like a game. */
export result open_store(app::shell* xmb);
/* Runs `then`, asking first where that takes Steam off the desktop. */
export void with_steam(app::shell* xmb, std::function<void()> then);

}

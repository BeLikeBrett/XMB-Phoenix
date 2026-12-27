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

#include <chrono>
#include <optional>

export module phoenix.app:steam_store;

import dreamrender;
import :component;

namespace app {

/*
 * The store: the screen goes black, Steam's Big Picture comes up on its shop
 * front, and when it closes the shell comes back out of black.
 *
 * The windows and the pad are looked after by the overlay for as long as we hold
 * the "steam store" line to it (overlay.cppm). Behind a window that fills the
 * screen this one is hardly ever drawn, so nothing here can be in a hurry.
 */
export class steam_store : public component, public action_receiver {
    public:
        ~steam_store() override;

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

        clock::time_point since = clock::now();
        std::optional<clock::time_point> asked, up_since, lifting_since;
        clock::time_point looked{};
        bool shop_asked = false;
        float lifting_from = 1.0f;
        app::shell* shell = nullptr;

        static constexpr float fade_seconds = 0.45f;
        static constexpr float busy_after_seconds = 1.5f;
        /* A client that has to update itself first takes this long and longer. */
        static constexpr float patience_seconds = 90.0f;
};

}

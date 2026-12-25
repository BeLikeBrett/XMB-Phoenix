/* This file is a part of the OpenXMB desktop experience project.
 * Copyright (C) 2025-2026 Syndromatic Ltd. All rights reserved
 * Designed by Kavish Krishnakumar in Manchester.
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
#include <string>

export module openxmb.app:startup_overlay;

import dreamrender;
import glm;
import spdlog;
import openxmb.config;
import :component;

namespace app {

// Simple boot splash: plays startup jingle and fades text in/out
export class startup_overlay : public component {
  public:
    startup_overlay() = default;
    ~startup_overlay() override;

    result tick(app::shell*) override;
    void render(dreamrender::gui_renderer& renderer, app::shell*) override;
    // Opaque so menus do not render behind the intro (PS3-like behavior)
    [[nodiscard]] bool is_opaque() const override { return true; }
    /* No fade *in*. The shell's overlay fade ramps an overlay up from fully
     * transparent over 400 ms, and there is a lit wave behind this one: fading
     * it in showed the crossbar's background for a fifth of a second before the
     * black arrived, which is the one thing a boot splash must not do (Brett,
     * 2026-08-15). It is black from its first frame and dissolves out on its
     * own timeline. */
    [[nodiscard]] bool do_fade_in() const override { return false; }
    /* No shell fade *out* either. The dissolve here already ends on a crossbar
     * at full strength (see shell_visibility), and the shell's own 400 ms
     * fade-in of the menu after an overlay closes would drop it back to nothing
     * and bring it up a second time. */
    [[nodiscard]] bool do_fade_out() const override { return false; }
    [[nodiscard]] float shell_visibility() const override;

  private:
    [[nodiscard]] float black_alpha() const;

    using time_point = std::chrono::time_point<std::chrono::steady_clock>;
    time_point start_time { std::chrono::steady_clock::now() };
    void* startup_sound { nullptr };
    int startup_channel { -1 };
    bool started_audio { false };
    bool fading_audio { false };
    /* True when the console's coldboot chime is the sound that loaded. */
    bool is_coldboot { false };

    /* How long the splash stays up.
     *
     * The console's chime is audible from 0.50 s to 8.61 s inside a 10.016 s
     * file. Holding the black through all of it is faithful but too slow to
     * boot into (Brett, 2026-08-12), so the splash is cut short and the chime
     * is faded out under the dissolve rather than played to the end. It was 6 s;
     * two more came off on 2026-08-15, leaving 4 — the last 1.1 s of that is
     * the dissolve, so the black itself holds for 2.9 s.
     *
     * The placeholder jingle is short and keeps the 2.5 s it always had: it is
     * already barely longer than the 1.1 s dissolve, and taking two seconds off
     * it would leave no hold at all. */
    constexpr static auto coldboot_duration = std::chrono::milliseconds(4000);
    /* The ambience rises a little slower than the picture arrives, so it is
     * still settling when the crossbar is already there rather than snapping to
     * volume with it. */
    constexpr static auto ambience_fade_in = std::chrono::milliseconds(1800);
    constexpr static auto jingle_duration = std::chrono::milliseconds(2500);
};

}

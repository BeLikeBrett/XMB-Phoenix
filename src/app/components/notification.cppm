/* XMB Phoenix — the notification toasts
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
#include <cstddef>
#include <deque>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

export module phoenix.app:notification;

import dreamrender;
import glm;

export namespace app {

/*
 * The toast that slides in at the top right when a Friend comes online or a
 * message arrives (docs/NOTIFICATIONS.md).
 *
 * **Not an overlay.** It draws over whatever screen is up and takes no input,
 * so it is a shell-owned drawable rather than something on the overlay stack —
 * the same arrangement as the clock bar and the prompt row.
 *
 * The console's `page_notification` (system_plugin, §7.2) has two shapes and
 * this has the same two:
 *
 *   `notification_a`  one line of text beside an icon
 *   `notification_b`  three lines beside an icon
 *
 * **The geometry is measured, not guessed** — off two HDMI captures of a real
 * console, calibrated against the clock bar (docs/NOTIFICATIONS.md §3a). Where
 * it came from is recorded beside each number in the .cpp, because no RCO
 * carries a position (they are all 0, set at runtime) and no `AnimTree` carries
 * the motion, so the footage is the only source there is.
 *
 * The **wording** the shell puts in these is Sony's own, out of
 * `system_plugin`'s text tree (§3b), and the console **queues** toasts rather
 * than stacking them (§3c).
 *
 * What is still a choice rather than a finding: the **sound**, and the relative
 * sizes of the second and third lines. Both are marked where they are made.
 */
class notification_center {
    public:
        /* Which icon rides on the plate. One per firmware texture; the name is
         * the firmware's, minus the `tex_notification_` prefix. */
        enum class kind {
            plain,            // tex_notification, no icon at all
            info,
            caution,
            friend_,
            music,
            settings,
            headset,
            keypad,
            mediaserver,      // Sony's `mediasever` typo lives in the filename
            psbutton,
            trophy_bronze,
            trophy_silver,
            trophy_gold,
            trophy_platinum,
        };

        /* One line: the console's `notification_a`. */
        void raise(kind icon, std::string line);
        /* Three lines: `notification_b`. Empty lines are dropped, so this also
         * serves a two-line toast. */
        void raise(kind icon, std::vector<std::string> lines);

        /* Drawn last, over everything. */
        void render(dreamrender::gui_renderer& renderer, class shell* xmb);

        /* True while a toast is on screen or waiting to be. The caller uses it
         * to decide whether raising another one now would stack. */
        [[nodiscard]] bool busy() const { return current.has_value() || !waiting.empty(); }

        /* True only while one is actually *drawn* — which is what the clock bar
         * asks, because it yields that corner to a toast and wants it back the
         * moment the toast is gone, not when the queue finally empties. */
        [[nodiscard]] bool visible() const { return current.has_value(); }

        /* Throw everything away — signing out, say, where the queue is about to
         * be meaningless. */
        void clear() { waiting.clear(); current.reset(); recent.clear(); }

        /*
         * **The burst policy is ours, not the console's.** A PS3 saw a Friend
         * come online every few minutes; Discord hands over twenty presence
         * changes in a second when a large guild reconnects, and the console
         * never had to survive that (docs/NOTIFICATIONS.md §5.2).
         *
         * Two rules, both deliberately dumb:
         *   * an identical toast already waiting is not queued twice;
         *   * at most `max_per_minute` in any rolling minute, and the rest are
         *     dropped with **one** line in the log — never an on-screen "and 12
         *     more", which the console had no concept of.
         */
        static constexpr std::size_t max_per_minute = 8;

        /*
         * **Measured off real footage** (docs/NOTIFICATIONS.md §3a). Four toasts
         * timed on a 1080p HDMI capture ran 5.0, 5.0, 4.5 and 5.5 seconds, so
         * five is the console's dwell and not a guess any more.
         */
        static constexpr float dwell_seconds = 5.0f;
        /*
         * And it **fades in place** rather than sliding: at 30 fps the plate's
         * right edge never moves. The rise measured 0.10-0.13 s and the fall
         * 0.07-0.10 s, so these are the middle of each.
         */
        static constexpr float fade_in_seconds  = 0.12f;
        static constexpr float fade_out_seconds = 0.09f;

    private:
        struct toast {
            kind icon = kind::info;
            std::vector<std::string> lines;
        };

        using clock = std::chrono::steady_clock;
        using time_point = std::chrono::time_point<clock>;

        std::deque<toast> waiting;
        /* When the last few were raised, for the rolling-minute cap. */
        std::deque<time_point> recent;
        std::size_t dropped = 0;
        std::optional<toast> current;
        time_point started;
        /* One geometry line per toast, not one per frame. */
        bool logged = false;

        /* The firmware texture name for an icon, or empty for `plain`. */
        [[nodiscard]] static std::string_view texture_for(kind icon);
        /* 0 while off screen right, 1 fully in. */
        [[nodiscard]] float slide_at(float age) const;
};

}

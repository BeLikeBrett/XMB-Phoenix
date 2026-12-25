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

export module openxmb.debug;

export namespace openxmb::debug {
    // Global toggle for interface/UI graphics debugging
    inline bool interfacefx_debug = false;
    // Helper to avoid repeating logs every frame
    inline bool interfacefx_debug_once_atlas_logged = false;

    /*
     * Open the on-screen keyboard as soon as the shell is up, and print what it
     * returns. `--osk-demo`, or OPENXMB_OSK_DEMO=1.
     *
     * A harness hook, not a feature. The OSK's real entry point is four levels
     * down a column (Friends -> Message Box -> Create Message), and the headless
     * driver's held keys auto-repeat past any of those (docs/TESTING.md S1), so
     * without this the keyboard cannot be driven headless at all — and
     * CLAUDE.md rule 5 says a milestone is not done until it has been run.
     */
    inline bool osk_demo = false;

    /*
     * Open the compose card as soon as the shell is up, pre-filled the way a
     * reply is, and print what it would send. `--compose-demo`, or
     * OPENXMB_COMPOSE_DEMO=1.
     *
     * Same reason as `osk_demo`: the real entry point is *five* levels down
     * (Friends -> Message Box -> Received -> a message -> Reply), one deeper than
     * the keyboard, so the auto-repeat problem is worse there. The demo **never
     * sends** — its send handler only logs, so the screen can be driven all the
     * way to the Send button without a DM leaving the machine.
     */
    inline bool compose_demo = false;

    /*
     * Open the message card in **read** mode, the way arriving from the Message
     * Box does. `--message-demo`, or OPENXMB_MESSAGE_DEMO=1.
     *
     * Its own flag because read and compose are different screens: the console
     * rules the header rows when reading and boxes them when composing, and the
     * only hardware capture we have of this screen
     * (`docs/data/friends-manual/ps3-message-read-screen.png`) is of the read one.
     * Without this there is no way to put the two side by side.
     */
    inline bool message_demo = false;

    /*
     * Open a Friend's **profile** screen as soon as the shell is up, with a
     * cast that exercises the option row's conditions. `--profile-demo`, or
     * OPENXMB_PROFILE_DEMO=1.
     *
     * Its own hook for the same reason the others have theirs: the real entry
     * point is X on a row four levels into a column, and the headless driver's
     * held keys auto-repeat past that (docs/TESTING.md S1).
     */
    inline bool profile_demo = false;

    /*
     * Open the **Comment** screen as soon as the shell is up, pre-filled.
     * `--comment-demo`, or OPENXMB_COMMENT_DEMO=1.
     *
     * Its own hook for the reason all the others have theirs: the real entry
     * point is △ on your own row in the Friends column and then a menu choice,
     * which the headless driver's auto-repeat walks straight past
     * (docs/TESTING.md S1). This screen was laid out off a photograph, so being
     * able to render it and *measure* the result is the only way to check the
     * numbers.
     */
    inline bool comment_demo = false;

    /*
     * Raise a run of **notification toasts** as soon as the shell is up, one of
     * each shape. `--notify-demo`, or OPENXMB_NOTIFY_DEMO=1.
     *
     * The toast is the one screen whose whole content is *timing* — a slide in,
     * a dwell, a slide out — and a headless frame dump is the only way to check
     * timing without watching it. It also has no real trigger yet on a machine
     * with no Friends online, which would otherwise make it unrenderable on
     * demand (docs/NOTIFICATIONS.md §5.7).
     */
    inline bool notify_demo = false;
}

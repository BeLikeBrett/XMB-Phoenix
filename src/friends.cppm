/* XMB Phoenix — the Friends provider seam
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
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module phoenix.friends;

export namespace friends {

/*
 * The console's own presence set (docs/FRIENDS.md §1.2), not any backend's.
 * A provider maps its own vocabulary onto this and the shell never sees the
 * original — that is the whole point of the seam.
 */
enum class friend_status {
    online,
    not_available,
    /*
     * **Do Not Disturb — ours, not the console's** (2026-08-20).
     *
     * No PS3 firmware string exists for it: `explore_category_friend` and
     * `profile_plugin` carry `msg_online` and `msg_afk` and nothing else, so this
     * is a **deliberate divergence**, added for the same reason Offline was
     * (§1.4c) — the provider behind this list is Discord, Discord has the state,
     * and folding it into Not Available threw away a distinction the account
     * really makes. It is the fourth entry on the Status screen and it is not on
     * a real console. Its badge is drawn by us as well; see
     * `tools/ps3-assets/make-dnd-badge.py`.
     */
    do_not_disturb,
    in_game,
    offline,
};

/* Verbatim Sony wording. "Not Available", never "Away" (§1.2, msg_afk).
 *
 * in_game deliberately has no name here: the console puts the *game title*
 * where the status would go (msg_game_title), and no string for "In Game" has
 * been sourced, so the row shows the title and this is never asked for it. */
std::string_view status_name(friend_status status);

/*
 * One Friend. "Friend" is capitalised as a proper noun in every user-facing
 * string, which is Sony's own usage (§1.7).
 */
struct friend_info {
    /* Stable across refreshes and unique within a provider. */
    std::string id;

    std::string display_name;

    /* Either a path to an image or a provider-specific handle the provider
     * knows how to resolve. Empty means "no avatar", and a row with no avatar
     * draws no art rather than a placeholder. */
    std::string avatar;

    friend_status status = friend_status::offline;

    /* What the console shows in place of the status for someone in a game:
     * the game title. Empty for every other status. */
    std::string status_detail;

    /*
     * The Friend's **comment** — the free-text line they set on their profile,
     * which the console shows in a white speech balloon above the Online ID and
     * *only while the row has focus* (docs/FRIENDS.md §1.4b).
     *
     * Deliberately a separate field from `status_detail`. They are different
     * things and they behave differently: the activity line shows in both focus
     * states and is written by whatever the Friend is doing, while the comment
     * is written by the Friend and appears on focus alone. Empty means no
     * comment, and such a row draws **no balloon** rather than an empty one.
     */
    std::string comment;

    /* When they were last seen non-offline. nullopt means "never observed",
     * and such a row carries *no* caption at all — an absent value is displayed
     * as absent (§2.5). Only meaningful for offline Friends. */
    std::optional<std::chrono::system_clock::time_point> last_seen;

    /*
     * **You.** The console puts your own entry at the top of the Friends column,
     * before the Friends themselves, marked not with a status badge but with
     * `tex_indi_Me` — a 300×44 wide strip, "your own entry — a plate, not a
     * badge" (docs/FRIENDS.md §1.4c, table §1.3). This flags that one record.
     *
     * It rides in the same list as the Friends so it flows through the same
     * plumbing, but it is not a Friend: the sort forces it to the very top
     * whatever its name or status, it wears the diamond rather than a status
     * disc, and it never carries a "Last Sign-In" caption. Exactly one record in
     * a list has this set. */
    bool is_me = false;

    /*
     * **The profile screen's third page**, and the one part of this record that
     * exists for a screen rather than for the column (§7.7h).
     *
     * The console's `basic_data2` has a Game Title, a Played date and three
     * "Information" slots. Discord Rich Presence has, for a game that publishes
     * it, exactly `details`, `state` and a party size — three facts — plus a
     * start timestamp. That is a native fit rather than a stretch, and all of it
     * rides the gateway presence that was already arriving, so it costs nothing.
     *
     * `about_me` is the exception: a Discord **bio** needs an HTTP read per
     * person, so it arrives only after the profile screen asks for it
     * (`request_profile`) and is empty until then. Empty draws as absent.
     */
    std::string about_me;

    /*
     * **Steam**, for a Friend who has linked it to Discord and left the
     * connection visible. A PS3 profile has a trophy level and a trophy count and
     * Discord has neither; Steam has both shapes, so this is what fills those two
     * slots. Negative means not known — no link, no key, or a private profile —
     * and absent draws as absent.
     */
    std::string steam_name;
    int steam_level = -1;
    int steam_badges = -1;
    /* Local paths to the capsules of the games they have played lately — what
     * goes in the strip the console fills with recently earned trophies. */
    std::vector<std::string> recent_art;
    std::string activity_details;
    std::string activity_state;
    std::string activity_party;      // "2 of 4"
    std::optional<std::chrono::system_clock::time_point> activity_since;
};

/*
 * Everything the Friends and PlayStation™Network columns are allowed to know.
 *
 * The shell talks to this and nothing else, so where Friends come from is a
 * decision that can change without touching a single line of column code.
 */
class provider {
    public:
        virtual ~provider() = default;

        virtual bool signed_in() const = 0;

        /* Signed out, this is empty — the Friends column is genuinely blank
         * rather than showing a "sign in" row, because sign-in lives in the
         * PlayStation™Network column. */
        virtual std::vector<friend_info> list() const = 0;

        /* Bumped whenever anything above changes, so a column can rebuild on
         * the render thread without diffing the whole list every frame. */
        virtual std::uint64_t revision() const = 0;

        /* What the PlayStation™Network column's one row does. A provider that
         * cannot sign in on demand returns false and the row does nothing. */
        virtual bool sign_in() { return false; }
        /* One word for why signing in is stuck; see socket_provider. */
        virtual std::string detail() const { return {}; }
        virtual bool sign_out() { return false; }

        /*
         * Tell the provider what the **Auto Sign-In** switch now says.
         *
         * It changes nothing about the current session on purpose: the setting
         * decides whether the *next* start signs itself in, so a provider that
         * signed you in or out the moment you flipped it would be doing two
         * jobs with one switch. The shell has already written the value to
         * config.json by the time this is called; this only saves a running
         * provider from having to notice the file changed.
         */
        virtual bool set_auto_signin(bool /*enabled*/) { return false; }

        /*
         * **Your own presence.** Both come from a screen you pressed a button on
         * — Status and Comment on your own row (§7.7f) — and both are one write
         * each. A provider that cannot publish returns false and the screen says
         * so rather than pretending.
         *
         * `set_comment("")` **clears** the comment and is a real request, not a
         * no-op; do not fold it into a falsy check anywhere along the path.
         */
        /*
         * Ask for one person's profile detail — the bio behind "About Me". One
         * request, from opening one profile screen, cached afterwards. A provider
         * that has nothing to fetch returns false and the field stays absent.
         */
        virtual bool request_profile(const std::string& /*id*/) { return false; }

        virtual bool set_status(friend_status /*status*/) { return false; }
        virtual bool set_comment(const std::string& /*comment*/) { return false; }
};

/*
 * A fixed cast, no network and no account, so the grouping and sort rule can be
 * proven deterministically. It is a test fixture and not configuration, hence
 * hardcoded.
 */
class stub_provider : public provider {
    public:
        stub_provider();
        ~stub_provider() override = default;

        bool signed_in() const override { return signed_in_flag; }
        std::vector<friend_info> list() const override;
        std::uint64_t revision() const override { return rev; }

        bool sign_in() override;
        bool sign_out() override;
        bool set_status(friend_status status) override;
        bool set_comment(const std::string& comment) override;

        /* Straight through, for tests and for the headless harness. */
        void set_signed_in(bool value);

    private:
        bool signed_in_flag = false;
        std::uint64_t rev = 1;
        std::vector<friend_info> cast;
};

/*
 * The Friends the sidecar has.
 *
 * XMB Phoenix is C++23 and the only library that can read a Discord friends list is
 * Python, so the account lives in its own process and this talks to it over a
 * Unix socket with newline-delimited JSON (docs/FRIENDS.md §2.3a). What arrives
 * is already in the vocabulary above — the sidecar maps Discord's status set
 * onto the console's before anything is sent — so **this class knows nothing
 * about Discord**, and would serve any sidecar that speaks the protocol.
 *
 * Three properties that matter more than the parsing:
 *
 *  1. **The shell never blocks on it.** One background thread owns the socket;
 *     `list()` and `revision()` take a mutex and copy. If the sidecar is not
 *     running, is killed, or hangs, the column is signed out and the shell is
 *     unaffected — which is the whole reason the account is in another process.
 *  2. **It reconnects, but slowly**, with a capped backoff. There is nothing to
 *     gain from hammering a socket that is not there.
 *  3. **It never asks for data.** The sidecar pushes a snapshot on connect and
 *     on every change; nothing here polls, because a poll on this side would
 *     become a poll against Discord on the other (§2.4-1).
 */
class socket_provider : public provider {
    public:
        /*
         * `auto_signin` is the shell's **Auto Sign-In** switch, and it is applied
         * exactly once — on the first snapshot after this shell connects, the
         * account is made to match it: signed in if the switch is on, signed out
         * if it is off. That one moment is what makes the switch mean anything
         * here, because the sidecar is a long-lived user service that reads the
         * setting when *it* starts, and the XMB is quit and relaunched far more
         * often than the sidecar is. Without this, turning the switch off and
         * restarting the shell would visibly do nothing.
         *
         * Passed in rather than read from config because this seam does not know
         * about the shell's configuration and should not start.
         */
        explicit socket_provider(std::filesystem::path socket_path, bool auto_signin = true);
        ~socket_provider() override;

        socket_provider(const socket_provider&) = delete;
        socket_provider& operator=(const socket_provider&) = delete;

        bool signed_in() const override;
        std::vector<friend_info> list() const override;
        std::uint64_t revision() const override;

        /* Both are a line on the socket and nothing more. The sidecar decides
         * what they mean, and every write it makes to Discord originates in one
         * of these — a button press in the XMB (§2.4-3). */
        bool sign_in() override;
        bool sign_out() override;
        bool set_auto_signin(bool enabled) override;
        bool request_profile(const std::string& id) override;

    private:
        /* Apply an edit to our own record in the cached list and bump the
         * revision, so the UI moves before the sidecar answers. */
        void impl_apply_locally(const std::function<void(friend_info&)>& edit);

    public:
        bool set_status(friend_status status) override;
        bool set_comment(const std::string& comment) override;

        /* Whether the *sidecar* is reachable, which is not the same as being
         * signed in to Discord: no sidecar means no account, but a running
         * sidecar can be signed out, connecting, rate-limited or sitting on a
         * captcha. The PlayStation™Network column shows the difference. */
        bool connected() const;
        /* The sidecar's own word for what it is doing: "disconnected",
         * "connecting", "ready", or "no-plugin" when Discord runs without ours.
         * Passed through rather than interpreted. */
        std::string detail() const override;

    private:
        struct impl;
        std::unique_ptr<impl> self;
};

/* The provider the shell is using. Owns it; there is exactly one. */
provider& current();
void set_provider(std::unique_ptr<provider> p);

/*
 * The ordering rule, which is *presentation* and so lives here rather than in
 * any provider:
 *
 *   every reachable Friend first, in alphabetical order by display name;
 *   offline Friends last, also alphabetical.
 *
 * A deliberate divergence from the console's §1.2 rule (2026-08-15): the
 * console sub-groups the online Friends by presence state and orders the offline
 * ones most-recently-seen first, where this draws a single line — reachable or
 * not — and sorts by name on either side of it. See the implementation.
 *
 * Sorts in place.
 */
void sort_for_display(std::vector<friend_info>& list);

/*
 * "Last Sign-In: 3 Hours Ago", from the console's own coarse ladder (§1.2).
 * Empty string when there is no last_seen, because the console has a string for
 * every bucket and none for "unknown".
 */
std::string last_sign_in_caption(const friend_info& f,
    std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

}

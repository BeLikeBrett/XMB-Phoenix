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

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module phoenix.friends;

import spdlog;

namespace friends {

using namespace std::chrono_literals;

namespace {

/* "Alphabetical" on a list of display names means what a person means by it, so
 * case does not decide the order; the raw string only breaks ties so the sort is
 * stable for two names differing in case alone. */
bool name_less(const std::string& a, const std::string& b) {
    auto fold = [](char c) { return std::tolower(static_cast<unsigned char>(c)); };
    const std::size_t n = std::min(a.size(), b.size());
    for(std::size_t i = 0; i < n; i++) {
        const int x = fold(a[i]);
        const int y = fold(b[i]);
        if(x != y) {
            return x < y;
        }
    }
    if(a.size() != b.size()) {
        return a.size() < b.size();
    }
    return a < b;
}

/* Sony's placeholder is %1. Substituting rather than reformatting keeps the
 * string exactly as the firmware has it. */
std::string fill(std::string_view pattern, std::int64_t value) {
    std::string out{pattern};
    if(auto pos = out.find("%1"); pos != std::string::npos) {
        out.replace(pos, 2, std::to_string(value));
    }
    return out;
}

/*
 * `avatar` is one of the console's own 27 account icons by number, which is
 * what a PS3 account actually wears. An empty one means this Friend has no
 * picture, and the column falls back to the Friends category's own
 * `tex_Avatar_Default` rather than drawing nothing.
 */
friend_info make(std::string id, std::string display_name, friend_status status,
    std::string avatar = {},
    std::string status_detail = {},
    std::optional<std::chrono::system_clock::duration> ago = std::nullopt,
    std::string comment = {})
{
    friend_info f;
    f.id = std::move(id);
    f.display_name = std::move(display_name);
    if(!avatar.empty()) {
        f.avatar = "icons/user/" + avatar + ".png";
    }
    f.status = status;
    f.status_detail = std::move(status_detail);
    f.comment = std::move(comment);
    if(ago) {
        f.last_seen = std::chrono::system_clock::now() - *ago;
    }
    return f;
}

}

std::string_view status_name(friend_status status) {
    switch(status) {
        case friend_status::online:        return "Online";
        case friend_status::not_available: return "Not Available";
        /* Ours. Discord's wording, because the state is Discord's — the console
         * has no string to borrow here (see the header). */
        case friend_status::do_not_disturb: return "Do Not Disturb";
        case friend_status::offline:       return "Offline";
        /* See the header: the console shows the game title here instead, and no
         * string for the state itself has been sourced. */
        case friend_status::in_game:       return {};
    }
    return {};
}

/*
 * The cast is deliberately declared out of order, so a correctly sorted column
 * cannot be the accident of the fixture already being in the right sequence.
 *
 * It covers all four states, has two Friends in every online group so the
 * within-group alphabetical rule is visible, five offline Friends spanning four
 * rungs of the caption ladder, and one offline Friend who has never been
 * observed online and therefore carries no caption at all.
 *
 * Each wears a different one of the console's account icons, drawn from all
 * three families it ships, because a column of eleven identical grey defaults
 * would prove nothing about avatars. Vagabond has none on purpose.
 *
 * **Three Friends carry a comment and eight do not**, deliberately: the balloon
 * is only drawn for a focused row that has one, so a fixture where everybody had
 * a comment could not tell "the balloon is absent because there is no comment"
 * from "the balloon is broken". They are spread across three statuses so the
 * balloon is reachable without walking the whole column.
 */
stub_provider::stub_provider() {
    cast = {
        make("stub:07", "ZeroCooler",  friend_status::online,        "021"),
        make("stub:03", "MidnightRun", friend_status::not_available, "005"),
        make("stub:11", "Tsukiyo",     friend_status::offline,       "007", {}, 150*24h),
        /* AcidBurn sorts first and Vagabond last, and both ends of a column are
         * where a held direction key comes to rest — so a harness that cannot
         * stop on a chosen row can still reach one Friend with a comment and one
         * without (docs/TESTING.md §1). */
        make("stub:02", "AcidBurn",    friend_status::online,        "003", {}, std::nullopt,
             "back on the grid"),
        make("stub:09", "PhantomDust", friend_status::in_game,       "024", "WipEout HD Fury",
             std::nullopt, "zone 40 or bust"),
        make("stub:05", "AlphaWolf",   friend_status::not_available, "012"),
        make("stub:08", "Bluebottle",  friend_status::in_game,       "016", "Demon's Souls"),
        make("stub:01", "Kestrel",     friend_status::offline,       "001", {}, 25min,
             "gone fishing"),
        make("stub:04", "Nightjar",    friend_status::offline,       "019", {}, 3h),
        make("stub:06", "Redshift",    friend_status::offline,       "010", {}, 6*24h),
        make("stub:10", "Vagabond",    friend_status::offline),
    };
    /*
     * **You.** The console puts your own entry at the top of the column, marked
     * with `tex_indi_Me` rather than a status disc, and △ on it opens a
     * *different* menu — Status, Comment, Profile — with nothing to message,
     * delete or block. Without a record carrying `is_me` here there is no row in
     * the fixture to press △ on, so that whole branch could be written but never
     * run (which is exactly where it sat until now).
     *
     * Declared last and named to sort in the middle, so the sort's "me goes
     * first whatever its name or status" rule is doing real work rather than
     * being flattered by the fixture's order.
     */
    auto me = make("stub:00", "Mercury", friend_status::online, "000", {}, std::nullopt,
        "Hello Youtube !");
    me.is_me = true;
    cast.push_back(std::move(me));
}

std::vector<friend_info> stub_provider::list() const {
    if(!signed_in_flag) {
        return {};
    }
    return cast;
}

void stub_provider::set_signed_in(bool value) {
    if(signed_in_flag == value) {
        return;
    }
    signed_in_flag = value;
    rev++;
    spdlog::info("Friends: stub provider is now signed {}", value ? "in" : "out");
}

bool stub_provider::sign_in() {
    set_signed_in(true);
    return true;
}

/*
 * The fixture publishes to itself: the `is_me` record is updated in place and
 * the revision bumped, so the column redraws and the Status and Comment screens
 * can be driven end to end without an account.
 */
bool stub_provider::set_status(friend_status status) {
    for(auto& f : cast) {
        if(!f.is_me) { continue; }
        f.status = status;
        rev++;
        return true;
    }
    return false;
}

bool stub_provider::set_comment(const std::string& comment) {
    for(auto& f : cast) {
        if(!f.is_me) { continue; }
        f.comment = comment;   /* empty clears it, which is a real request */
        rev++;
        return true;
    }
    return false;
}

bool stub_provider::sign_out() {
    set_signed_in(false);
    return true;
}

namespace {

/* There is exactly one provider and it is owned here. It defaults to the stub,
 * so the columns have something to talk to before anything real exists. */
std::unique_ptr<provider>& slot() {
    static std::unique_ptr<provider> instance = std::make_unique<stub_provider>();
    return instance;
}

}

provider& current() {
    return *slot();
}

void set_provider(std::unique_ptr<provider> p) {
    if(!p) {
        return;
    }
    slot() = std::move(p);
}

void sort_for_display(std::vector<friend_info>& list) {
    /*
     * Two groups, alphabetical within each, offline last (2026-08-15).
     *
     * This is a deliberate divergence from the console's own §1.2 rule, which
     * sub-groups the online friends by presence state and orders the offline
     * ones most-recently-seen first. The author wants a plainer list: everyone in
     * name order, with the offline block pinned to the bottom — so the only
     * distinction the sort still draws is "reachable or not". The sort has
     * always been a presentation rule that lives on this side rather than in the
     * provider (§2.3-3), so this is ours to change.
     *
     * `is_offline` as the primary key rather than the full status enum is the
     * whole point: online, Not Available and In Game now sort together by name,
     * and only offline is set apart. `name_less` folds case, so the order is
     * alphabetical the way a person means it. `last_seen` no longer sorts
     * anything — it still feeds the "Last Sign-In" caption, but the caption's
     * order and the row's order are now independent.
     */
    std::ranges::stable_sort(list, [](const friend_info& a, const friend_info& b) {
        /* You are always first, whatever your name or status — the console's own
         * "Me" entry sits above the Friends (docs/FRIENDS.md §1.4c). */
        if(a.is_me != b.is_me) {
            return a.is_me;
        }
        const bool a_offline = a.status == friend_status::offline;
        const bool b_offline = b.status == friend_status::offline;
        if(a_offline != b_offline) {
            return !a_offline;          // reachable friends come first
        }
        return name_less(a.display_name, b.display_name);
    });
}

/*
 * The console's ladder, verbatim, from explore_category_friend's string table:
 *
 *   Last Sign-In: %1 Minutes Ago / %1 Hours Ago / %1 Days Ago / %1 Months Ago
 *   Last Sign-In: 2 or More Years Ago
 *
 * The *strings* are firmware. The *boundaries* are not: nothing sourced says
 * where minutes become hours. Each rung therefore runs to the natural end of
 * its own unit, and the last rung starts at two years because that is where the
 * firmware's own final string starts and there is no "%1 Years Ago" between
 * them. Units are std::chrono's (a month is its 30.436875-day average), so even
 * those numbers are not ours.
 */
std::string last_sign_in_caption(const friend_info& f,
    std::chrono::system_clock::time_point now)
{
    if(!f.last_seen) {
        return {};
    }

    auto ago = now - *f.last_seen;
    if(ago < std::chrono::system_clock::duration::zero()) {
        ago = std::chrono::system_clock::duration::zero();
    }

    if(ago < 1h) {
        /* A Friend seen seconds ago still gets the smallest bucket the console
         * has rather than "0 Minutes Ago", which no firmware string implies. */
        return fill("Last Sign-In: %1 Minutes Ago", std::max<std::int64_t>(1, ago/1min));
    }
    if(ago < std::chrono::days{1}) {
        return fill("Last Sign-In: %1 Hours Ago", ago/1h);
    }
    if(ago < std::chrono::months{1}) {
        return fill("Last Sign-In: %1 Days Ago", ago/std::chrono::days{1});
    }
    if(ago < std::chrono::years{2}) {
        return fill("Last Sign-In: %1 Months Ago", ago/std::chrono::months{1});
    }
    return "Last Sign-In: 2 or More Years Ago";
}

}

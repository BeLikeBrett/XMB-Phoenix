/* OpenXMB — the Friends column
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
#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

module openxmb.app;

import spdlog;
import i18n;
import dreamrender;
import glm;
import openxmb.config;
import openxmb.friends;
import :menu_base;
import :menu_utils;
import :friends_menu;
import :message_box_menu;
import :friend_profile;
import :choice_overlay;
import :comment_view;
import :osk_overlay;
import :message_overlay;
import :message_view;
import openxmb.messages;

using namespace mfk::i18n::literals;

namespace menu {

namespace {

/*
 * An avatar is a handle or a path; this provider's handles happen to be paths
 * relative to the asset directory.
 *
 * A Friend with no picture, or one whose picture has gone missing, gets the
 * Friends category's own `tex_Avatar_Default` — the grey rounded-square face
 * the console itself falls back to. That is a real firmware asset, so the
 * fallback is the console's rather than ours; without the firmware tree the
 * row simply draws no art.
 */
/* Resolve a Friend's avatar handle to a file on disk, or the console's grey
 * default when there is none or it has gone missing. Returns an empty path if
 * even the default is absent (no firmware tree), in which case the row draws no
 * art rather than a stand-in. */
std::filesystem::path resolve_avatar(const std::string& avatar) {
    const auto& assets = config::CONFIG.asset_directory;
    std::error_code ec;

    if(!avatar.empty()) {
        std::filesystem::path path{avatar};
        if(!path.is_absolute()) {
            path = assets / path;
        }
        if(std::filesystem::is_regular_file(path, ec) && !ec) {
            return path;
        }
        spdlog::debug("Friends: no avatar at {}, falling back to the default", path.string());
    }

    ec.clear();
    auto fallback = assets / "icons/icon_friend_avatar.png";
    if(std::filesystem::is_regular_file(fallback, ec) && !ec) {
        return fallback;
    }
    return {};
}

}

std::shared_ptr<dreamrender::texture> friends_menu::avatar_for(const std::string& avatar) {
    /* The key is the *resolved* path, so the console default (shared by every
     * Friend without a picture) is one cache entry, and a Friend who changes
     * picture keys a new one. */
    const auto path = resolve_avatar(avatar);
    const std::string key = path.string();

    if(auto it = avatar_cache.find(key); it != avatar_cache.end()) {
        return it->second;
    }

    auto tex = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
    if(!key.empty()) {
        /* Keep the future. The load runs on the loader's own threads; we wait on
         * all of them together at the end of the rebuild (wait_for_pending_loads)
         * rather than here, so the whole column's avatars load in parallel and a
         * row is never handed a texture that has not finished uploading. */
        pending_loads.push_back(loader.loadTexture(tex.get(), path));
    }
    avatar_cache.emplace(key, tex);
    return tex;
}

void friends_menu::wait_for_pending_loads() {
    /*
     * Why block at all: the loader is asynchronous, so a freshly-queued avatar is
     * not on the GPU for a few frames, and draw_icon draws nothing until it is.
     * On the first build that is 90-odd avatars in flight at once, and scrolling
     * down into rows whose load had not landed yet is exactly the flicker Brett
     * saw ("scrolling up fine, scrolling down horrendous, the pictures unload").
     *
     * So after a rebuild we wait for every load queued *this* rebuild to finish
     * before the column is shown. It is only ever a real wait on the very first
     * build and after a picture changes; every later rebuild reuses cached,
     * already-loaded textures and queues nothing, so this returns at once.
     */
    /* A whole-column budget rather than an unbounded wait: a load that never
     * completes must not freeze the shell. Past the budget the remaining rows
     * simply pop in the old way, which is the rare bad case, not the norm. */
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    for(auto& f : pending_loads) {
        if(!f.valid()) {
            continue;
        }
        const auto now = std::chrono::steady_clock::now();
        if(now >= deadline) {
            break;
        }
        f.wait_for(deadline - now);
    }
    pending_loads.clear();
}

void friends_menu::prune_avatar_cache() {
    /* Drop any cached avatar no row references any more — a Friend who changed
     * picture, or who left the list. Every live row holds a shared_ptr, so a
     * use_count of 1 means this map is the only owner. The default is kept even
     * when unused: it costs one texture and the next signed-out Friend will want
     * it. */
    const std::string default_key = resolve_avatar({}).string();
    for(auto it = avatar_cache.begin(); it != avatar_cache.end();) {
        if(it->first != default_key && it->second.use_count() <= 1) {
            it = avatar_cache.erase(it);
        } else {
            ++it;
        }
    }
}

friends_menu::friends_menu(std::string name, dreamrender::texture&& icon,
    app::shell* xmb, dreamrender::resource_loader& loader)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader)
{
    load_badges();
    rebuild_entries();
}

/*
 * The Message Box row, at the top of the column — a fixed row above your own
 * entry and the Friends, which is where the console puts it (docs/FRIENDS.md
 * §1.4c, confirmed against Sony's own Friends-list screenshot: the fixed rows,
 * then the Online ID, then the Friends). It is a `message_box_menu`, so opening
 * it descends into Create Message / Received / Sent exactly as a submenu.
 *
 * Its icon is the console's own Message Box card — a dark rounded rectangle with
 * a white stamp in the corner (icon_category_messages.png). Because it is not a
 * friend_row, the column draws it as a plain icon-left / label-right row, which
 * is how the console draws every fixed row in this list.
 */
std::unique_ptr<menu_entry> friends_menu::make_message_box_row() {
    return make_simple<message_box_menu>(std::string{"Message Box"},
        config::CONFIG.asset_directory / "icons/icon_category_messages.png",
        loader, xmb, loader);
}

std::shared_ptr<dreamrender::texture> friends_menu::load_shared(const char* relative) {
    auto path = config::CONFIG.asset_directory / relative;
    std::error_code ec;
    if(!std::filesystem::is_regular_file(path, ec) || ec) {
        /* No firmware tree, so no badge. The row draws the avatar and the name
         * and nothing else, rather than a stand-in we drew ourselves. */
        spdlog::debug("Friends: no badge art at {}", path.string());
        return {};
    }
    auto tex = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
    loader.loadTexture(tex.get(), path);
    return tex;
}

/*
 * The four badges a status can wear, loaded once for the column.
 *
 * **No card art is loaded, and none is drawn.** Sony's own Friends-list
 * screenshot shows a light rounded frame hugging the avatar and *nothing* behind
 * the Online ID, and `item_tex_FriendCard*` cannot supply either half of that:
 * `_R` is a solid slab and there is no slab on the console, while `_LROUND`'s
 * border is 9-12 px around a 38x39 window — a quarter of the window's own width
 * — so at any scale that puts the avatar in the window it draws a fat ring, not
 * a thin outline. Scaling it until the ring looked thin would mean inventing the
 * ring's thickness, so the row draws the avatar plain. Which asset produces the
 * outline in the screenshot is an open question; the pieces are still extracted
 * by scripts/fetch-ps3-assets.sh, ready for whoever answers it.
 *
 * `tex_indi_Message`, `tex_indi_None` and `tex_indi_NewRoom` are carried by the
 * asset script but not loaded here: nothing in the provider seam can say a
 * Friend has a message or is in a new chat room, so no row could ever wear
 * them. `tex_indi_Me` is not loaded either — it is 300x44, a wide strip rather
 * than a badge, so your own entry is a differently-shaped element and not a
 * Friend row with a different badge (docs/FRIENDS.md §1.4b). Nothing is sourced
 * about how that element is laid out, so it is left out rather than guessed at.
 */
void friends_menu::load_badges() {
    badge_online        = load_shared("icons/friend/indi_online.png");
    badge_not_available = load_shared("icons/friend/indi_not_available.png");
    /* **Not a firmware texture.** There is no `tex_indi_*` for Do Not Disturb
     * because the console has no such state; this one is generated onto the
     * console's own 26 px disc by tools/ps3-assets/make-dnd-badge.py, which
     * scripts/fetch-ps3-assets.sh runs, so it appears and disappears with the
     * rest of the set rather than being a special case here. */
    badge_do_not_disturb = load_shared("icons/friend/indi_do_not_disturb.png");
    badge_in_game       = load_shared("icons/friend/indi_in_game.png");
    badge_offline       = load_shared("icons/friend/indi_offline.png");
    badge_me            = load_shared("icons/friend/indi_me.png");
    /* `tex_indi_Message`, the 42x30 envelope that announces unread mail from a
     * Friend (§7.7i). */
    badge_message       = load_shared("icons/friend/indi_message.png");
    /*
     * The comment balloon the console draws above the Online ID of the *focused*
     * row alone. `item_tex_CardBallon` — Sony's own name for it, "the balloon on
     * the card" — is 120x66, pure white and opaque, with a rounded body, a tail
     * at the bottom left and a soft drop shadow, which is exactly what the
     * hardware photographs show.
     *
     * `tex_speech_balloon` (450x87) was tried first and is **not** it: a flat
     * light grey at 0.77 alpha and no shadow, which over a coloured card renders
     * grey-tinted where the console's balloon is white.
     *
     * Shared with every row for the same reason the badges are: only one row is
     * focused, but any of them can become it.
     */
    balloon             = load_shared("icons/friend/comment_balloon.png");
}

/*
 * The **status** disc: what the badge beside the Online ID says.
 *
 * A Friend in a game gets the *Online* disc, not the controller. Being in a game
 * is an activity and it rides on the second line; someone playing is signed in,
 * so the disc beside their name is the one a signed-in Friend wears. The
 * controller is handed out separately, below.
 */
const std::shared_ptr<dreamrender::texture>&
friends_menu::badge_for(::friends::friend_status s) const {
    switch(s) {
        case ::friends::friend_status::online:        return badge_online;
        case ::friends::friend_status::not_available: return badge_not_available;
        /* A Friend in Do Not Disturb wears it too, not just you: the sidecar
         * maps Discord's `dnd` straight onto this state for everybody, so the
         * badge is the same one either way (docs/DISCORD-CLIENT.md §5). If the
         * generated art is missing the row draws no badge, exactly as it does
         * when the firmware set is absent. */
        case ::friends::friend_status::do_not_disturb: return badge_do_not_disturb;
        case ::friends::friend_status::in_game:       return badge_online;
        case ::friends::friend_status::offline:       return badge_offline;
    }
    return badge_offline;
}

/*
 * A frame colour for this Friend's picture, from a hash of their id — with a
 * short pin list for Friends who should always wear a particular colour.
 *
 * **Nothing is sourced about what picks the colour on the console** — one
 * photograph shows a yellow-green, a silver, a pink and three blues down a single
 * column, and two offline Friends there wear different colours, so it is not the
 * status. This is a choice (Brett, 2026-08-15), and a hash rather than a random
 * draw so that a Friend keeps their frame: the column rebuilds on every provider
 * revision, and a frame that changed colour underneath you every few seconds
 * would be worse than none. The mix is spelled out here because std::hash is not
 * required to give the same answer twice across builds.
 *
 * The palette started as four sampled off that photograph and corrected up
 * (a photograph of a screen reads far darker than the screen does); Brett widened
 * it to nine (2026-08-15) with purple, silver and a few more of the PlayStation
 * button/brand colours, so a large list has more variety and fewer neighbours
 * sharing a frame. Silver was in the photograph all along.
 *
 * The **pins** are exact: a Friend whose id is listed always gets that colour,
 * whatever the hash would say. Aurora is purple by request.
 */
glm::vec3 friends_menu::frame_colour_for(const ::friends::friend_info& f) {
    constexpr glm::vec3 green  {0.55f, 0.78f, 0.32f};   // triangle — a frame on one row
    constexpr glm::vec3 pink   {0.90f, 0.45f, 0.72f};   // a frame on another row, a card on one console
    constexpr glm::vec3 blue   {0.30f, 0.58f, 0.94f};   // cross — a frame on a third row, a card on another
    constexpr glm::vec3 orange {0.95f, 0.52f, 0.10f};   // a card on a third
    constexpr glm::vec3 purple {0.62f, 0.40f, 0.90f};   // PlayStation purple
    constexpr glm::vec3 silver {0.72f, 0.76f, 0.82f};   // the frame in the photograph
    constexpr glm::vec3 teal   {0.28f, 0.80f, 0.82f};
    constexpr glm::vec3 gold   {0.96f, 0.80f, 0.24f};
    constexpr glm::vec3 red    {0.93f, 0.33f, 0.33f};   // circle

    constexpr std::array<glm::vec3, 9> colours{{
        green, pink, blue, orange, purple, silver, teal, gold, red,
    }};

    /*
     * Pinned Friends, by Discord id. Three groups (Brett, 2026-08-15):
     *
     *  - Aurora is purple, whose name carries the purple hearts.
     *  - Friends with a stereotypically male first name get the blue; female,
     *    the pink. This was done by reading the *current* list once and pinning
     *    the ones whose names read clearly one way — handles
     *    often say nothing about a person and are left on the
     *    hash, which is also where **every future Friend lands**: the gendered
     *    colours are a fixed decoration of the people on the list today, not a
     *    rule applied to names as they arrive (that would need a name-gender
     *    guess in the hot path and would mis-colour half of them).
     *
     * Ids rather than names so a Friend keeps their colour through a rename, and
     * so the cleaning in the sidecar cannot shift anyone off their pin.
     */
    static const std::array<std::string_view, 12> boys{{
    }};
    static const std::array<std::string_view, 16> girls{{
    }};
    if(f.id == "") {
        return purple;
    }
    if(std::ranges::find(boys, f.id) != boys.end()) {
        return blue;
    }
    if(std::ranges::find(girls, f.id) != girls.end()) {
        return pink;
    }

    std::uint64_t h = 1469598103934665603ULL;         // FNV-1a, 64-bit
    for(unsigned char c : f.id) {
        h = (h ^ c) * 1099511628211ULL;
    }
    return colours[h % colours.size()];
}

void friends_menu::tick() {
    if(::friends::current().revision() == revision) {
        return;
    }
    rebuild_entries();
}

/*
 * The row's second line, and the two states that have one.
 *
 * A Friend in a game shows the **game title**, which is where the firmware puts
 * its own Game Title field. An offline Friend shows the "Last Sign-In: … Ago"
 * caption — under the Online ID and left-aligned with it, which is where Sony's
 * screenshot has it, not right-aligned in the row's value column where this
 * fork used to put it.
 *
 * Online and Not Available get **nothing**: the badge already says the state and
 * the console never writes it out. That the caption is asked for by status
 * rather than just handed `last_sign_in_caption` matters — a real provider may
 * well know when an *online* Friend was last seen, and "Last Sign-In" under a
 * Friend who is signed in now would be nonsense.
 */
std::string friends_menu::second_line(const ::friends::friend_info& f) {
    /* Your own row never carries a "Last Sign-In" caption — that ladder is about
     * when a *Friend* was last seen, and it is nonsense under yourself. A game
     * you are playing still shows, same as any row. */
    if(f.is_me) {
        return f.status == ::friends::friend_status::in_game ? f.status_detail : std::string{};
    }
    switch(f.status) {
        case ::friends::friend_status::in_game: return f.status_detail;
        case ::friends::friend_status::offline: return ::friends::last_sign_in_caption(f);
        default:                                return {};
    }
}

std::unique_ptr<menu_entry> friends_menu::make_row(const ::friends::friend_info& f) {
    /* The controller rides on the second line and only for a Friend in a game;
     * every other row hands it nothing rather than a blank. */
    auto activity = f.status == ::friends::friend_status::in_game
        ? badge_in_game : std::shared_ptr<dreamrender::texture>{};

    /* Your own row renders like any Friend's — real avatar, status disc, game
     * activity, comment balloon — so you can read your own presence the same way
     * (Brett, 2026-08-15). What sets it apart is a small diamond to the *left* of
     * the card (the console's `tex_indi_Me`, drawn in the margin, not the badge
     * slot) and a dark near-black frame around your picture. */
    constexpr glm::vec3 me_frame{0.16f, 0.16f, 0.19f};   // dark grey / black
    auto me_marker = f.is_me ? badge_me : std::shared_ptr<dreamrender::texture>{};

    /*
     * **Unread from this Friend**, counted off the message provider. Sony's
     * wording is exact — "the number of unread messages *from* the selected
     * Friend" — so only Received messages count, and only the ones not yet read.
     */
    int unread = 0;
    for(const auto& m : ::messages::current().list()) {
        if(m.correspondent_id == f.id && m.which == ::messages::box::received && !m.read) {
            unread++;
        }
    }
    auto frame = f.is_me ? me_frame : frame_colour_for(f);

    /* The avatar comes from the cache already loaded, so the new row shows its
     * picture on the very first frame after a rebuild — no blink. */
    auto row = std::make_unique<friend_row>(f.id, f.display_name,
        avatar_for(f.avatar),
        second_line(f), badge_for(f.status), std::move(activity),
        f.comment, balloon, frame, std::move(me_marker));
    row->set_unread(unread, badge_message);

    /*
     * ✕ opens the **profile screen** (§7.7). Everything the screen needs that
     * `friend_info` does not carry is gathered here, at the point where both the
     * Friend and the message provider are in reach:
     *
     *  * the **message counts**, which decide whether the Message List button
     *    appears at all — the console's own "Received Messages %1" / "Sent
     *    Messages %1" (`explore_category_friend`), counted per correspondent;
     *  * the trophy summary, which no provider serves yet and so reads zero.
     *
     * Your own row opens it too: the console's profile screen is the same screen
     * for you as for a Friend, only with a different option row — which falls out
     * of the conditions rather than needing a branch here.
     */
    auto* raw = row.get();
    app::shell* shell = xmb;
    const std::string id = f.id;
    const std::string display = f.display_name;
    const std::string comment = f.comment;
    const auto status = f.status;
    const bool is_me = f.is_me;
    const std::string game = f.status == ::friends::friend_status::in_game
        ? f.status_detail : std::string{};
    auto avatar_tex = avatar_for(f.avatar);
    /* The same auto-generated colour the column draws around their picture — the
     * profile card wears it too (§7.7m). */
    /*
     * **Your own card is coloured like anyone's.** `me_frame` is the near-black
     * ring the console puts around *your picture* — it is not the card's colour,
     * and using it for the plate turned your own profile into a grey slab where
     * everybody else's is a strong colour. The frame stays dark; the card takes
     * the hashed colour the same as any Friend's.
     */
    const glm::vec3 colour = f.is_me ? frame_colour_for(f) : frame;

    /*
     * **The profile's third page, from real Discord data** — no placeholders.
     *
     *   About Me    <- the Discord bio (asked for when the screen opens)
     *   Game Title  <- the activity name
     *   Played      <- the Rich Presence start time, as "Since HH:MM"
     *   Information <- Rich Presence `details`, `state` and the party size
     *
     * **My Languages stays empty on purpose.** Discord has no per-user language
     * anyone else can read, and inventing one would be worse than the dash the
     * firmware already draws for a field it has no value for (`msg_info_none`).
     */
    const std::string about_me = f.about_me;
    /*
     * **Steam fills the trophy slots.** The console's Level and Trophies have no
     * Discord equivalent and always drew blank; a linked Steam account has a
     * profile level and a badge count, which are the same two shapes. Unknown
     * stays unknown — a Friend with no link, or a private profile, still shows
     * the dash rather than a zero (§7.7o).
     */
    const int steam_level = f.steam_level;
    const int steam_badges = f.steam_badges;
    const std::string steam_name = f.steam_name;
    /* The recent-games strip. Loaded through the column's own avatar loader, so
     * the art is a shared texture rather than one copy per card. */
    std::vector<std::shared_ptr<dreamrender::texture>> recent;
    recent.reserve(f.recent_art.size());
    for(const auto& one : f.recent_art) {
        if(auto tex = avatar_for(one)) { recent.push_back(std::move(tex)); }
    }
    std::vector<std::string> game_info;
    if(!f.activity_details.empty()) { game_info.push_back(f.activity_details); }
    if(!f.activity_state.empty())   { game_info.push_back(f.activity_state); }
    if(!f.activity_party.empty())   { game_info.push_back(f.activity_party); }
    std::string played;
    if(f.activity_since) {
        played = std::format("Since {:%H:%M}", std::chrono::floor<std::chrono::minutes>(
            std::chrono::current_zone()->to_local(*f.activity_since)));
    }

    /*
     * Both buttons, one closure.
     *
     * ✕ opens the **profile screen** (§7.7). △ opens the console's **options
     * menu** on the Friend (§7.7f) — which is where most of what you can do to a
     * Friend actually lives, and what Brett asked for by name.
     */
    /* `this` rides along only to reach `avatar_for`, the loader that keeps one
     * texture per file. The column outlives every row it makes and every overlay
     * a row opens, so the pointer cannot dangle. */
    raw->set_on_activate([this, shell, id, display, comment, status, game, is_me, avatar_tex,
        about_me, game_info, played, colour,
        steam_level, steam_badges, steam_name, recent](action a) -> result
    {
        /*
         * Counted off the message provider, per correspondent — the console's own
         * "Received Messages %1" / "Sent Messages %1" (`explore_category_friend`).
         * They decide whether Message List is offered at all.
         */
        int received = 0;
        int sent = 0;
        for(const auto& m : ::messages::current().list()) {
            if(m.correspondent_id != id) { continue; }
            (m.which == ::messages::box::received ? received : sent)++;
        }

        /* Create Message, from either surface, opens the **compose card** —
         * `send_page`, pre-addressed — not a bare keyboard, and it goes through
         * the same editor and sender the Message Box uses. */
        const auto compose = [shell, id, display]() {
            shell->emplace_overlay<app::message_view>(
                app::message_view::compose_init{id, display, std::string{}, std::string{}},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                std::shared_ptr<dreamrender::texture>{},
                compose_editor(shell), compose_sender(shell, "Create Message"));
        };

        /* An option the console has and OpenXMB cannot yet perform says so, in a
         * dialog, naming what is missing. Silence would read as a broken button. */
        const auto unavailable = [shell](const std::string& what, const std::string& why) {
            shell->emplace_overlay<app::message_overlay>(what, why,
                std::vector<std::string>{"OK"}, [](unsigned int){});
        };

        const auto open_profile = [=]() {
            app::friend_profile::info who{};
            who.id = id;
            who.online_id = display;
            who.card_colour = colour;
            who.comment = comment;
            who.status = status;
            who.game_title = game;
            who.received = received;
            who.sent = sent;
            who.about_me = about_me;
            who.game_info = game_info;
            who.played = played;
            if(steam_level >= 0) { who.level = steam_level; }
            who.trophies = steam_badges;
            who.steam_name = steam_name;
            who.recent = recent;
            /* Ask for the bio now — one request, from this press, cached on the
             * far side. The screen draws without it and fills in when the next
             * snapshot arrives. */
            ::friends::current().request_profile(id);
            shell->emplace_overlay<app::friend_profile>(std::move(who), avatar_tex,
                /*
                 * **The profile's own buttons act.** This was an empty lambda
                 * after the triangle menu was factored out, so ✕ on Create
                 * Message did nothing at all — the screen looked right and was
                 * inert. Caught by the first live run.
                 */
                [compose, unavailable, received, sent](app::friend_profile::option opt,
                    const app::friend_profile::info&) {
                    using option = app::friend_profile::option;
                    if(opt == option::create_message) {
                        compose();
                        return;
                    }
                    if(opt == option::message_list) {
                        unavailable("Message List",
                            std::format("Received Messages {}\nSent Messages {}\n\n"
                                "A per-correspondent message list is not built yet; "
                                "the Message Box shows every message.", received, sent));
                    }
                },
                /*
                 * **Refill from the provider when it moves.** Opening this asked
                 * for the bio and the Steam level; they arrive in a later
                 * snapshot, and without this the card keeps the values it opened
                 * with. The mapping lives here because this is the one place that
                 * knows how a `friend_info` becomes a card.
                 */
                /* `this` is safe to hold: the column owns the row that owns this
                 * closure, and the overlay it feeds is closed long before the
                 * column goes away. It is captured only to reach `avatar_for`,
                 * which is the loader that keeps one texture per file. */
                [this, id](app::friend_profile::info& w) {
                    for(const auto& g : ::friends::current().list()) {
                        if(g.id != id) { continue; }
                        w.comment = g.comment;
                        w.status = g.status;
                        w.game_title = g.status == ::friends::friend_status::in_game
                            ? g.status_detail : std::string{};
                        w.about_me = g.about_me;
                        w.steam_name = g.steam_name;
                        if(g.steam_level >= 0) { w.level = g.steam_level; }
                        w.trophies = g.steam_badges;
                        w.game_info.clear();
                        if(!g.activity_details.empty()) { w.game_info.push_back(g.activity_details); }
                        if(!g.activity_state.empty())   { w.game_info.push_back(g.activity_state); }
                        if(!g.activity_party.empty())   { w.game_info.push_back(g.activity_party); }
                        /* **The strip too.** The badge art is downloaded by the
                         * fetch this screen kicked off, so on a first open the
                         * row was built before any of it existed — refilling
                         * everything *except* the strip left it permanently
                         * empty on exactly the run that fetched it. */
                        w.recent.clear();
                        w.recent.reserve(g.recent_art.size());
                        for(const auto& one : g.recent_art) {
                            if(auto tex = avatar_for(one)) { w.recent.push_back(std::move(tex)); }
                        }
                        return true;
                    }
                    return false;
                });
        };

        if(a == action::ok) {
            open_profile();
            return result::success;
        }
        if(a != action::options) {
            return result::unsupported;
        }

        /*
         * **The options menu.** Sourced in §7.7f: every label below is the
         * firmware's own English string out of `explore_category_friend`, and
         * Sony's manual pins two of the entries to this menu by name — [Delete]
         * on a Friend (`friends/deletefriend.html`) and [Status] on your own
         * avatar (`friends/status.html`).
         */
        std::vector<std::string> labels;
        std::vector<std::function<void()>> acts;
        const auto add = [&labels, &acts](std::string label, std::function<void()> fn) {
            labels.push_back(std::move(label));
            acts.push_back(std::move(fn));
        };

        if(is_me) {
            /*
             * **Your own row is a different menu**: there is nothing to message,
             * block or delete about yourself. Three entries, in this order
             * (Brett, 2026-08-19, from the console):
             *
             *   Status   — a side list, the way a Settings row's values are
             *   Comment  — the screen that edits your custom status text
             *   Profile  — your own profile card
             *
             * **No Sign Out.** Signing out belongs to the PlayStation™Network
             * column (`seg_fixed_items` reads `sel://localhost/nplogin`), not to
             * a hover menu on your own avatar.
             *
             * The first two status values are the firmware's own: `msg_online`
             * "Online" and `msg_afk` "Not Available". Those are the **only** two
             * the PS3 has — no "Appear Offline" or "Do Not Disturb" string exists
             * anywhere in `explore_category_friend` or `profile_plugin`, because
             * those are PS4 ideas.
             *
             * **"Offline" is ours**, added on purpose (Brett, 2026-08-19):
             * appearing offline is worth having and the provider behind this list
             * is Discord, which does have it. A **deliberate divergence** — the
             * third entry is not on a real console.
             *
             * **"Do Not Disturb" is ours too** (Brett, 2026-08-20), and for the
             * same reason. It is listed after Not Available because that is where
             * Discord puts it and because the two are neighbours in meaning; the
             * order here is the order of the enum, not of the firmware, since the
             * firmware has neither of the last two.
             */
            add("Status", [shell, unavailable]() {
                shell->emplace_overlay<app::choice_overlay>(
                    std::vector<std::string>{"Online", "Not Available",
                        "Do Not Disturb", "Offline"}, 0,
                    [unavailable](unsigned int i) {
                        /* One press, one write. The provider publishes it as a
                         * single Discord presence update — no timer re-asserts
                         * it and nothing publishes at connect time. */
                        constexpr std::array<::friends::friend_status, 4> want{
                            ::friends::friend_status::online,
                            ::friends::friend_status::not_available,
                            ::friends::friend_status::do_not_disturb,
                            ::friends::friend_status::offline};
                        if(i >= want.size()) { return; }
                        if(!::friends::current().set_status(want[i])) {
                            unavailable("Status",
                                "Your status could not be published.\n"
                                "The Friends provider in use cannot set it.");
                        }
                    });
            });
            add("Comment", [shell, comment]() {
                shell->emplace_overlay<app::comment_view>(comment,
                    /* The keyboard, opened on the comment. Titled "Comment" —
                     * the console titles its OSK for the field it is editing
                     * (§7.5c), and this field's name is the firmware's
                     * `msg_comment`. */
                    [shell](std::string title, std::string current,
                        std::function<void(std::string)> done,
                        std::function<void(const std::string&)> live,
                        std::function<void()> cancelled)
                    {
                        std::string original = current;
                        shell->emplace_overlay<app::osk_overlay>(std::move(title),
                            std::move(current),
                            [done](std::string v) { done(std::move(v)); },
                            [live, original, cancelled]() {
                                live(original);
                                if(cancelled) { cancelled(); }
                            },
                            512, live);
                    },
                    /* OK. Nothing to publish to: no Friends provider here can
                     * set your comment, so this records the intent and the
                     * balloon on your row is unchanged. Wiring it is a provider
                     * job, not a screen one. */
                    /* OK publishes. An **empty** comment is a real request —
                     * it clears the balloon — so it goes through unguarded. */
                    [shell](const std::string& v) {
                        if(::friends::current().set_comment(v)) { return; }
                        shell->emplace_overlay<app::message_overlay>("Comment",
                            "Your comment could not be published.\n"
                            "The Friends provider in use cannot set it.",
                            std::vector<std::string>{"OK"}, [](unsigned int){});
                    });
            });
            add("Profile", open_profile);
        } else {
            add("Profile", open_profile);
            /* Only when there are messages — the same condition the profile
             * screen's envelope button carries. */
            if(received + sent > 0) {
                add("Message List", [unavailable, received, sent]() {
                    unavailable("Message List",
                        std::format("Received Messages {}\nSent Messages {}\n\n"
                            "A per-correspondent message list is not built yet; "
                            "the Message Box shows every message.", received, sent));
                });
            }
            add("Create Message", compose);
            add("Start New Chat", [unavailable]() {
                unavailable("Start New Chat",
                    "Chat is not implemented yet.");
            });
            /*
             * **Delete, Add to Block List and Compare Trophies are deliberately
             * absent**, though the console offers all three here (§7.7f).
             *
             * Brett, 2026-08-19: *"I don't want to delete friends or anything
             * from the XMB. And there isn't trophies to compare."* The first two
             * reach out and change the account this list comes from, which is a
             * thing this shell is not going to do from a hover menu; the third
             * has nothing behind it, because OpenXMB has no trophy store. A menu
             * entry that cannot act is worse than an absent one.
             *
             * This is a **deliberate divergence** from the console. Do not
             * "restore" it for fidelity — §7.7f documents what the console has,
             * and this comment documents why ours does not.
             */
        }

        shell->emplace_overlay<app::choice_overlay>(labels, 0,
            [acts = std::move(acts)](unsigned int i) {
                if(i < acts.size()) { acts[i](); }
            });
        return result::success;
    });
    return row;
}

void friends_menu::rebuild_entries() {
    auto& provider = ::friends::current();
    revision = provider.revision();

    /* Which Friend is under the cursor, by id — so the selection follows the
     * person across the re-sort a presence change triggers, rather than staying
     * on whatever row index they used to occupy. */
    std::string selected_id;
    if(selected_submenu < entries.size()) {
        if(auto* row = dynamic_cast<friend_row*>(entries[selected_submenu].get())) {
            selected_id = row->get_id();
        }
    }

    auto list = provider.list();
    ::friends::sort_for_display(list);

    /*
     * **Preserve the Message Box row across the rebuild** rather than destroying
     * and recreating it. It is a submenu (message_box_menu), and this rebuild
     * fires on every presence change — several times a minute on a live account.
     * If the user is inside the Message Box (or a message opened from it) when
     * that happens, destroying the row here would pull the object out from under
     * `current_submenu` and crash on the way back out. Moving the existing row
     * aside and back keeps that object stable for the whole time it is open; only
     * its own contents (which this menu does not touch) could be stale, and they
     * are refreshed the next time it is opened. It is always entries[0]. */
    std::unique_ptr<menu_entry> message_box_row;
    if(!entries.empty()) {
        message_box_row = std::move(entries.front());
    }

    entries.clear();
    entries.reserve(list.size() + 1);
    /* The Message Box sits above your own entry and the Friends (§1.4c). */
    if(!message_box_row) {
        message_box_row = make_message_box_row();
    }
    entries.push_back(std::move(message_box_row));
    for(const auto& f : list) {
        entries.push_back(make_row(f));
    }
    /* Let every avatar queued above finish before the column is shown, so no row
     * appears with a blank picture that pops in a few frames later. */
    wait_for_pending_loads();
    prune_avatar_cache();

    /* Restore the cursor onto the same Friend. If they have left the list, the
     * old index is clamped into range instead. */
    if(!selected_id.empty()) {
        for(std::size_t i = 0; i < entries.size(); i++) {
            if(auto* row = dynamic_cast<friend_row*>(entries[i].get());
                row != nullptr && row->get_id() == selected_id)
            {
                selected_submenu = static_cast<unsigned int>(i);
                break;
            }
        }
    }
    if(selected_submenu >= entries.size()) {
        selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
    }

    spdlog::debug("Friends: rebuilt column, signed {}, {} Friend(s)",
        provider.signed_in() ? "in" : "out", entries.size());
}


/* The corner prompt. △ is the whole point of the column now — the options menu
 * on a Friend is where Message List, Create Message, Compare Trophies, Delete
 * and the block list live. */
void friends_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
    v.emplace_back(action::options, "Options"_());
}

}

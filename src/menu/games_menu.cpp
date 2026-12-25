/* OpenXMB — unified game library menu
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
#include <filesystem>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

module openxmb.app;

import spdlog;
import i18n;
import dreamrender;
import openxmb.config;
import openxmb.library;
import openxmb.session;
import :menu_base;
import :menu_utils;
import :choice_overlay;
import :games_menu;

using namespace mfk::i18n::literals;

namespace menu {

games_menu::games_menu(std::string name, dreamrender::texture&& icon,
    app::shell* xmb, dreamrender::resource_loader& loader, sort_order order)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader), order(order)
{
    /* Show the cached library straight away so the column is never empty while
     * the rescan runs. On a first ever run the cache is empty and the column
     * fills in a moment later. */
    games = library::load_cache();
    sort_games();
    rebuild_entries();

    start_scan();
}

games_menu::~games_menu() {
    if(scan_thread.joinable()) {
        scan_thread.join();
    }
}

void games_menu::show_running() {
    running_game_id = session::current().game_id;
    rebuild_entries();
    selected_submenu = 0;
}

void games_menu::start_scan() {
    if(scanning.exchange(true)) {
        return;
    }
    if(scan_thread.joinable()) {
        scan_thread.join();
    }

    scan_thread = std::thread([this]{
        auto found = library::scan();
        library::save_cache(found);
        {
            std::lock_guard lock(scan_mutex);
            scanned = std::move(found);
        }
        scan_ready = true;
        scanning = false;
    });
}

void games_menu::tick() {
    /* Note: session::poll() is driven from main_menu::render, not here. tick()
     * only runs for the selected column, and the supervisor has to keep
     * tracking the game while you are off browsing Music. */

    /* The "Quit <title>" row appears and disappears with the running game, so
     * the entry list has to follow the supervisor's state. */
    auto running = session::current().game_id;
    bool running_changed = running != running_game_id;
    if(running_changed) {
        running_game_id = running;
    }

    if(!scan_ready.exchange(false)) {
        if(running_changed) {
            rebuild_entries();
        }
        return;
    }

    {
        std::lock_guard lock(scan_mutex);
        games = std::move(scanned);
        scanned.clear();
    }
    sort_games();
    rebuild_entries();
    spdlog::debug("Games: rebuilt column with {} entr(y/ies)", entries.size());
}

/*
 * `Sort By`, and then `Group Content` on top of it.
 *
 * The console keeps the two apart (docs/DIGITAL-GAMES.md §4) and so does this:
 * the chosen order is applied first, then grouping is a *stable* re-sort by the
 * group key, so titles keep their order inside each folder rather than being
 * re-alphabetised by the grouping.
 */
void games_menu::sort_games() {
    if(order == sort_order::alphabetical) {
        std::ranges::sort(games, [](const library::game& a, const library::game& b) {
            return a.title < b.title;
        });
    } else {
        /* Recently played first; anything never played falls to the back in
         * alphabetical order rather than in scan order. `descending` is the
         * console's ▲/▼ — it inverts the date, never the tiebreak, because a
         * reversed alphabet inside a date sort is not what "▲" means. */
        std::ranges::sort(games, [this](const library::game& a, const library::game& b) {
            if(a.last_played != b.last_played) {
                return descending ? a.last_played > b.last_played
                                  : a.last_played < b.last_played;
            }
            return a.title < b.title;
        });
    }

    if(group == grouping::none) {
        return;
    }
    std::ranges::stable_sort(games, [this](const library::game& a, const library::game& b) {
        return group_key(a) < group_key(b);
    });
}

/*
 * The folder a title falls into. `By Format` is the one Sony's manual names
 * outright; for us "format" is the source a title came from — Steam, Lutris,
 * Heroic — which is the honest analogue of PS3/PS2/PS1 format on a machine that
 * has no formats.
 */
std::string games_menu::group_key(const library::game& g) const {
    switch(group) {
        case grouping::by_format:
            /*
             * **A named album wins over the format.**
             *
             * This is ours, not the console's — the PS3 files strictly by
             * `Game.category` and has no user-named folders at all (§14). But
             * every title here is a Steam or Lutris install, so filing by
             * launcher alone gives two folders and no way to say anything about
             * a library. Setting an Album on a title (△ > Information) takes it
             * out of its launcher's folder and puts it in one of that name;
             * give two titles the same name and they land together.
             *
             * Deliberately the *same* button and the *same* view: there is one
             * way to fold the column up, □, and it honours whatever you have
             * said about a title. A separate album view would be a second thing
             * to learn (Brett, 2026-08-21).
             */
            if(!g.album.empty()) {
                return g.album;
            }
            return std::string(library::source_name(g.src));
        case grouping::none:
        default:
            return {};
    }
}

/*
 * **The second line under a game's title: when it was installed.**
 *
 * The console has one and we had none — the reference capture reads
 * `21/8/2026  3:35 AM` under `Minecraft: PlayStation®3 Edition`
 * (docs/DIGITAL-GAMES.md §8). It is the install date, it is what
 * `Sort By > Creation Date` orders on, and Sony's manual calls it part of the
 * "type information displayed next to their icons".
 *
 * Two spaces between date and time, which is what the console renders — not a
 * typo, it is a visible gap in the 4K frame.
 *
 * We have no install date of our own, so the game directory's own timestamp
 * stands in: it is when the files arrived, which is the same question. An
 * unreadable or missing directory yields an empty line rather than an invented
 * one, and the row then draws its title alone.
 */
std::string games_menu::installed_when(const library::game& game) {
    if(game.install_dir.empty()) {
        return {};
    }
    std::error_code ec;
    const auto when = std::filesystem::last_write_time(game.install_dir, ec);
    if(ec) {
        return {};
    }
    const auto sys = std::chrono::clock_cast<std::chrono::system_clock>(when);
    const auto days = std::chrono::floor<std::chrono::days>(sys);
    const std::chrono::year_month_day date{days};
    const std::chrono::hh_mm_ss time{std::chrono::floor<std::chrono::minutes>(sys - days)};

    /*
     * **Unpadded**, which is the console's own formatting and not an oversight:
     * the reference frame reads `21/8/2026  3:35 AM`, with a single-digit month
     * and a single-digit hour. `%d/%m/%Y %I:%M` would pad all three and print
     * `21/08/2026 03:35 AM`, which is close enough to look right and wrong
     * everywhere it matters. Day/month order likewise follows the console.
     */
    const auto h24 = time.hours().count();
    const auto h12 = h24 % 12 == 0 ? 12 : h24 % 12;
    return std::format("{}/{}/{}  {}:{:02} {}",
        static_cast<unsigned>(date.day()), static_cast<unsigned>(date.month()),
        static_cast<int>(date.year()),
        h12, time.minutes().count(), h24 < 12 ? "AM" : "PM");
}

std::unique_ptr<action_menu_entry> games_menu::make_entry(const library::game& game) {
    dreamrender::texture texture(loader.getDevice(), loader.getAllocator());

    auto entry = std::make_unique<wide_action_menu_entry>(game.title, std::move(texture),
        app::ps3_game_icon_aspect,
        std::function<result()>{},
        [this, game](action a) {
            if(a == action::ok) {
                return launch(game);
            }
            return result::unsupported;
        },
        installed_when(game));
    /* Capitalised for the plate: `source_name` is a lowercase key ("steam"),
     * and the console's badge is a proper name. */
    {
        std::string badge(library::source_name(game.src));
        if(!badge.empty()) {
            badge[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(badge[0])));
        }
        entry->set_format_badge(std::move(badge));
    }

    /*
     * The *wide* art, not the portrait box art.
     *
     * A PS3 digital title is a landscape tile: its ICON0.PNG is 320x176 and the
     * firmware's own fallback (`game_tex_default_ps3`, decoded from
     * explore_category_game) is 232x128 -- both 1.81. Steam's library_600x900 is
     * portrait, so using it made the Game column a row of tall spines, which is
     * a storefront's idiom and not the console's.
     *
     * `banner` is Steam's header.jpg or library_hero, which is the closest thing
     * a Steam title has to an ICON0. Falling back to the portrait cover is still
     * better than a blank row; it just gets letterboxed into the same wide quad.
     */
    std::filesystem::path art = game.banner;
    if(art.empty()) {
        art = game.cover;
    }
    if(art.empty()) {
        art = config::CONFIG.asset_directory / "icons/icon_category_game.png";
    }
    loader.loadTexture(&entry->get_icon(), art);

    /*
     * **The backdrop — the console's `PIC1.PNG`.** A PS3 digital title puts a
     * full-screen image behind the whole shell while it is highlighted, and that
     * is the most recognisable thing about browsing a PS3 game list
     * (docs/DIGITAL-GAMES.md §1a). Steam's `library_hero.jpg` is the same asset.
     *
     * Loaded per row rather than on demand because the loader is asynchronous
     * and a backdrop that arrives a beat after the cursor does is worse than one
     * that is simply there. A title with no hero art gets none, and the wave
     * shows through exactly as it does for every other column.
     */
    if(!game.hero.empty()) {
        auto backdrop = std::make_unique<dreamrender::texture>(
            loader.getDevice(), loader.getAllocator());
        loader.loadTexture(backdrop.get(), game.hero);
        entry->set_backdrop(std::move(backdrop));
    }

    return entry;
}

std::unique_ptr<action_menu_entry> games_menu::make_quit_entry(const session::status& status) {
    dreamrender::texture texture(loader.getDevice(), loader.getAllocator());

    auto label = status.state == session::state::running
        ? "Quit "_() + status.title
        : "Starting "_() + status.title + "...";

    auto entry = std::make_unique<action_menu_entry>(std::move(label), std::move(texture),
        std::function<result()>{},
        [](action a) {
            if(a != action::ok) {
                return result::unsupported;
            }
            return session::quit_current() ? result::success : result::unsupported;
        });

    loader.loadTexture(&entry->get_icon(),
        config::CONFIG.asset_directory / "icons/icon_category_game.png");
    return entry;
}

/* The label a format key would carry, without needing a game in hand — used to
 * put the cursor back on the folder just left. */
float game_folder::get_icon_aspect() const {
    return app::ps3_folder_icon_aspect;
}

std::string games_menu::format_label_for_key(const std::string& key) {
    /* An album key *is* its label — it was typed. Only a launcher key, which is
     * lowercase, gets a capital. */
    for(auto src : {library::source::steam, library::source::lutris,
                    library::source::heroic}) {
        if(key == library::source_name(src)) {
            std::string name = key;
            name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
            return name;
        }
    }
    return key;
}

std::string games_menu::format_label(const library::game& g) {
    /* A named album is written exactly as it was typed. */
    if(!g.album.empty()) {
        return g.album;
    }
    /*
     * The console labels a format folder with the *platform*: `PlayStation®3`
     * for a `HG` or `DG` title, `PlayStation®` for a PS1 Classic, and so on —
     * `Game.category` from PARAM.SFO, rendered as a name a person would say.
     *
     * We have no formats, only launchers, so the launcher is the name. Same
     * question — "what kind of thing is this" — asked of a machine that answers
     * it differently.
     */
    std::string name(library::source_name(g.src));
    if(!name.empty()) {
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    }
    return name;
}

/*
 * A folder row: one format, with the titles in it.
 *
 * **The icon is the frame plus the first title's own art**, which is what the
 * console does and is the detail that makes it read as a folder of *games*
 * rather than a filing cabinet. `item_tex_plain_folder` is the firmware's own
 * frame — a silver rim with a tab, 314x178, the same 1.76 the game tiles are
 * because it *is* a tile — and `main_menu` insets the art into it.
 */
std::unique_ptr<menu_entry> games_menu::make_folder_entry(
    const std::string& key, const library::game& first, unsigned int count)
{
    dreamrender::texture texture(loader.getDevice(), loader.getAllocator());

    /* Its contents, built now rather than on entry — the console's folder opens
     * instantly, and the games are already in hand. */
    std::vector<std::unique_ptr<menu_entry>> children;
    for(const auto& g : games) {
        if(group_key(g) == key) {
            children.push_back(make_entry(g));
        }
    }

    auto folder = std::make_unique<game_folder>(format_label(first),
        std::move(texture), std::move(children),
        /* `1 Title` / `3 Titles`, verbatim from the console — where a game row
         * shows its install date. */
        std::format("{} {}", count, count == 1 ? "Title" : "Titles"));

    loader.loadTexture(&folder->get_icon(),
        config::CONFIG.asset_directory / "icons/icon_folder.png");

    /* The first title's art, set into the frame by the renderer. */
    std::filesystem::path art = first.banner.empty() ? first.cover : first.banner;
    if(!art.empty()) {
        auto inset = std::make_unique<dreamrender::texture>(
            loader.getDevice(), loader.getAllocator());
        loader.loadTexture(inset.get(), art);
        folder->set_folder_art(std::move(inset));
    }
    return folder;
}

void games_menu::rebuild_entries() {
    entries.clear();
    entries.reserve(games.size() + 1);

    /* PS3 behaviour: while a game is running it sits at the top of the column
     * so quitting it is always one press away. */
    if(auto status = session::current(); status.state != session::state::idle) {
        entries.push_back(make_quit_entry(status));
    }

    /*
     * **Folders, when grouping by album and standing at the top of the column.**
     *
     * Albums first, in the order the sort already put their members in, then the
     * titles filed under none — which is what the console does, and why an
     * unfiled game is not swept into a folder of its own.
     *
     * `games` is already sorted, so walking it in order gives both the album
     * order and the contents order for free.
     */

    /*
     * **Folders, when the format view is on and we are at the top of the
     * column.** Confirmed against the real console: with the view on, the list
     * *becomes* folders — it is not reordered (§14). With the view off it is a
     * plain top-to-bottom list, which is the console's `all`.
     *
     * `games` is already sorted, so walking it in order gives both the folder
     * order and each folder's contents order for free.
     */
    if(group == grouping::by_format) {
        std::vector<std::string> seen;
        for(const auto& game : games) {
            auto key = group_key(game);
            if(std::ranges::find(seen, key) != seen.end()) {
                continue;
            }
            seen.push_back(key);
            const auto count = static_cast<unsigned int>(std::ranges::count_if(
                games, [&](const library::game& g) { return group_key(g) == key; }));

            /*
             * The face of the folder is the first title in it with **landscape**
             * art, falling back to any art, then to none.
             *
             * Two passes rather than one, and both were learned the hard way: a
             * launcher like Lutris has titles with no artwork at all, which left
             * an empty folder standing beside full ones; and it has titles whose
             * only art is a portrait cover, which letterboxes inside a landscape
             * folder and looks broken. A `banner` is the wide one.
             */
            const auto* face = &game;
            bool found = false;
            for(const auto& g : games) {
                if(group_key(g) == key && !g.banner.empty()) {
                    face = &g; found = true; break;
                }
            }
            if(!found) {
                for(const auto& g : games) {
                    if(group_key(g) == key && !g.cover.empty()) { face = &g; break; }
                }
            }
            entries.push_back(make_folder_entry(key, *face, count));
        }
        if(selected_submenu >= entries.size()) {
            selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
        }
        return;
    }

    for(const auto& game : games) {
        entries.push_back(make_entry(game));
    }
    if(selected_submenu >= entries.size()) {
        selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
    }
}

result games_menu::launch(const library::game& game) {
    if(game.launch_args.empty()) {
        spdlog::warn("Games: {} has no launch command", game.title);
        return result::failure;
    }

    spdlog::info("Games: launching {} ({})", game.title, library::source_name(game.src));
    if(!session::launch(game)) {
        return result::failure;
    }
    return result::success;
}

/*
 * The △ menu. Every label here is the firmware's own, from
 * `explore_category_game`'s text tree (docs/DIGITAL-GAMES.md §4) — including the
 * ▲/▼ the console puts *in* the label rather than offering as a direction
 * toggle.
 *
 * Two levels, because the console has two: `Sort By` orders, `Group Content`
 * folders. The entries the PS3 offers that we have no data for — Genre, Release
 * Year, Sub-Title — are left out rather than shown doing nothing.
 */
/*
 * △ > **Information** — the console's own screen, and the only place the Album
 * is set.
 *
 * This is the mechanism, not a grouping rule: you type a name here, and every
 * title carrying the same name collects together under
 * `Group Content > By Album` (docs/DIGITAL-GAMES.md §4). Sony ships `msg_info`
 * for this row, `msg_album` for the field and `msg_album_folder` for the
 * grouping — three strings describing one idea, which is what gave it away.
 *
 * The other fields the console shows — `Version`, `Size`, `Created`, `Updated` —
 * are read-only, and a field with no value reads as a bare hyphen, which is
 * `msg_info_none` verbatim rather than an empty row.
 */
void games_menu::show_information() {
    const auto index = get_selected_submenu();
    if(index >= games.size()) {
        return;
    }
    const auto game = games[index];

    const auto human_size = [](std::uint64_t bytes) -> std::string {
        if(bytes == 0) { return "-"; }
        constexpr std::array units{"B", "KB", "MB", "GB", "TB"};
        double v = static_cast<double>(bytes);
        std::size_t u = 0;
        while(v >= 1024.0 && u + 1 < units.size()) { v /= 1024.0; u++; }
        return std::format("{:.1f} {}", v, units[u]);
    };
    const auto when = [](std::int64_t unix_seconds) -> std::string {
        if(unix_seconds <= 0) { return "-"; }
        const auto tp = std::chrono::system_clock::from_time_t(
            static_cast<std::time_t>(unix_seconds));
        return std::format("{:%d/%m/%Y %H:%M}", std::chrono::floor<std::chrono::seconds>(tp));
    };

    std::vector<std::string> rows{
        std::format("Album      {}", game.album.empty() ? "-" : game.album),
        std::format("Format     {}", library::source_name(game.src)),
        std::format("Size       {}", human_size(game.size_on_disk)),
        std::format("Last Played  {}", when(game.last_played)),
    };

    xmb->emplace_overlay<app::choice_overlay>(rows, 0u,
        [this, game](unsigned int pick) {
            if(pick != 0) {
                return;   /* the rest are read-only, as they are on the console */
            }
            /* Editing the Album opens the keyboard on it, titled for the field
             * it is filling in — the console's rule for every OSK (§7.5c). */
            xmb->emplace_overlay<app::osk_overlay>(
                std::string{"Album"}, game.album,
                [this, game](std::string entered) {
                    library::set_album(game, entered);
                    for(auto& g : games) {
                        if(g.id == game.id) { g.album = entered; }
                    }
                    sort_games();
                    rebuild_entries();
                    spdlog::info("Games: {} filed under album \"{}\"", game.title, entered);
                },
                [](){}, 64);
        });
}

result games_menu::activate(action a) {
    if(a == action::extra) {
        group = static_cast<grouping>((static_cast<int>(group) + 1) % 2);
        selected_submenu = 0;
        sort_games();
        rebuild_entries();

        /* No banner: the console gives none either. The column re-forming into
         * folders, or back into a flat list, *is* the feedback. */
        spdlog::info("Games: view -> {}",
            group == grouping::none ? "All" : "By Format");
        return result::success;
    }
    if(a != action::options) {
        return simple_menu::activate(a);
    }

    /*
     * `Information` first, because it is the row that *does* something to the
     * selected title rather than to the list. Sony's own order on a game icon
     * puts the per-title actions above the list-wide ones.
     */
    xmb->emplace_overlay<app::choice_overlay>(
        std::vector<std::string>{"Information"_(), "Sort By"_(), "Group Content"_(),
            "Refresh"_()}, 0u,
        [this](unsigned int top) {
            if(top == 0) {
                show_information();
                return;
            }
            top -= 1;
            if(top == 0) {
                /* `msg_title_f`, `msg_start_date_f`, `msg_created_date_time_f/_r`
                 * — Sony's wording, Sony's arrows. */
                xmb->emplace_overlay<app::choice_overlay>(
                    std::vector<std::string>{
                        "Title Name"_(), "Recently Played"_(),
                        "Creation Date \u25B2"_(), "Creation Date \u25BC"_(),
                    },
                    order == sort_order::alphabetical ? 0u : 1u,
                    [this](unsigned int pick) {
                        switch(pick) {
                            case 0: order = sort_order::alphabetical; break;
                            case 1: order = sort_order::recent; break;
                            case 2: order = sort_order::recent; descending = false; break;
                            default: order = sort_order::recent; descending = true; break;
                        }
                        sort_games();
                        rebuild_entries();
                    });
                return;
            }
            if(top == 2) {
                spdlog::info("Games: rescanning library");
                start_scan();
                return;
            }
            /* `msg_folder_class_with_icon` = "Group Content". "By Format" is the
             * one Sony's manual names explicitly. */
            xmb->emplace_overlay<app::choice_overlay>(
                std::vector<std::string>{"Off"_(), "By Format"_()},
                static_cast<unsigned int>(group),
                [this](unsigned int pick) {
                    group = static_cast<grouping>(pick);
                                sort_games();
                    rebuild_entries();
                });
        });
    return result::success;
}

void games_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
    /*
     * **□ is advertised, because it is how folders are reached.** A view that
     * only exists behind a button nobody is told about is a view nobody has —
     * which is exactly what happened when this was buried in △ (Brett,
     * 2026-08-21).
     *
     * The label names the view □ moves *to*, not the one you are in, so the
     * prompt reads as the thing the press will do.
     *
     * Cross is still not prompted: it starts a game everywhere else in the shell
     * and a Start prompt says nothing.
     */
    const auto* next = group == grouping::none ? "By Format" : "All";
    v.emplace_back(action::extra, next);
    v.emplace_back(action::options, "Options"_());
}

}

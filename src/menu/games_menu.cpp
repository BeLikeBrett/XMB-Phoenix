/* XMB Phoenix — unified game library menu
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

module phoenix.app;

import spdlog;
import i18n;
import dreamrender;
import phoenix.config;
import phoenix.library;
import phoenix.session;
import phoenix.steam;
import phoenix.overlay;
import :menu_base;
import :menu_utils;
import :choice_overlay;
import :message_overlay;
import :game_boot;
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
    stopping = true;
    if(scan_thread.joinable()) {
        scan_thread.join();
    }
}

void games_menu::show_running() {
    running_game_id = session::current().game_id;
    config::CONFIG.reload();    // the shell below may have changed the disc, or anything else
    rebuild_entries();
    if(const auto it = std::ranges::find_if(entries, [](const auto& e) { return dynamic_cast<const quit_row*>(e.get()); });
        it != entries.end())
    {
        selected_submenu = static_cast<unsigned int>(it - entries.begin());
    }
}

void games_menu::insert_disc(std::string id) {
    spdlog::info("Games: {}", id.empty() ? "disc removed" : "disc in: " + id);
    config::CONFIG.disc = std::move(id);
    config::CONFIG.save_config();
    disc_since = std::chrono::steady_clock::now();
    disc_changed = true;
}

bool games_menu::on_disc() const {
    const auto* row = selected_submenu < entries.size()
        ? dynamic_cast<const game_row*>(entries[selected_submenu].get()) : nullptr;
    return row != nullptr && row->disc;
}

bool games_menu::is_in_drive(const library::game& game) const {
    return config::CONFIG.gameDiscs && !game.id.empty() && game.id == config::CONFIG.disc;
}

unsigned int games_menu::first_title() const {
    const auto it = std::ranges::find_if(entries, [](const auto& e) {
        return !dynamic_cast<const quit_row*>(e.get()) && !dynamic_cast<const store_row*>(e.get());
    });
    return it != entries.end() ? static_cast<unsigned int>(it - entries.begin()) : 0;
}

void games_menu::read_disc() {
    const auto now = std::chrono::steady_clock::now();
    const auto passed = now - std::exchange(ticked, now);
    const bool away = passed > std::chrono::milliseconds(500);    // in another column
    if(!on_disc() || away) {
        resting_since = now;
    }
    for(auto& e : entries) {
        if(auto* row = dynamic_cast<game_row*>(e.get()); row && row->disc) {
            /* Two seconds, then a quarter of one for all of it (docs/DIGITAL-GAMES.md). */
            row->read = now - resting_since > std::chrono::milliseconds(2000);
            const float step = std::chrono::duration<float>(passed).count()/0.25f;
            row->read_part = away ? 0.0f : std::clamp(row->read_part + (row->read ? step : -step), 0.0f, 1.0f);
        }
    }
}

void games_menu::start_scan() {
    if(scanning.exchange(true)) {
        return;
    }
    if(scan_thread.joinable()) {
        scan_thread.join();
    }

    scan_thread = std::thread([this]{
        const auto publish = [this](const std::vector<library::game>& found) {
            library::save_cache(found);
            std::lock_guard lock(scan_mutex);
            scanned = found;
            scan_ready = true;
        };
        const auto previous = library::load_cache();
        auto found = library::scan();
        library::prepare_art(found, previous);
        publish(found);
        if(library::fetch_backdrops(found, stopping)) {
            /* Again, now the double-size ones are there. */
            library::prepare_art(found, previous);
            publish(found);
        }
        scanning = false;
    });
}

void games_menu::tick() {
    /* Note: session::poll() is driven from shell::tick, not here. tick()
     * only runs for the selected column, and the supervisor has to keep
     * tracking the game while you are off browsing Music. */

    /* The "Quit <title>" row appears and disappears with the running game, so
     * the entry list has to follow the supervisor's state. */
    auto running = session::current().game_id;
    bool running_changed = running != running_game_id;
    if(running_changed) {
        running_game_id = running;
    }

    std::erase_if(retired, [](const retired_rows& r) {
        return std::chrono::steady_clock::now() - r.since > std::chrono::seconds(1);
    });

    if(std::exchange(disc_changed, false)) {
        xmb->leave_submenus();
        rebuild_entries();
        const auto disc = std::ranges::find_if(entries, [](const auto& e) {
            const auto* row = dynamic_cast<const game_row*>(e.get());
            return row != nullptr && row->disc;
        });
        if(disc != entries.end()) {
            selected_submenu = static_cast<unsigned int>(disc - entries.begin());
        }
    }

    read_disc();

    /* Not out from under an open folder: what it shows would be gone. */
    rebuild_wanted = rebuild_wanted || running_changed;
    if(folder_open()) {
        return;
    }
    if(!scan_ready.exchange(false)) {
        if(rebuild_wanted) {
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
             * to learn (2026-08-21).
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
    /* Local time, as a person reads a clock. */
    const auto sys = std::chrono::current_zone()->to_local(
        std::chrono::floor<std::chrono::seconds>(std::chrono::clock_cast<std::chrono::system_clock>(when)));
    const auto days = std::chrono::floor<std::chrono::days>(sys);
    const std::chrono::year_month_day date{days};
    const std::chrono::hh_mm_ss time{std::chrono::floor<std::chrono::minutes>(sys - days)};

    /*
     * **Unpadded**, which is the console's own formatting and not an oversight:
     * the reference frame reads `21/8/2026  3:35 AM`, with a single-digit month
     * and a single-digit hour. `%d/%m/%Y %I:%M` would pad all three and print
     * `21/08/2026 03:35 AM`, which is close enough to look right and wrong
     * everywhere it matters.
     *
     * The console writes every date in the order its Date Format setting says,
     * so this follows the clock's.
     */
    const bool month_first = config::CONFIG.dateTimeFormat.starts_with("%m");
    const auto day = static_cast<unsigned>(date.day());
    const auto month = static_cast<unsigned>(date.month());
    const auto h24 = time.hours().count();
    const auto h12 = h24 % 12 == 0 ? 12 : h24 % 12;
    return std::format("{}/{}/{}  {}:{:02} {}",
        month_first ? month : day, month_first ? day : month,
        static_cast<int>(date.year()),
        h12, time.minutes().count(), h24 < 12 ? "AM" : "PM");
}

bool games_menu::folder_open() const {
    return std::ranges::any_of(entries, [](const auto& e) {
        const auto* folder = dynamic_cast<const game_folder*>(e.get());
        return folder != nullptr && folder->showing();
    });
}

/*
 * The tile is the title's ICON0 (library::prepare_art). One not made yet shows
 * its flat art for now, and a title with no art at all gets the firmware's own
 * blank game tile, which is what the console does.
 */
std::shared_ptr<dreamrender::texture> games_menu::tile(const library::game& game) {
    auto art = !game.tile.empty() ? game.tile : !game.banner.empty() ? game.banner : game.cover;
    if(art.empty()) {
        art = config::CONFIG.asset_directory / "icons/icon_game_default.png";
        std::error_code ec;
        if(!std::filesystem::exists(art, ec)) {
            art = config::CONFIG.asset_directory / "icons/icon_category_game.png";
        }
    }
    auto& slot = tiles[art.string()];
    if(!slot) {
        slot = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
        /* Drawn at under half its size on most rows, and growing on the way to
         * being selected. */
        loader.loadTexture(slot.get(), art, 0, true);
    }
    return slot;
}

namespace {

/* `source_name` is a lowercase key ("steam"); this is the proper name. */
std::string launcher_name(library::source src) {
    std::string name(library::source_name(src));
    if(!name.empty()) {
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
    }
    return name;
}

}

std::unique_ptr<menu_entry> games_menu::make_entry(const library::game& game, bool disc) {

    auto entry = std::make_unique<game_row>(game.title, tile(game),
        app::ps3_game_icon_aspect,
        std::function<result()>{},
        [this, game, disc](action a) {
            if(a != action::ok) {
                return result::unsupported;
            }
            if(disc || !config::CONFIG.gameDiscs) {
                return launch(game);
            }
            insert_disc(game.id);
            return result::success | result::ok_sound;
        },
        /* A PS3 game's disc has its title and no second line. */
        disc ? std::string{} : installed_when(game));
    entry->id = game.id;
    if(disc) {
        if(!disc_art) {
            disc_art = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
            loader.loadTexture(disc_art.get(), config::CONFIG.asset_directory / "icons/icon_game_disc.png", 0, true);
        }
        entry->disc = true;
        entry->disc_art = disc_art;
        entry->disc_since = disc_since;
        if(!game.hero.empty()) {
            entry->set_backdrop(game.hero, game.hero_light);
        }
        return entry;
    }
    entry->set_format_badge(launcher_name(game.src));

    /* The full-screen picture behind the shell while this title is selected,
     * the console's PIC1. A title with none lets the wave show through. */
    if(!game.hero.empty()) {
        entry->set_backdrop(game.hero, game.hero_light);
    }

    return entry;
}

std::unique_ptr<action_menu_entry> games_menu::make_quit_entry(const session::status& status) {
    dreamrender::texture texture(loader.getDevice(), loader.getAllocator());

    auto entry = std::make_unique<quit_row>("Quit Game"_(), std::move(texture),
        std::function<result()>{},
        [this](action a) {
            if(a == action::options && xmb->make_pad_mouse) {
                const bool on = xmb->pad_is_mouse();
                xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{
                    on ? "Stop Using Controller as Mouse"_() : "Use Controller as Mouse"_()}, 0u,
                    [this, on](unsigned int) { xmb->make_pad_mouse(!on); });
                return result::success;
            }
            if(a != action::ok) {
                return result::unsupported;
            }
            xmb->emplace_overlay<app::game_quit>();
            return result::success | result::ok_sound;
        }, status.title);

    loader.loadTexture(&entry->get_icon(),
        config::CONFIG.asset_directory / "icons/icon_action_quit.png");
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

    folder->key = key;
    loader.loadTexture(&folder->get_icon(),
        config::CONFIG.asset_directory / "icons/icon_folder.png");

    /* The first title's tile, set into the frame by the renderer. */
    folder->set_folder_art(tile(first));
    return folder;
}

const library::game* games_menu::selected_game() const {
    if(selected_submenu >= entries.size()) {
        return nullptr;
    }
    const auto* row = dynamic_cast<const game_row*>(entries[selected_submenu].get());
    if(const auto* folder = dynamic_cast<const game_folder*>(entries[selected_submenu].get());
       folder && folder->showing()) {
        row = folder->selected_row();
    }
    if(!row) {
        return nullptr;
    }
    const auto it = std::ranges::find(games, row->id, &library::game::id);
    return it == games.end() ? nullptr : &*it;
}

/*
 * The rows again, from `games`. The cursor stays on the title or folder it was
 * on, if that is still there; a Quit row that has just appeared takes it, so
 * that quitting is one press away.
 *
 * **The open folder is kept, not replaced.** The menu is drawing it, so it takes
 * over the new contents where it is; and when nothing is left to put in it the
 * menu is sent back to the column first. Replacing it crashed the shell a second
 * later, when the old one was thrown away (2026-12-24).
 */
void games_menu::rebuild_entries() {
    const auto has_quit = [this] {
        return std::ranges::any_of(entries, [](const auto& e) { return dynamic_cast<const quit_row*>(e.get()) != nullptr; });
    };
    const auto is_store = [](const std::unique_ptr<menu_entry>& e) { return dynamic_cast<const store_row*>(e.get()) != nullptr; };
    const bool had_quit = has_quit();
    /* Before the library is in there is only the store to stand on. */
    const bool bare = std::ranges::all_of(entries, is_store);
    std::string was;
    std::unique_ptr<menu_entry> kept;
    if(selected_submenu < entries.size()) {
        if(const auto* row = dynamic_cast<const game_row*>(entries[selected_submenu].get())) {
            was = (row->disc ? "disc " : "game ") + row->id;
        } else if(const auto* folder = dynamic_cast<const game_folder*>(entries[selected_submenu].get())) {
            was = "folder " + folder->key;
        } else if(is_store(entries[selected_submenu])) {
            was = "store";
        }
    }
    for(auto it = entries.begin(); it != entries.end(); ++it) {
        const auto* folder = dynamic_cast<const game_folder*>(it->get());
        if(folder && folder->showing()) {
            const bool stays = group == grouping::by_format && std::ranges::any_of(games,
                [&](const library::game& g) { return group_key(g) == folder->key && !is_in_drive(g); });
            if(stays) {
                kept = std::move(*it);
                entries.erase(it);
            } else {
                xmb->leave_submenus();
            }
            break;
        }
    }

    fill_entries();
    if(bare) {
        was.clear();
        selected_submenu = first_title();
    }

    for(std::size_t i = 0; i < entries.size(); i++) {
        auto* row = dynamic_cast<game_row*>(entries[i].get());
        auto* folder = dynamic_cast<game_folder*>(entries[i].get());
        if(kept && folder && folder->key == static_cast<game_folder&>(*kept).key) {
            auto gone = static_cast<game_folder&>(*kept).become(std::move(*folder));
            retired.push_back({std::chrono::steady_clock::now(), std::move(gone), {}});
            entries[i] = std::move(kept);
        }
        if((row && was == (row->disc ? "disc " : "game ") + row->id)
           || (folder && was == "folder " + static_cast<game_folder&>(*entries[i]).key)) {
            selected_submenu = static_cast<unsigned int>(i);
        }
        if(was == "store" && is_store(entries[i])) {
            selected_submenu = static_cast<unsigned int>(i);
        }
    }
    /* Over the game only: in the shell the cursor stays where the game was started. */
    if(!had_quit && has_quit() && xmb->get_ingame_mode()) {
        selected_submenu = 0;
    }
}

void games_menu::fill_entries() {
    rebuild_wanted = false;
    if(!entries.empty()) {
        /* Tiles only the old rows use go with them. */
        std::unordered_map<std::string, std::shared_ptr<dreamrender::texture>> old;
        old.swap(tiles);
        retired_rows gone{std::chrono::steady_clock::now(), std::move(entries), {}};
        for(auto& [path, texture] : old) {
            gone.art.push_back(texture);
        }
        retired.push_back(std::move(gone));
        entries.clear();
        for(const auto& game : games) {
            const auto art = (!game.tile.empty() ? game.tile : !game.banner.empty() ? game.banner : game.cover).string();
            if(auto it = old.find(art); it != old.end()) {
                tiles.emplace(*it);
            }
        }
    }
    entries.reserve(games.size() + 1);

    /* The console's order: the store, Quit Game while there is one to quit, the
     * disc, and the list (Sony's user's guide, "Game"). The store is not over a game: the store is a thing to run, and one runs at a time. */
    if(steam::installed() && !xmb->get_ingame_mode()) {
        auto icon = dreamrender::texture(loader.getDevice(), loader.getAllocator());
        auto row = std::make_unique<store_row>("Steam Store"_(), std::move(icon), [this] { return app::open_store(xmb); });
        loader.loadTexture(&row->get_icon(), config::CONFIG.asset_directory / "icons/icon_psn_store.png");
        entries.push_back(std::move(row));
    }

    if(const auto status = session::current(); status.state == session::state::running
        || (status.state != session::state::idle && xmb->get_ingame_mode()))
    {
        entries.push_back(make_quit_entry(status));
    }

    if(config::CONFIG.gameDiscs && !config::CONFIG.disc.empty()) {
        if(const auto it = std::ranges::find(games, config::CONFIG.disc, &library::game::id); it != games.end()) {
            entries.push_back(make_entry(*it, true));
        }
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
            if(is_in_drive(game)) {
                continue;
            }
            auto key = group_key(game);
            if(std::ranges::find(seen, key) != seen.end()) {
                continue;
            }
            seen.push_back(key);
            const auto count = static_cast<unsigned int>(std::ranges::count_if(
                games, [&](const library::game& g) { return group_key(g) == key && !is_in_drive(g); }));

            /*
             * The face of the folder is the first title in it with a logo of its
             * own, whose tile fills the frame; failing that, any art. Lutris has
             * titles with none, which left an empty folder beside full ones.
             */
            const auto* face = &game;
            bool found = false;
            for(const auto& g : games) {
                if(group_key(g) == key && !is_in_drive(g) && !g.logo.empty()) {
                    face = &g; found = true; break;
                }
            }
            if(!found) {
                for(const auto& g : games) {
                    if(group_key(g) == key && !is_in_drive(g) && !g.cover.empty()) { face = &g; break; }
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
        if(!is_in_drive(game)) {
            entries.push_back(make_entry(game));
        }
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

    const auto go = [xmb = xmb, game] {
        spdlog::info("Games: launching {} ({})", game.title, library::source_name(game.src));
        if(!session::launch(game)) {
            return result::failure;
        }
        /* The overlay has to know what it will be over. */
        if(!xmb->get_ingame_mode()) {
            overlay::link::tell("launched " + game.id);
        }
        xmb->emplace_overlay<app::game_boot>(game.title, game.id);
        return result::success;
    };
    if(session::current().game_id == game.id) {
        /* Already up: back to it. */
        if(xmb->get_ingame_mode() && xmb->on_back_out) {
            xmb->on_back_out();
            return result::success | result::ok_sound;
        }
        if(session::show_game()) {
            return result::success | result::ok_sound;
        }
    }
    if(game.src == library::source::steam) {
        if(const auto tool = steam::missing_proton(game.id.substr(game.id.find(':') + 1)); !tool.empty()) {
            spdlog::warn("Games: {} is set to {}, which is not installed", game.title, tool);
            xmb->emplace_overlay<app::message_overlay>(game.title,
                "In Steam this game is set to "_() + tool + ", which is not installed.\n"_()
                    + "Steam would start it without Proton, and it would not run.\n"_()
                    + "Choose another one in Steam: Properties > Compatibility."_(),
                std::vector<std::string>{"OK"_()}, [](unsigned int) {});
            return result::success;
        }
    }
    const bool ask = game.src == library::source::steam && steam::elsewhere();
    if(session::current().state != session::state::idle || ask) {
        app::with_nothing_running(xmb, [xmb = xmb, go, ask] {
            if(ask) {
                app::with_steam(xmb, [go] { go(); });
            } else {
                go();
            }
        });
        return result::success;
    }
    return go();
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
    const auto* chosen = selected_game();
    if(!chosen) {
        return;
    }
    const auto game = *chosen;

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
                    /* An empty name takes the title out of its album; an album
                     * is only its titles, so the last one takes it along. */
                    const auto from = entered.find_first_not_of(' ');
                    entered = from == std::string::npos ? std::string{}
                        : entered.substr(from, entered.find_last_not_of(' ') - from + 1);
                    library::set_album(game, entered);
                    for(auto& g : games) {
                        if(g.id == game.id) { g.album = entered; }
                    }
                    sort_games();
                    rebuild_entries();
                    if(entered.empty()) {
                        spdlog::info("Games: {} taken out of its album", game.title);
                    } else {
                        spdlog::info("Games: {} filed under album \"{}\"", game.title, entered);
                    }
                },
                [](){}, 64);
        });
}

result games_menu::activate(action a) {
    if(a == action::extra) {
        group = static_cast<grouping>((static_cast<int>(group) + 1) % 2);
        sort_games();
        rebuild_entries();
        selected_submenu = first_title();

        /* No banner: the console gives none either. The column re-forming into
         * folders, or back into a flat list, *is* the feedback. */
        spdlog::info("Games: view -> {}",
            group == grouping::none ? "All" : "By Format");
        return result::success;
    }
    if(a != action::options) {
        return simple_menu::activate(a);
    }
    if(selected_submenu < entries.size() && dynamic_cast<const quit_row*>(entries[selected_submenu].get()) && xmb->make_pad_mouse) {
        return simple_menu::activate(a);    // the row that quits the game has a list of its own
    }
    if(on_disc()) {
        /* The firmware's words. */
        xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{"Remove Disc"_(), "Information"_()}, 0u,
            [this](unsigned int pick) {
                if(pick == 0) {
                    insert_disc({});
                } else {
                    show_information();
                }
            });
        return result::success;
    }

    /*
     * `Information` first, because it is the row that *does* something to the
     * selected title rather than to the list. Sony's own order on a game icon
     * puts the per-title actions above the list-wide ones.
     */
    /* Only a title has it: a folder or the Quit row is not one. */
    const bool title = selected_game() != nullptr;
    std::vector<std::string> rows{"Sort By"_(), "Group Content"_(), "Refresh"_()};
    if(title) {
        rows.insert(rows.begin(), "Information"_());
    }
    xmb->emplace_overlay<app::choice_overlay>(std::move(rows), 0u,
        [this, title](unsigned int top) {
            if(title) {
                if(top == 0) {
                    show_information();
                    return;
                }
                top -= 1;
            }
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
     * which is exactly what happened when this was buried in △ (by request,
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

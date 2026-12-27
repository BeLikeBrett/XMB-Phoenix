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

#include <algorithm>
#include <array>
#include <chrono>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <format>
#include <functional>
#include <future>
#include <iomanip>
#include <iterator>
#include <memory>
#include <thread>
#include <mutex>
#include <map>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <variant>
#include <vector>
#include <fstream>
#include <nlohmann/json.hpp>

module phoenix.app;

import :files_menu;
import :menu_base;
import :menu_utils;
import :message_overlay;
import :choice_overlay;
import :programs;
import :image_viewer;
import :list_page;
import :media_art;

import phoenix.config;
import phoenix.utils;
import dreamrender;
import sdl2;
import spdlog;
import i18n;

namespace menu {
    using namespace mfk::i18n::literals;

    namespace {

    std::string format_size(std::uint64_t size)
    {
        const std::array units{"B", "KB", "MB", "GB", "TB"};
        double value = static_cast<double>(size);
        std::size_t unit = 0;
        while(value >= 1024.0 && unit + 1 < units.size()) {
            value /= 1024.0;
            ++unit;
        }

        std::ostringstream ss;
        if(unit == 0) {
            ss << size << " " << units[unit];
        } else {
            ss << std::fixed << std::setprecision(1) << value << " " << units[unit];
        }
        return ss.str();
    }

    std::string date_text(std::time_t raw)
    {
        std::tm local{};
        localtime_r(&raw, &local);
        std::ostringstream ss;
        ss << std::put_time(&local, "%x %H:%M");
        return ss.str();
    }
    std::string date_text(std::filesystem::file_time_type time)
    {
        return date_text(std::chrono::system_clock::to_time_t(std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            std::chrono::file_clock::to_sys(time))));
    }
    std::string exif_date(const std::string& taken)     // 2026:12:24 20:15:00
    {
        std::tm t{};
        t.tm_isdst = -1;
        return strptime(taken.c_str(), "%Y:%m:%d %H:%M:%S", &t) ? date_text(std::mktime(&t)) : taken;
    }

    std::filesystem::path fallback_icon_for(const file_info& info)
    {
        return config::CONFIG.asset_directory / "icons" / (info.is_directory ? "icon_files_folder.png" : "icon_files_file.png");
    }

    /* The console draws a folder with the motif of the column it is in, and a
     * file it has no picture for with the motif of what it holds. */
    std::filesystem::path icon_for_file(const file_info& info, const std::filesystem::path& root)
    {
        std::string_view motif;
        if(info.is_directory) {
            const auto column = root.filename();
            motif = column == "Pictures" ? "photo_folder" : column == "Music" ? "music_folder"
                  : column == "Videos" ? "video_folder" : "";
        } else if(info.content_type.starts_with("image/")) {
            motif = "photo";
        } else if(info.content_type.starts_with("audio/")) {
            motif = "music";
        } else if(info.content_type.starts_with("video/")) {
            motif = "video";
        }
        if(!motif.empty()) {
            auto icon = config::CONFIG.asset_directory / "icons" / ("icon_files_" + std::string{motif} + ".png");
            std::error_code ec;
            if(std::filesystem::exists(icon, ec)) {
                return icon;
            }
        }
        return fallback_icon_for(info);
    }

    std::optional<media_art::kind> kind_of(const file_info& info, const std::filesystem::path& root)
    {
        using enum media_art::kind;
        if(info.is_directory) {
            const auto column = root.filename();
            return column == "Pictures" ? std::optional{photo} : column == "Music" ? std::optional{music}
                : column == "Videos" ? std::optional{video} : std::nullopt;
        }
        const std::string_view type = info.content_type;
        return type.starts_with("image/") ? std::optional{photo} : type.starts_with("audio/") ? std::optional{music}
            : type.starts_with("video/") ? std::optional{video} : std::nullopt;
    }

    /* The console's Information: what it is on the left, the value beside it. */
    class information_page : public app::list_page
    {
        public:
            information_page(const file_info& info, const std::filesystem::path& path) : list_page("Information"_())
            {
                columns = {{0.27f}, {0.44f}};
                first_row = 0.300f;
                back = "Back"_();
                const std::string_view type = info.content_type;
                const bool image = type.starts_with("image/");
                add(image ? "Image Name"_() : info.is_directory ? "Folder"_() : "Title"_(), info.is_directory ? info.display_name : path.stem().string());
                if(image) {
                    const auto facts = dreamrender::read_photo_facts(path);
                    if(!facts.taken.empty()) { add("Created"_(), exif_date(facts.taken)); }
                    if(facts.width && facts.height) { add("Image Size"_(), std::format("{} x {}", facts.width, facts.height)); }
                    if(!facts.model.empty()) {
                        add("Camera"_(), facts.maker.empty() || facts.model.starts_with(facts.maker) ? facts.model : facts.maker + " " + facts.model);
                    }
                } else if(type.starts_with("video/") || type.starts_with("audio/")) {
                    // Opening one can take a moment; the page is there already.
                    reading = std::async(std::launch::async, [path] { return media_art::read_facts(path); });
                }
                add("Updated"_(), date_text(info.modification_time));
                if(!info.is_directory) { add("Size"_(), format_size(info.size)); }
                add("Saved In"_(), path.parent_path().string());
            }
            void render(dreamrender::gui_renderer& renderer, app::shell* xmb) override
            {
                if(reading.valid() && reading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                    const auto f = reading.get();
                    if(!f.artist.empty()) { add_above("Artist"_(), f.artist); }
                    if(!f.album.empty()) { add_above("Album"_(), f.album); }
                    if(f.seconds > 0.0) { add_above("Length"_(), media_art::time_text(f.seconds)); }
                    if(f.width > 0) {
                        add_above("Resolution"_(), std::format("{} x {}", f.width, f.height) + (f.fps > 0.0 ? std::format(", {:.4g} fps", f.fps) : ""));
                    }
                    if(!f.video.empty()) { add_above("Video"_(), f.video); }
                    if(!f.audio.empty()) { add_above("Audio"_(), f.audio); }
                }
                list_page::render(renderer, xmb);
            }
        private:
            void add(std::string name, std::string value) { rows.push_back({std::move(name), std::move(value)}); }
            /* What is read later goes above the three rows about the file itself. */
            void add_above(std::string name, std::string value) { rows.insert(rows.end() - 3, {std::move(name), std::move(value)}); }
            std::future<media_art::facts> reading;
    };

    bool target_inside_source(const std::filesystem::path& src, const std::filesystem::path& dst)
    {
        std::error_code ec;
        auto canonical_src = std::filesystem::weakly_canonical(src, ec);
        if(ec) {
            return false;
        }
        auto canonical_dst = std::filesystem::weakly_canonical(dst, ec);
        if(ec) {
            canonical_dst = std::filesystem::weakly_canonical(dst.parent_path(), ec) / dst.filename();
            if(ec) {
                return false;
            }
        }

        auto src_string = canonical_src.lexically_normal().string();
        auto dst_string = canonical_dst.lexically_normal().string();
        if(dst_string.size() <= src_string.size() || !dst_string.starts_with(src_string)) {
            return false;
        }
        char next = dst_string[src_string.size()];
        return next == std::filesystem::path::preferred_separator || next == '/';
    }

    bool copy_path(app::shell* xmb, const std::filesystem::path& src, const std::filesystem::path& dst)
    {
        std::error_code ec;
        if(!std::filesystem::is_directory(dst, ec) || ec) {
            spdlog::error("Target is not a directory: {}", dst.string());
            return false;
        }

        auto target = dst / src.filename();
        if(std::filesystem::exists(target, ec) && !ec) {
            xmb->emplace_overlay<app::message_overlay>(
                "Copy failed"_(),
                "A file or folder with that name already exists."_()
            );
            return false;
        }

        if(std::filesystem::is_directory(src, ec) && !ec && target_inside_source(src, target)) {
            xmb->emplace_overlay<app::message_overlay>(
                "Copy failed"_(),
                "A folder cannot be copied into itself."_()
            );
            return false;
        }

        try {
            if(std::filesystem::is_directory(src)) {
                std::filesystem::copy(src, target,
                    std::filesystem::copy_options::recursive |
                    std::filesystem::copy_options::copy_symlinks
                );
            } else {
                std::filesystem::copy_file(src, target);
            }
            return true;
        } catch(const std::exception& e) {
            spdlog::error("Failed to copy {} to {}: {}", src.string(), target.string(), e.what());
            xmb->emplace_overlay<app::message_overlay>(
                "Copy failed"_(),
                std::string{"Failed to copy file: "} + e.what()
            );
            return false;
        }
    }

    bool move_path(app::shell* xmb, const std::filesystem::path& src, const std::filesystem::path& dst)
    {
        std::error_code ec;
        if(!std::filesystem::is_directory(dst, ec) || ec) {
            spdlog::error("Target is not a directory: {}", dst.string());
            return false;
        }

        auto target = dst / src.filename();
        if(std::filesystem::exists(target, ec) && !ec) {
            xmb->emplace_overlay<app::message_overlay>(
                "Move failed"_(),
                "A file or folder with that name already exists."_()
            );
            return false;
        }

        if(std::filesystem::is_directory(src, ec) && !ec && target_inside_source(src, target)) {
            xmb->emplace_overlay<app::message_overlay>(
                "Move failed"_(),
                "A folder cannot be moved into itself."_()
            );
            return false;
        }

        try {
            std::filesystem::rename(src, target);
            return true;
        } catch(const std::exception& e) {
            spdlog::error("Failed to move {} to {}: {}", src.string(), target.string(), e.what());
            xmb->emplace_overlay<app::message_overlay>(
                "Move failed"_(),
                std::string{"Failed to move file: "} + e.what()
            );
            return false;
        }
    }

    bool open_path_external(const std::filesystem::path& file_path)
    {
        if(command_available("xdg-open")) {
            return launch_detached({"xdg-open", file_path.string()});
        }
        return false;
    }

    } // namespace

    // Implementation of file_info constructor
    file_info::file_info(const std::filesystem::directory_entry& entry) {
        name = entry.path().filename().string();
        display_name = name;
        
        try {
            auto status = entry.status();
            is_directory = std::filesystem::is_directory(status);
            is_symlink = std::filesystem::is_symlink(status);
            // lost+found is the filesystem's own, on any drive that has one.
            is_hidden = !name.empty() && (name[0] == '.' || name == "lost+found");
            
            if (std::filesystem::is_regular_file(status)) {
                size = std::filesystem::file_size(entry.path());
            } else {
                size = 0;
            }
            
            modification_time = entry.last_write_time();
            
            content_type = is_directory ? "inode/directory" : programs::mime_type_for(entry.path());
        } catch (const std::exception& e) {
            spdlog::warn("Error getting file info for {}: {}", entry.path().string(), e.what());
            content_type = "application/octet-stream";
            size = 0;
            is_directory = false;
            is_hidden = false;
            is_symlink = false;
        }
    }

    files_menu::files_menu(std::string name, dreamrender::texture&& icon, app::shell* xmb, std::filesystem::path path, dreamrender::resource_loader& loader)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), path(std::move(path)), loader(loader)
    {
    }

    unsigned int files_menu::get_submenus_count() const {
        ensure_built();
        return is_open ? entries.size() : 1;
    }

    menu::menu_entry& files_menu::get_submenu(unsigned int index) const {
        ensure_built();
        return *entries.at(index);
    }

    void files_menu::start_scan_async() {
        // Cancel any in-flight scan by bumping generation
        uint64_t gen = ++scanned->generation;
        scanned->scanning = true;
        scanned->needs_rebuild = false;

        // Show a placeholder while scanning. The selection has to come back to
        // it: every other path that replaces `entries` resets this, and leaving
        // it pointing past the single placeholder makes the crossbar renderer
        // ask for a submenu that no longer exists. See
        // tests/files-menu-shrink-test.sh.
        drop_entries();
        selected_submenu = 0;
        {
            dreamrender::texture icon_texture(loader.getDevice(), loader.getAllocator());
            entries.push_back(std::make_unique<action_menu_entry>(
                std::string{"Loading..."}, std::move(icon_texture), std::function<result()>{}
            ));
        }

        // Launch background scan
        std::thread([scanned = scanned, gen, p = path]() {
            std::vector<file_info> file_infos;
            try {
                std::filesystem::directory_iterator it{p};
                for (auto iter = it; iter != std::filesystem::end(it); ++iter) {
                    const auto& entry = *iter;
                    try {
                        if (scanned->generation.load() != gen) return; // superseded
                        file_info info(entry);
                        file_infos.push_back(std::move(info));
                    } catch (const std::exception& e) {
                        spdlog::warn("Error processing file {}: {}", entry.path().string(), e.what());
                    }
                }
            } catch (const std::exception& e) {
                spdlog::error("Error scanning directory {}: {}", p.string(), e.what());
            }

            if (scanned->generation.load() == gen) {
                {
                    std::lock_guard<std::mutex> lk(scanned->mutex);
                    scanned->path = p;
                    scanned->infos.swap(file_infos);
                }
                scanned->needs_rebuild = true;
                scanned->scanning = false;
            }
        }).detach();
    }

    void files_menu::ensure_built() const {
        if (scanned->needs_rebuild.load() && !scanned->scanning.load()) {
            scanned->needs_rebuild = false;
            const_cast<files_menu*>(this)->rebuild_entries_from_cache();
        }
    }

    void files_menu::stop_scan() {
        ++scanned->generation; // supersede any worker
        scanned->scanning = false;
    }

    void files_menu::forget_scan() {
        std::lock_guard<std::mutex> lk(scanned->mutex);
        scanned->path.clear();
        scanned->infos.clear();
    }

    files_menu* files_menu::selected_folder() const {
        return selected_submenu < entries.size()
            ? dynamic_cast<files_menu*>(entries[selected_submenu].get()) : nullptr;
    }

    std::string files_menu::column_name() const {
        const auto top = column.filename();
        return top == "Pictures" ? "photo" : top == "Music" ? "music" : top == "Videos" ? "video" : top.string();
    }

    files_menu::order files_menu::sorted_by() const {
        const auto& chosen = config::CONFIG.mediaSort;
        if(const auto it = chosen.find(column_name()); it != chosen.end()) {
            if(const auto at = std::ranges::find(orders, std::string_view{it->second}); at != orders.end()) {
                return static_cast<order>(at - orders.begin());
            }
        }
        // What was just taken or recorded is what one comes to look at.
        return column_name() == "photo" || column_name() == "video" ? order::newest : order::name;
    }

    std::shared_ptr<dreamrender::texture> files_menu::motif(const std::filesystem::path& icon) {
        auto& t = (*motifs)[icon.string()];
        if(!t) {
            t = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
            loader.loadTexture(t.get(), icon);
        }
        return t;
    }

    namespace {
    class file_row : public action_menu_entry {
        public:
            using action_menu_entry::action_menu_entry;
            files_menu::art art;
            const dreamrender::texture& get_icon() const override { return art.shown(icon); }
            std::string_view get_description() const override { return art.note(description); }
            std::optional<thumbnail> beside;
            std::optional<thumbnail> get_thumbnail() const override { return beside; }
    };

    /* Read off the pictures of the three columns in Sony's user's guide (docs/MEDIA.md). */
    std::optional<menu_entry::thumbnail> thumbnail_in(const std::string& column, bool own) {
        if(column == "photo") { return menu_entry::thumbnail{0.133f, own}; }
        if(column == "music") { return menu_entry::thumbnail{0.109f, own}; }
        if(column == "video") { return menu_entry::thumbnail{0.181f, own}; }
        return std::nullopt;
    }
    }

    std::optional<menu_entry::thumbnail> files_menu::get_thumbnail() const { return thumbnail_in(column_name(), false); }

    files_menu::art& files_menu::art_of(std::size_t row) {
        if(auto* folder = dynamic_cast<files_menu*>(entries[row].get())) {
            return folder->face;
        }
        return dynamic_cast<file_row&>(*entries[row]).art;
    }

    void files_menu::drop_entries() {
        if(!entries.empty()) {
            retired.emplace_back(std::chrono::steady_clock::now(),
                std::make_shared<std::vector<std::unique_ptr<menu_entry>>>(std::move(entries)));
        }
        entries.clear();
        extra_data_entries.clear();
    }

    void files_menu::look_after(std::size_t row) {
        const auto& data = extra_data_entries[row];
        const auto what = kind_of(data.info, column);
        if(!what) {
            return;
        }
        auto& a = art_of(row);
        if(!a.wanted) {
            a.wanted = media_art::request(data.path, *what, data.info.is_directory);
        } else if(a.wanted->done && !a.texture && !a.wanted->picture.empty()) {
            a.texture = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
            loader.loadTexture(a.texture.get(), a.wanted->picture, 0, true);
        }
    }

    void files_menu::tick() {
        const auto now = std::chrono::steady_clock::now();
        std::erase_if(retired, [&](const auto& r) { return now - r.first > std::chrono::seconds(1); });
        if(auto* folder = selected_folder(); folder && folder->is_open) {
            folder->tick();
            return;
        }
        if(seen_changes != programs::changes()) {
            seen_changes = programs::changes();
            forget_scan();
            reload();
        }
        ensure_built();
        if(const auto last = programs::take_viewed(); !last.empty()) {
            if(const auto it = std::ranges::find(extra_data_entries, last, &extra_data::path); it != extra_data_entries.end()) {
                selected_submenu = static_cast<unsigned int>(it - extra_data_entries.begin());
            }
        }
        const std::size_t count = extra_data_entries.size(), at = selected_submenu;
        /* The farthest first: the last one asked for is made first. */
        constexpr std::size_t reach = 14, keep = 40;
        for(std::size_t away = reach + 1; away-- > 0;) {
            if(at >= away && at - away < count) { look_after(at - away); }
            if(away > 0 && at + away < count) { look_after(at + away); }
        }
        for(std::size_t i = 0; i < count; i++) {
            if(i + keep < at || i > at + keep) {
                auto& a = art_of(i);
                if(a.texture) { retired.emplace_back(now, std::move(a.texture)); }
                a.texture = {};
                a.wanted = {};
            }
        }
    }

    void files_menu::rebuild_entries_from_cache() {
        std::filesystem::path selected_path;
        if(selected_submenu < extra_data_entries.size()) {
            selected_path = extra_data_entries[selected_submenu].path;
        } else {
            selected_path = old_selected_item;
        }

        std::vector<file_info> infos;
        {
            std::lock_guard<std::mutex> lk(scanned->mutex);
            infos = scanned->infos;
        }

        std::vector<file_info> view;
        std::ranges::copy_if(infos, std::back_inserter(view), [this](const file_info& i) { return show_hidden || !i.is_hidden; });
        std::ranges::stable_sort(view, [by = sorted_by()](const file_info& a, const file_info& b) {
            if(a.is_directory != b.is_directory) {
                return a.is_directory;
            }
            if(!a.is_directory) {
                if(by == order::largest && a.size != b.size) { return a.size > b.size; }
                if(by == order::newest && a.modification_time != b.modification_time) { return a.modification_time > b.modification_time; }
                if(by == order::oldest && a.modification_time != b.modification_time) { return a.modification_time < b.modification_time; }
            }
            return programs::before(a.name, b.name);
        });

        drop_entries();

        for(const auto& info : view) {
            auto file_path = path / info.name;
            extra_data_entries.push_back({file_path, info});

            dreamrender::texture unused(loader.getDevice(), loader.getAllocator());
            const auto icon = motif(icon_for_file(info, column));
            if(info.is_directory) {
                /* A folder is a level of its own, so it opens and closes the way
                 * everything else in the shell does. */
                auto folder = std::make_unique<files_menu>(info.display_name, std::move(unused), xmb, file_path, loader);
                folder->column = column;
                folder->show_hidden = show_hidden;
                folder->motifs = motifs;
                folder->face.motif = icon;
                entries.push_back(std::move(folder));
            } else {
                auto file = std::make_unique<file_row>(
                    // The ending says nothing a picture does not; other files keep it.
                    kind_of(info, column) ? file_path.stem().string() : info.display_name,
                    std::move(unused),
                    std::function<result()>{},
                    [this, info](action a) {
                        return activate_file(info, a);
                    },
                    kind_of(info, column) == media_art::kind::photo ? date_text(info.modification_time) : std::string{}
                );
                file->art.motif = icon;
                if(const auto kind = kind_of(info, column)) {
                    file->beside = thumbnail_in(*kind == media_art::kind::photo ? "photo" : *kind == media_art::kind::music ? "music" : "video", true);
                }
                entries.push_back(std::move(file));
            }
        }

        if(entries.empty()) {
            // The console's own words for an empty list. No picture, no action.
            entries.push_back(std::make_unique<action_menu_entry>(
                "There are no titles."_(),
                dreamrender::texture(loader.getDevice(), loader.getAllocator()), std::function<result()>{}));
        }

        selected_submenu = 0;
        if(!selected_path.empty()) {
            if(auto it = std::ranges::find_if(extra_data_entries, [&selected_path](const extra_data& data) {
                return data.path == selected_path;
            }); it != extra_data_entries.end()) {
                selected_submenu = static_cast<unsigned int>(std::distance(extra_data_entries.begin(), it));
            } else if(!extra_data_entries.empty()) {
                // It is gone; the row that moved up into its place
                selected_submenu = std::min(old_row, static_cast<unsigned int>(extra_data_entries.size() - 1));
            }
        }
    }

    void files_menu::reload() {
        if(selected_submenu < extra_data_entries.size()) {
            old_selected_item = extra_data_entries[selected_submenu].path;
            old_row = selected_submenu;
        }

        drop_entries();

        try {
            std::error_code ec;
            if(!std::filesystem::exists(path, ec) || ec) {
                spdlog::error("Path does not exist: {}", path.string());
                dreamrender::texture icon_texture(loader.getDevice(), loader.getAllocator());
                auto entry = std::make_unique<action_menu_entry>(
                    "Folder not found"_(),
                    std::move(icon_texture),
                    [this]() {
                        xmb->emplace_overlay<app::message_overlay>(
                            "Folder not found"_(),
                            path.string()
                        );
                        return result::success;
                    },
                    std::function<result(action)>{},
                    path.string()
                );
                loader.loadTexture(&entry->get_icon(), config::CONFIG.asset_directory/"icons/icon_files_folder.png");
                entries.push_back(std::move(entry));
                selected_submenu = 0;
                return;
            }

            std::filesystem::path scanned_path;
            {
                std::lock_guard<std::mutex> lk(scanned->mutex);
                scanned_path = scanned->path;
            }

            // Asynchronous rescan if path changed; otherwise rebuild from cached data
            if (scanned_path != path) {
                start_scan_async();
            } else {
                rebuild_entries_from_cache();
            }
        } catch (const std::exception& e) {
            spdlog::error("Error reloading files menu: {}", e.what());
        }
    }

    result files_menu::open_file(const file_info& info) {
        std::filesystem::path file_path = path / info.name;

        if (info.is_directory) {
            xmb->open_selected();
            return result::success;
        }

        auto open_infos = programs::get_open_infos(file_path, programs::file_info(file_path));
        if (!open_infos.empty()) {
            auto& open_info = open_infos[0];
            std::vector<std::filesystem::path> files;
            for(const auto& e : extra_data_entries) {
                if(!e.info.is_directory) { files.push_back(e.path); }
            }
            programs::set_shown(std::move(files));
            std::unique_ptr<app::component> component;
            try {
                component = open_info.create(file_path, loader);
            } catch(const std::exception& e) {      // not ours to read, gone, on a drive just pulled out
                spdlog::error("Could not open {}: {}", file_path.string(), e.what());
                xmb->emplace_overlay<app::message_overlay>("Cannot Open File"_(), info.display_name,
                    std::vector<std::string>{"OK"_()});
                return result::success;
            }
            if (component) {
                xmb->push_overlay(std::move(component));
                return result::success;
            }
        }

        spdlog::error("No matching program found for file of type \"{}\": {}", info.content_type, file_path.string());
        xmb->emplace_overlay<app::message_overlay>(
            "No matching program found"_(),
            std::string{"No matching program found for file of type \""} + info.content_type + "\": " + file_path.string()
        );
        return result::success;
    }

    void files_menu::show_information(const file_info& info, const std::filesystem::path& file_path) {
        xmb->emplace_overlay<information_page>(info, file_path);
    }

    void files_menu::ask_delete(const std::filesystem::path& file_path) {
        xmb->emplace_overlay<app::message_overlay>("Delete"_(),
            file_path.filename().string() + "\n" + "This will be moved to the trash.\nAre you sure you want to continue?"_(),
            std::vector<std::string>{"Yes"_(), "No"_()},
            [this, file_path, alive = std::weak_ptr{exists_flag}](unsigned int choice) {
                if(choice != 0 || alive.expired()) {
                    return;
                }
                if(!programs::move_to_trash(file_path)) {
                    xmb->emplace_overlay<app::message_overlay>("Delete"_(), "An error occurred during the delete operation."_(),
                        std::vector<std::string>{"OK"_()});
                    return;
                }
            }, true, [] {}, 1);     // starts on No
    }

    /* START: on a photo from there on, on a folder from its first one. */
    result files_menu::start_slideshow(const file_info& info) {
        std::filesystem::path first = path / info.name;
        std::vector<std::filesystem::path> files;
        if(info.is_directory) {
            std::error_code ec;
            for(std::filesystem::directory_iterator it{first, ec}, end; !ec && it != end; it.increment(ec)) {
                if(it->path().filename().native()[0] != '.') { files.push_back(it->path()); }
            }
            std::ranges::sort(files, programs::before);
        } else {
            for(const auto& e : extra_data_entries) { files.push_back(e.path); }
        }
        std::erase_if(files, [](const auto& f) { return !programs::mime_type_for(f).starts_with("image/"); });
        if(info.is_directory && !files.empty()) {
            first = files.front();
        }
        if(files.empty() || !programs::mime_type_for(first).starts_with("image/")) {
            return result::unsupported;
        }
        programs::set_shown(std::move(files));
        auto viewer = std::make_unique<programs::image_viewer>(first, loader);
        viewer->start_playing();
        xmb->push_overlay(std::move(viewer));
        return result::success;
    }

    result files_menu::activate_file(const file_info& info, action action) {
        std::filesystem::path file_path = path / info.name;

        if(action == action::ok) {
            return open_file(info);
        }

        if(action == action::options) {
            std::vector<std::string> options;
            std::vector<std::function<void()>> actions;

            const std::string_view type = info.content_type;
            const bool image = type.starts_with("image/"), plays = type.starts_with("video/") || type.starts_with("audio/");
            options.push_back(info.is_directory ? "Open Folder"_() : plays ? "Play"_() : image ? "Display"_() : "Open"_());
            actions.push_back([this, info]() {
                open_file(info);
            });

            if(image || (info.is_directory && column_name() == "photo")) {
                options.push_back("Slideshow"_());
                actions.push_back([this, info]() {
                    start_slideshow(info);
                });
            }

            options.push_back("Information"_());
            actions.push_back([this, info, file_path]() {
                show_information(info, file_path);
            });

            options.push_back("Sort By"_());
            actions.push_back([this]() {
                show_sort_options();
            });

            options.push_back("Delete"_());
            actions.push_back([this, file_path]() {
                ask_delete(file_path);
            });

            options.push_back("Copy"_());
            actions.push_back([this, file_path]() {
                xmb->set_clipboard([xmb = this->xmb, file_path](std::filesystem::path dst) {
                    return copy_path(xmb, file_path, dst);
                });
            });

            options.push_back("Move"_());
            actions.push_back([this, file_path]() {
                std::weak_ptr<bool> exists = exists_flag;
                auto* shell = xmb;
                xmb->set_clipboard([this, exists, shell, file_path](std::filesystem::path dst) {
                    bool moved = move_path(shell, file_path, dst);
                    if(moved) {
                        if(exists.lock()) {
                            reload();
                        }
                    }
                    return moved;
                });
            });

            options.push_back("Open in Another Program"_());
            actions.push_back([this, file_path]() {
                if(!open_path_external(file_path)) {
                    xmb->emplace_overlay<app::message_overlay>(
                        "Cannot Open File"_(),
                        "No external opener is available on this system."_()
                    );
                }
            });

            if(const auto& cb = xmb->get_clipboard()) {
                if(std::holds_alternative<std::function<bool(std::filesystem::path)>>(*cb)) {
                    options.push_back("Paste here"_());
                    actions.push_back([this]() {
                        if(const auto& clipboard = xmb->get_clipboard()) {
                            if(auto f = std::get_if<std::function<bool(std::filesystem::path)>>(&clipboard.value())) {
                                if((*f)(path)) {
                                    forget_scan();
                                    reload();
                                }
                            }
                        }
                    });

                    if(info.is_directory) {
                        options.push_back("Paste into this folder"_());
                        actions.push_back([this, file_path]() {
                            if(const auto& clipboard = xmb->get_clipboard()) {
                                if(auto f = std::get_if<std::function<bool(std::filesystem::path)>>(&clipboard.value())) {
                                    if((*f)(file_path)) {
                                        forget_scan();
                                        reload();
                                    }
                                }
                            }
                        });
                    }
                }
            }

            xmb->emplace_overlay<app::choice_overlay>(options, 0, [actions = std::move(actions)](unsigned int index) {
                if(index < actions.size()) {
                    actions[index]();
                }
            });
            return result::success;
        }

        return result::unsupported;
    }

    void files_menu::show_sort_options() {
        std::vector<std::string> options{"Name"_(), "Newest First"_(), "Oldest First"_(), "Largest First"_(),
            show_hidden ? "Hide Hidden Files"_() : "Show Hidden Files"_(), "Refresh"_()};
        xmb->emplace_overlay<app::choice_overlay>(options, static_cast<unsigned int>(sorted_by()),
            [this, alive = std::weak_ptr{exists_flag}](unsigned int index) {
                if(alive.expired()) {
                    return;
                }
                if(index < orders.size()) {
                    config::CONFIG.mediaSort[column_name()] = orders[index];
                    config::CONFIG.save_config();
                    resort();
                } else if(index == orders.size()) {
                    show_hidden = !show_hidden;
                    resort();
                } else {
                    forget_scan();
                    reload();
                }
            });
    }

    result files_menu::activate(action action) {
        if(!is_open) {
            return result::submenu;
        }
        if(auto* folder = selected_folder()) {
            if(folder->is_open || action == action::ok) {
                return folder->activate(action);
            }
            if(action == action::options && selected_submenu < extra_data_entries.size()) {
                return activate_file(extra_data_entries[selected_submenu].info, action);
            }
        }
        if(action == action::start_button) {
            return selected_submenu < extra_data_entries.size()
                ? start_slideshow(extra_data_entries[selected_submenu].info) : result::unsupported;
        }
        if(action == action::extra) {
            show_sort_options();
            return result::success;
        }

        auto r = simple_menu::activate(action);
        if(r != result::unsupported) {
            return r;
        }

        if(action == action::options) {
            show_sort_options();
            return result::success;
        }

        return result::unsupported;
    }

    void files_menu::get_button_actions(std::vector<std::pair<action, std::string>>& v) {
        if(!v.empty()) {
            return;
        }
        v.emplace_back(action::options, "Options"_());
        v.emplace_back(action::extra, "Sort By"_());
    }

    void files_menu::on_open() {
        simple_menu::on_open();
        reload();
    }

    void files_menu::resort() {
        try {
            rebuild_entries_from_cache();
        } catch(const std::exception& e) {
            spdlog::error("Error resorting files menu: {}", e.what());
        }
    }

}

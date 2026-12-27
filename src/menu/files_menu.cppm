/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
 *
 * Modified by Syndromatic Ltd for OpenXMB.
 * Portions Copyright (C) 2025 Syndromatic Ltd, Kavish Krishnakumar.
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

#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <chrono>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <atomic>
#include <type_traits>
#include <utility>
#include <vector>

export module phoenix.app:files_menu;

import spdlog;
import dreamrender;
import phoenix.config;
import phoenix.utils;
import :menu_base;
import :menu_utils;
import :media_art;
import :programs;

namespace app {
    class shell;
}

export namespace menu {

// JSON-based file info structure to replace Gio::FileInfo
struct file_info {
    std::string name;
    std::string display_name;
    std::string content_type;
    std::uint64_t size;
    bool is_directory;
    bool is_hidden;
    bool is_symlink;
    std::filesystem::file_time_type modification_time;
    
    file_info() = default;
    file_info(const std::filesystem::directory_entry& entry);
};

class files_menu : public simple_menu {
    public:
        files_menu(std::string name, dreamrender::texture&& icon, app::shell* xmb, std::filesystem::path path, dreamrender::resource_loader& loader);
        ~files_menu() override { stop_scan(); }

        void on_open() override;
        void on_close() override {
            simple_menu::on_close();
            stop_scan();
            if(selected_submenu < extra_data_entries.size()) {
                old_selected_item = extra_data_entries[selected_submenu].path;
            }
            drop_entries();
            forget_scan();
        }
        void tick() override;
        /* A folder's face and what is in it, once they are known. */
        const dreamrender::texture& get_icon() const override { return face.shown(icon); }
        dreamrender::texture& get_icon() { return icon; }
        std::string_view get_description() const override { return face.note(description); }
        std::optional<thumbnail> get_thumbnail() const override;

        unsigned int get_submenus_count() const override;
        menu_entry& get_submenu(unsigned int index) const override;
        result activate(action action) override;

        void get_button_actions(std::vector<std::pair<action, std::string>>& v) override;

        /* Folders come first in all of them, by name. */
        enum class order { name, newest, oldest, largest };
        static constexpr std::array orders{"name", "newest", "oldest", "largest"};     // as config.json has them

        /* A row's own picture, made and loaded only while the row is near the cursor:
         * a folder of three thousand photos is three gigabytes of them. */
        struct art {
            std::shared_ptr<media_art::item> wanted;
            std::shared_ptr<dreamrender::texture> texture;
            std::shared_ptr<dreamrender::texture> motif;    // the console's, until then

            [[nodiscard]] const dreamrender::texture& shown(const dreamrender::texture& otherwise) const {
                return texture && texture->loaded ? *texture : motif ? *motif : otherwise;
            }
            [[nodiscard]] std::string_view note(std::string_view otherwise) const {
                return wanted && wanted->done && !wanted->note.empty() ? std::string_view{wanted->note} : otherwise;
            }
        };
    private:
        void start_scan_async();
        void ensure_built() const; // may rebuild view entries from cache lazily
        void stop_scan();
        void forget_scan();
        [[nodiscard]] files_menu* selected_folder() const;
        void reload();
        void resort();
        void rebuild_entries_from_cache();
        void show_sort_options();
        void show_information(const file_info& info, const std::filesystem::path& file_path);
        void ask_delete(const std::filesystem::path& file_path);
        result start_slideshow(const file_info& info);
        void drop_entries();
        art& art_of(std::size_t row);
        void look_after(std::size_t row);
        result activate_file(const file_info& info, action action);
        result open_file(const file_info& info);

        app::shell* xmb;
        std::filesystem::path path;
        std::filesystem::path column = path;     // the folder the whole column shows
        dreamrender::resource_loader& loader;

        struct extra_data {
            std::filesystem::path path;
            file_info info;
        };
        std::vector<extra_data> extra_data_entries;

        [[nodiscard]] std::string column_name() const;
        [[nodiscard]] order sorted_by() const;
        bool show_hidden = false;

        art face;
        /* Pictures no row uses any more, until no frame can be drawing them. */
        std::vector<std::pair<std::chrono::steady_clock::time_point, std::shared_ptr<void>>> retired;
        std::shared_ptr<std::map<std::string, std::shared_ptr<dreamrender::texture>>> motifs
            = std::make_shared<std::map<std::string, std::shared_ptr<dreamrender::texture>>>();
        std::shared_ptr<dreamrender::texture> motif(const std::filesystem::path& icon);

        std::filesystem::path old_selected_item;
        unsigned int old_row = 0;
        unsigned int seen_changes = programs::changes();
        // This is extremely hacky, but it works for now.
        std::shared_ptr<bool> exists_flag = std::make_shared<bool>(true);

        /* The last look at the folder, kept so that sorting needs no disk. The
         * thread that looks holds on to it too: a folder's menu can be gone
         * before a slow disk has answered. */
        struct scan {
            std::mutex mutex;
            std::filesystem::path path;
            std::vector<file_info> infos;
            std::atomic<bool> scanning{false};
            std::atomic<bool> needs_rebuild{false};
            std::atomic<uint64_t> generation{0};
        };
        std::shared_ptr<scan> scanned = std::make_shared<scan>();
};

}

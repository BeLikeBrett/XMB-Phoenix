/* XMBShell, a console-like desktop shell
 * Copyright (C) 2025 - JCM
 *
 * This file (or substantial portions of it) is derived from XMBShell:
 *   https://github.com/JnCrMx/xmbshell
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
#include <concepts>
#include <ranges>
#include <stdexcept>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

export module phoenix.app:menu_base;
import dreamrender;
import phoenix.utils;

export namespace menu {

class menu_entry {
    public:
        virtual ~menu_entry() = default;

        virtual std::string_view get_name() const = 0;
        virtual std::string_view get_description() const = 0;
        virtual const dreamrender::texture& get_icon() const = 0;
        /*
         * The setting's current value, drawn in the row's right-hand column
         * (docs/research/PS3-XMB-REFERENCE.md §7.3c). Empty for a row that is not a
         * setting -- a folder, an action -- and such a row draws no second
         * column at all.
         */
        virtual std::string get_value() const {
            return {};
        }
        /*
         * Aspect to draw this row's icon at, width over height.
         *
         * 0 means "letterbox the art into a square quad", which is what every
         * row that carries a glyph wants. A game returns the console's own game
         * icon aspect instead, because a PS3 game is a *landscape* tile: the
         * firmware's default is 232x128 (1.8125), and the ICON0.PNG every
         * digital title ships is 320x176 (1.818) -- the same ratio. Letterboxing
         * one of those into a square draws it at 55% of the height of the rows
         * around it and it stops reading as a game at all.
         */
        virtual float get_icon_aspect() const {
            return 0.0f;
        }
        /* A row of the Photo, Music or Video column: how far from the middle of its
         * picture the name starts, in screen heights, and whether the picture is one
         * of its own, drawn as tall as a game's, or a folder's. */
        struct thumbnail {
            float name_at;
            bool own;
        };
        virtual std::optional<thumbnail> get_thumbnail() const {
            return std::nullopt;
        }
        /*
         * A **full-screen backdrop** for this row, or null for the vast majority
         * that have none.
         *
         * This is the console's `PIC1.PNG`: a PS3 digital title ships a
         * 1920x1080 image and the XMB puts it behind everything while that title
         * is highlighted — Sony's manual says so in as many words ("An image is
         * displayed when the icon is selected"), and a retail package confirms
         * the size exactly (docs/DIGITAL-GAMES.md §1a).
         *
         * A path, not a texture: only the row under the cursor shows one, so the
         * menu loads it when it is wanted rather than every row holding a
         * full-screen picture for as long as it exists.
         */
        virtual const std::filesystem::path& get_backdrop() const {
            static const std::filesystem::path none;
            return none;
        }
        /* How bright that picture is behind the type, 0 to 1. */
        virtual float get_backdrop_light() const {
            return 0.5f;
        }
        /*
         * A short word set on a plate at the right of the subtitle line — the
         * content's *format*. The console puts `PS3` there on a digital title
         * (docs/DIGITAL-GAMES.md §8); ours carries the launcher a game came
         * from, which is the same question asked of a machine with no formats.
         * Empty for everything that is not a game.
         */
        virtual std::string_view get_format_badge() const {
            return {};
        }
        /*
         * For a folder row: the first contained title's art, which the renderer
         * insets into the folder frame. The console composites these two — the
         * frame alone would read as a filing cabinet rather than a folder of
         * games (docs/DIGITAL-GAMES.md §14).
         */
        virtual const dreamrender::texture* get_folder_art() const {
            return nullptr;
        }
        /* A disc that is being read: its picture, and how far along it is, 0 to 1.
         * Null once it has been, and for everything that is no disc. */
        virtual const dreamrender::texture* get_disc() const {
            return nullptr;
        }
        virtual float get_disc_progress() const {
            return 1.0f;
        }
        /* And how far it has turned into the icon of what is on it. */
        virtual float get_disc_read() const {
            return 0.0f;
        }
        virtual result activate(action action) {
            return result::unsupported;
        }
};

class menu : public menu_entry {
    public:
        virtual unsigned int get_submenus_count() const {
            return 0;
        }
        virtual unsigned int get_selected_submenu() const {
            return 0;
        }
        virtual void select_submenu(unsigned int index) {
        }
        virtual menu_entry& get_submenu(unsigned int index) const {
            throw std::out_of_range("Index out of range");
        }
        virtual void on_open() {
        }
        virtual void on_close() {
        }
        /* Called once per frame for the selected column, so a menu can pick up
         * work finished on a background thread without blocking the render
         * loop. Default is a no-op. */
        virtual void tick() {
        }
        virtual void get_button_actions(std::vector<std::pair<action, std::string>>& v) {

        }
};

template<typename T>
class simple : public T {
    public:
        using icon_type = dreamrender::texture;

        simple(std::string name, icon_type&& icon, std::string description = "") :
            name(std::move(name)), icon(std::move(icon)), description(std::move(description)) {}
        ~simple() override = default;

        std::string_view get_name() const override {
            return name;
        }
        std::string_view get_description() const override {
            return description;
        }
        const dreamrender::texture& get_icon() const override {
            return icon;
        }
        dreamrender::texture& get_icon() {
            return icon;
        }
    private:
        std::string name;
    protected:
        std::string description;
        icon_type icon;
};

template<typename T>
class simple_shared : public T {
    public:
        using icon_type = std::shared_ptr<dreamrender::texture>;

        simple_shared(std::string name, icon_type&& icon, std::string description = "") :
            name(std::move(name)), icon(std::move(icon)), description(std::move(description)) {}
        ~simple_shared() override = default;

        std::string_view get_name() const override {
            return name;
        }
        std::string_view get_description() const override {
            return description;
        }
        const dreamrender::texture& get_icon() const override {
            return *icon;
        }
        dreamrender::texture& get_icon() {
            return *icon;
        }
    private:
        std::string name;
        std::string description;
        icon_type icon;
};

using simple_menu_shallow = simple<menu>;
using simple_menu_shallow_shared = simple_shared<menu>;
using simple_menu_entry = simple<menu_entry>;
using simple_menu_entry_shared = simple_shared<menu_entry>;

template<typename Base>
class action_menu_entry_generic : public Base {
    public:
        action_menu_entry_generic(
            std::string name, Base::icon_type&& icon,
            std::function<result()> on_activate, std::function<result(action)> on_action = {},
            std::string description = ""
        ) :
            Base(std::move(name), std::move(icon), std::move(description)), on_activate(std::move(on_activate)), on_action(std::move(on_action)) {}
        ~action_menu_entry_generic() override = default;

        result activate(action action) override {
            if(on_action) {
                return on_action(action);
            } else if(action != action::ok || !on_activate) {
                return result::unsupported; // a row may be text only, like "Loading..."
            }
            return on_activate();
        }
    private:
        std::function<result()> on_activate;
        std::function<result(action)> on_action;
};
/* An action row whose art is drawn at a fixed aspect rather than letterboxed --
 * see menu_entry::get_icon_aspect. */
template<typename Base>
class wide_action_menu_entry_generic : public action_menu_entry_generic<Base> {
    public:
        wide_action_menu_entry_generic(
            std::string name, Base::icon_type&& icon, float aspect,
            std::function<result()> on_activate, std::function<result(action)> on_action = {},
            std::string description = ""
        ) :
            action_menu_entry_generic<Base>(std::move(name), std::move(icon), std::move(on_activate),
                std::move(on_action), std::move(description)),
            aspect(aspect) {}

        float get_icon_aspect() const override { return aspect; }

        void set_backdrop(std::filesystem::path path, float light) {
            backdrop = std::move(path);
            backdrop_light = light;
        }
        void set_format_badge(std::string text) {
            badge = std::move(text);
        }
        void set_folder_art(std::unique_ptr<dreamrender::texture>&& tex) {
            folder_art = std::move(tex);
        }
        const dreamrender::texture* get_folder_art() const override {
            return folder_art && folder_art->loaded ? folder_art.get() : nullptr;
        }
        std::string_view get_format_badge() const override {
            return badge;
        }
        const std::filesystem::path& get_backdrop() const override { return backdrop; }
        float get_backdrop_light() const override { return backdrop_light; }
    private:
        float aspect;
        std::filesystem::path backdrop;
        float backdrop_light = 0.5f;
        std::unique_ptr<dreamrender::texture> folder_art;
        std::string badge;
};

using action_menu_entry = action_menu_entry_generic<simple_menu_entry>;
using wide_action_menu_entry = wide_action_menu_entry_generic<simple_menu_entry_shared>;
using action_menu_entry_shared = action_menu_entry_generic<simple_menu_entry_shared>;

/*
 * A settings row: an action row that also reports the setting's current value
 * for the right-hand column.
 *
 * The value is a callback rather than a stored string because nothing tells a
 * row when its setting changed -- Restore Default Settings rewrites every one
 * of them at once -- so it is read at draw time from the same config the option
 * list writes. Cheap: it is one branch and a short string per visible row.
 */
template<typename Base>
class option_menu_entry_generic : public action_menu_entry_generic<Base> {
    public:
        option_menu_entry_generic(
            std::string name, Base::icon_type&& icon,
            std::function<result()> on_activate, std::function<std::string()> value,
            std::string description = ""
        ) :
            action_menu_entry_generic<Base>(std::move(name), std::move(icon), std::move(on_activate),
                std::function<result(action)>{}, std::move(description)),
            value(std::move(value)) {}
        ~option_menu_entry_generic() override = default;

        std::string get_value() const override {
            return value ? value() : std::string{};
        }
    private:
        std::function<std::string()> value;
};
using option_menu_entry = option_menu_entry_generic<simple_menu_entry>;

template<typename Base>
class simple_menu_generic : public Base {
    public:
        simple_menu_generic(std::string name, Base::icon_type&& icon, std::string description = "") :
            Base(std::move(name), std::move(icon), std::move(description)) {}

        template<std::derived_from<menu_entry> T, std::size_t N>
        simple_menu_generic(const std::string& name, Base::icon_type&& icon, std::array<std::unique_ptr<T>, N>&& entries, std::string description = "") :
            Base(name, std::move(icon), std::move(description))
        {
            for(auto& entry : std::move(entries)) {
                this->entries.push_back(std::move(entry));
            }
        }
        simple_menu_generic(const std::string& name, Base::icon_type&& icon, std::ranges::range auto&& entries, std::string description = "") :
            Base(name, std::move(icon), std::move(description))
        {
            for(auto& entry : std::move(entries)) {
                this->entries.push_back(std::move(entry));
            }
        }
        ~simple_menu_generic() override = default;

        unsigned int get_submenus_count() const override {
            return entries.size();
        }
        menu_entry& get_submenu(unsigned int index) const override {
            return *entries.at(index);
        }
        unsigned int get_selected_submenu() const override {
            return selected_submenu;
        }
        void select_submenu(unsigned int index) override {
            selected_submenu = index;
        }
        result activate(action action) override {
            if(!is_open) {
                return result::submenu;
            }
            if(selected_submenu < entries.size()) {
                return entries.at(selected_submenu)->activate(action);
            }
            return result::unsupported;
        }
        void on_open() override {
            is_open = true;
        }
        void on_close() override {
            is_open = false;
        }
    protected:
        bool is_open = false;
        std::vector<std::unique_ptr<menu_entry>> entries;
        unsigned int selected_submenu = 0;
};
using simple_menu = simple_menu_generic<simple_menu_shallow>;
using simple_menu_shared = simple_menu_generic<simple_menu_shallow_shared>;

}

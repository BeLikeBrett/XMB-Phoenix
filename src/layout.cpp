/* OpenXMB — data-driven XMB layout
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

#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

module openxmb.layout;

import spdlog;
import openxmb.config;

namespace layout {

namespace {

std::filesystem::path env_path(const char* name) {
    if(const char* value = std::getenv(name); value && *value) {
        return value;
    }
    return {};
}

std::filesystem::path user_config_directory() {
#if defined(_WIN32)
    if(auto path = env_path("LOCALAPPDATA"); !path.empty()) {
        return path / "OpenXMB";
    }
#elif defined(__APPLE__)
    if(auto path = env_path("HOME"); !path.empty()) {
        return path / "Library" / "Application Support" / "OpenXMB";
    }
#else
    if(auto path = env_path("XDG_CONFIG_HOME"); !path.empty()) {
        return path / "openxmb";
    }
    if(auto path = env_path("HOME"); !path.empty()) {
        return path / ".config" / "openxmb";
    }
#endif
    return std::filesystem::current_path();
}

column_spec column(std::string id, std::string type,
    std::string path = {}, std::string category = {})
{
    column_spec c;
    c.id = std::move(id);
    c.type = std::move(type);
    c.path = std::move(path);
    c.category = std::move(category);
    return c;
}

/* Reads an optional string field, tolerating a wrong type rather than throwing
 * the whole layout away for one bad key. */
std::string opt_string(const nlohmann::json& obj, const char* key, const std::string& id) {
    auto it = obj.find(key);
    if(it == obj.end() || it->is_null()) {
        return {};
    }
    if(!it->is_string()) {
        spdlog::warn("Layout: column \"{}\" has non-string \"{}\", ignoring it", id, key);
        return {};
    }
    return it->get<std::string>();
}

bool opt_bool(const nlohmann::json& obj, const char* key, const std::string& id) {
    auto it = obj.find(key);
    if(it == obj.end() || it->is_null()) {
        return false;
    }
    if(!it->is_boolean()) {
        spdlog::warn("Layout: column \"{}\" has non-boolean \"{}\", ignoring it", id, key);
        return false;
    }
    return it->get<bool>();
}

}

spec builtin_default() {
    spec s;
    s.columns = {
        column("users",       "users"),
        column("settings",    "settings"),
        column("photo",       "files", "$pictures"),
        column("music",       "files", "$music"),
        column("video",       "files", "$videos"),
        column("game",        "applications", {}, "Game"),
        column("network",     "placeholder"),
        /* The console's own order, observed end to end on firmware 4.93
         * (docs/PS3-XMB-REFERENCE.md §7.3). There is no TV column — TV is
         * conditional and this console does not show it. */
        column("psn",         "psn"),
        column("friends",     "friends"),
        column("messages",    "messages"),
    };
    return s;
}

std::filesystem::path layout_path() {
    std::error_code ec;

    if(auto path = env_path("OPENXMB_LAYOUT"); !path.empty()) {
        /* An explicit override is honoured even if missing, so a typo surfaces
         * as a warning instead of silently loading a different file. */
        return path;
    }
    if(auto path = user_config_directory() / "layout.json"; std::filesystem::exists(path, ec)) {
        return path;
    }
    if(auto path = config::CONFIG.asset_directory / "layout.json"; std::filesystem::exists(path, ec)) {
        return path;
    }
    return {};
}

std::optional<std::filesystem::file_time_type> layout_mtime() {
    auto path = layout_path();
    if(path.empty()) {
        return std::nullopt;
    }
    std::error_code ec;
    auto time = std::filesystem::last_write_time(path, ec);
    if(ec) {
        return std::nullopt;
    }
    return time;
}

spec load() {
    auto path = layout_path();
    if(path.empty()) {
        spdlog::debug("No layout.json found, using the built-in layout");
        return builtin_default();
    }

    std::error_code ec;
    if(!std::filesystem::exists(path, ec)) {
        spdlog::warn("Layout file {} does not exist, using the built-in layout", path.string());
        return builtin_default();
    }

    try {
        std::ifstream file(path);
        if(!file.is_open()) {
            spdlog::warn("Could not open layout file {}, using the built-in layout", path.string());
            return builtin_default();
        }

        nlohmann::json json;
        file >> json;

        auto columns = json.find("columns");
        if(columns == json.end() || !columns->is_array()) {
            spdlog::warn("Layout file {} has no \"columns\" array, using the built-in layout", path.string());
            return builtin_default();
        }

        spec s;
        for(const auto& entry : *columns) {
            if(!entry.is_object()) {
                spdlog::warn("Layout: skipping a non-object entry in \"columns\"");
                continue;
            }

            column_spec c;
            c.id = opt_string(entry, "id", "<no id>");
            if(c.id.empty()) {
                spdlog::warn("Layout: skipping a column with no \"id\"");
                continue;
            }
            c.type = opt_string(entry, "type", c.id);
            if(c.type.empty()) {
                spdlog::warn("Layout: column \"{}\" has no \"type\", skipping it", c.id);
                continue;
            }
            c.name = opt_string(entry, "name", c.id);
            c.icon = opt_string(entry, "icon", c.id);
            c.path = opt_string(entry, "path", c.id);
            c.category = opt_string(entry, "category", c.id);
            c.hidden = opt_bool(entry, "hidden", c.id);

            if(c.hidden) {
                spdlog::debug("Layout: column \"{}\" is hidden, skipping it", c.id);
                continue;
            }

            s.columns.push_back(std::move(c));
        }

        if(s.columns.empty()) {
            spdlog::warn("Layout file {} produced no usable columns, using the built-in layout", path.string());
            return builtin_default();
        }

        spdlog::info("Loaded layout from {} with {} column(s)", path.string(), s.columns.size());
        return s;
    } catch(const std::exception& e) {
        /* A broken layout file must never stop the shell from booting. */
        spdlog::error("Failed to parse layout file {}: {}. Using the built-in layout.",
            path.string(), e.what());
        return builtin_default();
    }
}

}

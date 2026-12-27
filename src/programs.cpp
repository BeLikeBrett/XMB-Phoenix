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
#include <cerrno>
#include <cctype>
#include <filesystem>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>
#include <fstream>
#include <nlohmann/json.hpp>
#include <map>

#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

module phoenix.app;

import spdlog;
import :programs;

namespace programs {

std::string lower_extension(const std::filesystem::path& path) {
    std::string ext = path.extension().string();
    std::ranges::transform(ext, ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

std::string mime_type_for(const std::filesystem::path& path) {
    static const std::map<std::string, std::string, std::less<>> mime_types = {
        {".txt", "text/plain"}, {".md", "text/markdown"}, {".html", "text/html"}, {".htm", "text/html"},
        {".css", "text/css"}, {".js", "application/javascript"}, {".json", "application/json"},
        {".xml", "application/xml"}, {".pdf", "application/pdf"},

        {".jpg", "image/jpeg"}, {".jpeg", "image/jpeg"}, {".png", "image/png"}, {".gif", "image/gif"},
        {".bmp", "image/bmp"}, {".svg", "image/svg+xml"}, {".ico", "image/x-icon"}, {".webp", "image/webp"},
        {".tif", "image/tiff"}, {".tiff", "image/tiff"}, {".tga", "image/x-tga"},

        {".mp3", "audio/mpeg"}, {".wav", "audio/wav"}, {".ogg", "audio/ogg"}, {".oga", "audio/ogg"},
        {".opus", "audio/opus"}, {".flac", "audio/flac"}, {".m4a", "audio/mp4"}, {".aac", "audio/aac"},
        {".wma", "audio/x-ms-wma"}, {".aif", "audio/aiff"}, {".aiff", "audio/aiff"},

        {".mp4", "video/mp4"}, {".m4v", "video/mp4"}, {".avi", "video/x-msvideo"}, {".mkv", "video/x-matroska"},
        {".mov", "video/quicktime"}, {".webm", "video/webm"}, {".mpg", "video/mpeg"}, {".mpeg", "video/mpeg"},
        {".wmv", "video/x-ms-wmv"}, {".flv", "video/x-flv"}, {".ts", "video/mp2t"}, {".m2ts", "video/mp2t"},

        {".zip", "application/zip"}, {".tar", "application/x-tar"}, {".gz", "application/gzip"},
        {".7z", "application/x-7z-compressed"}, {".exe", "application/x-executable"},
        {".deb", "application/vnd.debian.binary-package"}, {".rpm", "application/x-rpm"},
        {".app", "application/x-executable"}, {".dmg", "application/x-apple-diskimage"},
    };
    const auto it = mime_types.find(lower_extension(path));
    return it == mime_types.end() ? "application/octet-stream" : it->second;
}

bool before(const std::filesystem::path& a, const std::filesystem::path& b) {
    const std::string x = a.filename().string(), y = b.filename().string();
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    std::size_t i = 0, j = 0;
    while(i < x.size() && j < y.size()) {
        if(digit(x[i]) && digit(y[j])) {
            while(i < x.size() && x[i] == '0') { i++; }
            while(j < y.size() && y[j] == '0') { j++; }
            std::size_t n = 0, m = 0;
            while(i + n < x.size() && digit(x[i + n])) { n++; }
            while(j + m < y.size() && digit(y[j + m])) { m++; }
            if(n != m) {
                return n < m;       // the longer number is the larger one
            }
            if(const int c = x.compare(i, n, y, j, m); c != 0) {
                return c < 0;
            }
            i += n;
            j += m;
            continue;
        }
        const int c = std::tolower(static_cast<unsigned char>(x[i])), d = std::tolower(static_cast<unsigned char>(y[j]));
        if(c != d) {
            return c < d;
        }
        i++;
        j++;
    }
    return x.size() - i != y.size() - j ? x.size() - i < y.size() - j : x < y;
}

bool move_to_trash(const std::filesystem::path& path) {
    std::string file = path.string(), command = "gio", verb = "trash", rest = "--";
    std::array<char*, 5> argv{command.data(), verb.data(), rest.data(), file.data(), nullptr};
    pid_t pid{};
    int status = -1;
    if(::posix_spawnp(&pid, "gio", nullptr, nullptr, argv.data(), environ) == 0) {
        while(::waitpid(pid, &status, 0) == -1 && errno == EINTR) {}
    }
    if(status != 0) {
        spdlog::error("Could not move {} to the trash", file);
    }
    note_change();
    return status == 0;
}

namespace {
std::vector<std::filesystem::path> shown;
std::filesystem::path viewed;
unsigned int changed = 0;
}
unsigned int changes() { return changed; }
void note_change() { changed++; }
void note_viewed(std::filesystem::path path) { viewed = std::move(path); }
std::filesystem::path take_viewed() { return std::exchange(viewed, {}); }
void set_shown(std::vector<std::filesystem::path> files) {
    shown = std::move(files);
}

std::vector<std::filesystem::path> siblings_of(const std::filesystem::path& path, std::string_view mime_prefix) {
    std::vector<std::filesystem::path> found;
    if(std::ranges::find(shown, path) != shown.end()) {
        std::ranges::copy_if(shown, std::back_inserter(found), [&](const auto& p) { return mime_type_for(p).starts_with(mime_prefix); });
        return found;
    }
    std::error_code ec;
    for(std::filesystem::directory_iterator it{path.parent_path(), ec}, end; !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        const auto& p = it->path();
        if(it->is_regular_file(entry_ec) && p.filename().native()[0] != '.' && mime_type_for(p).starts_with(mime_prefix)) {
            found.push_back(p);
        }
    }
    std::ranges::sort(found, before);
    if(std::ranges::find(found, path) == found.end()) {
        found = {path};
    }
    return found;
}

file_info::file_info(const std::filesystem::path& path) {
    name = path.filename().string();
    display_name = name;
    mime_type = mime_type_for(path);
    content_type = mime_type;
    fast_content_type = mime_type;

    // Try to determine icon name based on file type
    if (mime_type.find("text/") == 0) {
        icon_name = "text-x-generic";
    } else if (mime_type.find("image/") == 0) {
        icon_name = "image-x-generic";
    } else if (mime_type.find("audio/") == 0) {
        icon_name = "audio-x-generic";
    } else if (mime_type.find("video/") == 0) {
        icon_name = "video-x-generic";
    } else if (mime_type.find("application/") == 0) {
        icon_name = "application-x-generic";
    } else {
        icon_name = "text-x-generic";
    }
    
    content_type_string = mime_type;
}

}

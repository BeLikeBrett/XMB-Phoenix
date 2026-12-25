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
#include <cctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#include <fstream>
#include <nlohmann/json.hpp>
#include <map>

module phoenix.app;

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

std::vector<std::filesystem::path> siblings_of(const std::filesystem::path& path, std::string_view mime_prefix) {
    std::vector<std::filesystem::path> found;
    std::error_code ec;
    for(std::filesystem::directory_iterator it{path.parent_path(), ec}, end; !ec && it != end; it.increment(ec)) {
        std::error_code entry_ec;
        const auto& p = it->path();
        if(it->is_regular_file(entry_ec) && p.filename().native()[0] != '.' && mime_type_for(p).starts_with(mime_prefix)) {
            found.push_back(p);
        }
    }
    std::ranges::sort(found); // the order the column lists them in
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

/* XMB Phoenix — pictures for photos, music and videos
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
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include <sys/resource.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/display.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

module phoenix.app;

import dreamrender;
import spdlog;
import phoenix.config;
import phoenix.picture;
import :media_art;
import :programs;

namespace media_art {

namespace fs = std::filesystem;

namespace {

/* Longest side of a kept picture; a row is far smaller, even at 4K. */
constexpr int side = 512;
constexpr int version = 1;      // bump when a picture comes out different

fs::path base_dir(const char* variable, const char* otherwise) {
    const char* set = std::getenv(variable);
    const char* home = std::getenv("HOME");
    return (set && *set ? fs::path{set} : fs::path{home ? home : "."} / otherwise) / "xmb-phoenix";
}
fs::path cache_dir() { return base_dir("XDG_CACHE_HOME", ".cache") / "media"; }
fs::path icon_file(const fs::path& video) {
    return base_dir("XDG_DATA_HOME", ".local/share") / "video-icons"
        / std::format("{:016x}.jpg", std::hash<std::string>{}(video.string()));
}

std::string stamp(const fs::path& path) {
    std::error_code ec;
    const auto when = fs::last_write_time(path, ec).time_since_epoch().count();
    std::error_code ec2;
    const auto size = fs::file_size(path, ec2);
    return std::format("{}@{}#{}", path.string(), ec ? 0 : when, ec2 ? 0 : size);
}
fs::path kept(std::string_view from, bool opaque) {
    return cache_dir() / std::format("{:016x}.{}", std::hash<std::string>{}(std::format("{}|{}", from, version)), opaque ? "jpg" : "png");
}

/* An open video or song. Frames come out upright, in their true shape. */
class reader {
    public:
        explicit reader(const fs::path& path) {
            if(avformat_open_input(&format, path.c_str(), nullptr, nullptr) != 0) {
                format = nullptr;
                return;
            }
            if(avformat_find_stream_info(format, nullptr) < 0) {
                avformat_close_input(&format);
                return;
            }
            for(unsigned int i = 0; i < format->nb_streams; i++) {
                const auto* s = format->streams[i];
                if(s->codecpar->codec_type != AVMEDIA_TYPE_VIDEO) {
                    continue;
                }
                if(s->disposition & AV_DISPOSITION_ATTACHED_PIC) {
                    if(cover < 0) { cover = static_cast<int>(i); }
                } else if(film < 0) {
                    film = static_cast<int>(i);
                }
            }
        }
        ~reader() {
            sws_freeContext(scaler);
            av_frame_free(&frame);
            av_packet_free(&packet);
            avcodec_free_context(&codec);
            if(format) {
                avformat_close_input(&format);
            }
        }
        reader(const reader&) = delete;
        reader& operator=(const reader&) = delete;

        [[nodiscard]] double seconds() const {
            return format && format->duration > 0 ? static_cast<double>(format->duration)/AV_TIME_BASE : 0.0;
        }

        [[nodiscard]] facts read() const {
            facts f;
            if(!format) {
                return f;
            }
            f.seconds = seconds();
            const auto name = [](const AVCodecParameters* p) -> std::string {
                switch(p->codec_id) {
                    case AV_CODEC_ID_H264: return "H.264";
                    case AV_CODEC_ID_HEVC: return "H.265";
                    case AV_CODEC_ID_AC3: return "Dolby Digital";
                    case AV_CODEC_ID_EAC3: return "Dolby Digital Plus";
                    case AV_CODEC_ID_VORBIS: return "Vorbis";
                    case AV_CODEC_ID_OPUS: return "Opus";
                    default: break;
                }
                const auto* d = avcodec_descriptor_get(p->codec_id);
                std::string s = d ? d->name : "";
                std::ranges::transform(s, s.begin(), [](unsigned char c) { return c == '_' ? ' ' : static_cast<char>(std::toupper(c)); });
                return s;
            };
            if(film >= 0) {
                auto* s = format->streams[film];
                const bool turned = quarter_turns(s) % 2 != 0;
                f.width = turned ? s->codecpar->height : s->codecpar->width;
                f.height = turned ? s->codecpar->width : s->codecpar->height;
                f.fps = av_q2d(av_guess_frame_rate(format, s, nullptr));
                f.video = name(s->codecpar);
            }
            if(const int a = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0); a >= 0) {
                f.audio = name(format->streams[a]->codecpar);
                tag(format->streams[a]->metadata, f);
            }
            tag(format->metadata, f);
            return f;
        }

        /* The picture put into the file itself, a jacket or a poster. */
        pictures::picture attached() {
            if(!format || cover < 0) {
                return {};
            }
            const auto& p = format->streams[cover]->attached_pic;
            return p.data ? pictures::load(std::span<const std::uint8_t>{p.data, static_cast<std::size_t>(p.size)}, side) : pictures::picture{};
        }

        /* The first whole frame at or before `at`, as RGBA. */
        bool grab(double at, int longest, std::vector<std::uint8_t>& pixels, int& w, int& h) {
            if(!open_codec()) {
                return false;
            }
            auto* s = format->streams[film];
            const auto start = s->start_time == AV_NOPTS_VALUE ? 0 : s->start_time;
            const auto goal = start + static_cast<std::int64_t>(at/av_q2d(s->time_base));
            if(av_seek_frame(format, film, goal, AVSEEK_FLAG_BACKWARD) < 0 && av_seek_frame(format, film, start, AVSEEK_FLAG_BACKWARD) < 0) {
                return false;
            }
            avcodec_flush_buffers(codec);
            bool ended = false;
            for(int tries = 0; tries < 400; tries++) {
                const int got = avcodec_receive_frame(codec, frame);
                if(got == 0) {
                    return convert(s, longest, pixels, w, h);
                }
                if(got != AVERROR(EAGAIN) || ended) {
                    return false;
                }
                if(av_read_frame(format, packet) < 0) {
                    ended = true;
                    avcodec_send_packet(codec, nullptr);
                    continue;
                }
                if(packet->stream_index == film) {
                    avcodec_send_packet(codec, packet);     // a damaged one is skipped
                }
                av_packet_unref(packet);
            }
            return false;
        }

    private:
        static void tag(const AVDictionary* from, facts& f) {
            for(auto [key, to] : {std::pair{"title", &f.title}, std::pair{"artist", &f.artist}, std::pair{"album", &f.album}}) {
                if(const auto* e = av_dict_get(from, key, nullptr, 0); e && to->empty()) {
                    *to = e->value;
                }
            }
        }
        static int quarter_turns(const AVStream* s) {
            const auto* data = av_packet_side_data_get(s->codecpar->coded_side_data, s->codecpar->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
            if(!data || data->size < 9*sizeof(std::int32_t)) {
                return 0;
            }
            const double angle = av_display_rotation_get(reinterpret_cast<const std::int32_t*>(data->data));
            return std::isnan(angle) ? 0 : (static_cast<int>(std::lround(-angle/90.0)) % 4 + 4) % 4;    // clockwise
        }
        bool open_codec() {
            if(codec) {
                return true;
            }
            if(!format || film < 0) {
                return false;
            }
            const auto* p = format->streams[film]->codecpar;
            const auto* decoder = avcodec_find_decoder(p->codec_id);
            if(p->codec_id == AV_CODEC_ID_AV1) {        // FFmpeg's own AV1 needs a graphics card
                if(const auto* own = avcodec_find_decoder_by_name("libdav1d")) { decoder = own; }
            }
            codec = decoder ? avcodec_alloc_context3(decoder) : nullptr;
            if(!codec || avcodec_parameters_to_context(codec, p) < 0) {
                avcodec_free_context(&codec);
                return false;
            }
            codec->thread_count = 2;
            codec->skip_loop_filter = AVDISCARD_NONREF;
            if(avcodec_open2(codec, decoder, nullptr) < 0) {
                avcodec_free_context(&codec);
                return false;
            }
            frame = av_frame_alloc();
            packet = av_packet_alloc();
            return frame && packet;
        }
        bool convert(AVStream* s, int longest, std::vector<std::uint8_t>& pixels, int& w, int& h) {
            const auto shape = av_guess_sample_aspect_ratio(format, s, frame);
            const double wide = frame->width*(shape.num > 0 && shape.den > 0 ? av_q2d(shape) : 1.0);
            const double k = std::min(1.0, longest/std::max(wide, static_cast<double>(frame->height)));
            int tw = std::max(2, static_cast<int>(std::lround(wide*k))), th = std::max(2, static_cast<int>(std::lround(frame->height*k)));
            scaler = sws_getCachedContext(scaler, frame->width, frame->height, static_cast<AVPixelFormat>(frame->format),
                tw, th, AV_PIX_FMT_RGBA, SWS_AREA | SWS_ACCURATE_RND | SWS_FULL_CHR_H_INT, nullptr, nullptr, nullptr);
            if(!scaler) {
                return false;
            }
            /* The wrong matrix is a green or orange cast; unsaid, it goes by the size as everywhere. */
            const int space = frame->colorspace == AVCOL_SPC_UNSPECIFIED ? (frame->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601)
                : static_cast<int>(frame->colorspace);
            sws_setColorspaceDetails(scaler, sws_getCoefficients(space), frame->color_range == AVCOL_RANGE_JPEG,
                sws_getCoefficients(SWS_CS_DEFAULT), 1, 0, 1 << 16, 1 << 16);
            std::vector<std::uint8_t> flat(static_cast<std::size_t>(tw)*th*4);
            std::array<std::uint8_t*, 4> to{flat.data(), nullptr, nullptr, nullptr};
            std::array<int, 4> pitch{tw*4, 0, 0, 0};
            if(sws_scale(scaler, frame->data, frame->linesize, 0, frame->height, to.data(), pitch.data()) <= 0) {
                return false;
            }
            const int turns = quarter_turns(s);
            w = turns % 2 ? th : tw;
            h = turns % 2 ? tw : th;
            if(turns == 0) {
                pixels = std::move(flat);
            } else {
                pixels.resize(flat.size());
                for(int y = 0; y < th; y++) {
                    for(int x = 0; x < tw; x++) {
                        const int dx = turns == 1 ? th - 1 - y : turns == 2 ? tw - 1 - x : y;
                        const int dy = turns == 1 ? x : turns == 2 ? th - 1 - y : tw - 1 - x;
                        std::copy_n(&flat[(static_cast<std::size_t>(y)*tw + x)*4], 4, &pixels[(static_cast<std::size_t>(dy)*w + dx)*4]);
                    }
                }
            }
            for(std::size_t i = 3; i < pixels.size(); i += 4) { pixels[i] = 255; }
            return true;
        }

        AVFormatContext* format = nullptr;
        AVCodecContext* codec = nullptr;
        AVFrame* frame = nullptr;
        AVPacket* packet = nullptr;
        SwsContext* scaler = nullptr;
        int film = -1, cover = -1;
};

pictures::picture from_pixels(const std::vector<std::uint8_t>& pixels, int w, int h) {
    pictures::picture p(w, h);
    for(std::size_t i = 0; i < p.px.size(); i++) { p.px[i] = static_cast<float>(pixels[i])/255.0f; }
    return p;
}

/* How much there is to see in it: next to nothing for black, white or a fade. */
float interest(const std::vector<std::uint8_t>& pixels) {
    double sum = 0.0, squares = 0.0;
    std::size_t n = 0;
    for(std::size_t i = 0; i + 3 < pixels.size(); i += 16, n++) {
        const double y = 0.2126*pixels[i] + 0.7152*pixels[i + 1] + 0.0722*pixels[i + 2];
        sum += y;
        squares += y*y;
    }
    return n ? static_cast<float>(std::sqrt(std::max(0.0, squares/n - sum/n*(sum/n)))) : 0.0f;
}

pictures::picture from_video(reader& r) {
    if(auto poster = r.attached(); !poster.empty()) {
        return poster;
    }
    std::vector<std::uint8_t> pixels, best;
    int w = 0, h = 0, best_w = 0, best_h = 0;
    float most = -1.0f;
    for(const double part : {0.1, 0.25, 0.4, 0.6, 0.0}) {
        if(r.grab(r.seconds()*part, side, pixels, w, h)) {
            if(const float much = interest(pixels); much > most) {
                most = much;
                best.swap(pixels);
                best_w = w;
                best_h = h;
            }
            if(most > 18.0f) {
                break;
            }
        }
    }
    return best.empty() ? pictures::picture{} : from_pixels(best, best_w, best_h);
}

/* A picture somebody put beside the files: folder.jpg and its relatives. */
fs::path beside(const fs::path& folder) {
    std::error_code ec;
    for(const char* name : {"folder", "cover", "front", "poster", "Folder", "Cover", "Front", "AlbumArt"}) {
        for(const char* ext : {".jpg", ".png", ".jpeg", ".webp"}) {
            if(auto p = folder/(std::string{name} + ext); fs::is_regular_file(p, ec)) {
                return p;
            }
        }
    }
    return {};
}

bool opaque(const pictures::picture& p) {
    for(std::size_t i = 3; i < p.px.size(); i += 4) {
        if(p.px[i] < 0.995f) { return false; }
    }
    return true;
}

/* A file's own small picture, made if it is not kept yet. */
fs::path file_picture(const fs::path& path, kind what, item* about) {
    std::error_code ec;
    const auto from = stamp(path);
    const auto flat = kept(from, true), clear = kept(from, false), none = kept(from, true).replace_extension("none");
    fs::path found = fs::exists(flat, ec) ? flat : fs::exists(clear, ec) ? clear : fs::path{};
    std::unique_ptr<reader> r;
    if(what != kind::photo && (about || found.empty())) {
        r = std::make_unique<reader>(path);
        if(about && r->seconds() > 0.0) {
            about->note = time_text(r->seconds());
        }
    }
    if(what == kind::video) {
        if(auto own = icon_file(path); fs::exists(own, ec)) {
            return own;
        }
    }
    if(!found.empty()) {
        fs::last_write_time(found, fs::file_time_type::clock::now(), ec);   // in use: prune() goes by this
        return found;
    }
    if(fs::exists(none, ec)) {
        return {};
    }
    pictures::picture p;
    if(what == kind::photo) {
        p = pictures::upright(pictures::load(path, side), dreamrender::read_photo_facts(path).orientation);
    } else if(what == kind::video) {
        p = from_video(*r);
    } else {
        p = r->attached();
        if(p.empty()) {
            p = pictures::load(beside(path.parent_path()), side);
        }
    }
    fs::create_directories(cache_dir(), ec);
    if(p.empty()) {
        if(std::FILE* f = std::fopen(none.c_str(), "w")) { std::fclose(f); }
        return {};
    }
    p = pictures::fit(p, side);
    const bool flat_one = opaque(p);
    const auto& to = flat_one ? flat : clear;
    return pictures::save(p, to, flat_one) ? to : fs::path{};
}

struct look {       // into a folder
    std::vector<fs::path> files, folders;
};
look look_into(const fs::path& folder, kind what) {
    const std::string_view prefix = what == kind::photo ? "image/" : what == kind::music ? "audio/" : "video/";
    look l;
    std::error_code ec;
    for(fs::directory_iterator it{folder, ec}, end; !ec && it != end; it.increment(ec)) {
        const auto& p = it->path();
        std::error_code type_ec;
        if(p.filename().native()[0] == '.') {
            continue;
        }
        if(it->is_directory(type_ec)) {
            l.folders.push_back(p);
        } else if(programs::mime_type_for(p).starts_with(prefix)) {
            l.files.push_back(p);
        }
    }
    std::ranges::sort(l.files, programs::before);
    std::ranges::sort(l.folders, programs::before);
    return l;
}

/* What stands for a folder: a picture put there for it, else its first file that
 * has one, else what is in the folders inside it. */
fs::path face_of(const fs::path& folder, kind what, const look& l, int deeper) {
    if(what != kind::photo) {
        if(auto own = beside(folder); !own.empty()) {
            return file_picture(own, kind::photo, nullptr);
        }
    }
    for(std::size_t i = 0; i < l.files.size() && i < 4; i++) {
        if(auto p = file_picture(l.files[i], what, nullptr); !p.empty()) {
            return p;
        }
    }
    for(std::size_t i = 0; i < l.folders.size() && i < 8 && deeper > 0; i++) {
        if(auto p = face_of(l.folders[i], what, look_into(l.folders[i], what), deeper - 1); !p.empty()) {
            return p;
        }
    }
    return {};
}

struct window { const char* art; int x, y, w, h; };     // in the console's own pixels

fs::path folder_picture(const fs::path& folder, kind what, item& about) {
    const auto l = look_into(folder, what);
    const auto counted = [](std::size_t n, const char* one) { return std::format("{} {}{}", n, one, n == 1 ? "" : "s"); };
    about.note = !l.files.empty() || l.folders.empty() ? counted(l.files.size(), what == kind::photo ? "Image" : "Title")
        : counted(l.folders.size(), "Folder");

    const auto face = face_of(folder, what, l, 2);
    if(face.empty()) {
        return {};
    }
    const window at = what == kind::photo ? window{"icon_files_photo_folder_pic.png", 52, 36, 141, 106}
        : what == kind::music ? window{"icon_files_music_folder_pic.png", 40, 36, 106, 106}
        : window{"icon_files_video_folder.png", 66, 36, 187, 106};
    const auto base = config::CONFIG.asset_directory / "icons" / at.art;
    const auto to = kept(stamp(face) + "|" + stamp(base), false);
    std::error_code ec;
    if(fs::exists(to, ec)) {
        fs::last_write_time(to, fs::file_time_type::clock::now(), ec);
        return to;
    }
    const auto plain = pictures::load(base), inside = pictures::load(face);
    if(plain.empty() || inside.empty()) {
        return {};
    }
    constexpr int k = 2;    // twice the console's, for a 4K screen
    auto out = pictures::resample(plain, 0.0f, 0.0f, static_cast<float>(plain.w), static_cast<float>(plain.h), plain.w*k, plain.h*k);
    /* The window's edge is a shade darker, so a pale picture does not run into the rim. */
    pictures::picture edge(at.w*k + 2, at.h*k + 2);
    for(std::size_t i = 3; i < edge.px.size(); i += 4) { edge.px[i] = 0.35f; }
    pictures::draw_over(out, edge, at.x*k - 1, at.y*k - 1);
    pictures::draw_over(out, pictures::cover(inside, at.w*k, at.h*k), at.x*k, at.y*k);
    return pictures::save(out, to, false) ? to : fs::path{};
}

/* Once a run: what nobody has looked at in three months goes. */
void prune() {
    std::error_code ec;
    const auto old = fs::file_time_type::clock::now() - std::chrono::hours(24*90);
    for(const auto& f : fs::directory_iterator(cache_dir(), ec)) {
        std::error_code file_ec;
        if(f.is_regular_file(file_ec) && f.last_write_time(file_ec) < old && !file_ec) {
            fs::remove(f.path(), file_ec);
        }
    }
}

struct job { fs::path path; kind what; bool folder; std::shared_ptr<item> to; };
struct queue {
    std::mutex mutex;
    std::condition_variable wake;
    std::deque<job> jobs;
    bool started = false;
};
/* Never torn down: its threads may be deep inside a slow disk when the shell quits. */
queue& work() {
    static auto* q = new queue;
    return *q;
}

void worker(bool first) {
    ::setpriority(PRIO_PROCESS, static_cast<id_t>(::gettid()), 10);
    if(first) {
        prune();
    }
    auto& q = work();
    while(true) {
        job j;
        {
            std::unique_lock l(q.mutex);
            q.wake.wait(l, [&] { return !q.jobs.empty(); });
            j = std::move(q.jobs.back());
            q.jobs.pop_back();
        }
        if(j.to.use_count() == 1) {
            continue;       // scrolled past
        }
        try {
            j.to->picture = j.folder ? folder_picture(j.path, j.what, *j.to) : file_picture(j.path, j.what, j.to.get());
        } catch(const std::exception& e) {
            spdlog::warn("No picture for {}: {}", j.path.string(), e.what());
        }
        j.to->done.store(true, std::memory_order_release);
    }
}

}

facts read_facts(const fs::path& path) {
    return reader{path}.read();
}

std::string time_text(double seconds) {
    const auto total = static_cast<long>(std::max(seconds, 0.0));
    return total >= 3600 ? std::format("{}:{:02}:{:02}", total/3600, total/60 % 60, total % 60)
        : std::format("{}:{:02}", total/60, total % 60);
}

std::shared_ptr<item> request(fs::path path, kind what, bool folder) {
    auto to = std::make_shared<item>();
    auto& q = work();
    {
        const std::lock_guard l(q.mutex);
        if(!q.started) {
            q.started = true;
            av_log_set_level(AV_LOG_FATAL);
            for(int i = 0; i < 3; i++) { std::thread(worker, i == 0).detach(); }
        }
        std::erase_if(q.jobs, [](const job& j) { return j.to.use_count() == 1; });
        q.jobs.push_back({std::move(path), what, folder, to});
    }
    q.wake.notify_one();
    return to;
}

bool set_icon(const fs::path& video, double seconds) {
    std::vector<std::uint8_t> pixels;
    int w = 0, h = 0;
    if(reader r{video}; !r.grab(seconds, side, pixels, w, h)) {
        return false;
    }
    const auto to = icon_file(video);
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    return pictures::save(from_pixels(pixels, w, h), to, true);
}

namespace {
fs::path places_file() { return base_dir("XDG_DATA_HOME", ".local/share") / "video-places.json"; }
nlohmann::json places() {
    std::ifstream in(places_file());
    auto j = in ? nlohmann::json::parse(in, nullptr, false) : nlohmann::json::array();
    return j.is_array() ? j : nlohmann::json::array();
}
}

void remember_place(const fs::path& video, double seconds) {
    auto all = places();
    const auto name = video.string();
    std::erase_if(all.get_ref<nlohmann::json::array_t&>(), [&](const auto& e) { return !e.is_object() || e.value("video", "") == name; });
    if(seconds > 0.0) {
        all.push_back({{"video", name}, {"at", seconds}});
    }
    if(all.size() > 200) {      // the oldest go
        all.erase(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(all.size() - 200));
    }
    const auto to = places_file();
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    auto temp = to;
    temp += ".part";
    if(std::ofstream out(temp); !(out << all.dump(1, ' ', false, nlohmann::json::error_handler_t::replace))) {
        return;
    }
    fs::rename(temp, to, ec);
}
double place_in(const fs::path& video) {
    for(const auto& e : places()) {
        if(e.is_object() && e.value("video", "") == video.string()) {
            return e.value("at", 0.0);
        }
    }
    return 0.0;
}

struct scene_reader::impl {
    fs::path video;
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<std::shared_ptr<scene>> wanted;
    bool quit = false;
};

scene_reader::scene_reader(fs::path video) : self(std::make_shared<impl>()) {
    self->video = std::move(video);
    std::thread([self = self] {
        ::setpriority(PRIO_PROCESS, static_cast<id_t>(::gettid()), 5);
        reader r{self->video};
        while(true) {
            std::shared_ptr<scene> s;
            {
                std::unique_lock l(self->mutex);
                self->wake.wait(l, [&] { return self->quit || !self->wanted.empty(); });
                if(self->quit) {
                    return;
                }
                s = std::move(self->wanted.back());
                self->wanted.pop_back();
            }
            if(s.use_count() == 1) {
                continue;
            }
            if(!r.grab(s->seconds, 320, s->pixels, s->w, s->h)) {
                s->pixels.clear();
            }
            s->done.store(true, std::memory_order_release);
        }
    }).detach();
}
scene_reader::~scene_reader() {
    {
        const std::lock_guard l(self->mutex);
        self->quit = true;
    }
    self->wake.notify_all();
}
std::shared_ptr<scene> scene_reader::request(double seconds) {
    auto s = std::make_shared<scene>();
    s->seconds = seconds;
    {
        const std::lock_guard l(self->mutex);
        self->wanted.push_back(s);
    }
    self->wake.notify_all();
    return s;
}

}

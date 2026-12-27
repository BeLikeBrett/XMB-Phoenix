/* XMB Phoenix — playing a film or a song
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
#include <clocale>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include <mpv/client.h>
#include <mpv/render.h>

module phoenix.playback;

import spdlog;

struct playback::impl {
    mpv_handle* mpv = nullptr;
    mpv_render_context* pictures = nullptr;
    std::vector<std::filesystem::path> files;
    std::size_t index = 0;
    std::deque<event> events;
    std::string error;

    double at = 0.0, length = 0.0;
    bool paused = false, begun = false;

    /* The place asked for, until the player is there. */
    std::optional<double> target;
    bool rough = false;
    /* The jump under way. */
    std::optional<double> going;
    bool going_rough = false, taken = false;
    static constexpr std::uint64_t jump_id = 1;

    std::thread drawer;
    std::mutex lock;        // guards everything below
    std::condition_variable wake;
    bool due = false, quit = false, fresh = false;
    std::array<int, 2> size{};
    std::vector<std::uint8_t> drawing, ready;

    static void check(int status) {
        if(status < 0) {
            throw std::runtime_error(mpv_error_string(status));
        }
    }
    void option(const char* name, const char* value) { check(mpv_set_option_string(mpv, name, value)); }
    void command(std::initializer_list<const char*> words, std::uint64_t id = 0) {
        std::vector<const char*> args(words);
        args.push_back(nullptr);
        if(const int status = mpv_command_async(mpv, id, args.data()); status < 0) {
            spdlog::warn("Player: {} failed: {}", args[0], mpv_error_string(status));
        }
    }
    std::string get(const char* property) const {
        char* value = mpv_get_property_string(mpv, property);
        std::string copy = value ? value : "";
        mpv_free(value);
        return copy;
    }

    void go() {
        if(going || !target) {
            return;
        }
        going = target;
        going_rough = rough;
        taken = false;
        command({"seek", std::to_string(*target).c_str(), rough ? "absolute+keyframes" : "absolute+exact"}, jump_id);
    }
    void arrived() {
        if(!going || !taken) {      // or it is the start of the file that has arrived
            return;
        }
        const auto was = std::exchange(going, std::nullopt);
        if(target && (*target != *was || (going_rough && !rough))) {
            go();
        } else if(!rough) {
            /* Now, not with the next notice: that would show the old place once more. */
            double now = 0.0;
            at = mpv_get_property(mpv, "time-pos", MPV_FORMAT_DOUBLE, &now) >= 0 ? now : *was;
            target.reset();
        }
    }
    void forget_jumps() {
        target.reset();
        going.reset();
        rough = false;
    }

    void on(const mpv_event& e) {
        switch(e.event_id) {
            case MPV_EVENT_FILE_LOADED: {
                forget_jumps();
                begun = true;
                const auto path = get("path");
                if(const auto it = std::ranges::find(files, std::filesystem::path{path}); it != files.end()) {
                    index = static_cast<std::size_t>(it - files.begin());
                }
                spdlog::info("Player: playing {}", path);
                events.push_back(event::loaded);
                break;
            }
            case MPV_EVENT_PLAYBACK_RESTART: arrived(); break;
            case MPV_EVENT_END_FILE: {
                const auto* end = static_cast<const mpv_event_end_file*>(e.data);
                forget_jumps();
                if(end->reason == MPV_END_FILE_REASON_ERROR) {
                    error = mpv_error_string(end->error);
                    spdlog::error("Player: {}", error);
                    events.push_back(event::failed);
                } else if(end->reason == MPV_END_FILE_REASON_EOF) {
                    events.push_back(event::ended);
                }
                break;
            }
            case MPV_EVENT_IDLE:
                if(begun || !error.empty()) {
                    events.push_back(event::finished);
                }
                break;
            case MPV_EVENT_SHUTDOWN: events.push_back(event::finished); break;
            case MPV_EVENT_COMMAND_REPLY:
                if(e.error < 0) {
                    spdlog::warn("Player: a command failed: {}", mpv_error_string(e.error));
                }
                if(e.reply_userdata == jump_id) {
                    taken = true;
                    if(e.error < 0) { forget_jumps(); }
                }
                break;
            case MPV_EVENT_PROPERTY_CHANGE: {
                const auto& p = *static_cast<const mpv_event_property*>(e.data);
                const std::string_view name = p.name;
                const bool known = p.format != MPV_FORMAT_NONE && p.data;
                if(name == "time-pos") { at = known ? *static_cast<double*>(p.data) : 0.0; }
                if(name == "duration") { length = known ? *static_cast<double*>(p.data) : 0.0; }
                if(name == "pause") { paused = known && *static_cast<int*>(p.data) != 0; }
                break;
            }
            default: break;
        }
    }

    /* The only thing this thread may call is the render API. */
    void draw() {
        while(true) {
            {
                std::unique_lock l(lock);
                wake.wait(l, [this] { return due || quit; });
                if(quit) {
                    return;
                }
                due = false;
            }
            if(!(mpv_render_context_update(pictures) & MPV_RENDER_UPDATE_FRAME)) {
                continue;
            }
            std::size_t stride = static_cast<std::size_t>(size[0])*4;
            std::array<mpv_render_param, 5> params{{
                {MPV_RENDER_PARAM_SW_SIZE, size.data()},
                {MPV_RENDER_PARAM_SW_FORMAT, const_cast<char*>("rgb0")},
                {MPV_RENDER_PARAM_SW_STRIDE, &stride},
                {MPV_RENDER_PARAM_SW_POINTER, drawing.data()},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            }};
            if(mpv_render_context_render(pictures, params.data()) < 0) {
                continue;
            }
            std::lock_guard l(lock);
            std::swap(drawing, ready);
            fresh = true;
        }
    }

    ~impl() {
        {
            std::lock_guard l(lock);
            quit = true;
        }
        wake.notify_all();
        if(drawer.joinable()) {
            drawer.join();
        }
        // In this order: mpv wants its renderer gone before the player.
        if(pictures) {
            mpv_render_context_free(pictures);
        }
        if(mpv) {
            mpv_terminate_destroy(mpv);
        }
    }
};

playback::playback(std::vector<std::filesystem::path> files, std::size_t first, bool music, int width, int height)
    : self(std::make_unique<impl>())
{
    self->files = std::move(files);
    self->index = first;
    self->size = {width, height};
    self->drawing.resize(static_cast<std::size_t>(width)*static_cast<std::size_t>(height)*4);
    self->ready.resize(self->drawing.size());

    std::setlocale(LC_NUMERIC, "C"); // mpv refuses to start under any other
    self->mpv = mpv_create();
    if(!self->mpv) {
        throw std::runtime_error("mpv could not start");
    }
    self->option("vo", "libmpv");
    self->option("hwdec", "auto-copy-safe");
    self->option("idle", "yes");
    self->option("audio-client-name", "XMB Phoenix");
    self->option("audio-display", music ? "embedded-first" : "no");
    // A frame dump or a muted run has nobody listening.
    const char* driver = std::getenv("SDL_AUDIODRIVER");
    if(std::getenv("DREAMRENDER_HEADLESS") || (driver && std::string_view{driver} == "dummy")) {
        self->option("ao", "null");
    }
    impl::check(mpv_initialize(self->mpv));

    int advanced = 0;
    std::array<mpv_render_param, 3> params{{
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_SW)},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    }};
    impl::check(mpv_render_context_create(&self->pictures, self->mpv, params.data()));
    mpv_render_context_set_update_callback(self->pictures, [](void* to) {
        auto* p = static_cast<impl*>(to);
        {
            std::lock_guard l(p->lock);
            p->due = true;
        }
        p->wake.notify_all();
    }, self.get());
    self->drawer = std::thread([p = self.get()] { p->draw(); });

    mpv_observe_property(self->mpv, 0, "time-pos", MPV_FORMAT_DOUBLE);
    mpv_observe_property(self->mpv, 0, "duration", MPV_FORMAT_DOUBLE);
    mpv_observe_property(self->mpv, 0, "pause", MPV_FORMAT_FLAG);

    for(const auto& file : self->files) {
        self->command({"loadfile", file.c_str(), "append"});
    }
    self->command({"playlist-play-index", std::to_string(first).c_str()});
}

playback::~playback() = default;

playback::event playback::next_event() {
    while(self->events.empty()) {
        const mpv_event* e = mpv_wait_event(self->mpv, 0);
        if(e->event_id == MPV_EVENT_NONE) {
            return event::none;
        }
        self->on(*e);
    }
    const auto first = self->events.front();
    self->events.pop_front();
    return first;
}

const std::string& playback::error() const { return self->error; }
double playback::position() const { return self->target.value_or(self->at); }
double playback::duration() const { return self->length; }
bool playback::paused() const { return self->paused; }
std::size_t playback::index() const { return self->index; }

void playback::pause(bool on) {
    self->paused = on;      // what was asked for, at once
    self->command({"set", "pause", on ? "yes" : "no"});
}

void playback::seek(double to, bool rough) {
    if(self->length <= 0.0) {
        return;
    }
    self->target = std::clamp(to, 0.0, std::max(0.0, self->length - 0.25));
    self->rough = rough;
    self->go();
}

bool playback::step(int by) {
    const int place = std::atoi(self->get("playlist-pos").c_str()) + by;
    const int count = std::atoi(self->get("playlist-count").c_str());
    if(place < 0 || (place >= count && self->get("loop-playlist") == "no")) {
        return false;
    }
    self->command({by < 0 ? "playlist-prev" : "playlist-next"});
    return true;
}

std::string playback::coming_up() const {
    const int place = std::atoi(self->get("playlist-pos").c_str()) + 1;
    return self->get(("playlist/" + std::to_string(place) + "/filename").c_str());
}

void playback::shuffle(bool on) { self->command({on ? "playlist-shuffle" : "playlist-unshuffle"}); }
void playback::volume(int percent) { set("volume", std::to_string(percent)); }
void playback::set(const char* property, const std::string& value) { self->command({"set", property, value.c_str()}); }
std::string playback::get(const char* property) const { return self->get(property); }

bool playback::take_picture(std::vector<std::uint8_t>& into) {
    std::lock_guard l(self->lock);
    if(!self->fresh) {
        return false;
    }
    self->fresh = false;
    into.resize(self->ready.size());
    std::swap(self->ready, into);
    return true;
}

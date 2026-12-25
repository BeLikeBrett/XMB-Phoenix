/* XMB Phoenix — the web browser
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
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <SDL2/SDL_clipboard.h>
#include <nlohmann/json.hpp>

#include "../../browser/shared.h"

module phoenix.app;
import :browser_view;

import dreamrender;
import glm;
import i18n;
import sdl2;
import spdlog;
import vma;
import vulkan_hpp;
import phoenix.config;
import phoenix.utils;
import :component;
import :main_menu;
import :message_overlay;
import :notification;
import :osk_overlay;

extern "C" char** environ;

using namespace mfk::i18n::literals;
namespace ipc = browser_ipc;
namespace fs = std::filesystem;

namespace app {

namespace {

constexpr float px = 1.0f/1080.0f;

fs::path program() {
    std::error_code ec;
    return fs::read_symlink("/proc/self/exe", ec).parent_path()/"xmb-phoenix-browser";
}

fs::path data_dir() {
    if(const char* d = std::getenv("XDG_DATA_HOME"); d && *d) {
        return fs::path{d}/"xmb-phoenix"/"browser";
    }
    const char* home = std::getenv("HOME");
    return fs::path{home ? home : "."}/".local/share/xmb-phoenix/browser";
}

/* The desktop's own idea of where downloads go. */
fs::path downloads_dir() {
    const char* h = std::getenv("HOME");
    const fs::path home = h ? h : ".";
    const char* c = std::getenv("XDG_CONFIG_HOME");
    std::ifstream in((c && *c ? fs::path{c} : home/".config")/"user-dirs.dirs");
    for(std::string line; std::getline(in, line);) {
        constexpr std::string_view key = "XDG_DOWNLOAD_DIR=\"";
        if(!line.starts_with(key) || !line.ends_with('"')) {
            continue;
        }
        const auto value = line.substr(key.size(), line.size() - key.size() - 1);
        if(value.starts_with("$HOME/")) {
            return home/value.substr(6);
        }
        if(value.starts_with('/')) {
            return value;
        }
    }
    return home/"Downloads";
}

std::string percent_encode(std::string_view text) {
    constexpr std::string_view digits = "0123456789ABCDEF";
    std::string out;
    for(const unsigned char c : text) {
        if(std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += digits[c >> 4];
            out += digits[c & 15];
        }
    }
    return out;
}

constexpr std::string_view default_home = "https://duckduckgo.com/";
constexpr std::string_view search_page = "https://duckduckgo.com/?q=";

float length_of(glm::vec2 v) { return std::hypot(v.x, v.y); }

float ease(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t*t*(3.0f - 2.0f*t);
}

/* The console's five steps, as the width the page thinks it has. Its own
 * Standard is one page pixel to one of the screen's, which on a 1080p set across
 * a room is why everybody zoomed; ours starts where its -2 ends. */
struct size_step { std::string_view name; int width; };
constexpr std::array size_steps{
    size_step{"+2", 1920}, size_step{"+1", 1600}, size_step{"Standard", 1280}, size_step{"-1", 1120}, size_step{"-2", 960},
};

}

bool browser_view::available() {
    std::error_code ec;
    return fs::exists(program(), ec);
}

std::string browser_view::to_url(std::string text) {
    while(!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) { text.pop_back(); }
    while(!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) { text.erase(0, 1); }
    if(text.empty() || text == "about:blank" || text.starts_with("http://") || text.starts_with("https://")) {
        return text;
    }
    const auto host = text.substr(0, text.find_first_of("/?#"));
    const auto name = host.substr(0, host.find(':'));
    const bool address = text.find(' ') == std::string::npos && (name == "localhost"
        || (name.find('.') != std::string::npos && !name.starts_with('.') && !name.ends_with('.')));
    if(address) {
        /* Something on the home network rarely has a certificate. */
        const bool local = name == "localhost" || name.ends_with(".local")
            || name.find_first_not_of("0123456789.") == std::string::npos;
        return (local ? "http://" : "https://") + text;
    }
    return std::string{search_page} + percent_encode(text);
}

/* ---- pictures ------------------------------------------------------------- */

void browser_view::picture::create(vk::Device device, vma::Allocator allocator, std::uint32_t w, std::uint32_t h, std::size_t frames) {
    width = w;
    height = h;
    const vk::Format format = vk::Format::eB8G8R8A8Srgb;
    std::tie(image, memory) = allocator.createImageUnique(vk::ImageCreateInfo({}, vk::ImageType::e2D, format,
        vk::Extent3D(w, h, 1), 1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eSampled | vk::ImageUsageFlagBits::eTransferDst),
        vma::AllocationCreateInfo({}, vma::MemoryUsage::eGpuOnly));
    const vk::ComponentMapping solid(vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity,
        vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eOne);
    view = device.createImageViewUnique(vk::ImageViewCreateInfo({}, image.get(), vk::ImageViewType::e2D, format, solid,
        vk::ImageSubresourceRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1)));
    staging.resize(frames);
    staging_memory.resize(frames);
    for(std::size_t i = 0; i < frames; i++) {
        std::tie(staging[i], staging_memory[i]) = allocator.createBufferUnique(
            vk::BufferCreateInfo({}, static_cast<vk::DeviceSize>(w)*h*4, vk::BufferUsageFlagBits::eTransferSrc),
            vma::AllocationCreateInfo({}, vma::MemoryUsage::eCpuToGpu));
    }
}

void browser_view::picture::upload(vma::Allocator allocator, vk::CommandBuffer cmd, std::size_t frame, const void* pixels) {
    allocator.copyMemoryToAllocation(pixels, staging_memory[frame].get(), 0, static_cast<vk::DeviceSize>(width)*height*4);
    const vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1);
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eFragmentShader, vk::PipelineStageFlagBits::eTransfer, {}, {}, {},
        vk::ImageMemoryBarrier({}, vk::AccessFlagBits::eTransferWrite, vk::ImageLayout::eUndefined,
            vk::ImageLayout::eTransferDstOptimal, vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, image.get(), range));
    cmd.copyBufferToImage(staging[frame].get(), image.get(), vk::ImageLayout::eTransferDstOptimal,
        vk::BufferImageCopy(0, 0, 0, vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1),
            vk::Offset3D(0, 0, 0), vk::Extent3D(width, height, 1)));
    cmd.pipelineBarrier(vk::PipelineStageFlagBits::eTransfer, vk::PipelineStageFlagBits::eFragmentShader, {}, {}, {},
        vk::ImageMemoryBarrier(vk::AccessFlagBits::eTransferWrite, vk::AccessFlagBits::eShaderRead,
            vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal,
            vk::QueueFamilyIgnored, vk::QueueFamilyIgnored, image.get(), range));
    filled = true;
}

dreamrender::texture* browser_view::icon(std::string_view name) {
    for(auto& i : icons) {
        if(i.name == name) {
            return i.texture.get();
        }
    }
    auto texture = std::make_unique<dreamrender::texture>(device, allocator);
    const auto path = config::CONFIG.asset_directory/"icons"/"browser"/(std::string{name} + ".png");
    std::error_code ec;
    if(fs::is_regular_file(path, ec)) {
        loader.loadTexture(texture.get(), path);
    }
    icons.push_back({name, std::move(texture)});
    return icons.back().texture.get();
}

/* ---- the other process ---------------------------------------------------- */

browser_view::browser_view(std::string url, dreamrender::resource_loader& loader)
    : device(loader.getDevice()), allocator(loader.getAllocator()), loader(loader), first_url(std::move(url))
{
    icons.reserve(64);      // pointers to what is in it are kept
    read_store();
    for(const auto name : {"pointer_hand", "pointer_finger", "pointer_pen", "www", "ssl", "topbar"}) {
        icon(name);
    }
}

browser_view::~browser_view() {
    stop();
    if(page.image) {
        device.waitIdle();
    }
}

void browser_view::start(app::shell* xmb) {
    shell_ref = xmb;
    const auto extent = xmb->get_window()->swapchainExtent;
    const auto frames = xmb->get_window()->swapchainImageCount;
    memory_size = ipc::total_bytes(extent.width, extent.height);

    /* Numbers well clear of the ones the browser expects them under. */
    const auto high = [](int fd) {
        const int up = ::fcntl(fd, F_DUPFD_CLOEXEC, 100);
        ::close(fd);
        return up;
    };
    const int shared = high(::memfd_create("xmb-phoenix-browser", MFD_CLOEXEC));
    int pair[2]{-1, -1};
    if(shared < 0 || ::ftruncate(shared, static_cast<off_t>(memory_size)) != 0
        || ::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, pair) != 0)
    {
        spdlog::error("Browser: cannot set up: {}", std::strerror(errno));
        failed = true;
        return;
    }
    memory = ::mmap(nullptr, memory_size, PROT_READ | PROT_WRITE, MAP_SHARED, shared, 0);
    if(memory == MAP_FAILED) {
        memory = nullptr;
        failed = true;
        return;
    }
    auto* head = static_cast<ipc::header*>(memory);
    head->width = extent.width;
    head->height = extent.height;
    head->middle.store(1);
    head->magic = ipc::magic;
    socket = high(pair[0]);
    const int theirs = high(pair[1]);
    ::fcntl(socket, F_SETFL, O_NONBLOCK);

    std::error_code ec;
    fs::create_directories(data_dir(), ec);
    fs::permissions(data_dir(), fs::perms::owner_all, ec);      // it holds sign-ins
    std::vector<std::string> env;
    for(char** e = environ; *e; e++) {
        env.emplace_back(*e);
    }
    env.push_back("PHOENIX_BROWSER_DATA=" + data_dir().string());
    env.push_back("PHOENIX_DOWNLOADS=" + downloads_dir().string());
    const char* driver = std::getenv("SDL_AUDIODRIVER");
    if(std::getenv("DREAMRENDER_HEADLESS") || (driver && std::string_view{driver} == "dummy")) {
        env.push_back("PHOENIX_BROWSER_MUTE=1");
    }
    std::vector<char*> envp;
    for(auto& e : env) {
        envp.push_back(e.data());
    }
    envp.push_back(nullptr);

    auto path = program().string();
    char* argv[]{path.data(), nullptr};
    posix_spawn_file_actions_t actions;
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawn_file_actions_adddup2(&actions, theirs, 3);
    ::posix_spawn_file_actions_adddup2(&actions, shared, 4);
    const int rc = ::posix_spawn(&pid, path.c_str(), &actions, nullptr, argv, envp.data());
    ::posix_spawn_file_actions_destroy(&actions);
    ::close(theirs);
    ::close(shared);
    if(rc != 0) {
        spdlog::error("Browser: cannot start {}: {}", path, std::strerror(rc));
        pid = 0;
        failed = true;
        return;
    }
    page.create(device, allocator, extent.width, extent.height, frames);
    for(auto& t : thumbs) {
        t.create(device, allocator, ipc::thumb_width, ipc::thumb_height, frames);
    }
    xmb->set_media_playing(true);       // the shell's own music makes way
}

void browser_view::stop() {
    if(socket >= 0) {
        send({{"c", "quit"}});
        ::close(socket);
        socket = -1;
    }
    if(pid > 0) {
        /* It goes as soon as the socket does. If it hangs, it is ours to end. */
        std::thread([pid = pid] {
            for(int i = 0; i < 100; i++) {
                if(::waitpid(pid, nullptr, WNOHANG) != 0) {
                    return;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
            ::kill(pid, SIGKILL);
            ::waitpid(pid, nullptr, 0);
        }).detach();
        pid = 0;
    }
    if(memory) {
        ::munmap(memory, memory_size);
        memory = nullptr;
    }
    if(shell_ref) {
        shell_ref->set_media_playing(false);
        shell_ref = nullptr;
    }
}

void browser_view::send(const json& message) {
    if(socket < 0) {
        return;
    }
    const auto text = message.dump(-1, ' ', false, json::error_handler_t::replace);
    ::send(socket, text.data(), text.size(), MSG_NOSIGNAL);
}

void browser_view::receive(app::shell* xmb) {
    static thread_local std::vector<char> buffer(1 << 20);
    while(socket >= 0) {
        const ssize_t n = ::recv(socket, buffer.data(), buffer.size(), 0);
        if(n < 0 && errno == EINTR) {
            continue;
        }
        if(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        }
        if(n <= 0) {
            if(!leaving) {
                failed = true;
            }
            leaving = true;
            return;
        }
        const auto m = json::parse(buffer.data(), buffer.data() + n, nullptr, false);
        if(m.is_object()) {
            on_message(m, xmb);
        }
    }
}

void browser_view::on_message(const json& m, app::shell* xmb) {
    const auto what = m.value("t", "");
    if(what == "ready") {
        send({{"c", "size"}, {"w", store.value("width", 1280)}});
        std::vector<std::string> open;
        if(first_url.empty() && store.value("restore", false)) {
            for(const auto& t : store.value("tabs", json::array())) {
                if(t.is_string() && open.size() < ipc::max_tabs) {
                    open.push_back(t);
                }
            }
        }
        if(open.empty()) {
            open.push_back(first_url.empty() ? store.value("home", std::string{default_home}) : first_url);
        }
        for(const auto& url : open) {
            send({{"c", "open"}, {"url", url}});
        }
    } else if(what == "state") {
        const auto was = current() ? current()->id : 0;
        const auto was_url = current() ? current()->url : std::string{};
        tabs.clear();
        for(const auto& t : m.value("tabs", json::array())) {
            tabs.push_back({t.value("id", 0), t.value("title", ""), t.value("url", ""), t.value("loading", false),
                t.value("back", false), t.value("forward", false), t.value("secure", false), t.value("zoom", 1.0)});
        }
        active = m.value("active", std::size_t{0});
        popup = m.value("popup", false);
        fullscreen = m.value("fullscreen", false);
        window_selected = std::min(window_selected, tabs.empty() ? 0 : tabs.size() - 1);
        if(current() && (current()->id != was || current()->url != was_url)) {
            status.clear();
            typing = false;
            show_bar(std::chrono::seconds(3));
        }
    } else if(what == "status") {
        status = m.value("text", "");
    } else if(what == "cursor") {
        cursor = m.value("kind", "");
    } else if(what == "visited") {
        remember(m.value("url", ""), m.value("title", ""));
    } else if(what == "step") {
        stepping = false;
        if(m.contains("x")) {
            jumping_to = glm::vec2{std::clamp(m.value("x", 0.5f), 0.0f, 1.0f), std::clamp(m.value("y", 0.5f), 0.0f, 1.0f)};
        } else {
            /* Nothing further that way on screen, so bring some more into view. */
            glide += glm::vec2{static_cast<float>(-m.value("dx", 0))*0.25f, static_cast<float>(-m.value("dy", 0))*0.30f};
        }
    } else if(what == "field") {
        const auto label = m.value("label", "");
        const bool enter = m.value("enter", false);
        const bool secret = m.value("secret", false);
        xmb->emplace_overlay<osk_overlay>(!label.empty() ? label : secret ? "Password"_() : "Enter"_(), m.value("value", ""),
            [this, enter](std::string text) { send({{"c", "fill"}, {"s", text}, {"enter", enter}}); });
    } else if(what == "dialog") {
        const auto kind = m.value("kind", "");
        const auto text = m.value("text", "");
        if(kind == "prompt") {
            xmb->emplace_overlay<osk_overlay>(text, m.value("value", ""),
                [this](std::string s) { send({{"c", "dialog"}, {"ok", true}, {"s", s}}); },
                [this] { send({{"c", "dialog"}, {"ok", false}}); });
        } else {
            const bool confirm = kind == "confirm";
            xmb->emplace_overlay<message_overlay>("JavaScript"_(), text,
                confirm ? std::vector<std::string>{"OK"_(), "Cancel"_()} : std::vector<std::string>{"OK"_()},
                [this](unsigned int choice) { send({{"c", "dialog"}, {"ok", choice == 0}}); },
                true, [this] { send({{"c", "dialog"}, {"ok", false}}); });
        }
    } else if(what == "error") {
        const auto text = m.value("text", "");
        const auto line = text == "crashed" ? "An error has occurred. The page has been closed."_()
            : m.value("certificate", false) ? "The security of the page cannot be confirmed. The page will not be opened."_()
            : "A connection error has occurred."_();
        xmb->emplace_overlay<message_overlay>("Internet Browser"_(),
            line + (text == "crashed" ? "" : "\n\n" + m.value("url", "") + "\n(" + text + ")"), std::vector<std::string>{"OK"_()});
    } else if(what == "download") {
        const auto name = fs::path{m.value("path", "")}.filename().string();
        if(m.value("done", false)) {
            notice("Download completed."_(), name);
        } else if(m.value("failed", false)) {
            notice("An error occurred during the download operation."_(), name);
        } else if(m.value("percent", 0) <= 0 && !name.empty()) {
            notice("Downloading..."_(), name);
        }
    } else if(what == "full") {
        notice("No more windows can be opened."_());
    } else if(what == "nofiles") {
        notice("Files cannot be uploaded yet."_());
    } else if(what == "closed") {
        leaving = true;
    }
}

void browser_view::notice(const std::string& line, const std::string& more) {
    if(shell_ref) {
        std::vector<std::string> lines{line};
        if(!more.empty()) {
            lines.push_back(more);
        }
        shell_ref->notify(notification_center::kind::info, std::move(lines));
    }
}

/* ---- what is kept --------------------------------------------------------- */

void browser_view::read_store() {
    std::ifstream in(data_dir()/"browser.json");
    store = json::parse(in, nullptr, false);
    if(!store.is_object()) {
        store = json::object();
    }
    for(const char* key : {"bookmarks", "history"}) {
        if(!store.contains(key) || !store[key].is_array()) {
            store[key] = json::array();
        }
    }
}

void browser_view::write_store() {
    std::error_code ec;
    fs::create_directories(data_dir(), ec);
    const auto path = data_dir()/"browser.json";
    const auto part = data_dir()/"browser.json.part";
    {
        std::ofstream out(part);
        out << store.dump(1, ' ', false, json::error_handler_t::replace);
        if(!out.flush()) {
            spdlog::warn("Browser: cannot save {}", part.string());
            return;
        }
    }
    fs::rename(part, path, ec);
}

void browser_view::remember(const std::string& url, const std::string& title) {
    if(url.empty()) {
        return;
    }
    auto& h = store["history"];
    for(auto it = h.begin(); it != h.end(); ++it) {
        if(it->value("url", "") == url) {
            h.erase(it);
            break;
        }
    }
    h.insert(h.begin(), json{{"url", url}, {"title", title.empty() ? url : title}, {"at", std::time(nullptr)}});
    while(h.size() > 300) {
        h.erase(h.size() - 1);
    }
}

/* ---- every frame ---------------------------------------------------------- */

void browser_view::show_bar(std::chrono::milliseconds how_long) {
    bar_until = std::max(bar_until, clock::now() + how_long);
}

void browser_view::load(const std::string& url) {
    if(url.empty()) {
        return;
    }
    if(tabs.empty()) {
        send({{"c", "open"}, {"url", url}});
    } else {
        send({{"c", "load"}, {"url", url}});
    }
}

void browser_view::scroll(float dx, float dy) {
    /* In page pixels; what is left of a pixel waits for the next frame. */
    const float w = static_cast<float>(store.value("width", 1280));
    scroll_rest += glm::vec2{dx*w, dy*w*9.0f/16.0f};
    const int x = static_cast<int>(scroll_rest.x), y = static_cast<int>(scroll_rest.y);
    if(x != 0 || y != 0) {
        scroll_rest -= glm::vec2{static_cast<float>(x), static_cast<float>(y)};
        send({{"c", "wheel"}, {"x", pointer.x}, {"y", pointer.y}, {"dx", x}, {"dy", y}});
    }
}

result browser_view::tick(app::shell* xmb) {
    if(!memory && !failed) {
        start(xmb);
    }
    receive(xmb);
    if(leaving || failed) {
        store["tabs"] = json::array();
        for(const auto& t : tabs) {
            store["tabs"].push_back(t.url);
        }
        write_store();
        if(failed) {
            xmb->emplace_overlay<message_overlay>("Internet Browser"_(),
                "An unexpected error has occurred. The browser was forced to close."_(), std::vector<std::string>{"OK"_()});
        }
        return result::close;
    }

    const auto now = clock::now();
    const float dt = std::min(std::chrono::duration<float>(now - last_tick).count(), 0.05f);
    last_tick = now;
    const bool on_page = menus.empty() && !windows;

    /* Slow near the middle for a small link, quick at the edge to cross the
     * screen in under a second. */
    const auto shaped = [](glm::vec2 v) {
        const float len = std::min(length_of(v), 1.0f);
        constexpr float dead = 0.14f;
        if(len <= dead) {
            return glm::vec2{0.0f};
        }
        const float t = (len - dead)/(1.0f - dead);
        return v/length_of(v)*t*t;
    };
    if(on_page) {
        if(const auto v = shaped(left_stick); v.x != 0.0f || v.y != 0.0f) {
            jumping_to.reset();
            pointer += glm::vec2{v.x*9.0f/16.0f, v.y}*1.35f*dt;
            pointer = glm::clamp(pointer, glm::vec2{0.0f}, glm::vec2{0.999f});
            pointer_moved = now;
        }
        if(const auto v = shaped(right_stick); v.x != 0.0f || v.y != 0.0f) {
            scroll(-v.x*1.2f*dt, -v.y*2.2f*dt);
        }
        if(jumping_to) {
            const auto rest = *jumping_to - pointer;
            pointer += rest*(1.0f - std::exp(-dt*28.0f));
            pointer_moved = now;
            if(length_of(rest) < 0.001f) {
                pointer = *jumping_to;
                jumping_to.reset();
            }
        }
        if(glide.x != 0.0f || glide.y != 0.0f) {
            auto part = glide*(1.0f - std::exp(-dt*14.0f));
            if(std::abs(glide.x) + std::abs(glide.y) < 0.002f) {
                part = glide;
            }
            glide -= part;
            scroll(part.x, part.y);
        }
        if(pointer != sent_pointer) {
            send({{"c", "move"}, {"x", pointer.x}, {"y", pointer.y}});
            sent_pointer = pointer;
        }
    }
    if(stepping && now - stepped > std::chrono::milliseconds(700)) {
        stepping = false;       // the page is too busy to answer
    }

    if(cross_since && !cross_sent && now - *cross_since > hold) {
        /* Held on a link: a new window. */
        if(!status.empty()) {
            send({{"c", "open"}, {"url", status}});
        }
        cross_since.reset();
    }
    if(circle_since && now - *circle_since > hold) {
        circle_since.reset();
        if(tabs.size() > 1) {
            send({{"c", "close"}});
        } else {
            ask_quit();
        }
    }

    const auto* t = current();
    const bool wanted = !fullscreen && (!menus.empty() || now < bar_until || (t && t->loading) || (on_page && pointer.y < 0.015f && t));
    bar = std::clamp(bar + (wanted ? dt : -dt)/0.22f, 0.0f, 1.0f);
    for(auto& m : menus) {
        m.at += (static_cast<float>(m.selected) - m.at)*(1.0f - std::exp(-dt*30.0f));
    }
    return result::success;
}

void browser_view::prerender(vk::CommandBuffer cmd, int frame, app::shell*) {
    if(!memory || frame < 0 || static_cast<std::size_t>(frame) >= page.staging.size()) {
        return;
    }
    auto* head = static_cast<ipc::header*>(memory);
    if(head->middle.load(std::memory_order_acquire) & ipc::fresh) {
        reading = head->middle.exchange(reading, std::memory_order_acq_rel) & 3;
        page.upload(allocator, cmd, static_cast<std::size_t>(frame), ipc::frame(memory, page.width, page.height, std::min(reading, 2u)));
    }
    for(unsigned i = 0; i < thumbs.size(); i++) {
        const auto serial = head->thumb_serial[i].load(std::memory_order_acquire);
        if(serial != thumb_seen[i]) {
            thumb_seen[i] = serial;
            thumbs[i].upload(allocator, cmd, static_cast<std::size_t>(frame), ipc::thumb(memory, page.width, page.height, i));
        }
    }
}

/* ---- the controls --------------------------------------------------------- */

void browser_view::click_at_pointer(bool down) {
    send({{"c", "move"}, {"x", pointer.x}, {"y", pointer.y}});
    send({{"c", "button"}, {"x", pointer.x}, {"y", pointer.y}, {"down", down}, {"pad", true}});
}

void browser_view::press(bool down) {
    if(down) {
        if(cross_since) {
            return;
        }
        if(jumping_to) {
            pointer = *jumping_to;
            jumping_to.reset();
        }
        cross_since = clock::now();
        /* On a link the press waits to see whether it is a hold. Anywhere else it
         * goes through at once, so that sliders and maps can be dragged. */
        cross_sent = cursor != "link" || status.empty();
        if(cross_sent) {
            click_at_pointer(true);
        }
    } else if(cross_since) {
        if(!cross_sent) {
            click_at_pointer(true);
        }
        click_at_pointer(false);
        cross_since.reset();
    }
}

void browser_view::step(action a) {
    const int dx = a == action::left ? -1 : a == action::right ? 1 : 0;
    const int dy = a == action::up ? -1 : a == action::down ? 1 : 0;
    if(popup) {
        const int vk = dx < 0 ? 37 : dx > 0 ? 39 : dy < 0 ? 38 : 40;
        send({{"c", "key"}, {"vk", vk}, {"down", true}});
        send({{"c", "key"}, {"vk", vk}, {"down", false}});
        return;
    }
    if(square) {
        glide += glm::vec2{static_cast<float>(-dx)*0.8f, static_cast<float>(-dy)*0.85f};
        return;
    }
    if(stepping) {
        return;
    }
    stepping = true;
    stepped = clock::now();
    const auto from = jumping_to.value_or(pointer);
    send({{"c", "step"}, {"x", from.x}, {"y", from.y}, {"dx", dx}, {"dy", dy}});
}

result browser_view::on_event(const event& e) {
    if(auto* d = e.get<events::joystick_axis>()) {
        (d->index == events::logical_joystick_index::left ? left_stick : right_stick) = {d->x, d->y};
        if((menus.empty() && !windows) || e.action == action::none) {
            return result::success;
        }
    }
    if(auto* d = e.get<events::mouse_move>()) {
        if(std::abs(d->xrel) + std::abs(d->yrel) > 0.0f && menus.empty() && !windows) {
            jumping_to.reset();
            pointer = {d->x, d->y};
            pointer_moved = clock::now();
        }
        return result::success;
    }
    if(auto* d = e.get<events::mouse_scroll>()) {
        glide += glm::vec2{d->sideways*0.12f, d->x*0.14f};
        return result::success;
    }
    const auto mouse = [this](events::logical_mouse_button button, bool down) {
        if(!menus.empty() || windows) {
            if(down) {
                button == events::logical_mouse_button::left ? on_menu_action(action::ok) : on_menu_action(action::cancel);
            }
            return;
        }
        if(button == events::logical_mouse_button::right) {
            if(down) {
                open_menu();
            }
        } else if(button == events::logical_mouse_button::x1 || button == events::logical_mouse_button::x2) {
            if(down) {
                send({{"c", button == events::logical_mouse_button::x1 ? "back" : "forward"}});
            }
        } else {
            typing = true;      // someone at a desk: their keyboard is the page's
            send({{"c", "button"}, {"x", pointer.x}, {"y", pointer.y}, {"down", down},
                {"b", button == events::logical_mouse_button::middle ? 1 : 0}});
        }
    };
    if(auto* d = e.get<events::mouse_button_down>()) {
        mouse(d->button, true);
        return result::success;
    }
    if(auto* d = e.get<events::mouse_button_up>()) {
        mouse(d->button, false);
        return result::success;
    }

    /* Cross, circle and square matter when they are let go as well. */
    using button = events::logical_controller_button;
    const auto* up = e.get<events::controller_button_up>();
    const auto* key_up = e.get<events::key_up>();
    const auto released = [&](button b, unsigned int scancode) {
        return (up && up->button == b) || (key_up && key_up->keycode == scancode);
    };
    if(auto* d = e.get<events::key_down>(); d && on_key(d->keycode, true)) {
        return result::success;
    }
    if(key_up && on_key(key_up->keycode, false)) {
        return result::success;
    }
    if(up || key_up) {
        if(released(button::x, 57)) {
            square = false;
        }
        if(released(button::a, 40)) {
            press(false);
        }
        if(released(button::b, 41) && circle_since) {
            circle_since.reset();
            ask_quit();
        }
        return result::success;
    }

    if(auto* d = e.get<events::controller_button_down>()) {
        typing = false;
        if(d->button == button::leftstick) {
            close_menu();
            show_windows(!windows);
            return result::success | result::confirm_sound;
        }
        if(d->button == button::rightstick && menus.empty() && !windows) {
            send({{"c", "zoom"}, {"x", pointer.x}, {"y", pointer.y}});
            return result::success;
        }
    }
    if(e.action == action::none) {
        return result::success;
    }
    if(!menus.empty()) {
        return on_menu_action(e.action);
    }
    return windows ? on_windows_action(e.action) : on_page_action(e.action);
}

result browser_view::on_page_action(action a) {
    const auto* t = current();
    const bool zoomed = t && t->zoom > 1.01;
    switch(a) {
        case action::left:
        case action::right:
        case action::up:
        case action::down:
            step(a);
            return result::success;
        case action::ok:
            press(true);
            return result::success;
        case action::cancel:
            if(popup) {
                send({{"c", "key"}, {"vk", 27}, {"down", true}});
                send({{"c", "key"}, {"vk", 27}, {"down", false}});
            } else if(fullscreen) {
                send({{"c", "unfull"}});
            } else if(zoomed) {
                send({{"c", "zoom"}, {"x", pointer.x}, {"y", pointer.y}});
            } else {
                circle_since = clock::now();
            }
            return result::success;
        case action::extra:
            square = true;
            return result::success;
        case action::options:
            open_menu();
            return result::success | result::ok_sound;
        case action::page_left:
            if(!t || !t->back) {
                return result::unsupported | result::error_rumble;
            }
            send({{"c", "back"}});
            return result::success;
        case action::page_right:
            if(!t || !t->forward) {
                return result::unsupported | result::error_rumble;
            }
            send({{"c", "forward"}});
            return result::success;
        case action::l2:
        case action::r2:
            if(zoomed) {
                send({{"c", "zoom"}, {"x", pointer.x}, {"y", pointer.y}, {"by", a == action::r2 ? 1.35 : 1.0/1.35}});
            } else if(tabs.size() > 1) {
                send({{"c", "tab"}, {"i", (active + (a == action::r2 ? 1 : tabs.size() - 1)) % tabs.size()}});
            }
            return result::success;
        case action::start_button:
            enter_address();
            return result::success;
        case action::select_button:
            open_bookmarks();
            return result::success | result::ok_sound;
        default:
            return result::success;
    }
}

/* A real keyboard: Sony's own shortcuts, and everything else to the page while
 * there is somebody at it. True if the key is dealt with. */
bool browser_view::on_key(unsigned int code, bool down) {
    if(code == 225 || code == 229) { shift = down; }
    if(code == 224 || code == 228) { ctrl = down; }
    if(code == 226 || code == 230) { alt = down; }
    if(!menus.empty() || windows) {
        return false;
    }
    if(down && ctrl) {
        switch(code) {
            case 15: enter_address(); return true;                                          // L
            case 21: send({{"c", "reload"}}); return true;                                  // R
            case 5: case 12: open_bookmarks(); return true;                                 // B, I
            case 23: enter_address(true); return true;                                      // T
            case 26: tabs.size() > 1 ? send({{"c", "close"}}) : ask_quit(); return true;    // W
            case 43:                                                                        // Tab
                if(tabs.size() > 1) {
                    send({{"c", "tab"}, {"i", (active + (shift ? tabs.size() - 1 : 1)) % tabs.size()}});
                }
                return true;
            default: break;
        }
    }
    if(down && alt && (code == 80 || code == 79)) {
        send({{"c", code == 80 ? "back" : "forward"}});
        return true;
    }
    if(down && code == 62) {
        send({{"c", "reload"}});
        return true;
    }
    if(!typing) {
        return false;
    }
    if(code == 41) {
        typing = false;         // Esc gives the keys back to the shell
        return true;
    }
    int vk = 0;
    const char ch = typed_char(code, shift);
    if(code >= 4 && code <= 39) {
        vk = typed_char(code, false);
        vk = vk >= 'a' ? vk - 32 : vk;
    } else if(code >= 45 && code <= 56 && code != 50) {
        constexpr std::array<int, 12> keys{189, 187, 219, 221, 220, 0, 186, 222, 192, 188, 190, 191};
        vk = keys[code - 45];
    } else {
        switch(code) {
            case 40: case 88: vk = 13; break;
            case 42: vk = 8; break;
            case 43: vk = 9; break;
            case 44: vk = 32; break;
            case 74: vk = 36; break;
            case 75: vk = 33; break;
            case 76: vk = 46; break;
            case 77: vk = 35; break;
            case 78: vk = 34; break;
            case 79: vk = 39; break;
            case 80: vk = 37; break;
            case 81: vk = 40; break;
            case 82: vk = 38; break;
            default: return code >= 224;
        }
    }
    const unsigned mod = (shift ? 2u : 0u) | (ctrl ? 4u : 0u) | (alt ? 8u : 0u);
    send({{"c", "key"}, {"vk", vk}, {"mod", mod}, {"down", down}});
    if(down && ch && !ctrl && !alt) {
        send({{"c", "text"}, {"s", std::string(1, ch)}});
    }
    return true;
}

/* ---- menus ---------------------------------------------------------------- */

void browser_view::open_list(std::string title, std::vector<item> items, std::size_t selected) {
    if(menus.empty()) {
        menu_since = clock::now();
        closing.clear();
    }
    selected = items.empty() ? 0 : std::min(selected, items.size() - 1);
    menus.push_back({std::move(title), std::move(items), selected, 0, static_cast<float>(selected)});
}

void browser_view::close_menu() {
    if(!menus.empty()) {
        closing = std::move(menus);
        menus.clear();
        menu_since = clock::now();
    }
}

result browser_view::on_menu_action(action a) {
    if(menus.empty()) {
        return result::success;
    }
    auto& m = menus.back();
    switch(a) {
        case action::up:
            if(m.selected == 0) {
                return result::unsupported | result::error_rumble;
            }
            m.selected--;
            return result::success | result::ok_sound;
        case action::down:
            if(m.selected + 1 >= m.items.size()) {
                return result::unsupported | result::error_rumble;
            }
            m.selected++;
            return result::success | result::ok_sound;
        case action::ok:
        case action::right: {
            if(m.items.empty() || !m.items[m.selected].enabled || (a == action::right && !m.items[m.selected].stays)) {
                return result::unsupported | result::error_rumble;
            }
            const auto chosen = m.items[m.selected];    // the list may go while it runs
            if(!chosen.stays) {
                close_menu();
            }
            if(chosen.run) {
                chosen.run();
            }
            return result::success | result::confirm_sound;
        }
        case action::cancel:
        case action::left:
            if(menus.size() > 1) {
                menus.pop_back();
            } else if(a == action::cancel) {
                close_menu();
            } else {
                return result::success;
            }
            return result::success | result::back_sound;
        case action::options:
            if(!m.items.empty() && m.items[m.selected].options) {
                const auto options = m.items[m.selected].options;
                options();
                return result::success | result::ok_sound;
            }
            close_menu();
            return result::success | result::back_sound;
        default:
            return result::success;
    }
}

/* Sony's menu, item for item and in its order (optionmenu_image_page in
 * webbrowser_plugin.rco). Browser Security was a paid filter that is gone. */
void browser_view::open_menu() {
    const auto* t = current();
    const bool loading = t && t->loading;
    const auto view = [this] {
        const auto* t = current();
        const bool zoomed = t && t->zoom > 1.01;
        open_list("View"_(), {
            {.label = zoomed ? "Clear Zoom"_() : "Zoom"_(), .run = [this] { send({{"c", "zoom"}, {"x", pointer.x}, {"y", pointer.y}}); }},
            {.label = "Character Size"_(), .run = [this] {
                const int now = store.value("chars", 0);
                std::vector<item> items;
                std::size_t at = 2;
                for(int level = 2; level >= -2; level--) {
                    if(level == now) {
                        at = items.size();
                    }
                    items.push_back({.label = level == 0 ? "Standard Size"_() : (level > 0 ? "+" : "") + std::to_string(level),
                        .run = [this, level] { store["chars"] = level; send({{"c", "chars"}, {"level", level*0.8}}); },
                        .chosen = level == now});
                }
                open_list("Character Size"_(), std::move(items), at);
            }, .stays = true},
        });
    };
    const auto tools = [this] {
        open_list("Tools"_(), {
            {.label = "Home Page"_(), .run = [this] {
                open_list("Home Page"_(), {
                    {.label = "Use Current"_(), .run = [this] { if(current()) { store["home"] = current()->url; write_store(); } }},
                    {.label = "Address Entry"_(), .run = [this] {
                        shell_ref->emplace_overlay<osk_overlay>("Home Page"_(), store.value("home", std::string{default_home}),
                            [this](std::string s) { if(const auto u = to_url(s); !u.empty()) { store["home"] = u; write_store(); } });
                    }},
                    {.label = "Use Blank Page"_(), .run = [this] { store["home"] = "about:blank"; write_store(); }},
                });
            }, .stays = true},
            {.label = "Resolution"_(), .run = [this] {
                const int now = store.value("width", 1280);
                std::vector<item> items;
                std::size_t at = 2;
                for(const auto& s : size_steps) {
                    if(s.width == now) {
                        at = items.size();
                    }
                    items.push_back({.label = std::string{s.name}, .run = [this, w = s.width] {
                        store["width"] = w;
                        send({{"c", "size"}, {"w", w}});
                        write_store();
                    }, .chosen = s.width == now});
                }
                open_list("Resolution"_(), std::move(items), at);
            }, .stays = true},
            {.label = "Restore Window at Browser Start"_(), .run = [this] {
                const bool on = store.value("restore", false);
                open_list("Restore Window at Browser Start"_(), {
                    {.label = "On"_(), .run = [this] { store["restore"] = true; write_store(); }, .chosen = on},
                    {.label = "Off"_(), .run = [this] { store["restore"] = false; write_store(); }, .chosen = !on},
                }, on ? 0 : 1);
            }, .stays = true},
            {.label = "Delete Cookies"_(), .run = [this] {
                shell_ref->emplace_overlay<message_overlay>("Delete Cookies"_(),
                    "All cookies will be deleted. Are you sure you want to continue?"_(), std::vector<std::string>{"Yes"_(), "No"_()},
                    [this](unsigned int c) { if(c == 0) { send({{"c", "clear"}, {"what", "cookies"}}); } });
            }},
            {.label = "Delete Cache"_(), .run = [this] {
                shell_ref->emplace_overlay<message_overlay>("Delete Cache"_(),
                    "Cache memory will be deleted. Are you sure you want to continue?"_(), std::vector<std::string>{"Yes"_(), "No"_()},
                    [this](unsigned int c) { if(c == 0) { send({{"c", "clear"}, {"what", "cache"}}); } });
            }},
        });
    };
    const auto file = [this] {
        const auto link = status;
        open_list("File"_(), {
            {.label = "Address Entry"_(), .run = [this] { enter_address(); }},
            {.label = "Open in New Window"_(), .run = [this, link] { send({{"c", "open"}, {"url", link}}); }, .enabled = !link.empty()},
            {.label = "Close Window"_(), .run = [this] { tabs.size() > 1 ? send({{"c", "close"}}) : ask_quit(); }},
            {.label = "Copy"_(), .run = [this] { send({{"c", "copy"}}); }},
            {.label = "Copy Address of This Page"_(), .run = [this] { if(current()) { SDL_SetClipboardText(current()->url.c_str()); } }},
            {.label = "Copy Address of This Link"_(), .run = [link] { SDL_SetClipboardText(link.c_str()); }, .enabled = !link.empty()},
            {.label = "Add to Bookmarks"_(), .run = [this] { add_bookmark(); }},
            {.label = "Open in Default Browser"_(), .run = [this] {
                if(current()) {
                    const auto url = current()->url;
                    std::string open = "xdg-open";
                    char* argv[]{open.data(), const_cast<char*>(url.c_str()), nullptr};
                    pid_t p{};
                    if(::posix_spawnp(&p, "xdg-open", nullptr, nullptr, argv, environ) == 0) {
                        std::thread([p] { ::waitpid(p, nullptr, 0); }).detach();
                    }
                }
            }},
        });
    };
    open_list({}, {
        {.label = "View"_(), .run = view, .icon = icon("view"), .stays = true},
        {.label = "Tools"_(), .run = tools, .icon = icon("tool"), .stays = true},
        {.label = "Window List"_(), .run = [this] { show_windows(true); }, .icon = icon("tab")},
        {.label = "Search"_(), .run = [this] { search(); }, .icon = icon("search")},
        {.label = "File"_(), .run = file, .icon = icon("file"), .stays = true},
        {.label = "Back"_(), .run = [this] { send({{"c", "back"}}); }, .icon = icon("back"), .enabled = t && t->back},
        {.label = "Forward"_(), .run = [this] { send({{"c", "forward"}}); }, .icon = icon("forward"), .enabled = t && t->forward},
        {.label = loading ? "Cancel"_() : "Refresh"_(), .run = [this, loading] { send({{"c", loading ? "stop" : "reload"}}); },
            .icon = icon(loading ? "stop" : "reload")},
        {.label = "Home"_(), .run = [this] { load(store.value("home", std::string{default_home})); }, .icon = icon("home")},
        {.label = "Bookmarks"_(), .run = [this] { open_bookmarks(); }, .icon = icon("bookmark"), .stays = true},
        {.label = "History"_(), .run = [this] { open_history(); }, .icon = icon("history"), .stays = true},
        {.label = "Exit"_(), .run = [this] { ask_quit(); }, .icon = icon("quit")},
    }, t && t->back ? 5 : 7);
}

void browser_view::open_windows_menu() {
    open_list({}, {
        {.label = "Open New Window"_(), .run = [this] {
            show_windows(false);
            send({{"c", "open"}, {"url", store.value("home", std::string{default_home})}});
        }, .icon = icon("newtab")},
        {.label = "Close Window"_(), .run = [this] {
            if(tabs.size() < 2) {
                ask_quit();
                return;
            }
            send({{"c", "tab"}, {"i", window_selected}});
            send({{"c", "close"}});
        }, .icon = icon("closetab")},
        {.label = "Close All Other Windows"_(), .run = [this] {
            send({{"c", "tab"}, {"i", window_selected}});
            send({{"c", "closeothers"}});
        }, .icon = icon("closeothertabs"), .enabled = tabs.size() > 1},
    });
}

void browser_view::add_bookmark() {
    if(!current() || current()->url.empty()) {
        return;
    }
    auto& marks = store["bookmarks"];
    for(const auto& b : marks) {
        if(b.value("url", "") == current()->url) {
            return;
        }
    }
    marks.push_back({{"url", current()->url}, {"title", current()->title.empty() ? current()->url : current()->title}});
    write_store();
    notice("Save completed."_(), current()->title);
}

void browser_view::open_bookmarks() {
    std::vector<item> items{{.label = "[Add to Bookmarks]"_(), .run = [this] { add_bookmark(); }}};
    const auto& marks = store["bookmarks"];
    for(std::size_t i = 0; i < marks.size(); i++) {
        const auto url = marks[i].value("url", "");
        items.push_back({.label = marks[i].value("title", url), .run = [this, url] { load(url); }, .detail = url,
            .options = [this, i, url] {
                const auto forget = [this](bool all, std::size_t i) {
                    auto& marks = store["bookmarks"];
                    if(all) {
                        marks = json::array();
                    } else if(i < marks.size()) {
                        marks.erase(i);
                    }
                    write_store();
                };
                open_list("Options"_(), {
                    {.label = "Open"_(), .run = [this, url] { load(url); }},
                    {.label = "Open in New Window"_(), .run = [this, url] { send({{"c", "open"}, {"url", url}}); }},
                    {.label = "Delete"_(), .run = [forget, i] { forget(false, i); }},
                    {.label = "Delete All"_(), .run = [this, forget] {
                        shell_ref->emplace_overlay<message_overlay>("Bookmarks"_(),
                            "All bookmarks will be deleted. Are you sure you want to continue?"_(),
                            std::vector<std::string>{"Yes"_(), "No"_()}, [forget](unsigned int c) { if(c == 0) { forget(true, 0); } });
                    }},
                });
            }});
    }
    open_list("Bookmarks"_(), std::move(items), marks.empty() ? 0 : 1);
}

void browser_view::open_history() {
    std::vector<item> items;
    for(const auto& h : store["history"]) {
        const auto url = h.value("url", "");
        items.push_back({.label = h.value("title", url), .run = [this, url] { load(url); }, .detail = url,
            .options = [this, url] {
                open_list("Options"_(), {
                    {.label = "Open"_(), .run = [this, url] { load(url); }},
                    {.label = "Open in New Window"_(), .run = [this, url] { send({{"c", "open"}, {"url", url}}); }},
                    {.label = "Delete"_(), .run = [this, url] {
                        auto& h = store["history"];
                        for(auto it = h.begin(); it != h.end(); ++it) {
                            if(it->value("url", "") == url) {
                                h.erase(it);
                                break;
                            }
                        }
                        write_store();
                    }},
                    {.label = "Delete All"_(), .run = [this] {
                        shell_ref->emplace_overlay<message_overlay>("History"_(),
                            "All history will be deleted. Are you sure you want to continue?"_(),
                            std::vector<std::string>{"Yes"_(), "No"_()},
                            [this](unsigned int c) { if(c == 0) { store["history"] = json::array(); write_store(); } });
                    }},
                });
            }});
    }
    if(items.empty()) {
        items.push_back({.label = "There is no history."_(), .enabled = false});
    }
    open_list("History"_(), std::move(items));
}

void browser_view::enter_address(bool new_window) {
    const auto* t = current();
    const std::string now = t && !new_window && t->url != "about:blank" ? t->url : std::string{};
    auto* keys = shell_ref->emplace_overlay<osk_overlay>("Address Entry"_(), now, [this, new_window](std::string text) {
        if(const auto url = to_url(std::move(text)); !url.empty()) {
            new_window ? send({{"c", "open"}, {"url", url}}) : load(url);
        }
    }, [] {}, 1024);
    keys->use_url_keys();
    keys->select_all();
}

void browser_view::search() {
    shell_ref->emplace_overlay<osk_overlay>("Internet Search"_(), std::string{}, [this](std::string words) {
        if(!words.empty()) {
            load(std::string{search_page} + percent_encode(words));
        }
    });
}

void browser_view::ask_quit() {
    shell_ref->emplace_overlay<message_overlay>("Confirm Browser Close"_(), "Do you want to close the browser?"_(),
        std::vector<std::string>{"Yes"_(), "No"_()}, [this](unsigned int choice) { leaving = leaving || choice == 0; });
}

/* ---- window mode ---------------------------------------------------------- */

void browser_view::show_windows(bool on) {
    if(windows == on) {
        return;
    }
    windows = on;
    windows_since = clock::now();
    window_selected = active;
    send({{"c", "overview"}, {"on", on}});
}

result browser_view::on_windows_action(action a) {
    const auto columns = tabs.size() <= 1 ? std::size_t{1} : tabs.size() <= 4 ? std::size_t{2} : std::size_t{3};
    const auto go = [&](std::size_t to) {
        window_selected = to;
        return result::success | result::ok_sound;
    };
    switch(a) {
        case action::left:
            return window_selected % columns ? go(window_selected - 1) : result::unsupported | result::error_rumble;
        case action::right:
            return window_selected % columns + 1 < columns && window_selected + 1 < tabs.size() ? go(window_selected + 1)
                : result::unsupported | result::error_rumble;
        case action::up:
            return window_selected >= columns ? go(window_selected - columns) : result::unsupported | result::error_rumble;
        case action::down:
            return window_selected/columns < (tabs.size() - 1)/columns ? go(std::min(window_selected + columns, tabs.size() - 1))
                : result::unsupported | result::error_rumble;
        case action::ok:
            send({{"c", "tab"}, {"i", window_selected}});
            active = window_selected;
            page.filled = false;        // until this window's own picture is here
            show_windows(false);
            return result::success | result::confirm_sound;
        case action::cancel:
            show_windows(false);
            return result::success | result::back_sound;
        case action::options:
            open_windows_menu();
            return result::success | result::ok_sound;
        default:
            return result::success;
    }
}

/* ---- drawing -------------------------------------------------------------- */

std::string browser_view::fit(dreamrender::gui_renderer& renderer, std::string text, float scale, float width) {
    std::ranges::replace(text, '\n', ' ');
    if(text.size() > 300) {
        text.resize(300);
    }
    if(renderer.measure_text(text, scale).x <= width) {
        return text;
    }
    while(!text.empty() && renderer.measure_text(text + "...", scale).x > width) {
        do {
            text.pop_back();
        } while(!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80);
        if(!text.empty() && (static_cast<unsigned char>(text.back()) & 0x80)) {
            text.pop_back();    // what was the start of the character just cut
        }
    }
    return text + "...";
}

void browser_view::render(dreamrender::gui_renderer& renderer, app::shell* xmb) {
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    renderer.draw_rect(glm::vec2{0.0f}, glm::vec2{1.0f}, glm::vec4{0.0f, 0.0f, 0.0f, 1.0f});

    const float since = std::chrono::duration<float>(clock::now() - windows_since).count()/0.28f;
    const float opened = windows ? ease(since) : 1.0f - ease(since);
    if(opened > 0.0f) {
        render_windows(renderer, xmb, opened);
    } else if(page.filled) {
        renderer.draw_image(page.view.get(), 0.0f, 0.0f, aspect, 1.0f);
    }
    if(!page.filled && opened <= 0.0f) {
        xmb->render_clock_glyph(renderer, 1.0f, true, {0.5f, 0.5f});
    }

    const float menu = std::chrono::duration<float>(clock::now() - menu_since).count()/0.20f;
    const float shown = menus.empty() ? (closing.empty() ? 0.0f : 1.0f - ease(menu)) : ease(menu);
    if(opened <= 0.0f && bar > 0.0f) {
        render_bar(renderer, xmb, ease(bar));
    }
    if(opened <= 0.0f && menus.empty() && !status.empty() && !fullscreen) {
        render_status(renderer);
    }
    if(shown > 0.0f) {
        render_menu(renderer, shown);
    }
    if(menus.empty() && opened <= 0.0f && page.filled) {
        render_pointer(renderer);
    }
}

void browser_view::render_bar(dreamrender::gui_renderer& renderer, app::shell* xmb, float shown) {
    const auto* t = current();
    if(!t) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const auto w = [aspect](float pixels) { return pixels*px/aspect; };
    const float height = 125.0f*px;         // tex_topbar's own
    const float y = -height*(1.0f - shown);
    /* The console's is clear glass over the blurred page, with its white type
     * relying on that. Over today's white pages it needs the dark. */
    renderer.draw_rect({0.0f, y}, {1.0f, height}, glm::vec4{0.018f, 0.021f, 0.028f, 0.975f});
    if(auto* glass = icon("topbar"); glass->loaded) {
        renderer.draw_image_uv(*glass, 0.0f, y, 1.0f, height, {0.0f, 0.0f, 1.0f, 1.0f});
    }
    if(auto* www = icon("www"); www->loaded) {
        renderer.draw_image(*www, w(72.0f), y + 36.0f*px, 58.0f*px, 58.0f*px);
    }
    const float x = w(152.0f);
    const float title = text_scale(30.0f*px), address = text_scale(21.0f*px);
    const float right = w(1920.0f - 210.0f);
    renderer.draw_text(fit(renderer, t->title.empty() ? t->url : t->title, title, right - x), x, y + 37.0f*px, title);
    renderer.draw_text(fit(renderer, t->url, address, right - x), x, y + 77.0f*px, address, glm::vec4{1.0f, 1.0f, 1.0f, 0.72f});
    if(auto* lock = icon("ssl"); t->secure && lock->loaded) {
        renderer.draw_image(*lock, w(1920.0f - 190.0f), y + 49.0f*px, 27.0f*px, 27.0f*px);
    }
    if(t->loading) {
        xmb->render_clock_glyph(renderer, 1.0f, true, {w(1920.0f - 108.0f), y + 62.0f*px});
    }
    if(tabs.size() > 1) {
        const auto count = std::to_string(active + 1) + "/" + std::to_string(tabs.size());
        renderer.draw_text(count, right - renderer.measure_text(count, address).x, y + 44.0f*px, address, glm::vec4{1.0f, 1.0f, 1.0f, 0.72f});
    }
}

void browser_view::render_status(dreamrender::gui_renderer& renderer) {
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float scale = text_scale(20.0f*px);
    const auto text = fit(renderer, status, scale, 0.6f);
    const float width = renderer.measure_text(text, scale).x + 44.0f*px/aspect;
    /* Out of the way when the pointer is down there. */
    const float y = pointer.y > 0.90f && pointer.x < width + 0.05f ? 0.90f : 1.0f - 42.0f*px;
    renderer.draw_rect({0.0f, y}, {width, 42.0f*px}, glm::vec4{0.018f, 0.021f, 0.028f, 0.97f});
    renderer.draw_text(text, 22.0f*px/aspect, y + 14.0f*px, scale, glm::vec4{1.0f, 1.0f, 1.0f, 0.92f});
}

void browser_view::render_menu(dreamrender::gui_renderer& renderer, float shown) {
    auto& stack = menus.empty() ? closing : menus;
    if(stack.empty()) {
        return;
    }
    auto& m = stack.back();
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const auto w = [aspect](float pixels) { return pixels*px/aspect; };

    /* The shell's own options band, a little to the right until it is all there. */
    const float x = option_panel_x + (1.0f - shown)*0.03f;
    renderer.push_color(glm::vec4{shown});
    renderer.draw_rect({x, 0.0f}, {1.0f - x + 0.03f, 1.0f}, glm::vec4{0.018f, 0.021f, 0.030f, 0.975f});
    renderer.draw_rect({x, 0.0f}, {option_panel_edge_w, 1.0f}, option_panel_edge_colour);

    const bool pictures = std::ranges::any_of(m.items, [](const item& i) { return i.icon != nullptr; });
    const bool details = std::ranges::any_of(m.items, [](const item& i) { return !i.detail.empty(); });
    const float pitch = (pictures ? 66.0f : details ? 84.0f : 54.0f)*px;
    float top = 150.0f*px;
    const float left = x + w(48.0f);
    if(!m.title.empty()) {
        renderer.draw_text(m.title, left, 92.0f*px, text_scale(24.0f*px), glm::vec4{1.0f, 1.0f, 1.0f, 0.62f});
        renderer.draw_rect({left, 138.0f*px}, {0.96f - left, 1.5f*px}, glm::vec4{1.0f, 1.0f, 1.0f, 0.22f});
        top = 190.0f*px;
    }
    const auto rows = std::max<std::size_t>(1, static_cast<std::size_t>((1.0f - 90.0f*px - top)/pitch));
    if(m.selected < m.first) {
        m.first = m.selected;
    } else if(m.selected >= m.first + rows) {
        m.first = m.selected - rows + 1;
    }
    const float label_x = pictures ? left + w(76.0f) : left + w(26.0f);
    for(std::size_t i = m.first; i < std::min(m.items.size(), m.first + rows); i++) {
        const auto& it = m.items[i];
        const float y = top + pitch*static_cast<float>(i - m.first);
        const float focus = ease(1.0f - std::abs(static_cast<float>(i) - m.at));
        const float alpha = (it.enabled ? 1.0f : 0.38f)*glm::mix(0.72f, 1.0f, focus);
        if(it.icon && it.icon->loaded) {
            const float size = glm::mix(46.0f, 56.0f, focus)*px;
            renderer.draw_image(*it.icon, left + w(26.0f) - size/2.0f/aspect, y - size/2.0f, size, size, glm::vec4{1.0f, 1.0f, 1.0f, alpha});
        }
        const float em = (details ? 24.0f : 27.0f)*px;
        const float scale = text_scale(em);
        const float ty = y - cap_height*em/2.0f - (it.detail.empty() ? 0.0f : 15.0f*px);
        const auto label = fit(renderer, it.label, scale, 0.965f - label_x);
        if(focus > 0.02f) {
            draw_glowing_text(renderer, label, label_x, ty, scale, focus*(it.enabled ? 1.0f : 0.4f));
        }
        renderer.draw_text(label, label_x, ty, scale, glm::vec4{1.0f, 1.0f, 1.0f, alpha});
        if(!it.detail.empty()) {
            const float small = text_scale(17.0f*px);
            renderer.draw_text(fit(renderer, it.detail, small, 0.965f - label_x), label_x, y + 12.0f*px, small,
                glm::vec4{1.0f, 1.0f, 1.0f, 0.55f*alpha});
        }
        if(it.chosen) {
            renderer.draw_rect({left, y - 5.0f*px}, {w(10.0f), 10.0f*px}, glm::vec4{1.0f, 1.0f, 1.0f, 0.9f*alpha});
        }
    }
    renderer.pop_color();
}

/* Every window at once. The one in front grows out of the screen and back. */
void browser_view::render_windows(dreamrender::gui_renderer& renderer, app::shell*, float shown) {
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const auto count = std::max<std::size_t>(tabs.size(), 1);
    const auto columns = count <= 1 ? std::size_t{1} : count <= 4 ? std::size_t{2} : std::size_t{3};
    const auto rows = (count + columns - 1)/columns;
    const float width = count <= 1 ? 0.56f : columns == 2 ? 0.36f : 0.27f;
    const float gap = 0.035f;
    const float row = width + 0.075f;       // as wide as high, in screen units, plus the title
    const float x0 = 0.5f - (static_cast<float>(columns)*width + static_cast<float>(columns - 1)*gap)/2.0f;
    const float y0 = 0.5f - static_cast<float>(rows)*row/2.0f + 0.01f;

    renderer.draw_rect(glm::vec2{0.0f}, glm::vec2{1.0f}, glm::vec4{0.045f, 0.055f, 0.08f, 1.0f});
    const auto draw = [&](std::size_t i) {
        const float x = x0 + static_cast<float>(i % columns)*(width + gap);
        const float y = y0 + static_cast<float>(i/columns)*row;
        const bool front = i == active;
        const float grow = front ? 1.0f - shown : 0.0f;
        const glm::vec2 at{glm::mix(x, 0.0f, grow), glm::mix(y, 0.0f, grow)};
        const float side = glm::mix(width, 1.0f, grow);
        const float alpha = front ? 1.0f : shown;
        const bool picked = i == window_selected;
        if(picked) {
            for(const auto& [edge, strength] : std::array<std::pair<float, float>, 3>{{{9.0f, 0.10f}, {6.0f, 0.18f}, {3.0f, 0.95f}}}) {
                const glm::vec2 e{edge*px/aspect, edge*px};
                renderer.draw_rect(at - e, glm::vec2{side, side} + 2.0f*e, glm::vec4{1.0f, 1.0f, 1.0f, strength*shown});
            }
        }
        const auto dim = glm::vec4{glm::vec3{picked ? 1.0f : glm::mix(1.0f, 0.62f, shown)}, alpha};
        if(front && page.filled && grow > 0.0f) {
            renderer.draw_image(page.view.get(), at.x, at.y, side*aspect, side, dim);
        } else if(i < thumbs.size() && thumbs[i].filled) {
            renderer.draw_image(thumbs[i].view.get(), at.x, at.y, side*aspect, side, dim);
        } else {
            renderer.draw_rect(at, {side, side}, glm::vec4{0.25f, 0.27f, 0.32f, alpha});
        }
        if(i < tabs.size()) {
            const float scale = text_scale(22.0f*px);
            const auto title = fit(renderer, tabs[i].title.empty() ? tabs[i].url : tabs[i].title, scale, width);
            renderer.draw_text(title, x, y + width + 18.0f*px, scale, glm::vec4{1.0f, 1.0f, 1.0f, shown*(picked ? 1.0f : 0.6f)});
        }
    };
    for(std::size_t i = 0; i < std::min(count, thumbs.size()); i++) {
        if(i != active) {
            draw(i);
        }
    }
    draw(std::min(active, count - 1));
}

void browser_view::render_pointer(dreamrender::gui_renderer& renderer) {
    /* It leaves a film alone once it has been still a while. */
    const float still = std::chrono::duration<float>(clock::now() - pointer_moved).count();
    const float alpha = fullscreen ? std::clamp(3.0f - still, 0.0f, 1.0f) : 1.0f;
    if(cursor == "none" || alpha <= 0.0f) {
        return;
    }
    /* Where each of the console's pointers points, in its own 53 x 54 pixels. */
    struct shape { std::string_view name; glm::vec2 tip; };
    const shape s = cursor == "link" ? shape{"pointer_finger", {13.0f, 3.0f}} : cursor == "text" ? shape{"pointer_pen", {4.0f, 47.0f}}
        : shape{"pointer_hand", {14.0f, 4.0f}};
    auto* t = icon(s.name);
    if(!t->loaded) {
        return;
    }
    const float aspect = static_cast<float>(renderer.aspect_ratio);
    const float size = 54.0f*px;
    renderer.draw_image(*t, pointer.x - s.tip.x*px/aspect, pointer.y - s.tip.y*px, size, size, glm::vec4{1.0f, 1.0f, 1.0f, alpha});
}

}

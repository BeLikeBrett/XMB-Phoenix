/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <poll.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wayland-client.h>
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

#define VK_USE_PLATFORM_WAYLAND_KHR
#include <vulkan/vulkan.h>
#include <vulkan/vulkan_hpp_macros.hpp>

#include <SDL2/SDL_events.h>
#include <SDL2/SDL_keyboard.h>
#include <unistd.h>

module dreamrender;

import :surface_provider;
import :wayland_surface_provider;

import spdlog;
import vulkan_hpp;

namespace dreamrender {

namespace {

/* wl_surface::preferred_buffer_scale, the event we use to size the buffer. */
constexpr std::uint32_t wl_surface_scale_version = 6;
/* wl_output::name, which is how an output is matched against --layer-output. */
constexpr std::uint32_t wl_output_name_version = 4;
/* zwlr_layer_surface_v1::keyboard_interactivity gained on_demand in 4. */
constexpr std::uint32_t layer_shell_max_version = 4;

std::uint32_t clamp_version(std::uint32_t offered, std::uint32_t wanted) {
    return std::min(offered, wanted);
}

/* Tells the main loop to shut down. The window pumps SDL's queue every frame
 * anyway, so pushing to it keeps the provider out of the shutdown path. */
void request_quit() {
    SDL_Event event{};
    event.type = SDL_QUIT;
    SDL_PushEvent(&event);
}

/* A key for the shell, by the same route a window's keys take. Only the keys the
 * XMB answers to are passed on, by their evdev code, which needs no keymap: none
 * of them moves with the layout. */
void push_key(std::uint32_t code, bool down) {
    SDL_Keycode sym = SDLK_UNKNOWN;
    switch(code) {
        case 1:   sym = SDLK_ESCAPE; break;
        case 14:  sym = SDLK_BACKSPACE; break;
        case 15:  sym = SDLK_TAB; break;
        case 28:
        case 96:  sym = SDLK_RETURN; break;
        case 57:  sym = SDLK_SPACE; break;
        case 103: sym = SDLK_UP; break;
        case 104: sym = SDLK_PAGEUP; break;
        case 105: sym = SDLK_LEFT; break;
        case 106: sym = SDLK_RIGHT; break;
        case 108: sym = SDLK_DOWN; break;
        case 109: sym = SDLK_PAGEDOWN; break;
        default: return;
    }
    SDL_Event event{};
    event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
    event.key.state = down ? SDL_PRESSED : SDL_RELEASED;
    event.key.keysym.sym = sym;
    event.key.keysym.scancode = SDL_GetScancodeFromKey(sym);
    SDL_PushEvent(&event);
}

/* Reuses the resize path the SDL window already has: the loop turns this into
 * swapchainDirty and recreates the swapchain with the new drawable size. */
void announce_size(std::uint32_t width, std::uint32_t height) {
    SDL_Event event{};
    event.type = SDL_WINDOWEVENT;
    event.window.event = SDL_WINDOWEVENT_SIZE_CHANGED;
    event.window.data1 = static_cast<std::int32_t>(width);
    event.window.data2 = static_cast<std::int32_t>(height);
    SDL_PushEvent(&event);
}

}

struct wayland_surface_provider::impl {
    struct output_info {
        wl_output* output = nullptr;
        std::uint32_t global_id = 0;
        std::uint32_t version = 1;
        std::string name;
        int refresh_mhz = 0;
    };

    /* wl_output::release only exists from version 3. */
    static void drop_output(const output_info& out) {
        if(out.version >= 3) {
            wl_output_release(out.output);
        } else {
            wl_output_destroy(out.output);
        }
    }

    layer_shell_config cfg;

    wl_display* display = nullptr;
    wl_registry* registry = nullptr;
    wl_compositor* compositor = nullptr;
    zwlr_layer_shell_v1* layer_shell = nullptr;
    wl_surface* surface = nullptr;
    zwlr_layer_surface_v1* layer_surface = nullptr;
    wl_seat* seat = nullptr;
    std::uint32_t seat_version = 1;
    wl_keyboard* keyboard = nullptr;
    bool mapped_before = false;
    /* Held keys, released by hand when the surface goes: the compositor sends a
     * leave, not a release, and a key left down would auto-repeat for ever. */
    std::vector<std::uint32_t> held_keys;
    std::vector<output_info> outputs;

    std::uint32_t compositor_version = 0;
    std::uint32_t layer_shell_version = 0;

    /* Logical size the compositor configured us to, and the buffer scale it
     * wants. The Vulkan surface is sized in buffer pixels, i.e. the product. */
    std::uint32_t logical_width = 0;
    std::uint32_t logical_height = 0;
    std::int32_t buffer_scale = 1;
    int refresh_rate = 0;

    bool configured = false;
    bool closed = false;
    bool quit_sent = false;

    std::uint32_t pixel_width() const {
        return std::max<std::uint32_t>(1, logical_width * static_cast<std::uint32_t>(buffer_scale));
    }
    std::uint32_t pixel_height() const {
        return std::max<std::uint32_t>(1, logical_height * static_cast<std::uint32_t>(buffer_scale));
    }

    output_info* find_output(const std::string& name) {
        for(auto& out : outputs) {
            if(out.name == name) {
                return &out;
            }
        }
        return nullptr;
    }

    void roundtrip() {
        if(display) {
            wl_display_roundtrip(display);
        }
    }
};

namespace {

using impl_t = wayland_surface_provider::impl;

void output_geometry(void*, wl_output*, int32_t, int32_t, int32_t, int32_t,
    int32_t, const char*, const char*, int32_t) {}

void output_mode(void* data, wl_output* output, uint32_t flags, int32_t,
    int32_t, int32_t refresh)
{
    if(!(flags & WL_OUTPUT_MODE_CURRENT)) {
        return;
    }
    auto* self = static_cast<impl_t*>(data);
    for(auto& out : self->outputs) {
        if(out.output == output) {
            out.refresh_mhz = refresh;
        }
    }
}

void output_done(void*, wl_output*) {}
void output_scale(void*, wl_output*, int32_t) {}

void output_name(void* data, wl_output* output, const char* name) {
    auto* self = static_cast<impl_t*>(data);
    for(auto& out : self->outputs) {
        if(out.output == output) {
            out.name = name ? name : "";
        }
    }
}

void output_description(void*, wl_output*, const char*) {}

constexpr wl_output_listener output_listener{
    .geometry = output_geometry,
    .mode = output_mode,
    .done = output_done,
    .scale = output_scale,
    .name = output_name,
    .description = output_description,
};

void surface_enter(void*, wl_surface*, wl_output*) {}
void surface_leave(void*, wl_surface*, wl_output*) {}

void surface_preferred_buffer_scale(void* data, wl_surface*, int32_t factor) {
    auto* self = static_cast<impl_t*>(data);
    if(factor < 1 || factor == self->buffer_scale) {
        return;
    }
    self->buffer_scale = factor;
    wl_surface_set_buffer_scale(self->surface, factor);
    spdlog::debug("Compositor prefers buffer scale {}", factor);
    if(self->configured) {
        announce_size(self->pixel_width(), self->pixel_height());
    }
}

void surface_preferred_buffer_transform(void*, wl_surface*, uint32_t) {}

constexpr wl_surface_listener surface_listener{
    .enter = surface_enter,
    .leave = surface_leave,
    .preferred_buffer_scale = surface_preferred_buffer_scale,
    .preferred_buffer_transform = surface_preferred_buffer_transform,
};

void layer_surface_configure(void* data, zwlr_layer_surface_v1* layer_surface,
    uint32_t serial, uint32_t width, uint32_t height)
{
    auto* self = static_cast<impl_t*>(data);
    zwlr_layer_surface_v1_ack_configure(layer_surface, serial);

    /* Zero means "you decide", which only happens if we failed to anchor to
     * opposite edges; keep whatever we had rather than committing a 0x0 size. */
    if(width == 0 || height == 0) {
        spdlog::warn("Layer surface configured to {}x{}; keeping {}x{}",
            width, height, self->logical_width, self->logical_height);
    } else if(width != self->logical_width || height != self->logical_height) {
        bool resize = self->configured;
        self->logical_width = width;
        self->logical_height = height;
        if(resize) {
            spdlog::debug("Layer surface resized to {}x{} logical", width, height);
            announce_size(self->pixel_width(), self->pixel_height());
        }
    }
    self->configured = true;
}

void layer_surface_closed(void* data, zwlr_layer_surface_v1*) {
    auto* self = static_cast<impl_t*>(data);
    spdlog::info("Compositor closed the layer surface");
    self->closed = true;
}

constexpr zwlr_layer_surface_v1_listener layer_surface_listener{
    .configure = layer_surface_configure,
    .closed = layer_surface_closed,
};

void keyboard_keymap(void*, wl_keyboard*, uint32_t, int32_t fd, uint32_t) {
    ::close(fd);
}
void keyboard_enter(void*, wl_keyboard*, uint32_t, wl_surface*, wl_array*) {}
void release_held_keys(impl_t* self) {
    for(auto code : self->held_keys) {
        push_key(code, false);
    }
    self->held_keys.clear();
}
void keyboard_leave(void* data, wl_keyboard*, uint32_t, wl_surface*) {
    release_held_keys(static_cast<impl_t*>(data));
}
void keyboard_key(void* data, wl_keyboard*, uint32_t, uint32_t, uint32_t key, uint32_t state) {
    auto* self = static_cast<impl_t*>(data);
    const bool down = state == WL_KEYBOARD_KEY_STATE_PRESSED;
    std::erase(self->held_keys, key);
    if(down) {
        self->held_keys.push_back(key);
    }
    push_key(key, down);
}
void keyboard_modifiers(void*, wl_keyboard*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}
void keyboard_repeat(void*, wl_keyboard*, int32_t, int32_t) {}

constexpr wl_keyboard_listener keyboard_listener{
    .keymap = keyboard_keymap,
    .enter = keyboard_enter,
    .leave = keyboard_leave,
    .key = keyboard_key,
    .modifiers = keyboard_modifiers,
    .repeat_info = keyboard_repeat,
};

void seat_capabilities(void* data, wl_seat* seat, uint32_t caps) {
    auto* self = static_cast<impl_t*>(data);
    const bool has = caps & WL_SEAT_CAPABILITY_KEYBOARD;
    if(has && !self->keyboard) {
        self->keyboard = wl_seat_get_keyboard(seat);
        wl_keyboard_add_listener(self->keyboard, &keyboard_listener, self);
    } else if(!has && self->keyboard) {
        release_held_keys(self);
        wl_keyboard_destroy(self->keyboard);
        self->keyboard = nullptr;
    }
}
void seat_name(void*, wl_seat*, const char*) {}

constexpr wl_seat_listener seat_listener{
    .capabilities = seat_capabilities,
    .name = seat_name,
};

void registry_global(void* data, wl_registry* registry, uint32_t name,
    const char* interface, uint32_t version)
{
    auto* self = static_cast<impl_t*>(data);
    std::string_view iface{interface};

    if(iface == wl_compositor_interface.name) {
        self->compositor_version = clamp_version(version, wl_surface_scale_version);
        self->compositor = static_cast<wl_compositor*>(wl_registry_bind(
            registry, name, &wl_compositor_interface, self->compositor_version));
    } else if(iface == zwlr_layer_shell_v1_interface.name) {
        self->layer_shell_version = clamp_version(version, layer_shell_max_version);
        self->layer_shell = static_cast<zwlr_layer_shell_v1*>(wl_registry_bind(
            registry, name, &zwlr_layer_shell_v1_interface, self->layer_shell_version));
    } else if(iface == wl_seat_interface.name && !self->seat
        && self->cfg.keyboard != layer_shell_keyboard::none) {
        self->seat_version = clamp_version(version, 5);
        self->seat = static_cast<wl_seat*>(wl_registry_bind(
            registry, name, &wl_seat_interface, self->seat_version));
        wl_seat_add_listener(self->seat, &seat_listener, self);
    } else if(iface == wl_output_interface.name) {
        std::uint32_t bound = clamp_version(version, wl_output_name_version);
        auto* output = static_cast<wl_output*>(wl_registry_bind(
            registry, name, &wl_output_interface, bound));
        self->outputs.push_back(impl_t::output_info{
            .output = output, .global_id = name, .version = bound});
        wl_output_add_listener(output, &output_listener, self);
    }
}

void registry_global_remove(void* data, wl_registry*, uint32_t name) {
    auto* self = static_cast<impl_t*>(data);
    std::erase_if(self->outputs, [&](const impl_t::output_info& out) {
        if(out.global_id != name) {
            return false;
        }
        impl_t::drop_output(out);
        return true;
    });
}

constexpr wl_registry_listener registry_listener{
    .global = registry_global,
    .global_remove = registry_global_remove,
};

std::uint32_t protocol_layer(layer_shell_layer layer) {
    switch(layer) {
        case layer_shell_layer::background: return ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND;
        case layer_shell_layer::bottom:     return ZWLR_LAYER_SHELL_V1_LAYER_BOTTOM;
        case layer_shell_layer::top:        return ZWLR_LAYER_SHELL_V1_LAYER_TOP;
        case layer_shell_layer::overlay:    return ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
    }
    return ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
}

std::uint32_t protocol_keyboard(layer_shell_keyboard keyboard) {
    switch(keyboard) {
        case layer_shell_keyboard::none:      return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
        case layer_shell_keyboard::exclusive: return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
        case layer_shell_keyboard::on_demand: return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND;
    }
    return ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
}

const char* layer_name(layer_shell_layer layer) {
    switch(layer) {
        case layer_shell_layer::background: return "background";
        case layer_shell_layer::bottom:     return "bottom";
        case layer_shell_layer::top:        return "top";
        case layer_shell_layer::overlay:    return "overlay";
    }
    return "overlay";
}

}

wayland_surface_provider::wayland_surface_provider(layer_shell_config config) :
    self(std::make_unique<impl>())
{
    self->cfg = std::move(config);
}

wayland_surface_provider::~wayland_surface_provider() {
    if(self->layer_surface) {
        zwlr_layer_surface_v1_destroy(self->layer_surface);
    }
    if(self->surface) {
        wl_surface_destroy(self->surface);
    }
    if(self->keyboard) {
        wl_keyboard_destroy(self->keyboard);
    }
    if(self->seat) {
        wl_seat_destroy(self->seat);
    }
    for(auto& out : self->outputs) {
        impl::drop_output(out);
    }
    if(self->layer_shell) {
        zwlr_layer_shell_v1_destroy(self->layer_shell);
    }
    if(self->compositor) {
        wl_compositor_destroy(self->compositor);
    }
    if(self->registry) {
        wl_registry_destroy(self->registry);
    }
    if(self->display) {
        wl_display_flush(self->display);
        wl_display_disconnect(self->display);
    }
}

bool wayland_surface_provider::available() {
    const char* display = std::getenv("WAYLAND_DISPLAY");
    if(display && *display) {
        return true;
    }
    const char* socket = std::getenv("WAYLAND_SOCKET");
    return socket && *socket;
}

surface_geometry wayland_surface_provider::create(const surface_config& config) {
    if(!config.vulkan) {
        throw std::runtime_error("The Wayland layer-shell backend cannot present software frames");
    }

    self->display = wl_display_connect(nullptr);
    if(!self->display) {
        throw std::runtime_error("wl_display_connect failed: no Wayland compositor");
    }

    self->registry = wl_display_get_registry(self->display);
    wl_registry_add_listener(self->registry, &registry_listener, self.get());
    /* First round trip delivers the globals, second the wl_output properties
     * they advertise (name, mode) which only arrive after we bind. */
    self->roundtrip();
    self->roundtrip();

    if(!self->compositor) {
        throw std::runtime_error("Compositor does not advertise wl_compositor");
    }
    if(!self->layer_shell) {
        throw std::runtime_error("Compositor does not implement zwlr_layer_shell_v1");
    }

    return map_surface();
}

void wayland_surface_provider::hide() {
    release_held_keys(self.get());
    if(self->layer_surface) {
        zwlr_layer_surface_v1_destroy(self->layer_surface);
        self->layer_surface = nullptr;
    }
    if(self->surface) {
        wl_surface_destroy(self->surface);
        self->surface = nullptr;
    }
    self->configured = false;
    self->closed = false;
    wl_display_flush(self->display);
}

surface_geometry wayland_surface_provider::show() {
    return self->surface ? drawable_size() : map_surface();
}

/* A fresh surface each time it is shown, so with no output named it opens on
 * whichever monitor is focused now rather than the one focused at startup. */
surface_geometry wayland_surface_provider::map_surface() {
    self->buffer_scale = 1;
    self->surface = wl_compositor_create_surface(self->compositor);
    if(!self->surface) {
        throw std::runtime_error("wl_compositor_create_surface failed");
    }
    if(self->compositor_version >= wl_surface_scale_version) {
        wl_surface_add_listener(self->surface, &surface_listener, self.get());
    }

    wl_output* output = nullptr;
    if(!self->cfg.output_name.empty()) {
        if(auto* found = self->find_output(self->cfg.output_name)) {
            output = found->output;
            self->refresh_rate = (found->refresh_mhz + 500) / 1000;
        } else {
            spdlog::warn("No output named \"{}\"; letting the compositor choose",
                self->cfg.output_name);
        }
    }
    if(!output && self->outputs.size() == 1) {
        /* Only one monitor, so the compositor's choice is knowable and its
         * refresh rate is worth reporting for frame pacing. */
        self->refresh_rate = (self->outputs.front().refresh_mhz + 500) / 1000;
    }

    self->layer_surface = zwlr_layer_shell_v1_get_layer_surface(
        self->layer_shell, self->surface, output,
        protocol_layer(self->cfg.layer), self->cfg.surface_namespace.c_str());
    if(!self->layer_surface) {
        throw std::runtime_error("zwlr_layer_shell_v1_get_layer_surface failed");
    }
    zwlr_layer_surface_v1_add_listener(self->layer_surface, &layer_surface_listener, self.get());

    /* Anchored to all four edges with a size of 0x0, the compositor configures
     * us to the full size of the output. */
    zwlr_layer_surface_v1_set_anchor(self->layer_surface,
        ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM |
        ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
    zwlr_layer_surface_v1_set_size(self->layer_surface, 0, 0);
    /* -1 means "ignore other surfaces' exclusive zones", i.e. cover the bar. */
    zwlr_layer_surface_v1_set_exclusive_zone(self->layer_surface,
        self->cfg.ignore_exclusive_zones ? -1 : 0);
    const bool input = self->cfg.first_takes_input || std::exchange(self->mapped_before, true);
    auto keyboard = input ? self->cfg.keyboard : layer_shell_keyboard::none;
    if(keyboard == layer_shell_keyboard::on_demand && self->layer_shell_version < 4) {
        /* Asking for it anyway is a protocol error, and falling back to
         * exclusive would take the keyboard off the whole desktop. */
        spdlog::warn("zwlr_layer_shell_v1 is version {}; on-demand keyboard needs 4, using none",
            self->layer_shell_version);
        keyboard = layer_shell_keyboard::none;
    }
    zwlr_layer_surface_v1_set_keyboard_interactivity(self->layer_surface,
        protocol_keyboard(keyboard));

    if(!self->cfg.accept_pointer_input || !input) {
        wl_region* region = wl_compositor_create_region(self->compositor);
        wl_surface_set_input_region(self->surface, region);
        wl_region_destroy(region);
    }

    wl_surface_commit(self->surface);

    /* The first configure has to arrive before anything attaches a buffer, so
     * block for it rather than letting Vulkan commit an unconfigured surface. */
    for(int attempt = 0; attempt < 20 && !self->configured && !self->closed; attempt++) {
        if(wl_display_roundtrip(self->display) < 0) {
            throw std::runtime_error("Wayland connection broke while waiting for a configure");
        }
    }
    if(!self->configured) {
        throw std::runtime_error("Layer surface was never configured");
    }

    spdlog::info("Created {}x{} layer surface (namespace \"{}\") on the {} layer of monitor \"{}\"",
        self->pixel_width(), self->pixel_height(), self->cfg.surface_namespace,
        layer_name(self->cfg.layer),
        !self->cfg.output_name.empty() ? self->cfg.output_name
            : (self->outputs.size() == 1 ? self->outputs.front().name : std::string{"(compositor's choice)"}));

    return surface_geometry{
        0, 0,
        self->pixel_width(),
        self->pixel_height(),
        self->refresh_rate,
    };
}

std::vector<const char*> wayland_surface_provider::instance_extensions() const {
    return {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME};
}

vk::SurfaceKHR wayland_surface_provider::create_surface(vk::Instance instance) const {
    /* Resolved by hand because vulkan.hpp is not necessarily compiled with
     * VK_USE_PLATFORM_WAYLAND_KHR, so vk::Instance may have no wrapper. */
    auto create = reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(
        VULKAN_HPP_DEFAULT_DISPATCHER.vkGetInstanceProcAddr(
            static_cast<VkInstance>(instance), "vkCreateWaylandSurfaceKHR"));
    if(!create) {
        throw std::runtime_error("vkCreateWaylandSurfaceKHR is missing; is VK_KHR_wayland_surface enabled?");
    }

    VkWaylandSurfaceCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
    info.display = self->display;
    info.surface = self->surface;

    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if(create(static_cast<VkInstance>(instance), &info, nullptr, &surface) != VK_SUCCESS) {
        throw std::runtime_error("vkCreateWaylandSurfaceKHR failed");
    }
    return vk::SurfaceKHR{surface};
}

surface_geometry wayland_surface_provider::drawable_size() const {
    return surface_geometry{0, 0, self->pixel_width(), self->pixel_height(), 0};
}

void wayland_surface_provider::pump() {
    if(!self->display) {
        return;
    }

    /* Non-blocking read: prepare_read has to win before touching the socket,
     * and anything already queued is dispatched first when it does not. A
     * failing dispatch leaves the queue non-empty, so bail rather than spin —
     * and then there is no prepared read to finish either. */
    bool prepared = true;
    while(wl_display_prepare_read(self->display) != 0) {
        if(wl_display_dispatch_pending(self->display) < 0) {
            prepared = false;
            break;
        }
    }
    wl_display_flush(self->display);

    if(prepared) {
        pollfd fd{wl_display_get_fd(self->display), POLLIN, 0};
        if(::poll(&fd, 1, 0) > 0 && (fd.revents & POLLIN)) {
            wl_display_read_events(self->display);
        } else {
            wl_display_cancel_read(self->display);
        }
        wl_display_dispatch_pending(self->display);
    }

    if(!self->quit_sent) {
        if(int error = wl_display_get_error(self->display); error != 0) {
            spdlog::error("Wayland connection error {}; shutting down", error);
            self->quit_sent = true;
            request_quit();
        } else if(self->closed) {
            self->quit_sent = true;
            request_quit();
        }
    }
}

}

/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/. */

module;

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>

#include <xcb/xcb.h>

#include <SDL2/SDL_hints.h>
#include <SDL2/SDL_syswm.h>
#include <SDL2/SDL_video.h>

module dreamrender;

import :gamescope_surface_provider;
import spdlog;

namespace dreamrender {

struct gamescope_surface_provider::impl {
    xcb_connection_t* x = xcb_connect(nullptr, nullptr);
    xcb_window_t window = 0;
    ~impl() { xcb_disconnect(x); }
};

gamescope_surface_provider::gamescope_surface_provider() : self(std::make_unique<impl>()) {}
gamescope_surface_provider::~gamescope_surface_provider() = default;

namespace {

/* The one with room for transparency. */
xcb_visualid_t see_through(xcb_connection_t* x) {
    const auto* screen = xcb_setup_roots_iterator(xcb_get_setup(x)).data;
    for(auto depth = xcb_screen_allowed_depths_iterator(screen); depth.rem; xcb_depth_next(&depth)) {
        if(depth.data->depth != 32) {
            continue;
        }
        for(auto visual = xcb_depth_visuals_iterator(depth.data); visual.rem; xcb_visualtype_next(&visual)) {
            if(visual.data->_class == XCB_VISUAL_CLASS_TRUE_COLOR) {
                return visual.data->visual_id;
            }
        }
    }
    return 0;
}

}

surface_geometry gamescope_surface_provider::create(const surface_config& config) {
    if(xcb_connection_has_error(self->x)) {
        throw std::runtime_error("no X display to put the overlay on");
    }
    const auto visual = std::to_string(see_through(self->x));
    /* SDL2's name for it, and SDL3's, which is what may be underneath. */
    SDL_SetHint("SDL_VIDEO_X11_WINDOW_VISUALID", visual.c_str());
    SDL_SetHint("SDL_VIDEO_X11_VISUALID", visual.c_str());

    auto whole = config;
    whole.fullscreen = fullscreen_mode::windowed;
    whole.width = whole.height = static_cast<unsigned int>(-1);
    const auto* screen = xcb_setup_roots_iterator(xcb_get_setup(self->x)).data;
    whole.x = whole.y = 0;
    whole.width = screen->width_in_pixels;
    whole.height = screen->height_in_pixels;
    const auto geometry = sdl_surface_provider::create(whole);

    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if(!SDL_GetWindowWMInfo(win.get(), &info) || info.subsystem != SDL_SYSWM_X11) {
        throw std::runtime_error("the overlay did not get an X window");
    }
    self->window = static_cast<xcb_window_t>(info.info.x11.window);
    appear(false);
    set("STEAM_OVERLAY", 1);
    return geometry;
}

void gamescope_surface_provider::set(const char* name, std::uint32_t value) {
    auto* atom = xcb_intern_atom_reply(self->x,
        xcb_intern_atom(self->x, 0, static_cast<std::uint16_t>(std::strlen(name)), name), nullptr);
    if(atom) {
        xcb_change_property(self->x, XCB_PROP_MODE_REPLACE, self->window, atom->atom, XCB_ATOM_CARDINAL, 32, 1, &value);
        xcb_flush(self->x);
        std::free(atom);
    }
}

void gamescope_surface_provider::appear(bool on) {
    set("_NET_WM_WINDOW_OPACITY", on ? 0xffffffffu : 0u);
    set("STEAM_INPUT_FOCUS", on ? 1u : 0u);
}

void gamescope_surface_provider::hide() {
    waiting = 0;
    first = false;
    appear(false);
}

surface_geometry gamescope_surface_provider::show() {
    waiting = 2;    // what the window holds until then is from last time
    return drawable_size();
}

void gamescope_surface_provider::presented() {
    if(waiting > 0 && !first && --waiting == 0) {
        appear(true);
    }
}

}

/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

export module dreamrender;

export import :debug;
export import :gui_renderer;
export import :input;
export import :model;
export import :phase;
export import :resource_loader;
export import :surface_provider;
export import :gamescope_surface_provider;
export import :texture;
export import :utils;
#ifdef DREAMRENDER_HAVE_WAYLAND
export import :wayland_surface_provider;
#endif
export import :window;

export import :components.font_renderer;
export import :components.image_renderer;
export import :components.simple_renderer;

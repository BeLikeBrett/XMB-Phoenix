/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#include <vulkan/vulkan_core.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

export module dreamrender:wayland_surface_provider;

import :surface_provider;
import vulkan_hpp;

export namespace dreamrender {

/* zwlr_layer_shell_v1::layer, in the same order as the protocol. */
enum class layer_shell_layer {
    background,
    bottom,
    top,
    overlay,
};

/* zwlr_layer_surface_v1::keyboard_interactivity.
 *
 * `exclusive` takes every key on the compositor away from everything else for
 * as long as the surface is up, so it is never the default: a surface that
 * asks for it and then ignores the keys locks the user out of their desktop. */
enum class layer_shell_keyboard {
    none,
    exclusive,
    on_demand,
};

struct layer_shell_config {
    layer_shell_layer layer = layer_shell_layer::overlay;
    layer_shell_keyboard keyboard = layer_shell_keyboard::none;
    /* The surface made while starting is only there to set the renderer up with,
     * and is taken away again (window_config::start_hidden): it gets no input. */
    bool first_takes_input = true;

    /* Shown by the compositor in window listings and rules. */
    std::string surface_namespace = "xmb-phoenix";

    /* Name of the wl_output to appear on ("DP-1"). Empty lets the compositor
     * pick, which on Niri means the focused monitor. */
    std::string output_name;

    /* Cover the whole output, ignoring panels and bars that reserve space.
     * False leaves the surface inside whatever area is left over. */
    bool ignore_exclusive_zones = true;

    /* False installs an empty input region, so pointer events fall through to
     * whatever is underneath. */
    bool accept_pointer_input = true;
};

/*
 * A surface_provider that draws into a wlr-layer-shell surface instead of an
 * SDL window, so the shell can render above every other window on the output.
 *
 * Input is not handled here (see surface_provider): a layer surface with
 * keyboard_interactivity `none` receives no keys at all, and the overlay's real
 * input path is evdev.
 */
class wayland_surface_provider final : public surface_provider {
    public:
        explicit wayland_surface_provider(layer_shell_config config = {});
        ~wayland_surface_provider() override;

        wayland_surface_provider(const wayland_surface_provider&) = delete;
        wayland_surface_provider& operator=(const wayland_surface_provider&) = delete;

        /* True when there is a Wayland compositor to connect to at all. Says
         * nothing about whether it implements wlr-layer-shell; that is only
         * known once create() has bound the registry. */
        static bool available();

        surface_geometry create(const surface_config& config) override;
        std::vector<const char*> instance_extensions() const override;
        vk::SurfaceKHR create_surface(vk::Instance instance) const override;
        surface_geometry drawable_size() const override;
        void pump() override;
        bool can_hide() const override { return true; }
        void hide() override;
        surface_geometry show() override;

        /* Opaque; defined in the implementation unit, where the Wayland
         * headers live. Public only so the protocol callbacks can name it. */
        struct impl;

    private:
        surface_geometry map_surface();
        std::unique_ptr<impl> self;
};

}

/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
module;

#ifdef SDL_WINDOW_FULLSCREEN
#undef SDL_WINDOW_FULLSCREEN
#endif
#ifdef SDL_WINDOW_FULLSCREEN_DESKTOP
#undef SDL_WINDOW_FULLSCREEN_DESKTOP
#endif
#ifdef SDL_WINDOW_SHOWN
#undef SDL_WINDOW_SHOWN
#endif
#ifdef SDL_WINDOW_VULKAN
#undef SDL_WINDOW_VULKAN
#endif
#include <SDL2/SDL_video.h>
#include <SDL2/SDL_vulkan.h>
#include <vulkan/vulkan_core.h>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

export module dreamrender:surface_provider;

import sdl2;
import spdlog;
import vulkan_hpp;

export namespace dreamrender {

/*
 * What a surface provider needs to know to create itself.
 *
 * Deliberately much smaller than window_config: a surface provider has no
 * business knowing about frame pacing, sample counts or physical device
 * selection. -1 means "let the platform decide".
 */
/*
 * How the surface covers the screen.
 *
 * `borderless` is what a plain `fullscreen = true` always meant here: SDL's
 * FULLSCREEN_DESKTOP, a borderless window at the desktop's own resolution. It
 * is kept as the default because it is what every caller already got.
 * `exclusive` is real mode-setting fullscreen (SDL_WINDOW_FULLSCREEN), which
 * can change the display mode and is the one that upsets compositors.
 */
enum class fullscreen_mode {
    windowed,
    borderless,
    exclusive,
};

struct surface_config {
    std::string title;
    unsigned int display_index = 0;
    unsigned int x = -1;
    unsigned int y = -1;
    unsigned int width = -1;
    unsigned int height = -1;
    fullscreen_mode fullscreen = fullscreen_mode::borderless;
    std::map<std::string, std::string> sdl_hints{};

    /* False for the software-present workaround, which wants a plain window
     * with no Vulkan surface attached. */
    bool vulkan = true;
};

/* What the platform actually gave us back. */
struct surface_geometry {
    int x = 0;
    int y = 0;
    std::uint32_t width = 1;
    std::uint32_t height = 1;
    int refresh_rate = 0;
};

/*
 * The seam between the renderer and the thing it draws into.
 *
 * dreamrender historically talked to SDL directly for its window, its Vulkan
 * instance extensions and its VkSurfaceKHR. XMB Phoenix needs to render into a
 * wlr-layer-shell surface instead, which SDL cannot create, so those five
 * touch points live behind this interface. `sdl_surface_provider` is the
 * default and behaves exactly as the old inline code did.
 *
 * Input is *not* part of this seam. SDL keeps pumping keyboard and controller
 * events; a layer-shell overlay takes its input from evdev instead (see
 * XMB Phoenix docs/research/PLAN.md §2), so there is nothing to abstract here yet.
 */
constexpr std::uint32_t sdl_fullscreen_flag(fullscreen_mode mode) {
    switch(mode) {
        case fullscreen_mode::borderless: return SDL_WINDOW_FULLSCREEN_DESKTOP;
        case fullscreen_mode::exclusive:  return SDL_WINDOW_FULLSCREEN;
        default:                          return 0;
    }
}

struct surface_provider {
    virtual ~surface_provider() = default;

    /* Change the fullscreen mode of a surface that already exists. Providers
     * that cannot (layer-shell, headless) leave this alone and return false, so
     * a caller can tell "done" from "restart to apply". */
    virtual bool set_fullscreen(fullscreen_mode) { return false; }

    /* Creates the platform surface. Called before Vulkan initialisation. */
    virtual surface_geometry create(const surface_config& config) = 0;

    /* vkGetInstanceProcAddr, or nullptr to fall back to the dynamic loader. */
    virtual PFN_vkGetInstanceProcAddr instance_proc_addr() const { return nullptr; }

    /* Instance extensions this surface needs — VK_KHR_surface plus whichever
     * platform extension goes with it. */
    virtual std::vector<const char*> instance_extensions() const = 0;

    /* Creates the VkSurfaceKHR. The caller owns and destroys it. */
    virtual vk::SurfaceKHR create_surface(vk::Instance instance) const = 0;

    /* Current drawable size, used only when the driver reports no fixed
     * extent of its own. */
    virtual surface_geometry drawable_size() const = 0;

    /* Per-frame platform event dispatch. SDL pumps its own queue elsewhere, so
     * the SDL provider does nothing here; a native Wayland provider dispatches
     * its display queue. */
    virtual void pump() {}

    /*
     * Taking the surface off the screen without ending the process, for an
     * overlay that is resident but usually out of sight. `hide` destroys the
     * platform surface, so the caller must have dropped the VkSurfaceKHR and its
     * swapchain first; `show` makes a new one and create_surface has to be
     * called again. A provider that cannot do this says so and is left alone.
     */
    /* Whether typing reaches this surface now. */
    virtual bool focused() const { return true; }
    virtual bool can_hide() const { return false; }
    virtual void hide() {}
    virtual surface_geometry show() { return drawable_size(); }
    /* A picture has been handed over. */
    virtual void presented() {}

    /* Blits a CPU-side frame when there is no swapchain. Returns false if the
     * provider cannot present that way. */
    virtual bool present_software(const std::vector<char>&, std::uint32_t, std::uint32_t) {
        return false;
    }
};

/*
 * The default provider: an ordinary SDL window, exactly as dreamrender always
 * created one.
 */
class sdl_surface_provider : public surface_provider {
    public:
        surface_geometry create(const surface_config& config) override {
            sdl::Rect rect;
            if(sdl::GetDisplayBounds(config.display_index, &rect) != 0) {
                spdlog::warn("Failed to get SDL display bounds for display {}: {}",
                    config.display_index, sdl::GetError());
                rect = sdl::Rect{
                    static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(config.display_index)),
                    static_cast<int>(SDL_WINDOWPOS_CENTERED_DISPLAY(config.display_index)),
                    config.width == static_cast<unsigned int>(-1) ? 1280 : static_cast<int>(config.width),
                    config.height == static_cast<unsigned int>(-1) ? 800 : static_cast<int>(config.height),
                };
            }

            if(config.x != static_cast<unsigned int>(-1)) rect.x = static_cast<int>(config.x);
            if(config.y != static_cast<unsigned int>(-1)) rect.y = static_cast<int>(config.y);
            if(config.width != static_cast<unsigned int>(-1)) rect.w = static_cast<int>(config.width);
            if(config.height != static_cast<unsigned int>(-1)) rect.h = static_cast<int>(config.height);

            for(const auto& [key, value] : config.sdl_hints) {
                sdl::SetHint(key.c_str(), value.c_str());
            }

            win = sdl::unique_window(
                sdl::CreateWindow(config.title.c_str(), rect.x, rect.y, rect.w, rect.h,
                    SDL_WINDOW_SHOWN
                    | sdl_fullscreen_flag(config.fullscreen)
                    | (config.vulkan ? SDL_WINDOW_VULKAN : 0))
            );
            if(!win) {
                throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + sdl::GetError());
            }

            const char* displayName = sdl::GetDisplayName(config.display_index);
            spdlog::info("Created window ({}x{} @ {}:{}) on monitor \"{}\"",
                rect.w, rect.h, rect.x, rect.y, displayName ? displayName : "unknown");

            sdl::DisplayMode mode;
            if(sdl::GetWindowDisplayMode(win.get(), &mode) != 0) {
                spdlog::warn("Failed to get SDL window display mode: {}", sdl::GetError());
                mode = sdl::DisplayMode{};
            }

            return surface_geometry{
                rect.x, rect.y,
                static_cast<std::uint32_t>(std::max(1, rect.w)),
                static_cast<std::uint32_t>(std::max(1, rect.h)),
                mode.refresh_rate,
            };
        }

        PFN_vkGetInstanceProcAddr instance_proc_addr() const override {
            return reinterpret_cast<PFN_vkGetInstanceProcAddr>(sdl::vk::GetVkGetInstanceProcAddr());
        }

        std::vector<const char*> instance_extensions() const override {
            std::vector<const char*> extensions;
            std::uint32_t count = 0;
            if(!sdl::vk::GetInstanceExtensions(win.get(), &count, nullptr)) {
                throw std::runtime_error(std::string("SDL_Vulkan_GetInstanceExtensions failed: ") + sdl::GetError());
            }
            extensions.resize(count);
            if(!sdl::vk::GetInstanceExtensions(win.get(), &count, extensions.data())) {
                throw std::runtime_error(std::string("SDL_Vulkan_GetInstanceExtensions failed: ") + sdl::GetError());
            }
            return extensions;
        }

        vk::SurfaceKHR create_surface(vk::Instance instance) const override {
            VkSurfaceKHR surface = VK_NULL_HANDLE;
            if(!sdl::vk::CreateSurface(win.get(), instance, &surface) || surface == VK_NULL_HANDLE) {
                throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface failed: ") + sdl::GetError());
            }
            return surface;
        }

        bool focused() const override {
            return !win || (SDL_GetWindowFlags(win.get()) & SDL_WINDOW_INPUT_FOCUS) != 0;
        }
        surface_geometry drawable_size() const override {
            int width = 0;
            int height = 0;
            SDL_Vulkan_GetDrawableSize(win.get(), &width, &height);
            if(width <= 0 || height <= 0) {
                SDL_GetWindowSize(win.get(), &width, &height);
            }
            return surface_geometry{
                0, 0,
                static_cast<std::uint32_t>(std::max(1, width)),
                static_cast<std::uint32_t>(std::max(1, height)),
                0,
            };
        }

        bool present_software(const std::vector<char>& pixels,
            std::uint32_t width, std::uint32_t height) override
        {
            if(!win) {
                return false;
            }
            sdl::unique_surface source{sdl::CreateRGBSurfaceWithFormatFrom(
                const_cast<char*>(pixels.data()),
                static_cast<int>(width), static_cast<int>(height), 32,
                static_cast<int>(width) * 4,
                sdl::PixelFormatEnumVales::ARGB8888)};
            if(!source) {
                return false;
            }
            auto* target = sdl::GetWindowSurface(win.get());
            if(!target) {
                return false;
            }
            sdl::BlitSurface(source.get(), nullptr, target, nullptr);
            sdl::UpdateWindowSurface(win.get());
            return true;
        }

    private:
        bool set_fullscreen(fullscreen_mode mode) override {
            if(!win) {
                return false;
            }
            if(sdl::SetWindowFullscreen(win.get(), sdl_fullscreen_flag(mode)) != 0) {
                spdlog::warn("SDL_SetWindowFullscreen failed: {}", sdl::GetError());
                return false;
            }
            return true;
        }

    protected:
        sdl::unique_window win;
};

}

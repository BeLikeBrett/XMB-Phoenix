# Aurore

The renderer under XMB Phoenix: a window or a Wayland overlay, Vulkan, text,
images, simple shapes, controllers and background loading. C++23 modules.

It is developed inside this repository and only for this shell. It began as
[dreamrender](https://github.com/JnCrMx/dreamrender) by JCM, then became
[AuroreEngine](https://github.com/phenom64/AuroreEngine) by phenom64, which is
what this copy started from. In the code the module is still called
`dreamrender`.

Added here:

- `surface_provider`: the window is no longer tied to SDL, so the shell can be a
  `wlr-layer-shell` overlay on top of a game
- glass icons, text glow, clamped clipping
- sharper shrinking of large images, and photos turned the right way up
- scripted input and frame dumps for tests without a screen

| | |
| --- | --- |
| `src/window.cppm` | Window, Vulkan device, swapchain, main loop, controllers |
| `src/phase.cppm` | One screen of an application |
| `src/gui_renderer.cppm` | What the shell draws with: text, images, shapes |
| `src/resource_loader.cppm` | Loads images and fonts on other threads |
| `src/wayland_surface_provider.cppm` | The overlay surface |

Mozilla Public License 2.0, see `LICENSE`.

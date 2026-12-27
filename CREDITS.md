# Credits

XMB Phoenix stands on other people's work. Where a file came from someone else,
its header says so and stays.

## Where it came from

| Project | By | What is here |
| --- | --- | --- |
| [XMBShell](https://github.com/JnCrMx/xmbshell) | JCM (JnCrMx) | The original shell: menus, overlays, the structure everything grew on |
| [OpenXMB](https://github.com/phenom64/OpenXMB) | phenom64, Kavish Krishnakumar, Syndromatic Ltd | The version XMB Phoenix started from in August 2026. It is still going strong and also runs on Windows and macOS: go and look at it |
| [dreamrender](https://github.com/JnCrMx/dreamrender) | JCM (JnCrMx) | The renderer, now in `engine/` |
| [AuroreEngine](https://github.com/phenom64/AuroreEngine) | phenom64, Syndromatic Ltd | The fork of dreamrender that `engine/` is based on |

Their full history is kept in this repository's git log.

## Code and maths taken from

| Project | Licence | Used for |
| --- | --- | --- |
| [OpenXMB 0.4.2](https://github.com/phenom64/OpenXMB) by Kavish Krishnakumar, Syndromatic Ltd | GPL-3.0 | The background: `src/render/wave`, `shaders/console_*` and the passes in `console_wave_renderer.cppm`. A remarkable piece of work on the console's own maths. What we changed is in `docs/WAVE.md` |
| [OpenXMB](https://github.com/phenom64/OpenXMB) | GPL-3.0 | The idea of running the settings through the desktop's own tools (`src/system.cpp`, written anew) |
| [PlayStation-3-XMB](https://github.com/linkev/PlayStation-3-XMB) by Mart | MIT | The monthly colours |
| [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols) | MIT-style | The layer-shell protocol file |

## Libraries

Vulkan-Hpp, Vulkan Memory Allocator and its C++ bindings, SDL2, FreeType,
HarfBuzz, GLM, FFmpeg, mpv, libcurl, the Chromium Embedded Framework, spdlog, fmt,
nlohmann/json, argparse, i18n-cpp and gettext. The optional Discord part is a
plugin for [Vencord](https://github.com/Vendicated/Vencord).

The fallback font is [Play](https://fonts.google.com/specimen/Play) by Jonas
Hecksher, under the Open Font License (`assets/fonts/OFL.txt`).

## Services

The Internet Connection Test measures against the public servers of
[LibreSpeed](https://librespeed.org), or Cloudflare's speed test when none of those answers, and asks
Cloudflare's and Google's STUN servers for the NAT type. Only when you start it.

## Sony

The icons, sounds and font in `assets/ps3` are from the PlayStation 3's system
software and belong to Sony Interactive Entertainment. They are not covered by
this project's licence. XMB Phoenix is a fan project made for the love of an old
console's menu. It is not affiliated with, endorsed by or supported by Sony.
"PlayStation", "PS3" and "XMB" are trademarks of Sony Interactive Entertainment.

If you hold rights to something here and want it gone, open an issue and it will
be removed.

## Licences

The shell is under the GNU General Public License, version 3 (`LICENSE`). The
engine is under the Mozilla Public License 2.0 (`engine/LICENSE`).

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
| [PlayStation-3-XMB](https://github.com/linkev/PlayStation-3-XMB) by Mart | MIT | The spline wave and the monthly colours |
| [XMB shader on Shadertoy](https://www.shadertoy.com/view/7slcWj), by way of [Doprez's version](https://gist.github.com/Doprez/a216881a4db49e2e327258b531e706d2) | see links | The ribbon's falloff |
| [RetroArch](https://github.com/libretro/RetroArch) | GPL-3.0 | `shaders/wave.vert` and `shaders/wave.frag`, from its ribbon pipeline |
| [wlr-protocols](https://gitlab.freedesktop.org/wlroots/wlr-protocols) | MIT-style | The layer-shell protocol file |

## Libraries

Vulkan-Hpp, Vulkan Memory Allocator and its C++ bindings, SDL2, FreeType,
HarfBuzz, GLM, FFmpeg, mpv, the Chromium Embedded Framework, spdlog, fmt,
nlohmann/json, argparse, i18n-cpp and gettext. The optional Discord helper uses
discord.py-self.

The fallback font is [Play](https://fonts.google.com/specimen/Play) by Jonas
Hecksher, under the Open Font License (`assets/fonts/OFL.txt`).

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

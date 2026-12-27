<div align="center">

# XMB Phoenix

**The PS3's menu, reborn as a console shell for Linux.**

Games, music, films, photos, friends and the web, all from the sofa with a controller.

![The Game column](docs/images/game.jpg)

</div>

## The idea

The XMB was the best menu a console ever had: quick, quiet and beautiful. This
brings it back as something you can live in. Think of what SteamOS did for the PC
under your TV, but with the PS3's look and feel: land in the XMB, start a game
through black, press the PS button and have the menu come up over it.

It isn't a skin. Positions, colours, sounds and movement are measured from the
console itself, and the notes behind the numbers are in [`docs`](docs).

**It's opinionated.** Most XMB projects borrow the look. This one starts from the
real PS3 and stays closer to it than most, then changes things on purpose where a
PC in 2026 deserves better: your whole game library in one column, big artwork,
friends from Discord, a modern browser. If something differs from the console, it
should be because it only makes sense.

> **Early days.** So far it has run on one PC. The menu over a game is tested in a
> sandbox but not yet proven with a real game. The [roadmap](docs/ROADMAP.md) says
> what works and what comes next.

## What it does

<table>
<tr>
<td width="50%"><img src="docs/images/elden-ring.jpg" alt="A game with its backdrop"><br>
<b>Every game in one column.</b> Steam, Lutris and Heroic, each with its own artwork and backdrop. Sort them, or group them into albums.</td>
<td width="50%"><img src="docs/images/friends.jpg" alt="The Friends column"><br>
<b>Friends.</b> Who is online and what they are playing, with profiles, messages and pop-ups. Can be connected to Discord (<a href="#discord">read this first</a>).</td>
</tr>
<tr>
<td><img src="docs/images/settings.jpg" alt="Settings"><br>
<b>Moves like the real one.</b> Slides and fades follow curves measured frame by frame from a PS3.</td>
<td><img src="docs/images/keyboard.jpg" alt="The on-screen keyboard"><br>
<b>The keyboard you remember.</b> Word prediction, accents, copy and paste. A real keyboard works too.</td>
</tr>
<tr>
<td><img src="docs/images/browser.jpg" alt="The web browser"><br>
<b>A browser that actually works.</b> Chromium underneath, the console's bar, menu and pointer on top.</td>
<td><img src="docs/images/profile.jpg" alt="A friend's profile"><br>
<b>The small things.</b> Profile cards, the message paper, the start-up sound, controller rumble.</td>
</tr>
<tr>
<td><img src="docs/images/wifi.jpg" alt="Choosing a Wi-Fi network"><br>
<b>Settings that do something.</b> Wi-Fi, Bluetooth, sound and the clock, on the console's own pages but without the waiting.</td>
<td><img src="docs/images/connection-test.jpg" alt="The Internet Connection Test"><br>
<b>The connection test, for real.</b> Download, upload, ping and NAT type, counting live while it measures.</td>
</tr>
</table>

![The background](docs/images/wave.jpg)

**The real wave, not a video of it.** The ribbon is the console's own simulated
cloth, the sky has a palette for every month and follows the clock from dawn to
midnight. Checked against the PS3's own system software recorded over a whole day, the sky is
within 1% on average. Pick **Original** with the sparkles or **Classic** without.
[How it works](docs/WAVE.md).

Also in there: discs, so that choosing a game puts it in the drive first; a photo viewer
with slideshow and wallpaper; a player for videos and music with a line you can take hold of; and an overlay that takes the controller while it is open and hands it
back to the game when you close it.

## Install

You need Linux, a graphics card with Vulkan, and clang 22 with CMake and Ninja to
build it. On Arch and CachyOS:

```sh
sudo pacman -S --needed git cmake ninja clang22 pkgconf glslang vulkan-headers \
  vulkan-icd-loader wayland sdl2-compat sdl2_image sdl2_mixer freetype2 harfbuzz glm \
  fmt ffmpeg curl mpv gettext libxcb gamescope

git clone https://github.com/BeLikeBrett/XMB-Phoenix.git
cd XMB-Phoenix
cmake --preset default && cmake --build --preset default
scripts/install-desktop-entry.sh
```

Then start **XMB Phoenix** from your app menu, or run `xmb-phoenix --fullscreen`.

The first build downloads a few libraries, including Chromium's (large). Add
`-DENABLE_BROWSER=OFF` to the first `cmake` to leave the browser out.

### One screen

As on a console, everything opens inside the shell: games, the store, launchers. Press the PS
button in any of them and the menu comes up over it. gamescope, the compositor of the Steam Deck,
does the work underneath. [How that works](docs/STAGE.md).

### Steam

Steam starts only when you pick one of its games or the store, and without a window. **Steam Store**, at the top of the Game column,
opens it on the big screen, worked with your controller. If Steam is open on your desktop, the
shell asks before it closes it and opens it again inside. [More](docs/STEAM.md).

## Controls

| Controller | Keyboard | |
| --- | --- | --- |
| D-pad, left stick | Arrows | Move |
| ✕ | Enter | Open |
| ◯ | Esc | Back |
| △ | Tab | Options |
| □ | Caps Lock | Sort and group |
| L1, R1 | Q, E | Previous, next |
| PS button | | Menu over the game |

## Make it yours

Settings live in `~/.config/xmb-phoenix/config.json`
([example](docs/config.example.json)), and most of them are in the Settings column
too. To change the columns, copy [`assets/layout.json`](assets/layout.json) to
`~/.config/xmb-phoenix/layout.json` and edit it.

### Discord

The Friends column can show your real Discord friends: who is online, what they are
playing, and your messages. They come from the Discord app itself through a small
[Vencord](https://github.com/Vendicated/Vencord) plugin, so your password and login
are never touched. **Changing the Discord app is still against Discord's rules**, so it
is off unless you set it up yourself: [`docs/DISCORD-CLIENT.md`](docs/DISCORD-CLIENT.md).

## Credit where it's due

XMB Phoenix began as a copy of
**[OpenXMB](https://github.com/phenom64/OpenXMB)** by phenom64 and Syndromatic Ltd,
which grew from **[XMBShell](https://github.com/JnCrMx/xmbshell)** by JCM. The
renderer, Aurore, comes from JCM's
[dreamrender](https://github.com/JnCrMx/dreamrender) by the same road. None of this
would exist without them. OpenXMB is very much alive and also runs on Windows and
macOS, so have a look at it.

The full list is in **[CREDITS.md](CREDITS.md)**.

## Legal

The shell is under the [GPL v3](LICENSE), the engine under the
[MPL 2.0](engine/LICENSE).

This is a fan project. It is not affiliated with or endorsed by Sony. The PS3's
icons, sounds and font belong to Sony Interactive Entertainment and are not
covered by these licences. Game artwork in the pictures belongs to its publishers.

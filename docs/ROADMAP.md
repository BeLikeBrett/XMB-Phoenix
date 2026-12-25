# Roadmap

The goal: a PC under the TV that feels like a PS3. Turn it on, land in the XMB,
start a game through black, press the PS button and have the XMB come up over it.
Linux only, the way SteamOS is.

## Works

- The XMB itself, moving on curves measured from the console
- Game column for Steam, Lutris and Heroic, with albums, artwork and backdrops
- Starting a game through black, and the XMB as an overlay over it
- Photo viewer, music and film playback, internet browser
- On-screen keyboard, friends, messages, profiles and notifications

## Not proven yet

- The PS-button overlay with a real game and a real controller. It passes its
  tests in a private desktop with a made-up pad.

## Next

Much of this exists in [OpenXMB](https://github.com/phenom64/OpenXMB), the
project this one grew out of. Each part is ported by hand, with credit.

1. **The live wave.** The console's own background, drawn rather than played
   back: the silk ribbon, the sparkles, and colours that follow the month and
   the time of day.
2. **Settings that do something.** Wi-Fi, Bluetooth, sound devices, date and
   time, system update.
3. **Emulators in the Game column.** PS1, PS2, PS3 and PSP games with their own
   artwork and boot logos.
4. **Trophies**, from RPCS3 and RetroAchievements.
5. **Music visualisers.**
6. **A session of its own.** Boot straight into XMB Phoenix without a desktop
   behind it.

## Decided

| Question | Answer |
| --- | --- |
| Platforms | Linux. No portability layers |
| Overlay | A `wlr-layer-shell` surface, so it needs a compositor that has it (niri, Sway, Hyprland, KDE Plasma). Not GNOME |
| Game while the overlay is up | Keeps running. It is never paused, so online games survive |
| Discs | Not planned |

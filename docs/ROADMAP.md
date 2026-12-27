# Roadmap

The goal: a PC under the TV that feels like a PS3. Turn it on, land in the XMB,
start a game through black, press the PS button and have the XMB come up over it.
Linux only, the way SteamOS is.

## Works

- The XMB itself, moving on curves measured from the console
- The console's own background, drawn live: ribbon, sparkles, a colour for every month
  and the light of the hour ([how close it is](WAVE.md))
- Game column for Steam, Lutris and Heroic, with albums, artwork and backdrops
- One screen: the store and games open inside the shell, through black, and the XMB
  comes up over them ([how](STAGE.md))
- Steam out of sight and only when needed, its store in the Game column ([how](STEAM.md))
- Game discs: choosing a game puts its disc in, and the disc starts it
- Photo viewer, music and film playback, internet browser
- Settings for sound, Wi-Fi, Bluetooth and the clock, and a connection test that measures
- On-screen keyboard, friends, messages, profiles and notifications

## Not proven yet

- The PS-button overlay with a real game and a real controller. It passes its
  tests in a private desktop with a made-up pad.
- The store and the background Steam with the real Steam, inside the shell's screen.
- What gamescope between a game and the screen costs in latency.

## Next

Much of this exists in [OpenXMB](https://github.com/phenom64/OpenXMB), the
project this one grew out of. Each part is ported by hand, with credit.

1. **Emulators in the Game column.** PS1, PS2, PS3 and PSP games with their own
   artwork and boot logos.
2. **Trophies**, from RPCS3 and RetroAchievements.
3. **Music visualisers.**
4. **Disc images.** An ISO goes in like any other game's disc.
5. **System Update** that does something.
6. **A session of its own.** Boot straight into XMB Phoenix without a desktop
   behind it.

## Decided

| Question | Answer |
| --- | --- |
| Platforms | Linux. No portability layers |
| Overlay | A window gamescope lays over the rest ([STAGE.md](STAGE.md)). Without the shell, a `wlr-layer-shell` surface on the desktop |
| Parent | The shell, in a gamescope of its own. Everything opens inside it |
| Game while the overlay is up | Keeps running. It is never paused, so online games survive |
| Real discs | Not planned |

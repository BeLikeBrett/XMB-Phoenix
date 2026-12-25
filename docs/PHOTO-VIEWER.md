# The photo viewer

`src/programs/image_viewer.cppm`. Art, names, order and buttons of the control
panel are Sony's, from `photoviewer_plugin.rco` (`tools/ps3-assets/plugin-icons.py`).

| Button | Does |
| --- | --- |
| △ | control panel |
| ← → or L1 R1 | previous, next |
| L2 R2 | rotate |
| ↑ ↓ or right stick | zoom |
| left stick | move around a zoomed picture |
| □ | back to the normal size |
| SELECT | information |
| START | slideshow: start, pause |
| ○ | close the panel, stop the slideshow, leave |

**Panel.** Display Mode, Change Effect, Set as Wallpaper, Delete, Display; zoom,
rotate and move; previous, next, Slideshow. During a slideshow: speed (Fast, Normal,
Slow: 3, 6, 12 s), previous, next, play, pause, stop, repeat.

**Left out:** Trimming, Add to Playlist, Print.

**Ours:** Delete goes to the desktop's trash (`gio trash`) and starts on No. A
question stays over the darkened picture.

**Pictures stand upright.** Phones save them lying down with a note to turn them;
the engine turns them while loading, so thumbnails are right too.

**Inferred:** where the panel sits on the screen. That is in the firmware's code,
not in its resource file.

Test: `scripts/media-columns-test.py`.

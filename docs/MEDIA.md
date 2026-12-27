# Photos, music and videos

`src/menu/files_menu.cpp` is the three columns, `src/media_art.cpp` their pictures,
`src/programs/image_viewer.cppm` and `media_player.cppm` the two viewers, and
`src/app/components/control_panel.cpp` what those share.

Art, names, order and buttons of the control panels are Sony's, from `photoviewer_plugin.rco`
and `videoplayer_plugin.rco` (`tools/ps3-assets/plugin-icons.py`). What a button does follows
Sony's own user's guide, the pages "Using the control panel" for Photo and Video. Where a panel
sits on the screen is in the firmware's code, not in those files, so that is **inferred**.

## The columns

| Button | Does |
| --- | --- |
| △ | open, Slideshow, Information, Sort By, Delete, Copy, Move |
| □ | Sort By: name, newest, oldest, largest. Kept for each column |
| START | slideshow, from a photo or of a folder |
| L1 R1 | eight rows at a time (ours) |

**A folder's picture.** `explore_category_photo` and `_music` have a second folder,
`photo_tex_album_pic` and `music_tex_album_pic`, without the motif. The motif's window measures
141x106 for photos, 106x106 for music and 187x106 for videos: 4:3, 1:1 and 16:9. A picture out of
the folder goes there, twice the console's size. For videos the console has only the folder with
the motif, so laying a frame over it is **ours**. Which picture it takes is not known either:
here a `folder.jpg` or `cover.jpg` (music and videos), else the first file by name, else what is
in the folders inside.

**A video's picture** is the poster inside the file, else a frame a tenth of the way in; if
that is black or plain, a quarter, 40 % or 60 %. Change Icon in the player picks another.

They are kept in `~/.cache/xmb-phoenix/media` for three months after they were last seen.

## Photo viewer

| Button | Does |
| --- | --- |
| ← → or L1 R1 | previous, next |
| ↓ | a strip of all of them; L1 R1 go ten at a time in it (ours) |
| ✕ | closer, and back; ← → ↑ ↓ then move around (ours) |
| right stick, left stick | zoom, move around |
| L2 R2 | rotate |
| □ | back to the whole picture |
| SELECT | information bar, details, nothing |
| START | slideshow: start, pause |
| △ | control panel |

**Panel.** Display Mode, Change Effect, Set as Wallpaper, Delete, Display; zoom, rotate and move;
previous, next, Slideshow. During a slideshow: speed (Fast, Normal, Slow: 3, 6, 12 s), previous,
next, play, pause, stop, repeat. **Left out:** Trimming, Add to Playlist, Print.

Photos stand upright: phones save them lying down with a note to turn them.

## Video player

| Button | Does |
| --- | --- |
| ✕ or START | play, pause |
| ← → | 15 s back or on; pressed again it counts up |
| L2 R2 | fast reverse and forward: x1.5 (forward only), x10, x30, x120 |
| L1 R1 | to the beginning, then the previous video; the next one |
| ↓ | Scene Search; ↑ ↓ change the time between two pictures |
| SELECT | keep the time on screen |
| △ | control panel |

On the console ← → are fast reverse and forward too. The 15 s jumps are its Instant Replay and
Instant Advance, which it has only in the panel.

**Panel.** Scene Search, Audio Options, Subtitle Options, Volume Control (nine levels), Screen
Mode (Normal, Zoom, Full Screen), Change Icon, Delete, Display; Previous, Next, Fast Reverse and
Forward, Play, Pause, Stop; Instant Replay and Advance, Slow, frame by frame, Repeat.
**Left out:** Go To, AV Settings, Slow (Reverse), Help.

A video goes on where it was left (`~/.local/share/xmb-phoenix/video-places.json`), unless that
is in its first 20 seconds or its last 3 %.

Delete goes to the desktop's trash (`gio trash`) and starts on No.

Test: `tests/media-columns-test.py`, on files made on the spot.

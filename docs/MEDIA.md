# Photos, music and videos

`src/menu/files_menu.cpp` is the three columns, `src/media_art.cpp` their pictures,
`src/programs/image_viewer.cppm` the photo viewer, `media_player.cppm` the player for videos and
music, and `src/playback.cpp` what that plays with (libmpv).

Art, names, order and buttons of the photo viewer's control panel are Sony's, from
`photoviewer_plugin.rco` (`tools/ps3-assets/plugin-icons.py`). What a button does follows
Sony's own user's guide, the page "Using the control panel" for Photo. Where the panel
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

**Sizes**, in parts of the screen's height: a picture is as tall as a game's, 0.074, and 0.163
under the cursor; a folder 0.066 and **0.117**; a disc 0.09 under the cursor. The first of each and
the disc are read off Sony's user's guide (`photo001.jpg`, `music001.jpg`, `video001.jpg`,
`xmb002.jpg`; screens 171 lines high, so to about 1/170). What is under the cursor is measured
against the distance between rows on film of real consoles (Dailymotion x2e7ub, x2e53u and x5se7m):
a folder 1.56 to 1.57 of it in Photo and Music, a picture 2.04 to 2.17. A folder of 0.166, as here
until 2026-12-27, came from the guide's small pictures and was wrong.

**Every row keeps its name and its second line**, under the cursor or not, for as long as the column
is up: so on the same films.

The name starts 0.181 from the picture's middle for videos, 0.133 for photos, 0.109
for music. In an opened folder the same: **inferred**, the guide has no picture of one.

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

## Videos and music

Not the console's: one line, no modes, and the same for both. The line itself is Sony's art.

| Button | Keyboard | Does |
| --- | --- | --- |
| ✕ or START | Enter, F4 | play, pause |
| ← → | ← → | 10 s back or on, adding up. Held: runs along, faster the longer |
| right stick | | runs along, as fast as it is pushed |
| ↑ ↓ | ↑ ↓, wheel | volume |
| L2 R2 | F1 F2 | a minute back or on |
| L1 R1 | Q E | to the beginning, then the one before; the next one |
| △ | Tab | options |
| SELECT | F3 | keep the line on the screen |
| ○ | Escape | back to the list |

With the mouse: press or drag anywhere on the line; press anywhere else for play and pause.

**Options.** Videos: Play from Beginning, Subtitle Options, Audio Options, Speed, Screen Mode,
Repeat, Change Icon, Delete. Music: Play from Beginning, Shuffle, Repeat.

**The line is where you put it.** A jump in a large film takes a few tenths of a second and
presses come faster than that. So the line shows the place asked for from the moment it is asked,
one jump is under way at a time, and the newest wish replaces the ones before it. While the place
runs along, the film shows the nearest picture that is quick to reach; let go, it plays from
exactly there.

A video goes on where it was left (`~/.local/share/xmb-phoenix/video-places.json`), unless that
is in its first 20 seconds or its last 3 %.

Delete goes to the desktop's trash (`gio trash`) and starts on No.

Tests: `tests/media-columns-test.py`, on files made on the spot, and `tests/player-test.py`, with a
film whose every picture tells its own time.

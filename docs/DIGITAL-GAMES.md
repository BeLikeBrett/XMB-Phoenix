# How a digital game presents itself on the PS3 — and what a Steam title has

Started 2026-08-21. The goal is that anything the shell can launch — Steam,
Heroic, a native binary — appears in the Game column the way a title downloaded
from PlayStation®Store appeared on a real PS3.

This is the research pass. It records what the console does, with the evidence,
and what XMB Phoenix does today; it is not an implementation plan yet.

---

## 1. The asset set, observed directly

**T1/M — the console asking for them.** Running real `vsh.self` under RPCS3 with
a `CATEGORY=HG` title in `/dev_hdd0/game/`, the emulator logs every `sys_fs_stat`
vsh makes. For one title it probes, in order:

```
ICON0.PNG      ICON0_01.PNG   ICON0_18.PNG
ICON1.PAM      ICON1_01.PAM   ICON1_18.PAM
PIC0.PNG       PIC0_01.PNG    PIC0_18.PNG
PIC1.PNG       PIC1_01.PNG    PIC1_18.PNG
PIC2.PNG       PIC2_01.PNG    PIC2_18.PNG
SND0.AT3       SND0_01.AT3    SND0_18.AT3
```

That is the whole presentation surface, straight from the console rather than
from documentation. The numeric suffixes are localisation variants, tried before
the bare name falls through.

| Asset | What it is |
| --- | --- |
| `ICON0.PNG` | **the tile** in the column — 320x176 |
| `ICON1.PAM` | an **animated** icon, played in place of the tile when the title is selected |
| `PIC0.PNG` | a foreground/overlay image |
| `PIC1.PNG` | the **full-screen background** shown while the title is selected |
| `PIC2.PNG` | an alternative background |
| `SND0.AT3` | a sound played while the title is selected |

**Sony confirms the background in words.** The Game category manual describes a
title row as: *"(title name) — Play a PlayStation®3 format software title. **An
image is displayed when the icon is selected.**"* That image is `PIC1.PNG`.

## 1a. CONFIRMED against a real retail title

Brett supplied a genuine PSN package — **Minecraft: PlayStation®3 Edition**,
`UP4433-NPUB31419_00-MINECRAFTPS30295` — and `tools/ps3-assets/pkgextract.py`
(written for this) reads its presentation assets straight out of the container.
Everything in §1 is now measured rather than inferred:

| File | Actual |
| --- | --- |
| `ICON0.PNG` | **320 x 176**, aspect **1.818** — the spec, to the pixel |
| `PIC1.PNG` | **1920 x 1080**, aspect **1.778** — a full screen, exactly |
| `SND0.AT3` | RIFF/WAVE, **48 kHz stereo**, 1.45 MB |
| `PARAM.SFO` | `CATEGORY=HG`, `TITLE_ID=NPUB31419`, `VERSION=01.01` |

**`PIC0`, `PIC2` and `ICON1.PAM` are absent from this title**, which settles
their status: the whole set in §1 is what vsh *probes for*, and a title ships
only what it wants. A digital game is therefore `ICON0` + `PIC1` + optionally a
sound, and anything more is a bonus.

**A side confirmation worth recording.** This retail SFO reserves `TITLE` 128
bytes, `TITLE_ID` 16, `CATEGORY` 4, `APP_VER` 8 and `VERSION` 8 — *exactly* the
widths §6 guessed when fixing `mksfo.py`. The fix was right even though it did
not solve the problem it was made for.

### The extractor

`tools/ps3-assets/pkgextract.py <file.pkg> <dest> [names...]`. The package body
is AES-128-CTR under the key every retail package shares; the item table sits at
the front of the decrypted body. **It deliberately does not touch `USRDIR` or the
EBOOT** — those are per-title encrypted, need a licence, and are irrelevant here.
It shells out to `openssl` for the keystream rather than adding a Python crypto
dependency for one file.

RPCS3's `--installpkg` was tried first and **hangs headless** — it sits at 0.2 %
CPU indefinitely even under `QT_QPA_PLATFORM=offscreen`. Recorded so the next
person does not wait on it.

## 2. The tile's shape, from two independent places

* `game_tex_default_ps3` in `explore_category_game.rco` — the fallback tile drawn
  for a title with no `ICON0.PNG` — is **232x128** = 1.8125.
* Every digital title's `ICON0.PNG` is **320x176** = 1.818.

The same ratio from the firmware's own art and from the content spec, which is
why `main_menu.cppm` already carries `ps3_game_icon_aspect = 1.8125f`.

`item_tex_ps3game_folder` (314x178) is **not** this: it is the folder icon for
*game data*, and it is drawn as a folder with the PS3 ribbon on it, not as a
tile. Do not reach for it when a title has no art — `game_tex_default_ps3` is the
one, and it is the same tile shape as a real icon so the row does not change
height.

## 3. What the column contains, per Sony

The Game category's own icon list, verbatim, because it settles what belongs in
this column and what does not:

| Row | Sony's description |
| --- | --- |
| PlayStation®Store | "View information from PlayStation®Store." |
| Quit Game | "Quit PlayStation®3 format software. **This icon is only displayed during gameplay.**" |
| (title name) | "Play a PlayStation®3 format software title. An image is displayed when the icon is selected." |
| PlayStation®2 / PlayStation® Format Disc | play a disc title |
| Saved Data Utility (PS3™) | "Copy / delete or view information on saved data…" |
| Saved Data Utility (minis / PSP™) | same, for minis and PSP |
| Memory Card Utility | internal memory-card slots for PS2/PS1 saves |
| PS Vita System Application Utility | backed-up Vita data |
| Game Data Utility | "Additional data can be saved for some games…" |
| Installed Software | "PlayStation®3 or PlayStation®2 format software installed in the system storage." |
| Downloaded Data | "This icon is displayed for game or expansion data downloaded to the system storage." |

The order of the column here is the table's: the store, Quit Game, the disc, the list.

Note that **"Quit Game" only exists while a game is running** — which XMB Phoenix
already models (`games_menu.cpp` adds and removes the row with the running
process).

## 4. The strings the row and its menus use

From `explore_category_game`'s own text tree (English), verbatim:

| Key | Text |
| --- | --- |
| `msg_game_start` | Start |
| `msg_info` | Information |
| `msg_info_detail` | Details |
| `msg_del` | Delete |
| `msg_copy` | Copy |
| `msg_about_game` | About this Game |
| `msg_check_for_update` | Check for Update |
| `msg_game_update_history` | Update History |
| `msg_version` | Version |
| `msg_size` | Size |
| `msg_created_date_time` | Created |
| `msg_updated_date` | Updated |
| `msg_game_quit2` | Quit Game |
| `msg_corrupted_data` | Corrupted Data |
| `msg_info_none` | `-` (the value shown when a field is unknown) |

Sony's manual adds one more that is not a leaf string: the options menu carries
**`[Sort By] > [Format]`**, reached by pressing △ on a game icon.

`msg_info_none` being a bare hyphen is worth keeping: it is what the console puts
in an information field it has no value for, and it is a better answer than
hiding the row.

## 5. Mapping a Steam title onto it

| PS3 | Steam | Status in XMB Phoenix |
| --- | --- | --- |
| `ICON0.PNG` 320x176, **aspect 1.818** | `library_header.jpg` 460x215, **aspect 2.140** | **done** — `library.cpp` picks it, with `header.jpg` and the store CDN as fallbacks. **But the aspects do not match**: see below |
| `PIC1.PNG` full-screen backdrop on selection, **1.778** | `library_hero.jpg` 1920x620, **aspect 3.097** | **not done**, and not a drop-in either — see below |
| `game_tex_default_ps3` fallback tile | no art at all | **done** — the placeholder keeps the tile shape |
| `PIC0.PNG` overlay | `logo.png` (the title's transparent wordmark) | not done |
| `ICON1.PAM` animated icon | nothing equivalent | n/a — Steam ships no per-title video |
| `SND0.AT3` selection sound | nothing equivalent | n/a |

### The aspects do not line up, and pretending otherwise would show

Measured off this machine's own Steam cache rather than assumed:

| | Size | Aspect |
| --- | --- | --- |
| PS3 `ICON0.PNG` | 320 x 176 | **1.818** |
| Steam `library_header.jpg` | 460 x 215 | **2.140** |
| PS3 `PIC1.PNG` | 1920 x 1080 | **1.778** (the screen) |
| Steam `library_hero.jpg` | 1920 x 620 | **3.097** |

**The tile.** A 2.140 image in a 1.818 frame is 15 % too wide. Something has to
give: crop the sides (loses art the publisher centred), letterbox (leaves bars in
a tile that the console never has), or stretch (visibly wrong on faces and
logos). Cropping to centre is almost certainly right — Steam headers are laid out
with the title central — but that is a judgement, and it should be *stated* in the
code rather than left as an accident of the draw call.

**The backdrop.** `library_hero.jpg` is **not** a drop-in `PIC1`. It is 1920x620:
full width, but barely more than half the screen's height. Scaled to fill 16:9 it
must either be blown up 1.74x (soft, and it is a JPEG) or anchored as a band with
the rest of the screen filled some other way. Steam itself uses it as a top
banner with a gradient falling away beneath, which is a hint at how to place it —
but it is a hint, not a measurement, and how the console composites `PIC1` is
itself unmeasured (§6).

### Tested: Steam hero art *can* stand in for `PIC1`

Not argued — rendered. Scaling `library_hero.jpg` to the screen's height and
cropping the centre gives a full-frame backdrop that reads the way a PS3 one
does:

    1920x620  ->  scale 1.742x  ->  3345x1080  ->  centre-crop to 1920x1080

**43 % of the width is discarded.** That sounds fatal and is not: Steam composes
hero art with the subject central *because Steam crops it too*, so the crop takes
the empty flanks the artwork already expects to lose. Side by side against
Minecraft's real `PIC1`, the result is the same kind of image — one central
subject, cinematic, filling the frame.

The cost that is real: a 1.742x upscale of a JPEG. Acceptable for something
sitting behind a menu at reduced contrast, and worth re-checking on a title whose
hero is busier than this one.

**The gap is still `PIC1`, and it is the biggest one.** The console changes its
whole backdrop when a title is highlighted, and that is the single most
recognisable thing about browsing a PS3 game library. We collect the asset that
would drive it and currently use it as a *tile* of last resort — the wrong job
for a 3.097 image, and noted as such in `library.cpp`.

`logo.png` → `PIC0` is a smaller win and should follow the same evidence bar
before being built: PIC0's role is not yet measured here.

## 6. What could NOT be determined, and one dead end worth recording

* **The row's on-screen geometry for a digital title** — the tile's drawn size,
  the title's baseline, whether a second line appears under it and what it says.
  Sony's manual says type information is shown "next to their icons" but the
  wording is loose and no capture here resolves it.
* **What `PIC1` does exactly**: whether it replaces the wallpaper outright,
  cross-fades, is tinted by the month colour, or is drawn under the column at
  reduced opacity. This matters and is unmeasured.
* **Whether `PIC2` is a 4:3 variant.** Guessed from the name; not checked.
* **What the `_01` / `_18` suffixes map to.** They are localisation variants;
  which language each number is was not confirmed.

### The dead end: you cannot fake a digital title on the rig

Making the XMB list a synthetic title, so its row could be measured in situ, does
not work with a hand-written folder. Three attempts, all showing **Corrupted
Data**:

1. `PARAM.SFO` + `USRDIR/` alone.
2. Plus a copied firmware `.sprx` as `USRDIR/EBOOT.BIN` — vsh scans the folder
   (the probe list in §1 is *from* this attempt, so the scan is real) and still
   refuses it.
3. Plus a `PARAM.SFO` rewritten with **Sony's fixed field widths** rather than a
   4-byte round-up. This was a genuine bug in `tools/ps3-assets/mksfo.py` and is
   fixed — `TITLE` is a 128-byte field, `LICENSE` 512, `TITLE_ID` 16, and writing
   them 4-aligned puts every later field at the wrong offset — but it was not
   the blocker.

What remains is almost certainly the EBOOT: vsh wants a real, decryptable,
signed SELF and no hand-made file will pass. **Measuring the row therefore needs
either a genuine title on the rig or an HDMI capture of a real console**, the
same fallback that settled the notification toast (`NOTIFICATIONS.md` §3a).

The `mksfo.py` fix is worth keeping regardless: any future SFO it writes is now
structurally what the console expects.

---

## 7. Implemented — 2026-08-21

### The `PIC1` backdrop

The gap §5 called the biggest one is closed. `library::game` gained a **`hero`**
field, filled from `library_hero.jpg`, kept separate from `banner` — it used to
be reachable only as a last-resort *tile*, which is the wrong job for a 1920x620
image.

`menu_entry::get_backdrop()` is a new hook returning null for everything that is
not a game; `wide_action_menu_entry` owns the texture so it lives exactly as long
as its row. `main_menu::render_backdrop` draws the **selected row of the open
column**, under the crossbar, before anything else.

Three things that had to be got right, each of which was wrong first:

* **The gate.** It was written as `if(in_submenu)`, which never fires: that flag
  means a *nested* menu is open, while the crossbar's own rows are selectable
  without it. Instrumenting it was the only way to see this — the probe printed
  `in_submenu=false` while the row selection was plainly changing.
* **Cover, not fit.** The console's `PIC1` is exactly 16:9 so it never has to
  choose. Steam's stand-in is 3.097, so it is scaled to the screen's height and
  centre-cropped — 43 % of the width discarded, which is what Steam does with it
  too (§5).
* **A cross-fade, not a cut.** The row under the cursor changes on every press
  and a hard swap of a full-screen image reads as a flash. 0.22 s, and **ours** —
  §6 still lists the console's transition as unmeasured.

### The scrim, which is entirely ours

A PS3 `PIC1` is reliably a dark cinematic frame. A Steam hero is whatever the
publisher shipped, and some are near-white studio shots that leave white type
invisible — so the backdrop is dimmed by a gradient: **0.78 at the left**, where
the crossbar and every label live, easing to **0.30 at the right**, where nothing
is written and the art is allowed to carry the screen. Measured on the worst case
in this library, that is 57 levels of separation between the two sides.

It took three attempts and both failures are worth recording:

1. **A flat wash** dimmed the art evenly and had to be strong enough for the
   text, which killed the picture.
2. **Twenty-four vertical bands** to fake a gradient produced visible banding —
   worse than the problem it solved.
3. **A flat region butted against a ramp** left a hard seam exactly where they
   met.

What works is **one quad, corner to corner, with per-vertex alpha** — the
hardware interpolates it, so there is no banding and no seam, and it costs one
draw. The renderer exposes `draw_quad` with vertex colours; that is the tool for
any gradient in this shell.

**A limitation, stated rather than hidden:** against a genuinely white hero image
the crossbar is still low-contrast. The real fix is a shadow on the crossbar's
own labels — which the console has — not an ever-darker scrim. That is a change
to shared text rendering and was not made here.

### Sort By and Group Content

Both are the console's, and they are **two separate mechanisms** (§4) rather than
one list. △ on the Game column opens `Sort By` / `Group Content`.

**Sort By** carries Sony's own labels, including the ▲/▼ the console puts *inside*
the label rather than offering as a separate direction toggle: `Title Name`,
`Recently Played`, `Creation Date ▲`, `Creation Date ▼`.

**Group Content** offers `Off`, `By Format`, `By Title`. Grouping is applied as a
**stable** re-sort on top of the chosen order, so titles keep their order inside
a folder instead of being silently re-alphabetised by the grouping. "Format" maps
to the *source* a title came from — Steam, Lutris, Heroic — which is the honest
analogue of PS3/PS2/PS1 format on a machine that has no formats.

The entries the PS3 offers that we have no data for — `By Genre`, `Release Year`,
`Sub-Title` — are **left out rather than shown doing nothing**.

### Still not done

* **The information panel** — `Version`, `Size`, `Created`, `Updated`, with
  `msg_info_none`'s bare hyphen for a field with no value. The strings are known
  (§4); the screen is not built.
* **Folders as actual rows.** Grouping currently orders the flat list; the
  console draws a folder row you enter. That needs the row geometry §6 lists as
  unmeasured.
* **`PIC0`** → Steam's `logo.png`, and the `SND0` selection sound.

---

## 8. A REAL digital title on the REAL XMB — 2026-08-21

`~/Pictures/ps3-reference/ps3-digital-game-selected-4k.png` — Minecraft:
PlayStation®3 Edition, `NPUB31419`, selected in the Game column of real
`vsh.self` under RPCS3, captured at **3840x2160**. Alongside it:
`ps3-game-column.png` (the column unselected) and the extracted
`minecraft-ICON0.png` / `minecraft-PIC1.png`.

**This is the reference for everything in §6 that was unmeasured.** It is a
genuine retail title on the genuine shell, not a mock-up.

### How it was made, because two steps are not obvious

1. **`pkgextract.py` can pull `USRDIR/EBOOT.BIN`.** The real EBOOT is a properly
   signed SELF — its magic is `SCE\0` — which is exactly what the hand-made
   title in §6 lacked. Extracting `PARAM.SFO`, `ICON0.PNG`, `PIC1.PNG`,
   `SND0.AT3` and `USRDIR/EBOOT.BIN` into `/dev_hdd0/game/NPUB31419/` is enough
   for the XMB to list it. The rest of `USRDIR` (85 MB of game data) is not
   needed to *look* at the row.
2. **The XMB caches its content list in `/dev_hdd0/mms/db`.** Deleted folders go
   on showing as Corrupted Data and a newly added title never appears until that
   database is removed and rebuilt on the next boot. This cost three reboots
   before it was spotted; it is the same "rebuild the database" the console
   offers in recovery.

### Two things it corrects immediately

* **There is no scrim.** The console draws `PIC1` at *full strength* across the
  whole screen. The crossbar stays readable because the labels carry a shadow —
  typography, not dimming. XMB Phoenix's gradient scrim (§7) is a workaround for a
  problem the console solves a better way, and should be removed once the
  crossbar's labels are shadowed.
* **The row has a subtitle, and it is date + format.** Under the title:
  `21/8/2026 3:35 AM` on the left and **`PS3`** right-aligned. That is the "type
  information displayed next to their icons" Sony's manual mentions, it is the
  install date, and it is what `Sort By > Creation Date` and `Sort By > Format`
  order on. XMB Phoenix draws no subtitle on a game row at all.

Both are measurable off this frame and neither is guesswork any more.

## 9. Label shadows, and why the scrim survives — 2026-08-21

Zooming the title in the 4K reference settles it: **every glyph carries a soft
dark halo** against the art behind it. That is how the console keeps white type
on a bright `PIC1` without dimming anything.

Ours now does both, and the split is a **budget decision, not a design one**:

* **Every row gets a one-pass offset shadow**, down and right at 2 px. The
  unselected labels are the ones that vanish first against bright art, and they
  were the whole reason the backdrop needed a heavy scrim.
* **The selected row also gets a four-pass ring**, the diffuse halo the reference
  shows. It is drawn white at full alpha over the title's own backdrop, so it is
  the one that matters most.

**Why not the ring on everything, as the console does:** this font renderer draws
at most **128 texts a frame** (`font_renderer::default_max_texts`). A ring on
every visible row overruns it — a column of video files threw `Too many texts`
and aborted the shell. Twelve passes per label was the first attempt and it died
immediately; four on the selected row plus one everywhere else fits with room to
spare.

**The scrim stays, but at 0.42 rather than 0.78.** §8 said the console applies
none, and that is true of the console — but its `PIC1` is reliably dark where the
text sits (37.7 of 255 around the title in the reference) while a Steam hero can
be a near-white studio shot. Tested against the worst case in this library: with
the shadows in place, 0.42 is enough for every label to read, and it lets far
more of a dark image through than 0.78 did.

## 10. Albums, and a folder of your own — 2026-08-21

**The album is the console's folder mechanism, and it is a field you type, not a
grouping rule.** On a PS3: △ on a game > `Information` > edit **Album**. Every
title carrying the same name collects together under
`Group Content > By Album`. That is why the firmware ships three strings for one
idea — `msg_album` (the field), `msg_albumname_f` (the sort key) and
`msg_album_folder` (the grouping).

§7's `By Title` grouping was **invented** and is withdrawn. It bucketed titles by
first letter, which is an A-Z index and not something the console does.

### Where it lives

    <config>/games/<id>/          e.g. ~/.config/xmb-phoenix/games/steam_1782210/
        info.json                 { "album": "Party Games" }
        PIC1.png | PIC1.jpg       your own 16:9 backdrop, if you drop one in

Named `PIC1` deliberately: that is the console's name for the full-screen image a
digital title shows while selected (§1), so the filename explains itself. The id
has its colon swapped for an underscore — legal in an id, awkward in a path.

**Anything here wins.** A dropped-in backdrop beats the scanner's hero art, which
is 1920x620 and must be cropped to fill the screen; a 16:9 image is used as-is.
Overrides are applied at the end of `library::scan()`, so they are last and
therefore final.

Nothing is written into the game's own directory — a Steam install belongs to
Steam and gets rewritten underneath us.

Verified: dropping `{"album": "Party Games"}` into
`games/steam_1782210/info.json` and starting the shell logs
`Crab Game filed under album "Party Games"`.

### The Information screen

△ > `Information` lists Album, Format, Size and Last Played. Only **Album** is
editable — the rest are read-only as they are on the console — and choosing it
opens the keyboard titled `Album`, the console's rule of naming an OSK for the
field it fills (§7.5c). Writing preserves anything else already in `info.json`:
the folder is yours and may hold notes this shell knows nothing about.

`Information` sits **above** `Sort By` and `Group Content` because it acts on the
selected title while the others act on the list.

## 11. The row's second line — 2026-08-21

The reference's selected row carries a line we drew nothing for:

    Minecraft: PlayStation®3 Edition
    21/8/2026  3:35 AM                              [ PS3 ]

**The date is the install date**, and it is what `Sort By > Creation Date`
orders on — Sony's manual calls it part of the "type information displayed next
to their icons".

**It is unpadded, and that is the console's formatting rather than an oversight:**
`21/8/2026`, not `21/08/2026`; `3:35 AM`, not `03:35 AM`. `{:%d/%m/%Y %I:%M %p}`
pads all three and gets it wrong in a way that still looks plausible. There are
**two spaces** between date and time, visible in the 4K frame. Day/month order
follows the console.

We have no install date of our own, so the game directory's own timestamp stands
in — when the files arrived, which is the same question. An unreadable directory
yields an empty line and the row draws its title alone, rather than inventing a
date.

### The format plate

At the right of that same line, on a translucent rounded slab. Measured off the
reference: right edge at **0.65078 W**, a fixed column rather than a margin from
the text beside it.

**Theirs is a wordmark bitmap with an emboss; ours is type.** What goes here for
us is a launcher's name — Steam, Lutris — and there is no wordmark for that. The
plate carries over, the lettering cannot.

Two mistakes worth recording, because both looked like layout problems and were
not:

* `get_badge` **already existed** on `friends_menu`, returning the online-status
  disc's texture. Adding a same-named string accessor to the base was a silent
  clash the compiler caught by return type. Renamed `get_format_badge`.
* `draw_text` and `draw_rect` take the **same screen-normalised x** in this
  function. Scaling only the plate by the aspect ratio put the word and its
  plate in different halves of the screen — the plate landed correctly and the
  text sat over the tile, which reads as a text-alignment bug and is not one.

## 12. Album folders — 2026-08-21

`Group Content > By Album` now draws **folders you step into**, which is what the
console does; ordering the list was only ever half of it.

* At the top of the column: one folder per album, then the titles filed under
  none. An unfiled game is **not** swept into a folder of its own — the console
  leaves it loose and so do we.
* The folder's second line carries its contents count, where a game shows its
  install date (§11).
* **X** steps in and the column shows only that album's titles. **○** steps back
  out, landing the cursor on the folder just left rather than at the top.
* One level. The XMB has no sub-folders and neither does this.
* Changing the grouping closes any open folder — the folder belongs to the
  grouping that made it, and leaving it open would strand you in a view that no
  longer exists.

### The icon

`item_tex_plain_folder`, the firmware's own, 314x178 — the same 1.76 the game
tiles are, because it *is* a tile. Deliberately **not**
`item_tex_ps3game_folder`, which has the PS3 game glyph inside it: what is in
ours is a Steam library, and the glyph would be a small lie told in the most
visible place on the screen.

### The one real obstacle

**`cancel` never reached a menu.** `main_menu::handle` routes `ok`, `options`
and `extra` to `activate_current`, but sends `cancel` straight to
`main_menu::back()` — so a menu that is inside something of its own has no way
to climb out, and the first implementation simply did nothing on ○ while looking
correct in every other respect.

`back()` now offers ○ to the open column **first**, and acts on it only if the
menu returns `result::success`. Every menu without nesting of its own returns
`unsupported` and falls through to the old behaviour untouched.

Verified end to end in the harness: two albums built from
`~/.config/xmb-phoenix/games/*/info.json`, both folders drawn with correct counts,
`Souls` entered showing exactly its three titles, ○ returning to the column with
`Souls` still under the cursor.

## 13. □ cycles the view — 2026-08-21

**This was got wrong and is worth recording as a lesson rather than a footnote.**
Albums and folders were built correctly (§10, §12) and then put behind
△ > `Group Content` > `By Album` — three presses into a menu. On the console you
tap **□** and the column re-forms. A view nobody is told about is a view nobody
has, and the feature was effectively invisible. Brett, 2026-08-21: *"how do I see
my folders if I put a game into an album right now?"*

### The firmware settles it

`/dev_flash/vsh/resource/explore/xmb/registory.xml` — not an RCO, a plain XML
registry — holds the tables the Game column is actually driven by:

    <Table key="view_game">          <Table key="sort_game">
      all                              time_created_descend
      format                           time_created_ascend
      tags                             time_executed_descend
                                       title_ascend
                                       format_ascend

**Views and sorts are separate axes**, which is why the firmware ships separate
tables and separate strings. □ steps through the three **views**, wrapping;
`Sort By` under △ picks one of the five **sorts** and applies within whichever
view is showing.

`tags` is the firmware's own name for what the UI calls an Album — the
user-assigned label from §10, and the view that draws folders.

Our enum now follows `view_game`'s order exactly: `none` / `by_format` /
`by_album`.

### What changed

* **□ cycles the view.** It used to rescan the library — a shell invention
  sitting on the console's own button. Rescan moved to △ > `Refresh`, where the
  other list-wide actions already were.
* **□ is advertised in the button bar**, labelled with the view it moves *to* so
  the prompt reads as what the press will do.
* **No banner on switching.** The console shows none; the column re-forming into
  folders, or back into a flat list, is the feedback.
* Switching view closes any open folder and returns the cursor to the top.

## 14. How the Game column actually filters — CONFIRMED ON HARDWARE, 2026-08-21

Everything before this section about grouping was reasoned from strings and got
the shape of the feature wrong twice. This was settled by pressing the button on
a real `vsh.self` and looking. **Do that first next time.**

Reference: `~/Pictures/ps3-reference/ps3-format-folder-4k.png`.

### The finding

With one PS3 title installed (`NPUB31419`, CATEGORY `HG`), pressing **□** in the
Game column:

* The flat list **collapsed into a folder**. It did *not* reorder — Brett said
  this before the capture confirmed it, and he was right.
* The folder is labelled **`PlayStation®3`** — the *format*, from `Game.category`
  in PARAM.SFO.
* Its second line reads **`1 Title`** — where a game row shows its install date.
* Its icon is a **silver folder frame with the contained title's own `ICON0` set
  inside it**, tab visible above. Not a blank folder.
* The two Corrupted Data entries **vanished**: they have no valid format, so no
  folder holds them.

So the model is: **no filter → a plain top-to-bottom list; filter on → folders.**

### What was wrong before

1. **§10/§12 invented user-named albums.** The PS3 has no such feature. It came
   from a Q&A site claiming △ > `Information` > edit `Album`, which was never
   checked against the firmware. `msg_album` does exist in
   `explore_category_game`, but it is shared boilerplate that also ships in
   `explore_category_music`, where albums are real. **Removed.**
2. **§13 put grouping behind a menu.** □ is the console's gesture, and a feature
   only reachable through three menu presses is a feature nobody has.
3. Folders were then briefly deleted altogether, on the reasoning that "the PS3
   only sorts". Also wrong, in the opposite direction. Folders are exactly what
   it does — keyed on **format**, not on names a user types.

### What we build

`by_format` groups on the launcher, since every title here is a Steam or Lutris
install and that is our only honest reading of "what kind of thing is this".
Folders carry the launcher's name, `N Title`/`N Titles`, and the frame-plus-art
composite.

The frame is `item_tex_plain_folder` cropped to its own bounds — **195x133**,
aspect 1.4662, taller than a game tile because of the tab. The art insets at
0.9692 wide, 0.1278 down from the top, 0.8496 tall. The uncropped 314x178 sheet
has the graphic in one corner and transparent padding elsewhere; drawing it
whole put the frame and the art in different places.

**Known rough edge:** the folder's face is the first contained title with
landscape art, falling back to a portrait cover. A launcher whose titles are all
portrait (Lutris, here) letterboxes inside the landscape frame. The console never
hits this — an `ICON0` is always 320x176. A cover-crop would fix it and is not
done.

### The folder's face, with more than one title in it

Tested again with **two** `HG` titles (`NPUB31419` Minecraft, `NPUB30010`
Q*BERT) — because one title in a folder proves nothing about what a folder of
several looks like, and it was a fair question whether the art was a one-title
special case.

It is not. The folder still carries **one contained title's `ICON0`**, layered
into the frame, labelled `PlayStation®3` / **`2 Titles`**. Not plain, not a
collage, not a stack.

Which title: the **first in the folder under the current sort**. Q*BERT was
installed most recently and the column was on a creation-date sort, so it took
the face despite Minecraft sorting first alphabetically. Our implementation
already picks the first in sorted order, so this matches.

Reference: `~/Pictures/ps3-reference/ps3-folder-2-titles-4k.png` and its `-ZOOM`.

## 15. Folder geometry, measured — 2026-08-21

Off `~/Pictures/ps3-reference/ps3-folder-2-titles-4k.png` at 3840x2160, with the
Game crossbar icon (226x223) as the scale anchor:

| | size | aspect |
|---|---|---|
| Game crossbar icon | 226 x 223 | — |
| Folder frame | **391 x 264** | **1.4811** |
| Art inside it | **376 x 207** | **1.8164** |

The art's aspect is a **game tile's own** (1.8125). That is the whole rule:

> **The art in a folder is the size a normal game tile is, and the frame is drawn
> around it.**

Art within the frame: width **0.9616**, height **0.7841**, top **0.1629**, centre
**+0.0549** below the frame's own centre — the extra height above being the tab.

### The bug this fixed

The frame was being drawn *at* tile size and the art shrunk to fit inside it —
the opposite relationship. That made every folder's chrome much larger than the
picture it held, which is the "transparent box sitting over the game folder"
Brett reported. Sizing the frame **from** the art removes it.

Verified: our frame renders at aspect **1.4847** against the console's **1.4811**,
and at matched height the two are 445 px and 444 px wide.

## 16. Albums, restored as an override — 2026-08-21

Albums are back, but as **ours**, layered on the console's format view rather
than pretending to be a PS3 feature. §14 stands: the PS3 has no user-named game
folders.

A title with an Album set (△ > `Information` > `Album`) leaves its launcher's
folder and goes into one of that name; give two titles the same name and they
land together. `group_key` returns the album when there is one and the launcher
otherwise.

**Deliberately the same button and the same view.** □ is the one way to fold the
column up, and it honours whatever you have said about a title — a separate
album view would be a second thing to learn (2026-08-21). The folder is
labelled with the album name exactly as typed; only a launcher key, which is
lowercase, gets a capital.

Why this is worth having when the console lacks it: every title here is a Steam
or Lutris install, so filing strictly by launcher gives two folders and no way to
say anything about a library.

## 17. Portrait art in a landscape folder — 2026-08-21

The folder's face is the first contained title with landscape art, but a launcher
can have nothing else: every Lutris title here carries only a portrait cover,
which letterboxed into the landscape frame left silver bars down both sides.

**Cover a portrait, fit a landscape.** `draw_icon_cover` is `draw_icon` with the
fit comparison inverted — it grows the axis that would otherwise leave a gap
instead of shrinking the one that overflows — and clips to the box with the
scissor, because `draw_image` takes no texture coordinates.

Applying cover to *everything* was the first attempt and was worse than the
problem: a Steam banner is about 2.14 and the tile is 1.8125, so cover sliced the
edges off and cut `OVERWATCH` and `DARK SOULS` in half. A wide banner loses
nothing by letterboxing — a few pixels top and bottom — while a portrait loses
its edges either way, so only the portrait is cropped.

The console needs neither: an `ICON0` is always 320x176, exactly the slot.

Two coordinate traps in `draw_icon_cover`, both of which drew the art in the
wrong place before being understood:

* `draw_icon` works in a space where the tile is `size` **tall** and
  `aspect` times that **wide**, and only converts `x` by the aspect ratio.
  Writing the cover maths in screen units instead put a narrow, left-aligned
  image in the frame.
* `set_clip` takes the same units as the `x` it is clipping — divided by the
  aspect ratio — not the width passed to `draw_image`.

## 18. The folder is SMALLER than a game tile — 2026-08-21

§15 concluded that "the art in a folder is the size a normal game tile is". That
was **wrong**, and wrong in an avoidable way: it compared the folder against
*itself* — frame versus inner art — and never once against a game row. The
result was a folder about twice the size it should be.

The obstacle was that every capture has a busy `PIC1` behind it, so edge
detection on a tile keeps returning the search window. The way round it is the
**label**, which always follows the tile and sits on a plain background:

    folder frame right edge  1323, its label starts 1358   -> gap 35
    game row label starts    1529, same gap                -> tile right ~1494
    crossbar icons centre on x ~1130 (the Game icon spans 1023..1248)
    => selected game tile ~= 2*(1494-1130) = 728 wide, ~402 tall

| | width | height |
|---|---|---|
| selected game tile | ~728 | ~402 |
| selected folder frame | 391 | 264 |
| art inside the folder | 376 | 207 |

**A folder is 0.657 of a game tile's height** and 0.537 of its width. One
constant, `folder_scale`, and the rest follows from the ratios already measured
in §15.

Cross-check: our own game tiles are ~18% of screen width against the console's
18.96%, so the tiles were never the problem — only the folder.

### Two rendering bugs found with it

* **The stray line above every folder was the glass refraction.** `draw_icon`
  routes through `draw_image_glass` when the setting is on; that shader samples
  around the quad, and on a texture that is mostly transparent it fringes along
  the tab. Chrome is now drawn flat — photographic art still gets the glass, a
  silver frame with a hole in it must not.
* **The art was letterboxed narrow** because it was drawn with the *row's*
  aspect. A folder entry carries the frame's aspect (1.4662) so the chrome is
  not stretched, and reusing that for the art squeezed it into a box far
  narrower than the folder's interior. The art takes `ps3_game_icon_aspect`
  explicitly.

The recrop of `item_tex_plain_folder` also keeps the antialiased fringe now
(197x134, by per-line alpha sum rather than a hard threshold), so the tab no
longer ends on a hard-cut row.

## 19. Folder animations, captured — 2026-08-22

Recorded off the real console at 3840x2160/60 with `wf-recorder`
(`fold.mp4`, 538 frames), pressing X on a folder and ○ to leave. Frame
differencing puts the transitions at:

| | frames @60 | duration |
|---|---|---|
| **open** (X) | 179–194 | **0.25 s** |
| **close** (○) | 359–379 | **0.33 s** |

### What actually moves

It is the XMB's **standard submenu transition**, not anything folder-specific:

1. the whole crossbar **dims** — icons and labels fade to a ghost, they do not
   leave;
2. the selected folder **slides left** out of the column and parks at the edge
   as a marker, with a **◄** beside it;
3. the folder's contents **fade in** at the column position, the first child
   selected.

Closing is the exact reverse: contents fade out, the parked folder slides back
right into the column, the crossbar brightens.

### What that means for us

**Folders are now real submenus rather than a rebuild of the column.** A
`game_folder` is a `simple_menu` — it already carries a name, icon, description
and children, and returns `result::submenu` when activated while closed — with
only `get_icon_aspect` and `get_folder_art` overridden. `main_menu` then does the
dim-slide-fade itself, because that is what it already does for every other
nested menu in the shell.

The first implementation rebuilt `entries` in place, which swapped the list with
**no transition at all**. Chasing that by animating the rebuild would have been
re-implementing, badly, a transition the shell already had.

Deleted with it: `open_format`, the custom `action::cancel` handler in
`games_menu`, and the "first refusal on ○" hook added to `main_menu::back()` in
§12 — ○ now leaves a folder through the ordinary `in_submenu` path.

### Sounds

There is **no folder-specific sound** in the firmware's set; the console uses its
ordinary confirm and cancel. Ours now does too — and fixing that exposed a real
asymmetry: leaving a submenu played `back_sound` while entering one played
**nothing**. `handle` now returns `ok_sound` when the press actually opened a
submenu, flagged by `activate_current`, so `ok` on a game launch or an option row
is unaffected.

**Not captured:** the console's own audio. RPCS3's Cubeb backend opens no device
in the headless sway session — there is no sink-input at all — so the recording
was silent and the sound choice is reasoned from the asset set, not measured.

## 20. Tiles, backdrops and starting a game — 2026-12-24

* The selected tile is **644x354** on the 4K captures, not the ~728x402 §18 worked
  out from the label's gap. Folder and tile are both drawn to the measured size.
* No launcher ships an `ICON0`, so a tile is put together once from the game's hero
  art and its logo, and kept. The backdrop is downloaded once from Steam's store
  (`src/library_art.cpp`).
* Starting a game goes to black, then the game (`src/app/components/game_boot.*`).
  How long the console's fade takes has not been measured.
* The timings in §19 are when the movement was *visible*. The curve is in
  `ANIMATIONS.md`.

**Still different:** the clock bar's rim is fainter over bright art, and the plate
with the launcher's name is lighter and has no round corners.

## 21. The disc and Quit Game, off real consoles — 2026-12-27

From films of consoles: archive.org `ps-3-user-interface`, `g4tv.com-video26765` and
`15093-t-ps-3-launch-interface-gt`, Dailymotion `xts84g` (the XMB over a game, firmware 2.41).

* **A disc** is the disc and the title, with no second line for a PS3 game. After 1.9 to 2.0 s
  under the cursor the backdrop comes and **the disc turns into the game's own tile**, all in about
  a quarter of a second.
* **The game whose disc is in is not in the list as well** (ours: a real console has either the
  disc or the download). Remove Disc brings it back.
* **The XMB over a game** opens on **Quit Game**: the circle with the two strokes (`tex_quit`), the
  game's title on the second line. The disc is under it.
* The game behind is dimmed to about a fifth (110 of 255 becomes 29, over a black of 12). No wave.
  Bottom right it says how to go back (`msg_help_back_to_game`, "Back to Game Screen").
* Choosing something else to run asks first, in the words of `msg_need_quit_game_to_operate_ask`.
* **Not found on film:** what quitting looks like. `explore_category_game` has no question for the
  row itself, only the PS button's own menu does (`impose_plugin`), so the row does not ask. Black,
  the game closed behind it, and the column again is **ours**, as is the question after 12 s when a
  game does not close.

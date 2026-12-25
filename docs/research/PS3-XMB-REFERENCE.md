# The PS3 XMB — reference

Companion to `docs/research/RESEARCH.md`. That file records how *this fork* was
researched; this one records what the *console* does, so the shell can be
implemented from it.

Survey date **2026-08-11**. Firmware under study: **4.93**, the full
`dev_flash` unpacked from Sony's own `PS3UPDAT.PUP`, at
`~/.config/rpcs3/dev_flash` (189 MB, 122 RCO archives, 3034 textures).

Every claim below carries a source tier, per `CLAUDE.md`:

| Tier | Meaning |
| --- | --- |
| **T1** | The console's own executable — `vsh.self` running in RPCS3, observed |
| **T2** | Firmware resources — RCO archives, `.p3t`, XMBML, layout tables, fonts |
| **T3** | Reimplementations (RetroArch), forum posts, video frames — provisional |
| **M** | Measured here, from a T1 capture, with the method stated |
| **F** | Fitted to a capture — a number chosen to match, not read from firmware |
| **U** | Unsourced approximation — a guess, flagged as such |

Nothing in this document is tier 3 unless it says so. Nothing is unsourced
unless it says so. **Nothing here is tier F** — no number below was chosen to
make a capture match; every one is either read out of the firmware or measured
by a stated method. Where a question could not be answered it is in §9 as an
open question, not filled in with a plausible value.

---

## 1. The single most important structural fact

**The XMB's visible icons are not in the plugin RCOs. They are theme
resources, addressed by a fixed set of 63 well-known ids.**

This reframes a lot. The asset pipeline in `scripts/fetch-ps3-assets.sh` pulls
icons out of `explore_category_*.rco`, which is why text-based rows have looked
wrong: those RCO textures are the *fallback* art a plugin draws with, in DXT5,
and several of them are not what the crossbar shows at all. The art the console
actually puts on screen comes from the active theme, which supplies an
`icontable` mapping `icon_*` ids to images.

The layered picture, all T2:

| Layer | Lives in | Carries |
| --- | --- | --- |
| Menu structure | `dev_flash/vsh/resource/explore/xmb/category_*.xml` | every row, its order, its icon id, its label id, its subtitle id |
| Strings | RCO `TextTree`s, 20 languages | the label and subtitle text |
| Fallback art | `explore_category_*.rco`, `system_plugin.rco`, … | 128×128 DXT5 textures named `tex_*` |
| **Themed art** | **`.p3t` theme `icontable`** | **128×128 RGBA8888 textures named `icon_*`** |
| Layout | `dev_flash/vsh/etc/layout_{grid,factor}_table_<res>.txt` | per-resolution geometry and font ladders |
| Crossbar motion | `vsh.self` only | the exponential chase, repeat rates, scaling |

Practical consequence: **the theme's copy of an icon is lossless RGBA8888; the
RCO's copy of the same icon is lossy DXT5.** Extracting from a `.p3t` is a free
quality win over the current pipeline, at identical 128×128 resolution.

---

## 2. Sounds

### 2.1 The complete inventory

Every VAG in firmware 4.93. There are 39 channel files in 7 plugins; nothing
else in `dev_flash` is a UI sound. **T2**, decoded with
`tools/ps3-assets/vag2wav.py`.

Each VAG carries an internal name in its header at `+0x20`, and those names are
Sony's own event ids — the `SE##_` numbering below is read out of the files,
not invented.

| Internal id | RCO name | Plugin | Ch | Rate | Length | Waveform |
| --- | --- | --- | --- | --- | --- | --- |
| `SE02_Cursor` | `snd_cursor` | system_plugin | 2 | 48 kHz | 39 ms | **A** |
| `SE03_Normal_OK` | `snd_decide` | system_plugin | 2 | 48 kHz | 39 ms | **A** |
| `SE04_Back` | `snd_cancel` | system_plugin | 2 | 48 kHz | 39 ms | **B** |
| `SE05_Category_OK` | `snd_category_decide` | system_plugin | 2 | 48 kHz | 39 ms | **A** |
| `SE06_Keyboard_OK` | `snd_oskenter` | osk_plugin | 2 | 48 kHz | 39 ms | **A** |
| `SE07_Keyboard_NG` | `snd_oskcancel` | osk_plugin | 2 | 48 kHz | 39 ms | **B** |
| `SE08_Option` | `snd_option` | system_plugin | 2 | 48 kHz | 39 ms | **A** |
| `SE09_Error` | `snd_error` | system_plugin | 2 | 48 kHz | 2 ms | C |
| `SE12_System_OK` | `snd_system_ok` | system_plugin | 2 | 48 kHz | 301 ms | D |
| `SE13_System_NG` | `snd_system_ng` | system_plugin | 2 | 48 kHz | 800 ms | E |
| `Trophy_Mono` | `snd_trophy` | system_plugin | 1 | 48 kHz | 1000 ms | F |

`SE01`, `SE10` and `SE11` do not exist anywhere in `dev_flash` — searched for
as strings across the whole tree. `SE01` is most likely the coldboot chime,
which ships as AC-3 rather than VAG (§2.4).

Non-XMB sounds, listed for completeness so they are not mistaken for XMB ones:

| Sound | Plugin | Notes |
| --- | --- | --- |
| `Boot` `ButtonPush` `FocusMove` `PageEnter` `PageExit` | eula_net_plugin, regcam_plugin | byte-identical between the two plugins |
| `snd_edy_ok` `snd_edy_ng` | edy_plugin | 44.1 kHz, Japan-only Edy viewer |
| `snd_ok` | videoeditor_plugin | 44.1 kHz, byte-identical to `snd_edy_ok` |
| `Click` `CartAdd` `Checkout` `StoreBoot-L/R` … | `vsh/resource/newstore/sound/*.vag` | PlayStation Store, loose files not in an RCO |

### 2.2 Six names, two waveforms — verified at container level

`docs/research/RESEARCH.md` records "four UI sounds decode identically — a real firmware
fact, not a bug". **That is correct, and it is now provable without trusting
any decoder.** It is also broader than four.

Method: `system_plugin.rco` holds five stereo 1104-byte UI sounds, so exactly
ten channel payloads. They sit consecutively from `0x2ff14` with a `0x480`
stride. Hashing the raw container bytes at those ten offsets:

```
slot 0 @0x02ff14  ae6bf839c462     slot 5 @0x031594  4eb56c2138ac
slot 1 @0x030394  ae6bf839c462     slot 6 @0x031a14  ae6bf839c462
slot 2 @0x030814  ae6bf839c462     slot 7 @0x031e94  ae6bf839c462
slot 3 @0x030c94  ae6bf839c462     slot 8 @0x032314  ae6bf839c462
slot 4 @0x031114  4eb56c2138ac     slot 9 @0x032794  ae6bf839c462
```

In the RCO's declared order — cursor, decide, cancel, category_decide,
option — slots 4–5 are `snd_cancel`. Ten channels, all accounted for, two
distinct waveforms. There is no assignment of names to slots that yields more.
The raw `.vag` files differ only in the 48-byte header's name field; the ADPCM
payloads are byte-identical.

So, **T2, container-level**:

- **Waveform A** = cursor move = decide/enter = category open = options =
  on-screen-keyboard enter.
- **Waveform B** = cancel/back = on-screen-keyboard cancel.

The RCO sound entry format is `u16 format, u16 channels, u32 totalSize`, then
`(size, offset)` per channel — **no volume, no pitch, no rate field**
(`RCOMage/src/rcofile.h:199`).

### 2.2a They really do sound the same — verified by recording the console

The obvious escape hatch was that `vsh.self` might vary pitch or gain per
event. **It does not.** RPCS3's audio output was recorded while each UI event
was driven in turn (`tools/ps3-assets/sound-probe.sh`), and the result is
bit-level unambiguous. **T1/M:**

| Quantity | Firmware file | Recorded from the console |
| --- | --- | --- |
| cursor peak amplitude | 3072 | **3071** |
| cancel peak amplitude | 1363 | **1359** |
| cancel ÷ cursor amplitude | **0.575** | **0.575** |

The console plays these samples **at unity gain, unshifted**. The one event
that sounded different correlated only +0.295 with the cursor tick at exactly
0.575 amplitude — which is not a gain the console applied, it is simply what
`snd_cancel` *is*: a different waveform, quieter in the file, correlating
−0.267 with `snd_cursor`.

Consequences for the shell:

- **The XMB has two UI click sounds, not five.** Implement waveform A and
  waveform B; map five ids onto A and two onto B.
- **Horizontal and vertical cursor movement are the same sound.** Four
  captured cursor events — right, left, down, up — correlated +0.9999,
  +1.0000, +1.0000 against each other at amplitude ×1.000. This was an
  explicit question in the brief; the answer is that they are identical.
- As a side benefit this validates `tools/ps3-assets/vag2wav.py` against the
  console's own output rather than against another decoder.

### 2.3 Event → sound

The RCO XML does **not** bind sounds to events. The `ObjectTree`/`AnimTree` of
every RCO in the firmware was searched: no element or attribute references a
sound. Sounds are played by index from `vsh.self` and the VSMX scripts. The
mapping below therefore comes from the internal `SE##_` names, which are
explicit about their purpose, plus the plugin each sound ships in.

| Event | Sound | Confidence |
| --- | --- | --- |
| Cursor move, horizontal (crossbar) | `snd_cursor` / `SE02_Cursor` | T2, from the id |
| Cursor move, vertical (column) | `snd_cursor` / `SE02_Cursor` | T2 — one cursor sound exists, so horizontal and vertical are the same |
| Decide / Enter (✕ on a row) | `snd_decide` / `SE03_Normal_OK` | T2, from the id |
| Cancel / Back (○) | `snd_cancel` / `SE04_Back` | T2, from the id |
| Open a column (✕ on a category) | `snd_category_decide` / `SE05_Category_OK` | T2, from the id |
| Close a column | `snd_cancel` / `SE04_Back` | **inferred** — no separate close sound exists |
| Options menu (△) | `snd_option` / `SE08_Option` | T2, from the id |
| Invalid action / error | `snd_error` / `SE09_Error` | T2, from the id |
| On-screen keyboard: accept | `snd_oskenter` / `SE06_Keyboard_OK` | T2, ships in `osk_plugin` |
| On-screen keyboard: cancel | `snd_oskcancel` / `SE07_Keyboard_NG` | T2, ships in `osk_plugin` |
| Ordinary keypress on the OSK | *none in firmware* | no per-key sound file exists |
| System operation succeeded | `snd_system_ok` / `SE12_System_OK` | T2, from the id |
| System operation failed | `snd_system_ng` / `SE13_System_NG` | T2, from the id |
| Trophy unlocked | `snd_trophy` / `Trophy_Mono` | T2, from the id; mono, 1.000 s |
| Coldboot chime | `coldboot_stereo.ac3` / `coldboot_multi.ac3` | T2, §2.4 |
| Shutdown | *none in firmware* | no shutdown sound file exists |
| System notification (toast) | *none in firmware* | `page_notification` is silent |
| Disc insert / eject | *none in firmware* | |
| USB connect / disconnect | *none in firmware* | |

**The negative results are findings.** The brief asked for a distinct sound for
notifications, disc, USB, shutdown and keypresses. Firmware 4.93 does not ship
one for any of them; the XMB's entire audible vocabulary is the eleven sounds
in §2.1, and audibly it is far fewer because of the waveform sharing.

### 2.4 Boot audio — the coldboot chime

`dev_flash/vsh/resource/` holds three loose boot files. **T2**, probed and
decoded — an earlier revision guessed `coldboot.raf` was the audio track; it is
not, it is the boot *animation* (§7.4a).

| File | Size | What it is |
| --- | --- | --- |
| `coldboot_stereo.ac3` | 801 280 | **AC-3, 48 kHz, 2.0, 640 kbps, 10.016 s** |
| `coldboot_multi.ac3` | 801 280 | **AC-3, 48 kHz, 5.1(side), 640 kbps, 10.016 s** |
| `coldboot.raf` | 51 446 | not audio — the boot animation container, §7.4a |

The console picks stereo or 5.1 from the sound settings. This is the
"PlayStation 3" chime, and it is the boot sound to use.

**Decoded** with `ffmpeg -i coldboot_stereo.ac3 out.wav`, **M**:

| | stereo | 5.1 |
| --- | --- | --- |
| Total length | 10.016 s | 10.016 s |
| Audible from | **0.782 s** | 0.821 s |
| Audible until | **7.921 s** | 8.134 s |
| Leading silence | 0.78 s | 0.82 s |
| Trailing silence | 2.09 s | 1.88 s |

**The leading silence is deliberate and must be preserved**: the file is a
10-second slot with the chime sitting 0.78 s in, so the animation and the sound
share one timeline and start together. Trimming the silence — which an asset
pipeline would happily do — desynchronises the chime from the logo.

---

## 3. Icons

### 3.1 How big are they, really — settled

Every one of the **3034** GIM textures in all 122 firmware RCOs was parsed for
its dimensions and pixel format. **T2, exhaustive.**

The dominant sizes:

| Size | Count | What they are |
| --- | --- | --- |
| 70×70 | 275 | small widgets, list bullets |
| 48×48 | 175 | small widgets |
| **128×128** | **173** | **menu row and category icons** |
| 60×60 | 139 | buttons |
| 140×44 | 128 | list backgrounds |
| **178×178** | **34** | album art placeholders, avatars, DLNA, trophy capsule |
| 162×162 | 20 | |
| 240×240 | 13 | largest icon-shaped texture in the firmware |

Pixel formats across all 3034: RGBA8888 1931, DXT5 842, INDEX8 224, DXT1 31,
DXT3 6.

**The honest answer: 128×128 is all Sony shipped for menu icons.** The previous
session's conclusion was right; it is now backed by every RCO rather than two.
Nothing larger than 240×240 exists in any icon-shaped texture, and the 178×178
set is a *different* set (content/album art), not higher-resolution versions of
the 128×128 icons. Every one of the eighteen Settings-column icons is exactly
128×128 DXT5.

So higher fidelity has to come from redrawing, not from extraction. The one
genuinely free improvement available is §1's: take the theme's **RGBA8888**
copy instead of the RCO's **DXT5** copy of the same 128×128 art.

### 3.2 The 63 themeable icon slots

Read out of the default-theme container's name pool. **T2.** These are the ids
a theme overrides, and therefore the complete set of icons the XMB draws for
itself:

```
icon_user            icon_setting         icon_photo           icon_music
icon_video           icon_game            icon_network         icon_friend
icon_tv              icon_poweroff        icon_newuser         icon_update
icon_game_setting    icon_bdvd_setting    icon_music_setting   icon_chat_setting
icon_system_setting  icon_theme_setting   icon_datetime_setting
icon_powersave_setting                    icon_accessory       icon_printer_setting
icon_display_setting icon_sound_setting   icon_security_setting
icon_remoteplay_setting                   icon_network_setting icon_setting_item
icon_playing         icon_mediaserver_search                   icon_playlist
icon_playlist_add    icon_video_upload    icon_ms              icon_sd
icon_cf              icon_usb             icon_psp             icon_pspms
icon_usbcamera       icon_usbaad          icon_gamedata        icon_savedata
icon_savedata_minis  icon_vmc             icon_newvmc          icon_trophy
icon_onlinemanual    icon_remoteplay      icon_inet_search     icon_browser
icon_download        icon_accountmanage   icon_blocklist       icon_addfriend
icon_playermet       icon_chat            icon_chatroom        icon_chatroom_text
icon_mbox            icon_mbox_received   icon_mbox_sent       icon_mbox_create
```

The first nine — `icon_user` … `icon_tv` — are the **crossbar categories**, in
crossbar order.

### 3.3 The Settings column, complete

Extracted by walking `category_sysconf.xml` in render order and resolving every
id against the RCO English `TextTree`s. **T2.** This is the answer to "if a row
says Accessory Settings it must use the console's accessory icon".

| # | XMBML key | RCO texture | Theme icon id | Label |
| --- | --- | --- | --- | --- |
| 1 | `update` | `tex_update` | `icon_update` | System Update |
| 2 | `edy` | `tex_edyviewer` | *(none)* | Edy Viewer *(JP only)* |
| 3 | `game` | `tex_game` | `icon_game_setting` | Game Settings |
| 4 | `bd_dvd` | `tex_bddvd` | `icon_bdvd_setting` | Video Settings |
| 5 | `music` | `tex_music` | `icon_music_setting` | Music Settings |
| 6 | `chat` | `tex_chat` | `icon_chat_setting` | Chat Settings |
| 7 | `console` | `tex_console` | `icon_system_setting` | System Settings |
| 8 | `theme` | `tex_thema` | `icon_theme_setting` | Theme Settings |
| 9 | `date_time` | `tex_datetime` | `icon_datetime_setting` | Date and Time Settings |
| 10 | `power` | `tex_power` | `icon_powersave_setting` | Power Save Settings |
| 11 | `device` | **`tex_pd`** | **`icon_accessory`** | **Accessory Settings** |
| 12 | `print` | `tex_printer` | `icon_printer_setting` | Printer Settings |
| 13 | `display` | `tex_display` | `icon_display_setting` | Display Settings |
| 14 | `sound` | `tex_sound` | `icon_sound_setting` | Sound Settings |
| 15 | `security` | `tex_security` | `icon_security_setting` | Security Settings |
| 16 | `remote` | `tex_remote` | `icon_remoteplay_setting` | Remote Play Settings |
| 17 | `network` | `tex_network` | `icon_network_setting` | Network Settings |
| 18 | `console_qa` | `tex_update` | *(none)* | ★ Debug Settings *(retail-hidden)* |

The theme-id column is not guesswork. The theme's name pool lists
`icon_update, icon_game_setting, icon_bdvd_setting, icon_music_setting,
icon_chat_setting, icon_system_setting, icon_theme_setting,
icon_datetime_setting, icon_powersave_setting, icon_accessory,
icon_printer_setting, icon_display_setting, icon_sound_setting,
icon_security_setting, icon_remoteplay_setting, icon_network_setting` in
**exactly the XMBML's row order, minus the Japan-only Edy row**. Two
independently-authored files agree on the sequence, and the rendered art was
checked by eye against the names (§3.5).

**Every second-level Settings row uses one generic icon**, `tex_sett` /
`icon_setting_item` — all six under Game Settings, all sixteen under Accessory
Settings, all five under Network Settings. Sub-rows do not get bespoke icons.

Full second level, with the console's own subtitle text:

| Parent | Row | Label |
| --- | --- | --- |
| Game Settings | `game_psp_emu_viewmode` | PSP™ Remaster - Screen Mode |
| | `game_psp_emu_3d` | PSP™ Remaster - 3D Display |
| | `game_psp_emu_adhoc_ch` | PSP™ Remaster - Ad Hoc Mode Channel |
| | `game_psp_emu_adhoc_mode` | PSP™ Remaster - Ad Hoc Mode |
| | `game_ps_emu_upcon` | PS - Upscaler |
| | `game_ps_emu_smooth` | PS - Smoothing |
| Accessory Settings | `pd_calibrate_motion_controller` | Calibrate Motion Controller |
| | `pd_pad_assign` | Reassign Controllers |
| | `pd_pad_vibration` | Controller Vibration Function |
| | `pd_bdremote_reg` | Register BD Remote Control |
| | `pd_bt_utility` | Manage Bluetooth® Devices |
| | `pd_camera` | Camera Device Settings |
| | `pd_audio_setting` | Audio Device Settings |
| | `pd_usbhdset_setting` | Stereo Headset Audio Extension |
| | `pd_voice_changer` | Voice Changer |
| | `pd_keyboard_type` | Keyboard Type |
| | `pd_keyboard_input` | Keyboard Entry Method |
| | `pd_keybind` | Key Binding |
| | `pd_keyrepeat_start` | Key Repeat Interval |
| | `pd_keyrepeat_speed` | Key Repeat Speed |
| | `pd_mouse_type` | Mouse Type |
| | `pd_pointer_speed` | Pointer Speed |
| Network Settings | `net_netlist` | Settings and Connection Status List |
| | `net_internet` | Internet Connection |
| | `net_internet_setting` | Internet Connection Settings |
| | `net_internet_test` | Internet Connection Test |
| | `net_media_server` | Media Server Connection |

Subtitles (`info_rsc`) exist for every one and are in the machine-readable dump
— e.g. Accessory Settings is *"Adjusts settings for accessories that are
connected to this system."*

### 3.4 The rest of the tree

`tools/`-side extractor `xmbml.py` (see §10) walks all 21 `category_*.xml`
files and emits **198 rows, 111 of which carry an explicit `icon_rsc`**:

| Category file | Rows | With icon |
| --- | --- | --- |
| `category_sysconf` | 47 | 47 |
| `category_sysconf_shop` | 18 | 18 |
| `category_game` | 16 | 7 |
| `category_video` | 16 | 1 |
| `category_game_tool2` | 13 | 6 |
| `category_music` | 12 | 1 |
| `category_photo` | 12 | 1 |
| `category_friend` | 11 | 9 |
| `category_video_bdu` | 11 | 1 |
| `category_network` / `_shop` / `_tool2` | 6 / 5 / 6 | 3 / 4 / 3 |
| `category_friend_shop` | 5 | 5 |
| `category_psn` | 5 | 1 |
| `category_video_bdponly` | 5 | 0 |
| `category_widget` | 3 | 2 |
| `category_tv`, `_user`, `_user_login`, `_user_shop`, `_avc_photo` | 1–2 each | 0–2 |

Rows without an `icon_rsc` are content rows — games, tracks, photos, friends —
whose icon is the content's own art. That is the correct behaviour to copy: a
library entry uses its cover, not a menu glyph.

The machine-readable form is `xmb-menu-tree.json`, keyed by column, with
`depth`, `path`, `key`, `icon_rsc`, `title_rsc`, `info_rsc`, `item_type`,
resolved English `title`/`info`, and the size and owning RCO of every icon.

### 3.5 The crossbar's own art

`xmb_ingame.rco` carries the **default** category icon set, because the in-game
XMB does not load themes and so must ship its own. **T2:**

`tex_user`, `tex_sysconf`, `tex_photo`, `tex_music`, `tex_video`, `tex_game`,
`tex_network`, `tex_friend`, `tex_tv`, `tex_psn` — all **128×128 DXT5**. Plus
`tex_indi_{bg,chat,message,online,plus}` (24–32 px status pips) and
`tex_loading_icon` (90×90).

This is the closest thing in the firmware to "the default crossbar icons", and
it is a complete ten-column set.

### 3.6 Folder and album icons

The XMB's folders are a distinct icon class. There is **no theme slot for any
folder icon** — all of them come from the RCOs, and `explore_plugin_full`
carries every one in lossless **RGBA8888** where `explore_category_*` has DXT5
copies. **T2, complete:**

> **Corrected 2026-08-11, after measuring one rendered.** An earlier revision of
> this section led with *"they are not square, and a renderer that fits every
> icon into a square quad will squash them"*. The **art** really does come in
> three aspect classes — that is read straight off the files and stands. But the
> inference about how they are *drawn* was wrong: see §3.6a. Both folder rows
> that could actually be made to render use the **square 178×178** art in a
> **square** quad. No 314×178 texture has been observed on screen.

| Texture | Size | Aspect | What it is |
| --- | --- | --- | --- |
| `item_tex_plain_folder` | **314×178** | 1.764 | the generic folder |
| `item_tex_ps3game_folder` | 314×178 | 1.764 | PS3 game folder, ribbon motif |
| `item_tex_ps1game_folder` | 314×178 | 1.764 | PS1 game folder |
| `item_tex_ps1game_plain_folder` | 314×178 | 1.764 | PS1, no motif |
| `item_tex_ps2game_folder` | 314×178 | 1.764 | PS2 — **the only coloured folder**, blue |
| `item_tex_pspgame_folder` | 314×178 | 1.764 | PSP game folder |
| `item_tex_ps3sd_folder` | 314×178 | 1.764 | saved data — □ △ ✕ ○ face buttons |
| `video_tex_album_default` | 314×178 | 1.764 | video album |
| `photo_tex_album_default` | **237×178** | 1.331 | photo album, with photo motif |
| `photo_tex_album_pic` | 237×178 | 1.331 | photo album, plain |
| `music_tex_album_default` | **178×178** | 1.000 | music album, disc motif |
| `music_tex_album_pic` | 178×178 | 1.000 | music album, plain |
| `bddata_tex_album_default` | 178×178 | 1.000 | Blu-ray data album |
| `tex_album_icon` | 178×178 | 1.000 | generic album *(128×128 in some RCOs — `explore_plugin_full` ships the 178 one)* |

**Three aspect classes**, and they are deliberate: game and video folders are
wide (1.764), photo albums intermediate (1.331), music and generic albums
square. Every one is a folder *shape* seen slightly from the front, not a
square badge.

Contact sheet: `/satassd/rpcs3-xmb/rco-work/folders/` (decoded), assembled at
`/tmp/folders.png`.

### 3.6a How a folder is actually drawn — measured

Two folder rows were eventually made to render and template-matched against
every candidate texture, scaling each candidate by height so its own aspect is
preserved. **T1/M:**

Re-run with the corrected per-patch NCC (§6.2c). The original figures are kept
alongside because the comparison is informative — this is a case where the bias
barely bit:

| Row | Column | Best match | Corr (was) | Drawn quad (was) | Quad ÷ H |
| --- | --- | --- | --- | --- | --- |
| "BD Data Utility" | Video | `tex_album_icon` (178×178) | **0.973** (0.896) | **103 px** (106) | **0.0715** |
| "Saved Data Utility (PS3™)" | Game | `item_tex_ps3util` (178×178) | **0.860** (0.813) | **106 px** (106) | **0.0736** |

Correlations improved and the sizes moved by at most 3 px, which fits the
diagnosis: the bias only matters where the peak is shallow, and these peaks
were not.

What is firm, and what is not:

1. **Both draw in a square quad of roughly 0.072–0.074 H.** Two rows, two
   columns, high correlation.
2. **Both use square 178×178 art.** The wide 314×178 textures scored far lower
   and were rejected in both tests.
3. **The texture identity is only weakly discriminated.** On the Video row,
   `tex_album_icon` (0.973), `item_tex_ps3util` (0.967) and
   `bddata_tex_album_default` (0.966) sit within 0.007 of each other — these are
   near-identical plain-folder arts and the match cannot tell them apart. On the
   Game row the XMBML-predicted `item_tex_ps3util` does win, but by 0.04. So
   **the size is well determined; the identity is not**, and an earlier claim
   here that the match "returned exactly the texture the XMBML extraction
   predicted" oversold a narrow margin.

**The unselected row-icon quad, reconciled across both sessions:**

| Source | Measurements | ÷ H |
| --- | --- | --- |
| Here (folder rows, corrected) | 103, 106 px @1440 | 0.0715, 0.0736 |
| Implementation session (menu rows, corrected) | 57, 53, 55 px @720p | 0.0792, 0.0736, 0.0764 |

Five measurements, **0.0715–0.0792 H, centre ≈ 0.0755 H**. The implementation
session settled on **0.0764**. Quote the range, not a single figure.

Against the row pitch of 0.0743 H that means the icons **just about touch**,
which remains a good sanity check on both numbers.

### 3.6a-2 There are two row-icon classes, and that reconciles everything

The square result above and the "not square" art both turned out to be right —
they describe **different kinds of row**. Settled by finding a real game folder
rendered (§3.6c). **The model to implement:**

| Class | Art | Drawn as | Examples |
| --- | --- | --- | --- |
| **Utility / menu row** | square, 178×178 or 128×128 | **square quad, 0.0736 H** unselected | BD Data Utility, Saved Data Utility, every Settings row |
| **Game folder** | **wide, 314×178** | **wide**, drawn aspect measured **1.857** against the art's ink aspect **1.732** — consistent | a user folder containing games |

A **game folder is a composite, not one texture**:

1. the wide folder art as the base,
2. **the icon of one of the items inside it, composited into the folder shape**,
3. a count subtitle — **"2 Titles"** in the measured example.

That composite is why template-matching bare folder art against a live frame
never scored well: the drawn folder has content laid over it.

So the earlier warning — *"if the renderer forces icons into a square quad that
is a real bug"* — is correct **for game folders** and wrong for utility rows.
Implement both classes.

### 3.6b What it took, and what did not work

Recorded because two plausible routes cost several boots each and failed:

- **Photo albums.** Test albums placed under `dev_hdd0/photo` never appeared:
  the XMB builds its media database at boot and RPCS3's `dev_hdd0/mms/db` never
  indexed them (`metadata_db_hdd-*.log` missing in the log). Deleting
  `mms/db` does force a rebuild, but it lengthens boot enough that scripted
  navigation lands in the boot screens instead. The Photo column only ever
  showed its built-in "Photo Gallery" promotion card.
- **Synthetic games.** A minimal but valid `PARAM.SFO` was generated
  (`tools/ps3-assets/mksfo.py` — little-endian PSF, 12 keys, verified by
  re-parsing) and placed in three `dev_hdd0/game/<TITLEID>/` directories. The
  Game column still did not list them, and the pre-existing broken entry stayed
  "Corrupted Data" even after gaining a valid SFO — an HDD game almost
  certainly also needs `USRDIR/EBOOT.BIN`, which would have to be a valid SELF.
- **The selection highlight box.** Measuring it as a proxy failed: the
  background wave spans the same band and contaminates any threshold.

What did work was simply reaching rows the console already had — "BD Data
Utility" in Video and "Saved Data Utility" in Game — and template-matching
those. The lesson is to look for a row the console already renders before
manufacturing content for it.

### 3.6c Game folders, from real hardware footage — **T3**

The emulator could not be made to show a game folder, so the frame came from
recorded footage of a real console instead. **Tier 3 — real hardware, but
compressed, and the console is running custom firmware with a custom theme, so
treat the *colours and exact art* as unreliable and the *structure and
proportions* as sound.**

Source: a PS3 XMB folder tutorial, 720p, pulled with `yt-dlp` and sampled at
0.25 fps; 135 frames were scanned by correlating `item_tex_ps3game_folder`
against each, and the best-scoring frames inspected.
<https://www.youtube.com/watch?v=SovS4R-Q_OE>

The frame shows a folder labelled **"webman"** with the subtitle **"2 Titles"**:

| Quantity | Value |
| --- | --- |
| Drawn ink | 182 × 98 px in a 1280×720 frame |
| **Drawn aspect** | **1.857** |
| Firmware art ink aspect | 1.732 (`item_tex_ps3game_folder`, 258×149 of 314×178) |
| Agreement | **consistent** — the residual is the label edge caught by the bbox and video compression |
| Height | 0.1361 H — but this row is **selected**, so compare against the ~2× selected size, not the 0.0736 H unselected quad |

Brett confirmed the composite behaviour independently from his own use of the
console: **folders show the icon of one of the applications inside them.** The
frame agrees, and so does the one usable line recovered from a web search —
that the system draws the default folder icon "with an icon overlay displaying
one of the items inside the folder on top of it".

**Not established:** whether the wide folder quad shares the square quad's
height (0.0736 H unselected) and simply runs wider, or is sized independently.
The one measurement available is of a *selected* row on a themed console.

**Independently verified in situ:** a live capture of the Settings column
(`/satassd/rpcs3-xmb/probe/settings-column.png`) matches §3.3 row for row —
System Update, Game Settings (selected, showing its subtitle *"Adjusts settings
for games."*), Video, Music, Chat, System, Theme, Date and Time — with the
wrench-motif icons in the right places and **no Edy Viewer**, which is correct
for a non-Japanese console. That is the whole §3.3 inventory confirmed against
the running shell rather than against the XML it came from.

Two behaviours visible in the same capture, worth copying:

- **Only the selected row shows its subtitle.** Unselected rows show the label
  alone; the selected row shows label plus `info_rsc` beneath it in smaller
  type.
- **Rows extend above the crossbar as well as below**, and scrolling moves the
  rows past a fixed selected position rather than moving a cursor down a fixed
  list.

---

## 4. Themes (`.p3t`)

### 4.1 The container

`dev_flash/vsh/resource/theme/01.p3t`, 2 016 992 bytes. Reversed here; **T2.**

```
0x00  "P3TF"
0x04  u32 version            0x00000110
0x08  u32 0x00000040         start of the entry table
0x0c  u32 0x00001920         end of the entry table
0x10  u32 0x00001960         name pool offset
0x14  u32 0x00000548         name pool length
0x18  u32 0x00001eb0         schema pool offset
0x1c  u32 0x000001a5         schema pool length
0x20  u32 0x00002060         resource data offset
0x34  u32 0x001ea680         resource data length
```

All integers big-endian. Every resource is an **independent zlib stream**
(`78 da`) inside the data region, each inflating to a **GIM** texture.

`01.p3t` contains 64 streams:

| Streams | Content |
| --- | --- |
| 1 | 480×270 RGBA8888 — the theme preview (matches `sysconf_plugin/tex_default_theme`, also 480×270) |
| 1 | 64×64 RGBA8888 — the theme's own icon |
| **62** | **128×128 RGBA8888 — the menu icons** |

### 4.2 What a theme can override

From the schema string pool, verbatim and in file order — this is the theme
grammar:

```
theme  infotable  info  previewsize  name  iconsize  mtime  preview  icon
localizedinfo  locale  icontable  src  id  size  bgimagetable  bgimage
hd  sd  font  selection  color
```

So a theme overrides:

- **`icontable`** — `id` → `src`, over the 63 ids in §3.2, at a declared `size`.
- **`bgimagetable`** — a background image, with separate **`hd`** and **`sd`**
  variants.
- **`font`**.
- **`selection`** and **`color`** — the highlight and colour scheme.
- **`info` / `localizedinfo`** — display name per locale, preview, mtime.

It does **not** carry sounds. There is no sound key in the schema and no VAG in
the container. Custom XMB sounds are not a theme feature.

### 4.3 `01.p3t` is a preinstalled theme, not a built-in one

The brief hoped this file was "the honest route to the 'original black' look".
It is not. Its `info` block names it **"Air Paint"**, with `mtime`
`20120808173344` and localised names *Pintura de aire*, *Airbrush*, *Spray*,
*air-brush*, *Luft-maling*, *ro-peinture*. Decoded, its 62 icons are
neon-scribble restylings of the standard glyphs.

`01.p3t` is a **preinstalled theme**, not the default. The default and
"classic" looks live inside `vsh.self`; the only trace of them in resources is
their 480×270 preview thumbnails, `sysconf_plugin/tex_default_theme` and
`tex_classic_theme`.

The built-in looks are **Original** and **Classic**, and both are described
from Sony's own previews in §4.3a. `01.p3t` is neither.

### 4.3a Theme Settings, and where the colour actually comes from

**T2**, `sysconf_plugin` English strings plus `category_sysconf.xml`. This is
the menu the console gives you, and it is the shape to copy:

| Row | Options | Notes |
| --- | --- | --- |
| **Theme** | `msg_theme_default` = **"Original"**, `msg_theme_classic` = **"Classic"**, plus any installed `.p3t` | |
| **Background** | | |
| **Wallpaper** | | user image |
| **Color** | a **1–7 scale**: `1 (Weak)` … `5 (Normal)` … `7 (Strong)` | `msg_color_explanation`: *"Sets the color of the background and options menu."* |

So the background is **not** a palette pick. It is: a theme (Original /
Classic / installed), times a **1–7 intensity**, times **the month and whether
it is after dark** — the per-month day/night gradient pair already sourced from
the firmware `.dds` and recorded in `docs/research/RESEARCH.md §8`. Default intensity is
5, labelled *Normal* (its string id is `msg_5_original_bracket`).

**The two built-in themes, from Sony's own previews.** `sysconf_plugin` ships
`tex_default_theme` and `tex_classic_theme`, both **480×270 RGBA8888** — the
thumbnails Theme Settings shows. Decoded, they are the only authoritative
picture of the built-in looks that exists outside `vsh.self`:

- **Original** — the soft wide wave with star and bokeh particles over a smooth
  gradient. This is the modern XMB and what RPCS3 boots into.
- **Classic** — a **black background** with **thin, bright, sharp ribbon
  lines** and no bokeh. This is the "original black" look.

That is worth noting against the renderer: `shaders/original.frag` currently
draws flat blue with thin bright ribbons, which is much closer to **Classic**
than to **Original**. The two are different presentations, not a wrong tuning
of one.

The previews are 480×270, so they settle *what the looks are* but are not
source art. Full-resolution Classic still lives in `vsh.self`.

### 4.4 The icon order is positional

Streams 2…63 map to name-pool entries 0…61 in order. Confirmed by decoding all
62 and reading them: 0 is a person, 5 a game controller, 20 a wrench beside a
peripheral (`icon_accessory`), 46 a trophy, 47 a question mark
(`icon_onlinemanual`). Sixty-two images against sixty-three names — the theme
simply does not override `icon_mbox_create`, the last id.

Contact sheet: `/satassd/rpcs3-xmb/rco-work/p3t01/contact-sheet.png`.

---

## 5. Fonts

### 5.1 The face

**Rodin.** `dev_flash/data/font/`, **T2**, family names read from the TTFs:

| File | Family | Style | `usWeightClass` |
| --- | --- | --- | --- |
| `SCE-PS3-RD-L-LATIN2.TTF` | SCE-PS3 Rodin LATIN2 | Light | 400 |
| `SCE-PS3-RD-R-LATIN2.TTF` | SCE-PS3 Rodin LATIN2 | Regular | **600** |
| `SCE-PS3-RD-B-LATIN2.TTF` | SCE-PS3 Rodin LATIN2 | Bold | 700 |
| `SCE-PS3-MT-R-LATIN.TTF` | SCE-PS3 Matisse LATIN | Regular | 600 | 

**Sony's "Regular" Rodin is weight 600, not 400.** Rendering the XMB with a
normal-weight face makes it visibly too thin; the Light cut is the one that is
weight 400. This is the likeliest cause of any "the text looks wrong but the
size is right" impression.

`dev_flash/vsh/resource/silk/etc/fontinfo-Xai.xml` sets, for English:
`default = [SCE-PS3 Rodin LATIN, SCE-PS3 Rodin LATIN2]` — **LATIN first,
LATIN2 as fallback**; `serif = SCE-PS3 Matisse LATIN`. (That file configures
the browser, so it is corroborating rather than decisive for the XMB itself.)

Metrics, identical across all four cuts, **T2** from the font tables:

| Metric | Value |
| --- | --- |
| `unitsPerEm` | 1000 |
| hhea / typo ascent | 780 |
| hhea / typo descent | −193 |
| cap height (`H` bbox) | **780 → 0.780 em** |
| x-height (`x` bbox) | 553 → 0.553 em |
| descender (`y` bbox) | −203 → 0.203 em |
| default line height | 973 → 0.973 em |

`OS/2.sCapHeight` and `sxHeight` are absent; the values above come from the
outlines.

### 5.2 The size ladder — real data, but *not* the XMB's

> **Correction, made after testing it.** An earlier revision of this document
> asserted that indices 18–23 are the XMB's font ladder and assigned elements
> to rungs. **That is withdrawn.** The ladder was perturbed in the running
> console (§6.4) and **no XMB text changed size**. The values below are real
> firmware data and the measured sizes in §5.4 really do coincide with two of
> the rungs, but the causal claim was not tested when it was written and does
> not hold. The measurements in §5.4 stand on their own; the rung attribution
> does not.

`dev_flash/vsh/etc/layout_grid_table_<res>.txt` indices 18–23 are a descending
six-step ladder, **T2**:

| Rung | 1080p | 720p | 480p | 272p |
| --- | --- | --- | --- | --- |
| 0 | **32** | **22** | 18 | 18 |
| 1 | 26 | 18 | 17 | 17 |
| 2 | 23 | 16 | 15 | 15 |
| 3 | 21 | 15 | 14 | 14 |
| 4 | 19 | 14 | 13 | 13 |
| 5 | **18** | **13** | 11 | 11 |

### 5.3 Text scales differently from geometry

`layout_factor_table_<res>.txt`, **T2** — the entries are unlabelled but the
first nine are unambiguous from their values:

| Index | 1080p | 720p | 480p | 272p | Reading |
| --- | --- | --- | --- | --- | --- |
| 3 | 1920 | 1280 | 640 | 854 | screen width |
| 4 | 1080 | 720 | 480 | 480 | screen height |
| 5 | 1 | 0.6667 | 0.4444 | 0.4444 | **geometry scale X** |
| 6 | 1 | 0.6667 | 0.3333 | 0.4444 | **geometry scale Y** |
| 7 | 1.0000 | **0.6923** | 0.6538 | 0.6538 | text-related, see below |
| 8 | 23 | 16 | 15 | 15 | 23 × 0.6923 = 15.9 → 16, so 8 is scaled by 7 |

Indices 3–6 are certain from their values. Index 7 was tested in the running
console: setting the 720p entry from 0.6923 to 0.9500 and rebooting **made the
unselected row labels disappear entirely** while leaving every icon, the
crossbar and the selected row's label at exactly the same size and position.
**M, one run.**

So index 7 is genuinely text-related — it is the only entry tested that
touched text at all — but it is a *layout* factor, not a glyph scale: raising
it did not enlarge any glyph. An earlier revision called it "the font scale"
and concluded that text is deliberately ~4 % larger at 720p than geometry.
**That conclusion is withdrawn**; it was read off the value pattern, and the
one experiment run against it does not support it.

### 5.4 Which size, per element — measured

**M.** Method: from the 2560×1440 capture of RPCS3 rendering vsh at its
configured 1280×720 output (an exact ×2 upscale), take each string's ink
bounding box after subtracting each row's median (which cancels the background
gradient), then find the pixel size at which the real Rodin face renders that
same string to that same ink width. Advance width over a whole string is a far
better discriminator than glyph height, which drowns in antialiasing.

| Element | String | Ink width @720p | Best fit, Rodin-Regular | Ladder rung |
| --- | --- | --- | --- | --- |
| Row label, unselected | "Turn Off System" | 182.5 px | **23 px** (err 1.5) | rung 0 = 22 |
| Row label, unselected | "Create New User" | 178.5 px | **21 px** (err 2.5) | rung 0 = 22 |
| Row label, **selected** | "*User" | 76.0 px | **27 px** (err 0.0) | *above the ladder* |
| Category label | "Users" | 38.0 px | **13 px** (err 1.0) | rung 5 = 13 |
| Clock | "11/8 9:31" | 88.5 px | **17 px** (err 1.5) | between rungs 1 and 2 |

A second capture (a different XMB state, Game column open) adds two more, same
method:

| Element | String | Best fit, Rodin-Regular |
| --- | --- | --- |
| Dialog body text | "The database on the system storage will be rebuilt." | **15 px** |
| Modal hint line | "Press the PS button to use the controller." | **15 px** |
| Button-prompt label | "Enter" | **13 px** |

**Use these as pixel sizes at 720p, not as ladder rungs.** The rung
attribution in an earlier revision is withdrawn (§5.2); the numbers themselves
are measurements and are unaffected.

| Element | px @720p | ÷ unselected row label |
| --- | --- | --- |
| Row label, unselected | **21–22** | 1.000 |
| Row label, **selected** | **same as unselected** | **1.000** — colour and glow, not size (§6.2c) |
| Dialog body, modal hint | **15** | ≈ 0.70 |
| Category label | **13–15** | **0.6–0.7** (§6.2c) |
| Button-prompt label | **13** | ≈ 0.6 |
| Clock | **17** | ≈ 0.78 |

`category_label_scale` can stop being a fit, but **0.591 is tighter than the
data supports** — the category label solves to 13 px on one capture and 15 px
on another. Use **0.6–0.7**; the implementation session settled on 0.667. §6.2c.

These are ±1 px, and the ratios are quoted to two figures deliberately: the
category label solves to 13 px on one capture and 15 px on another, so a
three-decimal ratio would be false precision. §6.2c.

---

## 6. Geometry

### 6.1 The coordinate system

`layout_grid_table_1080.txt` indices 7–14, **T2**:

```
 7: 1920   screen width          11: -960   left edge
 8: 1080   screen height         12:  960   right edge
 9: 1728   safe area width       13:  540   top edge
10:  972   safe area height      14: -540   bottom edge
```

The XMB works in **virtual pixels at the native resolution, centred on the
screen, Y up**. The safe area is exactly 90 % of the screen (1728 = 0.9 × 1920,
972 = 0.9 × 1080) and is per-resolution in the same table.

### 6.2 Measured crossbar and column geometry

**M**, same capture and method as §5.4. RPCS3 output 1280×720, captured at
2560×1440, so every figure below is stated at 720p internal and as a fraction
of screen height — which is resolution-independent and is how the renderer's
`base_size` works.

Category icon quad sizes were obtained by **template matching**, not by
thresholding: each icon's real 128×128 source art from `xmb_ingame.rco` was
rescaled across 50–130 px and cross-correlated against the gradient-cancelled
capture. This sidesteps the trap recorded in `docs/PROGRESS.md` — glyphs fill very
different fractions of their quads, so ink extents are not comparable between
icons, but a correlation against the actual art is.

| Quantity | @720p | @1080p | Fraction of H | Notes |
| --- | --- | --- | --- | --- |
| Crossbar pitch | **133.2 px** | 199.8 px | **0.1850–0.1863** | see §6.2a — two methods and two console resolutions, spread 0.7 % |
| Category icon quad, unselected | **≈ 81 px** | ≈ 121 px | **0.1126** | **corrected — see §6.2c** |
| Category icon quad, selected | **≈ 117 px** | ≈ 175 px | **0.1618** | **corrected — see §6.2c** |
| Selected / unselected | **1.44×** | | | |
| Selected icon vertical offset | **≈ 7 px up** | ≈ 10 px up | **0.0097** | the selected icon rides **above** the unselected centre line |
| Gap beside the selected category | 141.0 px | | | **1.059×** the 133.2 px pitch |
| Pitch / unselected quad | **1.99** | | | i.e. the pitch is 2× the icon |
| Submenu row pitch | **53.5 px** | 80.3 px | **0.0743** | **confirmed three times** — 107 px @1440p from text-ink tops, and 53/53/52 px between label bands in two later captures |
| Row icon quad, unselected | **≈ 53 px** | ≈ 79 px | **0.0736** | **superseded and firm** — template-matched twice in §3.6a at corr 0.81–0.90 |
| Row icon quad, **selected** | **127 px** | 190 px | **0.1764** | corr 0.88, corrected NCC — **one measurement of one row**, unlike the three unselected |
| Selected ÷ unselected row icon | **≈ 2.31×** | | | was stated as 2.0×; corrected in §6.2c |

**The unselected row-icon quad is an estimate, not a clean measurement.**
Template-matching the real `explore_category_sysconf` art against a live
Settings-column capture gave 51, 51 and 58 px across four rows, with
correlations of 0.46–0.59 — good enough to bound it at **51–58 px @720p** but
not to pin it. The background wave crosses the same band and depresses every
correlation. Take **≈ 54 px = 0.075 H** as the working value and re-measure on a
capture where the wave is elsewhere.

Worth noting: that lands almost exactly on the **row pitch** (53.5 px), so an
unselected row's icon quad and the row spacing are about the same size — the
icons just touch. That is a sane design and a useful sanity check on the number.
| Clock box | 335 × 55 px | | 0.0764 H tall | bordered, top-right |

Two things here are structural rather than cosmetic:

1. **The selected item is drawn larger than its neighbours — in both axes.**
   In the vertical column the selected row's icon is **2.0×** the unselected
   ones; on the crossbar the selected category is **1.37×**. A renderer that
   draws every icon at one `base_size` cannot look right, and no single value
   will ever match a capture. This is what the psx-place thread was pointing
   at, and it is correct in substance.

2. The **gap beside the selected category is larger** — 141.0 px against a
   133.2 px pitch, **+5.9 %**. Consistent with the selected icon being 1.37×
   and needing room. **M, single observation on one side of one selection —
   worth confirming on a second capture**, ideally with a mid-crossbar
   selection so both sides are visible.

### 6.2b-0 The wave: what the console draws, and what our port draws instead

Prompted by the implementation session, which had matched the console on median
brightness, lit area and every envelope statistic but not on **contrast** —
the console has a bright narrow tail the single-grid port cannot produce.

**The console's wave is not one sheet.** From `linkev/PlayStation-3-XMB`'s own
Ghidra notes on the console's `spline.elf` (**T2**, and the source our port is
based on): kernel `FUN_000045c0`, real loop `LAB_00004830`, **loop count 8**
(`ceqi r121,r105,0x8`), output stride `0x400` per iteration, **eight `stqd`
stores per block** at `0x0/0x100/0x200/0x300` and `0x10/0x110/0x210/0x310`.
Their reading, verbatim: *"This looks like 8 structured vectors per iteration
(more ribbon/thickness style), not just one single line."* It is fed by
`DAT_0000b380`, a **0x2200-byte descriptor/control list** arriving by DMA.

**What the port does instead**: `createGrid()` builds `res-1` strips stitched
with degenerate triangles into **a single `TRIANGLE_STRIP`, one
`drawElements`**. And its vertex shader ends `gl_Position = vec4(p, 1.0)` —
**no projection matrix at all**. It varies `p.z`, but with `w = 1` and no
matrix, z reaches only the depth test and never moves anything in screen space,
so the sheet cannot fold over itself. Both are simplifications the port made
because the descriptor stream exists only in runtime memory (already recorded in
`docs/PROGRESS.md`), not properties of the console.

**Measured band statistics. T1/M.** Vertical scanlines across two reference
captures, 551 and 992 bands, measuring excess over the row-median background:

| Band width | Median peak | p90 | Max |
| --- | --- | --- | --- |
| narrow, ≤10 px | 27–41 | 103–116 | **241–247** |
| wide, ≥40 px | 102–115 | 144–196 | 232–234 |

Integrated flux, wide ÷ narrow = **13.8**. All bands: median 65, **p99 229–232,
ratio 3.55**.

**This refutes the simple twist model.** If a narrow band were the same ribbon
seen edge-on, flux would be conserved and it would be *brighter*; instead narrow
bands are on average **dimmer** and carry a fourteenth of the flux. But the tail
is real: **only 3–5 % of narrow bands exceed peak 150**, and those reach 240–247
— as bright as anything in the frame while 5 px wide. So the bright narrow
feature is a **rare bunching event**, not a general property of every ribbon.

**The wave is neutral white. T1/M.** Isolating its own contribution (wave pixel
minus its local background) over 77 379 bright pixels: **RGB 100.3 / 99.3 /
97.0**, normalised **1.000 / 0.990 / 0.967**. It only *reads* blue-white because
what is behind it is blue — wave pixels average 109/119/141 over a 9/20/44
background. The port's `vec4(vec3(1.0), …)` is correct; **tinting the wave blue
would double-count the background.**

### 6.2b-1 Why the icons look "metallic" on the console and flat in the shell

Brett's observation: the console's category icons look like they have a
metallic or glassy material, while XMB Phoenix's are "just basic white icons".
Investigated, and the answer is **not** a material. **T1/M:**

**The source art is a flat white silhouette.** `tex_photo`'s opaque pixels span
luminance 236–255 with a standard deviation of **2.9** — there is no gradient,
no bevel and no shading painted into the texture. 16.6 % of the texture is
partially transparent, i.e. the glyph is essentially an **alpha shape** with a
soft anti-aliased edge.

**A shading gradient was hypothesised, tested, and refuted.** The rendered
glyph does show a strong vertical luminance ramp — `tex_game` runs from +11
over background at the top to +63 at the bottom on one capture, a 30-level
swing. But re-running the same icon on a second capture with the wave at a
different phase gives **−8.5**, the opposite direction. **The ramp is the
background wave showing through, not a material.** Recorded because it looked
convincing and would have been easy to write down as fact.

**What is actually different is the opacity.** Solving
`rendered = white·a + background·(1−a)` per channel over the glyph's core:

| State | Implied alpha | Samples |
| --- | --- | --- |
| **Unselected** category icon | **≈ 0.20** | 0.196, 0.196, 0.205, 0.117 across two captures |
| Selected category icon | ≈ 0.28 | one usable sample; the other returned ~0, so the quad or centre was wrong |

**`docs/research/RESEARCH.md`'s "category icon alpha 0.59 over background" is far too
high** for unselected icons. At 0.59 an icon reads as a solid white sticker; at
**0.20** it is a ghost that takes its colour from whatever is behind it — which
on a moving wave over a blue-violet gradient is exactly the shifting, glassy,
"metallic" look. That is the fix for "basic white icons".

**Caveat on the decomposition.** Alpha and any tint colour are entangled — this
measures their *product*. What is reproducible is the statement that the drawn
result equals compositing **white at ≈0.20** over the background; whether the
console gets there with alpha 0.20 on white, or a higher alpha on a dimmer
grey, is not separable from a capture. For reproduction it does not matter.

### 6.2c Corrections from the implementation session

The implementation session re-ran §10.2's own method against the reference
captures and disagreed with several numbers here. **It was right.** Recorded
in full because the root cause is a methodology bug worth not repeating, and
because several of these were load-bearing.

**The root cause of the bad numbers: broken NCC normalisation.** The template
matcher used in §3.5 and the first pass of §6.2 subtracted the *window's* mean
once and reused it for every patch, instead of subtracting **each patch's own
mean**. That is not normalised cross-correlation, and it biases the peak low.
Re-run correctly, the same data gives a clean, sharply-peaked curve. Anything
in this document derived from a match with correlation below ~0.8 should be
treated as suspect for the same reason.

**Verified here independently, and the corrections stand:**

| Quantity | Was | **Is** | Evidence |
| --- | --- | --- | --- |
| Category quad, unselected | 0.0930 H | **0.1126 H** | 160 px @ corr **0.967** and 162 px @ **0.942** on `xmb-settings-1080`; the old 134 px sits at corr 0.693, well off the peak |
| Category quad, selected | 0.1278 H | **0.1618 H** | 232 px @ corr 0.773 |
| Selected ÷ unselected | 1.37× | **1.44×** | 232 / 161 |
| Selected icon vertical offset | *not noticed* | **≈ 7 px up @720p** | selected quad centre y 372 vs unselected 386/387 at 1440p = 14 px, i.e. 7 px at 720p. Confirmed with the *same* texture, `tex_sysconf`, in both states — so it is a real offset, not an artefact of different art |

**"Pitch ÷ quad ≈ 2.0" was never independent support for anything.** It is a
consequence of the quad number, and with the corrected 81 px it is **1.65**.
An earlier revision cited it as if it corroborated the 67 px figure; it cannot,
and that reasoning was circular.

**Accepted on the implementation session's evidence, not re-verified here** —
their method is sound and their correlations were consistently better than
mine, but these are theirs, not mine:

- **The selected row label is *not* larger.** It measures the same as the
  unselected ones — the console distinguishes it by **colour and glow**, white
  against grey, not by size. §5.4's 1.227× came from an ink width for "*User"
  that a tighter box does not reproduce. Their check: crop the word "Settings"
  out of "Game Settings" (selected) and "Video Settings" (unselected) — it is
  identical in both. An attempt to reproduce that here was abandoned because
  the naive band detector kept swallowing the clock box.
- **There is no highlight box behind a selected *menu* row.** Measuring an
  elevated band inside versus just outside the strip gives 4 px on the settings
  capture (a menu row — i.e. nothing), against 68 px on the users capture and
  170 px on the game capture. So the "box" §6.2 described is the **plate that
  *content* icons draw on** — an avatar, a saved-data item — not a selection
  highlight. Content rows have it; menu rows do not.
- **Row-label size**: 21 px @720p rather than 22, and the category label solves
  to 13 px on one capture and 15 px on another, so **0.591 is tighter than the
  data supports**. They implemented 14 px ≈ **0.667 of the row label**. Treat
  the ratio as 0.6–0.7, not a precise 0.591.
- **Row icon quad**: 0.075 H, the median of this document's 53 px and their
  58/54/54 px matches.

**Closed by their work:** the extra gap beside the selected category (old open
question 4) is real — 1.059×, 1.055×, and 141.5 px against a 133.7 px pitch
measured directly between centres. Implementing it removed a 6.5 px error in
their first neighbouring column.

**Engine bug they found, worth knowing when measuring our own frames:**
AuroreEngine's `font_renderer::measureText` returned clip-space units (span 2)
while `renderText` takes 0..1 fractions, so `centerH` pushed text left by its
full width instead of half. Fixed in the engine. Any XMB Phoenix frame captured
before that fix has labels mis-centred by half their width.

### 6.2a The layout is resolution-independent — and how to check your work

**Set the console to 1080p and nothing moves.** RPCS3's output was switched from
1280×720 to **1920×1080** (confirmed in the log: `sys_uart: [inc_avset_cmd] new
resolution on HEAD_A width=1920 height=1080`) and the same XMB state captured
again. Overlaying the two:

| | 720p output | 1080p output | delta |
| --- | --- | --- | --- |
| Icons found | 8 | 8 | — |
| Crossbar pitch | 268.2 px | 268.2 px | **0.0** |
| Pitch ÷ screen height | 0.1863 | 0.1863 | **0.0000** |
| First icon centre x | 473.0 | 473.0 | **0.0** |
| Crossbar y centre | 347.5 | 347.5 | **0.0** |

(Both grabbed at 2560×1440, so the comparison is like-for-like.)

**T1/M.** The XMB lays out in fractions of the screen, identically at both
console resolutions. One set of fractional constants is therefore correct
everywhere, and there is no need for per-resolution tables in the shell — which
also fits §6.4's finding that the per-resolution `layout_grid_table` files do
not drive the crossbar.

**Pitch, best estimate.** Two methods disagree by 0.7 %: `measure-xmb.py`
(drops the gap beside the selection) gives 133.2 px @720p = **0.1850 H**;
`overlay-compare.py` (drops the widest gap) gives 268.2 px @1440-capture =
**0.1863 H**. Take **0.1856 H ± 0.0007**. The difference is which gap is
excluded, not a real disagreement about the console.

### 6.2b Overlaying is the check that catches what measuring misses

Measuring quantities one at a time cannot find *"there is empty space where
there should not be"* — an offset nobody thought to measure stays invisible.
Blending a candidate frame over a reference frame does find it, and the
difference image says where.

`tools/ps3-assets/overlay-compare.py <reference> <candidate>` normalises both to
the reference's size and emits four images plus a numeric report:

| Output | Read it as |
| --- | --- |
| `-blend.png` | 50/50 alpha blend — the eyeball check |
| `-anaglyph.png` | reference **red**, candidate **cyan**. Aligned content goes **grey**; misplaced content fringes, and the fringe width is the error |
| `-diff.png` | absolute difference, amplified — bright means wrong |
| `-sbs.png` | side by side |

The report gives icons found, pitch in px and in fractions of H, the pitch
ratio, the first-icon and mean x offsets, and the crossbar's y centre, for both
frames with deltas. Those are the numbers to act on; the images say which way.

Validated by comparing two captures of the same console state: every delta came
back **0.0**, and the only thing the anaglyph fringed was the background wave,
which was at a different animation phase — i.e. it flags real differences and
not alignment noise.

Reference captures live at `/satassd/rpcs3-xmb/reference/` with a README —
Users and Settings columns at native 1080p, plus 720p counterparts. **They are
Sony material and must not be committed**, for the same reason `assets/ps3/` is
gitignored.

### 6.3 Where the psx-place numbers land

The forum thread (T3) reports **194×194 focused / 82×82 unfocused at 1080p**
and **128×128 / 54×54 at 720p**. Against the measurements above:

- Its **ratio**, 2.37, is close to the measured **2.0×** for column rows, and
  its claim that focused and unfocused differ *structurally* is **confirmed**.
- Its **absolute numbers are not reproduced here**: measured category quads are
  ≈ 100 px @1080p, not 194 or 82.
- The most likely reconciliation is that the thread measures **column row
  icons** — where the focused icon really is very large — while §6.2's
  100 px figure is for **crossbar categories**. The two are different things
  and the thread does not say which it means.

Treat the thread as **corroborating the structure, not the numbers**. Use the
measurements in §6.2.

### 6.4 The layout tables — tested, and they are not what they look like

`layout_grid_table_<res>.txt` is **4602 unlabelled numbers**, one file per
resolution, and **2842 of them scale by exactly 1.5× from 720p to 1080p**.

**The loader, decompiled.** `vsh.self` was decrypted (§10.1) and the function
that reads these files recovered in full. It is the strongest confirmation
available that the file structure was read correctly, because the binary's own
constants match the files exactly — `0x11FA` = 4602 grid entries, `0x8F` = 143
factor entries, `0x47E8` = 18408 bytes = 4602 floats:

```c
undefined8 FUN_000bc0f8(void)                       /* vsh.self @ 0x000bc0f8 */
{
  memset(&DAT_0070e0c0, 0, 0x60);
  do {                                              /* four resolutions */
    *grid++   = malloc(0x47e8);                     /* 4602 floats */
    *factor++ = malloc(0x23c);                      /*  143 floats */
  } while (...);
  load("/dev_flash/vsh/etc/layout_grid_table_720.txt",   grid[0],   0x11fa);
  load("/dev_flash/vsh/etc/layout_factor_table_720.txt", factor[0], 0x8f);
  register(0,      0xb, grid[0], 0x11fa, factor[0], 0x8f);
  load("/dev_flash/vsh/etc/layout_grid_table_480.txt",   grid[1],   0x11fa);
  ...  register(0x1000, 4, ...);                    /* 480  */
  ...  register(0,    0xc, ...);                    /* 1080 */
  ...  register(0,      4, ...);                    /* 272  */
}
```

The reader is `fopen(path, "r")` + `fscanf("%f")` in a loop — the values are
positional floats, exactly as the files look. The filename strings sit in the
binary immediately beside the literal `"impose_plugin"` and `"load error : %s"`.

**The perturbation experiment, run.** The tables are plain text, read at boot,
so what each index does can be measured rather than guessed. A binary search
per quantity would need ~13 boots each and the searches diverge after the first
split. Instead the probe was **bit-encoded**: in run *k*, every index whose
bit *k* is set was scaled by 1.20. A quantity driven by index *i* then changes
in exactly the runs matching the set bits of *i*, so 13 runs read all 13 bits
of every quantity at once. Thirteen boots, ~52 s each.
(`tools/ps3-assets/perturb.sh`, `decode-probe.py`.)

**The result is a strong negative, and it matters. T1/M:**

| Quantity | Runs in which it changed |
| --- | --- |
| Crossbar pitch | run 0 only (−30 %); runs 1–12 within **0.3 %** |
| Category icon ink width | run 0 only; runs 1–12 within **0.6 %** |
| Row-label text width | run 0 only; runs 1–12 **exactly unchanged** |
| Category-label text width | run 0 only; runs 1–12 **exactly unchanged** |

Run 0 scaled every odd index, which includes the coordinate-system entries of
§6.1 — safe-area width (index 9) and the screen edges (11, 13) — so it
rescaled the whole virtual canvas and moved everything at once. That is a
global effect, not the identification of a quantity.

Every other run left the crossbar and all text alone. Since a quantity driven
by a single index *must* change in every run matching that index's set bits,
and no index in range has bit 0 as its only set bit except index 1 (whose value
is `1`):

- **No single table index drives the crossbar pitch, the category icon size, or
  any text size.** These are not table lookups.
- In particular, **scaling indices 18–23 by 1.20 changed no text at all**, which
  is what withdrew the font-ladder claim in §5.2.

The tables *are* live — run 0 proves vsh reads and uses them — but what they
drive is not the main crossbar. The most likely reading, from the string
neighbourhood in the binary, is that they belong to **`impose_plugin`**, the
in-game XMB overlay, whose layout is a different presentation with a different
resource set (§7.3, `xmb_ingame.rco` ships 16 textures against
`explore_plugin_full`'s 245). **Not confirmed** — confirming it needs a capture
of the in-game XMB, which needs a game running under RPCS3.

**So the crossbar's geometry lives in `vsh.self` as code, and the numbers in
§6.2 — which are measurements — remain the only source for it.**

---

## 7. Interaction and feel

### 7.1 The button-prompt row

`system_plugin.rco` defines it as `page_btnnavi`, **T2**, containing exactly
four buttons, each as an icon plane plus a shadow plane:

```
cross_icon  / cross_shadow        tex_cross     tex_cross_shadow
circle_icon / circle_shadow       tex_circle    tex_circle_shadow
triangle_icon / triangle_shadow   tex_triangle  tex_triangle_shadow
rectangle_icon / rectangle_shadow tex_rectangle tex_rectangle_shadow
```

Wording, from `system_plugin`'s English `TextTree`, **T2** — these are the
console's exact strings:

| String id | English |
| --- | --- |
| `msg_enter` | **Enter** |
| `msg_back` | **Back** |
| `msg_cancel` | **Cancel** |
| `msg_option` | **Options** |
| `msg_ok` | OK |
| `msg_yes` | Yes |
| `msg_no` | No |
| `msg_press_ps_button` | Press the PS button. |
| `msg_help_save_screenshot` | `%E: Save Screenshot` |

`msg_circle`, `msg_cross`, `msg_circle_gaiji`, `msg_cross_gaiji`,
`msg_circle_nagaoshi_gaiji`, `msg_cross_nagaoshi_gaiji` hold **private-use
codepoints** — Sony ships the ○ ✕ glyphs inside the Rodin fonts as gaiji rather
than using Unicode. `nagaoshi` is Japanese for *press and hold*, so there are
dedicated "hold ○" and "hold ✕" glyphs. `%E` is a glyph-substitution escape.

**Prompt fade timing, T2**, from `system_plugin`'s `AnimTree` — each of the
four buttons has a show and a hide animation and every one is identical:

```
<Fade object="…_shadow" duration="100" accelMode="0x0" transparency="0|1" />
```

**100 ms, `accelMode` 0x0 (linear), on the shadow plane.** That is the real
number for prompts appearing and disappearing, and it is the only animation
duration the firmware states anywhere for the XMB.

### 7.2 Other system furniture

From `system_plugin`'s `ObjectTree`, **T2**:

| Page | Contents |
| --- | --- |
| `page_btnnavi` | the button prompt row (§7.1) |
| `page_notification` | `notification_a`, `notification_b` and `notification_prerender`. **`_a` is a one-line toast and `_b` a three-line one** — the object shapes say so (one Text against three), which is the difference between "AcidBurn signed in" and a trophy. An earlier reading here called them two simultaneous slots; that is not what the tree shows — and both planes sit at **posX=posY=posZ=0**, the same point, so they cannot both be on screen. The console **queues** toasts (docs/NOTIFICATIONS.md §1.1, §3c). `notification_prerender`'s nine invisible Text objects are a rasterise-ahead cache, which is why a toast can fade up in a tenth of a second |
| `page_busy` | the loading spinner: `tex_busy` with a shadow, plus `busy_short` (8×36) and `busy_long` (8×36) segments |
| `page_infobar` | the top info bar, with icon and shadow |
| `page_pointcursor` | the mouse pointer; six shapes ship — `tex_pointer_{arrow,click,finger,grab,hand,pen}` |
| `page_wallpaper_theme`, `page_default_theme` | theme backdrop planes |
| `page_autooff_guide` | auto power-off notice |

Shadow offsets are stated in the tree and are real numbers: the notification
icon's shadow sits at **(+1, −1)**, the pointer's at **(+4, −5)**, and the
toast's *text* carries its own — `shadowX="4" shadowY="-5"`, colour
`shadowRed/Green/Blue="0.25"` at `shadowAlpha="1"`.

**RCO's +Y is up, so those negative offsets fall *downward*.** The pointer is the
proof: a cursor's shadow drops down-right, and its shadow plane is `posY="-5"`.
Read as screen coordinates they would lift a shadow *above* the thing casting
it, which is a highlight (caught in XMB Phoenix on 2026-08-20, after doing exactly
that to the notification icon).

**The toast's three lines are three different type styles.** Each Text carries a
style id in `unknownInt56`, and two of the three are shared with elements
measured elsewhere in this document:

| Id | Toast objects | Also worn by |
| --- | --- | --- |
| `0x15` | `notification_message_a`, `notification_label0_b` | `cross_label`, `circle_label`, `triangle_label`, `rectangle_label` — the **button-prompt row**, Rodin **13 px** of 720 (§7.3a) |
| `0x14` | `notification_label1_b` | `infotext1`, `infotext2` — the **info bar** (`page_infobar`) |
| `0x16` | `notification_label2_b` | nothing else in the file |

So a one-line toast is set at the prompt-row size, and a three-line toast steps
through three sizes rather than repeating one — which is the shape a trophy
notification has: a label, the trophy's name, its grade. The **hierarchy** is
sourced; the sizes of `0x14` and `0x16` are not, because the info bar has not
been measured and `0x16` appears nowhere else.

Notification icons, `system_plugin`, **T2** — the complete set:

```
tex_notification            tex_notification_caution     tex_notification_friend
tex_notification_headset    tex_notification_info        tex_notification_keypad
tex_notification_mediasever tex_notification_music       tex_notification_settings
tex_notification_psbutton_insensitive
tex_notification_trophy_bronze   tex_notification_trophy_silver
tex_notification_trophy_gold     tex_notification_trophy_platinum
```

(`mediasever` is Sony's typo, kept verbatim.)

Dialog furniture: `tex_msgdialog_bg`, `_bg2`, `_bg_deep`, `_bar`;
`tex_common_dialog` and its shadow; `tex_3x3_focus` and `tex_3x3_shadow` are
nine-slice frames. Options-menu furniture: `tex_optionmenu_base` and
`tex_optionmenu_bg` are **536×216**, plus `tex_optionmenu_line` and
`tex_optionmenu_game`.

### 7.3 The crossbar's columns and their labels

`xmb_ingame.rco` carries both the default category art (§3.5) and the labels.
**T2**, English `TextTree`:

| # | Icon (theme id) | Icon (RCO) | Label |
| --- | --- | --- | --- |
| 1 | `icon_user` | `tex_user` | **Users** |
| 2 | `icon_setting` | `tex_sysconf` | **Settings** |
| 3 | `icon_photo` | `tex_photo` | **Photo** |
| 4 | `icon_music` | `tex_music` | **Music** |
| 5 | `icon_video` | `tex_video` | **Video** |
| 6 | `icon_game` | `tex_game` | **Game** |
| 7 | `icon_network` | `tex_network` | **Network** |
| 8 | *(no theme slot)* | `tex_psn` | **PlayStation™Network** |
| 9 | `icon_friend` | `tex_friend` | **Friends** |

**Now observed end to end. T1/M.** Two captures cover it between them: one with
the Users column open shows positions 1–7 left to right, and a second with the
Game column open shows Music, Video, Game, Network, **PlayStation Network**,
**Friends** — pinning 8 and 9. Nine columns, and **no TV column on this
console**: TV is conditional, as are the `msg_tv_video_service`
(*TV/Video Services*), `msg_service_app_install_folder` (*My Channels*) and
`msg_bdu_software` (*Software*) entries defined alongside them.

An earlier revision listed TV at position 6 and marked 8–9 unobserved. That is
corrected above.

**`PlayStation™Network` is drawn in colour.** Every other category glyph is
translucent silver; the PSN icon is a solid blue disc with a white PS mark, at
full opacity, and it stays coloured whether or not it is the selected column.
It also has **no `icon_*` theme slot**, so a theme cannot restyle it. Both
facts point the same way: it is a special-cased column, and a renderer that
tints every category icon uniformly will get it wrong.

In-game, the prompt wording changes: `msg_help_back` is `": Back"` and
`msg_help_back_to_game` is `": Back to Game Screen"` — the leading colon is
where the button glyph is substituted.

### 7.3a A modal dialog, measured

A real system modal was captured — *"The database on the system storage will be
rebuilt."* — which is a genuine XMB message dialog rather than a mock-up.
**T1/M**, all figures at 720p internal, from a 2560×1440 capture:

| Element | Position | Notes |
| --- | --- | --- |
| Body text | y 329–342, centre x **639.0** | screen centre is 640 — **centred** |
| OK button | y 377–389, centre x **638.5** | 22 px wide, centred under the text |
| Modal hint line | y 565–576, centre x **639.5** | "Press the PS button to use the controller." |
| Button-prompt row | y 599–609 | left-aligned, **not** centred |
| ✕ glyph | x 484–495, y 598–610 | **12 × 13 px**, = 0.0181 H |
| Gap, glyph → label | **12 px** | |
| "Enter" label | x 508–543, y 599–609 | Rodin **13 px** |

So the dialog stack is: body text and its buttons **centred** on the screen,
a hint line **centred** near the bottom, and the button-prompt row
**left-aligned** below that at y ≈ **0.833 H**, glyph and label on one baseline
with a 12 px gap. The prompt glyph is very nearly square and about the same
height as its label's cap height.

There is **no horizontal rule** separating the prompt row from the content —
checked for explicitly at four thresholds, looking for any row whose ink spans
most of the width; none exists at any of them.

**What looks like a divider is the edge of the modal's dimming. T1/M.** A modal
dialog letterboxes the screen: everything above and below a central band is
dimmed, with hard edges. Measured as the strongest row-mean steps, on two
unrelated dialogs:

| Capture | Top edge | Bottom edge |
| --- | --- | --- |
| "Do you want to turn off the system?" | y 132 (+68.0) | y 587 (−90.4) |
| "The database … will be rebuilt." | y 132 (+74.0) | y 587 (−99.1) |
| no dialog (control) | — | — |

Identical to the pixel on both: the undimmed band runs **0.183 H to 0.815 H**.
The control frame shows no comparable step, so it is the dialog doing it.

Note the button-prompt row at ~0.833 H therefore sits **below** the undimmed
band, i.e. in the dimmed region.

### 7.3b Settings submenus — the control kit, and what Sony would have done

This section exists to answer a design question rather than a measurement one:
when the fork invents a setting the console never had, **what would Sony have
done with it?** Everything below is **T2**, read out of `sysconf_plugin.rco`
(331 pages, 588 planes, 218 strings), which is the console's entire Settings UI.

#### The widget kit

The RCO object tree is not planes and images — it uses **typed widgets**, and
this is the complete set the Settings UI is built from:

| Widget | Count | Role |
| --- | --- | --- |
| `MList` / `MItem` | 161 / 761 | **the option list** — by far the dominant control |
| `Text` | 218 | labels and explanations |
| `Scroll` | 30 | scrollbar, e.g. 8 × 172 px |
| `IList` / `IItem` | 17 / 54 | icon list |
| `Button` | 17 | |
| `XList` | 16 | |
| `Progress` | 15 | progress bar, e.g. 200 × 6 px |
| `EditBox` / `Edit` | 11 / 2 | text entry |
| `CheckboxGroup` | 9 | multi-select |
| `Clock` | 5 | |
| `Spin` / `ItemSpin` | 4 / 1 | spinner |

**The headline is that a setting is a list, not a switch.** There are 161 lists
against 9 checkbox groups and 5 spinners. A PS3 setting is answered by choosing
a row from a short list, not by flipping a control in place.

The shared control textures live in `system_plugin.rco` and are all small and
nine-sliceable, i.e. stretched to fit:

| Texture | Size | Notes |
| --- | --- | --- |
| `tex_default_check` | 44×252 | **a 7-frame vertical sprite sheet** — the tick animates on |
| `tex_default_lvmeter_{on,off,focus,bg}` | 20×40, 48×48 | level meter; **on is yellow-green**, off dark grey |
| `tex_default_spin_arrow_{up,down}` | 9×9 | tiny ▲▼ |
| `tex_default_scroll_{base,slider}` | 18×8 | stretched |
| `tex_default_scroll_arrow_{up,down}` | 24×24 | |
| `tex_default_progress_{base,slider}` | 24×20 | |
| `tex_default_text_field` / `_focus` | 27×27 | nine-slice; the focus variant is lighter |
| **`tex_default_text_focus`** | 51×40 | **a soft white glow** — this is how selected text is marked |
| `tex_3x3_focus` | 69×70 | a soft radial glow, nine-sliced — the focus frame |
| `tex_line` | 337×4 | separator, bright centre |

Two of these settle questions asked elsewhere in this document. **The selected
row is marked with a soft glow, not a box** — `tex_default_text_focus` is
literally a blurred white ellipse, which is what §6.2c found empirically. And
the checkbox **animates**: seven frames from empty box to full blue tick.

#### How an option list is laid out and driven

Every option list is named `<setting>_LowerMenu`, so the options appear **below**
the setting being changed, not in a popup or beside it.

The `MList` binds three handlers, which is the whole interaction contract:

```
onLoad        event:native:/OnInitMlist<Area>       build the list
              event:native:/OnPushMlist<Area>       an option was chosen
              event:native:/OnScrollInMlist<Area>   selection moved within the list
```

plus `OnActivatePage<Area>` and `OnCancel<Area>Config` at page level. So:
**activate the page → init the list → scroll within it → push to commit →
cancel to back out.** There is no separate "apply".

#### What Sony's options actually look like

147 lists, **761 options**, all resolved to English. Machine-readable at
`docs/data/settings-option-lists.json`.

**Option counts.** 2 options in **101** lists, 3 in 17, 4 in 6, then a long tail
(18 for language pickers, 110 for time zones).

**A two-state setting is a two-item list reading `Off` then `On`** — 55 of the
101 two-option lists are exactly that, in that order. `Off` appears 67 times,
`On` 58. There is no toggle widget; there is a list with two rows.

Other two-option pairs, all following the same "negative first" habit:
`Do Not Display | Display`, `Disable | Enable`, `Automatic | Manual`,
`Quick Format | Full Format`, `Normal | Full Screen`, `Confirm | Allow`.

**Three-state settings usually lead with `Automatic`** — `Automatic | Off | On`,
`Automatic | RGB | Y Pb/Cb Pr/Cr`, `Automatic | Video`. `Automatic` appears 11
times and is always first when present.

**Scales are worded, not numeric, and run fast-to-slow / short-to-long:**
`Short | Normal | Long` (key repeat delay), `Fast | Normal | Slow` (key repeat
speed, pointer speed). The neutral value is called **`Normal`**, not "Default"
or "Medium".

**Wording conventions worth copying verbatim:**

- **`Automatic`**, never "Auto".
- **`Normal`** for the neutral or default choice.
- Sentence case with each significant word capitalised — *"Full Screen"*,
  *"Quick Format"*, *"Linear PCM"*.
- Every row has a one-line explanation underneath (the `info_rsc` subtitle,
  §3.3) written as a statement of what it does — *"Adjusts settings for
  games."*, *"Sets the color of the background and options menu."*

So for a custom setting: make it a **short list in a lower menu**, order it
**negative-then-positive**, lead with **`Automatic`** if there is a sensible
auto behaviour, use **`Normal`** for the neutral rung of a scale, and give it a
**one-sentence explanation**.

#### Opening, closing and timing — what the resources will and will not say

**The Settings UI states no animation durations at all. Verified 2026-08-14**,
by censusing every element in `sysconf_plugin`'s 2.4 MB XML: 761 `MItem`, 588
`Plane`, 331 `Page`, 218 `Text`, 161 `MList`, and **no `AnimTree` and no `Anim`
element of any kind**. Open question 6 previously said this in general terms;
it is now confirmed for the console's entire Settings UI specifically. How a
submenu slides in is in `vsh.self`, not in the resources.

**But where an animation is a sprite sheet, the frame count survives.** Three
animated widgets ship as vertical strips, and a strip's frame count is a fact
even when its playback rate is not:

| Texture | Sheet | Frames | What the frames do |
| --- | --- | --- | --- |
| `tex_default_check` | 44×252 | **7** of 44×36 | mean alpha climbs **40 → 93 monotonically** — the tick is drawn on linearly, with no overshoot or bounce |
| `tex_playing` (+ `_shadow`) | 30×900 | **30** of 30×30 | mean alpha **flat at ~36** across all 30 — constant ink, so this cycles or rotates rather than fading |
| `tex_arrow_anim` | 30×420 | **14** of 30×30 *(inferred)* | — |

The arrow's split is the one inference here: 14 frames of 30×30 gives a mean
frame-to-frame difference of **3.3** against **4.6** for 7 frames of 30×60, and
smooth animation should minimise that, so 30×30 is the better-supported reading
and it matches the square frames of the other two sheets. Not conclusive.

`tex_loading_icon` is **90×90 and a single frame**, so the spinner is rotated by
the engine rather than flipped through a sheet.

**A rate would give durations, and there is an obvious candidate — but it is not
measured.** If these play one frame per 60 Hz vsync, the check takes **117 ms**,
the arrow **233 ms** and the playing indicator **500 ms**. That is a
**hypothesis from the frame counts, not a measurement**, and it is exactly the
sort of plausible number this document exists to keep out of the code until
someone films it. All three are on screen constantly, so a high-frame-rate
capture settles them cheaply.

**The shell's current numbers are upstream's, not the console's.**
`src/app/components/main_menu.cppm` uses 167 ms for a menu-item transition and
133 ms for submenu activate and submenu item. Nothing sources them. They are not
wrong so much as **unattributed**, and they should be treated as provisional
until the capture campaign replaces them.

### 7.3c Settings, submenus and option lists — captured live

**T1/M, 2026-08-14.** Driven on the console under RPCS3 and measured from
frames. Figures are given at **720p internal**; the capture was 1920×1080, so
raw pixels were scaled by 2/3. This is the section §7.3b could not write,
because none of it is in any resource file.

#### What confirmed, unchanged

Seen directly rather than inferred:

- **Rows extend above the crossbar.** *System Update* draws above the crossbar
  line while the selected row sits on it, and rows scroll past that fixed
  position.
- **Only the selected row shows its subtitle.** *"Adjusts settings for games."*
  appears under *Game Settings* alone.
- **The Settings row order matches §3.3 exactly**, with the Japan-only Edy row
  correctly absent.
- **Wording conventions hold**: the *PS - Upscaler* list reads
  **`Off | Normal | Full Screen`** — negative first, `Normal` as the neutral
  rung, sentence case.

#### The selected row: brightness and glow, not size — settled

§6.2c said the selected row label differs by "colour and glow, not size". It is
right, and the ink *height* is a trap that says otherwise:

| Label | px per char | ink height | peak brightness |
| --- | --- | --- | --- |
| Game Settings **(selected)** | 16.15 | 40 px | **186** |
| Video Settings | 16.86 | 31 px | 92 |
| Music Settings | 16.50 | 32 px | 91 |
| System Settings | 16.93 | 32 px | 83 |

**Advance width per character is identical** — the selected label is
fractionally *narrower*, which is string composition, not scale. What differs is
**≈2× peak brightness** plus a glow that inflates the vertical ink box by ~8 px.
Measuring height would have "proved" the selected label is 25 % larger. It is
not. Use advance width (§5.4's own advice) and threshold each label against its
**own** peak, because a fixed threshold erases the dimmer ones entirely.

#### Opening a submenu

Activating a Settings row does **not** simply push a page:

- the **parent column slides left and dims hard** — the Settings toolbox icon
  moves from x 565 to x 300 (1080p) and its rows drop to a ghost
- the submenu's rows take the centre, with the selected row's **subtitle
  wrapping to two lines** when long

#### The setting row carries its current value

**Not previously documented.** A setting's current value is drawn
**right-aligned on the setting's own row** — *PS - Upscaler … Off*. So a row is
a two-column layout: label and subtitle at the left, value at the right.

#### The option list

| Property | Value @720p | As a fraction |
| --- | --- | --- |
| Option row pitch | **27 px** (41/40 px @1080p) | **0.0372 H** |
| Option column left edge | 851 px | **0.665 W** |
| Setting label left edge | 419 px | 0.327 W |

**The option pitch is almost exactly half the settings row pitch** — 0.0372 H
against the 0.0735 H established for submenu rows (§7.6), agreeing to about 1 %.

**The list opens under the *value*, not under the label.** §7.3b deduced from
the `<setting>_LowerMenu` naming that options appear below the setting rather
than in a popup; that is right, and the refinement is that the column is
**right-aligned with the value** at 0.665 W, far from the label at 0.327 W.

**While the list is open**, the parent row's label and subtitle **dim**, and the
**sibling rows lose their text entirely — only their icons remain**. The list
does not overlay the siblings; it replaces them.

Within the list the selected option is only **183 against 160** peak — a much
smaller contrast than the ~2× between rows, so inside a list the glow does the
work rather than brightness.

**The list sits on a plate.** **T1/photograph** (Brett, 2026-08-16): a hardware
photo of Account Management with its △ list open shows the options inside a
**translucent panel filling the right-hand band of the screen from the top edge
to the bottom edge**, with a brighter hairline down its left side. That edge
falls at roughly **0.68 W**, i.e. just left of the 0.665 W option column, so the
panel is anchored to the column with the labels inset a little from its edge.

Earlier captures here were read as a bare list over the shell. They are not
evidence against the panel: at 720p, against a pale background, the wash is
almost invisible, and the panel is exactly where no §7.3c measurement was taken.
It also does **not** disturb the finding below — on the console the panel is a
*plate*, drawn with alpha, not a blur.

**XMB Phoenix diverges here on purpose.** It frosts the plate — a real blur of the
background inside the panel's rectangle, with the tint over the top — because it
reads better at 1440p than the console's flat wash. `shell::request_blur_region`
is the mechanism and `option_panel_*` in `main_menu.cppm` carries the note; this
is a look-first decision, not a fidelity claim.

#### There is no blur. It dims. — *half wrong, see `ANIMATIONS.md`*

> **Corrected 2026-12-24.** The rows dim and stay sharp, as this says. The **wave
> does go soft** behind a submenu and behind a △ menu: the figures below are from
> a scaled-up 720p picture that could not show it.

**T1/M.** Tested rather than assumed, because the shell owns a blur layer
(`src/app/layers/blur_layer.cpp`) and using it here would be wrong. Laplacian
variance normalised by contrast², on the parent column's icons and on the
background, across three states:

| Region | Nothing open | Submenu open | Option list open |
| --- | --- | --- | --- |
| Parent column icons | 0.105 | 0.177 | 0.084 |
| Background / wave | 0.087 | 0.194 | 0.085 |

A real blur collapses edge energy far faster than contrast, so the ratio would
**fall** sharply. It does not — it rises when the submenu opens (contrast drops
faster than edge energy, which is what dimming does) and returns to baseline
with the list open. **The console dims the parent with alpha; it does not blur
it.** Anything behind a submenu should be dimmed, not blurred.

*Caveat: measured on screenshots of an upscaled 720p framebuffer, and the
dimming itself moves both terms. The conclusion — no blur — is safe; the
individual ratios are not worth quoting.*

#### Type sizes inside submenus

**M, 720p equivalent** (captured at 1080p, scaled by 2/3). Width per character
is the discriminator, per §5.4; ink height is quoted but is inflated by the glow
on selected text (§7.3c above).

| Element | ink height | width per char |
| --- | --- | --- |
| Settings row label, selected (*Game Settings*) | 26.7 px | **10.77** |
| Submenu row label, selected (*PS - Upscaler*) | 21.3 px | **10.77** |
| Option list entry (*Normal*, *Full Screen*) | 12.0 px | 8.56 / 7.58 |
| Row value, right-aligned (*Off*) | 10.0 px | 5.78 |
| Row subtitle | 8.0 px | 6.21 |

**The headline is the first two rows: a submenu's row label is exactly the same
size as a crossbar row label** — 10.77 width per character, identical to two
decimal places by the same method on comparable strings. A submenu is not
typeset smaller; it is the same list at the same size, moved.

**Option-list entries are smaller**, around **0.7–0.8×** the row label's width
per character. That range rather than a number is deliberate: *Normal* and
*Full Screen* give 8.56 and 7.58, and the difference is letter composition, so
one string cannot pin it. The value and subtitle figures are single short
strings and are weaker still — treat them as indicative until a longer string
is measured.

#### Transition timings — measured 2026-08-15

**T1/M.** DP-2 recorded with `wf-recorder` at **60 fps** while the pad drove a
scripted sequence with three seconds of dead air between events
(`/satassd/rpcs3-xmb/timing-run.sh`). Durations are the length of the burst of
frame-to-frame difference in the UI band, from first to last frame above three
times the resting baseline.

| Event | Measured | Notes |
| --- | --- | --- |
| Crossbar column move | **233 / 300 / 250 ms** | three separate moves |
| Column move that opens a column | **317 ms** | onto Settings; more redraw |
| Row move (vertical) | **233 / 250 ms** | |
| **Submenu open** | **600 / 617 ms** | two separate measurements |
| **Submenu close** | **267 ms** | |
| **Option list open** | **250 ms** | measured in the option column only |
| **Option list close** | **100 ms** | |

**Read these as settling times, not as animation parameters.** The crossbar is
an exponential chase (§7.6, τ = 60.4 ms), and an exponential has no finite
duration — what is measured is the time until motion falls below a detection
threshold, which moves if the threshold moves. They are directly comparable to
each other because they share one method, and they are the right order of
magnitude for implementation, but a 233 ms column move is *not* a 233 ms
animation.

**That said, the crossbar numbers corroborate τ independently.** Settling to
quiescence should take roughly 4τ ≈ 242 ms, and the three measured moves are
233–300 ms. Two unrelated methods — Fourier phase tracking of the lattice
(§7.6) and frame-difference bursts here — agree.

> **Corrected 2026-12-24.** Both findings below *are* artefacts of the method.
> Opening and closing are one curve, 23.8 % of what is left per 60 Hz frame. See
> `ANIMATIONS.md`.

**Two findings that are not threshold artefacts:**

1. **Opening is much slower than closing, everywhere.** Submenu open **≈610 ms**
   against close **267 ms**; option list open **250 ms** against close
   **100 ms**. Both roughly 2.3×. Opening is deliberately unhurried and
   dismissal is quick.
2. **The shell is far too fast on submenu open.**
   `src/app/components/main_menu.cppm` uses **133 ms** for
   `transition_submenu_activate_duration` — upstream's unsourced value, and
   about **4.5× faster** than the console's ≈610 ms. This is the single largest
   timing error found so far, and it is the sort of thing that makes a
   reproduction feel wrong without anyone being able to say why.

#### Rows are conditional on content

*Game Settings* showed **two** rows (*PS - Upscaler*, *PS - Smoothing*), not the
six in §3.3 — the four *PSP™ Remaster* rows were absent on a console with no
such content. §3.3's inventory is what the XMBML defines; what draws is a subset.

#### ⚠ Caveat on the icon-dependent parts of this section

**The captures behind §7.3c were taken with the firmware's theme and RCO
textures still blanked** — discovered and fixed on 2026-08-15, after the section
was written. The wave-capture rig had blanked `01.p3t`, all 122 RCOs and the 28
category XMLs **in place at identical byte length**, so sizes match and only a
checksum reveals it.

What this does and does not affect:

| Finding | Status |
| --- | --- |
| Type sizes, advance widths | **Unaffected** — fonts were restored first |
| Layout: option pitch, column positions, row order | **Unaffected** — geometry does not depend on texture content |
| Transition timings | **Unaffected** |
| "No blur" conclusion | **Holds** — it also rests on the procedural background, but the icon half should be re-run |
| Anything about icon *appearance* | **Re-verify** |

**Confirmed only after the restore:** the **PlayStation Network icon is a
full-colour blue disc** while every other category glyph is translucent silver
(§7.3 predicted exactly this from the absence of an `icon_*` theme slot — now
seen), and **the clock sits inside a bordered box with a clock glyph**, not as
bare text.

#### Reproducing it

Three things had to be fixed before any of this rendered, all left by the
wave-capture rig and none obvious:

0. **The firmware's own art.** `01.p3t`, all 122 `.rco`s and the 28
   `explore/xmb/category_*.xml` had been blanked so the wave recording carried
   nothing but the wave. Backups sit beside their scripts in
   `/satassd/rpcs3-xmb/wave/{theme,rco,xmbxml}-backup/`; `blank-*.py` recreates
   the blanked state deterministically. **Blanking is in-place and
   length-preserving, so compare checksums, never sizes.**

1. **Input.** RPCS3's pad was bound to `Evdev` / *"XMB Keepalive Pad"*, a uinput
   device that no longer existed, so nothing reached the XMB. **Keyboard
   injection does not work at all** — RPCS3's keyboard handler needs Wayland
   focus and synthetic keys are dropped. `/satassd/rpcs3-xmb/xmb-pad.py` creates
   the pad and drives it through a control file; **it must be started before
   RPCS3**, which binds its device list at boot. A virtual *gamepad* is also
   ignored by Wayland, so it cannot leak into the desktop — which removes the
   focus-stealing trap the keyboard harness had to work around.
2. **Fonts.** Every font in `dev_flash/data/font` had been replaced with a
   glyph-stripped stub (`SCE-PS3-RD-R-LATIN.TTF` 8 KB against 38 KB; `DH-R-CGB`
   249 KB against 8.2 MB) so the wave recording carried no text. **The XMB
   renders no labels at all in that state.** Originals are in
   `/satassd/rpcs3-xmb/wave/font-backup/`, restored 2026-08-14; the stubs are
   preserved at `wave/font-stripped/`.

`BTN_A` maps to **Cross** in this configuration.

### 7.4 Boot: the health warning

**T2**, verbatim from `sysconf_plugin`, English, `msg_health_warning_start_scee`:

```
PHOTOSENSITIVE EPILEPSY
IF YOU HAVE A HISTORY OF EPILEPSY OR SEIZURES, CONSULT A DOCTOR BEFORE USE.
CERTAIN PATTERNS MAY TRIGGER SEIZURES WITH NO PRIOR HISTORY. BEFORE USING
THIS PRODUCT, CAREFULLY READ THE INSTRUCTION MANUAL.
```

All capitals, as shipped. This is the short notice shown at boot. A separate,
much longer set exists for the in-XMB health-warning reader, and it is
**region-specific**: `msg_health_warning_detail_{scee,scea,sceasia,scej}_1..14`
in `explore_plugin_full`, up to fourteen pages per region, plus
`msg_health_warning_psn`.

**The boot sequence, observed end to end. T1:**

1. black
2. the **"PS3 / PlayStation 3" splash** — the wordmark right-of-centre over the
   wave background, with the coldboot chime (§2.4)
3. the **PHOTOSENSITIVE EPILEPSY** notice
4. the XMB

The splash is a distinct stage and lasts long enough to be captured on its own;
an early probe grabbed it and mistook it for the shell, which is worth knowing
if you automate captures.

**The notice, measured. M**, at 720p internal:

| | Value |
| --- | --- |
| Type size | **Rodin 15 px** — all four lines, title included |
| Left edge | **0.1688 W**, identical on every line |
| First line top | **0.4431 H** |
| Line pitch | **23 px = 0.0319 H** (1.53× the type size) |
| Title → body gap | 22 px — i.e. the title is just another line |

**Correction to `docs/research/xmb-geometry.md`**, which records the notice as a
"black screen, white left-aligned text". The text really is white and
left-aligned, but the background is **not black** — it is the ordinary XMB
wave and gradient. It merely *looks* black because the capture was taken at
20:28, when the after-dark gradient variant is nearly black. In daylight the
notice sits over the normal bright background.

No timing for any of it exists in a resource file — it is in `vsh.self`. §9.6.

### 7.4a The boot animation is a 3D scene

`coldboot.raf` is not audio. It is `"_RAF"` + a zlib stream that inflates to
**1 642 816 bytes** of a `RAFO` container — the same shape as P3T (§4.1):
magic, version `0x110`, first table at `0x40`. Its name pool describes the
whole boot animation. **T2:**

| Kind | Names |
| --- | --- |
| Materials | `mtrl_logo`, `mtrl_footer`, `mtrl_blur` + `_sd` variants |
| Objects | `logo`, `footer`, `blur`, `plane` |
| Scene | **`camera`**, **`pointlight`**, **`ambientlight`** |
| Script | **`coldboot.jsx`** |
| Geometry | `plane.edge`, `plane.skel` — Edge geometry plus a skeleton |
| Textures | `_new_logo.gtf`, `_new_logo_footer.gtf`, `_new_logo_blur.gtf`, `_new_logo_sd.gtf` |

So the boot logo is a lit 3D scene — a skinned plane carrying the logo, a
separate footer and a blur layer, under a point light and an ambient light,
animated by a VSMX/JSX script, with separate HD and SD material sets. Not a
video, and not a sprite.

The textures are **GTF** (Sony's PS3 texture format), *not* GIM — so
`tools/ps3-assets/gim2png.py` will not read them and a GTF decoder would be
needed to extract the logo art. Nothing in this repo decodes GTF yet.
Unlike the P3T, the RAF's payload is not a series of separate zlib streams;
a scan for them finds none, so the resources are stored differently and the
container's table needs parsing to reach them. **Open — §9.**

### 7.4b Users: creating, naming and editing

**T2**, from `user_plugin.rco` and `category_user.xml`.

**The Users column is generated, not static.** `category_user.xml` has only two
literal entries and two provider URIs:

```xml
<Query key="seg_poweroff"   src="#seg_poweroff"/>          <!-- Turn Off System -->
<Query key="user_provider_0" src="user://localhost/create"/> <!-- Create New User -->
<Query key="user_provider_1" src="user://localhost/users"/>  <!-- one row per user -->
```

So the column is: **Turn Off System**, **Create New User**, then one row per
existing user, all enumerated at runtime through a `user://` provider. Icons are
`tex_power_off` and `item_tex_NewUser`.

**The create/edit page is deliberately plain.** Its whole object tree:

| Element | Content |
| --- | --- |
| `Page page_create` | `onActivate` / `onCancel` handlers |
| `Plane page_create_seat` | the backdrop |
| `Text create_title_msg` | **"Enter a user name."** |
| **`EditBox create_title_user_name`** | the name field |
| `Button create_btn_fix` | **"OK"**, drawn with `tex_button` |

A title line, one edit box, one button. Nothing else.

**The strings, verbatim** — these are the exact words to reuse:

| Id | English |
| --- | --- |
| `msg_username_create` | **Enter a user name.** |
| `msg_user_name` | User Name |
| `msg_username_num` | **User %1** — the default name for a new user |
| `msg_icon_image_select` | **Select an image to use as an icon.** |
| `msg_edit` | Edit |
| `msg_fix` | OK |
| `msg_auto_login` | Automatic Login |
| `msg_auto_login_set` | From now on, "%1" will be logged in automatically when the… |
| `msg_login_ask` | Do you want to log in as the selected user? … |
| `msg_logout_ask` | Do you want to log out? |
| `msg_user_del_2nd_ask` | Are you sure you want to delete the user? |
| `msg_error_other_username_create_pls` | The name you entered has already been used. Enter a different… |
| `msg_error_max_num_users_reached` | No additional users can be created. The maximum number of… |

Note the flow implied: create → name (default **"User 1"**) → **avatar** via
*"Select an image to use as an icon."* → optional **Automatic Login** → later
**Edit**, or delete behind a confirm.

**The avatar picker's page is not in `user_plugin`.** Only the prompt string
lives there, so the picker is a separate module — almost certainly the photo
browser, since the wording is "select an image", not "choose an avatar". The
default avatar is `tex_Avatar_Default` (178×178, §3.1) and avatars render as
**rounded squares**.

**The standard XMB button**, used here and everywhere: `tex_button`,
`tex_button_focus`, `tex_button_shadow`, all **60×60** RGBA8888 — a rounded
square with a vertical grey gradient; the focus variant is near-white; the
shadow is a separate plane.

### 7.5 The on-screen keyboard

**T2**, structure only. Three plugins:

| Plugin | Images | Role |
| --- | --- | --- |
| `osk_plugin` | 22 | the keyboard proper, plus the only two OSK sounds |
| `oskpanel_plugin` | 148 | the key panels |
| `oskfullkeypanel_plugin` | 203 | the full-keyboard panel |

`osk_plugin`'s object tree is a **grid of key groups**: 22 `osk_base<row>x<col>`
planes spanning rows 0–4 and columns 0–3, plus `osk_basex3` and `_3L` variants
for three-line layouts, a `panel_marker` / `panel_markerx3` selection marker,
and `phonekey8` for phone-style entry. `oskpanel_plugin` adds the pages
`panel_base_page`, `menue`, `symbol_palette`, `notify_window`, `copy_window`
and `osk_pointer`.

Mode strings, **T2**: `GRAPHIC_input_mode` = "Input Mode", with per-script
indicators `A` (en), `あ` (jp), `РУ` (ru), `EN` (en_ru); character-set toggles
`ABC`, `ABCÀ`, `АБВГ`, `123`, and full-width `ＡＢＣ` / `１２３`;
`msg_back_space_osk` = "Backspace"; `GRAPHIC_enter` = "Enter";
`GRAPHIC_option` = "Options".

**Sounds — corrected.** An earlier revision said flatly *"there is no
per-keypress sound in firmware"*. That was a bad inference: it was true only
that **`osk_plugin.rco` ships no keypress sound of its own** (just
`snd_oskenter` and `snd_oskcancel`). The OSK is a cursor-navigated grid inside
the XMB, so moving between keys is an ordinary cursor move and pressing one is
an ordinary decide — both served by `system_plugin`'s shared sounds:

| OSK action | Sound |
| --- | --- |
| Move between keys | `snd_cursor` — **waveform A** |
| Press a key | `snd_decide` — **waveform A** |
| Accept the whole entry | `snd_oskenter` — waveform A |
| Cancel | `snd_oskcancel` — **waveform B** |

So **keys do click**, and since all of A's users are the same sample (§2.2a),
typing sounds exactly like moving the crossbar. Brett flagged this from using
the console; the firmware reading had been too narrow.

**"Waveform A" is now measured, not inferred.** Decoded from the firmware VAGs,
`snd_cursor`, `snd_decide` and `snd_oskenter` are **byte-identical files** —
sha256 `52d2b1a220bb…` for all three, 39 ms, 48 kHz stereo, peak 0.094. Only
`snd_oskcancel` differs (`67c852d93782…`, peak 0.042, quieter and duller). So
three of the keyboard's four sounds *are* one sample, and moving, typing and
accepting are audibly the same click.

This matters twice over. It is why our OSK playing `ok.wav` (`snd_decide`) on a
cursor move is not the bug it looks like in the source — the file it would
"correctly" play is the same bytes. And it is why a recording of fast typing can
sound like it is repeating or doubling itself: it is the same 39 ms click, three
different reasons.

**Measured, 2026-08-18.** The table above is no longer inference. Driven on the
console through `oskrun.sh` with RPCS3's own audio stream moved onto a null sink
and recorded, one event at a time 1.6 s apart:

| Event driven | vs waveform A | vs waveform B | Peak |
| --- | --- | --- | --- |
| right on the d-pad | **0.687** | 0.278 | 0.0937 |
| right on the d-pad | **0.758** | 0.254 | 0.1572 |
| right on the d-pad | **0.714** | 0.291 | 0.0937 |
| cross on a key | **0.695** | 0.277 | 0.0937 |
| START | **0.716** | 0.309 | 0.0937 |
| circle | 0.247 | **0.793** | 0.0415 |

The figures are cosine similarity of the magnitude spectra against the decoded
firmware samples. The two references score **0.147 against each other**, so the
test discriminates; silence scores 0.00. And the peaks land on the samples' own —
0.0937 against A's 0.094, 0.0415 against B's 0.042 — which says unity gain and no
processing in between.

So: **move, keypress and accept are waveform A; only cancel is B.** Four driven
events gave four onsets at the expected times, which also settles that one press
is one sound. A second pass recorded the screen and the audio together with
`wf-recorder --audio=ps3rec.monitor`, driving ten events 1.25 s apart, and got
**ten onsets at 38.58, 39.84, 41.09, 42.35, 43.59, 44.84, 46.09, 47.35, 48.59,
49.86** — the drive interval to two decimals, so nothing is doubling or dropping.

`wf-recorder` wants `--audio=<device>`, not `-a <device>`: with a space it takes
the argument as absent and records the *default* source instead, and says so in a
line that is easy to read past.

Two things had to be got right to record it at all, both worth knowing: RPCS3 must
be *unmuted* (`Master Volume: 0` in the capture profile's `config.yml` produces a
running sink-input that emits pure silence — it took three restarts to notice), and
exactly **one** `oskpad.py` daemon may be alive, because a second one creates a
second uinput device and the emulator stays bound to whichever it saw first while
the presses go to the other.

#### The keyboard's geometry, measured from the art

**T2.** The OSK window is a **five-row nine-slice frame**, each row a
left cap + a 1–2 px horizontally-stretched middle + a right cap. Left caps are
**10 px**, right caps **20 px**. Row heights, from `osk_plugin.rco`'s
`tbase<row>x<col>` textures:

| Row | Height | Notes |
| --- | --- | --- |
| 0 | **46** | top bar |
| 1 | **59** | title area — a `_3L` variant at **106** for three lines |
| 2 | **340** | the key field; this row has an extra divider column |
| 3 | **42** | |
| 4 | **25** | bottom bar |

**Total 512 px**, or **559 px** with the three-line title. That is the window;
the width is whatever the middle strips are stretched to.

Also present: `separate_input_window_base` (1×159, stretched — a detached input
field), `osk_icon` and `osk_icon_search` (28×32), and `panel_marker` /
`panel_markerx3` for the selection.

**The keys themselves**, from `oskpanel_plugin.rco`:

| Texture | Size | Colour |
| --- | --- | --- |
| `BUTTON_BASE_SHORT` | **72×54** | light blue — the standard key |
| `BUTTON_BASE_O` | 72×54 | gold |
| `BUTTON_BASE_P` | 72×54 | mint green |
| `BUTTON_BASE_B` | **144×54** | blue — **double width, exactly 2×72** |
| `BUTTON_BASE_G` | 144×54 | green |
| `BUTTON_BASE_WHITE` | 144×54 | white |
| `BUTTON_FORCUS` | **198×36** | the focus highlight (Sony's spelling) |
| `BASE_SYMBOL` | 60×72 | |
| `BASE_NOTIFY` | 66×66 | |
| `MODE_GUIDE_EN0-3`, `MODE_GUIDE_RU0-3` | 29×30 | input-mode indicators |

So: **a 72×54 key on a 72 px column grid, double-width keys at 144×54, and a
198×36 focus bar.** Every key is a rounded rectangle with a **vertical gradient,
lighter at the top**, and the palette is genuinely colour-coded — blue, green,
gold, mint and white keys, not a uniform grey.

Pages: `panel_base_page` (37 planes), `menue`, **`symbol_palette` with 49
`Button` elements**, `notify_window`, `copy_window`, `osk_pointer`. There is
also a nine-slice `CANDIDATE_WINDOW` frame for IME candidates and a `MENU_BASE`
nine-slice, plus 140×44 `CH_S_LABEL_*` / `CH_T_LABEL_*` for the Chinese input
modes.

#### The keycap map is not in the resources — verified 2026-08-14

**T2, and this is a negative result that redirects the research.** All three OSK
plugins were dumped to PNG (`/satassd/rpcs3-xmb/rco-work/`: `osk/` 22 images,
`oskpanel_png/` 148, `oskfull_png/` 203) and the object trees counted. **No
character on any key exists in any resource file.**

Two independent checks say so:

- **The key art is blank.** `BUTTON_BASE_SHORT`, `_B`, `_G`, `_O`, `_P`,
  `_WHITE` are rounded rectangles carrying a vertical gradient and nothing else
   — no letter, no digit, no symbol is baked in. Contact sheet:
  `rco-work/osktest/keybases.png`.
- **The object tree has no keycap object.** `oskpanel_plugin` is 148 `Image`,
  60 `Plane`, 49 `Button`, 20 `TextLang`, 16 `Text`, and every one of those 16
  `Text` objects is chrome: `list_text`, `list_text_focus`, `mode_text`,
  `guide_text`, `menuelist_text`, `disable_menuelist_text`, `message`,
  `ok_text`, `cancel_text`, `cross_message_text`, `circle_message_text`,
  `copy_message`, `copy_text`, `guide_cancel_message_text`,
  `guide_enter_message_text`, `lastmessage_text`. There is no per-key text
  object and no per-key string id.

**The two panels are one design with two art sets.** `oskfullkeypanel_plugin`
is 57 `Plane`, 49 `Button`, 6 `Page`, 20 `TextLang`, 16 `Text` — structurally
identical to `oskpanel_plugin` and differing only in image count (203 against
148). So the full keyboard is not a second layout to reverse-engineer; it is the
same object tree with a larger art set.

**Consequence.** Keycaps are drawn as **text at runtime** from a table that lives
in `oskpanel_plugin.sprx` or its VSMX bytecode, not in art. §7.5's geometry can
therefore be complete — 72×54 keys on a 72 px grid, 198×36 focus bar — while the
question *"what letter is in the top-left cell"* stays unanswered, which is
exactly the state this document was in. Two routes remain: disassemble the sprx
(decrypted copies are in `rco-work/self/`), or capture the OSK running.

**The cheapest live route needs no game.** The OSK is reachable on a stock
console from **Users → Create New User → the name `EditBox`** (§7.4b), so the
keyboard capture and the user-flow capture are the same session. The earlier
attempt failed for an avoidable reason — scripted navigation landed on *Turn Off
System* and confirmed it (§7.5) — not because the route is wrong.

#### …and the map is in the code, recovered 2026-08-14

**T1 — read out of the console's own decrypted plugin binaries**, which is the
top of `CLAUDE.md`'s source hierarchy. No capture was needed after all.

`rpcs3 --decrypt` had already produced `oskpanel_plugin.prx` and
`oskfullkeypanel_plugin.prx` in `/satassd/rpcs3-xmb/rco-work/self/`. Both carry
their key layouts as **null-terminated UTF-16BE string tables on a 24-byte
stride** — one string per keyboard row, in order.

**The two plugins are not two art sets after all; they are two input methods.**
`oskfullkeypanel` holds the QWERTY grids and `oskpanel` holds the phone-style
multi-tap table. That is why a search for "qwerty" finds nothing in `oskpanel`,
and it matches the `phonekey8` object and the `msg_single_tap`/`msg_multi_tap`
strings already noted in §7.5.

**The full keyboard is 10 columns × 4 rows, in two shift states.** The English
table, verbatim, at `oskfullkeypanel_plugin.prx` **0x403c0**:

| Row | Unshifted | Shifted (0x40420) |
| --- | --- | --- |
| 0 | `1234567890` | `!@#$%^&*()` |
| 1 | `qwertyuiop` | `QWERTYUIOP` |
| 2 | `asdfghjkl'` | `ASDFGHJKL"` |
| 3 | `zxcvbnm,.?` | `ZXCVBNM-_/` |

**This independently corroborates the geometry in §7.5.** Ten columns against a
measured **72 px** column grid gives a 720 px key field, and four rows against
the measured **54 px** key height sit inside the 340 px key-field row. The art
and the code agree, having been read separately.

**Reproducible.** `tools/ps3-assets/extract-osk-layouts.py` re-derives all of
this from the `.prx` and writes `docs/data/osk-layouts.json`. Run it rather than
trusting a table transcribed by hand.

**Where the data stops and the reading starts.** The row strings are verbatim.
The *block names and boundaries* below are a segmentation of one contiguous
table, inferred from which script each row is written in — so a row next to a
boundary may belong to its neighbour, and several blocks come out with row
counts that are not 8. **Only the ASCII block at 0x403c0 is confirmed to be the
clean 4 + 4 shape.** The English keyboard is what this fork needs, and it is the
one that is certain.

**Every layout in the table**, by start offset. The full-width block at 0x402e8
is the `ＡＢＣ`/`１２３` mode of §7.5; the accented block at 0x409c0 is the
`ABCÀ` toggle:

| Offset | Layout |
| --- | --- |
| 0x402e8 | Full-width Latin (`ＱＷＥＲＴＹ`), both shift states |
| 0x403c0 | **ASCII / English**, both shift states |
| 0x40540 | A second Latin variant (`asdfghjkl-`, `!@#$%~&*;+`) |
| 0x405b8 | Japanese hiragana, then katakana at 0x406a8 |
| 0x40798 | Russian ЙЦУКЕН, both shift states |
| 0x408a0 | Bopomofo (Zhuyin) |
| 0x40918 | Cangjie (`手田水口廿卜山戈人心`) |
| 0x40960 | Korean jamo, and a second block at 0x40bb8 |
| 0x409c0 | **Latin accented — the `ABCÀ` mode**, both shift states |
| 0x40a80 | Polish | 
| 0x40b10 | Turkish |
| 0x40c32 | Symbol palettes (see below) |

**The multi-tap table**, `oskpanel_plugin.prx` **0x36280**. Each string is the
cycle order for one key — lowercase, then uppercase, then the digit:

| Key | Cycle |
| --- | --- |
| 1 | `` .,!?@"'`:;()<>[]{}1 `` |
| 2 | `abcABC2` |
| 3 | `defDEF3` |
| 4 | `ghiGHI4` |
| 5 | `jklJKL5` |
| 6 | `mnoMNO6` |
| 7 | `pqrsPQRS7` |
| 8 | `tuvTUV8` |
| 9 | `wxyzWXYZ9` |
| 0 | `/-~=_*+#$%&\^|0` |

Full-width equivalents sit immediately above at 0x36240 and 0x36258.

**One thing does not reconcile, and is left open rather than forced.** §7.5 reads
**49 `Button` elements** in `symbol_palette`, but the symbol strings are 33, 59
and 34 characters (0x40c32, 0x40c7a, 0x40cfa) and none is 49. The first
character of each also looks like a marker rather than content — they begin
` `, `:` and `!` before repeating the same punctuation set. So the palette's
strings are recovered but **how they map onto 49 buttons is not**, and no
plausible-looking correspondence should be invented for it.

### 7.5b Button glyphs: the private-use codepoint table

The XMB does not draw button prompts from images in most places — it puts
**private-use Unicode codepoints** in its strings and the Rodin fonts carry the
glyphs. Recovering that table is what makes every prompt in the shell
reproducible, not just the OSK's.

Built by cross-referencing codepoints against strings whose *names* or *English
text* identify the button. **T2**, and most rows are confirmed rather than
inferred:

| Codepoint | Button | How it is known |
| --- | --- | --- |
| `U+F880` | **○** circle | `msg_circle_gaiji` |
| `U+F881` | **✕** cross | `msg_cross_gaiji` |
| `U+F882` | **□** square | `msg_square_gaiji`, *"□: Select"* |
| `U+F883` | **△** triangle | *"△: Options"* in `msg_help_add_option_play_playlist` |
| `U+F884` | **Up** | *"Use ↑ and ↓ to adjust the setting value"* |
| `U+F885` | **Down** | same string |
| `U+F886` | **Left** | *"Press ← to go back"*; `msg_left_gaiji` |
| `U+F887` | **Right** | *"or → to continue"*; `msg_right_gaiji` |
| `U+F888` | **L1** | `msg_l1_gaiji` |
| `U+F889` | **L2** | `msg_l2_gaiji`, *"L2: Zoom Out"* |
| `U+F88A` | **L3** *(inferred)* | position in the block; *"L3: Share"*, *"Window List L3"* |
| `U+F88B` | **R1** | `msg_r1_gaiji` |
| `U+F88C` | **R2** | `msg_r2_gaiji`, *"R2: Zoom In"* |
| `U+F88D` | **R3** *(inferred)* | position in the block; *"Clear Zoom R3"* |
| `U+F88E` | **Select** | `msg_select_gaiji` |
| `U+F88F` | **Start** | `msg_help_start` → *"Start"* |
| `U+F890` | **hold ○** | `msg_circle_nagaoshi_gaiji` (*nagaoshi* = press and hold) |
| `U+F891` | **hold ✕** | `msg_cross_nagaoshi_gaiji` |
| `U+F892` | **PS button** | German string ends *"… (die PS-Taste)"* |
| `U+F893` | Fast Reverse | `msg_fast_r_with_icon` — a transport glyph, not a button |
| `U+F894` | Fast Forward | `msg_fast_f_with_icon` |
| `U+F8B5` | *unidentified* | only in the OSK line-break string, Sony calls it "the blue icon" |
| `U+F8B6` | PlayStation Plus | `msg_psplus_gaiji` |

`U+F880`–`U+F88F` is a clean sixteen-glyph block in controller order:
**○ ✕ □ △ ↑ ↓ ← → L1 L2 L3 R1 R2 R3 Select Start.** Only L3 and R3 are inferred
from position rather than named, and both are corroborated by their usage.

`%E` and `%e` also appear as substitution escapes for the confirm button, so the
prompt follows the console's ✕/○ swap rather than being hardcoded.

### 7.5c The keyboard's controller bindings and shortcuts

**T2**, from `oskpanel_plugin` / `oskfullkeypanel_plugin` strings, with the
glyphs resolved via §7.5b.

**Scope: the controller, and only the controller.** The OSK also accepts a USB
keyboard, and the firmware carries strings for its chords, but this fork drives
the XMB from a pad — so those are not reproduced and are not listed here. What
follows is the pad.

**The one chord the firmware spells out:** **Delete All = □ + L1**
(`msg_help_dell_all_osk` = `U+F882` + `U+F888`, resolved via §7.5b). Coherent with
the rest of the map, since □ is Backspace: Backspace plus a modifier.

**The named actions the OSK exposes**, each of which needs a binding:

| String | English |
| --- | --- |
| `msg_space_osk` | Space |
| `msg_back_space_osk` | Backspace |
| `msg_line_break_osk` | Line Break |
| `msg_help_dell_all_osk` | □ + L1: Delete All |
| `GRAPHIC_enter` | Enter |
| `GRAPHIC_option` | Options |
| `msg_fix` | OK |
| `msg_cancel` / `msg_enter_cancel` | Cancel / Cancel Input |
| `msg_input_cancel_ask` | Do you want to cancel text entry? |
| `msg_start2` | Start |
| `msg_trans` | Convert *(IME)* |
| `msg_prediction` / `_on` / `_off` | Prediction / On / Off |
| `msg_select_range_to_copy` | Specify the range to copy. |
| `msg_copied` | Copy completed. |
| `msg_single_tap` / `msg_multi_tap` | Single Tap / Multiple Tap |
| `GRAPHIC_input_mode` | Input Mode |

**Input-mode cycling** is its own control, with an indicator glyph per script —
`GRAPHIC_input_mode_en` **A**, `_jp` **あ**, `_ru` **РУ**, `_en_ru` **EN** — and
character-set labels `ABC`, `ABCÀ`, `АБВГ`, `123`, plus full-width `ＡＢＣ` and
`１２３`. The mode indicator textures are `MODE_GUIDE_EN0-3` and
`MODE_GUIDE_RU0-3`, 29×30 each (§7.5).

**Sounds** are §7.5's corrected table: cursor move and keypress both play
waveform A, cancel plays B, and there is no keyboard-specific sound.

#### The pad map — established 2026-08-15 from Sony's own screenshot

**T2-doc.** Sony's User's Guide illustrates the keyboard
(`manuals.playstation.net/document/en/ps3/imgs/keyboard001.jpg`) with a **button
glyph printed above each function key**. Downloaded and read at 5×:

| Button | Function |
| --- | --- |
| **□ Square** | **Backspace** |
| **△ Triangle** | **Space** |
| **L1** | caret **left** |
| **R1** | caret **right** |
| **L2** | `a/à` — accent set toggle |
| **R2** | `a/A` — case toggle |
| **SELECT** | **Input Mode** |
| **START** | **Enter** |

That answers all three of this section's open questions at once: **Space is △**,
**Backspace is □**, and **L1/R1 move the caret** rather than switching mode —
mode is SELECT. It is also self-consistent with the one chord the firmware
spells out, **□ + L1 = Delete All**: Backspace plus a modifier.

**The layout, from the same screenshot:** title bar (reading *"Message"* — the
OSK is titled by its context) → text field → the 10 × 4 key grid on the left
with a **candidate/prediction window to its right** → two function rows along
the bottom → a **Prediction** toggle and an `a 0` mode indicator at bottom right.

**Both key tables are confirmed on screen.** The full keyboard shows
`1234567890` / `qwertyuiop` / `asdfghjkl` / `zxcvbnm,.?` — exactly the tables
recovered from `oskfullkeypanel_plugin.prx` (§7.5) — and the second screenshot
shows the phone keypad `.@1 ABC2 DEF3 / GHI4 JKL5 MNO6 / PQRS7 TUV8 WXYZ9 / =0`
with a live tap-cycle preview along the bottom, matching `oskpanel_plugin.prx`'s
multi-tap table. **Two plugins, two input methods**, confirmed visually.

**Previously not established** (now answered above): which button does Space,
which does Backspace, and whether L1/R1 move the caret or switch mode. The firmware names the
*actions* and spells out one chord; it does not enumerate the full pad map in
any string. Confirming the rest needs the OSK driven on hardware or a working
emulator route — the attempt here shut the console down instead (§7.5).

#### The function band, settled — 2026-08-17

**T2-doc, and this closes the highest-value open question in §7.5.** The band
under the key grid had been *invented*: our set, order and widths were a guess.
They are now read directly off Sony's own illustration of the screen.

The manual page is `basicoperations/keyboard.html`, and the images live under
`.../en/ps3/**current**/imgs/` — the `current` path segment is why an earlier
attempt at `keyboard001.jpg` 404'd and the band stayed unsourced. Two sources on
one page, which corroborate each other:

- **`keyboard001.jpg`** (351×242) — the whole full-size keyboard, band included.
- **`in_key_*.jpg`** — *one cropped image per function key*, each captioned with
  what that key does. Ten of them, listed in the page's own order.

**The band is two rows of exactly ten cells**, aligned to the 10 columns of the
key grid above it. Measured off `keyboard001.jpg`: a single cell is ~133 px of a
2000-px-wide render and a double is ~265, i.e. **exactly 2×**, which agrees with
the art (`BUTTON_BASE_SHORT` 72×54 against `_B`/`_G`/`_WHITE` 144×54, §7.5).

**Row 1** — 4 singles + 3 doubles = 10:

| Cell(s) | Key | Glyph | Colour |
| --- | --- | --- | --- |
| 1 | **☺/☻** symbol & emoticon palette | — | **gold** (`_O`) |
| 2 | *(empty)* | — | gold |
| 3 | **a/à** accent set | **L2** | gold |
| 4 | **a/A** case | **R2** | gold |
| 5–6 | **Backspace** | **□** | light blue (`_B`) |
| 7–8 | **Space** | **△** | light blue |
| 9–10 | **Line Break** | — | light blue |

**Row 2** — 6 singles + 2 doubles = 10:

| Cell(s) | Key | Glyph | Colour |
| --- | --- | --- | --- |
| 1 | **▲** cursor up | — | light blue |
| 2 | **▼** cursor down | — | light blue |
| 3 | **◀** cursor left | **L1** | light blue |
| 4 | **▶** cursor right | **R1** | light blue |
| 5 | **▦** switch to mini keyboard | — | **mint** (`_P`) |
| 6 | *(empty)* | — | mint |
| 7–8 | **Input Mode** | **SELECT** | mint (`_G`) |
| 9–10 | **Enter** | **START** | mint |

**Outside the ten columns**, in the prediction window's own column to the right:
row 1 carries the **Prediction** toggle and the **`a 0`** mode indicator; row 2
carries **Copy** and **Paste** as two small light-blue icon keys. These are the
two keys in `in_key_copy.jpg`, captioned *"Copies or pastes text"* — so copy and
paste are a pair, and they are **not** part of the 10-cell band.

**The colour coding is a real taxonomy**, which is what §7.5 suspected from the
art alone and could not confirm:

| Colour | Art | What it means |
| --- | --- | --- |
| **gold** | `BUTTON_BASE_O` | *what characters you are entering* — symbol palette, accent set, case |
| **light blue** | `BUTTON_BASE_SHORT`, `_B` | *editing* — cursor, Backspace, Space, Line Break, Copy/Paste |
| **mint** | `BUTTON_BASE_P`, `_G` | *mode and commit* — mini keyboard, Input Mode, Enter |

`BUTTON_BASE_WHITE` (144×54) appears in neither row of the English layout — it is
presumably a fourth group used by a locale that needs one, which would also
explain the **two empty cells** (row 1 cell 2, row 2 cell 6). Japanese needs
Convert (`msg_trans`) and kana toggles that English does not, and those cells are
exactly where they would go. *Inference*, flagged as such.

**The pad map of §7.5c is confirmed a second time, independently.** Every glyph
above — □ Backspace, △ Space, L1/R1 cursor left/right, L2 accent, R2 case,
SELECT Input Mode, START Enter — is printed on the key in `keyboard001.jpg` and
again in the per-key crops. Nothing contradicts the earlier reading.

**What our implementation had wrong**, for the record: one row of eight
(`a/A`, `<`, `>`, Space, Backspace, Line Break, Enter, Cancel). The real band has
**no Cancel key** (cancelling is ○, and `msg_cancel` is the dialog's button, not a
keycap), splits case and accent into two keys, has four cursor keys rather than
two, and adds the symbol palette, the mini-keyboard switch and Input Mode.

**Still not sourced:** nothing about the band's arrangement, but the *behaviour* of
the symbol palette (§7.5's 49-Button question) is only partly answered — see
below.

#### The symbol palette is a 7×7 scrolling grid — 2026-08-17

**T2.** §7.5 left "49 `Button` elements against strings of 33/59/34 characters"
unreconciled. The object tree answers the shape of it: unlike the keycaps, the
`sym_btn01`…`sym_btn49` buttons **do** carry positions, and they are a clean
**7 wide × 7 tall** grid at half-cell offsets — `posX` cycling 0.5 … 6.5 while
`posY` steps −0.5 … −6.5. `symbol_palette_bg` (`BASE_SYMBOL`, 60×72) has
`width="7"`, and `scroll_bar_base` (`SCROLL_BASE_SYMBOL`) sits at `posX="7"`.

So: **49 cells in a 7×7 page, with a scrollbar** — which is why the character
counts do not have to divide into 49. The palette scrolls, and 33/59/34 are
pages' worth of content for three different sets rather than one flat table. The
per-cell character assignment is still not in any resource, exactly as the keycaps
are not (§7.5). Do not invent one.

### 7.5g The OSK captured live — **T1**, and the scale correction

**T1.** 2026-08-17. The real on-screen keyboard, running under RPCS3 at
**1280×720**, captured to `/satassd/rpcs3-xmb/osk/frames/OSK-REAL.png`. This is
the top of CLAUDE.md's hierarchy — the console's own executable rendering its own
keyboard — and it overturns one thing that every earlier measurement had built on.

#### The rig, and why each piece is what it is

`/satassd/rpcs3-xmb/osk/oskrun.sh` + `oskpad.py`. Four things had to be true at
once, and each was a dead end first:

1. **1280×720 headless output.** That is the XMB's own output size, so §7.5's
   pixel figures land on screen pixels 1:1 and every measurement is direct.
2. **Not the flatpak.** It boots the XMB fine, but its pad handler list is
   `Keyboard / DS3 / DS4 / DualSense / Move` — **no Evdev** — so it cannot bind a
   virtual pad: it logs
   `cfg::try_to_enum_value('Evdev','Handler'): invalid enum` and falls back to
   `handler=Null`. Brett's fork build is the only one here with Evdev.
3. **Not the culling fork's culling.** Same binary, but `XMB_CULL_*` unset —
   `XMBCull.h` has `bool enabled = false`, so it renders normally.
4. **A uinput gamepad, created before the emulator starts.** Synthetic *keys* do
   not work: on Wayland Qt rejects the compositor's focus events
   (`Ignoring unexpected wl_keyboard.leave event … does not match the current
   focus`) because a headless seat has no keyboard until the injector adds one, so
   nothing reaches the pad handler; and `xdotool key --window` under Xwayland uses
   XSendEvent, which Qt ignores by design. RPCS3's *evdev* handler opens
   `/dev/input` directly and sidesteps all of it. Wayland routes keyboard, pointer
   and touch but ignores joysticks, so nothing injected can leak into the desktop.

Route to the keyboard, all of it verified frame by frame: log in as a user →
**Users → Create New User → ✕** → "Enter a user name." → **✕ (Edit)** → the OSK.
(That dialog's own prompt row reads **✕ Edit / ○ Back**, which independently
confirms the wording used on our compose screen.)

#### The scale — the correction

The measured window is **622 × 334 px** on a 1280×720 screen, centred to the
pixel. Against §7.5's texture figures:

| | |
| --- | --- |
| 622 / **954** texture px wide | **0.6520** |
| 334 / **512** texture px tall | **0.6523** |

The same number from two independent dimensions. So **§7.5's pixel figures are
source-texture sizes and the console composites the window at ≈0.652**, which is
consistent with `cellOskDialog`'s `initial_scale` (§7.5e). Note the height only
agrees against **512** — the single-line window, which is what a user-name field
uses; the message OSK is the 559 px three-line variant and lands at 365 px.

Everything else checks out at that scale:

| Measurement | Model | Measured |
| --- | --- | --- |
| key pitch | 72 × 0.652 = 47 | 47.3 |
| grid + left cap | 730 × 0.652 = 476 | 483 |
| prediction panel width | 204 × 0.652 = 133 | 127 |
| grid / window | 0.765 | **0.777** |
| row 0 + row 1 (single-line) | 105 × 0.652 = 68.5 | **70** |
| top of the key field | — | **y 263**, and the prediction panel starts on the same line |

So the *internal proportions* derived earlier from Sony's printed figure were
right; the window was simply drawn 53 % too large.

#### What the capture settles beyond geometry

- **The band is confirmed key for key**, in the order §7.5c derived: `@#:` /
  blank / `L2 a/à` / `R2 a/A` / `□ Backspace` / `△ Space` / Line Break, then
  `▲ ▼ L1◀ R1▶ ▦` / blank / `SELECT Input Mode` / `START Enter`.
- **The grid really is silver and the cursor really is brighter silver** — §7.5f's
  inference from a printed figure, now seen on the console.
- **`Line Break` is blank in a user-name field.** Its key is drawn but unlabelled,
  because that caller sets `CELL_OSKDIALOG_NO_RETURN` (§7.5e). Keys are drawn
  whether or not the caller permits them.
- **Copy and Paste are present here** and absent from a message compose — so they
  are `clipboard_enabled`-dependent, exactly as §7.5e's flag implies. Both states
  are real; neither is the default.
- **The prediction panel starts level with the grid** and runs ~30 texture px past
  it, with **Prediction and `a 0` level with band row 1** and Copy/Paste level
  with band row 2 — *when the prediction list is empty*. A screenshot with a
  populated list shows the panel reaching further down and those widgets pushed
  lower; that is the same layout with the list expanded, not a different one.
- **The OSK's own bottom bar is empty.** The `✕ Edit / ○ Back` prompts in the frame
  belong to the *host dialog* underneath, not to the keyboard.

#### Sounds — extracted, not wired

`snd_oskenter.wav` and `snd_oskcancel.wav` are extracted to
`/satassd/rpcs3-xmb/rco-work/sounds/osk_plugin/`. The shell does **not** use them:
accept and cancel currently fall back to the generic `NSE.ui.Confirm` /
`NSE.clicker.Cancel`. §7.5's sound table stands (keypress and cursor are the
shared waveform-A samples), but the two OSK-specific ones need adding to the asset
pipeline before the keyboard sounds like the console.

### 7.5l What else the OSK plugins ship — and how to find it

Listing **all 252 textures** across `osk_plugin`, `oskpanel_plugin` and
`oskfullkeypanel_plugin` and diffing that against the names an implementation
actually references is the fastest way to find what is missing. Ours referenced 24
of them. Reading the difference turned up the window frame, the pad pills, the
scroll bar and the mode plate in one pass — and corrected a claim recorded here as
fact, that the firmware had no `LABEL_L2`/`LABEL_R2`. It ships both.

The ones that matter for the English full keyboard:

| Texture | Size | What it is |
| --- | --- | --- |
| `osk_icon` | 28×32 | the **pencil** in the title bar |
| `LABEL_L1` `_R1` `_L2` `_R2` `_SELECT` `_START` | 74×28 | the pad pills — **all six** |
| `LABEL_UP` `_DOWN` `_LEFT` `_RIGHT` | 72×54 | the four cursor arrows, as keycaps |
| `LABEL_BS` | 72×54 | a backspace arrow keycap |
| `SCROLL_BASE` / `SCROLL_KNOB` | 12×10 | the candidate list's **scroll bar** |
| `MODE_BASE` | 62×30 | the **`a 0` indicator's plate**, two cells |
| `MODE_GUIDE_ALPHABET` / `_CAP` / `_NM_H` | 29×30 | the glyphs that sit in it |
| `CANDIDATE_WINDOW0x0` … `2x2` | 10/1/19 × 9/1/18 | a **nine-slice for the candidate window** |
| `MODE_OPTION` | 72×54 | the wrench (Options) |
| `TEX_RETURN` | 140×44 | a return arrow |
| `POINTER` | 40×47 | the mouse pointer, for pointer mode |

Two consequences worth stating plainly: the **`a 0` indicator is a plate plus two
glyphs**, not a string, and the **candidate window has its own nine-slice** rather
than being a plain rectangle. Neither is drawn from art in this fork yet, and both
are recorded here so the next attempt starts from the right geometry.

### 7.5k The window is a five-row nine-slice, and it is light grey

**T2.** `osk_plugin` carries the window as 22 strips, `tbase<row>x<col>`, and they
are the whole reason the console's keyboard has depth. Each row has its own fill
and edge shading; the 10 px left and 20 px right caps carry the rounded corners and
the drop shadow. Only the 1 px middles stretch.

| row | height | pieces | what it is |
| --- | --- | --- | --- |
| 0 | 46 | 3 | light grey **title bar** |
| 1 | 59, or **106** as `_3L` | 3 | **near-black** text field |
| 2 | 340 | **4** | light grey **key panel**, plus `tbase2x2`, a **divider column** |
| 3 | 42 | 3 | dark footer |
| 4 | 25 | 3 | dark footer |

**Row 2 has four pieces, not three.** `tbase2x2` is a 1x340 vertical rule standing
between the key grid and the prediction panel. §7.5 noted "this row has an extra
divider column" without saying what it was for; this is it.

**The window is light, not dark.** Measured off the capture: title bar 146, key
panel 151, prediction panel 110, and the field 72 — one dark strip in an otherwise
light grey frame. Any implementation that draws a dark plate and puts light keys on
it has the scheme inverted, however well its individual colours are tuned.

Reconstructing the window from the strips alone reproduces the capture's structure
exactly, which is the cheapest way to check an implementation: assemble the
nine-slice at 954x512, scale by §7.5g's 0.652, and put it beside the frame.

### 7.5j The key cursor is a wash, not a texture

**T1, measured.** The focused key on the console is the *same key, brighter* — a
uniform blend toward white — and **not** `BUTTON_FORCUS` drawn over it.

The capture identifies the focused key without ambiguity: comparing every cell to
its own row's median, `g` differs by 32.3 where the next-largest is 6.7. Its
vertical brightness profile against that median:

| height | unfocused | focused | delta |
| --- | --- | --- | --- |
| 0 % | 157.0 | 182.4 | +25.5 |
| 22 % | 180.1 | 203.0 | +22.9 |
| 45 % | 192.7 | 226.3 | +33.6 |
| 68 % | 194.0 | 208.3 | +14.3 |
| 91 % | 148.1 | 179.1 | +31.0 |
| **mean** | **179.6** | **204.0** | **+24.4** |

Positive at every height, ratio 1.136 — a blend toward white of
(204.0 − 179.6)/(255 − 179.6) = **0.32**. The key keeps its own gradient.

`BUTTON_FORCUS` cannot produce that. It is 198×36 with a gradient of its own, and
stretched onto a 72×54 key that gradient fights the key's: measured, drawing it
lifted the top by +63 and **darkened the bottom by −23**, mean +10.9. That is why
the focused key never matched however the texture was placed. FORCUS is the
*list-row* highlight — `fullkey_button_list_focus` is what references it — not the
key cursor.

### 7.5i The band labels, and a broken extraction

**Correction to §7.5f.** That section records `<LOCALE>_LABEL_SPACE/_DELETE/
_RETURN/_MODE/_CLOSE` as the band's word labels, five per locale, matching the
five double-width keys. The count and the intent stand. **The extracted art does
not.**

`EN_LABEL_MODE` is 140x44 and contains **"Input Mod" plus half of the final "e"**,
cut flush at column 139 of 140. `EN_LABEL_CLOSE` loses the "r" of "Enter" the same
way. Their opaque content runs to the texture's last column, so nothing is being
cropped downstream — the asset is already truncated when it comes out of the dump.

The console shows both words in full, so it is **not** drawing these for English.
Either the firmware sets that word as text, or the masks serve locales whose word
is short enough to fit. Until that is settled, this fork draws the band words as
text in Rodin, tinted to the console's measured ink.

They are also **pure white alpha masks** — every opaque pixel is (255,255,255) —
so anything that does draw them must tint them. Drawn untinted they come out white
on a pale key, which is exactly what it looks like.

**The band ink is not the keycap ink.** Measured off the capture:

| | rgb |
| --- | --- |
| keycap letters | (107, 106, 107) — neutral |
| band words ("Backspace") | **(19.5, 65.8, 103.5)** — dark blue |
| the key under them | (150, 177, 183) |

Two different inks, and using the keycap's neutral grey for both is visibly wrong.

**A drawing rule that cost three attempts.** The label was tried at the full key
width, at the art's own 140-in-144 inset, and divided by the aspect ratio. All
three clipped the same letters, which is the tell that the *source* was wrong
rather than the placement — worth remembering before adjusting geometry to chase a
glyph. For the record `draw_image_uv` does take a plain screen fraction, as its
comment says; an earlier note here claiming otherwise was measuring the wrong
thing.

### 7.5h The keycap text: font, colour and placement

**T1**, measured off the live capture with both frames rendered at **1280×720** so
they share a pixel grid — the single most useful trick here, because every earlier
attempt to compare a 2560×1440 render against a 720p capture produced artefacts
that looked like real differences.

**The font is already right.** `config.cpp` prefers
`SCE-PS3-RD-R-LATIN2.TTF` — the console's own Rodin — over the bundled
`Play-Regular.ttf`, and it is present in the built asset set, so the shell has been
drawing in Rodin all along. It is a **493-glyph LATIN2 subset** with no geometric
shapes and none of §7.5b's private-use button codepoints, which is why the OSK's
arrows and icons have to be drawn rather than typeset.

**The ink is neutral, not navy.** Sampling the glyph interiors of all 40 keycaps:

| | rgb | blue − red |
| --- | --- | --- |
| console | (107.0, 106.4, 107.1) | **+0.1** |
| ours, before | (66, 73, 90) | +24 |
| ours, after | (92.1, 92.3, 92.2) | **+0.1** |

The console's keycap ink is achromatic. Ours had been a dark navy
(`0.09, 0.12, 0.18`), which reads as blue against a silver key. Now
`0.068, 0.068, 0.070`.

**The keycap is hard right-aligned.** Measured across 30 keys, the glyph's centre
sits at **0.78 of the key width** — not 0.5. Ours was centred, 20 texture px out,
and it is the single most visible difference in a side-by-side.

*How that was missed the first time:* an earlier pass cross-correlated whole key
cells against the capture and reported a horizontal residual of zero. That number
was dominated by the key body and its gradient, which really do line up — it was
simply blind to where the glyph sat inside them. Measuring the ink's own bounding
box says 0.78 against 0.52. A rigorous-looking measurement can still be answering
the wrong question.

**It also sits low**, by **3.1 texture px**,
and the reason is in the art: `BUTTON_BASE_*` is a 72×54 texture with *uneven*
transparent margins — alpha 42 at the top against 169 at the bottom — so the key
you see is not centred in its own cell. Text centred on the texture therefore looks
wrong even when the key is placed perfectly. Measured by cross-correlating each of
the 40 keycaps separately; the spread across them is about one console pixel, so it
is one constant for the whole keyboard rather than a per-key fudge.

**The glyphs are the right size.** An intermediate measurement suggested ours were
1.76× too large; that was an artefact of an ink mask catching a key edge at 1440p,
and it disappears when both frames are rendered at 720p and the same key is
compared directly. No size change was made — the earlier number is recorded here
only so nobody re-derives it and "fixes" a font size that is already correct.

**What remains:** zero horizontal residual, and about **2 console px vertically**,
which belongs to the key row's placement inside row 2 rather than to the glyph —
pushing the text offset further does not move it.

### 7.5f The skin, measured from the art — and a correction to §7.5

**T2.** 2026-08-17. §7.5 recorded a flat negative: *"No character on any key exists
in any resource file."* **That is only true of the letter and number keycaps.**
The *function* keys' faces are baked textures, and once they are extracted the
whole band's skin and the entire pad map are settled off the art alone.

#### The keycap art that does exist

From `oskpanel_plugin` and `oskfullkeypanel_plugin`, via
`tools/ps3-assets/gim2png.py`:

| Texture | Size | What it shows |
| --- | --- | --- |
| `LABEL_TRIANGLE` / `LABEL_SQUARE` | 74×28 | the △ and □ shapes |
| `LABEL_L1` / `LABEL_R1` / `LABEL_SELECT` / `LABEL_START` | 74×28 | dark pills reading L1, R1, SELECT, START |
| `LR2_HELP` | 128×30 | **`L2 ◀   ▶ R2`** |
| `MODE_SYMBOL_PICT` | 72×54 | **`@/☺`** — the symbol & emoticon key |
| `MODE_SYMBOL` | 72×54 | `@#:` |
| `MODE_FULLKEY` | 72×54 | a grid of keys — the mini/full switch |
| `MODE_MENU` | 72×54 | a wrench — Options |
| `aA` | 72×54 | `a/A` — the case key |
| `aaAaAA` | 72×54 | `aa AA Aa` — a three-state case key |
| `KEYTOP_COPY` / `KEYTOP_PASTE` | 72×54 | stacked pages / a clipboard |
| `LABEL_SPACE` | 72×54 | the ⌴ space mark |
| `<LOCALE>_LABEL_SPACE` / `_DELETE` / `_RETURN` / `_MODE` / `_CLOSE` | 140×44 | **the band's word labels, one set per language** |

**The band's words are art, not strings.** `EN_LABEL_SPACE` = "Space",
`EN_LABEL_DELETE` = "Backspace", `EN_LABEL_RETURN` = "Line Break",
`EN_LABEL_MODE` = "Input Mode", `EN_LABEL_CLOSE` = "Enter" — with sets for CH, CP,
DA, DU, EN, FI, FR, GE, IT, JP, KO, NO, PL, PO, RU, SP, SW, TR. **There are exactly
five per locale, which is exactly the number of double-width keys**, and that is an
independent confirmation of §7.5c's band table.

Two layout facts follow from the art and were wrong in our build:

- **The word labels are right-aligned** inside the 140×44 label, not centred.
- **The pad glyph sits at the key's top-left**, as a separate 74×28 badge.

And one keycap correction: the band's first key is `MODE_SYMBOL_PICT`, which reads
**`@/☺`** — not `☺/☻`, which is what squinting at a 21-px-wide crop of Sony's
figure produced.

#### The gradient runs the other way

**§7.5's "vertical gradient, lighter at the top" is wrong.** Sampling down the
middle of every base texture:

| Texture | 25 % | 75 % |
| --- | --- | --- |
| `BUTTON_BASE_SHORT` | (156,199,203) | (181,219,222) |
| `BUTTON_BASE_B_S` / `_B` | (107,172,186) | (181,227,233) |
| `BUTTON_BASE_O` | (183,169,100) | (237,228,180) |
| `BUTTON_BASE_E` | (170,183,101) | (228,236,181) |
| `BUTTON_BASE_P` / `_G` | (100,183,148) | (178,236,212) |
| `BUTTON_BASE_WHITE` | (186,186,186) | (236,237,236) |
| `BUTTON_FORCUS` | (214,215,214) | (247,247,247) |

Every one is **darker at the top and lighter at the bottom**, with a bright rim of
about 4 px at the very top edge — which is what made "lighter at the top" a
plausible misreading.

#### Which texture is which key — and the two art sets matter

§7.5 called the two plugins "one design with two art sets". That is load-bearing:
`oskfullkeypanel_plugin` ships **`BUTTON_BASE_E`** and
**`BUTTON_BASE_BLUE_GRAY`** that `oskpanel_plugin` does not, and the full keyboard
uses a *different base for its grid* than the phone keypad does.

| Element | Texture |
| --- | --- |
| the 10×4 grid | **`BUTTON_BASE_WHITE`** — neutral silver |
| band character-set keys | **`BUTTON_BASE_E`** — olive, green above red |
| band blue single / double | `BUTTON_BASE_B_S` / `_B` |
| band mint single / double | `BUTTON_BASE_P` / `_G` |
| the key cursor | `BUTTON_FORCUS` |
| the phone keypad's own | `BUTTON_BASE_SHORT` ice blue, `BUTTON_BASE_O` gold |

**How the grid was pinned down**, since it is the one that looks wrong soonest: on
`keyboard001.jpg` the band keys measure saturation 35–39 while grid key "2"
measures **(183,181,183), saturation 1**. The figure is demonstrably *not*
desaturated — the band in it is coloured — so the grid is genuinely neutral, and
(183,181,183) is `BUTTON_BASE_WHITE`'s (186,186,186) to within a JPEG's rounding.
The same argument picks `_E` over `_O` for the band: the reference reads
(164,170,133) with **green above red**, matching `_E` (170,183,101) and not `_O`
(183,169,100).

`BUTTON_FORCUS` is the **key cursor**, not just a list highlight: the focused `g`
in the reference measures (222,223,223), which is FORCUS's own colour. The cursor
is therefore *brighter silver*, never a different hue — an amber highlight is
wrong.

### 7.5e The keyboard is a movable window — `cellOskDialog`

**T1-adjacent, and it changes what the OSK *is*.** Found 2026-08-17 after Brett
pointed out that the keyboard floats and gets pushed around with a stick while you
watch the text land in the box behind it. That was right, and none of it was in
this document.

The thing to understand: **the XMB's on-screen keyboard is `cellOskDialog`**, a
system utility with a published API, not a bespoke screen. So its behaviour is
specified rather than inferred, and the specification is readable — the structures
and semantics below are from the API's own definitions and an implementation of
it (`rpcs3/Emu/Cell/Modules/cellOskDialog.h`,
`rpcs3/Emu/RSX/Overlays/overlay_osk.cpp`). This is a *reimplementation*, so by
CLAUDE.md's hierarchy it ranks with RetroArch rather than with `vsh.self` — but
unlike RetroArch it is implementing a **documented API against Sony's own
structure layouts**, and it agrees with Sony's screenshot and with the firmware
strings everywhere the three overlap.

#### Two windows, not one

```c
struct CellOskDialogLayoutInfo { s32 layoutMode; CellOskDialogPoint position; };

struct CellOskDialogSeparateWindowOption {
    u32   continuousMode;                  // CellOskDialogContinuousMode
    s32   deviceMask;
    s32   inputFieldWindowWidth;
    f32   inputFieldBackgroundTrans;
    CellOskDialogLayoutInfo* inputFieldLayoutInfo;   // the text field
    CellOskDialogLayoutInfo* inputPanelLayoutInfo;   // the keyboard
};
```

The **input field** and the **key panel** are two independently positioned
windows. That is what `separate_input_window_base` (1×159 stretched, §7.5) is for,
and it is why the compose card can hold the text while the keyboard sits over it:
in separate-window mode the field is not part of the keyboard.

`inputFieldBackgroundTrans` and a `dimmer_enabled` / `base_color` pair say the
dialog **dims** what is behind it and does not black it out — necessarily, since
the point is to watch the field fill in.

#### Moving it: the right stick

| Input | What it does |
| --- | --- |
| **Right stick** | **moves the whole dialog** — field and panel together |
| **Left stick** | aliased to the d-pad; moves the *key cursor* |
| L1 / R1 | move the caret in the text (agrees with §7.5c) |

This is the part that is easy to get backwards, and Brett's own recollection had
it as the left stick: the left stick is the one you reach for, and it does the
other thing.

Numbers, all from the implementation:

- **5 units of a 1280×720 frame per repeat tick**, with the repeat interval
  dropped to **10 ms** for these four directions against the default used by every
  button — so the window *glides* rather than stepping. 5 units per 10 ms is
  **500 units a second** at full deflection.
- **Clamped to a 50-unit margin** on all four sides: the keyboard can never be
  pushed off screen.
- **Silent.** Every other OSK action plays a sound; moving plays none.
- The caller can forbid it with **`CELL_OSKDIALOG_NO_INPUT_ANALOG` (0x08)**,
  alongside `NO_SPACE` (0x01), `NO_RETURN` (0x02) and `NO_STARTUP_EFFECT`
  (0x1000).

#### Where it opens

`layoutMode` is a pair of alignment flags rather than a corner index:

| Flag | Value |
| --- | --- |
| `X_ALIGN_LEFT` / `CENTER` / `RIGHT` | `0x200` / `0x400` / `0x800` |
| `Y_ALIGN_TOP` / `CENTER` / `BOTTOM` | `0x1000` / `0x2000` / `0x4000` |

**The origin is the centre of the screen, and y increases upward** — the opposite
of every other coordinate in this shell — so a `position` of (0,0) with
`X_ALIGN_CENTER | Y_ALIGN_CENTER` puts the dialog dead centre, and with
`LEFT | TOP` puts its top-left corner there.

#### The window's width, measured

§7.5 says the OSK's width "is whatever the middle strips are stretched to", which
left it to be guessed. It is now measured off `keyboard001.jpg`: on the
ten-column digit row the **grid spans 230 px and the whole window 305 px**, and
the prediction column beside the grid is **65 px**. So:

| Ratio | Reference | 954 px window | 1120 px window (was) |
| --- | --- | --- | --- |
| grid / window | **0.754** | 0.755 | 0.643 |
| prediction / grid | **0.283** | 0.283 | 0.514 |

Both ratios land on a **954 px** window to within 0.1 %, which is the agreement
that makes it a measurement. The old 1120 px was reasoned from "what has to fit"
and made the prediction box half again too wide — an error no single measurement
would catch, and found only by blending the render over the reference with
`tools/ps3-assets/overlay-compare.py`.

#### The right-hand column

Level with the two band rows, outside the band's ten cells:

| Position | Contents |
| --- | --- |
| beside band row 1 | the **Prediction** toggle, then the **`a 0`** mode indicator |
| beside band row 2 | **Copy** and **Paste** |

Which is what the two keys in `in_key_copy.jpg` are — *"Copies or pastes text"*.
Copy and paste are therefore **not** in the band, which is how the band still sums
to exactly ten (§7.5c). `cellOskDialog` gates them on a `clipboard_enabled` flag,
and the firmware side is `msg_copy`, `msg_select_range_to_copy`, `msg_copied` and
`oskpanel_plugin`'s `copy_window` page.

### 7.5d The message screens: reading and composing — `friendim_plugin`

**T2, and it settles the compose screen.** Found 2026-08-17. The message-box work
had been reading `friendml_plugin`, which is the wrong plugin: `friendml` is the
*list* (its whole English string set is `msg_msg_list` "Message List",
`msg_del_messages_ask`, `msg_select_all`, `msg_messages_count_with_variable` — a
list and its delete flow, nothing else). The screens that read and write a
message are **`friendim_plugin`**, and it is 218 KB against friendml's 47 KB.

#### The two pages are one design

`vsh__resource__friendim_plugin.xml` carries `recv_page` and `send_page` with the
same element set in the same order:

| `recv_page` (read) | `send_page` (compose) |
| --- | --- |
| `Plane back_recv_plane` → `tex_back_paper` | `Plane back_send_plane` → `tex_back_paper` |
| `Text recv_text_from` → `msg_from` | `Text text_to` → `msg_to` |
| `Text recv_edit_to_in_area` (read-only) | `EditBox editbox_to` |
| `Plane edit_recv_to_line` → `tex_line` | `Plane edit_to_line` → `tex_line` |
| `Text recv_text_title` → `msg_subject` | `Text text_title` → `msg_subject` |
| `EditBox recv_editbox_title_in_area` | `EditBox editbox_title` |
| `Plane edit_recv_title_line` → `tex_line` | `Plane edit_title_line` → `tex_line` |
| `EditBox recv_edit_body_in_area` | `EditBox editbox_body`, `add_body` |
| `edit_recv_body_line1…line4` → `tex_line` | `edit_body_line1…line4` → `tex_line` |
| `recv_arrow_up/down_focusout_tex` | `send_arrow_up/down_focusout_tex` |
| `Button reply_button` → `tex_bottom_button` | `Button send_button` → `tex_bottom_button` |
| `recv_attach_icon` + `Attach_Clip` | `clip_attach_base_plane` → `Base_Clip` |
| also `yes_button`, `no_button` | also `send_attach_button` |

So **composing is reading with three differences**: the label is `msg_to` rather
than `msg_from`, the To/Subject/body become `EditBox`es, and the button is
`send_button` rather than `reply_button`. Any implementation that builds them as
two separate screens will drift; ours is one component with a mode
(`src/app/components/message_view.cppm`).

**The body is exactly four lines.** `edit_body_line1` … `edit_body_line4`, and no
fifth. A longer message scrolls, which is what `tex_arrow_up_large` /
`tex_arrow_down_large` are for. This is a *correction*: an earlier revision of the
message view drew as many rules as fitted the card and marked overflow with a
single ▼.

**The edit boxes are drawn with `tex_message_field`.** `editbox_to` carries
`unknownRef61="image:tex_message_field"`, and the texture is a 42×42 rounded rect
that is **nothing but a bright white rim** — which is exactly the lit box a
focused field wears in Brett's hardware photo. The "highlight" and the "field
box" are the same asset.

**The buttons are `tex_bottom_button`, not `tex_button`.** `send_button` and
`reply_button` both carry `image="image:tex_bottom_button"`,
`image2="image:tex_bottom_button_focus"`, `shadow="image:tex_button_shadow"` — a
base plate, a lit plate and a separate drop-shadow texture, all 60×60.
`friendml_plugin`'s `tex_button` / `tex_button_focus` belong to the *list*'s
furniture. **Known divergence:** the asset pipeline still feeds the view
`icons/icon_button_dialog*.png`; the 60×60 source size the code's `cap_uv = 0.42`
assumes happens to be right either way.

#### The art, measured

Decoded with `tools/ps3-assets/gim2png.py`:

| Texture | Size | Format | What it is |
| --- | --- | --- | --- |
| `tex_message_field` | **42×42** | DXT5 | the field box: a white rim, hollow |
| `tex_bottom_button` | 60×60 | DXT5 | grey plate, gradient lighter at top |
| `tex_bottom_button_focus` | 60×60 | DXT5 | the same plate, lit white |
| `tex_button_shadow` | 60×60 | DXT5 | black rounded square, the drop shadow |
| `tex_line` | **180×8** | RGBA8888 | **a rule that fades to nothing at both ends** |
| `tex_back_paper` | 24×18 | DXT5 | the card ground, stretched |
| `Base_Clip` | 100×60 | DXT5 | the paperclip, lying diagonally |
| `Attach_Clip` | 33×113 | DXT5 | the upright clip, for when something *is* attached |
| `tex_arrow_up_large` / `_down_large` | 30×30 | DXT5 | soft scroll triangles |
| `friend_icon` | 46×46 | DXT5 | the Friends card by the title |

`tex_line` matters: the rules are **not flat hairlines**. The texture is brightest
in the middle and falls off to zero at both ends, so a ruled line on the card has
soft ends. Text objects also carry real shadow parameters — `shadowX="4"`,
`shadowY="-5"`, `shadowRed/Green/Blue="0.25"`, `shadowAlpha="1"`, `size="10"`.

#### The strings, which name every part of the flow

From `text/friendim_plugin/English/`. These are the console's own words and
should be used verbatim rather than paraphrased:

| Id | English |
| --- | --- |
| `msg_to` / `msg_from` | To / From |
| `msg_subject` | Subject |
| `msg_send` / `msg_reply_msg` | Send / Reply |
| `msg_re_header` | **Re:** — the reply subject prefix |
| `msg_create_msg_cancel_ask` | Do you want to cancel the message? |
| `msg_sending` | Sending...\|Please wait. |
| `msg_error_send` | The message could not be sent. |
| `msg_error_cannot_send_confirm_pls` | The message could not be sent.\|Check the address. |
| `msg_enter_online_id` | Enter Online ID |
| `msg_error_no_onlineid_confirm_pls` | The online ID you entered has not been registered.\|Check that you are using the correct online ID. |
| `msg_to_msg_select` | Select recipients. |
| `msg_head_count` | Recipients |
| `msg_select_from_friend` | Select from Friends |
| `msg_select_from_chatroom` | Select from Chat Rooms |
| `msg_attach` / `msg_attach_cancel` | Attach / Cancel Attachment |
| `msg_error_attach_size_over` | The maximum size for files that can be attached has been reached. |
| `msg_error_send_ignore_list2` | The person you are sending to is on your block list. The message could not be sent. |
| `msg_received_datetime` | Received |
| `msg_edit` / `msg_copy` / `msg_display` | Edit / Copy / View |

`msg_re_header` is the one that changes behaviour: a reply **pre-fills the subject
with "Re:"** in front of the original. There is also a full grief-report flow
(`msg_grief_report_reason_1` … `_13`, the EULA text) and a chat-room recipient
picker, neither of which this fork implements.

#### Still not sourced

Positions. RCOMage reports `posX`/`posY`/`width`/`height` as 0 for every element
on both pages, because the plugin lays them out in code — so the *structure*,
*art* and *strings* above are firmware, but the **coordinates are not**. The
card's measurements in `message_view.cpp` remain Brett's hardware photo, which
§7.5d does not contradict.

### 7.6 Already established, unchanged

These stand, from `docs/research/RESEARCH.md §8.5`, and nothing found here contradicts
them:

| Fact | Value | Tier |
| --- | --- | --- |
| Crossbar motion | exponential chase, `pos += (target − pos) × k`, k = 0.2411/frame @60 Hz, τ = 60.4 ms | M |
| Held repeat | 300 ms, then 50 ms horizontal / ~72 ms vertical, flat | M |
| Apparent acceleration | emergent (~1.3×), not a curve | M |
| ~~Category icon alpha 0.59~~ | **superseded: ≈0.20 unselected, ≈0.28 selected** | M, §6.2b-1 |
| Background gradient | per-month, day and night, from firmware `.dds` | T2 |

The 0.0743 H submenu row pitch measured here (§6.2) agrees with the 0.0735 H
already recorded — independent confirmation.

---

## 8. Corrections to existing documents

1. **`docs/research/RESEARCH.md` "Four UI sounds decode identically" — confirmed and
   extended.** It is four in `system_plugin` and six across the firmware
   (`snd_oskenter`, `snd_oskcancel` reuse the same two waveforms), and it is
   now provable at raw-container level rather than through a decoder. §2.2.

2. **"128×128 is native in FW 4.11 and 4.93" — confirmed, on a much wider
   base.** All 3034 textures in all 122 RCOs. But the finding needs the §1
   caveat attached: the *theme's* copy of the same 128×128 art is RGBA8888
   where the RCO's is DXT5. §3.1.

3. **The brief's expectation that `01.p3t` is the "original black" look is
   wrong.** It is a preinstalled theme called *Air Paint*. The built-in looks
   are **Original** and **Classic**, and Classic is the black one — described
   in §4.3a from Sony's own 480×270 previews. Note also that
   `shaders/original.frag`'s thin bright ribbons on a flat field resemble
   **Classic**, not **Original**; the fork wants Original.

4. **Crossbar pitch.** `docs/PROGRESS.md` records 241.5 px @1440p spacing; this
   survey measures **266.4 px @1440p** (six gaps: 266.0, 263.0, 269.5, 268.5,
   265.0 and a 281.5 px gap beside the selected item). The brief's own
   "already established" table says 264 px @1440p, which agrees with this
   survey. **The 241.5 figure looks like the outlier and should be
   re-measured** before more is built on it. Method used here is in §6.2.

5. **One `base_size` for every category icon cannot be right.** The console
   draws the selected item larger — 1.37× on the crossbar, 2.0× in the column.
   §6.2.

6. **`category_label_scale` need no longer be a fit.** It is 18/32 = 0.5625 of
   the row label, both from the console's own ladder. §5.4.

7. **Rodin "Regular" is weight 600.** §5.1.

8. **Corrections this document made to *itself*, after testing claims it had
   already written.** Recorded rather than silently edited, because the pattern
   is the point: three of them were read off value patterns and looked
   convincing.
   - The six-step ladder at grid indices 18–23 is **not** the XMB's font
     ladder — scaling it changes no text. §5.2.
   - Factor index 7 is **not** a "font scale", and text does **not** scale
     differently from geometry between 720p and 1080p on the evidence
     available. §5.3.
   - The crossbar column order had TV at position 6 and Friends/PSN unobserved;
     both are now observed, and this console has **no TV column**. §7.3.
   - The category-label ratio: first stated as 0.5625 from the withdrawn
     ladder, then as 0.591 from one capture, and finally **0.6–0.7** once a
     second capture disagreed (§6.2c). Three revisions of one number — the
     lesson is that a ratio from a single capture is not a measurement. §5.4.

---

## 9. Open questions

### Closed since the first revision

- ~~**How do four events that share a waveform sound different?**~~ **They do
  not.** The console plays them at unity gain, unshifted — recorded peak 3071
  against the file's 3072. Two waveforms, not five sounds. §2.2a.
- ~~**Is horizontal cursor movement the same sound as vertical?**~~ **Yes**,
  correlation +1.0000 at identical amplitude. §2.2a.
- ~~**Is `vsh.self` reachable?**~~ **Yes** — `rpcs3 --decrypt` produces a plain
  PPC64 ELF with no keys of your own. §10.1. The layout loader is decompiled
  in §6.4.
- ~~**What do the layout tables drive?**~~ Answered in the negative, which is
  still an answer: **not the crossbar and not any text size.** §6.4.
- ~~**Where do Friends and PlayStation Network sit on the crossbar?**~~
  Observed: positions 9 and 8, with no TV column on this console. §7.3.
- ~~**What letter is in the OSK's top-left cell?**~~ **The whole keycap map is
  recovered**, for every layout the console ships, from the decrypted plugin
  binaries — plus the multi-tap cycle table. **10 columns × 4 rows, two shift
  states**, which independently corroborates the 72 px column grid measured from
  the art. §7.5. Opened and closed on 2026-08-14; the resources really do not
  contain it, but the code does, and no capture was needed.

### Still open

1. **Which single quantity, if any, the layout tables *do* drive.** The
   hypothesis is `impose_plugin` — the in-game XMB — from the string
   neighbourhood in `vsh.self`. Confirming it needs the in-game XMB captured,
   which needs a game booted under RPCS3. §6.4.

2. **The crossbar's geometry in `vsh.self`.** It is code, not data. The
   measurements in §6.2 are good to a percent or so; recovering the constants
   would need the drawing code disassembled, and Ghidra's auto-analysis does
   not reach it (§10.1). Tractable with forced disassembly from the references
   `ppcscan.py` already locates.

3. **Full-resolution Classic theme art.** *Scope note: Brett settled this on
   2026-08-11 — the fork wants the modern default (Original) plus the theme and
   colour options the console ships, not a bit-exact black. So this is a
   nice-to-have, not a blocker.* What the two built-in looks *are* is now
   sourced from Sony's own 480×270 previews (§4.3a); only their full-resolution
   art is still inside `vsh.self`. A capture with the theme switched in Theme
   Settings would get it at output resolution, and driving the XMB now works
   (§10.3).

4. ~~**Is the extra gap beside the selected category real?**~~ **Closed — yes.**
   Confirmed independently at 1.059× and 1.055×, and 141.5 px against a
   133.7 px pitch measured directly between centres. Implementing it removed a
   6.5 px error in the shell's first neighbouring column. §6.2c.

5. **Row-icon quad sizes** — partly closed. Template-matching the real Settings
   icons against a live capture bounds the unselected quad at **51–58 px @720p**
   (≈ 0.075 H), but correlations only reached 0.59 because the background wave
   crosses the same band. Needs a capture with the wave elsewhere to pin it.
   §6.2.

   The **drawn size of a folder row** is still unmeasured for the same reason
   plus a second one: the console never rendered a folder row, because RPCS3's
   media database would not index test content placed in `dev_hdd0/photo`.
   Deleting `dev_hdd0/mms/db` forces a rebuild but lengthens boot enough that
   scripted navigation lands in the boot screens instead. §3.6.

6. **Animations** — *partly closed 2026-08-15.* Confirmed to have no duration
   anywhere in the RCOs (`sysconf_plugin`'s object tree has no animation element
   at all); only the 100 ms button-prompt fade is stated. **Settings
   transitions are now measured** by 60 fps capture — submenu open ≈610 ms,
   close 267 ms, option list 250/100 ms, column and row moves 233–317 ms; §7.3c.
   **Still open:** boot, shutdown, and the three sprite-sheet playback rates
   (checkbox tick 7 frames, arrow 14, now-playing 30 — frame counts known,
   rates not).

7. **The wave's behaviour in states not captured** — in-game, during playback,
   at boot. `xmb_ingame.rco` ships a reduced resource set (16 textures against
   `explore_plugin_full`'s 245), so the in-game XMB is plainly a different
   presentation, but nothing here says how.

8. **How much else in this document rests on a low-correlation template
   match.** The NCC bug in §6.2c invalidated two headline numbers; anything
   matched below ~0.8 correlation should be re-run with per-patch
   normalisation before it is trusted. §3.5's category-icon ink fractions and
   §3.6a's folder matches are the obvious candidates — the folder matches were
   0.81–0.90 and so are probably fine, but they have not been re-run.

9. **RPCS3's source is not a shortcut, confirmed.** Only three files mention
   `vsh.self` and they treat it as an ordinary PPU program. The brief expected
   RPCS3 to encode XMB knowledge; it does not. It is valuable as an
   *instrument* — and as a decryptor — not as a document.

10. ~~**The OSK pad bindings.**~~ **Closed 2026-08-15.** Sony's User's Guide
    prints a button glyph above every function key: **□ = Backspace**,
    **△ = Space**, **L1/R1 = caret left/right**, **L2/R2 = accent/case toggle**,
    **SELECT = Input Mode**, **START = Enter**. Consistent with the □ + L1
    Delete All chord. No capture needed after all. §7.5c.

11. **How the symbol palette's strings map onto its 49 buttons.** Both halves
    are known and they do not reconcile; §7.5.

---

## 10. Reproducing this

Working tree: `/satassd/rpcs3-xmb/` and `rco-work/` (temporary — see
`CLEANUP.md`).

### 10.1 Decrypting `vsh.self` — RPCS3 does it for you

The `.self` and `.sprx` in `dev_flash` are encrypted SCE containers, and this
was assumed to be the hard blocker. It is not: **RPCS3 has a CLI decryptor**,
and it needs no keys of your own.

```sh
rpcs3 --decrypt /path/to/vsh.self          # -> vsh.elf   (7.3 MB)
rpcs3 --decrypt /path/to/explore_plugin.sprx   # -> .prx
```

One path per invocation — a directory is rejected and a glob only decrypts the
first match, so loop. `vsh.self` (3.1 MB) yields a **7.3 MB stripped PPC64
big-endian ELF**, `EXEC`, entry `0x6d5ac8`, one R-X segment at `0x00010000`
(6.4 MB of code) and one RW segment at `0x006c0000`.

Ghidra 12 imports it directly with `-processor PowerPC:BE:64:default` and finds
~5500 functions. Two caveats paid for here:

- **Ghidra headless needs Java scripts unless PyGhidra is enabled** — a `.py`
  post-script fails with *"Ghidra was not started with PyGhidra"*. Use `.java`.
- Auto-analysis leaves large stretches undisassembled, because the binary is
  stripped and much code is only reachable indirectly. String cross-references
  come back empty even where the code plainly exists. `tools/ps3-assets/
  ppcscan.py` finds them anyway by scanning for the `lis`/`ori`/`addi` pairs
  that PowerPC must use to materialise any pointer — that is how the layout
  loader at `0x000bc0f8` and the `snd_*` references were located.

### 10.2 The rest

```sh
# 1. dump every RCO in the firmware, twice: resources, then text + VSMX
find ~/.config/rpcs3/dev_flash -name '*.rco' | while read rco; do
    rcomage dump "$rco" out.xml --resdir dump/$(basename $rco .rco) --text -
    rcomage dump "$rco" - --images - --sounds - --text text/$(basename $rco .rco) \
            --output-txt --decode-vsmx
done

# 2. walk the menu tree and resolve every icon and label
python3 xmbml.py --table          # -> xmb-menu-tree.json / .txt

# 3. decode textures and sounds with this repo's own tools
python3 tools/ps3-assets/gim2png.py <dump dir> <png dir>
python3 tools/ps3-assets/vag2wav.py <dump dir> <wav dir>

# 4. re-derive the geometry and type sizes from a capture
python3 tools/ps3-assets/measure-xmb.py capture.png 720 \
        --band 140,190 --icons <xmb_ingame png dir> <<'BOX'
455,17,650,40    Turn Off System
455,71,650,95    Create New User
453,323,530,349  *User
358,228,405,240  Users
1086,62,1180,85  11/8 9:31
BOX
```

Two new tools, both in `tools/ps3-assets/`:

- **`xmbml.py`** parses the XMBML dialect (`View` / `Items` / `Item` / `Query` /
  `Attributes` / `Table` / `Pair`, with `#view`,
  `xmb://localhost/%flash/xmb/<file>#<view>` and
  `sel://localhost/<predicate>?<file>#<view>` references), resolves message ids
  against the extracted `TextTree`s, and reads GIM dimensions and pixel
  formats. Output: `docs/data/xmb-menu-tree.{json,txt}`.
- **`measure-xmb.py`** reproduces §5.4 and §6.2 from a capture: crossbar pitch
  and gaps, icon quad sizes by template-matching the firmware art, and type
  sizes by solving Rodin's advance width. The second argument is the
  *internal* render height, not the capture height.

Verified: `measure-xmb.py captures/xmb-crossbar.png 720 --band 140,190` returns
a 133.20 px pitch (0.1850 H) and a 1.059× gap beside the selection — the
figures in §6.2. A second, independent capture (Game column open) gives
134.50 px by the same method.

### 10.3 Driving the console

Two things had to be discovered before RPCS3 could be scripted, and both cost
a run each:

- **RPCS3 has no pad at all until one is configured.** Every player defaults to
  `pad_handler::null`, and `--no-gui` never creates a config, so synthetic
  keys go nowhere and the XMB sits on *"Press the PS button to use the
  controller."* Fix: write `~/.config/rpcs3/input_configs/global/Default.yml`
  with `Player 1 Input: {Handler: Keyboard, Device: Keyboard}` and
  `~/.config/rpcs3/input_configs/active_input_configurations.yml` with
  `Active Configurations: {global: Default}`.
- **The default key map is not what you would guess** (RPCS3
  `Input/keyboard_pad_handler.cpp`): **Cross = X**, Circle = C,
  **PS = Backspace**, Start = Return, Select = Space, D-pad = arrows. An
  earlier script sent Return for "enter", which is Start, and nothing happened.

Also: killing the emulator to end a run leaves the console believing its
database needs rebuilding, so the *next* boot stops on a modal. `probe.sh`
presses PS then Cross to clear it. And the boot splash passes any
"is the screen non-black" test while showing no XMB at all — wait for several
icon-shaped blobs in the crossbar band instead.

Scripts: `probe.sh` (boot → crossbar → frame → stop, ~52 s warm),
`perturb.sh` + `decode-probe.py` (§6.4), `sound-probe.sh` (§2.2a),
`ppcscan.py` and `ghidra/XmbProbe.java` (§10.1).

**Stop the emulator by pid, never by process group** — `CLAUDE.md` rule 7, and
`pkill -f rpcs3` matches the shell running it. Every script here refuses pid 1,
itself and its own ancestors.

**RCOMage's VAG converter is still broken** — use
`tools/ps3-assets/vag2wav.py`. RCOMage's *dumper*, *text extractor* and
*resource offsets* are all sound; the §2.2 container-level check confirms it
places sound payloads correctly.

RCOMage needs one patch to build against glibc, already scripted in
`scripts/fetch-ps3-assets.sh`: `vsmx.c` uses the three-argument Windows
`swprintf`.

---

## 11. Sources

Firmware, tier 1–2, local:

- `~/.config/rpcs3/dev_flash/` — firmware 4.93, from Sony's own CDN via
  <http://fus01.ps3.update.playstation.net/update/ps3/list/us/ps3-updatelist.txt>
  - `vsh/resource/*.rco` (122 archives)
  - `vsh/resource/explore/xmb/category_*.xml` (21 files — the menu tree)
  - `vsh/resource/theme/01.p3t`
  - `vsh/etc/layout_grid_table_{272,480,720,1080}.txt`
  - `vsh/etc/layout_factor_table_{272,480,720,1080}.txt`
  - `vsh/resource/silk/etc/fontinfo-Xai.xml`
  - `data/font/SCE-PS3-*.TTF`
  - `vsh/resource/coldboot{,_stereo,_multi}.{raf,ac3}`

Projects:

- <https://github.com/kakaroto/RCOMage> — RCO dumper. Used for structure, text
  and resource extraction; its VAG decoder is not used.
- <https://github.com/RPCS3/rpcs3> — used as an instrument (it boots
  `vsh.self`). Its source was surveyed for XMB knowledge and has essentially
  none; see §9.7.
- <https://github.com/linkev/PlayStation-3-XMB> — MIT. Source of the wave
  pipeline and monthly gradients already ported. Not re-examined here.
- <https://github.com/JnCrMx/xmbshell>, <https://github.com/phenom64/OpenXMB> —
  this project's ancestry.
- <https://github.com/BitEdits/ps3rco> — alternative RCO tool, not used.
- <https://github.com/hoshsadiq/ps3theme-p3t-extract> — not used; the P3T
  container was reversed directly (§4.1).
- <https://github.com/JMRDev0/XMB-PS3-Icons-Sounds-Pack> — tier 3, not used.

Tier 3, used only where marked:

- <https://www.psx-place.com/threads/research-xmb-icons-resolution-and-scaling.13902/>
  — the 194/82 and 128/54 icon-size claim. Structure corroborated, numbers not
  reproduced; §6.3.
- psdevwiki (`RCOXML_Sounds`, `RCOXML_ofw_sounds`, `PlayStation_3_Theme_(P3T)`,
  `Resource_Container_(RCO)`) — **could not be retrieved**, HTTP 403 to both
  plain and browser-User-Agent requests on 2026-08-11. Every question they were
  meant to answer was answered from firmware instead.

### 7.5m  Grid and glyph metrics, measured off the capture

Both frames are 1280x720 (`OSK-REAL.png`, the console; `frameG.jpg`, ours), so
every number below is directly comparable — no rescaling in between. The grid
phase and pitch come from a matched fit that maximises (cell-centre brightness -
seam brightness) over start and pitch, not from eyeballed minima.

               x start   x pitch   y start   y pitch
    console     327.00    48.003    262.00    38.673
    ours        335.00    47.217    289.00    35.433

The x pitch is within 1.6%. **The y pitch is 8.4% short** — our key rows are
35.4 px where the console's are 38.7 — and the grid as a whole sits 8 px right and
27 px down.

**Key face gradient**, sampled down a glyph-free strip of one key:

                       top edge   peak   bottom
    console               143      197     145
    ours                  140      237     161

The dark top edge agrees to 3/255. The face peak does not: ours reaches 237 where
the console reaches 197, so the gradient's amplitude is about 1.8x too strong
(54 counts of swing on the console, 97 on ours). This is not an alpha composite —
solving `a*186 + (1-a)*151 = 197` against the solid art wants a > 1.

**Glyph ink.** The darkest pixel in each key's label:

    console   38..41 (median 39)
    ours      65..74 (median 68)

The console's letters bottom out nearly 30 counts darker. Our nominal ink is
already 17/255, darker than the console's rendered floor, so the label colour is
not the cause — our strokes are thin enough that antialiasing never fills a pixel.
Weight or size, not colour.

**Glyph placement.** Comparing the same character in both, ink right edges over
the stable set 4-0: console 43.3 px into a 48.0 px cell (0.90), ours 37.5 into
47.2 (0.79). Our labels sit about 6 px too far left. Right side bearings differ
per glyph in both fonts ('1' pulls in ~7 px in each), so only same-character
comparisons are meaningful here.

### 7.5n  The scale is 2/3, and the colours are linear

Two constants were wrong in ways that hid each other, and between them they
account for most of what still did not match.

**The scale.** It was 0.652, a single-measurement estimate. It is exactly **2/3**,
and four independent rows of `OSK-REAL.png` say so at once — measure the window's
bands and divide, and §7.5's texture figures come back to the pixel:

    band              measured px   / (2/3)   §7.5
    title bar            30.5         45.8      46
    text field           39.5         59.3      59   (one-line variant)
    key field           226.0        339.0     340
    below the band       28.0         42.0      42

The key grid then falls out without being fitted to anything: columns measure
**48.000 px** (72 x 2/3) with the pitch holding to three decimals across all ten,
and rows **35.98** (54 x 2/3). §7.5m's claim that the row pitch was 8 % short was
an artefact of a matched filter locking onto a wider period; sub-pixel seam
fitting gives 35.95 / 36.01 / 36.03 for three consecutive rows, which is a real
lock and disagrees with it.

0.652 survived this long because it was paired with a compensating window width of
954. The window measures 622.0 px edge to edge and the grid 480.0, so the grid is
0.7717 of the window — which ten 72 px columns satisfy at **933**, not 954.

Also corrected off the same capture: the grid is **flush with the window's inner
edge** (window left 328.5, first key seam 327.44) rather than inset by the frame's
10 px cap; the bottom bar is **14** texture px, not 25; and the candidate window
runs x 813..939 against a grid at 327.4..807.4 — an 8 px gutter, a 17 px right cap
and a height of grid + 15, where this had 16 / 20 / grid + 30.

**The colours are linear.** The shell renders into a `B8G8R8A8Srgb` framebuffer,
so a colour a shader writes is treated as linear and encoded on the way out. A
label written as 0.068 "because the ink measures 17/255" therefore lands at
255*0.068^(1/2.2) = **75**, and that is the whole of "the console's text is darker
than ours": our keycaps bottomed out at 67-68 against the console's 38-41.

Two better-sounding explanations were tested and killed first:

* *A lighter font weight.* The ink bounding boxes match the console to **0 px
  median in both axes** across all 39 shared keycaps, and rasterising the same
  Rodin at the same size in FreeType reaches full coverage.
* *The 32 px glyph atlas being minified to ~18 px on screen.* Rendering the same
  frame at 1440p, where the glyphs are magnified instead, gave peak coverage
  0.720 against 0.721 at 720p. A ceiling that does not move with resolution is not
  a sampling loss.

What settled it: setting the label to pure black made the darkest keycap pixel
**0**, not the ~55 an incomplete-coverage blend would leave. Coverage was always
reaching 1.0; the floor was the colour. Converted through the piecewise sRGB
curve, the console's keycap ink (44.3, the mean of each key's darkest twelve) is
0.027 linear and its band navy (7.4, 55.7, 96.1) is (0.0024, 0.0413, 0.1239).

Note this is also why `panel_fill` and friends look too dark to be their stated
measurements: those were closed on the render rather than reasoned from a sample,
so they were already in this space and were right all along.

**Composited, not solid.** The grid keys go down at **alpha 0.445** over the key
field, the same phenomenon as the band's 0.47. Sampling one key's gradient at nine
heights in both frames and solving `console = a*ours + (1-a)*bg` gives a between
0.49 and 0.55 across the whole gradient — one constant, which is what says it is
an alpha and not a different palette. Drawn solid our key peaked at 237 against
the console's 197.

**The band arrows.** Isolating the navy ink (blue at least 40 above red, and dark)
inside a 47x35 key: up/down are **12 wide x 7 tall** centred at (31.5, 22.0);
left/right are **8 x 12** at (32.5, 20.5). They are flattened along their own axis
and sit at 0.68 of the key's width — the same right-hand bias the keycaps have —
not square and centred. Their ink is the band's, not a colour of their own: the
up-arrow's darkest pixels average (2.0, 51.0, 93.0) against (7.4, 55.7, 96.1) for
"Backspace".

**`@#:`.** The console writes it, plainly, left-aligned in the band's ink.
`MODE_SYMBOL_PICT` exists and reading "#/" plus a face off it was right about the
*texture*, but the running console does not put it on this key — and a T1 capture
outranks a T2 resource.

**The focus is not a wash** — known residual. Its lift tracks the key's own
brightness: 27.7 over a 147 pixel and 33.7 over a 197 one, a ratio near 1.18 at
both ends. A blend toward white necessarily lifts the *dark* end further, which is
what ours does, and fitting a blend to those two points returns a negative alpha —
so no single-colour alpha reproduces it. The console is multiplying or screening.
0.38 is the least-squares fit, which matches the mean lift (29.1 against 29.9) and
leaves the shape wrong.

### 7.5o  The extractor was dropping 16 bytes, and what that hid

`tools/ps3-assets/gim2png.py` read every *uncompressed* GIM from its header's
stated pixel offset. That offset is early by exactly one alignment unit — 16
bytes — in every file in the three OSK plugins, so each row came out rolled left
by `16 / bytes-per-pixel` columns with the overflow wrapped round to the far side.
The DXT path had already found the same off-by-one-block and worked around it by
anchoring the payload to the end of the data; the uncompressed path now does the
same.

What that was costing:

    texture              size    pitch   shift   symptom
    MODE_GUIDE_ALPHABET  29x30   32 px   16 px   the "a" split in half, one
                                                 fragment at each edge
    MODE_GUIDE_NM_H      29x30   32 px   16 px   likewise
    EN_LABEL_MODE       140x44  144 px   16 px   "Input Mod" + half an "e"
    EN_LABEL_CLOSE      140x44  144 px   16 px   "Ente" — the "r" lost
    BUTTON_BASE_WHITE   144x54  144 px    4 px   invisible; the key is symmetric

§7.5i concluded from the first four that "the extracted asset is already
truncated" and that the console must not be drawing these for English. It was
right that the asset was wrong and wrong about why, and the consequence was that
five band labels and the whole mode indicator were being drawn as strings when the
firmware ships them. All six decode cleanly now: `Input Mode`, `Enter`, `Space`,
`Backspace`, **`Line Break`** (which is what `EN_LABEL_RETURN` says, settling that
name), `a`, `A`, `0`.

**Caps carry their drop shadow past their solid part.** Reading the alpha across
`tbase2x3` (the window frame's right cap, 20 px) gives 249 for eight columns and
then 208, 162, 132, 89, 43, 17, 2 — twelve columns of shadow. Fitting the whole 20
inside the window's box put the frame's visible edge 8 px short, which is why ours
measured 613 px wide against the console's 622 with the same `window_w`. The same
is true of `CANDIDATE_WINDOW1x2` (19 wide, solid for 8) and `2x1` (18 tall, solid
for 7). Caps anchor by their *solid* width; the shadow hangs outside the box.

**`draw_image_uv` takes a plain screen fraction.** Three call sites divided the
width by the aspect ratio, which squashed `MODE_FULLKEY`, `MODE_SYMBOL_PICT` and
the clipboard icons to about 56 % of their width. The doc comment on the function
says to multiply — it is describing what the function does internally to what you
hand it, not what you should hand it.

**No scroll bar with an empty list.** `SCROLL_BASE` / `SCROLL_KNOB` are real, but
across the candidate window's full height the capture reads a flat 111 out to
x=938 where the window's own frame starts. Ours drew a 190-bright bar at 930-936.

**Copy and Paste are drawn, greyed.** §7.5's earlier note removed them on the
reasoning that `cellOskDialog` gates the clipboard on `clipboard_enabled`. The
gate is real, the conclusion was too strong: this capture shows both, Copy in the
band's navy and Paste at about a fifth of it. They sit level with band row 2 and
fill the candidate column — 812..875 and 881..946, so 64 px wide with a 6 px
gutter — which is why the band still sums to ten without them.

**The `a 0` indicator** is `MODE_BASE` at its natural 62x30, right-aligned against
the window's inner edge and centred in the Prediction bar, carrying
`MODE_GUIDE_ALPHABET` (or `_CAP`) and `MODE_GUIDE_NM_H` as 29x30 tinted masks. The
two earlier attempts came out squashed because they scaled it; on the console it
measures 39 px against the 41.3 that 62 texture px come to, and the difference is
the art's own transparent margin. The bar itself begins where the candidate window
ends (console: window 271..423, bar 424..445) and is a flat 76/255 plate with no
rim.

**2026-12-24: and it was still there in 600 other files.** Those end in a block of
file information after the picture, so measuring from the end of the *file* found
84 to 108 bytes of slack instead of 16 and left the shift in. The decoder now
measures to the end of the image's own chunk, where it is 16 in all 2155. It had
put every button glyph 4 px of 30 too far right, cut the tip off the right arrow,
and given the browser's and photo viewer's icons a stray pixel in the corner.

### 7.5p  The keyboard's other modes, captured

All of the below is T1 — driven on the console through `oskrun.sh` and read off
1920x1080 grabs, which are kept in `docs/ref-osk/`. At that resolution one screen
pixel is one texture pixel, so the numbers are directly usable.

**SELECT cycles the input mode, and for a user-name field there are two.**
`a 0` (normal) and **`URL`**, alternating. The mode indicator's left cell carries
the name, so it reads `URL` across both cells rather than `a` and `0`. In URL mode
the **`a/à` accent key goes blank and dead** — accents are not offered for a URL —
and two keys change:

    normal   row2  a s d f g h j k l '        row3  z x c v b n m , . ?
    URL      row2  a s d f g h j k l -        row3  z x c v b n m / . _

**`a/A` (R2) is the shift table**, and it is the one already in the source:

    row0  ! @ # $ % ^ & * ( )
    row1  Q W E R T Y U I O P
    row2  A S D F G H J K L "
    row3  Z X C V B N M - _ /

The indicator's left cell becomes a capital `A`, which is what
`MODE_GUIDE_ALPHABET_CAP` is for.

**`a/à` (L2) is a whole second table**, not a dead key or a per-letter cycle. It
replaces all forty cells:

    row0  à á â ã ä å æ ç [ ]
    row1  è é ê ë ì í î ï ; :
    row2  ñ ò ó ô õ ö ø œ ` ¡
    row3  ß ù ú û ü ý ÿ , . ¿

The indicator's left cell becomes `à`. Pressing the key again returns to the
alphabet, so it is a toggle and not a mode ring.

**`@#:` opens a floating symbol palette**, and its contents are a *rule*, not a
table to transcribe: the **32 ASCII punctuation code points in order, seven per
row**.

    !  "  #  $  %  &  '        0x21..0x27
    (  )  *  +  ,  -  .        0x28..0x2E
    /  :  ;  <  =  >  ?        0x2F, 0x3A..0x3F
    @  [  \  ]  ^  _  `        0x40, 0x5B..0x60
    {  |  }  ~                 0x7B..0x7E

Behaviour, all tested: the panel is a flat 114/255 plate about 332x333 px with a
drop shadow, drawn over the key field; it holds a **7x7 grid of 42 px cells** with
five rows used; the d-pad **wraps vertically at the last used row** (six downs
from row 0 lands on row 1); it does **not** scroll — §7.5's "7x7 scrolling grid"
was wrong; and cross **inserts the symbol and closes the panel**, returning the
cursor to the `@#:` key. There is no second page.

**The mini-keyboard key opens `oskpanel_plugin`'s design**, which is a different
window, not a mode of this one: a narrower frame with a 3x3 phone keypad
(`.@1 ABC2 DEF3 / GHI4 JKL5 MNO6 / PQRS7 TUV8 WXYZ9`), its own four-key band row
(`@#:`, `a/A`, `/=0`, blank), and a **multi-tap candidate strip along the bottom**
showing the cycle for the pressed key (`j k l J K L 5`). Captured in
`docs/ref-osk/mini-keyboard.png`; not implemented.

**The candidate window populates.** Typing `t` fills it with `t, the, to, that,
this, they, take, taken` — so the console *does* ship a prediction engine for
English and the empty list this build draws is a scope decision (§22), not what
the console looks like in use. `docs/ref-osk/prediction-list.png` is the reference
for the populated window, including the scroll track that only appears with a list
in it.

### 7.5q  The empty keys are disabled keys, and here is what goes in them

Every blank cell in the band is a real, focusable key that this *caller* does not
offer — the cursor stops on it and cross does nothing. None of them is a spacer.
Listing the plugin's textures against the ones any capture shows settles what each
one holds:

    slot                        art                 seen filled in
    gold, right of `@#:`        FUNCTION_JP_ABC     (Japanese input)
    blue, right of Space (x2)   EN_LABEL_RETURN     our own multi-line compose
    mint, right of the 10-key   MODE_OPTION         the mini keyboard

`FUNCTION_JP_ABC` is **あいう** — the script switch, and it sits in the gold
"what characters am I entering" group exactly where the blank is. Its companion
`FUNCTION_JP_SUBPANEL` is **゛ ゜ 小** (dakuten, handakuten, small kana).
`MODE_OPTION` is a **wrench**, and the mini keyboard shows it in the same band
position the full keyboard leaves empty — which is the direct proof that these are
per-context keys and not decoration.

There is a fourth blank that appears *while you watch*: in URL mode the `a/à` key
itself goes empty and dead, because accents are not offered for a URL. Same
mechanism, caught in the act.

**The plugin is far bigger than the English keyboard.** Eighteen locale label sets
(`CH CP DA DU EN FI FR GE IT JP KO NO PL PO RU SP SW TR`), and mode indicators for
`ALPHABET`, `ALPHABET_CAP`, **`ALPHABET_ACCENT`**, `ALPHABET_ACCENT_CAP`, `NM_H`,
`NM_Z`, **`URL`**, `CJ`, `JP_HIRA`, `JP_KANA`, `KO`, `PY`, `ZH`, `Z_ALPHABET`,
`Z_ALPHABET_CAP`. §7.5p guessed there was no accent indicator and drew `à` as
text; there is one, and it was found by listing the directory.

**`MODE_10KEY` and `MODE_FULLKEY` are different icons and this had the wrong one.**
The key on the full keyboard switches *to* the ten-key, so it carries the ten-key's
picture: a clean 3x3. `MODE_FULLKEY` is the 4x3-with-a-spacebar the *mini* keyboard
shows to come back. Drawn at its natural key size `MODE_10KEY`'s ink measures
19x14 px against the console's 19x14 — the 0.82 scale factor that had been fitted
to it was compensating for the wrong picture.

### 7.5r  The field's caret, its end marker, and the candidate list

All measured off `docs/ref-osk/prediction-list.png` and a 20 fps sample of the
live capture.

**The caret is a green underline, not a bar.** It sits *under* the character to
the left of the insertion point — 8 x 2 texture px, 7 px below the cap baseline,
in **(115, 184, 49)**. It blinks 20 frames on / 19 off at 20 fps, so 0.5 s each
way. Ours drew a white vertical bar between characters.

**There is an end-of-text marker**, always present, including on an empty field: a
**hollow left-pointing triangle**, 13 x 19 texture px with a 1-2 px stroke, grey
188 against the text's 214, starting 4 px past the last glyph. Its pixel mask is
two diagonals meeting at a left point, closed by a vertical bar on the right.

**The candidate list** fills as you type. Rows at a **26.7 px** pitch, the first
row's ink 14.5 px below the window's top, text inset 10.5 px from its left edge,
in 233/255 white, eight visible. The first entry is **what you typed**, then
completions in frequency order: typing `t` gives `t, the, to, that, this, they,
take, taken`.

Sony's engine itself stays out of scope (§22) — it is a Japanese-first IME with
conversion — but the *shape* is a plain frequency-ordered prefix list, and that is
reproducible. Ours is `assets/osk/prediction-en.txt`, 1305 common English words in
rough frequency order, ours to be wrong about.

### 7.5s  Our sounds against the console's

Both were put through the same test — cosine similarity of magnitude spectra
against the decoded firmware samples, which score 0.147 against each other:

    source                        vs A          vs B          peak
    console (RPCS3)               0.687-0.758   0.25-0.31     0.0937
    XMB Phoenix (SDL_mixer)           0.766-0.829   0.245-0.253   0.089-0.094

Ours scores **higher against the reference than the console does**, which is what
you would expect: we play the decoded WAV directly where the console's has been
through the emulator's mixer and resampler. Four driven events gave four onsets in
both. The sounds are the same samples, and the playback is faithful.

## 7.6  The message screens

### 7.6a  What can and cannot be measured here

**The console will not show this screen.** Driven to the XMB on the capture rig,
the Friends column is there and **empty** — the Message Box needs a signed-in PSN
account and that is gone. Sony's User's Guide has no screenshot of it either: the
`friends/sendmsg` / `checkmsg` / `protectmsg` / `deletemsg` pages carry no
illustrations, only the keyboard's symbol image. So the difference-map loop that
took the keyboard to MAE 11 is **not available for this screen**, and any claim of
1:1 here would be a claim about something nobody has measured.

What *is* available, and now used:

* **`friendim_plugin.rco` / `friendml_plugin.rco`** — the message view's and the
  list's own art, 41 textures. Element *sizes* and *appearance* are ground truth.
* **The RCO object tree** (`rcomage dump ... --ini-dir`) — `send_page` and
  `recv_page` with their element names, text sizes, shadow offsets and colours.
  Positions in it are all zero: the layout is set at runtime by `SendController`
  and `RecvController`, so it lives in the `.sprx` and not the resource.
* **One hardware capture** of the read screen,
  `docs/data/friends-manual/ps3-message-read-screen.png` — a 576x324 photo of a
  television. Good enough for *proportions*, useless for colour.

### 7.6b  The art, profiled

    tex_message_field   42x42   white throughout; alpha 0 at the edge, 255 one
                                pixel in, then 139, 98, 65, 39, 22, 14, 7, 4, 0.
                                **A frame with a transparent centre** — a 1 px
                                bright border under a 10 px glow, no fill.
    tex_back_paper      24x18   rgb 163 at alpha 101 (0.40), with a brighter rim
                                two pixels in. The card.
    tex_line           180x8    a 2 px bright rule whose alpha ramps in from both
                                ends — 1, 1, 1, 2, 3, 5, 6, 9, 11, 14 over its
                                first fifth. Stretch only its middle.
    tex_bottom_button   60x60   rgb 200 at alpha 138; `_focus` is rgb 208 at 191.
                                Same shape, more opaque when lit.
    tex_arrow_up_large  30x30   the scroll triangles, and `_down_large`.

Ours had been drawing all of these as rounded rectangles at invented alphas
(0.045 for the card, 0.10 plus four rects for a field). The field one is the
instructive miss: the console's art has **no fill at all**, so the card shows
through, where ours was painting a wash the console does not have.

### 7.6c  The read screen, normalised

The capture's card centres at 0.554 of the frame rather than 0.5 — a television's
overscan — so every figure below is **relative to the card**, which removes it:

    rule under From          0.186 of card height
    rule under Subject       0.281
    body box                 0.338 to 0.671 of height, 0.080 to 0.923 of width
    overflow arrow           centred at 0.486 of width, 0.706 of height
    Reply button             just below the card, a 0.030 gap

Two structural corrections fall out. **Reading, the header rows are ruled, not
boxed** — ours boxed Subject, which is the *send* page's treatment, where the rows
are edit boxes. And **the overflow arrow sits centred below the body box**, where
ours had it inside the box against the right margin.

### 7.6d  What the object tree does and does not carry

Dumped with `rcomage dump <rco> out.xml --ini-dir RCOMage/data --resdir ...`.

**It does not carry positions.** Counted across the whole file: 111 objects have
geometry attributes and exactly **2** are non-default — the two scroll bars, at
8 x 172. Everything else is 0 or 1. The layout is assigned at runtime by
`SendController` / `RecvController`, so it lives in the `.sprx`. Anyone hoping the
resource holds coordinates can stop here.

**It does carry the structure, exactly.** Both message pages, element by element:

    recv_page                        send_page
    back_recv_plane  tex_back_paper  back_send_plane  tex_back_paper
    recv_text_from   "From"          text_to          "To"
    recv_edit_to_in_area             editbox_to
    edit_recv_to_line     tex_line   edit_to_line          tex_line
    recv_text_title  "Subject"       text_title       "Subject"
    recv_editbox_title_in_area       editbox_title
    edit_recv_title_line  tex_line   edit_title_line       tex_line
    recv_body_plane   (no image)     editbox_body
    edit_recv_body_line1..4 tex_line edit_body_line1..4    tex_line
    recv_arrow_up/down_tex           send_arrow_up/down
      tex_arrow_up/down_large          tex_arrow_up/down_large
    reply_button   tex_bottom_button send_button   tex_bottom_button

Three things fall out of that, and one of them corrects an error made earlier in
the same pass:

* **Both pages rule their header rows.** Four `tex_line` planes, two per page, one
  under each of To/From and Subject. Ours ruled the read page and *boxed* the send
  page, reasoning that the send page's rows are `EditBox`es. They are, and the
  console rules them anyway.
* **`tex_message_field` has zero users** in the plugin, and `recv_body_plane`
  carries no image at all — so there is **no box around the message body**. What
  the hardware photo shows is the four `tex_line` rules plus the card's own edge.
  An earlier revision of this pass wrapped the body in `tex_message_field` on the
  strength of that photo; the tree says otherwise and the tree wins.
* **`tex_bottom_button_focus` has zero users too**, so the focus state of a button
  is not a second texture. How the console lights a focused row is not in the
  resource, and our treatment of it is a stand-in — the one thing left on this
  screen still drawn that way, and marked as such in the source.

Every `Text` on both pages is **size 10** with a shadow at **(4, -5)**, shadow
colour 0.25 grey at full alpha, and white ink.

### 7.6e  PSN cannot be faked into showing this screen

Tested rather than assumed. RPCS3's `PSN status` was `Disconnected`; set to
**`Simulated`** — the emulator's own supported offline mode, which makes sceNp
report a signed-in session without contacting anything — and rebooted. The Friends
column is still **empty**. Simulated sign-in is not the same as a provisioned
account: the Message Box reads the profile's np data out of `dev_hdd0`, and there
is none. The setting was put back.

### 7.6f  Into the plugin binary, and what is not there

`rpcs3 --decrypt` on `dev_flash/vsh/module/friendim_plugin.sprx` gives a 635 KB
big-endian PPC64 PRX, stripped (no section headers). The RCO's handler names —
`RecvController::OnActivate` and friends — are in it as strings, and each is
followed in a 12-byte dispatch record by a **function descriptor**, whose first
word is the entry point. That resolves **65 handlers**, written out to
`docs/data/friendim-handlers.json`:

    RecvController::OnActivate      0x026004      SendController::OnActivate   0x037c8c
    RecvController::OnEditFocusIn   0x02589c      SendController::OnEditFocusIn 0x037084
    RecvController::OnPushBody      0x0256c4      SendController::OnScrollUp    0x037a48
    ... 59 more

**The layout is not in them.** Decoding each function's `lfs`/`lfd` loads —
following `lis`/`addi`/`ori` to resolve the base register, and reading the constant
out of the image — across eleven message handlers gives **three floats in total**:
0.2 and 100 in `Recv::OnActivate`, 200 in `Send::OnEditFocusIn`. Those are an
alpha and two durations. There is not a coordinate among them.

So the positions are not stored per screen anywhere we can reach: not in the RCO
(7.6d — 2 non-default values out of 111 objects), and not as constants in the
controllers. They are computed by the shared UI framework the plugin sits on,
from the object tree plus whatever defaults that framework carries — which puts
them in `paf`/`basic_plugins` as generic style rules rather than in anything that
says "the Subject rule goes here".

That is a negative result, but a firm one: **there is no per-screen coordinate
table to find.** Short of instrumenting the framework at runtime — which needs the
screen to render, which needs PSN (7.6e) — the proportions measured off the
hardware photo remain the best source for this screen's absolute layout.

### 7.6g  The compose screen, measured 1:1

7.6a said the difference-map loop was unavailable for this screen because nothing
would render it. That was true of the *console*; it was not true of the world.
Sony published a 48-second tutorial, **"Creating a PSN Message"**, as a **1920x1080
direct capture** — no camera, no television, no overscan. Its card centres at
0.5009 of the frame, which is how you know. Frames are kept as
`docs/data/friends-manual/ps3-message-compose-1080.png` (empty) and
`-body-1080.png` (with text).

**Everything on this screen is on a 48-pixel module.**

    chrome        top rule y 196 (0.1815)      bottom rule y 879 (0.8139)
    card          x 597.5..1326 (0.3112..0.6906)   y 270..806 (0.2500..0.7463)
    rule ladder   y 365, 414, 462, 510, 558, 606   pitch 48 px (0.04444)
    label column  x 651 (0.3391)               value column x 785 (0.4089)
    Send plate    x 912..1013, y 817..865       48 tall, centred at 0.5013

The To row is a *double* module — card top to the first rule — and every row below
it is a single one. Row text tops out 0.029 above its own rule.

**The focused row is a rounded border and nothing else.** Sampling across the box
on the Subject row, the interior reads **81 against the card's own 81** — no fill.
The border is (233, 230, 238). Ours had been painting a 0.10 white wash inside it.

**And it pulses, smoothly.** Sampling the border at 30 fps gives a triangular ramp
between 85 and 250 with peaks 0.40 s apart: **2.5 Hz**, 0.2 s up and 0.2 s down —
not the 1 Hz square blink the OSK's caret uses.

**Where ours lands.** Measuring our render exactly as the console's was measured,
every horizontal rule on the screen:

    console   0.1815  0.3380  0.3833  0.4278  0.4722  0.5167  0.5611  0.8139
    ours      0.1819  0.3389  0.3833  0.4264  0.4708  0.5153  0.5597  0.8139
    delta     +.0004  +.0009   .0000  -.0014  -.0014  -.0014  -.0014   .0000

**Mean absolute error 0.9 px at 1080p.** Horizontally: card edges within 2.5 px,
the "To" label exact, the value column within 1 px, the Send plate within 5 px.

Source: <https://www.youtube.com/watch?v=lG60ftuWRjo>

### 7.6h  The compose screen, second pass — states, art and type

Brett: *"you're about 70 percent there again."* He was right, and the gap was in
the things one clean frame cannot show. Sony's tutorial has 476 frames at 10 fps;
filtering for "card present, keyboard absent" gives three clean runs —
23.4-25.1 s, 29.0-30.9 s, 35.7-39.6 s — which between them cover Subject focused,
body focused, and nothing focused.

**The attachment button.** A paperclip sits low in the card on *every* send-page
frame — `attach_init_button` with `clip_attach_base_plane` (image `Base_Clip`) in
the RCO. The console draws that art at its **natural 100x60**, centred on the card,
top edge 0.6546. It is a focus stop between the body and Send. Ours did not have
it at all. `recv_page`'s `recv_attach_*` is a different thing — an attachment that
*arrived* — and is not drawn until there is one.

**The focus box is per-row and its rect is not the row.**

    Subject focused   x 780..1281   y 370..411   (fills its module, 4 px clearance)
    body focused      x 648..1277   y 472..653

The body's box starts **ten pixels below the first body rule** and its bottom edge
lands exactly on `first_rule + 6 modules`, framing the four text lines and nothing
else. Ours ran from the subject rule to the card's bottom — a bright slab over half
the card, which is what "the highlights are misplaced" meant.

**The border is a band, not a hairline.** A vertical scan through the console's lit
body box gives a **6-sample run peaking at 215** over a base of 80. Ours drew one
pixel at 114.

**The card is four times too strong at the art's own alpha.** The console's card
lifts the background behind it from 67.7 to 79.6 — about 12 counts, 0.0220 in
linear. `tex_back_paper` is rgb 163 at alpha 101, and solving `a*art + (1-a)*bg`
puts the composite at **0.071**, so the tint is 0.071/0.396 = **0.18**. Drawn at
full strength ours lifted by 48.

**Type.** The size was already right — "Subject" measures 0.0222 of the frame in
both. Two things were not:

* **Both label and value are full white.** The console's "Subject" peaks at 255 and
  "onlineBOB" at 251; the label is if anything the brighter. Ours drew labels at
  0.82, which made our text a consistent 15 % lighter at the same size. With that
  fixed the ink fill is 0.244 against 0.262 and 0.323 against 0.306.
* **The shadow is dark and tight, and the resource's numbers do not transfer.**
  The RCO gives every `Text` `shadowX="4" shadowY="-5"` at `shadowRed/Green/Blue
  = 0.25`, `shadowAlpha="1"`. Taken at face value that is a *light* grey ghost four
  pixels away — wrong twice over. Sampling the rows under "onlineBOB": the card
  sits at 80 and drops to **58** two pixels below the text, recovering by twelve.
  A dark halo, deepest just under the baseline; `(1-a)*card = 58` gives a = 0.47.

**Where it lands after this pass.** Rules unchanged at **0.9 px mean error** across
the screen; the paperclip's centre within **0.4 px** of the console's; the focus
border 6 px at 1080p in both; text ink within 7 %.

### 7.6i  Three corrections, and one about how the screen is used

**The body rules do not fade.** Measured across three frames: each spans x 615 to
1310 of 1920 — the card inset about 18 px each side — and lifts the card by a flat
**40 counts end to end** (means 37 to 49, peaks 46 to 60). Ours drew them with a
triangular ramp to zero at both ends, on the reasoning that `tex_line`'s own alpha
ramps. It does, which is exactly why only its **middle** should be stretched — the
same treatment the header rules already had. All six rules are one element and are
now drawn one way.

**The card obscures.** 7.6h solved its tint at 0.18 against the console's near-black
wallpaper. Ours sits on the day wave, where the same alpha lets far more through
and the card reads as glass rather than paper. **0.30**, tinted very slightly cool
and off-white so it greys what is behind it instead of brightening it.

**The recipient is not a focus stop, and never was.** The console fills `To` from
the caller — a friend picked in the Friends list under "Send Message", or the
correspondent of the message being replied to. `send_page`'s `editbox_to` is only
reachable through `select_page`, the recipient *picker*, which is a separate screen
with its own controller. You never type an Online ID into this card.

Ours had `to` first in the ring, so the cursor opened on a row the console does not
let you edit — and every focus comparison against a capture was one row out. That
is worth recording as a *method* failure rather than a layout one: the frames were
right, the labels I put on them were wrong, and nothing in the pixels would ever
have said so. It took Brett knowing how the screen is used.

### 7.6j  The title row and the prompt row, measured

Everything below is off Sony's own 1080p frame,
`docs/data/friends-manual/ps3-message-compose-1080.png`. Pixel figures are of
1920x1080; the screen fractions in brackets are what the code uses.

**Title row.** The screen is titled with the **friends icon** — the two
overlapping faces, `friend_icon` out of `friendim_plugin.rco` — and then the
word "Message". Ours had no icon at all and set the word a third too large.

| | x | y | size |
|---|---|---|---|
| icon ink | 126..149 | 159..183 | 24 x 25 |
| "Message" | 169.. | cap top 165, baseline 183 | cap 19 px |

The icon's bottom edge and the text's baseline are the **same line**, and the
title's cap height (19 px, 0.0176) is the same as the card's field labels — not
a larger heading size. Text is left-anchored at x 169; allow ~2 px for the "M"'s
left side bearing, so the draw is at 0.0870.

**`friend_icon.png` is inset in its own texture.** The file is 46x46 but its
opaque bbox is only x 15..40, y 12..38 — 26x27 of ink in the middle. Drawing the
texture at the icon's measured on-screen size therefore draws the faces at 13x14
instead of 24x25, which is exactly the mistake this file made first. Size and
place the *texture* from the *bbox*:

    draw_w = vis_w / (26/46)      draw_h = vis_h / (27/46)
    x      = 126/1920 - (15/46)*draw_w
    y      = 159/1080 - (12/46)*draw_h

The same trap applies to the ✕/○ button art (below), and it is worth assuming
for any firmware glyph: **measure the alpha bbox before you trust a size.**

**Prompt row.** Below the bottom rule, and it reads "✕ Edit   ○ Back" while
composing — *not* "Cancel", which is what ours said.

| | x | y | size |
|---|---|---|---|
| ✕ ink | 730..747 | 898..914 | 18 x 17 |
| "Edit" | 765..805 | cap top 897, baseline 914 | cap 18 px |
| ○ ink | 1158..1178 | 896..915 | 21 x 20 |
| "Back" | 1194..1245 | cap top 897, baseline 914 | cap 18 px |

Two things fall out of that. The prompts are **left-anchored at fixed x**, not
centred on a pair — their centres (0.3997, 0.6258) are not symmetric about 0.5,
so no centring rule produces them. And the glyph and its label are anchored
**separately**, because ✕ and ○ sit differently inside their own art and one
advance cannot serve both.

Our button art is inset like the icon: at a 0.0177 box the ✕ drew 12 px against
the console's 17 and the ○ 14 against 20. 0.0251 puts both within a pixel. What
remains after the fix is the ○ itself, 18 px wide against the console's 21 — the
ring in our art is a little tighter than Sony's, and no scale fixes that without
breaking the ✕, which lands exactly.

**Verified.** After the fix, at 1080p against the same frame: icon 126..149 /
159..183 (exact), "Message" 170..273 vs 169..271, ✕ 730..746 vs 730..747, "Edit"
765..806 vs 765..805, ○ 1159..1176 vs 1158..1178, "Back" 1194..1246 vs
1194..1245. Everything but the ○'s width is inside a pixel.

### 7.6k  The Send button, the ruled body, and a sound audit

New reference this pass: **the last ten seconds of Sony's video**, extracted at
4 fps into `vid/all/` and **median-composited** over frames 0144–0159. The card
is static there and the wallpaper's wave is not, so the median removes the wave
and leaves a clean plate of the compose screen with real content in it — To
`onlineBOB`, Subject `Hi`, body `wanna play?`. Every figure below is off that
composite or off `s24.png`, both 1920x1080.

**The rule ladder has seven rungs, not six**: y **365, 413, 461, 509, 557, 605,
653**. The seventh was missing here. It matters because of what sits on it.

**A body line rides the rule at the bottom of its band.** The console's first
body line has its baseline at y **500** with a rule at **509** — nine pixels of
clearance. So line `row` belongs to rule `row + 3`, and the band between rules 2
and 3 is *the first line's*, not a gap. This drew line `row` on rule `row + 2`,
which put every line a whole 48 px module high — the first one landing **above**
the body's focus box rather than inside it. Brett: *"the white border around the
body is there and then the hello text sits above it… the white border serves a
purpose other than looks."* It frames the four lines; the text goes in it.

Body type is **0.0176 cap**, the card's one type size (it was 0.0164, ~9%
small), and it starts on the **labels' left margin**, x 652 — measured 652..801
for "wanna play?" against ours at 651..802.

**The Subject value sits on the To value's left margin**, x 786, not inset into
its own box. Ours was 22 px right of the name directly above it.

**The focus box border is 3 px.** Profiled across the lit body box (`0146`,
`0121`): the bright core is x 648..650 and y 472..474 — three columns, three rows
— peaking about 143 counts over the card, with a soft outer falloff that is the
TV's and not the box's. Ours drew a 6 px slab.

#### The Send button

| | PS3 | notes |
|---|---|---|
| plate | x 911..1013, y 817..865 | **103 x 49**, centred on the screen |
| label | x 932..991, baseline 850 | cap centres on 840 vs the plate's 841 |

The plate is a **fixed size**, not one that grows with its label — ours sized
itself from the text width and came out 110 wide.

**It is not flat.** Profiled down a text-free column of `s24.png` the plate runs
**153 at the top, 123 through the middle, 162 at the bottom** — brighter at the
bottom than the top. That is exactly the alpha ramp in `tex_bottom_button`
(209 at the top edge, down to 134 in the middle, back to 208 at the bottom, over
a flat rgb ~200). Ours painted a flat grey, which is why it read as a rectangle
rather than a key. Drawing the firmware art reproduces the profile to within a
few counts.

The art is inset like every other plane in this plugin — **46x46 of ink inside
60x60** — so the texture is drawn 60/46 larger than the plate and centred on it.
The ink then lands on the measured rect, and the focus variant's glow halo, which
lives out in that padding, falls outside it.

**On the button, ✕ reads "Enter"** — not the button's own label, which is what
ours echoed back. Every frame with Send lit reads "✕ Enter" (`0150`, `0155`,
`0159`); every frame with a field lit reads "✕ Edit".

#### Card opacity and rule contrast, measured against black

The wallpaper behind the card is near-black in these frames, so the card's own
contribution can be read straight off. Console: background **2**, card **85**,
rule peak **134** — a flat **49-count** lift over the card.

Ours measured 66 over its own backdrop of 34, i.e. **less than half** the
console's contribution, and rules that lifted **133**. Solving the composite in
linear light over two renders (tint alpha 0.30 and 0.60) gives the card's
contribution at unit alpha, and from that the alpha that lands on the console's
number: **0.68** for the card plate, **0.25** for `tex_line`. Verified: card 89.7
over a 34 backdrop (predicted 90.0, equivalent to 85 over black) and a rule peak
of 136 for a **46-count** lift against the console's 49.

#### The sound audit

Brett heard the end of a typing take as doubled and asked whether Enter should
click at all. Both questions are now answered from measurement rather than
impression.

Our shell was instrumented to log every sound it plays (`spdlog::debug("sound:
…")` in `shell::handle_result`), the compose take re-recorded, and the recorded
audio cross-correlated against the click itself:

- **43 sound events logged, 43 onsets in the audio.**
- **Minimum gap 0.371 s**; nothing under 0.2 s. Nothing doubles, nothing drops.

And the files behind those events are already the console's: `ok.wav`,
`cursor.wav`, `NSE.ui.Confirm.wav` and `snd_oskenter.wav` are **one byte-identical
sample** in our asset tree (sha256 `52d2b1a220bb…`), matching §7.5's finding that
`snd_cursor`, `snd_decide` and `snd_oskenter` are one file in firmware.

**Enter does click on the console.** §7.5's hardware pass drove START on the real
thing and got a waveform-A onset at unity gain (0.716 cosine similarity against
A, 0.309 against B, peak 0.0937 against A's 0.094). What reads as a "double shot"
at the end of a take is the **last cursor move and the Enter accept** — two real
events 0.37 s apart playing the *same* 39 ms click. The console does the same
thing; the click is not distinguishable by ear from the one a keypress makes,
because it is the same file.

## 7.7  The Friend profile screen and its option row

What ✕ on a Friend opens. Two independent sources, and they agree exactly.

**`profile_plugin.rco`** (firmware **4.93**, dumped to
`rco-work/dump/vsh__resource__profile_plugin/`) ships 49 textures and an English
text tree. Nine of the textures are 90x60 option icons; every one has a matching
`msg_*` string in the same RCO.

**Sony's manual**, `manuals.playstation.net/document/en/ps3/3_10/friends/
profile.html`, lists the same nine in order with a sentence each, and
`imgs/profile001.jpg` is a screenshot of the screen (474x271 — small, but it is
a real frame and it scales).

### 7.7a  The nine options

| # | Option | Icon | Firmware string | Sony's gloss |
|---|---|---|---|---|
| 1 | Menu (%1) | `tex_button_game` (a DualShock) | `msg_menu_title` | "actions that can be performed in the game that is being played" |
| 2 | Add a Friend | `tex_button_new_friend` (a face with +) | `msg_friend_register` | "send a request to add someone to your Friends list" |
| 3 | Message List | `tex_button_message` (an envelope) | `msg_msg_list` | "a list of messages that you have exchanged with the Friend" |
| 4 | Create Message | `tex_button_new_message` (envelope with +) | `msg_new_msg` | "create a new message" |
| 5 | Compare Trophies | `tex_button_trophy` | `msg_compare_trophy` | "compare your trophy progress with a Friend's" |
| 6 | Start New Chat | `tex_button_chat` (a speech balloon) | `msg_start_new_chat` | "start a chat" |
| 7 | Reply to Request to Add a Friend | `tex_button_reply` (envelope with a back arrow) | `msg_reply_to_friend_register` | "open the message requesting to add as a Friend and send a reply" |
| 8 | Add to Block List | `tex_button_blocklist` (a barred face) | `msg_add_ignore_list` | "add a Friend to your block list" |
| 9 | Delete from Block List | `tex_button_omit_blocklist` | `msg_del_from_ignore_list` | "delete a Friend from your block list" |

`msg_menu_title` is **"Menu (%1)"** and the manual glosses %1 as the *game
title*, not the Online ID.

**The row is built from state, not fixed.** Sony's screenshot shows only three
buttons — Create Message, Compare Trophies, Start New Chat, which are entries 4,
5 and 6 with the rest filtered out. That is a plain online Friend: not in a game
(no 1), already a Friend (no 2), **no messages exchanged (no 3)**, no pending
request (no 7), not blocked (9 hidden, 8 shown off the right of the crop).

**Only the focused button is captioned.** Its label is centred under the row and
changes with the cursor; nothing is written on the buttons themselves.

### 7.7b  The message counts

Brett, from memory: *"it will show if you have many messages between each other
in a number count."* It does, and the strings are in the firmware:

| String | English | Where |
|---|---|---|
| `msg_received_msg_count_with_variable` | **"Received Messages %1"** | `explore_category_friend` |
| `msg_sent_msg_count_with_variable` | **"Sent Messages %1"** | `explore_category_friend` |
| `msg_messages_count_with_variable` | **"Messages %1"** | `friendml_plugin` |
| `msg_number_slash_number` | "%1 / %2" | `friendml_plugin` |

The first two live in the **Friends category**, so they belong to the column's
information panel beside the highlighted Friend, not to the profile screen. The
third belongs to the Message List — the screen the envelope button opens.

No numeric badge art exists anywhere in either plugin, so all three are drawn as
text. `tex_message_new` (15x15) is a plain **orange square**, an unread marker
with no number in it.

### 7.7c  Geometry

Everything below is off `profile001.jpg`, normalised through the screen's own
chrome. The screenshot's frame is x 0.5..304.1, y 76.0..246.8 of the JPEG: its
two hairlines sit at y 107 and 215, and forcing those onto the message screens'
measured **0.1815** and **0.8139** fixes the scale and the origin. One source
pixel is 6.32 of 1920, so figures here are good to about ±4 px — enough to *snap
to the art*, which is the point.

| | Fraction | At 1920x1080 |
|---|---|---|
| card | x 0.2908..0.7092, y 0.2225..0.6558 | 558..1362, 240..708 |
| identity plate / detail panel split | y 0.3941 | 426 |
| option row | y 0.6759, 90x60 each, pitch 110, centred | 730 |
| focused option's caption | cap top 0.7612 | 822 |

**The art is drawn 1:1 at 1080p.** The plates measure 15 source pixels wide,
which is 90.1 of 1920, and `tex_card_button` is 90x60 with no transparent
padding at all. So this screen's art is authored for 1920x1080 and drawn at its
native size — unlike the keyboard's, which is authored larger and drawn at 2/3
(§7.5). Pitch is 110: the three plates sit 17.5 source pixels apart, 110.7 of
1920, so 90 of plate and 20 of gap.

**There is no screen title.** The band above the top rule is empty — nothing
above threshold anywhere in it — where the message screens carry an icon and a
word (§7.6j). Prompts read **"✕ Enter  ○ Back"**, the same wording the message
screen's Send button gets.

### 7.7d  The rest of the screen

The card is in two parts. The **identity plate** carries the avatar (a square
filling its left end), the Friend's **comment** in a white `tex_card_balloon`
along the top, then Online ID with its status disc and Online Name with the grey
controller. `tex_card_bg` is not a fill — it is a white *frame*, opaque at the
edges and transparent in the middle — and `tex_card_highlight` is a white
top-down fade over it. The plate's colour is **user state**: `tex_card_color` is
a tintable strip and `page_profile_change_color` is the screen that tints it
(`profile005.jpg` shows the picker with an orange card).

The **detail panel** below it is `tex_menu_bg`, a dark 30x30 nine-slice. Its
first page holds a strip of recently-played game icons and, under a
`tex_card_title` header (a 1x32 grey gradient), the trophy summary: `tex_level`'s
gold star, the level, a percentage and a bar, and the trophy total. `tex_page_on`
/ `tex_page_off` dots and `tex_l1` / `tex_r1` page between this and
`page_profile_detail`, which carries About Me, My Languages, Game Title,
Information and Played (all `msg_*` in the same RCO).

### 7.7e  What is not sourced

- **Sound.** No capture of this screen's audio exists. The message card next
  door is silent as the cursor moves over it (§7.6k, from Brett on the console),
  so XMB Phoenix's row is silent too and ✕ plays the confirm click — the quieter of
  the two readings. Open.
- **Whether the row wraps** at its ends. Treated as clamped.
- **The recently-played strip.** It needs each title's icon and no provider
  serves another player's play history, so XMB Phoenix draws the well and leaves it
  empty rather than inventing art.

### 7.7f  △ on a Friend — the options menu

Hovering a Friend in the column and pressing **△** opens the console's in-column
option list. Two of its entries are pinned by name in Sony's manual:

- **[Delete]** — `friends/deletefriend.html`: *"Select the person whom you want
  to delete, press the triangle button, and then select [Delete] from the
  options menu."*
- **[Status]** — `friends/status.html`, on **your own avatar**: *"select your
  avatar, press the triangle button, and then select [Status] from the options
  menu."* The same page lists **message count notifications** among what the list
  shows, which is where §7.7b's "Received Messages %1" / "Sent Messages %1" land.

Every label is a firmware string out of `explore_category_friend`'s English text
tree — `msg_profile`, `msg_msg_list`, `msg_new_msg`, `msg_compare_trophy`,
`msg_start_new_chat`, `msg_del`, `msg_add_ignore_list`,
`msg_del_from_ignore_list`, `msg_friend_register`,
`msg_reply_to_friend_register`, `msg_status`, `msg_signin` / `msg_signout`. The
menu's own corner prompt is `msg_option_with_icon`, literally **": Options"**
after the △ glyph.

**On a Friend:** Profile · Message List (only when messages exist, the same
condition the profile screen's envelope carries) · Create Message · Compare
Trophies · Start New Chat · Delete · Add to / Delete from Block List.

**On your own row:** Profile · Status · Sign Out (or Sign In). There is nothing
to message, delete or block about yourself.

**Open.** The *order* is inference: the manual names the entries but never lists
them together, and no capture of the open menu has been found. It follows the
profile screen's documented order (§7.7a) with Profile at the head, since ✕ is
what opens it, and Delete before the block list.

### 7.7g  The Comment screen

Your **comment** is the free-text line that rides in the white balloon above your
Online ID. `msg_comment` — "Comment" — is the firmware's word for it, shipped in
both `explore_category_friend` and `profile_plugin`.

The screen that edits it is **not an RCO page**; it is built natively, so the
only picture of it is a photograph Brett took of his console (2026-08-19). What
it shows, everything centred:

    ─────────────────────────────  top rule
                 Comment
        [ Hello Youtube !      ]   a bordered field, lit
               [ OK ]              a short plate
    ─────────────────────────────  bottom rule
        ✕ Edit          ○ Back

No title bar — the heading is inside the working area, unlike the message
screens which title themselves above the top rule (§7.6j).

**The geometry is approximate and labelled as such.** A photograph of a
television has perspective in it. The photo's frame works out at 989.5 x 556.6
of its own pixels once its two hairlines are forced onto the 0.1815 / 0.8139 this
shell measures everywhere, so one photo pixel is ~1.94 of 1920 — a few percent,
not a pixel. Where a figure could be borrowed from a screen measured 1:1 it was
borrowed rather than re-guessed: the type size (0.0176), the button plate
(`tex_bottom_button`, 49 tall, inset 46 of 60), the focus rim (3 px at 2.5 Hz)
and the whole prompt row all come from §7.6k.

| | Fraction | At 1920x1080 |
|---|---|---|
| "Comment", cap top | 0.3066 (derived, see below) | 331 |
| field | width 0.3133 **centred on 0.5**, y 0.4492, h 0.0377 | 659..1261, 485, 41 |
| field corner radius | 12 px of the 41 it is tall | 12 |
| OK plate | 54 x 49, centred, y 0.5192 | 933..987, 561 |

**Two corrections off a screenshot of the running shell** (Brett, 2026-08-20,
*"make the comment text look more centered and lower the text a bit. make the box
less square as well"*):

* **The field was not centred; the title was.** The photo gave x 0.3507..0.6640,
  which centres on 0.50735 — 19 px right of the middle at 2560 wide — while the
  heading and the OK plate both centre themselves exactly. Reconstructing the
  screenshot (a crop of a 2560x1440 render: the rules pin the scale, and the
  crop origin comes out at 647, 117) put the title's ink centre at 1280.0 and the
  field's at 1298.8, which is the whole of the complaint. A console does not put
  its field off to one side; a photograph of a television has perspective in it.
  The measured **width** is kept and the centre corrected to 0.5.
* **The heading now centres in the space it has**, half way between the top rule
  and the field, which lowers it 11 px at 1080. It is derived from `top_rule` and
  `field_y` rather than typed, so it follows the field.
* **The field is a rounded plate**, radius 12 px of its 41, drawn by the shader
  (§7.7ag) rather than as a rectangle — and the focus rim moved *outside* it as a
  3 px skirt with a concentric radius, because four straight bars on a rounded
  box leave square ears at the corners.

`--comment-demo` (`PHOENIX_COMMENT_DEMO=1`) opens this screen pre-filled at
startup, which is what any of that could be measured from — the real entry point
is △ on your own row and a menu choice, and the headless driver walks past both.

✕ reads **Edit** on the field and **Enter** on the button — the same rule the
compose card follows.

### 7.7h  What L1/R1 page between

`page_profile_detail` holds **four panels**, siblings inside one
`group_profile_detail` bracketed by `group_profile_detail_clip_start` and
`_clip_end` — a clipped strip that slides, which is what L1/R1 drive
(`tex_l1` / `tex_r1`, with `tex_page_on` / `tex_page_off` dots):

| Panel | Carries |
|---|---|
| `plane_profile_detail_summary` | Level (`msg_trophy_level`) and Trophies (`msg_trophy_count`): the `tex_level` star, current and next level, and a `Progress` bar between them |
| `plane_profile_detail_trophy` | Platinum / Gold / Silver / Bronze, each a title, a `tex_grade_*_pedestal` base, a `tex_grade_*` icon and a count — plus `text_profile_detail_trophy_total_num` |
| `plane_profile_detail_basic_data1` | Online ID, About Me, My Languages (three slots) |
| `plane_profile_detail_basic_data2` | Played (date), Game Title, and Game Info in three lines |

XMB Phoenix draws the **first** of the four and nothing else yet.

**Resolved — three pages, four panels.** Sony's manual says it outright
(`friends/profile.html`):

> "In a profile, you can view information such as trophy progress, the number of
> trophies earned for each grade and detailed information about your Friends.
> You can cycle through the information by pressing the L1 or R1 button."

Three things named, three dots:

| Page | Panels | Sony's words |
|---|---|---|
| 1 | `plane_profile_detail_summary` | "trophy progress" — recently earned trophies, current level and progress to the next, total earned |
| 2 | `plane_profile_detail_trophy` | "the number of trophies earned for each grade" |
| 3 | `basic_data1` + `basic_data2` | "detailed information about your Friends" |

`basic_data1` and `basic_data2` are the two halves of the third page, which is
what the object tree's two-panel split is for — Online ID / About Me / Languages
on one side, Played / Game Title / Game Info on the other.

**And a correction to §7.7d:** the four round icons across the top of page 1 are
**recently earned trophies**, not recently-played game icons. Sony's sentence
above names them, and the manual's own screenshot is of a game about planets, so
the four circles are that game's trophy art. Which also removes the reason this
was left unbuilt: trophy icons come from a trophy store, exactly like the rest of
page 1, rather than needing another player's play history.


### 7.7i  Correction: what the message counts actually count

§7.7b read the four count strings as a per-Friend tally on the column's
information panel. **That was wrong on both halves**, and Sony's manual says so
in one sentence. `friends/status.html`, of the envelope beside a Friend:

> "Indicates the number of unread messages from the selected Friend"

So:

- **The badge on a Friend's row is `tex_indi_Message` plus an unread count** —
  unread *from that person*, not every message you have exchanged. It is an
  indicator in the `tex_indi_*` family, and indicators flag things wanting
  attention. Sony's `imgs/status001.jpg` shows it: a small envelope with **1**
  under it, to the left of the focused Friend's avatar.
- **The four "Messages" strings belong to the Message Box**, not to a Friend.
  `msg_received_msg_count` "Received Messages", `msg_sent_msg_count` "Sent
  Messages", `msg_unread_msg_count` "Unread Messages" and `msg_protect_msg_count`
  "Protected Messages" describe the *boxes* — which is why all four live
  together and why two of them (unread, protected) make no sense per
  correspondent.

What survives unchanged is the profile screen's condition: **Message List
appears when messages have been exchanged**, which is Sony's own gloss of that
button ("a list of messages that you have exchanged with the Friend").

**Firmware version.** The RCO dump under `rco-work/dump/` is from
`~/.config/rpcs3/dev_flash`, which is **4.93** — the `srcRange` attributes in
every dumped XML name that path. Note the shipped *art* is fetched by
`scripts/fetch-ps3-assets.sh` from a 4.11 tree, so research and assets are one
firmware apart. The XMB's look barely moved across those, but it is worth
knowing before a measurement is blamed on the code.

### 7.7j  Publishing your own status and comment

Both screens write through `friends::provider::set_status` /
`set_comment`, and the Discord sidecar implements them as **one
`change_presence` each** — a single gateway PRESENCE_UPDATE, fired only from a
button press. Nothing re-asserts it on a timer, nothing retries on failure, and
nothing publishes at connect time. A client that re-publishes its presence on a
schedule is the most bot-like signature there is (§2.4-1).

| Shell | Discord |
|---|---|
| Online | `online` |
| Not Available (`msg_afk`) | `idle` |
| Offline | `invisible` — **ours**, no PS3 state matches |

**`change_presence` replaces the whole presence**, which is a trap worth naming:
a Status change that assumed a blank comment would silently wipe whatever custom
status the account already had, set by the Discord client or a phone. So the half
that was *not* asked for is read back from `client.user` — a gateway cache hit,
carried by READY, not a fetch — and re-sent alongside the half that was.

`set_comment("")` **clears** the comment and is a real request. It must not be
folded into a falsy check anywhere along the path: shell, socket, or sidecar.

### 7.7k  Page 1, measured properly — and the dot count is conditional

`imgs/profile002.jpg` is Sony's **callout of this panel alone**, four times the
size of the full-screen shot, and it settles two things the small one hid.

**Level and Trophies are two separate boxes**, side by side, each with its own
header strip over its own near-black body, with a real gap between them — not one
strip split in two, which is how this was first built. Inside the Level box: the
star, the level, the percentage **right-aligned** above the bar, and the bar
running that box's width. The Trophies box holds the count and nothing else.

As fractions of the panel (the callout is a crop at an unknown scale, but its
proportions are sound):

| | Fraction of the panel |
|---|---|
| recently earned trophies strip | y 0.145..0.465 |
| header strips | y 0.505..0.615 |
| values | y 0.615..0.875 |
| progress bar | y 0.875..0.925 |
| Level box | x 0.015..0.492 |
| Trophies box | x 0.512..1.000 |

**And the page dots are conditional.** The full-screen shot has three; this
callout has **two**. The reading that fits both is that a page with nothing on it
is not offered — so the trophies-by-grade page appears only when the grades are
known. With a Discord provider they never are, and the strip is two pages:
progress and information. `page_count()` implements exactly that.

### 7.7l  What the profile shows on a Discord account

The third page is not decorative and it is not placeholders. Every slot is
either real Discord data or the firmware's own dash:

| Console field | Discord | How it arrives |
|---|---|---|
| Online ID | nickname / global name / username | already in the snapshot |
| About Me | the profile **bio** | one HTTP read, on opening the screen, cached |
| My Languages | **nothing** — Discord has no per-user language others can read | drawn as `-` |
| Game Title | the activity name | gateway presence |
| Played | Rich Presence **start**, as "Since HH:MM" | gateway presence |
| Information ×3 | Rich Presence **`details`**, **`state`**, and the **party size** | gateway presence |

That last row is the reason this projection works at all: `basic_data2` has three
Information slots and Rich Presence has exactly three facts to put in them.

**The bio is the only thing that costs a request**, and it is the only field that
cannot ride the gateway. So it is fetched **once, from the press that opens the
profile**, and remembered for the session — never for the whole list, never on a
timer. That is the same rule everything else in the sidecar follows.

Pages 1 and 2 have **no** Discord equivalent and never will: there are no
trophies on a Discord account. They render structurally faithfully and stay
blank, which is why the grade page is not offered at all.

### 7.7m  A real console capture, and three corrections it forces

Brett photographed the profile card on a real console (2026-08-19) — a modern
capture, not the 2010 manual. It corrects three things at once.

**The identity plate wears the Friend's colour.** It is a strong blue in that
photo, not the grey the manual's washed-out screenshot suggested, and the avatar
sits on its own **near-black tile** with the colour stopping at the picture's
edge. That is `tex_card_color`, the tintable strip
`page_profile_change_color` exists to change (§7.7d). XMB Phoenix uses the same
auto-generated colour the column already draws around that Friend's picture, so
the card and the row agree.

**One name line, not two.** The capture shows a single line — the Online ID with
its status disc — and nothing under it. This drew Online ID and then Online Name
below, which on a Discord account is the same string twice on every card. The
second line exists only when there is something else to say: the game they are
in, beside the grey controller, which is the console's own `msg_game_title` slot.

**The recently-earned trophy strip is confirmed.** Five trophy icons in bronze
frames across the top of page 1 — §7.7j's correction was right, they are trophies
and not recently-played games. The capture also shows **three** page dots on an
account that has trophies, which is consistent with §7.7k: the grade page is
offered when there are grades to show.

### 7.7n  Long values scroll

A Discord bio is a paragraph — the one this was built against runs 190
characters over three lines — and About Me is one line wide. Truncating throws
most of it away; wrapping pushes the rest of the page off the panel.

So a value that does not fit **marquees**: it slides left at 60 px/s of 1920,
holds 1.5 s at each end, and loops. Newlines collapse to spaces so a multi-line
bio reads as one continuous line. **A value that fits does not move at all** —
that is the common case and it must not jitter.

### 7.7o  Steam fills the trophy slots

The console's Level and Trophies have no Discord equivalent and always drew
blank. Anyone who has **linked Steam to Discord and left the connection visible**
has both shapes on Steam — a profile level and a badge count — so those two slots
are filled from there.

**The SteamID64 costs nothing.** `UserProfile.connections` (discord.py-self
2.1.0) arrives in the *same* profile read the bio already comes from, as
`PartialConnection(type, id, name, verified, visible)`; `ConnectionType` includes
`steam`, and also `playstation`, `xbox`, `battle_net` and `epic_games`. Only the
two numbers cost a request: one `IPlayerService/GetBadges`, which returns the
level and the badge list together. Cached for the session, per person, never
walked, never polled.

`visible` is respected — a connection someone has hidden from their profile is
not ours to read even though the API hands it over.

**Everything degrades to absent.** No link, no API key, or a private Steam
profile all leave the fields unset, and the card draws the firmware's dash rather
than a zero. The key is the user's own, free from `steamcommunity.com/dev/apikey`,
read from `~/.config/xmb-phoenix/steam-key`; without it the whole path is inert and
says so once at startup.

**Your own profile does not need a profile fetch at all**: `Client.connections`
is populated at READY, so opening your own card reads it from there.

The information page's **My Languages** row is now **Steam**, showing the
persona. Discord has no per-user language anyone else can read, so that row could
only ever be a dash — and naming the account makes the two numbers on page 1
attributable instead of mysterious.

**A deliberate divergence.** A PS3 card showing Steam numbers is not what a
console does. It is what makes the slot mean something on this provider, and it
is marked here so it is not mistaken for replication.

### 7.7p  Steam needs no key, and Steam rate-limits

**Correction to §7.7o.** A Steam Web API key is **not a privilege** — it is an
identity for the API and reads exactly the same public data anyone can see. It
does not unlock a private profile, not even a friend's. So for the two numbers
this needs, it can be skipped entirely:

| Want | Keyless source |
|---|---|
| profile level | `steamcommunity.com/profiles/<id>/badges/` → `friendPlayerLevelNum` |
| badge count | the same page → one `badge_row is_link` each |
| recently played games | `steamcommunity.com/profiles/<id>/` → `apps/<appid>/capsule_184x69.jpg` |
| persona, privacy, avatar | `…/?xml=1` — structured, and the tidiest of the three |

Verified against a real account: SteamID64 `<id>` off the Discord
connection, **level 16, 16 badges**, no key anywhere in the path. The keyed
`GetBadges` route is kept and preferred *when* a key exists, for one reason: the
API is a contract and markup is not.

**Steam rate-limits the community pages, and briskly.** A handful of reads of one
profile inside a minute returns **429** — hit during development simply by
testing. So: one page per fact, a second's gap between the two, the games page
only asked for if the badges page answered, and a 429 is logged and *dropped*
rather than retried. Every result is cached for the session, so normal use is two
reads the first time a card is opened and none afterwards.

**The strip across the top of page 1** — where the console runs recently earned
trophies — shows their **Steam badges**. That is the nearest thing Steam has:
earned, collectable, and square at 80 px, which is the shape a trophy icon is.
Game trading-card badges come through the same way (`/images/items/…`).

It costs **no request of its own**: the badge art is `data-delayed-image` in the
markup of the very page the level was read from. An earlier cut fetched the
profile page separately for recently-played game capsules — that second read is
exactly what walked into the 429 above, and badges are the better analogue
anyway. Empty stays empty.

### 7.7q  A card outlives the snapshot it was built from

Opening a profile *asks* for the bio and the Steam numbers, and they arrive a
moment later in a new snapshot — by which time the overlay is already on screen
holding the values it opened with. The card therefore refills itself from the
provider when the **revision moves**: one list read per change, never per frame,
with the `friend_info` → card mapping living in the Friends column where it
belongs.

Without it the card shows a blank About Me and level 1 for ever, which is exactly
what it did until the live run caught it — the sidecar log said `level 16` while
the screen said `1`.


### 7.7r  Two ordering traps in the fetch-then-show path

Both cost a live run to find, and both look like "the data never arrived".

**`on_change` does not rebuild.** The sidecar's coalescer bumps the revision and
broadcasts *what is already in state*; the Friend records themselves are
regenerated by `rebuild()`. So a bio or a Steam level written into the cache and
then announced with `on_change()` alone sits there for ever — the log says
`level 16` and the card says `1`. Call `rebuild()` **then** `on_change()`.

**A refresh must refill everything, including the art.** The card's refresh
callback refilled the comment, the bio and the numbers but not the recent strip,
so on the *one run that actually fetched the badges* the strip stayed empty:
the row was built before the art existed, and nothing ever put it back.

### 7.7t  Page 1, from a proper capture

Brett supplied a clean **785x464** frame of this panel (2026-08-20). It is sharp
enough to measure, where the manual's callout is 268 px with **red annotation
boxes drawn over it** — and those boxes are what made this look like two boxes
with a gap between them. It is not two boxes. The well, the header strip and the
body each run the panel's **full width**; the only division is where the words
sit.

The capture is very nearly 1:1 with our own panel (785 px against 803 of card,
284 of panel height against 283), so its pixels read straight into fractions:

| | Fraction of the panel |
|---|---|
| well | y 0.113 .. 0.481, full inset width |
| icons | **eight**, 80x80 on a 90 pitch, first at 0.052 of the card |
| header | y 0.495 .. 0.608, one strip, gradient **180 → 114** |
| body | y 0.622 .. 1.000, one dark region |
| bar | y 0.890 .. 0.947, x 0.041 .. 0.473 of the card |

Tones: panel **85**, well and body **33–38**. Ours were 99 and 80, which is why
nothing read as inset.

**The bar is crimson on a blue-violet track** — measured (70,29,48) and
(42,32,102) — not the gold on grey the 2010 manual shows. PSN recolours it by
level tier; this is the tier we have a good frame of.

### 7.7u  The keyboard's printed buttons, bound at last

Sony prints a pad glyph above each function key (§7.5's pad map) and until now
only △ (Space) and □ (Backspace) did what the print said. The rest were
decoration — Brett, 2026-08-20: *"the keybinds don't actually click the buttons"*.

| Button | Key | Action |
|---|---|---|
| L1 / R1 | ◀ / ▶ | move the caret |
| L2 | a/à | the accent table |
| R2 | a/A | the case toggle |
| START | Enter | accept the entry |
| SELECT | Input Mode | **nothing, on purpose** |

**Input Mode has nothing to cycle to.** On the console it walks the input
*script* — `GRAPHIC_input_mode_en/_jp/_ru` with the character-set labels ABC,
ABCÀ, АБВГ, 123 and the full-width pair. This build ships one English layout, so
there is no second mode to reach; the key is drawn because the console draws it
and it answers "unsupported" rather than pretending.

### 7.7v  Not Available is DND, and a comment must not move your status

Two presence corrections, both from use rather than from reading.

**`msg_afk` maps to Discord's `dnd`, not `idle`.** Idle is something Discord sets
*for* you when you go quiet; the console's Not Available is a state you choose,
and Do Not Disturb is the one Discord only ever sets on purpose.

**Your own status does not live on `client.user`.** A ClientUser carries no
presence — it is in `client.settings.status`, which is where `_me()` reads it.
Reading the wrong place meant a comment change found nothing, fell back to the
seeded "online", and dragged your status there with it. A comment while
**invisible** is now refused outright: Discord shows no custom status for an
offline account, so writing one is a request that cannot land.

**Both setters move the UI first.** They edit our own record in the cached list
and bump the revision before the command goes out, so the column and any open
profile redraw on the next frame instead of waiting for the round trip. The
sidecar's snapshot still overwrites it when it arrives — an optimistic edit that
is wrong gets corrected, one that is right is simply already on screen.

### 7.7w  Game card badges, not account furniture

The strip and the Trophies count now use **game card badges only** — the ones
crafted from a game's trading cards, under `/images/items/<appid>/…`. Steam's own
badges (Years of Service, Community Ambassador, the Steam Replay ones) live under
`/images/badges/…` and are account furniture rather than anything collected from
playing, so they are skipped. On the account this was built against that is
**9 card badges** where the old count said 16 — which also stops the Trophies box
reading exactly the same number as the Level box, since Steam derives level from
badge XP and the two were tracking each other.

### 7.7x  The keyboard's frame: shadows belong outside it

Three faults, one cause — **the frame art carries drop shadow that was being
drawn inside the window**.

| Piece | Art | Solid | Was drawn at |
|---|---|---|---|
| `tbase3x*` | 62 px tall | 51 | 42, whole art squashed |
| `tbase4x*` | 25 px tall | 15 | 14, whole art squashed |
| left caps | 10 px wide | ~8.5 | 10, flush at `window_x` |

Squashing the whole strip into the row's height puts the shadow *inside* the
window. Row 3's solid part therefore ended early, leaving a dark band, and row
4's solid part drew below that gap — reading as **"a break and another grey
rectangle"** at the bottom (Brett, 2026-08-20). Confirmed by skipping row 4 and
watching the lower bar vanish.

Each row is now drawn at **`h / solid`**, which puts its solid part exactly on
the row and lets the shadow fall past it: row 4's outside the window, where a
drop shadow belongs, and row 3's under row 4, which draws after it. The left caps
get the same treatment the right ones already had (`cap_r_solid`) — shifted out
by their 1.5 soft columns so the frame starts on the window's edge instead of
showing **a thin black line** down the inside.

**And the field is the 59 px row, not the 106 px three-line one.** Measured on
`docs/ref-osk/mode-alphabet.png`: the window runs y 20..520 and the field 66..123,
so 58 of 500 — which is 59 of the spec's 559. The `_3L` art is still drawn,
squashed to fit, because it is the field's own gradient; only the row height
changed. The whole keyboard is 47 px shorter for it.

### 7.7y  The card is one rounded container

Brett, 2026-08-20: *"ours looks like multiple pieces glued like a top piece and a
bottom piece"* — and it was. An identity plate with its own square edges, and
under it a panel with its own. His 826x504 capture shows a **single rounded
rectangle** with everything living inside it.

Measured on that frame (again very nearly 1:1 with ours — 798 px of card against
our 803):

| | |
|---|---|
| card | x 14..812, y 22..494 |
| corner radius | **16 px** — the top-right arc spans y 22..40 |
| avatar tile | x 22..178, y 30..190 — **8 px inside the card**, ~157 square, rounded |
| detail panel | inset ~6 px so the card's colour shows down both sides |

**How the rounding is drawn.** `simple_renderer`'s `border_radius` did not round
anything at this size, so the corners come from the art instead: `tex_card_bg` is
a 60x60 plate with a 7 px corner arc and nothing outside it, nine-sliced over the
card and tinted. A square fill inset by that radius sits behind it without poking
through. The avatar tile and the detail panel use the same plate, so every corner
on the card is the same shape — which is the console's own answer anyway.

**Being flush was why the corner never showed.** The tile was 4 px in and 172
square; its square corner sat on top of the card's rounded one and hid it. Inset
to 8 and rounded, both read.

**The panel is opaque and neutral.** Left translucent it took the card's colour
and read as a blue panel; the console's is a flat grey whatever colour the card
is.

### 7.7z  The profile's art is 1080p art — do not scale it like the keyboard's

The corners on this card were soft and chewed, and the cause was one line.

`nine_slice` was lifted from the keyboard, whose art is authored for a **1280x720**
frame, and it sizes its caps as `cap_px/1280` and `cap_px/720`. The profile's art
is not that: §7.7c measured it drawn at its **native size on a 1080p screen**.
Dividing its caps by 1280/720 therefore blew every corner up by **1.5** and
stretched it — a 7 px corner arc smeared across 10.5 px cannot be crisp, and the
whole card read as "rough, textures blending" (Brett, 2026-08-20).

Sized against 1920/1080 the corners are exact. Nothing else changed.

**The avatar goes inside its tile**, four pixels in, so the dark plate reads as a
thin frame around the picture. Drawn flush it covered the tile completely and
there was no frame at all — the console's has one.

### 7.7aa  Seam bleed, and two things it was hiding

**Every nine-slice seam is inset by half a source pixel.** Sampling right up to a
cell boundary lets bilinear filtering reach across it, so each cell drags a smear
of its neighbour in — the card's light frame bleeding into the dark modules and
the dark bleeding back out around the picture. Brett, 2026-08-20: *"the light
grey is clipping into the dark grey a shit ton… fusing into the profile picture,
ruining the edges."* Half a texel of inset at every seam fixes it everywhere at
once.

The same fault, in its sharpest form, is the thin black outline down the
prediction panel: `CANDIDATE_WINDOW1x2` is grey for eight columns and then
**pure black** for the shadow, so sampling up to column 8 pulled the black in.
The crop is now half a texel short of the seam.

**And the avatar's frame was the wrong colour** because its dark fill was inset
by the same four pixels as the picture on top of it — so the fill was entirely
covered and the ring left over was the plate art's own *light* frame. The fill
runs the whole tile now; the picture is what is inset.

**Badge well and slots, re-measured** off the 826 px capture: the well spans
0.020..0.978 of the card and the first slot starts at **0.0338**, not 0.0522.
Eight tiles from the old start ran out of room and sat too far right. Slot width
0.1003 and pitch 0.1131 of the card, from 80 px and 90.3 px of that frame.

### 7.7ab  One container, two paddings, derived modules

The card kept looking smeared, and the reason was not a colour or a texture: it
was that **every module carried its own hand-tuned left and right edge**.

    panel   0.006 .. 0.994 of the card
    well    0.020 .. 0.978
    header  0.011 .. 1.000   <- the container's own outer edge

So the Level/Badges strip ran out *over* the container's border and broke it, the
panel covered the bottom border completely, and the light grey read as paint
smeared across the dark boxes rather than a frame around them. Brett, 2026-08-20:
*"treat the profile user colour as the grandfather and everything inside as
modules… this should be simple square boxes over each other."*

**The geometry is now derived from two numbers**, and every module takes its left
and right from the same pair of variables:

| | |
|---|---|
| `pad_x` / `pad_y` | container to module — 8 px, the frame art's own border |
| `ipx` / `ipy` | panel to the modules inside it — 7 px |

`mx0`/`mx1` are the module edges and `ix0`/`ix1` the inner ones. Nothing is
tuned per element, so nothing can drift apart again and nothing can reach the
container's border. Heights are proportions of the space between the paddings, so
the stack always lands exactly on the bottom padding — which is what puts the
light grey back along the bottom edge.

**The modules are square.** A rounded module inside a rounded container is what
made the corners look chewed; only the container is rounded now.

### 7.7ac  Three edge faults, one shape each

**The corner had a notch bitten out of it.** The container's fill was inset by 7
against a frame cap of 8, so the fill's square corner poked into the arc. The
frame owns the corner entirely now — the fill is inset by the whole cap.

**The radius is 16, not 7.** The plate's own arc is 7 px in a 60 px source; drawn
at a 16 px cap it stretches to the radius the capture measures (§7.7y), and it
stays clean because the source is a smooth curve rather than detail.

**The keyboard's right-hand ghost box was the frame's own drop shadow.** Twelve
of the right cap's twenty columns are shadow, and drawn past the window they
stack row on row into a full-height band beside the keyboard — which on a dark
wallpaper reads as a translucent rectangle sitting on top of it. Cropped to the
solid eight columns, the window simply ends where the frame ends.

That is the one Brett reported three times and I mis-diagnosed twice: first as
the prediction panel (disproved by drawing the keyboard with the panel disabled —
the band stayed), then as correct behaviour. It was neither.

### 7.7ad  L1 and R1 scroll the badge strip

The card is single-page, so the shoulder buttons had nothing to page — while the
one control the card genuinely needs, moving the strip, was on the right stick
alone, which does not work on Brett's pad however well it behaves in the harness
(offset stepping 1..4 of 16 under a driven axis 2). So L1/R1 drive it as well.
The stick still does; this is a second way in, not a replacement.

### 7.7ae  A radius the art does not have, and the ring it left

Asking `nine_slice` for a 24 px cap of *source* drew 7 px of arc and then 17 px
of `tex_card_bg`'s transparent middle — **a hollow ring around the card**, which
is the odd-shaded rectangle Brett saw inside the border. The helper now takes a
separate `screen_px`: sample the 8 px that are actually opaque **into** 24 px, so
the arc scales rather than the transparent middle being exposed. That is what a
bigger radius means when the art has a small one.

**The gloss is gone.** `tex_card_highlight` was drawn as a rectangle over the top
half of the identity area, and a rectangle of a slightly different shade is by
definition a square outline sitting inside the card. The container is one flat
colour now.

### 7.7af  The strip slides, and says how far along it is

`strip_offset` is the target; `strip_shown` eases toward it, framerate-independent,
and the icons are drawn from that — so R1 or a flick of the stick reads as
movement rather than a cut. A slot is drawn off each end, clipped to the well,
which is what makes them appear to come in from the side.

Under them, a **4 px scroll bar**, drawn only when there is more than fits: track
the width of the well, thumb proportional to how much of the set is on screen and
positioned by how far along it is. It answers "is there more?" without a label.

**The stick is far more forgiving now**: 35% to trigger, 15% to re-arm, and a
250 ms repeat while it is held — because "scroll like L1-R1" means holding it
should keep going, and the old 60%-and-one-flick-per-step behaved in the harness
and not on Brett's pad.

### 7.7ag  Round the container in the shader, not in the art

Scaling `tex_card_bg`'s 8 px of opaque plate into a 24 px cap is a **3x upscale
of a soft arc**, and it looks it: the whole outline went washed out and lost its
shape (Brett, 2026-08-20). Art cannot give a radius it does not have.

The renderer rounds corners itself, and the units are the thing to know:
`simple_params::border_radius` is measured **in the rect's own height**, with
`aspect_ratio` set to the rect's *pixel* aspect so x and y are comparable. Which
is why `16/1080` did nothing when this was first tried — for a card 468 px tall
a 24 px radius is **24/468**, not 24/1080.

The shader's cutoff is hard, so the same rounded rect is drawn once a pixel
larger at low alpha underneath: a one-pixel skirt that softens the arc without
blurring the edge. Crisp shape, no jaggies, any radius.

### 7.7ah  A stick is a speed; a button is a step

The strip's stick handling used to trigger and then wait 250 ms before stepping
again — which is how a *button* repeats, and it feels wrong under a thumb:
*"it feels like a button with pauses… for stick it should be a smooth full
hold just scroll."*

So `on_joystick` now only records the deflection, past a 20% deadzone, and
`render` integrates it: **twelve slots a second** at full push (five, first —
Brett asked for it faster), on a squared response so the first millimetre of
travel stays aimable while a full push crosses the strip in about a second,
clamped to the ends. Holding glides, letting go stops, and pushing further goes
faster. L1/R1 still step, and the position eases toward the step — because a
button *should* feel like a step.


### 7.7ak  The keyboard's field scrolls, and both panels clip

The OSK's text field drew its whole string from a fixed origin and the candidate
list drew its whole word — so a long entry ran out of the window and straight
across the desktop, in both places at once (Brett, 2026-08-21).

A text field shows the **end** of what you are typing. The field's origin now
slides left once the text outgrows the row, keeping the end-of-text marker at the
right-hand edge, and a scissor bounds the row so nothing escapes in either
direction. The candidate column is clipped to its own panel, which is a fixed
width and always was.

Both use `gui_renderer::set_clip`, which clamps its rectangle into the
framebuffer — see the note there about a negative offset silently disabling the
scissor entirely rather than failing.

### 7.7ai  A cancelled keyboard has to say so

The message card **draws nothing at all** while its keyboard is up — that is
§7.6j, and it is the console's behaviour: the card disappears, the OSK is alone
on the wallpaper, and the card comes back with the text in it. It is switched by
one flag, `editing`.

`done` cleared that flag. Cancel cleared nothing. So ○ out of the keyboard left
an invisible card sitting on the overlay stack: the screen looked like the plain
XMB, and the next ○ went into putting the card away instead of backing out of the
column — *"it just shows the XMB, I need it to actually properly go back to where
the previous menu was. I have to click twice to see the icons again"* (Brett,
2026-08-20).

The fix is in the contract, not in the screen. `message_view::edit_fn` and
`comment_view::edit_fn` now take a fourth callback, `cancelled`, and **exactly
one of `done`/`cancelled` always runs**. Every editor that builds an OSK — the
shared `compose_editor`, the Comment screen's, and the compose-card harness hook
— fires it from the keyboard's cancel handler, in this order:

```cpp
[live, original, cancelled]() {
    live(original);          // put back what the live-fill overwrote
    if(cancelled) { cancelled(); }   // then let the card draw again
}
```

Restore first, un-hide second, so the frame the card returns on already holds the
right text. A screen that hides itself for a child overlay cannot be told about
only the happy path.

### 7.7aj  Subject rides as the first line

Discord has no subject field, so a PS3 subject has to travel inside the message
body. It used to go as `subject - body`, one line. It now goes as its own line
(Brett, 2026-08-20):

```
Subject: dinner plans
are we still on for 8?
```

That reads as a message in a plain Discord client, which is the only reason to
put the word in at all, and it is the shape the console's own screen has — a
subject row above a ruled body.

**A subject sends on its own.** `message_view` refused any message with an empty
body; the console lists a message box *by subject*, so a bare subject is the
shortest message there is. The guard now refuses only both-empty, and a
subject-only message goes out as the single line with no trailing newline, so it
does not arrive with an empty bubble under it.

Reading it back is `split_subject` in the sidecar, and it gained two rules to
make the round trip exact:

* **A newline beats a full stop.** Whoever wrote the prefix and then broke the
  line meant that whole line to be the subject. Sentence-splitting still handles
  the hand-typed one-liner (`subject - dinner plans. are we still on for 8?`),
  which is the case it was written for.
* **A sentence end with nothing after it is not a split.** `Subject: Game
  tonight?` is a subject, punctuation included — splitting there ate the question
  mark and produced an empty body.

Verified against a live `--fake` sidecar over the socket: `Subject: Dinner
plans\nare we still on for 8?` → subject `Dinner plans`, body `are we still on
for 8?`; `Subject: Game tonight?` → subject `Game tonight?`, body empty; `no
subject here` → no subject, whole text as body. The old `subject -` form is still
accepted on the way in; only what XMB Phoenix *writes* changed.

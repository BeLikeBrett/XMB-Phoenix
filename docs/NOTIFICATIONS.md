# Notifications — research and build plan

Started 2026-08-20. The toast that slides in at the top right of the XMB when a
Friend signs in, a message arrives, or the system wants to say something.

This is the last piece of the Friends surface that FRIENDS.md §1.8 leaves open,
and the only one whose *geometry* no document contains. Everything here follows
the same rule the rest of the shell does: measure it, or say plainly that it is
not measured yet.

---

## 1. What the firmware already tells us

### 1.1 The objects — `system_plugin`, `page_notification`

Dumped from `vsh/resource/system_plugin.rco` (firmware 4.93). The page holds
**three** planes, not two:

| Object | What it is |
| --- | --- |
| `notification_prerender` | a zero-sized, zero-alpha plane holding **nine Text objects** — `_00a`…`_05a`, `_0b`, `_1b`, `_2b` — all at size 10 |
| `notification_a` | the **one-line** toast: an icon, its shadow, and `notification_message_a` |
| `notification_b` | the **three-line** toast: an icon, its shadow, and `notification_label0_b` / `_label1_b` / `_label2_b` |

Both toasts carry `image="image:tex_notification"` — the same plate — and inside
each, the icon's shadow sits at **posX +1, posY −1** relative to the icon.

The three labels of slot B are at **posY +0.5, −0.375, −0.5**, which is the only
vertical spacing figure any of this ships with — and remember RCO's +Y is *up*.

**Two more things the tree states outright, both now implemented (§7.2):**

* The toast's text has its own shadow, `shadowX="4" shadowY="-5"` in 25% grey at
  full alpha — down and to the right, like the icon's (+1, −1).
* The three lines of `_b` are **three different type styles**, by their
  `unknownInt56` ids: `0x15` (shared with the button-prompt labels, measured at
  Rodin 13 px of 720 in §7.3a), `0x14` (shared with the info bar) and `0x16`
  (unique to the toast). A one-line toast is prompt-sized; a three-line one steps
  through three sizes. That is the shape of a trophy toast — a label, the
  trophy's name, its grade — and it is why ours no longer draws three identical
  lines.

**What did *not* transfer, and why it is worth knowing.** Converted literally
into our renderer, the text shadow lands 6 px right and 7.5 px down of a 19 px
cap and reads as a second line of grey text, and `0.25` comes out mid-grey
rather than near-black because this renderer composites linearly (0.25 linear is
sRGB 137). Both point the same way: the console's text shadow is **soft**, spread
across that offset by a blur we do not have, and its 0.25 is not our 0.25. The
icon's (+1, −1) transfers as-is; the text keeps the console's *idea* at an offset
that reads correctly as a hard-edged copy.

**A correction to §7.2 and FRIENDS.md §1.8.** Both currently read the two slots
as "two toasts can be on screen at once". The object shapes say something
different and more useful: **`_a` is a one-line toast and `_b` is a three-line
one**, which is exactly the difference between "AcidBurn signed in" and a trophy
("Trophy earned" / name / grade). Whether both can also be *on screen* together
is still unknown — the prerender plane's six `a` slots hint that more than one
can be queued. Do not treat either reading as settled until a capture shows it.

### 1.2 The art — decoded and staged

`gim2png.py` over the `system_plugin` dump. Measured ink boxes, alpha > 8:

| Texture | Size | Ink | Notes |
| --- | --- | --- | --- |
| `tex_notification` | 64×64 | 2..61 both ways | the plate: flat grey **RGB (63, 64, 63)**, body alpha **223**, a 2 px rim at alpha **245**, corner radius ≈ 4–5 px, 2 px of transparent margin all round |
| `tex_notification_info` | 100×100 | 61×62 | |
| `tex_notification_caution` | 100×100 | 59×61 | |
| `tex_notification_friend` | 100×100 | 67×68 | **the one the Friends column needs** |
| `tex_notification_music` | 100×100 | 63×71 | |
| `tex_notification_settings` | 100×100 | 80×61 | |
| `tex_notification_headset` | 100×100 | 57×62 | |
| `tex_notification_keypad` | 100×100 | 62×46 | |
| `tex_notification_mediasever` | 100×100 | 59×61 | Sony's typo, kept verbatim |
| `tex_notification_psbutton_insensitive` | 100×100 | 77×78 | |
| `tex_notification_trophy_{bronze,silver,gold}` | 100×100 | 90×91 | |
| `tex_notification_trophy_platinum` | 100×100 | 92×96 | platinum is drawn bigger than the other three |

**The ink boxes are the sizes that matter, not the canvases** — the same trap as
the friend icon and the button plates (§7.6k, §7.7): every icon is a 100×100
canvas with a ~60 px drawing in it, and drawing it at 100 draws it too small.

Staged by `scripts/fetch-ps3-assets.sh` into `assets/ps3/notif/`, named after the
firmware, the same arrangement as the OSK skin and the message art.

### 1.3 The sounds — already in the tree

`system_plugin` ships nine, and three of them are this screen's:

| File | Length | Almost certainly |
| --- | --- | --- |
| `snd_system_ok` → `sounds/system_ok.wav` | 0.301 s | the ordinary toast |
| `snd_system_ng` → `sounds/system_ng.wav` | 0.800 s | the error toast |
| `snd_trophy` → `sounds/trophy.wav` | 1.000 s | the trophy jingle |

All three are already installed and **currently unused**. Which one plays for
which toast is an assumption until a capture with audio settles it.

### 1.4 The settings, and what triggers a toast

From `sysconf_plugin`'s own text tree, verbatim:

```
msg_notification_message              Notification Messages
msg_notification_message_explanation  Sets whether or not to notify when Friends are
                                      online or when a message has been received from a Friend.
msg_trophy_notification               Trophy Notifications
msg_trophy_notification_info          Sets whether or not to notify when you earn a trophy.
```

That explanation is the firmware stating its own trigger list: **a Friend coming
online, and a message from a Friend.** It agrees with Sony's manual (§1.8) and
it is exactly the pair the Discord sidecar can raise.

`vsh.elf` (decrypted, in the rig's `rco-work/self/`) carries the storage keys
behind them, and one more:

```
/setting/system/notification          the Notification Messages setting
/setting/system/notificationTrophy    the Trophy Notifications setting
/friend/notificationFlg               a per-Friend notification flag
```

`/friend/notificationFlg` is new information: the console could apparently mute
notifications **per Friend**, not only globally. Whether the XMB exposed it as a
menu item is unknown; the key exists.

Sony's rules from §1.8 still stand and are the ones to build to: notifications
appear **top right**, are suppressible with `Do Not Display | Display`, and
**error messages display regardless of the setting**.

### 1.5 Which module draws them

`basic_plugins.prx` names every `notification_*` object and the device-event
icons (caution, headset, keypad, media server, PS button), so it owns the
*system* toasts. `vsh.elf` names `page_notification` together with
`tex_notification_friend`, `_info`, `_caution` and `_psbutton_insensitive`, so
the **social** toasts are vsh's own. If the durations are ever wanted to the
frame, that is where they live — the rig already has a Ghidra project for
`vsh.elf` (`/satassd/rpcs3-xmb/rco-work/ghidra/vsh.gpr`).

---

## 2. What was unknown, and where it stands

This section was written before any of it was measured. Kept as the list it was,
with each line marked, because what a question *turned out* to be is worth as
much as the answer:

| # | Was open | Now |
| --- | --- | --- |
| 1 | **Geometry** — where the plate sits and how big it is. No RCO carries a position; they are all 0 and set at runtime. | **Measured** off two HDMI captures — §3a |
| 2 | **Dwell** — no duration exists in any RCO (§7.3c). | **Measured, ~5 s** across four toasts — §3a |
| 3 | **Motion** — the `AnimTree` holds only the four button-glyph fades, so the animation is code, not data. | **Measured** — a ~0.1 s fade *in place*, not a slide — §3a |
| 4 | **Wording** — "%1 has signed in" was a guess. | **Wrong guess; found the real strings** in `system_plugin` — §3b |
| 5 | **Stacking** — whether `_a` and `_b` can be on screen together. | **They cannot** — same coordinates, and 231 frames agree — §3c |
| 6 | **Sound mapping** — which of the three samples plays for which toast. | **Still open.** |

**Still genuinely open**, and honestly labelled everywhere it matters:

* **Sound.** Three samples (§1.3), no capture with usable audio. Ours plays
  `snd_system_ok` because it is the console's short system beep, and that is a
  choice, not a finding.
* **The plate's on-screen tint.** Both measurable clips are CFW *colour* mods, so
  only `tex_notification` itself can answer — which is what we draw.
* **The `0x14` / `0x16` type sizes.** The style-id *hierarchy* is sourced
  (§1.1); the magnitudes are not, because the clips are too low-resolution and
  too recoloured to measure cap heights from.

---

## 3. The RPCS3 route — two levers found, neither has produced a toast yet

The rig (`/satassd/rpcs3-xmb/wave/session.sh`) boots the real `vsh.self` under
RPCS3 on a headless 3840×2160 sway output, with `grim` for stills and
`wf-recorder` for video. If a toast can be *raised* in there, it can be measured
1:1 at 4K, which beats any video off the internet.

**The plan was to trigger a controller-connect toast**, because
`system_plugin` ships `msg_controller_enabled` ("Controller %1 can now be
used.") and `msg_controller_disabled`, and a controller needs no PSN. The rig
already drives input through a **uinput** virtual pad, so a hotplug is one
`UInput()` call.

What actually happened:

| Attempt | Result |
| --- | --- |
| Bind Player 2 to a not-yet-existing pad, boot, then create it | RPCS3 logs `evdev add_device in bindPadToDevice failed for device XMB Notify Pad` at boot and **never rescans**. No toast. |
| Create the pad Player 1 *is* bound to, after boot | The device binds and the emulator takes it, but no toast. |
| Destroy that pad while bound (a real disconnect) | No toast. |
| Press ✕/○/△/□/START on the pad, three times each | **Nothing gets past the user-select screen.** The XMB never logs in. |

So: **no toast could be raised on the rig today**, and the blocker is not the
notification code — it is that the session sits on the login screen and pad
*buttons* do not reach vsh there. The wave capture never needed to get past that
screen, so this has simply never been done.

The session was taken back down and the pad config restored; nothing was left
running.

**Update, later the same day.** Three of those four rows have an explanation and
one of them is fixed:

* **The login blocker was device ordering.** RPCS3's evdev handler resolves a pad
  to its `/dev/input/eventN` path inside `bindPadToDevice`, at boot, and never
  retries a device that was not there — so a pad created *after* boot is never
  bound at all, which is why nothing reached vsh. Create it first and the XMB
  takes input, ✕ dismisses the health screen and the shell comes up **logged in**
  with the whole crossbar. `wave/padctl.py` is that pad: it lives across a boot
  and can be told to unplug on command.
* **A push notification into vsh exists.** `SceVshPower` polls
  `sys_sm_get_ext_event2` about fifty times a second from the moment vsh starts,
  and upstream's stub always answers "no event". The fork now delivers one from a
  file (`XMB_SM_EVENT_FILE`, inert without it). vsh **acts** on them: events 1, 2
  and 4 are consumed silently, and **3 and 5 power the console off** — which
  matches upstream's own comment that those two carry a parameter. So the pipe is
  real; that particular event space just looks like power and thermal rather than
  notifications. Event 7 is upstream-annotated "console too hot, restart" and is
  the one left worth trying, since on hardware it surfaces as a message.
* **The pad unplug never actually happened.** Both times, the process killed was
  a `setsid` wrapper rather than the pad, so the device never went away. When it
  finally did, RPCS3 logged `Joystick /dev/input/event31 is not present` — but
  with `[previous status: 0]`, i.e. it had already stopped counting the pad as
  connected, so the emulated PS3 saw no transition and no toast.

  The mechanism that *does* produce a transition is upstream's own
  `m_disconnection_timer` — "simulate unplugging and plugging in a new
  controller" — which drives `pad_state_notify_state_change()` and therefore a
  real sys_io connect event. The fork now drives it from a file
  (`XMB_PAD_EVENT_FILE`, `"<pad index> <milliseconds>"`). **Built, never run.**
  This is the next thing to try.

Both patches are env-gated and inert without their variables, so an ordinary run
of the fork is unchanged.

**To unblock it, in order of cheapness:**

1. **Get logged in.** Find why face buttons do nothing on the user-select screen
   — wrong evdev mapping (RPCS3's default may not be `BTN_A`=✕ for a nameless
   device), swallowed presses, or the login screen not taking pad input at all.
   `wave/xmbnav.sh` drives the XMB by keypress + OCR and claims presses work
   "roughly one in three", so keyboard may be the way in rather than the pad.
   Everything below depends on this.
2. **Media server found** (`tex_notification_mediasever`). vsh scans for DLNA
   servers when Media Server Connection is on, and there is a real DLNA server
   on the LAN (Jellyfin on a home server). Needs login + a settings toggle, but it
   is a genuine vsh toast with no PSN.
3. **Controller connect/disconnect, retried while logged in.** The disconnect
   half is known to reach the emulated pad; it may simply be suppressed pre-login.
4. **Ghidra on `vsh.elf`** for the dwell and slide constants. Slowest, but it is
   the only source that gives exact numbers rather than measured ones, and the
   project already has the database.

## 3a. MEASURED — off real footage, 2026-08-20

The fallback worked. Three independent recordings, and two of them are clean
enough to measure to the pixel.

### The sources

| Clip | What it is | Quality |
| --- | --- | --- |
| KrxzyMods `nBNdK-L3ug0` | XMB with webMAN toasts, **1920x1080** | HDMI capture, full frame, uncropped |
| `FjoxbFqLEJI` (E7ITE) | XMB with a PSNPatch **three-line** toast, 1280x720 | HDMI capture, full frame |
| `XUfWaaTMeEU` | in-game trophy toast | phone video of a TV — shape only, not measurable |

The first two are **CFW colour mods**: the plate is recoloured (green, orange)
and that is the videos' subject. The *colour* is therefore worthless and the
**geometry and timing are stock** — a texture swap cannot move a plate or change
an animation, both of which live in vsh's code.

**Calibration.** The clock bar's right edge measures **0.9401** in the 1080p clip
and **0.9396** on our own RPCS3 rig running real vsh at 3840x2160. Agreement to
0.0005 across two unrelated sources proves the video is full-frame and uncropped,
so every fraction below can be trusted.

### The numbers

| | Measured | Source |
| --- | --- | --- |
| **Right edge** | **0.9474** | 1080p clip; the 720p clip gives 0.9477 |
| **Top edge** | **~0.076** | 0.0750 (1080p) / 0.0778 (720p) |
| 2-line plate | 506 x 70 px @1080p = **0.2635 x 0.0648** | 1080p clip |
| 3-line plate | 303 x 88 px @720p = **0.2367 x 0.1222** | 720p clip |
| **Dwell** | **~5.0 s** | four runs: 5.0, 5.0, 4.5, 5.5 |
| **Appearance** | **a fade of ~0.10-0.13 s** | 30 fps frame-by-frame |
| **Disappearance** | **a fade of ~0.07-0.10 s** | same |
| 3-line text centres | rows 16, 36, 73 of an 88 px plate | 720p clip |
| Icon | circular, left, vertically centred, ~60% of plate height | both |
| Text | left-aligned, all lines on one left edge, dark shadow down-right | both |

### The four things this corrects

1. **It does not slide.** Tracked at 30 fps, the plate's **right edge never
   moves** — and neither does the left, once it is opaque. What looked like a
   slide is the fade crossing a detection threshold. Ours slides in from off
   screen over 0.30 s; the console **fades in place in about a tenth of a
   second**.
2. **It sits in the clock bar's corner, not below it.** Top edge ~0.076 against a
   clock bar occupying 0.069..0.123 — the toast is *over* it, and no clock is
   visible in any frame while a toast is up. Ours sits below the bar at 0.134.
3. **The right edge is 0.9475, not flush with the screen.** Ours is at 0.9938.
   The console's toast lines up with the **clock bar's** right edge (0.940),
   about 14 px further right at 1920.
4. **The three lines are not evenly spaced.** Centres at 16, 36 and 73 of an
   88 px plate: a 20 px gap then a 37 px one. Ours spaces them evenly. This is
   the visible counterpart of the `posY` values in the object tree (+0.5,
   −0.375, −0.5), which are also not even.

### What is still not measured

* **The wording of a Friend toast.** Every clip found is a trophy or a CFW
  plugin. No recording of "X has signed in" turned up — it fires only when
  somebody happens to come online mid-capture, so nobody records it.
* **The colours.** Both measurable clips are colour mods, so the plate's real
  tint on screen can only come from `tex_notification` itself.
* **Whether two toasts stack.** No clip shows two at once.
* **The type sizes.** The style-id hierarchy is sourced (§1.1), but the two clips
  are too low-resolution and too recoloured to measure cap heights from.

---

## 3b. SOLVED — the strings were in `system_plugin` all along

2026-08-20, after the measurements. §2 listed "wording" as unknown and said the
string was "built inside vsh". **It is not.** It is in the text tree of the very
RCO the toast art comes from, and it was missed because earlier searches looked
for the phrase *"signed in"*, which is not what the console says.

`vsh.elf` names the keys — `msg_friend_online`, `msg_friend_offline` — and
`system_plugin`'s English tree has them verbatim:

| Key | Text | Shape |
| --- | --- | --- |
| `msg_friend_online` | **"%1 is now online."** | one line → `notification_a` |
| `msg_friend_offline` | **"%1 is now offline."** | one line → `notification_a` |
| `msg_got_msg` | **"A message has been received.\nSender: %1\nSubject: %2"** | **three lines → `notification_b`** |
| `msg_trophy_obtain` | **"You have earned a trophy."** | line 1 of the trophy toast |
| `msg_trophy_{bronze,silver,gold,platinum}_in_sentence` | the grade words | |

**`msg_got_msg` is literally a three-line string**, and its three lines are
exactly `notification_label0_b` / `_label1_b` / `_label2_b`. That is what the
three labels are *for* — not a generic three-line box, but this message. It also
explains the type hierarchy of §1.1: a heading, a sender, a subject.

**`msg_trophy_obtain` is confirmed on video.** The phone capture of a real
console (§3a) reads "You have earned a trophy." over the trophy's name — the
string and the layout agree.

**Sign-out is a notification after all.** §1.4 left a conflict open: Sony's
manual lists signing out as a trigger while the setting's own explanation
mentions only coming online. `msg_friend_offline` settles it — the console would
not ship the string if it never drew it.

### The rest of the set, and what it says about the icons

`system_plugin` carries a whole family of these, and they map cleanly onto the
icon set (§1.2), which is the best evidence yet that the icons are chosen by
event kind:

| Icon | Its events |
| --- | --- |
| `_friend` | `msg_friend_online` / `_offline`, `msg_got_msg`, `msg_friend_invite_text_chatroom`, `_voice_text_chatroom`, `msg_join_chatroom`, `msg_quit_chatroom` |
| `_headset` | `msg_scea_headset_disconnected`, `msg_scea_headset_battery_level_low` |
| `_keypad` | `msg_sce_keypad_battery_level_low` |
| `_caution` | `msg_battery_short_connect_usb_pls`, `msg_hdd_free_space_under_variable`, `msg_error_*` |
| `_mediasever` | `msg_error_dlna_protocol_mediaserver`, `msg_error_http_mediaserver`, `msg_access_denied_confirm_pls` |
| `_info` | `msg_download_complete`, `msg_controller_enabled` / `_disabled`, and the general case |
| `_trophy_*` | `msg_trophy_obtain` with the grade |

**Applied.** The shell now sends the console's own words: "%1 is now online.",
"%1 is now offline.", and the three-line `msg_got_msg`. What it said before —
"X has signed in." and an invented "Message received / name / subject" — was the
right shape and the wrong words.

**Still open:** the plate's real on-screen tint (both measurable clips are colour mods, so only
`tex_notification` itself can answer), and the magnitudes of the `0x14` / `0x16`
type sizes.

---

## 3c. SOLVED — they queue, they do not stack

2026-08-20. §2 listed stacking as unknown, and §1.1 hedged that the prerender
plane's six `a` slots "hint that more than one can be queued". Brett put the
obvious question: *"are two toasts supposed to stack? wouldn't they just go
after one another"*. They would, and the evidence was already in hand.

**The decisive fact is in the object tree.** Both planes sit at the same point:

```
notification_a   posX=0  posY=0  posZ=0   image=tex_notification
notification_b   posX=0  posY=0  posZ=0   image=tex_notification
```

Identical coordinates. Two planes there cannot both be seen — they would occupy
exactly the same rectangle. So `_a` and `_b` are not two *slots*; they are **two
shapes for one slot**, which is the same conclusion §1.1 reached from their
contents (one Text against three) arrived at from the other direction.

**And the footage agrees.** Across 231 frames of the 1080p capture, every toast
is alone: five separate toasts, each fading in, dwelling ~5 s and fading out
before the next begins, with a clear gap between them. Never two.

**What `notification_prerender` is for, then.** It holds nine Text objects at
`alphaScale="0"` — invisible — six for the one-line shape and three for the
three-line one. That is a **rasterise-ahead cache**, not a stack of slots, and it
explains the timing: a toast fades up in about a tenth of a second (§3a), which
is no time at all to lay out and rasterise text. The console prepares the glyphs
first and then simply fades the plane in.

So XMB Phoenix's queue — one on screen, the rest waiting — was right by caution and
is now right by evidence. The hedge about "at most two once stacking is proven"
is withdrawn.

---

## 4. The fallback — measure a video

Per Brett: *"if u can send push notifications on rpsc3 for best results. if you
cant then find high quality photos online."*

The web confirms the qualitative facts and nothing measurable: notifications are
in the **upper right**, and the trophy one makes "a little *ting*"
([Sony's manual](https://manuals.playstation.net/document/en/ps3/current/settings/notification.html),
[Trophy Notifications](https://manuals.playstation.net/document/en/ps3/current/settings/trophynotifications.html)).
Screenshots of a toast are rare because the console's own screenshot function
does not capture the XMB.

**Video is the workable source**, and trophy pops are the most-recorded event on
the console. The method, using tools already installed (`yt-dlp`, `ffmpeg`,
`tesseract`) and the project's own `tools/ps3-assets/overlay-compare.py`:

1. Find a **1080p60 capture-card** recording (not a phone off a TV) containing a
   trophy pop or a friend sign-in. Capture-card footage is 1280×720 or 1920×1080
   *internal*, so the frame maps onto our fractions the way §7.3a's dialog did.
2. `yt-dlp -f "bv[height>=1080]"` the clip, `ffmpeg` the toast window to PNGs at
   the source frame rate.
3. Pin the scale with the two known landmarks in the frame — the XMB's own rules
   and the clock bar — exactly as §7.3a scaled the modal dialog.
4. Measure, frame by frame: plate box, icon box, text baselines, in/out
   durations, dwell, and the easing shape from the per-frame x offset.
5. Cross-check against the plate art: the measured plate corner radius must
   come out at 4–5 px per 64, or the scale is wrong.

Two independent clips must agree before any number goes in the reference, the
same bar §7.3a held itself to.

---

## 5. The build

Independent of the measurements: the *plumbing* can be built now and the
geometry filled in when it is known. Nothing here needs a number we do not have,
except the final placement, which starts from a stated guess and is labelled as
one.

### 5.1 The component

`src/app/components/notification.cppm/.cpp` — an overlay that is **not** a
`component` on the stack in the usual sense: it must draw over whatever screen
is up without taking input. The shell already has the right hook for that (the
prompt row and the clock draw the same way), so this is a shell-owned drawable
plus a queue, not a pushed overlay.

- `notify(kind, one_line)` and `notify(kind, three_lines)` — the two shapes the
  firmware has, not a general-purpose text box.
- `kind` picks the icon: `friend`, `info`, `caution`, `music`, `settings`,
  `trophy_*`. One enum, one texture name, no free-form paths.
- The plate is a **nine-slice** of `tex_notification` with a 6 px cap (the 2 px
  margin plus the rim plus a pixel), drawn with the same helper the profile card
  uses, and the icon at its **ink** size with the (+1, −1) shadow under it.

### 5.2 The queue and the policy

Discord will happily deliver twenty presence changes in a second when a large
guild reconnects. The console never had to survive that, so the policy is ours:

- **one toast at a time, full stop** — the console queues rather than stacks
  (§3c), so this is 1:1 rather than a cautious guess;
- a **coalescing window**: presence changes for the same person inside ~10 s
  replace rather than queue;
- a **startup grace**: the first sidecar snapshot after sign-in raises nothing,
  or signing in would toast every friend who is online;
- a **cap**: at most N per minute, the rest dropped with one summary line in the
  log, never a "12 more" toast, which the console had no concept of.

### 5.3 What raises one

Straight from §1.4 — the firmware's own trigger list, and nothing beyond it:

| Event | Slot | Icon |
| --- | --- | --- |
| a Friend comes online | `_a` | `friend` |
| a message arrives from a Friend | `_a` | `friend` |
| sidecar/network error | `_a` | `caution` — **shown even when notifications are off** |

Friend *sign-out* is listed by Sony's manual as a trigger but not by the
firmware's own setting text. Build it behind the same switch and decide when a
capture shows whether the console really did it.

**And never for yourself (2026-08-20).** The provider's list carries your own
record in with the Friends (`is_me`, FRIENDS.md §1.4c) and it transitions exactly
like theirs, so signing in — or setting your own status to Offline on the Status
screen — raised *"Brett is now online."* at Brett. The firmware's trigger list is
"when **Friends** are online", and you are not one of your own Friends, so
`shell::poll_notifications` skips that row. It is skipped **before the seen-map is
written** as well as before the toast, so your row cannot leave a transition
behind for a later pass to find and announce late.

### 5.4 The sidecar side

The provider already pushes presence and messages over the socket, and the
column already re-sorts on them. Notifications need the **transition**, not the
state, so:

- the shell computes it from consecutive snapshots (offline → online), rather
  than the sidecar inventing an event type. No protocol change, no new writes,
  and it keeps the §2.4 "gateway-push only, never poll" rule intact.
- unread-count changes already arrive with the message list; the toast hangs off
  the same revision bump.

### 5.5 Settings

Two rows in the Settings column, worded exactly as the console words them:

```
Notification Messages    Do Not Display | Display
Trophy Notifications     Do Not Display | Display     (nothing to hang it on yet — omit)
```

Negative first, per §7.3b. Errors ignore the setting (§1.8).

### 5.6 In-game

XMB Phoenix's layer-shell overlay is the analogue of the console's in-game XMB, so a
toast should be able to appear over a running game there. Out of scope for the
first pass; noted so the component is not written in a way that prevents it.

### 5.7 Testing

- `--notify-demo` (`PHOENIX_NOTIFY_DEMO=1`), the same harness hook every other
  screen has: raise one of each kind at startup and log it, so the thing can be
  rendered headless and measured. Everything on this screen is timing, and
  timing is exactly what the frame dump can check.
- A frame-differenced dwell test: raise a toast, dump frames, assert the plate
  appears and disappears within the intended window.

---

## 6. Task list

| # | Task | Done when |
| --- | --- | --- |
| 1 | Stage the art | ✅ 2026-08-20 — `assets/ps3/notif/`, 14 textures, and `fetch-ps3-assets.sh` reproduces it |
| 2 | Load `notif/` in the shell, beside `msg/` and `prof/` | ✅ `notif_texture()`; the shell logs *"Notification art: 14 texture(s)"* at start |
| 3 | The component: plate, icon, one-line and three-line shapes | ✅ `--notify-demo` renders both shapes headless |
| 4 | Queue, coalescing, startup grace, cap | ✅ 25 raises in the demo become 8: duplicates collapse, the rest hit the rolling-minute cap and log **one** line |
| 5 | Wire the two real triggers off the provider's revisions | ✅ against a churning `--fake` sidecar: 11 Friends at sign-in raise nothing, then *"ZeroCooler has signed in."* on the transition |
| 6 | Settings row, errors exempt | turning it off silences 5 but not an error |
| 7 | Sound | ✅ `snd_system_ok` on arrival, and only when the toast appears now rather than when it was queued — **which** of the three samples is right is still an assumption (§1.3) |
| 8 | **Measure the real thing** (§3 or §4) and correct the geometry | ✅ §3a — two HDMI captures, calibrated against the clock bar; position, dwell, fade and line spacing all corrected |

### Applied from §3a, 2026-08-20

| | Was (guessed) | Now (measured) |
| --- | --- | --- |
| right edge | 0.9938 | **0.9474** |
| top edge | 0.1342, below the clock bar | **0.0750**, in the clock bar's corner |
| the clock while a toast is up | still drawn | **stands down**, as on the console |
| appearance | a 0.30 s slide from off screen | **a 0.12 s fade in place** |
| disappearance | a 0.30 s slide out | **a 0.09 s fade** |
| dwell | 5.0 s (guess) | 5.0 s (confirmed) |
| three-line spacing | even | **20 : 37**, the measured ratio |

### What it looked like before that (all PROVISIONAL)

Read out of the shell itself — the component logs its own settled rect once per
toast, so the geometry can be measured from a headless run instead of guessed at
off a JPEG:

```
Notification rect: x 0.7987..0.9938 y 0.1342..0.1953 (w 0.1951 h 0.0611, 1 line)
Notification rect: x 0.8358..0.9938 y 0.1342..0.2240 (w 0.1580 h 0.0898, 3 lines)
```

Right edge and top come from **our own clock bar**, measured off a 1920x1080
headless frame (ink x 0.7365..0.9938, y 0.0741..0.1231): the toast takes the
bar's right edge and sits 12 px under it. That is a defensible place to put it
and nothing more — the console's own position is still unmeasured (§2). Width
follows the type, height follows the line count, dwell is 5 s with a 0.30 s
ease-out slide each way.

The icons are drawn from their **ink boxes**, not their canvases — every one is
a 100 px canvas with a ~60 px drawing in it, and drawing the canvas would put a
correct-looking icon on screen at two thirds the size it should be. The (+1, −1)
icon shadow is the console's, and one of the very few numbers this screen ships
(§1.1).

Task 8 is the one that makes it 1:1; 2–7 are what it hangs on. They are
independent — the plumbing does not have to wait for the capture, and the
capture does not have to wait for the plumbing.

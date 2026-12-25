# Settings — the console's tree, mapped onto this machine

**The decision this implements** (Brett, 2026-08-14, `RESEARCH-PLAN.md §1`):
keep the console's structure and wording where it fits, but **every row does
something real on this box**. Rows with no Linux analogue are **replaced by
XMB Phoenix-native rows in the console's own visual language** — not rendered inert,
and not silently dropped.

Source for the console side is `docs/research/PS3-XMB-REFERENCE.md` §3.3 (**T2**, walked
out of `category_sysconf.xml` and resolved against the RCO English text trees).
Source for the shell side is `src/menu/settings_menu.cpp` as it stands today.

## The shape of the gap

The console ships **17 top-level Settings rows** (18 counting the retail-hidden
debug row). The shell has **7**. So this is mostly an expansion, and the row
*order* matters: §3.3 establishes it from two independently-authored files that
agree, so the rows we keep should sit in the console's sequence rather than in
whatever order they were added.

## The inventory

**Verdict key** — `keep`: exists in the shell, stays; `map`: the console's row
has a real Linux mechanism, name it; `replace`: no analogue, but the *slot* is
worth keeping for an XMB Phoenix-native row; `drop`: nothing to do here.

| # | Console row | Verdict | What it becomes on this machine |
| --- | --- | --- | --- |
| 1 | System Update | **keep** | Already present as *Check for Updates* / *System Update*. Updates the shell, not a console firmware. |
| 2 | Edy Viewer | **drop** | Japan-only e-money viewer. §3.3 already flags it JP-only, and the live capture confirmed it absent on a non-JP console. |
| 3 | Game Settings | **replace** | The console's rows here are PSP/PS1 emulation options. The slot is *"settings about how games run"*, which on this box is the launch wrapper (gamescope / ScopeBuddy / MangoHud), Proton variables, and which library sources are scanned. Directly serves `PLAN.md` S2/S3. |
| 4 | Video Settings | **replace** | Console row is BD/DVD, and **disc media is cut** (`PLAN.md §5`). The slot suits the shell's own video player preferences. |
| 5 | Music Settings | **replace** | Music player and visualiser preferences (`PLAN.md` M6). *Background Music* already lives under Sound Settings and should move here to match the console's division. |
| 6 | Chat Settings | **drop** | PSN voice chat. No analogue and no ambition to have one. |
| 7 | System Settings | **keep / map** | Present. Console-side additions worth taking: system name → hostname, and a system-information row. |
| 8 | Theme Settings | **keep** | Present, and already the most console-faithful part of the shell. |
| 9 | Date and Time Settings | **map** | `timedatectl` — timezone, NTP on/off, manual set. The shell has only a *Date/Time Format* row buried under System Settings; the console gives this its own top-level row and so should we. |
| 10 | Power Save Settings | **map** | Idle and blank timeouts, suspend behaviour — `systemd-logind` plus the compositor's idle handling. A real, useful row on a machine used as a console. |
| 11 | Accessory Settings | **keep / map** | **The best fit in the whole tree** — see below. |
| 12 | Printer Settings | **drop** | CUPS exists, so this is *possible*; it is not wanted in a console shell. Dropping is a choice, not a limitation — recorded as such. |
| 13 | Display Settings | **keep / map** | Present (VSync, sample count, max FPS). Add output selection and mode, which Niri can report and set. |
| 14 | Sound Settings | **keep / map** | Present. Add output-device selection and volume via PipeWire (`wpctl`). |
| 15 | Security Settings | **replace** | Console row is parental controls. Under **XMB-local profiles** (`RESEARCH-PLAN.md §1`) the natural analogue is a per-profile passcode on the profile itself. |
| 16 | Remote Play Settings | **replace** | No Remote Play — but `PLAN.md` S5 specifies a control socket and an `xmb-phoenix-ctl` binary, and *"control this shell from elsewhere"* is recognisably the same idea. Good slot for it. |
| 17 | Network Settings | **map** | NetworkManager. The console's own four sub-rows translate almost directly: *Settings and Connection Status List*, *Internet Connection* (on/off), *Internet Connection Settings*, *Internet Connection Test*. |
| 18 | ★ Debug Settings | **keep** | Present. The console hides this at retail, which is worth imitating — hidden unless explicitly enabled. |

## Accessory Settings is the strongest match in the tree

This is worth calling out because it is the one place where the console's own
sub-rows land on Linux mechanisms nearly one for one. From §3.3's second level:

| Console sub-row | Linux mechanism |
| --- | --- |
| Controller Vibration Function | already in the shell as *Controller Rumble* |
| Key Repeat Interval | keyboard repeat delay (compositor / libinput) |
| Key Repeat Speed | keyboard repeat rate |
| Pointer Speed | libinput pointer acceleration |
| Mouse Type / Keyboard Type | device selection and layout |
| Manage Bluetooth® Devices | `bluetoothctl` — pairing and connection |
| Audio Device Settings | PipeWire device selection |
| Reassign Controllers | controller order, which the input router (S4) will know |

Sony wrote this menu for a games console with keyboards, mice, headsets and
pads attached, which is exactly this machine. **Nine of the sixteen sub-rows are
implementable with no reinterpretation at all** — the wording can stay verbatim.

Two are genuinely dead: *Calibrate Motion Controller* and *Register BD Remote
Control*. *Voice Changer* and *Stereo Headset Audio Extension* are dead as
shipped, though the fork has its own microphone work elsewhere.

## Icons for these rows

Two separate problems, kept separate.

**Which icon.** §3.3 gives the exact firmware asset for all eighteen top-level
rows — `tex_pd` / `icon_accessory` for Accessory Settings, and so on — and the
theme's name pool lists them in the same order, so the mapping is corroborated
twice. **Every second-level row uses one generic icon**, `tex_sett` /
`icon_setting_item`; sub-rows do not get bespoke art. A replacement row invented
by this fork should therefore take `icon_setting_item` at the second level, and
at the top level needs a new icon drawn in the same motif rather than borrowed
from an unrelated row.

**How good the icon looks.** Separate question, answered in
**`docs/ICON-QUALITY.md`**: the firmware's menu icons are 128×128 and nothing
larger exists, this shell magnifies its selected states **1.8–2.0×** at 1440p
where the console at 720p was pixel-exact, and two easy wins are being left on
the table — we ship the lossy DXT5 copy instead of the theme's RGBA8888, and
`sharpen_icon()` is defined but never called. Read that document before touching
any icon asset.

## How the replacements should be worded

`docs/research/PS3-XMB-REFERENCE.md` §7.3b exists to answer *"when the fork invents a
setting the console never had, what would Sony have done?"* — it is read out of
`sysconf_plugin.rco`, which is the console's entire Settings UI, and it carries
the widget kit and the option-list layout. **Use it for any row invented here.**
An XMB Phoenix-native row should be indistinguishable in voice from a Sony one:
a short imperative label, a sentence of subtitle explaining what it adjusts, and
the same control kit.

## How a submenu actually behaves

Structure is only half the job, so this is the other half — all of it from
§7.3b, which is richer than a row-to-mechanism table suggests.

**A setting is a list, not a switch.** 161 `MList` widgets against 9 checkbox
groups and 5 spinners. A two-state setting is **a two-item list reading `Off`
then `On`** — 55 of the 101 two-option lists are exactly that, in that order.
There is no toggle control anywhere in the console's Settings UI. Any row this
fork adds should be a list too.

**Options open below the setting, never in a popup.** Every option list is named
`<setting>_LowerMenu`.

**This shell gets that wrong in eleven places right now.**
`src/menu/settings_menu.cpp` uses `entry_bool` — an in-place toggle — for VSync,
Icon Glass Refraction, Background Music, Controller Rumble, analog-stick
navigation and six others. The console has **no toggle widget at all**; each of
those would be a two-row `Off | On` list opening below the setting. It is a
single shared change rather than eleven, since they all go through one helper,
and it is probably the largest single fidelity gap in the Settings UI.

**The interaction contract is four handlers and no "apply":**

```
OnActivatePage<Area>      the page opens
OnInitMlist<Area>         build the list
OnScrollInMlist<Area>     selection moves within it
OnPushMlist<Area>         an option is chosen — this commits
OnCancel<Area>Config      back out
```

Choosing commits immediately. There is no confirm step and no apply button, so a
settings screen that collects changes and applies them at the end would be
wrong.

**Selection is a soft glow, not a box** — `tex_default_text_focus` is literally
a blurred white ellipse (§7.3b), which independently matches what §6.2c found by
measurement.

**Wording conventions, verbatim:** `Automatic` never "Auto", and always first
when present; `Normal` for the neutral rung of a scale, never "Default" or
"Medium"; scales are worded rather than numeric and run fast-to-slow
(`Fast | Normal | Slow`) or short-to-long; two-option lists lead with the
negative (`Off | On`, `Disable | Enable`, `Do Not Display | Display`); every row
carries a one-sentence explanation stating what it does.

**Timing is the gap, and it is a real one.** `sysconf_plugin` contains **no
animation element at all** — verified by censusing its 2.4 MB object tree — so
how a submenu slides in lives in `vsh.self` and needs capture. What *is*
recoverable offline are the sprite-sheet animations and their frame counts: the
checkbox tick is **7 frames drawn on linearly**, the arrow **14**, the
now-playing indicator **30 frames of constant ink** (so it cycles rather than
fades). Frame counts are known; playback rate is not. §7.3b.

Note also that the shell's own transition durations — 167 ms and 133 ms in
`main_menu.cppm` — are **upstream's and unsourced**. Provisional until measured.

## Open, and deliberately not decided here

- **Submenu open/close timing.** The frame counts above are known but their
  playback rate is not, and the slide-in duration is not in any resource. On the
  capture campaign (`RESEARCH-PLAN.md` W1); all three animations are on screen
  constantly, so it is a cheap shot.
- **Whether every kept row should sit in the console's order** even when the
  shell has extra rows the console never had. The order is well-sourced; where
  to insert new rows into it is not.
- Nothing in this document is a measurement. It is a **design mapping** built on
  top of measurements, and should be argued with freely — unlike §3.3, which
  should not.

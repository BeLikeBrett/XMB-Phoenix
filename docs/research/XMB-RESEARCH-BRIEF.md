# Research assignment — understand the PS3 XMB completely

## The assignment

Learn the current PS3 XMB in full, by any means, and write down what is true
with its source. This is a **research task, not a coding sprint** — the output
that matters is a document thorough enough to drive implementation for months.

**Take as long as you need.** There is no deadline and no pressure to produce
code quickly. Depth beats speed here. Previous sessions shipped fast and had to
walk numbers back three times because the facts underneath were guessed.

Every option, button and action the shell has today **stays the same in
concept**. What must change is how they *interact, feel and look* — those
should be 1:1 with the PS3.

Read `CLAUDE.md`, then `docs/research/RESEARCH.md §8`, then `docs/PROGRESS.md` before starting.

---

## Ground rules

**Sources are ranked** (this is `CLAUDE.md` policy, repeated because it keeps
getting broken):

1. The console's own executable — firmware `vsh.self` running in RPCS3
2. Firmware resources — RCO archives, `.p3t` themes, `.dds`, VAG audio
3. **RetroArch's XMB driver — absolute last resort**, it is a reimplementation

Anything from tier 3, a YouTube frame, or a forum post is **provisional and
must say so** — in the document and in any code comment.

**Label measured vs fitted vs guessed.** In `src/render/ps3_spline.cppm` the
gradient stops are firmware data and the intensity scale beside them is a fit
to one capture; they sit in the same file and are labelled differently on
purpose. Do that everywhere.

**Never present an invented value as sourced.** During this work eleven "night
gradients" were fabricated as plausible numbers before the real file was
fetched. They were wrong in a way that would have stayed invisible for months.
If you cannot source it, write "unsourced approximation" beside it.

---

## What to research

### 1. Sound — every trigger, not just the files

We currently have the cursor tick and essentially nothing else. The console has
a distinct sound for far more, and **the mapping from event to sound is the
deliverable**.

Find and identify at minimum: cursor move (is horizontal the same as vertical?),
decide/enter, cancel/back, error/invalid, column open, column close, system
notification, trophy unlock, disc insert/eject, USB connect/disconnect, coldboot
chime, shutdown, keyboard keypress, dialog open/confirm — and anything else that
exists. **Every single one.**

Deliver a table: event → firmware sound id → file → notes.

### 2. Icons — the wrong ones, and the detail problem

Two separate problems; keep them separate.

**(a) Wrong icons.** Text-based settings and category rows currently use
generic or invented icons. If a row says "Accessory Settings" it must use the
console's accessory icon. Produce a **complete inventory**: every menu row the
XMB shows, mapped to the exact firmware asset that belongs to it. Tedious, and
the single most visible correctness win available.

**(b) Detail.** PS3 icons are far more detailed than what we render. Establish
properly whether higher-resolution source art exists, or whether it must be
reproduced another way. A previous session concluded "128×128 is native in FW
4.11 and 4.93" — that only covered two RCO sets and should not be treated as
the final answer. If the honest answer really is that 128×128 is all Sony
shipped, say so plainly and move to vector redrawing.

### 3. Fonts

Which typeface, at which sizes and weights, for every element: category labels,
row labels, row subtitles, clock, dialog text, button prompts. Get real metrics,
not eyeballed scale factors — `category_label_scale` is *still* a fit and should
become a measurement.

### 4. Themes

Understand the `.p3t` theme system end to end: format, what it can override
(icons, background, colours, sounds, fonts), how the console applies it, and
what the default theme actually is. This is both a fidelity question and a
feature, and it is likely the honest route to the "original black" look that is
currently a guess.

### 5. Interaction and feel — the small things

This is explicitly in scope and easy to skip. Research how the console *feels*:

- Hover/focus prompts — what appears, when, and how it animates in and out
- The button-prompt row (△ Options, ○ Back, etc.) — which prompts show in which
  context, their exact wording, placement and glyphs
- What each button does in each context, and what it sounds like
- Selection and highlight states, dimming of unselected items
- Dialogs: how they open, take focus, confirm, cancel, and dismiss
- The timing of all of it

### 6. Everything else

Deliberately open-ended — understand the whole thing. Animations (column
open/close, row select, boot, epilepsy notice, shutdown), the on-screen
keyboard, the Options menu, the clock's box, avatars, the friends/PSN column,
the wave's behaviour in states we have not examined (in-game, playback, dialog
open, boot), and the console's own 720p/1080p scaling rules.

---

## Research methods — go wide, do not think inside the box

All explicitly sanctioned:

- **RPCS3 as an instrument.** Already installed and working. Capture at high
  frame rate, drive it with `ydotool`, script it.
- **RPCS3's source code.** An emulator that runs `vsh` has had to understand a
  great deal about it. Badly underused so far.
- **Hundreds of frames from video.** Pull high-bitrate PS3 XMB footage and mine
  it frame by frame. Good for states hard to reach in emulation and for
  checking colour against real hardware. Tier 3 — real hardware, but compressed.
- **Fork and read existing reverse-engineering projects.** Several already
  exist; see the leads below.
- **Forums and the homebrew community** — psdevwiki, PSX-Place and similar.
- **Ghidra on firmware modules** where nothing else answers the question.

Check licences before importing. MIT into GPLv3 is fine; record every import in
`FORK.md` and attribute in the file header, as was done for the spline port.

---

## Leads already in hand

Gathered this session; start here rather than re-searching.

**Reverse-engineering projects**
- `linkev/PlayStation-3-XMB` — https://github.com/linkev/PlayStation-3-XMB —
  MIT. Recovered `spline.elf` structure in Ghidra; source of the monthly
  gradients and the wave pipeline already ported. Has a `dds/` extractor.
- `RPCS3/rpcs3` — https://github.com/RPCS3/rpcs3
- `JnCrMx/xmbshell` — https://github.com/JnCrMx/xmbshell — this project's
  ancestor. `phenom64/OpenXMB` is our direct upstream.
- `JMRDev0/XMB-PS3-Icons-Sounds-Pack` —
  https://github.com/JMRDev0/XMB-PS3-Icons-Sounds-Pack — PS3 icons, sounds and
  fonts collected for RetroArch. Useful as a cross-check, tier 3.

**RCO (firmware resource archives)**
- https://www.psdevwiki.com/ps3/Resource_Container_(RCO)
- `kakaroto/RCOMage` — https://github.com/kakaroto/RCOMage
- `BitEdits/ps3rco` — https://github.com/BitEdits/ps3rco
- Note: RCOMage's **VAG converter is broken** — it emits identical output for
  distinct sounds. `tools/ps3-assets/vag2wav.py` in this repo decodes PS-ADPCM
  correctly and was validated bit-for-bit. Use ours.

**Sounds**
- https://www.psdevwiki.com/ps3/RCOXML_Sounds
- https://www.psdevwiki.com/ps3/RCOXML_ofw_sounds — documents `snd_cursor`,
  `snd_decide`, `snd_cancel`, `snd_error` and the `se_*` XML bindings, which is
  exactly the event→sound mapping this assignment needs
- https://www.sounds-resource.com/playstation_3/xmbxrossmediabar/sound/51095/

**Themes**
- https://www.psdevwiki.com/ps3/PlayStation_3_Theme_(P3T)
- https://www.psdevwiki.com/ps3/index.php?title=01.p3t — a page for the *exact*
  file sitting unopened in our firmware dump at
  `~/.config/rpcs3/dev_flash/vsh/resource/theme/01.p3t`
- `hoshsadiq/ps3theme-p3t-extract` —
  https://github.com/hoshsadiq/ps3theme-p3t-extract
- Theme Studio —
  https://www.psx-place.com/resources/theme-studio-make-2d-3d-themes.1751/

**Icon scaling — high-value, verify it**
- https://www.psx-place.com/threads/research-xmb-icons-resolution-and-scaling.13902/
  reports XMB icons render **194×194 focused / 82×82 unfocused at 1080p**, and
  **128×128 focused / 54×54 unfocused at 720p**. Both work out to ~0.178 of
  screen height focused and ~0.076 unfocused.

  **If true this is structural and we have it wrong.** Our renderer draws every
  category icon at one size (`base_size`, currently 0.145 H). The console
  appears to draw the *selected* icon much larger than the rest — which would
  explain why no single value ever matched a capture. Verify this against
  RPCS3 first; it may reframe much of the crossbar geometry.

---

## Already established — do not re-derive

Measured, with method recorded in `/satassd/rpcs3-xmb/notes/`:

| Fact | Value |
| --- | --- |
| Crossbar motion | exponential chase, k = 0.2411/frame @60Hz, τ = 60.4 ms |
| Held repeat | 300 ms, then 50 ms horizontal / ~72 ms vertical |
| Held "acceleration" | real (~1.3x) but emergent; repeat rate is flat |
| Crossbar pitch | 264 px @1440p |
| Category icon alpha | 0.59 over background |
| Submenu row pitch | 105.9 px @1440p = 0.0735 H |
| Background gradient | per-month, day + night, from firmware `.dds` |
| Four UI sounds | decode identically — a real firmware fact, not a bug |

**Measurement method that works.** XMB elements are translucent over a strong
vertical gradient, so absolute thresholds find nothing — subtract the median of
each row and the gradient cancels. For anything on a regular lattice, position
is the *phase* of that lattice via a single Fourier term (sub-pixel, survives
items leaving the screen edge). Scripts: `/satassd/rpcs3-xmb/measure-scroll.py`,
`fit-model.py`, `simulate.py`.

**The trap that cost the most time:** comparing "median icon height" across the
crossbar is meaningless, because glyphs fill very different fractions of their
quads (0.42 for game, 0.70 for application, and `icon_category_application.png`
is 178×178 where the rest are 128×128). **Compare one specific icon, or crop
both captures to the same scale and look at them.**

---

## Traps that have already cost time

- **The settings menu rewrites `background-type` into
  `~/.config/xmb-phoenix/config.json`.** A stray keypress silently reverts the shell
  to the old procedural background and the next screenshot looks like your change
  did nothing. Check the config before believing a screenshot.
- **Synthetic input goes to whatever is focused.** RPCS3 runs fullscreen on the
  same output as XMB Phoenix; keypresses meant for one reached the other and opened
  the emulator's video settings. Focus by window id, then confirm which window
  responded.
- **Never signal a process group** (`CLAUDE.md` rule 7) — it logs the desktop
  out. Kill by pid, refusing pid 1, self and ancestors. `pkill -f rpcs3` matches
  your own shell.
- **RPCS3:** `--installfw` does not work with `--no-gui`; first boot compiles
  ~389 PPU modules and takes minutes; it boots to a setup wizard, not the
  crossbar; the XMB's idle screensaver blanks the screen and looks like a crash.
- **Root filesystem runs chronically full.** Keep captures on `/satassd`; check
  `df -h /` first.
- `assets/ps3/` is gitignored deliberately — GPLv3 fork with a public remote, so
  no Sony material in git. Numbers and notes are fine; artwork is not.

---

## The deliverable

**A research document.** Extend `docs/research/RESEARCH.md` or add a companion under
`docs/`, structured so it can be implemented from:

- Every fact with its source and tier
- **Cite entire projects, with URLs** — not vague references
- Complete tables (event→sound, row→icon), not samples
- Open questions listed as open questions
- Anything unsourced flagged as unsourced

Update `docs/PROGRESS.md` at the end, per `CLAUDE.md`. Code changes arising from the
research are welcome, but the document is what is being asked for.

---

## Clean up the machine when you are done

Leave nothing lying around. Current leftovers:

- `/satassd/rpcs3-xmb/` — RPCS3 AppImage (94 MB), `PS3UPDAT.PUP` (206 MB),
  capture and measurement scripts, `captures/`, `notes/`
- `~/.config/rpcs3/` — firmware `dev_flash` (189 MB) and caches; also
  `~/.cache/rpcs3`, `~/.local/share/rpcs3` if present
- A temporary niri rule pinning `rpcs3` to DP-1 in `~/.config/niri/config.kdl`.
  **The XMB Phoenix rule beside it is wanted — keep that one.** Backup:
  `~/.config/niri/config.kdl.bak-xmb-phoenix`
- Possibly stray `xmb-phoenix.bin` and `rpcs3` processes

Teardown (also in `/satassd/rpcs3-xmb/CLEANUP.md`):

```bash
rm -rf /satassd/rpcs3-xmb ~/.config/rpcs3 ~/.cache/rpcs3 ~/.local/share/rpcs3
```

Nothing was installed system-wide; no pacman/AUR packages were added.

**Before deleting, preserve the evidence.** The captures and `notes/*.md` under
`/satassd/rpcs3-xmb` are the primary sources behind every number in
`docs/research/RESEARCH.md`. Fold what is still needed into the repo's docs (numbers and
notes, not Sony artwork) rather than losing it with the directory.

Leave `~/.config/xmb-phoenix/config.json` with `"background-type": "spline"` — that
one is intended.

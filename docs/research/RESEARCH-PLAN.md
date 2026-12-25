# Research and implementation plan — the shell's behaviour

**Scope of this plan: everything the XMB *does*.** Sprite work and background
behaviour are explicitly **out** — the wave, the spline, the recording, category
icon art and their motion are settled or parked, and no agent working from this
plan should touch them. What is in scope is the keyboard, users, settings,
dialogs, prompts, notifications, sounds-as-events, and the interaction rules that
tie them together.

`PLAN.md` still owns the milestone order. This file owns *what is known well
enough to build* and *what has to be found out first*.

---

## 1. Scope decisions (Brett, 2026-08-14)

These were open questions that changed what the research is for. They are
settled; do not relitigate them.

| Question | Decision | What it implies |
| --- | --- | --- |
| **On-screen keyboard** | **English + the IME chrome.** | Reproduce the ABC / ABCÀ / 123 / full-width modes and the symbol palette exactly, *and* build the candidate window and mode-cycling UI so the layout is PS3-correct — but do not reverse-engineer Sony's conversion or prediction engine. The IME can be inert; it must not be absent, because its chrome sets the geometry. |
| **Users** | **XMB-local profiles.** | Profiles live under `~/.config/xmb-phoenix`: name, avatar, and whatever the console scopes per user. No PAM, no logind, no real session switching. The research question becomes *what does the console scope per user*, because that list is the profile schema. |
| **Settings** | **Map to real Linux equivalents.** | Keep the console's structure and wording where it fits, but every row does something real on this box. Rows with no Linux analogue are replaced by XMB Phoenix-native ones **in the same visual language** rather than rendered inert. The deliverable is a classified inventory: mappable / needs-replacement / dead. |

---

## 2. The constraint that shapes the schedule

**RPCS3 is one instrument and cannot be driven by two agents at once.** Standing
it up is the expensive part — first boot compiles ~389 PPU modules — and
scripted navigation is lossy, so every live question should ride in one campaign
with one owner and one shot list, rather than being rediscovered per topic.

Everything else is offline work on artefacts already on disk and parallelises
freely.

| Workstream | Needs RPCS3 | Parallel |
| --- | --- | --- |
| Capture campaign (W1) | yes | **no — single owner** |
| Code recovery from `.sprx`/VSMX (W2) | no | yes |
| Settings→Linux mapping inventory (W3) | no | yes |
| Users profile-model brief (W4) | no | yes |

---

## 3. Workstreams

### W1 — The capture campaign *(sole owner of the emulator)*

One session, one shot list, because the setup cost is the whole cost.

1. **OSK.** Reached from **Users → Create New User → the name `EditBox`** — no
   game required (§7.4b). *The keycap→cell map is no longer why you are here —
   W2 recovered it from the plugin binaries on 2026-08-14 (§7.5).* What is left
   for capture: which layout table appears in which UI mode, where the window
   sits on screen, and the guide row. Confirmatory, not exploratory.
2. **Pad bindings, by experiment.** Press each button and record what moves:
   which is Space, which is Backspace, whether L1/R1 move the caret or switch
   mode. The firmware names the actions and spells out exactly one chord
   (□ + L1 = Delete All); the rest is unstated (§7.5c).
3. **Users flows.** Create, edit, delete, log in, log out, automatic login. And
   settle whether the avatar picker really is the photo browser — §7.4b infers
   it from the wording *"Select an image to use as an icon"* and says so, but it
   is not verified.
4. **Settings in motion.** How a submenu opens, the option-list widget being
   driven, confirm dialogs, transitions. §3.3 and §7.3b have the structure from
   XML; what is missing is behaviour.
5. **Ride-alongs, because the console is already up.** Animation durations
   (open question 6 — confirmed 2026-08-14 to exist nowhere in `sysconf_plugin`,
   whose object tree has no animation element at all); the folder-row size stuck
   at 0.46–0.59 correlation (open question 5); the in-game XMB (open questions
   1 and 7).
6. **Three sprite-sheet playback rates — a cheap, high-value shot.** The frame
   counts are already known offline (checkbox tick 7 frames, arrow 14, playing
   indicator 30 — §7.3b). Only the rate is missing, and one frame per vsync
   would make them 117 / 233 / 500 ms. All three are on screen constantly, so a
   high-frame-rate capture converts three hypotheses into three measurements at
   almost no cost. Do this before the harder shots.

**Guardrails, all learned the hard way and all mandatory:**

- `navsteps.sh` — capture a frame after **every** press. Roughly one press in
  five is dropped even at 2 s intervals, so blind key counts land on the wrong
  column.
- **"Turn Off System" is blacklisted.** Confirming it is what killed the last
  OSK attempt: black screen, silent recording, nothing learned.
- Focus RPCS3 **by window id** and confirm which window responded. Synthetic
  input goes to whatever is focused, and XMB Phoenix has caught keys meant for the
  emulator before.
- **Never signal a process group** (`CLAUDE.md` rule 7). Kill by pid, refusing
  pid 1, self and ancestors. `pkill -f rpcs3` matches your own shell.
- Captures land on `/satassd`; check `df` first — it is at 97 %, 72 G free.
- No Sony artwork enters git. Numbers and notes only.

### W2 — Code recovery — ✅ **mostly done 2026-08-14**

The keycap map is not in the resources but **is** in the decrypted plugin
binaries, as null-terminated UTF-16BE tables on a 24-byte stride. Recovered in
full: every layout the console ships (English, full-width, accented `ABCÀ`,
Japanese kana, Russian, Bopomofo, Cangjie, Korean, Polish, Turkish), the
**10 × 4 two-shift-state** grid shape, and `oskpanel`'s multi-tap cycle table.
The two plugins turned out to be **two input methods, not two art sets**. §7.5.

No Ghidra was needed — the tables are plain data and a string scan found them.
That is worth remembering before the next module gets disassembled.

**Still open here:** the pad bindings (open question 10) and how the symbol
palette's strings map onto its 49 buttons (open question 11). Neither is in the
string tables, so both belong to W1 now.

### W3 — Settings→Linux mapping inventory — ✅ **done 2026-08-14**

`docs/research/SETTINGS-MAPPING.md`. All 18 console rows classified keep / map / replace
/ drop, with the Linux mechanism named for every `map` and an XMB Phoenix-native
replacement proposed for every `replace`.

Headline: the console ships **17 top-level rows to the shell's 7**, so this is
mostly an expansion, and **Accessory Settings is the strongest match in the
tree** — nine of its sixteen sub-rows (key repeat, pointer speed, Bluetooth
device management, audio device selection …) are implementable with the wording
left verbatim, because Sony wrote that menu for a console with keyboards, mice,
headsets and pads attached, which is this machine.

**Still open:** behaviour rather than structure — no settings submenu has been
watched in motion. That stays with W1.

### W4 — Users profile-model brief *(offline)*

What the console scopes per user, versus what an XMB-local profile should scope.
Plus the create/edit/delete flows, which §7.4b already has verbatim strings for.
Best run after W1's user captures.

---

## 4. Implementation queue

Ordered by **confidence**, not by appeal. A thing enters this queue when the
research behind it is sourced well enough that an implementer will not have to
guess, because guessing is what caused three numbers to be walked back.

| # | Item | Confidence | Why |
| --- | --- | --- | --- |
| 1 | **The button-prompt row** (`page_btnnavi`) | **Highest — do it now** | Strings T2 and verbatim; the 100 ms linear fade is the *only* animation duration the firmware states anywhere; placement, glyph size and gap are T1/M measured. And the plumbing already exists — this is a correction, not a new subsystem. See §5. |
| 2 | Modal dialog letterboxing | High | The undimmed band is 0.183 H–0.815 H, identical to the pixel across two unrelated dialogs, with a control frame proving the dialog causes it. §7.3a. |
| 3 | Notification toasts | High | One-line (`notification_a`) and three-line (`_b`) shapes, prerendered, complete icon set, shadow offset (+1, −1). §7.2. **Plan: docs/NOTIFICATIONS.md.** |
| 4 | Sound events | Medium-high | The event→sound table is complete (§2.3) and it is a *two-waveform* model, not five sounds (§2.2a). The shell currently loads five different tier-3 `NSE.*` files, so it is faithful in plumbing and wrong in content. Asset-and-mapping work, not architecture. |
| 5 | Settings widget kit | Medium | The kit and the option-list layout are T2 (§7.3b) and the option data is extracted, but no widget has been seen in motion. Wants W1 first. |
| 6 | Users pages | Medium | The create page's whole object tree and strings are known, but it needs a text field — which needs the OSK. Blocked behind 7. |
| 7 | On-screen keyboard | **Built 2026-08-16** | English full keyboard, both shift states, from the firmware tables. What is left is not layout but *input*: L1/R1 caret, L2/R2 accent and case, SELECT input mode and START Enter have no `action` to arrive on, so they sit on the on-screen function band instead of the pad. Closing that needs the `action` enum and `shell::button_down` extended past the four face buttons — and a button icon per new action, since `reload_button_icons` walks the enum. |

---

## 5. First implementation task — the button-prompt row

**The row exists and is wrong, which is the ideal first task.** It is inherited
from upstream as `shell::render_controller_buttons()`
(`src/app/shell.cppm:106`), fed by each menu's `get_button_actions()`, backed by
`buttonTextures[]` + `reload_button_icons()` (`src/app/shell.cpp:1371`), and
called from five places:

| Call site | Position |
| --- | --- |
| `src/app/components/main_menu.cpp:495` | `0.5f, 0.9f` |
| `src/app/components/message_overlay.cpp:200` | `0.5f, 0.9f` |
| `src/app/components/progress_overlay.cpp:80` | `0.5f, 0.9f` |
| `src/programs/image_viewer.cppm:67` | `0.5f, 0.95f` |
| `src/programs/text_viewer.cppm:237` | `0.5f, 0.95f` |
| `src/programs/video_player.cppm:445` | `0.5f, 0.95f` |

So the plumbing, the icon set and the per-menu action protocol are all in place.
**Every visual decision in it is upstream's guess, and each one is now
measurable.** That means the work is a correction against known numbers rather
than a new subsystem — the lowest-risk way to start, and it touches no sprite or
background code.

**What is wrong today, against the measurements:**

| Now | Should be | Source |
| --- | --- | --- |
| Centred — `current_x = x - total_width/2` | **Left-aligned** | §7.3a |
| y = 0.9 (and 0.95 in the viewers) | **y ≈ 0.833 H**, one value everywhere | §7.3a |
| One hardcoded `size = 0.05f` for glyph and label alike | Glyph **12×13 px @720p** (0.0181 H); label Rodin **13 px @720p** | §7.3a, §5.4 |
| Spacing via `min_width = 0.15f` per item | **12 px gap** glyph → label | §7.3a |
| Appears and disappears instantly | **100 ms linear fade** (`accelMode` 0x0) | §7.1 |
| Icon plane only | Icon plane **plus a shadow plane** | §7.1 |

`src/app/components/main_menu.cppm` lines 230, 288 and 295 already work out the
px@720p → NDC conversion for Rodin (`draw_text`'s y is the cap top; its `scale`
is one line height in NDC, and NDC spans 2). **Reuse that reasoning rather than
re-deriving it**, and do not silently change it.

**The spec, entirely from this repo's own research:**

- Four buttons, each an icon plane **plus a shadow plane** — `cross`, `circle`,
  `triangle`, `rectangle` (Sony's name for square). §7.1.
- Wording, verbatim: **Enter**, **Back**, **Cancel**, **Options**; also OK, Yes,
  No, and *"Press the PS button."* §7.1.
- **Left-aligned, not centred**, at y ≈ **0.833 H**. §7.3a.
- Glyph **12 × 13 px @720p** (0.0181 H), very nearly square, about the same
  height as its label's cap height. **12 px gap** glyph → label. Label is Rodin
  **13 px @720p** (≈ 0.6 × an unselected row label). §7.3a, §5.4.
- Show/hide is a **100 ms linear fade** (`accelMode` 0x0) on the shadow plane.
  §7.1.
- **No horizontal rule** above it — checked for explicitly at four thresholds
  and absent. What reads as a divider in screenshots is the edge of a modal's
  dimming. §7.3a.
- The confirm button follows the console's ✕/○ swap rather than being
  hardcoded — `%E`/`%e` are glyph-substitution escapes. §7.5b. The shell already
  has a `controller-type` setting to hang this on.
- In-game the wording changes: *": Back"* → *": Back to Game Screen"*, the
  leading colon being where the glyph substitutes. §7.3.

**What the implementer must not do:** invent a prompt the console does not show,
centre the row, draw a separator, size the glyph by eye, or "improve" the
wording. Every value above has a section number; anything not listed there is a
new research question, not an implementation decision. The three numbers that
have already been walked back in this project were all walked back because
someone filled a gap with a plausible value instead of leaving it open.

**Done when:** the prompt row renders left-aligned at 0.833 H with measured
glyph and label sizes at every one of the six call sites, fades in and out over
100 ms, uses the verbatim strings, and follows the `controller-type` setting for
the ✕/○ swap. Verified by screenshot against `docs/research/PS3-XMB-REFERENCE.md` §7.3a's
figures, not by "it compiles".

---

## 6. Sources

Everything here is sourced from this repo's own documents, in the tier order
`CLAUDE.md` sets out:

- `docs/research/PS3-XMB-REFERENCE.md` §2.2a, §2.3, §3.3, §5.4, §7.1, §7.2, §7.3, §7.3a,
  §7.3b, §7.4b, §7.5, §7.5b, §7.5c, §9
- `docs/research/RESEARCH.md` §8
- Working tree: `/satassd/rpcs3-xmb/` and `rco-work/` (temporary — `CLEANUP.md`)

## Deferred: on-demand glyph staging (font engine)

The font renderer (`AuroreEngine/src/components/font_renderer.cppm`) draws only
glyphs already in its atlas; `renderText` **skips any glyph not staged, with no
advance**, so unstaged characters vanish entirely. The atlas is pre-populated
with ASCII + Latin-1 plus a small hand-added symbol set (™, curly quotes, en/em
dash, …, €, •) — a whitelist. `stage_glyphs()` exists and is called once per
frame in `shell.cpp` but hardcoded to the literal `"™"`.

Proper fix (deferred, Brett 2026-08-16): have `draw_text`/`renderText` push their
strings into a per-frame accumulator, then run one `stage_glyphs` pass over last
frame's strings before `beginRenderPass` (one-frame lag is fine). Then delete the
`"™"` hack and the whitelist. Watch the staging-buffer size guard and atlas space
when many new glyphs land at once. Not urgent — friend names are ASCII-cleaned in
the sidecar; matters only for raw non-Latin text (CJK/Cyrillic names, unusual
symbols in message bodies).

## Queued 2026-08-16 (Brett, end of session)

1. ~~**Compose screen.**~~ **Done 2026-08-17.** Built as a `mode` on
   `message_view`, which the firmware then confirmed was the right shape:
   `friendim_plugin` carries `recv_page` and `send_page` with the same element set
   in the same order (docs/research/PS3-XMB-REFERENCE.md §7.5d). Replying opens the card
   pre-filled with a `msg_re_header` ("Re:") subject; fields take the OSK in
   place; Create Message opens it empty and resolves a typed Online ID against
   the Friends list. Verified headless via `--compose-demo` and then through the
   real path against a `--fake` sidecar (docs/TESTING.md §2c).

   **What is left of it**, now that the plugin has been read properly:
   - **The paperclip / attachments.** `Base_Clip` (100×60, lying diagonally) and
     `Attach_Clip` (33×113, upright, for when something *is* attached) are
     decoded and measured but not drawn, and the flow behind them —
     `msg_attach`, `msg_attach_image_select`, `msg_error_attach_size_over`,
     `Attach_Photo`/`Attach_Voice`/`Attach_Gamedata` — is not implemented.
     Discord has no equivalent for most of it, so decide the scope before
     building any of it.
   - **The cancel confirmation.** ○ on a draft closes it; the console asks
     `msg_create_msg_cancel_ask` first. Blocked on the overlay stack: a component
     cannot close an overlay below the one that answered the dialog. The
     `cancel_callback` seam exists for when it can.
   - **`tex_bottom_button`.** The view is fed `icons/icon_button_dialog*.png`
     where the firmware uses `tex_bottom_button` / `_focus` + a separate
     `tex_button_shadow`. Harmless today (both are 60×60, which is what
     `cap_uv = 0.42` assumes) but it is the wrong plugin's art.
   - **`tex_line` and `tex_arrow_*_large` as textures.** Both are approximated —
     the fading rule by twelve alpha-graded segments, the scroll arrows by ▲/▼
     glyphs. Adding them to `fetch-ps3-assets.sh` would replace both.
   - **Recipient picking.** `msg_select_from_friend` / `msg_select_from_chatroom`
     and `msg_head_count` ("Recipients", plural — the console sends to many).
     Ours takes one typed Online ID.
2. **More OSK firmware research.** The decrypted plugins are in
   `/satassd/rpcs3-xmb/rco-work/self/` (`oskfullkeypanel_plugin.prx`,
   `oskpanel_plugin.prx`, `osk_plugin.prx`) and the dumped art in
   `oskfull_png/`, `oskpanel_png/`, `osk/`. Open questions worth the dig, in
   order of value to what is already built:
   - ~~**The function band.**~~ **Done 2026-08-17.** Settled from Sony's own
     illustration and its per-key crops: two rows of exactly ten cells, and the
     colour coding is a real taxonomy (gold = character set, blue = editing,
     mint = mode/commit). Implemented and covered by
     `tests/osk-layout-test.py`. Full table in
     docs/research/PS3-XMB-REFERENCE.md §7.5c. **The images are under
     `.../en/ps3/current/imgs/`** — the missing `current` segment is why this
     stayed open, and the Wayback API is no use (502/503).
     What is left behind it, none of it blocking: the **symbol palette** (a 7x7
     scrolling grid, §7.5c — the per-cell characters are in no resource, so do
     not invent them), the **mini keyboard** (`oskpanel_plugin`'s multi-tap, the
     second input method), **Input Mode** (scripts we do not carry), and
     **Copy/Paste**, which live under the prediction window rather than in the
     band. All four are drawn and answer `unsupported`.
   - ~~**The OSK sounds are extracted but not wired.**~~ **Done 2026-08-17.**
     `result::osk_enter_sound` / `osk_cancel_sound`, loaded by `shell` through the
     usual `load_sound_multi` fallback chain, extracted by `fetch-ps3-assets.sh`
     (which now runs `vag2wav.py` over `osk_plugin` too — the keyboard's sounds are
     not in `system_plugin`). Verified on a real window; sound loading sits inside
     `if(!win->config.headless)` so a frame dump cannot prove it.
   - ~~**The key art and label textures are still drawn, not sampled.**~~
     **Done 2026-08-17.** 25 textures through `assets/ps3/osk/` and
     `shell::osk_texture()`, with a gradient/text fallback for every one so the
     keyboard still comes up without a firmware tree. Blend against the console
     went 21.1 % → 16.1 %, the remainder being content rather than geometry.
     **Note:** `draw_image_uv`'s `w` is *not* a plain screen fraction despite its
     comment — it comes out aspect-times too wide, measured. Divide by
     `renderer.aspect_ratio`.
   - **Still drawn rather than sampled:** the accent keycap `a/à` (the firmware has
     `aA` and `aaAaAA` but no plain accent cap), the four cursor arrows, and the
     `a 0` mode indicator (`MODE_BASE` + `MODE_GUIDE_*` exist and are unused).
   - **A live capture rig now exists**: `/satassd/rpcs3-xmb/osk/oskrun.sh` +
     `oskpad.py`, 1280x720 headless, fork binary (the only one with Evdev), uinput
     pad created before boot. Use it rather than re-deriving from printed figures —
     it is what caught the 0.652 window scale. §7.5g has the traps.
   - **`<LOCALE>_LABEL_*` comes out of the dump truncated.** `EN_LABEL_MODE`
     holds "Input Mod" + half an "e" in its 140 px; `EN_LABEL_CLOSE` loses the "r"
     of "Enter" (§7.5i). The console shows both in full, so either the firmware
     draws those words as text or the dump is losing columns. Worth re-extracting
     with a different tool before trusting any `*_LABEL_*` asset. The band
     currently draws text.
   - **The pad buttons still cannot reach it.** L1/R1/L2/R2/SELECT/START have no
     `action` to arrive on, so those functions are reachable only via the on-screen
     band. Closing that means extending `action`, `shell::button_down` and
     `reload_button_icons` (which walks the enum and wants an icon per action).
   - The `ABCA` accented table at 0x409c0 and the full-width block at 0x402e8,
     both recovered but not transcribed into `osk_overlay.cppm`.
   - ~~The symbol palette: 49 `Button` elements against strings of 33/59/34
     characters.~~ **Shape settled 2026-08-17:** it is a **7x7 grid that
     scrolls** (`sym_btn01`-`49` do carry positions, `posX` 0.5-6.5 by `posY`
     -0.5--6.5, with `scroll_bar_base` at `posX=7`), which is why the counts never
     divided into 49. The per-cell character assignment is still in no resource —
     same negative result as the keycaps. Do not invent a mapping.

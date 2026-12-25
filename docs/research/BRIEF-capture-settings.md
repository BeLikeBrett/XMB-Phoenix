# Brief — capture the Settings UI on the real console

**Goal, in Brett's words:** the settings, the pop-out submenus, and *how the
setting actions look and feel when changed* must be PS3-like. Structure is
already documented; **this brief is about behaviour and timing**, which no
resource file contains.

You are the **sole owner of RPCS3** for this run. Nothing else may drive it.

---

## What is already known — do not re-derive it

Read `docs/research/SETTINGS-MAPPING.md` first; it is short. The structure is settled
(**T2**, from `sysconf_plugin.rco`) and you are confirming and timing it, not
discovering it:

- A setting is **a list, not a switch** — 161 `MList` widgets, 9 checkbox
  groups, 5 spinners. A two-state setting is a two-row list reading `Off` then
  `On`.
- Options open **below** the setting (`<setting>_LowerMenu`), never in a popup.
- The contract is `OnActivatePage` → `OnInitMlist` → `OnScrollInMlist` →
  `OnPushMlist` (commits) → `OnCancelConfig`. **Choosing commits immediately —
  there is no apply step.**
- Selection is a **soft glow**, not a box (`tex_default_text_focus`).
- `sysconf_plugin` contains **no animation element at all** — verified by
  censusing its 2.4 MB object tree. Every duration below has to be filmed.

## The shot list

Ordered cheapest-first so that a run cut short still returns something.

### 1. The three sprite-sheet rates *(cheapest, do first)*

Frame counts are already known offline; only the playback rate is missing. If
each plays one frame per 60 Hz vsync they are 117 / 233 / 500 ms — **treat that
as a hypothesis to test, not an answer**.

| Widget | Frames | Where to find it |
| --- | --- | --- |
| Checkbox tick | 7 | any checkbox setting |
| Arrow | 14 | on screen constantly |
| Now-playing indicator | 30 | Music playback |

Capture at the highest frame rate the harness allows and count frames between
first and last state.

### 2. A submenu opening and closing

The headline missing number. Enter a Settings row, film the transition, leave
it, film that too. Deliver: **duration in ms, and the easing shape** — does it
ease in, ease out, both, or run linear? Sample the position per frame rather
than eyeballing it; the crossbar work already established that an exponential
chase and a linear ramp are easy to confuse by eye.

Compare against the shell's current 133 ms, which is upstream's and unsourced.

### 3. An option list being driven — *the "feel" of a change*

This is the part Brett specifically asked for. On a two-option `Off | On` row:

- how the lower menu **appears** — does it slide, fade, expand? over how long?
- what the **cursor** does moving between the two rows, and its timing
- what happens **at the moment of commit** (`OnPushMlist`): does the list close
  immediately, is there a confirmation beat, does the row's displayed value
  animate to the new one or snap?
- **the sound at each step** — moving within the list, committing, cancelling.
  Cross-check against the event→sound table in §2.3; expect `snd_cursor` on
  move and `snd_decide` on commit, and confirm rather than assume.
- what **cancelling** looks like versus committing

### 4. A multi-option list

Same again on a longer list (a `Fast | Normal | Slow` scale, or the language
picker at 18 options) to catch what a two-row list cannot show: scrolling
behaviour, whether the selection wraps at the ends, and whether the scrollbar
(`Scroll`, 8 × 172 px) appears only when needed.

### 4b. The button-prompt row's left edge *(added after the prompt-row implementation)*

**The one number the prompt-row work could not source.** §7.3a measured the
prompt row on a **modal dialog**, where the ✕ glyph sits at x 484–495 @720p —
0.378 W, which is plainly not a screen margin. The implementer read that as
dialog-relative and used the **safe-area left edge instead (0.05 W, from §6.1's
1728/1920)**, flagging it as inference. That reading is reasonable and it is
still a guess.

Film the prompt row **on the crossbar and on a Settings page** — anywhere that
is not a modal — and measure its left edge. One frame settles it. If it lands
at 0.05 W the inference was right; if it lands elsewhere, six call sites need
the real number.

### 5. Row subtitles and focus

§3.3 records that **only the selected row shows its subtitle**. Confirm, and
time the subtitle's appearance — does it fade in with the selection or appear
instantly? Also film the soft-glow focus marker moving between rows.

---

## Guardrails — all mandatory, all learned the hard way

- **`navsteps.sh` — capture a frame after *every* press.** Roughly one press in
  five is dropped even at 2 s intervals, so blind key counts land on the wrong
  row. Do not trust a count; look at the frames.
- **"Turn Off System" is blacklisted.** Confirming it is what killed the last
  OSK capture attempt — black screen, silent recording, nothing learned. Know
  where the cursor is before every confirm.
- **Focus RPCS3 by window id** and verify which window responded. Synthetic
  input goes to whatever is focused, and XMB Phoenix has caught keys meant for the
  emulator before.
- **Never signal a process group** — no `kill(-pgid)`, `killpg`, `pkill -g`.
  Under this systemd session the compositor, the bar, every terminal and every
  game share one process group, so a group kill logs Brett out of his desktop.
  It has happened once. Kill by pid, refusing pid 1, self and ancestors. Note
  that `pkill -f rpcs3` matches your own shell.
- **Captures go on `/satassd`** — check `df` first; it is at 97 %, 72 G free.
  Root has 256 G but is not where this belongs.
- **No Sony artwork enters git.** Numbers, timings and notes only.
- RPCS3 gotchas already paid for: `--installfw` does not work with `--no-gui`;
  first boot compiles ~389 PPU modules and takes minutes; it boots to a setup
  wizard, not the crossbar; the idle screensaver blanks the screen and looks
  exactly like a crash.

## Deliverable

Extend `docs/research/PS3-XMB-REFERENCE.md` §7.3b with a **timing table**: every
transition above, its measured duration, its easing shape, and its sound. Mark
each **M** (measured) with the method, and leave anything you could not get as
an open question rather than filling it with a plausible number. Update the
open-question list, and append a `docs/PROGRESS.md` entry.

**A bounded result is a real result.** "The submenu open is between 100 and
150 ms, correlation too low to pin" is worth more than a confident 133.

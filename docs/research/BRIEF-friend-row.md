# Brief — the Friend row: card plate, status badge, avatars

> ## ✅ FINAL SPEC — the A/B pair settles it. 2026-08-15
>
> **Look at these two images first. They are the whole spec:**
> `~/Pictures/ps3-reference/hw-SAME-friend-UNfocused.png` and
> `hw-SAME-friend-focused.png` — the same Friend, same data, focus the only
> difference. `~/Pictures/ps3-reference/README.md` explains the library and
> which sources outrank which.
>
> **Focus adds exactly three things and changes one. Nothing else moves.**
>
> | Element | Unfocused | Focused |
> | --- | --- | --- |
> | Background | **none**, wave shows through | **glossy themed card** |
> | Avatar | square, thin border | **unchanged** |
> | Badge | blue dot | **unchanged** |
> | Online ID | dimmer | **brighter + glow** |
> | Activity line | `[controller] DC Universe Online` | **unchanged** |
> | Comment | **absent** | **white speech balloon above the name** |
> | Trophy level | absent | star + number, far right |
>
> **The row is NOT re-laid-out on focus.** Same elements, same positions; the
> card appears behind and the extras appear around them. Implement it that way
> — one row layout, plus a focus decoration. That is precisely what the first
> attempt got wrong by applying the focus treatment to every row.
>
> **The avatar slot is SQUARE** (`hw-focused-card-closeup.png`), inset with a
> light border, ≈0.85 of card height. **Discord avatars are square too**, so
> they drop in with no cropping.
>
> **Card proportions, ±10 % — a photo of a screen, so do not encode to three
> decimals:** card ≈ **4:1** width:height; badge ≈ **1.1×** the name's cap
> height.
>
> **Build now:** the card, the brightened name, and the comment balloon
> (`tex_speech_balloon`, 450×87 — the stub can carry a custom-status string).
>
> **Trophy level: leave the slot EMPTY** (Brett, 2026-08-15). Do not draw it and
> do not substitute anything for it — an invented number there would read as
> real. Keep the space in the layout; something may earn it later.
>
> **Also add `comment` to the friend model** as a field separate from
> `activity`. They are different things: the activity line shows in **both**
> focus states, the comment only when focused. Give two or three stub Friends a
> comment so the balloon is visible in your verification frame, and leave the
> rest without one — a Friend with no comment must show **no balloon**, not an
> empty one.
>
> ## ⭐ Third pass — the card is the focus highlight (superseded by the above)
>
> Real-hardware photographs settle this. Reference images:
> `~/Pictures/ps3-reference/hw-*.png`. **Look at them before coding.** They
> outrank everything below, and they outrank the manual renders (now moved to
> `manual-lowres/`, which is where the earlier bad guidance came from).
>
> **Unfocused rows have NO card.** Avatar, badge, name and caption sit directly
> on the wave. Keeping the plate off was right.
>
> **The focused row gets a card** — one card, on the selected row only:
>
> - a **full-width rounded rectangle** spanning nearly the whole column
> - a **glossy vertical gradient** fill, not flat
> - a lighter **border** than the fill
> - **coloured from the theme** — orange, pink and blue across three consoles
> - the **name brightens** and gains a glow
>
> **The focused card shows two things the unfocused row does not:**
>
> - the **trophy level** — a star and a number — at the **far right**
> - the Friend's **comment in a white speech balloon above the name**. That is
>   `tex_speech_balloon` (450×87), already in the decoded set with no known use
>   until now.
>
> Neither has a Discord equivalent yet, so **build the card, leave those two
> out**, and say so — do not invent placeholders for them.
>
> **The second line is the current activity**, not strictly a game: one console
> shows *"YouTube"* beside the controller icon.
>
> Avatar borders differ in colour per Friend. **Do not derive meaning from that
> yet** — it is unestablished whether the colour is in the avatar art or drawn.
>
> ## ⛔ Second pass — the per-row card was WRONG (superseded by the above)
>
> The first build drew the card as specified below and **it does not look like
> the console**. Brett's frame shows blocky grey slabs of differing widths
> behind each name, a fat grey ring around each avatar, and the status spelled
> out as a word. All three are wrong. This is a brief error, not your error —
> the sections below were written from a misreading of the art, and the correct
> reading arrived after you had already read them.
>
> **Do these four things:**
>
> 1. **Delete the right plate.** Do not draw `item_tex_FriendCardR` at all, in
>    any form. **Nothing is drawn behind the name.** The background wave shows
>    through, exactly as it does behind every other row in the shell. This is
>    what is producing the blocky, uneven slabs.
> 2. **Stop scaling the whole 54×57 card to the row height.** That is what makes
>    the fat grey ring. The **avatar** fills the row's icon quad; any frame is a
>    **thin light outline hugging it**, not a ring a third as wide as the
>    picture.
> 3. **If in doubt, draw no frame at all.** An avatar with rounded corners, no
>    frame, is much closer to the console than what is there now. Getting the
>    plate and the ring out is worth more than getting a frame in.
> 4. **Never write the status as a word.** Delete "Online" / "Offline" /
>    "Not Available" from the row. The badge carries the status — that is its
>    entire job. The only text under the Online ID is the **Last Sign-In**
>    caption (offline) or the **game title** (in-game).
>
> Target, from Sony's own screenshot:
>
> ```
> [avatar, rounded, no slab]  [badge] Online ID
>                                     Last Sign-In: 5 Minutes Ago
> ```
>
> Keep everything you did well: the badge choice per status, badge left of the
> name, the caption ladder, the ordering, and the honest sourced-vs-derived
> comments. Only the card art and the status word need to go.
>
> ## ⚠ CORRECTION — read this first, 2026-08-15
>
> A real screenshot of the console's Friends list (Sony's own User's Guide,
> `manuals.playstation.net/document/en/ps3/imgs/status001.jpg`) has since been
> obtained and measured. **It contradicts part of §1 below.**
>
> **Frame yes, plate no.** Two Sony screenshots have now been read. The avatar
> **is** drawn inside a light **rounded-square frame** — so
> `item_tex_FriendCardLROUND` is real and is drawn *around the avatar*. What
> does **not** exist is a wide plate running right behind the name:
> `item_tex_FriendCardR` is **not** a backing for the text. Draw the frame
> around the picture; draw nothing behind the words.
>
> **The Last Sign-In caption goes UNDER the Online ID, left-aligned with it —
> not right-aligned at the far edge of the row.** The current build
> right-aligns it. That is wrong and should be fixed in this chunk.
>
> ```
> [avatar in rounded frame]  [status badge] [Online ID]
>                                           [Last Sign-In: 5 Minutes Ago]
> ```
>
> When the Friend is in a game, that second line is `[controller] [game title]`
> instead.
>
> **What the screenshot does confirm:**
>
> - **The status badge sits immediately left of the Online ID** — exactly the
>   placement decided in §3. Confirmed by the console, so it is no longer just a
>   decision.
> - **The row is two lines of text to the right of the avatar:**
>   - line 1: `[status badge] [Online ID]`
>   - line 2: `[controller icon] [game title]` — **only when in a game**
> - **The status word is never written out.** No "Online", no "Offline" in the
>   row. The badge carries it. A row that prints the status as text is wrong.
> - **The unread-message badge sits over the avatar's top-left corner**, with
>   the count on it (the screenshot shows a "1").
> - An offline friend shows the red ✕ badge and **no second line**.
>
> So the build order for a row is: avatar (rounded square) → unread badge over
> its top-left → status badge + Online ID on line 1 → controller + title on
> line 2 when in-game. Sizes and spacings are still unmeasured; keep the
> existing row geometry and place within it.


**Self-contained.** Read this and `CLAUDE.md`. `docs/FRIENDS.md` **§1.4b** is the
source of record for everything here if you want the full context — it is short.
Do **not** read `docs/research/PS3-XMB-REFERENCE.md`; it is 107 KB and irrelevant.

The Friends column already exists and works: columns, ordering, captions,
sign-in flow, stub provider. **Do not change any of that** — the ordering and
the caption ladder were verified correct. This chunk is purely how a row
*looks*.

**Still no Discord code.** Not a dependency, not an import.

## The problem

A row currently draws a bare avatar with the status spelled out as a word
underneath. The console draws a **card** with a **coloured badge**. That is the
gap.

## 1. A row is a card

`item_tex_FriendCardLROUND` and `_LSQUARE` are **white frames with a window cut
through them**; `item_tex_FriendCardR` is a **solid right cap**. All three are
**54×57**. Composed: avatar inset in the window at the left, plate continuing
right behind the name.

| Feature | Value |
| --- | --- |
| Card piece | 54 × 57 |
| Avatar window | **x 12–49, y 9–47** → **38 × 39** |
| Border above / below window | 9 px each (vertically centred) |
| Border left of window | **12 px** |
| Seam slot, both pieces | 2 px transparent column at x 2–3 |

The L piece has only 4 px right of the window because **that edge is the seam**
where R butts on, not a border. So the card is **L + stretched middle + R** —
the same nine-slice idiom as the OSK window.

`LROUND` vs `LSQUARE` differ **only in corner radius**. That is the avatar
treatment, not two different cards.

**These are white masks.** They are tinted, not blitted as-is.

## 2. Status is a badge, not a word

| Texture | Size | Appearance | Meaning |
| --- | --- | --- | --- |
| `tex_indi_Sign_in` | 28×28 | blue circle | Online |
| `tex_indi_Sign_out` | 28×28 | red circle, white ✕ | Offline |
| `tex_indi_AFK` | 28×28 | amber circle, clock | Not Available |
| `tex_indi_Game` | 38×24 | grey controller | in a game |
| `tex_indi_Message` | 42×30 | envelope | has a message |
| `tex_indi_None` | 28×28 | plain light circle | no state |

Decoded PNGs: `/satassd/rpcs3-xmb/rco-work/friendcard_png/`. Carry them through
`scripts/fetch-ps3-assets.sh` the way the account icons already are.

## 3. Decisions from Brett — settled, not open

- **Badge placement: immediately left of the name**, between the card and the
  Online ID, vertically centred on the name's cap height. The firmware states
  **nothing** about placement — this is a **design decision**. **Comment it as a
  decision in the code.** Sourced values and chosen values must never look alike
  in this project.
- **Discord `dnd` folds into Not Available** — `idle` and `dnd` both wear the
  amber clock. No fifth state is invented, because the console ships no art or
  string for one.

## 4. `tex_indi_Me` is not a badge

It is **300×44** — a wide strip. Your own entry is a **differently-shaped
element**, not a Friend row with a different badge. Do not force it into the
badge slot. Nothing is sourced about how the "Me" row is laid out, so **leave it
out and say so** rather than guessing.

## Rules

1. **Never invent a number.** Everything needed is above. If you need something
   that is not here, **stop and report it as an open question**. Three numbers
   in this project have been walked back because someone filled a gap with a
   plausible value.
2. **Do not change the ordering, the caption ladder, or the sign-in flow.** They
   measured correct.
3. **Nothing under `src/render/` or `shaders/`** — another session owns that.
4. **No Discord dependency.** Out of scope by design.
5. **Never signal a process group** — no `kill(-pgid)`, `killpg`, `pkill -g`.
   The compositor, bar, terminals and games share one process group here, so a
   group kill logs Brett out. Kill by pid, refusing pid 1, self and ancestors.
6. **Do not touch RPCS3** — another session is capturing with it.
7. `git status` shows unrelated modified files from other sessions. Do not
   revert, stash or commit anything you did not change.

## Build and verify

```
cmake --preset dev && cmake --build --preset dev
```

"Compiles" is not "works" (`CLAUDE.md` rule 5). Verify headless:

```
DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Deliver a **signed-in frame** showing cards drawn, avatars inside the card
windows, and the right badge on each row — blue for online, amber clock for not
available, red ✕ for offline, controller for in-game. The badges being visibly
different per row is the thing to prove.

## Done when

Rows render as cards with the avatar in the window and the correct coloured
badge left of the name, the card art is carried by the asset script, the
placement decision is commented as a decision, and you have a frame proving it.
Then append a `docs/PROGRESS.md` entry (newest at top) in the voice of the existing
entries, and report what you built plus anything you could not source.

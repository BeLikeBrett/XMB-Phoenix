# PROGRESS

Append-only log. Newest entry at the top. One entry per milestone and per
session that changed code. `PLAN.md` says what we intend; this says what
happened.

---

## 2026-08-16 — Message Box icons: the REAL Sony ones, from firmware

Stopped hand-drawing the icons — they looked bad, and the genuine ones were
sitting in the firmware the whole time. They live in
`explore_category_friend.rco` (not `friendim_plugin`, which is the composer's
internals), already dumped as GIM under
`/satassd/rpcs3-xmb/rco-work/dump/vsh__resource__explore_category_friend/`.
Converted with the project's own `tools/ps3-assets/gim2png.py` (all DXT5, decoded
clean):

- `item_tex_Messages` → the Message Box card
- `item_tex_InBox` → Received (the tray with the down-notch)
- `item_tex_OutBox` → Sent (the tray with the up-notch)
- `item_tex_NewMessage` → Create Message (card + plus)
- `tex_Message_Read` / `_Unread` / `_Sent` → the per-row message-state icons
- `tex_Message_Parts_Pin` / `_Clip` → protected / attachment, for later

These are the real thing and read *far* better than the drawn approximations.
`scripts/fetch-ps3-assets.sh` now extracts and maps them too, so a fresh
firmware pull reproduces them; the PNGs stay gitignored under `assets/ps3/` like
all Sony material. The hand-drawn versions are retired.

---

## 2026-08-16 — Message Box: crash fix, real screen, per-message rows, subjects

A batch off Brett's feedback with fresh hardware references.

**The crash (and the "auto-delete").** Opening a message on the live account
crashed and left the list corrupted. Cause: the Message Box is a submenu *inside*
`friends_menu`, and `friends_menu::tick()` rebuilds its entries on every presence
change (several times a minute live). `rebuild_entries()` did `entries.clear()`,
destroying the `message_box_menu` object the user was currently inside —
use-after-free through `current_submenu`. Fixed by **preserving the Message Box
row across rebuilds** (move it aside, move it back) so the object stays valid the
whole time it is open. Verified: 14 friend rebuilds while navigating deep into a
message, no crash.

**The message screen now is the system dialog's chrome**, per a clear hardware
capture Brett supplied — the same frame as "Restore Default Settings": the title
"Message" above the top rule, the two full-width rules with darkened bands, a
centred bordered panel holding From / Subject over hairlines with the body in its
own inset box, a grey rounded Reply button, and ✕/○ prompts below. The frosted
panel is gone. `message_view` rebuilt to match.

**Per-message rows.** Each Received row now wears the console's card indicator (a
silver card with a down-arrow, `icon_message_read.png`) in the icon slot, and its
second line is the **date sent** ("M/D/YYYY h:mm AM", `date_caption`).

**Subjects are blank by default.** A DM has no subject, so one is shown only when
the sender opts in with a `subject -` / `subject:` prefix (`split_subject` in the
sidecar): the first sentence after the prefix becomes the subject, the rest the
body. Verified on the parser; the usual case is an empty subject and the whole
message as body.

**Icons redrawn** with solid fills (the gradient-masked attempts rendered as bare
outlines): the Message Box card is light grey with a dark stamp top-right (was a
wrong dark card), and the per-message card is silver with a white down-arrow —
both matching Brett's reference frames. The Received/Sent/Create submenu icons
are still the earlier flat trays; matching the isometric hardware ones is the
next icon pass.

---

## 2026-08-16 — Message Box: the Discord backend, read path end to end

The Message Box reads from Discord now, not the stub. Same seam-and-sidecar shape
as the Friends column (§2.3a), over the **same Unix socket** — one Discord process
feeds both.

**Sidecar.** A `Message` record and a `messages` snapshot ride alongside
`friends`. DMs are projected onto the console's boxes (§1.5's modelling mismatch):
`author == me` → **Sent**, anyone else → **Received**; the correspondent is the
DM channel's other party whichever way it went. Two ways in, and only two, both
following the §2.4 anti-bot rules already proven for presence: `on_message`
delivers new DMs live over the gateway (no poll), and a **bounded, paced** history
read on ready (≤12 recent DM channels, ≤10 messages each, one channel at a time
with a 1.2 s gap — the avatar-fetcher shape) populates the boxes so they are not
empty on first open. Guild messages are dropped; the box is DMs only (§2.4-7).
`on_message_delete`/`on_message_edit` keep it in sync.

**Shell.** `messages::socket_provider` mirrors `friends::socket_provider` — a
background thread on the socket, mutex-guarded `list()`/`revision()`, capped
reconnect backoff, empty-and-signed-out when the sidecar is gone. It reads the
`messages` snapshot and ignores `friends`; the Friends provider does the reverse.
`main.cpp` points both at the one socket when the sidecar is configured.

Verified end to end on the fake sidecar: three DMs projected into Received/Sent
(one unread) crossed the socket, the shell logged "Messages: snapshot, 3
message(s)", and opening one rendered the frosted From/Subject/body panel with the
real correspondent and text. The protocol also carries `send_message`,
`mark_read`, `delete_message` shell→sidecar commands — wired on the C++ side,
still stubs in the sidecar, so **reading works, writing is next**.

---

## 2026-08-16 — Message Box: made to look like the real thing, from hardware footage

The placeholder Message Box (generic dark dialog, envelope icon, wrong submenu
order) looked nothing like the console. Fixed it against **real hardware
footage** — a YouTube capture of a PS3 message box ("Copying, Pasting, and
Protecting Messages on the PS3", grabbed with yt-dlp, frames under
`docs/data/friends-manual/`). The console's own message screens settle three
things the text manual could not:

**The submenu icons and order.** Opening Message Box shows **Received, Sent,
Create Message** in that order (Create Message last, not first) — an **inbox tray
with a down arrow**, an **outbox tray with an up arrow**, and a **dark card with a
plus**. Redrew all three to match (`icon_message_{received,sent,create}.png`) in
the shell's silver style, and reordered the submenu.

**The message-read screen is a light frosted panel, not a dark dialog.** The
capture shows a translucent light rounded panel floating over the XMB wave, with
**From** and **Subject** as labelled rows over hairline rules, the body filling
the middle (a down-chevron when it overflows), and a rounded **Reply** button near
the bottom — ✕ Enter / ○ Back prompts beneath the panel. `message_view` was
rebuilt to that: the dark-dialog chrome is gone. The box's other actions (Protect
/ Clear Protection, Delete, Close) ride as rounded buttons beside Reply rather
than in a △ menu, so the whole message is on one screen. Proportions are eyeballed
off the capture, not measured, so they are a faithful reconstruction.

Verified headless end to end: the submenu shows the three tray/card icons in
order, and opening a message shows the frosted From/Subject/body panel with the
button row. Both match the footage.

Sources: PS3 message box hardware capture (YouTube `oUi41kKh8ik`); [Creating or sending messages](https://manuals.playstation.net/document/en/ps3/current/friends/sendmsg.html).

---

## 2026-08-16 — Message Box belongs INSIDE the Friends column (corrected)

I had the Message Box as its own crossbar column. **Wrong** — Brett caught it,
and the research says so plainly: §1.4c lists Message Box as one of the Friends
category's *fixed rows*, not a category of its own. Pulled the Sony source to be
certain: `manuals.playstation.net/.../friends/friends.html`, captured headless
(saved under `docs/data/friends-manual/`). Its own screenshot of a running
Friends column reads, top to bottom: Add a Friend, Players Met, [Friends anchor],
Start New Chat, Chat Room (Text Only), **Message Box**, your Online ID, then the
Friends. So the Message Box is a fixed row above your own entry and the Friends —
which is exactly where Brett said to put it ("messages is above friends including
myself").

**So it moved out of the crossbar and into the Friends column** as a fixed first
row: `friends_menu` now prepends a `message_box_menu` (a submenu, so it opens into
Create Message / Received / Sent) above the "Me" row and the Friends. The standalone
`messages` column and its layout.json entry are gone; `friends_menu` took a
`shell*` so the message-view overlay can be raised from inside.

**And the icon was wrong.** I had drawn an envelope; the manual's icon table shows
the real Message Box glyph is a **dark card with a small white stamp in the
corner** (a postcard/letter, not an envelope). Redrew it to match
(`icon_category_messages.png`) — dark rounded rectangle, white square top-left,
the same soft bevel as the stock category icons.

Verified headless: entering the Friends column and going to the top shows Message
Box (card icon) → Brett (the Me row, diamond) → the Friends, and opening Message
Box descends into Create Message / Received / Sent with the Friends ghosted behind
it. Matches Sony's screenshot.

Sources: [PS3 Friends category manual](https://manuals.playstation.net/document/en/ps3/current/friends/friends.html).

---

## 2026-08-16 — Message Box: the column icon, and the layout it was missing from
### (superseded by the entry above — the column approach was wrong)

Two reasons the Message Box was invisible on a real launch, both fixed.

**It had no icon.** `resolve_icon` maps a column to
`icons/icon_category_<id>.png`, and there was no `icon_category_messages.png`, so
the column drew a blank where every other column has a glyph. Generated one — a
glossy silver envelope with the same soft bevel and drop shadow as the stock
category icons (`assets/ps3/icons/icon_category_messages.png`, our own art).

**It was not in `layout.json`.** The column order the shell actually loads comes
from `layout.json`, not the `default_layout()` fallback in `layout.cpp` — the
fallback only runs when no JSON is found, which is never on an installed tree. The
`messages` column was added to `layout.cpp` earlier but not to `layout.json`, so
it simply was not in the crossbar. Added after `friends`; the build copy is
regenerated from it. (Worth remembering: **column changes go in `layout.json`**,
the `.cpp` default is a safety net.)

Verified: the column now shows the envelope icon and the Create Message /
Received / Sent rows, both headless and live on DP-2.

---

## 2026-08-16 — Message Box: the message-view screen

Reading a message now has a real screen (`message_view`, an overlay component),
not the generic confirm dialog.

**Chrome from the one screen that is measured.** There is no sourced screenshot
of the console's message view (§1.5a), so the frame is borrowed from the system
message dialog, which *is* measured (§7.3c): the two near-white rules at 0.1851 H
and 0.8177 H, the darkened bands, the left title above the top rule, the action
row above the bottom rule, the Enter/Back prompts below. The content is laid out
as a message rather than a prompt — a deliberate design over that frame (Brett,
2026-08-16): the correspondent is the title, a dimmer "Received/Sent · <when> ·
◆ Protected" line sits at the top of the band, and the **body flows from there,
left-aligned and word-wrapped** to the content width (a greedy wrap that measures
with the real font, honours hard newlines, and clips to the band — scrolling a
very long body is a later job).

**The actions are the box's own** (§1.5a), spread evenly across the row and
selected left/right with the dialog's soft halo: **Reply** on a received message,
**Protect / Clear Protection**, and **Delete** — which is *absent while the
message is protected*, so the guard is a missing action rather than one that
refuses. Protect and Delete go straight to the `messages` provider and the list
rebuilds off its revision; Reply is a callback the compose flow will own (a "not
wired up yet" notice until then).

Verified headless: opening a Sent message shows AcidBurn / "Sent · 30 Minutes
Ago" / the body, with Protect · Delete · Close (no Reply, since it is Sent) and
the ✕ Enter / ○ Back prompts. Built, and live on DP-2.

Next: a real message row (read/unread badge, paperclip, pin) in the list, then
the compose flow (recipient from Friends → OSK → Send), then the Discord
provider behind the seam.

---

## 2026-08-16 — Message Box: the front-end skeleton

First cut of the console's Message Box (docs/FRIENDS.md §1.5/§1.5a), front end
first, on a stub the same way the Friends column started.

**The seam** (`openxmb.messages`, `src/messages.{cppm,cpp}`) mirrors the Friends
seam exactly: a neutral `message_info` (id, which box, correspondent id+name,
subject/preview, body, timestamp, read, protected, has_attachment), a `provider`
interface with the console's actions (`send`, `mark_read`, `remove`,
`set_protected`), a `stub_provider` with a fixed six-message cast that mutates in
place, `sort_for_display` (newest first) and a `when_caption` ladder matched to
the Friends column's. The **Received/Sent split lives on the message** (`box`
enum), because the split is the console's shape, not Discord's — the eventual
Discord provider projects DM threads into the two boxes by author (§1.5's one
modelling mismatch), and nothing above the seam sees a thread. The stub covers
every state a screen has to draw: both boxes, read and unread, a protected
message (Delete must refuse it — and does), an attachment, a spread of ages, one
long body to wrap.

**The column** (`message_box_menu`, column type `messages`) is a `simple_menu`
of three fixed rows — Create Message, Received, Sent — where Received and Sent are
submenus of message rows built from the provider, newest first, rebuilt on the
provider's revision like the Friends column. A message row is the same two-line
shape as a Friend row (correspondent + preview, timestamp under it), with a
provisional `●` for an unread received message; activating it marks it read and
opens the body in a `message_overlay`. Create Message opens a "not wired up yet"
overlay — the compose flow is the next piece.

Verified headless on a one-column `messages` layout: the column shows Create
Message / Received / Sent, opening Sent lists the two sent messages with their
previews and "30 Minutes Ago" captions, opening Received lists the received ones.
Built and navigable; no Discord involved.

**Next, still front end:** a real message row (the firmware's
`tex_Message_Read`/`_Unread` badge, the paperclip for attachments, the pin for
protected) in place of the `●`; the △ options menu (Reply / Delete / Protect);
the compose flow (recipient from Friends → on-screen keyboard → Send, §1.5a's
order; the OSK layout is in PS3-XMB-REFERENCE §7.5); and a panelled message-view
screen rather than the generic overlay. Then the Discord provider behind it.

---

## 2026-08-16 — Vertical scroll: continuous, high-refresh smooth

The crossbar's horizontal slide already chased its target with a per-frame
exponential (`advance_crossbar`/`real_selection`), so a held Left/Right *wound
up* smoothly. The vertical scrolls — the selected row of a column and of an open
submenu — did not: they replayed a fixed-duration `ease_out_quad` from the
*previous row index*, restarting from rest on every auto-repeat. Held Up/Down
therefore snapped to each index and re-eased, which is rough and gets rougher the
higher the refresh rate (each 133 ms ease is a smaller slice of a 144 Hz second).

Now both vertical scrolls chase a continuous `real_menu_item` / `real_submenu_item`
the same way the crossbar does, advanced in `advance_crossbar` off the same frame
`dt` and `scroll_time_constant`. A held key winds up into smooth continuous
motion, and being `dt`-based it is identical at 60 Hz and 144 Hz. Sentinels
(`-1`) snap the first placement so switching column or opening a submenu shows the
right row at once instead of sliding in from row zero. The old
`last_selected_*`/`transition_*_item_duration` machinery is left in place but no
longer drives the render.

Measured on a 144 Hz capture of a held scroll: frame-to-frame change holds steady
(~10 k MAE) through the scroll instead of the spike-and-settle a per-keypress
snap produces. Present mode is already Mailbox and the cap is 165 fps, so the
motion runs at the panel's refresh.

---

## 2026-08-16 — The scroll flicker was an engine scissor bug, not a load bug

The Friends avatars "rendered away" while scrolling down — Brett was emphatic and
right, and it took a screen recording of the live window to see it, because the
headless harness never reproduced it. Analysing the frames: as a row scrolled off
the **top** of the screen its avatar was replaced by a **solid box in the row's
frame colour** (a black box on the dark-framed "Me" row, pink/blue on friends) —
the picture painted over, not merely absent.

**Root cause, in AuroreEngine.** `gui_renderer::set_clip` cast the clip's `y` to
an `int32_t` offset and its width/height to a `uint32_t` extent with no clamping.
A row at the top edge has a *negative* clip `y`; a negative offset (and a negative
dimension wrapped to a huge `uint32_t` extent) is an invalid Vulkan scissor, and
the driver's response is to ignore the scissor entirely. `draw_avatar_frame`
draws its rounded outline as the same shape clipped to each of four edge bands —
so with the scissor ignored, each band drew the *whole filled* rounded rect, and
four filled rects over the avatar is the solid box. Scrolling up looked fine only
because the rows that misbehaved were the ones leaving past the top.

Fixed in `set_clip` by clamping both corners into `[0, frame_size]` and taking a
non-negative extent, so a clip near an edge simply shrinks to its visible part.
This is an engine bug that affected *every* edge-clipped draw (the comment-balloon
marquee included), not just avatars. Verified by re-recording the same worst-case
fast scroll: every avatar now renders through the whole scroll, top edge included.

Two things found along the way and worth keeping: the avatars load in ~1 ms each
(~160 ms for all 90), so the earlier async-load theory was a red herring — the
`wait_for_pending_loads` guard from the previous entry is cheap insurance now, not
the fix. And the shell must be launched with `SDL_VIDEODRIVER=wayland --display N`
(see `scripts/run-on.sh`): under the default XWayland path a fullscreen window
takes the *primary's* resolution and a 1080p second monitor shows a cropped 1440p
frame; native Wayland makes `--display` pick the real output at its own mode.

---

## 2026-08-15 — Friends: your own row, name cleaning, colours, no-flicker, a marquee

A batch of Brett's requests against the now-live Discord column.

**Your own entry, pinned to the top.** The console puts a "Me" row above the
Friends, marked with `tex_indi_Me` — "a plate, not a badge" (docs/FRIENDS.md
§1.4c, confirmed against the firmware table §1.3). The sidecar now builds that
record from `client.user` and flags it `is_me`; it rides the same list as the
Friends but `sort_for_display` forces it to the very top **before** the
reachable/offline split, so it stays first even when you appear offline (Brett
asked for exactly that). It wears a white rounded **diamond** in the badge slot
(our own art, `assets/ps3/icons/friend/indi_me.png`, since the firmware strip is
not extracted) and a **dark near-black frame** around your picture, so it reads
as yours and not a Friend's. No "Last Sign-In" caption — that ladder is about
Friends and is nonsense under yourself.

**Names are cleaned.** Discord names are full Unicode and people decorate them —
`💜Aurora💜`, or `𝓇𝒾𝓋𝑒𝓇` which is "river" in Mathematical Script. The PS3 font
has none of those glyphs (so they rendered as tofu) and the styled alphabets
also *sorted* by their exotic code point, which is why Aurora sat at the bottom
of the list instead of under C. The sidecar now NFKD-normalises each name back to
plain Latin and drops what the font cannot draw, falling back to the always-ASCII
Discord username if nothing survives. Aurora → `Aurora` and sorts under C;
river displays and sorts correctly.

**Colours.** The palette grew from four to nine (added purple, silver, teal,
gold, red — PlayStation-ish). Aurora is pinned purple by id. Beyond that, the
Friends on the list *today* are pinned by a stereotypical read of their first
name — boys blue, girls pink — while ambiguous handles and **every future
Friend** stay on the id hash, because a name-gender guess in the hot path would
mis-colour half of them. The pins are by Discord id so a rename cannot move them.

**The flicker is gone.** The column rebuilds on every presence change — every few
seconds with a live account — and the old code gave each rebuilt row a fresh
empty texture and reloaded the avatar from disk async, so every picture blinked
out and back. Avatars are now cached by path (`friend_row` holds the icon as a
shared_ptr via `simple_menu_entry_shared`), loaded once and reused across
rebuilds, pruned when no row references them. The selection is also preserved by
Friend id across the re-sort, so the cursor follows the person rather than the
row index — no jump when someone changes state under you.

**The idle text-fade is off for Friends.** The crossbar drops every unselected
row's label after a few idle seconds; a Friends list you can only read by
touching it is useless, so a Friend row holds its name and second line
regardless (`row_idle` = 1 for Friends). A deliberate divergence from the other
columns.

**Long custom statuses scroll.** A custom Discord status can be far longer than
the comment balloon. When it overflows it now marquees — dwell at the start, ease
left until the end is flush, dwell, ease back — a slow smoothstep ping-pong on a
free-running clock, clipped to the balloon. A status that fits is still drawn
still.

Verified against the live account (91 records = you + 90 Friends): the Me row
sits at the top with its diamond and dark card, names render clean, the balloon
marquees a 90-character test status, and scrolling no longer blinks the avatars.

---

## 2026-08-15 — Friends sort: alphabetical, offline pinned to the bottom

Brett's call, and a deliberate divergence from the console's §1.2 rule. The
console sub-groups the online Friends by presence state (online / Not Available /
In Game as separate bands) and orders the offline ones most-recently-seen first.
He wanted a plainer list: **everyone alphabetical by name, with every offline
Friend at the bottom** and nothing else setting rows apart.

So `sort_for_display` now has one binary key — offline or not — and sorts by
name (case-folded, via `name_less`) on both sides of it. Online, Not Available
and In Game now interleave by name at the top; `last_seen` no longer orders
anything, though it still feeds the "Last Sign-In" caption, so the caption's
order and the row order are independent now.

The sort has always been a presentation rule on this side rather than in the
provider (FRIENDS.md §2.3-3), so this is ours to change without touching any
backend. No group separator was ever drawn, so nothing visual depended on the
old three-way grouping.

Verified against the live account: of 90 Friends, the 18 reachable ones sort
alphabetically at the top (online, Not Available and In Game mixed together), the
72 offline ones alphabetically below, and no offline Friend appears above any
reachable one.

---

## 2026-08-15 — The Friends column is backed by Discord

The seam had a stub behind it; it has a real backend now. **Friends list,
presence, activity and custom status**, which is the scope Brett asked for —
no message box, no friend requests, no notifications, none of the rest of
FRIENDS.md Part 1.

**The account lives in its own process**, exactly as §2.3a specifies:
`tools/discord-friends/openxmb-discord-friends.py`, Python 3.12 (3.13 dropped
`audioop`, which the library still imports; the system Python here is 3.14),
`discord.py-self` 2.1.0, talking to the shell over a Unix socket with
newline-delimited JSON. The C++ side is `friends::socket_provider` — one
background thread, a mutex, a revision counter, and a capped reconnect backoff.
**It knows nothing about Discord**: the sidecar maps Discord's status set onto
the console's before anything is sent, so `online/idle/dnd/offline` never
crosses the socket and the shell could not act on it if it did.

Everything else fell out of the design that was already written: `idle` and
`dnd` both become *Not Available* (§1.2, §1.4), playing something becomes *In
Game* with the title where `msg_game_title` goes, a `CustomActivity` becomes the
**comment** and therefore the balloon on the focused row, and offline outranks a
stale activity so a friend whose client dropped mid-game is Offline rather than
in a game they left. Avatars are CDN fetches, one at a time with a gap, cached
by hash under `~/.cache/openxmb/avatars`, and skipped entirely when the hash is
one we already have.

**On not looking like a bot** (Brett asked for this explicitly; it is §2.4's
list, now implemented rather than intended). There is **no timer in the process
that re-fetches anything** — READY carries the relationships and their
presences, the gateway pushes the rest, and the only repeating thing in the
program is the library's own heartbeat. The client is **read-only**: no sends,
no marking read, no friend actions, no presence of our own, so §2.4-3's "no
write without user intent" holds because there are no writes at all. One
long-lived session with the library's own resume and no reconnect loop wrapped
around it. Auth failure, 429 and captcha all **stop** and report rather than
retry. Guild-member presence updates are dropped rather than mapped, so request
surface stays equal to visible surface. The token is read from a `0600` file
outside the repo, never logged, and `*discord-token*` went into `.gitignore`
before the first line of client code, per §2.4-10.

**Provable without an account.** `--fake` serves the same eleven-Friend cast
over the *real* socket and the *real* protocol with no library and no network,
which is what everything below was tested with:

- `tools/discord-friends/selftest.py` — the status mapping and the
  activity/comment split against the real library's own `Game`, `CustomActivity`
  and `Activity` objects, then a protocol round-trip against a live sidecar.
  All green.
- The shell, headless, `provider: sidecar`: connects, receives 11 Friends,
  rebuilds the column, sorts and captions them.
- The **write direction**, with `--wait`: the PlayStation™Network column's row
  sends `sign_in` over the socket, the sidecar signs in, pushes its snapshot,
  and the column fills — the row then reads *Sign Out*.

Two real bugs came out of testing rather than review. **The sidecar ignored
SIGTERM while a shell was connected** — `wait_closed()` waits for every
connection handler, and a handler parked in `readline()` on a live client never
finishes; it hangs up on its clients first now. And **`save_config()` did not
serialise the `friends` section**, so the shell's own shutdown quietly erased
the setting and the next run silently fell back to the stub. That one cost
twenty minutes of "why is it still using the stub", and it is written up in
TESTING.md so it costs nobody else any.

Not done, and deliberately: nothing has run against a real account yet. That
needs Brett's token in `~/.config/openxmb/discord-token`, and it is the one part
that cannot be tested for him. `docs/DISCORD-CLIENT.md` is the operating manual
— setup, the wire protocol, the mapping table, and what each failure state
means.

---

## 2026-08-15 — The outline's corners were holes; the frame is square now

Thinning the line exposed a bug that the old heavy line had only hidden, and
Brett caught it on screen: **the outline had a hole at every corner.**

It is the frame's construction. Nothing here subtracts one shape from another,
so the outline is one filled rounded shape drawn four times, each clipped to a
band of itself — which makes the line's *outer* edge rounded by
`avatar_frame_radius` and its *inner* edge the clip, a sharp rectangle. Along the
diagonal the outer edge starts `r*(sqrt2-1)` from the corner while the inner edge
ends `b*sqrt2` from it, so the line's corner width is `b*sqrt2 - r*(sqrt2-1)`,
which equals the edge width at r = b and thins away above it. At r = 0.10 on a
line 0.0375 thick that is a third of the width — and once the picture stopped
sitting under the frame, background showed through the pinch and it read as four
holes rather than as a thin corner.

**The frame is square-cornered now**, which is what Brett asked for and also the
only radius that lets a square picture meet the line the whole way round with no
gap at the mid-edges either — the hairline noted in the entry below is gone with
it. The rounded case is kept in `friend_picture_size`, now bounded by the
straight edges as well as the corner arc, and the constant carries the rule that
caused this: **r must not exceed the line's thickness or the corners pinch.**

Verified headless the same way, with the same two stub avatars swapped for
full-bleed test squares and restored afterwards:
`output/friend-row/outline-thin-fit-fullbleed.png` (picture meeting the line all
round, corners closed) and `outline-square-corners.png` (the console's own
account icons at 4x).

---

## 2026-08-15 — The avatar outline: thinner, and the picture inside it

Two fixes to the unfocused Friend row, both Brett's call on how it reads on
screen rather than new evidence about the console.

**The outline is thinner.** It was drawn at 0.055 of the avatar block on the
theory that a heavier line reads better at a distance; the console's own ring
measures 0.0375 (3 px around an 80 px avatar on `hw-focused-card-orange.png`),
which was already recorded and already the number the comment argued *against*.
On screen the heavier line read as a band rather than a frame, so the thickness
is now the measured one — 32% thinner, and still one absolute width on every row
for the same reason as before.

**And the picture now fits inside the outline instead of underneath it.** The
frame is a rounded square and a photograph is a square one, so at the frame's own
size the two disagreed in both directions at once: the picture's four corners
escaped past the frame's curves while the frame lay across the middle of each
edge, hiding a strip of picture that got wider the heavier the line was. The
picture is therefore shrunk to the largest square the frame *contains* — its
corner on the frame's inner curve, which is `friend_picture_size` in
main_menu.cpp and a function of the block rather than a constant, because the
thickness is absolute while the radius is proportional. An unfocused picture
comes out at 0.89 of its block, a selected one at 0.92 of its (much larger) one.

Verified headless at 2560×1440 through a real sign-in, two-column layout
override as before. `output/friend-row/outline-thin-fit.jpg` is the column with
the console's own account icons; those carry their own transparent margins and
cannot show whether a full-bleed picture fits, so the run was repeated with two
of the stub's avatars replaced by full-bleed test squares —
`outline-thin-fit-fullbleed.png`, where the outline is unbroken all the way
around and no corner of either picture crosses it. The swapped assets were
restored afterwards.

One thing this pass did *not* do: round the picture's own corners. The engine's
image path has no border radius, so the alternative to shrinking the picture is
an engine change — the right seam if the hairline of background now visible
between picture and frame at the mid-edges (~1 px at 1440p) ever bothers anyone.

---

## 2026-08-15 — The card is the focus highlight, and the comment balloon

The card came back, and this time it is right, because it is **not a per-row
plate**. It is the *focus highlight*: the console draws one glossy, themed,
rounded card behind the **selected** Friend and behind nothing else. Every other
row keeps exactly what the previous pass gave it — avatar, badge, name, second
line, wave showing through. The A/B pair of real-hardware photographs
(`hw-SAME-friend-UNfocused.png` / `-focused.png`, the same Friend with focus the
only difference) settles it: **focus adds, it does not re-lay-out.** Same
elements in the same places, plus a card behind them, plus the comment balloon.
So the code is one row layout and one focus decoration, which is precisely what
the first attempt got wrong by treating the card as part of every row.

**Everything about the card is a ratio, not a length.** A photograph of a screen
cannot give an absolute size, but it gives the relationship between things in the
same frame, and that survives the photograph's scale and tilt. Three cards on
three consoles in three theme colours:

| | measured | from |
| --- | --- | --- |
| card width : height | 4.59, 4.62, 4.53 → **4.6** | orange, comment-game, closeup |
| avatar height : card height | 0.95, 0.92 → **0.93** | orange, closeup |
| avatar inset from the card's left | 0.034, 0.040 → **0.035** card heights | same two |
| corner radius | 14 and 18 px on a 175 px card → **0.09** | orange, both right corners |

The card is **centred on the row's own centre line**, which is not an assumption:
the Online ID's cap centre lands at 0.498 of the card's height, and the row
already puts the cap centre on the row's y. So the card needed no new vertical
landmark at all.

**The gloss is a ramp over the top half, not a gradient over the whole card.**
Solving each row of a clean column for "the theme colour mixed with this much
white" gives 0.47 at the top edge, 0.34 a quarter down, 0.19 at halfway and 0.0
from about 0.55 down, flat below that; the red and blue channels agree to 0.01
wherever neither is clipped. Our own render measures 180 → 116 in green over the
same span where the console's measures 179 → 111.5. That is the check that the
model is the console's and not a plausible-looking gradient.

**One thing here is a choice and is commented as one:** the rim's *colour*. Its
thickness is measured (about 4 px on a 285 px card) but the closeup's blue
channel is clipped at 255, so the photograph cannot say how much lighter the rim
is than the fill. A third of the way to white reads as an edge without becoming a
second colour. **Nothing else on the card is invented.**

**The trophy level is deliberately absent** (Brett, 2026-08-15). The slot at the
far right is in the card and nothing is drawn in it: no provider here can say
what a Friend's level is, and a number put there would read as a real one.

**The comment balloon is `tex_speech_balloon`, 450×87, and this is its first
use.** It was in the decoded set with no known job until the photographs turned
up a Friend's comment sitting in it. The art is a stretchable strip — a tail near
the left, then 400 identical columns — so it is drawn stretched rather than
nine-sliced. Measured against the card's height on `comment-game`: body
0.257 high and 2.57 wide, its bottom edge 0.196 above the row's centre, text
inset 0.083. **Its left edge lands on the status badge's left edge** — 508 px
against 506 — so it is placed from the badge, not from the name.

**The balloon's width does not follow the text**, and that is measured too: 591 px
of plate for 181 px of comment, 19 px of padding on the left and 391 px of empty
white on the right. One comment on one console cannot rule out a *minimum* width
that a longer one would exceed, so the row **clips** its comment to the plate
rather than stretching to fit — an unsourced clip is recoverable, an unsourced
stretch is not.

**`comment` is now a field on `friend_info`, separate from `status_detail`.** They
are different things and behave differently: the activity line shows in both
focus states and is written by what the Friend is *doing*; the comment is written
by the Friend and appears on focus alone. Three of the eleven stub Friends carry
one and eight do not, on purpose — a fixture where everybody had a comment could
not tell "no balloon because no comment" from "no balloon because it is broken".
AcidBurn sorts first and Vagabond last, which is where a held direction key comes
to rest, so the harness can reach one of each without landing on a chosen row.

**A colour-space fix the card forced into the open.** The theme palette in
`utils::xmb_month_colour` is written as *screen* values — 0.20/0.45/0.95
annotated "blue" — and the renderer takes linear colour. Handed straight through,
the console's saturated blue card renders as pale sky, which is exactly what the
first render of the card did. The card converts; **the background clear still does
not**, and that inconsistency is the background's to settle, not this chunk's.

Verified headless at 2560×1440 through a real sign-in, two-column layout
override. `output/friend-row/focus-card-comment.jpg`: AcidBurn focused with the
card, the balloon and *"back on the grid"*, and six unfocused rows below with no
card at all — both states in one shot. `focus-card-no-comment.jpg`: Vagabond
focused, card drawn, **no balloon**, because he has no comment. The rendered card
measures 1257×274 px, aspect 4.588 against the 4.6 asked for.

**What could not be sourced, and was left alone rather than guessed:**

- **The balloon's whiteness.** It photographs as white; `tex_speech_balloon`
  decodes as a light grey (189,188,189) at 0.77 alpha, so either the firmware
  tints it up or a photograph of a bright plate blew out. The row draws the art
  untinted rather than pick a brightening factor, so ours reads greyer than the
  console's.
- **The focused Friend avatar's size.** Scaled by either landmark that can be
  checked against our own constants — the unfocused row pitch in one photograph,
  the Online ID's cap height in another — the console's comes out at ~0.15 H,
  where this fork draws `row_icon_size_selected` = 0.1764 H. The card is sized
  from *our* avatar, so it is correctly proportioned to the row but sits ~18%
  larger on screen than the console's. That belongs to the row geometry, not to
  the card, and the row geometry was not to be touched.
- **What a card does mid-scroll.** Two rows can both have t > 0 while the column
  is moving, so two cards cross-fade. That is the same interpolation the icons
  already use, but whether the console slides one card instead is unobserved —
  no photograph shows a column in motion. `focus-card-mid-scroll.jpg` is what
  ours looks like.
- **The avatar's thin light border**, which the photographs show in *both* focus
  states. It is unchanged by focus, so it was out of this chunk's scope; the open
  question of which asset draws it stands from the previous pass.

`tex_speech_balloon` is now carried by `scripts/fetch-ps3-assets.sh` alongside the
badges. While adding it: the friend block looked for its dump under
`$WORK_DIR/dump/explore_category_friend` where the avatar block above it uses
`vsh__resource__explore_category_friend`, which is the name RCOMage actually
writes. It now tries the prefixed name first and falls back, so the badges the
block already claims to carry can actually be carried. Untested — it needs a
firmware download this session did not do. And the balloon is DXT5, so it comes
out **rolled 4 px right** by the known `gim2png.py` bug: the sliver at the far
left of the balloon in the frames is that, not a drawing error, and it is left
alone for the same reason the badges' slivers were.

---

## 2026-08-15 — The Friend row: a badge instead of a word, and no card at all

Two passes, and the first one was built from a wrong model. Recording both,
because the second only makes sense against the first.

**Pass one built the card the brief described** — `item_tex_FriendCardLROUND`
scaled so its 38×39 window held the avatar, `item_tex_FriendCardR` capping a
stretched middle that ran behind the name, the whole plate tinted translucent
white. It composed correctly and it looked nothing like the console: blocky grey
slabs of differing widths behind each name, because the plate ended where the
Online ID did, and a fat grey ring round each avatar, because a 54×57 piece with
a 38×39 window has a border a quarter of the window's own width and scaling the
piece to the row scales the border with it. A Sony screenshot of the real
Friends list settled it. **The row is not a card.**

**What it is:**

```
[avatar]  [badge] Online ID
                  Last Sign-In: 5 Minutes Ago
```

The avatar fills the row's icon quad exactly like every other row's art, plain,
with the background wave showing through behind the name as it does behind every
other row in the shell. **No plate, and no frame either.** The frame is the one
thing the screenshot does show that is now absent, and it is absent on purpose:
`_LROUND`'s border is 9–12 px around a 38×39 window, so at any scale that puts
the avatar in the window it draws the fat ring pass one had, not the thin
outline the screenshot shows. Making it thin would mean inventing the thickness.
An avatar with rounded corners and no frame is much closer to the console than a
ring is, so that is what it draws, and **which asset produces that outline is an
open question** — all three card pieces are still extracted, ready for whoever
answers it.

**The status is never written as a word.** "Online", "Not Available" and
"Offline" are gone from the row entirely; the badge is the whole of the answer,
which is its job. `tex_indi_Sign_in` (blue disc), `_AFK` (amber clock), `_Game`
(grey controller), `_Sign_out` (red cross), each immediately left of the Online
ID and vertically centred on its cap height — the row's own centre line, since
`draw_text`'s y is the cap top and the label already sits half a cap height
above centre. That placement began as Brett's design decision and the screenshot
has since **confirmed** it, which is the rare direction for a number in this
project to travel.

**The second line is the only text under the Online ID, and only two states have
one:** the game title for a Friend in a game — the firmware's own
`msg_game_title` field — and the "Last Sign-In: … Ago" caption for an offline
Friend. Online and Not Available rows are one line. The caption **moved out of
the right-hand value column** and under the name, left-aligned with it, which is
where the screenshot has it. It is asked for by status rather than just handed
`last_sign_in_caption`, because a real provider may well know when an *online*
Friend was last seen and "Last Sign-In" under someone who is signed in now would
be nonsense.

**A Friend row shows its second line on every row, not just the selected one.**
Every other column shows a subtitle for the selected row alone (§3.6, §7.3c) and
that rule is untouched; this is the console's own exception, from the same
screenshot, and it matters because the second line carries the very thing the
offline block is ordered by. Same measured gap, same measured size — only the
condition for drawing differs.

**Badges are drawn at native size, from the console's own frame.** A 28×28 disc
is 28/720 of screen height because the XMB's internal frame is 1280×720, which
is the resolution every §7.3c figure here is quoted at; the 38×24 controller
keeps its own shape at the same scale. Nothing is fitted to a row: the badge
accompanies the Online ID and the label is one measured size on every row,
selected or not, so the thing beside it does not grow either. The gap between
badge and name is 12 px at that scale and is **a choice** — nobody has measured
it. One consequence worth naming: on the selected row the avatar is drawn 2.31×
and reaches under the badge, because the column's measured geometry leaves only
0.021 H between an enlarged icon and its label and the badge is wider than that.

Verified headless at 2560×1440 through a real sign-in.
`output/friend-row/friends-online.jpg`: blue on the two online rows, amber
clocks on the two Not Available, controllers on Bluebottle and PhantomDust with
*Demon's Souls* and *WipEout HD Fury* on their second lines, red cross arriving
on Kestrel — and no slab, no ring, no status word anywhere.
`friends-offline.jpg`: the offline block with its captions under the names and
Vagabond carrying none, because he has never been observed online and an absent
value is displayed as absent. Signing in needs the PSN column and held direction
keys auto-repeat in the harness, so both runs use a two-column layout override —
kept beside the frames, and the gotcha is now written up in TESTING.md.

**One thing found, reported and deliberately not fixed:
`tools/ps3-assets/gim2png.py` decodes every DXT5 texture rolled 4 px — one
block — to the right.** Confirmed across the whole `explore_category_friend`
set: for every DXT5 file, file length = `pixels_at` + block bytes + **16**, so
the pixel data starts one block after the header field says and the current read
begins on the block before it. It is a one-line fix and it is visible on these
badges — the sliver to the left of each disc and controller is the wrapped
column. Left alone because it re-rolls every DXT5 asset in the tree, the
category icons included, and icon quality is another session's ground. Ordering,
the caption ladder and the sign-in flow were not touched in either pass.

---

## 2026-08-15 — The Friends column, and a PSN column to sign in from

`psn` and `friends` stopped being placeholders. Both are real column types now
(`layout.json`'s `$comment` lists them), and behind them is one interface —
`openxmb.friends` — with a stub implementation. **No Discord code, none, by
design:** the console's behaviour is worth proving deterministically before any
account or socket is involved, and the seam means the column never learns where
Friends come from.

**Signed out, the Friends column is genuinely blank** — no rows, not even a
"sign in" one, because sign-in is the PlayStation™Network column's job. That is
the firmware's own split: `category_friend.xml`'s `seg_fixed_items` reads
`sel://localhost/nplogin` (FRIENDS.md §1.1). The PSN column is one row this
milestone, **Sign In** or **Sign Out**, and activating it flips the provider.

**The ordering is the thing that had to be exactly right.** Online Friends
first, grouped by status and alphabetical within each group; offline last,
most-recently-seen first, each captioned from the console's own coarse ladder.
The eleven stub Friends are declared deliberately out of order so a correct
column cannot be the fixture already being sorted. Headless proves it: AcidBurn,
ZeroCooler, AlphaWolf, MidnightRun, Bluebottle, PhantomDust, then Kestrel *(25
Minutes Ago)*, Nightjar *(3 Hours Ago)*, Redshift *(6 Days Ago)*, Tsukiyo *(4
Months Ago)*, Vagabond *(no caption at all — never observed online, and an
absent value is displayed as absent)*.

**The strings are Sony's, the boundaries are not, and the entry says which is
which.** "Online", "Not Available" — never "Away" — "Offline", and
`Last Sign-In: %1 Minutes/Hours/Days/Months Ago` with `2 or More Years Ago` on
the end, all verbatim. Nothing sourced says *where* minutes become hours, so
each rung runs to the end of its own unit and the units are `std::chrono`'s: a
month is its 30.436875-day average, which is why the 150-day fixture reads *4
Months Ago* and not 5. A Friend in a game shows the **game title** where the
status would be, because that is where the firmware puts `msg_game_title` and no
string for the state itself exists.

**Each Friend wears their own picture, and they are the console's.** The PS3's
account icons are loose PNGs rather than RCO resources —
`explore/user/000.png`…`026.png`, **27 of them at 162×162**, in three families
of nine colours (smileys, silhouettes, spheres). `000` turns out to be
byte-identical to the `icon_user_avatar.png` this fork already shipped, so the
provenance of that asset is now known rather than guessed. The whole set is
extracted under `icons/user/`, and a Friend with no picture falls back to the
Friends category's own `tex_Avatar_Default` rather than to a blank row. That
one is **128×128 in `explore_category_friend`**, not the 178×178 copy
`explore_plugin_full` carries and §3.1 records — 128 is the firmware's menu-row
icon size, and a Friend's row is a menu row. Both decoded to check.

Verified headless at 2560×1440, driving the real binary through both states:
signed out (PSN offering Sign In, Friends blank), signed in (PSN offering Sign
Out, eleven Friends grouped and sorted with their captions). Frames were matched
to steps by mtime rather than eyeballed.

**Two placements are ours, not measured, and are flagged as such.** The offline
caption is drawn in the row's right-hand value column instead of the subtitle,
because the subtitle is drawn for the selected row alone and a caption there
would be invisible on exactly the rows whose order it explains. And the relative
order of the three *online* groups is the brief's own enum order: the firmware
groups by a numeric status code whose mapping onto `tex_indi_*` is still
unconfirmed (FRIENDS.md §1.3), so only "online before offline" is actually
sourced. No status indicator badge was added for the same reason — its geometry
is unmeasured, and inventing it is worse than omitting it.

---

## 2026-08-15 — The boot sequence, made to feel like one

Follow-up to the entry below, on Brett's note that it should feel smoother and
more like a console launch. The timings were right by then; what was wrong was
that every part of the boot moved independently.

**One cross-fade instead of two fades.** The splash used to go out, and *then*
the shell faded its menu in over another 400 ms — two events where the console
has one. `component::shell_visibility()` is new: an overlay can ask for the
shell to be drawn underneath it at a strength of its choosing, and the splash
returns 1 as soon as its black starts lifting (and -1 while the black is solid,
so nothing is drawn under an opaque cover). The crossbar is therefore already
at full strength behind the black, and what you see is the black letting go of
it. `do_fade_out()` is now false for the same reason — it would re-fade a
crossbar that has already arrived.

**Smootherstep, not smoothstep.** The dissolve now runs on the quintic
`6t⁵-15t⁴+10t³`, whose second derivative is zero at both ends where plain
smoothstep's acceleration jumps. It is the difference between a fade that starts
with a flinch and one that doesn't.

**The health warning clears before the picture arrives.** It used to carry the
same alpha as the black, so it was still legible over the emerging wave, which
reads as text that failed to clear. It now eases in over 500 ms and is gone 500
ms *before* the dissolve starts.

**Sound follows the picture.** The chime's fade-in went 160 ms → 300 ms, and its
fade-out now begins exactly when the black does and lasts the length of the
dissolve (1100 ms), rather than being a 400 ms cut starting 200 ms before the
end. The XMB's ambience is no longer started when the shell loads — it belongs
to the XMB, not to the boot — but by the splash, fading up over 1800 ms as the
chime goes out, so the two cross under the dissolve. Verified on a windowed run:
`Background ambience started with a 1800 ms fade` lands 2.88 s after the chime,
which is the 4000 ms splash less the 1100 ms dissolve.

Turning the setting off now fades over 600 ms instead of cutting. That exposed a
real hazard in the same function: `Mix_PlayingMusic()` returns 1 *while music is
fading out*, so an off-then-on inside that window would return early and let the
fade finish into silence. Probed directly rather than assumed — mid fade-out,
`PlayingMusic=1, FadingMusic=MIX_FADING_OUT` — and guarded by halting first.
Note the honest limit: the settings UI cannot reach that window, because three
key presses take ~1.35 s against a 600 ms fade, so the toggle test passes with
and without the guard. It is there on the probe's evidence, not a failing test.

Measured end to end on a windowed run, sampling the shell's own rectangle (a
full-output grab measures whatever else is stacked on DP-1 — one run was thrown
away for exactly that): window up at 1.3 s, black with the notice to 3.5 s,
notice cleared by 3.8 s, dissolve 4.2 → 4.8 s, crossbar settled from 5.1 s.
Headless, boot-latency and layer-shell tests all still pass.

---

## 2026-08-15 — Black from the first pixel, and nothing behind it to click

Boot used to open on the desktop: ~1 s of whatever was on screen before,
clickable, and then the XMB appearing all at once. Three separate causes, all
in the engine except the last.

**Nothing was on screen because nothing had been committed.** A surface with no
buffer is not mapped, so until the phase presented its first frame there was
simply a hole where the window should be. `window::presentInitialFrame()` now
clears a swapchain image and presents it the moment the swapchain exists, which
maps the window immediately; the compositor holds that buffer until the phase's
own first frame lands. The colour is `window_config::initialColor`, opaque black
by default, and OpenXMB sets alpha 0 for in-game mode, which is an overlay on a
live game and has no business starting black.

**And the first frame was a second late because SDL was doing the slow half
first.** `SDL_Init` was asking for joystick and haptic up front: measured on this
machine, video+events is 18 ms, joystick 366 ms and haptic 306 ms. `sdl::
initializer` now takes video and events only and `sdl::init_input_audio()` brings
up the rest *after* the window is on screen. Window mapped after launch: **980 ms
before, 88 ms after**, both measured with `scripts/boot-latency-test.sh` — new,
and it does fail on the unfixed code (892 ms against a 400 ms budget), checked
rather than assumed. It refuses to run when the focused output is the capture
rig, because a windowed launch lands on whichever output has focus and mine
landed on DP-2 once.

**The splash itself then flashed the wave.** Brett saw black, a split second of
the crossbar background, then black with the health warning. The shell's overlay
mechanism ramps a new overlay up from fully transparent over 400 ms, and the lit
wave renders behind it, so the splash spent its first fifth of a second
translucent. `startup_overlay::do_fade_in()` is now false — it is black from its
first frame — and `compute_opacity` no longer returns 0 at exactly t=0. Measured
headless with `OPENXMB_HEADLESS_SPLASH=1`: mean luminance over the first frames
is **2.3 with the fix and 61.6 with the fade-in put back**, and the dissolve out
into the crossbar is unchanged.

**And the splash is two seconds shorter**, on Brett's word: `coldboot_duration`
6 s → 4 s, of which the last 1.1 s is the dissolve, so the black itself holds for
about 2.9 s. The placeholder `jingle_duration` keeps its 2.5 s — it is barely
longer than the dissolve already. Measured on a windowed boot with the real
chime loaded (headless cannot check this: with no audio device the chime fails
to load and the jingle timing is used instead): black from 1.5 s to 3.7 s after
launch, dissolving from 3.9 s and the crossbar fully up by 4.8 s.

Input that arrives while the phase is still loading is now dropped at the top of
`window::loop()` rather than delivered in a burst the moment the shell appears —
keyboard, mouse, joystick and controller axes/buttons, but not device-added or
window events, which are state rather than input. It logs what it dropped.
Verified both ways on a windowed run: six Right presses injected during the load
were dropped (8 events logged, nothing moved), six sent after it walked the
crossbar from Users to Network.

Also run: the headless harness (353 frames, clean), and
`m4-layer-shell-test.sh --output DP-1`, which the new init order affects — the
surface still comes up on the overlay layer and exits cleanly.

---

## 2026-08-15 — The top row keeps its glass whatever the setting says

Small, self-contained follow-up to the lit-glass work below, from
`docs/BRIEF-glass-icons.md`.

**Icon Glass Refraction is no longer global.** The grandparent icons — the
crossbar's top row — are drawn with `draw_image_glass()` unconditionally; the
option now governs only what hangs beneath them, row and submenu icons. The
change is one default argument on `main_menu.cpp`'s `draw_icon()`
(`bool force_glass = false`) and `true` from `render_crossbar()`; the row path
at `:182` is untouched and still reads the config. The two button-prompt
branches in `shell.cppm` were deliberately left alone — they are glyphs, not
crossbar icons, and they keep obeying the option.

The setting's subtitle said "Apply liquid-glass effect to icons", which is now
false. It reads "Apply liquid-glass effect to the icons below the top row".

**Verified headless in both states**, via `OPENXMB_CONFIG` pointed at two config
copies rather than editing the tracked one. At rest on the Users column, the
same frame index in each run: mean absolute difference across the top-row Users
glyph is 0.36/255 and across the Photo glyph 0.52/255 — JPEG noise and a
sparkle, i.e. identical — while the `brett` avatar row icon below it differs by
10.2/255, and the crops show the moulded shading present with the option on and
a flat silhouette with it off. Navigating to Display Settings in both runs shows
the new subtitle and the value reading On and Off respectively. The transparent
icon-texture problem noted in the brief did not appear in this environment;
every icon rendered.

**Also, the Network column's two rows lost their subtitles.** "Starts the
Internet browser." and "Searches the Internet." are gone; the console gives
neither row a subtitle and the names already say what they do. Both arguments
were droppable — `action_menu_entry`'s description defaults to empty — so the
`std::function<result(action)>{}` placeholder went with them. Confirmed on a
headless render of the column: two bare labels, selected row included.

---

## 2026-08-15 — Lit glass, a descriptor bug, and the settings that never worked

Third stretch of the same live session. Two of these are defects that were
shipping, one of them mine.

**Why our icons look flat, established by measurement.** Effective alpha over
the background, per glyph: console p25/p50/p75/p95 = 0.121/0.165/0.407/0.495, a
4.1x range; ours 0.177/0.223/0.269/0.303, a 1.7x range. The *medians agree*, so
§6.2b's 0.20 category alpha is right and was never the problem — our glyphs are
too **flat**, not too dark. §6.2b measured the median, which is why it never
caught this. Straight off the PNGs the luminance runs 238.3 at p25 to 239.0 at
p75: silhouettes. Cause is already in §1 — `explore_category_*.rco` ships the
DXT5 *fallback* art, not the theme's.

**Upscaling would not have fixed it, so it was not done.** Both sets are
128x128; the look does not come from resolution and enlarging a silhouette
yields a larger silhouette. Resolution does cost a little sharpness (a 128 px
texture magnified into ~162 px at 1440p) but that is a separate, smaller
problem.

**Third-party art does not fix it either, and this was checked rather than
assumed.** The RetroArch pack (`OSGameWare/XMB-PS3-Icons-Sounds-Pack`, MIT) is
128x128 and *pure flat white* — 1.00x. `HiroTex/OSD-XMB` is GPLv3, ships three
themes with exactly our seven glyphs, and first measured at 2.5-4.4x, which
looked ideal; measuring **only the solid core** gives 1.00x, because the range
was its drop shadow and AA edge, not shading inside the glyph. Esseti's
DeviantArt vectors are login-gated and unlicensed, and being a *trace* would be
flat by construction too. Every third-party set is flat because they are all
tracings; a vector set buys sharpness only.

**So the shading is generated, and the right seam turned out to be the shader.**
`image_renderer.glass.frag` was a radial blur plus chromatic dispersion — it
softened icons and did nothing else, which is why the Icon Glass Refraction
setting read as broken. It now treats the alpha channel as a height field:
blurring alpha turns a hard silhouette into a smooth dome, and the gradient of
that dome is a surface normal, so a flat glyph can be lit as a moulded one with
a top-lit falloff, a specular on the upper edge and a Fresnel rim. Better than
the offline bake it replaced on three counts — it follows each glyph's actual
shape instead of assuming a vertical ramp, it cannot clip, and it works at any
resolution. `tools/ps3-assets/shade-icons.py` is kept as the fallback for when
the setting is off; its docstring is the record of the diagnosis.

**A real bug behind "Icon Glass Refraction is broken".** The glass path
allocated **one** descriptor set per frame and rewrote it on every call.
Descriptor writes land immediately while draws are only recorded, so every glass
icon in a frame sampled whichever texture was written last — the whole crossbar
drew as copies of one glyph. The non-glass path a few lines below already had
the correct rotating pool; the glass path now matches it.

**And a regression I introduced fixing that.** `prepare()` runs again on every
swapchain rebuild — a VSync change is enough — and I turned an assignment into a
`push_back` loop, so the second call appended fresh handles behind stale ones
whose pool had just been destroyed. Segfault on the first setting change.
`prepare()` now clears before reallocating; the compat vectors had the same
latent fault and are cleared too. **Creating a pool destroys everything
allocated from it: anything holding those handles must be emptied first.**

**VSync Off never turned VSync off.** It mapped to `eMailbox`, which is still
synchronised to the display — it swaps the queued frame instead of blocking, so
it presents at the refresh rate whatever the FPS limit says. Now `eImmediate`:
measured 163 FPS against the 60 it was pinned at. Max FPS also gained a callback
(it was copied into the window config once at startup and never updated), though
the limiter itself was working.

**Sample Count is wired but does nothing visible.** Measured 1x against 8x on
the same frame: intermediate edge pixels 10374 vs 10373, mean gradient 1.114 vs
1.117. MSAA smooths *geometry* edges, and this shell draws almost nothing but
textured quads and text whose soft edges come from texture alpha, already
antialiased in the PNG. It costs memory and bandwidth for no benefit. Left in
place, but it is an honest candidate for removal.

**Settings that are now settings.** Fullscreen is a three-way — Off, Borderless,
On — and doing it revealed that what the shell called "fullscreen" was always
*borderless* (`SDL_WINDOW_FULLSCREEN_DESKTOP`); there was no exclusive path at
all. The engine gained a tri-state `fullscreen_mode` through
`surface_config`/`window_config` and a `set_fullscreen()` on the provider
interface, so it applies live; providers that cannot restyle a live surface
(layer-shell, headless) return false and the shell says "applies on restart"
rather than pretending. `--no-fullscreen` still overrides, as the escape hatch.
Background Blur and Ingame Mode became Off|On lists and are persisted; Ingame
Mode was an in-place toggle that forgot itself on restart. Background Blur is
**ORed** with the submenu blur rather than consulted, so turning it off can
never remove the blur that opening a settings submenu applies.

**Brett's numbers, recorded as divergences.** Crossbar category icons stepped
0.20 -> 0.23 -> 0.265 -> 0.40 -> 0.46 unselected (and 0.28 -> 0.638 selected),
keeping the ratio between the pair; Icon Glass Refraction defaults on; prompt
row appears at ~3 s with a plate 20% tighter than the measured console figures.

---

## 2026-08-15 — The confirmation page, the Settings order, and two aspect-ratio bugs

Second half of the same live session. Same rule as the entry below: where a
number is the console's it says so, and where it is Brett's it says that.

**The confirmation dialog is now a page rather than a box**, measured off his
capture of the console's own Restore Default Settings screen: rules at 0.1851 H
and 0.8177 H, title left-aligned at 0.0888 W *above* the top rule, question
centred at 0.4586 H, answers at 0.4603 and 0.5431 W, prompt row centred at
0.8344 H. Cap heights are converted to ems through Rodin's 0.780 and drawn with
`text_scale()`, so the type is on the same footing as the crossbar's.

**Two prompt rows exist and they are not the same row.** The corner row is
right-aligned on a grey plate with tinted glyphs; the confirmation page's is
centred, plateless, and its cross and circle are plain white. Both are measured.
`message_overlay` draws its own rather than calling
`shell::render_controller_buttons`, and `draw_button_glyph` grew a `tinted` flag
to serve both.

**The selected answer is brighter, not outlined.** 255 against 229 peak on the
console, with a soft glyph-shaped halo and no box, pill or underline — the pill
and the pulsing underline that were there before were invented. The glow is
static; the console's is.

**Two aspect-ratio bugs, one of them mine.**

- `image_renderer` divides `scaleX` by the aspect ratio *internally*
  (`glm::scale(..., scaleX / aspectRatio, scaleY, 1)`). `draw_button_glyph`
  divided again, drawing every glyph at 1/aspect of its correct width — 56 % on
  16:9, which is why the cross and circle looked squashed. A square quad is
  `(s, s)`; only the *advance* between elements is a width fraction. Worth
  knowing before anyone writes another `draw_image` call.
- The dialog title overlapped the rule it sat above. Cap top 0.1563 H plus cap
  height 0.0298 H plus Rodin's 0.193 em descender puts the bottom of "Settings"
  at 0.1935, through a rule at 0.1851. It is now placed *upward from the rule*
  by descender plus a gap. Placing text by its cap top alone is not enough
  wherever something sits directly below it.

**Settings, reordered and re-homed** (Brett): System Update, System Settings,
Theme, Accessory, Display, Sound, Debug — System always first, Debug always
last. Restore Default Settings moved out of the top level and into System
Settings. System Update is a placeholder carrying the console's `tex_update`
and returning `unsupported`.

**The prompt row is a state machine now**, and driven by *focus* rather than by
input: arrive somewhere new → snap out fast if it was showing → hidden for four
seconds → ease in → visible for five → fade out → **stay out**. The previous
version reset on any input at all, so sitting on one row with a pad in your hand
kept it alive forever. `main_menu` calls `note_prompt_reset()` from the three
selection setters and from submenu open/close.

**The clock is glass, not a plate.** His capture shows the *fill* is barely
there — 30,39,60 against a 30,40,62 background — and what makes it read as a
panel is light: a bright rim, 83,89,105 top and left against 65,73,92 bottom, so
it is lit from behind and above, with a thin dark line outside. Drawn in five
passes (shadow, gradient body, three inward glow bands, rim, corner notches) and
sized to its contents. Default clock format is now the console's
`%d/%m %I:%M %p` — day/month, 12-hour, with the meridiem.

**Sound on the confirmation page:** `snd_system_ok` (SE12_System_OK, 301 ms),
the beep the power button makes. The *sound* is the console's; the *event* is
Brett's — §2.6 files that sound under "system operation succeeded" and says
nothing about confirmation dialogs.

**Icons.** Every leaf settings row now wears the plain wrench, including the
three built by hand rather than through `entry_base` (Toggle Background Blur,
Toggle Ingame Mode, Colour) which had been carrying Theme Settings' art and a
bare controller. Composite wrench+object icons stay on the top level, where a
row opens a submenu.

**Approximations left standing, both about corners.** The prompt plates and the
clock bar have square corners where the console's are rounded; the clock fakes
it with a one-pixel notch per corner, which works at this size and would not at
a larger one. A real radius needs a nine-slice (the console has one —
`tex_button` and friends are nine-sliceable) or a shader change in the engine.

**Also changed, and it is the user's file:** `~/.config/openxmb/config.json` had
a saved `date-time-format` that took precedence over the new default, so the
clock would not have shown AM/PM without editing it. Changed there directly, and
the console's format added to the Date/Time Format option list.

---

## 2026-08-15 — Submenu chrome, the prompt row, and an sRGB bug behind both

A live session with Brett driving the shell against the console side by side.
Everything here is his call or his reference photograph; where a number is the
console's it says so, and where it is his it says that instead.

**The find that matters beyond this session: the renderer takes *linear* colour
and the swapchain is sRGB.** Handing `draw_rect` the console's measured plate
grey (68,67,76) rendered as 133,132,140 — a pale grey where the console has
charcoal. Predicted 140 from the sRGB encode of linear 0.263, measured 133-140
in the frame, so the mechanism is not in doubt. `shell::srgb_colour()` now does
the conversion and the plate lands at 68,68,80 against the console's 68,67,76.

**This also explains the dim-alpha discrepancy recorded in the previous entry.**
A coded alpha of 0.41 measuring 0.75 on screen, and coded 0.874 being
indistinguishable from 1.0, are the same effect. The calibration that entry
called for turns out to be a plain colour-space conversion, and the option-list
contrast and parent-row dim should both be revisited through it.

**The crossbar inside a submenu was backwards in two ways.** The whole thing was
wrapped in a 0.25 grey, which dimmed the category you came through *and* left
every other category on screen. The console does the opposite: the category you
entered keeps full brightness, the others and the caption go entirely, and only
the parent column's *other* rows ghost. Corroborated twice — Brett's Theme
Settings photograph, and `31-optionlist-open.png` where the toolbox measures
+171 above its local background against the ghosted rows' +37.

**Icons, all from firmware rather than invented.** Leaf setting rows take the
plain wrench (`tex_sett`) where they used to inherit their parent group's art —
Background Type was drawing Theme Settings' wrench-and-bar. Sound Settings takes
`tex_sound`, its own wrench-and-speaker, where it borrowed the bare Music
category note and was the one Settings row with no wrench at all. Network gets
the console's two rows with `tex_browser` and `tex_kensaku`, as placeholders that
report `unsupported` rather than doing nothing silently. The clock bar takes
`tex_bar_time_icon`, whose 46x46 sheet holds *two* clocks — the fetch script
crops the larger to its alpha bounds rather than copying the sheet. All five are
in `scripts/fetch-ps3-assets.sh` so a re-fetch reproduces them, with CMake
placeholders for a build without firmware.

**The prompt row, rebuilt.** It now sits in the bottom-right corner, one plate
per prompt with a hairline between them, at most two, glyphs tinted (triangle
green measured off Brett's reference at 2,163,73 median; the other three are the
conventional PlayStation colours and are **not** measured), and the colon
separator the console has and this did not. It shows for five seconds after
input and hides. Switching rows drops the old prompt in 90 ms and eases the new
one in over 220 ms rather than crossfading.

**One real bug found in the process.** The row would never hide. A connected pad
streams `joystick_axis` events continuously from stick noise alone — tens per
second with nothing touching the controller — and every one was counting as user
activity. Only events carrying an action reset the clock now. Worth remembering
the next time anything is driven off "did input happen".

**Prompt inventory, deliberately thin** (Brett, and the phrase was "which is not
many things, as intended"): Users offers Options and only while an account is
under the cursor, Games offers Options alone, Files offers Options and Sort and
Filter. No Refresh prompt anywhere; the button still works.

**Also his calls, recorded as divergences rather than findings:** the submenu
slide is halved to 305/133 ms against the console's measured 610/267 (the
asymmetry is kept); ghosted row icons are tinted dark rather than light, because
the console ghosts against Classic's near-black where this fork has a bright
wave; unfocused row labels fade out after the same five seconds, leaving their
icons; and Sign Out is gone entirely, Linux and macOS both.

**Left undone:** the plates have square corners where the console's are slightly
rounded, and the clock bar is a plain rectangle rather than a nine-slice.

---

## 2026-08-15 — Settings behaves like the console: option lists, row values, no toggles

Implements `docs/BRIEF-settings-lists.md` against §7.3c. Four files:
`src/menu/settings_menu.cpp`, `src/app/components/{main_menu,choice_overlay}.*`,
`src/app/{shell,component}.*`, plus `menu_entry::get_value()` in
`src/menu/base.cppm`.

**The toggle is gone.** `entry_bool` was an in-place two-state flip in eleven
places. The console has no toggle widget anywhere — 161 list widgets against 9
checkbox groups (§7.3b) — so every one of them is now a two-row `Off | On` list,
negative first. One change, not eleven: they all route through one helper.

**A setting row is two columns now.** `menu_entry::get_value()` is new and
defaults to empty, so a folder or an action row draws no second column and
nothing else in the shell had to change. Settings rows read their value from the
same config the list writes, at draw time rather than caching it — *Restore
Default Settings* rewrites every one of them at once and nothing tells a row
that happened.

**The option list is drawn into the column, not over it.** `component::is_inline()`
marks an overlay the shell must not fade itself out behind; `choice_overlay` is
the only one. While it is open the menu dims the row it belongs to and takes the
text off the siblings, leaving their icons — the list *replaces* them.

**Measured against §7.3c, from dumped frames** (Sample Count's five numeric
options, chosen because digits are uniform height where `Off`/`On` are not):

| | target | measured | |
| --- | --- | --- | --- |
| Option row pitch | 0.0372 H | **0.03715 H** | −0.1 % |
| Option column left edge | 0.6648 W | **0.66563 W** | +0.12 % |
| First option's centre | 0.4625 H (the row's own line) | **0.46201 H** | −0.0005 H |

Behaviour, by glyph-edge count in the label column before and after opening a
list: siblings 1012 → 15, 808 → 52, 1098 → 10 (text gone, icons kept); the
parent row's own label survives, dimmed. Choosing commits immediately — driven
headless against a scratch `OPENXMB_CONFIG`, `render.vsync` went `true` → `false`
on the button press with no apply step, and the row redrew reading `Off`.

**Three numbers came off the console's own frame** rather than being guessed,
after `31-optionlist-open.png` turned up in the probe tree:

- **The list's first row sits *on* the setting row's line**, not a pitch below
  it — first option's centre 0.4668 H against the row icon's 0.4667 H. It takes
  the value's place, so the value is no longer drawn while the list is open.
  The capture cannot distinguish this from "the *selected* option lands on the
  line", because that setting's value was the first option; noted in the code.
- **Submenu rows take the x the parent column vacated** — 0.5227 H against
  `column_x`'s 0.5215 H. My first attempt derived it from the label position and
  put it 0.05 H too far left, which the capture caught.
- **A submenu does not enlarge its selected row's icon** the way the column
  does. Both wrenches are drawn the same, and the selected one's ink spans
  0.0407 H, far too little for a 0.1764 H quad.

**"Right-aligned" in §7.3c means the right-hand column, not right-aligned text.**
The capture shows `Off`, `Normal` and `Full Screen` all starting at one left
edge, and the row's value starting at that same edge. Both readings of the
sentence are now settled by the picture: everything in that column is
left-aligned at 0.665 W. Worth correcting in the reference.

**Timing, from the mid-task capture:** `transition_submenu_activate_duration`
(133 ms, upstream, unsourced) is replaced by a measured pair — 610 ms to open,
267 ms to close — and `component::fade_duration(bool in)` gives the option list
its own 250/100. The asymmetry is kept everywhere; opening is ~2.3× closing.
These are settling times, not tween durations, and the comments say so.

**What I could not source, flagged rather than filled:**

- **Peak brightness is not alpha, and §7.3c's ratios cannot be applied as one.**
  Proved in our own renderer: an option coded at alpha 0.874 and one coded at
  1.000 are *indistinguishable* in the frame (both measure 1.00 against their
  local background), so the pipeline's output is strongly non-linear in alpha.
  The parent-row dim is coded at 0.41 — the console's own 76-against-186 ratio —
  but our frame then shows a 0.75 brightness ratio where the console shows 0.41.
  The sourced number is in the code and the mapping is the open question; the
  fix is a calibration of alpha → rendered brightness, not a new guess at the
  dim. §7.3c's 160/183 within-list contrast has the same problem and currently
  renders as no contrast at all — the glow carries the selection instead, which
  is what §7.3c says the console does anyway.
- **Option entry size** is 0.75 × the row label: inside the brief's 0.7–0.8
  range, labelled range-derived rather than measured, as instructed.
- **The row's value size** is 0.537 × the row label, derived from one short
  string. Weakest number here.
- **A list's top edge and how many rows fit** are ours — no capture has a list
  long enough to scroll. It stops clear of the button-prompt row.
- **The submenu icon quad** is inferred from ink extent, not template-matched
  against the source art the way §6.2's figures were.

Not touched, per the brief: `src/render/`, `shaders/`, `video_background`.
Also fixed in passing: the ranged `entry_int` opened its list on the first
option regardless of the setting's actual value, which was invisible until the
row started showing that value beside it.

---

## 2026-08-15 — Settings captured on the console: behaviour, type, timing, and no blur

**Status: no shell code changed here.** A capture session on the real XMB under
RPCS3, answering the question §7.3b could not: what Settings actually *does*.
All of it is in `docs/PS3-XMB-REFERENCE.md` §7.3c.

**Two landmines had to be cleared first, both left by the wave-capture rig, and
both would stop anyone repeating this.**

- **Input was dead.** RPCS3's pad was bound to `Evdev` / *"XMB Keepalive Pad"*,
  a uinput device that no longer existed, so nothing reached the XMB.
  **Keyboard injection cannot work at all** — RPCS3's keyboard handler needs
  Wayland focus and synthetic keys are dropped. `/satassd/rpcs3-xmb/xmb-pad.py`
  now recreates the pad with a full button set and a control file; **it must be
  started before RPCS3**, which binds its device list at boot. A virtual
  *gamepad* is ignored by Wayland, so unlike the keyboard harness it cannot leak
  into the desktop — the focus-stealing trap is gone by construction.
- **The fonts were stubs.** Every face in `dev_flash/data/font` had been
  replaced with a glyph-stripped version so the wave recording carried no text
  (`SCE-PS3-RD-R-LATIN.TTF` 8 KB against 38 KB, `DH-R-CGB` 249 KB against
  8.2 MB). **The XMB renders no labels at all in that state**, which looks like
  a rendering bug and is not. Restored from `wave/font-backup/`; the stripped
  set is preserved at `wave/font-stripped/`.

**Confirmed live, previously inferred:** rows extend above the crossbar; only
the selected row shows its subtitle; the Settings order matches §3.3 with the
Japan-only Edy row correctly absent; and the wording conventions hold — a real
list reads `Off | Normal | Full Screen`.

**New, and not in any resource file:** a setting row **carries its current value
right-aligned on its own row**; the option list opens **under the value, not the
label** (column at 0.665 W against the label at 0.327 W); option row pitch is
**0.0372 H, almost exactly half** the 0.0735 H settings row pitch; opening a
submenu **slides the parent column left and dims it**; and while a list is open
the **sibling rows lose their text entirely, leaving only their icons**.

**There is no blur — it dims.** Tested rather than assumed, because this repo
owns a blur layer and reaching for it would have been a plausible mistake. Edge
sharpness relative to contrast does not collapse when a submenu opens, which it
would under a real blur.

**Type: a submenu row label is the same size as a crossbar row label** — 10.77
width per character, identical to two decimals by §5.4's method. A submenu is
not typeset smaller. Option entries are ~0.7–0.8×, deliberately left a range
because two strings disagree by letter composition.

**Timing, by 60 fps capture** (`timing-run.sh`): submenu open **≈610 ms**, close
**267 ms**, option list **250 / 100 ms**, column and row moves **233–317 ms**.
Two things fall out. **Opening is ~2.3× slower than closing everywhere**, which
is a design characteristic, not noise. And **the shell's 133 ms
`transition_submenu_activate_duration` is ~4.5× too fast** — upstream's
unsourced value, and the largest single feel error found so far.

**The crossbar timings corroborate τ independently.** Column moves settle in
233–300 ms; the documented exponential chase (τ = 60.4 ms) predicts ~4τ ≈ 242 ms.
Fourier phase-tracking weeks ago and frame differencing tonight agree.

**Two traps recorded so they are not re-paid.** A near-black screen at 60 FPS is
the **after-dark background gradient**, not a crash or a screensaver — the
emulated clock read 02:19. And measuring a selected label's *ink height* says it
is 25 % larger than an unselected one; it is not. That is the glow. Advance
width per character is identical, and each label must be thresholded against its
**own** peak because a fixed threshold erases the dimmer ones entirely.

**Left open:** boot and shutdown animations, and the three sprite-sheet playback
rates (frame counts known, rates not). Open question 6 is now partly closed.

---

## 2026-08-14 — Button-prompt row corrected to §7.3a

`shell::render_controller_buttons()` (`src/app/shell.cppm`) drew "✕ Enter ○
Back △ Options" centred on a guessed 0.05 H icon and no sourced timing at
all — inherited from upstream, per `docs/BRIEF-prompt-row.md`. Rewrote it
against `docs/PS3-XMB-REFERENCE.md` §7.3a (a measured real system modal) and
repointed all six call sites (`main_menu.cpp`, `message_overlay.cpp`,
`progress_overlay.cpp`, `image_viewer.cppm`, `text_viewer.cppm`,
`video_player.cppm`) from a centre x of 0.5f to a left edge, and from y
0.9/0.95 to 0.833.

**What changed, geometrically:** glyph 12×13 px (0.0167×0.0181 H), 12 px
glyph→label gap, label at Rodin's 13 px cap height via the same
`text_scale`/NDC derivation `main_menu.cppm` already uses (not re-derived,
just the same formula inlined since it's a different partition) — no
separator, none was ever measured. The two-pass centring math is gone; a
left-aligned row doesn't need to know its own total width up front, so it's
one pass now, which is also less code than before.

**Fade:** real firmware fades each button 100 ms linear on its shadow plane
(§7.1) — there is no separate shadow layer here (never was; §7.1's shadow
textures aren't in `buttonTextures[]`), so this fades the whole row
uniformly, and the *trigger* is this fork's own invention: a per-shell
`last_prompt_buttons` content diff, since nothing in the existing plumbing
signals "the row is appearing/disappearing" — components just call
`render_controller_buttons` every frame they want it visible or don't call
it at all. **Caveat, flagged rather than hidden:** the state is a single
member on `shell`, not per-call-site, so if two different components render
a prompt row in the same frame (happens mid-overlay-transition, e.g. a
closing `message_overlay` over a re-appearing main menu) they'll fight over
one fade clock. Rare in practice — the overlay stack already fades the
*whole* screen separately over 400 ms (`overlay_transition_duration`,
untouched) — but it's a real simplification against the firmware's model of
four independently-timed buttons, not a hidden bug.

**Measured against the headless harness** (`DREAMRENDER_HEADLESS`, dumped to
`/tmp/frames`, not committed): navigated to the Users column, whose
`get_button_actions()` yields "Options"/"Refresh" — real text, so it's
measurable even though the icon glyphs themselves render as fully transparent
in this environment (see open question below). At 1440p output (2x the
720p the reference is expressed in):

| Property | Target | Measured | 
| --- | --- | --- |
| Row cap-top y | 0.833 H | 1198/1440 = 0.8319 H | 
| Label cap height | 13 px @720p | 26 px @1440p = 13.0 px @720p | 
| Text x offset (icon+gap before label) | 0.01875 (width-fraction) | measured "Options" start 945px vs predicted 944px | 
| Fade duration | 100 ms | ~96 ms (frame t=49.010s dim, t=49.106s fully settled) | 

All within a pixel or a few ms — close enough to call the geometry and
timing confirmed, not just compiled.

**Open questions, not invented around:**

- **The x left margin (0.05, "5% from the left edge") is not from §7.3a.**
  §7.3a measured one bounded dialog box's button row at x 484 px, which is a
  property of *that dialog's own width*, not a screen-relative margin — none
  of this fork's six call sites are that kind of narrow centred dialog, so
  that pixel number doesn't transfer. Used the general PS3 TV-safe-area
  figure instead (screen → 90% width, §6.1) as the closest sourced number
  for "how far a full-width row should sit from the edge". This is inferred,
  not measured for this row specifically — needs a real capture of a
  full-width prompt row (main crossbar or an in-game overlay) to confirm or
  correct.
- **Icon+shadow plane structure (§7.1) was not built.** No shadow offset,
  size, or alpha is given anywhere in the reference for the button-prompt
  shadows specifically (only the notification icon's and pointer's shadow
  offsets are stated, in §7.2, for different UI elements) — inventing one
  would be exactly the failure mode the brief warned about, so it's just not
  there. `buttonTextures[]` never held shadow textures before this and still
  doesn't.
- **All icon textures render fully transparent in the headless dev
  environment**, button icons included — but so does *everything* else
  (`icon_category_users.png`, every `icon_settings_*.png`, none of which this
  change touched), all logged as `Failed to load image ...; using
  transparent fallback` despite the PNGs on disk being valid, decodable
  files. This is a pre-existing resource-loader/environment issue
  (`AuroreEngine`'s `resource_loader.cpp`), not something this change caused
  or fixed, and out of this brief's scope. It means the 12×13 glyph size and
  the ✕/○ swap could not be *visually* confirmed pixel-for-pixel — only
  indirectly, via the text-positioning math (which bakes in the glyph width)
  landing within a pixel of prediction, and via the resource-loader log
  correctly requesting `icon_button_playstation_ok.png` /
  `..._cancel.png` / `..._options.png` for the configured "playstation"
  controller-type (this fork's existing per-type-icon-file plumbing, kept
  and not touched) rather than any hardcoded ✕.
- **The inter-prompt gap** (space between one button's label and the next
  button's icon, as opposed to the glyph→label gap within one button) is
  still the pre-existing unsourced `min_width = 0.15f` guess. Not in
  §7.3a or anywhere else found; left alone rather than re-guessed.
- **Verbatim strings** turned out to already be correct at all six call
  sites — "Enter"/"Back" in `message_overlay.cpp` and `progress_overlay.cpp`,
  "Options" in every menu's `get_button_actions()` — so no wording changed.
  The per-viewer labels ("Zoom In", "Open Link", "Pause"/"Play", …) are this
  fork's own app-specific hints, not part of Sony's fixed vocabulary, and
  were left as they were.

---

## 2026-08-14 — The OSK keycap map, recovered from the plugin binaries

**Status: no code changed.** A planning pass over where the research stands,
plus the write-up the previous session did not get to.

**The tail of the last session was never documented.** The entry below covers
the video background, written at 03:57. Between 04:03 and 04:14 that session
also dumped all three OSK plugins to PNG and built contact sheets in
`rco-work/osktest/`, then ended. None of it reached any document. It has been
verified and folded into §7.5 now, before it rotted into an unexplained pile of
PNGs on `/satassd`.

**The finding is a negative one, and it redirects the OSK work.** The keycap→
cell map is **not in any resource file**. The key art is blank — `BUTTON_BASE_*`
are gradient rounded rectangles with no character baked in — and the object tree
has no keycap object: `oskpanel_plugin`'s 16 `Text` elements are all chrome
(`list_text`, `mode_text`, `guide_text`, `ok_text` …). Keycaps are drawn as text
at runtime from a table in `oskpanel_plugin.sprx` or its VSMX. That is why §7.5
could specify the keyboard's furniture to the pixel and still not say what
letter is in the top-left cell. New open question 10.

**And then the map turned up in the code, the same afternoon.** The negative
result above is correct and still worth having — but it pointed at the answer
rather than at a dead end. The previous session's *last act*, at 04:14, was
decrypting the plugin binaries; it ended before using them. Both
`oskfullkeypanel_plugin.prx` and `oskpanel_plugin.prx` carry their layouts as
**null-terminated UTF-16BE string tables on a 24-byte stride**, one string per
keyboard row. A string scan found them. **No Ghidra, no capture, no emulator** —
worth remembering before the next module gets disassembled.

The English keyboard, verbatim, at `oskfullkeypanel_plugin.prx` 0x403c0:
`1234567890` / `qwertyuiop` / `asdfghjkl'` / `zxcvbnm,.?`, shifted to
`!@#$%^&*()` / `QWERTYUIOP` / `ASDFGHJKL"` / `ZXCVBNM-_/`. **10 columns × 4
rows, two shift states** — which independently corroborates the geometry
measured from the art: ten columns against the 72 px column grid is a 720 px key
field, and four 54 px rows sit inside the measured 340 px key-field row. Two
sources, read separately by different methods, agree.

Every layout the console ships came with it — full-width, the `ABCÀ` accented
mode, Japanese kana, Russian, Bopomofo, Cangjie, Korean, Polish, Turkish — plus
`oskpanel`'s multi-tap cycle table (`2` → `abcABC2`, `7` → `pqrsPQRS7`, and key
`1` cycling the whole punctuation set). Open question 10 is closed; §7.5 has the
tables.

**Correcting the paragraph above, from earlier the same day:** the two panel
plugins are **not** one design with two art sets. Their object trees are
identical, which is what that claim rested on, but they are **two input
methods** — `oskfullkeypanel` holds the QWERTY grids, `oskpanel` holds the
phone-style multi-tap table. That is why a search for "qwerty" finds nothing in
`oskpanel`, and it fits the `phonekey8` object and the
`msg_single_tap`/`msg_multi_tap` strings already in §7.5.

**Reproducible, not a one-off.** `tools/ps3-assets/extract-osk-layouts.py`
re-derives all of it from the `.prx` and writes `docs/data/osk-layouts.json`.
Its first version read a fixed 8 rows per block and silently swallowed the
neighbouring block's rows; blocks are now bounded by the next block's start.
Only the ASCII block is confirmed to be the clean 4 + 4 shape — the block
*names and boundaries* are a segmentation of one contiguous table and are
labelled as inference in both the JSON and §7.5, while the row strings are
verbatim.

**Left open deliberately:** the symbol palette has 49 `Button` elements but its
strings are 33, 59 and 34 characters, and each begins with what looks like a
marker rather than content. Nothing maps cleanly onto 49, so nothing was made to
(open question 11). And the **pad bindings** — which button is Space, which is
Backspace — are in no table, so they stay with the capture campaign (open
question 10, restated).

**The route to a capture still stands** for what is left. The OSK is reachable
on a stock console with no game from **Users → Create New User → the name
`EditBox`**, so the keyboard capture and the user-flow capture are one session.
The earlier attempt failed because scripted navigation confirmed *Turn Off
System*, which is avoidable, not because the route is wrong.

**Scope decisions taken by Brett**, recorded in `docs/RESEARCH-PLAN.md §1`:
OSK is **English plus the IME chrome**; users are **XMB-local profiles**, not
system accounts; settings **map to real Linux equivalents**, with
no-analogue rows replaced by OpenXMB-native ones in the console's visual
language rather than left inert. Sprite and background behaviour are out of
scope from here.

**New document: `docs/RESEARCH-PLAN.md`.** Four workstreams, the scheduling
constraint that matters (RPCS3 is one instrument and cannot be shared, so all
live questions ride in one capture campaign with one owner), and an
implementation queue ordered by confidence rather than appeal.

**First implementation task selected: the button-prompt row.** It is the only
candidate where the strings are verbatim T2, the placement and glyph metrics are
T1/M measured, and the 100 ms linear fade is the single animation duration the
firmware states anywhere.

It also **already exists** — `shell::render_controller_buttons()`, inherited
from upstream, fed by each menu's `get_button_actions()` and called from six
places — and every visual decision in it is upstream's guess: centred where the
console left-aligns, at 0.9/0.95 H where the console sits at 0.833, one
hardcoded `size = 0.05f` for glyph and label alike, `min_width` spacing instead
of the measured 12 px gap, no fade, no shadow plane. So the first task is a
**correction against known numbers, not a new subsystem**, which is the
lowest-risk possible way to start an implementer. Spec and call-site table in
`docs/RESEARCH-PLAN.md §5`.

**An implementer was launched for it and died without writing anything.** It hit
the account's session limit (resets 09:00 America/Chicago) rather than failing on
the task. Verified by mtime that it modified **no file** — the working tree
carries only the previous sessions' changes, so there is no half-finished edit to
clean up. `docs/BRIEF-prompt-row.md` was written afterwards: a **self-contained**
brief with every number inlined, so the next run reads one short file instead of
a 107 KB reference document. The session limit was not the brief's fault, but
the next attempt is cheaper for it.

**Note for whoever reads this next:** another session was writing to this
repository at the same time — `PLAN.md`, `src/main.cpp` and several
`tools/ps3-assets/` scripts changed underneath this one. Nothing here touched
them. Check `git status` against your own expectations before assuming an edit
is yours.

**Corrected here:** `CLAUDE.md` rule 6 said the root filesystem sits at 99 %.
It is at **86 %, 256 G free**; `/satassd` is the tight one at **97 %, 72 G**.
The 24 h wave capture completed at 03:13 (65 G,
`~/xmb-wave/captures/seg-001.mkv`) and nothing is recording, so the "never stop
the capture" constraint is lifted.

---

## 2026-08-14 (early hours) — The background becomes a recording

**Status: code changed, running.** The procedural wave is no longer what the
shell draws. `render::video_background` plays the console's own background back
from video, and "Original (PS3)" in Theme Settings now means that recording.

**What landed**

- `src/render/components/video_background.cppm`. A private thread decodes and
  colour-converts; the render thread only memcpys a finished frame into a
  per-swapchain-image staging buffer and records the upload. Presentation runs
  off a `steady_clock` started at the first frame, so the file plays in order
  from the start when the shell boots, at the source's own rate whatever the
  shell renders at, and loops at the end.
- Its own pipeline (`shaders/video_bg.frag` + the shared fullscreen triangle),
  rather than `image_renderer`, so placement is a push constant and the sampler
  can clamp. `background-video-rect` decides where the recording sits.
- `background_type::video`, `background-video`, `background-video-rect`.
- Theme Settings is now **Original (PS3)** (the recording) and **Classic**.
  Static Colour and Static Image are gone from the picker; their code paths
  remain for hand-written configs.
- **Colour** is hidden unless Classic is selected, and the custom palette is
  ignored entirely under Original — the recording carries the console's own
  colour of the hour, and tinting it fought that. `theme_settings_menu`
  overrides `get_submenus_count`; `xmb_resolve_theme_colour` does the ignoring.
- **Sound Settings → Background Music**: `assets/audio/background.flac` on
  repeat at volume 48/128, gitignored like the firmware assets, absent is fine.

**Measured, so it does not get re-argued**

- What the shell draws is **bit-identical** to the source: 0.0000 mean absolute
  difference, maximum 0, over a 1200×380 UI-free region at 2560×1440. The
  comparison has to be frame-accurate; a neighbouring frame reads 0.17/15 and
  looks like loss when it is offset.
- The master is **60 fps**, not the 62.5 that `r_frame_rate` reports — that is
  the lowest rate representing millisecond timestamps. Retiming it with
  `-itsscale` on that false premise produced 58 fps playback. Reverted.
- The capture is `640,700 2560x1440` of a 3840×2160 console frame, per the
  recorder's own log, so full-screen playback magnifies the wave **1.5×**.
  Placing it at the measured crop instead is geometrically right but leaves 55 %
  of the screen to synthesise, and the synthesised left and right bands streak
  badly. Full-screen is the default; the rect knob stays for a future full-frame
  capture. Reconstructing the sides from elsewhere in the same clip was measured
  and does not work — see `docs/RESEARCH.md §9.1`.

**What bit**

- **A running shell will overwrite edits made to `config.json` on disk.**
  `save_config()` serialises the whole document from in-memory state, so any
  settings change in the UI writes back every key as it was at *that* shell's
  startup — silently reverting an edit made underneath it. Cost twenty minutes
  of chasing a shell that kept loading the wrong video. Edit the config with the
  shell stopped, or change it through the UI.
- A shallow decode queue makes the decoder the bottleneck whenever the shell
  renders slower than the source runs, and playback then slips until the resync
  jumps. Queue is 8 frames, resync threshold 0.15 s.

**Sharpening and the window default**

- `background-video-sharpness` (0–1, default **1.0**) runs AMD FidelityFX CAS in
  `video_bg.frag`, gated by an absolute contrast floor measured over a 17-tap
  sparse probe. Ungated it amplified sky grain 116× into visible specks — the
  artifact reported at the top of the screen. Gated, the speck count sits at
  1.5× the source's own while the wave renders at 2.46× the source's local
  detail (1.56× unsharpened). `docs/RESEARCH.md §9.3` and `§9.4`.
- Checked and **not** a defect: the console's own sparkle field does reach the
  top of the frame, at the same density as the recording. §9.4 has the numbers.
- The windowed default was **1280×800**. Now 2560×1440, the display this fork
  targets. Fullscreen, which is still the default mode, takes the output's mode.

**Fixed in the capture tooling** (`/satassd/rpcs3-xmb/wave/recentre/run24.sh`,
backup at `run24.sh.bak-fps`)

- The decode side had no `-fps_mode`, so ffmpeg padded the raw stream up to the
  advertised 62.5 fps before `recentre24.py` ever saw it: 108000 frames in,
  112375 out, one duplicated frame in every 24, and a 4 % slow result. Measured
  with `mpdecimate` — 141 extra duplicates per minute against 144 predicted.
  Now `-fps_mode passthrough`.

**Left open**

- Whether the 1.5× magnification is worth a full-frame re-capture. The icon band
  at y 500–660 sits above the wave, so it is gradient that the existing sky
  synthesis in `recentre24.py` could fill.
- `~/Videos/XMB-WAVE-STATUS.md` is the capture side's own status; the one job
  left there is re-centring the master.

---

## 2026-08-11 (evening) — Boot chime, folder icons, and an implementer session

**Status: no code changed here.** Third research pass. A separate Claude Code
session (`openxmb-implementer`, Remote Control, `--dangerously-skip-permissions`)
was launched on the desktop to implement the findings from
`docs/IMPLEMENTATION-BRIEF.md`, which is the actionable extract of
`docs/PS3-XMB-REFERENCE.md`.

**The boot chime, decoded.** `coldboot_stereo.ac3` is AC-3 48 kHz 2.0 at
640 kbps, **10.016 s**, with the chime audible from **0.782 s to 7.921 s**.
The leading silence is deliberate — audio and the boot animation share one
timeline — so an asset pipeline that strips silence desynchronises the chime
from the logo. `coldboot_multi.ac3` is the same in 5.1.

**`coldboot.raf` is not audio**, which an earlier revision had assumed. It is
`"_RAF"` + zlib inflating to 1.6 MB of a `RAFO` container — the same shape as
P3T — and its name pool describes the boot logo as a **lit 3D scene**:
`mtrl_logo`/`mtrl_footer`/`mtrl_blur` materials with `_sd` variants, a `camera`,
a `pointlight` and an `ambientlight`, `plane.edge` + `plane.skel` geometry,
driven by `coldboot.jsx`, with textures in **GTF** (not GIM, so `gim2png.py`
will not read them).

**Folder icons are not square, and that is the finding.** Three deliberate
aspect classes, all lossless RGBA8888 in `explore_plugin_full` where
`explore_category_*` carries DXT5: **314×178** (generic, PS3/PS1/PS2/PSP game,
saved data, video album), **237×178** (photo album), **178×178** (music and
generic album). There is **no theme slot for any folder icon**. A renderer that
fits every icon into a square quad will squash them.

**The boot sequence and its notice, measured.** Order is black → the
**"PS3" splash** with the chime → the **PHOTOSENSITIVE EPILEPSY** notice → the
XMB. The notice is Rodin **15 px**, left edge **0.1688 W**, first line at
**0.4431 H**, line pitch **23 px**. That corrects `docs/notes/xmb-geometry.md`,
which calls it a "black screen": the text is white and left-aligned as
recorded, but the background is the ordinary XMB wave — it only looked black
because the capture was taken at 20:28, under the after-dark gradient.

**Confirmed in situ.** A live capture of the Settings column matches the §3.3
inventory row for row — right labels, right wrench-motif icons, no Edy Viewer
(correct for a non-JP console) — so the whole table is now verified against the
running shell rather than against the XML it was extracted from. Two behaviours
came with it: **only the selected row shows its subtitle**, and **rows extend
above the crossbar**, scrolling past a fixed selected position. Submenu row
pitch is now confirmed a third time at 53/53/52 px.

**Two things measured to a bound rather than a number, said so plainly.** The
unselected row-icon quad template-matches to 51–58 px @720p at correlations of
only 0.46–0.59, because the background wave crosses the same band; ≈54 px
(0.075 H) is the working value. And the drawn size of a *folder* row was never
obtained at all: RPCS3's media database would not index test albums placed in
`dev_hdd0/photo`, so the Photo column only ever showed its built-in promo card.
Deleting `dev_hdd0/mms/db` forces a rebuild but lengthens boot enough that
scripted navigation lands in the boot screens.

**Harness note.** Scripted XMB navigation drops roughly one keypress in five
even at 2 s intervals, so blind key counts land on the wrong column.
`navsteps.sh` captures a frame after *every* press, which makes that harmless —
use it rather than trusting a count.

Test albums were left in `~/.config/rpcs3/dev_hdd0/photo` and the media DB
backed up to `/satassd/rpcs3-xmb/probe/mms.backup`, in case the folder-row
measurement is retried.

---

## 2026-08-11 (later) — vsh.self decrypted, and four written claims tested to destruction

**Status: still no code changed.** Second research pass, extending
`docs/PS3-XMB-REFERENCE.md`. Brett asked for a properly reverse-engineered
result rather than a teardown, so the RPCS3 work area stayed up.

**`vsh.self` is not a blocker after all.** `rpcs3 --decrypt` produces a plain
7.3 MB PPC64 big-endian ELF with no keys of your own — one path per
invocation, a directory is rejected. Ghidra 12 imports it with
`-processor PowerPC:BE:64:default`. The layout-table loader is now decompiled
in full and it validates the file format from the other side: the binary's own
constants are `0x11FA` = 4602 grid entries and `0x8F` = 143 factor entries,
exactly matching the files.

**Then the experiment that mattered.** The layout tables are plain text read at
boot, so what each index does is measurable. A binary search per quantity needs
~13 boots each and the searches diverge after the first split, so the probe was
**bit-encoded** instead: in run *k*, scale every index whose bit *k* is set. A
quantity driven by index *i* changes in exactly the runs matching *i*'s set
bits, so 13 runs read all 13 bits of every quantity at once. Thirteen boots at
~52 s.

**The result killed three things this repo had already written down**, two of
them in a document written earlier the same day:

1. The six-step "font ladder" at grid indices 18–23 does **not** set XMB text
   size. Scaling it by 1.20 changed no text at all. The rung assignments are
   withdrawn; the *measured* sizes stand.
2. Factor index 7 is not a "font scale", and the claim that text scales
   differently from geometry between 720p and 1080p is withdrawn. Setting it
   0.6923 → 0.95 made unselected row labels vanish without resizing a single
   glyph.
3. **No single table index drives the crossbar pitch, the category icon size,
   or any text size.** Twelve of thirteen runs moved them by under 0.6 %. Only
   run 0 changed anything, and that is the coordinate-system entries rescaling
   the whole canvas. The crossbar's geometry is code in `vsh.self`, not data.

All three were originally read off value patterns and looked convincing. That
is the lesson worth keeping: a plausible reading of unlabelled data is a
hypothesis, and this one was cheap to test.

**The sound question is closed, and closed cleanly.** Recording RPCS3's audio
while driving each event: the console plays the samples **at unity gain,
unshifted** — recorded peak 3071 against the firmware file's 3072, and the
cancel/cursor amplitude ratio 0.575 against the files' 0.575. So the four ids
that share a waveform genuinely do sound identical, the XMB needs **two** click
sounds rather than five, and horizontal and vertical cursor movement are the
same sound (correlation +1.0000). It also validates `vag2wav.py` against the
console's own output rather than another decoder.

**New captures settled the rest.** The crossbar's full nine-column order is now
observed end to end — Users, Settings, Photo, Music, Video, Game, Network,
PlayStation Network, Friends, with **no TV column** on this console (the
earlier revision had guessed TV at position 6). **The PSN icon is drawn in
colour** at full opacity while every other category glyph is translucent
silver, and it has no theme slot — a renderer that tints all category icons
uniformly gets it wrong. A real system modal was captured and measured, giving
the button-prompt row's real geometry: ✕ glyph 12×13 px, 12 px gap, label at
Rodin 13 px, row left-aligned at 0.833 H, and **no separator rule** (checked
for explicitly).

**Two things cost a run each and are now written down**: RPCS3 has *no pad at
all* until an input config exists, so synthetic keys go nowhere; and its
default map is Cross = **X**, PS = **Backspace** — not Return, which is Start.
An earlier script had been sending Start.

New tooling in `tools/ps3-assets/`: `ppcscan.py` (finds string references in a
stripped PPC binary by scanning for the `lis`/`ori`/`addi` pairs PowerPC must
use to build any pointer — Ghidra's auto-analysis misses them), `probe.sh`,
`perturb.sh`, `decode-probe.py`, `sound-probe.sh`, `ghidra/XmbProbe.java`.

Still open, with the route written down for each: what the layout tables
*do* drive (hypothesis: `impose_plugin`, the in-game XMB); the crossbar
constants inside `vsh.self`; the default/Classic theme art, so "original black"
is still unsourced; and the animation timings.

---

## 2026-08-11 — The XMB, researched from the firmware rather than guessed at

**Status: no code changed. Research session against
`docs/XMB-RESEARCH-BRIEF.md`.** Deliverable is
[`docs/PS3-XMB-REFERENCE.md`](docs/PS3-XMB-REFERENCE.md) — the console's own
behaviour, each claim tagged tier 1/2/3, measured, fitted or unsourced.

**The finding that reframes the icon work: the XMB's visible icons are not in
the plugin RCOs.** They are theme resources, addressed by a fixed set of 63
well-known `icon_*` ids that a `.p3t` overrides. `scripts/fetch-ps3-assets.sh`
extracts from `explore_category_*.rco`, which is the *fallback* art — and it is
DXT5, where the theme's copy of the same 128×128 art is lossless RGBA8888. That
is a free quality win and it explains why text-based rows have looked wrong.

**Two firmware files nobody had opened do most of the work.**
`vsh/resource/explore/xmb/category_*.xml` is the XMB's entire menu tree in
plain XML — every row, in order, with its icon id, label id and subtitle id.
`vsh/etc/layout_{grid,factor}_table_<res>.txt` are the console's own
per-resolution layout constants. Walking the first with a new `tools/ps3-assets/
xmbml.py` yields **198 rows across 21 columns, 111 with an explicit icon**,
including the complete Settings column — so "Accessory Settings" is now known
to be `tex_pd` / `icon_accessory`, not a guess. The tree is committed as
`docs/data/xmb-menu-tree.json`.

**The sound question is smaller than the brief assumed, and the previous
session was right.** All 122 RCOs hold 39 VAG channels; the XMB's entire
audible vocabulary is eleven sounds, and there is *no* firmware sound for
notifications, disc, USB, shutdown or keypresses. Each VAG carries Sony's own
event id in its header (`SE02_Cursor`, `SE04_Back`, `SE05_Category_OK` …),
which is what makes the event→sound table sourceable at all. And
"four UI sounds decode identically" is confirmed at raw-container level rather
than through a decoder: the ten channel payloads of the five stereo UI sounds
sit consecutively from `0x2ff14`, and eight of them hash the same. It is six
names across two plugins, two waveforms.

**Three numbers stopped being fits.** Rodin's cap height is 0.780 em, read from
the outlines. The row label is the console's font ladder rung 0 (32 px @1080p)
and the category label is rung 5 (18 px), so `category_label_scale` is 0.5625,
measured. And the console scales *text* by 0.6923 between 1080p and 720p while
scaling *geometry* by 0.6667 — text is deliberately larger at 720p.

**A structural mistake in the renderer, confirmed.** The console draws the
selected item larger: **2.0×** for a column row's icon, **1.37×** on the
crossbar. One `base_size` for every icon cannot match a capture, which is why
no value ever did. The psx-place thread was right about the structure; its
absolute numbers were not reproduced.

**Measurement method worth keeping.** Icon sizes came from template-matching
the real 128×128 firmware texture across a range of scales against the
gradient-cancelled capture — not from ink extents, which are incomparable
between glyphs (the trap `PROGRESS.md` already records). Type sizes came from
solving Rodin's *advance width* over a whole string, not from cap heights,
which drown in antialiasing. Both are in `tools/ps3-assets/measure-xmb.py`, and
it reproduces the 133.20 px pitch and 1.059× selected-item gap on demand.

**Corrections recorded rather than quietly applied** (reference §8): `01.p3t`
is not the "original black" look, it is a preinstalled theme called *Air
Paint*, so the black background is still unsourced; the 241.5 px @1440p
crossbar spacing in an earlier entry disagrees with 266.4 px measured here and
with the brief's own 264 px, and should be re-measured; Sony's "Regular" Rodin
is `usWeightClass` **600**, so rendering with a normal-weight face is too thin.

**Two of the brief's expectations did not pan out, and that is a finding.**
RPCS3's *source* carries essentially no XMB knowledge — three files mention
`vsh.self` and treat it as an ordinary PPU program; RPCS3 is valuable as an
instrument, not as a document. And psdevwiki returned HTTP 403 to every
request, browser User-Agent included, so every question it was meant to answer
was answered from firmware instead.

**Left open, with the method to close each written down**: what the other 4580
layout-table indices mean (perturb a block, reboot, see what moves); whether
`vsh.self` varies pitch or gain to distinguish events that share a waveform;
the default and Classic theme art, which exists only as 480×270 previews
outside `vsh.self`.

The RPCS3 work area on `/satassd` was **not** torn down — the open questions
above need it, and rebuilding costs a 206 MB firmware download plus a ~389
module recompile. Teardown is still one command, in
`/satassd/rpcs3-xmb/CLEANUP.md`.

Next: no code milestone. Acting on the reference — theme-sourced icons, the
selected-item scale, and the font ladder — is the obvious next work.

---

## 2026-08-11 — The PS3's own wave pipeline, and a crossbar that was half again too wide

**Status: M4 done, M5 not started.** Fidelity work.

**Researching before writing paid off.** Brett's instinct that "some try-hard
nerds have already recreated it" was right, and better sourced than expected:
`linkev/PlayStation-3-XMB` (MIT) recovered the structure of the console's own
`spline.elf` in Ghidra — tier 1-2 on `docs/RESEARCH.md §8`, not RetroArch tier.
The procedural shader it replaces was guesswork.

Ported: the 361-entry table, the eight-pass kernel with its fixed store
offsets, the index formula, and the cubic B-spline basis whose sixths are the
`1/6` constant in the binary. **Not** ported because it does not exist
statically: the descriptor stream driving the kernel lives only in runtime
memory, so it is synthesised. The motion is PS3-*shaped*, not PS3-identical,
and the code says so rather than implying otherwise.

**A wrong assumption corrected.** The background is not "teal to violet" — that
is *August, in daylight*. The console picks a two-stop gradient per month from
its own `.dds` resources, with a separate after-dark variant. December is red,
January grey, and night variants start bright and fall to near black.

**The crossbar was half again too wide, and that is what "everything looks
zoomed out" was.** The 2.545 pitch committed earlier divided the console's icon
*spacing* by the width of the visible *glyph*, while the code multiplies by
`base_size`, the drawn *quad* — and the quad is wider, because the icon art
carries transparent padding. Two different denominators. Measured identically
on both at 1440p: console 241.5px spacing with an 84px glyph, OpenXMB 367px
with an 86px glyph. The glyphs already matched; only spacing was wrong.
Against the quad it is 1.717.

The arithmetic is decisive, and is why this should have been caught sooner: at
2.545 the eight gaps between nine categories span 2936px on a 2560px screen, so
the crossbar ran off both edges and only six icons were ever visible. At 1.717
it spans 1932px and all nine fit, as on the console.

**Three constants are fitted to a capture rather than read from firmware, and
are labelled that way:** the gradient is scaled to about a fifth of the raw
`.dds` stops plus an ambient lift (the raw stops are far brighter than what the
console actually puts on screen), plus the wave's opacity and vertical offset.
Endpoints now land within a few counts of the console — top 71,115,154 against
69,125,151; bottom 69,69,118 against 72,61,112 — and the ribbons came from
+142/255 over the background down to +76, against the console's +69.

**A trap worth recording.** The settings menu can change `background-type` and
persist it, so a stray keypress silently reverts the shell to the old shader
and the next screenshot looks like nothing changed. Brett spotted exactly that
in a screenshot before the measurement did.

**The crossbar's scale was wrong three times, for one reason.** Each attempt
compared "median icon height" across the whole crossbar, which is meaningless
here: the glyphs fill very different fractions of their quads (0.42 for game,
0.70 for application, and `icon_category_application.png` is 178x178 where
every other icon is 128x128), so every capture averaged a different mix of
artwork and produced a different answer. Cropping the same region of both
captures to the same scale and *looking* settled it immediately. Final: quad
0.145 H, pitch 1.264 (264px, matching the console exactly), label 0.40.

**The icons are glass, not paint.** The console's icon body sits at 0.59 alpha
over the background; ours drew at 0.94, which is why the crossbar read as white
stickers pasted over the scene. Now 0.63. The label stays full white, as the
console keeps it.

### Where this stands, for whoever picks it up

Working and verified: the spline background (`background-type: "spline"`, the
default) at 59.8 FPS, monthly day/night gradients, sparkles, crossbar scale,
pitch, label size and icon alpha all measured against RPCS3 captures.

Still open, roughly by visible impact:

1. **Sparkles cluster** in a horizontal band; the console scatters them across
   the lower screen and brightens them along the crest.
2. **The `original` (launch-era black) gradient is guessed**, not firmware
   data — those resources are not in the 4.93 dump. Needs a real source.
3. **`category_label_scale` is still a fit**, not a measurement.
4. Then the untouched list: Games column, epilepsy boot screen, clock in a
   bordered box, avatars as rounded squares, the on-screen keyboard for profile
   names, and wiring up `make_button_glyphs()`/`sharpen_icon()`.

Two traps that cost time here, both worth knowing before touching this again:

- **The settings menu writes `background-type` back to `config.json`.** A stray
  keypress silently reverts the shell to the old procedural shader, and the
  next screenshot looks like the change did nothing. Check the config before
  believing a screenshot.
- **Synthetic input goes to whatever is focused**, and RPCS3 sits fullscreen on
  the same output. Keypresses meant for OpenXMB reached the emulator and opened
  its video settings. Focus by window id and confirm which window answered.

## 2026-08-11 — The crossbar's motion, measured; and the d-pad made to repeat

**Status: M4 done, M5 not started.** Fidelity work, not milestone work.

**The animation timing is no longer provisional, and it was the wrong shape.**
Captured the real XMB at 165 fps with a direction held and measured position
per frame. The console does not tween over a fixed duration at all. Every
frame it moves the rendered position a constant fraction of the *remaining*
distance toward a target that jumps instantly on input:

    pos += (target - pos) * k,   k = 0.2411 per frame at 60 Hz  (tau = 60.4 ms)

The remaining distance decays by a constant 0.759 per console frame, which no
fixed-duration easing does. Against the same step the exponential fits at RMS
0.0128 where the RetroArch-derived 167 ms out-quad fits at 0.1115, and
simulating the whole eight-step slide tracks the capture to within 0.024 icon
pitches. So the old value was not merely mistuned — tuning its duration could
never have fixed it. Nothing in the crossbar's motion comes from RetroArch now.

**Does it accelerate while held? Yes — and nothing in it is an acceleration
curve.** The key repeat is a flat 300 ms then 50 ms (`[18, 3, 3, 3, 3, 3, 3]`
console frames; ~72 ms vertically). But because the target runs ahead of a
position that only ever closes a fraction of the gap, the lag grows from 1.00
to 1.31 icon widths and velocity follows it: 14.5 → 19.0 pitches/s, a **1.3x
wind-up**. Brett's memory of acceleration was right; the mechanism is emergent,
and a per-step tween cannot reproduce it because it restarts at zero velocity
every step.

**The d-pad did not repeat at all.** Chasing the repeat schedule turned this
up: `shell::button_down` fired once per physical press, while arrow keys got
the *compositor's* auto-repeat (niri: 600 ms then ~40 ms) because the engine
forwards every `SDL_KEYDOWN` including OS repeats. So the two inputs disagreed
and neither matched the console. Repeat now lives in the shell
(`begin_hold`/`end_hold`/`tick_hold`), drives keyboard and d-pad identically at
the measured schedule, and needs no engine change — tracking the held direction
filters the compositor's repeat for free, since a repeat is just another
`key_down` for a direction already held.

**Verified by re-measuring OpenXMB through the same pipeline**, not by eye:
k = 0.2427 (tau 60.0 ms) against the console's 0.2337 (62.6 ms), and a repeat
of 283 ms then a flat 50 ms. Brett confirmed the d-pad by hand.

**Method worth keeping.** Icons are translucent silver over a strong gradient,
so thresholds find nothing; subtracting each row's median cancels the gradient,
and the bar's position is then the *phase* of the icon lattice, extracted with
one Fourier term — sub-pixel, and immune to icons entering and leaving at the
edges. Inverting the update rule reconstructs the target staircase, which is
what made the repeat schedule directly readable. Scripts live in
`/satassd/rpcs3-xmb`, measurements in `notes/xmb-scroll-timing.md`.

**Two limits stated rather than papered over.** The crossbar has 9 categories
and the Settings column 13 rows, so the rate was seen over 7 and 11 repeats
only; a change beyond that is untested. And the vertical `k` is *not*
separately established — a column's row lattice deforms as it scrolls, because
the selected row renders larger and gains a subtitle, so the rigid-lattice
method degrades there. The vertical repeat rate comes from steady-state
velocity, which survives that.

Picked up along the way: column row pitch is **105.90 px = 0.0735 H**, almost
exactly one icon width, though spacing is *not* uniform — the selected row is
taller. And rows visibly extend **above** the crossbar, not only below.

## 2026-08-11 — PS3 fidelity pass, and a real XMB to measure against

**Status: M4 done, M5 not started.** This session was not milestone work; it
was making the shell actually look and behave like an XMB.

**The important change is methodological.** Earlier fidelity work leaned on
RetroArch's XMB driver, which is a reimplementation, not the thing itself.
That is now a last resort. Three better sources, in order of authority:

1. **The console's own executable.** RPCS3 0.0.42 boots firmware 4.93's
   `vsh.self` — the real XMB — and it renders. That gives capturable ground
   truth on this machine. Setup, findings and teardown are documented in
   `/satassd/rpcs3-xmb/CLEANUP.md`; measurements in `notes/xmb-geometry.md`.
2. **The firmware's own resources.** RCO animation trees carry durations in
   milliseconds and an `accelMode` easing field. Every animation in the
   shipped RCOs is `duration="100" accelMode="0x0"` — but these cover only
   button-prompt fades. The crossbar's motion is inside `vsh.self`, which is
   why the emulator matters.
3. RetroArch, only where nothing above answers the question.

**First measurement, and it was a real error.** The crossbar's horizontal
pitch is **2.545 icon widths** on the console; the code used **1.5**. The
icons were sitting at roughly 60% of real spacing, which is most of why it
read as cramped. Measured from a 2560x1440 capture by comparing each pixel
against the median of its own row so the background gradient cancels, then
grouping contiguous columns — seven icons, consistent spacing. Also confirmed
icon width 0.0729 of screen height and icon row centre 0.2701, both of which
the code already had about right.

**One measurement deliberately not trusted.** The category label's size could
not be measured cleanly: the background wave spans the full screen width and
contaminated every sampling band, giving answers from 0.23 to 0.59 of the icon
width. It is set to 0.28 as an *estimate* and labelled as such. It needs a
frame with no wave behind the label.

Also this session, verified by running:

- **Assets are real firmware art.** Category icons from `xmb_ingame.rco`,
  Rodin as the UI face, the XMB's UI sounds, and the cross/circle/triangle
  prompts. `scripts/fetch-ps3-assets.sh` rebuilds the set from scratch; the
  assets themselves are gitignored, because this fork descends from a GPLv3
  project and has a remote.
- **Two decoders written**, because the available tooling was wrong or absent:
  RCOMage's VAG converter produces identical output for distinct sounds, so
  `vag2wav.py` decodes PS-ADPCM directly (validated bit-for-bit against
  RCOMage on a file where they should agree); `gim2png.py` handles GIM
  including DXT1/3/5, which no Linux tool did.
- **A false alarm worth recording.** Four UI sounds decode identically. That
  is a genuine firmware fact — they share one waveform and differ only in
  their embedded names — not a decoder bug.
- **A wrong assumption worth recording.** PS3 GIM stores DXT block data
  little-endian, *not* byte-swapped, despite the container's headers being
  big-endian. Swapping produces a green checkerboard. Fixing that took the
  decode from 306/712 textures to 712/712.
- **128x128 is the native category-icon size in firmware 4.11 and 4.93.**
  There is no sharper source; softness at 1440p is inherent to magnifying art
  the console drew at 720p. Only the geometric glyphs (30x30, arrows 25x12)
  can honestly be improved, by redrawing them as vectors.
- **Settings** now follows the console's shape, **Users** uses its wording,
  boot no longer shows a vendor wordmark or progress bar, and the news ticker
  is gone (the PS3 shows only the clock).
- **Two bugs fixed.** Rodin's `ff` ligature rasterises blank, so "Turn Off
  System" rendered as "Turn O System" — ligatures are now off for UI text
  (engine `27983d6`). And `files_menu::start_scan_async()` never reset
  `selected_submenu`, aborting the shell on entering a subdirectory from any
  row past the first; `scripts/files-menu-shrink-test.sh` was confirmed
  failing against the unfixed binary before the fix was trusted.

**Still open, in rough order of visible impact:** the background wave (teal to
violet with wide soft ribbons and star particles, versus the current flat
blue); scroll acceleration on hold, which is unverified and the reason the
animation timing is still provisional; the Games column; submenu row spacing;
and wiring up the icon-sharpening helpers, which are written but not yet
called.

Next: capture the real XMB with a direction held, at high frame rate. That one
measurement unblocks the animation work.

## 2026-08-11 — M4 complete: the XMB renders as a layer-shell overlay

**Status: M4 done.** The shell can put itself on the `overlay` layer, full
screen, above every other window, transparently. That is the mechanism the
whole in-game XMB rests on, and it works.

`dreamrender::wayland_surface_provider` (engine `a9ebb39`) is the second
implementation of the stage-1 seam: it connects to the compositor itself, binds
`wl_compositor` / `zwlr_layer_shell_v1` / `wl_output`, anchors a surface to all
four edges of an output, and creates the `VkSurfaceKHR` through
`VK_KHR_wayland_surface`. `XMS.bin --layer-shell` selects it.

**Three things were expected to be hard and were not.**

- *Sizing.* Anchor to all four edges, `set_size(0, 0)`, and the compositor
  configures you to the whole output — no querying modes, no race with a
  resolution change. Correct at 2560x1440 and at 1920x1080 without special
  casing.
- *Transparency.* Vulkan reported `supportedCompositeAlpha: { Opaque |
  PreMultiplied }` and `window.cppm` already prefers `PreMultiplied`. The
  `ingame_mode` clear colour that upstream wrote for a dimmed in-game look
  just... works, over live windows. No shader work, no render-pass change.
- *The seam.* `window.cppm` needed **no** changes at all in stage 2. Stage 1 was
  the whole cost.

**One thing was harder than expected, and it is a build detail.**
`wayland-scanner` copies protocol argument names verbatim into the generated C
header, and the layer-shell XML names one `namespace` — a C++ keyword, so the
generated header does not compile in a C++ translation unit. The vendored XML
carries a one-word rename to `namespace_`; argument names never go on the wire.
Also `xdg-shell` has to be generated even though nothing here uses it, because
`zwlr_layer_surface_v1::get_popup` references `xdg_popup` and the link fails
without its interface symbols.

**Deliberately reused rather than widened.** A closed layer surface pushes
`SDL_QUIT`; a reconfigure or a change of preferred buffer scale pushes
`SDL_WINDOWEVENT`, so the existing swapchain-recreation path handles resizes
with no new engine code. The seam stayed the same size it was in stage 1.

Verified by running, on the live Niri session:

```
Created 2560x1440 layer surface (namespace "openxmb") on the overlay layer of monitor "DP-1"
Using extensions: VK_KHR_get_physical_device_properties2, VK_KHR_surface, VK_KHR_wayland_surface
Swapchain of format B8G8R8A8Srgb, present mode Mailbox, extent 2560x1440 and 5 images (composite alpha: { Opaque | PreMultiplied })
59.80 FPS
```

- `niri msg layers` lists `Namespace: "openxmb"` on the **Overlay layer** —
  the compositor's own account of it, not a screenshot's.
- `grim` screenshots confirm it: opaque, the XMB covers Steam, Discord and the
  bar completely; with `--ingame`, the same windows show through a dimmed
  scrim with the crossbar over them.
- Both monitors, via `--layer-output DP-1` / `DP-2`, each configured to its own
  size.
- Clean exit on SIGTERM, and niri, brett-shell and Steam all still running
  afterwards.

No regressions: windowed SDL still reports `VK_KHR_xlib_surface` +
`FifoRelaxed` at 59.8 FPS, headless still renders 1548 frames and exits 0, and
`scripts/session-quit-safety-test.sh` still passes.

New: `scripts/m4-layer-shell-test.sh` re-runs all of this. It takes over a
monitor, so it is bounded — fixed duration, no keyboard grab by default,
`SIGTERM` to a single pid (never a group, per rule 7), and it fails if niri is
missing afterwards. `--dry-run` prints the plan first.

**Incidental cleanup: `output/` is no longer tracked.** Headless runs dump JPEGs
into it, and 33,170 of them had gone into git history since `47760ba` — 2.4 GiB
of pack for a directory that is pure build output. Untracked and ignored. The
history still carries the objects; that is a rewrite, and not one to do
casually on a repo with a remote.

**What M4 does *not* give us.** With `keyboard_interactivity: none` and no SDL
window, nothing can drive the XMB in layer-shell mode — the surface renders but
does not respond. That is by design (`PLAN.md §2`: overlay input is evdev), and
it is exactly what M5 builds. Nor does anything toggle the surface yet; it is
created at startup and lives for the process.

Next: M5 — overlay mode. The evdev input router, `EVIOCGRAB`, the control
socket, and map/unmap of this surface on Home/PS.

---

## 2026-08-11 — M4 stage 1: the surface_provider seam

**Status: M4 in progress.** The engine seam is in; the layer-shell provider
itself is stage 2.

M4 is split deliberately. Stage 1 introduces the seam and ports the existing SDL
path onto it with **no behaviour change**, which is cheap to verify because the
app must render identically. Stage 2 builds the native provider behind it. That
ordering means a broken layer-shell surface can never be confused with a broken
refactor.

**The seam is smaller than expected.** `window.cppm` is 1462 lines and looked
thoroughly welded to SDL, but the surface concern turned out to be exactly five
touch points: instance extensions, `VkSurfaceKHR` creation, drawable size,
window creation, and the software-present blit used by the no-swapchain
workaround. All five now sit behind `dreamrender::surface_provider`
(`AuroreEngine/src/surface_provider.cppm`, engine commit `8828a9b`), with
`sdl_surface_provider` as the default and `window::set_surface_provider` to swap
in another before `init()`.

`surface_provider` takes a `surface_config`, not a `window_config` — a surface
backend has no business knowing about frame pacing, sample counts or physical
device selection, and keeping them apart also avoids a circular partition
dependency.

**Input is deliberately not part of the seam.** SDL keeps pumping keyboard and
controller events. An overlay takes its input from evdev (`PLAN.md §2`), so
there is nothing to abstract yet; providers get a `pump()` hook for their own
display queue and that is enough for stage 2.

Verified:

- Windowed startup — the path the refactor actually touches — reports the same
  geometry from the same logic, the same extension set, and builds the same
  swapchain:
  ```
  Created window (1280x800 @ 1920:0) on monitor "DP-1 27""
  Using extensions: VK_KHR_get_physical_device_properties2, VK_KHR_surface, VK_KHR_xlib_surface
  Swapchain of format B8G8R8A8Srgb, present mode FifoRelaxed, extent 1280x800 and 4 images
  ```
- `scripts/session-quit-safety-test.sh` still passes, so the headless path and
  the supervisor are unaffected.

**Worth noting for stage 2:** SDL2 chose `VK_KHR_xlib_surface`, i.e. it is
running through XWayland rather than natively. That is a second, independent
reason the native provider is needed — not merely that SDL cannot create a
layer-shell surface, but that the current path is not even a Wayland client.

Two headless-only null guards were added along the way: `initWindow()` is
skipped entirely when headless, so `drawable_size()` and `present_software()`
would have dereferenced a provider that was never constructed.

Next: M4 stage 2 — the native Wayland/`wlr-layer-shell` provider.

---

## 2026-08-11 — M3 caveat closed: verified against real Steam

**Status: M3 genuinely done.** The open caveat — "not yet run against real
Steam" — is closed, this time without losing the session.

`scripts/m3-real-steam-test.sh` runs the shell against a sandboxed Steam *root*
holding one real appmanifest and a symlink to the real `common` directory, so
the Game column has exactly one entry (no fragile navigation through 57 games)
while the install directory still canonicalises to the real path. A `steam` shim
on `PATH` restores the real `HOME`, so the launch reaches the already-running
Steam client. It has two phases: `observe` launches and inspects `/proc` without
quitting, `full` does the whole round trip.

Test subject: **Crab Game** (1782210) — 524 MB, native Linux, launches in a
second.

**The assumption M3 rested on holds.** With the game up, four processes resolve
inside the install directory:

```
pid=204574  pgid=188988  via=cwd  reaper
pid=204575  pgid=188988  via=cwd  srt-bwrap
pid=204638  pgid=204638  via=cwd  pv-adverb
pid=204662  pgid=204638  via=exe  Crab Game.x86_64
```

Note this is a **pressure-vessel container** (`srt-bwrap`, SteamLinuxRuntime
soldier), not a bare process, and tracking still works: the game binary matches
on `exe`, and Steam's `reaper` matches on `cwd`.

**And it is direct proof of the incident.** `reaper` and `srt-bwrap` carry
**pgid 188988 — niri's pid**. The old `kill(-getpgid(pid), SIGTERM)` would have
killed the compositor here exactly as it did with Overwatch 2. The same shape,
reproduced with a different game.

Full round trip:

```
07:34:54  Games: launching Crab Game (steam)
07:34:54  Session: launched Crab Game, waiting for its process
07:34:55  Session: Crab Game is running as pid 204574     <- /proc scan, 1s later
07:35:44  Session: asking Crab Game to quit
07:35:44  Session: sent SIGTERM to 4 process(es) of Crab Game
07:35:45  Session: Crab Game exited
```

Afterwards: no game processes left, and niri (188988), brett-shell (189046) and
Steam (193697) all still running. Uptime unbroken.

Incidental finding: SIGTERM to the game binary alone is enough — `reaper`,
`srt-bwrap` and `pv-adverb` all exit on their own once the game does. Signalling
all four is harmless but not strictly necessary.

**Testing trap worth remembering.** The first `observe` run reported "game no
longer running" when it was still running. `~/.steam/steam` is a symlink to
`~/.local/share/Steam` and the kernel reports the *resolved* path in `/proc`, so
a `pgrep` against the unresolved path silently matches nothing. Any check
against `/proc` paths must `readlink -f` first. (`session.cpp` was already
correct here — it calls `weakly_canonical`.) Relatedly, `pgrep -f` matches the
checking shell's own command line; use `ps` on explicit pids to confirm.

Next: M4 — the Wayland layer-shell backend in AuroreEngine.

---

## 2026-08-11 — Incident: "Quit game" logged the whole desktop out

**Status: fixed, with a regression test.** M3's supervisor had a bug severe
enough to end the user's session, and it did.

**What happened.** M3 shipped with the caveat "not yet run against real Steam".
That run happened at 07:12 with Overwatch 2 (appid 2357570). Fifty-five seconds
later the niri session died and dropped to SDDM. It looked like the PC had
rebooted. It had not — `uptime` was unbroken since 2026-08-09 and there was no
panic, no OOM kill and no coredump for the compositor. The journal said plainly:

```
07:12:03  steam[183684]: Adding process 188119 for gameID 2357570
07:13:05  niri[14691]: quitting due to receiving signal SIGTERM
```

niri was *sent* SIGTERM. By us.

**Why.** `quit_current()` killed the game's process **group**:

```cpp
pid_t group = ::getpgid(current_status.pid);
::kill(-group, SIGTERM);
```

The assumption was that a game and its children occupy a private process group.
Under a systemd user session that is false. Everything the user manager starts
shares one process group and session id, and Steam — and therefore every game
Steam launches — inherits it. Measured on this machine:

```
PID     PPID    PGID     SID     COMMAND
188988  791     188988   188988  niri
189046  791     188988   188988  qs            (brett-shell)
189052  791     188988   188988  swaybg
189639  791     188988   188988  kitty
193697  193588  188988   188988  steam          <- same group as the compositor
194052  193697  188988   188988  steam-runtime-launcher
```

`getpgid(overwatch_pid)` returned **188988 — niri's own pgid**, so `kill(-188988,
SIGTERM)` hit the compositor, the bar, the wallpaper and every terminal. One
press of "Quit Overwatch 2" logged the user out.

**The fix.** Do not signal process groups at all. `quit_current()` now collects
*every* process whose `exe` or `cwd` resolves inside the game's install
directory and SIGTERMs them individually. That set is exactly the game by
construction — no compositor has its executable under `steamapps/common`. A
second guard refuses to signal pid 1, ourselves, or any of our own ancestors
(walked via `/proc/<pid>/stat`), so the terminal and compositor that started the
shell can never be targets even if the directory match were somehow wrong.

`find_process_in` is now a thin wrapper over a shared `collect_processes_in`, so
polling and quitting agree on what counts as "part of the game".

**Regression test: `scripts/session-quit-safety-test.sh`.** It rebuilds the
dangerous shape in a sandbox — a process group holding a *bystander* (cwd
outside the install dir, standing in for niri) and a *game* (cwd inside it) —
then drives the real binary headless through launch and quit and asserts the
game died and the bystander did not. The test was checked against the old code
before being trusted:

| binary | game | bystander | verdict |
| --- | --- | --- | --- |
| old group-kill | dead | **dead** | FAIL — reproduces the logout |
| fixed | dead | alive | PASS |

Also folded in from the same session, unrelated to the incident:

- `find_process_in` matched on a bare string prefix, so `.../common/Overwatch`
  would claim a process belonging to `.../common/Overwatch 2`. Matching now
  stops at a path separator.
- `fetch_steam_art` treated *any* curl failure as "this game has no art" and
  wrote a permanent marker file. A timeout or an offline moment cost a game its
  cover forever. Only curl's exit 22 (a real HTTP error under `--fail`) marks
  art as missing now.
- `main_menu` dereferenced `menus[selected]` without checking for an empty
  crossbar, turning a total layout failure into a crash.
- `session::poll()` moved from `games_menu::tick` to `main_menu::render`.
  `tick()` only runs for the *selected* column, so browsing away from Game
  stopped the supervisor tracking the running game.

**Known gap, deliberately not closed here.** Quit sends SIGTERM and never
escalates. A game that ignores it keeps running; the "Quit" row stays up so the
user can press again. Whether to follow with SIGKILL after a timeout is an M5
decision, not a bugfix.

**Still not run against real Steam.** The M3 caveat stands, and after this it
stands for a better reason: the next real-game test should be done from a TTY or
a nested compositor, not from the live desktop session.

---

## 2026-08-11 — M3 complete: launching and the game supervisor

**Status: M3 done**, with one caveat recorded at the bottom.

New `openxmb.session` module (`src/session.cppm` + `src/session.cpp`): a small
state machine, `idle → starting → running → idle`.

- **Launch** double-forks and `setsid`s, so the game is never a child of the
  shell — no zombies, and signalling one never signals the other. Environment is
  injected on the way through, currently `SDL_JOYSTICK_HIDAPI=0` (forces SDL
  games onto evdev so M5's `EVIOCGRAB` can actually take the pad away) and
  `OPENXMB_LAUNCHED=1`.
- **Tracking works by scanning `/proc`,** not by watching the spawned pid. This
  is the crux: `steam -applaunch` hands off to the already-running Steam client
  and exits immediately, so the pid we spawn is worthless. Instead we look for a
  process whose `exe` or `cwd` resolves inside the game's install directory,
  which is the reliable link between a library entry and a real process.
  Rate-limited to one scan a second.
- **Exit detection** tolerates a launcher swapping one process for another under
  the same install directory (Proton does this), only declaring the game over
  when nothing under the directory is left. Gives up after 180s if the game
  never appears.
- **Quit** signals the process group, asking the kernel for the pgid via
  `getpgid` rather than assuming `pid == pgid` — the process found by scanning
  `/proc` is usually not the group leader.

In the UI, a **"Quit &lt;title&gt;" row appears at the top of the Game column**
while a game runs (PS3 behaviour: quitting is always one press away), showing
"Starting …" during the launch window. `games_menu::tick` polls the supervisor
and rebuilds the column when the running game changes.

Verified end to end with a sandboxed Steam rather than a real one: a fake
`$HOME` containing a synthetic `libraryfolders.vdf` + `appmanifest_999999.acf`,
and a stub `steam` on `PATH` that `cd`s into the install dir and execs a
long-lived process — exactly the re-parenting shape a real game has. The log
shows the whole lifecycle:

```
Library: found 1 Steam game(s) across 1 librar(y/ies)
Games: launching Fake Game (steam)
Session: launched Fake Game, waiting for its process
Session: Fake Game is running as pid 183337     <- found by /proc scan, not the spawned pid
Session: asking Fake Game (pid 183337) to quit  <- triggered from the XMB
Session: Fake Game exited
```

and no stray processes left behind. A separate run confirmed the "Quit Fake
Game" row renders at the top of the column while running.

**Caveat — not yet run against real Steam.** Launching an actual 45GB title
takes over the display and was not something to do unattended. The stub
exercises every line of the real path (real scan → real launch args → real
detached spawn → real `/proc` tracking → real signal), but the one thing it
cannot prove is that Steam's own process layout matches the assumption that the
game's `exe`/`cwd` sits under `steamapps/common/<installdir>`. Worth one manual
run of a small game.

Also fixed a testing-harness bug worth remembering: `pkill -f "sleep 120"`
matched the driver shell itself, because the pattern appeared inside its own
command line. Use `pkill -x -f` for exact matches when scripting these tests.

Next: M4 — the Wayland layer-shell backend in AuroreEngine.

---

## 2026-08-11 — M2 complete: game library service

**Status: M2 done.** 57 games in one column with real cover art.

New `openxmb.library` module (`src/library.cppm` + `src/library.cpp`):
- A tolerant **text VDF parser** for `libraryfolders.vdf` and `appmanifest_*.acf`.
  Keys are lower-cased on the way in because Valve mixes case (`appid` but
  `LastPlayed`), and a malformed file returns what it parsed instead of throwing.
- **Steam scanner** across every library folder. Filters out Proton, the Steam
  Linux Runtimes and Steamworks redistributables, and skips anything without
  `StateFlags & 4` (fully installed) so half-downloaded games don't appear.
- **Lutris scanner** via `lutris --list-games --json`. Chosen over reading
  `pga.db` directly: no SQLite dependency, and it already resolves cover paths.
- Cache at `~/.cache/openxmb/library.json`, written atomically (temp + rename).

New `games_menu` column type (`type: "games"` in `layout.json`). It shows the
cached library instantly, rescans on a background thread, and swaps results in
via a new `menu::tick()` virtual that `main_menu::render` calls once a frame for
the selected column. Default sort is **recently played first** (from the ACF's
`LastPlayed`), which a plain `.desktop` scan cannot do; `"category":
"alphabetical"` switches it. Options button rescans.

Two real bugs found by running it:
1. **Duplicate games.** First scan reported 87 Steam games. `~/.steam/steam` is a
   symlink to `~/.local/share/Steam` and `libraryfolders.vdf` names the latter,
   so the same `steamapps` was scanned under two names. Fixed by canonicalising
   library paths (`weakly_canonical`) before de-duplication. Now 53 Steam + 4
   Lutris = 57, all unique.
2. **Missing cover art.** Only 21 of 45 installed games had any local art —
   Steam only populates `appcache/librarycache` for games it has actually
   displayed. Fixed with a keyless fallback to the public store CDN
   (`cdn.cloudflare.steamstatic.com/steam/apps/<appid>/library_600x900.jpg`),
   cached forever in `~/.cache/openxmb/art/`, with a `.missing` marker so a game
   with genuinely no art costs one request ever. `OPENXMB_NO_ART_DOWNLOAD=1`
   keeps the scan strictly offline. Cover coverage went **21/45 → 50/57**.

Verified by running: the Game column renders portrait box art, ordered
Deadlock / Overwatch / Black Ops / Space Marine 2 / MechWarrior Online …, i.e.
genuinely by last-played.

**Heroic is deliberately not scanned.** Its config directory exists but every
store is empty (no `gog_store/installed.json`, no legendary or nile installs;
one junk sideload entry titled "Title"). Writing a scanner for a source with
nothing in it is speculative work — it goes in when there is something to find.
`PLAN.md §3 S2` still lists it.

Next: M3 — launching and the game supervisor.

---

## 2026-08-11 — M1 complete: data-driven menu layout

**Status: M1 done.** Columns now come from JSON and hot-reload.

New `openxmb.layout` module (`src/layout.cppm` + `src/layout.cpp`) parses a
`layout.json` into a list of `column_spec`. `main_menu::preload` no longer
hardcodes the ten columns; it calls `layout::load()` and runs each spec through
`main_menu::make_column`, a registry keyed on `type`
(`users` / `settings` / `files` / `applications` / `placeholder`).

Adding a *new kind* of column is still C++ — deliberate, this is a schema and
not a plugin system (`PLAN.md §4 M1`). Adding, removing, reordering, renaming
and re-pointing columns is pure JSON.

Resolution order: `$OPENXMB_LAYOUT` → `~/.config/openxmb/layout.json` →
`<asset dir>/layout.json` → compiled-in default.

Hot-reload: `main_menu::render` polls the file's mtime once a second and
rebuilds on change. Rebuilding tears down submenu state first — `current_submenu`
and `submenu_stack` are raw pointers into `menus`, so replacing the vector
without clearing them would dangle. The highlighted column is preserved **by
id**, not index, so inserting a column on the left doesn't move your selection.

Verified by running, not by inspection:
- Stock file loads: *"Loaded layout from …/layout.json with 10 column(s)"*.
- Hot-reload: overwrote `layout.json` mid-run with a 5-column layout →
  *"Layout file changed, rebuilding the crossbar"* → 5 columns, shell kept
  running, selection preserved.
- Reorder + rename + filter: a layout putting `game` first with
  `"name": "GAMES"` renders as GAMES in first position with the Steam titles
  still correctly filtered by the `Game` desktop category.
- Malformed JSON: a deliberately broken file logs the parse error and falls back
  to the built-in layout instead of failing to boot. A bad layout can never
  brick the shell.

Also: `layout.json` is staged into the dev build tree and the install tree
alongside the other shell assets.

Next: M2 — the game library service.

---

## 2026-08-11 — M0 complete: builds and runs on CachyOS + Niri

**Status: M0 done.** The XMB is on screen at 60 FPS.

Every M0 risk either cleared or was never real:
- **Built clean on the first attempt.** FFmpeg 9.0 (libavutil 61 / libswscale 10)
  did *not* break the video player, which was the predicted first casualty.
  One warning only (`nodiscard` on `std::vformat` in `config.cpp:211`).
- **Korthos `low_latency` implicit Vulkan layer is harmless here.** Real
  swapchain, real window, no crash. Do not chase this ghost again.
- **Disk:** reclaimed 11.5 GiB from the pacman cache (`paccache -rk1` +
  `-ruk0`); root went 32G → 44G free. `/satassd` has 429G free if a build tree
  ever needs to move.
- Installed `sdl2_mixer` (hard `find_package` requirement) and
  `wayland-protocols` (needed for the M4 layer-shell backend).

Verified by running:
- Headless render of 20 frames → correct XMB with wave background, columns and
  the settings/users menus.
- Windowed on Niri for 12s → **59.8 FPS**, rock steady. Note it sits at 60 on a
  165 Hz display despite `max-fps: 100`; present-mode selection is worth a look
  in M7, not now.
- Scripted navigation (see harness below) → columns and rows traverse correctly.

Changes made:
- `CMakePresets.json`: `default` now pins `clang`/`clang++` and
  `DREAMRENDER_LOCAL=$env{HOME}/Projects/AuroreEngine`, so
  `cmake --preset dev && cmake --build --preset dev` works with no extra flags
  and builds against our engine fork. Windows presets deleted.
- `.github/workflows/ci.yml` deleted. It was an Ubuntu + macOS-14 matrix; on a
  private repo it burns Actions minutes, and it could never pass now that the
  build wants a local engine checkout.

**Testing harness discovered — use this from now on.** AuroreEngine's headless
mode reads commands on stdin (`window.cppm:1364`), including
`keyboard down|up <scancode> <sym> <mod>`. Combined with
`DREAMRENDER_HEADLESS_OUTPUT_DIR` this drives the real UI and dumps frames as
JPEGs, so navigation can be tested without taking over the display:

```sh
cd build/dev
export XMB_ASSET_DIR=$PWD/share/shell XMB_LOCALE_DIR=$PWD/locales
{ sleep 3; echo "keyboard down 79 1073741903 0"; echo "keyboard up 79 1073741903 0"; \
  sleep 2; echo quit; } | \
  DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./XMS.bin
```

**Unexpected finding that affects M2:** the Game column is *already* populated —
`applications_menu` scans `.desktop` files and Steam writes one per installed
game, so ~45 titles list by name today. What is missing is what actually
matters: cover art (entries render with blank icons), the non-`.desktop` sources
(Heroic, Lutris, ROMs), and any notion of launching-and-tracking. M2's scope is
unchanged, but the starting point is better than assumed.

Next: M1 — data-driven menu layout.

---

## 2026-08-11 — Fork, research, plan

**Status: M0 not started.** Nothing has been built yet.

Done:
- Forked `phenom64/OpenXMB` → `BeLikeBrett/OpenXMB` (private) at `84f153f`,
  cloned to `~/Projects/OpenXMB` with `upstream` remote retained.
- Forked `phenom64/AuroreEngine` → `BeLikeBrett/AuroreEngine` (private) at
  `a55db74`, cloned to `~/Projects/AuroreEngine`. That SHA is exactly what
  upstream OpenXMB pins, so the two forks are in sync at fork time.
- Surveyed upstream: 52 commits, ~11.8k lines, C++23 modules, Vulkan + SDL2,
  last activity 2026-05-27. Read upstream's own roadmap (`milestones.txt`) and
  assessed it — see `docs/RESEARCH.md §3` for where we keep and where we depart.
- Evaluated four in-game-overlay architectures and chose wlr-layer-shell over
  gamescope atoms, Vulkan-layer injection, and writing a nested compositor.
  Rationale and rejections in `docs/RESEARCH.md §4`.
- Verified locally, by running it rather than assuming:
  - C++23 named modules build and run under **both** clang 22.1.8 and gcc 16.1.1
    with CMake 4.4.2 + Ninja. The scariest toolchain risk is not a risk.
  - Vulkan 1.4.354 on AMD RX 7800 XT (RADV NAVI32).
  - `GAMESCOPE_EXTERNAL_OVERLAY` really does exist in the installed gamescope
    3.16.23 — evaluated and rejected anyway.
  - User is in the `input` group, so evdev + `EVIOCGRAB` need no root, no udev
    rule, no setuid. This is what makes the gamepad-isolation design viable.
  - Steam artwork is all local at
    `~/.steam/steam/appcache/librarycache/<appid>/` in the newer per-appid
    directory layout — 45 installed titles, no network needed for covers.
- Wrote `PLAN.md`, `CLAUDE.md`, `FORK.md`, `docs/RESEARCH.md`.

Decisions taken (see `PLAN.md §2`): Niri client only, no custom session;
layer-shell overlay; games are never paused; `EVIOCGRAB` + `SDL_JOYSTICK_HIDAPI=0`
for pad isolation; disc media cut; music, libretro and CEF kept with CEF last.

Open risks carried into M0:
- Root filesystem at 99% (32G free) — top practical risk.
- `sdl2_mixer` is not installed and `find_package` requires it; needs
  `sudo pacman -S sdl2_mixer`.
- FFmpeg 9.0 here vs upstream's Ubuntu 24.04 target — expected first build break
  in the video player.
- Korthos `low_latency` implicit Vulkan layer is enabled system-wide on this box
  and has broken other Vulkan clients before. Smoke-test early so its failures
  are not misdiagnosed as ours.

Next: M0 — install `sdl2_mixer`, build, fix breakage, get the XMB on screen.

## 2026-08-16 — day-cycle background: 16 segments, picked by the clock

The background is now a **set of segments covering a console day**, not a single
looping take. `background-video` may point at a directory; a file still behaves
exactly as before.

`~/Videos/xmb-day6` holds 16 segments of 17 min, one per 1.5 console hours,
3840x2160 AV1 at 60 fps, full range, 45 GB. They come from the culling fork
(`~/Projects/rpcs3-xmb-fork`), so they are the **whole console frame** with the
shell culled at draw time — no icons, and no crop to hide them.

**What changed** in `render/components/video_background.cppm`:

- The constructor scans a directory for `seg-NN-hHH.HH.*`, reads the console
  hour out of each name, and sorts by it.
- Playback starts at the segment covering the current local time — the latest
  hour at or before now, wrapping to the last segment before the first one's
  hour.
- End of file advances to the next segment instead of rewinding, wrapping at
  midnight. `open_input()` only builds the slot queue on the first open, since
  re-pushing the free list would hand out duplicate slots, and it refuses a
  segment whose frame size differs from the first.

**Config.** `background-video-rect` stays `[0,0,1,1]`: the segments are 16:9 of
the entire console output and both monitors are 16:9, so the frame maps
edge-to-edge with no crop and no distortion. `background-video-sharpness` went
1.0 → **0.0** — the old source was a 1440p crop being upscaled and wanted
sharpening; these are 4K downscaled to the panel, already sharper than the
screen, and sharpening on top only rings.

**Verified by running it**, not by compiling:

- Real set: "16 segments, starting at console hour 16.50 for local 17.70",
  loading `seg-11-h16.50.mkv` at 3840x2160.
- Advance and wrap were proven against three 8 s stand-ins, because waiting
  17 min per transition is not a test: 12.00 → 22.50 → 00.00 → 12.00, each
  exactly on the clip boundary.

**Note for later:** the live config is `~/.config/openxmb/config.json`. The
repo's `config.json` is a template and editing it changes nothing at runtime —
that cost a debugging cycle here. Backup at `config.json.bak-presegments`.

### Background Type: the labels were the wrong way round

`Settings > Theme Settings > Background Type` offered "Original (PS3)" for the
video background and "Classic" for the procedural shader. That was backwards in
a way that mattered: the recording we ship is the console's **Classic** theme —
the same waves as Original, minus its sparkle particles — so picking "Classic"
handed you the shader while the Classic footage sat behind a label reading
"Original".

The list is now a single honest entry, `{"video", "Classic"}`. Original is not
offered because there is no Original capture to point it at. The `wave`
background type is untouched and still settable from the config; it is only kept
out of this menu. Restore both entries when Original footage exists.

### Sign In art from firmware, and a Discord-branded network column

`tools/ps3-assets/gim2png.py` decoded two textures out of the firmware RCO dump
at `/satassd/rpcs3-xmb/rco-work/dump` — nothing here is drawn by hand:

- `explore_category_psn/tex_Sign_In` (178x178, DXT5) → `icon_psn_signin.png`.
  The dark disc carrying the four face-button glyphs. The PSN column's Sign In
  row had no icon and a comment saying this texture "is not among the extracted
  assets"; it is now, so the row wears it. Sign Out reuses it, there being no
  separate Sign Out disc in the firmware.
- `explore_category_psn/tex_Signing_In` → `icon_psn_signing_in.png`, kept for
  the in-progress state.

`icon_category_psn.png` is now the same blue sphere with the Discord mark in
place of Sony's. The sphere is **the original texture**, not a redraw: the PS
mark was isolated by saturation (the sphere is strongly blue, B-R ~190; the mark
is near-white, B-R < 120) and removed by diffusion inpainting, which
reconstructs the shading underneath while leaving the rim and the top gloss
untouched. An earlier luma-based mask was rejected because it also caught the
gloss crescent. The Discord mark is lifted from the installed client's own
`discord.png`, scaled to the footprint Sony's mark occupied and composited at
the sphere's centre. Original kept at `/tmp/icon_category_psn.png.orig`.

The column is labelled "Discord™Network" (`main_menu.cpp`), matching how the
console sets "PlayStation™Network".

### Icon revision, and a stale-binary trap

The first Discord sphere was too small and soft, and its TM was invisible. Redone
at **256x256**: the sphere upscales losslessly (it is a smooth gradient) and the
Discord mark now comes off its 256 px source near-native instead of being crushed
into 52 px. The mark went from 61% of the sphere's diameter to ~69%, and the TM
is rendered large enough to actually read. Category icons are drawn at a computed
`icon_size` rather than at native pixels, and the set already contained a 178x178,
so the larger asset sharpens without changing layout.

**The trap:** the shell had been left running from a binary built *before* the
Sign In wiring, so the icon looked like it had not been added at all. Check
`ps -eo lstart` against the binary's mtime before concluding a change did not
work. Also note `~/.local/bin/openxmb` is the only reliable way to start it —
launching `build/dev/XMS.bin` directly resolves assets to `<exe>/../share`, which
does not exist in the build tree, and every icon silently becomes a transparent
fallback.

Still to confirm by eye: the TM in the column label. The string is a plain
literal (no gettext), and both shipped fonts carry U+2122 and render it
(Play-Regular advance 25.1, SCE-PS3-RD-R-LATIN2 31.6 at 40 px), so the glyph
should reach the screen.

**assets/ps3 is gitignored**, so neither the extracted Sign In art nor the
Discord sphere can be committed. `tools/ps3-assets/gim2png.py` regenerates the
firmware icons and `tools/ps3-assets/make-discord-sphere.py` rebuilds the
sphere; the latter was checked to reproduce the installed icon byte for byte
from the pristine console asset. Re-run both after `fetch-ps3-assets.sh`.

### Why the trademark sign was missing from the column label

Not a font problem and not an encoding problem: the string is a plain literal
and both shipped fonts carry U+2122 and render it. The font atlas is built over
**0x20..0x1ff** (`font_render->preload(..., 0x20, 0x1ff)` in shell.cpp), and
`renderText` skips any glyph it cannot find in the atlas -- `if(it ==
hbGlyphs.end()) { continue; }`, with no tofu box, so the character just is not
drawn. U+2122 sits far outside that range.

The engine already has `stage_glyphs()` for exactly this and nothing in the
shell was calling it. It is now called once per frame in the upload phase, which
is where it belongs: staging is a buffer-to-image copy and cannot happen inside
a render pass. Repeating it is cheap, since it computes what is missing and
returns immediately once the atlas holds it.

This affected "PlayStation(TM)Network" too, so the trademark sign had never been
drawn in this shell.

# PROGRESS

Append-only log. Newest entry at the top. One entry per milestone and per
session that changed code. `ROADMAP.md` says what we intend; this says what
happened.

---

## 2026-12-27 — games that start, and Quit Game as on the console

- **Fixed: games with gamescope or ScopeBuddy in their launch options failed** with "Creating
  swapchain for non-Gamescope swapchain". Their gamescope is left out in here, the other options
  stay (`scripts/inside/gamescope`, `docs/STAGE.md`).
- **A game set to a Proton that is not installed any more says so.** Steam started it without one.
- **The disc turns into the game's tile** along with the backdrop, after two seconds. It has no
  "Format Disc" line, and its game is not in the list a second time.
- **"Starting …" is gone** from the column. **Quit Game** has Sony's icon, the title under it, and
  the console's place: after the store, before the disc. Quitting goes to black and comes back to
  the column by itself; before, the XMB stayed open over nothing.
- The game behind the XMB is much darker, and it says how to go back. Choosing another game asks to
  quit the first; choosing the one that runs goes back to it.
- **Folders under the cursor are smaller**: 0.117 of the screen, off films of real consoles, not
  0.166. The rows of Photo, Music and Video keep their names and second lines.
- Closing the shell's window from outside ended in a crash report. It just ends now.

Tests: `tests/steam-test.py` has parts for the launch options, a missing Proton, a second game and a
window closed from outside; all with a pretend Steam. `tests/disc-test.py` for the disc.

## 2026-12-27 — it opens again, and leaves Steam alone

- **Fixed: from the app menu nothing opened.** The launcher asks the shell for the size of the
  screen, and with friends connected a log line came after the answer. `--screen` now says the size
  and nothing else, and it is the largest screen's, not the first one's.
- If gamescope will not start, the shell opens without it. What a start from the app menu says is
  kept in `~/.local/state/xmb-phoenix/shell.log`.
- **Steam no longer starts along with the shell**, only for a Steam game or the store. The setting
  for it is gone.

Test: `tests/steam-test.py` starts as the app menu does, with friends connected.

## 2026-12-27 — everything inside, a player that listens, and a disc that is one

**One screen** (`docs/STAGE.md`). The shell now runs in its own gamescope and is the parent of what
it starts: the store, Steam's windows and games open inside it after a moment of black, and the PS
button brings the XMB up over any of them, the store too. Before, the store was a second window on
the desktop beside the shell. Steam Store is in the Game column, and still under PlayStation
Network. The code for asking niri and Sway about windows is gone.

**Media player**, written again (`src/playback.cpp`, `media_player.cppm`, `docs/MEDIA.md`). One line
and no modes, the same for videos and music: ← → jump, held they run, so does the right stick, and
the line can be dragged with the mouse. The line and the film no longer disagree: it used to follow
the decoder, so it lagged a press and then jumped. Gone: fast forward at four speeds, Scene Search,
the control panel. 1440p at 60 plays without a late picture.

**The disc stays a disc.** It lies in its own row above the games and starts the game; rested on, it
brings up the backdrop. It no longer turns or changes into the game's picture, and is the size of
the console's.

**Sizes in Photo, Music and Video.** Pictures were squeezed into a square, so a video was barely half
as tall as it should be, and in an opened folder the chosen one did not grow. Folders were too
small too. Now read off Sony's guide.

**Fixed:** a window resize at the wrong moment ended the shell (`ErrorOutOfDateKHR`).

Tests: `steam-test.py` (rewritten: the real launcher and gamescope, a pretend Steam),
`player-test.py` (new), `disc-test.py`. Not yet seen: the real Steam and a real controller in there,
and what gamescope costs a game in latency.

## 2026-12-27 — Steam behind the shell, and a store

`docs/STEAM.md` has all of it.

- **Steam runs out of sight** and leaves the controllers alone. Its "Launching" window stays
  behind the shell; a question comes to the front, with the controller as a mouse.
- **Steam Store** under PlayStation Network: Big Picture on the shop front, worked with the
  controller through Steam's own keyboard table. The PS button comes back.
- **The shell starts its own overlay.** Before, the PS button did nothing in a game unless a
  service had been installed. It knows what was started, and which window is in front.
- **Use Controller as Mouse**, for a game's launcher: △ on the "Quit" row.
- **Fixed:** quitting a game from the overlay left nothing with the focus.

Compared with OpenXMB's in-game XMB, which draws the same layer surface but has nothing on Linux
that takes the controller from the game; nothing to take over there.

Test: `tests/steam-test.py`, with a pretend Steam. Not yet seen with the real one.

## 2026-12-27 — game discs

Choosing a game no longer starts it: its disc goes in, the way webMAN does it on a modified
console. The disc turns at the top of the column for 1.6 s, becomes the game with its backdrop,
and ✕ there starts it. △ is "Remove Disc". It stays in until another one goes in, restarts
included. Settings > Game Settings > Game Discs switches it off.

The disc is the firmware's own Blu-ray one (`item_tex_disc_bd`), "Remove Disc" its words, and the
line under the name follows its "PlayStation®2 Format Disc". That it turns, and for how long,
is ours. Test: `tests/disc-test.py`.

## 2026-12-27 — photos, music and videos

**Pictures of what is in it** (`src/media_art.cpp`, `docs/MEDIA.md`). A video shows a frame of
itself, a song its cover, and a folder the console's own folder with one of its pictures laid
in the window. Under the name: how many are inside, how long it is, when it was taken. They are
made on their own threads, kept, and loaded only near the cursor; before, a folder of three
thousand photos loaded all of them.

**Lists.** "2" comes before "10", folders come first, and □ is a plain list of orders. Photos and
videos start with the newest. L1 and R1 go eight rows at a time, START plays a slideshow, △ has
Information (a page, like the console's) and Delete (to the trash). Coming back from a viewer,
the list is on what was shown last.

**Photo viewer.** ↓ opens a strip of small pictures to leaf through; ✕ looks closer, and then the
four directions move around. The console's information bar shows for a moment on each photo.

**Video player.** The console's: control panel, fast forward and reverse at its four speeds,
Scene Search, Instant Replay and Advance, nine volume levels, screen modes, Change Icon. It goes
on where a video was left, and L1 and R1 go to the next one.

**Fixed.** An empty or unreadable text file took the whole shell down.

## 2026-12-27 — Discord friends, through the app

**The helper no longer signs in.** Discord's firewall refused it (403, code 1020), whatever it
did. A Vencord plugin inside the real app hands over friends, statuses and messages now
(`tools/discord-friends/vencord`, `docs/DISCORD-CLIENT.md`). No token, no library.

**More accurate.** Only games, streams and competitions count as In Game; music and films used
to. A game counts before its launcher. "Last sign-in" is stamped when somebody leaves. Mentions,
emoji, calls and photos in messages are words instead of codes. Reading a message in the shell
marks it read in Discord.

**The shell says what is wrong** when Discord runs without the plugin or the helper is missing.


## 2026-12-25 — settings that do something

**New.** Sound output, input and volume; Wi-Fi on and off, joining, forgetting and hidden
networks; Bluetooth; time zone and automatic time. They use pactl, nmcli, bluetoothctl and
timedatectl (`src/system.cpp`), always on a thread. A Wi-Fi key goes in through standard
input, never on a command line.

**The network pages** have the console's own structure and wording, and are quicker: what the
computer already knows is listed at once and new networks join below it, a wrong key goes back
to the keyboard with what was typed, and a finished connection offers the test.

**Editing a connection** is one page, where the console asks a question a screen: IP address,
DNS, MTU, connecting by itself. Manual starts out with what automatic came up with. It can be
done before joining, too. If a connection cannot be made with the new settings, the old ones
go back. ✕ on the status list edits the connection in use, wired or not.

**Internet Connection Test** measures for real: ping, download and upload against
the nearest public LibreSpeed server (six seconds each way, six connections). If that one refuses,
the next is used, and Cloudflare's last: that was the only one at first, and it turns an address
away for an hour after a few tests. Then the NAT type with STUN, and
UPnP. Upload counts what the other side confirmed, not what was handed to the system.

**The clock.** Date Format and Time Format are two rows, as on the console, and every choice shows
the time it is now. The clock follows a changed time zone at once; it used to need a restart.

**A side panel over a page** (what can be done with a network) had the page's text showing
through it. The page now steps back.

**The mouse pointer** starts out hidden, shows while the mouse is used, and goes after two seconds.

**An icon of its own** (`assets/icon/xmb-phoenix.svg`), a phoenix out of the wave's ribbons.

**Starting up** is a stage of its own. It used to be a black picture over a menu that already
took buttons. Now the menu loads under the black, the black waits for it, and nothing
reacts until it has lifted. It runs on its own clock, so a slow frame no longer skips part
of it.

**Background detail.** The wave was already drawn at the screen's own resolution. High, the new
default, draws the ribbon at twice that and averages, which smooths the edges of folds.
0.30 ms a frame instead of 0.24 on an RX 7800 XT at 1440p.

**Checked:** `tests/settings-test.py` (pretend tools and a pretend Internet of a known speed:
40.0 of 40 and 19.5 of 20 Mbps) and `tests/startup-test.py`, both seen to fail with broken
code; one real connection test; the status list against a real 6 GHz network, which found two wrong
fields (link speed and MAC address: the pretend `nmcli` was tidier than the real one, and now
answers the same). Not checked: a real Bluetooth device, and joining or editing a real network
from the shell. Not there yet: networks that want a user name (802.1X).

## 2026-12-25 — the live wave

The background is drawn now, not played back. OpenXMB's model of the console's wave
(`src/render/wave`, `shaders/console_*`), with a renderer rewritten for our engine.
Themes are Original (sparkles) and Classic (none); the custom colour works with both.
Old settings `spline` and `wave` still load.

**Improved:** the time of day. Fitted to the recording of a whole console day, the sky
went from 20.7 to 2.1 of 255 away on average. Sparkles are smooth above 60 fps. Numbers
and method in `WAVE.md`.

**The options panel** over a game: a long title now stops at its edge, and the art behind
it is dimmed so the options can be read.

**Gone:** the two older waves and their shaders, `wave-color`, `spline-gradient-style`.

**Checked:** `tests/wave-test.py` (new) passes, and fails when given the wrong month.
Not checked: the sparkles against a real console.

## 2026-12-24, night — XMB Phoenix

The project has its own name and is one repository: the engine moved into `engine/`,
with its history. `CREDITS.md` says where everything came from.

**Gone:** Windows and macOS code, discs, the AppImage updater, vcpkg, the old
background and particle renderers, the debug layer, the libretro stub. The build file
is new and short. Environment variables start with `PHOENIX_`; settings live in
`~/.config/xmb-phoenix`.

**Moved:** tests to `tests/` (`tests/run-all.sh` runs the nine that need no desktop,
in about 75 seconds), research notes to `docs/research/`, the default columns to
`assets/layout.json`. The console's icons and sounds are now part of the repository.

**New:** `friend-colours.json` pins a Friend's colour outside the code.
`scripts/take-screenshots.py` takes the README's pictures with stand-in friends.

All nine tests pass after the change. Not tried on the real desktop.

**Seen in the pictures, still open:** with △ open over a game, a long title runs under
the menu's text, and the menu is hard to read over bright artwork (Half-Life 2).

---

## 2026-12-24, evening — Movement, Game column, photos, browser, keyboard

Off-screen again: nothing here has been tried on the real desktop, with a real
DualSense or with a real game. Not committed.

**Movement.** Opening settings, folders and messages now follows the console's own
curve, read frame by frame: `docs/ANIMATIONS.md`. The old timings came from a wrong
reading of our own notes. The wave goes soft behind submenus and △ menus, folders
are real levels, windows arrive and leave as the console's do.

**Game column.** Tiles, backdrops, folder and plate redone against the captures; a
game starts through black (`game_boot`). `docs/DIGITAL-GAMES.md` §20.

**Photos.** New viewer with Sony's control panel: fades, zoom, rotate, slideshow,
information, wallpaper, delete to the trash. Phone photos stand upright, here and as
thumbnails. `docs/MEDIA.md`.

**Internet Browser.** Chromium in a process of its own under the console's bar,
menu and pointer. `docs/BROWSER.md`.

**Keyboard.** The field grows to five lines; copy and paste; a real keyboard types
straight into it; an address is selected when opened, so typing replaces it. The two
black lines beside the field were the texture's far edge wrapping round.

**Art.** The Messages icons are drawn again, sharp
(`tools/ps3-assets/draw-message-icons.py`, `--restore` undoes it). The decoder still
shifted 600 textures by 4 px: every button glyph sat off-centre
(`docs/PS3-XMB-REFERENCE.md` §7.5o). `fetch-ps3-assets.sh` no longer deletes the
set in use, which a fresh fetch does **not** reproduce: it is moved aside.

**Albums.** Emptying an album's name now takes the title out, and the album goes with
its last title. Done from inside the folder it used to change another title and crash
the shell a second later: the row number was looked up in the wrong list, and the open
folder was replaced under the menu drawing it. `scripts/album-test.py` fails on the
build before and passes now, also with memory checks. △ on a folder no longer offers
Information, which belonged to some other title.

**Background video** is decoded by the graphics card (VAAPI), with software as the
fallback: about 1.6 processor cores less, and the same picture bit for bit.
`OPENXMB_VIDEO_SOFTWARE=1` forces the old way.

**Memory checks.** `cmake --preset asan` (`docs/TESTING.md`). A walk through every
column found no fault.

**Test hygiene.** A test that uses the real library can start a real game: one opened
Deadlock. Put a `steam` that does nothing first in `PATH`.

**Questions over a photo** used to appear on a plain colour, because the photo tells
the shell not to draw the wave. The photo now stays, darkened.

**Still open:** as below, except the phone photos. Also: uploads in the browser; the
clipboard while the overlay is over a game; frame times have not been measured, and
the copy in daily use is a Debug build.

---

## 2026-12-24 — In-game overlay, a real media player, and a pile of faults

First session since August. Nothing here has been used on the real desktop yet;
everything below was seen working off-screen, by the tests named.

**Build.** clang 23.1.7 crashes on the engine's `phase.cppm`. The preset now pins
clang 22 *and* its dependency scanner; mixing the two breaks the scan.

**Overlay (M5).** `openxmb --overlay` waits hidden, with no surface and no
measurable CPU use. A tap of the PS button (or `openxmb ctl toggle`) fades the
XMB in over whatever is on screen and takes the pad. Before the grab, the game is
sent "everything released", so a held stick does not stay held. It opens on the
running game's Quit row even if the XMB did not start the game
(`session::adopt`). PS, or ○ at the top level, goes back; the game gets the pad
once every button is up. `scripts/install-overlay-service.sh` keeps it running.
`scripts/m5-overlay-test.py` covers all of it and caught two bugs on the way.

**Media.** The old video player decoded nothing for ordinary YUV 4:2:0 files and
had no sound, and Music had no player at all. Both now play through libmpv
(`src/programs/media_player.cppm`): sound, seeking, tracks, cover art, next song.
Photos fill the screen, step left and right, and keep their shape: the engine used
to squash anything over 16 MB to 256×256. Folders and files wear the console's own
icons, `.JPG` opens like `.jpg`, Back climbs out of a folder (it could not before),
and an empty folder says "There are no titles." `scripts/media-columns-test.py`.

**Quitting a game** no longer closes a terminal that is sitting in the game's
folder. `session-quit-safety-test.sh` checks it, and the August build fails that
check. The script itself had stopped finding the Game column; it now uses a
one-column layout.

**Library.** Lutris imports again (it sends ids as numbers now), and artwork that
was deleted from disk is no longer requested on every start.

**Network.** Internet Browser opens the default browser; Internet Search asks for
words on the on-screen keyboard first. The keyboard was seen to open; the browser
launch itself has not been run.

**Test tool.** Scripted key releases could be read late, so one press moved several
rows. See TESTING.md §1.

**Discord.** Off-screen test runs shared the real config and made the helper try to
sign in 11 times; Discord refused them. The helper now waits after a refusal, and
the shell never uses it without a screen. The service was restarted later the same
day; Discord still refuses the sign-in (403, code 40333), so leave it be for a while.

**Still open:** System Update and "Restore Default Settings" do nothing useful;
most rows in SETTINGS-MAPPING.md are missing; subtitles overlap titles in Game;
its dates are day-first; phone photos ignore their rotation tag.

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

### The △ options menu on Account Management, and Auto Sign-In

The PlayStation™Network column's signed-in row had a name and an icon and
nothing behind it. It now has the console's option list on **△**: **Sign Out**,
and an **Auto Sign-In** switch. The row also carries the subtitle "Adjust
settings for your account", and the ✕ press still reports that the account
*screen* is not built — △ was the right home for these two because neither needs
a screen that does not exist.

`psn_menu` had no `shell*` and so could not raise an overlay; it takes one now,
from `main_menu::make_column` like every other column. The prompt is published
from `get_button_actions` and only while signed in — Sign In has nothing behind
△ and advertising the button on a row that ignores it is the mistake
`users_menu` already fixed.

#### Auto Sign-In is a launch-time setting, and it took three parts

The switch decides whether the account comes up on its own. What acts on it is
the **sidecar**, in another process, so the handshake is deliberately split:

1. **`friends.auto-signin` in config.json.** The shell owns and writes it, the
   moment the switch is flipped — not on exit. Verified against `SIGKILL`: the
   value was still there after the shell was force-killed.
2. **The sidecar reads that file at startup** (`--config`, honouring
   `OPENXMB_CONFIG`) and signs itself in or waits. It has to read it rather than
   be told, because at the moment the answer is used there is usually no shell
   connected — the sidecar comes up with the session.
3. **`set_auto_signin` on the socket** tells a *running* sidecar the value
   changed. It records it and does nothing else: flipping the switch must not
   sign you in or out, or one switch is doing two jobs.

That left a hole worth naming. Brett's sidecar is a user service that runs for
days while the XMB is quit and relaunched constantly, so a setting only read at
*sidecar* start would visibly do nothing. So `socket_provider` also applies the
switch **once per shell run**, on the first snapshot after it connects: the
account is made to agree with it in both directions. Turn it off, relaunch the
XMB, and you come up signed out — which is what the words say.

Tested end to end against a `--fake` sidecar: toggle → force-kill the shell →
value survives → relaunch with the sidecar still up and signed in → it signs
out.

#### The option list sits on frosted glass

A hardware photograph of the console with this list open (Brett, 2026-08-16)
shows the options inside a **translucent panel filling the right-hand band of
the screen, top to bottom**, with a brighter hairline down its left edge at
about 0.68 W — just left of the 0.665 W option column. `PS3-XMB-REFERENCE.md`
§7.3c had read earlier 720p captures as a bare list over the shell; it is
updated. The two are not in conflict: the wash is nearly invisible at 720p
against a pale background, and the panel is exactly where no §7.3c measurement
was taken.

§7.3c *is* right that the console does not blur — edge energy against contrast²
is unchanged with a list open. **OpenXMB diverges on purpose** and frosts the
plate, on Brett's call: it reads better at 1440p. That needed a region blur,
which the shell did not have — `set_blur_background` swaps the whole composited
background and is right for a modal dialog, wrong for a panel over a third of
the screen. `shell::request_blur_region` runs the same compute pass but
composites only the requested rectangle of the blurred copy over the sharp
background. Components ask every frame, so it ends when they stop asking and
there is no "clear" call to forget; the request lands one frame later, which is
invisible against a 250 ms fade-in.

The clock lives in that band, so it stands down while a list is open and returns
on the back press (`has_inline_overlay`, which asks about the *claim on the
band*, not about a class). Confirmed in capture: present, gone, back, gone,
back.

#### Icon fitting, and why "centred" was wrong

Three art fixes, all on gitignored `assets/ps3` art, all reproducible:

- **The ™ came off the Discord sphere** and stays in the "Discord™Network"
  label. `make-discord-sphere.py` no longer draws it. The installed 256×256 was
  healed in place instead of regenerated (the script consumes the pristine
  128×128, which is the same file): the two glyphs isolate cleanly as small
  connected components — the mark is one 7344-px blob ending at x=192, the ™ is
  40 px and 15 px at x≥198 — so only those were masked and Laplace-relaxed out.
  A first attempt that masked by brightness inside a bounding box ate the
  mark's corner; the build tree's copy was the backup.
- **New `tools/ps3-assets/fit-icon.py`**, because the firmware authors icons on
  one canvas but not at one *scale*: `icon_psn_signin` puts 88% ink on its
  canvas where `icon_psn_account` puts 62%, and the quad letterboxes the
  transparent margin along with the art. It changes the **canvas**, never the
  pixels, so nothing resamples. Account icon → 68% fill, Sign In → 77%.
- **Centring on the bounding box was the actual bug.** The account icon is a
  face square with a magnifier handle trailing off one corner; the box is
  stretched by the handle, so letterboxing put the *face* 26 screen pixels left
  of the Discord mark above it at 1440p. Brett's test — "the eyes on the square
  should line up with the eyes on the Discord logo" — is now the tool's `head`
  mode: centre horizontally on the ink's top band only. Measured after: 752.0
  against 756.5 at 2560 wide, from 26 px out to 4.5.

#### The Message Box icons: smaller, matched, and no longer mush

Brett's read was right on both counts. The four `icon_message_*` were at three
different scales — 67%, 91%, 89%, 91% of their canvases — so nothing matched
anything, and the parent envelope was drawn soft. They are fitted to one scale
now: the Message Box envelope to **57%** (15% down from its old 67%), and the
three rows inside it — Received, Sent, Create Message — to **63%**, which is
that same 57% plus the 10% Brett asked for once he had seen them in place.

The softness was the sampler, not only the art. The ink is a 3D render squeezed
into a 128 px texture and a row quad is about 250 px, so the GPU was
bilinear-upscaling soft art 2x. `fit-icon.py --supersample 4 --sharpen 0.8,150`
Lanczos-enlarges the fitted canvas and unsharps it there, so the GPU
**downsamples a sharp texture** instead of upscaling a soft one. No detail is
invented; it stops the sampler destroying what is there. The unsharp runs on
*premultiplied* colour so transparent black cannot bleed a dark halo along the
outline, and touches alpha at a third the strength because that is the
silhouette and pushing it turns antialiased edges into jaggies.

## 2026-08-16 (later) — the project moved to /satassd, and the on-screen keyboard

### The tree now lives on the SATA SSD

`~/Projects/OpenXMB` -> **`/satassd/OpenXMB`**, at Brett's request, with the
45 GB day-cycle background moved inside it as `assets/backgrounds/xmb-day6`
rather than left in `~/Videos`. 48 GB in one place; /satassd had 214 GB free
after he cleared it.

Three things did **not** come across, because they hold absolute paths and had
to be regenerated rather than copied: `build/` (CMake caches its own path),
`tools/discord-friends/.venv` (a venv's shebangs are absolute), and `output/`
(disposable render frames). A full reconfigure and rebuild at the new location
is clean.

What had to be repointed, and the one that would have bitten silently:

| | |
| --- | --- |
| `config.json` `shell.background-video` | -> `/satassd/OpenXMB/assets/backgrounds/xmb-day6` |
| `openxmb-discord-friends.service` | `%h/Projects/OpenXMB` -> `/satassd/OpenXMB`, then `daemon-reload` |
| `~/.local/bin/openxmb` | re-symlinked by `scripts/install-desktop-entry.sh` |
| **`scripts/openxmb`** | **hardcoded `$HOME/Projects/OpenXMB`** |

That last one is the trap. The launcher is a symlink into the repo, so
reinstalling the desktop entry repoints the *link* — but the script it points at
defaulted `ROOT_DIR` to `$HOME/Projects/OpenXMB`, so it would have kept starting
the **old** build while looking perfectly installed. It now resolves its own
location with `readlink -f "$0"` and walks up one directory, which makes the
checkout relocatable; `OPENXMB_ROOT` still overrides.

Verified: shell runs from `/satassd/OpenXMB/build/dev/XMS.bin`, picks the right
day segment out of the new path, sidecar reconnects, 92 Friends.

**The old copies are still on root** — `~/Projects/OpenXMB` (8.9 GB) and
`~/Videos/xmb-day6` (45 GB). Left deliberately; deleting 54 GB is Brett's call,
and nothing points at either any more.

### The on-screen keyboard

Built against the research in `docs/PS3-XMB-REFERENCE.md` §7.5/§7.5b/§7.5c,
which turned out to be complete enough to implement from without a single new
measurement.

**The key tables are the console's**, out of `oskfullkeypanel_plugin.prx` at
0x403c0 — 10 columns x 4 rows in two shift states. They are transcribed into
`osk_overlay.cppm` as literals rather than parsed from
`docs/data/osk-layouts.json` at runtime, because a keyboard that cannot come up
without a data file in the right place is worse than one with four literals in
it. `scripts/osk-layout-test.py` closes the drift that buys: it parses the
literals back out of the header and diffs them against the extraction. Run
against a deliberately corrupted row it fails, as CLAUDE.md rule 9 requires.

**Sony's pad map, as far as this shell's input layer reaches.** The four face
buttons are 1:1 — X presses the key, O cancels, **triangle is Space** and
**square is Backspace** — because those arrive as ok/cancel/options/extra, which
the shell already dispatches. The rest of the console's map (L1/R1 caret, L2/R2
accent and case, SELECT input mode, START Enter) has **no action to arrive on**:
`action` stops at the face buttons and the d-pad, and every other controller
button dispatches `action::none`. Those functions are on the on-screen function
band instead, which is where the console also shows them. Closing that gap means
extending the input layer and is noted in RESEARCH-PLAN rather than bodged.

**Sounds** follow §7.5's corrected table: cursor move plays the shared cursor
sound, a keypress plays decide, accept and cancel their own.

**What is deliberately absent:** the IME. RESEARCH-PLAN §22 settles that the
conversion and prediction engines are out of scope while their *chrome* is not,
because the candidate window sets the geometry — so the window is drawn at its
real size and stays empty, and the Prediction indicator reads Off.

#### Two bugs worth recording

**The vertex buffer, not the maths.** The first draft drew each key the way
shell.cpp draws the clock plate — a stack of one-pixel rows, which gives a
rounded outline and a gradient in one loop. That is fine for one plate and fatal
for forty-eight: `simple_renderer` holds **4096 vertices a frame**, and the grid
ran it dry after three keys. Keys 4 onward rendered as bare labels floating on
nothing, which looks like a layout bug and is not one. Now one gradient quad per
key via `draw_quad`'s per-vertex colours — 6 vertices instead of ~160.

**Centring the window put the input field off-screen.** The field is *detached*
and sits above the window (`separate_input_window_base`, §7.5), so centring the
window alone pushes the field into the top edge. The field and the window are
one assembly and it is the assembly that centres.

#### Running it

The OSK's real entry is four levels down (Friends -> Message Box -> Create
Message) and the headless driver's held keys auto-repeat past every one of them,
so it could not be driven headless at all. `--osk-demo` (or
`OPENXMB_OSK_DEMO=1`) opens it at startup and logs what it returns. Verified
with it: the grid draws all 40 keys, X types, triangle spaces, the a/A key
flips to the firmware's shifted table (`!@#$%^&*()` / `QWERTYUIOP` /
`ASDFGHJKL"` / `ZXCVBNM-_/`) with the mode indicator following, Enter accepts
(`accepted "q "`), and O cancels (`cancelled`).

The one navigation trick worth keeping: the band's Enter key spans grid columns
9-10, so clamping right in the grid and pressing Down lands on Enter every time
— which is how the accept path gets tested despite the auto-repeat.

### The Reply front end, and the send path behind it

Reply on the message screen now opens the on-screen keyboard **titled with the
person you are replying to** — the console titles the OSK by its context rather
than calling it "Keyboard" (§7.5c) — and accepting sends. That closes
RESEARCH-PLAN's deferred "wiring the Reply/send path".

The shell side was already plumbed: `messages::provider::send(to_id, body)`
existed and `socket_provider` already wrote `{"cmd":"send_message",…}`. The
**sidecar had no handler for it at all** — `on_command` knew only sign_in,
sign_out and set_auto_signin — so every reply would have gone onto the socket
and died there. Both sources implement it now:

- **DiscordSource** resolves `to` with one lookup and sends once. A failure is
  logged and dropped rather than retried, because retrying a send is how you
  double-post, and the sent message reaches the Sent box through the ordinary
  `on_message` path rather than being poked into the snapshot by hand.
- **FakeSource** does the whole round trip with no network, so the flow is
  testable without messaging a real person.

An empty entry sends nothing — a change of mind, not a blank DM — and a provider
that refuses says so on screen rather than letting written text vanish.

**This sends for real.** Pressing Reply, typing and accepting puts a DM in
someone's inbox. It originates in a button press exactly as docs/FRIENDS.md
§2.4-3 requires, which is the whole rule, but it is worth saying plainly.

#### The missing test layout, which looked like a bug in the menu

The first end-to-end run showed the Message Box submenu open with **no rows in
it**, which reads exactly like a regression in `message_box_menu::rebuild` — the
function that had just been edited. It was not. `output/` is the gitignored
render-frame dump and was deliberately not copied when the tree moved to
/satassd, and the cut-down two-column test layout lived in
`output/friend-row/layout-friends.json`. A missing `$OPENXMB_LAYOUT` is a
**warning**, not an error: the shell falls back to the built-in eleven-column
layout and every counted keypress in the driver lands somewhere else.

The layout is now checked in at `scripts/layouts/friends.json`, out of the
disposable directory, and TESTING.md says why the path has to exist.

Verified end to end against `--fake`: Friends -> Message Box -> Received -> a
message -> Reply -> the OSK titled `AcidBurn` -> type -> Enter -> the sidecar
logs the send and the message appears in the Sent box.

---

## 2026-08-17 — The compose screen, and the plugin we had been reading was wrong

### The finding that reframed the task

The brief was "make replying look like the PS3". The reference for the message
screens had been `friendml_plugin`, and that was a mistake: **`friendml` is the
message *list***. Its entire English string set is `msg_msg_list`
("Message List"), the delete-selection flow, `msg_select_all`, and a message
count — a list and nothing else. The screens that read and compose a message are
**`friendim_plugin`** (218 KB against friendml's 47 KB), and it had never been
opened.

Dumping it answered the whole question, and answered it better than the brief
asked. `vsh__resource__friendim_plugin.xml` carries `recv_page` and `send_page`
**side by side with the same element set in the same order** — same
`tex_back_paper` ground, same label/EditBox/`tex_line` triples for the address and
subject rows, same four body rules, same scroll arrows, same `tex_bottom_button`.
Composing is reading with three differences: `msg_to` instead of `msg_from`, the
fields become `EditBox`es, and `reply_button` becomes `send_button`.

So the instinct in the handoff — build compose as a *mode* of `message_view`
rather than a second component, and "looks the same" is true by construction —
turns out to be what the console itself does, not just a convenient shortcut.
Full evidence in docs/PS3-XMB-REFERENCE.md §7.5d.

Three things fell out of the dump that we had previously guessed:

- **The lit box and the field box are the same asset.** `editbox_to` is drawn with
  `tex_message_field`, which decodes to a 42×42 rounded rect that is *nothing but
  a bright white rim*. The `field_highlight` lambda written off Brett's hardware
  photo was already drawing the right thing; now it has a source.
- **The body is exactly four ruled lines.** `edit_body_line1`…`line4`, no fifth,
  with `tex_arrow_up_large` / `tex_arrow_down_large` for the overflow. The old code
  drew as many rules as fitted the card and marked overflow with one ▼. Replaced.
- **`tex_line` is not a hairline.** 180×8 RGBA8888, brightest in the middle,
  fading to nothing at both ends. The rules are now drawn in twelve segments with a
  triangular alpha falloff so the shape is right even without the texture.
- **The buttons are `tex_bottom_button`**, not friendml's `tex_button`. Noted as a
  known divergence rather than fixed: the asset pipeline still feeds the view
  `icons/icon_button_dialog*.png`, and the 60×60 source size that the code's
  `cap_uv = 0.42` assumes is right either way, so nothing renders wrong today.

### What replying does now

It opens **the card**, not a keyboard. `message_view` grew a `mode` and a second
constructor taking a `compose_init`; the draft lives in the same
`messages::message_info` the read screen renders, so there is one place every
field is read from and the two modes cannot drift. The To row is a fourth focus
stop while composing (reading has three, because there it is a `Text` and not an
`editbox_to`), and the one bottom button is `reply_button` or `send_button`
depending on mode.

Fields take the keyboard **in place**: ✕ on a field opens the OSK on that field's
current text and what you accept goes back into it. The view asks for the keyboard
through an `edit_fn` callback rather than pushing it, because the overlay stack
belongs to the shell — the same shape the existing `reply_callback` already had.
Capturing `this` in the completion is safe because the OSK sits *above* the card
and the card cannot close while it is up.

The subject pre-fills with the firmware's `msg_re_header` — "Re:" — and only once,
so replying to a reply does not stack "Re: Re:". Create Message opens the same
card empty, focused on To, whose keyboard is titled with the firmware's
`msg_enter_online_id`; the typed name is resolved against the Friends list on
send, and an unresolvable one gets the console's own
`msg_error_no_onlineid_confirm_pls` wording. That path used to end in a dialog
admitting sending was not wired up. It is wired up now.

### The deliberate divergence, so nobody "fixes" it back

○ on a draft closes it without asking. The console asks first
(`msg_create_msg_cancel_ask`, "Do you want to cancel the message?"), and we do
not, because the confirm dialog would have to outlive the screen it is confirming
and `shell`'s overlay stack has no way to express that — a component cannot close
an overlay *below* the one that answered. The `cancel_callback` seam is in place
for when it can. Said in the code comment too.

### How it was verified

CLAUDE.md rule 5, and the entry point is now *five* levels down, so it got the
same treatment the OSK did: a `--compose-demo` harness hook
(`OPENXMB_COMPOSE_DEMO=1`) that opens the card pre-filled as a reply and whose
send handler only logs. Headless, in order:

- the card renders — To / Subject / four rules / Send / ✕ Edit ○ Cancel;
- ✕ on the body opens the OSK **titled with the correspondent**, over the card;
- type, then the band's Enter, and the character is back on the card's first rule;
- Down to Send, ✕, and the log reads
  `Compose demo: would send to onlineBOB (demo-id) subject "Re: Good game" body "q"`;
- Send with an empty body produces **no** log line — the guard refusing, which is
  the pass condition for that case.

Then the real path against a `--fake` sidecar, because the demo hook proves the
screen and not the wiring: Friends → Message Box → Received → a message → the
read screen still correct (From `AcidBurn` with avatar, four rules, Reply) → ✕ →
the compose card with To `AcidBurn`, subject `Re: you around later?`. No
regression in read mode, which mattered because both modes now share one render.

Nothing was sent to Discord at any point: the demo hook cannot, and the live path
was driven only as far as the card.

### Housekeeping

`~/Projects/OpenXMB` deleted (8.9 G, root recovered 180 G → 188 G). It was the
stale pre-move copy at the same HEAD as /satassd but strictly behind it — every
difference under `src/` was an addition on the /satassd side, checked before
removing. `~/Videos/xmb-day6` kept at Brett's instruction; its YouTube merge is
still outstanding.

### The function band was invented; it is now Sony's

The other half of the session's brief, and it turned on finding the right URL.
`docs/RESEARCH-PLAN.md` had the band as the highest-value open question: our set,
order and widths under the key grid were **made up**, and §7.5 noted that the
colour-coded art (`BUTTON_BASE_O` gold, `_P` mint, `_B`/`_G`/`_WHITE` double-width
at exactly 2×72 px) "implies a specific assignment" nobody had sourced.

Two dead ends first, worth recording so they are not repeated:

- **The object tree does not have it.** `BUTTON_BASE_SHORT`, `_O`, `_P`, `_B`,
  `_G`, `_WHITE` are images in `oskpanel_plugin` and `oskfullkeypanel_plugin` that
  **no `Plane` or `Button` in either XML references**. The keys are drawn from
  code, which is the same negative result §7.5 already had for the keycaps.
- **`keyboard001.jpg` was 404 at the URL §7.5c recorded.** The images are under
  `.../en/ps3/**current**/imgs/`, not `.../en/ps3/imgs/`. That one missing path
  segment is why the band stayed unsourced. The Wayback API was 502/503
  throughout, so this would have gone nowhere without finding the live page.

What did work: the manual page is `basicoperations/keyboard.html`, and it carries
both `keyboard001.jpg` (the whole keyboard) **and a separate cropped image per
function key** (`in_key_*.jpg`), each captioned with what that key does. Two
mutually corroborating sources on one page.

**The band is two rows of exactly ten cells**, aligned to the grid's ten columns:

```
row 1 (gold ×4, blue ×3):  ☺/☻ | (blank) | a/à L2 | a/A R2 | Backspace □ | Space △ | Line Break
row 2 (blue ×4, mint ×4):   ▲  |    ▼    |  ◀ L1  |  ▶ R1  |     ▦      | (blank) | Input Mode SELECT | Enter START
```

Four singles + three doubles, then six singles + two doubles — 10 and 10, and the
single/double widths measured off `keyboard001.jpg` come out at exactly 2×, which
is the art's 72 px against 144 px. The colour coding turns out to be a real
taxonomy: **gold = what characters you are entering**, **blue = editing**,
**mint = mode and commit**. Copy and Paste are *not* in the band — they sit under
the prediction window with the Prediction toggle and the `a 0` indicator, which is
also what `in_key_copy.jpg`'s two keys are.

Our old band was one row of eight (`a/A`, `<`, `>`, Space, Backspace, Line Break,
Enter, Cancel): wrong in set, count, arrangement and width. It had **a Cancel key
the console does not have** — cancelling is ○, and `msg_cancel` is a dialog
button, not a keycap — and it collapsed four cursor keys into two and merged the
accent and case toggles into one.

The band is now the real thing. Symbol palette, accent set, mini keyboard and
Input Mode are drawn because they are on screen, and answer `unsupported` when
pressed because none of them is implemented — the palette's per-cell characters
are in no resource, the mini keyboard is the other input method, and Input Mode
cycles scripts we do not carry. The two blank cells are the console's own.

Also settled while in there: **the symbol palette is a 7×7 scrolling grid.**
Unlike the keycaps, `sym_btn01`…`sym_btn49` *do* carry positions — `posX` 0.5…6.5
against `posY` −0.5…−6.5 — with `symbol_palette_bg` at `width="7"` and
`scroll_bar_base` at `posX="7"`. That is why §7.5's "49 Buttons against strings of
33/59/34" never reconciled: the palette **scrolls**, so the counts do not have to
divide into 49. Recorded, not implemented, and no mapping invented.

### The font has no shapes in it, which had been hiding a bug

Drawing ▲/▼/◀/▶ as text produced **nothing at all**. The bundled `Play-Regular`
has 827 glyphs and not one geometric shape — no U+25B2/25BC/25C0/25B6, no
U+2190–2193, no U+263A. Checked with fontTools rather than guessed.

That also means the message view's pre-existing overflow marker — a `▼` drawn as
text — **had never once been visible**, in the old code or in this session's first
pass at the four-line body. Both are now drawn from primitives: eight stacked
slices a triangle, ~48 vertices, which keeps well clear of `simple_renderer`'s
4096-vertex frame budget (the trap that made the OSK grid render as floating
labels once already).

### Verified

`scripts/osk-layout-test.py` grew a band check — the two rows parsed out of
`osk_overlay.cpp` against the reference's table, asserting each row sums to the
grid's ten columns. Per CLAUDE.md rule 9 it was **seen to fail** before being
trusted: changing Line Break's span from 2 to 1 produced
`FAIL band upper spans 9 cells, not the grid's 10` plus a row-by-row diff
pointing at `line_break`, and the file was then restored and confirmed identical
to its backup.

Rendered headless: the band draws as two rows of ten, correctly tinted, with all
six shape keys visible, over the compose card, with the key tables unchanged.

---

## 2026-08-17 (later) — The keyboard is a *window*, and I had built a modal

### What I got wrong

Brett: *"The keyboard is floating and is moved around with the stick to get out of
the way of the box and u can see it type."* Both halves of that were missing, and
they are one feature, not two:

- the OSK is a **movable window**, dragged with a stick, and
- the field it is editing is **on the screen behind it**, filling in as you type.

Those are the same feature because each is pointless without the other: you only
need to move a keyboard if something underneath matters, and a field underneath
only matters if you can uncover it. What was built was a centred modal with its own
detached text box and a 0.45 blackout behind it — which made the card it was
editing invisible, so nothing about it *could* look right.

### The research that settles it

The unlock was realising **the XMB's keyboard is `cellOskDialog`** — a system
utility with a published API, not a bespoke screen. So it is specified, and the
specification is readable. §7.5e now carries it. The load-bearing findings:

- **Two windows, not one.** `CellOskDialogSeparateWindowOption` carries
  `inputFieldLayoutInfo` *and* `inputPanelLayoutInfo` — the text field and the key
  panel are independently placed. That is what `separate_input_window_base` is for,
  and it is precisely how the compose card can hold the text while the keyboard
  floats over it.
- **It dims rather than blacks out** (`dimmer_enabled`, `base_color`,
  `inputFieldBackgroundTrans`) — necessarily, since the point is to watch the field.
- **The right stick moves it; the left stick moves the key cursor.** Brett
  remembered it as the left stick and that is the easy mistake — the left stick is
  the one you reach for and it does the other thing. 5 units of a 1280x720 frame
  per tick at a **10 ms** repeat (500 units/sec), clamped to a **50-unit margin**
  on all sides, and **silent** — the only OSK action that plays no sound. The
  caller can forbid it with `CELL_OSKDIALOG_NO_INPUT_ANALOG`.
- **The origin is screen centre and y increases upward**, with `layoutMode` a pair
  of alignment flags rather than a corner index.

Source tier: this is an implementation of a documented API against Sony's own
structure layouts, so it ranks with RetroArch rather than with `vsh.self` — but it
agrees with Sony's screenshot and the firmware strings everywhere the three
overlap, which RetroArch does not.

### What changed

`osk_overlay` is a window now. `pan_x`/`pan_y` offset the whole assembly, the field
and the panel together. The dim came down from 0.45 to 0.22 so the card behind is
legible. A `live` callback fires on **every** edit — `insert`, `backspace` and
`delete_all` all route through one new `edited()` so none of them can forget — and
`message_view` hands the same field setter in as both `live` and `done`, so by the
time you accept, the text is already there keystroke by keystroke. Cancelling
restores the value the field had, which the caller captures for exactly that
reason.

Two traps hit on the way, both of which would have looked like unrelated bugs:

- **Inheriting `event_receiver` silently killed every keypress.** `shell`'s
  dispatch is `if(event_receiver) on_event; else if(action_receiver) on_action`, so
  adding an `on_event` stopped `on_action` from ever being called. The keyboard
  built, opened, and ignored the pad. `on_event` forwards actions now, and the
  comment says why so nobody removes it.
- **A held stick sends no events.** SDL reports axis *changes*, so integrating the
  pan in `on_event` moved the window one step and stopped — indistinguishable from
  "dragging is broken". The deflection is recorded per event and integrated per
  frame in `tick` instead.

### Overlaying it on the console, which found a real error

Brett: *"if you think you wired up the keyboard then you better layer it up with
yours and the original and see it match properly."* Done, with
`tools/ps3-assets/overlay-compare.py` against Sony's `keyboard001.jpg`, and it
caught something no single measurement would:

**The OSK window was 166 px too wide.** §7.5 says the width "is whatever the middle
strips are stretched to", so it had been *reasoned* — 1120 px, from what has to
fit. Measuring the reference's digit row instead: the grid spans 230 px of a 305 px
window, and the prediction column is 65 px. So grid/window = 0.754 and
prediction/grid = 0.283, and with the grid fixed at ten 72 px columns **both ratios
land on 954 px to within 0.1 %**. That agreement is what makes it a measurement.
At 1120 the grid was 0.643 of the window and the prediction box half again too
wide — every individual number looked defensible and the *ratio* was wrong, which
is exactly the class of error the blend exists to catch.

The blend also showed three things simply absent, all now drawn: level with band
row 1 the **Prediction** toggle and the **`a 0`** mode indicator (which had been
buried inside the candidate window and down in the bottom bar respectively), and
level with band row 2 **Copy** and **Paste**. Those last two are what
`in_key_copy.jpg`'s pair are — *"Copies or pastes text"* — and they sit **outside**
the ten cells, which is how the band still sums to ten. Copy/Paste and the symbol
palette answer nothing, because nothing behind them exists; they are drawn because
they are on screen.

### The engine gained a way to test this

The harness could only press keys, so a stick-only feature was untestable and rule
5 could not be met. AuroreEngine's headless command set now takes
**`axis <n> <value>`** (`src/window.cppm`), SDL's own axis numbering and raw range,
passing a null controller because handlers use the pointer only as an identity
token. The seam belongs in the engine, per CLAUDE.md rule 4, not worked around in
app code.

### Verified

- The band and grid **align with Sony's screenshot** in the blend, after the width
  fix: ten columns on pitch, both band rows, the candidate window, the Prediction /
  `a 0` pair and Copy/Paste all land on the reference. The residual ~20 % absolute
  difference is the reference's red annotation boxes and white margins, not
  geometry — which is why only the alignment in the blend is worth reading.
- `axis 3 32767` **drags the keyboard down** and it stops at the 50-unit clamp;
  `axis 3 0` releases it. The left stick does not move it.
- Typing with the keyboard open and then dragging it clear shows the card's To row
  reading **`onlineBOBq`** — the character typed on the keyboard, in the card's own
  field, while the keyboard was still up. That is the whole point, and it is the
  frame that proves it.
- `scripts/osk-layout-test.py` still passes: the band is untouched by any of this.

---

## 2026-08-17 (third pass) — The skin, from the art, and a negative result overturned

Brett: *"reverse engineer your own version that has the skin … Work on this to be
1:1. Same keybinds and everything. Remove the keyboard mentions … just focus on
controller support."*

### §7.5's negative result was too broad

§7.5 recorded, flatly: *"No character on any key exists in any resource file."*
**True of the letter and number keycaps, false of the function keys.** Extracting
both OSK plugins to PNG turned up the entire band as baked art:

- `LABEL_TRIANGLE`, `LABEL_SQUARE` — the shapes;
- `LABEL_L1`, `LABEL_R1`, `LABEL_SELECT`, `LABEL_START` — 74×28 dark pills;
- `LR2_HELP` — **`L2 ◀   ▶ R2`**;
- `MODE_SYMBOL_PICT` (`@/☺`), `MODE_SYMBOL` (`@#:`), `MODE_FULLKEY` (a key grid),
  `MODE_MENU` (a wrench), `aA`, `aaAaAA`, `KEYTOP_COPY`, `KEYTOP_PASTE`;
- and **`<LOCALE>_LABEL_SPACE / _DELETE / _RETURN / _MODE / _CLOSE`** — the band's
  word labels, 140×44, one set for each of eighteen languages.

That last one is the good kind of evidence: **exactly five labels per locale, and
exactly five double-width keys.** The band table from §7.5c is confirmed a third
time, independently, by counting textures.

It also killed a guess: the first band key is `@/☺`, not `☺/☻`. I had read that off
a 21-px-wide crop of Sony's figure.

### The gradient was upside down

Sampling down the middle of all seven base textures: every one is **darker at the
top, lighter at the bottom**, with a ~4 px bright rim at the very top edge. §7.5
says "lighter at the top", which is what the rim looks like if you only glance at
it, and our constants had been built on that. Inverted, and the gloss band cut from
28 % of the key height to 7.5 % so it stops fighting the ramp.

### The grid is silver, not blue — and how that was pinned down

The interesting one. `BUTTON_BASE_SHORT` is ice blue and it is the obvious
candidate for the grid, so that is what we used. Wrong: on `keyboard001.jpg` the
band keys measure saturation **35–39** while grid key "2" measures
**(183,181,183), saturation 1**. The figure is demonstrably not desaturated —
the band in it is coloured — so the grid really is neutral, and (183,181,183) is
**`BUTTON_BASE_WHITE`**'s (186,186,186) to within a JPEG's rounding.

The same test re-picked the band's character-set colour: the reference reads
(164,170,133), **green above red**, which is `BUTTON_BASE_E` (170,183,101), not
`BUTTON_BASE_O` (183,169,100) whose red is above its green. And `_E` exists **only
in `oskfullkeypanel_plugin`** — so §7.5's aside that the two plugins are "one
design with two art sets" is load-bearing: the full keyboard and the phone keypad
genuinely use different bases, and reaching for the panel's art gives the wrong
skin.

`BUTTON_FORCUS` turns out to be the **key cursor**, not merely a list highlight:
the focused `g` in the reference measures (222,223,223), which is FORCUS's own
colour. So the cursor is *brighter silver* — the amber/gold highlight we had was
invented, and on a silver grid it was doubly wrong.

Every palette constant in `osk_overlay.cpp` is now a sampled value with the
texture and the sample point named in the comment.

### Keybinds, on the keys, from the art

Each function key now carries its pad button at the top-left, the way the console
prints it: △ and □ through the shell's own button art (they are real actions here),
and L1/R1/L2/R2/SELECT/START as the pills the firmware draws. The word labels moved
to **right-aligned**, which is how the `EN_LABEL_*` textures are composed.

So the pad map is now visible *on the keyboard* rather than asserted in a doc, and
it is the firmware's own — confirmed three ways: the strings (§7.5c), Sony's
screenshot, and now the label art itself.

### Controller only

The bottom prompt row used to read `Triangle Space  Square Backspace  Circle
Cancel` — button *names spelled out*, which the XMB never does anywhere: every
prompt in the shell is a private-use codepoint drawn as art (§7.5b). It now draws
✕ Enter / △ Space / □ Backspace / ○ Cancel with the real glyphs.

The USB-keyboard chords (`[Shift] + [Backspace]`, `[Alt] + [Enter]`) are out of
§7.5c. The firmware carries them and they are real, but this fork drives the XMB
from a pad and listing them invited exactly the confusion they caused. §7.5c now
says so in one line and then talks about the pad.

### Not done, deliberately

Brett offered to let me kill the running RPCS3 to capture the OSK live. I did not,
because the **art is better evidence than a screenshot of it would be** — these are
the actual textures the console draws, sampled exactly, where a capture is a
lossy photograph of the same thing. The rig is still up and untouched
(pid 313818 under its own sway session), so the capture remains available if the
layout ever needs confirming; what it would settle is the two blank band cells and
the exact badge insets, not the skin.

Also still not textures: the base keys and labels are drawn as gradients and text
rather than sampled from the extracted PNGs. The *colours* are now exact, so the
gap is the rounded corners, the label typeface and the icon art
(`MODE_MENU`'s wrench and friends, which are sketched from primitives). Wiring
`assets/ps3/osk/*.png` through `fetch-ps3-assets.sh` and the shell's loader is the
next step for a literal 1:1, and it is now a plumbing job rather than a research
one.

---

## 2026-08-17 (fourth pass) — The OSK captured on the console, and it was 53 % too big

Brett: *"launch rpcs3 to get better testing done … Use it for data harvesting and
research. Overlap the keyboard and make sure everything is right."* Done, and it
found a first-order error that no amount of measuring printed figures would have.

### Getting a T1 capture at all

Four dead ends, each worth recording because each looks like the same symptom:

1. **The already-running instance was useless.** It was the icon-culling fork with
   `XMB_CULL_*` set; a read-only `grim` of its output came back black.
2. **The flatpak cannot take a virtual pad.** It boots the XMB fine, but its
   handler list is `Keyboard / DS3 / DS4 / DualSense / Move` — **no Evdev** — so
   binding one logs `try_to_enum_value('Evdev','Handler'): invalid enum` and falls
   back to `handler=Null`. Read off the binary with `strings`, which is how this
   became a two-minute question instead of an afternoon.
3. **Synthetic keys do not reach RPCS3.** On Wayland, Qt rejects the compositor's
   focus events — `Ignoring unexpected wl_keyboard.leave event … does not match
   the current focus` — because a headless seat has no keyboard until the injector
   creates one, so it arrives after the surface was focused. Under Xwayland,
   `xdotool key --window` uses XSendEvent, which Qt ignores by design. The wave
   rig's notes had already established this; I rediscovered it before reading them.
4. **The fork build has Evdev**, and culling is off by default
   (`XMBCull.h: bool enabled = false`). Fork binary + the cull rig's config +
   a uinput pad created *before* boot = a working, isolated rig at 1280×720.

`/satassd/rpcs3-xmb/osk/oskrun.sh` and `oskpad.py` are that rig. The pad adds
L1/L2/R1/R2 and **stick** support to the cull version, because the OSK puts real
functions on the shoulders and the window is moved with a stick — the one thing a
button tap cannot stand in for.

Route: log in → Users → Create New User → ✕ → "Enter a user name." → ✕ (Edit) →
the keyboard. Every step verified from a frame, because roughly one press in three
is swallowed. As a bonus that dialog's own prompt row reads **✕ Edit / ○ Back**,
which independently confirms the wording on our compose screen.

### The correction: the art's pixels are texture sizes

The window measures **622 × 334 px** on a 1280×720 screen. Against §7.5's figures:

    622 / 954 texture px = 0.6520
    334 / 512 texture px = 0.6523

The same scale from two independent dimensions. **§7.5's pixel figures are
source-texture sizes; the console composites the window at ≈0.652** — consistent
with `cellOskDialog`'s `initial_scale`. Ours was drawing them 1:1, so the keyboard
was 53 % too large. That is why it kept reading as wrong however well the *internal*
layout matched — and it never showed up in a ratio check, because every ratio was
correct.

The scale now lives in `px_w`/`px_h`, the two functions every other measurement in
the file goes through, so §7.5's numbers stay the source of truth and there is
exactly one place the scale is applied.

Note the height only agrees against **512**, the single-line window. The message
OSK is the 559 px three-line variant, so it lands at 365 px — which is why the row-1
height mattered.

### Then the overlay, which is what Brett asked for

`overlay-compare.py`, console against ours, both cropped to the key field (row 2 —
identical in both window variants) and normalised. Alignment by cross-correlation,
in console pixels:

| | before | after |
| --- | --- | --- |
| grid | dx +0.7, dy **−4.7** | dx +0.7, dy **+0.7** |
| band | dx +2.0, dy **−5.3** | dx +2.0, dy **−2.0** |

The residual dy came from how row 2's 16 px of slack is distributed: it is **above**
the grid, not split either side of it, and the band sits directly under the grid.
`grid_y` moved from `+8` to `+15` texture px and the grid→band gap from 8 to 1, and
the grid landed on the console to within a pixel.

### What the capture settled beyond geometry

- **The band is confirmed key for key** in the order §7.5c derived. Nothing moved.
- **The grid is silver and the cursor brighter silver** — §7.5f had inferred that
  from a printed figure; it is now seen on the console.
- **`Line Break` is blank in a user-name field** — that caller sets
  `CELL_OSKDIALOG_NO_RETURN`, and the key is still drawn, just unlabelled. Keys are
  drawn whether or not the caller permits them.
- **Copy/Paste are present here and absent from a message compose**, so they are
  `clipboard_enabled`-dependent. I had removed them last pass on the strength of the
  message screenshot; both states are real, and they are back, at band row 2.
- **The prediction panel starts level with the grid**, runs ~30 texture px past it,
  with Prediction and `a 0` level with **band row 1** — when the list is empty,
  which is the only state this build draws (§22). The message screenshot showed the
  panel lower because its list was *populated*; same layout, expanded. I had moved
  those widgets down last pass on that basis. Reverted.
- **The OSK's bottom bar is empty**, and the `✕ Edit / ○ Back` in the frame belongs
  to the host dialog. Removing our prompt row was right.

### Sounds — found, deliberately not wired

`snd_oskenter.wav` and `snd_oskcancel.wav` are extracted at
`rco-work/sounds/osk_plugin/`. The shell does **not** play them: accept and cancel
fall back to the generic `NSE.ui.Confirm` / `NSE.clicker.Cancel`. Wiring them needs
them in the asset pipeline (they are Sony material, so gitignored like the rest),
which is a pipeline change rather than a research one. Recorded rather than
half-done.

### The rig is left up and documented

`oskrun.sh status` / `down` stops only pids it wrote down itself; it never signals a
process group and never searches by name (rule 7). Brett's old `cullpad.py` from
2026-08-12 was stopped as part of this, with his say-so.

---

## 2026-08-17 (fifth pass) — Sounds and the real key textures

Both were queued as "pipeline, not research" last pass. Both are done.

### Sounds

`osk_plugin.rco` ships exactly two: accepting the whole entry and cancelling it.
Everything else the keyboard plays — moving between keys, pressing one — is the
crossbar's shared sample (§7.5). The OSK had been playing the shell's generic
`NSE.ui.Confirm` / `NSE.clicker.Cancel` for both.

- `result` gained `osk_enter_sound` and `osk_cancel_sound`. Separate flags rather
  than reusing confirm/back because they are *different sounds on the console*,
  and the existing bitmask had room.
- `shell` loads them through the same `load_sound_multi` every other sound uses,
  so a missing firmware tree falls back to the generic pair rather than going
  silent.
- `scripts/fetch-ps3-assets.sh` now dumps the three OSK plugins and runs
  `vag2wav.py` over `osk_plugin` as well as `system_plugin` — the keyboard's
  sounds are not in system_plugin, which is why they had never been extracted by
  the pipeline even though the rest of the sound work went through it.

Verified by loading, which needs a **real window**: sound loading sits inside
`if(!win->config.headless)`, so a frame dump proves nothing about it. Run on DP-2,
the log reads `Loaded sound …/snd_oskenter.wav` and `…/snd_oskcancel.wav`.

A check worth recording: both decode to 39 ms, and *identically* 1876 frames,
which looked like a truncating decoder. It is not — `cursor.wav`, a sound already
working in the shell, is also 39 ms at 48 kHz, and the two OSK files differ by
md5. They are simply short.

### The skin

The keys are drawn from the console's own textures now, not from gradients.

- `fetch-ps3-assets.sh` places 25 textures into `assets/ps3/osk/`, named as the
  firmware names them so the mapping stays legible against §7.5f.
- `shell` loads them into `oskTextures` and exposes `osk_texture(name)`. It lives
  on the shell rather than the overlay because the overlay is built and destroyed
  per entry and has no `resource_loader`, but already receives the shell in
  `render`. Loaded *outside* the `!headless` guard the sounds sit behind — a frame
  dump wants textures, only audio is pointless without a window.
- Every draw falls back to the previous gradient or text if a texture is absent,
  so the keyboard still comes up without a firmware tree. The fallback colours were
  sampled from these very textures last pass, so the two paths agree.

Which texture goes where is §7.5f's table, and the firmware's split matters: blue
and mint keep **separate single and double bases** (`_B_S`/`_B`, `_P`/`_G`) while
olive has only a single (`_E`), which is all a character-set key ever is. The
cursor is `BUTTON_FORCUS` over the key. The band's words are the `EN_LABEL_*`
art — the textures §7.5 recorded as not existing — and the pad badges are the
firmware's own `LABEL_L1` / `_R1` / `_SELECT` / `_START` / `_TRIANGLE` / `_SQUARE`
pills. L2 and R2 stay drawn: the firmware has no `LABEL_L2`, only `LR2_HELP`,
which carries both together.

**A measured correction to the engine's own documentation.** `draw_image_uv`'s
comment says `w` is a plain screen fraction because the renderer divides by the
aspect internally. Measured against a rendered frame it does not: a 188 px key got
a label half the band wide, ~1.78× too big, which is exactly the aspect. Every
`draw_image_uv` call here divides by it. Found by measuring the drawn ink against
the key rather than by reading the comment.

### Verified

Blended against the console capture, cropped to the key field:

    before textures   21.1 % mean absolute difference
    after textures    16.1 %

and in the blend the key *bodies* now merge — gradients, rounded corners, colours
and the focus are the console's own art, so what is left doubling is label glyphs
a few pixels apart. The residual 16 % is a floor set by *content*, not geometry:
the capture is the user-name keyboard (`@#:`, a blank Line Break) and ours is the
message one (`#/☺`), plus text antialiasing and the wallpaper behind a
semi-transparent window.

One thing tried and reverted: shifting the band labels 8 texture px left to match
where the console's words end. It changed the difference by 0.01 points, so the
comment claiming it was measured would have been false. Reverted rather than kept.

`scripts/osk-layout-test.py` still passes.

---

## 2026-08-17 (sixth pass) — Keycap text: placement, colour, font

Brett: *"Move the letters and numbers … to be in the same place"*, then
*"Text color and font should be the same as well. Don't half ass anything."*

### The measurement trick that made this tractable

Every comparison up to here scaled a 2560×1440 render onto a 720p capture, and the
resampling produced artefacts that looked like real differences — at one point a
confident-looking "your glyphs are 1.76× too big", which is exactly the aspect
ratio and should have been the tell. `DREAMRENDER_HEADLESS_WIDTH/HEIGHT` renders
ours at **1280×720**, the console's own size, so both share a pixel grid and no
resampling happens at all. Everything below is measured that way.

### Font — already correct

`config.cpp` prefers `SCE-PS3-RD-R-LATIN2.TTF`, the console's Rodin, over the
bundled Play-Regular, and it is in the built asset set. The shell has been drawing
in the console's own font the whole time. Worth knowing precisely: it is a
**493-glyph LATIN2 subset**, with no geometric shapes and none of §7.5b's
private-use button codepoints — which is the standing reason the OSK's arrows and
icons are drawn from primitives rather than typeset.

### Colour — was navy, now neutral

Sampling glyph interiors across all 40 keycaps:

    console      (107.0, 106.4, 107.1)   blue-red  +0.1
    ours before  ( 66  ,  73  ,  90  )   blue-red  +24
    ours after   ( 92.1,  92.3,  92.2)   blue-red  +0.1

The console's ink is achromatic; ours was a dark navy that read blue against a
silver key. Now `0.068, 0.068, 0.070`.

A false lead worth recording: sampling the *darkest 2 % of the whole key* said the
ink was still blue after the fix. It was measuring the key's translucent margin
over the dark blue window fill, not the glyph. Restricting to the key interior gave
the clean answer.

### Placement — one constant, measured across all 40 keys

The glyph sits **4.6 × 3.1 texture px** low and right of the cell centre, and the
art says why: `BUTTON_BASE_*` is 72×54 with *uneven* transparent margins — alpha 42
at the top against 169 at the bottom — so the visible key is not centred in its own
cell, and text centred on the texture looks off even when the key is placed
perfectly.

Measured by cross-correlating each keycap separately against the capture, spread
about one console pixel across the forty, so it is one constant for the whole
keyboard and every key keeps its position relative to every other — which is what
was asked for.

Result: **horizontal residual zero.** About 2 console px remain vertically, and
they are not the glyph's — increasing the offset does not move them, because they
belong to the key row's placement inside row 2. Left alone rather than absorbed
into the text offset, which would have hidden one error inside another.

### Size — checked, unchanged

An intermediate measurement said our glyphs were 1.76× too large. That was the
resampling artefact above; comparing the same key in two native 720p frames shows
them the same size. **No size change was made**, and the false number is recorded
in §7.5h so nobody re-derives it and "fixes" a font size that is already right.

Also tried and reverted: pushing the offset a further 1.5 texture px (to 6.1/4.6).
It moved the mean difference by 0.3/255 and did not touch the vertical residual at
all, so it was not justified.

---

## 2026-08-17 (seventh pass) — The q key, white labels, 1080p, and a broken asset

Brett: the `q` key looked wrong, the label text was white where the console's is
dark, render at 1080p, and *"find better ways of analyzing the assets"*.

### The `q` key

It was the focused key, and the cursor was drawn **instead of** the base:
`BUTTON_FORCUS` is a 198x36 bar, a different shape from a 72x54 key, so the key
lost its rounded outline and became a flat pale rectangle. It is now drawn **over**
the base, which is what the capture shows — the focused key is a brighter version
of the same key, not a different one.

### White labels — a pure-white mask drawn untinted

`<LOCALE>_LABEL_*`, `MODE_FULLKEY` and `MODE_SYMBOL_PICT` are **alpha masks**:
every opaque pixel is (255,255,255). Drawn untinted they are white text on a pale
key. Verified by sampling the PNGs, which also showed `LABEL_L1`-style pad pills
are *not* masks (mean ~76, min 0, max 235 — real artwork) and must stay untinted.
The two now go down different paths.

And the band ink is **not** the keycap ink: keycaps measure (107,106,107) neutral,
band words (19.5, 65.8, 103.5) dark blue.

### The asset is broken, which is why three placements all failed

The band words kept losing their last letter. It was tried at full key width, at
the art's own 140-in-144 inset, and divided by the aspect ratio; every one clipped
the same letters. That is the tell that the *source* is wrong, not the placement —
and it is: **`EN_LABEL_MODE` contains "Input Mod" and half an "e"**, cut flush at
column 139 of 140. `EN_LABEL_CLOSE` loses the "r" of "Enter". Their opaque content
runs to the last column, so nothing downstream is cropping them; the dump is
already truncated.

The console shows both words in full, so it is not drawing these for English. The
band draws text in Rodin at the measured ink, and §7.5i records the asset as
suspect with a note to re-extract before trusting any `*_LABEL_*`.

I had switched to text once already on a *wrong* rationale ("text is sharper"),
measured it at parity, and switched back to the art. That was the right call on the
evidence I had and the wrong outcome; looking at the texture magnified — which is
what I should have done first — settled it in seconds.

### Analysis method

Brett's point about weak visual analysis was correct and cost real time. Two habits
fixed: render **both sides at the same resolution** before comparing anything
(`DREAMRENDER_HEADLESS_WIDTH/HEIGHT`), because scaling a 1440p render onto a 720p
capture invented a confident "your glyphs are 1.76x too big" — which is exactly the
aspect ratio and should have been the tell; and **look at the asset magnified**
before measuring pixels around it.

### 1080p

The capture rig runs at 1920x1080 now (`oskrun.sh`), and so does the render. RPCS3
was already configured for 1080p — the 720p sway output was the constraint. A
`nav-osk` step drives login -> Users -> Create New User -> Edit so the route is
reproducible rather than retyped.

### Regression tests

- `osk-layout-test.py` — passes.
- `headless-render-smoke.sh` — passes (needs `OPENXMB_BUILD_DIR`).
- Build is **warning-clean** for the files touched; no dead code left behind
  (`skin_label` removed with its last caller).
- `session-quit-safety-test.sh` — **FAILS**, and it is not from this work.
  `session.cpp`/`session.cppm`, which own `quit_current`, are byte-identical to
  HEAD; my `shell.cpp` diff is only sounds, OSK textures and the compose demo. The
  cause is a **stale test**: an earlier session moved the Game column's quit onto
  the Options menu ("Cross already starts a game everywhere else in the shell"),
  while the test still presses Return twice. It needs `TAB` (action::options) and a
  row select. Not fixed here — it is someone else's change and outside this task —
  but it is a real failing regression test and should not sit red.

  I could not bisect it: at HEAD the tree does not build, because `message_view.cpp`
  and friends are untracked files from an earlier session. Stashed, tried, restored,
  and verified the restore against a byte-for-byte backup.

---

## 2026-08-17 (eighth pass) — Typing "hello" on camera, and why it took four tries

Brett asked for a video of the keyboard typing "hello". The keyboard was fine; the
*harness* was not, and the same two faults are why earlier scripted navigation in
this project has been described as "roughly one press in three is swallowed".

**The release was never being read.** The harness reads stdin once per frame, and a
`down`/`up` pair written together is still one read apart — the release was not
seen until the *next* key arrived. The key stayed held, the shell auto-repeated it
(300 ms, then every 50 ms), and one press became **eleven moves**. Proven by adding
a debug line to `osk_overlay::move` that logs every cursor move: a single Down
printed eleven consecutive `OSK cursor: down` lines. Writing the release as its own
write ~50 ms later gives exactly one move per press.

**The background was throttling everything.** With the 4K day-cycle video the
headless shell renders at **~2 FPS**, so even correct input lands frames apart and
the repeat fires regardless. On the spline background it is **~245 FPS**. Measured,
not assumed.

**And the driver script was buffering.** `bash script.sh | ./XMS.bin` gives the
script a fully buffered stdout, so every keypress flushed in one burst at exit and
the timing collapsed entirely. `stdbuf -o0` fixes it. This is why an inline brace
group worked and the same commands in a script did not — a difference I chased for
three runs before spotting it.

All three are now in docs/TESTING.md, and `scripts/osk-type-demo.sh` is the working
driver.

**Instrumentation.** `osk_overlay::move` logs every cursor move at debug level, and
it stays. A scripted driver cannot see the cursor: the focus is a brighter silver
on a silver key, and a detector written to find it locked onto the key gradient and
confidently reported the same cell for every frame. The log is the reliable
channel.

**Engine.** `handle_headless_commands` selected on the raw fd while reading through
a buffered `std::cin`, so a line already sitting in the stream buffer was invisible
and went unprocessed. Fixed to check `rdbuf()->in_avail()` as well. It is a real
bug on its own terms; the *observable* symptom turned out to be cured by the driver
change, so this one is defensive rather than demonstrated.

Result: `hello` typed one key at a time, 1920x1080, encoded to
`openxmb-typing-hello.mp4`.

---

## 2026-08-17 (ninth pass) — The key cursor, and recording with sound

### The highlight was the wrong operation, not the wrong placement

Brett said the highlighted key still looked off. Rather than adjust it by eye, I
measured what the console's highlight *does*: take the focused key, take its row's
median, and difference the two.

The capture picks the focused key out on its own — comparing each cell to its row
median, `g` differs by 32.3 where the next is 6.7. Against that median it is
**+24.4 mean, positive at every height, ratio 1.136** — a uniform blend toward
white of **0.32**, with the key keeping its own gradient.

Ours was doing something quite different: **+63 at the top and −23 at the bottom**,
mean +10.9. It *darkened* the lower half. Because `BUTTON_FORCUS` is a 198×36 bar
with a gradient of its own, and stretched onto a 72×54 key that gradient fought the
key's. It is the list-row highlight — `fullkey_button_list_focus` is what
references it — not the key cursor.

So the cursor is now a uniform white wash over the key. Re-measured: all deltas
positive, lift +27.4 against the console's +24.4, ratio 1.154 against 1.136. Tuned
to 0.285 rather than the console's 0.32 because our key's own gradient is a little
deeper than the capture's and a uniform wash lifts a darker pixel further.

This is the third time a *texture* turned out to be the wrong tool for a job it
looked made for (see §7.5i on the truncated labels). The habit worth keeping: when
placing an asset three ways all fail the same way, stop moving it and measure what
the console's pixels actually do.

### Recording with sound

Headless skips audio along with the window, so the shell had no sound to capture
and the only way to record it was to take over a display. Added
`DREAMRENDER_HEADLESS_AUDIO=1` — engine keeps the audio subsystem, shell keeps the
sound loading — so a headless run now yields frames *and* a live audio device.

Two traps, both in docs/TESTING.md now:

- **`PULSE_SINK` is not honoured.** The stream lands on the default sink whatever
  the environment says. Find it (`pactl list short sink-inputs`, match the client to
  `XMS.bin`) and `pactl move-sink-input` it onto a null sink.
- **Do not just change the default sink.** It would capture cleanly and mute
  whatever Brett is listening to.

Result: 23 distinct sound events captured over the typing run — the cursor moves and
key presses — muxed against the frame dump, cropped tighter on the keyboard.

---

## 2026-08-17 (tenth pass) — Building the side-by-side found a real miss

Brett asked for a picture of ours against the PS3. Making it honestly meant
measuring the things it would show, and the first one was wrong.

**The keycaps are hard right-aligned on the console**: across 30 keys the glyph's
centre sits at **0.78 of the key width**, not 0.5. Ours was centred — 20 texture px
out, and the most visible difference in the picture.

That had been "verified" in an earlier pass by cross-correlating whole key cells
against the capture, which reported a horizontal residual of **zero**. The number
was real and the conclusion was wrong: cell-matching is dominated by the key body
and its gradient, which do line up, and is blind to where the glyph sits inside
them. Measuring the ink's own bounding box says 0.78 against 0.52. Worth keeping as
a caution — a rigorous-looking measurement can answer the wrong question, and the
side-by-side is what exposed it.

Two follow-ons while fixing it:

- `x + (key_w - w)/2` positions the glyph's **left edge**, so the offset moves its
  centre to `key_w/2 + cap_dx`. Setting cap_dx to the full 29 px difference pushed
  the letters off the key; the right value is 20.3.
- The grid drew base-then-cap per key, so a right-shifted cap was painted over by
  the next key's base — the symptom being that pushing the cap right made the
  *measured* glyph move left. The grid now draws all bases then all caps, the same
  two passes the band already needed.

The picture also makes the honest gaps legible, and they are recorded rather than
hidden: the window and panel tint reads bluer than the console's grey-brown, the
title bar lacks its pencil icon and darker styling, and the prediction panel's
frame differs. The remaining content differences — `@#:` against `@/☺`, Line Break
disabled, Copy/Paste present — are the *user-name* keyboard against the *message*
one and are correct for each.

---

## 2026-08-17 (eleventh pass) — The window was a flat rectangle; it is now the console's frame

Brett: *"that's not even remotely the only thing not matching… I'd say you're 70 %
there and the colour is only 10 % of it… go from a different angle if needed."*

He was right, and the different angle was to stop measuring the *capture* and start
using the *frame art*, which I had never touched.

### What I had been ignoring

`osk_plugin` carries the whole window as a **five-row nine-slice** —
`tbase<row>x<col>`, 22 strips. §7.5 documented their existence and their heights
and I had used the heights and drawn everything else as one flat `draw_plate` with
a hairline rim. That is why it kept reading as "close but not it": a single
rectangle cannot express five rows that each have their own fill, their own edge
shading, and rounded outer caps carrying the drop shadow.

Reconstructing the window from the strips alone — before touching any code — and
putting it beside the capture showed the structure immediately:

| row | what it actually is | what I was drawing |
| --- | --- | --- |
| 0 (46) | light grey title bar | light blue-grey |
| 1 (59 / **106** `_3L`) | **near-black** field | medium blue-grey |
| 2 (340) | **light grey** key panel + a **divider column** | dark blue |
| 3–4 (42+25) | dark grey footer | dark blue |

Two things fall straight out of that table. My whole window was **inverted** — the
console is a light grey panel with one dark strip, I had a dark blue box with light
keys on it. And **`tbase2x2` is a divider column**: row 2 has *four* pieces, not
three, and that vertical rule between the key grid and the prediction panel was
simply absent from our render.

### After

The window is drawn from the strips, with `_3L` for the three-line field a message
uses, and a fallback to the old plate when the firmware tree is absent. Panel greys
measured against the capture, mine / console:

    title 147/146   field 67/72   key panel 155/151   prediction 112/110

The prediction plates also had to stop being blue — sampled, the console's are
achromatic (110,110,110) and (96,98,100) while `bar_fill` put ours at (97,107,127).
Their fill values are fitted from two renders rather than reasoned, because these
plates sit over the frame and do not fully cover it: the rendered grey tracks the
fill as roughly 206x + 86. That is noted in the code so the odd-looking constants
are not "cleaned up" later.

### Still open, named rather than hidden

Band key saturation is a little high against the console's, the title bar has no
pencil icon (`osk_icon`, 28x32, now extracted), and the prediction panel has no
scrollbar. Those are the next three.

---

## 2026-08-18 — Working the list, and a better way to find what is missing

Continuing from the three named gaps. The useful move was not fixing them one by
one but **listing all 252 textures in the three OSK plugins and diffing that
against the 24 names `osk_overlay.cpp` references**. Reading the difference finds
gaps far faster than noticing them, and it immediately corrected something I had
written down as fact.

**`LABEL_L2` and `LABEL_R2` exist.** §7.5f said the firmware carried L2/R2 only
together in `LR2_HELP` and so those two pills were drawn by hand. Both ship as
74x28 art like the other four. Corrected in the reference, and all six pills are
now the console's own.

Also now drawn from art: the **`osk_icon` pencil** in the title bar, and the
candidate list's **scroll bar** (`SCROLL_BASE` track, `SCROLL_KNOB` thumb). The
prediction plates went neutral grey to match the capture.

### Two things deliberately left as stand-ins

Both were tried, and both came out worse than what they replaced:

- **The cursor arrows.** `LABEL_UP`/`_DOWN`/`_LEFT`/`_RIGHT` are real 72x54
  keycaps, but mapped onto the key they rendered washed out and mispositioned,
  while the drawn primitives already measure right. Art extracted, not shipped.
- **The `a 0` indicator.** The console builds it from `MODE_BASE` (62x30, two
  cells) plus `MODE_GUIDE_ALPHABET`/`_CAP` and `MODE_GUIDE_NM_H` (29x30 each). Two
  attempts — stretched to the slot, then at natural size centred in it — both came
  out squashed and misaligned. Reverted to the string, which at least reads "a 0".

Shipping a broken widget is worse than a stand-in that reads correctly, and both
are recorded in §7.5l with the art named so the next attempt starts from the
geometry rather than from scratch.

### Still open

The candidate window has its own nine-slice (`CANDIDATE_WINDOW0x0`…`2x2`) and is
still a plain plate here. Band key saturation is still a touch high. Those, plus
the two stand-ins above, are the next four.

### The open list, worked

**Candidate window** is its own nine-slice now (`CANDIDATE_WINDOW<r>x<c>`, 10/19
caps, 9/18 top and bottom) instead of a flat plate.

**Band key saturation** had a single cause. The console's band keys measure
saturation ~38; a solid blit of the same art gives ~77 — *exactly double* — and is
brighter with it (green 214 against 180). Solving
`rendered = a*art + (1-a)*panel` against the 151 panel grey gives a = 0.45/0.46/0.57
from the gold key's three channels, so the console composites them at about **half
opacity** over the frame. One alpha, not three retuned colours:

    gold 172,179,139 / 174,180,143    blue 134,170,179 / 132,164,173
    mint 130,174,154 / 135,173,157                        (mine / console)

**Cursor arrows**, third attempt and this one holds. Two things were wrong at once:

- `LABEL_UP`'s solid arrow sits at x 54..71, y 33..43 — the bottom-right corner —
  under a wide, very soft halo. Blitting the whole texture tinted the halo and
  greyed the key; that was the "washed out". Blitting just the corner put a small
  arrow where the console does not put one: side by side its arrows are larger,
  vertically centred and a muted navy. So the art is *not* what the band uses, and
  primitives now carry it at the console's measured size, position and ink.
- The primitive itself was a stack of horizontal slices. At ~14 px tall every slice
  is sub-pixel, so the arrow came out striped and pale — and raising the slice count
  made it *worse*, which is the tell that the primitive was wrong rather than its
  resolution. It is one `draw_quad` with its far edge collapsed to a point now:
  exact, six vertices, no seams.

**Pad pills** are drawn at the art's natural 74x28, which is the principled scale:
the canvas is fixed-width and the pill inside it is not — `LABEL_L1` occupies
x 5..32 of the 74, `LABEL_SELECT` x 5..71. Blitting 1:1 onto a 72 px key therefore
sizes every pill correctly by itself. Scaling the canvas up to make L1 "look right"
made SELECT and START overflow and swallow the arrows under them.

### Still open

The **`a 0` indicator** is still a string. `MODE_BASE` (62x30, two cells) plus
`MODE_GUIDE_ALPHABET`/`_CAP` and `_NM_H` (29x30) is what the console builds it
from, and two attempts at fitting that into the slot this build gives it came out
squashed. The slot geometry needs measuring off the capture first, the way the band
and the frame were.

### The scale, and why every label was too light

Brett: *"work on the text looking different idk how to explain it. Looks darker
text maybe shadows behind it."* It was neither weight nor shadow. Two constants
were wrong and had been hiding each other.

**`osk_scale` was 0.652 and is exactly 2/3.** Four bands of the console window say
so at once — divide the measured pixels by 2/3 and §7.5's texture figures come
back: title 45.8/46, field 59.3/59, key field 339/340, lower bar 42/42. The grid
then falls out without being fitted: columns measure 48.000 px (72 x 2/3) with the
pitch holding to three decimals across all ten, rows 35.98 (54 x 2/3). 0.652
survived because it was paired with a compensating window width of 954; the window
measures 622.0 px and the grid 480.0, which ten 72 px columns satisfy at **933**.

**The colours are linear.** The shell renders into a `B8G8R8A8Srgb` framebuffer,
so `label_colour = 0.068` — written because "the ink measures 17/255" — actually
lands at 75. Our keycaps bottomed out at 67-68 against the console's 38-41, and
that is the whole of "the text looks lighter".

Worth recording that the two obvious explanations were both wrong, and how they
were ruled out rather than argued about:

* *A lighter font.* The ink bounding boxes match the console to **0 px median in
  both axes** across all 39 shared keycaps, and FreeType reaches full coverage
  rasterising the same Rodin at the same size.
* *The 32 px atlas minified to ~18 px on screen.* Rendered the same frame at
  1440p, where the glyphs are magnified instead: peak coverage 0.720 against 0.721
  at 720p. A ceiling that does not move with resolution is not a sampling loss.

Setting the label to pure black then made the darkest keycap pixel **0**, not the
~55 an incomplete-coverage blend would leave. Coverage was always reaching 1.0.

### Where the keycaps land now

Median over all 39 shared keys, ours against the console:

    dx -0.28 px    dy +0.25 px    width 0    height 0    ink floor 0    mass -3 %

The 6 px left bias measured last pass was mostly the grid being 2 % narrow, not
the offset; with the scale fixed, `cap_dx` moved 20.3 -> 21.0 and that was all of
it. The vertical was real: 3.1 -> 7.2.

Also this pass, all measured the same way: grid keys composited at **alpha 0.445**
(one constant fits the whole gradient; solid they peaked at 237 against 197); the
candidate window's rect corrected to an 8 px gutter, a 17 px right cap and
grid + 15 tall; the band arrows reshaped — they are 12x7 and 8x12, flattened along
their own axis and sitting at 0.68 of the key width, not 13x13 centred; `@#:`
written on the symbol key, which is what the console does whatever
`MODE_SYMBOL_PICT` contains.

### Still open

The **focus** is a wash and the console's is not. Its lift tracks the key's
brightness — 27.7 over a 147 pixel, 33.7 over a 197 one, a ratio near 1.18 — where
a blend toward white lifts the dark end further. Fitting a blend to those two
points returns a *negative* alpha, so no single-colour alpha can do it; the
console is multiplying or screening and the renderer does not expose either. The
0.38 here matches the mean lift (29.1 against 29.9) and leaves the shape wrong.

The **`a 0` indicator** is still a string, unchanged from last pass.

The band's **last two keys** (copy and paste) sit under the candidate column on the
console, so its lower band is wider than the grid. Ours stops at the grid's edge
and has a "Line Break" key where the console's upper band ends blank.

### The extractor was eating 16 bytes

The single most productive find of this pass, and it was hiding behind a wrong
conclusion in our own docs. §7.5i had written off `EN_LABEL_*` and `MODE_GUIDE_*`
as shipped-broken — `EN_LABEL_MODE` decoded to "Input Mod" and half an "e" — and
so the band's words and the mode indicator were being drawn as strings.

They are not broken. Every uncompressed GIM in the three OSK plugins starts **16
bytes later than its header says**, so each row came out rolled left by
`16/bytes-per-pixel` columns with the overflow wrapped round. At 140 px on a 144
pitch that is exactly one lost letter; at 29 on a 32 pitch it splits a glyph in
half. The DXT path in the same file had already found the identical
off-by-one-alignment-unit and worked around it — the uncompressed path just never
did.

Everything decodes now, and the band, the `a 0` indicator and the clipboard keys
are the console's own art: `Input Mode`, `Enter`, `Space`, `Backspace`,
`Line Break`, `a`, `A`, `0`.

### The focus, finally

Not a wash over the cap. **The focused cap is nearly opaque** — 0.925 where its
neighbours are 0.445 — with a light wash over it. That is why every wash-only
model failed: on the console the lift *grows* with the key's own brightness
(+30.7 over a 147.7 pixel, +39.6 over a 195.8 one), and fitting a blend toward
white to those two points returns a negative alpha. Raising the cap's opacity does
it naturally, because the art it reveals is brighter than the field at the bottom
of the key and darker at the top.

Closed against our own renders rather than a model of the art — two frames with
known parameters recover the cap's per-row alpha and colour as the renderer
actually samples them:

    cap 0.925 + wash 0.150                      rms  3.33
    cap 0.945 over a white plate at 0.30        rms  6.36
    BUTTON_FORCUS x2 under, cap at 0.860        rms  8.57
    cap at key_alpha, white wash over (before)  rms 13.73

Rendered, it lands at **5.8** against the unfocused key's own 4.7. The wash goes
down as two overlapping rects, one inset horizontally and one vertically at half
strength, because a single full-rect wash squares off the corners the cap rounds —
visible at 10x, and the reason the focused key still looked like a white block.

`BUTTON_FORCUS` is not involved in any of it. Its *shape* was always right, which
is why it kept nearly working.

### Also this pass

`draw_image_uv` takes a plain screen fraction; three call sites divided by the
aspect ratio and squashed their icons to 56 % width. Frame and candidate-window
caps are anchored by their **solid** width with the drop shadow hanging outside,
which recovers the 9 px our window was short. No scroll bar with an empty list.
Copy and Paste restored, Paste greyed the way the console greys it.

### Still open

The console's upper band ends blank where ours says `Line Break` — its capture is
a *username* field, single-line, so `RETURN` is disabled there. Ours is a message
compose, so the key is legitimately live. Not a mismatch to fix; worth a check
once the OSK knows whether its caller is multi-line.

### Closing the difference map

With the extractor fixed and the focus solved, the remaining work was measurement
against an aligned difference map — same cursor cell in both frames, the console's
grid origin on ours, absolute difference per pixel. Mean absolute error over the
key field and band went **12.7 -> 11.2** of 255 in this pass, and the map is what
picked each item:

* the L1/L2/SELECT/START pills sat 2 px right and 3 px low — the console's badge
  overhangs the key's top edge rather than sitting inside it;
* △ and □ were the *shell's* button glyphs, a bare white outline where the console
  has a dark rounded badge with the shape in it. `LABEL_TRIANGLE` / `LABEL_SQUARE`
  are 74x28 on the identical canvas as the pills, so they place themselves;
* the mini-keyboard's 3x3 was 23x17 against the console's 19x14 — the art blitted
  at full key size, where the console draws it at 0.82;
* `@#:` was a string 23 px wide against the console's 29. It is `MODE_SYMBOL`, and
  the art lands on the console's x to within 0.3 px by itself;
* `a/a` and `a/A` were 3 px right and 4 px high;
* "Prediction" was 58 px wide against 51.

Everything above is now within a pixel or two, measured. What is left in the map
is glyph antialiasing at the 1 px level, which is where the keycaps already were.

### The keyboard's other modes

Brett: *"start clicking buttons and see it switches all the keys to a new menu."*
Driven on the console through `oskrun.sh` and read off 1920x1080 grabs, which are
now in `docs/ref-osk/` as the ground truth. Four modes behind the band's gold
keys, and three of them were open items:

**`a/à` is a whole second table**, not a dead key and not a per-letter cycle. All
forty cells are replaced and pressing it again puts the alphabet back. Transcribed
into `accented` and checked by `osk-layout-test.py` against a second copy of the
transcription, so the source and the capture cannot drift apart quietly.

**`@#:` opens a symbol palette, and its contents are a rule.** The **32 ASCII
punctuation code points, in order, seven to a row** — so the source generates them
from four ranges rather than transcribing 32 characters by hand. §7.5c had this
down as "a 7x7 scrolling grid whose per-cell characters are in no resource": the
grid is 7x7, it does *not* scroll, the cursor wraps vertically at the last used
row, cross inserts and closes, and the characters were in the console all along.
The panel is 328x328 at 114/255 with 42 px cells — and very nearly opaque, which
does not look it: regressing what it renders against what is behind it over its
two empty rows gives a slope of 0.035.

**`a/A` was already right.** The shift table in the source matches the console cell
for cell, which is the first time that has been checked against anything but the
firmware extraction.

**SELECT cycles `a 0` / `URL`** for a user-name field: in URL mode `'` becomes `-`,
`,` becomes `/`, `?` becomes `_`, and the accent key goes blank and dead. Not
implemented — which mode a field offers is a property of the caller, and this
build's callers do not declare one. Recorded in §7.5p with the tables.

Two things fell out along the way. The **mini-keyboard key opens a different
window** — `oskpanel_plugin`'s multi-tap phone keypad with its own band and a
candidate strip along the bottom — captured but not implemented. And the
**candidate window populates**: typing `t` fills it with `t, the, to, that, this,
they, take, taken`, so the console does ship prediction for English and our empty
list is a scope decision rather than a likeness.

`œ` (U+0153) rendered blank at first: the engine's glyph atlas pre-populates ASCII
plus Latin-1, and U+0153 is outside both. Added there — the same silent drop that
had eaten a trademark sign once before.

### Documented the method

`UI-REPLICATION.md` at the root, and hard rule 10 in `CLAUDE.md` pointing at it.
Nine rules covering what this project actually cost: render at the reference's
resolution, fit the grid sub-pixel before measuring anything relative to it, solve
for composite alpha instead of retuning a palette, remember that shader colours
here are **linear**, recover the renderer's own behaviour from two renders rather
than modelling the art, work a tiled difference map top-down, measure ink and not
cells, and let console art place itself. Each rule names the specific wrong
explanation it would have killed.

### What the blanks are

Brett asked whether the keyboard's empty keys ever fill. They do, and listing the
plugin's textures against the ones any capture uses is what settled it:

    gold, right of `@#:`        FUNCTION_JP_ABC   — あいう, the script switch
    blue, right of Space (x2)   EN_LABEL_RETURN   — Line Break
    mint, right of the 10-key   MODE_OPTION       — a wrench, options

`MODE_OPTION` is the proof rather than the guess: the **mini keyboard shows the
wrench in the same band position the full keyboard leaves empty**. And URL mode
blanks the `a/à` key while you watch. They are per-context keys, focusable and
inert, not spacers.

Two corrections came out of the same directory listing, which is the lesson:

* **`MODE_GUIDE_ALPHABET_ACCENT` exists.** §7.5p had concluded there was no accent
  indicator and drew `à` as text. There is one — and an `_ACCENT_CAP` beside it.
* **`MODE_10KEY` is not `MODE_FULLKEY`.** The key switches *to* the ten-key so it
  carries the ten-key's icon, a clean 3x3; `MODE_FULLKEY` is the
  4x3-with-a-spacebar the mini keyboard shows to come back. At natural key size
  `MODE_10KEY` measures 19x14 against the console's 19x14 — the 0.82 scale that
  had been fitted to this icon was compensating for the wrong picture.

Also now on record: the plugin carries **eighteen locale label sets** and fifteen
mode indicators, so the English keyboard is a small corner of it.

### The sound was fine; the recorder was not

Brett heard the cursor sounds doubling or lagging in the demo video. They do not
double: five deliberate presses 0.95 s apart give **exactly five onsets**, and one
cursor sound is a clean 40 ms transient with no tail (rise at 20 ms, peak at 25,
noise floor by 60).

The fault was mine, in the recording script. It derived the frame rate as
`frames / wall-clock`, and the wall clock started before the shell did — so it
counted two-odd seconds of Vulkan init and asset loading in which no frames were
written. The video therefore played ~1.5 % slow *and* the audio began ~0.74 s
ahead of the first frame, so every sound landed before the keypress that caused it
and the gap grew across the clip.

Rewritten to take the rate from the frames' own mtimes and to offset the audio by
the recorder-to-first-frame gap. Verified rather than assumed, by tracking the
focused key's x centroid (it jumps one cell per move) against the audio onsets:
**+0.02 s mean offset, −0.05 s change over 11.6 s** — inside the sampling
resolution. Written up in `docs/TESTING.md`.

The new clip also drags the keyboard with the right stick mid-typing, so the card's
body and the keyboard's own field are both visible while the last characters go in.

### Three of the keyboard's four sounds are one file

Brett asked to hear the console's keyboard sounds to check them against the demo.
Decoding the firmware VAGs and hashing the results settles something §7.5 had only
inferred: `snd_cursor`, `snd_decide` and `snd_oskenter` are **byte-identical** —
sha256 `52d2b1a220bb…`, 39 ms, 48 kHz stereo, peak 0.094. Only `snd_oskcancel`
differs, and it is quieter and duller.

Two consequences. Our OSK plays `ok.wav` (`snd_decide`) on a cursor move where
§7.5's table says `snd_cursor` — which reads as a bug in the source and is not
one, because the two files are the same bytes. And fast typing genuinely does
sound repetitive on the console: every move, every keypress and the accept are the
same 39 ms click.

Still inference, and still worth capturing one day: *which* sound the console
plays on *which* OSK event. The sample identity is measured; the event mapping is
not, and the one attempt to record it ended with the scripted navigation shutting
the emulated console down.

### The OSK sound table, measured at last

§7.5 had the keyboard's four sounds as inference from the XMB's shared sound
model, with a note that the one attempt to record them ended with the scripted
navigation shutting the emulated console down. Recorded now, one event at a time,
with RPCS3's audio stream moved onto a null sink:

    right on the d-pad   A 0.687 / B 0.278   peak 0.0937
    cross on a key       A 0.695 / B 0.277   peak 0.0937
    START                A 0.716 / B 0.309   peak 0.0937
    circle               A 0.247 / B 0.793   peak 0.0415

Cosine similarity of magnitude spectra against the decoded firmware samples. The
two references score 0.147 against each other, so the test discriminates; silence
scores 0. The peaks land on the samples' own — 0.094 and 0.042 — so unity gain,
nothing in between. **Move, keypress and accept are waveform A; only cancel is B**,
and four driven events gave four onsets, which settles one-press-one-sound on the
console rather than in our render.

Getting a signal at all took two non-obvious fixes, both now in `docs/TESTING.md`:
the capture profile has `Master Volume: 0`, which yields a running sink-input that
emits digital silence; and a second `oskpad.py` daemon had been left alive, so
presses went to a uinput device the emulator was not bound to — the daemon logged
"pressed right" and the screen never moved.

### And on video

Recorded the console's screen and its audio together — `wf-recorder` on the
headless sway output with `--audio=ps3rec.monitor` — driving ten events 1.25 s
apart. Ten onsets came back at 38.58 / 39.84 / 41.09 / 42.35 / 43.59 / 44.84 /
46.09 / 47.35 / 48.59 / 49.86: the drive interval to two decimals, nothing
doubled, nothing dropped, on the console itself.

Worth remembering: `wf-recorder` takes `--audio=<device>`, not `-a <device>`. With
a space it treats the argument as absent and silently records the *default*
source.

### The field, and the prediction list

Three things Brett spotted in the console capture that we did not have.

**The caret is a green underline**, not a white vertical bar: 8 x 2 texture px
sitting 7 px below the baseline, under the character to the *left* of the
insertion point, in (115, 184, 49). It blinks 20 frames on / 19 off at 20 fps —
0.5 s each way, which is the 1 Hz ours already used, so only the shape and colour
were wrong.

**There is an end-of-text marker** and it is always there, empty field included: a
hollow left-pointing triangle, 13 x 19 with a 1-2 px stroke, grey 188 against the
text's 214, 4 px past the last glyph. Drawn as three thin quads, because the
bundled font has no U+25C1 — the same reason the band's arrows are primitives.

**The candidate list fills as you type.** Rows at 26.7 px, first row 14.5 px below
the window's top, text inset 10.5 px, 233/255 white, eight visible, first entry
being what you typed. §22 keeps *Sony's* engine out of scope and that still holds —
it is a Japanese-first IME with conversion — but what the console *shows* is a
frequency-ordered prefix list, and an empty grey rectangle was never the likeness.
`assets/osk/prediction-en.txt`: 1305 common English words, ours to be wrong about.

### And the sounds do match

Put ours through the identical test used on the console — cosine similarity of
magnitude spectra against the decoded firmware samples, which score 0.147 against
each other:

    console (RPCS3)       vs A 0.687-0.758   vs B 0.25-0.31    peak 0.0937
    OpenXMB (SDL_mixer)   vs A 0.766-0.829   vs B 0.245-0.253  peak 0.089-0.094

Ours scores **higher against the reference than the console does**, which is the
right answer rather than a suspicious one: we play the decoded WAV directly, where
the console's has been through the emulator's mixer and resampler. Four driven
events, four onsets, in both.

### The message screens, measured as far as they can be

Brett asked for the keyboard's method on the message box. Most of it applies; one
part of it cannot, and that is worth stating first.

**The overlay loop is not available for this screen.** Driven to the XMB on the
capture rig, the Friends column is present and **empty** — the Message Box needs a
signed-in PSN account. Sony's guide has no screenshot of it either (`sendmsg`,
`checkmsg`, `protectmsg`, `deletemsg` carry no illustrations). So there is no
frame to difference against, and the MAE-11 loop that closed the keyboard has
nothing to run on. Anyone claiming 1:1 here is claiming something unmeasured.

What the method *did* give:

**The firmware's own art, extracted and profiled.** `friendim_plugin` and
`friendml_plugin` carry 41 textures; 17 are now installed and used. Every one had
been a rounded rectangle at an invented alpha. The instructive one is
`tex_message_field`: 42x42, white, alpha 0 at the edge and 255 one pixel in,
decaying to 0 over ten — **a frame with a transparent centre**. Ours painted a
0.10 white fill inside it that the console does not have, so the card behind was
never showing through.

**The RCO object tree**, dumped with `rcomage --ini-dir`, gives `send_page` and
`recv_page` element by element. Its positions are all zero — the layout is set at
runtime by `SendController` / `RecvController`, so it lives in the `.sprx`. That
is the remaining source, and it is a Ghidra job.

**The one hardware capture we have**, normalised for the television's overscan
(its card centres at 0.554, not 0.5), gives proportions relative to the card, and
two structural corrections came out of it: **reading, the header rows are ruled
rather than boxed** — ours used the *send* page's treatment, where the rows really
are edit boxes — and **the overflow arrow belongs centred below the body box**, not
inside it against the right margin.

Also added `--message-demo`, because the read screen had no way to be rendered at
all outside a live Discord session, which is why it had gone unchecked.

### Still open

The `.sprx` is where the real positions are. Everything above is art and
proportions; the absolute layout is still Brett's eyeball measurements off his own
captures, and they are the best source we have until either PSN comes back or
someone reads `RecvController::OnActivate`.

### The object tree was worth pursuing, and it caught me out

Dumped `friendim_plugin`'s tree properly and counted: **111 objects carry geometry
attributes, exactly 2 are non-default** (the scroll bars, 8x172). Positions are
runtime, set by `SendController` / `RecvController`, so they are in the `.sprx`.
That much confirms what I said earlier — but the *structure* it does carry
corrected two things I had just done:

* **Both pages rule their header rows** — `edit_to_line` / `edit_title_line` on
  send, `edit_recv_to_line` / `edit_recv_title_line` on recv. I had ruled the read
  page and boxed the send page an hour earlier, reasoning that the send page's
  rows are `EditBox`es. They are, and the console rules them anyway.
* **`tex_message_field` has zero users** and `recv_body_plane` has no image, so
  there is **no box around the body**. I had wrapped it in `tex_message_field` on
  the strength of the hardware photo — what that photo shows is the four `tex_line`
  rules plus the card's edge. Removed.

Also from the tree: `tex_bottom_button_focus` has zero users, so a focused button
is not a second texture; every `Text` on both pages is size 10 with a (4, -5)
shadow at 0.25 grey. Our focus treatment is now marked in the source as the one
thing on this screen still invented.

### PSN, tested

RPCS3's `PSN status` was `Disconnected`. Set it to **`Simulated`** — the
emulator's own offline mode, which reports a signed-in session without contacting
anything — and rebooted. The Friends column is **still empty**: a simulated
sign-in is not a provisioned account, and the Message Box reads np data out of
`dev_hdd0` that is not there. Setting restored. So the difference-map loop stays
unavailable for this screen, and that is now a tested statement rather than an
assumption.

### Into the binary

Decrypted `friendim_plugin.sprx` with `rpcs3 --decrypt` and resolved its handler
table: the RCO's `RecvController::OnActivate` names are in the PRX as strings,
each followed by a function descriptor whose first word is the entry point.
**65 handlers**, now in `docs/data/friendim-handlers.json` — a symbol map for
these screens that did not exist before.

Then decoded the float loads in eleven of them, resolving base registers through
`lis`/`addi`/`ori` and reading each constant out of the image. **Three floats
across all eleven**: 0.2 and 100 in `Recv::OnActivate`, 200 in
`Send::OnEditFocusIn` — an alpha and two durations, not a coordinate among them.

So the answer is a firm negative: the positions are in neither the RCO (2
non-default values out of 111 objects) nor the controllers. The plugin sits on the
shared UI framework and the layout is *computed* from the object tree plus that
framework's defaults, so there is no per-screen coordinate table to find. Getting
real numbers would mean instrumenting the framework at runtime, which needs the
screen to render, which needs PSN.

Worth having anyway: the decrypt-and-resolve recipe works on any vsh plugin, and
the handler map is the entry point for anything else these screens need.

### The compose screen is 1:1 now

I had written this screen off as unmeasurable — the console will not render it and
Sony's manual has no illustration. Brett said to look for a good image anyway, and
he was right to. Sony published a 48-second tutorial, "Creating a PSN Message", as
a **1920x1080 direct capture**: no camera, no television, no overscan, and its card
centres at 0.5009 of the frame, which is what proves it.

That put the keyboard's whole method back on the table, and the screen turned out
to be built on a **48-pixel module** — the rule ladder, the row heights and the
Send button are all one number. Expressing the card that way instead of as a pile
of independent offsets is what made the rest fall into place.

Measuring our render exactly as the console's was measured, across every
horizontal rule on the screen:

    console   0.1815  0.3380  0.3833  0.4278  0.4722  0.5167  0.5611  0.8139
    ours      0.1819  0.3389  0.3833  0.4264  0.4708  0.5153  0.5597  0.8139

**Mean absolute error 0.9 px at 1080p.** Horizontally the card edges are within
2.5 px, the "To" label is exact, the value column within 1 px, the Send plate
within 5 px.

Corrections along the way, all measured rather than adjusted by eye: the card was
0.552 of the screen wide and is **0.379**; the value column sat 0.026 too far
right; the body rules were spaced by dividing the leftover height by four, so the
ladder drifted whenever the card moved.

**The focused row** is a rounded border and nothing else — the interior reads 81
against the card's own 81, so there is no fill, and ours was painting a 0.10 white
wash inside it. It **pulses at 2.5 Hz** in a triangular ramp between 85 and 250,
sampled at 30 fps. That was the last thing on this screen marked "ours"; it is
sourced now.

### Second pass on compose: the things one frame cannot show

Brett called it at 70 %, and the gap was everything that needs *more than one*
frame. Sony's tutorial is 476 frames at 10 fps; filtering for "card present,
keyboard absent" gives three clean runs covering Subject focused, body focused and
nothing focused.

**The attachment button was simply missing.** A paperclip sits low in the card on
every send-page frame — `attach_init_button` / `Base_Clip` in the RCO, drawn at its
natural 100x60, centred, top edge 0.6546. It is a focus stop between the body and
Send. Its centre now lands within **0.4 px** of the console's.

**The body's focus box is not the body.** Measured with the body lit: x 648..1277,
y 472..653 — starting ten pixels below the first body rule, bottom edge exactly on
`first_rule + 6 modules`, framing the four text lines. Ours ran from the subject
rule to the card's bottom, a bright slab over half the card. And the border is a
**6-pixel band peaking at 215**, where ours was one pixel at 114.

**The card was four times too strong.** The console's lifts its background by ~12
counts; at `tex_back_paper`'s own 0.40 alpha ours lifted by 48. Solving the
composite gives 0.071, so the tint is **0.18**.

**Type.** Size was already exact — 0.0222 of the frame in both. Weight was not:
labels were drawn at 0.82 where the console uses full white for both label and
value, which made our text 15 % lighter. And the shadow was inverted — the RCO's
`shadowRed = 0.25` at full alpha renders a *light* ghost, while the console's is a
dark halo that takes the card from 80 down to 58 two pixels below the baseline.
The resource's numbers are in some other space; the render is the source.

That last one is the lesson of the pass: a T2 resource is not automatically better
than a T1 measurement. The RCO told the truth about *structure* — which elements
exist, which art they use — and lied about the shadow.

### Three fixes, one of them not about pixels

**The body rules faded out at the edges.** They should not: measured across three
frames each spans the card's full inner width and lifts it by a flat 40 counts end
to end. Ours ramped them to zero at both ends because `tex_line`'s own alpha ramps
— which is the reason to stretch only its middle, the treatment the header rules
already used. All six rules go through one path now.

**The card is at 0.30, not 0.18.** The 0.18 was solved against the console's
near-black wallpaper; on the day wave the same alpha reads as glass. Slightly cool
and off-white so it greys what is behind it.

**The recipient is not a focus stop.** The console fills `To` from the caller —
"Send Message" on a friend, or a reply — and `editbox_to` is only reachable through
`select_page`, the picker. You never type an Online ID into this card. Ours had
`to` first in the ring, so the cursor opened on a row the console does not let you
edit.

That last one is worth keeping as a *method* note. The frames were right; the
labels I put on them were wrong, and no amount of measuring would have caught it —
I was comparing the console's Subject-focused state against our To-focused state
and calling the difference a layout error. Brett caught it by knowing how the
screen is actually used. Measurement settles "what does it look like"; it cannot
settle "what am I looking at".

---

## 2026-08-20 — Do Not Disturb, read state both ways, and two races

Four things Brett asked for, all of which turned out to hang off the same root
cause: **the Friends surface had grown a write direction, and several places were
still written as though it only read.**

### Read state now flows both ways — and the stuck envelope is gone

`_acked()` and `on_raw_message_ack` had been written but never run. Both are
sound, and the mechanism is now sourced rather than assumed: discord.py-self's
`ConnectionState._parse_ready` walks `read_state.entries` out of the READY payload
into `ReadState` objects (`state.py:1653-1658`), so `channel.read_state.last_acked_id`
*is* populated for DM channels. A channel with no entry falls back to
`ReadState.default`, whose `last_acked_id` is 0 — which reads as unread, the safe
direction.

**Measured on the real account, before and after.** The sidecar that had been up
16h 20m — started before the fix — reported **6 unread, all from Aurora**, which
is Brett's "stuck count that never clears because I read them in Discord". After
`systemctl --user restart openxmb-discord-friends.service`: **0 unread**, gateway
READY, 93 friends. That is the bug, reproduced and then observed to go away.

The **reverse direction was missing entirely** and is the more interesting half.
`src/messages_socket.cpp` has always sent `{"cmd":"mark_read"}` when a message is
opened; the sidecar's `on_command` had no branch for it, so it was silently
dropped. Read state therefore only ever flowed *into* the XMB — reading your mail
here left the envelope lit on the phone. It now resolves the message to its DM
channel from the snapshot it already holds and calls `read_state.ack(id)`: one
HTTP write, no fetch, and short-circuited when the message is already read, so
opening the same message twice writes once.

### Do Not Disturb, and why the old fold was wrong

`dnd` folded into Not Available (FRIENDS.md §1.4b, 2026-08-15) and the reasoning
was good at the time — the console has no third state, and inventing one leaks a
Discord concept through the seam. It only broke once presence could be *written*:
the fold was lossy, so Not Available had no unambiguous word to publish back, and
it published `dnd`. **Choosing "Not Available" in the XMB showed everyone else a
red dot.** A round trip did not land where it started.

Do Not Disturb is now its own state, on the same footing as Offline. The mapping
is 1:1 and reversible in both directions, and the seam still holds — the shell
sees `do_not_disturb` and never `dnd`. On the live account the split immediately
resolved **4 people to Do Not Disturb and 3 to Not Available**, seven who had all
been wearing the same amber clock the day before.

**The badge is generated, not extracted**, because the console ships no
`tex_indi_*` for a state it does not have. `tools/ps3-assets/make-dnd-badge.py`
takes the console's **own 26 px disc alpha mask verbatim** and repaints it, so
size, rim softness and antialiasing are identical to the shipped badges *by
construction* rather than by eye — which is the only way to satisfy "same visual
weight" without inventing a number. Only the fill (Discord's `#ED4245`) and the
bar are new; the bar is the console's own glyph grey (203,204,203) at 12×6, the
12 px being the measured ink box of `indi_offline`'s X. `fetch-ps3-assets.sh`
runs the script, so a re-fetch reproduces it instead of dropping it.

Two numbers in that recipe were got wrong first and are worth recording. The
disc's continuous centre is **14.0, not 13.5** (its ink is x1..26 of a 28 px
canvas, i.e. `[1, 27)`), and the bar's thickness has to be **even** — an odd one
straddles half-pixels and renders as a soft grey smear instead of a hard edge.
The downsample is `BOX` rather than `LANCZOS` for the same reason: an exact area
average keeps a fully-covered run at 255, where LANCZOS rings and leaves a halo.

### Two races, both reproduced before being fixed

Brett reported the status icon "bugging out and showing the wrong icon when
setting it". There were **two** independent causes, and the regression tests were
run against the unfixed code and seen to fail in the exact shape he described
(CLAUDE.md rule 9):

1. **The settings cache is stale for a round trip.** `_me()` reads your status out
   of `client.settings`, which Discord only updates when it *echoes the change
   back*. In between, any unrelated event — a friend's presence, an avatar
   landing — calls `rebuild()` and republishes your row from the stale cache,
   undoing the shell's optimistic edit. A published status now outranks the cache
   for `PRESENCE_ECHO_GRACE` (10 s); bounded, so a status changed in the real
   Discord client is still picked up. Unfixed, the test reports `online` one call
   after setting `dnd`.
2. **A running game silently downgraded a chosen status.** `map_status` promotes
   anything played to In Game, which is right for a Friend — the console puts the
   game title where the status word goes — and wrong for you, because you *chose*
   Do Not Disturb. Discord keeps your red dot and shows the game underneath, so
   your own row now does too. Unfixed, the test reports `in_game`.

The same stale cache had a third victim: `set_presence(None, comment)` reads the
status back to preserve it, so **setting a comment while in Do Not Disturb
published `online` and reset your status.** Unfixed, that test reports `'online'
!= 'dnd'`. This is the same bug as the one fixed earlier the same day ("making a
comment always changes status to online") — that fix moved the read to the right
*place* and this one makes it read at the right *time*.

### And the shell stopped notifying Brett about Brett

`shell::poll_notifications` iterated the whole provider list, which carries your
own `is_me` row, so signing in raised *"Brett is now online."* at Brett. Skipped
now — before the seen-map is written as well as before the toast, so the row
cannot leave a late transition behind.

### Verified

* `selftest.py` **all good** — 9 mapping, 7 activity-split, 9 presence, 12
  protocol, 2 mark_read. The presence and mark_read groups are new.
* Each new test **seen to fail** against the reverted fix before being trusted.
* Build clean at `-j4`, no `-Wswitch` warnings after the enum gained a member.
* Headless against `--fake`: the shell logs the DND badge loading, and the Friends
  column renders **Ironwood** with a red disc and horizontal bar between
  Bluebottle's in-game blue and MidnightRun's amber clock.
* Live account: unread 6 → 0 across the restart; 4 `do_not_disturb` / 3
  `not_available` where there had been 7 identical rows.

**Not verified:** the live `read_state.ack` HTTP call. `mark_read` is proven end
to end over the socket against `--fake`, and the real path short-circuits when a
message is already read — so with the box now at zero unread there is nothing to
ack, and manufacturing an unread message on Brett's account to exercise it was not
worth it. The API is the one the library documents for the purpose.

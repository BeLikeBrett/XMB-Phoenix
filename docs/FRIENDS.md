# The Friends category — the console's design, and backing it with Discord

Two halves, deliberately separated:

1. **What the PS3 does** — firmware-sourced, tier **T2** unless marked
   otherwise. This half is permanent and backend-agnostic.
2. **How Discord fills it** — an implementation choice that can change without
   touching part 1.

A friend with a name, an avatar, a status and a message is the same data model
whoever supplies it. Keep the seam between the halves clean and the aesthetic
work survives any backend decision.

---

# Part 1 — What the console does

Sources: `explore/xmb/category_friend.xml` (the column definition),
`explore_category_friend.rco` (170 strings, 47 textures), `friendim_plugin`
(129 strings — messaging), `friendml_plugin` (message list), `avc_plugin`
(audio/video chat), and `system_plugin` for notifications (§7.2).

## 1.1 The column is a set of queries, not a static list

`category_friend.xml`, in document order. This *is* the row order:

| Key | Source | What it is |
| --- | --- | --- |
| `seg_fixed_items` | `sel://localhost/nplogin` | sign-in / account items |
| `seg_new_chat` | `sel://localhost/newchat` | start a chat |
| `seg_avcroom` | `sel://localhost/avcroom` | audio/video chat room |
| `seg_chat` | `chat://localhost/roomlist?` | the chat room list |
| `seg_message_box` | `sel://localhost/npaccount` | the message box |
| `seg_nas` | `sel://localhost/nplogin` | **`focus_priority = -1`** — deliberately never the default selection |
| `named` | `xcb://…friend_named` | friends sorted by name |
| `presence3` `presence6` `presence5` `presence4` `presence2` | `xcb://…friend_presence` | friends grouped by presence |

Two more views exist outside the main list: **`Ignore`** (the block list,
sorted alphabetically) and **`Played`** (players you have met, sorted by
`-timeCreated` — most recent first). There is also a `root_hide_friend` view,
i.e. the whole friends section can be hidden.

## 1.2 Presence is the organising principle

Friends are **grouped by `Person:Common.stat.status`**, and the group order is
**3, 6, 5, 4, 2**. Within a group:

- groups **3, 6, 5, 2** sort by `Person:Common.titleForSort` — alphabetical
- group **4** alone sorts by **`-Person:Common.stat.time`** — most recent first

That one exception identifies group 4 as the **offline** bucket, and it is
corroborated by a whole string family that exists only for offline friends:

```
msg_last_signin_minute_ago     Last Sign-In: %1 Minutes Ago
msg_last_signin_hour_ago       Last Sign-In: %1 Hours Ago
msg_last_signin_day_ago        Last Sign-In: %1 Days Ago
msg_last_signin_month_ago      Last Sign-In: %1 Months Ago
msg_last_signin_more_than_2year_ago   Last Sign-In: 2 or More Years Ago
```

**So the rule is: online friends first, grouped by state and alphabetical
within each state; offline friends last, most-recently-seen first, each
captioned with how long ago.** That is the behaviour to reproduce.

Status vocabulary, verbatim: `msg_online` = **"Online"**, `msg_afk` =
**"Not Available"** (*not* "Away"), `msg_status` = "Status".

## 1.3 The status indicators — the visual vocabulary

Eight discrete indicator textures in `explore_category_friend`:

```
tex_indi_Sign_in    tex_indi_Sign_out   tex_indi_AFK      tex_indi_Game
tex_indi_Message    tex_indi_NewRoom    tex_indi_Me       tex_indi_None
```

Sign_in / Sign_out / AFK / Game are the presence states; Message and NewRoom
are activity badges; Me marks your own card; None is the empty state. Mapping
each to a specific numeric status code is **not yet confirmed** — the codes and
the indicator names are known separately and have not been observed together.

## 1.4 The friend card is composed, not one texture

```
item_tex_FriendCardLROUND    item_tex_FriendCardLSQUARE    item_tex_FriendCardR
```

A **left piece in round or square variant**, plus a right piece. All three are
**54×57** and are frame/mask shapes rather than art — LROUND is a rounded-square
ring, LSQUARE its square counterpart. The round/square choice is the avatar
treatment, and avatars render as rounded squares (§7.4b).

**The default avatar ships at two sizes, and the smaller is the one a row
wants.** `tex_Avatar_Default` is **178×178** in `explore_plugin_full` — the
figure §3.1 records — but **128×128** in `explore_category_friend` itself (and
in `explore_plugin_ft` / `_np`). 128×128 is the firmware's menu-row/category
icon size (§3.1's own largest bucket), and a Friend's row is a menu row, so the
category copy is the right one to draw. Verified 2026-08-15 by decoding both.

### 1.4a The account icons — a Friend's picture is one of 27

The pictures a PS3 account can wear are **loose PNGs, not RCO resources**:
`dev_flash/vsh/resource/explore/user/000.png` … `026.png`, **27 of them, all
162×162 RGBA**. Three families of nine: rounded-square smileys, head-and-
shoulders silhouettes, and glossy spheres, each family in the same nine colours.
`000` is the grey smiley the console gives a new account — and it is
byte-identical to the `icon_user_avatar.png` this fork already shipped, which
confirms where that asset came from.

This is what a Friends column actually looks like: every row a different
coloured face. `scripts/fetch-ps3-assets.sh` now keeps the whole set under
`icons/user/`, and a Friend with no picture falls back to `tex_Avatar_Default`
(`icons/icon_friend_avatar.png`) rather than to a blank row.

Profile furniture: `item_tex_Profile_Game`, `_Highlight`, `_LevelIcon`,
`_Onlines`. Field labels from the string table: **Online ID**, **Online Name**,
**About Me**, **Comment**, **Game Title**, **Status**, **Compare Trophies**.

### 1.4b The row is a card, and status is a badge — measured 2026-08-15

**T2/M**, decoded from `explore_category_friend` and measured from the alpha.

**The card.** `item_tex_FriendCardLROUND` and `_LSQUARE` are **white frames with
a window cut through them**; `item_tex_FriendCardR` is a **solid right cap**.
All three are **54×57**. Composed they form a plate: the avatar sits in the
window at the left, and the plate continues right behind the name.

| Feature | Value |
| --- | --- |
| Card piece | 54 × 57 |
| Avatar window | **x 12–49, y 9–47** = **38 × 39** |
| Border above / below the window | 9 px each — vertically centred |
| Border left of the window | **12 px** |
| Seam slot in both pieces | 2 px transparent column at x 2–3 |

The right edge of the L piece has only 4 px before the window, against 12 px on
the left: that edge is the **seam** where the R piece butts on, not a border. So
the card is L + stretched middle + R, in the same idiom as the OSK's nine-slice
window (§7.5).

`LROUND` and `LSQUARE` differ only in corner radius — that is the avatar
treatment choice, not two different cards.

**Status is a coloured badge, not a word.** The `tex_indi_*` set is real art:

| Texture | Size | Appearance | Meaning |
| --- | --- | --- | --- |
| `tex_indi_Sign_in` | 28×28 | **blue circle** | Online |
| `tex_indi_Sign_out` | 28×28 | **red circle, white ✕** | Offline |
| `tex_indi_AFK` | 28×28 | **amber circle, clock face** | Not Available |
| `tex_indi_Game` | 38×24 | grey controller | in a game |
| `tex_indi_Message` | 42×30 | envelope | has a message |
| `tex_indi_None` | 28×28 | plain light circle | no state |
| `tex_indi_NewRoom` | 44×44 | — | new chat room |
| **`tex_indi_Me`** | **300×44** | wide strip | **your own entry** — a plate, not a badge |

So a Friend's state is carried by **colour and symbol**, and the status word is
at most a secondary label. A row that writes "Offline" in text and draws no
badge is missing the console's actual visual language.

`tex_indi_Me` being 300×44 rather than 28×28 says your own row is a
**differently-shaped element**, not a Friend row with a different badge.

**Placement — a decision, not a measurement.** Where the badge sits relative to
the card and the name is not stated anywhere in the firmware: no string, no
object tree, no geometry. **Brett, 2026-08-15: put it immediately left of the
name**, between the card and the Online ID. Vertically centred on the name's
cap height.

That is a design choice and must be **commented as one** in the code — sourced
values and chosen values do not get to look alike in this project.

**~~`dnd` folds into Not Available~~ — superseded 2026-08-20.** This said
Discord's `idle` and `dnd` both wear the amber clock, and that "no fifth state is
invented, because the console ships no art or string for one". Both halves have
been overturned by the *write* direction, which did not exist when this was
written: folding two Discord states into one console state made the mapping lossy
*and* left Not Available with no unambiguous word to publish back, so it published
`dnd` and the XMB showed a red dot to everyone else when you asked for amber.

**Do Not Disturb is now a state of its own** — a deliberate divergence, on the
same footing as Offline (§1.4c), and the art is generated rather than extracted
because the console indeed ships none. The full reasoning, the badge recipe and
the round-trip table are in `docs/DISCORD-CLIENT.md §5a`.

### 1.4b-1 ⚠ Corrected by a real screenshot — 2026-08-15

**T1-image.** Sony's own User's Guide ships a screenshot of the Friends list
(`manuals.playstation.net/document/en/ps3/imgs/status001.jpg`, 303×221). It was
downloaded, upscaled and read. **It contradicts the card reading in §1.4b.**

**There is no visible white card plate behind a Friend row.** The avatar is
drawn directly as a rounded square with the text beside it. The
`item_tex_FriendCard*` textures — white shapes with a window cut through — are
therefore almost certainly **masks that round the avatar**, not a plate to blit
behind the row. §1.4b's geometry (the 38×39 window, the 12 px left border) is
still correctly *measured*; what was wrong was inferring a visible plate from it.

**A lesson worth keeping:** measuring an asset tells you its shape, not its
role. The alpha said "frame with a window", and I read that as a plate; the
console uses it as a mask. Decoded art needs a picture of the thing in use
before its *purpose* is claimed.

**What the screenshot establishes, positively:**

| Finding | Detail |
| --- | --- |
| **Badge placement** | **immediately left of the Online ID** — the console does exactly what Brett chose, so it is now sourced rather than decided |
| **Row is two lines** | line 1 `[status badge] [Online ID]`; line 2 `[controller] [game title]`, **only when in a game** |
| **The status word is never written** | no "Online"/"Offline" text in the row — the badge carries it entirely |
| **Unread badge** | sits **over the avatar's top-left corner**, with the count on it (a "1" in the shot) |
| **Offline row** | red ✕ badge, and **no second line** |

So a row builds as: avatar (rounded square) → unread badge over its top-left →
status badge + Online ID on line 1 → controller + title on line 2 when in-game.

**A row that prints the status as a word is wrong**, which is what this fork
does today.

**Also visible:** the Message Box row sits above the Friends entries with its
icon left and label right, and the crossbar's own Friends category icon carries
the label *below* it, as the crossbar always does.

### 1.4b-2 The column and the row, from Sony's screenshots — 2026-08-15

**T1-image**, `friends/imgs/friends001.jpg` and `friends/imgs/profile001.jpg`,
downloaded and read at 2×. This supersedes the guesswork in §1.4b **and** the
over-correction in §1.4b-1.

**The avatar *is* framed.** Both Friend rows show a light **rounded-square
outline** around the picture. So `item_tex_FriendCardLROUND` **is** drawn — as a
**frame around the avatar**. What does *not* exist is a wide plate running right
behind the name; `item_tex_FriendCardR` is not a visible backing for the text.
The first reading was half right and the correction over-swung: **frame yes,
plate no.**

**Row anatomy, confirmed:**

```
[avatar in rounded frame]  [status badge] [Online ID]
                                          [Last Sign-In: 5 Minutes Ago]
```

- status badge **immediately left of the Online ID** — confirmed a third time
- **"Last Sign-In: …" is a second line directly under the Online ID**, left
  aligned with it — **not** right-aligned at the far edge of the row
- when in a game, that second line is instead `[controller] [game title]`
  (§1.4b-1)
- the status word is still never written out

**⚠ This corrects the current implementation**, which right-aligns the
Last Sign-In caption at the far right of the row. It belongs under the name.

**The column's fixed rows** render **icon left, label right**, in this order —
matching the manual's list (§1.4c) and `category_friend.xml` (§1.1):

```
Add a Friend
Players Met
   [Friends category icon + label, on the crossbar line]
Start New Chat
Chat Room (Text Only)
Message Box
<your own entry, then Friends>
```

### 1.4d The friend profile page — `profile001.jpg`

Opening a Friend gives a **panelled page**, not a list:

| Region | Contents |
| --- | --- |
| Top left | large avatar in a rounded frame |
| Top right | a **white comment box** — the "Hello!" / About Me text |
| Under it | `[blue badge] Online ID`, then `[controller] game title` |
| Middle panel | a **trophy showcase** — a row of trophy/planet icons, paged with **`R1 ▶`** |
| Same panel | **Level** with a star and a **percentage progress bar**; **Trophies** with a count |
| Bottom | an action row of three buttons, labelled **"Create Message"** |

So the profile is: identity + comment, live status, trophies and level, then
actions. **Level shows both a number and a percent-to-next bar.**

For this fork, trophies and level have no Discord equivalent and are out of
scope by §2.0 — but the *shape* of the page (identity, status, then an action
row) is what to reproduce.

### 1.4b-3 ⭐ THE CARD IS THE FOCUS HIGHLIGHT — settled 2026-08-15

**T1-image, real hardware.** Five photographs of running consoles (Brett,
2026-08-15; saved in `~/Pictures/ps3-reference/hw-*.png`). **This supersedes
§1.4b, §1.4b-1 and §1.4b-2 wherever they disagree.** The manual's tiny renders
misled all three; these are the authority.

**The card is drawn on the focused row only.** Every other row has **no
background at all** — avatar, badge, name and caption sit straight on the wave.
That is why the console looks sparse and the first implementation looked
blocky: it was drawing a card per row when the console draws exactly one.

**The focused row's card:**

| Property | Observed |
| --- | --- |
| Shape | a **full-width rounded rectangle**, spanning nearly the whole column |
| Fill | a **glossy vertical gradient**, not flat |
| Border | a lighter/brighter edge than the fill |
| Colour | **follows the theme** — orange on the orange console, pink on the green one, blue on the blue one |
| Name | white, with a glow, noticeably brighter than unfocused rows |

**The focused card also reveals information the unfocused row does not:**

- a **trophy level** — a star with a number — at the **far right** of the card
- the Friend's **comment**, in a **white speech balloon above the name**
  (`hw-focused-card-comment-bubble.png`: *"Forever Lost"*). This is
  `tex_speech_balloon`, **450×87**, which is in the decoded texture set and
  until now had no known purpose.

**Unfocused rows** carry: avatar with a **thin coloured border**, status badge,
Online ID (dimmer), and the second line — `Last Sign-In: …` or the activity
(`hw-focused-card-comment-bubble.png` shows *"YouTube"* with a controller icon,
so the second line is the *current activity*, not strictly a game).

**Avatar borders vary in colour per Friend** — green, pink, blue, white across
one screenshot. Whether that colour comes from the avatar art itself or is drawn
by the shell is **not established**; do not derive meaning from it yet.

**What this means for the build.** The row is: avatar + badge + name + caption
on transparent. The **selection** draws a themed glossy rounded card behind the
focused row, brightens the name, and adds the trophy level and comment balloon.
`item_tex_FriendCardR` is most likely the card's **right cap** — a nine-slice
for that highlight — not a per-row plate, which reconciles the art with the
photographs.

### 1.4b-4 The focused card, close up — `hw-focused-card-closeup.png`

**T1-image, real hardware.** A large, clear photograph of a single focused row
(offline Friend, blue theme).

**The avatar slot is SQUARE.** It sits inset inside the card with a light border
and slightly rounded corners, roughly **0.85 of the card's height**, with a
small even margin above and below. This matters practically: **Discord's avatars
are square**, so they drop in natively — no cropping, no letterboxing, no
aspect fudge. The open question §2.5 raised about non-square provider pictures
is smaller than feared for Discord specifically.

**Layout, left to right:** square avatar → **status badge** → **Online ID** →
(second line beneath it) → and at the **far right**, the trophy **star + level
number**.

**The status badge is shown on the focused card too.** This row is offline and
carries the **red ✕** exactly as an unfocused row would — focus changes the
*background*, the *brightness* and the *extra fields*, but it does not change
or hide the badge.

**The caption reads `Last Sign-In: 16 Hours Ago`**, under the name — third
independent confirmation of both the ladder and the placement.

**Approximate proportions**, and deliberately labelled approximate: this is a
camera photograph of a screen, with moiré and glare, so automated segmentation
was unreliable and these are read rather than computed. **Good to ±10 %, not to
the pixel — do not encode them to three decimals.**

| Ratio | ≈ |
| --- | --- |
| card width : height | **4:1** |
| avatar height : card height | **0.85** |
| badge height : name cap height | **1.1** |
| avatar shape | **square** |

### 1.4b-5 ⭐ THE A/B PAIR — exactly what focus adds

**T1-image, real hardware, and the strongest evidence in this document.** The
same Friend, the same data, photographed **unfocused and focused**:
`hw-SAME-friend-UNfocused.png` and `hw-SAME-friend-focused.png`. Only the
selection differs, so every difference between them *is* the focus treatment.

| Element | Unfocused | Focused |
| --- | --- | --- |
| Background | **none** — the wave shows through | **glossy themed card**, full-width rounded rect |
| Avatar | square, thin light border | same, **unchanged** |
| Status badge | blue dot | same, **unchanged** |
| Online ID | dimmer | **brighter, with a glow** |
| Activity line | `[controller] DC Universe Online` | same, **unchanged** |
| **Comment** | **absent** | **white speech balloon above the name** |
| Trophy level | absent | star + number, far right (`hw-focused-card-closeup.png`) |

**So focus adds exactly three things and changes one:**

1. the themed glossy card behind the row
2. the **comment balloon** — `tex_speech_balloon`, 450×87
3. the **trophy level** at the far right
4. and it **brightens the name**

Everything else — avatar, badge, activity line, caption — is identical in both
states. **A row is not re-laid-out on focus**; the same elements stay put and
the extras appear around them. That is the single most useful fact for
implementing this correctly, and it is why the earlier per-row-plate attempt
looked so wrong: it applied the focus treatment to every row at once.

**The balloon's tail points down-left**, at the name, and the balloon sits above
the Online ID with its own white fill and dark text — the only white-on-dark
element in the row.

**The activity line is present in both states**, so "what they are doing" is
not a focus-only field. Its icon is the controller, and its text on a real
console reads *"DC Universe Online"* — the title. Elsewhere it reads
*"YouTube"*, so the field is the **current activity**, not strictly a game.

**For Discord this maps cleanly:**

| PS3 | Discord |
| --- | --- |
| comment balloon (focus only) | **custom status** |
| activity line (always) | **playing / listening / streaming** |
| status badge | online / idle+dnd / offline |
| square avatar | avatar (already square — drops in natively) |
| trophy level | **no equivalent — leave the slot empty** |

**Trophy level: decided, Brett 2026-08-15.** Do not show it. The far-right slot
on the focused card stays **empty** rather than being filled with a substitute —
an invented number there would read as real. The slot is kept in the layout
because something may earn it later (Discord has no trophy analogue, but a
mutual-server count, a friendship age or an XMB Phoenix-local playtime figure could
all sit there). **Leave the space; do not fill it.**

### 1.4c Cross-checked against Sony's own manual — 2026-08-15

**Source: Sony's PS3 User's Guide** (`manuals.playstation.net`) — official
documentation, so it *describes* the console rather than being it. Call it
**T2-doc**: below the firmware itself, well above a forum post.

**Every indicator confirmed independently.** The guide's wording against the art
decoded in §1.4b:

| Sony's guide | Decoded art | Agrees |
| --- | --- | --- |
| "Blue round icon" = Online | `tex_indi_Sign_in`, blue circle | ✔ |
| "Red round icon with cross" = Offline | `tex_indi_Sign_out`, red circle + white ✕ | ✔ |
| "Yellow round clock icon" = **Not available** | `tex_indi_AFK`, amber circle + clock | ✔ |
| "Controller icon" = playing a PS3 title | `tex_indi_Game`, grey controller | ✔ |
| "Last Sign-In… minutes, hours or days" | the caption ladder (§1.2) | ✔ |

Sony's phrase is **"Not available"**, matching `msg_afk` exactly. Two sources,
no disagreement — the presence vocabulary is settled.

**Three things the guide adds that the firmware alone did not give:**

1. **The message indicator carries a count.** It shows *"the number of unread
   messages from the selected Friend"* — so `tex_indi_Message` (42×30, envelope)
   is a **badge with a number on it**, not a plain flag.
2. **Pending friend requests are a grey icon**, and such a row reads
   **"Friend Request"** rather than a status. That matches `tex_indi_None`
   (28×28 plain light circle) and closes the question of what the fifth presence
   bucket is: **status 2 = pending**, which is why it sorts *after* offline.
3. **Your own entry is a listed item** — *"Your Online ID — the avatar that you
   select for your account is displayed here"* — sitting **after Message Box and
   before the Friends' names**.

**That identifies `seg_nas`.** In `category_friend.xml` (§1.1) `seg_nas` sits in
exactly that slot and carries **`focus_priority = -1`**, meaning the cursor never
lands on it by default — which is precisely what you would do to your *own* row.
`seg_nas` is the "Me" entry, and `tex_indi_Me` (300×44, a wide strip) is its art.

**The guide's item order also reconciles `seg_fixed_items`**, which the XML left
opaque. Sony lists the category as: Block List, Add a Friend, Players Met, Start
New Chat, Chat Room (Text Only), Voice/Video Chat Room, Message Box, Your Online
ID, then Friends. The first three are the XML's `Ignore` and `Played` views plus
the add flow — i.e. **`seg_fixed_items` expands to Block List / Add a Friend /
Players Met**.

**Limits, worth knowing before building a list widget:** a maximum of **2,000**
Friends, of which **100 are displayed at a time**; Players Met holds **50**, and
the oldest are dropped past that.

**Still not answered by either source:** the pixel placement of the badge
relative to the card and the name (§1.4b records Brett's decision), and the
layout of the "Me" row beyond it being a 300×44 strip.

## 1.5 The message box

Row icons: `item_tex_InBox`, `item_tex_OutBox`, `item_tex_Messages`,
`item_tex_NewMessage`, `item_tex_CardBallon`.

Message state art: `tex_Message_Read`, `tex_Message_Unread`, `tex_Message_Sent`,
plus `tex_Message_Parts_Clip` (attachment) and `_Pin` (protected/pinned —
`msg_dell_msg_all_ask` warns that *"Protected"* messages survive a delete-all).

Attachment types are enumerated in `friendim_plugin`: `Attach_Photo`,
`Attach_Voice`, `Attach_Gamedata`, `Attach_Clip`. Message composition strings
include **Attach**, **Cancel Attachment**, *"Select an image to attach."*,
**Copy**, **Edit**, **View**, **Download**.

### 1.5a How the message box behaves — Sony's guide, 2026-08-15

**T2-doc.** The manual has no screenshot of the message box (checked — the
`index_msgbox` pages carry text only), but it documents the behaviour precisely,
which is what a build needs.

**Structure: three children.**

```
Message Box
  ├── Create Message
  ├── Received
  └── Sent
```

**The send flow, verbatim in order:**

1. **Friends** → **Message Box**
2. **Create Message**
3. **[To]** → either **[Select from Friends]** or **[Enter Online ID]** (typed)
4. Type the message → **[Send]**

So the recipient is chosen *before* the body is typed, and picking from Friends
is offered first with manual entry as the fallback. Sent items land under
**Sent**.

**Protection — a real feature with a hard limit:**

- Options menu (△) on a message → **[Protect]**; to reverse, **[Clear Protection]**
- **Maximum 50 protected messages**
- **Friend requests and chat invitations cannot be protected**
- Protected messages survive both the received-box limit and a box deletion

**Deletion:** select → △ → **[Delete]**. **Protected messages cannot be
deleted** — the guard is on delete, not just on eviction.

**Retention rules:**

| Rule | Value |
| --- | --- |
| Received capacity | bounded by system storage; **oldest auto-deleted** when full |
| Unreceived sent messages | kept **30 days** on the server, then dropped |
| Attachments | saved to system storage only |
| Signed out | can neither send nor receive |

**Mapping to Discord — one genuine modelling mismatch.** The console splits
**Received** and **Sent**; Discord has *conversations*, where both directions
share a thread. Reproducing the console faithfully means projecting DM history
into two lists by author, which is doable but is a real transformation rather
than a rename. **Decide this before building the message box**, and record which
way it went.

**Protect has no Discord equivalent** and would be XMB Phoenix-local state — the
same shape as the last-seen store (§2.5), and it should live beside it rather
than in a cache. The 50 cap can come with it or not; it is Sony's storage
limit, not a design rule.

## 1.6 Chat rooms

`seg_chat` reads `chat://localhost/roomlist?`. Icons `item_tex_ChatRoom` and
`item_tex_ChatRoomText` distinguish voice rooms from text rooms — the theme has
matching slots `icon_chatroom` and `icon_chatroom_text` (§3.2). `seg_avcroom`
is the audio/video room, backed by `avc_plugin`. `msg_entry` = **"Join"**.

## 1.7 Social actions, verbatim

```
msg_accept_friend_register_ask    Do you want to add as a Friend?
msg_asked_to_add                  You have received a Friend request.
msg_asking_to_add                 Pending response to your Friend request.
msg_add_ignore_list               Add to Block List
msg_del_from_ignore_list          Delete from Block List
msg_error_ignore_list_friend      You cannot add a Friend to your block list.
msg_error_cannot_register_myself  You cannot add yourself.
msg_enter_online_id_enter         Enter Online ID
```

Note the capital **F** in "Friend" throughout — Sony treats it as a proper noun.
Reproduce that.

## 1.8 Notifications

From `system_plugin` (§7.2): `page_notification` has `notification_a`,
`notification_b` and `notification_prerender`. **`_a` carries one line of text
and `_b` carries three** — that is what the two are, rather than two
simultaneous slots as this section first read them (docs/NOTIFICATIONS.md §1.1,
2026-08-20). The icon shadow sits at **(+1, −1)**.

The relevant icons: **`tex_notification_friend`**, plus `tex_notification`,
`_info`, `_caution`, `_music`, `_settings`, `_headset`, `_keypad`, `_trophy_*`.

**Where, what and whether — Sony's guide, 2026-08-15. T2-doc.**

- **Notifications appear at the top right of the screen.**
- **Triggers:** messages received under Friends, a Friend **signing in or
  signing out**, and "other messages".
- **They are user-suppressible**, under **Settings → System Settings →
  Notification Messages**, whose options are verbatim **`Do Not Display`** and
  **`Display`**.
- **Error messages display regardless of the setting.**
- **Trophy notifications are a separate setting** under System Settings.
- Sony's own caveat: *"In some cases, even with [Display] set, notification
  messages may not be displayed."*

**The wording is Sony's, and it is sourced** (2026-08-20): `system_plugin` holds
`msg_friend_online` = **"%1 is now online."**, `msg_friend_offline` = **"%1 is
now offline."**, and `msg_got_msg` = a three-line **"A message has been
received. / Sender: %1 / Subject: %2"**. See docs/NOTIFICATIONS.md §3b.

Two things follow for the build. **Friend sign-in/sign-out is itself a
notification event** — so the presence stream drives toasts, not just the list.
And an **errors-always rule** means the suppression setting cannot be a blanket
mute; it gates social notifications only.

`Do Not Display | Display` is also an independent confirmation of §7.3b's
wording convention — the console leads a two-option list with the negative, and
here is that exact pair in a shipped setting.

**Still not measured:** toast geometry, dwell time, and slide/fade timing. No
duration exists in any RCO (§7.3c) — and the `AnimTree` in `system_plugin` holds
only the four button-glyph fades, so the motion is code, not data. The manual
carries no screenshot of a toast. **Open** — the one remaining thing on the
Friends surface that needs a capture rather than a document.

**docs/NOTIFICATIONS.md** is the plan for closing it: what the firmware does
give (the two toast shapes, the plate and icon art with measurements, the three
sounds, the settings keys, `/friend/notificationFlg`), what a capture still has
to supply, why the RPCS3 rig could not raise a toast on 2026-08-20 and what
would unblock it, and the build that does not have to wait for any of that.

---

# Part 2 — Backing it with Discord

## 2.0 Scope: basic PS3 behaviour, nothing more

**Brett, 2026-08-15: this project reproduces basic PS3 behaviour.** It is not a
Discord client with an XMB skin. If the PS3 did not do it, it is not in scope,
however easy Discord makes it.

**In scope** — because the console did it:

- see your friends, grouped and sorted by presence (§1.2)
- see a friend's card: name, avatar, status, what they are playing (§1.4)
- the message box: read, send, reply, delete (§1.5)
- friend requests and the block list (§1.7)
- friend notifications as XMB toasts (§1.8)

**Out of scope** — the console had no equivalent, so neither do we: servers and
guilds, channels, threads, reactions, emoji, roles, message editing, search,
pins beyond the console's own "protected" flag, voice beyond the chat-room
concept the firmware already has (§1.6), and anything resembling a feed.

This is not only a fidelity rule. **A smaller surface is a smaller request
footprint**, which is exactly what §2.4 is trying to achieve — so the simple
version is also the safer one. Whenever Discord offers something the PS3 never
had, the answer is no by default.

**Decision, Brett, 2026-08-15:** back the Friends category with Discord —
**local RPC/IPC for whatever it can do, `discord.py-self` for the rest**. The
ToS position was raised and reaffirmed: automating a user account violates
Discord's ToS and risks a permanent ban, this is a personal project, and a
secondary account is likely. Recorded so nobody re-litigates it.

## 2.1 What local RPC can actually do — less than hoped

The local client exposes an IPC socket (**confirmed present** on this machine at
`/run/user/1000/discord-ipc-0`, client 1.0.154). But per Discord's RPC
documentation:

- **`relationships_read` is whitelist-restricted** → the friends list is *not*
  reachable over RPC.
- **`rpc.notifications.read` is whitelist-restricted** → notifications are not
  either.
- Unapproved apps cannot use RPC at all beyond a **50-slot tester list**.
- Unwhitelisted, an app gets: its own profile via `AUTHENTICATE`, guild/channel
  retrieval, voice channel selection/state, and `SET_ACTIVITY`.

**So RPC cannot supply the Friends column.** That is a fact about Discord, not
a design choice.

## 2.2 The split

| Capability | Source | Note |
| --- | --- | --- |
| Friends list, presence, avatars | **discord.py-self** | only route that works |
| DMs → the message box | **discord.py-self** | |
| Friend requests, block list | **discord.py-self** | |
| Friend notifications | **discord.py-self** | |
| Your own profile → the "Me" card | RPC `identify` | |
| **Your** status → "now playing" | RPC `SET_ACTIVITY` | |
| Voice channel state → chat rooms | RPC | |

**RPC earns its place on two mappings that are genuinely PS3-shaped:**
`SET_ACTIVITY` reproduces the console publishing what you are playing when the
XMB launches a game, and **voice channel state maps onto the console's chat
rooms**, which are a real firmware concept (`seg_avcroom`, `seg_chat`,
`tex_indi_NewRoom`).

## 2.3 The seam

Define one interface the column talks to, and keep every Discord type behind it:

```
friend            id, display name, avatar handle, status, activity, comment, last_seen
friend_status     online | not_available | in_game | offline   (the PS3 set)
message           id, from, to, subject/preview, body, read state, attachments
chat_room         id, name, kind (voice|text), members
notification      kind, actor, text, timestamp
```

**`activity` and `comment` are two different fields**, confirmed by §1.4b-5:
the activity line (`[controller] DC Universe Online`) shows in **both** focus
states, while the comment balloon (*"very warm nite"*) appears **only on
focus**. Discord supplies them separately too — presence activity versus custom
status — so do not collapse them into one string.

Two providers implement it: `rpc_provider` and `self_provider`. The column
never sees a Discord object. Three reasons this matters more than usual here:

1. **The ToS-risky code is isolated** — if the account approach changes, one
   file changes.
2. Discord's status set (`online`, `idle`, `dnd`, `offline`) must be **mapped**
   onto the console's, not passed through. `idle` → **"Not Available"** (§1.2's
   `msg_afk`), `dnd` → **"Do Not Disturb"** (ours, since 2026-08-20 — see
   `docs/DISCORD-CLIENT.md §5a`; it used to fold into Not Available), playing a
   game → the **Game** indicator with the title in the subtitle, exactly where
   the PS3 puts `msg_game_title`. The seam still holds: the shell's vocabulary is
   its own and no Discord word crosses the socket.
3. The sort rule is a **presentation** rule and belongs on the XMB Phoenix side, not
   the provider. **This fork diverges from §1.2 (2026-08-15):** the
   console groups the online Friends by state and orders the offline ones
   most-recent-first; this fork sorts *everyone alphabetically by name with the
   offline Friends pinned to the bottom*, and nothing else. The *"Last Sign-In: …
   Ago"* caption still shows on offline rows, but no longer orders them — and
   Discord gives no "last seen" for offline users anyway, so that caption is fed
   by our own record (§2.5). See `sort_for_display` in `src/friends.cpp`.

## 2.3a The Discord client is a separate process

XMB Phoenix is **C++23**; `discord.py-self` is **Python**. Do not embed a Python
runtime in the shell. Run the Discord client as its **own process** and talk to
it over a Unix socket with newline-delimited JSON — the same shape as the
control socket `docs/research/PLAN.md` S5 already specifies for `xmb-phoenix-ctl`.

This is not a workaround, it is the right shape for three reasons:

1. **The ToS-risky code is one process, not a library inside the shell.** It can
   be stopped, replaced, or never started, and the XMB still runs.
2. **A crash or a ban cannot take the shell down.** The Friends column degrades
   to "signed out" — which is a state we have to build anyway (§2.0) — instead
   of killing the process Brett lives in.
3. It keeps the seam in §2.3 honest: the shell speaks the neutral `friend` /
   `message` / `chat_room` vocabulary and never sees a Discord object, because
   it literally cannot.

**Build the stub provider first.** A provider that serves fixed fake friends
across every status makes the presence grouping and sort rule (§1.2) testable
deterministically, with no network, no account and no risk — and it is what
proves the UI is right before any of this touches Discord.

## 2.4 Designing the self-account client to stay unremarkable

**The governing idea: the safest client is a well-behaved one.** Automated abuse
detection mostly catches *patterns no human produces* — bursts, fixed-interval
polling, bulk actions, and actions faster than a user interface physically
allows. Almost everything below is also just correct engineering and lower load
on Discord, which is why it is worth doing regardless.

**Nothing here makes this safe.** It reduces the chance of tripping automated
heuristics. The account can still be banned, and `discord.py-self`'s own README
says *"a proof of concept and I cannot recommend using it. Do so at your own
risk."* Use the secondary account.

### The rules, in priority order

1. **Gateway-first. Never poll.** The gateway *pushes* presence, message and
   relationship events. A timer that re-fetches the friends list every N seconds
   is the single most bot-like signature there is, and it is also pure waste.
   Hold one gateway connection and update the column from events. Use REST only
   for the initial fetch and for actions the user just triggered.
2. **One long-lived session.** Connect once when the shell starts; resume on
   drop using the library's own resume path. Never reconnect in a tight loop,
   and honour the gateway's backoff. A shell that runs for days must not
   reconnect like a script that runs for seconds.
3. **No write without user intent.** Every outbound action — send, add friend,
   accept, block, mark read — originates from a button press in the XMB. No
   background sends, no auto-accept, no speculative reads. This is the rule that
   most separates a client from a bot.
4. **Treat a 429 as our bug.** Honour `Retry-After`, never retry immediately,
   and do not wrap the library's rate-limit handling in a retry loop of your
   own — that converts one throttle into a burst. Log every 429 as a pacing
   defect to be fixed, not as normal operation.
5. **Human-plausible pacing on writes.** Serialise outbound actions through a
   single queue with a minimum gap and a burst cap. No human sends five messages
   in a second, and nothing in the XMB's own interaction model would ask them
   to.
6. **Do the things a real client does.** Mark a message read when the user
   actually opens it; send a typing indicator while they are composing on the
   on-screen keyboard. Omitting these is *more* anomalous than including them —
   an account that reads messages without ever marking them read looks stranger
   than one that behaves normally.
7. **Do not fetch what you do not display.** No enumerating guilds, members or
   channels the Friends column never shows. Request surface should match visible
   surface.
8. **Fail closed on a captcha.** If Discord issues one, stop and surface it in
   the XMB for Brett to resolve. Retrying through a captcha is the strongest
   possible bot signal and it will make things worse.
9. **Stable identity.** Keep the same device/session identity across runs rather
   than randomising it. Randomised fingerprints look like evasion; a consistent
   one looks like a device.
10. **Token hygiene.** The token lives in a file with `0600` permissions outside
    the repo, is never logged, and never enters git — **this fork is GPLv3 with
    a remote** (`CLAUDE.md`). Add it to `.gitignore` before the first line of
    client code is written.

### The UI is on our side here

The PS3 Friends category is a **browse-and-read** interface: a list, a card, a
message box. It has no feed to refresh and no reason to talk constantly. Built
faithfully, it is naturally low-traffic — the fidelity goal and the low-footprint
goal point the same way, which is a rare piece of luck.

## 2.5 Last-seen tracking — ours, for friends only

**Decision, Brett, 2026-08-15.** Discord exposes no last-seen for offline users,
so XMB Phoenix keeps its own record. **Friends only. Not guild members, not server
activity, not anyone who is not on the friends list.**

### Why this is cheap and safe

It is **derived entirely from gateway events we already receive** — the presence
updates that drive the column are the same ones that mark a transition to
offline. It adds **zero API requests**, which means it costs nothing against
§2.4's whole footprint argument. There is no polling to add and no endpoint to
call.

### Where it lives — and why not the cache

`~/.local/share/xmb-phoenix/friends-lastseen.json`, **not** `~/.cache/xmb-phoenix/`.
The game library index at `~/.cache/xmb-phoenix/library.json` (`docs/research/PLAN.md` S2) is a
cache because it can be rebuilt by rescanning. **This cannot be regenerated** —
if it is deleted, the history is gone for good, because Discord will not tell us
again. Data that cannot be re-derived does not belong under `.cache`, where
cleaners and disk-pressure scripts are entitled to delete it. This box runs
chronically full and has a disk-cleanup habit (`CLAUDE.md` rule 6), so this
distinction is not theoretical.

### What is stored

One entry per **current friend**: their id, and the timestamp they were last
observed non-offline. Nothing else — no message content, no activity history,
no per-title playtime. **Prune the entry when someone stops being a friend**, so
the file never outlives the relationship it describes.

### Cold start, and the honesty rule

A friend who has never been observed online **has no last-seen**, and the row
shows **no caption at all** rather than a guess. Same as everywhere else in this
project: an absent value is displayed as absent. The file fills in naturally as
the shell runs.

### The gap the shell cannot see, and why it mostly does not matter

If a friend goes offline while XMB Phoenix is not running, the recorded time is when
they were *last observed*, which can be earlier than when they actually left. So
the caption is a lower bound, not a measurement.

**The console's own wording absorbs this.** Its ladder is deliberately coarse —
*Minutes Ago*, *Hours Ago*, *Days Ago*, *Months Ago*, *2 or More Years Ago*
(§1.2) — so an error of an hour is usually invisible inside a bucket that is
already a day wide. Render the coarse caption the console renders; do not
compute or display anything finer, because we do not have data that fine.

## 2.6 Open questions

1. ~~**Offline "last seen" has no Discord equivalent.**~~ **Decided, Brett,
   2026-08-15: XMB Phoenix records last-seen itself — for friends only.** See §2.5.
2. **Which numeric PS3 status maps to which `tex_indi_*`** is unconfirmed
   (§1.3).
3. **Notification toast geometry and timing** are unmeasured (§1.8).
4. **Rate limits and re-auth behaviour** of `discord.py-self` under a shell that
   may run for days are unknown, and matter more here than in a script.

# The Friends sidecar — running it, and how it behaves

`docs/FRIENDS.md` Part 2 is the *design*. This is the *operation*: how to start
it, what it does on the wire, and what it deliberately never does.

The shell does not contain any of this. The sidecar is a separate process
(`tools/discord-friends/`) and the only thing crossing the boundary is a Unix
socket carrying the neutral `friend` vocabulary — the shell has no Discord
types in it and cannot acquire any.

---

## 1. The warning, once

`discord.py-self` automates a user account, which **violates Discord's Terms of
Service and can get the account permanently terminated.** Its own README says it
is "a proof of concept and I cannot recommend using it."

Brett raised and reaffirmed this (FRIENDS.md §2.0). Nothing in §3 below makes it
safe — it makes the client *well-behaved*, which is a different and weaker
claim. Use the secondary account.

## 2. Setup

```sh
tools/discord-friends/setup-venv.sh          # Python 3.12 venv + discord.py-self
install -d -m 700 ~/.config/xmb-phoenix
$EDITOR ~/.config/xmb-phoenix/discord-token      # paste the user token, nothing else
chmod 600 ~/.config/xmb-phoenix/discord-token    # refused outright if the mode is wrong
tools/discord-friends/run.sh                 # start it
tools/discord-friends/install-service.sh     # or have it start at every login
```

Then point the shell at it, in `config.json`:

```json
"friends": { "provider": "sidecar", "socket": "" }
```

An empty socket means `$XDG_RUNTIME_DIR/xmb-phoenix/discord-friends.sock`. The
default provider is `stub` — the Discord path is something you turn on.

Python **3.12** specifically: 3.13 removed `audioop`, which the library still
imports, and this box's system Python is 3.14.

### Useful flags

| flag | what it does |
| --- | --- |
| `--fake` | serve the eleven-Friend cast over the real protocol. No library, no account, no network. |
| `--churn N` | with `--fake`, walk one Friend around the status set every N seconds. |
| `--wait` | do not connect to Discord until the XMB's PlayStation™Network column says so. |
| `--log-level debug` | the token is never logged at any level. |

## 3. What it does on the wire — the rules it is built to

These are FRIENDS.md §2.4's rules as *implemented*, so they can be checked
against the code rather than taken on trust.

1. **It never polls.** There is no timer in the process that re-fetches
   anything. `READY` carries the relationship list and every presence; after
   that the gateway pushes. The only repeating thing in the whole program is the
   library's own gateway heartbeat. A periodic re-fetch is the most bot-like
   signature there is, so if the column ever looks stale, the bug is in the
   event handling, not in a missing timer.
2. **It is read-mostly, and every write comes from a button.** This rule used
   to read "it is read-only … there being no writes at all", and that stopped
   being true as the screens were built. There are now exactly **four** writes,
   and each one is a press:

   | write | the press behind it |
   | --- | --- |
   | `change_presence` | Status, or Comment, on your own row |
   | `user.send` | Reply / Create Message |
   | `read_state.ack` | opening a message in the Message Box |
   | *(nothing else)* | no friend actions, no guild actions, no reactions |

   Everything else outbound is the gateway handshake, its heartbeats, and avatar
   CDN GETs. §2.4-3's "no write without user intent" is therefore satisfied the
   harder way — by each write being traceable to a keypress — rather than by
   there being none. **Nothing is on a timer, and nothing retries.**
3. **One long-lived session.** `client.start()` once; the library's own resume
   path handles drops, with its own backoff. There is no reconnect loop wrapped
   around it — adding one would turn a throttle into a burst.
4. **Avatars are fetched once, paced, and cached.** One at a time with a gap,
   only for an avatar hash not already on disk, from the CDN rather than the
   API. A restart with an unchanged friends list downloads nothing.
5. **It fails closed.** A rejected token, a 429 or a captcha stops the client and
   reports the state to the shell. It does not retry. Retrying through a captcha
   is the strongest bot signal available and it makes things worse.
6. **It does not fetch what the column does not show.** No guilds, no members,
   no channels. Presence updates for guild members are dropped rather than
   mapped — the column is the friends list and nothing else.
7. **Stable identity.** Nothing here randomises a fingerprint or a device id
   between runs; the library's defaults are left alone. A consistent identity
   looks like a device, a randomised one looks like evasion.
8. **Token hygiene.** Read from a `0600` file outside the repo, never logged,
   never echoed over the socket, and `*discord-token*` is in `.gitignore`.

## 4. The socket protocol

Newline-delimited JSON, one object per line, the same shape `docs/research/PLAN.md` S5
specifies for the control socket. The socket is `0600`.

**Sidecar → shell**

```json
{"v":1,"type":"hello","pid":1234}
{"v":1,"type":"friends","signed_in":true,"detail":"ready","rev":7,"friends":[…]}
```

A `friends` message is a **complete snapshot**, sent on connect and after every
change (coalesced over 250 ms so a presence storm is one message). `detail` is
the sidecar's own word for what it is doing: `disconnected`, `connecting`,
`ready`, `auth-failed`, `captcha`, `rate-limited`, `error`.

Each friend:

```json
{"id":"…","name":"…","avatar":"/path/to.png","status":"in_game",
 "activity":"Demon's Souls","comment":"gone fishing","last_seen":"2026-08-15T21:00:00+00:00"}
```

`status` is **the console's set** — `online`, `not_available`, `in_game`,
`offline` — never Discord's. `activity` and `comment` are separate fields and
must stay that way: the shell draws the activity on every row and the comment
only on the focused one. Absent fields mean absent, and the row shows nothing
rather than a placeholder.

A `messages` snapshot rides the same socket, sent right after `friends` on
connect and on every change; the Friends column reads `friends` and the Message
Box reads `messages`, each ignoring the other:

```json
{"v":1,"type":"messages","signed_in":true,"detail":"ready","rev":7,"messages":[…]}
```

Each message is a DM **projected onto the console's boxes** (docs/FRIENDS.md
§1.5): `box` is `received` (someone wrote it) or `sent` (you did), and
`correspondent_id`/`correspondent_name` is the other party whichever way it went:

```json
{"id":"…","box":"received","correspondent_id":"…","correspondent_name":"AcidBurn",
 "subject":"you around later?","body":"…","when":"2026-08-16T03:00:00+00:00",
 "read":false,"has_attachment":false}
```

### Read state, and why only half of it touches the network

The Message Box's read state has two halves with completely different costs, and
they are switched separately (2026-08-20: *"if it's going to increase risk
of discord detecting bot behavior I'd rather just not use it"*).

**Learning that a message was read elsewhere is free, and is always on.** The
account's `last_acked_id` for each channel arrives *inside the READY payload*,
and `MESSAGE_ACK` is a gateway event Discord pushes by itself when any client
acks. Both are already on the wire; reading them is indistinguishable from
ignoring them, and costs not one request. This is the half that answers the
original complaint — the envelope in the XMB clears when the message is read on
the phone.

**Telling Discord is one HTTP POST per message opened, and it is off by
default.** `messages.ack-on-open` in the shell's config turns it on. It is the
smallest and most ordinary write this program could make — acking is what a real
client does constantly, far more often than a person opening mail in an XMB —
but it is still traffic, and it buys only the *convenience* of clearing the
envelope on your other devices. That is not worth spending risk on by default.

With it off, opening a message still marks it read **locally**, so the XMB's own
badge clears immediately; the sidecar simply declines to write back. Verified:
absent config, empty config, unrelated keys, explicit `false` and corrupt JSON
all read as off; only an explicit `true` enables it.

Note the asymmetry with `friends.auto-signin`, which defaults *on* when its
config is unreadable. There the safe direction is to work; here the safe
direction is to stay quiet.

**A DM has no subject, so the subject is a convention inside the body.** XMB Phoenix
writes it as the first line, `Subject: dinner plans`, with the message under it;
the sidecar's `split_subject` takes that line off on the way in and fills the
`subject` field with it. A message with no such line has an empty subject and the
whole text as its body, which is the common case. Two rules keep the round trip
exact: a newline ends the subject in preference to a full stop, and a `.`/`!`/`?`
with nothing after it does not split at all — so `Subject: Game tonight?` keeps
its question mark instead of arriving as a subject with an empty body. The older
one-line `subject - body` form is still read; it is no longer written
(2026-08-20, docs/research/PS3-XMB-REFERENCE.md §7.7aj).

The history read is **bounded and paced** (a handful of recent DMs, a few
messages each, one channel at a time with a gap); new messages arrive live over
the gateway (`on_message`), never by polling — the same §2.4 rules as presence.

**Shell → sidecar**

```json
{"cmd":"sign_in"}
{"cmd":"sign_out"}
{"cmd":"set_auto_signin","value":false}
{"cmd":"send_message","to":"<user id>","body":"…"}
{"cmd":"mark_read","id":"<message id>"}
{"cmd":"delete_message","id":"<message id>"}
```

The friends commands come from the PlayStation™Network column's row; the message
commands from the Message Box, each originating in a button press (§2.4-3).

**`send_message` is live** (2026-08-16). It is the only write this process makes
to Discord besides presence, and it exists to serve one button: Reply, on the
message screen, which opens the on-screen keyboard and hands what you typed to
this command. The sidecar resolves `to` — the stable correspondent id the shell
already had from the snapshot — with one lookup and sends once. **A failure is
logged and dropped, never retried**: retrying a send is how you double-post. The
sent message reaches the Sent box through the ordinary `on_message` path, the
same as any other, rather than being poked into the snapshot by hand.

`--fake` implements it too, dropping the message into its own Sent box with no
network, which is what makes the Reply flow testable without messaging a real
person.

**`mark_read` is live** (2026-08-20). It was defined-but-unhandled: the shell
sent it on opening a message (`src/messages_socket.cpp`) and this side dropped it
on the floor, so read state only ever flowed *into* the XMB and never out of it —
reading your mail in the XMB left the envelope lit on the phone. It now resolves
the message to its DM channel out of the snapshot it already holds and calls
`channel.read_state.ack(id)`: **one HTTP write, no fetch**, and only for a message
that is not already read, so opening the same message twice writes once. Like
`send_message`, a failure is logged and dropped — the next ack supersedes it.

`delete_message` is still defined-but-unhandled.

### 4a. Auto Sign-In

**Auto Sign-In** is the △ option on the column's Account Management row, and it
answers one question: does the account come up on its own, or do you sign in by
hand? It is a *launch-time* setting and the thing that acts on it is this
process, so the handshake has two halves that do different jobs:

| | |
| --- | --- |
| **config.json** | the shell owns and writes `friends.auto-signin`; the sidecar **reads** it at startup and signs itself in or waits. This is the half that decides anything. |
| **`set_auto_signin`** | tells a *running* sidecar the value just changed, so it need not watch the file. It records the value and **does nothing else**. |

The read happens at startup because that is the only moment the answer is used,
and at that moment there is usually no shell connected — this process comes up
with the session and the XMB may not be running at all. `--config` points at the
file (default `$XDG_CONFIG_HOME/xmb-phoenix/config.json`, honouring `PHOENIX_CONFIG`
like the shell does); anything unreadable means **on**, because a sidecar that
refuses to sign in over a config typo is a worse failure than one that signs in.

**Flipping the switch never signs you in or out.** One switch, one job: it says
what happens next start, and `--wait` still overrides it either way.

## 5. The mapping

| Discord | column | why |
| --- | --- | --- |
| `online` | Online | |
| `idle` | **Not Available** | §1.2's `msg_afk` is the console's word for it |
| `dnd` | **Do Not Disturb** | **ours** — see below |
| `offline` / `invisible` | Offline | invisible is indistinguishable from offline, by design |
| playing anything, while reachable | **In Game** + the title | where the console puts `msg_game_title` |
| a `CustomActivity` | the **comment** balloon | focused row only |

Offline outranks a stale activity: someone whose client dropped mid-game is
Offline, not In Game.

**And it goes back the other way unchanged**, which is the property that matters:

| the Status screen says | Discord gets |
| --- | --- |
| Online | `online` |
| Not Available | `idle` |
| Do Not Disturb | `dnd` |
| Offline | `invisible` |

### 5a. Do Not Disturb — a deliberate divergence (2026-08-20)

**`dnd` used to fold into Not Available**, on the reasoning that the console has
no third state and inventing one would be a Discord concept leaking through the
seam (§1.4). That was wrong in a way that only showed up once the *write*
direction existed:

* it was **lossy** — `idle` and `dnd` both arrived as Not Available, so a Friend
  who had deliberately gone Do Not Disturb looked identical to one who had simply
  wandered off;
* and therefore **not reversible** — Not Available had to be published back as
  one of the two, and it was published as `dnd`, so choosing "Not Available" in
  the XMB showed a *red* dot to everyone else. A round trip did not land where it
  started.

So Do Not Disturb is now a state of its own, exactly as Offline already was
(§1.4c). The seam is intact — the shell sees `do_not_disturb`, never `dnd` — and
the mapping is 1:1 in both directions.

**Its badge is ours too**, because the console ships no `tex_indi_*` for a state
it does not have. `tools/ps3-assets/make-dnd-badge.py` draws it, and
`scripts/fetch-ps3-assets.sh` runs that script, so it is reproduced by a re-fetch
rather than committed into the gitignored `assets/ps3/` tree. The recipe takes
the console's **own 26 px disc alpha mask verbatim** out of `indi_online.png` and
repaints it, so the size, the rim softness and the antialiasing are identical to
the shipped badges by construction; only the fill (Discord's `#ED4245`) and the
bar are new, and the bar is drawn in the console's own glyph grey (203,204,203)
at 12×6 — the 12 px being the measured ink box of `indi_offline`'s X, i.e. the
console's own idea of how big a symbol sits on that disc. It is written to both
`icons/friend/indi_do_not_disturb.png` (the column) and `prof/tex_indi_DND.png`
(the profile card), which are loaded by different paths and would otherwise drift.

**Playing a game still outranks it — for a Friend.** For *you* it does not: a
status you picked on the Status screen is a choice, and letting whatever game
happens to be running downgrade it to In Game made the screen look broken. Discord
does the same thing (your red dot stays, the game shows underneath), so this is
1:1 with Discord rather than a divergence.

## 6. Last-seen

`~/.local/share/xmb-phoenix/friends-lastseen.json` — **data, not cache** (§2.5), so
a disk cleaner is not entitled to it. One line per current friend, pruned when
someone stops being a friend, written atomically. It is derived entirely from
gateway events already received and costs zero API requests.

A friend never observed online has **no** entry and the row shows **no**
caption. `--fake` writes to `friends-lastseen-fake.json` instead, so a test run
cannot pollute a history that cannot be regenerated.

## 7. Checking it

```sh
tools/discord-friends/.venv/bin/python tools/discord-friends/selftest.py
```

Mapping tests against the real library's objects, then a protocol round-trip
against a live `--fake` sidecar — connect, snapshot, `sign_out`, SIGTERM. No
account and no network at any point. See `docs/TESTING.md §4` for driving the
shell against it.

## 8. When something is wrong

| symptom | cause |
| --- | --- |
| column empty, log says "sidecar gone" | the sidecar is not running; the shell retries with a backoff |
| `detail: auth-failed` | the token is wrong or expired. Get a new one; do not retry in a loop |
| signing in does nothing for a while | the last try was refused. The sidecar ignores further requests for 60 s, doubling to an hour with each refusal, and never runs two logins at once (2026-12-24) |
| `detail: captcha` | solve it in the real Discord client, then restart the sidecar |
| `detail: rate-limited` | **a pacing defect of ours.** Find what asked, do not add a retry |
| avatars missing | first run, or the CDN fetch failed; they fill in as they download |
| "another sidecar is already listening" | one is; the socket is single-owner on purpose |

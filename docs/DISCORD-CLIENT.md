# Discord friends

```
Discord app  --discord-app.sock-->  helper  --discord-friends.sock-->  shell
(our Vencord plugin)          (tools/discord-friends)          (src/friends_socket.cpp)
```

Both sockets are in `$XDG_RUNTIME_DIR/xmb-phoenix/`, readable by you alone. The plugin
passes on what the app already knows. The helper turns it into the console's words, so the
shell has no Discord in it.

No token and no second login. Changing the Discord app is against Discord's rules all the
same; nobody is known to have been banned for Vencord, and nobody can promise it.

## Setup

You need a [Vencord built from source](https://docs.vencord.dev/installing/): only that
kind takes extra plugins.

```sh
tools/discord-friends/install-plugin.sh ~/path/to/Vencord   # then restart Discord
tools/discord-friends/install-service.sh                    # the helper, at every login
```

and in the shell's `config.json`: `"friends": { "provider": "sidecar", "socket": "" }`.

**Sign In** in the PlayStation™Network column starts Discord in the background if it is not
running (`PHOENIX_DISCORD_COMMAND` replaces the command). Logging in to the computer never
does. With *Auto Sign-In* on, the column fills by itself as soon as Discord is there.

`run.sh --fake` serves a made-up cast to try the shell with; `--churn 5` makes one of them
change every five seconds.

## What Discord sees

What it sees anyway, plus:

- the last 10 messages of the 12 latest conversations, once a session, a second apart;
- one profile when you open one;
- a status, comment or message you send, once. A failed send is never tried again;
- a message you open is marked read, as in the app. `"messages": {"ack-on-open": false}` stops that.

Pictures come from Discord's picture server, one at a time, and are kept.

## Between plugin and helper

One JSON object per line. The plugin sends `state` (you, friends, their activities, whole
every time), `messages` and `profile`. The helper sends `hello`, `history`, `status`,
`comment`, `message`, `read`, `profile`.

## Between helper and shell

```json
{"v":1,"type":"friends","signed_in":true,"detail":"ready","rev":7,"friends":[…]}
{"v":1,"type":"messages","signed_in":true,"detail":"ready","rev":7,"messages":[…]}
```

Whole lists, on connecting and after a change (at most four a second). `detail` is
`disconnected`, `connecting`, `ready` or `no-plugin`: Discord has been running for a minute
and our plugin has not called, which the shell says in a pop-up.

```json
{"id":"…","name":"…","avatar":"/path/to.png","status":"in_game",
 "activity":"Demon's Souls","comment":"gone fishing","last_seen":"2026-08-15T21:00:00+00:00"}
{"id":"…","box":"received","correspondent_id":"…","correspondent_name":"AcidBurn",
 "subject":"you around later?","body":"…","when":"2026-08-16T03:00:00+00:00",
 "read":false,"has_attachment":false}
```

The shell sends `{"cmd":…}`: `sign_in`, `sign_out`, `set_auto_signin`, `set_status`,
`set_comment`, `fetch_profile`, `send_message`, `mark_read`, `delete_message` (not done yet).

A Discord message has no subject, so the shell writes one as a first line, `Subject: dinner
plans`, and the helper takes it off again. Mentions, emoji, calls, photos and stickers are
turned into words, since the console's font has none of them.

## What becomes what

| Discord | column |
| --- | --- |
| online | Online |
| idle | Not Available (`msg_afk` is the console's word for it) |
| do not disturb | Do Not Disturb, which is ours |
| offline, invisible | Offline, whatever else it says |
| playing, streaming or competing | In Game and the title. A game counts before the launcher it was started from |
| listening, watching | the status stays as it is; it is on the profile |
| custom status | the comment |

Your own status goes back the same way, Offline as invisible.

### Do Not Disturb — a deliberate divergence (2026-08-20)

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

## Last sign-in

Discord does not say when somebody was last there. The helper writes it down when a friend
leaves, in `~/.local/share/xmb-phoenix/friends-lastseen.json`. That is data, not a cache.

A friend never observed online has **no** entry and the row shows **no**
caption. `--fake` writes to `friends-lastseen-fake.json` instead, so a test run
cannot pollute a history that cannot be regenerated.

## Checking it

`python3 tools/discord-friends/selftest.py`: a pretend app on one side, a pretend shell on
the other, no account and no network.

| symptom | cause |
| --- | --- |
| "Discord needs the XMB plugin." | Discord updated and threw Vencord out, or the plugin is not in it: run Vencord's installer again and restart Discord |
| "Friends are not set up …" | the helper is not running: `systemctl --user status xmb-phoenix-discord-friends` |
| "another sidecar is already listening" | one is |

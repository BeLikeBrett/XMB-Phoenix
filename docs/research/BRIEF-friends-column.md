# Brief — the Friends column and PSN sign-in, stub-backed

**Self-contained.** Read this and `CLAUDE.md`. `docs/FRIENDS.md` is the full
research if you need context, but every value you need is inlined here. Do
**not** read `docs/research/PS3-XMB-REFERENCE.md` — it is 107 KB and irrelevant to this
task.

**No Discord code in this milestone.** None. Not a dependency, not an import,
not a socket. This builds the UI against a stub so the console behaviour can be
proven deterministically first.

## Starting point

`layout.json` already lists both columns in the console's own order, currently
as placeholders:

```json
{ "id": "psn",     "type": "placeholder" },
{ "id": "friends", "type": "placeholder" },
```

Give them real types — `psn` and `friends` — following the existing pattern of
`games_menu` / `applications_menu` in `src/menu/`. Update `layout.json`'s
`$comment` block, which documents the valid `type` values.

## What to build

### 1. The provider seam

One interface the column talks to, and a stub implementation. The shell must
never learn where friends come from.

```
friend        id, display_name, avatar (handle or path), status,
              status_detail (e.g. game title), last_seen (optional)
friend_status online | not_available | in_game | offline
```

`stub_provider` serves a fixed cast covering **every status**, including at
least two offline friends with different `last_seen` values and one friend
in-game with a title. Hardcode it; it is a test fixture, not config.

Also expose a signed-in flag the stub can toggle, because both states must be
demonstrable.

### 2. Signed out is a real state

- **Signed out → the Friends column is blank.** No rows.
- Sign-in lives in the **PSN column**, not in Friends.

### 3. The PSN column

A **Sign In** row when signed out, **Sign Out** when signed in. Activating it
flips the stub's signed-in flag for now. That is the whole column this
milestone.

The PSN category icon is **drawn in full colour** rather than translucent
silver — the renderer already keys that off the column id per `layout.json`'s
comment, so do not undo it.

### 4. The friends list — the ordering rule

This is the part that must be exactly right, because it is the console's actual
behaviour:

- **Online friends first**, grouped by status, **alphabetical within each
  group** by display name.
- **Offline friends last**, sorted **most-recently-seen first**.
- Each offline friend is captioned with how long ago, using the console's own
  coarse ladder, verbatim:

```
Last Sign-In: %1 Minutes Ago
Last Sign-In: %1 Hours Ago
Last Sign-In: %1 Days Ago
Last Sign-In: %1 Months Ago
Last Sign-In: 2 or More Years Ago
```

- A friend with **no** `last_seen` shows **no caption**. Do not invent one and
  do not write "Unknown".

### 5. Wording — verbatim Sony

- Status names: **"Online"**, **"Not Available"** (*not* "Away"), **"Offline"**.
- **"Friend" is capitalised** as a proper noun throughout — Sony does this
  consistently.
- Field labels, if you show them: **Online ID**, **Status**, **Game Title**.

### 6. The row

Name, avatar, status. A friend who is in a game shows the **game title** as the
status detail. Follow the existing row rendering — do not invent new geometry,
and do not restyle anything.

## Rules

1. **Never invent a number or a string.** Everything needed is above. If you
   need something that is not, **stop and report it as an open question**.
   Three numbers in this project have been walked back because someone filled a
   gap with a plausible value.
2. **Do not touch sprite or background code** — nothing under `src/render/`,
   `shaders/`, or `video_background`. Another session owns that area.
3. **Do not add any Discord dependency.** Out of scope by design.
4. **Never signal a process group** — no `kill(-pgid)`, `killpg`, `pkill -g`.
   The compositor, bar, terminals and games share one process group here, so a
   group kill logs Brett out. Kill by pid, refusing pid 1, self and ancestors.
5. **Do not touch RPCS3** and do not run the shell fullscreen on a real display.
6. `git status` shows unrelated modified files from other sessions. Do not
   revert, stash or commit anything you did not change.

## Build and verify

```
cmake --preset dev && cmake --build --preset dev
```

"Compiles" is not "works" (`CLAUDE.md` rule 5). Verify headless:

```
DREAMRENDER_HEADLESS=1 DREAMRENDER_HEADLESS_OUTPUT_DIR=/tmp/frames ./xmb-phoenix.bin
```

Show frames for **both** states: signed out (Friends blank, PSN offering Sign
In) and signed in (the list grouped and ordered as above, offline friends last
with their captions). The ordering is the thing to prove — a screenshot of a
correctly sorted list is the deliverable.

**Known environment issue:** icon textures may render transparent in the dev
environment, a pre-existing AuroreEngine resource-loader problem. If you hit it,
verify text and ordering and say plainly what you could not see.

## Done when

Both columns are real types, signed-out shows a blank Friends column and a Sign
In row under PSN, signing in shows the stub friends grouped and sorted by the
rule above with correct offline captions, and you have frames proving both
states. Then append a `docs/PROGRESS.md` entry (newest at top) in the voice of the
existing entries, and report what you built plus anything you could not source.

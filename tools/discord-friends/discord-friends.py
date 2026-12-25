#!/usr/bin/env python3
"""XMB Phoenix — the Discord half of the Friends column.

Copyright (C) 2026 Brett.  GPLv3, same as the shell.

This is the *separate process* docs/FRIENDS.md §2.3a specifies.  The shell is
C++23 and speaks a neutral `friend` vocabulary; everything Discord-shaped —
including the library that violates Discord's ToS — lives here, behind a Unix
socket.  Kill this and the Friends column degrades to "signed out", which is a
state the shell has to have anyway.  Nothing Discord-shaped crosses the socket:
the status mapping (§2.3-2) is done on this side, so the shell literally cannot
see a Discord object.

Run it:

    tools/discord-friends/setup-venv.sh          # once
    tools/discord-friends/run.sh                 # or --fake, which needs no account

Read docs/DISCORD-CLIENT.md before changing anything about *when* this talks to
Discord.  The pacing rules there are not style; they are the whole reason the
account might survive.
"""

from __future__ import annotations

import argparse
import asyncio
import contextlib
import json
import logging
import os
import re
import signal
import socket
import unicodedata
import sys
import time
import unicodedata
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Iterable, Optional

LOG = logging.getLogger("xmb-phoenix.friends")

PROTOCOL_VERSION = 1

# The console's own presence set (docs/FRIENDS.md §1.2), which is what goes over
# the socket.  Discord's set is mapped onto it here and never leaves this file.
STATUS_ONLINE = "online"
STATUS_NOT_AVAILABLE = "not_available"
# **Ours, not the console's.**  The PS3 has no Do Not Disturb; Discord does, and
# folding it into Not Available lost a state the account really has (by request,
# 2026-08-20).  A deliberate divergence, documented in docs/DISCORD-CLIENT.md §5.
STATUS_DO_NOT_DISTURB = "do_not_disturb"
STATUS_IN_GAME = "in_game"
STATUS_OFFLINE = "offline"


# How long a presence we published outranks the library's settings cache, in
# seconds.  Long enough for Discord to echo the change back over the gateway
# (a fraction of a second in practice), short enough that a status changed in the
# real Discord client is picked up promptly.  See DiscordSource._published_status.
PRESENCE_ECHO_GRACE = 10.0


_NAME_PUNCT = " .,'!?&()_+#@-"


def clean_name(raw: str, fallback: str = "") -> str:
    """A Discord display name the PS3's Latin font can actually draw and the
    column can sort.

    Discord names are full Unicode and people decorate them heavily — a name
    wrapped in emoji (`💜Aurora💜`) or typeset in a styled alphabet
    (`𝓇𝒾𝓋𝑒𝓇` is "river" in Mathematical Script). The console's font has none of
    those glyphs, so they render as tofu, and the styled ones also sort by their
    exotic code point rather than by the letter they look like — which is why
    `💜Aurora💜` was landing at the bottom of the list instead of under C.

    Two steps fix both at once. **NFKD** decomposes the styled alphabets back to
    plain letters (`𝒸`→`c`, `Ⓐ`→`A`, fullwidth→ASCII) and splits accents into a
    base letter plus a combining mark. Then we keep only what the font can draw —
    Latin letters and digits up to Latin Extended-A, plus printable ASCII
    punctuation — and drop the rest: emoji, decorative symbols, CJK, the
    combining marks NFKD just produced. Leading and trailing punctuation is
    trimmed so a name reads and sorts from its first real character.

    If nothing survives (a name that is *all* emoji), the fallback is used — the
    caller passes the Discord username, which is always plain ASCII.
    """
    decomposed = unicodedata.normalize("NFKD", raw)
    kept: list[str] = []
    for ch in decomposed:
        if unicodedata.category(ch).startswith("M"):     # combining mark
            continue
        code = ord(ch)
        if ch.isalnum() and code < 0x180:                # Latin letters/digits
            kept.append(ch)
        elif 0x20 <= code < 0x7F:                        # printable ASCII punct
            kept.append(ch)
        # everything else — emoji, symbols, CJK — is dropped
    cleaned = " ".join("".join(kept).split()).strip(_NAME_PUNCT)
    return cleaned or fallback


_SUBJECT_RE = re.compile(r"^\s*subject\s*[-:]\s*", re.IGNORECASE)


def split_subject(text: str) -> tuple[str, str]:
    """A DM has no subject; a PS3 message does. So the subject is **blank** unless
    the sender opts in with a `subject -` (or `subject:`) prefix (by request,
    2026-08-16). When they do, the first sentence after it becomes the subject and
    everything after that sentence becomes the body:

        "subject - dinner plans. are we still on for 8?"
          subject → "dinner plans"
          body    → "are we still on for 8?"

    XMB itself writes the two-line form, which is what the console's own screen
    looks like and what a plain Discord client reads best:

        "Subject: dinner plans\nare we still on for 8?"
          subject → "dinner plans"
          body    → "are we still on for 8?"

    **A newline wins over a full stop.** Whoever wrote the prefix and then broke
    the line meant that line to be the subject, punctuation and all — splitting
    "Subject: Game tonight?" at the "?" ate the question mark off a subject that
    was already complete (2026-08-20). Only when the whole thing is on one
    line does the first `.`/`!`/`?` end the subject, which is what keeps the
    hand-typed one-liner working — and even then only if something follows it,
    so a subject sent on its own keeps the punctuation it ends with ("Subject:
    Game tonight?" is a subject, not a subject and an empty message). With no
    prefix, subject is empty and the whole message is the body — the common case.
    """
    match = _SUBJECT_RE.match(text)
    if not match:
        return "", text
    rest = text[match.end():]
    line = rest.find("\n")
    if line >= 0:
        return rest[:line].strip(), rest[line + 1:].strip()
    end = re.search(r"[.!?]", rest)
    if end and rest[end.end():].strip():
        return rest[:end.start()].strip(), rest[end.end():].strip()
    return rest.strip(), ""


# Emoji / pictographic code-point ranges the PS3 font cannot draw. Kept broad
# on purpose: anything matched here is turned into a `:shortcode:` rather than
# left as a tofu box on screen (2026-08-16).
_EMOJI_RE = re.compile(
    "["
    "\U0001F000-\U0001FAFF"   # emoji, pictographs, symbols, supplemental
    "\U00002600-\U000027BF"   # misc symbols + dingbats
    "\U00002B00-\U00002BFF"   # arrows/stars
    "\U00002300-\U000023FF"   # technical (⏰ ⌛ …)
    "\U00002460-\U000024FF"   # enclosed alphanumerics
    "\U0001F1E6-\U0001F1FF"   # regional indicators (flags)
    "]"
)
# Zero-width joiner, variation selectors and skin-tone modifiers: drop silently,
# they only ever decorated a glyph we are already replacing.
_EMOJI_MODIFIERS = re.compile("[\U0000200D\U0000FE0E\U0000FE0F\U0001F3FB-\U0001F3FF]")


def emoji_shortcode(ch: str) -> str:
    """`🍕` → `:slice_of_pizza:`, from the character's own Unicode name. Empty
    for a character with no name (it is then simply dropped)."""
    try:
        name = unicodedata.name(ch)
    except ValueError:
        return ""
    slug = name.lower().replace(" ", "_").replace("-", "_")
    return f":{slug}:"


def demojize(text: str) -> str:
    """Replace every emoji the console's font cannot draw with a `:shortcode:`,
    so a custom status set to a pizza emoji shows `:slice_of_pizza:` instead of
    an empty balloon (2026-08-16). Modifiers are stripped first."""
    if not text:
        return text
    text = _EMOJI_MODIFIERS.sub("", text)
    return _EMOJI_RE.sub(lambda m: emoji_shortcode(m.group(0)), text)


def render_emoji(emoji: Any) -> str:
    """A custom-status emoji as text the PS3 font can carry.

    A *custom* Discord emoji has an id and stringifies to `<a:name:1234>`, which
    would render literally; it becomes `:name:` instead — what Discord itself
    shows where it cannot draw the image. A *unicode* emoji (`🍕`) has no id and
    its `name` is the raw glyph, which the console's font cannot draw, so it is
    turned into a `:shortcode:` the same way (`:slice_of_pizza:`). `None` is
    empty.
    """
    if emoji is None:
        return ""
    if getattr(emoji, "id", None) is not None:
        name = getattr(emoji, "name", "") or ""
        return f":{name}:" if name else ""
    return demojize(getattr(emoji, "name", "") or str(emoji))


# --------------------------------------------------------------------------
# Paths.  §2.5 is emphatic about the split: the last-seen record cannot be
# regenerated, so it is *data*; avatars can be re-downloaded, so they are cache.
# --------------------------------------------------------------------------

def xdg(var: str, default: str) -> Path:
    value = os.environ.get(var)
    return Path(value) if value else Path.home() / default


CONFIG_DIR = xdg("XDG_CONFIG_HOME", ".config") / "xmb-phoenix"
DATA_DIR = xdg("XDG_DATA_HOME", ".local/share") / "xmb-phoenix"
CACHE_DIR = xdg("XDG_CACHE_HOME", ".cache") / "xmb-phoenix"

TOKEN_FILE = CONFIG_DIR / "discord-token"
LAST_SEEN_FILE = DATA_DIR / "friends-lastseen.json"
AVATAR_DIR = CACHE_DIR / "avatars"
# The *shell's* config, which this only ever reads.  The XMB owns the file and
# the Auto Sign-In switch in it; see read_auto_signin.
SHELL_CONFIG_FILE = CONFIG_DIR / "config.json"


def default_socket_path() -> Path:
    runtime = os.environ.get("XDG_RUNTIME_DIR")
    base = Path(runtime) if runtime else Path("/tmp")
    return base / "xmb-phoenix" / "discord-friends.sock"


def default_config_path() -> Path:
    # Same override the shell honours, so a harness that points the XMB at a
    # throwaway config points this at the same one.
    value = os.environ.get("PHOENIX_CONFIG")
    return Path(value) if value else SHELL_CONFIG_FILE


def read_auto_signin(path: Path) -> bool:
    """Whether to sign in on our own, from the shell's `friends.auto-signin`.

    Read here rather than pushed over the socket because the question is
    answered at *startup*, when there is no shell connected yet — this process
    comes up with the session and the XMB may not be running at all.  The shell
    owns the value and writes it; this only ever reads it.

    Anything unreadable means on, which is what this did before the switch
    existed.  A sidecar that refuses to sign in because a config file has a
    syntax error is a worse failure than one that signs in.
    """
    try:
        config = json.loads(path.read_text())
    except FileNotFoundError:
        LOG.debug("no %s; auto sign-in on", path)
        return True
    except (OSError, ValueError) as exc:
        LOG.warning("could not read %s (%s); auto sign-in on", path, exc)
        return True

    friends = config.get("friends") if isinstance(config, dict) else None
    if not isinstance(friends, dict) or "auto-signin" not in friends:
        return True
    return bool(friends["auto-signin"])


def read_ack_on_open(path: Path) -> bool:
    """Whether opening a message in the XMB should tell **Discord** it was read.

    From the shell's `messages.ack-on-open`, and **off unless it says otherwise**
    (2026-08-20: *"if it's going to increase risk of discord detecting bot
    behavior I'd rather just not use it"*).

    The read state has two halves and only this one costs anything:

      * *Learning* that a message was read elsewhere is *free*. `last_acked_id`
        arrives inside the READY payload and MESSAGE_ACK is a gateway event
        Discord pushes on its own — both are data already on the wire, and
        reading them is indistinguishable from ignoring them. This half is
        always on, and it is the half that answers the original complaint: the
        envelope clears in the XMB when you read the message on your phone.

      * *Telling* Discord is one HTTP POST per message opened, and that is a
        genuine outbound write. It is the smallest and most ordinary write this
        program could make — acking is what every real client does constantly,
        far more often than this — but it is still traffic, and the honest
        default for something that only buys the *convenience* of clearing the
        envelope on your other devices is off.

    Default off, and unreadable config means off too: the safe direction here is
    the quiet one, unlike auto-signin where the safe direction is to work.
    """
    try:
        config = json.loads(path.read_text())
    except (OSError, ValueError):
        return False
    messages = config.get("messages") if isinstance(config, dict) else None
    if not isinstance(messages, dict):
        return False
    return bool(messages.get("ack-on-open", False))


# --------------------------------------------------------------------------
# The neutral friend record, and the snapshot the shell subscribes to.
# --------------------------------------------------------------------------

@dataclass
class Friend:
    id: str
    name: str
    avatar: str = ""
    status: str = STATUS_OFFLINE
    # What they are playing.  Only ever set alongside in_game, because that is
    # where the console puts msg_game_title (§1.4b).
    activity: str = ""
    # Their custom status.  A *different* field from activity on purpose: the
    # shell draws this in the comment balloon, on the focused row only.
    comment: str = ""
    # ISO-8601 UTC, or absent.  Absent means "never observed", and the shell
    # draws no caption at all rather than guessing (§2.5).
    last_seen: Optional[str] = None

    # You.  The console pins your own entry to the top of the column with the
    # diamond "Me" marker (docs/FRIENDS.md §1.4c).  Exactly one record carries it.
    is_me: bool = False

    # ----------------------------------------------------------------------
    # The profile screen's third page (docs/research/PS3-XMB-REFERENCE.md §7.7h).  The
    # console's `basic_data2` has three "Information" slots under a Game Title
    # and a Played date -- and Discord Rich Presence has exactly three facts to
    # put in them: `details`, `state`, and the party size.  That is not a
    # coincidence worth ignoring; it is the closest thing to a native fit
    # anywhere in this projection.
    #
    # All of it rides the gateway presence that was already arriving.  Nothing
    # here costs a request.
    activity_details: str = ""     # RP line 1 -> Information 1
    activity_state: str = ""       # RP line 2 -> Information 2
    activity_party: str = ""       # "2 of 4"  -> Information 3
    activity_since: Optional[str] = None   # RP start, ISO-8601 -> "Played"

    # ----------------------------------------------------------------------
    # Steam, for anyone who has linked it to Discord and left the connection
    # visible.  Discord hands the SteamID64 over in the *same* profile read the
    # bio comes from, so knowing who someone is on Steam costs nothing extra;
    # only the numbers below need Steam's own API.
    #
    # A PS3 profile has a trophy level and a trophy count and Discord has
    # neither.  Steam has both shapes -- a profile level and a badge count -- so
    # this is the closest thing to real data those two slots will ever get.
    # **A deliberate divergence**, and one that degrades to nothing: no link, no
    # key, or a private profile all end up absent rather than zero.
    steam_id: str = ""
    steam_name: str = ""
    steam_level: int = -1      # < 0 = unknown
    steam_badges: int = -1
    # Local paths to the capsules of the games they have played lately -- what
    # goes in the strip the console fills with recently earned trophies.
    recent_art: list[str] = field(default_factory=list)

    # Their profile bio -> the console's "About Me".  **Not** from the gateway:
    # it needs one HTTP read, so it is fetched on demand when the profile screen
    # is opened and then remembered.  See DiscordSource.fetch_profile.
    about_me: str = ""

    def to_json(self) -> dict[str, Any]:
        out: dict[str, Any] = {
            "id": self.id,
            "name": self.name,
            "avatar": self.avatar,
            "status": self.status,
            "activity": self.activity,
            "comment": self.comment,
        }
        if self.last_seen:
            out["last_seen"] = self.last_seen
        if self.is_me:
            out["is_me"] = True
        # Only when there is something to say: an absent field is drawn as absent
        # by the shell, which is not the same as an empty one (§2.5).
        for key, value in (("activity_details", self.activity_details),
                           ("activity_state", self.activity_state),
                           ("activity_party", self.activity_party),
                           ("about_me", self.about_me),
                           ("steam_id", self.steam_id),
                           ("steam_name", self.steam_name)):
            if value:
                out[key] = value
        if self.recent_art:
            out["recent_art"] = self.recent_art
        for key, num in (("steam_level", self.steam_level),
                         ("steam_badges", self.steam_badges)):
            if num >= 0:
                out[key] = num
        if self.activity_since:
            out["activity_since"] = self.activity_since
        return out


@dataclass
class Message:
    """One DM, projected onto the console's Message Box (docs/FRIENDS.md §1.5).

    Discord has conversation threads; the PS3 has flat Received and Sent boxes.
    The projection is by author: a DM I wrote is `sent`, one anyone else wrote is
    `received` (§1.5's "one genuine modelling mismatch"). Nothing above the socket
    sees a Discord channel or thread.
    """
    id: str
    box: str                       # "received" | "sent"
    correspondent_id: str          # the *other* party, whichever direction
    correspondent_name: str
    subject: str                   # the first line, for the list row
    body: str
    when: str                      # ISO-8601 UTC
    read: bool = True
    has_attachment: bool = False
    # The DM channel this came from. **Internal, never sent over the socket** —
    # nothing above the socket knows Discord has channels (see the class note) —
    # but MESSAGE_ACK arrives keyed by channel, so the mapping has to be kept to
    # know which messages an ack covers.
    channel_id: str = ""

    def to_json(self) -> dict[str, Any]:
        return {
            "id": self.id,
            "box": self.box,
            "correspondent_id": self.correspondent_id,
            "correspondent_name": self.correspondent_name,
            "subject": self.subject,
            "body": self.body,
            "when": self.when,
            "read": self.read,
            "has_attachment": self.has_attachment,
        }


@dataclass
class State:
    """What the shell is told.  One revision counter, bumped on every change."""

    signed_in: bool = False
    # "disconnected" | "connecting" | "ready" | "auth-failed" | "captcha" | "error"
    detail: str = "disconnected"
    friends: dict[str, Friend] = field(default_factory=dict)
    messages: dict[str, Message] = field(default_factory=dict)
    revision: int = 0

    def bump(self) -> None:
        self.revision += 1


# --------------------------------------------------------------------------
# Last-seen (§2.5).  Friends only, derived purely from gateway events we already
# receive, so it costs zero API requests.
# --------------------------------------------------------------------------

class LastSeenStore:
    def __init__(self, path: Path = LAST_SEEN_FILE) -> None:
        self.path = path
        self.entries: dict[str, str] = {}
        self._dirty = False
        self._load()

    def _load(self) -> None:
        try:
            raw = json.loads(self.path.read_text())
        except FileNotFoundError:
            return
        except (OSError, ValueError) as exc:
            LOG.warning("last-seen file unreadable (%s); starting empty", exc)
            return
        if isinstance(raw, dict) and isinstance(raw.get("friends"), dict):
            self.entries = {k: v for k, v in raw["friends"].items() if isinstance(v, str)}
        LOG.info("last-seen: %d entr%s loaded", len(self.entries),
                 "y" if len(self.entries) == 1 else "ies")

    def get(self, user_id: str) -> Optional[str]:
        return self.entries.get(user_id)

    def observe(self, user_id: str, online: bool) -> None:
        """Record *now* whenever a friend is seen non-offline.

        Deliberately not "record when they go offline": the shell is not always
        running, so the transition can happen unwatched.  Stamping every
        observation makes the stored time the last moment we *know* they were
        there, which is exactly what the caption claims (§2.5's lower-bound
        rule).
        """
        if not online:
            return
        self.entries[user_id] = datetime.now(timezone.utc).isoformat(timespec="seconds")
        self._dirty = True

    def prune(self, current_ids: Iterable[str]) -> None:
        """Drop anyone who is no longer a friend — the file must not outlive the
        relationship it describes (§2.5)."""
        keep = set(current_ids)
        gone = [k for k in self.entries if k not in keep]
        for k in gone:
            del self.entries[k]
        if gone:
            self._dirty = True

    def flush(self) -> None:
        if not self._dirty:
            return
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(".json.tmp")
        payload = {"version": 1, "friends": self.entries}
        tmp.write_text(json.dumps(payload, indent=1, sort_keys=True))
        os.replace(tmp, self.path)          # atomic: a crash never truncates it
        self._dirty = False


# --------------------------------------------------------------------------
# The socket server.  Newline-delimited JSON, same shape as docs/research/PLAN.md S5's control
# socket.  Every connected shell gets the full snapshot on connect and on every
# change; the list is small enough that diffing would be complexity for nothing.
# --------------------------------------------------------------------------

class Server:
    def __init__(self, path: Path, state: State) -> None:
        self.path = path
        self.state = state
        self.clients: set[asyncio.StreamWriter] = set()
        self.on_command: Optional[Any] = None
        self._server: Optional[asyncio.AbstractServer] = None

    async def start(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True)
        # A socket left behind by a killed process would otherwise block bind.
        # Only unlink one nothing is listening on, so two sidecars cannot fight
        # over it silently.
        if self.path.exists():
            probe = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            try:
                probe.connect(str(self.path))
            except OSError:
                self.path.unlink()
            else:
                probe.close()
                raise SystemExit(f"another sidecar is already listening on {self.path}")
            finally:
                probe.close()
        self._server = await asyncio.start_unix_server(self._serve, path=str(self.path))
        os.chmod(self.path, 0o600)          # this socket carries the friends list
        LOG.info("listening on %s", self.path)

    async def _serve(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        self.clients.add(writer)
        LOG.info("shell connected (%d client(s))", len(self.clients))
        try:
            await self._send(writer, {"type": "hello", "pid": os.getpid()})
            await self._send(writer, self.snapshot())
            await self._send(writer, self.messages_snapshot())
            while line := await reader.readline():
                await self._handle(line)
        except (ConnectionError, asyncio.IncompleteReadError):
            pass
        finally:
            self.clients.discard(writer)
            with contextlib.suppress(ConnectionError):
                writer.close()
            LOG.info("shell disconnected (%d client(s))", len(self.clients))

    async def _handle(self, line: bytes) -> None:
        try:
            msg = json.loads(line)
        except ValueError:
            LOG.warning("ignoring malformed command")
            return
        cmd = msg.get("cmd")
        if cmd and self.on_command:
            await self.on_command(cmd, msg)

    def snapshot(self) -> dict[str, Any]:
        return {
            "type": "friends",
            "signed_in": self.state.signed_in,
            "detail": self.state.detail,
            "rev": self.state.revision,
            "friends": [f.to_json() for f in self.state.friends.values()],
        }

    def messages_snapshot(self) -> dict[str, Any]:
        return {
            "type": "messages",
            "signed_in": self.state.signed_in,
            "detail": self.state.detail,
            "rev": self.state.revision,
            "messages": [m.to_json() for m in self.state.messages.values()],
        }

    async def _send(self, writer: asyncio.StreamWriter, payload: dict[str, Any]) -> None:
        payload = {"v": PROTOCOL_VERSION, **payload}
        writer.write(json.dumps(payload).encode() + b"\n")
        await writer.drain()

    async def broadcast(self) -> None:
        # Both snapshots go to every client on every change; each side of the
        # shell (Friends column, Message Box) reads the type it cares about and
        # ignores the other. Two small messages beat two sockets.
        for payload in (self.snapshot(), self.messages_snapshot()):
            for writer in list(self.clients):
                try:
                    await self._send(writer, payload)
                except (ConnectionError, RuntimeError):
                    self.clients.discard(writer)

    async def close(self) -> None:
        # Hang up on the shells first.  `wait_closed()` waits for every
        # connection handler to finish, and a handler sitting in readline() on a
        # shell that is still connected never does — so a sidecar with a live
        # client would refuse to die on SIGTERM.
        for writer in list(self.clients):
            with contextlib.suppress(Exception):
                writer.close()
        self.clients.clear()
        if self._server:
            self._server.close()
            with contextlib.suppress(Exception):
                await asyncio.wait_for(self._server.wait_closed(), timeout=2.0)
        with contextlib.suppress(OSError):
            self.path.unlink()


# --------------------------------------------------------------------------
# Change coalescing.  Purely local — it does not touch Discord — but a presence
# burst (everyone's client reconnecting after a Discord deploy) would otherwise
# have the shell rebuild its column a hundred times in a second.
# --------------------------------------------------------------------------

class Coalescer:
    def __init__(self, server: Server, state: State, delay: float = 0.25) -> None:
        self.server = server
        self.state = state
        self.delay = delay
        self._task: Optional[asyncio.Task[None]] = None

    def schedule(self) -> None:
        self.state.bump()
        if self._task and not self._task.done():
            return
        self._task = asyncio.create_task(self._fire())

    async def _fire(self) -> None:
        await asyncio.sleep(self.delay)
        await self.server.broadcast()

    async def flush(self) -> None:
        if self._task and not self._task.done():
            self._task.cancel()
            with contextlib.suppress(asyncio.CancelledError):
                await self._task
        await self.server.broadcast()


# --------------------------------------------------------------------------
# Avatars.  CDN GETs, not API calls, and only when a hash we have never seen
# appears — a re-run with an unchanged friends list downloads nothing.  They are
# also paced one at a time with a gap, because eleven parallel fetches the
# instant the gateway says READY is a shape no client produces (§2.4-5).
# --------------------------------------------------------------------------

class AvatarCache:
    def __init__(self, directory: Path = AVATAR_DIR, gap: float = 1.0) -> None:
        self.dir = directory
        self.gap = gap
        self.queue: asyncio.Queue[tuple[str, Any]] = asyncio.Queue()
        self.on_ready: Optional[Any] = None
        self._task: Optional[asyncio.Task[None]] = None

    def path_for(self, user_id: str, key: str) -> Path:
        return self.dir / f"{user_id}-{key}.png"

    def cached(self, user_id: str, key: str) -> Optional[Path]:
        path = self.path_for(user_id, key)
        return path if path.exists() else None

    def request(self, user_id: str, key: str, asset: Any) -> None:
        self.queue.put_nowait((f"{user_id}-{key}", asset))
        if self._task is None or self._task.done():
            self._task = asyncio.create_task(self._drain())

    async def _drain(self) -> None:
        while not self.queue.empty():
            name, asset = await self.queue.get()
            path = self.dir / f"{name}.png"
            if not path.exists():
                try:
                    data = await asset.read()
                except Exception as exc:                # noqa: BLE001 - never fatal
                    LOG.warning("avatar fetch failed (%s)", exc)
                    await asyncio.sleep(self.gap)
                    continue
                self.dir.mkdir(parents=True, exist_ok=True)
                tmp = path.with_suffix(".png.tmp")
                tmp.write_bytes(data)
                os.replace(tmp, path)
                LOG.debug("cached avatar %s", path.name)
            if self.on_ready:
                self.on_ready()
            await asyncio.sleep(self.gap)


# --------------------------------------------------------------------------
# Steam.
#
# A PS3 profile has a **trophy level** and a **trophy count**; Discord has
# neither, so those two slots have always drawn blank.  Anyone who has linked
# Steam to Discord and left the connection visible hands over their SteamID64 in
# the very profile read the bio already comes from, and Steam's own Web API turns
# that into a profile level and a badge count -- the same two shapes.
#
# **One call per person, cached for the session.**  `GetBadges` returns the level
# and the badge list together, so there is nothing to poll and nothing to walk.
# Everything degrades to absent: no link, no key, or a private profile all leave
# the fields unset, and the shell draws a dash rather than a zero.
#
# The key is yours, free from steamcommunity.com/dev/apikey, in
# ~/.config/xmb-phoenix/steam-key.  Without it this whole section is inert.
# --------------------------------------------------------------------------

STEAM_KEY_PATH = Path.home() / ".config" / "xmb-phoenix" / "steam-key"


def steam_key() -> str:
    try:
        return STEAM_KEY_PATH.read_text(encoding="utf-8").strip()
    except OSError:
        return ""


def steam_id_from(connections: Iterable[Any]) -> tuple[str, str]:
    """The SteamID64 and persona out of a Discord profile's connections.

    `visible` is respected: a connection the person has hidden from their profile
    is not ours to read, even though the API hands it over.
    """
    for conn in connections or ():
        kind = getattr(conn, "type", None)
        name = getattr(kind, "value", kind)
        if str(name) != "steam":
            continue
        if not getattr(conn, "visible", True):
            continue
        return str(getattr(conn, "id", "") or ""), str(getattr(conn, "name", "") or "")
    return "", ""


async def steam_badge_art(session: Any, html: str) -> list[str]:
    """Local paths to a person's **badge icons**, from the page already fetched.

    This is what goes in the strip across the top of the profile's first page.
    The console runs recently earned *trophies* there; a Steam badge is the
    nearest thing that exists — earned, collectable, and it has square art at a
    usable size (the 80 px PNGs the badges page itself shows).

    It costs **no extra request**: the markup is in the same page the level was
    read from, which also keeps this clear of the rate limiter that a second page
    walks straight into. Each icon is downloaded once and kept.

    `data-delayed-image` rather than `src`: the page lazy-loads them, so `src` is
    a transparent spacer on every one of them.
    """
    # **Every completed badge** (2026-08-20 — the game-card-only filter he
    # asked for a few hours earlier turned out to be the wrong cut). A badge on
    # this page is one you have finished; both the game-card ones
    # (`/images/items/<appid>/…`) and Steam's own (`/images/badges/…`) count.
    # More than the strip can show is fine — the card scrolls.
    urls: list[str] = []
    for url in re.findall(r'data-delayed-image="([^"]+)"', html):
        if "/images/items/" in url or "/images/badges/" in url:
            clean = url.split("?", 1)[0]
            if clean not in urls:
                urls.append(clean)
    urls = urls[:40]                             # the strip shows eight and scrolls
    if not urls:
        return []

    GAME_ART_DIR.mkdir(parents=True, exist_ok=True)
    out: list[str] = []
    for url in urls:
        name = re.sub(r"[^A-Za-z0-9_.-]", "_", url.rsplit("/images/", 1)[-1])
        dest = GAME_ART_DIR / name
        if not dest.exists():
            try:
                async with session.get(url, timeout=15) as resp:
                    if resp.status != 200:
                        continue
                    dest.write_bytes(await resp.read())
            except Exception:                    # noqa: BLE001
                continue
            await asyncio.sleep(0.3)             # a trickle, never a burst
        out.append(str(dest))
    return out


async def steam_badges_public(session: Any, steam_id: str) -> tuple[int, int, list[str]]:
    """(level, badge count) with **no API key at all**, from the public profile.

    Steam's Web API key is not a privilege — it reads exactly the same public
    data anyone can see, it is just an identity for the API. So for the two
    numbers this needs, the key can be skipped entirely: a public profile's
    `/badges/` page carries the level in `friendPlayerLevelNum` and one
    `badge_row` per badge, and Steam serves it to anybody.

    Scraping is the trade: it is markup, so Valve can move it, where the keyed
    endpoint is a contract. `steam_badges` is preferred when a key exists and
    this is the fallback that makes the feature work with **zero setup**.
    """
    if not steam_id:
        return -1, -1, []
    url = f"https://steamcommunity.com/profiles/{steam_id}/badges/"
    try:
        async with session.get(url, timeout=15, headers={
            "User-Agent": "Mozilla/5.0 (X11; Linux x86_64)"}) as resp:
            if resp.status == 429:
                LOG.info("Steam: rate limited reading badges for %s", steam_id)
                return -1, -1, []
            if resp.status != 200:
                return -1, -1, []
            html = await resp.text()
    except Exception:                            # noqa: BLE001 - report, do not retry
        LOG.warning("Steam: could not read the public badges page for %s", steam_id)
        return -1, -1, []
    level = -1
    match = re.search(r'friendPlayerLevelNum">(\d+)', html)
    if match:
        level = int(match.group(1))
    # The count is completed badges — one `badge_row is_link` each.
    badges = len(re.findall(r'class="badge_row is_link"', html))
    if level < 0 and badges == 0:
        # A private profile serves the page with neither — which is an answer,
        # not an error, and absent is how it is drawn.
        return -1, -1, []
    return level, badges, await steam_badge_art(session, html)


GAME_ART_DIR = Path.home() / ".cache" / "xmb-phoenix" / "steam-games"


async def steam_recent_games(session: Any, steam_id: str) -> list[tuple[str, str]]:
    """[(appid, local capsule path)] for the games they have played lately.

    The PS3's profile card runs a strip of **recently earned trophies** across the
    top of its first page (§7.7j). Steam has no trophy art to put there, but a
    public profile's front page carries a "recent activity" block with a capsule
    per game played in the last two weeks — the same idea one step out: what they
    have been doing, in pictures.

    Keyless, like the level: it is the same public page, and the capsules come off
    Steam's CDN. Each is downloaded once and kept, so a card that has been opened
    before costs nothing.
    """
    if not steam_id:
        return []
    url = f"https://steamcommunity.com/profiles/{steam_id}/"
    try:
        async with session.get(url, timeout=15, headers={
            "User-Agent": "Mozilla/5.0 (X11; Linux x86_64)"}) as resp:
            if resp.status == 429:
                # **Steam rate-limits the community pages**, and briskly — a
                # handful of reads of one profile inside a minute is enough. This
                # is not something to retry: the answer is cached either way, so
                # a card opened again later fills in then.
                LOG.info("Steam: rate limited reading %s, leaving the strip empty",
                         steam_id)
                return []
            if resp.status != 200:
                return []
            html = await resp.text()
    except Exception:                            # noqa: BLE001
        LOG.warning("Steam: could not read the public profile page for %s", steam_id)
        return []

    seen: list[str] = []
    for appid in re.findall(r"apps/(\d+)/capsule_184x69\.jpg", html):
        if appid not in seen:
            seen.append(appid)
    seen = seen[:5]                              # the strip holds five
    if not seen:
        return []

    GAME_ART_DIR.mkdir(parents=True, exist_ok=True)
    out: list[tuple[str, str]] = []
    for appid in seen:
        dest = GAME_ART_DIR / f"{appid}.jpg"
        if not dest.exists():
            art = ("https://cdn.cloudflare.steamstatic.com/steam/apps/"
                   f"{appid}/capsule_184x69.jpg")
            try:
                async with session.get(art, timeout=15) as resp:
                    if resp.status != 200:
                        continue
                    dest.write_bytes(await resp.read())
            except Exception:                    # noqa: BLE001
                continue
            await asyncio.sleep(0.4)             # a paced trickle, never a burst
        out.append((appid, str(dest)))
    return out


async def steam_badges(session: Any, key: str, steam_id: str) -> tuple[int, int]:
    """(level, badge count) for one SteamID64, or (-1, -1).

    A private profile answers with an empty `response`, which is a real answer and
    not an error -- it means "not shared", and absent is how that is drawn.
    """
    if not key or not steam_id:
        return -1, -1
    url = ("https://api.steampowered.com/IPlayerService/GetBadges/v1/"
           f"?key={key}&steamid={steam_id}")
    try:
        async with session.get(url, timeout=10) as resp:
            if resp.status != 200:
                LOG.warning("Steam: GetBadges returned %s for %s", resp.status, steam_id)
                return -1, -1
            data = await resp.json()
    except Exception:                            # noqa: BLE001 - report, do not retry
        LOG.warning("Steam: could not read badges for %s", steam_id)
        return -1, -1
    body = (data or {}).get("response") or {}
    level = int(body.get("player_level", -1)) if "player_level" in body else -1
    badges = len(body.get("badges") or []) if "badges" in body else -1
    return level, badges


# --------------------------------------------------------------------------
# The Discord client.  Everything that touches the account is in this class.
#
# **It is read-mostly.**  It opens one gateway connection, listens, and writes
# only when a button in the XMB was pressed (§2.4-3): a DM from Reply or Create
# Message, and your own presence from the Status and Comment screens.  It never
# marks anything read and never touches friend relationships.  Everything else
# outbound is the gateway handshake, its heartbeats, and avatar CDN GETs.
#
# **Presence writes are one op per press.**  `change_presence` is a single
# gateway PRESENCE_UPDATE.  There is no timer re-asserting it, no retry, and no
# write at connect time — a client that re-publishes its presence on a schedule
# is exactly what an automated account looks like, and the whole point of this
# file is not to look like one.
#
# **It never polls.**  There is no timer anywhere in this file that re-fetches
# anything.  READY carries the relationship list and every presence; after that
# the gateway pushes changes.  A periodic re-fetch is the single most bot-like
# signature there is (§2.4-1), so if you ever feel the urge to add one, the bug
# is somewhere else.
# --------------------------------------------------------------------------

class DiscordSource:
    def __init__(self, state: State, last_seen: LastSeenStore, avatars: AvatarCache,
                 on_change: Any) -> None:
        self.state = state
        self.last_seen = last_seen
        self.avatars = avatars
        self.on_change = on_change
        self.client: Any = None
        self._task: Optional[asyncio.Task[None]] = None
        self._stopping = False
        self._refusals = 0
        self._retry_at = 0.0
        # Whether opening a message writes an ack back to Discord. Off unless
        # the shell's config turns it on; see `read_ack_on_open` for why the
        # default is the quiet one.
        self.ack_on_open = read_ack_on_open(default_config_path())
        # The bounded, paced initial DM history read (§2.4). Kept small on
        # purpose: enough to populate the boxes, never a burst.
        self.dm_channel_limit = 12
        self.dm_message_limit = 10
        self.dm_fetch_gap = 1.2
        # Your own presence, as last published *by us*. Seeded to "online" with
        # no comment rather than read back from Discord, because reading it back
        # would be a fetch at connect time and this file does not fetch. Nothing
        # is sent until a screen asks, so a wrong seed publishes nothing.
        self._presence_status = "online"
        self._presence_comment = ""
        # **What we last published, and how long to trust it over the cache.**
        #
        # `change_presence` is a gateway write, and the settings object `_me()`
        # reads its status back out of is only updated when Discord *echoes* the
        # change back — which is a round trip later.  In between, any unrelated
        # event (a friend's presence changing, an avatar landing) calls
        # `rebuild()`, and `_me()` would rebuild your row from the stale cache and
        # publish a snapshot that undoes what you just set.  The shell applies the
        # new status optimistically the moment you press it, so the visible result
        # was the badge flipping to the right icon and then straight back to the
        # old one (2026-08-20: *"the status icon bugs out and shows the
        # wrong icon when setting it"*).
        #
        # So a successful publish is remembered and wins over the cache for a few
        # seconds.  Bounded rather than sticky on purpose: if the status is
        # changed in the real Discord client instead, the override expires and the
        # cache — which by then is correct — takes over again.
        self._published_status: Optional[str] = None
        self._published_until = 0.0
        # Bios, by user id. **Not** fetched with the list: a bio needs an HTTP
        # read per person, and reading one for everybody would be the burst this
        # file exists to avoid. One is read when a profile screen is opened, and
        # then remembered for the session.
        self._bios: dict[str, str] = {}
        # Steam, by Discord user id: (steam_id, persona, level, badges). Same
        # rule as the bios — read once when a profile is opened, kept for the
        # session, never walked.
        self._steam: dict[str, tuple[str, str, int, int]] = {}
        self._recent: dict[str, list[str]] = {}
        self._steam_key = steam_key()
        if not self._steam_key:
            LOG.info("Steam: no key at %s — reading public profiles directly",
                     STEAM_KEY_PATH)

    # -- mapping ----------------------------------------------------------
    #
    # Discord's set is (online, idle, dnd, offline/invisible); the console's is
    # (Online, Not Available, In Game, Offline), plus the two XMB Phoenix adds.
    #
    # **dnd used to fold into Not Available** and no longer does (by request,
    # 2026-08-20).  The old reasoning was that the console has no third state and
    # inventing one would be a Discord concept leaking through the seam.  What it
    # actually produced was a lossy mapping: two distinct Discord states arrived
    # as one console state, so a friend in Do Not Disturb was indistinguishable
    # from one who had simply gone quiet, and the write direction then had to pick
    # one of the two to send back — which it got wrong.  Adding the state costs
    # one enum entry and one badge and makes the mapping **1:1 and reversible**,
    # which is worth more than the purity of the seam.  The seam is still doing
    # its job: the shell sees `do_not_disturb`, never `dnd`.
    #
    #     online   -> Online          idle -> Not Available
    #     dnd      -> Do Not Disturb  offline/invisible -> Offline
    #
    # Playing something outranks the status the same way it does on the console,
    # which shows the game title where the status word would go — but only for
    # someone who is actually reachable.  A friend whose client went offline
    # mid-game is Offline, not In Game.

    @staticmethod
    def map_status(raw_status: str, playing: str) -> str:
        if raw_status in ("offline", "invisible", ""):
            return STATUS_OFFLINE
        if playing:
            return STATUS_IN_GAME
        if raw_status == "idle":
            return STATUS_NOT_AVAILABLE
        if raw_status == "dnd":
            return STATUS_DO_NOT_DISTURB
        return STATUS_ONLINE

    @staticmethod
    def split_activities(activities: Iterable[Any],
                         extra: Optional[dict[str, str]] = None) -> tuple[str, str]:
        """Return (what they are playing, their custom status).

        `extra`, when given, is filled with the Rich Presence detail the profile
        screen's third page wants: `details`, `state`, `party` and `since`.

        Two fields, never collapsed (§2.3): the console draws the activity on
        every row and the comment only on the focused one, so they cannot share
        a string.  Discord hands them over separately as well — a CustomActivity
        among the activities is the custom status, everything else is doing.
        """
        import discord                                   # local: --fake needs no library

        playing = ""
        comment = ""
        # Filled in alongside `playing` for a Rich Presence activity, and left
        # empty for everything else. A dict rather than four more locals because
        # it is handed straight to the Friend record by the caller.
        if extra is None:
            extra = {}
        extra.clear()
        for activity in activities:
            if isinstance(activity, discord.CustomActivity):
                if not comment:
                    # The text can carry inline emoji too, not just the emoji
                    # field, so it is demojized as well (2026-08-16).
                    text = demojize((activity.name or "").strip())
                    prefix = render_emoji(getattr(activity, "emoji", None))
                    comment = f"{prefix} {text}".strip() if prefix else text
            elif not playing:
                # Game, Streaming, Spotify and plain Activity all carry a name,
                # and the name is what the console's msg_game_title slot wants.
                playing = demojize((getattr(activity, "name", "") or "").strip())
                # And, if it is Rich Presence, the three facts the profile
                # screen's Information slots want. All of it is already in the
                # presence payload; none of it costs a request.
                extra["details"] = demojize((getattr(activity, "details", "") or "").strip())
                extra["state"] = demojize((getattr(activity, "state", "") or "").strip())
                party = getattr(activity, "party", None) or {}
                size = party.get("size") if isinstance(party, dict) else None
                if isinstance(size, (list, tuple)) and len(size) == 2:
                    extra["party"] = f"{size[0]} of {size[1]}"
                # `Activity.start` is deprecated in favour of the timestamps
                # object; both are read so a library either side of the change
                # works and neither logs a warning per presence update.
                stamps = getattr(activity, "timestamps", None)
                start = getattr(stamps, "start", None) if stamps is not None else None
                if start is None and not hasattr(activity, "timestamps"):
                    start = getattr(activity, "start", None)
                if start is not None:
                    try:
                        extra["since"] = start.astimezone(timezone.utc).replace(
                            microsecond=0).isoformat()
                    except Exception:                    # noqa: BLE001 - a bad stamp is not a crash
                        pass
        return playing, comment

    def _friend_from(self, relationship: Any) -> Friend:
        user = relationship.user
        raw = getattr(relationship, "raw_status", "offline") or "offline"
        rp: dict[str, str] = {}
        playing, comment = self.split_activities(
            getattr(relationship, "activities", ()) or (), rp)
        status = self.map_status(raw, playing)

        user_id = str(user.id)
        # The nickname Discord lets you give a friend is what *you* call them, so
        # it wins over their global name — the console's Online ID is likewise
        # the name the owner of the list knows them by.
        # A relationship can carry a bare Object rather than a full User if the
        # gateway has not sent one yet, so every attribute here has a fallback
        # and the id is the last resort — a row with an id and no name is still
        # a truthful row.
        raw_name = getattr(relationship, "nick", None) or getattr(user, "display_name", None) \
            or getattr(user, "global_name", None) or getattr(user, "name", None) or user_id
        # The Discord username is the fallback because it is always plain ASCII,
        # so a name that is nothing but emoji still yields a readable row.
        name = clean_name(raw_name, fallback=getattr(user, "name", None) or user_id)

        avatar_path = ""
        asset = getattr(user, "display_avatar", None)
        if asset is not None:
            key = getattr(asset, "key", None) or "default"
            cached = self.avatars.cached(user_id, key)
            if cached:
                avatar_path = str(cached)
            else:
                self.avatars.request(user_id, key, asset)

        self.last_seen.observe(user_id, status != STATUS_OFFLINE)

        return Friend(
            id=user_id,
            name=name,
            avatar=avatar_path,
            status=status,
            activity=playing if status == STATUS_IN_GAME else "",
            comment=comment,
            last_seen=self.last_seen.get(user_id),
            # Rich Presence detail, and the bio if it has already been asked
            # for. Both only mean anything while they are actually playing, so
            # they are dropped with the activity when they are not.
            activity_details=rp.get("details", "") if status == STATUS_IN_GAME else "",
            activity_state=rp.get("state", "") if status == STATUS_IN_GAME else "",
            activity_party=rp.get("party", "") if status == STATUS_IN_GAME else "",
            activity_since=rp.get("since") if status == STATUS_IN_GAME else None,
            about_me=self._bios.get(user_id, ""),
            steam_id=self._steam.get(user_id, ("", "", -1, -1))[0],
            steam_name=self._steam.get(user_id, ("", "", -1, -1))[1],
            steam_level=self._steam.get(user_id, ("", "", -1, -1))[2],
            steam_badges=self._steam.get(user_id, ("", "", -1, -1))[3],
            recent_art=list(self._recent.get(user_id, ())),
        )

    def _me(self) -> Optional[Friend]:
        """Your own entry — the diamond "Me" row at the top of the column.

        Built from `client.user`, which the gateway hands over at READY. Your
        status is not on the User object the way a friend's is on their
        Relationship, so it is read from client settings when the library exposes
        them and taken as Online otherwise — you are, after all, connected. Your
        custom status becomes the comment, exactly as a friend's does.
        """
        import discord

        user = getattr(self.client, "user", None)
        if user is None:
            return None
        user_id = str(user.id)

        raw = "online"
        settings = getattr(self.client, "settings", None)
        if settings is not None and getattr(settings, "status", None) is not None:
            raw = str(getattr(settings.status, "value", settings.status))
        # A status we published ourselves a moment ago outranks the settings
        # cache until Discord's echo catches up; see `_published_status`.
        if self._published_status is not None:
            if time.monotonic() < self._published_until:
                raw = self._published_status
            else:
                self._published_status = None

        activities = getattr(self.client, "activities", ()) or ()
        playing, comment = self.split_activities(activities)
        # **Your own status is chosen; a Friend's is observed.**  For a Friend,
        # playing something outranks their status, because that is what the
        # console does — it puts the game title where the status word goes.  For
        # *you* that rule is wrong: you picked Do Not Disturb on the Status
        # screen, and having the game you happen to have running silently
        # downgrade it to In Game means the screen looks broken.  Discord agrees —
        # it keeps your red dot and shows the game underneath it — so this is
        # 1:1 with Discord rather than a divergence.
        #
        # Online is the exception: it is the *absence* of a choice, so a game
        # still promotes it to In Game and your row keeps its game title.
        if raw in ("idle", "dnd", "invisible", "offline"):
            status = self.map_status(raw, "")
        else:
            status = self.map_status(raw, playing)

        avatar_path = ""
        asset = getattr(user, "display_avatar", None)
        if asset is not None:
            key = getattr(asset, "key", None) or "default"
            cached = self.avatars.cached(user_id, key)
            if cached:
                avatar_path = str(cached)
            else:
                self.avatars.request(user_id, key, asset)

        raw_name = getattr(user, "global_name", None) or getattr(user, "display_name", None) \
            or getattr(user, "name", None) or user_id
        return Friend(
            id=user_id,
            name=clean_name(raw_name, fallback=getattr(user, "name", None) or user_id),
            avatar=avatar_path,
            status=status,
            activity=playing if status == STATUS_IN_GAME else "",
            comment=comment,
            is_me=True,
            # Your own Steam, if it has been read. Your connections are on the
            # client itself rather than behind a profile fetch, so `read_own_steam`
            # can pick them up without a profile read at all.
            steam_id=self._steam.get(user_id, ("", "", -1, -1))[0],
            steam_name=self._steam.get(user_id, ("", "", -1, -1))[1],
            steam_level=self._steam.get(user_id, ("", "", -1, -1))[2],
            steam_badges=self._steam.get(user_id, ("", "", -1, -1))[3],
            recent_art=list(self._recent.get(user_id, ())),
        )

    async def read_own_steam(self) -> None:
        """Your own Steam level, from your own linked account.

        Your connections do not need a profile fetch — `Client.connections` is
        populated at READY — but they are only *fetched* here on request, from
        opening your own profile, so nothing runs at connect time.
        """
        user = getattr(self.client, "user", None)
        if user is None:
            return
        conns = getattr(self.client, "connections", None) or ()
        if not conns:
            try:
                conns = await self.client.fetch_connections()
            except Exception:                    # noqa: BLE001
                LOG.warning("Steam: could not read your own connections")
                return
        await self._read_steam(str(user.id), conns)
        # **Rebuild, then notify.** `on_change` only bumps the revision and
        # broadcasts what is already in state; the Friend records themselves are
        # regenerated by `rebuild()`. Without this the bio and the Steam numbers
        # sat in the cache and never reached a snapshot — the card kept saying
        # level 1 while the log said 16.
        self.rebuild()
        self.on_change()

    def rebuild(self) -> None:
        """Re-read the library's own cache.  Not a fetch — no request leaves the
        machine here; `client.friends` is state the gateway already pushed."""
        friends = {}
        me = self._me()
        if me is not None:
            friends[me.id] = me
        for relationship in self.client.friends:
            try:
                friend = self._friend_from(relationship)
            except Exception as exc:                     # noqa: BLE001
                LOG.warning("skipping a relationship (%s)", exc)
                continue
            # If you are somehow your own friend in the data, the Me record wins.
            if friend.id not in friends:
                friends[friend.id] = friend
        self.state.friends = friends
        # Your own id is not a friend and must not be pruned to a last-seen entry.
        self.last_seen.prune({fid for fid, fr in friends.items() if not fr.is_me})
        self.last_seen.flush()
        self.on_change()

    # -- messages ---------------------------------------------------------
    #
    # The Message Box (docs/FRIENDS.md §1.5). Two ways in, and only two:
    #
    #  - `on_message` (gateway) delivers new DMs live, both directions, no fetch.
    #  - a one-time, **bounded and paced** history read on ready, so the boxes are
    #    not empty when you first open them. Bounded to a handful of the most
    #    recent conversations and a few messages each, one channel at a time with
    #    a gap — the same shape as the avatar fetcher (§2.4-5), never a burst.
    #
    # Guild messages are ignored: the Message Box shows DMs, and fetching messages
    # we do not display is exactly what §2.4-7 forbids.

    def _message_from(self, message: Any) -> Optional["Message"]:
        import discord

        channel = getattr(message, "channel", None)
        if not isinstance(channel, discord.DMChannel):
            return None
        me_id = self.client.user.id if self.client.user else 0
        is_sent = message.author.id == me_id
        # A 1:1 DM's other party is the channel's recipient, whichever way the
        # message went; fall back to the author for anything odd.
        corr = getattr(channel, "recipient", None) or message.author
        full = message.content or ""
        if not full and message.attachments:
            full = "(attachment)"
        subject, body = split_subject(full)
        raw_name = getattr(corr, "global_name", None) or getattr(corr, "display_name", None) \
            or getattr(corr, "name", None) or str(corr.id)
        return Message(
            id=str(message.id),
            box="sent" if is_sent else "received",
            correspondent_id=str(corr.id),
            correspondent_name=clean_name(raw_name, fallback=getattr(corr, "name", str(corr.id))),
            subject=subject,
            body=body,
            when=message.created_at.isoformat(timespec="seconds"),
            read=is_sent or self._acked(channel, message.id),
            has_attachment=len(message.attachments) > 0,
            channel_id=str(channel.id),
        )

    @staticmethod
    def _acked(channel: Any, message_id: int) -> bool:
        """Has this DM already been read — anywhere?

        **Discord's read state is per account, not per client** (by request,
        2026-08-20: *"well i read it on discord so it shouldn't show right?"*).
        Every channel carries `last_acked_id`, the newest message the account has
        acknowledged on any device, so a message at or below it has been read on
        the phone, the desktop app, the web client or here — and the envelope
        badge on the Friends row must not claim otherwise.

        Ours used to mark every arriving DM unread and never learn otherwise, so
        reading it in Discord left the count stuck until it was opened a second
        time in the XMB. Missing state reads as *unread*, which is the safe way
        round: an envelope that should not be there is a smaller lie than one
        that should.
        """
        try:
            return message_id <= int(channel.read_state.last_acked_id)
        except Exception:      # noqa: BLE001 - no read state is simply "unread"
            return False

    async def fetch_profile(self, user_id: str) -> bool:
        """Read one person's bio, because their profile screen was opened.

        **One request, once.** The result is cached for the session, so opening
        the same profile again costs nothing, and nothing here runs on a timer or
        walks the list. A failure is logged and dropped: a missing About Me draws
        as absent, which is the honest rendering of "not known".
        """
        if not self.client:
            return True
        me = getattr(self.client, "user", None)
        if me is not None and str(me.id) == user_id:
            # Your own profile: your connections are already on the client, and
            # `fetch_user_profile` on yourself is not the same call.
            if user_id not in self._steam:
                await self.read_own_steam()
            return True
        if user_id in self._bios:
            return True
        try:
            profile = await self.client.fetch_user_profile(int(user_id))
        except Exception:                        # noqa: BLE001 - report, do not retry
            LOG.warning("could not read the profile for %s", user_id)
            self._bios[user_id] = ""             # remember the failure too
            return False
        bio = (getattr(profile, "bio", "") or "").strip()
        self._bios[user_id] = demojize(bio)
        LOG.info("profile read for %s (%d chars of bio)", user_id, len(bio))

        await self._read_steam(user_id, getattr(profile, "connections", ()) or ())
        self.rebuild()          # see read_own_steam: notify alone is not enough
        self.on_change()
        return True

    async def _read_steam(self, user_id: str, connections: Iterable[Any]) -> None:
        """Turn a profile's Steam connection into a level and a badge count.

        The id comes free with the profile read; only the two numbers cost a
        request, and only when a key is configured. Cached either way, including
        the "they have no Steam" answer, so this never asks twice.
        """
        if user_id in self._steam:
            return
        sid, persona = steam_id_from(connections)
        if not sid:
            self._steam[user_id] = ("", "", -1, -1)
            return
        import aiohttp
        art: list[str] = []
        async with aiohttp.ClientSession() as session:
            if self._steam_key:
                level, badges = await steam_badges(session, self._steam_key, sid)
            else:
                # **No key needed.** The same two numbers are on the public
                # profile, and a key would not reveal one thing more — see
                # steam_badges_public.
                level, badges, art = await steam_badges_public(session, sid)
        LOG.info("Steam: %s is %s (level %s, %s badges)%s", user_id, persona,
                 level if level >= 0 else "?", badges if badges >= 0 else "?",
                 "" if self._steam_key else " [public profile, no key]")
        self._steam[user_id] = (sid, persona, level, badges)
        # **The strip is badge art, off the page already read.** It used to be a
        # second fetch of the profile page for game capsules, which is precisely
        # what tripped Steam's limiter — and badges are the better analogue
        # anyway: earned, collectable, square.
        self._recent[user_id] = art

    async def set_presence(self, status: Optional[str], comment: Optional[str]) -> bool:
        """Publish your own status and/or comment, because a screen said so.

        Discord's `change_presence` replaces the *whole* presence, so the pair is
        remembered here and both halves are always sent — otherwise setting a
        comment would silently clear your status and vice versa.  `None` means
        "leave that half alone"; an empty comment means "clear it", which is a
        different thing and has to stay tellable apart.

        **One call, one gateway op, no timer.**  Nothing re-asserts this, and
        nothing publishes at connect time: your presence stays whatever Discord
        already had until you press something.

        The status words are the shell's, mapped onto Discord's:

            Online          -> online
            Not Available   -> idle      (the console's `msg_afk`)
            Do Not Disturb  -> dnd       (ours; the PS3 has no such state)
            Offline         -> invisible (ours; the PS3 has no such state)

        This is the exact inverse of `map_status`, which is the point: what the
        column shows for you is what the Status screen would send back.
        """
        if not self.client:
            return False

        import discord   # local: the stub source runs without it installed

        # **Preserve the half we were not asked to change**, and take it from the
        # gateway's own cache rather than from what we last published.  This is
        # not fussiness: `change_presence` replaces the *whole* presence, so a
        # Status change that assumed a blank comment would silently wipe whatever
        # custom status the account already had — set by the Discord client, by a
        # phone, by anything.  Reading it back from `client.user` is a cache hit
        # (READY carried it); it is not a fetch and adds no traffic.
        me = getattr(self.client, "user", None)
        if status is None:
            # **Where your own status actually lives.** Not on `client.user` — a
            # ClientUser has no presence — but in the client's settings, which is
            # where `_me()` reads it too. Reading the wrong place meant a comment
            # change fell back to the seeded "online" and quietly dragged your
            # status there with it (2026-08-20: "making a comment always
            # changes status to online").
            #
            # **And the cache can be stale**, which is the other half of the same
            # bug: set Do Not Disturb and then set a comment a second later, and
            # the settings object may still say `online` because Discord has not
            # echoed the first change back yet — so the comment would publish
            # `online` and undo the status you just chose.  A status we published
            # ourselves therefore wins here for the same few seconds it wins in
            # `_me()`, and only then does the cache take over.
            if (self._published_status is not None
                    and time.monotonic() < self._published_until):
                self._presence_status = self._published_status
            else:
                settings = getattr(self.client, "settings", None)
                live = getattr(settings, "status", None) if settings is not None else None
                if live is not None:
                    self._presence_status = str(getattr(live, "value", live))
        else:
            self._presence_status = status
        if comment is None:
            for act in (getattr(me, "activities", ()) or ()):
                if isinstance(act, discord.CustomActivity):
                    self._presence_comment = act.name or ""
                    break
        else:
            self._presence_comment = comment

        mapping = {
            "online": discord.Status.online,
            "idle": discord.Status.idle,
            "dnd": discord.Status.dnd,
            "do_not_disturb": discord.Status.dnd,
            "invisible": discord.Status.invisible,
            "offline": discord.Status.invisible,
        }
        # **A comment means nothing while invisible.** Discord does not show a
        # custom status for an offline account, so writing one is a request that
        # cannot land; say so rather than publishing and appearing to succeed.
        if comment is not None and self._presence_status in ("invisible", "offline"):
            LOG.info("Steam/presence: not publishing a comment while invisible")
            return False
        want = mapping.get(self._presence_status, discord.Status.online)
        activity = (discord.CustomActivity(name=self._presence_comment)
                    if self._presence_comment else None)
        try:
            await self.client.change_presence(status=want, activity=activity)
        except Exception:                        # noqa: BLE001 - report, do not retry
            LOG.exception("could not publish presence")
            return False
        LOG.info("presence published: %s, comment %r",
                 self._presence_status, self._presence_comment)
        # **Remember it, and say so immediately.**  Two separate jobs:
        #
        #  - the override above keeps the next `rebuild()` from rebuilding your
        #    row out of a settings cache Discord has not updated yet;
        #  - the rebuild here pushes a snapshot straight away, so the column is
        #    told the truth by the sidecar rather than being left holding only
        #    the shell's optimistic guess until some unrelated event happens.
        #
        # `rebuild()` calls `on_change()` itself, so this is one broadcast.
        self._published_status = self._presence_status
        self._published_until = time.monotonic() + PRESENCE_ECHO_GRACE
        self.rebuild()
        return True

    async def mark_read(self, message_id: str) -> bool:
        """Acknowledge a DM to Discord, because it was opened in the XMB.

        **The other half of `_acked`.**  Discord's read state is per account, not
        per client, and until now that only flowed one way: the XMB learned that
        a message had been read elsewhere, but reading one *here* told Discord
        nothing, so the envelope stayed lit on the phone and in the desktop app
        (2026-08-20).  The shell has always sent the command
        (`src/messages_socket.cpp`); this side simply dropped it on the floor.

        **One low-level ack, no fetch.**  The channel is already in the library's
        cache and the id came from our own snapshot, so this costs a single HTTP
        write and nothing else.  It is a write to the account, and it is allowed
        for the same reason `send_message` is: it originates in a button press
        (§2.4-3), never on a timer.  A failure is logged and dropped — retrying an
        ack is pointless, because the next one supersedes it.
        """
        m = self.state.messages.get(message_id)
        if m is None or not m.channel_id:
            return False
        if not self.ack_on_open:
            # Switched off (the default): mark it read *here* so the XMB's own
            # envelope clears, and tell Discord nothing. The read half still
            # works — this only declines to write back. See `read_ack_on_open`.
            if not m.read:
                m.read = True
                self.state.bump()
                self.on_change()
            return True
        if m.read:
            # Already acknowledged, here or anywhere else.  Not an error, and
            # emphatically not a reason to write again: re-acking every time a
            # message is opened would turn reading your mail into API traffic.
            return True
        if not self.client:
            return False
        try:
            channel = self.client.get_channel(int(m.channel_id))
            if channel is None:
                LOG.warning("Messages: no cached channel %s to acknowledge", m.channel_id)
                return False
            await channel.read_state.ack(int(message_id))
        except Exception as exc:                            # noqa: BLE001
            LOG.warning("Messages: could not acknowledge %s (%s)", message_id, exc)
            return False
        LOG.info("Messages: acknowledged %s to Discord", message_id)
        # Discord echoes this back as MESSAGE_ACK and `on_raw_message_ack` would
        # mark the local records read a moment later; doing it here as well means
        # the envelope clears on the frame you pressed it rather than after a
        # round trip.
        m.read = True
        self.state.bump()
        self.on_change()
        return True

    async def send_message(self, to_id: str, body: str) -> bool:
        """Send one DM, because the shell's Reply button was pressed.

        The only write this process makes to Discord besides presence, and it
        exists purely to serve a button press (§2.4-3) — nothing here composes
        or sends on its own.

        The user is fetched rather than searched for: `to_id` is the stable
        correspondent id the shell was already given in the snapshot, so this
        is one lookup and one send, with no scanning and no retry. A failure is
        reported and dropped; retrying a send is how you double-post.
        """
        if not self.client or not body:
            return False
        try:
            user = self.client.get_user(int(to_id)) or await self.client.fetch_user(int(to_id))
        except Exception as exc:                            # noqa: BLE001
            LOG.warning("Messages: no user %s to send to (%s)", to_id, exc)
            return False
        try:
            await user.send(body)
        except Exception as exc:                            # noqa: BLE001
            LOG.warning("Messages: send to %s failed (%s)", to_id, exc)
            return False
        LOG.info("Messages: sent %d character(s) to %s", len(body), to_id)
        # on_message fires for our own sends, so the Sent box picks this up
        # through the same path as everything else rather than being poked here.
        return True

    async def fetch_recent_dms(self) -> None:
        import discord

        channels = [c for c in self.client.private_channels if isinstance(c, discord.DMChannel)]
        channels.sort(key=lambda c: c.last_message_id or 0, reverse=True)
        picked = channels[:self.dm_channel_limit]
        LOG.info("Messages: reading history from %d recent DM(s)", len(picked))
        for channel in picked:
            if self._stopping:
                return
            try:
                async for message in channel.history(limit=self.dm_message_limit):
                    m = self._message_from(message)
                    if m is not None:
                        self.state.messages[m.id] = m
            except Exception as exc:                     # noqa: BLE001
                LOG.warning("Messages: history fetch failed (%s)", exc)
            self.on_change()
            await asyncio.sleep(self.dm_fetch_gap)        # paced, human-like

    # -- session ----------------------------------------------------------

    # After a refused login, how long before another is allowed. Doubles each time
    # up to the cap, and a login that reaches ready clears it.
    retry_first = 60.0
    retry_cap = 3600.0

    def note_refused(self) -> None:
        self._refusals += 1
        wait = min(self.retry_first * 2 ** (self._refusals - 1), self.retry_cap)
        self._retry_at = time.monotonic() + wait
        LOG.warning("sign-in refused %d time(s); not trying again for %.0f s",
                    self._refusals, wait)

    async def start(self, token: str) -> None:
        import discord

        # Every shell that attaches asks to sign in when Auto Sign-In is on, so
        # one login serves them all, and a refusal is not answered with another
        # attempt straight away.
        if self._task is not None and not self._task.done():
            LOG.debug("sign in asked for while one is already running, ignored")
            return
        wait = self._retry_at - time.monotonic()
        if wait > 0:
            LOG.warning("sign in asked for %.0f s too early after a refusal, ignored", wait)
            return

        self._stopping = False
        # Two options that keep the request surface equal to the visible surface
        # (§2.4-7). By default the library chunks every guild's member list at
        # startup and subscribes to their presences — traffic for members the
        # Friends column never shows, and exactly the guild-member scraping that
        # reads as a bot. We show the friends list, so we ask for neither: friend
        # relationships and their presences arrive over the gateway regardless.
        self.client = discord.Client(
            chunk_guilds_at_startup=False,
            guild_subscriptions=False,
        )
        source = self

        @self.client.event
        async def on_ready() -> None:                    # noqa: ANN202
            LOG.info("gateway ready as %s (%d friend(s))",
                     source.client.user, len(source.client.friends))
            source._refusals = 0
            source.state.signed_in = True
            source.state.detail = "ready"
            source.rebuild()
            # Populate the message boxes in the background so ready is not held
            # up by REST history reads.
            asyncio.create_task(source.fetch_recent_dms())

        @self.client.event
        async def on_message(message: Any) -> None:      # noqa: ANN202
            # New DM, either direction. Guild messages are dropped — the Message
            # Box is DMs only (§2.4-7). A freshly-arrived received message is
            # unread; one you just sent is not.
            m = source._message_from(message)
            if m is None:
                return
            if m.box == "received":
                m.read = False
            source.state.messages[m.id] = m
            source.on_change()

        @self.client.event
        async def on_raw_message_ack(payload: Any) -> None:   # noqa: ANN202
            """The account read something, on this client or another one.

            MESSAGE_ACK carries the channel and the newest message id read, so
            everything in that DM at or below it is now read. This is what makes
            the XMB's envelope badge clear when the author reads the message on his
            phone instead of here — no polling, no fetch, one gateway event
            (§2.4: push only).
            """
            channel_id = str(getattr(payload, "channel_id", "") or "")
            acked = int(getattr(payload, "message_id", 0) or 0)
            if not channel_id or not acked:
                return
            changed = False
            for m in source.state.messages.values():
                if m.box != "received" or m.read:
                    continue
                # Message ids are snowflakes: ordered, so <= is "at or before".
                if m.channel_id != channel_id:
                    continue
                try:
                    if int(m.id) <= acked:
                        m.read = True
                        changed = True
                except ValueError:
                    continue
            if changed:
                source.state.bump()
                source.on_change()

        @self.client.event
        async def on_message_delete(message: Any) -> None:   # noqa: ANN202
            source.state.messages.pop(str(getattr(message, "id", "")), None)
            source.on_change()

        @self.client.event
        async def on_message_edit(_before: Any, after: Any) -> None:   # noqa: ANN202
            m = source._message_from(after)
            if m is None:
                return
            # Keep the read state we already had; an edit is not a new message.
            existing = source.state.messages.get(m.id)
            if existing is not None:
                m.read = existing.read
            source.state.messages[m.id] = m
            source.on_change()

        @self.client.event
        async def on_connect() -> None:                  # noqa: ANN202
            source.state.detail = "connecting"
            source.on_change()

        @self.client.event
        async def on_disconnect() -> None:               # noqa: ANN202
            # The library resumes on its own with the gateway's backoff.  Do not
            # add a reconnect loop here: a shell that runs for days must not
            # reconnect like a script that runs for seconds (§2.4-2).
            if not source._stopping:
                source.state.detail = "connecting"
                source.on_change()

        @self.client.event
        async def on_presence_update(_before: Any, after: Any) -> None:   # noqa: ANN202
            # Fires for friends as Relationship objects and for guild members as
            # Member ones.  Only the first kind is ours: the column shows the
            # friends list and nothing else, so a Member is dropped here rather
            # than mapped (§2.0 — no guilds, and §2.5's "friends only").
            if not isinstance(after, discord.Relationship):
                return
            # One friend changed, so update one row rather than rebuilding.
            friend = source._friend_from(after)
            source.state.friends[friend.id] = friend
            source.last_seen.flush()
            source.on_change()

        @self.client.event
        async def on_relationship_add(_relationship: Any) -> None:        # noqa: ANN202
            source.rebuild()

        @self.client.event
        async def on_relationship_update(_before: Any, _after: Any) -> None:  # noqa: ANN202
            source.rebuild()

        @self.client.event
        async def on_relationship_remove(_relationship: Any) -> None:     # noqa: ANN202
            source.rebuild()

        @self.client.event
        async def on_user_update(_before: Any, _after: Any) -> None:      # noqa: ANN202
            # Name or avatar changed.  Cheap, and it keeps the column honest.
            source.rebuild()

        self.state.detail = "connecting"
        self.on_change()
        self._task = asyncio.create_task(self._run(token))

    async def _run(self, token: str) -> None:
        import discord

        try:
            await self.client.start(token)
        except asyncio.CancelledError:
            raise
        except discord.LoginFailure as exc:
            # Fail closed.  A rejected token is not something to retry — that is
            # exactly the pattern a credential-stuffer produces (§2.4-8).
            LOG.error("sign-in rejected: %s", exc)
            self.state.detail = "auth-failed"
            self.note_refused()
        except discord.HTTPException as exc:
            if getattr(exc, "status", 0) == 429:
                LOG.error("rate limited (429) — treat this as our bug, not as normal: %s", exc)
                self.state.detail = "rate-limited"
            elif "captcha" in str(exc).lower():
                LOG.error("Discord issued a captcha; stopping so it can be solved in the app")
                self.state.detail = "captcha"
            else:
                LOG.error("gateway error: %s", exc)
                self.state.detail = "error"
            self.note_refused()
        except Exception as exc:                         # noqa: BLE001
            LOG.error("client stopped: %s", exc)
            self.state.detail = "error"
            self.note_refused()
        finally:
            self.state.signed_in = False
            self.state.friends = {}
            self.state.messages = {}
            self.last_seen.flush()
            self.on_change()

    async def stop(self) -> None:
        self._stopping = True
        if self.client is not None:
            with contextlib.suppress(Exception):
                await self.client.close()
        if self._task:
            self._task.cancel()
            with contextlib.suppress(asyncio.CancelledError, Exception):
                await self._task
        self._task = None
        self.state.signed_in = False
        self.state.detail = "disconnected"
        self.state.friends = {}
        self.state.messages = {}
        self.on_change()


# --------------------------------------------------------------------------
# The fake source: the same eleven-Friend cast the C++ stub provider serves, over
# the real socket and the real protocol, with no library and no account.
#
# It exists so the whole path — protocol, provider, column, sort rule, balloon —
# can be proven before anything touches Discord, which is the order §2.3a asks
# for.  It also means a broken shell can be told apart from a broken account.
# --------------------------------------------------------------------------

FAKE_CAST = [
    ("f01", "ZeroCooler",  STATUS_ONLINE,        "",                  ""),
    ("f02", "AcidBurn",    STATUS_ONLINE,        "",                  "back on the grid"),
    ("f03", "MidnightRun", STATUS_NOT_AVAILABLE, "",                  ""),
    ("f04", "AlphaWolf",   STATUS_NOT_AVAILABLE, "",                  "brb, dog"),
    # Do Not Disturb is ours rather than the console's, so the fake cast carries
    # one of each: a bare DND row and one with a comment, the same pairing the
    # other states get, so the badge and the balloon can both be seen.
    ("f12", "Sable",       STATUS_DO_NOT_DISTURB, "",                 ""),
    ("f13", "Ironwood",    STATUS_DO_NOT_DISTURB, "",                 "heads down, shipping"),
    ("f05", "PhantomDust", STATUS_IN_GAME,       "WipEout HD Fury",   "zone 40 or bust"),
    ("f06", "Bluebottle",  STATUS_IN_GAME,       "Demon's Souls",     ""),
    ("f07", "Kestrel",     STATUS_OFFLINE,       "",                  "gone fishing"),
    ("f08", "Nightjar",    STATUS_OFFLINE,       "",                  ""),
    ("f09", "Redshift",    STATUS_OFFLINE,       "",                  ""),
    ("f10", "Tsukiyo",     STATUS_OFFLINE,       "",                  ""),
    ("f11", "Vagabond",    STATUS_OFFLINE,       "",                  ""),
]


class FakeSource:
    def __init__(self, state: State, last_seen: LastSeenStore, on_change: Any,
                 churn: float = 0.0) -> None:
        self.state = state
        self.last_seen = last_seen
        self.on_change = on_change
        self.churn = churn
        self._task: Optional[asyncio.Task[None]] = None
        self._presence_status = "online"
        self._presence_comment = ""

    async def start(self, _token: str = "") -> None:
        now = datetime.now(timezone.utc)
        friends = {}
        for index, (fid, name, status, activity, comment) in enumerate(FAKE_CAST):
            if status != STATUS_OFFLINE:
                self.last_seen.observe(fid, True)
            seen = self.last_seen.get(fid)
            if seen is None and index < len(FAKE_CAST) - 1:
                # Everyone but Vagabond has been seen at some point, so the
                # caption ladder is exercised and his absent one still shows as
                # absent.
                seen = now.replace(microsecond=0).isoformat()
            friends[fid] = Friend(fid, name, "", status, activity, comment, seen)
        self.state.friends = friends
        # A couple of fake messages so --fake exercises the Message Box path too.
        stamp = now.replace(microsecond=0).isoformat()
        self.state.messages = {
            "fm1": Message("fm1", "received", "f02", "AcidBurn", "you around later?",
                           "you around later? got a raid slot open if you want in", stamp, read=False),
            "fm2": Message("fm2", "received", "f09", "PhantomDust", "gg earlier",
                           "gg earlier, that last round was insane. rematch tomorrow?", stamp),
            "fm3": Message("fm3", "sent", "f02", "AcidBurn", "yeah I'm down",
                           "yeah I'm down, ping me when you're on", stamp),
        }
        self.state.signed_in = True
        self.state.detail = "ready"
        self.on_change()
        if self.churn > 0:
            self._task = asyncio.create_task(self._churn())

    async def _churn(self) -> None:
        """Walk one Friend around the status set, so a live column can be seen
        re-sorting itself without waiting on a real person to alt-tab."""
        order = [STATUS_ONLINE, STATUS_IN_GAME, STATUS_NOT_AVAILABLE,
                 STATUS_DO_NOT_DISTURB, STATUS_OFFLINE]
        index = 0
        while True:
            await asyncio.sleep(self.churn)
            friend = self.state.friends.get("f01")
            if friend is None:
                return
            index = (index + 1) % len(order)
            friend.status = order[index]
            friend.activity = "Rocket League" if friend.status == STATUS_IN_GAME else ""
            self.last_seen.observe(friend.id, friend.status != STATUS_OFFLINE)
            friend.last_seen = self.last_seen.get(friend.id)
            LOG.info("fake: %s is now %s", friend.name, friend.status)
            self.on_change()

    async def fetch_profile(self, user_id: str) -> bool:
        """The fake source has no bios to read; saying so is the whole method."""
        return True

    async def set_presence(self, status: Optional[str], comment: Optional[str]) -> bool:
        """The fake source's presence: remember it, and show it on your own row.

        No network. It still writes the value through to the state so the column
        redraws, which is what makes the Status and Comment screens testable
        without touching a real account.
        """
        if status is not None:
            self._presence_status = status
        if comment is not None:
            self._presence_comment = comment
        self.state.bump()
        return True

    async def mark_read(self, message_id: str) -> bool:
        """The fake box's ack: flip the flag and tell the shell.

        No network, but the whole visible round trip — which is what makes the
        envelope-clearing path testable without an account.
        """
        m = self.state.messages.get(message_id)
        if m is None:
            return False
        if not m.read:
            m.read = True
            self.state.bump()
            self.on_change()
        return True

    async def send_message(self, to_id: str, body: str) -> bool:
        """The fake cast's send: drop it in the Sent box and tell the shell.

        No network, but the *whole* round trip otherwise — the message appears
        in Sent exactly as a real one would, which is what makes the Reply flow
        testable without messaging a real person.
        """
        if not body:
            return False
        name = next((n for fid, n, *_ in FAKE_CAST if fid == to_id), to_id)
        stamp = datetime.now(timezone.utc).replace(microsecond=0).isoformat()
        subject, rest = split_subject(body)
        mid = f"fs{len(self.state.messages) + 1}"
        self.state.messages[mid] = Message(mid, "sent", to_id, name, subject, rest, stamp)
        self.state.bump()
        LOG.info("Messages: (fake) sent %d character(s) to %s", len(body), name)
        self.on_change()
        return True

    async def stop(self) -> None:
        if self._task:
            self._task.cancel()
            with contextlib.suppress(asyncio.CancelledError):
                await self._task
            self._task = None
        self.state.signed_in = False
        self.state.detail = "disconnected"
        self.state.friends = {}
        self.state.messages = {}
        self.on_change()


# --------------------------------------------------------------------------
# Token handling (§2.4-10): a file outside the repo, 0600, never logged, never
# echoed back over the socket, and refused outright if the mode is wrong.
# --------------------------------------------------------------------------

def read_token(path: Path) -> str:
    try:
        mode = path.stat().st_mode & 0o777
    except FileNotFoundError:
        raise SystemExit(
            f"no token at {path}\n"
            f"  put your user token there and chmod 600 it — see docs/DISCORD-CLIENT.md"
        )
    if mode & 0o077:
        raise SystemExit(f"{path} is mode {mode:03o}; chmod 600 it before use")
    token = path.read_text().strip()
    if not token:
        raise SystemExit(f"{path} is empty")
    return token


async def amain(args: argparse.Namespace) -> int:
    state = State()
    server = Server(Path(args.socket), state)
    coalescer = Coalescer(server, state)
    # The fake cast keeps its own history file. The real one cannot be
    # regenerated (§2.5), so a test run must not be able to write into it.
    last_seen = LastSeenStore(
        LAST_SEEN_FILE.with_name("friends-lastseen-fake.json") if args.fake else LAST_SEEN_FILE)

    def changed() -> None:
        coalescer.schedule()

    if args.fake:
        source: Any = FakeSource(state, last_seen, changed, churn=args.churn)
        token = ""
    else:
        avatars = AvatarCache()
        source = DiscordSource(state, last_seen, avatars, changed)
        # When an avatar finishes downloading, rebuild so the records pick up the
        # now-cached path. A plain rebroadcast would not: the path is captured
        # into each record when the row is built, so a record built before its
        # picture arrived keeps an empty avatar until the next rebuild. Friends
        # rebuild constantly on presence, but your own row rarely does — which is
        # why your picture was the one that never showed.
        avatars.on_ready = source.rebuild
        token = read_token(Path(args.token_file))

    # What the shell's Auto Sign-In switch says.  Read once, here, because the
    # only moment it decides anything is a few lines below; set_auto_signin
    # keeps it current for the log and for a future restart-in-place, and
    # deliberately does not sign anyone in or out.
    config_path = Path(args.config)
    auto_signin = read_auto_signin(config_path)

    async def on_command(cmd: str, msg: dict[str, Any]) -> None:
        # Every command comes from a button press in the XMB — nothing here acts
        # on its own (§2.4-3).
        nonlocal auto_signin
        if cmd == "sign_in" and not state.signed_in:
            LOG.info("sign in, by request from the shell")
            await source.start(token)
        elif cmd == "sign_out" and state.signed_in:
            LOG.info("sign out, by request from the shell")
            await source.stop()
            last_seen.flush()
        elif cmd == "send_message":
            # Straight through to the source; both of them implement it, and
            # neither is asked to do anything unless the shell said so.
            to_id = str(msg.get("to", ""))
            body = str(msg.get("body", ""))
            if not to_id or not body:
                LOG.warning("send_message with no recipient or no body, ignored")
            else:
                await source.send_message(to_id, body)
        elif cmd == "mark_read":
            # Opening a message in the Message Box acknowledges it to Discord, so
            # the read state the XMB shows and the one the phone shows are the
            # same state (see DiscordSource.mark_read). One press, one write.
            mid = str(msg.get("id", ""))
            if mid:
                await source.mark_read(mid)
        elif cmd == "fetch_profile":
            # One profile read, from opening one profile screen.
            who = str(msg.get("id", ""))
            if who:
                await source.fetch_profile(who)
        elif cmd == "set_status":
            # One press, one gateway op. The word is the shell's; the mapping to
            # Discord's own three lives in set_presence.
            await source.set_presence(str(msg.get("value", "online")), None)
        elif cmd == "set_comment":
            # An empty string is a real value here — it clears the comment — so
            # this must not be folded into a falsy check.
            await source.set_presence(None, str(msg.get("value", "")))
        elif cmd == "set_auto_signin":
            # A setting for *next* launch. Acting on it now would make one
            # switch do two jobs, and the shell has already written it to
            # config.json — this only saves us watching the file.
            auto_signin = bool(msg.get("value", True))
            LOG.info("auto sign-in is now %s (takes effect next start)",
                     "on" if auto_signin else "off")

    server.on_command = on_command
    await server.start()

    loop = asyncio.get_running_loop()
    stopping = asyncio.Event()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stopping.set)

    if args.wait:
        LOG.info("--wait: holding signed out until the shell asks")
    elif not auto_signin:
        LOG.info("auto sign-in is off in %s; waiting for the shell to ask", config_path)
    else:
        await source.start(token)

    await stopping.wait()
    LOG.info("shutting down")
    with contextlib.suppress(Exception):
        await source.stop()
    last_seen.flush()
    await server.close()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="XMB Phoenix Friends — Discord sidecar")
    parser.add_argument("--socket", default=str(default_socket_path()),
                        help="unix socket to serve on")
    parser.add_argument("--token-file", default=str(TOKEN_FILE),
                        help="file holding the user token (mode 0600)")
    parser.add_argument("--fake", action="store_true",
                        help="serve a fixed cast; no library, no account, no network")
    parser.add_argument("--churn", type=float, default=0.0, metavar="SECONDS",
                        help="with --fake, move one Friend around the status set")
    parser.add_argument("--config", default=str(default_config_path()),
                        help="the shell's config.json, read for friends.auto-signin")
    parser.add_argument("--wait", action="store_true",
                        help="do not connect until the shell asks, whatever auto-signin says")
    parser.add_argument("--log-level", default="info",
                        choices=["debug", "info", "warning", "error"])
    args = parser.parse_args()

    logging.basicConfig(
        level=getattr(logging, args.log_level.upper()),
        format="%(asctime)s %(levelname)-7s %(message)s",
        datefmt="%H:%M:%S",
    )
    try:
        return asyncio.run(amain(args))
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())

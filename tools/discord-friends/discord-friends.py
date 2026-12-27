#!/usr/bin/env python3
"""XMB Phoenix: friends and messages, from the Discord app on this computer.

    run.sh            for real
    run.sh --fake     a made-up cast, for trying the shell out

The shell speaks the console's words (online, not available, in game) over a socket and
knows nothing of Discord; this turns one into the other. docs/DISCORD-CLIENT.md.
"""

from __future__ import annotations

import argparse
import asyncio
import contextlib
import json
import logging
import os
import re
import shutil
import signal
import socket
import subprocess
import sys
import unicodedata
import urllib.error
import urllib.parse
import urllib.request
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
    """Whether a message opened in the XMB counts as read in Discord too, from the
    shell's `messages.ack-on-open`. Yes, unless it says no."""
    try:
        return bool(json.loads(path.read_text())["messages"]["ack-on-open"])
    except (OSError, ValueError, KeyError, TypeError):
        return True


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
    def __init__(self, directory: Path = AVATAR_DIR, gap: float = 0.1) -> None:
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
                    async with Web().get(asset) as answer:
                        data = await answer.read()
                    if answer.status != 200 or not data:
                        raise OSError(answer.status)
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


class Web:
    """Reads pages without holding anybody up."""
    class Answer:
        def __init__(self, status: int, data: bytes) -> None:
            self.status, self.data = status, data

        async def read(self) -> bytes:
            return self.data

        async def text(self) -> str:
            return self.data.decode("utf-8", "replace")

        async def json(self) -> Any:
            return json.loads(self.data)

    @contextlib.asynccontextmanager
    async def get(self, url: str, timeout: float = 15, headers: Optional[dict[str, str]] = None):
        def read() -> Web.Answer:
            request = urllib.request.Request(url, headers={"User-Agent": "xmb-phoenix"} | (headers or {}))
            try:
                with urllib.request.urlopen(request, timeout=timeout) as r:
                    return Web.Answer(r.status, r.read(8 << 20))
            except urllib.error.HTTPError as exc:
                return Web.Answer(exc.code, b"")
        yield await asyncio.to_thread(read)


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
# The Discord app on this computer.
#
# The app is signed in already and knows every friend, status and message, so it is
# asked: a small plugin in it (vencord/xmbPhoenix.desktop) connects to a second
# socket here and says what it shows. Nothing here signs in, holds a token or talks
# to Discord; only pictures are fetched, from the address the app gives.
# --------------------------------------------------------------------------

# Discord's kinds of activity. Listening, watching and a status of one's own are not games.
PLAYING, STREAMING, LISTENING, WATCHING, CUSTOM, COMPETING = range(6)
CALL, PLAIN, REPLY = 3, 0, 19

DISCORD_WORD = {"online": "online", "idle": "idle", "dnd": "dnd", "do_not_disturb": "dnd",
                "not_available": "idle", "invisible": "invisible", "offline": "invisible"}


def discord_running() -> bool:
    for comm in Path("/proc").glob("[0-9]*/comm"):
        with contextlib.suppress(OSError):
            if comm.read_text().strip().lower() in ("discord", "vesktop", "vesktop.bin", "discordcanary", "discordptb"):
                return True
    return False


def start_discord() -> bool:
    """Starts it in the background, without its window, as a unit of its own: it must
    not end with this program or run under this service's limits."""
    command = os.environ.get("PHOENIX_DISCORD_COMMAND", "").split()
    if not command:
        found = next(filter(None, map(shutil.which, ("discord", "vesktop", "discord-canary", "discord-ptb"))), None)
        if not found:
            return False
        command = [found, "--start-minimized"]
    try:
        subprocess.run(["systemd-run", "--user", "--collect", "--quiet", "--", *command], check=True, timeout=10)
    except (OSError, subprocess.SubprocessError) as exc:
        LOG.warning("could not start Discord (%s)", exc)
        return False
    return True


class AppSource:
    def __init__(self, state: State, last_seen: LastSeenStore, avatars: AvatarCache, on_change: Any,
                 path: Path) -> None:
        self.state, self.last_seen, self.avatars, self.on_change, self.path = state, last_seen, avatars, on_change, path
        self.ack_on_open = read_ack_on_open(default_config_path())
        self.wanted = False             # signed in, as far as the shell is concerned
        self.app: Optional[asyncio.StreamWriter] = None
        self.told: dict[str, Any] = {}  # the last thing the app said, by kind
        self.profiles: dict[str, dict[str, Any]] = {}
        self.read_here: set[str] = set()
        self._server: Optional[asyncio.AbstractServer] = None
        self._waiting: Optional[asyncio.Task[None]] = None
        self._steam_key = steam_key()

    # -- the app ----------------------------------------------------------

    async def listen(self) -> None:
        self.path.parent.mkdir(parents=True, exist_ok=True, mode=0o700)
        self.path.unlink(missing_ok=True)
        self._server = await asyncio.start_unix_server(self._serve, path=str(self.path), limit=16 << 20)
        os.chmod(self.path, 0o600)

    async def _serve(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        if self.app is not None:
            self.app.close()            # the app was reloaded
        self.app = writer
        LOG.info("the Discord app is here")
        try:
            if self.wanted:
                await self.tell("history")
            while line := await reader.readline():
                try:
                    said = json.loads(line)
                    if said.get("type") == "profile":
                        await self._profile(said)
                    else:
                        self.told[said["type"]] = said
                        self.rebuild()
                except (ValueError, KeyError, TypeError, AttributeError) as exc:
                    LOG.warning("did not understand the Discord app (%s: %s)", type(exc).__name__, exc)
        except (ConnectionError, ValueError):
            pass
        finally:
            if self.app is writer:
                self.app = None
                self.told.clear()
                self._gone()
                LOG.info("the Discord app is gone")
            writer.close()

    async def tell(self, cmd: str, **what: Any) -> bool:
        if self.app is None:
            return False
        try:
            self.app.write(json.dumps({"cmd": cmd, **what}).encode() + b"\n")
            await self.app.drain()
        except ConnectionError:
            return False
        return True

    def _gone(self) -> None:
        for f in self.state.friends.values():
            self.last_seen.observe(f.id, f.status != STATUS_OFFLINE and not f.is_me)
        self.last_seen.flush()
        self.state.signed_in = False
        self.state.detail = "disconnected"
        self.state.friends, self.state.messages = {}, {}
        self.on_change()

    # -- what it says, in the console's words -----------------------------

    @staticmethod
    def map_status(status: str, playing: str) -> str:
        if status in ("offline", "invisible", "unknown", "", None):
            return STATUS_OFFLINE
        if playing:
            return STATUS_IN_GAME
        return {"idle": STATUS_NOT_AVAILABLE, "dnd": STATUS_DO_NOT_DISTURB}.get(status, STATUS_ONLINE)

    @staticmethod
    def split_activities(activities: Iterable[dict[str, Any]]) -> tuple[str, str, dict[str, str]]:
        """(the game, the comment, what the profile says about the activity)

        A game is a game. Music or a film is no reason to say In Game: it goes on
        the profile page and leaves the status alone."""
        game, comment, about, other = "", "", {}, {}
        for a in activities or ():
            kind = a.get("type", PLAYING)
            text = {k: demojize((a.get(k) or "").strip()) for k in ("name", "details", "state")}
            if kind == CUSTOM:
                comment = comment or joined(a.get("emoji"), text["state"])
                continue
            facts = {"details": text["details"], "state": text["state"]}
            size = a.get("party")
            if isinstance(size, list) and len(size) == 2 and size[1]:
                facts["party"] = f"{size[0]} of {size[1]}"
            with contextlib.suppress(TypeError, ValueError, OverflowError, OSError):
                since = float(a.get("since"))
                since = since / 1000 if since > 1e11 else since
                facts["since"] = datetime.fromtimestamp(since, timezone.utc).isoformat(timespec="seconds")
            if kind in (PLAYING, STREAMING, COMPETING):
                # A stream is named after the site; the game is in its state.
                name = (text["state"] or text["name"]) if kind == STREAMING else text["name"]
                # What says most about itself wins: a launcher often runs beside the game.
                if name and (not game or (facts["details"] and not about.get("details"))):
                    game, about = name, facts
            elif not other:
                other = facts | ({} if facts["details"] else {"details": text["name"]})
        return game, comment, about or other

    def _friend(self, p: dict[str, Any], is_me: bool = False) -> Friend:
        uid, status = str(p["id"]), p.get("status") or "offline"
        game, comment, about = self.split_activities(p.get("activities"))
        if is_me:
            comment = joined(p.get("emoji"), demojize(p.get("comment") or ""))
        # Your own status is one you chose, so a game does not take its place. "Online" is
        # what it says when you chose nothing.
        shown = self.map_status(status, "" if is_me and status != "online" else game)
        reachable = shown != STATUS_OFFLINE
        before = self.state.friends.get(uid)
        if not is_me and (reachable or (before and before.status != STATUS_OFFLINE)):
            self.last_seen.observe(uid, True)       # now, or a moment ago
        key = p.get("avatar") or "default"
        picture = self.avatars.cached(uid, key)
        if picture is None and p.get("avatar_url"):
            self.avatars.request(uid, key, urllib.parse.urljoin("https://discord.com", p["avatar_url"]))
        known = self.profiles.get(uid, {})
        about = about if reachable else {}
        return Friend(
            id=uid, name=clean_name(p.get("nick") or p.get("name") or "", fallback=p.get("username") or uid),
            avatar=str(picture or ""), status=shown, activity=game if shown == STATUS_IN_GAME else "",
            comment=comment, is_me=is_me, last_seen=None if is_me else self.last_seen.get(uid),
            activity_details=about.get("details", ""), activity_state=about.get("state", ""),
            activity_party=about.get("party", ""), activity_since=about.get("since"), **known)

    def _message(self, m: dict[str, Any], me: str, read: dict[str, Any]) -> Optional[Message]:
        if m.get("kind") not in (PLAIN, REPLY, CALL, None):
            return None                 # "pinned a message" and the like
        sent = str(m.get("author")) == me
        other, channel, mid = m["other"], str(m["channel"]), str(m["id"])
        text = _MENTION.sub(lambda x: "@" + (self.state.friends[x[1]].name if x[1] in self.state.friends else "someone"),
                            _OWN_EMOJI.sub(r":\1:", m.get("content") or ""))
        kinds = m.get("attachments") or []
        if m.get("kind") == CALL:
            text = "(Call)"
        elif not text and kinds:
            text = "(Photo)" if all(k.startswith("image/") for k in kinds) else "(Video)" if all(k.startswith("video/") for k in kinds) else "(File)"
        elif not text and m.get("stickers"):
            text = f"({m['stickers'][0]})"
        subject, body = split_subject(demojize(text))
        acked = read.get(channel)
        return Message(
            id=mid, box="sent" if sent else "received", correspondent_id=str(other["id"]),
            correspondent_name=clean_name(other.get("name") or "", fallback=other.get("username") or str(other["id"])),
            subject=subject, body=body, when=str(m.get("when") or ""), channel_id=channel, has_attachment=bool(kinds),
            read=sent or mid in self.read_here or bool(acked and int(mid) <= int(acked)))

    def rebuild(self) -> None:
        if not self.wanted or "state" not in self.told:
            return
        said = self.told["state"]
        friends: dict[str, Friend] = {}
        for p, is_me in [(said["me"], True), *((f, False) for f in said.get("friends", ()))]:
            f = self._friend(p, is_me)
            friends.setdefault(f.id, f)
        self.state.friends = friends
        box = self.told.get("messages") or {}
        found = (self._message(m, str(box.get("me")), box.get("read") or {}) for m in box.get("messages", ()))
        self.state.messages = {m.id: m for m in found if m is not None}
        if not self.state.signed_in:
            LOG.info("signed in, %d friends", len(friends) - 1)
        self.state.signed_in, self.state.detail = True, "ready"
        self.last_seen.prune({f.id for f in friends.values() if not f.is_me})
        self.last_seen.flush()
        self.on_change()

    async def _profile(self, said: dict[str, Any]) -> None:
        uid = str(said["id"])
        known = self.profiles[uid] = {"about_me": demojize((said.get("bio") or "").strip())}
        self.rebuild()
        steam = next((a for a in said.get("accounts", ()) if a.get("type") == "steam"), None)
        if steam:
            sid, web = str(steam["id"]), Web()
            if self._steam_key:
                (level, badges), art = await steam_badges(web, self._steam_key, sid), []
            else:
                level, badges, art = await steam_badges_public(web, sid)
            known.update(steam_id=sid, steam_name=str(steam.get("name") or ""), steam_level=level, steam_badges=badges, recent_art=art)
            self.rebuild()

    # -- what the shell asks ----------------------------------------------

    async def start(self, launch: bool = False) -> None:
        """Signed in from here on. Discord itself is only started when the shell asks,
        never at login."""
        if self._server is None:
            await self.listen()
        self.wanted = True
        if self.app is not None:
            await self.tell("history")
            self.rebuild()
        elif launch and (self._waiting is None or self._waiting.done()):
            self._waiting = asyncio.create_task(self._wait_for_app())

    async def _wait_for_app(self) -> None:
        """Discord is started once, when it is not running. If it says nothing for a
        minute it has no plugin, and the shell is told so."""
        await asyncio.sleep(6)          # it asks again every five seconds
        if self.app is None and self.wanted:
            self.state.detail = "connecting"
            self.on_change()
            if not discord_running() and not start_discord():
                LOG.warning("Discord is not installed")
            await asyncio.sleep(60)
            if self.app is None and self.wanted:
                LOG.warning("nothing from Discord; is the plugin in it? docs/DISCORD-CLIENT.md")
                self.state.detail = "no-plugin"
                self.on_change()

    async def stop(self) -> None:
        self.wanted = False
        if self._waiting:
            self._waiting.cancel()
        self._gone()

    async def close(self) -> None:
        await self.stop()
        if self.app is not None:
            self.app.close()
        if self._server is not None:
            self._server.close()
        self.path.unlink(missing_ok=True)

    async def fetch_profile(self, user_id: str) -> bool:
        return user_id in self.profiles or await self.tell("profile", id=user_id)

    async def set_presence(self, status: Optional[str], comment: Optional[str]) -> bool:
        done = True
        if status is not None:
            done = await self.tell("status", value=DISCORD_WORD.get(status, "online"))
        if comment is not None:
            done = await self.tell("comment", value=comment) and done
        return done

    async def mark_read(self, message_id: str) -> bool:
        m = self.state.messages.get(message_id)
        if m is None:
            return False
        if not m.read:
            self.read_here.add(message_id)
            m.read = True
            self.on_change()
            if self.ack_on_open:
                await self.tell("read", channel=m.channel_id, id=m.id)
        return True

    async def send_message(self, to_id: str, body: str) -> bool:
        return bool(body) and await self.tell("message", to=to_id, body=body)


_OWN_EMOJI = re.compile(r"<a?:(\w+):\d+>")
_MENTION = re.compile(r"<@!?(\d+)>")


def joined(emoji: Optional[dict[str, Any]], text: str) -> str:
    """A status of one's own: its emoji, in letters the font has, and its text."""
    name = (emoji or {}).get("name") or ""
    mark = f":{name}:" if (emoji or {}).get("id") else demojize(name)
    return f"{mark} {text}".strip()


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

    async def start(self, launch: bool = False) -> None:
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
    else:
        avatars = AvatarCache()
        source = AppSource(state, last_seen, avatars, changed, Path(args.socket).with_name("discord-app.sock"))
        avatars.on_ready = source.rebuild       # a picture has arrived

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
            await source.start(launch=True)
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
        await source.start()

    await stopping.wait()
    LOG.info("shutting down")
    with contextlib.suppress(Exception):
        await (source.stop() if args.fake else source.close())
    last_seen.flush()
    await server.close()
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="XMB Phoenix Friends — Discord sidecar")
    parser.add_argument("--socket", default=str(default_socket_path()),
                        help="unix socket to serve on")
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

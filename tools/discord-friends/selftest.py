#!/usr/bin/env python3
"""OpenXMB — sidecar self-test.

Two things are checked, and neither one touches Discord:

  1. **The mapping**, against the *real* library's objects — Discord's status set
     onto the console's, and the activity/comment split. This is the part that
     would silently show the wrong thing, and it is pure functions, so it can be
     tested without an account.
  2. **The protocol**, by starting the sidecar with --fake and reading a snapshot
     off the socket exactly as the shell does.

Run:  tools/discord-friends/.venv/bin/python tools/discord-friends/selftest.py
(the mapping half needs the venv; the protocol half runs under any Python 3.11+)
"""

from __future__ import annotations

import asyncio
import importlib.util
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent

spec = importlib.util.spec_from_file_location(
    "openxmb_discord_friends", HERE / "openxmb-discord-friends.py")
assert spec and spec.loader
sidecar = importlib.util.module_from_spec(spec)
# Registered before execution because @dataclass resolves annotations through
# sys.modules, and the sidecar's filename has dashes in it, so it can only be
# loaded this way.
sys.modules[spec.name] = sidecar
spec.loader.exec_module(sidecar)

failures: list[str] = []


def check(what: str, got: object, expected: object) -> None:
    if got != expected:
        failures.append(f"{what}: got {got!r}, expected {expected!r}")
        print(f"  FAIL  {what}: {got!r} != {expected!r}")
    else:
        print(f"  ok    {what}")


def test_status_mapping() -> None:
    print("status mapping (docs/FRIENDS.md §1.2, §2.3-2)")
    m = sidecar.DiscordSource.map_status
    check("online with nothing playing", m("online", ""), sidecar.STATUS_ONLINE)
    check("idle is Not Available", m("idle", ""), sidecar.STATUS_NOT_AVAILABLE)
    # **dnd no longer folds into Not Available** (2026-08-20). The fold made the
    # mapping lossy — two Discord states arriving as one console state — and the
    # write direction then had to guess which one to send back, and guessed
    # wrong. See docs/DISCORD-CLIENT.md §5.
    check("dnd is Do Not Disturb", m("dnd", ""), sidecar.STATUS_DO_NOT_DISTURB)
    check("offline", m("offline", ""), sidecar.STATUS_OFFLINE)
    check("invisible reads as offline", m("invisible", ""), sidecar.STATUS_OFFLINE)
    check("playing outranks online", m("online", "Rocket League"), sidecar.STATUS_IN_GAME)
    check("playing outranks idle", m("idle", "Rocket League"), sidecar.STATUS_IN_GAME)
    # A friend whose client dropped mid-game is gone, whatever the stale activity
    # says — the console never shows a game title for someone who is offline.
    check("offline outranks playing", m("offline", "Rocket League"), sidecar.STATUS_OFFLINE)
    check("unknown status is not invented", m("", ""), sidecar.STATUS_OFFLINE)


def test_activity_split() -> None:
    print("activity vs comment (§2.3: two fields, never collapsed)")
    try:
        import discord
    except ImportError:
        print("  skip  (no venv — run setup-venv.sh)")
        return

    split = sidecar.DiscordSource.split_activities
    game = discord.Game(name="Demon's Souls")
    custom = discord.CustomActivity(name="gone fishing")
    listening = discord.Activity(type=discord.ActivityType.listening, name="Spotify")

    check("game alone", split([game]), ("Demon's Souls", ""))
    check("custom status alone", split([custom]), ("", "gone fishing"))
    check("both, in either order", split([custom, game]), ("Demon's Souls", "gone fishing"))
    check("both, reversed", split([game, custom]), ("Demon's Souls", "gone fishing"))
    check("listening counts as an activity", split([listening]), ("Spotify", ""))
    check("nothing", split([]), ("", ""))
    check("first activity wins", split([game, listening]), ("Demon's Souls", ""))


def test_protocol() -> None:
    print("protocol round-trip (--fake, real socket)")
    with tempfile.TemporaryDirectory() as tmp:
        sock_path = Path(tmp) / "friends.sock"
        proc = subprocess.Popen(
            [sys.executable, str(HERE / "openxmb-discord-friends.py"),
             "--fake", "--socket", str(sock_path), "--log-level", "warning"],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
            env={**os.environ, "XDG_DATA_HOME": tmp})
        try:
            for _ in range(100):
                if sock_path.exists():
                    break
                time.sleep(0.05)
            else:
                failures.append("sidecar never created its socket")
                print("  FAIL  sidecar never created its socket")
                return

            client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            client.settimeout(5.0)
            client.connect(str(sock_path))
            stream = client.makefile("rb")

            hello = json.loads(stream.readline())
            check("hello first", hello.get("type"), "hello")
            check("protocol version", hello.get("v"), sidecar.PROTOCOL_VERSION)

            snapshot = json.loads(stream.readline())
            check("snapshot follows", snapshot.get("type"), "friends")
            check("signed in", snapshot.get("signed_in"), True)
            check("whole cast", len(snapshot.get("friends", [])), len(sidecar.FAKE_CAST))

            statuses = {f["status"] for f in snapshot["friends"]}
            check("every status is in the mapped set", statuses <= {
                sidecar.STATUS_ONLINE, sidecar.STATUS_NOT_AVAILABLE,
                sidecar.STATUS_DO_NOT_DISTURB,
                sidecar.STATUS_IN_GAME, sidecar.STATUS_OFFLINE}, True)
            check("the fake cast exercises Do Not Disturb",
                  sidecar.STATUS_DO_NOT_DISTURB in statuses, True)

            playing = [f for f in snapshot["friends"] if f["status"] == sidecar.STATUS_IN_GAME]
            check("in_game rows carry a title", all(f["activity"] for f in playing), True)
            others = [f for f in snapshot["friends"] if f["status"] != sidecar.STATUS_IN_GAME]
            check("nobody else does", any(f["activity"] for f in others), False)

            # Sign out is a command from the shell; it must empty the column.
            client.sendall(b'{"cmd":"sign_out"}\n')
            deadline = time.time() + 5
            while time.time() < deadline:
                message = json.loads(stream.readline())
                if message.get("type") == "friends" and not message["signed_in"]:
                    break
            else:
                message = {"signed_in": True, "friends": [1]}
            check("sign_out signs out", message.get("signed_in"), False)
            check("and empties the column", len(message.get("friends", [])), 0)

            # Both, and in this order: makefile() dups the descriptor, so the
            # connection stays open at the sidecar's end until the stream goes.
            stream.close()
            client.close()
        finally:
            # A sidecar that does not die on SIGTERM is a bug in the sidecar —
            # this waits rather than escalating, so it shows up as a failure.
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                failures.append("sidecar ignored SIGTERM")
                print("  FAIL  sidecar ignored SIGTERM")
                proc.kill()
                proc.wait(timeout=5)
            else:
                print("  ok    stops on SIGTERM")


# --------------------------------------------------------------------------
# The presence round trip, against a stub client.
#
# `set_presence` is the one place where two independent facts have to be held at
# once — your status and your comment — and Discord's `change_presence` replaces
# both together.  Every bug this screen has had has been one half quietly
# overwriting the other, so the pairs are checked directly rather than inferred.
# --------------------------------------------------------------------------

class _StubUser:
    id = 424242
    name = "tester"
    global_name = "Tester"
    display_name = "Tester"
    display_avatar = None
    activities = ()


class _StubSettings:
    def __init__(self, status: str) -> None:
        self.status = status


class _StubClient:
    """Just enough of a discord.Client for set_presence and rebuild.

    `settings.status` is the **cache** — deliberately left stale, because that is
    the condition the bug needs: Discord has not echoed the change back yet.
    """

    def __init__(self, status: str = "online") -> None:
        self.user = _StubUser()
        self.settings = _StubSettings(status)
        self.activities = ()
        self.friends = []
        self.connections = ()
        self.published: list[tuple[str, object]] = []

    async def change_presence(self, status=None, activity=None):   # noqa: ANN001
        self.published.append((str(getattr(status, "value", status)),
                               getattr(activity, "name", None)))


def _source(tmp: str, status: str = "online"):
    state = sidecar.State()
    last_seen = sidecar.LastSeenStore(Path(tmp) / "lastseen.json")
    avatars = sidecar.AvatarCache(Path(tmp) / "avatars")
    src = sidecar.DiscordSource(state, last_seen, avatars, lambda: None)
    src.client = _StubClient(status)
    return src


def test_presence() -> None:
    print("presence: a comment must never move your status")
    try:
        import discord      # noqa: F401
    except ImportError:
        print("  skip  (no venv — run setup-venv.sh)")
        return

    with tempfile.TemporaryDirectory() as tmp:
        # 1. Set Do Not Disturb, then set a comment. The settings cache still
        #    says "online" the whole time, which is exactly what happens for the
        #    second or so before Discord echoes the change back.
        src = _source(tmp, status="online")
        asyncio.run(src.set_presence("dnd", None))
        check("status publishes as dnd", src.client.published[-1][0], "dnd")
        asyncio.run(src.set_presence(None, "heads down"))
        check("a comment keeps Do Not Disturb", src.client.published[-1][0], "dnd")
        check("and carries the comment", src.client.published[-1][1], "heads down")

        # 2. The same for Not Available, which maps to idle.
        src = _source(tmp, status="online")
        asyncio.run(src.set_presence("idle", None))
        asyncio.run(src.set_presence(None, "brb"))
        check("a comment keeps Not Available", src.client.published[-1][0], "idle")

        # 3. And for online, where there is nothing to preserve but the comment
        #    must still not push the status somewhere else.
        src = _source(tmp, status="online")
        asyncio.run(src.set_presence("online", None))
        asyncio.run(src.set_presence(None, "hello"))
        check("a comment keeps Online", src.client.published[-1][0], "online")

        # 4. The reverse: setting a status must not wipe a comment that is
        #    already there. `change_presence` replaces the whole presence, so
        #    this is the same bug from the other side.
        src = _source(tmp, status="online")
        asyncio.run(src.set_presence(None, "gone fishing"))
        asyncio.run(src.set_presence("dnd", None))
        check("a status keeps the comment", src.client.published[-1][1], "gone fishing")

        # 5. Your own row reports what you set, not what the stale cache says —
        #    this is the half the *badge* reads, and the one that was flipping
        #    back to the old icon a frame after it changed.
        src = _source(tmp, status="online")
        asyncio.run(src.set_presence("dnd", None))
        me = src._me()
        check("your own row shows Do Not Disturb",
              me.status, sidecar.STATUS_DO_NOT_DISTURB)

        # 6. And a game does not downgrade a status you chose. A Friend playing
        #    something shows In Game; you, having deliberately picked Do Not
        #    Disturb, keep it — which is what Discord itself shows.
        src = _source(tmp, status="online")
        src.client.activities = (discord.Game(name="Rocket League"),)
        asyncio.run(src.set_presence("dnd", None))
        check("a game does not override a chosen status",
              src._me().status, sidecar.STATUS_DO_NOT_DISTURB)
        # Online is the absence of a choice, so a game still promotes it.
        src = _source(tmp, status="online")
        src.client.activities = (discord.Game(name="Rocket League"),)
        asyncio.run(src.set_presence("online", None))
        check("but it still promotes Online to In Game",
              src._me().status, sidecar.STATUS_IN_GAME)


def test_mark_read() -> None:
    """Opening a message in the XMB must acknowledge it.

    Against --fake, so it is the *protocol* that is proven end to end: the shell
    sends `mark_read`, the sidecar acts on it, and a fresh snapshot comes back
    with the message read. The real source does the same thing plus one HTTP ack.
    """
    print("mark_read round-trip (--fake, real socket)")
    with tempfile.TemporaryDirectory() as tmp:
        sock_path = Path(tmp) / "friends.sock"
        proc = subprocess.Popen(
            [sys.executable, str(HERE / "openxmb-discord-friends.py"),
             "--fake", "--socket", str(sock_path), "--log-level", "warning"],
            stdout=subprocess.DEVNULL, stderr=subprocess.PIPE,
            env={**os.environ, "XDG_DATA_HOME": tmp})
        try:
            for _ in range(100):
                if sock_path.exists():
                    break
                time.sleep(0.05)
            else:
                failures.append("sidecar never created its socket")
                print("  FAIL  sidecar never created its socket")
                return

            client = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            client.settimeout(5.0)
            client.connect(str(sock_path))
            stream = client.makefile("rb")

            unread = None
            deadline = time.time() + 5
            while time.time() < deadline:
                msg = json.loads(stream.readline())
                if msg.get("type") == "messages":
                    unread = [m for m in msg["messages"]
                              if m["box"] == "received" and not m["read"]]
                    break
            check("the fake box starts with unread mail", bool(unread), True)
            if not unread:
                return

            target = unread[0]["id"]
            client.sendall(json.dumps({"cmd": "mark_read", "id": target}).encode() + b"\n")

            got = None
            deadline = time.time() + 5
            while time.time() < deadline:
                msg = json.loads(stream.readline())
                if msg.get("type") != "messages":
                    continue
                hit = [m for m in msg["messages"] if m["id"] == target]
                if hit and hit[0]["read"]:
                    got = hit[0]
                    break
            check("mark_read marks it read", got is not None, True)

            stream.close()
            client.close()
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                failures.append("sidecar ignored SIGTERM")
                proc.kill()
                proc.wait(timeout=5)


def test_sign_in_guard() -> None:
    """A burst of sign-in requests must be one login, and a refusal must cost time.

    Every shell that attaches asks to sign in when Auto Sign-In is on. On
    2026-12-24 eleven shells attached within a minute and each one became its own
    login, which Discord answered with 403s. The client here is a stub that is
    refused, so nothing reaches the network.
    """
    print("sign-in guard (stub client, no network)")

    async def scenario(tmp: str) -> None:
        attempts: list[str] = []
        src = _source(tmp)

        async def refused(token: str) -> None:
            attempts.append(token)
            await asyncio.sleep(0.05)
            src.state.detail = "error"
            if hasattr(src, "note_refused"):
                src.note_refused()

        src._run = refused
        for _ in range(10):
            await src.start("x")
        await asyncio.sleep(0.2)
        check("ten requests at once are one login", len(attempts), 1)
        await src.start("x")
        await asyncio.sleep(0.1)
        check("no new login straight after a refusal", len(attempts), 1)
        if hasattr(src, "_retry_at"):
            first = src._retry_at - time.monotonic()
            src._retry_at = 0.0
        await src.start("x")
        await asyncio.sleep(0.1)
        check("allowed again once the wait is over", len(attempts), 2)
        if hasattr(src, "_retry_at"):
            check("the second wait is longer", src._retry_at - time.monotonic() > first, True)

    try:
        import discord  # noqa: F401
    except ImportError:
        print("  skip  (no venv - run setup-venv.sh)")
        return
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(scenario(tmp))


def main() -> int:
    test_status_mapping()
    test_activity_split()
    test_presence()
    test_protocol()
    test_mark_read()
    test_sign_in_guard()
    print()
    if failures:
        print(f"{len(failures)} failure(s)")
        return 1
    print("all good")
    return 0


if __name__ == "__main__":
    sys.exit(main())

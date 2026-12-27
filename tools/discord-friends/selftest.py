#!/usr/bin/env python3
"""The friends helper against a pretend Discord app and a pretend shell. No account,
no network, nothing outside a temporary folder.

    tools/discord-friends/selftest.py
"""
import asyncio, json, os, pathlib, sys, tempfile, time

HERE = pathlib.Path(__file__).resolve().parent
failed = 0


def check(what, got, wanted):
    global failed
    if got != wanted:
        failed += 1
        print(f"FAIL  {what}\n      got    {got!r}\n      wanted {wanted!r}")
    else:
        print(f"ok    {what}")


def person(i, name, status="offline", *activities, **more):
    return {"id": str(i), "username": name.lower(), "name": name, "avatar": "", "status": status, "activities": list(activities)} | more


GAME = {"type": 0, "name": "Demon's Souls", "details": "Boletarian Palace", "state": "Soul level 40", "party": [2, 4], "since": 1_790_000_000_000}
LAUNCHER = {"type": 0, "name": "Steam"}
MUSIC = {"type": 2, "name": "Spotify", "details": "A Song", "state": "A Band"}
STREAM = {"type": 1, "name": "Twitch", "details": "Come in", "state": "WipEout"}
OWN = {"type": 4, "name": "Custom Status", "state": "gone fishing", "emoji": {"name": "🎣"}}
SAID = {"type": "state", "me": person(1, "Me", "dnd", GAME, comment="hello", emoji={"name": "blob", "id": "77"}), "friends": [
    person(2, "Playing", "online", LAUNCHER, GAME, OWN), person(3, "Listening", "idle", MUSIC), person(4, "Streaming", "dnd", STREAM),
    person(5, "Busy", "dnd"), person(6, "Gone", "offline", GAME), person(7, "Real", "online", nick="💜Nick💜"), person(8, "🍕", "online", username="pizza")]}
other = person(2, "Playing")
MESSAGES = {"type": "messages", "me": "1", "read": {"90": "101"}, "messages": [
    {"id": "100", "channel": "90", "author": "2", "content": "hi <@7> <:blob:77>", "kind": 0, "when": "2026-12-27T10:00:00+00:00", "other": other},
    {"id": "102", "channel": "90", "author": "2", "content": "", "kind": 0, "attachments": ["image/png"], "when": "2026-12-27T10:01:00+00:00", "other": other},
    {"id": "103", "channel": "90", "author": "1", "content": "Subject: Game?\nTonight", "kind": 0, "when": "2026-12-27T10:02:00+00:00", "other": other},
    {"id": "104", "channel": "90", "author": "2", "content": "", "kind": 6, "when": "2026-12-27T10:03:00+00:00", "other": other}]}


async def main():
    with tempfile.TemporaryDirectory(prefix="xf-") as tmp:
        tmp = pathlib.Path(tmp)
        sock, started = tmp / "shell.sock", tmp / "started"
        env = {"PATH": os.environ["PATH"], "HOME": str(tmp), "PHOENIX_DISCORD_COMMAND": f"touch {started}"}
        helper = await asyncio.create_subprocess_exec(sys.executable, str(HERE / "discord-friends.py"), "--socket", str(sock), env=env,
                                                      stderr=open(tmp / "log", "w"))
        for _ in range(60):
            if sock.exists() and (tmp / "discord-app.sock").exists():
                break
            await asyncio.sleep(0.05)
        shell_in, shell = await asyncio.open_unix_connection(str(sock), limit=1 << 22)
        latest = {}

        async def follow():
            while line := await shell_in.readline():
                said = json.loads(line)
                latest[said["type"]] = said
        following = asyncio.create_task(follow())

        def ask(**c):
            shell.write(json.dumps(c).encode() + b"\n")

        try:
            await asyncio.sleep(0.4)
            check("signed out without the app", latest["friends"]["signed_in"], False)
            check("Discord is not started at login", started.exists(), False)

            app_in, app = await asyncio.open_unix_connection(str(tmp / "discord-app.sock"))
            for said in (SAID, MESSAGES):
                app.write(json.dumps(said).encode() + b"\n")
            check("the history is asked for", json.loads(await app_in.readline()), {"cmd": "history"})
            await asyncio.sleep(0.6)
            people = {f["id"]: f for f in latest["friends"]["friends"]}
            check("signed in", latest["friends"]["signed_in"], True)
            check("status", {f["name"]: (f["status"], f["activity"]) for f in people.values()}, {
                "Me": ("do_not_disturb", ""), "Playing": ("in_game", "Demon's Souls"), "Listening": ("not_available", ""),
                "Streaming": ("in_game", "WipEout"), "Busy": ("do_not_disturb", ""), "Gone": ("offline", ""),
                "Nick": ("online", ""), "pizza": ("online", "")})
            check("comments", (people["1"]["comment"], people["2"]["comment"]), (":blob: hello", ":fishing_pole_and_fish: gone fishing"))
            check("the game's own words", [people["2"][k] for k in ("activity_details", "activity_state", "activity_party")],
                  ["Boletarian Palace", "Soul level 40", "2 of 4"])
            check("music is on the profile only", (people["3"]["activity_details"], people["3"]["activity_state"]), ("A Song", "A Band"))
            check("last seen", {i: "last_seen" in people[i] for i in "1267"}, {"1": False, "2": True, "6": False, "7": True})
            box = {m["id"]: m for m in latest["messages"]["messages"]}
            check("messages", {i: (m["box"], m["subject"], m["body"], m["read"]) for i, m in box.items()}, {
                "100": ("received", "", "hi @Nick :blob:", True), "102": ("received", "", "(Photo)", False),
                "103": ("sent", "Game?", "Tonight", True)})

            before = time.time()
            gone = json.loads(json.dumps(SAID))
            gone["friends"][0]["status"] = "offline"
            await asyncio.sleep(1.1)
            app.write(json.dumps(gone).encode() + b"\n")
            await asyncio.sleep(0.5)
            seen = next(f for f in latest["friends"]["friends"] if f["id"] == "2")
            check("last seen is when they left", seen["status"] == "offline" and seen["last_seen"] >= time.strftime("%Y-%m-%dT%H:%M:%S", time.gmtime(before)), True)

            for wanted, c in [({"cmd": "status", "value": "idle"}, {"cmd": "set_status", "value": "idle"}),
                              ({"cmd": "status", "value": "invisible"}, {"cmd": "set_status", "value": "offline"}),
                              ({"cmd": "comment", "value": ""}, {"cmd": "set_comment", "value": ""}),
                              ({"cmd": "message", "to": "2", "body": "yo"}, {"cmd": "send_message", "to": "2", "body": "yo"}),
                              ({"cmd": "profile", "id": "2"}, {"cmd": "fetch_profile", "id": "2"}),
                              ({"cmd": "read", "channel": "90", "id": "102"}, {"cmd": "mark_read", "id": "102"})]:
                ask(**c)
                check(f"asked for {c['cmd']}", json.loads(await asyncio.wait_for(app_in.readline(), 3)), wanted)
            app.write(json.dumps({"type": "profile", "id": "2", "bio": "I fish", "accounts": []}).encode() + b"\n" + b"nonsense\n" + b'{"type":"state"}\n')
            await asyncio.sleep(0.5)
            check("about me", next(f for f in latest["friends"]["friends"] if f["id"] == "2").get("about_me"), "I fish")
            check("read here is read", next(m for m in latest["messages"]["messages"] if m["id"] == "102")["read"], True)

            app.close()
            await asyncio.sleep(0.5)
            check("signed out when the app goes", (latest["friends"]["signed_in"], latest["friends"]["friends"]), (False, []))
            check("still running", helper.returncode, None)
        finally:
            helper.terminate()
            await helper.wait()
            following.cancel()
            if failed:
                print((tmp / "log").read_text()[-1500:])
    sys.exit(1 if failed else 0)


asyncio.run(main())

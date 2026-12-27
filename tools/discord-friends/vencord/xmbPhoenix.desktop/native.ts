/*
 * XMB Phoenix, a PS3-style console shell for Linux
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

import { IpcMainInvokeEvent } from "electron";
import { createConnection, Socket } from "net";
import { join } from "path";

/* A line of JSON each way, to the friends helper on this computer. Never the network. */
const path = join(process.env.XDG_RUNTIME_DIR ?? "/tmp", "xmb-phoenix", "discord-app.sock");

let socket: Socket | undefined;
let connected = false;
let retry: ReturnType<typeof setTimeout> | undefined;
let asked: ((line: string | null) => void) | undefined;
let commands: string[] = [];

function command(line: string) {
    if (asked) {
        const answer = asked;
        asked = undefined;
        answer(line);
    } else {
        commands.push(line);
    }
}

function connect() {
    let rest = "";
    const s = socket = createConnection(path);
    s.setEncoding("utf8");
    s.on("connect", () => {
        connected = true;
        command('{"cmd":"hello"}');
    });
    s.on("data", data => {
        rest += data;
        const lines = rest.split("\n");
        rest = lines.pop()!;
        lines.filter(Boolean).forEach(command);
    });
    s.on("error", () => { });       // the helper is not running; "close" follows
    s.on("close", () => {
        if (socket !== s) return;
        connected = false;
        retry = setTimeout(connect, 5000);
    });
}

export function start(_: IpcMainInvokeEvent) {
    stop(_);
    connect();
}

export function stop(_: IpcMainInvokeEvent) {
    clearTimeout(retry);
    const s = socket;
    socket = undefined;
    connected = false;
    commands = [];
    asked?.(null);
    asked = undefined;
    s?.destroy();
}

export function send(_: IpcMainInvokeEvent, line: string) {
    if (connected) socket!.write(line + "\n");
    return connected;
}

/* The next thing the shell wants, whenever that is. */
export function next(_: IpcMainInvokeEvent): Promise<string | null> {
    asked?.(null);                  // somebody asked before a reload
    asked = undefined;
    const line = commands.shift();
    return line !== undefined ? Promise.resolve(line) : new Promise(resolve => { asked = resolve; });
}

/*
 * XMB Phoenix, a PS3-style console shell for Linux
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

import { getUserSettingLazy } from "@api/UserSettings";
import { fetchUserProfile, sendMessage } from "@utils/discord";
import { Logger } from "@utils/Logger";
import definePlugin, { PluginNative } from "@utils/types";
import { ChannelActionCreators, ChannelStore, ConnectedAccountsStore, FluxDispatcher, IconUtils, PresenceStore, ReadStateStore, RelationshipStore, RestAPI, SelfPresenceStore, UserStore } from "@webpack/common";

const Native = VencordNative.pluginHelpers.XMBPhoenix as PluginNative<typeof import("./native")>;
const logger = new Logger("XMBPhoenix");
const Status = getUserSettingLazy<string>("status", "status")!;
const CustomStatus = getUserSettingLazy<any>("status", "customStatus")!;

const DM = 1;
const CONVERSATIONS = 12, MESSAGES = 10;

let running = false;
let pending: ReturnType<typeof setTimeout> | undefined;
let last: Record<string, string> = {};
let asked = false;                      // the history, once
/* What was said lately, by conversation. */
const history = new Map<string, Map<string, any>>();

const person = (user: any) => ({
    id: user.id,
    username: user.username,
    name: user.globalName ?? user.username,
    avatar: user.avatar ?? "",
    avatar_url: IconUtils.getUserAvatarURL(user, false, 160)
});

const doing = (activities: any[]) => activities.map(a => ({
    type: a.type, name: a.name, details: a.details, state: a.state, emoji: a.emoji,
    party: a.party?.size, since: a.timestamps?.start
}));

function state() {
    const me = UserStore.getCurrentUser();
    if (!me) return null;
    const custom = CustomStatus.getSetting();
    return {
        type: "state",
        me: {
            ...person(me), status: Status.getSetting(), activities: doing(SelfPresenceStore.getActivities()).filter(a => a.type !== 4),
            comment: custom?.text ?? "",
            emoji: custom?.emojiName ? { name: custom.emojiName, id: custom.emojiId !== "0" ? custom.emojiId : undefined } : undefined
        },
        friends: RelationshipStore.getFriendIDs().map(id => {
            const user = UserStore.getUser(id);
            return user && { ...person(user), nick: RelationshipStore.getNickname(id), status: PresenceStore.getStatus(id), activities: doing(PresenceStore.getActivities(id)) };
        }).filter(Boolean)
    };
}

function messages() {
    const list: any[] = [];
    for (const [channel, said] of history) {
        const other = UserStore.getUser(ChannelStore.getChannel(channel)?.recipients?.[0]);
        if (!other) continue;
        for (const m of said.values()) {
            list.push({
                id: m.id, channel, author: m.author?.id, content: m.content, kind: m.type,
                attachments: (m.attachments ?? []).map((a: any) => a.content_type ?? ""),
                stickers: (m.sticker_items ?? []).map((s: any) => s.name),
                embeds: (m.embeds ?? []).length, when: m.timestamp, other: person(other)
            });
        }
    }
    const read = Object.fromEntries([...history.keys()].map(id => [id, ReadStateStore.ackMessageId(id)]));
    return { type: "messages", me: UserStore.getCurrentUser()?.id, read, messages: list };
}

/* Tells the shell, if there is anything it has not been told. */
async function tell() {
    pending = undefined;
    if (!running) return;
    for (const what of [state(), messages()]) {
        if (!what) continue;
        const line = JSON.stringify(what);
        if (last[what.type] !== line && await Native.send(line)) last[what.type] = line;
    }
}

function changed() {
    pending ??= setTimeout(() => tell().catch(e => logger.error(e)), 400);
}

function keep(channel: string, message: any) {
    if (!message?.id || ChannelStore.getChannel(channel)?.type !== DM) return;
    const said = history.get(channel) ?? new Map();
    history.set(channel, said);
    said.set(message.id, { ...said.get(message.id), ...message });
    while (said.size > MESSAGES * 2) said.delete([...said.keys()].sort((a, b) => a.length - b.length || (a < b ? -1 : 1))[0]);
    changed();
}

/* The latest conversations, read one after another, and only once somebody looks. */
async function read_history() {
    if (asked) return;
    asked = true;
    const channels = ChannelStore.getSortedPrivateChannels().filter(c => c.type === DM && c.lastMessageId).slice(0, CONVERSATIONS);
    for (const c of channels) {
        if (!running) return;
        try {
            const { body } = await RestAPI.get({ url: `/channels/${c.id}/messages`, query: { limit: MESSAGES } });
            body.forEach((m: any) => keep(c.id, m));
        } catch (e) {
            logger.warn("could not read a conversation", e);
        }
        await new Promise(r => setTimeout(r, 1000));
    }
}

const actions: Record<string, (c: any) => unknown> = {
    hello() { last = {}; changed(); },
    history: read_history,
    status: c => Status.updateSetting(c.value),
    comment: c => CustomStatus.updateSetting(c.value
        ? { text: c.value, expiresAtMs: "0", emojiId: "0", emojiName: "", createdAtMs: String(Date.now()) } as any
        : undefined as any),
    async message(c) {
        const channel = ChannelStore.getDMFromUserId(c.to) ?? await ChannelActionCreators.getOrEnsurePrivateChannel(c.to);
        await sendMessage(channel, { content: c.body });
    },
    read: c => FluxDispatcher.dispatch({ type: "BULK_ACK", context: "APP", channels: [{ channelId: c.channel, messageId: c.id, readStateType: 0 }] }),
    async profile(c) {
        const mine = c.id === UserStore.getCurrentUser()?.id;
        const p = await fetchUserProfile(c.id);
        const accounts: any[] = mine ? ConnectedAccountsStore.getAccounts() : p?.connectedAccounts ?? [];
        await Native.send(JSON.stringify({
            type: "profile", id: c.id, bio: p?.bio ?? "",
            accounts: accounts.map(a => ({ type: a.type, id: a.id, name: a.name }))
        }));
    }
};

async function listen() {
    while (running) {
        const line = await Native.next();
        if (line === null) return;
        try {
            const c = JSON.parse(line);
            await actions[c.cmd]?.(c);
        } catch (e) {
            logger.error("could not do what the shell asked", e);
        }
    }
}

export default definePlugin({
    name: "XMBPhoenix",
    description: "Shows your friends, their status and your messages in the XMB Phoenix shell on this computer.",
    authors: [{ name: "BeLikeBrett", id: 0n }],
    enabledByDefault: true,

    flux: {
        CONNECTION_OPEN: changed,
        MESSAGE_CREATE: (e: any) => { if (!e.optimistic) keep(e.channelId, e.message); },
        MESSAGE_UPDATE: (e: any) => { if (history.get(e.message?.channel_id)?.has(e.message.id)) keep(e.message.channel_id, e.message); },
        MESSAGE_DELETE: (e: any) => { if (history.get(e.channelId)?.delete(e.id)) changed(); },
        MESSAGE_ACK: changed,
        BULK_ACK: changed,
        USER_SETTINGS_PROTO_UPDATE: changed
    },

    async start() {
        running = true;
        last = {};
        for (const store of [PresenceStore, RelationshipStore, SelfPresenceStore]) store.addChangeListener(changed);
        await Native.start();
        void listen();
    },
    stop() {
        running = false;
        asked = false;
        history.clear();
        for (const store of [PresenceStore, RelationshipStore, SelfPresenceStore]) store.removeChangeListener(changed);
        void Native.stop();
    }
});

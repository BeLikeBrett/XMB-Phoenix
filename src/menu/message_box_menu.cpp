/* OpenXMB — the Message Box column
 *
 * Copyright (C) 2026 Brett
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

module;

#include <algorithm>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

module openxmb.app;

import spdlog;
import dreamrender;
import openxmb.config;
import openxmb.friends;
import openxmb.messages;
import :menu_base;
import :menu_utils;
import :message_box_menu;
import :message_overlay;
import :message_view;

namespace menu {

/*
 * The compose card asks for a keyboard rather than pushing one, because the
 * overlay stack belongs to the shell. This is that service: title the OSK the
 * way the caller wants it, start it on the field's current text, and hand back
 * what was accepted. Cancelling the keyboard runs nothing, so the field keeps
 * what it had.
 *
 * **Not TU-local.** The Friends column's triangle menu offers Create Message on
 * a Friend and must open the very same card with the very same keyboard and the
 * very same sender; two copies of that would be two places for "sending" to
 * drift. Declared in the partition header.
 */
app::message_view::edit_fn compose_editor(app::shell* shell) {
    return [shell](std::string title, std::string current,
        std::function<void(std::string)> done,
        std::function<void(const std::string&)> live,
        std::function<void()> cancelled)
    {
        /* Cancelling has to put back what `live` already wrote into the card, so
         * the original is captured for exactly that. Without this, ○ out of the
         * keyboard would keep the half-typed text — the cost of showing it live.
         *
         * Then `cancelled`, in that order: restore the text first, *then* tell
         * the card the edit is over, so the frame it comes back on already has
         * the right text in it. */
        std::string original = current;
        shell->emplace_overlay<app::osk_overlay>(std::move(title), std::move(current),
            [done](std::string v) { done(std::move(v)); },
            [live, original, cancelled]() {
                live(original);
                if(cancelled) { cancelled(); }
            },
            512, live);
    };
}

/*
 * Sending. The recipient arrives either as an id (a reply, where we already knew
 * who) or as a name the user typed into the To field, which has to be resolved
 * against the Friends list first — the console does the same and has a string
 * for the failure (`msg_error_no_onlineid_confirm_pls`).
 *
 * **This sends for real.** `messages::provider::send` puts a `send_message` line
 * on the sidecar's socket and the sidecar writes it to Discord, so pressing Send
 * is a DM to a real person. It originates in a button press exactly as
 * docs/FRIENDS.md §2.4-3 requires — nothing here acts on its own.
 */
app::message_view::send_fn compose_sender(app::shell* shell, std::string context) {
    return [shell, context = std::move(context)](const std::string& to_id,
        const std::string& to_name, const std::string& subject, const std::string& body)
    {
        const auto fail = [shell, &context](std::string why) {
            shell->emplace_overlay<app::message_overlay>(context,
                std::move(why), std::vector<std::string>{"OK"}, [](unsigned int){});
        };

        std::string id = to_id;
        if(id.empty()) {
            for(const auto& f : ::friends::current().list()) {
                if(f.display_name == to_name || f.id == to_name) {
                    id = f.id;
                    break;
                }
            }
        }
        if(id.empty()) {
            fail("The online ID you entered has not been registered.\n"
                 "Check that you are using the correct online ID.");
            return;
        }

        /*
         * The console carries a subject; Discord does not, so a non-empty one
         * rides as its own **first line**, `Subject: X`, with the message under
         * it (Brett, 2026-08-20):
         *
         *     Subject: dinner plans
         *     are we still on for 8?
         *
         * That is the shape the sidecar's `split_subject` reads back, so a
         * message sent from here and one arriving from here round-trip to the
         * same subject and body — and it is what the other person sees in a
         * plain Discord client, which is the whole point of putting the word in.
         * The older `subject - body` one-liner is still accepted on the way in;
         * only what we *write* changed.
         *
         * A subject with no body is a real message and sends on its own — the
         * PS3's own Message Box lists messages by subject, so a bare one is the
         * shortest thing you can say. It goes out as the single line, with no
         * trailing newline to leave an empty bubble behind it.
         */
        std::string text;
        if(subject.empty()) {
            text = body;
        } else if(body.empty()) {
            text = "Subject: " + subject;
        } else {
            text = "Subject: " + subject + "\n" + body;
        }
        if(::messages::current().send(id, text)) {
            return;
        }
        /* The provider refused — no sidecar, or a stub provider that cannot
         * send. Say so rather than letting a written message vanish silently. */
        fail("The message could not be sent.");
    };
}

message_box_menu::message_box_menu(std::string name, dreamrender::texture&& icon,
    app::shell* xmb, dreamrender::resource_loader& loader)
    : simple_menu(std::move(name), std::move(icon)), xmb(xmb), loader(loader)
{
    /* Loaded once for the whole Message Box and handed to every message view: the
     * Friends card beside the "Message" title, and the console's own dialog button
     * plate (base + lit) for the Reply button. A missing firmware tree just leaves
     * the relevant art null; the view falls back gracefully. */
    const auto load = [&](const char* rel) -> std::shared_ptr<dreamrender::texture> {
        auto path = config::CONFIG.asset_directory / rel;
        std::error_code ec;
        if(!std::filesystem::is_regular_file(path, ec) || ec) {
            return {};
        }
        auto tex = std::make_shared<dreamrender::texture>(
            loader.getDevice(), loader.getAllocator());
        loader.loadTexture(tex.get(), path);
        return tex;
    };
    title_icon   = load("icons/icon_category_friends.png");
    button       = load("icons/icon_button_dialog.png");
    button_focus = load("icons/icon_button_dialog_focus.png");
    rebuild();
}

/*
 * The correspondent's avatar for the message view. A DM's other party is one of
 * your Friends, so their picture is whatever the Friends provider serves for that
 * id; it is resolved the same way the Friends column resolves an avatar path and
 * loaded once, cached by resolved path so reopening messages does not reload it.
 */
std::shared_ptr<dreamrender::texture>
message_box_menu::avatar_for_correspondent(const std::string& id) {
    const auto& assets = config::CONFIG.asset_directory;

    /* Find this correspondent among the Friends and take their avatar handle. */
    std::string handle;
    for(const auto& f : ::friends::current().list()) {
        if(f.id == id) {
            handle = f.avatar;
            break;
        }
    }

    /* Resolve the handle to a file, falling back to the console's grey default —
     * the same rule the Friends column uses. */
    std::filesystem::path path;
    std::error_code ec;
    if(!handle.empty()) {
        std::filesystem::path p{handle};
        if(!p.is_absolute()) {
            p = assets / p;
        }
        if(std::filesystem::is_regular_file(p, ec) && !ec) {
            path = p;
        }
    }
    if(path.empty()) {
        auto fallback = assets / "icons/icon_friend_avatar.png";
        ec.clear();
        if(std::filesystem::is_regular_file(fallback, ec) && !ec) {
            path = fallback;
        }
    }
    if(path.empty()) {
        return {};   // no firmware tree; the view draws the name alone
    }

    const std::string key = path.string();
    if(auto it = avatar_cache.find(key); it != avatar_cache.end()) {
        return it->second;
    }
    auto tex = std::make_shared<dreamrender::texture>(loader.getDevice(), loader.getAllocator());
    loader.loadTexture(tex.get(), path);
    avatar_cache.emplace(key, tex);
    return tex;
}

void message_box_menu::tick() {
    if(::messages::current().revision() == revision) {
        return;
    }
    rebuild();
}

/*
 * One message's row. The name carries the correspondent and the preview; the
 * second line carries the coarse timestamp — the same two-line shape a Friend
 * row has, so the two columns read alike. An unread received message is marked
 * with a leading dot until the message view sprouts a proper unread badge.
 *
 * Activating it opens the body in a message overlay and marks it read. The
 * options button (△) is where Reply / Delete / Protect will hang; it answers
 * "unsupported" for now rather than pretending, which the shell turns into the
 * error rumble instead of a silent no-op.
 */
std::unique_ptr<menu_entry> message_box_menu::message_row(const ::messages::message_info& m) {
    std::string title = m.correspondent_name;
    /*
     * The row's second line is the **date it was sent** (Brett, 2026-08-16), an
     * absolute "M/D/YYYY h:mm AM". A subject rides in front of it only when the
     * message actually has one — DMs do not, unless the sender used the
     * `subject -` convention the sidecar parses, so this is usually just the date.
     */
    const std::string date = ::messages::date_caption(m);
    std::string subtitle = m.subject.empty()
        ? date
        : m.subject + "   " + date;

    const std::string id = m.id;
    ::messages::message_info snapshot = m;
    app::shell* shell = xmb;
    auto avatar = avatar_for_correspondent(m.correspondent_id);
    auto title_tex = title_icon;
    auto btn = button;
    auto btn_focus = button_focus;

    /* Every message wears the console's card indicator — a silver card with a
     * down-arrow — in the icon slot, the way the Received list shows one beside
     * each row. */
    return make_simple<action_menu_entry>(
        std::move(title),
        config::CONFIG.asset_directory / "icons/icon_message_read.png", loader,
        [shell, id, snapshot, avatar, title_tex, btn, btn_focus]() {
            ::messages::current().mark_read(id);
            /*
             * Reply is handed the correspondent, and opens the on-screen
             * keyboard addressed to them.
             *
             * The OSK's title is the person you are replying to, which is what
             * the console does — it titles the keyboard by its context rather
             * than calling it "Keyboard" (docs/PS3-XMB-REFERENCE.md §7.5c).
             *
             * **This sends.** `messages::provider::send` puts a `send_message`
             * line on the sidecar's socket and the sidecar writes it to
             * Discord, so accepting here is a real DM to a real person. That is
             * what Reply means, and it originates in a button press exactly as
             * docs/FRIENDS.md §2.4-3 requires — nothing here acts on its own.
             * An empty entry is treated as a change of mind and sends nothing.
             */
            shell->emplace_overlay<app::message_view>(snapshot, avatar, title_tex,
                btn, btn_focus,
                [shell, snapshot, avatar, title_tex, btn, btn_focus](const std::string& correspondent_id) {
                    /*
                     * Replying opens the **compose card**, pre-filled — not a
                     * bare keyboard. That is the console's `send_page`, and it
                     * is the same screen you were just reading, which is why
                     * `message_view` grew a mode instead of a sibling class.
                     *
                     * The subject carries the firmware's `msg_re_header` ("Re:")
                     * in front of the original, and only once: replying to a
                     * reply does not stack "Re: Re:".
                     */
                    std::string subject = snapshot.subject;
                    if(!subject.starts_with("Re:")) {
                        subject = subject.empty() ? std::string{"Re:"} : "Re: " + subject;
                    }
                    shell->emplace_overlay<app::message_view>(
                        app::message_view::compose_init{
                            correspondent_id, snapshot.correspondent_name,
                            std::move(subject), std::string{}},
                        avatar, title_tex, btn, btn_focus,
                        compose_editor(shell), compose_sender(shell, "Reply"));
                });
            return result::success;
        },
        std::function<result(action)>{},
        std::move(subtitle));
}

/*
 * A box (Received or Sent) as a submenu of its messages, newest first. Built
 * even when empty — the console's structure has both boxes whether or not there
 * is anything in them.
 */
std::unique_ptr<menu_entry> message_box_menu::box_menu(std::string name, ::messages::box which,
    const char* icon_rel)
{
    auto all = ::messages::current().list();
    std::erase_if(all, [which](const ::messages::message_info& m){ return m.which != which; });
    ::messages::sort_for_display(all);

    std::vector<std::unique_ptr<menu_entry>> rows;
    rows.reserve(all.size());
    for(const auto& m : all) {
        rows.push_back(message_row(m));
    }

    return make_simple<simple_menu>(std::move(name),
        config::CONFIG.asset_directory / icon_rel, loader, std::move(rows));
}

void message_box_menu::rebuild() {
    auto& provider = ::messages::current();
    revision = provider.revision();

    app::shell* shell = xmb;
    auto title_tex = title_icon;
    auto btn = button;
    auto btn_focus = button_focus;
    auto create = make_simple<action_menu_entry>(
        std::string{"Create Message"},
        config::CONFIG.asset_directory / "icons/icon_message_create.png", loader,
        [shell, title_tex, btn, btn_focus]() {
            /*
             * The console's `send_page`, empty: no recipient, no subject, no
             * body. It opens focused on To, and the To field takes an Online ID
             * from the keyboard (`msg_enter_online_id`) which the sender resolves
             * against the Friends list.
             *
             * There is no avatar to show yet — there is no recipient — so the
             * row draws the firmware's "Select recipients." until there is.
             */
            shell->emplace_overlay<app::message_view>(
                app::message_view::compose_init{},
                std::shared_ptr<dreamrender::texture>{}, title_tex, btn, btn_focus,
                compose_editor(shell), compose_sender(shell, "Create Message"));
            return result::success;
        });

    /* Order and icons from the console's own Message Box (a real capture, not the
     * text manual): Received, Sent, then Create Message — an inbox tray, an outbox
     * tray, and a card with a plus. */
    entries.clear();
    entries.push_back(box_menu("Received", ::messages::box::received, "icons/icon_message_received.png"));
    entries.push_back(box_menu("Sent", ::messages::box::sent, "icons/icon_message_sent.png"));
    entries.push_back(std::move(create));

    if(selected_submenu >= entries.size()) {
        selected_submenu = entries.empty() ? 0 : static_cast<unsigned int>(entries.size() - 1);
    }

    spdlog::debug("Message Box: rebuilt, signed {}", provider.signed_in() ? "in" : "out");
}

}

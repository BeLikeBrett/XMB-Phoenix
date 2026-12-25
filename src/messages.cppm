/* XMB Phoenix — the Message Box provider seam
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

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

export module phoenix.messages;

export namespace messages {

/*
 * Which box a message lives in. The console splits the Message Box into
 * **Received** and **Sent** (docs/FRIENDS.md §1.5a), and the split is part of the
 * console's shape rather than an implementation detail — so it is modelled here,
 * on the message, not left to the UI to infer.
 *
 * The Discord backend will have to *project* its conversation threads into these
 * two boxes by author (§1.5's "one genuine modelling mismatch"). That projection
 * is the provider's job; nothing above this seam ever sees a Discord thread, the
 * same way nothing sees a Discord Relationship in the Friends column.
 */
enum class box {
    received,
    sent,
};

/*
 * One message. "Message" is what the console calls it; the fields are the ones a
 * Message Box screen actually draws (§1.5), and nothing more — no Discord ids, no
 * thread pointers, no reactions.
 */
struct message_info {
    /* Stable across refreshes and unique within a provider. */
    std::string id;

    box which = box::received;

    /* The other party: the sender for a received message, the recipient for a
     * sent one. Both an id (stable, for actions like reply) and a display name
     * (already cleaned the way a Friend's Online ID is). */
    std::string correspondent_id;
    std::string correspondent_name;

    /* The first line, shown in the list. The console's list row is a one-liner;
     * the body opens on the message screen. Empty is allowed — a message can be
     * an attachment alone. */
    std::string subject;

    /* The full text, shown when the message is opened. */
    std::string body;

    /* When it was sent/received. */
    std::chrono::system_clock::time_point when{};

    /* Unread messages wear tex_Message_Unread; read ones tex_Message_Read
     * (§1.5). Only meaningful in the Received box — a Sent message is never
     * "unread" to you. */
    bool read = false;

    /* Protected messages survive a delete-all and cannot be deleted at all
     * (§1.5a). No Discord equivalent — XMB Phoenix-local state, like last-seen. */
    bool protected_ = false;

    /* Whether the message carries an attachment, for the paperclip
     * (tex_Message_Parts_Clip). The *kind* is not modelled yet — the console has
     * four (Photo, Voice, Gamedata, Clip) and nothing in scope produces them. */
    bool has_attachment = false;
};

/*
 * Everything the Message Box is allowed to know. The shell talks to this and
 * nothing else, so where messages come from — a stub, Discord DMs projected into
 * two boxes — can change without touching a line of UI code.
 */
class provider {
    public:
        virtual ~provider() = default;

        /* Signed out, the box is empty and neither send nor receive works
         * (§1.5a's retention table). Sign-in itself lives in the
         * PlayStation™Network column, same as the Friends column. */
        virtual bool signed_in() const = 0;

        /* Every message, both boxes, unsorted. The UI splits and sorts it. */
        virtual std::vector<message_info> list() const = 0;

        /* Bumped whenever anything above changes, so a screen can rebuild off a
         * revision counter rather than diff the whole box every frame. */
        virtual std::uint64_t revision() const = 0;

        /*
         * The actions the console offers, each originating in a button press on a
         * Message Box screen — never on the provider's own initiative. A provider
         * that cannot do one returns false.
         */
        virtual bool send(const std::string& to_id, const std::string& body) = 0;
        virtual bool mark_read(const std::string& id) = 0;
        virtual bool remove(const std::string& id) = 0;           // △ → Delete
        virtual bool set_protected(const std::string& id, bool on) = 0;
};

/*
 * A fixed cast of messages, no network and no account, so the Message Box's
 * screens — the box split, the read/unread state, the message view, the Protect
 * and Delete actions — can be built and proven before Discord is involved. It is
 * a test fixture, hence hardcoded, and it mutates in place so the actions do
 * something visible.
 */
class stub_provider : public provider {
    public:
        stub_provider();
        ~stub_provider() override = default;

        bool signed_in() const override { return signed_in_flag; }
        std::vector<message_info> list() const override;
        std::uint64_t revision() const override { return rev; }

        bool send(const std::string& to_id, const std::string& body) override;
        bool mark_read(const std::string& id) override;
        bool remove(const std::string& id) override;
        bool set_protected(const std::string& id, bool on) override;

        /* Straight through, for tests and the headless harness. */
        void set_signed_in(bool value);

    private:
        message_info* find(const std::string& id);

        bool signed_in_flag = true;   // the stub is "signed in" so the box is not empty
        std::uint64_t rev = 1;
        std::vector<message_info> cast;
};

/*
 * The Message Box the sidecar has, over the same Unix socket the Friends column
 * uses (docs/FRIENDS.md §2.3a). The sidecar projects Discord DMs into the
 * console's Received/Sent boxes before anything is sent, so — like the Friends
 * socket provider — this class never sees a Discord object, and would serve any
 * sidecar that speaks the protocol.
 *
 * It shares the friends sidecar's shape: a background thread owns the socket,
 * `list()`/`revision()` take a mutex and copy, and a dead or absent sidecar means
 * an empty, signed-out box rather than a stalled shell. The write actions become
 * a line on the socket; the sidecar decides what they mean, and every write to
 * Discord originates in one of them — a button press in the XMB (§2.4-3). The
 * read/protect actions the sidecar cannot honour yet return false.
 */
class socket_provider : public provider {
    public:
        explicit socket_provider(std::filesystem::path socket_path);
        ~socket_provider() override;

        socket_provider(const socket_provider&) = delete;
        socket_provider& operator=(const socket_provider&) = delete;

        bool signed_in() const override;
        std::vector<message_info> list() const override;
        std::uint64_t revision() const override;

        bool send(const std::string& to_id, const std::string& body) override;
        bool mark_read(const std::string& id) override;
        bool remove(const std::string& id) override;
        bool set_protected(const std::string& id, bool on) override;

    private:
        struct impl;
        std::unique_ptr<impl> self;
};

/* The provider the shell is using. Owns it; there is exactly one. */
provider& current();
void set_provider(std::unique_ptr<provider> p);

/*
 * The console's own ordering: newest first, within each box. Sorts in place.
 * Presentation, so it lives here rather than in any provider.
 */
void sort_for_display(std::vector<message_info>& list);

/*
 * "5 Minutes Ago" / "3 Hours Ago" / a date — the coarse timestamp a list row
 * shows. Kept to the same shape as the Friends column's Last-Sign-In ladder so
 * the two columns read alike.
 */
std::string when_caption(const message_info& m,
    std::chrono::system_clock::time_point now = std::chrono::system_clock::now());

/* The absolute date a message was sent, shown on each list row (by request,
 * 2026-08-16): "M/D/YYYY h:mm AM", in local time. Empty if the message has no
 * timestamp. */
std::string date_caption(const message_info& m);

}

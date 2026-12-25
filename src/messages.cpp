/* OpenXMB — the Message Box provider implementation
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
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <memory>
#include <string>
#include <vector>

module openxmb.messages;

import spdlog;

namespace messages {

using namespace std::chrono_literals;

namespace {

message_info make(std::string id, box which, std::string cid, std::string cname,
    std::string subject, std::string body,
    std::chrono::system_clock::duration ago,
    bool read = true, bool protectedFlag = false, bool attachment = false)
{
    message_info m;
    m.id = std::move(id);
    m.which = which;
    m.correspondent_id = std::move(cid);
    m.correspondent_name = std::move(cname);
    m.subject = std::move(subject);
    m.body = std::move(body);
    m.when = std::chrono::system_clock::now() - ago;
    m.read = read;
    m.protected_ = protectedFlag;
    m.has_attachment = attachment;
    return m;
}

}

/*
 * The fixture. It exercises every state a Message Box screen has to draw:
 *
 *  - both boxes (Received and Sent), so the split is visible;
 *  - read and unread received messages, so both state icons show;
 *  - a protected message, so the pin shows and Delete must refuse it;
 *  - a message with an attachment, for the paperclip;
 *  - a spread of ages, so the timestamp ladder is exercised;
 *  - one long body, so the message view has to wrap.
 *
 * Declared out of order so a correctly-sorted box cannot be the accident of the
 * fixture already being in sequence.
 */
stub_provider::stub_provider() {
    cast = {
        make("m03", box::received, "stub:02", "AcidBurn",
            "you around later?",
            "you around later? got a raid slot open if you want in — starts at 9",
            35min, /*read=*/false),
        make("m01", box::received, "stub:09", "PhantomDust",
            "gg earlier",
            "gg earlier, that last round was insane. rematch tomorrow?",
            3h, /*read=*/true),
        make("m05", box::received, "stub:05", "AlphaWolf",
            "check this out",
            "check this out — screenshot from last night",
            26h, /*read=*/false, /*protected=*/false, /*attachment=*/true),
        make("m02", box::received, "stub:07", "ZeroCooler",
            "address for the thing",
            "here's the address for the thing this weekend, don't lose it",
            5*24h, /*read=*/true, /*protected=*/true),
        make("m04", box::sent, "stub:02", "AcidBurn",
            "yeah I'm down",
            "yeah I'm down, ping me when you're on",
            30min),
        make("m06", box::sent, "stub:11", "Tsukiyo",
            "happy birthday!!",
            "happy birthday!! hope it's a good one",
            9*24h),
    };
}

std::vector<message_info> stub_provider::list() const {
    if(!signed_in_flag) {
        return {};
    }
    return cast;
}

message_info* stub_provider::find(const std::string& id) {
    auto it = std::ranges::find(cast, id, &message_info::id);
    return it == cast.end() ? nullptr : &*it;
}

void stub_provider::set_signed_in(bool value) {
    if(signed_in_flag == value) {
        return;
    }
    signed_in_flag = value;
    rev++;
    spdlog::info("Messages: stub provider is now signed {}", value ? "in" : "out");
}

bool stub_provider::send(const std::string& to_id, const std::string& body) {
    if(!signed_in_flag) {
        return false;
    }
    /*
     * The subject is the body's first line, minus the `Subject: ` the compose
     * card writes in front of it — the same split the sidecar does on the real
     * path (`split_subject`), so the stub's list row reads the way a live one
     * does rather than showing the marker word (Brett, 2026-08-20).
     */
    std::string subject = body.substr(0, body.find('\n'));
    std::string rest = body;
    if(subject.starts_with("Subject: ")) {
        subject = subject.substr(9);
        const auto nl = body.find('\n');
        rest = nl == std::string::npos ? std::string{} : body.substr(nl + 1);
    }
    message_info m = make("m" + std::to_string(cast.size() + 1), box::sent,
        to_id, to_id, std::move(subject), std::move(rest), 0s);
    cast.push_back(std::move(m));
    rev++;
    spdlog::info("Messages: sent to {} ({} chars)", to_id, body.size());
    return true;
}

bool stub_provider::mark_read(const std::string& id) {
    auto* m = find(id);
    if(m == nullptr || m->read) {
        return false;
    }
    m->read = true;
    rev++;
    return true;
}

bool stub_provider::remove(const std::string& id) {
    auto* m = find(id);
    if(m == nullptr) {
        return false;
    }
    if(m->protected_) {
        /* The guard is on delete, not just on eviction (§1.5a). */
        spdlog::info("Messages: refusing to delete protected message {}", id);
        return false;
    }
    std::erase_if(cast, [&](const message_info& x){ return x.id == id; });
    rev++;
    return true;
}

bool stub_provider::set_protected(const std::string& id, bool on) {
    auto* m = find(id);
    if(m == nullptr || m->protected_ == on) {
        return false;
    }
    m->protected_ = on;
    rev++;
    return true;
}

namespace {

std::unique_ptr<provider>& slot() {
    static std::unique_ptr<provider> instance = std::make_unique<stub_provider>();
    return instance;
}

}

provider& current() {
    return *slot();
}

void set_provider(std::unique_ptr<provider> p) {
    if(!p) {
        return;
    }
    slot() = std::move(p);
}

void sort_for_display(std::vector<message_info>& list) {
    /* Newest first. Stable so two messages sharing a timestamp keep provider
     * order rather than jittering. The box split is the UI's to make; this only
     * settles order within whatever the UI hands it. */
    std::ranges::stable_sort(list, [](const message_info& a, const message_info& b) {
        return a.when > b.when;
    });
}

std::string when_caption(const message_info& m,
    std::chrono::system_clock::time_point now)
{
    auto ago = now - m.when;
    if(ago < std::chrono::system_clock::duration::zero()) {
        ago = std::chrono::system_clock::duration::zero();
    }

    if(ago < 1min) {
        return "Just Now";
    }
    if(ago < 1h) {
        auto n = std::chrono::duration_cast<std::chrono::minutes>(ago).count();
        return std::to_string(n) + (n == 1 ? " Minute Ago" : " Minutes Ago");
    }
    if(ago < 24h) {
        auto n = std::chrono::duration_cast<std::chrono::hours>(ago).count();
        return std::to_string(n) + (n == 1 ? " Hour Ago" : " Hours Ago");
    }
    auto days = std::chrono::duration_cast<std::chrono::hours>(ago).count() / 24;
    if(days < 30) {
        return std::to_string(days) + (days == 1 ? " Day Ago" : " Days Ago");
    }
    auto months = days / 30;
    if(months < 24) {
        return std::to_string(months) + (months == 1 ? " Month Ago" : " Months Ago");
    }
    return "2 or More Years Ago";
}

std::string date_caption(const message_info& m) {
    if(m.when.time_since_epoch().count() == 0) {
        return {};
    }
    const std::time_t t = std::chrono::system_clock::to_time_t(m.when);
    std::tm tm{};
    ::localtime_r(&t, &tm);
    int hour12 = tm.tm_hour % 12;
    if(hour12 == 0) {
        hour12 = 12;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%d/%d/%d %d:%02d %s",
        tm.tm_mon + 1, tm.tm_mday, tm.tm_year + 1900,
        hour12, tm.tm_min, tm.tm_hour < 12 ? "AM" : "PM");
    return buf;
}

}

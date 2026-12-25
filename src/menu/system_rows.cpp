/* XMB Phoenix, a PS3-style console shell for Linux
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
#include <atomic>
#include <charconv>
#include <chrono>
#include <format>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

module phoenix.app;

import dreamrender;
import i18n;
import phoenix.config;
import phoenix.utils;
import phoenix.system;
import phoenix.connection_test;

import :system_rows;
import :choice_overlay;
import :list_page;
import :message_overlay;
import :osk_overlay;

namespace menu {
using namespace mfk::i18n::literals;

namespace {

sys::watched<sys::sound> sound{sys::read_sound};
sys::watched<sys::network> net{sys::read_network};
sys::watched<sys::clock> timekeeping{sys::read_clock};
sys::watched<sys::bluetooth> blue{[] { return sys::read_bluetooth(); }};

std::unique_ptr<menu_entry> row(dreamrender::resource_loader& loader, std::string name, std::string description,
    std::function<result()> press, std::function<std::string()> value = {})
{
    return make_simple<option_menu_entry>(std::move(name), config::CONFIG.asset_directory/"icons"/"icon_settings_generic.png",
        loader, std::move(press), std::move(value), std::move(description));
}

/* A page that says what is happening until `work`, on a thread of its own, is
 * done; then `then` gets the answer. Backing out drops the answer, not the work. */
template<typename T>
class waiting : public app::message_overlay {
    public:
        /* `progress` is asked now and then for what to say meanwhile. */
        waiting(std::string title, std::string message, std::function<T()> work, std::function<void(T)> then,
            std::function<std::string()> progress = {})
          : message_overlay(std::move(title), std::move(message)), then(std::move(then))
        {
            if(progress) {
                std::thread([state = state, progress = std::move(progress)] {
                    while(!state->done) {
                        auto now = progress();
                        {
                            const std::scoped_lock lock(state->mutex);
                            state->saying = std::move(now);
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(150));
                    }
                }).detach();
            }
            std::thread([state = state, work = std::move(work)] {
                T value = work();
                const std::scoped_lock lock(state->mutex);
                state->value = std::move(value);
                state->done = true;
            }).detach();
        }
        result tick(app::shell*) override {
            std::optional<T> value;
            {
                const std::scoped_lock lock(state->mutex);
                value.swap(state->value);
                if(!state->saying.empty()) {
                    message = state->saying;
                }
            }
            if(!value) {
                return result::success;
            }
            then(std::move(*value));
            return result::close;
        }
        result on_action(action a) override {
            return a == action::cancel ? message_overlay::on_action(a) : result::unsupported;
        }
    private:
        struct shared {
            std::mutex mutex;
            std::optional<T> value;
            std::string saying;
            std::atomic<bool> done{false};
        };
        std::shared_ptr<shared> state = std::make_shared<shared>();
        std::function<void(T)> then;
};

void say(app::shell* xmb, std::string title, std::string message) {
    xmb->emplace_overlay<app::message_overlay>(std::move(title), std::move(message), std::vector<std::string>{"OK"_()});
}

/* Does something and says what came of it: only a failure, unless there is
 * something worth saying about success. */
void perform(app::shell* xmb, const std::string& title, std::string doing, std::function<sys::outcome()> work,
    std::function<void()> after = {})
{
    xmb->emplace_overlay<waiting<sys::outcome>>(title, std::move(doing), std::move(work),
        [xmb, title, after = std::move(after)](sys::outcome o) {
            if(!o.message.empty()) {
                say(xmb, title, o.message);
            }
            if(o.ok && after) {
                after();
            }
        });
}

// ---- Sound

result pick_device(app::shell* xmb, bool output) {
    const auto now = sound.get();
    const auto& devices = output ? now.outputs : now.inputs;
    if(devices.empty()) {
        return result::unsupported | result::error_rumble;
    }
    std::vector<std::string> names;
    unsigned int current = 0;
    for(const auto& d : devices) {
        if(d.current) { current = static_cast<unsigned int>(names.size()); }
        names.push_back(d.name);
    }
    xmb->emplace_overlay<app::choice_overlay>(names, current, [devices, output](unsigned int i) {
        auto next = sound.get();
        for(auto& d : output ? next.outputs : next.inputs) { d.current = d.id == devices[i].id; }
        sound.set(next);
        std::thread([id = devices[i].id, output] { output ? sys::use_output(id) : sys::use_input(id); }).detach();
    });
    return result::success;
}
std::string device_name(bool output) {
    const auto now = sound.get();
    const auto& devices = output ? now.outputs : now.inputs;
    const auto it = std::ranges::find(devices, true, &sys::sound_device::current);
    return it != devices.end() ? it->name : now.available ? "None"_() : std::string{};
}

/* A table of things that come and go, looked up again and again while it is what
 * the buttons go to. What is known is there at once; the rest joins below it, so
 * nothing moves under the one being chosen. */
template<typename T>
class live_page : public app::list_page {
    public:
        struct found {
            std::vector<T> items;
            std::string problem;        // said instead of the heading
        };
        result tick(app::shell* xmb) override {
            std::optional<found> news;
            {
                const std::scoped_lock lock(state->mutex);
                news.swap(state->news);
            }
            if(news) {
                busy = false;
                looked++;
                merge(std::move(*news));
            }
            const auto now = std::chrono::steady_clock::now();
            if(!busy && xmb->on_top(this) && (looked < 2 || now - started > std::chrono::seconds(6))) {
                busy = true;
                started = now;
                std::thread([state = state, look = look, fresh = looked > 0] {
                    auto n = look(fresh);
                    const std::scoped_lock lock(state->mutex);
                    state->news = std::move(n);
                }).detach();
            }
            return result::success;
        }
    protected:
        live_page(std::string title, std::string T::*key, found (*look)(bool fresh)) : list_page(std::move(title)), key(key), look(look) {
            selectable = true;
            enter = "Enter"_();
            back = "Back"_();
        }
        virtual std::vector<std::string> cells(const T&) = 0;
        virtual void told(const found&) = 0;
        std::vector<T> items;
        std::vector<std::vector<std::string>> after;    // rows that are always there, below
        int looked = 0;
    private:
        void merge(found news) {
            const auto same = [this](const std::vector<T>& in, const T& t) { return std::ranges::find(in, t.*key, key); };
            const bool below = selected >= items.size();
            const auto chosen = below ? std::string{} : items[selected].*key;
            const auto offset = below ? selected - items.size() : 0;
            const bool first = items.empty();
            std::vector<T> next;
            for(const auto& old : items) {
                if(const auto it = same(news.items, old); it != news.items.end()) { next.push_back(*it); }
            }
            for(const auto& n : news.items) {
                if(same(next, n) == next.end()) { next.push_back(n); }
            }
            items = std::move(next);
            rows.clear();
            for(const auto& t : items) { rows.push_back(cells(t)); }
            for(const auto& r : after) { rows.push_back(r); }
            if(first) {
                selected = 0;
            } else if(below) {
                selected = static_cast<unsigned int>(items.size() + offset);
            } else if(const auto it = std::ranges::find(items, chosen, key); it != items.end()) {
                selected = static_cast<unsigned int>(it - items.begin());
            }
            told(news);
        }
        struct shared {
            std::mutex mutex;
            std::optional<found> news;
        };
        std::shared_ptr<shared> state = std::make_shared<shared>();
        std::string T::*key;
        found (*look)(bool);
        bool busy = false;
        std::chrono::steady_clock::time_point started;
};

// ---- The connection test

class test_page : public app::list_page {
    public:
        explicit test_page(app::shell* xmb) : list_page("Internet Connection Test"_()), xmb(xmb) {
            columns = {{0.300f}, {0.585f}};
            first_row = 0.3200f;
            back = "Back"_();
            start();
        }
        result tick(app::shell*) override {
            using sys::step;
            const auto r = test->now();
            const auto text = [](step s, std::string good, std::string bad) {
                return s == step::waiting ? std::string{} : s == step::running ? "Checking..."_() : s == step::succeeded ? std::move(good) : std::move(bad);
            };
            const auto speed = [&](step s, double mbps) {
                const auto now = mbps >= 100.0 ? std::format("{:.0f} Mbps", mbps) : mbps >= 1.0 ? std::format("{:.1f} Mbps", mbps)
                    : std::format("{:.0f} kbps", mbps*1000.0);
                return s == step::running && mbps > 0.0 ? now : text(s, now, "Failed"_());
            };
            rows = {
                {"Obtain IP Address"_(), text(r.address, "Succeeded"_(), "Failed"_())},
                {"Internet Connection"_(), text(r.internet, "Succeeded"_(), "Failed"_())},
                {"UPnP"_(), text(r.upnp, "Available"_(), "Not Available"_())},
                {"NAT Type"_(), text(r.nat, std::format("{} {}", "Type"_(), r.nat_type), "Failed"_())},
                {"Ping"_(), text(r.ping, std::format("{:.0f} ms", std::max(r.ping_ms, 1.0)), "Failed"_())},
                {"Connection Speed (Download)*"_(), speed(r.download, r.download_mbps)},
                {"Connection Speed (Upload)*"_(), speed(r.upload, r.upload_mbps)},
            };
            if(r.finished && !finished) {
                finished = true;
                enter = "Test Again"_();
                net.set(sys::network(net.get()));
            }
            const bool good = r.internet == step::succeeded;
            heading = !r.finished ? "Checking..."_() : r.portal ? "This network wants you to sign in first. Open the Internet Browser."_()
                : good ? "Connection test completed."_() : "An Internet connection could not be established."_();
            note = good ? "* Connection speed results are estimates and are provided as a reference only."_() : std::string{};
            return result::success;
        }
    protected:
        result picked(unsigned int) override {
            start();
            return result::success | result::ok_sound;
        }
    private:
        void start() {
            test = std::make_unique<sys::connection_test>();
            finished = false;
            enter.clear();
        }
        app::shell* xmb;
        std::unique_ptr<sys::connection_test> test;
        bool finished = false;
};

// ---- The settings of one connection

/* All of it on one page, where the console asks one question a screen. Manual
 * starts out with what automatic came up with. */
class settings_page : public app::list_page {
    public:
        using settings = sys::connection_settings;
        settings_page(app::shell* xmb, std::string name, settings now, std::string save, std::function<void(settings)> done)
          : list_page(std::move(name)), xmb(xmb), before(now), s(std::move(now)), save(std::move(save)), done(std::move(done))
        {
            columns = {{0.2700f}, {0.5400f}};
            heading = "Settings List"_();
            first_row = 0.3050f;
            pitch = 0.0440f;
            visible = 11;
            selectable = true;
            enter = "Enter"_();
            back = "Back"_();
            build();
        }
        result tick(app::shell*) override { return leave ? result::close : result::success; }
        result on_action(action a) override {
            if(a != action::cancel || s == before) {
                return list_page::on_action(a);
            }
            xmb->emplace_overlay<app::message_overlay>(title,
                "Do you want to cancel?\nThe settings you have made so far will not be saved if you cancel."_(),
                std::vector<std::string>{"Yes"_(), "No"_()}, [this](unsigned int i) { leave = i == 0; }, true, []{}, 1u);
            return result::success | result::ok_sound;
        }
    protected:
        result picked(unsigned int i) override {
            what[i]();
            return result::success | result::ok_sound;
        }
    private:
        void add(std::string name, std::string value, std::function<void()> press) {
            rows.push_back({std::move(name), std::move(value)});
            what.push_back(std::move(press));
        }
        void choose(std::vector<std::string> names, bool second, std::function<void(bool)> then) {
            xmb->emplace_overlay<app::choice_overlay>(names, second ? 1u : 0u, [this, then = std::move(then)](unsigned int i) {
                then(i == 1);
                build();
            });
        }
        /* An address: asked again, with what was typed, until it is one. */
        void type(const std::string& name, const std::string& now, std::string& to, bool (*good)(const std::string&), bool may_be_empty = false) {
            xmb->emplace_overlay<app::osk_overlay>(name, now, [this, name, &to, good, may_be_empty](const std::string& text) {
                if(good(text) || (may_be_empty && text.empty())) {
                    to = text;
                    build();
                    return;
                }
                xmb->emplace_overlay<app::message_overlay>(name, "The value you entered is not valid."_(), std::vector<std::string>{"OK"_()},
                    [this, name, text, &to, good, may_be_empty](unsigned int) { type(name, text, to, good, may_be_empty); });
            }, []{}, 15);
        }
        void address(std::string name, std::string& value, bool (*good)(const std::string&), bool may_be_empty = false) {
            add("   " + name, value.empty() ? "Not Set"_() : value, [this, name, &value, good, may_be_empty] { type(name, value, value, good, may_be_empty); });
        }
        void build() {
            rows.clear();
            what.clear();
            const auto automatic = [](bool manual) { return manual ? "Manual"_() : "Automatic"_(); };
            const std::vector<std::string> both{"Automatic"_(), "Manual"_()};
            add("IP Address Setting"_(), automatic(s.manual_address), [this, both] {
                choose(both, s.manual_address, [this](bool manual) {
                    s.manual_address = manual;
                    if(manual) {
                        const auto n = net.get();
                        if(s.address.empty()) { s.address = n.address; }
                        if(s.subnet.empty()) { s.subnet = n.subnet.empty() ? "255.255.255.0" : n.subnet; }
                        if(s.router.empty()) { s.router = n.router; }
                        // Without automatic addresses there is no automatic DNS either.
                        use_manual_dns();
                    }
                });
            });
            if(s.manual_address) {
                address("IP Address"_(), s.address, sys::is_address);
                address("Subnet Mask"_(), s.subnet, sys::is_subnet);
                address("Default Router"_(), s.router, sys::is_address);
            }
            add("DNS Setting"_(), automatic(s.manual_dns), [this, both] {
                if(s.manual_address) {
                    say(xmb, "DNS Setting"_(), "With a manual IP address, the DNS setting is manual too."_());
                    return;
                }
                choose(both, s.manual_dns, [this](bool manual) {
                    if(manual) { use_manual_dns(); } else { s.manual_dns = false; }
                });
            });
            if(s.manual_dns) {
                address("Primary DNS"_(), s.dns, sys::is_address);
                address("Secondary DNS"_(), s.second_dns, sys::is_address, true);
            }
            add("MTU"_(), s.mtu == 0 ? "Automatic"_() : std::to_string(s.mtu), [this, both] {
                xmb->emplace_overlay<app::choice_overlay>(both, s.mtu == 0 ? 0u : 1u, [this](unsigned int i) {
                    if(i == 0) {
                        s.mtu = 0;
                        build();
                        return;
                    }
                    xmb->emplace_overlay<app::osk_overlay>("MTU"_(), std::to_string(s.mtu == 0 ? 1500 : s.mtu), [this](const std::string& text) {
                        int value = 0;
                        std::from_chars(text.data(), text.data() + text.size(), value);
                        if(value < 576 || value > 9000) {
                            say(xmb, "MTU"_(), "The value you entered is not valid."_());
                            return;
                        }
                        s.mtu = value;
                        build();
                    }, []{}, 4);
                });
            });
            add("Connect Automatically"_(), s.connect_by_itself ? "On"_() : "Off"_(), [this] {
                choose({"Off"_(), "On"_()}, s.connect_by_itself, [this](bool on) { s.connect_by_itself = on; });
            });
            add(save, {}, [this] {
                const bool complete = (!s.manual_address || (sys::is_address(s.address) && sys::is_subnet(s.subnet) && sys::is_address(s.router)))
                    && (!s.manual_dns || sys::is_address(s.dns));
                if(!complete) {
                    say(xmb, title, "An address has not been set."_());
                    return;
                }
                leave = true;
                done(s);
            });
        }
        void use_manual_dns() {
            s.manual_dns = true;
            const auto n = net.get();
            if(s.dns.empty()) {
                s.dns = n.dns;
                s.second_dns = n.second_dns;
            }
        }
        app::shell* xmb;
        settings before, s;
        std::string save;
        std::function<void(settings)> done;
        std::vector<std::function<void()>> what;    // of each row
        bool leave = false;
};

void edit(app::shell* xmb, const std::string& name, const std::string& profile) {
    xmb->emplace_overlay<waiting<sys::connection_settings>>(name, "Please wait..."_(), [profile] { return sys::read_settings(profile); },
        [xmb, name, profile](const sys::connection_settings& now) {
            xmb->emplace_overlay<settings_page>(xmb, name, now, "Save"_(), [xmb, name, profile](const sys::connection_settings& s) {
                xmb->emplace_overlay<waiting<sys::outcome>>(name, "Saving. Please wait..."_(),
                    [profile, s] { return sys::save_settings(profile, s, sys::read_network().profile == profile); },
                    [xmb, name](const sys::outcome& o) {
                        xmb->emplace_overlay<app::message_overlay>(name, o.message, std::vector<std::string>{"Test Connection"_(), "OK"_()},
                            [xmb](unsigned int i) {
                                if(i == 0) { xmb->emplace_overlay<test_page>(xmb); }
                            }, true, []{}, 1u);
                    });
            });
        });
}

// ---- Settings and Connection Status List

class status_page : public app::list_page {
    public:
        explicit status_page(app::shell* xmb) : list_page("Settings and Connection Status List"_()), xmb(xmb) {
            columns = {{0.300f}, {0.560f}};
            first_row = 0.2500f;
            visible = 12;
            back = "Back"_();
        }
        result tick(app::shell*) override {
            const auto n = net.get();
            enter = n.connected && !n.profile.empty() ? "Edit"_() : std::string{};
            const auto add = [this](std::string name, const std::string& value) {
                if(!value.empty()) { rows.push_back({std::move(name), value}); }
            };
            rows.clear();
            add("Connection Method"_(), !n.connected ? "Not Connected"_() : n.wireless ? "Wireless"_() : "Wired Connection"_());
            if(n.connected) {
                if(n.wireless) {
                    add("SSID"_(), n.name);
                    add("Security"_(), n.security.empty() ? "None"_() : n.security);
                    add("Signal Strength"_(), n.signal < 0 ? std::string{} : std::format("{}%", n.signal));
                }
                add("Link Speed"_(), n.speed);
                add("IP Address"_(), n.address);
                add("Subnet Mask"_(), n.subnet);
                add("Default Router"_(), n.router);
                add("Primary DNS"_(), n.dns);
                add("Secondary DNS"_(), n.second_dns);
            }
            add("MAC Address"_(), n.mac);
            return result::success;
        }
    protected:
        result picked(unsigned int) override {
            edit(xmb, net.get().name, net.get().profile);
            return result::success | result::ok_sound;
        }
    private:
        app::shell* xmb;
};

// ---- Wi-Fi

using manual = std::optional<sys::connection_settings>;
void join(app::shell* xmb, const sys::wifi_network& w, const std::string& password, const manual& settings);

void ask_key(app::shell* xmb, const sys::wifi_network& w, const manual& settings, const std::string& typed = {}) {
    if(!w.secured) {
        join(xmb, w, {}, settings);
        return;
    }
    xmb->emplace_overlay<app::osk_overlay>("WPA Key"_(), typed, [xmb, w, settings](const std::string& password) {
        if(!password.empty()) { join(xmb, w, password, settings); }
    }, []{}, 63)->hide_text();
}

void join(app::shell* xmb, const sys::wifi_network& w, const std::string& password, const manual& settings) {
    xmb->emplace_overlay<waiting<sys::outcome>>(w.ssid, "Connecting to the access point..."_(),
        [w, password, settings] { return sys::join_wifi(w, password, settings); }, [xmb, w, password, settings](const sys::outcome& o) {
            if(o.ok) {
                xmb->emplace_overlay<app::message_overlay>(w.ssid, "Connected."_(), std::vector<std::string>{"Test Connection"_(), "OK"_()},
                    [xmb](unsigned int i) {
                        if(i == 0) { xmb->emplace_overlay<test_page>(xmb); }
                    });
            } else if(!w.secured || password.empty()) {
                say(xmb, w.ssid, o.message);
            } else {
                // Back to the keyboard with what was typed still there
                xmb->emplace_overlay<app::message_overlay>(w.ssid, o.message, std::vector<std::string>{"Try Again"_(), "Cancel"_()},
                    [xmb, w, password, settings](unsigned int i) {
                        if(i == 0) { ask_key(xmb, w, settings, password); }
                    });
            }
        }, [] {
            switch(sys::join_progress()) {
                case sys::joining::key: return "Exchanging key information..."_();
                case sys::joining::address: return "Obtaining IP address..."_();
                default: return "Connecting to the access point..."_();
            }
        });
}

void chosen(app::shell* xmb, const sys::wifi_network& w) {
    if(!w.saved) {
        if(w.enterprise()) {
            say(xmb, w.ssid, "This network also wants a user name, which cannot be entered here yet."_());
            return;
        }
        xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{"Connect"_(), "Manual Settings"_()}, 0u, [xmb, w](unsigned int i) {
            if(i == 0) {
                ask_key(xmb, w, std::nullopt);
                return;
            }
            xmb->emplace_overlay<settings_page>(xmb, w.ssid, sys::connection_settings{}, "Connect"_(),
                [xmb, w](const sys::connection_settings& s) { ask_key(xmb, w, s); });
        });
        return;
    }
    const std::vector<std::string> can{w.connected ? "Test Connection"_() : "Connect"_(), "Edit Settings"_(), "Forget This Network"_()};
    xmb->emplace_overlay<app::choice_overlay>(can, 0u, [xmb, w](unsigned int i) {
        if(i == 0 && w.connected) {
            xmb->emplace_overlay<test_page>(xmb);
        } else if(i == 0) {
            join(xmb, w, {}, std::nullopt);
        } else if(i == 1) {
            edit(xmb, w.ssid, w.profile);
        } else {
            xmb->emplace_overlay<app::message_overlay>(w.ssid, "The key of this network will be forgotten.\nAre you sure you want to continue?"_(),
                std::vector<std::string>{"Yes"_(), "No"_()}, [xmb, w](unsigned int answer) {
                    if(answer == 0) {
                        perform(xmb, w.ssid, "Please wait..."_(), [w] { return sys::forget_wifi(w); });
                    }
                }, true, []{}, 1u);
        }
    });
}

class wifi_page : public live_page<sys::wifi_network> {
    public:
        explicit wifi_page(app::shell* xmb) : live_page("Internet Connection Settings"_(), &sys::wifi_network::ssid,
            [](bool fresh) { return found{sys::scan_wifi(fresh), {}}; }), xmb(xmb)
        {
            columns = {{0.2300f, "SSID"_()}, {0.5000f, "Security"_()}, {0.6500f, "Signal Strength"_()}, {0.7900f}};
            heading = "Scanning..."_();
            after = {{"Enter Manually"_()}};
            rows = after;
        }
    protected:
        std::vector<std::string> cells(const sys::wifi_network& w) override {
            return {w.ssid, w.security.empty() ? "None"_() : w.security, std::format("{}%", w.signal),
                w.connected ? "Connected"_() : w.saved ? "Saved"_() : std::string{}};
        }
        void told(const found&) override {
            heading = !items.empty() ? "Select the access point to be used."_() : looked < 2 ? "Scanning..."_() : "The access point was not detected."_();
        }
        result picked(unsigned int i) override {
            if(i < items.size()) {
                chosen(xmb, items[i]);
                return result::success | result::ok_sound;
            }
            xmb->emplace_overlay<app::osk_overlay>("SSID"_(), std::string{}, [xmb = xmb](const std::string& ssid) {
                if(ssid.empty()) { return; }
                const auto by_hand = [ssid](bool secured) {
                    return sys::wifi_network{.ssid = ssid, .secured = secured, .hidden = true};
                };
                xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{"None"_(), "WPA-PSK / WPA2-PSK"_()}, 1u,
                    [xmb, by_hand](unsigned int s) { chosen(xmb, by_hand(s == 1)); });
            }, []{}, 32);
            return result::success | result::ok_sound;
        }
    private:
        app::shell* xmb;
};

// ---- Bluetooth

class bluetooth_page : public live_page<sys::bluetooth_device> {
    public:
        explicit bluetooth_page(app::shell* xmb) : live_page("Manage Bluetooth Devices"_(), &sys::bluetooth_device::address,
            [](bool fresh) {
                auto b = sys::read_bluetooth(fresh);
                blue.set(b);
                return found{std::move(b.devices), b.available ? std::string{} : "No Bluetooth adapter was found."_()};
            }), xmb(xmb)
        {
            columns = {{0.2300f, "Device Name"_()}, {0.5600f, "Status"_()}, {0.7200f, "Battery"_()}};
            heading = "Scanning..."_();
        }
    protected:
        std::vector<std::string> cells(const sys::bluetooth_device& d) override {
            return {d.name, d.connected ? "Connected"_() : d.paired ? "Registered"_() : "New"_(),
                d.battery >= 0 ? std::format("{}%", d.battery) : std::string{}};
        }
        void told(const found& f) override {
            heading = f.problem.empty() ? "To register a device, set it to pairing mode."_() : f.problem;
            note = f.problem.empty() ? std::string{} : "If this system has one, the program bluetoothctl may be missing."_();
        }
        result picked(unsigned int i) override {
            const auto d = items[i];
            std::vector<std::string> can{d.connected ? "Disconnect"_() : d.paired ? "Connect"_() : "Register"_()};
            if(d.paired) { can.push_back("Delete"_()); }
            xmb->emplace_overlay<app::choice_overlay>(can, 0u, [xmb = xmb, d](unsigned int what) {
                perform(xmb, d.name, what == 0 && !d.connected ? "Connecting. Please wait..."_() : "Please wait..."_(), [d, what] {
                    return what == 1 ? sys::remove_bluetooth(d.address)
                        : d.connected ? sys::disconnect_bluetooth(d.address) : sys::connect_bluetooth(d);
                });
            });
            return result::success | result::ok_sound;
        }
    private:
        app::shell* xmb;
};

// ---- Clock

std::string readable(std::string zone) {
    std::ranges::replace(zone, '_', ' ');
    return zone;
}

void pick_zone(app::shell* xmb, const std::vector<std::string>& all) {
    // Europe/Amsterdam: the part of the world first, then the city.
    const std::string now = timekeeping.get().zone;
    std::vector<std::string> regions;
    unsigned int at = 0;
    for(const auto& zone : all) {
        const auto region = zone.substr(0, zone.find('/'));
        if(region == zone && zone != "UTC") {
            continue;               // CET, Cuba and other leftovers
        }
        if(!std::ranges::contains(regions, region)) {
            if(now.starts_with(region + "/")) { at = static_cast<unsigned int>(regions.size()); }
            regions.push_back(region);
        }
    }
    if(regions.empty()) {
        say(xmb, "Time Zone"_(), "The list of time zones is not available."_());
        return;
    }
    const auto use = [xmb](const std::string& zone) {
        perform(xmb, "Time Zone"_(), "Please wait..."_(), [zone] { return sys::set_time_zone(zone); }, [zone] {
            auto c = timekeeping.get();
            c.zone = zone;
            timekeeping.set(c);
        });
    };
    xmb->emplace_overlay<app::choice_overlay>(regions, at, [xmb, all, regions, now, use](unsigned int i) {
        const std::string prefix = regions[i] + "/";
        std::vector<std::string> zones, names;
        unsigned int at = 0;
        for(const auto& zone : all) {
            if(zone.starts_with(prefix)) {
                if(zone == now) { at = static_cast<unsigned int>(zones.size()); }
                zones.push_back(zone);
                names.push_back(readable(zone.substr(prefix.size())));
            }
        }
        if(zones.empty()) {
            use(regions[i]);        // UTC has no cities
            return;
        }
        xmb->emplace_overlay<app::choice_overlay>(names, at, [zones, use](unsigned int j) { use(zones[j]); });
    });
}

}

void add_sound_rows(rows& to, dreamrender::resource_loader& loader, app::shell* xmb) {
    to.push_back(row(loader, "Audio Output Device"_(), "Sets where sound is played."_(),
        [xmb] { return pick_device(xmb, true); }, [] { return device_name(true); }));
    to.push_back(row(loader, "Volume"_(), "Sets the volume of the output device."_(), [xmb] {
        const auto now = sound.get();
        if(!now.available) {
            return result::unsupported | result::error_rumble;
        }
        std::vector<std::string> steps;
        for(int v = 0; v <= 100; v += 5) { steps.push_back(v == 0 ? "Off"_() : std::format("{}%", v)); }
        const int current = now.muted ? 0 : std::clamp((now.volume + 2)/5, 0, 20);
        xmb->emplace_overlay<app::choice_overlay>(steps, static_cast<unsigned int>(current), [](unsigned int i) {
            auto next = sound.get();
            next.volume = static_cast<int>(i)*5;
            next.muted = i == 0;
            sound.set(next);
            std::thread([v = next.volume] { sys::set_volume(v); }).detach();
        });
        return result::success;
    }, [] {
        const auto now = sound.get();
        return !now.available ? std::string{} : now.muted ? "Off"_() : std::format("{}%", now.volume);
    }));
    to.push_back(row(loader, "Audio Input Device"_(), "Sets the microphone."_(),
        [xmb] { return pick_device(xmb, false); }, [] { return device_name(false); }));
}

std::unique_ptr<menu_entry> network_settings(dreamrender::resource_loader& loader, app::shell* xmb) {
    const auto needs_manager = [xmb] {
        say(xmb, "Network Settings"_(), "These settings need NetworkManager, which is not running."_());
        return result::success;
    };
    rows to;
    to.push_back(row(loader, "Settings and Connection Status List"_(), "Displays current network settings and the Internet connection status."_(), [xmb, needs_manager] {
        if(!net.get().available) {
            return needs_manager();
        }
        xmb->emplace_overlay<status_page>(xmb);
        return result::success;
    }, [] {
        const auto now = net.get();
        return !now.available ? std::string{} : !now.connected ? "Not Connected"_() : now.wireless ? "Wireless"_() : "Wired"_();
    }));
    to.push_back(row(loader, "Wi-Fi"_(), "Turns the wireless network on or off."_(), [xmb, needs_manager] {
        const auto now = net.get();
        if(!now.available) {
            return needs_manager();
        }
        if(!now.has_wifi) {
            say(xmb, "Wi-Fi"_(), "This system has no Wi-Fi."_());
            return result::success;
        }
        xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{"Off"_(), "On"_()}, now.wifi_on ? 1u : 0u, [xmb](unsigned int i) {
            const bool on = i == 1;
            perform(xmb, "Wi-Fi"_(), "Please wait..."_(), [on] { return sys::set_wifi(on); }, [on] {
                auto n = net.get();
                n.wifi_on = on;
                net.set(n);
            });
        });
        return result::success;
    }, [] {
        const auto now = net.get();
        return !now.available || !now.has_wifi ? std::string{} : now.wifi_on ? "On"_() : "Off"_();
    }));
    to.push_back(row(loader, "Internet Connection Settings"_(), "Connects to a wireless network, or forgets one."_(), [xmb, needs_manager] {
        const auto now = net.get();
        if(!now.available) {
            return needs_manager();
        }
        if(!now.has_wifi || !now.wifi_on) {
            say(xmb, "Internet Connection Settings"_(), now.has_wifi ? "Wi-Fi is off."_() : "This system has no Wi-Fi."_());
            return result::success;
        }
        xmb->emplace_overlay<wifi_page>(xmb);
        return result::success;
    }, [] {
        const auto now = net.get();
        return now.connected && now.wireless ? now.name : std::string{};
    }));
    to.push_back(row(loader, "Internet Connection Test"_(), "Tests the Internet connection and measures its speed."_(), [xmb] {
        xmb->emplace_overlay<test_page>(xmb);
        return result::success;
    }));
    return make_simple<simple_menu>("Network Settings"_(), config::CONFIG.asset_directory/"icons/icon_settings_network.png",
        loader, std::move(to));
}

std::unique_ptr<menu_entry> bluetooth_row(dreamrender::resource_loader& loader, app::shell* xmb) {
    return row(loader, "Manage Bluetooth Devices"_(), "Registers, connects and deletes controllers, headsets and other devices."_(), [xmb] {
        xmb->emplace_overlay<bluetooth_page>(xmb);
        return result::success;
    }, [] {
        const auto now = blue.get();
        const auto n = std::ranges::count(now.devices, true, &sys::bluetooth_device::connected);
        return n == 0 ? std::string{} : std::format("{}", n);
    });
}

void add_clock_rows(rows& to, dreamrender::resource_loader& loader, app::shell* xmb) {
    to.push_back(row(loader, "Time Zone"_(), "Sets the time zone."_(), [xmb] {
        xmb->emplace_overlay<waiting<std::vector<std::string>>>("Time Zone"_(), "Please wait..."_(), sys::time_zones,
            [xmb](const std::vector<std::string>& all) { pick_zone(xmb, all); });
        return result::success;
    }, [] {
        const auto zone = timekeeping.get().zone;
        return readable(zone.substr(zone.rfind('/') + 1));
    }));
    to.push_back(row(loader, "Set Automatically"_(), "Sets the clock from the Internet."_(), [xmb] {
        const auto now = timekeeping.get();
        if(!now.available) {
            return result::unsupported | result::error_rumble;
        }
        xmb->emplace_overlay<app::choice_overlay>(std::vector<std::string>{"Off"_(), "On"_()}, now.automatic ? 1u : 0u, [xmb](unsigned int i) {
            const bool on = i == 1;
            perform(xmb, "Set Automatically"_(), "Please wait..."_(), [on] { return sys::set_automatic_time(on); }, [on] {
                auto c = timekeeping.get();
                c.automatic = on;
                timekeeping.set(c);
            });
        });
        return result::success;
    }, [] {
        const auto now = timekeeping.get();
        return !now.available ? std::string{} : now.automatic ? "On"_() : "Off"_();
    }));
    /* The console has these two; every choice is shown as it would look right now. */
    const auto part = [](bool time) {
        const auto& format = config::CONFIG.dateTimeFormat;
        const auto at = std::min(format.find("%I"), format.find("%H"));
        if(at == std::string::npos) {
            return time ? std::string("%H:%M") : format;
        }
        return time ? format.substr(at) : format.substr(0, at == 0 ? 0 : at - 1);
    };
    const auto pick = [xmb, part](bool time, const std::vector<std::string>& formats) {
        std::vector<std::string> names;
        for(const auto& f : formats) { names.push_back(f.empty() ? "Do Not Display"_() : utils::clock_text(f)); }
        const auto now = std::ranges::find(formats, part(time));
        const auto at = now == formats.end() ? 0u : static_cast<unsigned int>(now - formats.begin());
        xmb->emplace_overlay<app::choice_overlay>(names, at, [time, part, formats](unsigned int i) {
            const auto date = time ? part(false) : formats[i];
            config::CONFIG.setDateTimeFormat(date + (date.empty() ? "" : " ") + (time ? formats[i] : part(true)));
            config::CONFIG.save_config();
        });
        return result::success;
    };
    to.push_back(row(loader, "Date Format"_(), "Sets how the date is displayed."_(), [pick] {
        return pick(false, {"%m/%d/%Y", "%d/%m/%Y", "%Y/%m/%d", "%m/%d", "%d/%m", "%a %d %b", ""});
    }, [part] {
        const auto date = part(false);
        return date.empty() ? "Do Not Display"_() : utils::clock_text(date);
    }));
    to.push_back(row(loader, "Time Format"_(), "Sets the 12-hour or the 24-hour clock."_(),
        [pick] { return pick(true, {"%I:%M %p", "%H:%M"}); }, [part] { return utils::clock_text(part(true)); }));
}

}

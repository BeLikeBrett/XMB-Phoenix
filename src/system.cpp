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
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include <format>
#include <tuple>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fcntl.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <nlohmann/json.hpp>

module phoenix.system;

import spdlog;



namespace sys {

namespace {

std::string trimmed(std::string_view s) {
    const auto from = s.find_first_not_of(" \t\r\n");
    if(from == std::string_view::npos) {
        return {};
    }
    return std::string(s.substr(from, s.find_last_not_of(" \t\r\n") - from + 1));
}

std::vector<std::string> lines(std::string_view text) {
    std::vector<std::string> out;
    while(!text.empty()) {
        const auto end = text.find('\n');
        if(const auto line = text.substr(0, end); !line.empty()) {
            out.emplace_back(line);
        }
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    }
    return out;
}

/* nmcli -t: fields split by colons, with \: and \\ inside them. */
std::vector<std::string> fields(std::string_view line) {
    std::vector<std::string> out(1);
    for(std::size_t i = 0; i < line.size(); ++i) {
        if(line[i] == '\\' && i + 1 < line.size()) {
            out.back() += line[++i];
        } else if(line[i] == ':') {
            out.emplace_back();
        } else {
            out.back() += line[i];
        }
    }
    return out;
}

/* One property a line, as "device show" and "connection show" print them. Those are
 * not escaped: all that follows the first colon is the value. */
std::pair<std::string, std::string> property(std::string_view line) {
    const auto colon = line.find(':');
    return {std::string(line.substr(0, colon)), colon == std::string_view::npos ? std::string{} : std::string(line.substr(colon + 1))};
}

int number(std::string_view s) {
    int value = 0;
    std::from_chars(s.data(), s.data() + s.size(), value);
    return value;
}

/* The tool's own words, without its "Error:" in front. */
outcome answer(const output& o, std::string good) {
    if(o.ok()) {
        return {true, std::move(good)};
    }
    auto why = lines(o.err.empty() ? o.out : o.err);
    std::string message = why.empty() ? "It did not work." : trimmed(why.back());
    if(message.starts_with("Error: ")) {
        message.erase(0, 7);
    }
    spdlog::warn("System setting: {}", message);
    return {false, std::move(message)};
}

}

output run(const std::vector<std::string>& command, std::string_view input, std::chrono::seconds patience) {
    output result;
    std::array<int, 2> in{}, out{}, err{};
    if(pipe2(in.data(), O_CLOEXEC) != 0) {
        return result;
    }
    if(pipe2(out.data(), O_CLOEXEC) != 0) {
        close(in[0]); close(in[1]);
        return result;
    }
    if(pipe2(err.data(), O_CLOEXEC) != 0) {
        close(in[0]); close(in[1]); close(out[0]); close(out[1]);
        return result;
    }

    std::vector<char*> argv;
    for(const auto& word : command) {
        argv.push_back(const_cast<char*>(word.c_str()));
    }
    argv.push_back(nullptr);
    // Their English, whatever the shell's language: it is read by us.
    std::vector<char*> env;
    std::string language = "LC_ALL=C.UTF-8";
    for(char** e = environ; *e != nullptr; ++e) {
        if(!std::string_view(*e).starts_with("LC_ALL=")) {
            env.push_back(*e);
        }
    }
    env.push_back(language.data());
    env.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, in[0], 0);
    posix_spawn_file_actions_adddup2(&actions, out[1], 1);
    posix_spawn_file_actions_adddup2(&actions, err[1], 2);
    pid_t pid = 0;
    const int failed = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), env.data());
    posix_spawn_file_actions_destroy(&actions);
    close(in[0]); close(out[1]); close(err[1]);
    if(failed != 0) {
        close(in[1]); close(out[0]); close(err[0]);
        result.code = 127;
        result.err = command.front() + " is not installed.";
        return result;
    }

    if(!input.empty()) {
        // Short enough for the pipe, so this cannot block. A program that left
        // early must not take the shell with it.
        sigset_t broken, before;
        sigemptyset(&broken);
        sigaddset(&broken, SIGPIPE);
        pthread_sigmask(SIG_BLOCK, &broken, &before);
        if(write(in[1], input.data(), input.size()) < 0 && errno == EPIPE) {
            const timespec none{};
            sigtimedwait(&broken, nullptr, &none);
        }
        pthread_sigmask(SIG_SETMASK, &before, nullptr);
    }
    close(in[1]);

    const auto until = std::chrono::steady_clock::now() + patience;
    std::array<pollfd, 2> ends{{{out[0], POLLIN, 0}, {err[0], POLLIN, 0}}};
    bool late = false;
    while(ends[0].fd >= 0 || ends[1].fd >= 0) {
        const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now());
        if(left.count() <= 0) {
            late = true;
            kill(pid, SIGTERM);     // this one program, never its group
            break;
        }
        if(poll(ends.data(), ends.size(), static_cast<int>(left.count())) < 0 && errno != EINTR) {
            break;
        }
        for(std::size_t i = 0; i < ends.size(); ++i) {
            if(ends[i].fd < 0 || ends[i].revents == 0) {
                continue;
            }
            std::array<char, 4096> chunk{};
            const auto n = read(ends[i].fd, chunk.data(), chunk.size());
            if(n > 0) {
                (i == 0 ? result.out : result.err).append(chunk.data(), static_cast<std::size_t>(n));
            } else if(n == 0 || errno != EINTR) {
                ends[i].fd = -1;
            }
        }
    }
    close(out[0]); close(err[0]);
    int status = 0;
    while(waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    result.code = WIFEXITED(status) ? WEXITSTATUS(status) : 128;
    if(late) {
        result.err = command.front() + " took too long.";
    }
    return result;
}

// ---- Sound

sound read_sound() {
    sound s;
    const auto info = run({"pactl", "-f", "json", "info"});
    if(!info.ok()) {
        return s;
    }
    using nlohmann::json;
    const auto about = json::parse(info.out, nullptr, false);
    if(!about.is_object()) {
        return s;
    }
    s.available = true;
    const auto devices = [](const char* kind, const std::string& current, std::vector<sound_device>& to, sound* level) {
        const auto list = json::parse(run({"pactl", "-f", "json", "list", kind}).out, nullptr, false);
        if(!list.is_array()) {
            return;
        }
        for(const auto& d : list) {
            const auto id = d.value("name", std::string{});
            if(id.empty() || id.ends_with(".monitor")) {
                continue;           // an output listened to, not a microphone
            }
            const bool now = id == current;
            to.push_back({id, d.value("description", id), now});
            if(now && level != nullptr) {
                level->muted = d.value("mute", false);
                if(const auto v = d.find("volume"); v != d.end() && v->is_object() && !v->empty()) {
                    level->volume = number(trimmed(v->begin()->value("value_percent", std::string{"0%"})));
                }
            }
        }
    };
    devices("sinks", about.value("default_sink_name", std::string{}), s.outputs, &s);
    devices("sources", about.value("default_source_name", std::string{}), s.inputs, nullptr);
    return s;
}

outcome use_output(const std::string& id) { return answer(run({"pactl", "set-default-sink", id}), {}); }
outcome use_input(const std::string& id) { return answer(run({"pactl", "set-default-source", id}), {}); }
outcome set_volume(int percent) {
    percent = std::clamp(percent, 0, 100);
    run({"pactl", "set-sink-mute", "@DEFAULT_SINK@", percent == 0 ? "1" : "0"});
    return answer(run({"pactl", "set-sink-volume", "@DEFAULT_SINK@", std::to_string(percent) + "%"}), {});
}

// ---- Network

namespace {

/* 24 and 255.255.255.0 are the same thing. */
std::string subnet_of(int bits) {
    if(bits <= 0 || bits > 32) {
        return {};
    }
    const auto mask = ~std::uint32_t{0} << (32 - bits);
    return std::format("{}.{}.{}.{}", mask >> 24, mask >> 16 & 255, mask >> 8 & 255, mask & 255);
}
int bits_of(const std::string& subnet) {
    for(int bits = 1; bits <= 32; bits++) {
        if(subnet_of(bits) == subnet) { return bits; }
    }
    return 0;
}

}

bool is_address(const std::string& text) {
    in_addr a{};
    return inet_pton(AF_INET, text.c_str(), &a) == 1;
}
bool is_subnet(const std::string& text) { return bits_of(text) > 0; }

network read_network() {
    network n;
    const auto list = run({"nmcli", "-t", "-f", "TYPE,STATE,CONNECTION,DEVICE", "device"});
    if(!list.ok()) {
        return n;
    }
    n.available = true;
    std::string device;
    for(const auto& line : lines(list.out)) {
        const auto f = fields(line);
        if(f.size() < 4 || (f[0] != "wifi" && f[0] != "ethernet")) {
            continue;
        }
        n.has_wifi = n.has_wifi || f[0] == "wifi";
        // A cable wins, as it does for the traffic.
        if(f[1] == "connected" && (!n.connected || f[0] == "ethernet")) {
            n.connected = true;
            n.wireless = f[0] == "wifi";
            n.name = f[2];
            device = f[3];
        }
    }
    n.wifi_on = trimmed(run({"nmcli", "-t", "-f", "WIFI", "radio"}).out) == "enabled";
    if(n.connected) {
        for(const auto& line : lines(run({"nmcli", "-t", "-f", "GENERAL.HWADDR,GENERAL.CON-UUID,CAPABILITIES.SPEED,IP4.ADDRESS,IP4.GATEWAY,IP4.DNS", "device", "show", device}).out)) {
            const auto [name, value] = property(line);
            if(name.starts_with("IP4.ADDRESS") && n.address.empty()) {
                const auto slash = value.find('/');
                n.address = value.substr(0, slash);
                n.subnet = slash == std::string::npos ? std::string{} : subnet_of(number(std::string_view(value).substr(slash + 1)));
            } else if(name == "IP4.GATEWAY") {
                n.router = value;
            } else if(name.starts_with("IP4.DNS")) {
                if(n.dns.empty()) { n.dns = value; }
                else if(n.second_dns.empty()) { n.second_dns = value; }
            } else if(name == "GENERAL.CON-UUID") {
                n.profile = value;
            } else if(name == "GENERAL.HWADDR") {
                n.mac = value;
            } else if(name == "CAPABILITIES.SPEED" && number(value) > 0) {
                n.speed = std::to_string(number(value)) + " Mbps";      // "734 Mb/s", or "unknown"
            }
        }
        if(n.wireless) {
            // The network's own name, too: the saved connection may be called something else.
            for(const auto& line : lines(run({"nmcli", "-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list", "--rescan", "no"}).out)) {
                if(const auto f = fields(line); f.size() >= 4 && f[0] == "*") {
                    n.signal = number(f[1]);
                    n.security = f[2] == "--" ? std::string{} : f[2];
                    if(!f[3].empty()) { n.name = f[3]; }
                }
            }
        }
    }
    return n;
}

outcome set_wifi(bool on) { return answer(run({"nmcli", "radio", "wifi", on ? "on" : "off"}), {}); }

namespace {

struct wifi_profile { std::string uuid, ssid; };
std::vector<wifi_profile> wifi_profiles() {
    std::vector<std::string> ask{"nmcli", "-t", "-f", "connection.uuid,802-11-wireless.ssid", "connection", "show"};
    const auto before = ask.size();
    for(const auto& line : lines(run({"nmcli", "-t", "-f", "UUID,TYPE", "connection", "show"}).out)) {
        if(const auto f = fields(line); f.size() >= 2 && f[1] == "802-11-wireless") {
            ask.push_back(f[0]);
        }
    }
    std::vector<wifi_profile> found;
    if(ask.size() == before) {
        return found;
    }
    for(const auto& line : lines(run(ask).out)) {
        auto [name, value] = property(line);
        if(name == "connection.uuid") {
            found.push_back({std::move(value), {}});
        } else if(name == "802-11-wireless.ssid" && !found.empty()) {
            found.back().ssid = std::move(value);
        }
    }
    return found;
}

}

std::vector<wifi_network> scan_wifi(bool fresh) {
    const auto known = wifi_profiles();
    std::vector<wifi_network> found;
    const auto list = run({"nmcli", "-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list", "--rescan", fresh ? "yes" : "no"},
        {}, std::chrono::seconds(30));
    for(const auto& line : lines(list.out)) {
        const auto f = fields(line);
        if(f.size() < 4 || f[3].empty()) {
            continue;               // a hidden one
        }
        wifi_network w{f[3], number(f[1]), !f[2].empty() && f[2] != "--", f[0] == "*", false,
            f[2] == "--" ? std::string{} : f[2]};
        if(const auto p = std::ranges::find(known, w.ssid, &wifi_profile::ssid); p != known.end()) {
            w.saved = true;
            w.profile = p->uuid;
        }
        // One name is one network, however many antennas it has.
        const auto same = std::ranges::find(found, w.ssid, &wifi_network::ssid);
        if(same == found.end()) {
            found.push_back(w);
        } else {
            // What is said about it is about the one in use, or else the strongest.
            if(w.connected || (!same->connected && w.signal > same->signal)) {
                same->signal = w.signal;
                same->security = w.security;
                same->secured = w.secured;
            }
            same->connected = same->connected || w.connected;
        }
    }
    std::ranges::stable_sort(found, [](const auto& a, const auto& b) {
        return a.connected != b.connected ? a.connected : a.signal > b.signal;
    });
    return found;
}

namespace {

/* NetworkManager's words for what differs between the two. What is not touched
 * here stays as somebody may have set it elsewhere. */
std::vector<std::string> changes(const connection_settings& from, const connection_settings& to, bool wireless) {
    std::vector<std::string> out;
    const auto set = [&out](std::string name, std::string value) {
        out.push_back(std::move(name));
        out.push_back(std::move(value));
    };
    if(to.manual_address != from.manual_address || (to.manual_address
        && std::tie(to.address, to.subnet, to.router) != std::tie(from.address, from.subnet, from.router))) {
        // In this order: manual is refused without an address.
        if(to.manual_address) {
            set("ipv4.addresses", to.address + "/" + std::to_string(bits_of(to.subnet)));
            set("ipv4.gateway", to.router);
            set("ipv4.method", "manual");
        } else {
            set("ipv4.method", "auto");
            set("ipv4.gateway", "");
            set("ipv4.addresses", "");
        }
    }
    if(to.manual_dns != from.manual_dns || (to.manual_dns && std::tie(to.dns, to.second_dns) != std::tie(from.dns, from.second_dns))) {
        set("ipv4.dns", !to.manual_dns ? "" : to.second_dns.empty() ? to.dns : to.dns + " " + to.second_dns);
        // Also those that come with IPv6, or they would still be asked.
        set("ipv4.ignore-auto-dns", to.manual_dns ? "yes" : "no");
        set("ipv6.ignore-auto-dns", to.manual_dns ? "yes" : "no");
    }
    if(to.mtu != from.mtu) {
        set(wireless ? "802-11-wireless.mtu" : "802-3-ethernet.mtu", std::to_string(to.mtu));
    }
    if(to.connect_by_itself != from.connect_by_itself) {
        set("connection.autoconnect", to.connect_by_itself ? "yes" : "no");
    }
    return out;
}

struct stored { connection_settings settings; bool wireless = false; };
stored read_stored(const std::string& profile) {
    stored s;
    auto& c = s.settings;
    for(const auto& line : lines(run({"nmcli", "-t", "-f", "connection.type,connection.autoconnect,ipv4.method,ipv4.addresses,ipv4.gateway,"
        "ipv4.dns,ipv4.ignore-auto-dns,802-11-wireless.mtu,802-3-ethernet.mtu", "connection", "show", "uuid", profile}).out)) {
        const auto [name, value] = property(line);
        const auto first = value.substr(0, value.find(','));
        if(name == "connection.type") {
            s.wireless = value == "802-11-wireless";
        } else if(name == "connection.autoconnect") {
            c.connect_by_itself = value != "no";
        } else if(name == "ipv4.method") {
            c.manual_address = value == "manual";
        } else if(name == "ipv4.addresses" && !value.empty()) {
            const auto slash = first.find('/');
            c.address = first.substr(0, slash);
            c.subnet = slash == std::string::npos ? std::string{} : subnet_of(number(std::string_view(first).substr(slash + 1)));
        } else if(name == "ipv4.gateway") {
            c.router = value;
        } else if(name == "ipv4.dns" && !value.empty()) {
            c.manual_dns = true;
            c.dns = first;
            if(first.size() < value.size()) {
                const auto rest = value.substr(first.size() + 1);
                c.second_dns = trimmed(rest.substr(0, rest.find(',')));
            }
        } else if(name.ends_with(".mtu")) {
            c.mtu = number(value);      // "auto" is 0
        }
    }
    return s;
}

outcome modify(const std::string& profile, const std::vector<std::string>& what) {
    std::vector<std::string> command{"nmcli", "connection", "modify", "uuid", profile};
    command.insert(command.end(), what.begin(), what.end());
    return answer(run(command), {});
}
/* These work at once; for the rest the connection has to be made again. */
bool needs_reconnect(const std::vector<std::string>& what) {
    for(std::size_t i = 0; i < what.size(); i += 2) {
        if(what[i] != "connection.autoconnect") { return true; }
    }
    return false;
}

constexpr std::chrono::seconds joining_patience(60);

/* The profile a failed attempt left behind. Only that: never one that was there before. */
void remove_new(const std::string& ssid, const std::vector<wifi_profile>& before) {
    for(const auto& p : wifi_profiles()) {
        if(p.ssid == ssid && !std::ranges::contains(before, p.uuid, &wifi_profile::uuid)) {
            run({"nmcli", "connection", "delete", "uuid", p.uuid});
        }
    }
}

}

connection_settings read_settings(const std::string& profile) { return read_stored(profile).settings; }

outcome save_settings(const std::string& profile, const connection_settings& settings, bool in_use) {
    const auto old = read_stored(profile);
    const auto what = changes(old.settings, settings, old.wireless);
    if(what.empty()) {
        return {true, "Save completed."};
    }
    auto result = modify(profile, what);
    if(!result.ok) {
        return result;
    }
    if(in_use && needs_reconnect(what)) {
        const std::vector<std::string> again{"nmcli", "connection", "up", "uuid", profile};
        result = answer(run(again, {}, joining_patience), {});
        if(!result.ok) {
            modify(profile, changes(settings, old.settings, old.wireless));
            run(again, {}, joining_patience);
            result.message += "\nThe previous settings have been restored.";
            return result;
        }
    }
    return {true, "Save completed."};
}

outcome join_wifi(const wifi_network& network, const std::string& password, const std::optional<connection_settings>& settings) {
    if(!network.profile.empty() && password.empty()) {
        return answer(run({"nmcli", "connection", "up", "uuid", network.profile}, {}, joining_patience), "Connected.");
    }
    /* The key goes through its standard input: on the command line, every program
     * on the computer could read it. */
    const auto key = network.secured ? password + "\n" : std::string{};
    const auto before = wifi_profiles();
    std::vector<std::string> command{"nmcli"};
    if(network.secured) { command.emplace_back("--ask"); }
    outcome result;
    if(settings) {
        // First what is known about it, then connecting; not by itself before there is a key.
        std::vector<std::string> add{"nmcli", "connection", "add", "type", "wifi", "con-name", network.ssid, "ssid", network.ssid,
            "connection.autoconnect", "no"};
        if(network.hidden) { add.insert(add.end(), {"802-11-wireless.hidden", "yes"}); }
        if(network.secured) {
            const bool only3 = network.security.contains("WPA3") && !network.security.contains("WPA2");
            add.insert(add.end(), {"802-11-wireless-security.key-mgmt", only3 ? "sae" : "wpa-psk"});
        }
        connection_settings fresh;
        auto wanted = *settings;
        wanted.connect_by_itself = true;
        const auto what = changes(fresh, wanted, true);
        add.insert(add.end(), what.begin(), what.end());
        result = answer(run(add), {});
        std::string made;
        for(const auto& p : wifi_profiles()) {
            if(p.ssid == network.ssid && !std::ranges::contains(before, p.uuid, &wifi_profile::uuid)) { made = p.uuid; }
        }
        if(result.ok && made.empty()) {
            result = {false, "An error has occurred."};
        }
        if(result.ok) {
            command.insert(command.end(), {"connection", "up", "uuid", made});
            result = answer(run(command, key, joining_patience), "Connected.");
            if(result.ok && settings->connect_by_itself) {
                modify(made, {"connection.autoconnect", "yes"});
            }
        }
    } else {
        command.insert(command.end(), {"device", "wifi", "connect", network.ssid});
        if(network.hidden) { command.insert(command.end(), {"hidden", "yes"}); }
        result = answer(run(command, key, joining_patience), "Connected.");
    }
    if(!result.ok) {
        remove_new(network.ssid, before);
        if(result.message.contains("ecrets were required") || result.message.contains("802-11-wireless-security")) {
            // The console's words
            result.message = "The key information exchange timed out.\nThe WPA key you entered may not be correct.";
        }
    }
    return result;
}

joining join_progress() {
    // "50 (connecting (configuring))"; the numbers are NetworkManager's.
    bool wifi = false;
    for(const auto& line : lines(run({"nmcli", "-t", "-f", "GENERAL.TYPE,GENERAL.STATE", "device", "show"}).out)) {
        const auto [name, value] = property(line);
        if(name == "GENERAL.TYPE") {
            wifi = value == "wifi";
        } else if(wifi && name == "GENERAL.STATE") {
            const int at = number(value);
            return at >= 70 ? joining::address : at == 60 ? joining::key : joining::access_point;
        }
    }
    return joining::access_point;
}

outcome forget_wifi(const wifi_network& network) {
    return answer(run({"nmcli", "connection", "delete", "uuid", network.profile}), {});
}

std::string check_internet() {
    const auto o = run({"nmcli", "networking", "connectivity", "check"});
    return o.ok() ? trimmed(o.out) : "unknown";
}

// ---- Bluetooth

namespace {

std::vector<bluetooth_device> bluetooth_devices() {
    std::vector<bluetooth_device> found;
    for(const auto& line : lines(run({"bluetoothctl", "devices"}).out)) {
        // Device AA:BB:CC:DD:EE:FF The name
        const auto at = line.find("Device ");
        if(at == std::string::npos || line.size() < at + 7 + 17) {
            continue;
        }
        bluetooth_device d{.address = line.substr(at + 7, 17), .name = trimmed(line.substr(at + 7 + 17))};
        auto unnamed = d.address;
        std::ranges::replace(unnamed, ':', '-');
        if(d.name.empty() || d.name == unnamed) {
            continue;               // passing phones and tags that say nothing
        }
        for(const auto& l : lines(run({"bluetoothctl", "info", d.address}).out)) {
            const auto t = trimmed(l);
            if(t == "Paired: yes") { d.paired = true; }
            else if(t == "Connected: yes") { d.connected = true; }
            else if(t.starts_with("Battery Percentage:")) {
                if(const auto open = t.find('('); open != std::string::npos) { d.battery = number(std::string_view(t).substr(open + 1)); }
            }
        }
        found.push_back(std::move(d));
    }
    std::ranges::stable_sort(found, [](const auto& a, const auto& b) {
        return a.connected != b.connected ? a.connected : a.paired > b.paired;
    });
    return found;
}

/* bluetoothctl exits with 0 whatever happens; what it says counts. */
outcome bluetooth_answer(const output& o, std::string_view sign, std::string good) {
    if(o.out.contains(sign)) {
        return {true, std::move(good)};
    }
    for(const auto& line : lines(o.out)) {
        if(const auto at = line.find("org.bluez.Error."); at != std::string::npos) {
            return {false, "The device did not answer (" + trimmed(line.substr(at + 16)) + ")."};
        }
    }
    return {false, "The device did not answer."};
}

}

bluetooth read_bluetooth(bool scan) {
    bluetooth b;
    const auto show = run({"bluetoothctl", "show"}, {}, std::chrono::seconds(5));
    b.available = show.ok() && show.out.contains("Controller ");
    b.on = show.out.contains("Powered: yes");
    if(!b.available) {
        return b;
    }
    if(scan) {
        if(!b.on) {
            b.on = run({"bluetoothctl", "power", "on"}).out.contains("succeeded");
        }
        run({"bluetoothctl", "--timeout", "8", "scan", "on"}, {}, std::chrono::seconds(12));
    }
    b.devices = bluetooth_devices();
    return b;
}

outcome connect_bluetooth(const bluetooth_device& device) {
    if(!device.paired) {
        const auto paired = bluetooth_answer(run({"bluetoothctl", "--agent", "NoInputNoOutput", "--timeout", "20", "pair", device.address},
            {}, std::chrono::seconds(25)), "Pairing successful", {});
        if(!paired.ok) {
            return paired;
        }
        // So it may come back by itself, as a controller should.
        run({"bluetoothctl", "trust", device.address});
    }
    return bluetooth_answer(run({"bluetoothctl", "--timeout", "15", "connect", device.address}, {}, std::chrono::seconds(20)),
        "Connection successful", "Connected.");
}
outcome disconnect_bluetooth(const std::string& address) {
    return bluetooth_answer(run({"bluetoothctl", "disconnect", address}), "uccessful", {});
}
outcome remove_bluetooth(const std::string& address) {
    return bluetooth_answer(run({"bluetoothctl", "remove", address}), "has been removed", {});
}

// ---- Clock

clock read_clock() {
    clock c;
    const auto o = run({"timedatectl", "show", "-p", "Timezone", "-p", "NTP"});
    c.available = o.ok();
    for(const auto& line : lines(o.out)) {
        if(line.starts_with("Timezone=")) { c.zone = line.substr(9); }
        else if(line == "NTP=yes") { c.automatic = true; }
    }
    return c;
}
std::vector<std::string> time_zones() { return lines(run({"timedatectl", "list-timezones"}).out); }
/* These two ask for permission, which can take as long as it takes to type a
 * password. */
outcome set_time_zone(const std::string& zone) {
    auto result = answer(run({"timedatectl", "set-timezone", zone}, {}, std::chrono::seconds(90)), {});
    if(result.ok) {
        tzset();
    }
    return result;
}
outcome set_automatic_time(bool on) {
    return answer(run({"timedatectl", "set-ntp", on ? "true" : "false"}, {}, std::chrono::seconds(90)), {});
}

}
